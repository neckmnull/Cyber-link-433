// The part of ESP-IDF that chat_app.cpp and device_web.cpp use, on top of EspBoard.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <random>

#include "board.h"

static EspBoard* board = nullptr;

using esp_err_t = int;
enum {
    ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_NO_MEM = 0x101, ESP_ERR_INVALID_ARG = 0x102, ESP_ERR_INVALID_STATE = 0x103,
    ESP_ERR_NOT_FOUND = 0x105, ESP_ERR_NVS_NOT_FOUND = 0x1102, ESP_ERR_NVS_NO_FREE_PAGES = 0x110d,
    ESP_ERR_NVS_NEW_VERSION_FOUND = 0x1110
};
inline const char* esp_err_to_name(esp_err_t) { return "ESP_ERR"; }

// ---------------------------------------------------------------- FreeRTOS, 100 Hz as in sdkconfig
using TickType_t = uint32_t;
using BaseType_t = int;
using SemaphoreHandle_t = int*;
using TaskHandle_t = void*;
constexpr int pdTRUE = 1, pdFALSE = 0, pdPASS = 1;
constexpr TickType_t portMAX_DELAY = 0xFFFFFFFFU;
constexpr TickType_t pdMS_TO_TICKS(uint32_t ms) { return ms / 10; }
static int sim_mutex = 0;
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return &sim_mutex; }
inline int xSemaphoreTake(SemaphoreHandle_t m, TickType_t) {
    if (*m) board->fault("deadlock: the mutex is taken twice");
    *m = 1;
    return pdTRUE;
}
inline int xSemaphoreGive(SemaphoreHandle_t m) {
    if (!*m) board->fault("the mutex is released twice");
    *m = 0;
    return pdTRUE;
}
static void (*sim_radio_task)(void*) = nullptr;
inline BaseType_t xTaskCreate(void (*task)(void*), const char* name, uint32_t, void* arg, int, TaskHandle_t* out) {
    if (std::string(name) == "red_core_radio") sim_radio_task = task;
    *out = nullptr;
    if (std::string(name) == "app_file") task(arg);
    return pdPASS;
}
inline void vTaskDelete(TaskHandle_t) {}
inline void vTaskDelay(TickType_t) {}
inline unsigned uxTaskGetStackHighWaterMark(TaskHandle_t) { return 4096; }

inline int64_t esp_timer_get_time() { return board->now_us(); }
enum { ESP_RST_POWERON = 1 };
inline int esp_reset_reason() { return ESP_RST_POWERON; }
inline unsigned esp_get_free_heap_size() { return 100000; }
inline unsigned esp_get_minimum_free_heap_size() { return 90000; }

// ---------------------------------------------------------------- NVS
using nvs_handle_t = std::string;
enum { NVS_READONLY = 0, NVS_READWRITE = 1 };
inline int nvs_flash_init() { return ESP_OK; }
inline int nvs_flash_erase() {
    board->nvs.clear();
    return ESP_OK;
}
inline int nvs_open(const char* space, int mode, nvs_handle_t* h) {
    *h = std::string(space) + "/";
    if (mode == NVS_READWRITE) return ESP_OK;
    const auto it = board->nvs.lower_bound(*h);
    return it != board->nvs.end() && it->first.compare(0, h->size(), *h) == 0 ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}
inline int nvs_get_blob(const nvs_handle_t& h, const char* key, void* out, size_t* size) {
    const auto it = board->nvs.find(h + key);
    if (it == board->nvs.end()) return ESP_ERR_NVS_NOT_FOUND;
    if (out && *size < it->second.size()) return ESP_FAIL;
    *size = it->second.size();
    if (out) std::memcpy(out, it->second.data(), *size);
    return ESP_OK;
}
inline int nvs_set_blob(const nvs_handle_t& h, const char* key, const void* data, size_t size) {
    const auto* p = static_cast<const uint8_t*>(data);
    board->nvs[h + key] = {p, p + size};
    return ESP_OK;
}
inline int nvs_erase_key(const nvs_handle_t& h, const char* key) {
    return board->nvs.erase(h + key) ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}
