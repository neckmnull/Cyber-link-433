#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"
#include "stm32_protocol.h"

namespace stm32 {

struct UartConfig {
    int uart_num;
    int tx_gpio;
    int rx_gpio;
    int baud_rate;
    size_t rx_buffer_size;
    size_t tx_buffer_size;
};

enum class Channel { A, B };

class UartTransport {
public:
    explicit UartTransport(const UartConfig& config);
    ~UartTransport();

    UartTransport(const UartTransport&) = delete;
    UartTransport& operator=(const UartTransport&) = delete;

    esp_err_t begin();
    void end();
    bool started() const { return started_; }
    esp_err_t send(const Frame& frame);
    esp_err_t send_raw(const uint8_t* data, size_t size);
    int read_raw(uint8_t* out, size_t max_size, uint32_t wait_ms = 0);
    // Returns one complete frame per call, waiting up to wait_ms for UART data.
    bool poll(Frame& frame, uint32_t wait_ms = 0);
    uint32_t rx_errors() const { return reader_.errors(); }

private:
    UartConfig config_;
    FrameReader reader_;
    bool started_ = false;
};

class DualTransport {
public:
    DualTransport(const UartConfig& a, const UartConfig& b);

    esp_err_t begin();
    void end();
    esp_err_t send(Channel channel, const Frame& frame);
    bool poll(Channel channel, Frame& frame);
    UartTransport& channel_a() { return a_; }
    UartTransport& channel_b() { return b_; }

private:
    UartTransport a_;
    UartTransport b_;
};

} // namespace stm32