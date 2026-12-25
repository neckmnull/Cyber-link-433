#include "chat_app.h"

#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "build_config.h"
#include "c6_peripherals.h"
#include "card.h"
#include "chat_protocol.h"
#include "device_web.h"
#include "display.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "group.h"
#include "history.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "people.h"
#include "radio_hal.h"
#include "radio_events.h"
#include "range_agreement.h"
#include "security_core.h"
#include "stm32_transport.h"
#include "storage_init.h"
#include "tamper_guard.h"
#include "word_context.h"

namespace chat_app {
namespace {

chat::Beacon sos;
chat::RangeAgreement range;
chat::LinkActivity activity;

stm32::UartTransport* radio = nullptr;
radio_hal::Adapter* hal = nullptr;
security::SecurityVault* vault = nullptr;
security::PairingSession* pairing = nullptr;
security::RatchetChannel* channel = nullptr;
security::AckCache* acks = nullptr;
chat::WordBook word_book; // on the microSD card, if there is one
chat::WordContext* words = nullptr; // lives and dies with the keys of the channel
security::ResumeSession* resume = nullptr;
tamper::Guard* guard = nullptr;
peripherals::AlertSequencer* alerts = nullptr;
peripherals::BatteryMonitor* battery = nullptr;
peripherals::HandheldUi* ui = nullptr;
SemaphoreHandle_t lock = nullptr;

uint8_t self_id = 1; // side of the present pair, see security::side_of()
uint8_t peer_id = 2;
uint16_t radio_number = 0; // given at flashing by tools/radio_number.py, 0: none
char radio_name[5] = ""; // the number, or four signs drawn at the first start: on the screen and in the name of the Wi-Fi
uint16_t next_msg_id = 1;
chat::PendingMessage pending;
uint16_t pending_msg_id = 0;
std::vector<uint8_t> pending_wire;
std::string pending_text;
unsigned pending_asked = 0; // how often the other radio could not read it
std::vector<uint8_t> unread_packet; // the last packet we could not read
uint16_t unread_id = 0;
unsigned unread_left = 0;
bool web_zeroize_requested = false; // httpd task must not stop its own server; radio_task executes it

// Unified Wi-Fi / ESP-NOW / SoftAP state (0 mW at boot until explicitly enabled).
esp_netif_t* netif_sta = nullptr;
esp_netif_t* netif_ap = nullptr;
bool wifi_inited = false;
bool wifi_started = false;
wifi_mode_t cur_wifi_mode = WIFI_MODE_NULL;
bool espnow_active = false;
chat::PendingSends espnow_tx;
bool wifi_ap_enabled = false;
uint32_t wifi_on_at_ms = 0;

// Kept in NVS as they are: the phone needs them before anyone enters the PIN.
struct NetSettings {
    char ssid[25] = {};
    char pass[33] = {};
    uint16_t idle_min = 15; // Wi-Fi switches off after this long without a phone; 0 = never
    uint8_t range_far = 0;
    uint8_t mesh = 0; // takes a byte that was always zero: settings saved by older firmware stay valid

