#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"

namespace stm32 {

// The wire to the radio pod; the pins are in hardware_profile_c6.h.
class UartTransport {
public:
    UartTransport() = default;
    UartTransport(const UartTransport&) = delete;
    UartTransport& operator=(const UartTransport&) = delete;

    esp_err_t begin();
    esp_err_t send_raw(const uint8_t* data, size_t size);
    // Waits for the first byte only, up to wait_ms; whatever is already there comes at once.
    int read_raw(uint8_t* out, size_t max_size, uint32_t wait_ms = 0);

private:
    bool started_ = false;
};

} // namespace stm32
