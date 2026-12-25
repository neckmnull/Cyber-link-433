#include "display.h"

#include <algorithm>
#include <cstring>

#include "card.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace display {
namespace {

// Waveshare ESP32-C6-LCD-1.47 wiring from the Waveshare wiki; the microSD slot shares MOSI/SCLK.
constexpr int pin_mosi = 6, pin_sclk = 7, pin_cs = 14, pin_dc = 15, pin_rst = 21, pin_backlight = 22;
constexpr int pin_sd_cs = 4;
constexpr int width = 172, height = 320;
constexpr int x_gap = 34;  // the 172-column panel sits in the middle of ST7789's 240 columns
constexpr int band = screen::kBandHeight;
static_assert(width * band * sizeof(uint16_t) <= 16384, "display band buffer must fit within 16 KB");

esp_lcd_panel_handle_t panel = nullptr;
SemaphoreHandle_t lock = nullptr;
SemaphoreHandle_t flushed = nullptr;
uint16_t* pixels = nullptr;

bool on_flushed(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void*) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(flushed, &woken);
    return woken == pdTRUE;
}

esp_err_t start_backlight() {
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = 5000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    esp_err_t error = ledc_timer_config(&timer);
    if (error != ESP_OK) return error;
    ledc_channel_config_t channel = {};
    channel.gpio_num = pin_backlight;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_0;
    channel.timer_sel = LEDC_TIMER_0;
    channel.duty = 512;  // 50%: Waveshare warns that higher brightness overheats the panel
    return ledc_channel_config(&channel);
}

} // namespace

esp_err_t start() {
    if (panel) return ESP_ERR_INVALID_STATE;
    lock = xSemaphoreCreateMutex();
    flushed = xSemaphoreCreateBinary();
    pixels = static_cast<uint16_t*>(heap_caps_malloc(width * band * sizeof(uint16_t), MALLOC_CAP_DMA));
    if (!lock || !flushed || !pixels) return ESP_ERR_NO_MEM;
    // The dev profile logs at debug level, and the SPI driver would print a line per transfer.
    esp_log_level_set("spi_master", ESP_LOG_INFO);

    // The microSD card shares the bus: both stay deselected until each is started below.
    for (int pin : {pin_sd_cs, pin_cs}) {
        gpio_reset_pin(static_cast<gpio_num_t>(pin));
        gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_OUTPUT);
        gpio_set_level(static_cast<gpio_num_t>(pin), 1);
    }

    spi_bus_config_t bus = {};
    bus.mosi_io_num = pin_mosi;
    bus.miso_io_num = 5;
    bus.sclk_io_num = pin_sclk;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = width * band * sizeof(uint16_t);
    esp_err_t error = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (error != ESP_OK) return error;
    card::mount();

    esp_lcd_panel_io_spi_config_t io_config = {};
    io_config.cs_gpio_num = pin_cs;
    io_config.dc_gpio_num = pin_dc;
    io_config.spi_mode = 0;
    io_config.pclk_hz = 20 * 1000 * 1000;
    io_config.trans_queue_depth = 4;
    io_config.on_color_trans_done = on_flushed;
    io_config.lcd_cmd_bits = 8;
    io_config.lcd_param_bits = 8;
    esp_lcd_panel_io_handle_t io = nullptr;
    error = esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(SPI2_HOST), &io_config, &io);
    if (error != ESP_OK) return error;

    esp_lcd_panel_dev_config_t panel_config = {};
    panel_config.reset_gpio_num = pin_rst;
    panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_config.bits_per_pixel = 16;
    esp_lcd_panel_handle_t handle = nullptr;
    error = esp_lcd_new_panel_st7789(io, &panel_config, &handle);
    if (error != ESP_OK) return error;
    esp_lcd_panel_reset(handle);
    esp_lcd_panel_init(handle);
    esp_lcd_panel_invert_color(handle, true);  // the IPS panel shows inverted colors otherwise
    esp_lcd_panel_set_gap(handle, x_gap, 0);
    esp_lcd_panel_disp_on_off(handle, true);

    panel = handle;
    xSemaphoreTake(lock, portMAX_DELAY);
    std::memset(pixels, 0, width * band * sizeof(uint16_t));
    for (int y0 = 0; y0 < height; y0 += band) {
        if (esp_lcd_panel_draw_bitmap(panel, 0, y0, width, y0 + band, pixels) == ESP_OK)
            xSemaphoreTake(flushed, portMAX_DELAY);
    }
    xSemaphoreGive(lock);
    return start_backlight();
}

void show(const screen::State& state) {
    if (!panel) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (int y0 = 0; y0 < height; y0 += band) {
        screen::Canvas canvas(pixels, y0, band);
        screen::draw(state, canvas);
        // ST7789 expects the high byte of each RGB565 pixel first.
        for (int i = 0; i < width * band; ++i)
            pixels[i] = __builtin_bswap16(pixels[i]);
        if (esp_lcd_panel_draw_bitmap(panel, 0, y0, width, y0 + band, pixels) == ESP_OK)
            xSemaphoreTake(flushed, portMAX_DELAY);
    }
    xSemaphoreGive(lock);
}

void set_backlight(bool on) {
    if (!panel) return;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, on ? 512 : 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

} // namespace display
