#include "display.h"

#include <algorithm>
#include <deque>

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
#include "text_wrap.h"
#include "u8g2.h"

namespace display {
namespace {

// Waveshare ESP32-C6-LCD-1.47 wiring from the Waveshare wiki; the microSD slot shares MOSI/SCLK.
constexpr int pin_mosi = 6, pin_sclk = 7, pin_cs = 14, pin_dc = 15, pin_rst = 21, pin_backlight = 22;
constexpr int pin_sd_cs = 4;
constexpr int width = 172, height = 320;
constexpr int x_gap = 34;  // the 172-column panel sits in the middle of ST7789's 240 columns
constexpr int row = 13;    // line height of u8g2_font_6x13_t_cyrillic
constexpr size_t columns = width / 6;
constexpr size_t header_rows = 4;
constexpr int log_top = header_rows * row + 4;
constexpr size_t log_rows = (height - log_top) / row;
constexpr int band = 16;   // pixel rows per SPI transfer
constexpr int tiles_w = (width + 7) / 8, tiles_h = height / 8;

struct Line {
    std::string text;
    Color color;
};

esp_lcd_panel_handle_t panel = nullptr;
SemaphoreHandle_t lock = nullptr;
SemaphoreHandle_t flushed = nullptr;
u8g2_t u8g2;
u8x8_display_info_t info;
uint8_t mono[tiles_w * 8 * tiles_h];
uint16_t row_color[height];
uint16_t* pixels = nullptr;
Line header[header_rows];
std::deque<Line> history;
bool qr_visible = false;
qr::Matrix qr_code;
std::string qr_lines[2];

// RGB565 with bytes swapped: the panel expects the high byte first.
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    const uint16_t c = static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    return static_cast<uint16_t>((c >> 8) | (c << 8));
}

uint16_t to_rgb(Color color) {
    switch (color) {
    case Color::Dim: return rgb(140, 150, 160);
    case Color::Accent: return rgb(80, 200, 255);
    case Color::Good: return rgb(90, 220, 110);
    case Color::Bad: return rgb(255, 90, 80);
    case Color::Warn: return rgb(255, 200, 60);
    case Color::Text: break;
    }
    return rgb(235, 235, 235);
}

// u8g2 only rasterizes text into `mono`; this display reports its size and ignores the rest.
uint8_t null_display(u8x8_t* u8x8, uint8_t msg, uint8_t, void*) {
    if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) u8x8_d_helper_display_setup_memory(u8x8, &info);
    return 1;
}

bool on_flushed(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void*) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(flushed, &woken);
    return woken == pdTRUE;
}

void draw(const Line& line, int y) {
    // Narrow only the spaces of long prompts so the final button label still fits.
    if (u8g2_GetUTF8Width(&u8g2, line.text.c_str()) > width) {
        size_t pos = 0;
        int x = 0;
        while (pos < line.text.size() && x < width) {
            const size_t end = line.text.find(' ', pos);
            const auto word = line.text.substr(pos, end - pos);
            x += u8g2_DrawUTF8(&u8g2, x, y, word.c_str()) + 3;
            if (end == std::string::npos) break;
            pos = end + 1;
        }
    } else {
        u8g2_DrawUTF8(&u8g2, 0, y, line.text.c_str());
    }
    std::fill(row_color + y, row_color + std::min(y + row, height), to_rgb(line.color));
}

// Dark modules on a white square, with the quiet border that cameras need.
void draw_qr() {
    constexpr int module = 4, side = (qr::size + 8) * module, left = (width - side) / 2, top = 40;
    std::fill(row_color, row_color + height, to_rgb(Color::Text));
    u8g2_DrawBox(&u8g2, left, top, side, side);
    u8g2_SetDrawColor(&u8g2, 0);
    for (int r = 0; r < qr::size; ++r)
        for (int c = 0; c < qr::size; ++c)
            if (qr_code[r][c]) u8g2_DrawBox(&u8g2, left + (c + 4) * module, top + (r + 4) * module, module, module);
    u8g2_SetDrawColor(&u8g2, 1);
    draw({"Наведите камеру телефона", Color::Accent}, 8);
    for (int i = 0; i < 2; ++i) draw({qr_lines[i], Color::Text}, top + side + 10 + i * row);
}

// Caller holds the lock.
void redraw() {
    u8g2_ClearBuffer(&u8g2);
    if (qr_visible) {
        draw_qr();
    } else {
        for (size_t i = 0; i < header_rows; ++i) draw(header[i], i * row);
        u8g2_DrawHLine(&u8g2, 0, header_rows * row + 1, width);
        std::fill(row_color + header_rows * row, row_color + log_top, to_rgb(Color::Dim));
        for (size_t i = 0; i < history.size(); ++i) draw(history[i], log_top + i * row);
    }

    for (int y0 = 0; y0 < height; y0 += band) {
        for (int y = y0; y < y0 + band; ++y)
            for (int x = 0; x < width; ++x) {
                const bool on = mono[(y / 8) * tiles_w * 8 + x] & (1 << (y & 7));
                pixels[(y - y0) * width + x] = on ? row_color[y] : rgb(0, 0, 0);
            }
        // The SPI driver sends the band asynchronously; wait before reusing the buffer.
        if (esp_lcd_panel_draw_bitmap(panel, 0, y0, width, y0 + band, pixels) == ESP_OK)
            xSemaphoreTake(flushed, portMAX_DELAY);
    }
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

    info.tile_width = tiles_w;
    info.tile_height = tiles_h;
    info.pixel_width = tiles_w * 8;
    info.pixel_height = height;
    u8g2_SetupDisplay(&u8g2, null_display, u8x8_cad_empty, u8x8_byte_empty, u8x8_dummy_cb);
    u8g2_SetupBuffer(&u8g2, mono, tiles_h, u8g2_ll_hvline_vertical_top_lsb, &u8g2_cb_r0);
    u8g2_SetFont(&u8g2, u8g2_font_6x13_t_cyrillic);
    u8g2_SetFontPosTop(&u8g2);

    panel = handle;
    xSemaphoreTake(lock, portMAX_DELAY);
    redraw();
    xSemaphoreGive(lock);
    return start_backlight();
}

void set_line(size_t index, const std::string& text, Color color) {
    if (!panel || index >= header_rows) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    header[index] = {text, color};
    redraw();
    xSemaphoreGive(lock);
}

void log(const std::string& text, Color color) {
    if (!panel) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (auto& part : wrap_utf8(text, columns)) history.push_back({std::move(part), color});
    while (history.size() > log_rows) history.pop_front();
    redraw();
    xSemaphoreGive(lock);
}

void show_qr(const qr::Matrix& code, const std::string& line1, const std::string& line2) {
    if (!panel) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    qr_code = code;
    qr_lines[0] = line1;
    qr_lines[1] = line2;
    qr_visible = true;
    redraw();
    xSemaphoreGive(lock);
}

void hide_qr() {
    if (!panel) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (qr_visible) {
        qr_visible = false;
        redraw();
    }
    xSemaphoreGive(lock);
}

void set_backlight(bool on) {
    if (!panel) return;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, on ? 512 : 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void clear_log() {
    if (!panel) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    history.clear();
    redraw();
    xSemaphoreGive(lock);
}

} // namespace display
