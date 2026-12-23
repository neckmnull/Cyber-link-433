#pragma once

#include <cstddef>
#include <string>

#include "esp_err.h"
#include "qr_code.h"

// Text status screen on the Waveshare ESP32-C6-LCD-1.47 (ST7789, 172x320, portrait).
// Calls made before a successful start() are ignored, so the chat works without a screen.
namespace display {

enum class Color { Text, Dim, Accent, Good, Bad, Warn };

esp_err_t start();
// One of the four fixed lines at the top of the screen.
void set_line(size_t index, const std::string& text, Color color);
// Appends text, wrapped to the screen width, to the scrolling log below them.
void log(const std::string& text, Color color);
// Removes the log, so that a locked radio does not show old messages.
void clear_log();
// Covers the screen with a QR code and two lines under it until hide_qr().
void show_qr(const qr::Matrix& code, const std::string& line1, const std::string& line2);
void hide_qr();
void set_backlight(bool on);

} // namespace display
