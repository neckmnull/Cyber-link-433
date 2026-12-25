#include "stm32_transport.h"

#include <algorithm>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "hardware_profile_c6.h"

namespace stm32 {
namespace {
constexpr uart_port_t uart = static_cast<uart_port_t>(RED_RADIO_UART_NUM);
}

esp_err_t UartTransport::begin() {
    if (started_) return ESP_OK;
    uart_config_t config = {};
    config.baud_rate = RED_RADIO_UART_BAUD;
    config.data_bits = UART_DATA_8_BITS;
    config.parity = UART_PARITY_DISABLE;
    config.stop_bits = UART_STOP_BITS_1;
    config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    config.source_clk = UART_SCLK_DEFAULT;
    esp_err_t error = uart_param_config(uart, &config);
    if (error != ESP_OK) return error;
    error = uart_set_pin(uart, RED_RADIO_TX_GPIO, RED_RADIO_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (error != ESP_OK) return error;
    gpio_pullup_en(static_cast<gpio_num_t>(RED_RADIO_RX_GPIO)); // without the pod the open wire brings noise
    error = uart_driver_install(uart, RED_RADIO_UART_BUFFER, RED_RADIO_UART_BUFFER, 0, nullptr, 0);
    started_ = error == ESP_OK;
    return error;
}

esp_err_t UartTransport::send_raw(const uint8_t* data, size_t size) {
    if (!started_) return ESP_ERR_INVALID_STATE;
    if (!data || size == 0) return ESP_ERR_INVALID_ARG;
    return uart_write_bytes(uart, data, size) == static_cast<int>(size) ? ESP_OK : ESP_FAIL;
}

int UartTransport::read_raw(uint8_t* out, size_t max_size, uint32_t wait_ms) {
    if (!started_ || !out || max_size == 0) return 0;
    size_t available = 0;
    if (uart_get_buffered_data_len(uart, &available) != ESP_OK) available = 0;
    const size_t wanted = available ? std::min(available, max_size) : 1;
    const TickType_t wait = available ? 0 : pdMS_TO_TICKS(wait_ms);
    return std::max(0, uart_read_bytes(uart, out, wanted, wait));
}

} // namespace stm32
