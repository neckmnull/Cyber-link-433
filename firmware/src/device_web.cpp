#include "device_web.h"
#include "radio_events.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "device_web_assets.h"
#include "esp_http_server.h"
#include "esp_timer.h"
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

// For everything except entering or creating the PIN.
bool read_owner_form(httpd_req_t* req, FormMap& fields) {
    if (!read_post_form(req, fields)) return false;
    if (authorized(req)) return true;
    send_reply(req, 403, "Сначала разблокируйте PIN");
    return false;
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
    if (!cb.get_state_json) return send_reply(req, 503, "{}");
    return send_reply(req, 200, cb.get_state_json(authorized(req)), "application/json; charset=utf-8");
}

esp_err_t handle_send(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    std::string msg;
    const auto it = f.find("msg");
    if (it != f.end()) msg = it->second;
    std::string reply;
    const bool ok = cb.on_send && cb.on_send(msg, reply);
    return send_reply(req, ok ? 202 : 409, reply.empty() ? (ok ? "Передано" : "Ошибка отправки") : reply);
}

esp_err_t handle_sos(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (f["active"] != "0" && f["active"] != "1") return send_reply(req, 400, "Укажите active=0 или 1");
    if (!chat::Beacon::valid(f["msg"])) return send_reply(req, 400, "SOS: до 96 байт UTF-8 без управляющих знаков");
    std::string reply;
    const bool ok = cb.on_sos && cb.on_sos(f["active"] == "1", f["msg"], reply);
    return send_reply(req, ok ? 200 : 409, reply);
}

esp_err_t handle_pair(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    std::string reply;
    if (f["mode"] == "resume") {
        const bool started = cb.on_resume && cb.on_resume(reply);
        return send_reply(req, started ? 200 : 409, reply);
    }
    const bool via_radio = f["mode"] == "radio";
    const bool ok = cb.on_pair && cb.on_pair(via_radio, reply);
    return send_reply(req, ok ? 200 : 409, reply.empty() ? (ok ? "Спаривание запущено" : "Ошибка") : reply);
}

esp_err_t handle_sas(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    const bool confirm = (f.count("ok") && f["ok"] == "1");
    std::string reply;
    const bool ok = cb.on_sas && cb.on_sas(confirm, reply);
    return send_reply(req, ok ? 200 : 409, reply.empty() ? (ok ? "OK" : "Ошибка") : reply);
}

std::string field(FormMap& f, const char* key) {
    const auto it = f.find(key);
    return it == f.end() ? std::string() : it->second;
}

unsigned field_uint(FormMap& f, const char* key, unsigned lo, unsigned hi, unsigned dflt) {
    const std::string v = field(f, key);
    if (v.empty() || v.size() > 9 || v.find_first_not_of("0123456789") != std::string::npos) return dflt;
    const unsigned n = static_cast<unsigned>(std::stoul(v));
    return n < lo ? lo : (n > hi ? hi : n);
}

void take_clock(FormMap& f) {
    const unsigned minutes = field_uint(f, "min", 0, 99999999, 0);
    if (cb.on_clock && minutes > 29000000U) cb.on_clock(minutes); // 2025
}

esp_err_t handle_pin(httpd_req_t* req) {
    FormMap f;
    if (!read_post_form(req, f)) return ESP_OK;
    const std::string pin = f.count("pin") ? f["pin"] : std::string();
    std::string reply;
    prepare_session();
    const bool ok = cb.on_pin && cb.on_pin(pin, reply);
    if (ok) {
        send_session(req);
        take_clock(f);
    }
    return send_reply(req, ok ? 200 : 403, reply.empty() ? (ok ? "Открыто" : "Неверный PIN") : reply);
}

esp_err_t handle_provision(httpd_req_t* req) {
    FormMap f;
    if (!read_post_form(req, f)) return ESP_OK;
    const std::string pin1 = f.count("pin1") ? f["pin1"] : std::string();
    const std::string pin2 = f.count("pin2") ? f["pin2"] : std::string();
    std::string reply;
    prepare_session();
    const bool ok = cb.on_provision && cb.on_provision(pin1, pin2, reply);
    if (ok) {
        send_session(req);
        take_clock(f);
    }
    return send_reply(req, ok ? 200 : 400, reply.empty() ? (ok ? "Хранилище создано" : "Ошибка PIN") : reply);
}

esp_err_t not_supported(httpd_req_t* req) {
    return send_reply(req, 501, "Прошивка этого узла не поддерживает действие");
}

esp_err_t handle_radio(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    // Older clients send `profile` on their own, for example with SOS. Changing the range of one
    // radio only would cut the link, so that stays unsupported.
    const std::string range = field(f, "range"), relay = field(f, "relay");
    std::string reply;
    if (f.size() == 1 && cb.on_relay && (relay == "on" || relay == "off")) {
        const bool ok = cb.on_relay(relay == "on", reply);
        return send_reply(req, ok ? 200 : 409, reply);
    }
    if (f.size() == 1 && cb.on_hops && f.count("hops")) {
        const bool ok = cb.on_hops(field_uint(f, "hops", 0, 99, 0), reply);
        return send_reply(req, ok ? 200 : 409, reply);
    }
    if (f.size() == 1 && cb.on_key_days && f.count("key_days")) {
        const bool ok = cb.on_key_days(field_uint(f, "key_days", 0, 99, 0), reply);
        return send_reply(req, ok ? 200 : 409, reply);
    }
    if (f.size() == 1 && cb.on_callsign && f.count("callsign")) {
        const bool ok = cb.on_callsign(field(f, "callsign"), reply);
        return send_reply(req, ok ? 200 : 409, reply);
    }
    if (f.count("profile") || !cb.on_range || (range != "near" && range != "far")) return not_supported(req);
    const bool ok = cb.on_range(range == "far", reply);
    return send_reply(req, ok ? 200 : 409, reply);
}

