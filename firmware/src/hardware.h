#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include "esp_err.h"

namespace hardware {
int64_t now_ms();
esp_err_t init();
bool aux_ready();
bool eco_requested();
void radio_mode(bool configuration);
bool write_radio(const void* data, size_t size);
int read_radio(uint8_t* data, size_t size);
void display(const std::string& status, const std::string& message);
void display_sleep(bool sleep);
void beep(int frequency, int duration);
void tick();
}