#include "web.h"
#include "legacy.h"
#include "protocol.h"
#include <cstring>
#include <map>
#include "esp_http_server.h"

namespace web {
namespace {
using Form = std::map<std::string, std::string>;
esp_err_t reply(httpd_req_t* req, int code, const std::string& body, const char* type = "text/plain; charset=utf-8") {
    const char* status = "500 Internal Server Error";
    switch (code) {
    case 200: status = "200 OK"; break;
    case 202: status = "202 Accepted"; break;
    case 400: status = "400 Bad Request"; break;
    case 403: status = "403 Forbidden"; break;
    case 409: status = "409 Conflict"; break;
    case 413: status = "413 Content Too Large"; break;
    case 415: status = "415 Unsupported Media Type"; break;
    case 503: status = "503 Service Unavailable"; break;
    }
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(req, "Content-Security-Policy",
        "default-src 'none'; script-src 'self'; connect-src 'self'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'");
    return httpd_resp_send(req, body.data(), body.size());
}
bool form(httpd_req_t* req, Form& fields) {
    // Cross-origin browser forms cannot set this header. No CORS opt-in is served.
    // This is a browser CSRF barrier, NOT authentication against a network peer.
    char action[8] = {};
    if (httpd_req_get_hdr_value_str(req, "X-StealthMesh", action, sizeof(action)) != ESP_OK ||
        std::strcmp(action, "lab") != 0) { reply(req, 403, "Lab action header required"); return false; }
    char type[96] = {};
    if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        (std::strcmp(type, "application/x-www-form-urlencoded") &&
         std::strcmp(type, "application/x-www-form-urlencoded;charset=UTF-8"))) {
        reply(req, 415, "Use URL-encoded form data"); return false;
    }
    if (req->content_len > 4096) { reply(req, 413, "Body too large"); return false; }
    std::string body(req->content_len, '\0');
    size_t received = 0;
    while (received < body.size()) {
        const int count = httpd_req_recv(req, body.data() + received, body.size() - received);
        if (count <= 0) { reply(req, 400, "Incomplete body"); return false; }
        received += count;
    }
    if (!protocol::parse_form(body, fields)) { reply(req, 400, "Invalid form"); return false; }
    return true;
}
bool number(const Form& fields, const char* name, int low, int high, int32_t& value) {
    const auto found = fields.find(name);
    if (found == fields.end() || found->second.empty() || found->second.size() > 6) return false;
    value = 0;
    for (char c : found->second) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + c - '0';
    }
    return value >= low && value <= high;
}
esp_err_t home(httpd_req_t* req) {
    return reply(req, 200, R"HTML(<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width"><title>StealthMesh lab</title>
<h1>UNSAFE legacy lab</h1><p>No authentication, replay protection or verified delivery.</p>
<p id="state"></p><pre id="chat"></pre><p id="result" role="status"></p>
<form id="send"><label>Peer <input name="to" id="peer" required maxlength="32"></label>
<label>Message <textarea name="msg" required maxlength="512"></textarea></label>
<button>Send</button></form><button id="rekey" type="button">Legacy re-key</button>
<p><a href="/wifi">Settings</a></p><script src="/app.js" defer></script></html>)HTML", "text/html; charset=utf-8");
}
esp_err_t script(httpd_req_t* req) {
    return reply(req, 200, R"JS('use strict';
const result = document.getElementById('result');
async function action(path, body) {
  try {
    const r = await fetch(path, {method:'POST', headers:{'X-StealthMesh':'lab'}, body});
    result.textContent = `${r.status}: ${await r.text()}`;
  } catch (_) { result.textContent = 'Network unavailable; outcome unknown'; }
}
const send = document.getElementById('send');
if (send) {
  send.addEventListener('submit', e => {e.preventDefault(); action('/send', new URLSearchParams(new FormData(send)));});
  document.getElementById('rekey').addEventListener('click', () => action('/hnd', new URLSearchParams({to:document.getElementById('peer').value})));
  async function poll() {
    try {
      const r = await fetch('/upd'); if (!r.ok) throw new Error(); const d = await r.json();
      document.getElementById('chat').textContent = d.log.join('\n');
      document.getElementById('state').textContent = `${d.id}; AUX ready: ${d.radio_ready}; legacy key: ${d.session} (not secure)`;
      const p = document.getElementById('peer'); if (!p.value) p.value = d.peer;
    } catch (_) { document.getElementById('state').textContent = 'Device unavailable'; }
    setTimeout(poll, 1000);
  } poll();
}
const settings = document.getElementById('settings');
if (settings) {
  settings.addEventListener('submit', e => {e.preventDefault(); action('/save', new URLSearchParams(new FormData(settings)));});
  document.getElementById('sound').addEventListener('click', () => action('/test_sound', new URLSearchParams()));
}
)JS", "application/javascript; charset=utf-8");
}
esp_err_t update(httpd_req_t* req) { return reply(req, 200, legacy::snapshot_json(), "application/json"); }
esp_err_t wifi(httpd_req_t* req) {
    const auto s = legacy::public_settings();
    std::string html = "<!doctype html><html lang=\"en\"><meta charset=\"utf-8\"><title>Lab settings</title>"
        "<h1>Lab settings</h1><p>Password is never returned. Blank keeps the saved password.</p>"
        "<form id=\"settings\"><label>SSID <input name=\"s\" required maxlength=\"32\" value=\"" +
        protocol::html_escape(s.ssid) + "\"></label>"
        "<label>Password <input name=\"p\" type=\"password\" maxlength=\"63\" autocomplete=\"new-password\"></label>"
        "<label>E32 option byte (verify module manual) <select name=\"pw\">";
    html += std::string("<option value=\"68\"") + (s.power == 0x44 ? " selected" : "") + ">0x44</option>";
    html += std::string("<option value=\"71\"") + (s.power == 0x47 ? " selected" : "") + ">0x47</option></select></label>";
    html += std::string("<label>Mute <input type=\"checkbox\" name=\"mt\" value=\"1\"") +
        (s.mute ? " checked" : "") + "></label>";
    html += "<label>Frequency <input name=\"fr\" type=\"number\" min=\"100\" max=\"10000\" value=\"" +
        std::to_string(s.frequency) + "\" required></label>";
    html += "<label>Duration <input name=\"dr\" type=\"number\" min=\"10\" max=\"2000\" value=\"" +
        std::to_string(s.duration) + "\" required></label><button>Save and restart</button></form>"
        "<button id=\"sound\" type=\"button\">Test saved sound settings</button>"
        "<p id=\"result\" role=\"status\"></p><a href=\"/\">Chat</a><script src=\"/app.js\" defer></script></html>";
    return reply(req, 200, html, "text/html; charset=utf-8");
}
esp_err_t mutate(httpd_req_t* req) {
    Form fields;
    if (!form(req, fields)) return ESP_FAIL; // Close unread/invalid request, avoid stream desync.
    legacy::Result result{400, "Invalid request"};
    const auto operation = static_cast<const char*>(req->user_ctx);
    if (!std::strcmp(operation, "send")) result = legacy::send(fields["to"], fields["msg"]);
    else if (!std::strcmp(operation, "hnd")) result = legacy::rekey(fields["to"]);
    else if (!std::strcmp(operation, "sound")) result = legacy::test_sound();
    else {
        legacy::Settings value;
        const std::string ssid = fields["s"], password = fields["p"];
        int32_t power;
        if (ssid.empty() || ssid.size() > 32 || password.size() > 63 ||
            !number(fields, "pw", 68, 71, power) || (power != 68 && power != 71) ||
            !number(fields, "fr", 100, 10000, value.frequency) ||
            !number(fields, "dr", 10, 2000, value.duration) ||
            (fields.count("mt") && fields["mt"] != "1")) return reply(req, 400, "Invalid settings");
        std::memcpy(value.ssid, ssid.c_str(), ssid.size() + 1);
        std::memcpy(value.password, password.c_str(), password.size() + 1);
        value.power = static_cast<uint8_t>(power);
        value.mute = fields.count("mt") != 0;
        result = legacy::save(value);
    }
    return reply(req, result.status, result.message);
}
}
esp_err_t start() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;
    config.stack_size = 8192;
    config.recv_wait_timeout = 3;
    config.send_wait_timeout = 3;
    config.lru_purge_enable = true;
    httpd_handle_t server;
    esp_err_t rc = httpd_start(&server, &config);
    if (rc != ESP_OK) return rc;
    struct Route { const char* uri; httpd_method_t method; esp_err_t (*handler)(httpd_req_t*); const char* operation; };
    const Route routes[] = {
        {"/", HTTP_GET, home, nullptr}, {"/app.js", HTTP_GET, script, nullptr},
        {"/upd", HTTP_GET, update, nullptr}, {"/wifi", HTTP_GET, wifi, nullptr},
        {"/send", HTTP_POST, mutate, "send"}, {"/hnd", HTTP_POST, mutate, "hnd"},
        {"/save", HTTP_POST, mutate, "save"}, {"/test_sound", HTTP_POST, mutate, "sound"}
    };
    for (const auto& route : routes) {
        httpd_uri_t uri = {};
        uri.uri = route.uri;
        uri.method = route.method;
        uri.handler = route.handler;
        uri.user_ctx = const_cast<char*>(route.operation);
        rc = httpd_register_uri_handler(server, &uri);
        if (rc != ESP_OK) { httpd_stop(server); return rc; }
    }
    return ESP_OK;
}
}