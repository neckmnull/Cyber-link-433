#include "stm32_transport.h"

#include <algorithm>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"

namespace stm32 {
namespace {
uart_port_t port(int value) {
    return static_cast<uart_port_t>(value);
}
}

UartTransport::UartTransport(const UartConfig& config) : config_(config) {}

UartTransport::~UartTransport() { end(); }

esp_err_t UartTransport::begin() {
    if (started_) return ESP_OK;
    if (config_.uart_num < UART_NUM_0 || config_.uart_num >= UART_NUM_MAX ||
        config_.tx_gpio < 0 || config_.rx_gpio < 0 || config_.baud_rate <= 0 ||
        config_.rx_buffer_size == 0 || config_.tx_buffer_size == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    uart_config_t config = {};
    config.baud_rate = config_.baud_rate;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    const uart_port_t uart = port(config_.uart_num);
    esp_err_t error = uart_param_config(uart, &config);
    if (error != ESP_OK) return error;
    error = uart_set_pin(uart, config_.tx_gpio, config_.rx_gpio,
                         UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (error != ESP_OK) return error;
    error = uart_driver_install(uart, config_.rx_buffer_size, config_.tx_buffer_size,
                                0, nullptr, 0);
    if (error == ESP_OK) started_ = true;
    return error;
}

void UartTransport::end() {
    if (!started_) return;
    uart_driver_delete(port(config_.uart_num));
    started_ = false;
    reader_.reset();
}

esp_err_t UartTransport::send(const Frame& frame) {
    if (!started_) return ESP_ERR_INVALID_STATE;
    std::vector<uint8_t> encoded;
    if (!encode(frame, encoded)) return ESP_ERR_INVALID_ARG;
    return send_raw(encoded.data(), encoded.size());
}

esp_err_t UartTransport::send_raw(const uint8_t* data, size_t size) {
    if (!started_) return ESP_ERR_INVALID_STATE;
    if (!data || size == 0) return ESP_ERR_INVALID_ARG;
    const int written = uart_write_bytes(port(config_.uart_num), data, size);
    return written == static_cast<int>(size) ? ESP_OK : ESP_FAIL;
}

int UartTransport::read_raw(uint8_t* out, size_t max_size, uint32_t wait_ms) {
    if (!started_ || !out || max_size == 0) return 0;
    const uart_port_t uart = port(config_.uart_num);
    size_t available = 0;
    if (uart_get_buffered_data_len(uart, &available) != ESP_OK) available = 0;
    const size_t wanted = available ? std::min(available, max_size) : 1;
    const TickType_t wait = available ? 0 : pdMS_TO_TICKS(wait_ms);
    const int received = uart_read_bytes(uart, out, wanted, wait);
    return received > 0 ? received : 0;
}

bool UartTransport::poll(Frame& frame, uint32_t wait_ms) {
    if (!started_) return false;
    if (reader_.next(frame)) return true;
    const uart_port_t uart = port(config_.uart_num);
    size_t available = 0;
    if (uart_get_buffered_data_len(uart, &available) != ESP_OK) available = 0;
    // Wait for the first byte only; read whatever is already buffered at once.
    uint8_t buffer[128];
    const size_t wanted = available ? std::min(available, sizeof(buffer)) : 1;
    const TickType_t wait = available ? 0 : pdMS_TO_TICKS(wait_ms);
    const int received = uart_read_bytes(uart, buffer, wanted, wait);
    if (received <= 0) return false;
    reader_.push(buffer, static_cast<size_t>(received));
    return reader_.next(frame);
}

DualTransport::DualTransport(const UartConfig& a, const UartConfig& b) : a_(a), b_(b) {}

esp_err_t DualTransport::begin() {
    const esp_err_t a_error = a_.begin();
    if (a_error != ESP_OK) return a_error;
    const esp_err_t b_error = b_.begin();
    if (b_error != ESP_OK) {
        a_.end();
        return b_error;
    }
    return ESP_OK;
}

void DualTransport::end() {
    a_.end();
    b_.end();
}

esp_err_t DualTransport::send(Channel channel, const Frame& frame) {
    return channel == Channel::A ? a_.send(frame) : b_.send(frame);
}

bool DualTransport::poll(Channel channel, Frame& frame) {
    return channel == Channel::A ? a_.poll(frame) : b_.poll(frame);
}

} // namespace stm32