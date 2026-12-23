#include "legacy.h"
#include "build_config.h"
#include "hardware.h"
#include "legacy_crypto.h"
#include "protocol.h"
#include "web.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "bootloader_random.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace legacy {
namespace {
constexpr const char* tag = "legacy";
const std::string id = STEALTHMESH_DEVICE_ID;
std::string peer = STEALTHMESH_PEER_ID;
Settings settings;
SemaphoreHandle_t mutex;
nvs_handle_t storage;
legacy_crypto::Key master{}, session{};
uint64_t private_key = 0;
bool active = false, eco = false, ready = false;
int64_t exchange_deadline = 0, restart_at = 0, ack_at = 0, ack_deadline = 0;
std::string ack_peer;
std::array<std::string, 4> history;
std::string rx;
bool discard = false;
int64_t rx_at = 0;
struct Lock {
    Lock() { xSemaphoreTake(mutex, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(mutex); }
};
void log(const std::string& text) {
    std::move(history.begin() + 1, history.end(), history.begin());
    history.back() = text;
}
bool password_ok(const std::string& password) {
    return password.size() >= 8 && password.size() <= 63 && password != "12345678" &&
           password.find("replace-with-") != 0;
}
bool settings_ok(const Settings& value) {
    return value.version == 1 && std::memchr(value.ssid, 0, sizeof(value.ssid)) &&
           value.ssid[0] && std::memchr(value.password, 0, sizeof(value.password)) &&
           password_ok(value.password) && (value.power == 0x44 || value.power == 0x47) &&
           value.frequency >= 100 && value.frequency <= 10000 &&
           value.duration >= 10 && value.duration <= 2000 && value.mute <= 1;
}
void sound() { if (!settings.mute) hardware::beep(settings.frequency, settings.duration); }
void reset_session() {
    active = false;
    private_key = 0;
    exchange_deadline = 0;
    ack_peer.clear();
    legacy_crypto::clear(session);
}
bool packet(const std::string& body) {
    if (!ready || !hardware::aux_ready() || body.size() + 3 > protocol::max_frame) return false;
    const std::string line = body + "|" + protocol::checksum(body) + "\n";
    return hardware::write_radio(line.data(), line.size());
}
bool wait_aux(int timeout) {
    const auto end = hardware::now_ms() + timeout;
    while (!hardware::aux_ready()) {
        if (hardware::now_ms() >= end) return false;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    vTaskDelay(pdMS_TO_TICKS(20));
    return true;
}
bool configure_radio() {
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (!wait_aux(3000)) return false;
    // Historical E32 bytes: owner must verify channel, power and regulatory limits.
    const uint8_t config[] = {0xc0, 0, 0, 0x1a, 0x17, settings.power};
    if (!hardware::write_radio(config, sizeof(config))) return false;
    vTaskDelay(pdMS_TO_TICKS(1000));
    if (!wait_aux(3000)) return false;
    hardware::radio_mode(false);
    vTaskDelay(pdMS_TO_TICKS(100));
    if (!wait_aux(3000)) return false;
    uint8_t bytes[128];
    while (hardware::read_radio(bytes, sizeof(bytes)) > 0) {}
    return true; // AUX ready, NOT proof that module accepted configuration.
}
void start_wifi() {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    if (!esp_netif_create_default_wifi_ap()) abort();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    wifi_config_t config = {};
    std::memcpy(config.ap.ssid, settings.ssid, std::strlen(settings.ssid));
    config.ap.ssid_len = std::strlen(settings.ssid);
    std::memcpy(config.ap.password, settings.password, std::strlen(settings.password));
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    config.ap.channel = 1;
    config.ap.max_connection = 2;
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &config));
    ESP_ERROR_CHECK(esp_wifi_start());
}
void receive(const std::string& line) {
    protocol::Frame frame;
    if (!protocol::parse(line, frame) || frame.target != id || frame.sender != peer) return;
    if (frame.type == "H1" || frame.type == "H2") {
        if (frame.type == "H2" && (!exchange_deadline || hardware::now_ms() >= exchange_deadline)) return;
        std::string text;
        uint64_t remote;
        if (!legacy_crypto::decrypt(frame.payload, master, text) ||
            !legacy_crypto::public_value(text, remote)) return;
        if (frame.type == "H1") {
            reset_session();
            private_key = legacy_crypto::private_value();
            std::string encrypted;
            if (!legacy_crypto::encrypt(std::to_string(legacy_crypto::power(16807, private_key)), master, encrypted) ||
                !packet("H2|" + id + "|" + peer + "|" + encrypted)) {
                reset_session();
                return;
            }
        }
        active = legacy_crypto::session_key(legacy_crypto::power(remote, private_key), session);
        private_key = 0;
        exchange_deadline = 0;
        log(active ? "Legacy key agreed (UNAUTHENTICATED)" : "Key derivation failed");
        hardware::display("LEGACY KEY", peer);
        sound();
    } else if (frame.type == "M" && active) {
        std::string text;
        if (!legacy_crypto::decrypt(frame.payload, session, text)) return;
        log(peer + ": " + text);
        hardware::display("MSG RX", peer);
        ack_peer = peer;
        ack_at = hardware::now_ms() + 200;
        ack_deadline = ack_at + 3000;
        sound();
    } else if (frame.type == "K" && active) {
        log("Unverified ACK received; NOT delivery proof");
        hardware::display("UNVERIFIED ACK", peer);
    }
}
}