inline int nvs_commit(const nvs_handle_t&) { return ESP_OK; }
inline void nvs_close(const nvs_handle_t&) {}

// ---------------------------------------------------------------- the partition with the number
enum { ESP_PARTITION_TYPE_DATA = 1 };
using esp_partition_subtype_t = int;
struct esp_partition_t {};
inline const esp_partition_t* esp_partition_find_first(int, int, const char*) {
    static const esp_partition_t number;
    return &number;
}
inline int esp_partition_read(const esp_partition_t*, size_t, void* out, size_t size) {
    std::memset(out, 0xFF, size);
    std::memcpy(out, board->number.data(), std::min(size, board->number.size()));
    return ESP_OK;
}

// ---------------------------------------------------------------- Wi-Fi and ESP-NOW
struct esp_netif_t {};
enum wifi_mode_t { WIFI_MODE_NULL, WIFI_MODE_STA, WIFI_MODE_AP, WIFI_MODE_APSTA };
enum { WIFI_STORAGE_RAM, WIFI_IF_STA, WIFI_IF_AP, WIFI_AUTH_WPA2_PSK };
struct wifi_init_config_t { int unused; };
#define WIFI_INIT_CONFIG_DEFAULT() {0}
struct wifi_config_t {
    struct {
        uint8_t ssid[32], password[64], ssid_len, channel;
        int authmode;
        uint8_t max_connection;
    } ap;
};
inline int esp_netif_init() { return ESP_OK; }
inline int esp_event_loop_create_default() { return ESP_OK; }
static esp_netif_t sim_netif;
inline esp_netif_t* esp_netif_create_default_wifi_sta() { return &sim_netif; }
inline esp_netif_t* esp_netif_create_default_wifi_ap() { return &sim_netif; }
static wifi_mode_t sim_wifi_mode = WIFI_MODE_NULL;
inline int esp_wifi_init(const wifi_init_config_t*) { return ESP_OK; }
inline int esp_wifi_deinit() { return ESP_OK; }
inline int esp_wifi_set_storage(int) { return ESP_OK; }
inline int esp_wifi_set_mode(wifi_mode_t mode) {
    sim_wifi_mode = mode;
    return ESP_OK;
}
inline int esp_wifi_set_config(int, const wifi_config_t* c) {
    board->ssid.assign(reinterpret_cast<const char*>(c->ap.ssid), c->ap.ssid_len);
    board->pass = reinterpret_cast<const char*>(c->ap.password);
    return ESP_OK;
}
inline int esp_wifi_start() {
    board->ap = sim_wifi_mode == WIFI_MODE_APSTA;
    return ESP_OK;
}
inline int esp_wifi_stop() {
    board->ap = false;
    return ESP_OK;
}
inline int esp_wifi_set_max_tx_power(int) { return ESP_OK; }

struct sim_rx_ctrl_t { int rssi; };
struct esp_now_recv_info_t { sim_rx_ctrl_t* rx_ctrl; };
struct esp_now_peer_info_t {
    uint8_t peer_addr[6], channel;
    int ifidx;
    bool encrypt;
};
using esp_now_send_status_t = int;
static void (*sim_espnow_sent)(const uint8_t*, esp_now_send_status_t) = nullptr;
static unsigned sim_espnow_pending = 0;
inline int esp_now_init() {
    board->espnow = true;
    return ESP_OK;
}
inline int esp_now_deinit() {
    if (sim_espnow_pending) board->fault("ESP-NOW stopped before its packets were sent");
    board->espnow = false;
    return ESP_OK;
}
inline int esp_now_register_send_cb(void (*cb)(const uint8_t*, esp_now_send_status_t)) {
    sim_espnow_sent = cb;
    return ESP_OK;
}
inline int esp_now_register_recv_cb(void (*)(const esp_now_recv_info_t*, const uint8_t*, int)) { return ESP_OK; }
inline int esp_now_add_peer(const esp_now_peer_info_t*) { return ESP_OK; }
inline int esp_now_send(const uint8_t*, const uint8_t* data, size_t size) {
    if (size > 250) return ESP_FAIL;
    ++sim_espnow_pending;
    board->espnow_send(data, size);
    return ESP_OK;
}

