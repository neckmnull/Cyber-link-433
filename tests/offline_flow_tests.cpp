// Build the actual application handlers against deterministic time and a counting UART.
#include "c6_peripherals.h"
#include "card.h"
#include "history.h"
#include "json_escape.h"
#include "radio_events.h"
#include "range_agreement.h"
#include "word_context.h"
#include <cassert>
#include <cstdio>

namespace display {
enum class Color { Accent, Good, Bad, Warn, Text };
std::string line;
void set_line(int, const std::string& s, Color) { line = s; }
void clear_log() {}
void log(const std::string&, Color) {}
}

namespace {
security::SecurityVault v, *vault = &v;
security::RatchetChannel ch, *channel = &ch;
security::PairingSession ps, *pairing = &ps;
security::ResumeSession rs, *resume = &rs;
security::AckCache cache, *acks = &cache;
chat::WordContext context, *words = &context;
radio_hal::Adapter adapter, *hal = &adapter;
peripherals::BatteryMonitor monitor, *battery = &monitor;
peripherals::AlertSequencer sequencer, *alerts = &sequencer;
chat::RangeAgreement range;
unsigned path_hops = 0;
chat::OfflinePeer offline;
chat::Beacon sos;
chat::LinkActivity activity;
chat::PendingMessage pending;
std::vector<uint8_t> pending_wire, unread_packet;
std::string pending_text;
unsigned pending_asked = 0;
std::deque<chat::ChatEntry> web_msgs;
chat::History history;
bool keys_restored = false;
struct {
    uint8_t key_days = 7;
    char callsign[11] = {};
} more;
constexpr int8_t full_dbm = 20;
bool open_air() { return false; }
uint32_t key_age_s() { return 7200; }
bool restore_keys_locked() { return false; }
void open_history_locked() {}
void rotate_keys_locked(uint32_t) {}
uint16_t next_msg_id = 42, pending_msg_id;
uint8_t self_id = 1, peer_id = 2;
uint32_t clock_ms = 10000, last_pair_retry_ms, pair_active_ms, pair_retry_period_ms, espnow_stop_at_ms;
uint32_t resume_started_ms, resume_next_ms, resume_tries, session_no = 1;
bool espnow_active, flash_wipe_requested, pair_done, wifi_ap_enabled;
std::string last_tamper_status = "OK", peer_fp = "existing";
struct {
    const char* ssid;
    unsigned idle_min;
    unsigned hop_limit() const { return 10; }
} net{"test", 15};
struct Transport {
    unsigned writes = 0;
    int send_raw(const uint8_t*, size_t) { ++writes; return 0; }
} tx, *radio = &tx;
uint32_t now_ms() { return clock_ms; }
int64_t esp_timer_get_time() { return int64_t(clock_ms) * 1000; }
using nvs_handle_t = int;
constexpr int ESP_OK = 0, NVS_READONLY = 0, lock = 1, portMAX_DELAY = 1;
void xSemaphoreTake(int, int) {}
void xSemaphoreGive(int) {}
int nvs_open(const char*, int, int*) { return 1; }
int nvs_get_blob(int, const char*, void*, size_t*) { return 1; }
void nvs_close(int) {}
void save_vault_blob() {}
void perform_zeroize(const char*) { assert(false); }
void draw_address_locked() {}
bool load_peer_locked(security::Key32&) { return false; }
void configure_resume_locked(const security::Key32&) { assert(false); }
void stop_proximity_espnow_locked() {}
void send_resume_locked(const std::vector<uint8_t>&) { assert(false); }
void begin_resume_locked() { assert(false); }
bool sync_wifi_locked(bool, bool) { assert(false); return false; }
void send_pair_packets(const std::vector<std::vector<uint8_t>>&, bool) { assert(false); }
bool ordered_pod() { return true; }
bool pod_ok(uint32_t) { return true; }

#include "app_handlers.inc"

void test_offline_web_flow() {
    uint8_t entropy[64]{};
    assert(v.provision("1234", "4321", entropy, 16));
    ch.activate({});
    activity.last_ms = 2000;
    const auto before = build_web_state_json(true);
    std::string reply;
    assert(do_unlock_locked("4321", reply));
    assert(!ch.active() && !v.blob().provisioned && flash_wipe_requested);
    assert(before == build_web_state_json(true));
    assert(do_send_text_locked("Тест", reply) && reply == "Передано в эфир #42");
    assert(display::line == "Отправлено E2EE #42" && web_msgs.back().status == "tx_wait");
    assert(!do_send_text_locked("Ещё", reply) && reply == "Ждём ACK на прошлое сообщение");
    for (int n = 1; n <= chat::max_attempts; ++n) {
        assert(pending.attempts == n && pending.timeout_ms >= hal->recommended_ack_timeout_ms());
        assert(pending.timeout_ms <= hal->recommended_ack_timeout_ms() + 255 * 6);
        clock_ms += pending.timeout_ms - 1;
        tick_handlers(clock_ms);
        assert(web_msgs.back().status == "tx_wait");
        tick_handlers(++clock_ms);
    }
    assert(web_msgs.back().status == "tx_fail" && display::line == "Не доставлено #42");
    assert(do_set_range_locked(true, reply));
    range.tick(clock_ms + 16000, send_range_record);
    assert(range.state() == chat::RangeAgreement::State::Failed && !range.far());
    assert(do_resume_locked(reply) && reply == "Восстанавливаю связь");
    assert(begin_pairing_locked(security::PairingMedium::RadioPod, reply));
    assert(offline.pair == security::PairState::WaitCommit);
    tick_handlers(clock_ms + 119999);
    assert(offline.pair == security::PairState::WaitCommit);
    tick_handlers(clock_ms + 120000);
    assert(offline.pair == security::PairState::Idle && display::line == "Вторая рация не ответила");
    assert(tx.writes == 0);
}
} // namespace

namespace card { // there is none
bool history_open(const char*, uint32_t&) { return false; }
bool history_read(uint32_t, uint8_t*, size_t) { return false; }
bool history_write(uint32_t, const uint8_t*, size_t) { return false; }
void history_remove(const char*) {}
} // namespace card

int main() {
    test_offline_web_flow();
    std::puts("Offline PIN, API state, retries, range, resume, pairing (mock UART): PASS");
}
