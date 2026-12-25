#pragma once

#include "esp_err.h"
#include "screen_view.h"

// Screen driver on the Waveshare ESP32-C6-LCD-1.47 (ST7789, 172x320, portrait).
// Calls made before a successful start() are ignored, so the chat works without a screen.
namespace display {

esp_err_t start();
void show(const screen::State& state);
void set_backlight(bool on);

} // namespace display
