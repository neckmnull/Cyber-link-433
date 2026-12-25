// Turns the ESP32-C6 into a USB-to-UART adapter for the STM32 ROM bootloader:
// bytes pass unchanged between the USB console and UART1 (TX GPIO18, RX GPIO19), 57600 8E1,
// matching the assembled Cyber-Link 433 RED <-> BLACK 6-pin Radio Bay wiring.
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BRIDGE_UART UART_NUM_1
#ifndef BRIDGE_TX_GPIO
#define BRIDGE_TX_GPIO 18
#endif
#ifndef BRIDGE_RX_GPIO
#define BRIDGE_RX_GPIO 19
#endif

static void usb_to_uart(void* unused) {
    uint8_t buffer[256];
    for (;;) {
        const int length = usb_serial_jtag_read_bytes(buffer, sizeof(buffer), portMAX_DELAY);
        if (length > 0) uart_write_bytes(BRIDGE_UART, buffer, length);
    }
}

static void uart_to_usb(void* unused) {
    uint8_t buffer[256];
    for (;;) {
        // Wait for one byte, then take whatever else is already buffered.
        int length = uart_read_bytes(BRIDGE_UART, buffer, 1, portMAX_DELAY);
        if (length <= 0) continue;
        size_t more = 0;
        uart_get_buffered_data_len(BRIDGE_UART, &more);
        if (more > sizeof(buffer) - 1) more = sizeof(buffer) - 1;
        if (more) length += uart_read_bytes(BRIDGE_UART, buffer + 1, more, 0);
        usb_serial_jtag_write_bytes(buffer, length, portMAX_DELAY);
    }
}

void app_main(void) {
    usb_serial_jtag_driver_config_t usb = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    usb.rx_buffer_size = 1024;
    usb.tx_buffer_size = 1024;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));

    const uart_config_t config = {
        .baud_rate = 57600,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_EVEN,  // the STM32 ROM bootloader requires even parity
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(BRIDGE_UART, 2048, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(BRIDGE_UART, &config));
    ESP_ERROR_CHECK(uart_set_pin(BRIDGE_UART, BRIDGE_TX_GPIO, BRIDGE_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    xTaskCreate(usb_to_uart, "usb_to_uart", 3072, NULL, 10, NULL);
    xTaskCreate(uart_to_usb, "uart_to_usb", 3072, NULL, 10, NULL);
}
