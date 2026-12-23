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
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "history.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "radio_hal.h"
#include "radio_events.h"
#include "range_agreement.h"
#include "security_core.h"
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

uint8_t self_id = 1;
uint8_t peer_id = 2;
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

uint32_t resume_started_ms = 0;
uint32_t resume_next_ms = 0;
unsigned resume_tries = 0;

uint32_t last_caps_ms = 0;
uint16_t pod_tone = 0; // what the buzzer of the pod plays
uint32_t caps_asked_ms = 0;
uint32_t range_sent_ms = 0;
uint16_t mesh_address = 0; // of this radio among the pods
bool address_told = false; // the pod has to know it before the first packet
unsigned path_hops = 0; // how many radios sent on the last packet of the other radio

constexpr uint32_t screen_off_after_ms = 60000;
uint32_t last_activity_ms = 0;
bool screen_on = true;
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
uint32_t footer_override_until_ms = 0;
bool low_bat_logged = false;
std::string last_header_line;
display::Color last_header_color = display::Color::Accent;
std::string last_footer_line;
std::string last_tamper_status = "OK";

std::vector<std::pair<std::vector<uint8_t>, int8_t>> espnow_rx_queue;
std::deque<chat::ChatEntry> web_msgs; // the last 32 entries, the card has all of them
chat::History history;
bool history_loaded = false;

uint32_t now_ms() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

