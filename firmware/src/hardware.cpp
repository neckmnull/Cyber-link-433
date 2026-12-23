#include "hardware.h"
#include "hardware_profile.h"
#include <algorithm>
#include <cstring>
#include "driver/gpio.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "u8g2.h"

namespace hardware {
namespace {
u8g2_t screen;
i2c_master_dev_handle_t oled;
uint8_t transfer[256];
size_t transfer_size = 0;
bool display_ok = false, sleeping = false;
int64_t beep_end = 0;
uint8_t i2c_callback(u8x8_t*, uint8_t msg, uint8_t count, void* data) {
    switch (msg) {
    case U8X8_MSG_BYTE_INIT: return 1;
    case U8X8_MSG_BYTE_START_TRANSFER: transfer_size = 0; return 1;
    case U8X8_MSG_BYTE_SEND:
        if (transfer_size + count > sizeof(transfer)) return 0;
        std::memcpy(transfer + transfer_size, data, count);
        transfer_size += count;
        return 1;
    case U8X8_MSG_BYTE_END_TRANSFER:
        if (i2c_master_transmit(oled, transfer, transfer_size, 100) != ESP_OK) {
            display_ok = false;
            return 0;
        }
        return 1;
    default: return 0;
    }
}
uint8_t delay_callback(u8x8_t*, uint8_t msg, uint8_t count, void*) {
    switch (msg) {
    case U8X8_MSG_GPIO_AND_DELAY_INIT: return 1;
    case U8X8_MSG_DELAY_MILLI:
        vTaskDelay(std::max<TickType_t>(1, pdMS_TO_TICKS(count))); return 1;
    case U8X8_MSG_DELAY_10MICRO: esp_rom_delay_us(count * 10); return 1;
    case U8X8_MSG_DELAY_100NANO: esp_rom_delay_us(1); return 1;
    default: return 1;
    }
}
}
int64_t now_ms() { return esp_timer_get_time() / 1000; }
bool aux_ready() { return gpio_get_level(static_cast<gpio_num_t>(E32_AUX)); }
bool eco_requested() { return !gpio_get_level(static_cast<gpio_num_t>(ECO_SWITCH_PIN)); }
void radio_mode(bool configuration) {
    gpio_set_level(static_cast<gpio_num_t>(E32_M0), configuration);
    gpio_set_level(static_cast<gpio_num_t>(E32_M1), configuration);
}
bool write_radio(const void* data, size_t size) {
    return uart_write_bytes(UART_NUM_1, data, size) == static_cast<int>(size);
}
int read_radio(uint8_t* data, size_t size) { return uart_read_bytes(UART_NUM_1, data, size, 0); }
esp_err_t init() {
    gpio_config_t pins = {};
    pins.pin_bit_mask = (1ULL << E32_M0) | (1ULL << E32_M1);
    pins.mode = GPIO_MODE_OUTPUT;
    ESP_ERROR_CHECK(gpio_config(&pins));
    radio_mode(true);
    pins.pin_bit_mask = 1ULL << E32_AUX;
    pins.mode = GPIO_MODE_INPUT;
    ESP_ERROR_CHECK(gpio_config(&pins));
    pins.pin_bit_mask = 1ULL << ECO_SWITCH_PIN;
    pins.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&pins));
    uart_config_t uart = {};
    uart.baud_rate = 9600;
    uart.data_bits = UART_DATA_8_BITS;
    uart.parity = UART_PARITY_DISABLE;
    uart.stop_bits = UART_STOP_BITS_1;
    uart.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &uart));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, E32_TX, E32_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 4096, 2048, 0, nullptr, 0));
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = 2000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ledc_channel_config_t channel = {};
    channel.gpio_num = BUZZER_PIN;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_0;
    channel.timer_sel = LEDC_TIMER_0;
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
    i2c_master_bus_config_t bus_config = {};
    bus_config.i2c_port = I2C_NUM_0;
    bus_config.sda_io_num = static_cast<gpio_num_t>(OLED_SDA);
    bus_config.scl_io_num = static_cast<gpio_num_t>(OLED_SCL);
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.glitch_ignore_cnt = 7;
    bus_config.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));
    i2c_device_config_t device = {};
    device.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    device.device_address = 0x3c;
    device.scl_speed_hz = 100000;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &device, &oled));
    u8g2_Setup_ssd1306_i2c_128x64_noname_f(&screen, U8G2_R0, i2c_callback, delay_callback);
    display_ok = true;
    u8g2_InitDisplay(&screen);
    u8g2_SetPowerSave(&screen, 0);
    if (!display_ok) ESP_LOGW("hardware", "OLED unavailable; continuing without display");
    display("BOOTING", "ESP-IDF");
    return ESP_OK;
}
void display(const std::string& status, const std::string& message) {
    if (!display_ok || sleeping) return;
    u8g2_ClearBuffer(&screen);
    u8g2_SetFont(&screen, u8g2_font_6x10_tf);
    u8g2_DrawStr(&screen, 28, 30, status.c_str());
    u8g2_DrawStr(&screen, 28, 42, message.substr(0, 15).c_str());
    u8g2_SendBuffer(&screen);
}
void display_sleep(bool sleep) {
    sleeping = sleep;
    if (display_ok) u8g2_SetPowerSave(&screen, sleep);
}
void beep(int frequency, int duration) {
    frequency = std::clamp(frequency, 100, 10000);
    if (ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, frequency) != ESP_OK) return;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 512);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    beep_end = now_ms() + std::clamp(duration, 10, 2000);
}
void tick() {
    if (beep_end && now_ms() >= beep_end) {
        ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
        beep_end = 0;
    }
}
}