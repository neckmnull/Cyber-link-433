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
// An app of 20000 bytes "0123456789012..." for app_from_the_radio.
#define HISTORY_PER_FILE 40U
#define APP_FILE_SIZE 20000U
#define APP_FILE_HASH {165, 96, 44, 196, 59, 167, 69, 93, 250, 29, 182, 13, 129, 85, 177, 88, 194, 170, 88, 161, 128, 165, 134, 121, 185, 136, 239, 96, 128, 5, 209, 214}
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
esp_err_t UartTransport::begin() {
    started_ = true;
    return ESP_OK;
}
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
esp_err_t start() {
    board->light = true;
    return ESP_OK;
}
// Every change sends all 172x320 pixels over a 20 MHz bus.
void show(const screen::State& s) {
    board->shown.clear();
    screen::Canvas canvas(board->picture.data(), 0, board->picture.empty() ? 0 : screen::H);
    canvas.words = &board->shown;
    screen::draw(s, canvas);
    ++board->frames;
    board->spend_us(55000);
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

static std::string talk;
using Files = std::map<std::string, std::vector<uint8_t>>;
// As on the board, the place is chosen at the start, and only an error changes it.
static bool chosen = false, on_card = false, refused = false;
static Files* place() {
    if (!chosen) {
        chosen = true;
        refused = !board->card.empty() && board->card_refuses;
        on_card = !board->card.empty() && !(refused && board->flash_place);
    }
    return on_card ? (board->card.empty() ? nullptr : &board->card_files) : board->flash_place ? &board->flash_files : nullptr;
}
static std::string name_of(const std::string& name, uint32_t file) {
    char number[8];
    std::snprintf(number, sizeof(number), ".%03u", static_cast<unsigned>(file));
    return name + number;
}
static bool find(const Files& files, const std::string& name, uint32_t& oldest, uint32_t& newest) {
    bool any = false;
    for (const auto& f : files) { // in order
        if (f.first.compare(0, name.size() + 1, name + ".") != 0) continue;
        newest = static_cast<uint32_t>(std::stoul(f.first.substr(name.size() + 1)));
        if (!any) oldest = newest;
        any = true;
    }
    return any;
}
bool history_files(const char* name, uint32_t& oldest, uint32_t& newest) {
    talk = name;
    oldest = newest = 0;
    auto* files = place();
    if (!files) return false;
    find(*files, talk, oldest, newest);
    return true;
}
bool history_open(const char* name, uint32_t file, uint32_t& size) {
    talk = name;
    auto* files = place();
    if (!files) return false;
    if (files == &board->flash_files && file >= 2) files->erase(name_of(talk, file - 2));
    size = static_cast<uint32_t>((*files)[name_of(talk, file)].size());
    return true;
}
bool history_read(uint32_t file, uint32_t offset, uint8_t* out, size_t size) {
    board->spend_us(1500);
    auto* files = place();
    const auto it = files ? files->find(name_of(talk, file)) : decltype(files->end()){};
    if (!files || it == files->end() || offset + size > it->second.size()) return false;
    std::copy_n(it->second.begin() + offset, size, out);
    return true;
}
bool history_write(uint32_t file, uint32_t offset, const uint8_t* data, size_t size) {
    board->spend_us(place() == &board->flash_files ? 120000 : 10000); // the flash has to erase first
    auto* files = place();
    if (!files || (files == &board->card_files && board->card_refuses)) return false;
    auto& bytes = (*files)[name_of(talk, file)];
    if (bytes.size() < offset + size) bytes.resize(offset + size);
    std::copy_n(data, size, bytes.begin() + offset);
    return true;
}
bool history_on_card() { return place(), on_card; }
bool history_to_flash() {
    if (!on_card || !board->flash_place) return false;
    on_card = false;
    return refused = true;
}
bool refuses() { return place(), refused; }
bool spare_files(uint32_t& oldest, uint32_t& newest) {
    return place() == &board->card_files && board->flash_place && find(board->flash_files, talk, oldest, newest);
}
bool spare_read(uint32_t file, uint32_t offset, uint8_t* out, size_t size) {
    const auto it = board->flash_files.find(name_of(talk, file));
    if (it == board->flash_files.end() || offset + size > it->second.size()) return false;
    std::copy_n(it->second.begin() + offset, size, out);
    return true;
}
void spare_remove() {
    for (auto it = board->flash_files.begin(); it != board->flash_files.end();)
        it = it->first.compare(0, talk.size() + 1, talk + ".") == 0 ? board->flash_files.erase(it) : std::next(it);
}
void history_remove(const char* name) {
    for (auto* files : {&board->card_files, &board->flash_files}) {
        if (files == &board->card_files && board->card.empty()) continue;
        for (auto it = files->begin(); it != files->end();) it = it->first.compare(0, 9, std::string(name) + ".") == 0 ? files->erase(it) : std::next(it);
    }
}

static size_t app_at = 0;
uint32_t app_open() {
    app_at = 0;
    const auto file = board->card_files.find("CYBERLNK.APK");
    return board->card.empty() || file == board->card_files.end() ? 0U : static_cast<uint32_t>(file->second.size());
}
bool app_read(uint8_t* out, size_t size) {
    board->spend_us(4000);
    const auto& file = board->card_files["CYBERLNK.APK"];
    if (board->card.empty() || app_at + size > file.size()) return false;
    std::copy_n(file.begin() + static_cast<long>(app_at), size, out);
    app_at += size;
    return true;
}
void app_close() {}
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
bool hw_pair_pressed() { return board->pair; }
} // namespace peripherals

SIM_EXPORT void sim_esp_run(EspBoard* b) {
    board = b;
    if (chat_app::start() != ESP_OK)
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
        httpd_req_t request{r.user_ctx, in->body.size(), in, out, 0, nullptr};
        sim_in_handler = true;
        r.handler(&request);
        sim_in_handler = false;
        const auto it = out->headers.find("Set-Cookie");
        if (it != out->headers.end()) out->set_cookie = it->second.substr(0, it->second.find(';'));
        return;
    }
    out->status = sim_routes.empty() ? 0 : 404;
}