esp_err_t handle_stealth(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (!cb.on_stealth) return not_supported(req);
    std::string reply;
    const bool ok = cb.on_stealth(field(f, "silent") == "1", reply);
    return send_reply(req, ok ? 200 : 409, reply.empty() ? (ok ? "OK" : "Ошибка") : reply);
}

esp_err_t handle_bench(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (!cb.on_bench) return not_supported(req);
    std::string reply;
    const bool ok = cb.on_bench(field_uint(f, "count", 1, 1000, 100), field_uint(f, "bytes", 1, 200, 32),
                                field_uint(f, "sf", 7, 12, 9), reply);
    return send_reply(req, ok ? 202 : 409, reply.empty() ? (ok ? "Стенд запущен" : "Ошибка") : reply);
}

esp_err_t handle_haptic_test(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (!cb.on_haptic_test) return not_supported(req);
    std::string reply;
    const bool ok = cb.on_haptic_test(reply);
    return send_reply(req, ok ? 200 : 409, reply.empty() ? (ok ? "OK" : "Ошибка") : reply);
}

esp_err_t handle_wifi(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (!cb.on_wifi || !cb.on_wifi_off) return not_supported(req);
    std::string reply;
    const bool ok = field(f, "off") == "1"
                        ? cb.on_wifi_off(reply)
                        : cb.on_wifi(field(f, "ssid"), field(f, "pass"), field_uint(f, "idle", 0, 240, 15), reply);
    return send_reply(req, ok ? 200 : 400, reply);
}

esp_err_t handle_history(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (!cb.on_history) return not_supported(req);
    std::string reply;
    if (!cb.on_history(field_uint(f, "before", 0, 999999999, 0), reply)) return send_reply(req, 409, reply);
    return send_reply(req, 200, reply, "application/json; charset=utf-8");
}

esp_err_t handle_lock(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (!cb.on_lock) return not_supported(req);
    std::string reply;
    const bool ok = cb.on_lock(reply);
    return send_reply(req, ok ? 200 : 409, reply);
}

esp_err_t handle_zeroize(httpd_req_t* req) {
    FormMap f;
    if (!read_owner_form(req, f)) return ESP_OK;
    if (field(f, "confirm") != "ZEROIZE") return send_reply(req, 400, "Нужно confirm=ZEROIZE");
    if (!cb.on_zeroize) return not_supported(req);
    std::string reply;
    const bool ok = cb.on_zeroize(reply);
    return send_reply(req, ok ? 202 : 409, reply.empty() ? (ok ? "Ключи уничтожаются" : "Ошибка") : reply);
}

} // namespace

esp_err_t start_server(const Callbacks& callbacks) {
    cb = callbacks;
    if (server) return ESP_OK;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 10240;
    cfg.max_uri_handlers = 28;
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
    static const httpd_uri_t routes[] = {
        {"/api/state", HTTP_GET, handle_state, nullptr},
        {"/api/sos", HTTP_POST, handle_sos, nullptr},
        {"/api/send", HTTP_POST, handle_send, nullptr},
        {"/api/pair", HTTP_POST, handle_pair, nullptr},
        {"/api/sas", HTTP_POST, handle_sas, nullptr},
        {"/api/pin", HTTP_POST, handle_pin, nullptr},
        {"/api/provision", HTTP_POST, handle_provision, nullptr},
        {"/api/radio", HTTP_POST, handle_radio, nullptr},
        {"/api/stealth", HTTP_POST, handle_stealth, nullptr},
        {"/api/bench", HTTP_POST, handle_bench, nullptr},
        {"/api/haptic_test", HTTP_POST, handle_haptic_test, nullptr},
        {"/api/history", HTTP_POST, handle_history, nullptr},
        {"/api/lock", HTTP_POST, handle_lock, nullptr},
        {"/api/wifi", HTTP_POST, handle_wifi, nullptr},
        {"/api/zeroize", HTTP_POST, handle_zeroize, nullptr},
    };
    static_assert(device_web_assets::kAssetCount + sizeof(routes) / sizeof(routes[0]) <= 28,
                  "raise cfg.max_uri_handlers");
    for (const auto& r : routes) httpd_register_uri_handler(server, &r);
    return ESP_OK;
}

void stop_server() {
    if (!server) return;
    httpd_stop(server);
    server = nullptr;
}

bool is_running() {
    return server != nullptr;
}

void open_session() {
    std::memcpy(session_token, next_token, sizeof(session_token));
    session_open = true;
}

void end_session() {
    session_open = false;
}

uint32_t last_request_ms() {
    return last_request;
}

} // namespace device_web
