#pragma once

#include <cstdint>

#include "esp_err.h"
#include "stm32_transport.h"

// Two-node text chat over one UART link: type a line in the USB console to send it.
namespace chat_app {

esp_err_t start(const stm32::UartConfig& radio, uint8_t self, uint8_t peer);

} // namespace chat_app