    bool relay() const { return (mesh & 0x80U) == 0; }
    void set_relay(bool on) { mesh = static_cast<uint8_t>((mesh & 0x7FU) | (on ? 0U : 0x80U)); }
    bool knob() const { return (mesh & 0x40U) != 0; } // it has been pressed at least once
    void set_knob() { mesh |= 0x40U; }
    uint8_t hop_limit() const { return (mesh & 15U) ? mesh & 15U : 10U; }
    void set_hop_limit(unsigned n) { mesh = static_cast<uint8_t>((mesh & 0xF0U) | n); }
};
static_assert(sizeof(NetSettings) == 62);
NetSettings net;

// Kept next to them, and only if somebody has changed something.
struct MoreSettings {
    uint8_t key_days = 7;                           // so often the radios take new keys
    char callsign[security::max_callsign + 1] = {}; // of a licensed operator: 1 W, but nothing may be encrypted
};
MoreSettings more;
bool open_air() { return more.callsign[0] != '\0'; }

constexpr int8_t usual_dbm = -5, full_dbm = 20; // of the chip; the module makes 10 dBm (10 mW) and 30 dBm (1 W) of them
unsigned power_asked = 0; // how often the pod has not done it
uint32_t clock_min = 0;   // minutes from 1970 to the start of the radio, told by the phone; 0 = unknown

struct KeyAge { // of the present keys of the talk
    uint32_t run_s = 0;    // how long the radio was on with them before `since`
    uint32_t born_min = 0; // minutes from 1970, 0 = unknown
    int64_t since = 0;
} key_age;
bool keys_restored = false; // from the card, and the other radio has not answered yet
uint32_t rotate_tried_ms = 0;

// Stopping the web server waits for its handlers, and they wait for `lock`. So nobody stops it
// directly: radio_task does, before it takes the lock.
enum class WifiJob : uint8_t { None, Off, Restart };
WifiJob wifi_job = WifiJob::None;
uint32_t wifi_job_at_ms = 0;
bool flash_wipe_requested = false;

chat::Group group;
bool group_unsaved = false;               // changed, but the flash does not have it yet
bool to_group = false;                    // the phrases and the text from the knob go to the group
security::Key32 peer_pair{};              // with this key the radio of the pair can invite us
bool peer_pair_known = false;
uint8_t peer_mark = 0;                    // see mark_of()
bool group_asked = false;                 // the owner has not answered the invitation yet
chat::Group::Offer group_invite;
std::vector<uint8_t> group_letter;        // a new key that came while the radio was locked
uint8_t group_gone = 0;                   // for the creator: members that have left meanwhile
chat::Group::Left group_left;
struct GroupText {                        // the last own text; late confirmations still count
    chat::PendingMessage pending;
    std::vector<uint8_t> wire;
    uint16_t id = 0;
    uint32_t number = 0;
    uint16_t epoch = 0;
    uint8_t of = 0;                       // how many it was meant for
    uint8_t waiting = 0;                  // who has not confirmed it
} group_text;
struct GroupAnswer { uint8_t to; uint32_t number; uint32_t due; };
std::deque<GroupAnswer> group_answers;
// The last texts: a repeated one is confirmed again, but not forever. `have`: who has confirmed it as far as we have
// heard; our own answer names them all, so one lost answer does no harm.
struct { uint8_t from; uint32_t number; uint8_t left; uint8_t have; } group_told[4] = {};
uint8_t group_told_at = 0;
struct { uint32_t last, gap; } group_have = {}; // anybody can send a recorded letter again: "I have the key" goes out less and less often
uint32_t group_heard_ms[chat::Group::most] = {};
uint32_t group_offer_ms = 0;
unsigned group_offers = 0;
uint8_t group_offer_to = 0;
unsigned group_hops = 0;
int64_t group_since = 0;

chat::Nicks nicks;           // ours and that of the friend
bool friend_unsaved = false; // his nick waits for the PIN
chat::Search search;         // for a radio by its number
struct {                     // somebody has found us and wants to be friends
    std::string nick;        // empty: nobody
    uint16_t number = 0;
    uint32_t at_ms = 0;
} call_in;
uint16_t call_refused = 0;   // the number that got "no", and when
uint32_t call_refused_ms = 0;
uint16_t call_out = 0;       // the found radio that has to begin the pairing too
uint32_t call_next_ms = 0;
uint32_t hail_answered_ms = 0;

uint32_t resume_started_ms = 0;
uint32_t resume_next_ms = 0;
unsigned resume_tries = 0;

uint32_t last_caps_ms = 0;
uint16_t pod_tone = 0; // what the buzzer of the pod plays
uint32_t caps_asked_ms = 0;
uint32_t range_sent_ms = 0;
uint16_t mesh_address = 0; // of this radio among the pods: its number
bool address_told = false; // the pod has to know it before the first packet
unsigned path_hops = 0; // how many radios sent on the last packet of the other radio

constexpr uint32_t screen_off_after_ms = 60000;
uint32_t last_activity_ms = 0;
bool screen_on = true;
uint32_t qr_request_ms = 0; // the last request of the phone when the code was shown
uint32_t qr_shown_ms = 0; // 0 = not on the screen

TaskHandle_t radio_handle = nullptr;
TaskHandle_t console_handle = nullptr;
#ifdef STEALTHMESH_PROFILE_RELEASE
constexpr bool console_shows_secrets = false; // the USB port is open to anyone who holds the radio
#else
constexpr bool console_shows_secrets = true;
#endif

uint32_t last_tamper_ms = 0;
constexpr int empty_battery_mv = 3100; // the protection of the 18650 cuts off a little later
int latch_mv = 0;                 // the last reading of IO1
uint32_t latch_armed_ms = 0;
uint32_t all_empty_since_ms = 0; // 0: at least one battery is alive
tamper::LiveEvent lab_event = tamper::LiveEvent::None; // already shown on the screen
uint32_t lab_shown_ms = 0U - 10000U;
uint32_t last_pair_retry_ms = 0;
uint32_t pair_retry_period_ms = 2000;
uint32_t pair_active_ms = 0; // last step forward in pairing
uint32_t espnow_stop_at_ms = 0; // 0 = no stop planned
bool pair_done = false; // keys of the current pairing are already in use
chat::OfflinePeer offline;
uint32_t session_no = 0; // grows with every new set of keys
std::string peer_fp;
std::string resume_peer_fp;
std::string pod_name; // empty until the pod is announced on the screen
uint32_t last_bat_ms = 0;
bool low_bat_told = false;
unsigned texts_lost = 0; // in a row
uint32_t sos_shown_ms = 0;
bool pressed_in_dark = false;
bool knob_used = false; // since the start
peripherals::OneButton one_button;
uint8_t new_texts = 0; // nobody has touched the radio or looked with the phone since
std::array<uint8_t, 3> rear_shown{};
uint32_t rear_ms = 0;
std::string last_tamper_status = "OK";

std::vector<std::pair<std::vector<uint8_t>, int8_t>> espnow_rx_queue;
std::deque<chat::ChatEntry> web_msgs; // the last 32 entries, the card has all of them
chat::History history;
chat::ChatEntry old_text; // from the card, while somebody is reading it on the screen
bool history_loaded = false;

// Graphical screen snapshot state (built under lock, rendered outside lock).
std::string screen_zeroize_reason;
std::string screen_power_warn;
std::string screen_notice;
screen::Tone screen_notice_tone = screen::Tone::Info;
uint32_t screen_notice_until_ms = 0; // 0 = persistent until replaced or cleared
bool screen_card_write_failed = false;
bool screen_dict_corrupt = false;
bool screen_locked_new_msg = false;
bool screen_incoming_sos = false;
std::string screen_incoming_sos_text;
bool screen_qr_ready = false;
qr::Matrix screen_qr_matrix{};
bool screen_was_offline = false;
security::VaultState screen_prev_vault = security::VaultState::Uninitialized;
bool screen_was_range_busy = false;
uint32_t screen_range_busy_since_ms = 0;
screen::State last_screen_state;
bool screen_state_valid = false;

uint32_t now_ms() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

// Everything above belongs to the task that holds it: the radio, the console or the web server.
struct Locked {
    Locked() { xSemaphoreTake(lock, portMAX_DELAY); }
    ~Locked() { xSemaphoreGive(lock); }
};

// ---------------------------------------------------------------- small things in the flash
bool nvs_load(const char* space, const char* key, void* out, size_t size) {
    nvs_handle_t h;
    size_t got = size;
    if (nvs_open(space, NVS_READONLY, &h) != ESP_OK) return false;
    const bool ok = nvs_get_blob(h, key, out, &got) == ESP_OK && got == size;
    nvs_close(h);
    return ok;
}

bool nvs_save(const char* space, const char* key, const void* data, size_t size) {
    nvs_handle_t h;
    if (nvs_open(space, NVS_READWRITE, &h) != ESP_OK) return false;
    const bool ok = nvs_set_blob(h, key, data, size) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool nvs_drop(const char* space, const char* key) {
    nvs_handle_t h;
    if (nvs_open(space, NVS_READWRITE, &h) != ESP_OK) return false;
    const esp_err_t error = nvs_erase_key(h, key);
    const bool ok = (error == ESP_OK || error == ESP_ERR_NVS_NOT_FOUND) && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

// Encrypted with the open vault, so that nobody can read or replace it in the flash.
bool save_sealed_locked(const char* space, const char* key, const void* data, size_t size) {
    const auto* from = static_cast<const uint8_t*>(data);
    std::vector<uint8_t> blob(4), sealed;
    security::fill_random(blob.data(), 4); // the chunk number makes the nonce: never reuse it
    uint32_t chunk = 0;
    std::memcpy(&chunk, blob.data(), 4);
    if (!vault->encrypt_storage_chunk(chunk, {from, from + size}, sealed)) return false;
    blob.insert(blob.end(), sealed.begin(), sealed.end());
    return nvs_save(space, key, blob.data(), blob.size());
}

bool load_sealed_locked(const char* space, const char* key, void* out, size_t size) {
    std::vector<uint8_t> blob(4 + size + 16), plain;
    if (!nvs_load(space, key, blob.data(), blob.size())) return false;
    uint32_t chunk = 0;
    std::memcpy(&chunk, blob.data(), 4);
    if (!vault->decrypt_storage_chunk(chunk, {blob.begin() + 4, blob.end()}, plain)) return false;
    std::memcpy(out, plain.data(), size);
    security::secure_zero(plain.data(), plain.size());
    return true;
}

// ---------------------------------------------------------------- to the pod and on air
bool to_pod(const std::vector<uint8_t>& wire) { return !wire.empty() && radio->send_raw(wire.data(), wire.size()) == ESP_OK; }

bool on_air_locked(radio_hal::EnvelopeKind kind, const std::vector<uint8_t>& bytes) {
    std::vector<uint8_t> wire;
    return hal->encode_tx({kind, self_id, bytes}, wire) && to_pod(wire);
}

void set_screen_notice_locked(const std::string& text, screen::Tone tone, uint32_t duration_ms = 6000) {
    screen_notice = text;
    screen_notice_tone = tone;
    screen_notice_until_ms = duration_ms ? ((now_ms() + duration_ms) | 1U) : 0U;
}

// Why something asked for on the radio itself was not done. The phone knows these two replies by their words.
void refuse_locked(const std::string& reply) {
    set_screen_notice_locked(reply.find("Нет E2EE") == 0 ? "Сначала выполните спаривание" : reply.find("Ждём ACK") == 0 ? "Прошлое ещё в пути" : reply,
                             screen::Tone::Warn, 5000);
}

void clear_screen_notice_locked() {
    screen_notice.clear();
    screen_notice_until_ms = 0;
}

const char* vault_state_name(security::VaultState st) {
    switch (st) {
    case security::VaultState::Uninitialized: return "Uninitialized";
    case security::VaultState::Locked: return "Locked";
    case security::VaultState::Armed: return "Armed";
    case security::VaultState::DecoyMode: return "Armed"; // duress must be indistinguishable externally
    case security::VaultState::Zeroized: return "Zeroized";
    }
    return "Zeroized";
}

bool vault_open() { return vault->state() == security::VaultState::Armed || vault->state() == security::VaultState::DecoyMode; }

security::PairState pair_state_locked() {
    return offline.enabled ? offline.pair : pairing->state();
}

bool searching(security::PairState s) {
    return s == security::PairState::WaitCommit || s == security::PairState::WaitReveal || s == security::PairState::WaitPeerConfirm;
}

// How many entries lie on the card or in the flash before the ones in the memory.
uint32_t older_entries_locked() {
    if (!history.ready()) return 0;
    for (const auto& entry : web_msgs)
        if (entry.place != chat::ChatEntry::nowhere) return entry.place > history.first() ? entry.place - history.first() : 0;
    return history.count() - history.first();
}

int pages_locked(chat::ChatEntry& entry); // of the text on the screen of the radio

// The text number `at` from the newest one. What the memory has not got comes from the card or the flash.
chat::ChatEntry* text_at_locked(int at) {
    for (auto it = web_msgs.rbegin(); it != web_msgs.rend(); ++it)
        if (!it->beacon() && at-- == 0) return &*it;
    const uint32_t older = older_entries_locked();
    if (at < 0 || static_cast<uint32_t>(at) >= older) return nullptr;
    const uint32_t place = history.first() + older - 1U - static_cast<uint32_t>(at);
    if (old_text.place != place || old_text.text.empty()) {
        security::Key32 master{};
        const bool known = vault->derive_history_key(master);
        if (!known || !chat::History::read(master, place, old_text) || old_text.text.empty()) {
            old_text = {};
            old_text.text = "Запись не читается";
            old_text.status = "unknown";
        }
        old_text.place = place;
        security::secure_zero(master.data(), master.size());
    }
    return &old_text;
}

int texts_locked() {
    return static_cast<int>(std::count_if(web_msgs.begin(), web_msgs.end(), [](const auto& e) { return !e.beacon(); }) + older_entries_locked());
}

int pages_at_locked(int at) {
    auto* entry = text_at_locked(at);
    return entry ? pages_locked(*entry) : 0;
}

int pages_locked(chat::ChatEntry& entry) {
    if (!entry.pages) entry.pages = static_cast<uint8_t>(std::min(255, screen::pages_of(entry.text)));
    return entry.pages;
}

void add_text_locked(chat::ChatEntry entry) {
    chat::append_message(web_msgs, std::move(entry));
    ui->text_added(); // whoever is reading stays where they are
}

void push_web_msg_locked(uint16_t id, const std::string& text, const char* status, bool open = false, uint8_t hops = 0) {
    chat::ChatEntry entry{id, text, status};
    entry.open = open;
    if (entry.status == "rx" && new_texts < 100) ++new_texts;
    entry.at_ms = now_ms();
    entry.hops = hops;
    add_text_locked(std::move(entry));
}

void mark_web_msg_status_locked(uint16_t id, const char* status, uint8_t hops = 0) {
    for (auto it = web_msgs.rbegin(); it != web_msgs.rend(); ++it) {
        if (it->id == id && it->status == "tx_wait") {
            it->status = status;
            it->hops = hops;
            it->saved = false;
            return;
        }
    }
}

void save_keys_locked();
void save_history_locked();

// Before anybody is told that a text has arrived: the power may go at the next moment.
void flush_card_locked() {
    save_keys_locked();
    while (history.ready() && std::any_of(web_msgs.begin(), web_msgs.end(),
                                          [](const auto& e) { return !e.saved && chat::History::wanted(e); })) save_history_locked();
}

uint32_t minutes_now() {
    return clock_min ? clock_min + static_cast<uint32_t>(esp_timer_get_time() / 60000000) : 0;
}

// Of a key. Without a clock only the time counts when the radio was on.
uint32_t age_s(uint32_t run_s, int64_t since, uint32_t born_min) {
    const uint32_t run = run_s + static_cast<uint32_t>((esp_timer_get_time() - since) / 1000000), now = minutes_now();
    return born_min && now > born_min ? std::max(run, (now - born_min) * 60U) : run;
}
uint32_t key_age_s() { return age_s(key_age.run_s, key_age.since, key_age.born_min); }

struct KeptKeys { // the first sector of the talk on the card
    uint8_t version = 1;
    uint8_t words = 0;
    security::RatchetChannel::State channel{};
    uint32_t run_s = 0;
    uint32_t born_min = 0;
};

// True: the talk goes on in the flash, and the card gets it when it works again.
bool card_failed_locked() {
    if (card::history_to_flash() && history.open()) {
        for (auto& entry : web_msgs) entry.place = chat::ChatEntry::nowhere;
        set_screen_notice_locked("Карта не пишет: пишу в рацию", screen::Tone::Warn, 8000);
        return true;
    }
    history.close();
    screen_card_write_failed = true;
    return false;
}

void save_keys_locked() {
    static std::array<uint32_t, 7> saved{};
    if (!history.ready() || !channel->active()) return;
    const uint32_t age = key_age_s();
    const std::array<uint32_t, 7> state = {session_no, channel->tx_counter(), channel->rx_counter(), words->context(),
                                           age / 600U, key_age.born_min, history.file() + (card::history_on_card() ? 0U : 1000U)};
    if (state == saved) return;
    KeptKeys kept;
    kept.words = words->context();
    channel->save(kept.channel);
    kept.run_s = age;
    kept.born_min = key_age.born_min;
    if (history.write_keys(kept) || (card_failed_locked() && history.write_keys(kept))) saved = state;
    security::secure_zero(&kept, sizeof(kept));
}

// One entry at a time: a card may be slow, and the sensors are waiting.
void save_history_locked() {
    if (!history.ready()) return;
    for (auto& entry : web_msgs) {
        if (entry.saved || !chat::History::wanted(entry)) continue;
        if (!history.write(entry) && card_failed_locked()) history.write(entry);
        return;
    }
}

// With the right PIN: the last entries come back from the card.
void open_history_locked() {
    security::Key32 master{};
    if (!vault->derive_history_key(master)) return;
    if (history.ready() || history.open()) {
        history.renew(master);
        if (!history_loaded) {
            history_loaded = true;
            if (card::refuses()) set_screen_notice_locked("Карта не пишет: пишу в рацию", screen::Tone::Warn, 8000);
            if (!history.take_spare(master)) card_failed_locked();
            std::deque<chat::ChatEntry> rows;
            chat::ChatEntry entry;
            for (uint32_t place = std::max(history.first(), history.count() - std::min<uint32_t>(history.count(), 32)); place < history.count(); ++place)
                if (chat::History::read(master, place, entry) && !entry.text.empty()) chat::append_message(rows, entry);
            for (auto& row : web_msgs) chat::append_message(rows, std::move(row));
            web_msgs.swap(rows);
        }
    }
    security::secure_zero(master.data(), master.size());
}

// For pauses: two radios that sent at the same moment must not meet again. 0..255.
uint32_t dice() {
    uint8_t n = 0;
    security::fill_random(&n, 1);
    return n;
}

bool store_mark(const security::RatchetChannel::Mark& mark) { return nvs_save("sm_sess", "mark", &mark, sizeof(mark)); }

void save_vault_blob() { nvs_save("sm_vault", "blob", &vault->blob(), sizeof(vault->blob())); }

void save_net() {
    nvs_save("sm_net", "cfg", &net, sizeof(net));
    nvs_save("sm_net", "name", radio_name, 4);
    // After the duress PIN the callsign stays only on the screen: it is the name of a person.
    if (!offline.enabled && (more.key_days != MoreSettings().key_days || open_air())) nvs_save("sm_net", "more", &more, sizeof(more));
    else nvs_drop("sm_net", "more");
    char nick[chat::max_nick + 1] = {};
    nicks.mine.copy(nick, chat::max_nick);
    if (!offline.enabled && nick[0]) nvs_save("sm_net", "nick", nick, sizeof(nick));
    else nvs_drop("sm_net", "nick");
}

// Lies next to the firmware: no erase of the radio touches it.
uint16_t given_number() {
    uint8_t raw[8];
    const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(0x40), "number");
    if (!part || esp_partition_read(part, 0, raw, sizeof(raw)) != ESP_OK || std::memcmp(raw, "CLNO", 4) != 0) return 0;
    const unsigned number = raw[4] | (raw[5] << 8), check = raw[6] | (raw[7] << 8);
    return (number ^ check) == 0xFFFFU && number <= 9999 ? static_cast<uint16_t>(number) : 0;
}

void load_net() {
    NetSettings saved;
    if (nvs_load("sm_net", "cfg", &saved, sizeof(saved))) net = saved;
    MoreSettings extra;
    if (nvs_load("sm_net", "more", &extra, sizeof(extra))) more = extra;
    more.callsign[security::max_callsign] = '\0';
    char nick[chat::max_nick + 1] = {};
    if (nvs_load("sm_net", "nick", nick, sizeof(nick)) && !nick[chat::max_nick] && chat::valid_nick(nick)) nicks.mine = nick;
    if (!nvs_load("sm_net", "name", radio_name, 4)) radio_name[0] = '\0';
    net.ssid[sizeof(net.ssid) - 1] = net.pass[sizeof(net.pass) - 1] = '\0';
    radio_number = given_number();
    if (radio_number) std::snprintf(radio_name, sizeof(radio_name), "%04u", radio_number % 10000U);
    if (net.pass[0] != '\0' && radio_name[0] != '\0') return;
    uint8_t rnd[12];
    if (radio_name[0] == '\0') {
        // These letters look the same in Russian and in Latin, and none of them like a digit.
        static constexpr char signs[] = "2345679ACEHKMPTX";
        security::fill_random(rnd, 4);
        for (size_t k = 0; k < 4; ++k) radio_name[k] = signs[rnd[k] % 16U];
    }
    if (net.pass[0] == '\0') {
        std::snprintf(net.ssid, sizeof(net.ssid), "CyberLink-%s", radio_name);
        // 32 symbols without look-alikes, 12 of them: 60 bits.
        static constexpr char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789-";
        security::fill_random(rnd, sizeof(rnd));
        for (size_t k = 0; k < sizeof(rnd); ++k) net.pass[k] = alphabet[rnd[k] % 32U];
    }
    save_net();
}

// What an armed latch gives on this board. A property of its resistors, not a secret.
void save_latch() {
    const int32_t mv = guard->latch_learned_mv();
    if (mv) nvs_save("sm_vault", "latch", &mv, sizeof(mv));
}

void load_latch() {
    int32_t mv = 0;
    if (nvs_load("sm_vault", "latch", &mv, sizeof(mv))) guard->learn_latch(mv);
}

void forget_people_locked() {
    nicks = {};
    friend_unsaved = false;
    search = {};
    call_in = {};
    call_out = call_refused = 0;
}

// The nick of the friend needs the open vault, as his key does.
void save_friend_locked() {
    if (!friend_unsaved || vault->state() != security::VaultState::Armed) return;
    friend_unsaved = false;
    save_sealed_locked("sm_peer", "nick", &nicks.peer, sizeof(nicks.peer));
}

// NVS only marks replaced values as deleted. Erasing the sectors removes the old wrapped key.
void wipe_flash() {
    const auto err = storage::erase_and_init();
    if (err != ESP_OK) {
        std::printf("NVS wipe/init failed: %s\n", esp_err_to_name(err));
        flash_wipe_requested = true;
        return;
    }
    save_vault_blob();
    save_net();
    save_latch();
}

// As on the first day: no codes, no keys, no known radio, a new password of the Wi-Fi. The number stays.
void factory_reset() {
    if (storage::erase_and_init() != ESP_OK) {
        flash_wipe_requested = true; // the radio task tries again
        return;
    }
    net = {};
    radio_name[0] = '\0';
    more = {};
    forget_people_locked();
    channel->set_callsign("");
    load_net();
}

// Remember the nominal bridge voltage so a restart during a sag cannot teach it a new normal.
void calibrate_bridge(int mv, float die_c, bool provisioning) {
    struct Reference { int mv; float die_c; } ref{};
    if (!provisioning && nvs_load("sm_vault", "bridge", &ref, sizeof(ref)) && ref.die_c >= -40 && ref.die_c <= 125 &&
        guard->calibrate(ref.mv, ref.die_c)) return;
    if (!guard->calibrate(mv, die_c) || !vault->blob().provisioned) return;
    ref = {mv, die_c};
    nvs_save("sm_vault", "bridge", &ref, sizeof(ref));
}

// Arms the latch and learns what it gives. A board without it has an open pin there: that pin does not come
// back to one steady voltage, so the latch stays unknown and never erases anything.
void arm_latch() {
    guard->hw_arm_cold_latch();
    int io0 = 0, first = 0, second = 0;
    float die_c = 25.0f;
    vTaskDelay(pdMS_TO_TICKS(400)); // 100 nF behind the resistors needs 40 ms to follow
    if (!guard->hw_read_mv(io0, first, die_c)) return;
    vTaskDelay(pdMS_TO_TICKS(100));
    if (!guard->hw_read_mv(io0, second, die_c)) return;
    if (std::abs(first - second) <= 50 && guard->learn_latch(second)) save_latch();
}

// After power-on: did the coin cell die as well while the radio was without power? One reading is not proof.
bool all_power_was_lost() {
    if (esp_reset_reason() != ESP_RST_POWERON) return false;
    for (int k = 0; k < 5; ++k) {
        if (k) vTaskDelay(pdMS_TO_TICKS(100));
        int io0 = 0, io1 = 0;
        float die_c = 25.0f;
        if (!guard->hw_read_mv(io0, io1, die_c) || !guard->latch_lost(io1)) return false;
    }
    return true;
}

void espnow_recv_cb(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    if (!info || !data || len <= 0 || !lock) return;
    const int8_t rssi = info->rx_ctrl ? static_cast<int8_t>(info->rx_ctrl->rssi) : -127;
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(10)) == pdTRUE) {
        if (espnow_rx_queue.size() < 16) {
            espnow_rx_queue.emplace_back(std::vector<uint8_t>(data, data + len), rssi);
        }
        xSemaphoreGive(lock);
    }
}

device_web::Callbacks make_web_callbacks();

bool sync_wifi_locked(bool want_ap, bool want_espnow) {
    if (espnow_tx.busy() && (!want_espnow || want_ap != wifi_ap_enabled)) return false;
    if (!want_ap && !want_espnow) {
        if (espnow_active) {
            esp_now_deinit();
            espnow_active = false;
            espnow_rx_queue.clear();
        }
        device_web::stop_server();
        if (wifi_started) {
            esp_wifi_stop();
            wifi_started = false;
        }
        if (wifi_inited) {
            esp_wifi_deinit();
            wifi_inited = false;
        }
        cur_wifi_mode = WIFI_MODE_NULL;
        wifi_ap_enabled = false;
        return true;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return false;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return false;

    if (!netif_sta) netif_sta = esp_netif_create_default_wifi_sta();
    if (want_ap && !netif_ap) netif_ap = esp_netif_create_default_wifi_ap();

    if (!wifi_inited) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        if (esp_wifi_init(&cfg) != ESP_OK) return false;
        if (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) return false;
        wifi_inited = true;
    }

    // Use APSTA whenever SoftAP is enabled so ESP-NOW can start/stop without dropping phone Wi-Fi.
    const wifi_mode_t target_mode = want_ap ? WIFI_MODE_APSTA : WIFI_MODE_STA;
    if (!wifi_started || cur_wifi_mode != target_mode) {
        if (espnow_active) {
            esp_now_deinit();
            espnow_active = false;
            espnow_rx_queue.clear();
        }
        if (wifi_started) {
            esp_wifi_stop();
            wifi_started = false;
        }
        if (esp_wifi_set_mode(target_mode) != ESP_OK) return false;
        if (want_ap) {
            wifi_config_t ap_cfg = {};
            std::strncpy(reinterpret_cast<char*>(ap_cfg.ap.ssid), net.ssid, sizeof(ap_cfg.ap.ssid) - 1);
            ap_cfg.ap.ssid_len = static_cast<uint8_t>(std::strlen(net.ssid));
            std::strncpy(reinterpret_cast<char*>(ap_cfg.ap.password), net.pass, sizeof(ap_cfg.ap.password) - 1);
            ap_cfg.ap.channel = 1;
            ap_cfg.ap.max_connection = 2;
            ap_cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
            if (esp_wifi_set_config(WIFI_IF_AP, &ap_cfg) != ESP_OK) return false;
        }
        if (esp_wifi_start() != ESP_OK) return false;
        wifi_started = true;
        cur_wifi_mode = target_mode;
    }

    // Clamp TX power to +2 dBm during pure proximity pairing; allow +15 dBm when SoftAP is active.
    esp_wifi_set_max_tx_power(want_ap ? 60 : 8);

    if (want_ap) {
        if (device_web::start_server(make_web_callbacks()) != ESP_OK) return false;
        wifi_ap_enabled = true;
    } else {
        device_web::stop_server();
        wifi_ap_enabled = false;
    }

    if (want_espnow && !espnow_active) {
        if (esp_now_init() != ESP_OK) return false;
        if (esp_now_register_send_cb([](const uint8_t*, esp_now_send_status_t) { espnow_tx.complete(); }) != ESP_OK) {
            esp_now_deinit();
            return false;
        }
        esp_now_register_recv_cb(espnow_recv_cb);
        esp_now_peer_info_t peer = {};
        std::memset(peer.peer_addr, 0xFF, 6);
        peer.channel = 0;
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = false;
        esp_now_add_peer(&peer);
        espnow_active = true;
    } else if (!want_espnow && espnow_active) {
        esp_now_deinit();
        espnow_active = false;
        espnow_rx_queue.clear();
    }
    return true;
}

void plan_wifi_locked(WifiJob job, uint32_t delay_ms) {
    wifi_job = job;
    wifi_job_at_ms = now_ms() + delay_ms;
}

void wake_screen_locked() {
    last_activity_ms = now_ms();
    if (!screen_on) display::set_backlight(true);
    screen_on = true;
}

void hide_qr_locked() {
    qr_shown_ms = 0;
    screen_qr_ready = false;
}

void show_qr_locked() {
    qr::Matrix code;
    if (!qr::encode(qr::wifi_login(net.ssid, net.pass), code)) return;
    screen_qr_matrix = code;
    screen_qr_ready = true;
    wake_screen_locked();
    qr_shown_ms = now_ms() | 1U;
    qr_request_ms = device_web::last_request_ms();
}

// Told again every few seconds: the pod may be restarted.
void send_address_locked() {
    if (to_pod(hal->build_pod_address(mesh_address, net.hop_limit()))) address_told = true; // not before the pod has introduced itself
}

// A radio without a number draws an address after every start and erase, from the half that no number reaches. The
// others say such a one first too: a pod forgets the friend of before only when its own address changes.
void draw_address_locked() {
    uint8_t rnd[2];
    security::fill_random(rnd, sizeof(rnd));
    mesh_address = static_cast<uint16_t>(0x8000 | rnd[0] | (rnd[1] << 8));
    address_told = false;
    send_address_locked();
    if (!radio_number) return;
    mesh_address = radio_number;
    send_address_locked();
}

void clear_channel_locked() {
    activity = {};
    path_hops = 0;
    range = chat::RangeAgreement(net.range_far != 0);
    channel->clear();
    draw_address_locked();
    acks->clear();
    words->reset();
    pending_text.clear();
    unread_packet.clear();
    peer_fp.clear();
}

void stop_proximity_espnow_locked() {
    if (espnow_tx.busy()) {
        espnow_stop_at_ms = now_ms() + 100;
        return;
    }
    espnow_stop_at_ms = 0;
    sync_wifi_locked(wifi_ap_enabled, false);
}

void send_pair_packets(const std::vector<std::vector<uint8_t>>& pkts, bool via_espnow) {
    static const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    for (const auto& p : pkts) {
        if (via_espnow && espnow_active) {
            espnow_tx.submit([&]() { return esp_now_send(bcast, p.data(), p.size()) == ESP_OK; });
        } else {
            on_air_locked(radio_hal::EnvelopeKind::PairPacket, p);
        }
    }
}

peripherals::UiContext current_ui_context_locked() {
    peripherals::UiContext ctx;
    ctx.vault_state = vault->state();
    ctx.waiting_sas = (pairing->state() == security::PairState::WaitSasConfirm);
    ctx.mitm = pair_state_locked() == security::PairState::MitmDetected;
    ctx.e2ee_active = offline.show_channel(channel->active());
    ctx.sos = sos.active;
    const bool open = vault_open();
    if (open) ctx.group = group.active() ? group.title() : "";
    if (open && ui->wants_texts()) ctx.read_total = texts_locked();
    ctx.pages_of = pages_at_locked;
    if (open && group_asked) ctx.invite = group_invite.keys.name[chat::Group::most];
    ctx.call = open && !call_in.nick.empty();
    if (open) ctx.find = search.state;
    ctx.find_number = std::to_string(search.number);
    ctx.nick = nicks.mine;
    ctx.now_ms = now_ms();
    return ctx;
}

void ask_power_locked();

void forget_group_locked();
void shred_group_locked();
void open_group_locked();

void perform_zeroize(const char* reason) {
    uint8_t noise[32];
    security::fill_random(noise, sizeof(noise));
    sos = {};
    vault->zeroize(noise);
    more = {};
    forget_people_locked();
    channel->set_callsign("");
    wipe_flash(); // before anything that can wait
    history.remove();
    device_web::end_session();
    offline = {};
    resume->clear();
    clear_channel_locked();
    pairing->reset();
    web_msgs.clear();
    old_text = {};
    new_texts = 0;
    forget_group_locked();
    group_left = {};
    security::secure_zero(peer_pair.data(), peer_pair.size());
    peer_pair_known = false;
    pending.active = false;
    pending_text.clear();
    pending_wire.clear();
    unread_packet.clear();
    words->reset();
    hide_qr_locked();
    screen_zeroize_reason = reason ? reason : "";
    screen_incoming_sos = false;
    screen_incoming_sos_text.clear();
    screen_locked_new_msg = false;
    screen_power_warn.clear();
    clear_screen_notice_locked();
    plan_wifi_locked(WifiJob::Off, 500); // lets the phone get its reply
    wake_screen_locked();
    last_tamper_status = std::string("ZEROIZE: ") + reason;
    alerts->trigger(peripherals::AlertKind::TamperAlarm);
    std::printf("\n!!! ZEROIZE EXECUTED (%s) !!!\n> ", reason);
    std::fflush(stdout);
    ask_power_locked();
}

// The rotary encoder enters exactly four digits: a longer PIN could not be typed after a reboot.
bool four_digits(const std::string& pin) {
    return pin.size() == 4 && pin.find_first_not_of("0123456789") == std::string::npos;
}

// Tells the letters of a creator from those of the radio itself, sent back by somebody.
uint8_t mark_of(const security::Key32& pub) {
    return static_cast<uint8_t>(std::strtoul(security::key_fingerprint(pub).substr(0, 2).c_str(), nullptr, 16) & 0x7FU);
}

uint8_t own_mark_locked() {
    security::Key32 priv{}, pub{};
    const bool ok = vault->derive_identity_x25519(priv, pub);
    security::secure_zero(priv.data(), priv.size());
    return ok ? mark_of(pub) : 0;
}

void configure_resume_locked(const security::Key32& peer) {
    security::Key32 priv{}, pub{};
    if (!vault->derive_identity_x25519(priv, pub)) return;
    resume->configure(priv, peer);
    self_id = security::side_of(pub, peer);
    peer_id = 3 - self_id;
    peer_mark = mark_of(peer);
    resume_peer_fp = security::key_fingerprint(peer);
    peer_pair = chat::Group::pair_key(priv, peer);
    peer_pair_known = true;
    security::secure_zero(priv.data(), priv.size());
}

// Without this our own pod would send the packet on as if it were for somebody else.
void taken_locked(const radio_hal::OpaquePacket& packet) {
    to_pod(hal->build_pod_taken(packet));
}

void from_friend_locked(const radio_hal::OpaquePacket& packet) {
    taken_locked(packet);
    path_hops = hal->caps().hops;
}

void begin_resume_locked() {
    uint8_t ent[32];
    security::fill_random(ent, sizeof(ent));
    resume->begin(ent);
    security::secure_zero(ent, sizeof(ent));
}

bool do_resume_locked(std::string& reply_out) {
    if (!(offline.enabled ? offline.saved_peer : resume->configured())) {
        reply_out = "Нет сохранённой рации: выполните сопряжение";
        return false;
    }
    if (offline.enabled) offline.resuming = true;
    else begin_resume_locked();
    resume_started_ms = resume_next_ms = now_ms();
    resume_tries = 0;
    reply_out = "Восстанавливаю связь";
    return true;
}

void begin_talk_locked(const std::string& fingerprint) {
    if (pending.active) { // encrypted with the old keys, the other radio cannot read it any more
        pending.active = false;
        mark_web_msg_status_locked(pending_msg_id, "tx_fail");
    }
    acks->clear();
    words->reset();
    unread_packet.clear();
    activity = {};
    range = chat::RangeAgreement(net.range_far != 0);
    ++session_no;
    peer_fp = fingerprint;
    nicks.again(now_ms());
}

// After a restart the talk goes on with the keys from the card, the other radio need not be near.
bool restore_keys_locked() {
    security::Key32 master{};
    KeptKeys kept;
    security::RatchetChannel::Mark mark;
    const bool ok = history.ready() && nvs_load("sm_sess", "mark", &mark, sizeof(mark)) && vault->derive_history_key(master) &&
                    history.read_keys(master, kept) && kept.version == 1 && channel->load(kept.channel, mark);
    security::secure_zero(master.data(), master.size());
    if (ok) {
        begin_talk_locked(resume_peer_fp);
        words->restart(kept.words);
        key_age = {kept.run_s, kept.born_min, esp_timer_get_time()};
        keys_restored = true;
        set_screen_notice_locked("Ключи с карты, связь готова", screen::Tone::Good, 4000);
    }
    security::secure_zero(&kept, sizeof(kept));
    return ok;
}

void activate_channel_locked(security::SessionKeys& keys, const std::string& fingerprint) {
    begin_talk_locked(fingerprint);
    channel->activate(keys);
    security::secure_zero(&keys, sizeof(keys));
    key_age = {0, minutes_now(), esp_timer_get_time()};
    keys_restored = false;
    set_screen_notice_locked("Связь готова", screen::Tone::Good, 3000);
    alerts->trigger(peripherals::AlertKind::SasConfirmed);
}

// Call on a timer. Two radios that got out of step meet again when one starts with a new key.
void tick_resume_locked(uint32_t now) {
    if (offline.enabled) {
        if (offline.resuming && now - resume_started_ms >= 600000) {
            offline.resuming = false;
        }
        return;
    }
    if (!resume->running() || static_cast<int32_t>(now - resume_next_ms) < 0) return;
    if (now - resume_started_ms >= 600000) {
        resume->stop();
        return;
    }
    if (++resume_tries % 4 == 0) begin_resume_locked();
    on_air_locked(radio_hal::EnvelopeKind::PairPacket, resume->packet());
    resume_next_ms = now + (3000U << std::min(resume_tries / 2U, 4U)) + dice() * 8U;
}

// The old keys work on until the other radio is near. The shorter period of the two radios counts.
void rotate_keys_locked(uint32_t now) {
    const bool pairing_now = pairing->state() != security::PairState::Idle && !pair_done;
    if (!channel->active() || !resume->configured() || resume->running() || pending.active || pairing_now ||
        key_age_s() < more.key_days * 86400U || (rotate_tried_ms != 0 && now - rotate_tried_ms < 3600000U)) return;
    rotate_tried_ms = now | 1U;
    std::string reply;
    do_resume_locked(reply);
    set_screen_notice_locked("Пора менять ключи, ищу рацию", screen::Tone::Warn, 0);
}

void on_resume_packet_locked(const radio_hal::OpaquePacket& packet) {
    const bool was_running = resume->running();
    uint8_t ent[32];
    security::fill_random(ent, sizeof(ent));
    const auto reply = resume->on_packet(packet.bytes, ent);
    if (!reply.empty()) {
        from_friend_locked(packet);
        on_air_locked(radio_hal::EnvelopeKind::PairPacket, reply);
    }
    security::secure_zero(ent, sizeof(ent));
    const uint32_t now = now_ms();
    if (resume->running() && !was_running) {
        resume_started_ms = now;
        resume_tries = 0;
    }
    if (resume->running()) resume_next_ms = now + 4000;
    security::SessionKeys keys{};
    if (resume->take_keys(keys)) {
        activate_channel_locked(keys, resume_peer_fp);
        set_screen_notice_locked("Связь восстановлена", screen::Tone::Good, 4000);
    }
}

bool do_provision_locked(const std::string& p1, const std::string& p2, std::string& reply_out) {
    if (vault->state() != security::VaultState::Uninitialized &&
        vault->state() != security::VaultState::Zeroized) {
        reply_out = "Ключи уже созданы: сначала удалите их";
        return false;
    }
    if (!four_digits(p1) || !four_digits(p2)) {
        reply_out = "PIN: ровно 4 цифры";
        return false;
    }
    uint8_t ent[64];
    security::fill_random(ent, sizeof(ent));
    const bool ok = vault->provision(p1, p2, ent);
    security::secure_zero(ent, sizeof(ent));
    if (!ok) {
        reply_out = "PIN >= 4 цифр и не равны";
        return false;
    }
    save_vault_blob();
    history.belongs_to(vault->blob().salt);
    open_history_locked();
    resume->clear();
    arm_latch();
    int io0 = 0, io1 = 0;
    float t = 25.0f;
    if (guard->hw_read_mv(io0, io1, t)) calibrate_bridge(io0, t, true);
    alerts->trigger(peripherals::AlertKind::PodReady);
    reply_out = "Хранилище создано и кокон взведён";
    return true;
}

bool do_unlock_locked(const std::string& pin, std::string& reply_out) {
    uint8_t noise[32];
    security::fill_random(noise, sizeof(noise));
    const auto st = vault->unlock(pin, noise, save_vault_blob);
    save_vault_blob();
    const bool opened = vault->last_pin_ok();
    if (opened && st == security::VaultState::DecoyMode && !offline.enabled) {
        uint8_t sealed_peer[4 + 32 + 16];
        offline.enter(channel->active(), nvs_load("sm_peer", "key", sealed_peer, sizeof(sealed_peer)), pairing->state());
        flash_wipe_requested = true;
        resume->clear();
        pairing->reset();
        if (espnow_active) stop_proximity_espnow_locked();
        channel->clear();
        draw_address_locked();
        acks->clear();
        words->reset();
        unread_packet.clear();
        pending.active = false;
        pending_wire.clear();
        pending_text.clear();
        web_msgs.clear();
        old_text = {};
        new_texts = 0;
        history.remove();
        shred_group_locked();
    }
    if (opened) open_history_locked();
    if (opened && (st == security::VaultState::Armed || offline.enabled)) {
        alerts->trigger(peripherals::AlertKind::PodReady);
        security::Key32 peer{};
        if (offline.enabled && !offline.had_channel && offline.saved_peer) do_resume_locked(reply_out);
        if (st == security::VaultState::Armed && !resume->configured() && load_sealed_locked("sm_peer", "key", peer.data(), peer.size())) {
            configure_resume_locked(peer);
            chat::Nicks::Friend known;
            if (!friend_unsaved && load_sealed_locked("sm_peer", "nick", &known, sizeof(known))) nicks.peer = known;
            if (!channel->active() && !restore_keys_locked()) do_resume_locked(reply_out);
        }
        if (st == security::VaultState::Armed) open_group_locked();
        save_friend_locked();
        reply_out = "Хранилище открыто (ARMED)";
        return true;
    }
    if (st == security::VaultState::Zeroized) {
        perform_zeroize("PIN_LOCKOUT");
        reply_out = "Превышен лимит PIN: ключи стёрты";
        return false;
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "Неверный PIN (%u/%d)",
                  static_cast<unsigned>(vault->failed_attempts()), security::max_pin_attempts);
    reply_out = buf;
    return false;
}

// Keys stay in SRAM so messages still arrive, but nobody can read or send without the PIN.
bool do_lock_locked(std::string& reply_out) {
    if (history.ready()) open_history_locked(); // the key of the entries so far leaves the memory
    vault->lock();
    offline.resuming = false;
    resume->clear();
    device_web::end_session();
    hide_qr_locked();
    if (vault->state() != security::VaultState::Locked) {
        reply_out = "Блокировать нечего: ключи не созданы";
        return false;
    }
    screen_locked_new_msg = false;
    clear_screen_notice_locked();
    reply_out = "Рация заблокирована";
    return true;
}

bool begin_pairing_locked(security::PairingMedium medium, std::string& reply_out) {
    if (vault->state() != security::VaultState::Armed && vault->state() != security::VaultState::DecoyMode) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (offline.enabled) {
        offline.begin_pair();
    } else {
        security::Key32 priv{}, pub{};
        if (!vault->derive_identity_x25519(priv, pub)) {
            reply_out = "Ошибка ключа идентичности";
            return false;
        }
        uint8_t ent[48];
        security::fill_random(ent, sizeof(ent));
        const bool use_espnow = (medium == security::PairingMedium::ProximityEspNow);
        if (use_espnow && !sync_wifi_locked(wifi_ap_enabled, true)) {
            std::printf("(ESP-NOW unavailable; falling back to Radio Pod)\n");
            medium = security::PairingMedium::RadioPod;
        }
        const size_t mtu = (medium == security::PairingMedium::ProximityEspNow) ? 200 : hal->effective_mtu();
        const auto pkts = pairing->start(medium, priv, ent, mtu);
        security::secure_zero(priv.data(), priv.size());
        security::secure_zero(ent, sizeof(ent));
        send_pair_packets(pkts, medium == security::PairingMedium::ProximityEspNow);
    }
    last_pair_retry_ms = now_ms();
    pair_active_ms = last_pair_retry_ms;
    espnow_stop_at_ms = 0;
    pair_done = false;
    resume->stop();
    alerts->trigger(peripherals::AlertKind::PairStart);
    const bool prox = (medium == security::PairingMedium::ProximityEspNow);
    reply_out = prox ? "Спаривание 2.4 ГГц запущено" : "Спаривание 433 МГц запущено";
    return true;
}

void handle_pair_progress_locked(const std::vector<std::vector<uint8_t>>& replies, bool via_espnow) {
    if (!replies.empty()) send_pair_packets(replies, via_espnow);
    const auto st = pairing->state();
    if (st == security::PairState::MitmDetected) {
        stop_proximity_espnow_locked();
        alerts->trigger(peripherals::AlertKind::TamperAlarm);
        std::printf("\n!!! MITM DETECTED during key exchange !!!\n> ");
        std::fflush(stdout);
    } else if (st == security::PairState::WaitSasConfirm) {
        const std::string sas = pairing->sas_string();
        std::printf("\n>>> VERIFY 6-DIGIT SAS: %s (press EC11 OK or /sas) <<<\n> ", sas.c_str());
        std::fflush(stdout);
    } else if (st == security::PairState::Established && !pair_done) {
        // Once per pairing: a late packet must not restart the message counters.
        security::SessionKeys sk{};
        if (pairing->export_session_keys(sk)) {
            pair_done = true;
            activate_channel_locked(sk, pairing->peer_fingerprint());
            security::Key32 peer{};
            if (pairing->peer_static(peer)) {
                security::Key32 before{};
                if (!load_sealed_locked("sm_peer", "key", before.data(), before.size()) || before != peer) {
                    nicks.peer = {}; // somebody else
                    friend_unsaved = true;
                    save_friend_locked();
                }
                save_sealed_locked("sm_peer", "key", peer.data(), peer.size());
                configure_resume_locked(peer);
            }
            // The other radio may still miss our confirmation and ask for it again.
            if (espnow_active) espnow_stop_at_ms = now_ms() + 10000;
            std::printf("\n>>> SECURE SESSION ACTIVE (AES-256-CCM + HKDF Ratchet) <<<\n> ");
            std::fflush(stdout);
        }
    }
}

bool do_sas_locked(bool confirm, std::string& reply_out) {
    const auto step = pair_state_locked();
    const bool cancellable = step != security::PairState::Idle && step != security::PairState::Established;
    if (confirm ? step != security::PairState::WaitSasConfirm : !cancellable) {
        reply_out = "Нет активной сверки SAS";
        return false;
    }
    if (!confirm) {
        pairing->reset();
        offline.pair = security::PairState::Idle;
        stop_proximity_espnow_locked();
        set_screen_notice_locked("Спаривание отменено", screen::Tone::Warn, 5000);
        reply_out = "Спаривание отменено";
        return true;
    }
    const auto pkts = pairing->confirm_sas();
    pair_active_ms = now_ms();
    handle_pair_progress_locked(pkts, espnow_active);
    reply_out = "SAS подтверждён";
    return true;
}

// The random part keeps two radios that sent at the same moment from colliding on every retry.
uint32_t next_ack_timeout_ms() {
    // The way may have become longer than last time: every new attempt allows one more radio on it.
    const unsigned retries = pending.active ? static_cast<unsigned>(pending.attempts) - 1U : 0U;
    const unsigned hops = hal->caps().mesh() ? std::min<unsigned>(path_hops + retries, net.hop_limit()) : 0U;
    // In a crowded air a hasty retry only makes it worse.
    const unsigned load = hal->caps().load;
    return hal->recommended_ack_timeout_ms(hops) + load * 800U + dice() * 6U * (1U + load);
}

// Shortens, encrypts and sends the text. `plain` leaves it as it is, and so does the callsign mode: there anybody
// must be able to read it.
bool transmit_text_locked(uint16_t id, const std::string& text, bool plain) {
    std::vector<uint8_t> enc;
    plain = plain || open_air();
    if (plain) words->skip();
    if (!channel->encrypt_message(id, plain ? text : words->send(text, channel->tx_counter()), enc)) return false;
    return hal->encode_tx({radio_hal::EnvelopeKind::SecureData, self_id, enc}, pending_wire) && to_pod(pending_wire);
}

// The other radio could not resolve a word of our message: send the same message again, first without
// references and then without any coding.
void resend_text_locked(uint16_t id) {
    if (!pending.active || id != pending_msg_id || pending_asked >= 2) return;
    if (transmit_text_locked(id, pending_text, ++pending_asked == 2)) pending.start(now_ms(), next_ack_timeout_ms());
}

void ask_again_locked(uint16_t id) {
    std::vector<uint8_t> enc;
    if (channel->encrypt_message(0, words->request(id), enc)) on_air_locked(radio_hal::EnvelopeKind::SecureData, enc);
}

bool do_send_text_locked(const std::string& text, std::string& reply_out) {
    if (vault->state() == security::VaultState::Locked) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    const bool talking = offline.show_channel(channel->active());
    if (!talking && (offline.enabled ? offline.saved_peer : resume->configured())) {
        if (!(offline.enabled ? offline.resuming : resume->running())) do_resume_locked(reply_out);
        reply_out = "Ищу вторую рацию, подождите";
        return false;
    }
    if (!talking) {
        reply_out = "Нет E2EE сессии: сначала спарьте";
        return false;
    }
    if (pending.active || group_text.pending.active) {
        reply_out = "Ждём ACK на прошлое сообщение";
        return false;
    }
    if (!chat::valid_text(text)) {
        reply_out = "Недопустимый UTF-8 или длина";
        return false;
    }
    const uint16_t mid = next_msg_id++;
    pending_wire.clear();
    if (!offline.enabled && !transmit_text_locked(mid, text, false)) {
        reply_out = "Радиомодуль не принял сообщение";
        return false;
    }
    pending_text = text;
    pending_asked = 0;
    pending_msg_id = mid;
    pending.start(now_ms(), next_ack_timeout_ms());
    push_web_msg_locked(mid, text, "tx_wait", open_air());
    reply_out = "Передано в эфир #" + std::to_string(mid);
    return true;
}

// ---------------------------------------------------------------- group, see group.h
// Everybody can see the back of the radio: behind the PIN it shows only the battery.
void tell_rear_locked(uint32_t now) {
    const bool open = vault_open();
    const auto& bat = battery->last();
    const std::array<uint8_t, 3> state = {bat.present ? bat.percent : uint8_t{255},
                                          open ? static_cast<uint8_t>(pending.active || group_text.pending.active) : uint8_t{255},
                                          open ? new_texts : uint8_t{255}};
    if (state == rear_shown && now - rear_ms < 5000) return;
    if (!to_pod(hal->build_pod_rear(state[0], state[1], state[2]))) return;
    rear_shown = state;
    rear_ms = now;
}

bool save_group_left_locked() {
    if (offline.enabled) return true;
    group_left.add(group.keys());
    return nvs_save("sm_group", "left", &group_left, sizeof(group_left));
}

bool store_group_count() { return offline.enabled || nvs_save("sm_group", "count", &group.count(), sizeof(group.count())); }

// The keys need the open vault. A locked radio only notes that they have changed.
bool save_group_locked() {
    if (offline.enabled) return true;
    group_unsaved = true;
    if (vault->state() != security::VaultState::Armed) return false;
    group_unsaved = !(group.active() ? save_sealed_locked("sm_group", "keys", &group.keys(), sizeof(chat::Group::Keys))
                                     : nvs_drop("sm_group", "keys") && nvs_drop("sm_group", "count"));
    return !group_unsaved;
}

void load_group_locked() {
    chat::Group::Count count;
    if (!nvs_load("sm_group", "count", &count, sizeof(count))) count = {};
    if (!nvs_load("sm_group", "left", &group_left, sizeof(group_left))) group_left = {};
    chat::Group::Keys keys;
    if (!load_sealed_locked("sm_group", "keys", &keys, sizeof(keys))) return;
    group.load(keys, count);
    group_since = esp_timer_get_time();
    security::secure_zero(&keys, sizeof(keys));
}

uint32_t group_age_s() { return age_s(group.keys().run_s, group_since, group.keys().born_min); }

void forget_group_locked() {
    group.clear();
    group_asked = false;
    security::secure_zero(&group_invite, sizeof(group_invite));
    group_invite = {};
    group_letter.clear();
    group_gone = 0;
    group_unsaved = false;
    group_text = {};
    group_answers.clear();
    for (auto& t : group_told) t = {};
    std::fill(std::begin(group_heard_ms), std::end(group_heard_ms), 0U);
    to_group = false;
}

// The state of our last text in the list that the phone reads.
void mark_group_text_locked(const char* status) {
    for (auto it = web_msgs.rbegin(); it != web_msgs.rend(); ++it) {
        if (!it->group || it->id != group_text.id || !it->who.empty() || it->status == "rx") continue;
        it->got = static_cast<uint8_t>(it->of - __builtin_popcount(group_text.waiting));
        it->status = status;
        it->saved = false;
        return;
    }
}

// No more repeats: the time is up, or there is a new key and nobody could read them.
void end_group_text_locked() {
    group_text.pending.active = false;
    const int got = group_text.of - __builtin_popcount(group_text.waiting);
    mark_group_text_locked(got > 0 ? "tx_part" : "tx_fail");
    if (vault->state() == security::VaultState::Locked) return;
    const std::string said = got > 0 ? "Группа: дошло " + std::to_string(got) + " из " + std::to_string(group_text.of) : "Группе не доставлено";
    set_screen_notice_locked(said, screen::Tone::Bad, 6000);
}

// The numbers begin again with every key: what is known about the old ones must not count for the new ones.
void begin_group_key_locked() {
    if (group_text.pending.active) end_group_text_locked();
    for (auto& t : group_told) t = {};
    group_answers.clear();
    group_have = {};
    group_since = esp_timer_get_time();
}

// The members get the new key one after another; whoever keeps silent is asked again later and later.
void begin_group_offers_locked() {
    begin_group_key_locked();
    group_offers = 0;
    group_offer_ms = now_ms() + 300;
}

bool send_group_wire_locked(const std::vector<uint8_t>& bytes, std::vector<uint8_t>* keep = nullptr) {
    std::vector<uint8_t> wire;
    if (offline.enabled) return true;
    if (bytes.empty() || !hal->encode_tx({radio_hal::EnvelopeKind::Group, self_id, bytes}, wire)) return false;
    radio->send_raw(wire.data(), wire.size());
    if (keep) *keep = std::move(wire);
    return true;
}

bool send_group_packet_locked(chat::Group::Type type, const std::vector<uint8_t>& body, std::vector<uint8_t>* keep = nullptr) {
    std::vector<uint8_t> bytes;
    return group.seal(type, body, more.callsign, store_group_count, bytes) && send_group_wire_locked(bytes, keep);
}

// An older pod would send the packets to the radio of the pair only.
bool pod_takes_group(std::string& reply_out) {
    if (!hal->caps().discovered || hal->caps().groups) return true;
    reply_out = "Радиомодуль старый: групп не знает";
    return false;
}

uint32_t group_timeout_ms() {
    const unsigned members = static_cast<unsigned>(__builtin_popcount(group.others()));
    return hal->recommended_ack_timeout_ms(std::min<unsigned>(group_hops, net.hop_limit())) + members * 450U + dice() * 6U;
}

bool do_send_group_locked(const std::string& text, std::string& reply_out) {
    if (vault->state() == security::VaultState::Locked) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (!group.active() || group.others() == 0) {
        reply_out = group.active() ? "В группе пока никого: пригласите рацию" : "Группы нет: создайте её с телефона";
        return false;
    }
    if (range.far()) {
        reply_out = "Группа: только на обычной дальности";
        return false;
    }
    if (!pod_takes_group(reply_out)) return false;
    if (pending.active || group_text.pending.active) {
        reply_out = "Ждём ACK на прошлое сообщение";
        return false;
    }
    if (!chat::valid_text(text)) {
        reply_out = "Недопустимый UTF-8 или длина";
        return false;
    }
    const uint32_t number = group.count().tx;
    if (!send_group_packet_locked(chat::Group::Message, chat::Group::body_of(text, open_air()), &group_text.wire)) {
        reply_out = "Радиомодуль не принял сообщение";
        return false;
    }
    group_text.id = next_msg_id++;
    group_text.number = number;
    group_text.epoch = group.keys().epoch;
    group_text.waiting = group.others();
    group_text.of = static_cast<uint8_t>(__builtin_popcount(group_text.waiting));
    group_text.pending.start(now_ms(), group_timeout_ms());
    chat::ChatEntry entry{group_text.id, text, "tx_wait"};
    entry.group = true;
    entry.open = open_air();
    entry.of = group_text.of;
    entry.at_ms = now_ms();
    add_text_locked(std::move(entry));
    reply_out = "Передано в эфир #" + std::to_string(group_text.id);
    return true;
}

bool do_group_create_locked(const std::string& title, const std::string& me, std::string& reply_out) {
    if (!vault_open()) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (!pod_takes_group(reply_out)) return false;
    if (group.active()) {
        reply_out = "Рация уже в группе: сначала выйдите из неё";
        return false;
    }
    if (!chat::Group::valid_name(title) || !chat::Group::valid_name(me)) {
        reply_out = "Имена группы и ваше: до 8 русских букв";
        return false;
    }
    group.create(title, me, minutes_now());
    group_asked = false;
    begin_group_offers_locked();
    if (!save_group_locked()) {
        group.clear();
        reply_out = "Память рации не записалась";
        return false;
    }
    reply_out = "Группа создана: сопрягитесь с рацией и пригласите её";
    return true;
}

// Only the radio of the present pair: its key has been compared by two people.
bool do_group_invite_locked(const std::string& who, std::string& reply_out) {
    if (!vault_open()) { // the USB port is open to everybody
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (!group.leader()) {
        reply_out = group.active() ? "Приглашает только создатель группы" : "Сначала создайте группу";
        return false;
    }
    if (open_air()) {
        reply_out = "Сначала выключите режим позывного: ключ нельзя передать открыто";
        return false;
    }
    if (pairing->state() != security::PairState::Idle && !pair_done) { // the key would go to the radio before
        reply_out = "Сначала закончите сопряжение";
        return false;
    }
    if (!offline.show_channel(channel->active()) || (!offline.enabled && !peer_pair_known)) {
        reply_out = "Сначала сопрягитесь с этой рацией";
        return false;
    }
    if (!chat::Group::valid_name(who)) {
        reply_out = "Имя: до 8 русских букв";
        return false;
    }
    security::Key32 pair = peer_pair;
    if (offline.enabled) security::fill_random(pair.data(), pair.size());
    const int place = group.invite(pair, who, minutes_now());
    security::secure_zero(pair.data(), pair.size());
    if (place < 0) {
        reply_out = "Эта рация уже в группе, или в ней 8 раций";
        return false;
    }
    begin_group_offers_locked();
    save_group_locked();
    reply_out = "Приглашение отправлено: подтвердите его на второй рации";
    return true;
}

bool do_group_remove_locked(unsigned member, std::string& reply_out) {
    if (open_air()) {
        reply_out = "Сначала выключите режим позывного: ключ нельзя передать открыто";
        return false;
    }
    const std::string who = member < chat::Group::most ? group.name(member) : "";
    if (!group.remove(member, minutes_now())) {
        reply_out = "Исключает только создатель группы";
        return false;
    }
    begin_group_offers_locked();
    save_group_locked();
    reply_out = who + " больше не в группе, у остальных новый ключ";
    return true;
}

bool do_group_leave_locked(std::string& reply_out) {
    if (!group.active()) {
        reply_out = "Группы нет";
        return false;
    }
    if (!vault_open()) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (!save_group_left_locked()) {
        reply_out = "Память рации не записалась";
        return false;
    }
    // Three times, nobody confirms it. If all are lost, the creator can still remove us.
    if (!group.leader()) for (int k = 0; k < 3; ++k) send_group_packet_locked(chat::Group::Leave, {0});
    forget_group_locked();
    save_group_locked();
    reply_out = "Вы вышли из группы, ключ удалён";
    return true;
}

bool do_group_answer_locked(bool yes, std::string& reply_out) {
    if (!group_asked || !vault_open()) {
        reply_out = "Приглашения нет";
        return false;
    }
    group_asked = false;
    if (!yes) {
        reply_out = "Приглашение отклонено";
        return true;
    }
    if (!pod_takes_group(reply_out)) {
        group_asked = true;
        return false;
    }
    group.take(group_invite, minutes_now());
    begin_group_key_locked();
    if (!save_group_locked()) {
        group.clear();
        reply_out = "Память рации не записалась";
        return false;
    }
    group_answers.push_back({chat::Group::have_key, group.keys().epoch, now_ms() + 200});
    set_screen_notice_locked("Вы в группе " + std::string(group.title()), screen::Tone::Good, 4000);
    reply_out = "Вы вступили в группу"; // the console prints it, so without the name
    return true;
}

// The same words from the phone and from the console.
bool do_group_locked(const std::string& what, const std::string& name, const std::string& me, std::string& reply) {
    if (what == "create") return do_group_create_locked(name, me, reply);
    if (what == "invite") return do_group_invite_locked(name, reply);
    if (what == "leave") return do_group_leave_locked(reply);
    if (what == "accept" || what == "decline") return do_group_answer_locked(what == "accept", reply);
    if (what == "send") return do_send_group_locked(name, reply);
    reply = "Неизвестное действие";
    return false;
}

// A new key: from the creator of our group, or an invitation from the radio of the pair.
void on_group_offer_locked(const std::vector<uint8_t>& bytes) {
    if (offline.enabled || group.leader()) return;
    chat::Group::Offer offer;
    if (group.active()) {
        if (!chat::Group::read_offer(group.keys().pair[0], bytes, offer) || !group.same_group(offer)) return;
        if (vault->state() != security::VaultState::Armed) { // the flash cannot be written now, so the old key stays
            group_letter = bytes;
            return;
        }
        if (offer.keys.epoch > group.keys().epoch) {
            group.take(offer, minutes_now());
            begin_group_key_locked();
            save_group_locked();
            set_screen_notice_locked("В группе новый ключ", screen::Tone::Info, 4000);
        }
        const uint32_t now = now_ms();
        if (offer.keys.epoch == group.keys().epoch && !group_unsaved && now - group_have.last >= group_have.gap &&
            std::none_of(group_answers.begin(), group_answers.end(), [](const auto& a) { return a.to == chat::Group::have_key; })) {
            group_have = {now, std::clamp<uint32_t>(group_have.gap * 2U, 1000U, 240000U)};
            group_answers.push_back({chat::Group::have_key, group.keys().epoch, now + 200});
        }
        return;
    }
    if (vault->state() != security::VaultState::Armed || !peer_pair_known ||
        !chat::Group::read_offer(peer_pair, bytes, offer) || offer.mark != peer_mark || group_left.knows(offer.keys)) return;
    if (offer.keys.id == group_invite.keys.id && offer.keys.epoch <= group_invite.keys.epoch && !group_asked) return; // answered already
    const bool news = !group_asked;
    group_invite = offer;
    group_asked = true;
    if (news) {
        alerts->trigger(peripherals::AlertKind::MsgReceived);
        wake_screen_locked();
    }
}

void on_group_packet_locked(const std::vector<uint8_t>& bytes, uint32_t now) {
    if (bytes.empty()) return;
    if (bytes[0] == chat::Group::NewKey) return on_group_offer_locked(bytes);
    chat::Group::Packet p;
    if (offline.enabled || !group.open(bytes, p)) return;
    const bool hidden = vault->state() == security::VaultState::Locked, present = p.epoch == group.keys().epoch;
    std::string text;
    const bool fresh = p.type == chat::Group::Message && !p.repeated && chat::Group::text_of(p.body, text);
    if (fresh) { // the power may go at the next moment, and a counted number never comes again
        chat::ChatEntry entry{static_cast<uint16_t>(p.number), text, "rx"};
        entry.group = true;
        entry.open = p.open;
        entry.who = group.name(p.from);
        if (new_texts < 100) ++new_texts;
        entry.at_ms = now;
        entry.hops = static_cast<uint8_t>(hal->caps().hops);
        add_text_locked(std::move(entry));
        flush_card_locked();
    }
    if (!p.repeated && !store_group_count()) return; // after a restart it would look new
    if (!p.repeated && present) { // a stranger can only repeat, also what we have missed under an older key
        group_heard_ms[p.from] = now | 1U;
        group_hops = hal->caps().hops;
    }
    if (p.type == chat::Group::Message) {
        auto told = std::find_if(std::begin(group_told), std::end(group_told),
                                 [&](const auto& t) { return t.left && t.from == p.from && t.number == p.number; });
        if (p.repeated && (told == std::end(group_told) || --told->left == 0)) return;
        if (!p.repeated && !fresh) return;
        if (!p.repeated && present) { // our answer to a number of the key before would be taken for one of the present key
            group_told[group_told_at] = {p.from, p.number, 4, static_cast<uint8_t>(1U << group.keys().self)};
            group_told_at = static_cast<uint8_t>((group_told_at + 1U) % 4U);
        }
        // One after another: the answer and the pods that send it on need a quarter of a second.
        const unsigned before = static_cast<unsigned>(__builtin_popcount(group.others() & ~(1U << p.from) & ((1U << group.keys().self) - 1U)));
        if (present) group_answers.push_back({p.from, p.number, now + 60U + before * 250U + dice() % 100U});
        if (p.repeated) return;
        const std::string who = group.name(p.from);
        if (hidden) screen_locked_new_msg = true;
        std::printf("\n[Group %s #%lu] %s\n> ", hidden || !console_shows_secrets ? "" : who.c_str(), static_cast<unsigned long>(p.number),
                    hidden || !console_shows_secrets ? "(текст скрыт)" : text.c_str());
        std::fflush(stdout);
        alerts->trigger(peripherals::AlertKind::MsgReceived);
        wake_screen_locked();
    } else if (p.type == chat::Group::Have && !p.repeated && p.body.size() == 6) {
        const uint32_t number = p.body[1] | p.body[2] << 8 | p.body[3] << 16 | static_cast<uint32_t>(p.body[4]) << 24;
        if (p.body[0] == chat::Group::have_key) {
            if (group.leader() && present && number == group.keys().epoch && (group.keys().waiting >> p.from & 1U)) {
                group.confirmed(p.from);
                save_group_locked();
                if (!hidden) {
                    set_screen_notice_locked(std::string(group.name(p.from)) + ": в группе", screen::Tone::Good, 4000);
                }
            }
            return;
        }
        const uint8_t have = static_cast<uint8_t>(p.body[5] | 1U << p.from);
        if (present) for (auto& t : group_told) if (t.left && t.from == p.body[0] && t.number == number) t.have |= have;
        if (p.body[0] == group.keys().self && number == group_text.number && p.epoch == group_text.epoch && (group_text.waiting & have)) {
            group_text.waiting &= static_cast<uint8_t>(~have);
            const bool all = group_text.waiting == 0;
            if (all && group_text.pending.active) {
                alerts->trigger(peripherals::AlertKind::AckDelivered);
            }
            if (all) group_text.pending.active = false;
            mark_group_text_locked(all ? "tx_ack" : group_text.pending.active ? "tx_wait" : "tx_part");
        }
    } else if (p.type == chat::Group::Leave && !p.repeated && group.leader()) {
        group_gone |= static_cast<uint8_t>(1U << p.from); // the new key can be saved only with the PIN: see tick_group_locked()
    }
}

// With the right PIN.
void open_group_locked() {
    if (!group.active()) load_group_locked();
    if (group_unsaved) save_group_locked();
    if (!group_letter.empty()) on_group_offer_locked(std::exchange(group_letter, {}));
}

// With the duress PIN: the names stay on the screen until the restart, no key does.
void shred_group_locked() {
    security::Key32 garbage{};
    security::fill_random(garbage.data(), garbage.size());
    group.shred(garbage);
    group_invite.keys.key = garbage;
    group_invite.keys.pair[0] = garbage;
    group_letter.clear();
    group_text = {};
    group_answers.clear();
    security::secure_zero(peer_pair.data(), peer_pair.size());
    peer_pair_known = false;
}

void tick_group_locked(uint32_t now) {
    if (group_text.pending.timed_out(now, group_timeout_ms, [] {
            if (!offline.enabled) to_pod(group_text.wire);
        })) end_group_text_locked();
    if (!group.active()) {
        group_answers.clear();
        return;
    }
    if (!group_answers.empty()) {
        const auto first = std::min_element(group_answers.begin(), group_answers.end(),
                                            [](const auto& a, const auto& b) { return static_cast<int32_t>(a.due - b.due) < 0; });
        if (static_cast<int32_t>(now - first->due) >= 0) {
            const GroupAnswer a = *first;
            group_answers.erase(first);
            uint8_t have = 0;
            for (const auto& t : group_told) if (t.left && t.from == a.to && t.number == a.number) have = t.have;
            send_group_packet_locked(chat::Group::Have, {a.to, static_cast<uint8_t>(a.number), static_cast<uint8_t>(a.number >> 8),
                                                         static_cast<uint8_t>(a.number >> 16), static_cast<uint8_t>(a.number >> 24), have});
        }
    }
    if (!group.leader() || open_air() || offline.enabled) return;
    for (unsigned m = 1; m < chat::Group::most && group_gone && vault->state() == security::VaultState::Armed; ++m) {
        if (!(group_gone >> m & 1U)) continue;
        group_gone &= static_cast<uint8_t>(~(1U << m));
        std::string reply;
        const std::string who = group.name(m);
        if (do_group_remove_locked(m, reply)) {
            set_screen_notice_locked(who + ": вышел из группы", screen::Tone::Warn, 5000);
        }
    }
    const auto on_s = static_cast<uint32_t>((esp_timer_get_time() - group_since) / 1000000);
    if (on_s >= 600 && vault->state() == security::VaultState::Armed) { // without a phone only this time tells how old the key is
        group.set_age(group.keys().run_s + on_s, group.keys().born_min);
        group_since = esp_timer_get_time();
        save_group_locked();
    }
    if (group.others() && group.keys().waiting == 0 && vault->state() == security::VaultState::Armed && !group_text.pending.active &&
        group_age_s() >= more.key_days * 86400U) {
        group.change_key(minutes_now());
        begin_group_offers_locked();
        save_group_locked();
    }
    if (group.keys().waiting == 0 || group_unsaved || static_cast<int32_t>(now - group_offer_ms) < 0) return;
    do group_offer_to = static_cast<uint8_t>((group_offer_to + 1U) % chat::Group::most);
    while (!(group.keys().waiting >> group_offer_to & 1U));
    send_group_wire_locked(group.offer_for(group_offer_to, own_mark_locked()));
    ++group_offers;
    const unsigned round = group_offers / std::max(1, __builtin_popcount(group.keys().waiting));
    group_offer_ms = now + std::min<uint32_t>(1500U << std::min(round, 9U), 600000U) + dice() * 4U;
}

void append_group_json(std::string& json) {
    json += ",\"group\":";
    if (!group.active()) json += "null";
    else {
        json += "{\"name\":\"" + device_web::json_escape(group.title()) + "\",\"me\":" + std::to_string(group.keys().self) + ",\"members\":[";
        for (size_t m = 0; m < chat::Group::most; ++m) {
            if (!group.has(m)) continue;
            if (json.back() != '[') json.push_back(',');
            json += "{\"i\":" + std::to_string(m) + ",\"n\":\"" + device_web::json_escape(group.name(m)) + "\"";
            if (group.leader() && m != 0) json += std::string(",\"in\":") + ((group.keys().waiting >> m & 1U) ? "false" : "true");
            if (group_heard_ms[m]) json += ",\"s\":" + std::to_string((now_ms() - group_heard_ms[m]) / 1000U);
            json += "}";
        }
        json += "]}";
    }
    json += ",\"invite\":\"" + (group_asked ? device_web::json_escape(group_invite.keys.name[chat::Group::most]) : std::string()) + "\"";
}

bool do_toggle_wifi_locked(std::string& reply_out) {
    if (wifi_ap_enabled) {
        hide_qr_locked();
        plan_wifi_locked(WifiJob::Off, 300);
        set_screen_notice_locked("Wi-Fi выключен", screen::Tone::Info, 3000);
        reply_out = "Wi-Fi выключается";
        return true;
    }
    if (!sync_wifi_locked(true, espnow_active)) {
        reply_out = "Ошибка запуска Wi-Fi";
        return false;
    }
    wifi_on_at_ms = now_ms();
    show_qr_locked();
    reply_out = std::string("Wi-Fi включён: ") + net.ssid;
    if (console_shows_secrets) reply_out += std::string(" / ") + net.pass + " (http://192.168.4.1)";
    return true;
}

// The QR code and the network settings allow only characters that need no escaping.
bool valid_net_text(const std::string& text, size_t min, size_t max) {
    if (text.size() < min || text.size() > max) return false;
    for (char c : text) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

bool do_set_wifi_locked(const std::string& ssid, const std::string& pass, unsigned idle_min, std::string& reply_out) {
    if (!valid_net_text(ssid, 1, sizeof(net.ssid) - 1)) {
        reply_out = "Имя сети: до 24 латинских букв, цифр, - и _";
        return false;
    }
    if (!pass.empty() && !valid_net_text(pass, 12, sizeof(net.pass) - 1)) {
        reply_out = "Пароль: от 12 до 32 латинских букв, цифр, - и _";
        return false;
    }
    const bool restart = ssid != net.ssid || (!pass.empty() && pass != net.pass);
    std::snprintf(net.ssid, sizeof(net.ssid), "%s", ssid.c_str());
    if (!pass.empty()) std::snprintf(net.pass, sizeof(net.pass), "%s", pass.c_str());
    net.idle_min = static_cast<uint16_t>(idle_min);
    save_net();
    if (restart) plan_wifi_locked(WifiJob::Restart, 700);
    reply_out = restart ? "Сохранено. Подключитесь к сети заново" : "Сохранено";
    return true;
}

bool pod_ok(uint32_t now) {
    return hal->profile() != radio_hal::Profile::SrpV2 || (last_caps_ms != 0 && now - last_caps_ms < 15000);
}

int8_t wanted_dbm() { return open_air() ? full_dbm : usual_dbm; }
// The packets of strangers are encrypted, a licensed operator may not send them on.
bool wanted_relay() { return net.relay() && !open_air(); }

bool send_range_locked(uint32_t now) {
    if (now - range_sent_ms < 1000) return false; // a busy pod refuses; asking again at once does not help
    range_sent_ms = now;
    const auto& caps = hal->caps();
    // An older pod refuses the whole command because of the power, and the range could not change any more.
    const bool able = (caps.flags & radio_hal::caps_flag_power_ctrl) && power_asked < 5;
    const int8_t power = able ? wanted_dbm() : caps.power_dbm;
    to_pod(hal->build_pod_config(caps.freq_hz, power, range.far() ? 9 : 7));
    return true;
}

// At once, not with the next answer of the pod.
void ask_power_locked() {
    power_asked = 0;
    if (!hal->caps().discovered) return;
    range_sent_ms = now_ms() - 1000;
    send_range_locked(now_ms());
    to_pod(hal->build_pod_relay(wanted_relay()));
}

bool ordered_pod() {
    constexpr uint8_t required = radio_hal::caps_flag_sf_ctrl | radio_hal::caps_flag_ordered_tx;
    return hal->profile() == radio_hal::Profile::SrpV2 && hal->caps().discovered &&
           (hal->caps().flags & required) == required && pod_ok(now_ms());
}

bool send_range_record(const std::string& record) {
    if (!ordered_pod() || (hal->caps().air_bps < 3000) != range.far()) return false;
    if (offline.enabled) return offline.had_channel;
    std::vector<uint8_t> enc;
    return channel->encrypt_message(0, record, enc) && on_air_locked(radio_hal::EnvelopeKind::SecureData, enc);
}

void apply_range_change(bool previous, uint32_t now) {
    if (previous == range.far()) return;
    range_sent_ms = now - 1000;
    send_range_locked(now);
}

bool do_set_range_locked(bool far, std::string& reply_out) {
    if (!offline.show_channel(channel->active()) || !ordered_pod() || range.busy() || pending.active || group_text.pending.active || far == range.far()) {
        reply_out = "Нет связи, или рация занята";
        return false;
    }
    uint32_t id;
    security::fill_random(reinterpret_cast<uint8_t*>(&id), sizeof(id));
    const bool ok = range.start(far, id, now_ms(), send_range_record);
    reply_out = ok ? "Запрос дальности отправлен" : "Радиомодуль занят";
    return ok;
}

bool do_set_relay_locked(bool on, std::string& reply_out) {
    if (!hal->caps().mesh()) {
        reply_out = "Радиомодуль не умеет пересылать: обновите его прошивку";
        return false;
    }
    if (on && open_air()) {
        reply_out = "В режиме позывного нельзя пересылать чужие шифрованные пакеты";
        return false;
    }
    net.set_relay(on);
    save_net();
    to_pod(hal->build_pod_relay(on));
    reply_out = on ? "Рация пересылает чужие сообщения" : "Рация не пересылает чужие сообщения";
    return true;
}

bool do_set_hops_locked(unsigned limit, std::string& reply_out) {
    if (!hal->caps().mesh() || limit < 1 || limit > 15) {
        reply_out = limit < 1 || limit > 15 ? "Раций по пути: от 1 до 15" : "Радиомодуль не умеет пересылать: обновите его прошивку";
        return false;
    }
    net.set_hop_limit(limit);
    save_net();
    send_address_locked();
    reply_out = "Раций по пути: до " + std::to_string(limit) + ". Поставьте столько же на второй рации";
    return true;
}

bool do_sos_locked(bool active, const std::string& msg, std::string& reply_out) {
    if (active && (!ordered_pod() || msg.size() > hal->effective_mtu() || !chat::Beacon::valid(msg))) {
        reply_out = "Для SOS нужен новый радиомодуль";
        return false;
    }
    if (active && sos.active) {
        reply_out = "Маяк уже включён";
        return false;
    }
    std::string text = msg.empty() ? "SOS" : msg;
    if (open_air() && chat::Beacon::valid(std::string(more.callsign) + ": " + text)) text = std::string(more.callsign) + ": " + text;
    sos.set(active, text, now_ms());
    reply_out = active ? "Открытый маяк SOS включён" : "Маяк SOS выключен";
    if (!active) set_screen_notice_locked(reply_out, screen::Tone::Info, 3000);
    return true;
}

bool do_set_key_days_locked(unsigned days, std::string& reply_out) {
    if (vault->state() == security::VaultState::Locked) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (days < 1 || days > 30) {
        reply_out = "Срок ключей: от 1 до 30 дней";
        return false;
    }
    more.key_days = static_cast<uint8_t>(days);
    save_net();
    rotate_tried_ms = 0;
    reply_out = "Новые ключи раз в " + std::to_string(days) + " дн.";
    return true;
}

// A licensed operator: the full power of the module, the callsign in every packet and nothing encrypted.
bool do_set_callsign_locked(const std::string& wanted, std::string& reply_out) {
    std::string sign = wanted;
    bool letter = false, digit = false, good = sign.size() >= 3 && sign.size() <= security::max_callsign;
    for (char& c : sign) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        letter = letter || (c >= 'A' && c <= 'Z');
        digit = digit || (c >= '0' && c <= '9');
        good = good && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/');
    }
    if (!sign.empty() && !(good && letter && digit)) {
        reply_out = "Позывной: от 3 до 10 латинских букв и цифр";
        return false;
    }
    const auto st = vault->state();
    if (!sign.empty() && st != security::VaultState::Armed && st != security::VaultState::DecoyMode) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (!sign.empty() && (pending.active || group_text.pending.active || sos.active || range.busy())) {
        reply_out = "Сначала дождитесь отправки и смены дальности, выключите SOS";
        return false;
    }
    if (!sign.empty() && (!ordered_pod() || !(hal->caps().flags & radio_hal::caps_flag_power_ctrl))) {
        reply_out = "Радиомодуль не отвечает или не меняет мощность: обновите его прошивку";
        return false;
    }
    std::snprintf(more.callsign, sizeof(more.callsign), "%s", sign.c_str());
    channel->set_callsign(sign);
    save_net();
    ask_power_locked();
    reply_out = sign.empty() ? "Обычный режим: 10 мВт, шифрование включено" : "Режим позывного: до 1 Вт, текст ОТКРЫТ для всех";
    if (sign.empty()) set_screen_notice_locked("Шифрование включено", screen::Tone::Good, 3000);
    return true;
}

// ---------------------------------------------------------------- people, see people.h
bool do_set_nick_locked(const std::string& nick, std::string& reply_out) {
    if (!vault_open()) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    if (!chat::valid_nick(nick)) {
        reply_out = "Ник: до 16 английских букв и цифр";
        return false;
    }
    nicks.rename(nick, now_ms());
    friend_unsaved = true;
    save_friend_locked();
    save_net();
    reply_out = nick.empty() ? "Ник убран: по номеру вас не найти" : "Ник сохранён";
    return true;
}

bool send_hail_locked(uint16_t to, chat::Hail::What what) {
    chat::Hail hail{to, mesh_address, what, what == chat::Hail::Ask ? "" : nicks.mine};
    return offline.enabled || on_air_locked(radio_hal::EnvelopeKind::Hail, hail.bytes());
}

bool do_find_locked(const std::string& text, std::string& reply_out) {
    const bool digits = !text.empty() && text.size() <= 4 && text.find_first_not_of("0123456789") == std::string::npos;
    const auto number = static_cast<uint16_t>(digits ? std::atoi(text.c_str()) : 0);
    if (!vault_open()) reply_out = "Сначала разблокируйте PIN";
    else if (number == 0) reply_out = "Номер рации: от 1 до 9999";
    else if (number == radio_number) reply_out = "Это номер вашей рации";
    else if (open_air()) reply_out = "Сначала выключите режим позывного";
    else if (range.far()) reply_out = "Поиск: только на обычной дальности";
    else if (hal->caps().discovered && !hal->caps().hails) reply_out = "Радиомодуль старый: искать не умеет";
    else {
        search.start(number, now_ms());
        reply_out = "Ищу рацию " + std::to_string(number);
        return true;
    }
    return false;
}

// Both radios have to look for each other: ours begins, and the other one is asked to.
bool do_call_locked(std::string& reply_out) {
    if (search.state != chat::Search::State::Found) {
        reply_out = "Сначала найдите рацию по номеру";
        return false;
    }
    if (nicks.mine.empty()) {
        reply_out = "Сначала задайте свой ник";
        return false;
    }
    if (!begin_pairing_locked(security::PairingMedium::RadioPod, reply_out)) return false;
    call_out = search.number;
    call_next_ms = now_ms();
    search = {};
    reply_out = "Запрос отправлен: сверьте код, когда его примут";
    return true;
}

bool do_answer_call_locked(bool yes, std::string& reply_out) {
    if (call_in.nick.empty() || !vault_open()) {
        reply_out = "Запроса нет";
        return false;
    }
    const auto caller = std::exchange(call_in, {});
    if (yes) return begin_pairing_locked(security::PairingMedium::RadioPod, reply_out);
    call_refused = caller.number;
    call_refused_ms = now_ms();
    reply_out = "Запрос отклонён";
    return true;
}

// The same words from the phone and from the console.
bool do_people_locked(const std::string& what, const std::string& number, std::string& reply_out) {
    if (what == "find") return do_find_locked(number, reply_out);
    if (what == "call") return do_call_locked(reply_out);
    if (what == "accept" || what == "decline") return do_answer_call_locked(what == "accept", reply_out);
    if (what == "stop") {
        search = {};
        reply_out = "Поиск закрыт";
        return true;
    }
    reply_out = "Неизвестное действие";
    return false;
}

// Anybody can send these and give any nick: only comparing the code proves who it is.
void on_hail_locked(const std::vector<uint8_t>& bytes, uint32_t now) {
    chat::Hail hail;
    if (offline.enabled || !vault_open() || !hail.read(bytes) || hail.to != mesh_address) return;
    if (search.answered(hail, hal->caps().hops)) {
        alerts->trigger(peripherals::AlertKind::AckDelivered);
        wake_screen_locked();
        return;
    }
    if (nicks.mine.empty() || !radio_number || open_air()) return; // without a nick nobody finds this radio
    if (hail.what == chat::Hail::Ask && now - hail_answered_ms >= 1500) {
        hail_answered_ms = now;
        send_hail_locked(hail.from, chat::Hail::Here);
    }
    const bool busy = pairing->state() != security::PairState::Idle && !pair_done;
    if (hail.what != chat::Hail::Call || hail.nick.empty() || busy) return;
    if (call_refused_ms != 0 && now - call_refused_ms < (hail.from == call_refused ? 600000U : 30000U)) return;
    const bool news = call_in.nick.empty();
    if (!news && call_in.number != hail.from) return; // one after another
    call_in = {hail.nick, hail.from, now};
    if (!news) return;
    alerts->trigger(peripherals::AlertKind::MsgReceived);
    wake_screen_locked();
}

void tick_people_locked(uint32_t now) {
    if (search.due(now, dice)) send_hail_locked(search.number, chat::Hail::Ask);
    if (!call_in.nick.empty() && now - call_in.at_ms >= 30000) call_in = {}; // the other radio has given up
    if (call_out) {
        if (pair_state_locked() != security::PairState::WaitCommit) call_out = 0; // it has answered, or the time is up
        else if (static_cast<int32_t>(now - call_next_ms) >= 0) {
            call_next_ms = now + 6000 + dice() * 8U;
            send_hail_locked(call_out, chat::Hail::Call);
        }
    }
    if (offline.enabled || !channel->active() || pending.active || range.busy()) return;
    std::vector<uint8_t> enc;
    const std::string letter = nicks.due(now, radio_number, dice);
    if (!letter.empty() && channel->encrypt_message(0, letter, enc)) on_air_locked(radio_hal::EnvelopeKind::SecureData, enc);
}

// "0017", or "" for a radio without a number.
std::string shown_number(uint16_t number) {
    char text[8] = "";
    if (number && number <= chat::max_number) std::snprintf(text, sizeof(text), "%04u", static_cast<unsigned>(number));
    return text;
}

void append_people_json(std::string& json) {
    static constexpr const char* states[] = {"", "ask", "found", "none"};
    const auto person = [&json](const char* key, uint16_t number, const std::string& nick) {
        json += std::string(",\"") + key + "\":{\"no\":" + std::to_string(number <= chat::max_number ? number : 0) + ",\"nick\":\"" + device_web::json_escape(nick) + "\"";
    };
    json += ",\"no\":" + std::to_string(radio_number) + ",\"nick\":\"" + device_web::json_escape(nicks.mine) + "\"";
    if (nicks.peer.nick[0] || nicks.peer.number) person("friend", nicks.peer.number, nicks.peer.nick), json += "}";
    if (search.state != chat::Search::State::Idle) {
        person("find", search.number, search.nick);
        json += ",\"hops\":" + std::to_string(search.hops) + ",\"st\":\"" + states[static_cast<int>(search.state)] + "\"}";
    }
    if (!call_in.nick.empty()) person("call", call_in.number, call_in.nick), json += "}";
}

void do_hotswap_locked() {
    pod_name.clear();
    power_asked = 0;
    to_pod(hal->on_pod_hot_swap());
    set_screen_notice_locked("Поиск радиомодуля...", screen::Tone::Info, 4000);
}

void set_silent_locked(bool silent) {
    alerts->set_stealth_silent(silent);
    set_screen_notice_locked(silent ? "Тихий режим" : "Звук + вибро", screen::Tone::Info, 3000);
}

void append_entry_json(std::string& json, const chat::ChatEntry& entry) {
    if (json.back() != '[') json.push_back(',');
    json += "{\"id\":" + std::to_string(static_cast<unsigned>(entry.id));
    json += ",\"st\":\"" + device_web::json_escape(entry.status) + "\"";
    if (entry.old) json += ",\"old\":true";
    if (entry.open) json += ",\"open\":true";
    if (entry.group) {
        json += ",\"g\":true";
        if (!entry.who.empty()) json += ",\"who\":\"" + device_web::json_escape(entry.who) + "\"";
        else json += ",\"got\":" + std::to_string(entry.got) + ",\"of\":" + std::to_string(entry.of);
    }
    json += ",\"text\":\"" + device_web::json_escape(entry.text) + "\"}";
}

// For the phone: the place of the first entry in the memory, 0 if there is nothing older.
uint32_t older_place_locked() {
    const uint32_t older = older_entries_locked();
    return older ? history.first() + older : 0;
}

// A client without a session sees an open radio as locked: it has to enter the PIN itself.
std::string build_web_state_json(bool authorized) {
    const Locked hold;
    const auto& bat = battery->last();
    const auto real_state = vault->state();
    const bool open = vault_open();
    const auto shown_state = (open && !authorized) ? security::VaultState::Locked : real_state;
    const bool visible = open && authorized;
    if (visible) new_texts = 0;
    const bool wait_sas = visible && (pairing->state() == security::PairState::WaitSasConfirm);
    size_t size = 2048; // at once: a string that grows needs twice as much memory for a moment
    if (visible)
        for (const auto& entry : web_msgs) size += entry.text.size() + 160;
    std::string json;
    json.reserve(size);
    json = "{";
    json += "\"node\":" + std::to_string(static_cast<unsigned>(self_id));
    json += ",\"peer\":" + std::to_string(static_cast<unsigned>(peer_id));
    json += ",\"name\":\"" + std::string(radio_name) + "\"";
    if (device_web::app_size()) json += ",\"app\":" + std::to_string(device_web::app_size());
    json += ",\"vault\":\"" + std::string(vault_state_name(shown_state)) + "\"";
    json += ",\"e2ee\":" + std::string(visible && offline.show_channel(channel->active()) ? "true" : "false");
    json += ",\"session\":" + std::to_string(static_cast<unsigned long>(visible ? session_no : 0));
    json += ",\"peer_fp\":\"" + (visible ? device_web::json_escape(peer_fp) : std::string()) + "\"";
    json += ",\"pair\":" + std::to_string(visible ? static_cast<unsigned>(pair_state_locked()) : 0U);
    json += ",\"waiting_sas\":" + std::string(wait_sas ? "true" : "false");
    json += ",\"sas\":\"" + (wait_sas ? device_web::json_escape(pairing->sas_string()) : std::string()) + "\"";
    json += ",\"pod\":\"" + device_web::json_escape(hal->caps().name) + "\"";
    json += ",\"mtu\":" + std::to_string(static_cast<unsigned>(hal->effective_mtu()));
    if (hal->caps().last_rssi != 0) {
        json += ",\"rssi\":" + std::to_string(static_cast<int>(hal->caps().last_rssi));
        json += ",\"snr\":" + std::to_string(static_cast<int>(hal->caps().last_snr));
    }
    json += ",\"pod_ok\":" + std::string(pod_ok(now_ms()) ? "true" : "false");
    json += ",\"range\":\"" + std::string(range.far() ? "far" : "near") + "\"";
    if (hal->caps().mesh()) {
        json += ",\"relay\":" + std::string(hal->caps().relay ? "true" : "false");
        json += ",\"hop_limit\":" + std::to_string(static_cast<unsigned>(net.hop_limit()));
        json += ",\"relayed\":" + std::to_string(static_cast<unsigned>(hal->caps().relayed));
        if (visible) json += ",\"hops\":" + std::to_string(path_hops);
    }
    if (visible) {
        json += ",\"sos\":" + std::string(sos.active ? "true" : "false");
        json += ",\"sos_sent\":" + std::to_string(sos.sent);
        json += ",\"last_rx_s\":" + activity.seconds(esp_timer_get_time() / 1000);
        json += ",\"range_state\":\"" + std::string(range.name()) + "\"";
        append_group_json(json);
        append_people_json(json);
        json += ",\"key_days\":" + std::to_string(more.key_days);
        if (offline.show_channel(channel->active())) json += ",\"key_age_h\":" + std::to_string(key_age_s() / 3600U);
        json += ",\"callsign\":\"" + std::string(more.callsign) + "\"";
        json += ",\"power_mw\":" + std::string(hal->caps().power_dbm == full_dbm ? "1000" : "10");
    }
    json += ",\"resuming\":" + std::string(visible && offline.show_resume(resume->running(), channel->active()) ? "true" : "false");
    json += ",\"ssid\":\"" + device_web::json_escape(net.ssid) + "\"";
    json += ",\"wifi_idle\":" + std::to_string(static_cast<unsigned>(net.idle_min));
    json += ",\"tamper\":\"" + device_web::json_escape(last_tamper_status) + "\"";
    json += ",\"bat_present\":" + std::string(bat.present ? "true" : "false");
    json += ",\"bat_pct\":" + std::to_string(static_cast<unsigned>(bat.percent));
    json += ",\"bat_mv\":" + std::to_string(bat.vbat_mv);
    json += ",\"bat_chg\":" + std::string(bat.charging ? "true" : "false");
    json += ",\"bat_low\":" + std::string(bat.low_battery ? "true" : "false");
    json += ",\"bat_badge\":\"" + device_web::json_escape(bat.badge) + "\"";
    if (visible) json += ",\"older\":" + std::to_string(older_place_locked());
    json += ",\"msgs\":[";
    if (visible)
        for (const auto& entry : web_msgs) append_entry_json(json, entry);
    json += "]}";
    return json;
}

void web_cb_clock(unsigned minutes) {
    const Locked hold;
    clock_min = minutes - static_cast<uint32_t>(esp_timer_get_time() / 60000000);
    // A date in the future comes from a phone whose clock was wrong.
    if (key_age.born_min == 0 || key_age.born_min > minutes) key_age.born_min = minutes - key_age_s() / 60U;
    if (group.active() && (group.keys().born_min == 0 || group.keys().born_min > minutes)) {
        group.set_age(group.keys().run_s, minutes - group_age_s() / 60U);
        save_group_locked();
    }
}

bool web_cb_history(unsigned before, std::string& reply_out) {
    const Locked hold;
    security::Key32 master{};
    bool ok = true;
    uint32_t place = 0;
    std::string json;
    // After the duress PIN there is nothing older, as on a radio without a card.
    if (history.ready() && vault->derive_history_key(master)) {
        const uint32_t end = std::max(history.first(), std::min<uint32_t>(before, history.count()));
        place = std::max(history.first(), end - std::min<uint32_t>(end, 32));
        json = "[";
        chat::ChatEntry entry;
        for (uint32_t k = place; ok && k < end; ++k) {
            ok = chat::History::read(master, k, entry);
            if (ok && !entry.text.empty()) append_entry_json(json, entry);
        }
        security::secure_zero(master.data(), master.size());
        if (place == history.first()) place = 0; // there is nothing before
    } else {
        json = "[";
    }
    reply_out = ok ? "{\"first\":" + std::to_string(place) + ",\"msgs\":" + json + "]}" : "Память переписки не отвечает";
    return ok;
}

screen::Note note_of_locked(const chat::ChatEntry& entry, uint32_t now) {
    screen::Note n;
    n.text = entry.text;
    n.author = entry.who;
    n.open = entry.open;
    n.group = entry.group;
    n.hops = entry.hops;
    n.got = entry.got;
    n.of = entry.of;
    if (entry.status == "rx") {
        n.mine = false;
        n.status = screen::NoteStatus::Rx;
        n.age_min = entry.old ? -1 : static_cast<int>((now - entry.at_ms) / 60000U);
    } else {
        n.mine = true;
        if (entry.status == "tx_wait") {
            n.status = screen::NoteStatus::Sending;
            n.attempts = static_cast<uint8_t>(std::max(1, entry.group ? group_text.pending.attempts : pending.attempts));
        } else if (entry.status == "tx_ack") {
            n.status = screen::NoteStatus::Delivered;
        } else if (entry.status == "tx_part") {
            n.status = screen::NoteStatus::Partial;
        } else if (entry.status == "tx_fail") {
            n.status = screen::NoteStatus::Failed;
        } else {
            n.status = screen::NoteStatus::Unknown;
        }
    }
    return n;
}

screen::State build_screen_state_locked(uint32_t now) {
    if (screen_notice_until_ms != 0 && static_cast<int32_t>(now - screen_notice_until_ms) >= 0) {
        clear_screen_notice_locked();
    }
    const auto st = vault->state();
    if (offline.enabled && !screen_was_offline) {
        screen_was_offline = true;
        clear_screen_notice_locked();
        screen_locked_new_msg = false;
    } else if (!offline.enabled) {
        screen_was_offline = false;
    }
    if (st != screen_prev_vault) {
        if (st == security::VaultState::Locked || st == security::VaultState::Zeroized) {
            screen_locked_new_msg = false;
            clear_screen_notice_locked();
        } else if (screen_prev_vault == security::VaultState::Locked &&
                   (st == security::VaultState::Armed || st == security::VaultState::DecoyMode)) {
            screen_locked_new_msg = false;
        }
        screen_prev_vault = st;
    }

    screen::State s;
    const auto& bat = battery->last();
    s.name = radio_name;
    s.pod_ok = pod_ok(now);
    s.pod_name = hal->caps().name;
    s.rssi = hal->caps().last_rssi;
    s.bat_present = bat.present;
    s.bat_pct = bat.percent;
    s.bat_charging = bat.charging;
    s.bat_low = bat.low_battery;
    s.silent = alerts->stealth_silent();
    s.wifi_ap = wifi_ap_enabled;
    s.range_far = range.far();

    if (st == security::VaultState::Zeroized) {
        s.vault = screen::Vault::Zeroized;
        s.zeroize_reason = screen_zeroize_reason;
        return s;
    }

    if (!knob_used && !net.knob() && !pressed_in_dark) s.hint = ui->hint(current_ui_context_locked(), one_button.held());
    const uint16_t confirm_ms = ui->sos_confirm_left_ms(now);
    s.sos_confirming = ui->confirming_sos() && confirm_ms > 0;
    if (s.sos_confirming) s.sos_confirm_left_ms = static_cast<uint16_t>(((confirm_ms + 249U) / 250U) * 250U);
    s.sos_active = sos.active;
    if (sos.active) {
        const int32_t rem = static_cast<int32_t>(sos.next - now);
        s.sos_next_s = rem > 0 ? static_cast<uint16_t>((rem + 999) / 1000) : 0;
        s.sos_sent = sos.sent;
    }
    s.incoming_sos = screen_incoming_sos;
    if (screen_incoming_sos) {
        s.incoming_sos_text = screen_incoming_sos_text;
    }
    if (qr_shown_ms != 0 && screen_qr_ready) {
        s.qr_visible = true;
        s.qr_matrix = screen_qr_matrix;
        s.qr_ssid = net.ssid;
        s.qr_pass = net.pass;
    }

    if (st == security::VaultState::Uninitialized) {
        s.vault = screen::Vault::Uninitialized;
        s.pin_stage = static_cast<uint8_t>(ui->pin_stage());
        s.pin_entered = static_cast<uint8_t>(ui->pin_entered_count());
        s.pin_wheel = ui->pin_wheel_char();
        s.pin_same_error = ui->pin_same_error();
        s.power_warn = screen_power_warn;
        s.notice = screen_notice;
        s.notice_tone = screen_notice_tone;
        return s;
    }
    if (st == security::VaultState::Locked) {
        s.vault = screen::Vault::Locked;
        s.pin_stage = 0;
        s.pin_entered = static_cast<uint8_t>(ui->pin_entered_count());
        s.pin_wheel = ui->pin_wheel_char();
        s.pin_failed = vault->failed_attempts();
        s.locked_new_msg = screen_locked_new_msg;
        s.power_warn = screen_power_warn;
        s.callsign = more.callsign;
        s.power_1w = (hal->caps().power_dbm == full_dbm);
        if (screen_notice.rfind("LAB:", 0) == 0 || screen_notice.rfind("Ошибок Radio Bay:", 0) == 0) {
            s.notice = screen_notice;
            s.notice_tone = screen_notice_tone;
        }
        return s;
    }

    // Armed and DecoyMode both map identically to Vault::Open.
    s.vault = screen::Vault::Open;
    s.linked = offline.show_channel(channel->active());
    s.resuming = offline.show_resume(resume->running(), channel->active());
    s.callsign = more.callsign;
    s.power_1w = (hal->caps().power_dbm == full_dbm);
    if (group.active()) s.group_name = group.title();
    s.to_group = to_group && group.active();
    if (group_asked) s.invite_group = group_invite.keys.name[chat::Group::most];
    s.nick = nicks.mine;
    s.friend_name = nicks.peer.nick;
    s.dialing = ui->dialing();
    if (s.dialing) {
        s.dialed = ui->dialed();
        s.pin_wheel = ui->pin_wheel_char();
    }
    if (search.state != chat::Search::State::Idle) {
        s.find = search.state == chat::Search::State::Asking ? screen::FindPhase::Asking : search.state == chat::Search::State::Found ? screen::FindPhase::Found : screen::FindPhase::Silent;
        s.find_number = shown_number(search.number);
        s.find_nick = search.nick;
        s.find_hops = search.hops;
    }
    s.call_nick = call_in.nick;
    s.call_number = shown_number(call_in.number);
    s.menu_idx = ui->menu_index();
    s.composing = ui->is_composing();
    s.naming = s.composing && ui->naming();
    s.reading = ui->reading();
    if (s.reading) {
        auto* entry = text_at_locked(ui->read_at());
        s.reading = entry != nullptr;
        if (entry) {
            s.read_note = note_of_locked(*entry, now);
            s.read_page = ui->read_page();
            s.read_pages = pages_locked(*entry);
            s.read_index = ui->read_at() + 1;
            s.read_count = texts_locked();
        }
    } else {
        old_text = {};
    }
    if (s.composing) {
        s.compose_text = ui->compose_text();
        s.compose_idx = ui->compose_index();
    }

    const auto ps = pair_state_locked();
    if (ps == security::PairState::WaitSasConfirm) {
        s.pair_phase = screen::PairPhase::WaitSas;
        s.sas_code = pairing->sas_string();
    } else if (ps == security::PairState::MitmDetected) {
        s.pair_phase = screen::PairPhase::Mitm;
    } else if (searching(ps)) {
        s.pair_phase = screen::PairPhase::Searching;
        s.pair_proximity = (pairing->medium() == security::PairingMedium::ProximityEspNow);
        const uint32_t el = std::min<uint32_t>(now - pair_active_ms, 120000U);
        s.pair_progress = static_cast<uint8_t>((el / 1000U) * 156U / 120U);
        s.pair_left_s = static_cast<uint16_t>((120000U - el + 999U) / 1000U);
    }

    const bool rbusy = range.busy();
    if (rbusy && !screen_was_range_busy) screen_range_busy_since_ms = now;
    screen_was_range_busy = rbusy;
    if (rbusy) {
        s.range_phase = screen::RangePhase::Switching;
        s.range_target_far = (range.state() == chat::RangeAgreement::State::Asking) ? !range.far() : range.far();
        const uint32_t el = std::min<uint32_t>(now - screen_range_busy_since_ms, 16000U);
        s.range_progress = static_cast<uint8_t>((el / 500U) * 156U / 32U);
    } else if (range.state() == chat::RangeAgreement::State::Failed) {
        s.range_phase = screen::RangePhase::Failed;
    }

    s.power_warn = screen_power_warn;
    if (!screen_notice.empty()) {
        s.notice = screen_notice;
        s.notice_tone = screen_notice_tone;
    } else if (screen_card_write_failed) {
        s.notice = card::history_on_card() ? "Карта не пишет: последние 32" : "Память не пишет: последние 32";
        s.notice_tone = screen::Tone::Warn;
    } else if (screen_dict_corrupt) {
        s.notice = "Словарь на карте повреждён";
        s.notice_tone = screen::Tone::Warn;
    }

    bool any_sending = false;
    for (auto it = web_msgs.rbegin(); it != web_msgs.rend() && s.notes.size() < 2; ++it) {
        if (it->beacon()) continue;
        if (s.to_group && !it->group) continue;
        if (it->status == "tx_wait") any_sending = true;
        s.notes.push_back(note_of_locked(*it, now));
    }
    std::reverse(s.notes.begin(), s.notes.end());
    if (any_sending) s.spinner = static_cast<uint8_t>((now / 250U) % 12U);
    if (wifi_ap_enabled && s.qr_ssid.empty()) s.qr_ssid = net.ssid;
    return s;
}

bool take_screen_update_locked(uint32_t now, screen::State& out, bool force = false) {
    screen::State next = build_screen_state_locked(now);
    const bool security_drop = screen_state_valid &&
        (next.vault == screen::Vault::Locked || next.vault == screen::Vault::Zeroized) &&
        next.vault != last_screen_state.vault;
    if (!force && !security_drop && !screen_on) return false;
    if (!force && screen_state_valid && next == last_screen_state) return false;
    last_screen_state = next;
    screen_state_valid = true;
    out = std::move(next);
    return true;
}

// ---------------------------------------------------------------- the phone, see device_web.h
// A request waits for the radio and then does the same as the knob.
template <auto Do> struct FromPhone;
template <class... Args, bool (*Do)(Args...)>
struct FromPhone<Do> {
    static bool run(Args... args) {
        const Locked hold;
        return Do(args...);
    }
};

device_web::Callbacks make_web_callbacks() {
    device_web::Callbacks c;
    c.get_state_json = build_web_state_json;
    c.on_history = web_cb_history;
    c.on_clock = web_cb_clock;
    c.on_send = FromPhone<do_send_text_locked>::run;
    c.on_sas = FromPhone<do_sas_locked>::run;
    c.on_key_days = FromPhone<do_set_key_days_locked>::run;
    c.on_callsign = FromPhone<do_set_callsign_locked>::run;
    c.on_nick = FromPhone<do_set_nick_locked>::run;
    c.on_find = FromPhone<do_people_locked>::run;
    c.on_lock = FromPhone<do_lock_locked>::run;
    c.on_wifi = FromPhone<do_set_wifi_locked>::run;
    c.on_range = FromPhone<do_set_range_locked>::run;
    c.on_relay = FromPhone<do_set_relay_locked>::run;
    c.on_hops = FromPhone<do_set_hops_locked>::run;
    c.on_resume = FromPhone<do_resume_locked>::run;
    c.on_pin = [](const std::string& pin, std::string& reply) {
        const Locked hold;
        const bool ok = do_unlock_locked(pin, reply);
        if (ok) device_web::open_session(); // under the lock: a radio that locks at this moment closes it again
        return ok;
    };
    c.on_provision = [](const std::string& pin1, const std::string& pin2, std::string& reply) {
        const Locked hold;
        const bool ok = do_provision_locked(pin1, pin2, reply);
        if (ok) device_web::open_session();
        return ok;
    };
    c.on_sos = [](bool active, const std::string& msg, std::string& reply) {
        const Locked hold;
        if (!vault_open()) reply = "Сначала разблокируйте PIN";
        return vault_open() && do_sos_locked(active, msg, reply);
    };
    c.on_pair = [](bool via_radio, std::string& reply) {
        const Locked hold;
        return begin_pairing_locked(via_radio ? security::PairingMedium::RadioPod : security::PairingMedium::ProximityEspNow, reply);
    };
    c.on_group = [](const std::string& what, const std::string& name, const std::string& me, std::string& reply) {
        const Locked hold;
        if (what == "remove") return do_group_remove_locked(name.size() == 1 && name[0] > '0' ? static_cast<unsigned>(name[0] - '0') : 99U, reply);
        return do_group_locked(what, name, me, reply);
    };
    c.on_stealth = [](bool silent, std::string& reply) {
        const Locked hold;
        set_silent_locked(silent);
        reply = silent ? "Тихий режим включён" : "Звук и вибро включены";
        return true;
    };
    c.on_haptic_test = [](std::string& reply) {
        const Locked hold;
        alerts->trigger(peripherals::AlertKind::PairStart);
        reply = "Тестовый сигнал вибро/зуммера подан";
        return true;
    };
    c.on_wifi_off = [](std::string& reply) {
        const Locked hold;
        plan_wifi_locked(WifiJob::Off, 700);
        reply = "Wi-Fi рации выключается";
        return true;
    };
    c.on_zeroize = [](std::string& reply) {
        const Locked hold;
        web_zeroize_requested = true;
        reply = "Ключи уничтожаются, Wi-Fi будет выключен";
        return true;
    };
    return c;
}

// ---------------------------------------------------------------- the radio task: one step for every part of the radio

// The wire around the board, the button PANIC and the latch that remembers an opened case.
void check_case_locked(uint32_t now) {
    if (now - last_tamper_ms < 20) return;
    last_tamper_ms = now;
    int io0_mv = 0, io1_mv = 0;
    float die_c = 25.0f;
    if (!guard->hw_read_mv(io0_mv, io1_mv, die_c)) return;
    latch_mv = io1_mv;
    const auto& bat = battery->last();
    // A new coin cell starts with an empty latch: the owner is here, arm it again. When both batteries
    // are empty, erase while the last charge still allows it.
    const bool lost = guard->latch_lost(io1_mv), empty = bat.present && bat.vbat_mv < empty_battery_mv &&
                                                 vault->state() != security::VaultState::Zeroized;
    if (!lost || !empty) {
        all_empty_since_ms = 0;
        if (lost && vault->state() == security::VaultState::Armed && now - latch_armed_ms >= 10000) {
            latch_armed_ms = now;
            guard->hw_arm_cold_latch();
        }
    } else if (all_empty_since_ms == 0) {
        all_empty_since_ms = now | 1U;
    } else if (now - all_empty_since_ms >= 10000) {
        all_empty_since_ms = 0;
        perform_zeroize("BATTERIES_EMPTY");
        factory_reset();
    }
    const auto sample = guard->sample(io0_mv, io1_mv, die_c, {bat.present, bat.vbat_mv});
    if (sample == tamper::LiveEvent::None) lab_event = sample;
    const bool warned = guard->power_warning();
    const auto ev = guard->confirm(sample, now);
    if (warned && !guard->power_warning()) {
        last_tamper_status = "OK";
        screen_power_warn.clear();
    }
    if (ev == tamper::LiveEvent::None) return;
    last_tamper_status = tamper::live_event_name(ev);
    const auto state = vault->state();
    const bool has_keys = state == security::VaultState::Locked || vault_open();
    if (guard->should_lock(ev)) {
        std::string reply;
        if (has_keys) {
            do_lock_locked(reply);
            wake_screen_locked();
        }
        screen_power_warn = ev == tamper::LiveEvent::WeakCell ? "Замените CR2032" : "Зарядите АКБ";
    } else if (guard->should_zeroize(ev)) {
        if (has_keys) perform_zeroize(tamper::live_event_name(ev));
    } else if (ev != lab_event && now - lab_shown_ms >= 10000) {
        // Once: a board without the sensor reports it forever and would hide the menu.
        lab_event = ev;
        lab_shown_ms = now;
        const bool stays = !screen_notice.empty() && screen_notice_until_ms == 0; // "the batteries were flat"
        if (!stays) set_screen_notice_locked(std::string("LAB: ") + tamper::live_event_name(ev), screen::Tone::Bad, 2000);
    }
}

void check_battery_locked(uint32_t now) {
    if (now - last_bat_ms < 1000) return;
    last_bat_ms = now;
    int bat_pin_mv = 0;
    if (!guard->hw_read_battery_pin_mv(bat_pin_mv)) return;
    const auto r = battery->update(bat_pin_mv, peripherals::hw_is_charging());
    if (r.low_battery && !low_bat_told) set_screen_notice_locked("Низкий заряд: " + std::to_string(r.percent) + "%", screen::Tone::Bad, 8000);
    low_bat_told = r.low_battery;
}

// What the knob or the button has asked for. False: `reply` says why not.
bool do_action_locked(const peripherals::UiAction& act, std::string& reply) {
    using Kind = peripherals::UiAction::Kind;
    switch (act.kind) {
    case Kind::ProvisionPins: return do_provision_locked(act.arg1, act.arg2, reply);
    case Kind::UnlockPin:
        do_unlock_locked(act.arg1, reply); // the screen counts the attempts itself
        return true;
    case Kind::ConfirmSas:
    case Kind::CancelPair: return do_sas_locked(act.kind == Kind::ConfirmSas, reply);
    case Kind::PairProximity: return begin_pairing_locked(security::PairingMedium::ProximityEspNow, reply);
    case Kind::PairRadio: return begin_pairing_locked(security::PairingMedium::RadioPod, reply);
    case Kind::SendText: {
        const bool ok = (to_group && group.active()) ? do_send_group_locked(act.arg1, reply)
                                                     : do_send_text_locked(act.arg1, reply);
        if (ok) ui->sent();
        return ok;
    }
    case Kind::ToggleTarget: to_group = !to_group && group.active(); return true;
    case Kind::AcceptGroup:
    case Kind::DeclineGroup: return do_group_answer_locked(act.kind == Kind::AcceptGroup, reply);
    case Kind::SetNick:
        if (!do_set_nick_locked(act.arg1, reply)) return false;
        ui->sent();
        return true;
    case Kind::Find: return do_people_locked("find", act.arg1, reply);
    case Kind::CloseFind: return do_people_locked("stop", "", reply);
    case Kind::CallFound: return do_call_locked(reply);
    case Kind::AcceptCall:
    case Kind::DeclineCall: return do_answer_call_locked(act.kind == Kind::AcceptCall, reply);
    case Kind::ToggleWifi: return do_toggle_wifi_locked(reply);
    case Kind::HotSwapPod: do_hotswap_locked(); return true;
    case Kind::ToggleSilent: set_silent_locked(!alerts->stealth_silent()); return true;
    case Kind::Lock: return do_lock_locked(reply);
    case Kind::ShowQr:
        if (!wifi_ap_enabled) return do_toggle_wifi_locked(reply);
        show_qr_locked();
        return true;
    case Kind::ToggleSos: return do_sos_locked(!sos.active, "", reply);
    case Kind::ToggleRange: return do_set_range_locked(!range.far(), reply);
    case Kind::None: break;
    }
    return true;
}

// The knob, its switch and the button BOOT; also when the screen lights up and goes dark.
void check_buttons_locked(uint32_t now) {
    int8_t enc_delta = 0;
    peripherals::ButtonEvent enc_sw = peripherals::ButtonEvent::None;
    peripherals::ButtonEvent pair_btn = peripherals::ButtonEvent::None;
    peripherals::hw_poll_inputs(now, enc_delta, enc_sw, pair_btn);

    // The pins do not tell whether there is a knob: it shows when it is used. Until then BOOT does everything.
    const bool pressed = peripherals::hw_pair_pressed();
    if (pressed && one_button.held() == peripherals::OneButton::Step::None) pressed_in_dark = !screen_on;
    auto press = one_button.update(pressed, now);
    if (pressed_in_dark && press != peripherals::OneButton::Step::None) press = peripherals::OneButton::Step::None; // it has lit the screen
    knob_used = knob_used || enc_delta != 0 || enc_sw != peripherals::ButtonEvent::None;
    if (!net.knob() && enc_sw != peripherals::ButtonEvent::None) { // for good: noise on an open pin can turn, but not press
        net.set_knob();
        save_net();
    }
    bool phone = false;
    if (!knob_used && !net.knob()) {
        using Step = peripherals::OneButton::Step;
        const auto ctx = current_ui_context_locked();
        enc_delta = press == Step::Next ? 1 : 0;
        enc_sw = press == Step::Ok ? peripherals::ButtonEvent::ShortPress : press == Step::Hold ? peripherals::ButtonEvent::LongPress : peripherals::ButtonEvent::None;
        pair_btn = press != Step::Back ? peripherals::ButtonEvent::None : !vault_open() ? peripherals::ButtonEvent::LongPress
                   : ui->can_go_back(ctx) ? peripherals::ButtonEvent::ShortPress : peripherals::ButtonEvent::None;
        phone = press == Step::Back && vault_open() && !ui->can_go_back(ctx);
        if (one_button.held() != Step::None) wake_screen_locked(); // to see what a release would do
    }

    // The first touch only lights the screen or closes the QR code.
    if (phone || enc_delta != 0 || enc_sw != peripherals::ButtonEvent::None || pair_btn != peripherals::ButtonEvent::None) {
        const bool swallow = !screen_on || qr_shown_ms != 0;
        screen_incoming_sos = false;
        hide_qr_locked();
        wake_screen_locked();
        if (vault_open()) new_texts = 0;
        if (swallow) {
            enc_delta = 0;
            enc_sw = pair_btn = peripherals::ButtonEvent::None;
            phone = false;
        }
    }
    if (qr_shown_ms != 0 && (now - qr_shown_ms > 120000 || device_web::last_request_ms() != qr_request_ms)) hide_qr_locked();
    const auto ctx = current_ui_context_locked();
    if (ctx.waiting_sas || searching(pair_state_locked()) || qr_shown_ms != 0 || (screen_incoming_sos && now - sos_shown_ms < 600000)) wake_screen_locked();
    // A step above may have touched the screen later than `now` was read.
    if (screen_on && now_ms() - last_activity_ms > screen_off_after_ms) {
        screen_on = false;
        display::set_backlight(false);
    }
    auto act = ui->step(ctx, enc_delta, enc_sw, pair_btn);
    if (phone) act.kind = peripherals::UiAction::Kind::ShowQr;
    std::string reply;
    if (!do_action_locked(act, reply)) refuse_locked(reply);
    if (!reply.empty()) {
        std::printf("\n(UI: %s)\n> ", reply.c_str());
        std::fflush(stdout);
    }
}

// The buzzer and the motor. A radio without its own buzzer sounds with the one of the pod.
void sound_locked(uint32_t now) {
    const auto alert = alerts->tick(now);
    peripherals::hw_apply_alert(alert);
    if (alert.tone_hz == pod_tone) return;
    pod_tone = alert.tone_hz;
    if (alert.tone_hz && pod_ok(now)) to_pod(hal->build_pod_sound(alert.tone_hz, alert.step_ms));
}

// The pod tells what it is and how it has heard the last packet.
void on_caps_locked(const radio_hal::PodCaps& caps, uint32_t now) {
    last_caps_ms = now;
    if (!address_told) send_address_locked();
    if ((caps.flags & radio_hal::caps_flag_sos_tx) && sos.transmitted()) push_web_msg_locked(next_msg_id++, sos.message, "sos_tx");
    const bool is_far = caps.air_bps < 3000;
    const bool power = (caps.flags & radio_hal::caps_flag_power_ctrl) && caps.power_dbm != wanted_dbm();
    if (!power) power_asked = 0;
    if (((caps.flags & radio_hal::caps_flag_sf_ctrl) && is_far != range.far()) || (power && power_asked < 5)) {
        if (send_range_locked(now) && power && ++power_asked == 5) set_screen_notice_locked("Модуль не меняет мощность", screen::Tone::Warn, 8000);
    }
    if (caps.relay != wanted_relay()) to_pod(hal->build_pod_relay(wanted_relay())); // the pod was restarted or replaced
    if (pod_name == caps.name) return;
    pod_name = caps.name;
    alerts->trigger(peripherals::AlertKind::PodReady);
    std::printf("\n(Pod discovered: %s, MTU=%u, %lu bps, %lu Hz)\n> ",
                caps.name.c_str(), static_cast<unsigned>(hal->effective_mtu()),
                static_cast<unsigned long>(caps.air_bps),
                static_cast<unsigned long>(caps.freq_hz));
    std::fflush(stdout);
}

// Anybody can send it: the screen says so.
void on_sos_locked(const std::string& msg, uint32_t now) {
    if (!sos.receive(msg, now)) return;
    push_web_msg_locked(next_msg_id++, msg, "sos");
    screen_incoming_sos = true;
    sos_shown_ms = now;
    screen_incoming_sos_text = msg;
    hide_qr_locked();
    wake_screen_locked();
    alerts->trigger(peripherals::AlertKind::TamperAlarm);
}

void on_pair_packet_locked(const radio_hal::OpaquePacket& packet) {
    if (packet.bytes[0] == security::resume_wire) {
        if (pairing->state() == security::PairState::Idle || pair_done) on_resume_packet_locked(packet);
        return;
    }
    if (pairing->medium() != security::PairingMedium::RadioPod) return; // pairing at arm's length must not accept packets from far away
    const bool waiting = pairing->state() != security::PairState::Idle && !pair_done;
    const auto replies = pairing->on_packet(packet.bytes, 0);
    // After the pairing only a packet that we can answer is ours, the rest is another pair.
    if (waiting || !replies.empty()) from_friend_locked(packet);
    handle_pair_progress_locked(replies, false);
}

// A text of the friend, or one of the letters between the radios about words and range.
void on_text_locked(const radio_hal::OpaquePacket& packet, uint32_t now) {
    uint16_t mid = 0;
    std::string text;
    const bool authenticated = activity.decrypt(*channel, packet, mid, text, esp_timer_get_time() / 1000);
    auto read = chat::WordContext::Read::Ignore;
    if (authenticated) {
        from_friend_locked(packet);
        const bool before = range.far(), same_speed = (hal->caps().air_bps < 3000) == before;
        if (same_speed) range.authenticated(now);
        uint16_t asked_id = 0;
        if (words->requested(text, asked_id)) return resend_text_locked(asked_id);
        bool news = false;
        if (nicks.read(text, now, news)) {
            friend_unsaved = friend_unsaved || news;
            return save_friend_locked();
        }
        nicks.heard(now);
        if (!text.empty() && text.front() == '\0') {
            if (!ordered_pod() || !same_speed) return;
            range.receive(text, now, send_range_record);
            return apply_range_change(before, now);
        }
        const std::string coded = text;
        read = words->receive(coded, security::RatchetChannel::counter_of(packet.bytes), text);
        if (read == chat::WordContext::Read::Lost) {
            unread_packet = packet.bytes;
            unread_id = mid;
            unread_left = chat::max_attempts;
        }
    }
    if (unread_left > 0 && packet.bytes == unread_packet) { // also when it is repeated
        --unread_left;
        if (!authenticated) taken_locked(packet);
        return ask_again_locked(unread_id);
    }
    const bool fresh = read == chat::WordContext::Read::Text && chat::valid_text(text);
    if (fresh) {
        const bool hidden = vault->state() == security::VaultState::Locked;
        acks->remember(packet.bytes, mid);
        std::printf("\n[E2EE #%u] %s\n> ", static_cast<unsigned>(mid), hidden || !console_shows_secrets ? "(текст скрыт)" : text.c_str());
        std::fflush(stdout);
        push_web_msg_locked(mid, text, "rx", channel->last_open(), static_cast<uint8_t>(path_hops));
        if (to_group && group.active() && !hidden) set_screen_notice_locked("Личное сообщение", screen::Tone::Info, 8000);
        if (hidden) screen_locked_new_msg = true;
        flush_card_locked();
        alerts->trigger(peripherals::AlertKind::MsgReceived);
        wake_screen_locked();
    }
    if (fresh || acks->repeated(packet.bytes, mid)) {
        if (!authenticated) taken_locked(packet);
        std::vector<uint8_t> receipt;
        if (channel->encrypt_ack(mid, receipt)) on_air_locked(radio_hal::EnvelopeKind::SecureAck, receipt);
    }
}

void on_receipt_locked(const radio_hal::OpaquePacket& packet, uint32_t now) {
    uint16_t id = 0;
    std::string unused;
    if (!activity.decrypt(*channel, packet, id, unused, esp_timer_get_time() / 1000)) return;
    texts_lost = 0;
    keys_restored = false; // the other radio could read us; that we can read it does not prove it
    from_friend_locked(packet);
    if ((hal->caps().air_bps < 3000) == range.far()) range.authenticated(now);
    if (!pending.active || id != pending_msg_id) return;
    pending.active = false;
    words->delivered();
    mark_web_msg_status_locked(id, "tx_ack", static_cast<uint8_t>(path_hops));
    flush_card_locked();
    alerts->trigger(peripherals::AlertKind::AckDelivered);
    std::printf("(#%u delivered E2EE)\n> ", static_cast<unsigned>(id));
    std::fflush(stdout);
}

void read_pod_locked(uint32_t now) {
    radio_hal::RxResult rx;
    while (hal->poll_rx(rx)) {
        if (rx.event == radio_hal::RxResult::Event::PodCapsUpdated) {
            on_caps_locked(rx.caps, now);
            continue;
        }
        // Local UART request, nothing goes on air: the pod reports RSSI/SNR of this packet.
        // A pod with mesh has already done it, just before the packet.
        if (!hal->caps().mesh()) to_pod(hal->build_get_caps_probe());
        switch (rx.packet.kind) {
        case radio_hal::EnvelopeKind::Sos: on_sos_locked({rx.packet.bytes.begin(), rx.packet.bytes.end()}, now); break;
        case radio_hal::EnvelopeKind::Group: on_group_packet_locked(rx.packet.bytes, now); break; // never "taken": the others need it too
        case radio_hal::EnvelopeKind::Hail: on_hail_locked(rx.packet.bytes, now); break;
        case radio_hal::EnvelopeKind::PairPacket: on_pair_packet_locked(rx.packet); break;
        case radio_hal::EnvelopeKind::SecureData: on_text_locked(rx.packet, now); break;
        case radio_hal::EnvelopeKind::SecureAck: on_receipt_locked(rx.packet, now); break;
        default: break;
        }
    }
}

// Repeats the packets of a pairing until the other radio answers or two minutes are over.
void tick_pairing_locked(uint32_t now) {
    if (!searching(pair_state_locked())) return;
    if (now - pair_active_ms >= 120000) {
        pairing->reset();
        offline.pair = security::PairState::Idle;
        stop_proximity_espnow_locked();
    } else if (!offline.enabled && now - last_pair_retry_ms >= pair_retry_period_ms) {
        // The random period keeps two radios from talking over each other every time.
        last_pair_retry_ms = now;
        pair_retry_period_ms = (1500U + dice() * 6U) * (range.far() && !espnow_active ? 3U : 1U);
        // The friend may be many radios away: without an answer give it more and more time.
        if (!espnow_active) pair_retry_period_ms += std::min<uint32_t>((now - pair_active_ms) / 8U + path_hops * 300U, 6000U);
        send_pair_packets(pairing->build_sack_or_retry(), espnow_active);
    }
}

// Everything that goes on by itself: the range, the beacon, repeats, new keys, the group, questions to the pod.
void tick_link_locked(uint32_t now) {
    const bool old_far = range.far();
    const auto old_range_state = range.state();
    range.tick(now, send_range_record);
    apply_range_change(old_far, now);
    if (old_range_state != chat::RangeAgreement::State::Failed && range.state() == chat::RangeAgreement::State::Failed)
        set_screen_notice_locked("Режим прежний: нет ответа", screen::Tone::Bad, 8000);
    if (sos.active && ordered_pod()) {
        const auto batch = sos.batch(*hal, self_id, range.far(), now);
        if (!batch.empty()) {
            range_sent_ms = now; // ignore transient CAPS for the two temporary SFs
            sos.awaiting = to_pod(batch);
        }
    }

    const auto looking = [] { return searching(pair_state_locked()) || offline.show_resume(resume->running(), channel->active()); };
    const bool looked = looking();
    tick_pairing_locked(now);
    tick_resume_locked(now);
    rotate_keys_locked(now);
    tick_group_locked(now);
    tick_people_locked(now);
    if (looked && !looking() && pair_state_locked() == security::PairState::Idle && !offline.show_channel(channel->active()))
        set_screen_notice_locked("Вторая рация не ответила", screen::Tone::Warn, 0);

    // Ask the pod for its state: a local request over the wire, nothing goes on air.
    if (now - caps_asked_ms >= 5000) {
        caps_asked_ms = now;
        to_pod(hal->build_get_caps_probe());
        send_address_locked();
        if (!pod_name.empty() && !pod_ok(now)) {
            pod_name.clear(); // announced again when it returns
            power_asked = 0;
        }
    }

    if (pending.timed_out(now, next_ack_timeout_ms, [] { to_pod(pending_wire); })) {
        mark_web_msg_status_locked(pending_msg_id, "tx_fail");
        std::printf("(#%u NOT delivered: no E2EE ACK)\n> ", static_cast<unsigned>(pending_msg_id));
        std::fflush(stdout);
        // The other radio may have lost its keys: with the ones from our card nothing has been heard yet, or it is silent again.
        std::string reply;
        if ((++texts_lost >= 2 || keys_restored) && !resume->running()) do_resume_locked(reply);
    }

    static uint32_t shown_errors = 0, shown_at = 0;
    const uint32_t errors = hal->rx_errors();
    if (errors != shown_errors && now - shown_at >= 1000) {
        shown_errors = errors;
        shown_at = now;
        set_screen_notice_locked("Ошибок Radio Bay: " + std::to_string(errors), screen::Tone::Bad, 2000);
    }
}

// The Wi-Fi goes off without a phone. Returns what has to be done after the lock is free.
WifiJob tick_wifi_locked(uint32_t now) {
    const uint32_t phone_seen = device_web::last_request_ms();
    const uint32_t current = now_ms();
    if (wifi_ap_enabled && wifi_job == WifiJob::None && net.idle_min != 0 &&
        std::min(current - phone_seen, current - wifi_on_at_ms) >= net.idle_min * 60000U) {
        plan_wifi_locked(WifiJob::Off, 0);
        set_screen_notice_locked("Wi-Fi выключен: нет телефона", screen::Tone::Info, 4000);
    }
    if (espnow_stop_at_ms != 0 && static_cast<int32_t>(now - espnow_stop_at_ms) >= 0) stop_proximity_espnow_locked();
    if (wifi_job == WifiJob::None || espnow_tx.busy() || static_cast<int32_t>(now_ms() - wifi_job_at_ms) < 0 || !device_web::app_finished()) return WifiJob::None;
    wifi_ap_enabled = false; // nobody starts the server again until it has stopped
    return std::exchange(wifi_job, WifiJob::None);
}

void radio_task(void*) {
    uint8_t raw_buf[128];
    static screen::State screen_frame; // too large for the stack; nobody else draws, so an old frame cannot come late
    for (;;) {
        const int n = radio->read_raw(raw_buf, sizeof(raw_buf), 20);
        WifiJob job = WifiJob::None;
        bool draw_screen = false;
        {
            const Locked hold;
            uint32_t now = now_ms();
            if (std::exchange(web_zeroize_requested, false)) perform_zeroize("WEB_ZEROIZE");
            if (std::exchange(flash_wipe_requested, false)) wipe_flash();
            save_keys_locked();
            save_history_locked();
            check_case_locked(now);
            check_battery_locked(now);
            tell_rear_locked(now);
            check_buttons_locked(now);
            sound_locked(now);
            for (const auto& [packet, rssi] : std::exchange(espnow_rx_queue, {})) handle_pair_progress_locked(pairing->on_packet(packet, rssi), true);
            if (n > 0) hal->feed_rx(raw_buf, static_cast<size_t>(n));
            read_pod_locked(now);
            now = now_ms(); // the steps above may have started a timer later than the first sample
            tick_link_locked(now);
            job = tick_wifi_locked(now);
            draw_screen = job == WifiJob::None && take_screen_update_locked(now_ms(), screen_frame);
        }
        if (job != WifiJob::None) {
            device_web::stop_server();
            const Locked hold;
            const bool keep_espnow = espnow_active && pairing->state() != security::PairState::Idle;
            sync_wifi_locked(false, keep_espnow);
            if (job == WifiJob::Restart && sync_wifi_locked(true, keep_espnow)) {
                wifi_on_at_ms = now_ms();
                show_qr_locked();
            }
            draw_screen = take_screen_update_locked(now_ms(), screen_frame);
        }
        if (draw_screen) display::show(screen_frame);
    }
}

// ---------------------------------------------------------------- the console on USB
void print_status_locked() {
    const auto& b = battery->last();
    std::printf("Vault=%s | Pair=%u | E2EE=%d | Pod=%s (MTU=%u) | Bat=%s (%dmV) | WiFi=%s | Lab=%d | Silent=%d\n",
                vault_state_name(vault->state()), static_cast<unsigned>(pair_state_locked()),
                offline.show_channel(channel->active()) ? 1 : 0, hal->caps().name.c_str(),
                static_cast<unsigned>(hal->effective_mtu()),
                b.badge.c_str(), b.vbat_mv,
                wifi_ap_enabled ? net.ssid : "OFF",
                guard->lab_mode() ? 1 : 0, alerts->stealth_silent() ? 1 : 0);
    std::printf("Reset=%d | Stack left: radio=%u console=%u | Heap: free=%u min=%u | Pod=%s SF%d | Resume=%d | Dictionary=%d | History=%d\n",
                static_cast<int>(esp_reset_reason()),
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(radio_handle)),
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(console_handle)),
                static_cast<unsigned>(esp_get_free_heap_size()),
                static_cast<unsigned>(esp_get_minimum_free_heap_size()), pod_ok(now_ms()) ? "ok" : "LOST",
                range.far() ? 9 : 7, (offline.enabled ? offline.resuming : resume->running()) ? 1 : 0,
                word_book.languages(), history.ready() ? static_cast<int>(history.count()) : 0);
    const auto& caps = hal->caps();
    std::printf("Power=%d dBm at the chip | Callsign=%s%s\n", static_cast<int>(caps.power_dbm), open_air() ? more.callsign : "none",
                open_air() ? " (NOTHING IS ENCRYPTED)" : "");
    std::printf("Mesh=%s | Relayed=%u | Hops=%u of %u | Latch=%d mV (armed: %d)\n",
                !caps.mesh() ? "none" : caps.relay ? "on" : "off", static_cast<unsigned>(caps.relayed), path_hops,
                static_cast<unsigned>(net.hop_limit()),
                latch_mv, guard->latch_learned_mv());
}

