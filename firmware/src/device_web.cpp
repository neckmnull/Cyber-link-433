#include "device_web.h"
#include "radio_events.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <new>
#include <string>

#include "app_file.h"
#include "card.h"
#include "device_web_assets.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "security_core.h"

namespace device_web {
namespace {

httpd_handle_t server = nullptr;
Callbacks cb{};

// One client at a time: the last one that entered the PIN. The Wi-Fi password alone is not enough
// to read messages or send them. Only the httpd task writes the token.
char session_token[33] = {}, next_token[33] = {};
char session_cookie[80] = {}; // httpd keeps the header pointer until the reply is sent
std::atomic<bool> session_open{false};
std::atomic<uint32_t> last_request{0};

// Before the PIN is checked: the session opens in open_session(), at the same moment as the radio.
void prepare_session() {
    uint8_t random[16];
    security::fill_random(random, sizeof(random));
    for (size_t i = 0; i < sizeof(random); ++i) {
        std::snprintf(next_token + 2 * i, 3, "%02x", random[i]);
    }
}

void send_session(httpd_req_t* req) {
    std::snprintf(session_cookie, sizeof(session_cookie), "sid=%s; HttpOnly; SameSite=Strict; Path=/",
                  session_token);
    httpd_resp_set_hdr(req, "Set-Cookie", session_cookie);
}

bool authorized(httpd_req_t* req) {
    char sid[sizeof(session_token)] = {};
    size_t size = sizeof(sid);
    if (!session_open || httpd_req_get_cookie_val(req, "sid", sid, &size) != ESP_OK) return false;
    const bool ok = security::constant_time_eq(reinterpret_cast<const uint8_t*>(sid),
                                               reinterpret_cast<const uint8_t*>(session_token), sizeof(sid) - 1);
    if (ok) last_request = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    return ok;
}

using FormMap = std::map<std::string, std::string>;

int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool url_decode(const std::string& src, std::string& dst) {
    dst.clear();
    dst.reserve(src.size());
    for (size_t i = 0; i < src.size(); ++i) {
        const char c = src[i];
        if (c == '+') {
            dst.push_back(' ');
        } else if (c == '%') {
            if (i + 2 >= src.size()) return false;
            const int hi = hex_val(src[i + 1]);
            const int lo = hex_val(src[i + 2]);
            if (hi < 0 || lo < 0) return false;
            dst.push_back(static_cast<char>((hi << 4) | lo));
            i += 2;
        } else {
            dst.push_back(c);
        }
    }
    return true;
}

bool parse_form(const std::string& body, FormMap& out) {
    out.clear();
    size_t pos = 0;
    while (pos <= body.size()) {
        const size_t amp = body.find('&', pos);
        const std::string pair = body.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        if (!pair.empty()) {
            const size_t eq = pair.find('=');
            const std::string rk = (eq == std::string::npos) ? pair : pair.substr(0, eq);
            const std::string rv = (eq == std::string::npos) ? std::string() : pair.substr(eq + 1);
            std::string k, v;
            if (!url_decode(rk, k) || !url_decode(rv, v)) return false;
            out[k] = v;
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return true;
}

void set_security_headers(httpd_req_t* req) {
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(req, "Content-Security-Policy",
                       "default-src 'none'; style-src 'self'; script-src 'self'; img-src 'self' data: blob:; "
                       "connect-src 'self'; worker-src 'self'; manifest-src 'self'; form-action 'self'; "
                       "frame-ancestors 'none'; base-uri 'none'");
}

esp_err_t send_reply(httpd_req_t* req, int code, const std::string& body,
                     const char* content_type = "text/plain; charset=utf-8") {
    const char* status = "500 Internal Server Error";
    switch (code) {
    case 200: status = "200 OK"; break;
    case 202: status = "202 Accepted"; break;
    case 400: status = "400 Bad Request"; break;
    case 403: status = "403 Forbidden"; break;
    case 404: status = "404 Not Found"; break;
    case 409: status = "409 Conflict"; break;
    case 413: status = "413 Content Too Large"; break;
    case 415: status = "415 Unsupported Media Type"; break;
    case 501: status = "501 Not Implemented"; break;
    case 503: status = "503 Service Unavailable"; break;
    default: break;
    }
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, content_type);
    set_security_headers(req);
    return httpd_resp_send(req, body.data(), body.size());
}

bool read_post_form(httpd_req_t* req, FormMap& fields) {
    char csrf[8] = {};
    if (httpd_req_get_hdr_value_str(req, "X-CyberLink", csrf, sizeof(csrf)) != ESP_OK ||
        std::strcmp(csrf, "1") != 0) {
        send_reply(req, 403, "Требуется заголовок X-CyberLink");
        return false;
    }
    if (req->content_len > 2048) {
        send_reply(req, 413, "Слишком большой запрос");
        return false;
    }
    std::string body(req->content_len, '\0');
    size_t got = 0;
    while (got < body.size()) {
        const int n = httpd_req_recv(req, body.data() + got, body.size() - got);
        if (n <= 0) {
            send_reply(req, 400, "Обрыв тела запроса");
            return false;
        }
        got += static_cast<size_t>(n);
    }
    if (!parse_form(body, fields)) {
        send_reply(req, 400, "Некорректная форма");
        return false;
    }
    return true;
}

// Static companion assets are pre-gzipped by tools/pack_companion_pwa.py into device_web_assets.h.
esp_err_t handle_asset(httpd_req_t* req) {
    const auto* a = static_cast<const device_web_assets::Asset*>(req->user_ctx);
    httpd_resp_set_status(req, "200 OK");
    httpd_resp_set_type(req, a->mime);
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    set_security_headers(req);
    return httpd_resp_send(req, reinterpret_cast<const char*>(a->gz), a->gz_len);
}

esp_err_t handle_state(httpd_req_t* req) {
    return send_reply(req, 200, cb.get_state_json(authorized(req)), "application/json; charset=utf-8");
}

unsigned number(FormMap& f, const char* key, unsigned lo, unsigned hi, unsigned dflt) {
    const std::string& v = f[key];
    if (v.empty() || v.size() > 9 || v.find_first_not_of("0123456789") != std::string::npos) return dflt;
    return std::clamp(static_cast<unsigned>(std::stoul(v)), lo, hi);
}

// The PIN opens the radio, two new ones make it ready. Both open the session of this phone.
esp_err_t handle_codes(httpd_req_t* req) {
    const bool fresh = req->user_ctx != nullptr;
    FormMap f;
    if (!read_post_form(req, f)) return ESP_OK;
    std::string reply;
    prepare_session();
    if (!(fresh ? cb.on_provision(f["pin1"], f["pin2"], reply) : cb.on_pin(f["pin"], reply))) return send_reply(req, fresh ? 400 : 403, reply);
    send_session(req);
    const unsigned minutes = number(f, "min", 0, 99999999, 0);
    if (minutes > 29000000U) cb.on_clock(minutes); // 2025
    return send_reply(req, 200, reply);
}

// ---------------------------------------------------------------- what the owner of the session may ask for
int done(bool ok, int good = 200, int bad = 409) { return ok ? good : bad; }

int do_sos(FormMap& f, std::string& reply) {
    if (f["active"] != "0" && f["active"] != "1") return reply = "Укажите active=0 или 1", 400;
    if (!chat::Beacon::valid(f["msg"])) return reply = "SOS: до 96 байт UTF-8 без управляющих знаков", 400;
    return done(cb.on_sos(f["active"] == "1", f["msg"], reply));
}

int do_radio(FormMap& f, std::string& reply) {
    // Older clients send `profile` on their own, for example with SOS. Changing the range of one
    // radio only would cut the link, so that stays unsupported.
    if (f.size() == 1) {
        if (f.count("hops")) return done(cb.on_hops(number(f, "hops", 0, 99, 0), reply));
        if (f.count("key_days")) return done(cb.on_key_days(number(f, "key_days", 0, 99, 0), reply));
        if (f.count("nick")) return done(cb.on_nick(f["nick"], reply));
        if (f.count("callsign")) return done(cb.on_callsign(f["callsign"], reply));
        if (f.count("relay") && (f["relay"] == "on" || f["relay"] == "off")) return done(cb.on_relay(f["relay"] == "on", reply));
    }
    if (f.count("profile") || (f["range"] != "near" && f["range"] != "far")) return reply = "Прошивка этого узла не поддерживает действие", 501;
    return done(cb.on_range(f["range"] == "far", reply));
}

int do_group(FormMap& f, std::string& reply) {
    if (f["do"] == "send") return reply = "Для сообщений есть /api/send", 400; // the only door for texts
    return done(cb.on_group(f["do"], f["name"], f["me"], reply));
}

int do_wifi(FormMap& f, std::string& reply) {
    return done(f["off"] == "1" ? cb.on_wifi_off(reply) : cb.on_wifi(f["ssid"], f["pass"], number(f, "idle", 0, 240, 15), reply), 200, 400);
}

int do_zeroize(FormMap& f, std::string& reply) {
    if (f["confirm"] != "ZEROIZE") return reply = "Нужно confirm=ZEROIZE", 400;
    return done(cb.on_zeroize(reply), 202);
}

struct Action {
    const char* uri;
    int (*run)(FormMap& f, std::string& reply); // returns the HTTP status
    bool json = false;
};
const Action actions[] = {
    {"/api/sos", do_sos},
    {"/api/send", [](FormMap& f, std::string& reply) {
        return done(f.count("group") ? cb.on_group("send", f["msg"], "", reply) : cb.on_send(f["msg"], reply), 202);
    }},
    {"/api/pair", [](FormMap& f, std::string& reply) { return done(f["mode"] == "resume" ? cb.on_resume(reply) : cb.on_pair(f["mode"] == "radio", reply)); }},
    {"/api/sas", [](FormMap& f, std::string& reply) { return done(cb.on_sas(f["ok"] == "1", reply)); }},
    {"/api/radio", do_radio},
    {"/api/stealth", [](FormMap& f, std::string& reply) { return done(cb.on_stealth(f["silent"] == "1", reply)); }},
    {"/api/haptic_test", [](FormMap&, std::string& reply) { return done(cb.on_haptic_test(reply)); }},
    {"/api/group", do_group},
    {"/api/find", [](FormMap& f, std::string& reply) { return done(cb.on_find(f["do"], f["no"], reply)); }},
    {"/api/history", [](FormMap& f, std::string& reply) { return done(cb.on_history(number(f, "before", 0, 999999999, 0), reply)); }, true},
    {"/api/lock", [](FormMap&, std::string& reply) { return done(cb.on_lock(reply)); }},
    {"/api/wifi", do_wifi},
    {"/api/zeroize", do_zeroize},
};

esp_err_t handle_action(httpd_req_t* req) {
    const auto& action = *static_cast<const Action*>(req->user_ctx);
    FormMap f;
    if (!read_post_form(req, f)) return ESP_OK;
    if (!authorized(req)) return send_reply(req, 403, "Сначала разблокируйте PIN");
    std::string reply;
    const int code = action.run(f, reply);
    return send_reply(req, code, reply, action.json && code == 200 ? "application/json; charset=utf-8" : "text/plain; charset=utf-8");
}

// ---------------------------------------------------------------- the Android app
constexpr size_t app_block = 8192; // as in tools/pack_app.py
std::atomic<uint32_t> app_on_card{0};
std::atomic<bool> app_busy{false}, app_stop{false};

bool send_all(httpd_req_t* req, const char* data, size_t size) {
    while (size) {
        const int n = httpd_send(req, data, size);
        if (n <= 0) return false;
        data += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

// The hash of the whole file is known only at the end, so the last block waits for it: a changed file never arrives whole.
bool send_app(httpd_req_t* req) {
    static constexpr uint8_t expected[32] = APP_FILE_HASH;
    const std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[32 + app_block]());
    const uint32_t size = card::app_open();
    char head[256];
    const int n = std::snprintf(head, sizeof(head), "HTTP/1.1 200 OK\r\nContent-Type: application/vnd.android.package-archive\r\n"
                                "Content-Length: %u\r\nContent-Disposition: attachment; filename=\"cyber-link.apk\"\r\n"
                                "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n", static_cast<unsigned>(size));
    if (!buf || size != APP_FILE_SIZE || !send_all(req, head, static_cast<size_t>(n))) return false;
    for (uint32_t at = 0; at < size;) {
        const size_t part = std::min<size_t>(app_block, size - at);
        uint8_t hash[32];
        if (app_stop || !card::app_read(buf.get() + 32, part)) return false;
        security::sha256(buf.get(), 32 + part, hash);
        std::memcpy(buf.get(), hash, sizeof(hash));
        at += part;
        if (at == size && !security::constant_time_eq(hash, expected, sizeof(hash))) return false;
        if (!send_all(req, reinterpret_cast<const char*>(buf.get() + 32), part)) return false;
        last_request = static_cast<uint32_t>(esp_timer_get_time() / 1000); // the Wi-Fi stays on
    }
    return true;
}

// It takes a minute or more, so the server itself goes on with the chat meanwhile.
void app_task(void* arg) {
    auto* req = static_cast<httpd_req_t*>(arg);
    send_app(req);
    card::app_close();
    const httpd_handle_t handle = req->handle;
    const int socket = httpd_req_to_sockfd(req);
    httpd_req_async_handler_complete(req); // first: closing frees what it still needs
    httpd_sess_trigger_close(handle, socket);
    app_busy = false;
    vTaskDelete(nullptr);
}

// Without the PIN: the app is no secret, and the phone has it before the owner enters anything.
esp_err_t handle_app(httpd_req_t* req) {
    if (!app_on_card) return send_reply(req, 404, "На карте памяти нет приложения для этой рации");
    if (app_busy.exchange(true)) return send_reply(req, 503, "Приложение уже скачивают, подождите минуту");
    app_stop = false;
    httpd_req_t* copy = nullptr;
    TaskHandle_t task = nullptr;
    if (httpd_req_async_handler_begin(req, &copy) == ESP_OK) {
        if (xTaskCreate(app_task, "app_file", 6144, copy, 3, &task) == pdPASS) return ESP_OK;
        httpd_req_async_handler_complete(copy);
    }
    app_busy = false;
    return send_reply(req, 503, "Рации не хватает памяти, попробуйте ещё раз");
}

} // namespace

esp_err_t start_server(const Callbacks& callbacks) {
    cb = callbacks;
    if (server) return ESP_OK;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 10240;
    cfg.max_uri_handlers = 32;
    cfg.lru_purge_enable = true;
    const esp_err_t err = httpd_start(&server, &cfg);
    if (err != ESP_OK) {
        server = nullptr;
        return err;
    }
    for (const auto& a : device_web_assets::kAssets) {
        const httpd_uri_t r{a.uri, HTTP_GET, handle_asset, const_cast<device_web_assets::Asset*>(&a)};
        httpd_register_uri_handler(server, &r);
    }
    static char fresh[] = "two new codes";
    static const httpd_uri_t routes[] = {
        {"/api/state", HTTP_GET, handle_state, nullptr},
        {"/app.apk", HTTP_GET, handle_app, nullptr},
        {"/api/pin", HTTP_POST, handle_codes, nullptr},
        {"/api/provision", HTTP_POST, handle_codes, fresh},
    };
    static_assert(device_web_assets::kAssetCount + std::size(routes) + std::size(actions) <= 32, "raise cfg.max_uri_handlers");
    for (const auto& r : routes) httpd_register_uri_handler(server, &r);
    for (const auto& a : actions) {
        const httpd_uri_t r{a.uri, HTTP_POST, handle_action, const_cast<Action*>(&a)};
        httpd_register_uri_handler(server, &r);
    }
    return ESP_OK;
}

bool app_finished() {
    app_stop = true;
    return !app_busy;
}

void stop_server() {
    if (!server) return;
    while (!app_finished()) vTaskDelay(pdMS_TO_TICKS(20));
    httpd_stop(server);
    server = nullptr;
}

void open_session() {
    std::memcpy(session_token, next_token, sizeof(session_token));
    session_open = true;
}

void end_session() {
    session_open = false;
}

void find_app() {
    const uint32_t size = card::app_open();
    card::app_close();
    app_on_card = size == APP_FILE_SIZE ? size : 0U;
}

uint32_t app_size() {
    return app_on_card;
}

uint32_t last_request_ms() {
    return last_request;
}

} // namespace device_web