std::string snapshot_json() {
    Lock guard;
    std::string out = "{\"id\":\"" + protocol::json_escape(id) + "\",\"peer\":\"" +
        protocol::json_escape(peer) + "\",\"session\":" + (active ? "true" : "false") +
        ",\"radio_ready\":" + (ready ? "true" : "false") + ",\"log\":[";
    for (size_t i = 0; i < history.size(); ++i) {
        if (i) out += ',';
        out += '"' + protocol::json_escape(history[i]) + '"';
    }
    return out + "]}";
}
Settings public_settings() {
    Lock guard;
    Settings copy = settings;
    std::memset(copy.password, 0, sizeof(copy.password));
    return copy;
}
Result send(const std::string& target, const std::string& message) {
    Lock guard;
    if (!protocol::valid_id(target) || message.empty() || message.size() > protocol::max_message ||
        message.find('\0') != std::string::npos) return {400, "Invalid target/message (max 512 bytes)"};
    if (!active || target != peer) return {409, "Re-key with this peer first"};
    if (eco || restart_at) return {503, "Service unavailable"};
    std::string encrypted;
    if (!legacy_crypto::encrypt(message, session, encrypted)) return {500, "Encryption failed"};
    if (!packet("M|" + id + "|" + peer + "|" + encrypted)) return {503, "Radio busy/not ready"};
    log("YOU: " + message + " [UART accepted; delivery unknown]");
    return {202, "UART accepted; delivery unknown"};
}
Result rekey(const std::string& target) {
    Lock guard;
    if (!protocol::valid_id(target) || target == id) return {400, "Invalid peer"};
    if (!ready || eco || restart_at) return {503, "Service unavailable"};
    reset_session();
    peer = target;
    private_key = legacy_crypto::private_value();
    std::string encrypted;
    if (!legacy_crypto::encrypt(std::to_string(legacy_crypto::power(16807, private_key)), master, encrypted) ||
        !packet("H1|" + id + "|" + peer + "|" + encrypted)) {
        reset_session();
        return {503, "Key exchange not sent"};
    }
    exchange_deadline = hardware::now_ms() + 15000;
    log("Legacy key exchange requested");
    return {202, "Key exchange requested; unauthenticated"};
}
Result save(Settings value) {
    Lock guard;
    if (restart_at) return {503, "Restart pending"};
    if (!value.password[0]) std::memcpy(value.password, settings.password, sizeof(value.password));
    if (!settings_ok(value)) return {400, "Invalid settings"};
    if (nvs_set_blob(storage, "settings", &value, sizeof(value)) != ESP_OK ||
        nvs_commit(storage) != ESP_OK) return {500, "NVS write failed"};
    restart_at = hardware::now_ms() + 5000;
    return {202, "Settings saved; restart in 5 seconds"};
}
Result test_sound() {
    Lock guard;
    if (eco || restart_at) return {503, "Service unavailable"};
    sound();
    return {200, settings.mute ? "MUTED" : "BEEP requested"};
}
void run() {
    const std::string password = STEALTHMESH_WIFI_PASS;
    const std::string secret = CYBER_LINK_433_MASTER_PASS;
    if (!protocol::valid_id(id) || !protocol::valid_id(peer) || id == peer ||
        !password_ok(password) || secret.size() < 16 || secret.find("replace-with-") == 0) {
        ESP_LOGE(tag, "Invalid local provisioning; Wi-Fi/radio remain off");
        return;
    }
    // Fail closed on NVS errors; do NOT silently erase a device's settings.
    if (nvs_flash_init() != ESP_OK || nvs_open("link_idf", NVS_READWRITE, &storage) != ESP_OK) {
        ESP_LOGE(tag, "NVS unavailable; no automatic erase");
        return;
    }
    std::snprintf(settings.ssid, sizeof(settings.ssid), "Node_%.27s", id.c_str());
    std::memcpy(settings.password, password.c_str(), password.size() + 1);
    size_t size = sizeof(settings);
    Settings saved;
    const auto loaded = nvs_get_blob(storage, "settings", &saved, &size);
    if (loaded == ESP_OK && size == sizeof(saved) && settings_ok(saved)) settings = saved;
    else if (loaded != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGE(tag, "Invalid NVS settings; explicit reprovisioning required");
        nvs_close(storage);
        return;
    }
    if (!legacy_crypto::master_key(secret, master)) { nvs_close(storage); return; }
    mutex = xSemaphoreCreateMutex();
    if (!mutex) { legacy_crypto::clear(master); nvs_close(storage); return; }
    ESP_ERROR_CHECK(hardware::init());
    ready = configure_radio();
    start_wifi(); // RF entropy source before key exchange / IV generation.
    log(ready ? "UNSAFE legacy mode; radio AUX ready (RF unverified)" : "Radio AUX timeout; radio unavailable");
    ESP_ERROR_CHECK(web::start());
    ESP_LOGW(tag, "LEGACY_READY: unauthenticated lab mode; NOT secure messaging");
    hardware::display(ready ? "LEGACY READY" : "RADIO ERROR", "192.168.4.1");
    for (;;) {
        {
            Lock guard;
            const auto now = hardware::now_ms();
            const bool requested = hardware::eco_requested();
            if (requested != eco) {
                // Keep entropy available for legacy CBC while Wi-Fi is stopped.
                if (requested) {
                    ESP_ERROR_CHECK(esp_wifi_stop());
                    bootloader_random_enable();
                } else {
                    bootloader_random_disable();
                    ESP_ERROR_CHECK(esp_wifi_start());
                }
                eco = requested;
                hardware::display_sleep(eco);
            }
            hardware::tick();
            if (restart_at && now >= restart_at) esp_restart();
            if (exchange_deadline && now >= exchange_deadline) {
                reset_session();
                log("Key exchange timed out");
            }
            if (!ack_peer.empty() && now >= ack_at) {
                if (now > ack_deadline || packet("K|" + id + "|" + ack_peer)) ack_peer.clear();
            }
            if (rx_at && now - rx_at > 3000) { rx.clear(); discard = false; rx_at = 0; }
            uint8_t bytes[128];
            const int count = hardware::read_radio(bytes, sizeof(bytes));
            for (int i = 0; i < count; ++i) {
                const char c = static_cast<char>(bytes[i]);
                rx_at = now;
                if (c == '\n') {
                    if (!discard && ready) receive(rx);
                    rx.clear(); discard = false; rx_at = 0;
                } else if (c == '\r') {
                    continue;
                } else if (!discard) {
                    if (rx.size() >= protocol::max_frame || c == '\0') { discard = true; rx.clear(); }
                    else rx += c;
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
}