// A line that is no command goes to the friend as a text.
void handle_command(const std::string& line) {
    const Locked hold;
    const size_t space = std::min(line.find(' '), line.size());
    const std::string what = line.substr(0, space), arg = space < line.size() ? line.substr(space + 1) : "";
    const size_t middle = std::min(arg.find(' '), arg.size()); // two words: the first one, the rest
    const std::string first = arg.substr(0, middle), rest = middle < arg.size() ? arg.substr(middle + 1) : "";
    const auto number = [&arg] { return arg.size() < 3 && arg.find_first_not_of("0123456789") == std::string::npos ? static_cast<unsigned>(std::atoi(arg.c_str())) : 0U; };
    std::string reply;
    if (line == "/status") print_status_locked();
    else if (line == "/bat") {
        int pin_mv = 0;
        if (!guard->hw_read_battery_pin_mv(pin_mv)) reply = "ADC1_CH3 battery read unavailable";
        else {
            const auto r = battery->update(pin_mv, peripherals::hw_is_charging());
            reply = "Battery: " + r.badge + " | pin=" + std::to_string(pin_mv) + " mV | vbat=" + std::to_string(r.vbat_mv) + " mV | chrg=" + (r.charging ? "1" : "0");
        }
    } else if (line == "/wifi") do_toggle_wifi_locked(reply);
    else if (what == "/provision" && rest.empty()) reply = "Usage: /provision <normal_pin> <duress_pin>";
    else if (what == "/provision") do_provision_locked(first, rest, reply);
    else if (what == "/pin" && !arg.empty()) do_unlock_locked(arg, reply);
    else if (line == "/pair" || line == "/pair prox") begin_pairing_locked(security::PairingMedium::ProximityEspNow, reply);
    else if (line == "/pair radio") begin_pairing_locked(security::PairingMedium::RadioPod, reply);
    else if (line == "/sas") do_sas_locked(true, reply);
    else if (line == "/pod srp" || line == "/hotswap") {
        if (line == "/pod srp") hal->set_profile(radio_hal::Profile::SrpV2);
        do_hotswap_locked();
        reply = "Radio HAL: SRP v2, asking the pod; the keys stay";
    } else if (line == "/pod kiss" || line == "/pod raw") {
        hal->set_profile(line == "/pod kiss" ? radio_hal::Profile::KissTnc : radio_hal::Profile::RawTransparent);
        reply = line == "/pod kiss" ? "Radio HAL: KISS TNC 0xC0" : "Radio HAL: raw UART";
    } else if (line == "/silent") {
        set_silent_locked(!alerts->stealth_silent());
        reply = alerts->stealth_silent() ? "Stealth Silent = ON" : "Stealth Silent = OFF";
    } else if (line == "/range near" || line == "/range far") do_set_range_locked(line == "/range far", reply);
    else if (line == "/mesh on" || line == "/mesh off") do_set_relay_locked(line == "/mesh on", reply);
    else if (what == "/mesh") do_set_hops_locked(number(), reply);
    else if (what == "/keys") do_set_key_days_locked(number(), reply);
    else if (what == "/nick" && !arg.empty()) do_set_nick_locked(arg == "off" ? "" : arg, reply);
    else if (what == "/find") do_people_locked(first == "call" || first == "accept" || first == "decline" || first == "stop" ? first : "find", first, reply);
    else if (what == "/call" && !arg.empty()) do_set_callsign_locked(arg == "off" ? "" : arg, reply);
    else if (what == "/group") { // the names have no spaces here
        const size_t end = std::min(rest.find(' '), rest.size());
        do_group_locked(first, first == "create" ? rest.substr(0, end) : rest, end < rest.size() ? rest.substr(end + 1) : "", reply);
    } else if (line == "/resume") do_resume_locked(reply);
    else if (line == "/lock") do_lock_locked(reply);
    else if (line == "/panic") perform_zeroize("CONSOLE_PANIC");
    else if (line[0] == '/') reply = "Нет такой команды"; // a PIN after a slip of the finger must not go on air
    else if (!do_send_text_locked(line, reply)) refuse_locked(reply);
    if (!reply.empty()) std::printf("(%s)\n", reply.c_str());
    std::printf("> ");
    std::fflush(stdout);
}

