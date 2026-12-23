// The whole application of one radio, compiled from the real sources against esp_idf.h.
// Loading a fresh copy of this library is a reboot: every static variable starts again.
#include "esp_idf.h"

#include "c6_peripherals.h"
#include "card.h"
#include "chat_protocol.h"
#include "display.h"
#include "radio_events.h"
#include "tamper_guard.h"

namespace std {
inline int sim_printf(const char* format, ...) {
    char text[1024];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    board->console += text;
    return n;
}
} // namespace std
#define printf sim_printf
#include "chat_app.cpp"
#include "device_web.cpp"
#undef printf

#include "sim_random.h"
static bool random_used = false;
unsigned std::sim_random_device::operator()() {
    random_used = true;
    return board->random();
}

namespace stm32 {
UartTransport::UartTransport(const UartConfig& config) : config_(config) {}
UartTransport::~UartTransport() {}
esp_err_t UartTransport::begin() {
    started_ = true;
    return ESP_OK;
}
void UartTransport::end() {}
esp_err_t UartTransport::send_raw(const uint8_t* data, size_t size) {
    board->uart_write(data, size);
    return ESP_OK;
}
int UartTransport::read_raw(uint8_t* out, size_t max, uint32_t wait_ms) {
    if (sim_mutex) board->fault("the radio task sleeps while it holds the mutex");
    const int n = board->uart_read(out, max, wait_ms);
    for (; sim_espnow_pending; --sim_espnow_pending) sim_espnow_sent(nullptr, 0);
    return n;
}
} // namespace stm32

namespace display {
// Every change sends all 172x320 pixels over a 20 MHz bus.
static void redraw() {
    ++board->redraws;
    board->spend_us(45000);
}
esp_err_t start() {
    board->light = true;
    return ESP_OK;
}
void set_line(size_t index, const std::string& text, Color color) {
    board->line[index] = text;
    board->line_color[index] = static_cast<uint8_t>(color);
    redraw();
}
void log(const std::string& text, Color color) {
    board->log.push_back(text);
    ++board->logged;
    board->log_color.push_back(static_cast<uint8_t>(color));
    if (board->log.size() > 20) board->log.pop_front();
    if (board->log_color.size() > board->log.size()) board->log_color.pop_front();
    redraw();
}
void clear_log() {
    board->log.clear();
    board->log_color.clear();
    redraw();
}
void show_qr(const qr::Matrix&, const std::string&, const std::string&) {
    board->qr = true;
    redraw();
}
void hide_qr() {
    board->qr = false;
    redraw();
}
void set_backlight(bool on) {
    if (board->light && !on) ++board->light_offs;
    board->light = on;
}
} // namespace display

namespace card {
uint32_t open() { return static_cast<uint32_t>(board->card.size()); }
bool read(uint32_t offset, uint8_t* out, size_t size) {
    board->spend_us(1500);
    ++board->card_reads;
    if (offset + size > board->card.size()) return false; // the card has been taken out
    std::copy_n(board->card.begin() + offset, size, out);
    return true;
}

static std::string history;
bool history_open(const char* name, uint32_t& size) {
    if (board->card.empty()) return false;
    history = name;
    size = static_cast<uint32_t>(board->card_files[history].size());
    return true;
}
bool history_read(uint32_t offset, uint8_t* out, size_t size) {
    board->spend_us(1500);
    const auto& file = board->card_files[history];
    if (board->card.empty() || offset + size > file.size()) return false;
    std::copy_n(file.begin() + offset, size, out);
    return true;
}
bool history_write(uint32_t offset, const uint8_t* data, size_t size) {
    board->spend_us(10000);
    if (board->card.empty()) return false;
    auto& file = board->card_files[history];
    if (file.size() < offset + size) file.resize(offset + size);
    std::copy_n(data, size, file.begin() + offset);
    return true;
}
void history_remove(const char* name) {
    if (!board->card.empty()) board->card_files.erase(name);
}
} // namespace card

namespace tamper {
bool Guard::hw_begin() {
    // The hardware noise source is not available after the ADC and Wi-Fi start.
    if (!random_used) board->fault("the ADC starts before the random generator is seeded");
    return true;
}
bool Guard::hw_read_mv(int& loop, int& latch, float& die_c) {
    board->spend_us(700); // two conversions and the temperature sensor
    loop = board->loop_mv;
    latch = board->latch_mv;
    die_c = board->die_c;
    return true;
}
bool Guard::hw_read_battery_pin_mv(int& mv) {
    board->spend_us(300);
    mv = board->battery_pin_mv;
    return true;
}
bool Guard::hw_arm_cold_latch() {
    board->spend_us(2500);
    board->arm_latch();
    return true;
}
} // namespace tamper

namespace peripherals {
bool hw_init() { return true; }
void hw_apply_alert(const AlertOutput& out) {
    if (out.tone_hz && !board->tone) ++board->beeps;
    if (out.vibro_on && !board->vibro) ++board->buzzes;
    board->tone = out.tone_hz;
    board->vibro = out.vibro_on;
}
void hw_poll_inputs(uint32_t now, int8_t& turn, ButtonEvent& ok, ButtonEvent& pair) {
    static ButtonTracker ok_button(1000, 35), pair_button(1500, 35); // as in c6_peripherals.cpp
    turn = static_cast<int8_t>(board->turns);
    board->turns = 0;
    ok = ok_button.update(board->ok, now);
    pair = pair_button.update(board->pair, now);
}
bool hw_is_charging() { return false; }
} // namespace peripherals

SIM_EXPORT void sim_esp_run(EspBoard* b, int node) {
    board = b;
    const stm32::UartConfig uart = {1, 18, 19, 115200, 1024, 1024};
    if (chat_app::start(uart, static_cast<uint8_t>(node), static_cast<uint8_t>(3 - node)) != ESP_OK)
        board->fault("chat_app::start failed");
    sim_radio_task(nullptr);
}
SIM_EXPORT void sim_esp_command(const char* line) { chat_app::handle_command(line); }
SIM_EXPORT void sim_esp_espnow(const uint8_t* data, int size, int rssi) {
    sim_rx_ctrl_t control{rssi};
    const esp_now_recv_info_t info{&control};
    chat_app::espnow_recv_cb(&info, data, size);
}
SIM_EXPORT void sim_esp_http(const HttpRequest* in, HttpReply* out) {
    for (const auto& r : sim_routes) {
        if (in->path != r.uri || (in->method == "POST") != (r.method == HTTP_POST)) continue;
        httpd_req_t request{r.user_ctx, in->body.size(), in, out, 0};
        sim_in_handler = true;
        r.handler(&request);
        sim_in_handler = false;
        const auto it = out->headers.find("Set-Cookie");
        if (it != out->headers.end()) out->set_cookie = it->second.substr(0, it->second.find(';'));
        return;
    }
    out->status = sim_routes.empty() ? 0 : 404;
}
