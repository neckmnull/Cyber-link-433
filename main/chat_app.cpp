#include "chat_app.h"

#include <cstdio>
#include <string>

#include "chat_protocol.h"
#include "display.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace chat_app {
namespace {

stm32::UartTransport* radio = nullptr;
chat::Core* core = nullptr;
SemaphoreHandle_t lock = nullptr;
uint8_t peer_id = 0;

uint32_t now_ms() {
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

// Caller holds the lock.
void apply(const chat::Step& step) {
    for (const auto& frame : step.transmit)
        if (radio->send(frame) != ESP_OK) std::printf("\n(UART send failed)\n");
    for (const auto& event : step.events) {
        const unsigned id = event.id;
        const std::string number = "#" + std::to_string(id);
        switch (event.type) {
        case chat::Event::Type::Sent:
            std::printf("(#%u sent)\n", id);
            display::log("> " + event.text, display::Color::Text);
            display::set_line(2, "Отправлено " + number + ", ждём ACK", display::Color::Warn);
            break;
        case chat::Event::Type::Received:
            std::printf("\n[node %u] %s\n", static_cast<unsigned>(peer_id), event.text.c_str());
            display::log("< " + event.text, display::Color::Accent);
            display::set_line(2, "Принято от узла " + std::to_string(peer_id), display::Color::Good);
            break;
        case chat::Event::Type::Delivered:
            std::printf("(#%u delivered)\n", id);
            display::log("  доставлено " + number, display::Color::Good);
            display::set_line(2, "Доставлено " + number, display::Color::Good);
            break;
        case chat::Event::Type::Failed:
            std::printf("(#%u NOT delivered: no ACK)\n", id);
            display::log("  НЕ доставлено " + number, display::Color::Bad);
            display::set_line(2, "Не доставлено " + number, display::Color::Bad);
            break;
        }
    }
    if (!step.events.empty()) {
        std::printf("> ");
        std::fflush(stdout);
    }
}

void radio_task(void*) {
    stm32::Frame frame;
    uint32_t shown_errors = 0;
    uint32_t shown_at = 0;
    for (;;) {
        const bool received = radio->poll(frame, 50);
        chat::Step step;
        xSemaphoreTake(lock, portMAX_DELAY);
        if (received) core->on_frame(frame, step);
        core->tick(now_ms(), step);
        apply(step);
        xSemaphoreGive(lock);
        // A growing count usually means a baud rate mismatch or swapped TX/RX; redraw at most once a second.
        const uint32_t errors = radio->rx_errors();
        if (errors != shown_errors && now_ms() - shown_at >= 1000) {
            shown_errors = errors;
            shown_at = now_ms();
            display::set_line(3, "Ошибок приёма: " + std::to_string(errors), display::Color::Bad);
        }
    }
}

void submit(const std::string& line) {
    chat::Step step;
    xSemaphoreTake(lock, portMAX_DELAY);
    const chat::SendResult result = core->send(line, now_ms(), step);
    apply(step);
    xSemaphoreGive(lock);
    if (result == chat::SendResult::Busy)
        std::printf("(wait: the previous message is not confirmed yet)\n> ");
    else if (result == chat::SendResult::Invalid)
        std::printf("(text must be 1-%u bytes without control characters)\n> ",
                    static_cast<unsigned>(chat::max_text));
    std::fflush(stdout);
}

// Console input is read without a driver: fgetc returns EOF when no byte is waiting.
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
            submit(line);
            line.clear();
        } else if (c == 0x08 || c == 0x7F) {
            if (!line.empty()) {
                line.pop_back();
                std::printf("\b \b");
            }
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
    static stm32::UartTransport transport(config);
    const esp_err_t error = transport.begin();
    if (error != ESP_OK) return error;
    lock = xSemaphoreCreateMutex();
    if (!lock) {
        transport.end();
        return ESP_ERR_NO_MEM;
    }
    // A random first id keeps the peer's duplicate filter working after a reboot.
    static chat::Core chat_core(self, peer, static_cast<uint16_t>(esp_random()));
    radio = &transport;
    core = &chat_core;
    peer_id = peer;
    std::printf("Chat: node %u <-> node %u over UART%d (TX GPIO%d, RX GPIO%d, %d baud)\n",
                static_cast<unsigned>(self), static_cast<unsigned>(peer), config.uart_num,
                config.tx_gpio, config.rx_gpio, config.baud_rate);
    std::printf("Type a message and press Enter. Not encrypted.\n");
    const esp_err_t screen = display::start();
    if (screen != ESP_OK) std::printf("(display unavailable: %s)\n", esp_err_to_name(screen));
    char link[40];
    std::snprintf(link, sizeof(link), "UART%d TX%d RX%d %d", config.uart_num, config.tx_gpio,
                  config.rx_gpio, config.baud_rate);
    display::set_line(0, "Cyber-link 433, узел " + std::to_string(self), display::Color::Accent);
    display::set_line(1, link, display::Color::Dim);
    display::set_line(2, "Готов, ждём сообщений", display::Color::Good);
    display::set_line(3, "Ошибок приёма: 0", display::Color::Dim);
    if (xTaskCreate(radio_task, "chat_radio", 4096, nullptr, 5, nullptr) != pdPASS ||
        xTaskCreate(console_task, "chat_console", 4096, nullptr, 4, nullptr) != pdPASS)
        return ESP_ERR_NO_MEM;
    return ESP_OK;
}

} // namespace chat_app