void console_task(void*) {
    std::string line;
    std::printf("> ");
    std::fflush(stdout);
    for (;;) {
        const int c = std::fgetc(stdin);
        if (c == EOF) {
            std::clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        if (c == '\r' || c == '\n') {
            if (line.empty()) continue;
            std::printf("\n");
            handle_command(line);
            line.clear();
        } else if (c == 0x08 || c == 0x7F) {
            if (chat::pop_utf8_codepoint(line)) std::printf("\b \b");
        } else if (c >= 0x20 && line.size() < chat::max_text) {
            line.push_back(static_cast<char>(c));
            std::putchar(c);
        }
        std::fflush(stdout);
    }
}

} // namespace

esp_err_t start() {
    if (radio) return ESP_ERR_INVALID_STATE;
    const esp_err_t nvs_err = storage::init();
    if (nvs_err != ESP_OK) return nvs_err;

    static stm32::UartTransport transport;
    const esp_err_t error = transport.begin();
    if (error != ESP_OK) return error;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;

    static radio_hal::Adapter hal_inst(1, radio_hal::Profile::SrpV2);
    static security::SecurityVault vault_inst;
    static security::PairingSession pairing_inst;
    static security::RatchetChannel channel_inst;
    static security::AckCache acks_inst;
    static chat::WordContext words_inst(&word_book);
    static security::ResumeSession resume_inst;
    static tamper::Guard guard_inst(STEALTHMESH_TAMPER_LAB_MODE != 0);
    static peripherals::AlertSequencer alerts_inst;
    static peripherals::BatteryMonitor battery_inst;
    static peripherals::HandheldUi ui_inst;

    radio = &transport;
    hal = &hal_inst;
    vault = &vault_inst;
    pairing = &pairing_inst;
    channel = &channel_inst;
    acks = &acks_inst;
    words = &words_inst;
    resume = &resume_inst;
    guard = &guard_inst;
    alerts = &alerts_inst;
    battery = &battery_inst;
    ui = &ui_inst;

    uint8_t rnd[2];
    security::fill_random(rnd, sizeof(rnd)); // the first call: it seeds the generator before the ADC starts
    next_msg_id = static_cast<uint16_t>(rnd[0] | (static_cast<uint16_t>(rnd[1]) << 8U));

    load_net();
    channel->on_mark(store_mark);
    channel->set_callsign(more.callsign);
    range = chat::RangeAgreement(net.range_far != 0);

    peripherals::hw_init();
    guard->hw_begin();
    const esp_err_t screen = display::start();
    if (screen != ESP_OK) std::printf("(display unavailable: %s)\n", esp_err_to_name(screen));

    // Initial battery voltage & charge reading before drawing top bar.
    int bat_pin_mv = 0;
    if (guard->hw_read_battery_pin_mv(bat_pin_mv)) {
        battery->update(bat_pin_mv, peripherals::hw_is_charging());
    }

    // Boot-time cold-tamper check against CD4013BE [1,0] differential token on IO1.
    load_latch();
    security::VaultBlob saved{};
    const bool known = nvs_load("sm_vault", "blob", &saved, sizeof(saved));
    if (known) history.belongs_to(saved.salt);
    if (all_power_was_lost()) {
        factory_reset();
        history.remove();
        set_screen_notice_locked("Сброс: сели АКБ", screen::Tone::Warn, 0);
    } else if (known) {
        vault->load_blob(saved);
    }
    int io0_mv = 0, io1_mv = 0;
    float die_c = 25.0f;
    if (guard->hw_read_mv(io0_mv, io1_mv, die_c)) {
        const tamper::ColdStatus cs = guard->evaluate_boot_cold(io1_mv);
        last_tamper_status = tamper::cold_status_name(cs);
        latch_mv = io1_mv;
        if (vault->blob().provisioned && guard->should_zeroize_cold(cs)) {
            perform_zeroize(tamper::cold_status_name(cs));
        } else {
            calibrate_bridge(io0_mv, die_c, false);
            if (cs != tamper::ColdStatus::ArmedOk && screen_notice.empty()) {
                set_screen_notice_locked(std::string("Кокон: ") + tamper::cold_status_name(cs),
                                         screen::Tone::Warn, 6000);
            }
        }
    }

    device_web::find_app();
    if (const uint32_t size = card::open()) {
        const bool good = word_book.open(card::read, security::sha256, size);
        if (!good) screen_dict_corrupt = true;
    }

    draw_address_locked();

    // Probe swappable BLACK RADIO POD capabilities over UART1 without touching RED CORE keys.
    to_pod(hal->on_pod_hot_swap());

    if (vault->state() == security::VaultState::Locked) {
    } else if (vault->state() == security::VaultState::Uninitialized) {
    }
    const uint32_t boot_now = now_ms();
    screen::State boot_frame;
    if (take_screen_update_locked(boot_now, boot_frame, true)) display::show(boot_frame);

    std::printf("Cyber-Link 433 RED CORE %s\n", radio_name);
    std::printf("Commands: /provision <pin> <duress> | /pin <pin> | /pair [prox|radio] | /sas | "
                "/lock | /resume | /range near|far | /mesh on|off|1..15 | /keys 1..30 | /call <callsign>|off | /nick <name>|off | /find <number>|call|accept|decline|stop | /group create|invite|accept|leave|send | /wifi | /bat | /pod srp|kiss|raw | /hotswap | /silent | /status | /panic\n");

    if (xTaskCreate(radio_task, "red_core_radio", 10240, nullptr, 5, &radio_handle) != pdPASS ||
        xTaskCreate(console_task, "red_core_cli", 8192, nullptr, 4, &console_handle) != pdPASS)
        return ESP_ERR_NO_MEM;
    return ESP_OK;
}

} // namespace chat_app