peripherals::UiVaultState to_ui_vault_state(security::VaultState st) {
    switch (st) {
    case security::VaultState::Uninitialized: return peripherals::UiVaultState::Uninitialized;
    case security::VaultState::Locked: return peripherals::UiVaultState::Locked;
    case security::VaultState::Armed: return peripherals::UiVaultState::Armed;
    case security::VaultState::DecoyMode: return peripherals::UiVaultState::DecoyMode;
    case security::VaultState::Zeroized: return peripherals::UiVaultState::Zeroized;
    }
    return peripherals::UiVaultState::Zeroized;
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

security::PairState pair_state_locked() {
    return offline.enabled ? offline.pair : pairing->state();
}

void push_web_msg_locked(uint16_t id, const std::string& text, const char* status, bool open = false) {
    chat::ChatEntry entry{id, text, status};
    entry.open = open;
    chat::append_message(web_msgs, std::move(entry));
}

void mark_web_msg_status_locked(uint16_t id, const char* status) {
    for (auto it = web_msgs.rbegin(); it != web_msgs.rend(); ++it) {
        if (it->id == id && it->status == "tx_wait") {
            it->status = status;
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

// Without a clock only the time counts when the radio was on.
uint32_t key_age_s() {
    const uint32_t run = key_age.run_s + static_cast<uint32_t>((esp_timer_get_time() - key_age.since) / 1000000);
    const uint32_t now = minutes_now();
    return key_age.born_min && now > key_age.born_min ? std::max(run, (now - key_age.born_min) * 60U) : run;
}

struct KeptKeys { // the first sector of the talk on the card
    uint8_t version = 1;
    uint8_t words = 0;
    security::RatchetChannel::State channel{};
    uint32_t run_s = 0;
    uint32_t born_min = 0;
};

void card_failed_locked() {
    history.close();
    display::log("Карта не пишет: хранятся последние 32", display::Color::Warn);
}

void save_keys_locked() {
    static std::array<uint32_t, 6> saved{};
    if (!history.ready() || !channel->active()) return;
    const uint32_t age = key_age_s();
    const std::array<uint32_t, 6> state = {session_no, channel->tx_counter(), channel->rx_counter(), words->context(),
                                           age / 3600U, key_age.born_min};
    if (state == saved) return;
    KeptKeys kept;
    kept.words = words->context();
    channel->save(kept.channel);
    kept.run_s = age;
    kept.born_min = key_age.born_min;
    if (history.write_keys(kept)) saved = state;
    else card_failed_locked();
    security::secure_zero(&kept, sizeof(kept));
}

// One entry at a time: a card may be slow, and the sensors are waiting.
void save_history_locked() {
    if (!history.ready()) return;
    for (auto& entry : web_msgs) {
        if (entry.saved || !chat::History::wanted(entry)) continue;
        if (!history.write(entry)) card_failed_locked();
        return;
    }
}

// With the right PIN: the last entries come back from the card.
void open_history_locked() {
    security::Key32 master{};
    if (!vault->derive_history_key(master)) return;
    if (history.ready() || history.open()) {
        if (!history_loaded) {
            history_loaded = true;
            std::deque<chat::ChatEntry> rows;
            chat::ChatEntry entry;
            for (uint32_t place = history.count() - std::min<uint32_t>(history.count(), 32); place < history.count(); ++place)
                if (chat::History::read(master, place, entry) && !entry.text.empty()) chat::append_message(rows, entry);
            for (auto& row : web_msgs) chat::append_message(rows, std::move(row));
            web_msgs.swap(rows);
        }
        history.renew(master);
    }
    security::secure_zero(master.data(), master.size());
}

bool store_mark(const security::RatchetChannel::Mark& mark) {
    nvs_handle_t h;
    if (nvs_open("sm_sess", NVS_READWRITE, &h) != ESP_OK) return false;
    const bool ok = nvs_set_blob(h, "mark", &mark, sizeof(mark)) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool load_mark(security::RatchetChannel::Mark& mark) {
    nvs_handle_t h;
    size_t size = sizeof(mark);
    if (nvs_open("sm_sess", NVS_READONLY, &h) != ESP_OK) return false;
    const bool ok = nvs_get_blob(h, "mark", &mark, &size) == ESP_OK && size == sizeof(mark);
    nvs_close(h);
    return ok;
}

void save_vault_blob() {
    nvs_handle_t h;
    if (nvs_open("sm_vault", NVS_READWRITE, &h) != ESP_OK) return;
    const auto& b = vault->blob();
    nvs_set_blob(h, "blob", &b, sizeof(b));
    nvs_commit(h);
    nvs_close(h);
}

void save_net() {
    nvs_handle_t h;
    if (nvs_open("sm_net", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "cfg", &net, sizeof(net));
    // After the duress PIN the callsign stays only on the screen: it is the name of a person.
    if (!offline.enabled && (more.key_days != MoreSettings().key_days || open_air())) nvs_set_blob(h, "more", &more, sizeof(more));
    else nvs_erase_key(h, "more");
    nvs_commit(h);
    nvs_close(h);
}

void load_net() {
    nvs_handle_t h;
    NetSettings saved;
    size_t size = sizeof(saved);
    if (nvs_open("sm_net", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "cfg", &saved, &size) == ESP_OK && size == sizeof(saved)) net = saved;
        MoreSettings extra;
        size = sizeof(extra);
        if (nvs_get_blob(h, "more", &extra, &size) == ESP_OK && size == sizeof(extra)) more = extra;
        more.callsign[security::max_callsign] = '\0';
        nvs_close(h);
    }
    net.ssid[sizeof(net.ssid) - 1] = net.pass[sizeof(net.pass) - 1] = '\0';
    if (net.pass[0] != '\0') return;
    std::snprintf(net.ssid, sizeof(net.ssid), "CyberLink-%u", static_cast<unsigned>(self_id));
    // 32 symbols without look-alikes, 12 of them: 60 bits.
    static constexpr char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789-";
    uint8_t rnd[12];
    security::fill_random(rnd, sizeof(rnd));
    for (size_t k = 0; k < sizeof(rnd); ++k) net.pass[k] = alphabet[rnd[k] % 32U];
    save_net();
}

// What an armed latch gives on this board. A property of its resistors, not a secret.
void save_latch() {
    const int32_t mv = guard->latch_learned_mv();
    nvs_handle_t h;
    if (!mv || nvs_open("sm_vault", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "latch", &mv, sizeof(mv));
    nvs_commit(h);
    nvs_close(h);
}

void load_latch() {
    int32_t mv = 0;
    size_t size = sizeof(mv);
    nvs_handle_t h;
    if (nvs_open("sm_vault", NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_blob(h, "latch", &mv, &size) == ESP_OK && size == sizeof(mv)) guard->learn_latch(mv);
    nvs_close(h);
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

// As on the first day: no codes, no keys, no known radio, a new name and password of the Wi-Fi.
void factory_reset() {
    if (storage::erase_and_init() != ESP_OK) {
        flash_wipe_requested = true; // the radio task tries again
        return;
    }
    net = {};
    more = {};
    channel->set_callsign("");
    load_net();
}

bool load_vault_blob(security::VaultBlob& out) {
    nvs_handle_t h;
    if (nvs_open("sm_vault", NVS_READONLY, &h) != ESP_OK) return false;
    size_t sz = sizeof(out);
    const esp_err_t err = nvs_get_blob(h, "blob", &out, &sz);
    nvs_close(h);
    return err == ESP_OK && sz == sizeof(out);
}

// Remember the nominal bridge voltage so a restart during a sag cannot teach it a new normal.
void calibrate_bridge(int mv, float die_c, bool provisioning) {
    struct Reference { int mv; float die_c; };
    nvs_handle_t h;
    if (nvs_open("sm_vault", NVS_READWRITE, &h) != ESP_OK) {
        guard->calibrate(mv, die_c);
        return;
    }
    Reference ref{};
    size_t size = sizeof(ref);
    const bool saved = !provisioning && nvs_get_blob(h, "bridge", &ref, &size) == ESP_OK &&
                       size == sizeof(ref) && ref.die_c >= -40 && ref.die_c <= 125 &&
                       guard->calibrate(ref.mv, ref.die_c);
    if (!saved && guard->calibrate(mv, die_c) && vault->blob().provisioned) {
        ref = {mv, die_c};
        nvs_set_blob(h, "bridge", &ref, sizeof(ref));
        nvs_commit(h);
    }
    nvs_close(h);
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
    if (qr_shown_ms != 0) display::hide_qr();
    qr_shown_ms = 0;
}

void show_qr_locked() {
    qr::Matrix code;
    if (!qr::encode(qr::wifi_login(net.ssid, net.pass), code)) return;
    wake_screen_locked();
    display::show_qr(code, std::string("Сеть: ") + net.ssid, net.pass);
    qr_shown_ms = now_ms();
}

// Told again every few seconds: the pod may be restarted.
void send_address_locked() {
    const auto wire = hal->build_pod_address(mesh_address, net.hop_limit());
    if (wire.empty()) return; // the pod has not introduced itself yet
    radio->send_raw(wire.data(), wire.size());
    address_told = true;
}

// A new number after every start and erase: nobody on air can tell that it is the same radio.
void draw_address_locked() {
    uint8_t rnd[2];
    do {
        security::fill_random(rnd, sizeof(rnd));
        mesh_address = static_cast<uint16_t>(rnd[0] | (rnd[1] << 8));
    } while (mesh_address == 0);
    address_told = false;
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
            radio_hal::OpaquePacket op{radio_hal::EnvelopeKind::PairPacket, self_id, p};
            std::vector<uint8_t> wire;
            if (hal->encode_tx(op, wire)) radio->send_raw(wire.data(), wire.size());
        }
    }
}

void update_header_line_locked(bool force) {
    const auto& reading = battery->last();
    std::string line = peripherals::BatteryMonitor::format_header_line(self_id, reading);
    const bool full = hal->caps().power_dbm == full_dbm;
    if (open_air() || full) { // nobody may forget it
        line = (open_air() ? std::string(more.callsign) : "Cyber-Link") + (full ? " 1Вт" : "") + (open_air() ? " ОТКРЫТО" : "");
        if (reading.present) line += " " + std::to_string(reading.percent) + "%";
    }
    const display::Color col = reading.low_battery
                                   ? display::Color::Bad
                                   : open_air() || full ? display::Color::Warn
                                   : (reading.charging ? display::Color::Good : display::Color::Accent);
    if (force || line != last_header_line || col != last_header_color) {
        last_header_line = line;
        last_header_color = col;
        display::set_line(0, line, col);
    }
}

peripherals::UiContext current_ui_context_locked() {
    peripherals::UiContext ctx;
    ctx.vault_state = to_ui_vault_state(vault->state());
    ctx.waiting_sas = (pairing->state() == security::PairState::WaitSasConfirm);
    ctx.sas_code = ctx.waiting_sas ? pairing->sas_string() : std::string();
    ctx.e2ee_active = offline.show_channel(channel->active());
    ctx.wifi_ap_on = wifi_ap_enabled;
    ctx.stealth_silent = alerts->stealth_silent();
    ctx.range_far = range.far();
    ctx.sos = sos.active;
    ctx.now_ms = now_ms();
    return ctx;
}

void update_footer_line_locked(uint32_t now, bool force) {
    if (!force && !ui->confirming_sos() && now < footer_override_until_ms) return;
    const auto ctx = current_ui_context_locked();
    const std::string line = ui->footer_line(ctx);
    if (force || line != last_footer_line) {
        last_footer_line = line;
        const display::Color col = (ctx.vault_state == peripherals::UiVaultState::Zeroized)
                                       ? display::Color::Bad
                                       : (ctx.waiting_sas || ui->is_composing()
                                              ? display::Color::Accent
                                              : display::Color::Warn);
        display::set_line(3, line, col);
    }
}

void ask_power_locked();

void perform_zeroize(const char* reason) {
    uint8_t noise[32];
    security::fill_random(noise, sizeof(noise));
    sos = {};
    vault->zeroize(noise);
    more = {};
    channel->set_callsign("");
    wipe_flash(); // before anything that can wait
    history.remove();
    device_web::end_session();
    offline = {};
    resume->clear();
    clear_channel_locked();
    pairing->reset();
    web_msgs.clear();
    pending.active = false;
    pending_text.clear();
    pending_wire.clear();
    unread_packet.clear();
    words->reset();
    hide_qr_locked();
    plan_wifi_locked(WifiJob::Off, 500); // lets the phone get its reply
    wake_screen_locked();
    last_tamper_status = std::string("ZEROIZE: ") + reason;
    alerts->trigger(peripherals::AlertKind::TamperAlarm);
    std::printf("\n!!! ZEROIZE EXECUTED (%s) !!!\n> ", reason);
    std::fflush(stdout);
    display::clear_log();
    display::set_line(2, std::string("ZEROIZE: ") + reason, display::Color::Bad);
    display::log("КЛЮЧИ УНИЧТОЖЕНЫ: " + std::string(reason), display::Color::Bad);
    ask_power_locked();
    update_footer_line_locked(now_ms(), true);
}

// The rotary encoder enters exactly four digits: a longer PIN could not be typed after a reboot.
bool four_digits(const std::string& pin) {
    return pin.size() == 4 && pin.find_first_not_of("0123456789") == std::string::npos;
}

// The other radio's long-term key, encrypted so that nobody can replace it in flash.
void save_peer_locked(const security::Key32& peer) {
    std::vector<uint8_t> blob(4), sealed;
    security::fill_random(blob.data(), 4); // the chunk number makes the nonce: never reuse it
    uint32_t chunk = 0;
    std::memcpy(&chunk, blob.data(), 4);
    if (!vault->encrypt_storage_chunk(chunk, {peer.begin(), peer.end()}, sealed)) return;
    blob.insert(blob.end(), sealed.begin(), sealed.end());
    nvs_handle_t h;
    if (nvs_open("sm_peer", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "key", blob.data(), blob.size());
    nvs_commit(h);
    nvs_close(h);
}

bool load_peer_locked(security::Key32& peer) {
    uint8_t blob[4 + 32 + 16];
    size_t size = sizeof(blob);
    nvs_handle_t h;
    if (nvs_open("sm_peer", NVS_READONLY, &h) != ESP_OK) return false;
    const esp_err_t err = nvs_get_blob(h, "key", blob, &size);
    nvs_close(h);
    uint32_t chunk = 0;
    std::memcpy(&chunk, blob, 4);
    std::vector<uint8_t> plain;
    if (err != ESP_OK || size != sizeof(blob) ||
        !vault->decrypt_storage_chunk(chunk, {blob + 4, blob + sizeof(blob)}, plain)) {
        return false;
    }
    std::copy(plain.begin(), plain.end(), peer.begin());
    return true;
}

void configure_resume_locked(const security::Key32& peer) {
    security::Key32 priv{}, pub{};
    if (!vault->derive_identity_x25519(priv, pub)) return;
    resume->configure(self_id, peer_id, priv, peer);
    resume_peer_fp = security::key_fingerprint(peer);
    security::secure_zero(priv.data(), priv.size());
}

// Without this our own pod would send the packet on as if it were for somebody else.
void taken_locked(const radio_hal::OpaquePacket& packet) {
    const auto wire = hal->build_pod_taken(packet);
    if (!wire.empty()) radio->send_raw(wire.data(), wire.size());
}

std::string path_text() {
    return path_hops == 0 ? std::string() : " через " + std::to_string(path_hops);
}

void send_resume_locked(const std::vector<uint8_t>& packet) {
    if (packet.empty()) return;
    radio_hal::OpaquePacket op{radio_hal::EnvelopeKind::PairPacket, self_id, packet};
    std::vector<uint8_t> wire;
    if (hal->encode_tx(op, wire)) radio->send_raw(wire.data(), wire.size());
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
    display::set_line(2, "Восстанавливаю связь...", display::Color::Warn);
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
}

// After a restart the talk goes on with the keys from the card, the other radio need not be near.
bool restore_keys_locked() {
    security::Key32 master{};
    KeptKeys kept;
    security::RatchetChannel::Mark mark;
    const bool ok = history.ready() && load_mark(mark) && vault->derive_history_key(master) &&
                    chat::History::read_keys(master, kept) && kept.version == 1 && channel->load(kept.channel, mark);
    security::secure_zero(master.data(), master.size());
    if (ok) {
        begin_talk_locked(resume_peer_fp);
        words->restart(kept.words);
        key_age = {kept.run_s, kept.born_min, esp_timer_get_time()};
        keys_restored = true;
        display::set_line(2, "Ключи с карты, связь готова", display::Color::Good);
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
    alerts->trigger(peripherals::AlertKind::SasConfirmed);
    display::set_line(2, "E2EE канал активен (AES)", display::Color::Good);
}

// Call on a timer. Two radios that got out of step meet again when one starts with a new key.
void tick_resume_locked(uint32_t now) {
    if (offline.enabled) {
        if (offline.resuming && now - resume_started_ms >= 600000) {
            offline.resuming = false;
            if (!offline.had_channel) display::set_line(2, "Вторая рация не ответила", display::Color::Warn);
        }
        return;
    }
    if (!resume->running() || static_cast<int32_t>(now - resume_next_ms) < 0) return;
    if (now - resume_started_ms >= 600000) {
        resume->stop();
        if (!channel->active()) display::set_line(2, "Вторая рация не ответила", display::Color::Warn);
        return;
    }
    if (++resume_tries % 4 == 0) begin_resume_locked();
    send_resume_locked(resume->packet());
    uint8_t jitter = 0;
    security::fill_random(&jitter, 1);
    resume_next_ms = now + (3000U << std::min(resume_tries / 2U, 4U)) + jitter * 8U;
}

// The old keys work on until the other radio is near. The shorter period of the two radios counts.
void rotate_keys_locked(uint32_t now) {
    const bool pairing_now = pairing->state() != security::PairState::Idle && !pair_done;
    if (!channel->active() || !resume->configured() || resume->running() || pending.active || pairing_now ||
        key_age_s() < more.key_days * 86400U || (rotate_tried_ms != 0 && now - rotate_tried_ms < 3600000U)) return;
    rotate_tried_ms = now | 1U;
    std::string reply;
    do_resume_locked(reply);
    display::set_line(2, "Пора менять ключи, ищу рацию", display::Color::Warn);
}

void on_resume_packet_locked(const radio_hal::OpaquePacket& packet) {
    const bool was_running = resume->running();
    uint8_t ent[32];
    security::fill_random(ent, sizeof(ent));
    const auto reply = resume->on_packet(packet.bytes, ent);
    if (!reply.empty()) {
        taken_locked(packet);
        path_hops = hal->caps().hops;
    }
    send_resume_locked(reply);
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
        display::log("Связь восстановлена", display::Color::Good);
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
    display::set_line(2, "Ключи созданы, нужен /pair", display::Color::Good);
    display::log("Хранилище создано, кокон взведён", display::Color::Good);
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
        nvs_handle_t h;
        size_t size = 0;
        if (nvs_open("sm_peer", NVS_READONLY, &h) == ESP_OK) {
            if (nvs_get_blob(h, "key", nullptr, &size) != ESP_OK) size = 0;
            nvs_close(h);
        }
        offline.enter(channel->active(), size == 4 + 32 + 16, pairing->state());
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
        history.remove();
        display::clear_log();
    }
    if (opened) open_history_locked();
    if (opened && (st == security::VaultState::Armed || offline.enabled)) {
        alerts->trigger(peripherals::AlertKind::PodReady);
        display::set_line(2, offline.show_channel(channel->active()) ? "Открыто" : "Открыто: спарьте 2.4/433",
                          display::Color::Good);
        security::Key32 peer{};
        if (offline.enabled && !offline.had_channel && offline.saved_peer) do_resume_locked(reply_out);
        if (st == security::VaultState::Armed && !resume->configured() && load_peer_locked(peer)) {
            configure_resume_locked(peer);
            if (!channel->active() && !restore_keys_locked()) do_resume_locked(reply_out);
        }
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
    display::set_line(2, buf, display::Color::Bad);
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
    display::clear_log();
    display::set_line(2, "Заблокировано: введите PIN", display::Color::Warn);
    reply_out = "Рация заблокирована";
    return true;
}

bool begin_pairing_locked(security::PairingMedium medium, std::string& reply_out) {
    if (vault->state() != security::VaultState::Armed && vault->state() != security::VaultState::DecoyMode) {
        reply_out = "Сначала разблокируйте PIN";
        display::set_line(2, reply_out, display::Color::Warn);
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
        const auto pkts = pairing->start(self_id, peer_id, medium, priv, ent, mtu);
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
    display::set_line(2, prox ? "Спаривание 2.4ГГц (рядом)" : "Спаривание по 433 МГц...",
                      display::Color::Warn);
    reply_out = prox ? "Спаривание 2.4 ГГц запущено" : "Спаривание 433 МГц запущено";
    return true;
}

void handle_pair_progress_locked(const std::vector<std::vector<uint8_t>>& replies, bool via_espnow) {
    if (!replies.empty()) send_pair_packets(replies, via_espnow);
    const auto st = pairing->state();
    if (st == security::PairState::MitmDetected) {
        stop_proximity_espnow_locked();
        alerts->trigger(peripherals::AlertKind::TamperAlarm);
        display::set_line(2, "ТРЕВОГА: ПОДМЕНА (MITM)!", display::Color::Bad);
        std::printf("\n!!! MITM DETECTED during key exchange !!!\n> ");
        std::fflush(stdout);
    } else if (st == security::PairState::WaitSasConfirm) {
        const std::string sas = pairing->sas_string();
        display::set_line(2, "Сверь SAS: " + sas, display::Color::Accent);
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
                save_peer_locked(peer);
                configure_resume_locked(peer);
            }
            // The other radio may still miss our confirmation and ask for it again.
            if (espnow_active) espnow_stop_at_ms = now_ms() + 10000;
            display::log("Сессия E2EE активна", display::Color::Good);
            std::printf("\n>>> SECURE SESSION ACTIVE (AES-256-CCM + HKDF Ratchet) <<<\n> ");
            std::fflush(stdout);
        }
    }
    update_footer_line_locked(now_ms(), true);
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
        display::set_line(2, "Спаривание отменено", display::Color::Warn);
        reply_out = "Спаривание отменено";
        update_footer_line_locked(now_ms(), true);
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
    uint8_t jitter = 0;
    security::fill_random(&jitter, 1);
    // The way may have become longer than last time: every new attempt allows one more radio on it.
    const unsigned retries = pending.active ? static_cast<unsigned>(pending.attempts) - 1U : 0U;
    const unsigned hops = hal->caps().mesh() ? std::min<unsigned>(path_hops + retries, net.hop_limit()) : 0U;
    // In a crowded air a hasty retry only makes it worse.
    const unsigned load = hal->caps().load;
    return hal->recommended_ack_timeout_ms(hops) + load * 800U + jitter * 6U * (1U + load);
}

// Shortens, encrypts and sends the text. `plain` leaves it as it is, and so does the callsign mode: there anybody
// must be able to read it.
bool transmit_text_locked(uint16_t id, const std::string& text, bool plain) {
    std::vector<uint8_t> enc;
    plain = plain || open_air();
    if (plain) words->skip();
    if (!channel->encrypt_message(id, plain ? text : words->send(text, channel->tx_counter()), enc)) return false;
    radio_hal::OpaquePacket op{radio_hal::EnvelopeKind::SecureData, self_id, enc};
    return hal->encode_tx(op, pending_wire) && radio->send_raw(pending_wire.data(), pending_wire.size()) == ESP_OK;
}

// The other radio could not resolve a word of our message: send the same message again, first without
// references and then without any coding.
void resend_text_locked(uint16_t id) {
    if (!pending.active || id != pending_msg_id || pending_asked >= 2) return;
    if (transmit_text_locked(id, pending_text, ++pending_asked == 2)) pending.start(now_ms(), next_ack_timeout_ms());
}

void ask_again_locked(uint16_t id) {
    radio_hal::OpaquePacket op{radio_hal::EnvelopeKind::SecureData, self_id, {}};
    std::vector<uint8_t> wire;
    if (channel->encrypt_message(0, words->request(id), op.bytes) && hal->encode_tx(op, wire))
        radio->send_raw(wire.data(), wire.size());
}

bool do_send_text_locked(const std::string& text, std::string& reply_out) {
    if (vault->state() == security::VaultState::Locked) {
        reply_out = "Сначала разблокируйте PIN";
        return false;
    }
    const bool talking = offline.show_channel(channel->active());
    if (!talking && (offline.enabled ? offline.saved_peer : resume->configured())) {
        if (!(offline.enabled ? offline.resuming : resume->running())) do_resume_locked(reply_out);
        reply_out = "Связь восстанавливается, подождите";
        return false;
    }
    if (!talking) {
        reply_out = "Нет E2EE сессии: сначала спарьте";
        display::set_line(2, "Сначала выполните спаривание", display::Color::Warn);
        return false;
    }
    if (pending.active) {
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
    display::log("> " + text, display::Color::Text);
    display::set_line(2, (open_air() ? "Отправлено ОТКРЫТО #" : "Отправлено E2EE #") + std::to_string(mid), display::Color::Warn);
    reply_out = "Передано в эфир #" + std::to_string(mid);
    return true;
}

bool do_toggle_wifi_locked(std::string& reply_out) {
    if (wifi_ap_enabled) {
        hide_qr_locked();
        plan_wifi_locked(WifiJob::Off, 300);
        display::log("Wi-Fi выключен", display::Color::Dim);
        reply_out = "Wi-Fi выключается";
        return true;
    }
    if (!sync_wifi_locked(true, espnow_active)) {
        reply_out = "Ошибка запуска Wi-Fi";
        display::set_line(2, reply_out, display::Color::Bad);
        return false;
    }
    wifi_on_at_ms = now_ms();
    display::log(std::string("Wi-Fi: ") + net.ssid, display::Color::Accent);
    display::log(std::string("Пароль: ") + net.pass, display::Color::Accent);
    display::log("Чат: http://192.168.4.1", display::Color::Good);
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
    const auto wire = hal->build_pod_config(caps.freq_hz, power, range.far() ? 9 : 7);
    if (!wire.empty()) radio->send_raw(wire.data(), wire.size());
    return true;
}

// At once, not with the next answer of the pod.
void ask_power_locked() {
    power_asked = 0;
    if (!hal->caps().discovered) return;
    range_sent_ms = now_ms() - 1000;
    send_range_locked(now_ms());
    const auto wire = hal->build_pod_relay(wanted_relay());
    if (!wire.empty()) radio->send_raw(wire.data(), wire.size());
    update_header_line_locked(true);
}

bool ordered_pod() {
    constexpr uint8_t required = radio_hal::caps_flag_sf_ctrl | radio_hal::caps_flag_ordered_tx;
    return hal->profile() == radio_hal::Profile::SrpV2 && hal->caps().discovered &&
           (hal->caps().flags & required) == required && pod_ok(now_ms());
}

bool send_range_record(const std::string& record) {
    if (!ordered_pod() || (hal->caps().air_bps < 3000) != range.far()) return false;
    if (offline.enabled) return offline.had_channel;
    radio_hal::OpaquePacket op{radio_hal::EnvelopeKind::SecureData, self_id, {}};
    std::vector<uint8_t> wire;
    return channel->encrypt_message(0, record, op.bytes) && hal->encode_tx(op, wire) &&
           radio->send_raw(wire.data(), wire.size()) == ESP_OK;
}

void apply_range_change(bool previous, uint32_t now) {
    if (previous == range.far()) return;
    range_sent_ms = now - 1000;
    send_range_locked(now);
}

bool do_set_range_locked(bool far, std::string& reply_out) {
    if (!offline.show_channel(channel->active()) || !ordered_pod() || range.busy() || pending.active || far == range.far()) {
        reply_out = "Нужны свободный канал, новый модуль и другой режим";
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
    const auto wire = hal->build_pod_relay(on);
    radio->send_raw(wire.data(), wire.size());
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
        reply_out = "Для SOS нужен исправный обновлённый радиомодуль";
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
    display::set_line(2, reply_out, display::Color::Warn);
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
bool do_set_callsign_locked(std::string sign, std::string& reply_out) {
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
    if (!sign.empty() && (pending.active || sos.active || range.busy())) {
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
    display::set_line(2, sign.empty() ? "Шифрование включено" : "Текст ОТКРЫТ для всех", display::Color::Warn);
    return true;
}

void do_hotswap_locked() {
    pod_name.clear();
    power_asked = 0;
    const auto probe = hal->on_pod_hot_swap();
    if (!probe.empty()) radio->send_raw(probe.data(), probe.size());
    display::set_line(1, "Поиск Radio Pod...", display::Color::Warn);
    display::log("Переопрос Radio Pod (ключи целы)", display::Color::Dim);
}

void do_toggle_silent_locked() {
    const bool next_silent = !alerts->stealth_silent();
    alerts->set_stealth_silent(next_silent);
    display::set_line(2, next_silent ? "Режим: STEALTH SILENT" : "Режим: Звук + Вибро",
                      display::Color::Dim);
}

void append_entry_json(std::string& json, const chat::ChatEntry& entry) {
    if (json.back() != '[') json.push_back(',');
    json += "{\"id\":" + std::to_string(static_cast<unsigned>(entry.id));
    json += ",\"st\":\"" + device_web::json_escape(entry.status) + "\"";
    if (entry.old) json += ",\"old\":true";
    if (entry.open) json += ",\"open\":true";
    json += ",\"text\":\"" + device_web::json_escape(entry.text) + "\"}";
}

// How many entries lie on the card before the ones in the memory.
uint32_t older_entries_locked() {
    if (!history.ready()) return 0;
    for (const auto& entry : web_msgs)
        if (entry.place != chat::ChatEntry::nowhere) return entry.place;
    return history.count();
}

// A client without a session sees an open radio as locked: it has to enter the PIN itself.
std::string build_web_state_json(bool authorized) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const auto& bat = battery->last();
    const auto real_state = vault->state();
    const bool open = real_state == security::VaultState::Armed || real_state == security::VaultState::DecoyMode;
    const auto shown_state = (open && !authorized) ? security::VaultState::Locked : real_state;
    const bool visible = open && authorized;
    const bool wait_sas = visible && (pairing->state() == security::PairState::WaitSasConfirm);
    std::string json = "{";
    json += "\"node\":" + std::to_string(static_cast<unsigned>(self_id));
    json += ",\"peer\":" + std::to_string(static_cast<unsigned>(peer_id));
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
    if (visible) json += ",\"older\":" + std::to_string(older_entries_locked());
    json += ",\"msgs\":[";
    if (visible)
        for (const auto& entry : web_msgs) append_entry_json(json, entry);
    json += "]}";
    xSemaphoreGive(lock);
    return json;
}

bool web_cb_key_days(unsigned days, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_set_key_days_locked(days, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_callsign(const std::string& sign, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_set_callsign_locked(sign, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

void web_cb_clock(unsigned minutes) {
    xSemaphoreTake(lock, portMAX_DELAY);
    clock_min = minutes - static_cast<uint32_t>(esp_timer_get_time() / 60000000);
    if (key_age.born_min == 0) key_age.born_min = minutes - key_age_s() / 60U;
    xSemaphoreGive(lock);
}

bool web_cb_history(unsigned before, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    security::Key32 master{};
    bool ok = true;
    uint32_t place = 0;
    std::string json;
    // After the duress PIN there is nothing older, as on a radio without a card.
    if (history.ready() && vault->derive_history_key(master)) {
        const uint32_t end = std::min<uint32_t>(before, history.count());
        place = end - std::min<uint32_t>(end, 32);
        json = "[";
        chat::ChatEntry entry;
        for (uint32_t k = place; ok && k < end; ++k) {
            ok = chat::History::read(master, k, entry);
            if (ok && !entry.text.empty()) append_entry_json(json, entry);
        }
        security::secure_zero(master.data(), master.size());
    } else {
        json = "[";
    }
    xSemaphoreGive(lock);
    reply_out = ok ? "{\"first\":" + std::to_string(place) + ",\"msgs\":" + json + "]}" : "Карта не отвечает";
    return ok;
}

bool web_cb_sos(bool active, const std::string& msg, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const auto st = vault->state();
    const bool open = st == security::VaultState::Armed || st == security::VaultState::DecoyMode;
    if (!open) reply_out = "Сначала разблокируйте PIN";
    const bool ok = open && do_sos_locked(active, msg, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_send(const std::string& text, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_send_text_locked(text, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_pair(bool via_radio_pod, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = begin_pairing_locked(
        via_radio_pod ? security::PairingMedium::RadioPod : security::PairingMedium::ProximityEspNow,
        reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_sas(bool confirm, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_sas_locked(confirm, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_pin(const std::string& pin, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_unlock_locked(pin, reply_out);
    if (ok) device_web::open_session(); // under the lock: a radio that locks at this moment closes it again
    update_footer_line_locked(now_ms(), true);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_provision(const std::string& pin1, const std::string& pin2, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_provision_locked(pin1, pin2, reply_out);
    if (ok) device_web::open_session();
    update_footer_line_locked(now_ms(), true);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_stealth(bool silent, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    alerts->set_stealth_silent(silent);
    display::set_line(2, silent ? "Режим: STEALTH SILENT" : "Режим: Звук + Вибро", display::Color::Dim);
    xSemaphoreGive(lock);
    reply_out = silent ? "Тихий режим включён" : "Звук и вибро включены";
    return true;
}

bool web_cb_haptic_test(std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    alerts->trigger(peripherals::AlertKind::PairStart);
    xSemaphoreGive(lock);
    reply_out = "Тестовый сигнал вибро/зуммера подан";
    return true;
}

bool web_cb_lock(std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_lock_locked(reply_out);
    update_footer_line_locked(now_ms(), true);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_wifi(const std::string& ssid, const std::string& pass, unsigned idle_min, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_set_wifi_locked(ssid, pass, idle_min, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_wifi_off(std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    plan_wifi_locked(WifiJob::Off, 700);
    xSemaphoreGive(lock);
    reply_out = "Wi-Fi рации выключается";
    return true;
}

bool web_cb_range(bool far, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_set_range_locked(far, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_relay(bool on, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_set_relay_locked(on, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_hops(unsigned limit, std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_set_hops_locked(limit, reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_resume(std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool ok = do_resume_locked(reply_out);
    xSemaphoreGive(lock);
    return ok;
}

bool web_cb_zeroize(std::string& reply_out) {
    xSemaphoreTake(lock, portMAX_DELAY);
    web_zeroize_requested = true;
    xSemaphoreGive(lock);
    reply_out = "Ключи уничтожаются, Wi-Fi будет выключен";
    return true;
}

device_web::Callbacks make_web_callbacks() {
    device_web::Callbacks c;
    c.get_state_json = build_web_state_json;
    c.on_sos = web_cb_sos;
    c.on_send = web_cb_send;
    c.on_pair = web_cb_pair;
    c.on_sas = web_cb_sas;
    c.on_pin = web_cb_pin;
    c.on_provision = web_cb_provision;
    c.on_stealth = web_cb_stealth;
    c.on_haptic_test = web_cb_haptic_test;
    c.on_history = web_cb_history;
    c.on_key_days = web_cb_key_days;
    c.on_callsign = web_cb_callsign;
    c.on_clock = web_cb_clock;
    c.on_lock = web_cb_lock;
    c.on_wifi = web_cb_wifi;
    c.on_wifi_off = web_cb_wifi_off;
    c.on_range = web_cb_range;
    c.on_relay = web_cb_relay;
    c.on_hops = web_cb_hops;
    c.on_resume = web_cb_resume;
    c.on_zeroize = web_cb_zeroize;
    return c;
}

void radio_task(void*) {
    uint8_t raw_buf[128];
    uint32_t shown_errors = 0;
    uint32_t shown_at = 0;

    for (;;) {
        const int n = radio->read_raw(raw_buf, sizeof(raw_buf), 20);

        xSemaphoreTake(lock, portMAX_DELAY);

        uint32_t now = now_ms();
        if (web_zeroize_requested) {
            web_zeroize_requested = false;
            perform_zeroize("WEB_ZEROIZE");
        }
        if (flash_wipe_requested) {
            flash_wipe_requested = false;
            wipe_flash();
        }

        save_keys_locked();
        save_history_locked();

        // 1. Poll physical 0.01mm tamper bridge & PANIC button every 20 ms.
        if (now - last_tamper_ms >= 20) {
            last_tamper_ms = now;
            int io0_mv = 0, io1_mv = 0;
            float die_c = 25.0f;
            if (guard->hw_read_mv(io0_mv, io1_mv, die_c)) {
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
                    display::set_line(2, "Питание в норме", display::Color::Good);
                }
                if (ev != tamper::LiveEvent::None) {
                    last_tamper_status = tamper::live_event_name(ev);
                    const auto state = vault->state();
                    const bool has_keys = state == security::VaultState::Locked ||
                                          state == security::VaultState::Armed ||
                                          state == security::VaultState::DecoyMode;
                    if (state == security::VaultState::Zeroized && guard->should_lock(ev)) {
                        // The screen says why the keys are gone; there is nothing left to lock.
                    } else if (guard->should_lock(ev) && !has_keys) {
                        display::set_line(2, ev == tamper::LiveEvent::WeakCell ? "Замените CR2032" : "Зарядите АКБ",
                                          display::Color::Warn);
                    } else if (guard->should_lock(ev)) {
                        std::string reply;
                        do_lock_locked(reply);
                        display::set_line(2, ev == tamper::LiveEvent::WeakCell ?
                            "Замените CR2032. Введите PIN" : "Зарядите АКБ. Введите PIN", display::Color::Warn);
                        wake_screen_locked();
                    } else if (guard->should_zeroize(ev)) {
                        if (has_keys) perform_zeroize(tamper::live_event_name(ev));
                    } else if (ev != lab_event && now - lab_shown_ms >= 10000) {
                        // Once: a board without the sensor reports it forever and would hide the menu.
                        lab_event = ev;
                        lab_shown_ms = now;
                        display::set_line(3, std::string("LAB: ") + tamper::live_event_name(ev),
                                          display::Color::Bad);
                        footer_override_until_ms = now + 2000;
                        last_footer_line.clear(); // to be drawn again after that
                    }
                }
            }
        }

        // 2. Poll 18650 battery divider (IO3) and TP4056 CHRG (IO11) every 1000 ms.
        if (now - last_bat_ms >= 1000) {
            last_bat_ms = now;
            int bat_pin_mv = 0;
            if (guard->hw_read_battery_pin_mv(bat_pin_mv)) {
                const auto r = battery->update(bat_pin_mv, peripherals::hw_is_charging());
                update_header_line_locked(false);
                if (r.low_battery && !low_bat_logged) {
                    low_bat_logged = true;
                    display::log("Низкий заряд 18650: " + r.badge, display::Color::Bad);
                } else if (!r.low_battery) {
                    low_bat_logged = false;
                }
            }
        }

        // 3. Poll EC11 rotary encoder, OK switch (IO10), and BOOT/PAIR (IO9) + drive HandheldUi.
        int8_t enc_delta = 0;
        peripherals::ButtonEvent enc_sw = peripherals::ButtonEvent::None;
        peripherals::ButtonEvent pair_btn = peripherals::ButtonEvent::None;
        peripherals::hw_poll_inputs(now, enc_delta, enc_sw, pair_btn);

        // The first touch only lights the screen or closes the QR code.
        if (enc_delta != 0 || enc_sw != peripherals::ButtonEvent::None || pair_btn != peripherals::ButtonEvent::None) {
            const bool swallow = !screen_on || qr_shown_ms != 0;
            hide_qr_locked();
            wake_screen_locked();
            if (swallow) {
                enc_delta = 0;
                enc_sw = pair_btn = peripherals::ButtonEvent::None;
            }
        }
        if (qr_shown_ms != 0 && (now - qr_shown_ms > 120000 || device_web::last_request_ms() > qr_shown_ms)) {
            hide_qr_locked();
        }
        const auto ui_ctx = current_ui_context_locked();
        if (ui_ctx.waiting_sas || qr_shown_ms != 0) wake_screen_locked();
        // A step above may have touched the screen later than `now` was read.
        if (screen_on && now_ms() - last_activity_ms > screen_off_after_ms) {
            screen_on = false;
            display::set_backlight(false);
        }
        const auto act = ui->step(ui_ctx, enc_delta, enc_sw, pair_btn);
        if (act.kind != peripherals::UiAction::Kind::None) {
            std::string reply;
            switch (act.kind) {
            case peripherals::UiAction::Kind::ProvisionPins:
                do_provision_locked(act.arg1, act.arg2, reply);
                break;
            case peripherals::UiAction::Kind::UnlockPin:
                do_unlock_locked(act.arg1, reply);
                break;
            case peripherals::UiAction::Kind::ConfirmSas:
                do_sas_locked(true, reply);
                break;
            case peripherals::UiAction::Kind::CancelPair:
                do_sas_locked(false, reply);
                break;
            case peripherals::UiAction::Kind::PairProximity:
                begin_pairing_locked(security::PairingMedium::ProximityEspNow, reply);
                break;
            case peripherals::UiAction::Kind::PairRadio:
                begin_pairing_locked(security::PairingMedium::RadioPod, reply);
                break;
            case peripherals::UiAction::Kind::SendText:
                do_send_text_locked(act.arg1, reply);
                break;
            case peripherals::UiAction::Kind::ToggleWifi:
                do_toggle_wifi_locked(reply);
                break;
            case peripherals::UiAction::Kind::HotSwapPod:
                do_hotswap_locked();
                break;
            case peripherals::UiAction::Kind::ToggleSilent:
                do_toggle_silent_locked();
                break;
            case peripherals::UiAction::Kind::Lock:
                do_lock_locked(reply);
                break;
            case peripherals::UiAction::Kind::ShowQr:
                if (wifi_ap_enabled) show_qr_locked();
                else do_toggle_wifi_locked(reply);
                break;
            case peripherals::UiAction::Kind::ToggleSos:
                if (!do_sos_locked(!sos.active, "", reply)) display::log(reply, display::Color::Bad);
                break;
            case peripherals::UiAction::Kind::ToggleRange:
                if (!do_set_range_locked(!range.far(), reply)) display::log(reply, display::Color::Bad);
                break;
            case peripherals::UiAction::Kind::None:
                break;
            }
            if (!reply.empty()) {
                std::printf("\n(UI: %s)\n> ", reply.c_str());
                std::fflush(stdout);
            }
        }
        update_footer_line_locked(now, false);
        const auto alert = alerts->tick(now);
        peripherals::hw_apply_alert(alert);
        if (alert.tone_hz != pod_tone) { // a radio without its own buzzer sounds with the one of the pod
            pod_tone = alert.tone_hz;
            const auto sound = hal->build_pod_sound(alert.tone_hz, alert.step_ms);
            if (alert.tone_hz && pod_ok(now) && !sound.empty()) radio->send_raw(sound.data(), sound.size());
        }

        // 4. Process incoming proximity ESP-NOW pairing frames.
        if (!espnow_rx_queue.empty()) {
            auto batch = std::move(espnow_rx_queue);
            espnow_rx_queue.clear();
            for (const auto& item : batch) {
                const auto replies = pairing->on_packet(item.first, item.second);
                handle_pair_progress_locked(replies, true);
            }
        }

        // 5. Process incoming bytes from modular BLACK RADIO POD over UART1.
        if (n > 0) hal->feed_rx(raw_buf, static_cast<size_t>(n));
        radio_hal::RxResult rx;
        while (hal->poll_rx(rx)) {
            if (rx.event == radio_hal::RxResult::Event::PodCapsUpdated) {
                last_caps_ms = now;
                if (!address_told) send_address_locked();
                if ((rx.caps.flags & radio_hal::caps_flag_sos_tx) && sos.transmitted()) {
                    push_web_msg_locked(next_msg_id++, sos.message, "sos_tx");
                }
                const bool is_far = rx.caps.air_bps < 3000;
                const bool power = (rx.caps.flags & radio_hal::caps_flag_power_ctrl) && rx.caps.power_dbm != wanted_dbm();
                if (!power) power_asked = 0;
                if (((rx.caps.flags & radio_hal::caps_flag_sf_ctrl) && is_far != range.far()) || (power && power_asked < 5)) {
                    if (send_range_locked(now) && power && ++power_asked == 5)
                        display::log("Радиомодуль не меняет мощность: обновите его прошивку", display::Color::Warn);
                }
                if (rx.caps.relay != wanted_relay()) { // the pod was restarted or replaced
                    const auto wire = hal->build_pod_relay(wanted_relay());
                    if (!wire.empty()) radio->send_raw(wire.data(), wire.size());
                }
            }
            static int8_t shown_dbm = 0;
            if (rx.event == radio_hal::RxResult::Event::PodCapsUpdated && pod_name == rx.caps.name && shown_dbm == rx.caps.power_dbm) {
                // Answer to our own RSSI request after a received packet: nothing to announce.
            } else if (rx.event == radio_hal::RxResult::Event::PodCapsUpdated) {
                shown_dbm = rx.caps.power_dbm;
                pod_name = rx.caps.name;
                update_header_line_locked(true);
                char pod_line[44];
                std::snprintf(pod_line, sizeof(pod_line), "POD %s MTU=%u %ddBm",
                              rx.caps.name.c_str(), static_cast<unsigned>(hal->effective_mtu()),
                              static_cast<int>(rx.caps.power_dbm));
                display::set_line(1, pod_line, display::Color::Accent);
                alerts->trigger(peripherals::AlertKind::PodReady);
                std::printf("\n(Pod discovered: %s, MTU=%u, %lu bps, %lu Hz)\n> ",
                            rx.caps.name.c_str(), static_cast<unsigned>(hal->effective_mtu()),
                            static_cast<unsigned long>(rx.caps.air_bps),
                            static_cast<unsigned long>(rx.caps.freq_hz));
                std::fflush(stdout);
            } else if (rx.event == radio_hal::RxResult::Event::PacketReady) {
                // Local UART request, nothing goes on air: the pod reports RSSI/SNR of this packet.
                // A pod with mesh has already done it, just before the packet.
                const auto caps_request = hal->caps().mesh() ? std::vector<uint8_t>() : hal->build_get_caps_probe();
                if (!caps_request.empty()) radio->send_raw(caps_request.data(), caps_request.size());
                if (rx.packet.kind == radio_hal::EnvelopeKind::Sos) {
                    const std::string msg(rx.packet.bytes.begin(), rx.packet.bytes.end());
                    if (sos.receive(rx.packet.sender_slot, msg, now)) {
                        push_web_msg_locked(next_msg_id++, msg, "sos");
                        hide_qr_locked();
                        wake_screen_locked();
                        display::set_line(2, "SOS без проверки!", display::Color::Bad);
                        display::log("SOS: " + msg, display::Color::Warn);
                        alerts->trigger(peripherals::AlertKind::TamperAlarm);
                    }
                } else if (rx.packet.kind == radio_hal::EnvelopeKind::PairPacket &&
                    rx.packet.bytes[0] == security::resume_wire) {
                    if (pairing->state() == security::PairState::Idle || pair_done) on_resume_packet_locked(rx.packet);
                } else if (rx.packet.kind == radio_hal::EnvelopeKind::PairPacket) {
                    // Pairing at arm's length must not accept packets from far away.
                    if (pairing->medium() == security::PairingMedium::RadioPod) {
                        const bool waiting = pairing->state() != security::PairState::Idle && !pair_done;
                        const auto replies = pairing->on_packet(rx.packet.bytes, 0);
                        // After the pairing only a packet that we can answer is ours, the rest is another pair.
                        if (waiting || !replies.empty()) {
                            taken_locked(rx.packet);
                            path_hops = hal->caps().hops;
                        }
                        handle_pair_progress_locked(replies, false);
                    }
                } else if (rx.packet.kind == radio_hal::EnvelopeKind::SecureData) {
                    uint16_t mid = 0;
                    std::string text;
                    const bool authenticated = activity.decrypt(*channel, rx.packet, mid, text, esp_timer_get_time() / 1000);
                    if (authenticated) {
                        taken_locked(rx.packet);
                        path_hops = hal->caps().hops;
                    }
                    if (authenticated && (hal->caps().air_bps < 3000) == range.far()) range.authenticated(now);
                    uint16_t asked_id = 0;
                    if (authenticated && words->requested(text, asked_id)) {
                        resend_text_locked(asked_id);
                        continue;
                    }
                    if (authenticated && !text.empty() && text.front() == '\0') {
                        const bool before = range.far();
                        if (ordered_pod() && (hal->caps().air_bps < 3000) == before) {
                            range.receive(text, now, send_range_record);
                            apply_range_change(before, now);
                        }
                        continue;
                    }
                    auto read = chat::WordContext::Read::Ignore;
                    if (authenticated) {
                        const std::string coded = text;
                        read = words->receive(coded, security::RatchetChannel::counter_of(rx.packet.bytes), text);
                        if (read == chat::WordContext::Read::Lost) {
                            unread_packet = rx.packet.bytes;
                            unread_id = mid;
                            unread_left = chat::max_attempts;
                        }
                    }
                    if (unread_left > 0 && rx.packet.bytes == unread_packet) { // also when it is repeated
                        --unread_left;
                        if (!authenticated) taken_locked(rx.packet);
                        ask_again_locked(unread_id);
                        continue;
                    }
                    const bool fresh = read == chat::WordContext::Read::Text && chat::valid_text(text);
                    if (fresh) {
                        const bool hidden = vault->state() == security::VaultState::Locked;
                        acks->remember(rx.packet.bytes, mid);
                        std::printf("\n[E2EE node %u #%u] %s\n> ", static_cast<unsigned>(peer_id),
                                    static_cast<unsigned>(mid), hidden || !console_shows_secrets ? "(текст скрыт)" : text.c_str());
                        std::fflush(stdout);
                        push_web_msg_locked(mid, text, "rx", channel->last_open());
                        flush_card_locked();
                        display::log(hidden ? "< Новое сообщение" : "< " + text, display::Color::Accent);
                        display::set_line(2, (channel->last_open() ? "Принято ОТКРЫТО #" : "Принято E2EE #") + std::to_string(mid) + path_text(), display::Color::Good);
                        alerts->trigger(peripherals::AlertKind::MsgReceived);
                        wake_screen_locked();
                    }
                    if (fresh || acks->repeated(rx.packet.bytes, mid)) {
                        if (!authenticated) taken_locked(rx.packet);
                        std::vector<uint8_t> ack_enc;
                        if (channel->encrypt_ack(mid, ack_enc)) {
                            radio_hal::OpaquePacket ack_op{radio_hal::EnvelopeKind::SecureAck, self_id, ack_enc};
                            std::vector<uint8_t> ack_wire;
                            if (hal->encode_tx(ack_op, ack_wire)) radio->send_raw(ack_wire.data(), ack_wire.size());
                        }
                    }
                } else if (rx.packet.kind == radio_hal::EnvelopeKind::SecureAck) {
                    uint16_t ack_id = 0;
                    std::string unused;
                    if (!activity.decrypt(*channel, rx.packet, ack_id, unused, esp_timer_get_time() / 1000)) continue;
                    keys_restored = false; // the other radio could read us; that we can read it does not prove it
                    taken_locked(rx.packet);
                    path_hops = hal->caps().hops;
                    if ((hal->caps().air_bps < 3000) == range.far()) range.authenticated(now);
                    if (pending.active && ack_id == pending_msg_id) {
                        pending.active = false;
                        words->delivered();
                        mark_web_msg_status_locked(ack_id, "tx_ack");
                        flush_card_locked();
                        alerts->trigger(peripherals::AlertKind::AckDelivered);
                        std::printf("(#%u delivered E2EE)\n> ", static_cast<unsigned>(ack_id));
                        std::fflush(stdout);
                        display::set_line(2, (open_air() ? "Доставлено ОТКРЫТО #" : "Доставлено E2EE #") + std::to_string(ack_id) + path_text(), display::Color::Good);
                    }
                }
            }
        }

        // UI handlers may have started a timer later than this iteration's first sample.
        now = now_ms();
        const bool old_far = range.far();
        range.tick(now, send_range_record);
        apply_range_change(old_far, now);
        if (sos.active && ordered_pod()) {
            const auto batch = sos.batch(*hal, self_id, range.far(), now);
            if (!batch.empty()) {
                range_sent_ms = now; // ignore transient CAPS for the two temporary SFs
                sos.awaiting = radio->send_raw(batch.data(), batch.size()) == ESP_OK;
            }
        }

        // 6. Repeat unanswered pairing packets and unacknowledged messages.
        const auto pair_state = pair_state_locked();
        if (pair_state == security::PairState::WaitCommit || pair_state == security::PairState::WaitReveal ||
            pair_state == security::PairState::WaitPeerConfirm) {
            if (now - pair_active_ms >= 120000) {
                pairing->reset();
                offline.pair = security::PairState::Idle;
                stop_proximity_espnow_locked();
                display::set_line(2, "Вторая рация не ответила", display::Color::Warn);
            } else if (!offline.enabled && now - last_pair_retry_ms >= pair_retry_period_ms) {
                // The random period keeps two radios from talking over each other every time.
                uint8_t jitter = 0;
                security::fill_random(&jitter, 1);
                last_pair_retry_ms = now;
                pair_retry_period_ms = (1500U + jitter * 6U) * (range.far() && !espnow_active ? 3U : 1U);
                // The friend may be many radios away: without an answer give it more and more time.
                if (!espnow_active) pair_retry_period_ms += std::min<uint32_t>((now - pair_active_ms) / 8U + path_hops * 300U, 6000U);
                send_pair_packets(pairing->build_sack_or_retry(), espnow_active);
            }
        }
        tick_resume_locked(now);
        rotate_keys_locked(now);

        // Ask the pod for its state: a local request over the wire, nothing goes on air.
        if (now - caps_asked_ms >= 5000) {
            caps_asked_ms = now;
            const auto ask = hal->build_get_caps_probe();
            if (!ask.empty()) radio->send_raw(ask.data(), ask.size());
            send_address_locked();
            if (!pod_name.empty() && !pod_ok(now)) {
                pod_name.clear(); // announced again when it returns
                power_asked = 0;
                display::set_line(1, "Радиомодуль не отвечает", display::Color::Bad);
            }
        }
        const uint32_t phone_seen = device_web::last_request_ms();
        const uint32_t current = now_ms();
        if (wifi_ap_enabled && wifi_job == WifiJob::None && net.idle_min != 0 &&
            std::min(current - phone_seen, current - wifi_on_at_ms) >= net.idle_min * 60000U) {
            plan_wifi_locked(WifiJob::Off, 0);
            display::log("Wi-Fi выключен: нет телефона", display::Color::Dim);
        }
        if (espnow_stop_at_ms != 0 && static_cast<int32_t>(now - espnow_stop_at_ms) >= 0) {
            stop_proximity_espnow_locked();
        }

        if (pending.timed_out(now, next_ack_timeout_ms, [] {
                if (!pending_wire.empty()) radio->send_raw(pending_wire.data(), pending_wire.size());
            })) {
            mark_web_msg_status_locked(pending_msg_id, "tx_fail");
            std::printf("(#%u NOT delivered: no E2EE ACK)\n> ", static_cast<unsigned>(pending_msg_id));
            std::fflush(stdout);
            display::set_line(2, "Не доставлено #" + std::to_string(pending_msg_id), display::Color::Bad);
            // Nothing has been heard with the keys from the card: the other radio may have lost its own ones.
            std::string reply;
            if (keys_restored && !resume->running()) do_resume_locked(reply);
        }

        const uint32_t errors = hal->rx_errors();
        if (errors != shown_errors && now - shown_at >= 1000) {
            shown_errors = errors;
            shown_at = now;
            display::set_line(3, "Ошибок Radio Bay: " + std::to_string(errors), display::Color::Bad);
            footer_override_until_ms = now + 2000;
            last_footer_line.clear();
        }

        WifiJob job = WifiJob::None;
        if (wifi_job != WifiJob::None && !espnow_tx.busy() && static_cast<int32_t>(now_ms() - wifi_job_at_ms) >= 0) {
            std::swap(job, wifi_job);
            wifi_ap_enabled = false; // nobody starts the server again until it has stopped
        }
        xSemaphoreGive(lock);

        if (job != WifiJob::None) {
            device_web::stop_server();
            xSemaphoreTake(lock, portMAX_DELAY);
            const bool keep_espnow = espnow_active && pairing->state() != security::PairState::Idle;
            sync_wifi_locked(false, keep_espnow);
            if (job == WifiJob::Restart && sync_wifi_locked(true, keep_espnow)) {
                wifi_on_at_ms = now_ms();
                show_qr_locked();
            }
            update_footer_line_locked(now_ms(), true);
            xSemaphoreGive(lock);
        }
    }
}

void handle_command(const std::string& line) {
    xSemaphoreTake(lock, portMAX_DELAY);
    std::string reply;
    if (line == "/status") {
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
        std::printf("Power=%d dBm at the chip | Callsign=%s%s\n", static_cast<int>(hal->caps().power_dbm), open_air() ? more.callsign : "none",
                    open_air() ? " (NOTHING IS ENCRYPTED)" : "");
        std::printf("Mesh=%s | Relayed=%u | Hops=%u of %u | Latch=%d mV (armed: %d)\n",
                    !caps.mesh() ? "none" : caps.relay ? "on" : "off", static_cast<unsigned>(caps.relayed), path_hops,
                    static_cast<unsigned>(net.hop_limit()),
                    latch_mv, guard->latch_learned_mv());
    } else if (line == "/bat") {
        int pin_mv = 0;
        if (guard->hw_read_battery_pin_mv(pin_mv)) {
            const auto r = battery->update(pin_mv, peripherals::hw_is_charging());
            update_header_line_locked(true);
            std::printf("(Battery: %s | pin=%d mV | vbat=%d mV | chrg=%d)\n",
                        r.badge.c_str(), pin_mv, r.vbat_mv, r.charging ? 1 : 0);
        } else {
            std::printf("(ADC1_CH3 battery read unavailable)\n");
        }
    } else if (line == "/wifi") {
        do_toggle_wifi_locked(reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line.rfind("/provision ", 0) == 0) {
        const size_t sp = line.find(' ', 11);
        if (sp == std::string::npos) {
            std::printf("Usage: /provision <normal_pin> <duress_pin>\n");
        } else {
            const std::string p1 = line.substr(11, sp - 11);
            const std::string p2 = line.substr(sp + 1);
            do_provision_locked(p1, p2, reply);
            std::printf("(%s)\n", reply.c_str());
        }
    } else if (line.rfind("/pin ", 0) == 0) {
        do_unlock_locked(line.substr(5), reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/pair" || line == "/pair prox") {
        begin_pairing_locked(security::PairingMedium::ProximityEspNow, reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/pair radio") {
        begin_pairing_locked(security::PairingMedium::RadioPod, reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/sas") {
        do_sas_locked(true, reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/pod srp") {
        hal->set_profile(radio_hal::Profile::SrpV2);
        do_hotswap_locked();
        std::printf("(Radio HAL profile = SRP v2)\n");
    } else if (line == "/pod kiss") {
        hal->set_profile(radio_hal::Profile::KissTnc);
        std::printf("(Radio HAL profile = KISS TNC 0xC0)\n");
    } else if (line == "/pod raw") {
        hal->set_profile(radio_hal::Profile::RawTransparent);
        std::printf("(Radio HAL profile = Raw Transparent UART)\n");
    } else if (line == "/hotswap") {
        do_hotswap_locked();
        std::printf("(Radio Pod hot-swap re-probed; SRAM keys intact)\n");
    } else if (line == "/silent") {
        do_toggle_silent_locked();
        std::printf("(Stealth Silent = %s)\n", alerts->stealth_silent() ? "ON" : "OFF");
    } else if (line == "/range near" || line == "/range far") {
        do_set_range_locked(line == "/range far", reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/mesh on" || line == "/mesh off") {
        do_set_relay_locked(line == "/mesh on", reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line.rfind("/mesh ", 0) == 0) {
        const std::string number = line.substr(6);
        const bool digits = number.size() < 3 && number.find_first_not_of("0123456789") == std::string::npos;
        do_set_hops_locked(digits && !number.empty() ? static_cast<unsigned>(std::stoul(number)) : 0U, reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line.rfind("/keys ", 0) == 0) {
        do_set_key_days_locked(static_cast<unsigned>(std::strtoul(line.c_str() + 6, nullptr, 10)), reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line.rfind("/call ", 0) == 0) {
        do_set_callsign_locked(line == "/call off" ? std::string() : line.substr(6), reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/resume") {
        do_resume_locked(reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/lock") {
        do_lock_locked(reply);
        std::printf("(%s)\n", reply.c_str());
    } else if (line == "/panic") {
        perform_zeroize("CONSOLE_PANIC");
    } else {
        do_send_text_locked(line, reply);
        std::printf("(%s)\n", reply.c_str());
    }
    update_footer_line_locked(now_ms(), true);
    xSemaphoreGive(lock);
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

esp_err_t start(const stm32::UartConfig& config, uint8_t self, uint8_t peer) {
    if (radio) return ESP_ERR_INVALID_STATE;
    const esp_err_t nvs_err = storage::init();
    if (nvs_err != ESP_OK) return nvs_err;

    static stm32::UartTransport transport(config);
    const esp_err_t error = transport.begin();
    if (error != ESP_OK) return error;
    lock = xSemaphoreCreateMutex();
    if (!lock) {
        transport.end();
        return ESP_ERR_NO_MEM;
    }

    static radio_hal::Adapter hal_inst(self, radio_hal::Profile::SrpV2);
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
    self_id = self;
    peer_id = peer;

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
    update_header_line_locked(true);
    display::set_line(1, "Radio Bay UART" + std::to_string(config.uart_num) + " (поиск...)",
                      display::Color::Dim);

    // Boot-time cold-tamper check against CD4013BE [1,0] differential token on IO1.
    load_latch();
    security::VaultBlob saved{};
    const bool known = load_vault_blob(saved);
    if (known) history.belongs_to(saved.salt);
    if (all_power_was_lost()) {
        factory_reset();
        history.remove();
        display::log("Батареи сели: сброс до заводских", display::Color::Warn);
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
            display::log(std::string("Кокон: ") + tamper::cold_status_name(cs),
                         cs == tamper::ColdStatus::ArmedOk ? display::Color::Good : display::Color::Warn);
        }
    }

    if (const uint32_t size = card::open()) {
        const bool good = word_book.open(card::read, security::sha256, size);
        display::log(good ? "Словарь: языков " + std::to_string(word_book.languages()) : "Словарь на карте повреждён",
                     good ? display::Color::Good : display::Color::Warn);
    }

    draw_address_locked();

    // Probe swappable BLACK RADIO POD capabilities over UART1 without touching RED CORE keys.
    const auto probe = hal->on_pod_hot_swap();
    if (!probe.empty()) radio->send_raw(probe.data(), probe.size());

    if (vault->state() == security::VaultState::Locked) {
        display::set_line(2, "Введите PIN (EC11 / /pin)", display::Color::Warn);
    } else if (vault->state() == security::VaultState::Uninitialized) {
        display::set_line(2, "Задайте PIN1 и Duress (EC11)", display::Color::Warn);
    }
    update_footer_line_locked(now_ms(), true);

    std::printf("Cyber-Link 433 RED CORE node %u <-> %u | Radio Bay UART%d (TX%d RX%d %d)\n",
                static_cast<unsigned>(self), static_cast<unsigned>(peer), config.uart_num,
                config.tx_gpio, config.rx_gpio, config.baud_rate);
    std::printf("Commands: /provision <pin> <duress> | /pin <pin> | /pair [prox|radio] | /sas | "
                "/lock | /resume | /range near|far | /mesh on|off|1..15 | /keys 1..30 | /call <callsign>|off | /wifi | /bat | /pod srp|kiss|raw | /hotswap | /silent | /status | /panic\n");

    if (xTaskCreate(radio_task, "red_core_radio", 10240, nullptr, 5, &radio_handle) != pdPASS ||
        xTaskCreate(console_task, "red_core_cli", 8192, nullptr, 4, &console_handle) != pdPASS)
        return ESP_ERR_NO_MEM;
    return ESP_OK;
}

} // namespace chat_app