// ---------------------------------------------------------------- HTTP server
struct httpd_req_t {
    void* user_ctx;
    size_t content_len;
    const HttpRequest* in;
    HttpReply* out;
    size_t read;
    int* handle;
};
using httpd_handle_t = int*;
enum { HTTP_GET, HTTP_POST };
struct httpd_uri_t {
    const char* uri;
    int method;
    esp_err_t (*handler)(httpd_req_t*);
    void* user_ctx;
};
struct httpd_config_t {
    size_t stack_size;
    unsigned max_uri_handlers;
    bool lru_purge_enable;
};
#define HTTPD_DEFAULT_CONFIG() {4096, 8, false}
static std::vector<httpd_uri_t> sim_routes;
static unsigned sim_max_routes = 0;
static bool sim_in_handler = false;
static int sim_server = 0;
inline int httpd_start(httpd_handle_t* h, const httpd_config_t* c) {
    sim_routes.clear();
    sim_max_routes = c->max_uri_handlers;
    *h = &sim_server;
    return ESP_OK;
}
inline int httpd_stop(httpd_handle_t) {
    // The real one waits for running handlers, and they wait for the mutex.
    if (sim_in_handler) board->fault("deadlock: the web server is stopped by its own handler");
    if (sim_mutex) board->fault("deadlock: the web server is stopped under the mutex");
    sim_routes.clear();
    return ESP_OK;
}
inline int httpd_register_uri_handler(httpd_handle_t, const httpd_uri_t* r) {
    if (sim_routes.size() >= sim_max_routes) board->fault("too many HTTP routes");
    sim_routes.push_back(*r);
    return ESP_OK;
}
inline int httpd_req_get_hdr_value_str(httpd_req_t* r, const char* name, char* out, size_t size) {
    if (std::string(name) != "X-CyberLink" || !r->in->csrf) return ESP_ERR_NOT_FOUND;
    std::snprintf(out, size, "1");
    return ESP_OK;
}
inline int httpd_req_get_cookie_val(httpd_req_t* r, const char* name, char* out, size_t* size) {
    const std::string key = std::string(name) + "=";
    const size_t at = r->in->cookie.find(key);
    if (at == std::string::npos) return ESP_ERR_NOT_FOUND;
    const std::string rest = r->in->cookie.substr(at + key.size());
    const std::string value = rest.substr(0, rest.find(';'));
    if (value.size() >= *size) return ESP_FAIL;
    std::snprintf(out, *size, "%s", value.c_str());
    return ESP_OK;
}
inline int httpd_req_recv(httpd_req_t* r, char* out, size_t size) {
    const size_t n = std::min({size, r->in->body.size() - r->read, size_t{600}}); // arrives in pieces
    std::memcpy(out, r->in->body.data() + r->read, n);
    r->read += n;
    return static_cast<int>(n);
}
inline int httpd_resp_set_status(httpd_req_t* r, const char* s) {
    r->out->status = std::atoi(s);
    return ESP_OK;
}
inline int httpd_resp_set_type(httpd_req_t* r, const char* s) {
    r->out->headers["Content-Type"] = s;
    return ESP_OK;
}
inline int httpd_resp_set_hdr(httpd_req_t* r, const char* k, const char* v) {
    r->out->headers[k] = v;
    return ESP_OK;
}
inline int httpd_send(httpd_req_t* r, const char* data, size_t size) {
    const size_t n = std::min(size, size_t{5000}); // not always everything at once
    r->out->raw.append(data, n);
    return static_cast<int>(n);
}
inline int httpd_req_async_handler_begin(httpd_req_t* r, httpd_req_t** out) {
    *out = r;
    return ESP_OK;
}
inline int httpd_req_async_handler_complete(httpd_req_t*) { return ESP_OK; }
inline int httpd_req_to_sockfd(httpd_req_t*) { return 1; }
inline int httpd_sess_trigger_close(httpd_handle_t, int) { return ESP_OK; }
inline int httpd_resp_send(httpd_req_t* r, const char* data, size_t size) {
    r->out->body.assign(data, size);
    return ESP_OK;
}
