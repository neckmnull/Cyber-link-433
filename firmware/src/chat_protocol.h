#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "stm32_protocol.h"

// Minimal two-node chat carried end to end inside stm32::Frame.
// frame.node is the sender (1 or 2). Data payload: id (uint16 LE) + UTF-8 text.
// Ack payload: id (uint16 LE). Integrity is CRC only: NOT authenticated or encrypted.
namespace chat {

constexpr size_t max_text = 200;
constexpr uint32_t retry_interval_ms = 4000;
constexpr int max_attempts = 3;

bool valid_utf8(const std::string& text, bool reject_controls = false);
bool valid_text(const std::string& text);
bool pop_utf8_codepoint(std::string& text);
bool make_message(uint8_t self, uint16_t id, const std::string& text, stm32::Frame& frame);
bool make_ack(uint8_t self, uint16_t id, stm32::Frame& frame);

struct Event {
    enum class Type { Sent, Received, Delivered, Failed };
    Type type;
    uint16_t id;
    std::string text;
};

struct Step {
    std::vector<stm32::Frame> transmit;
    std::vector<Event> events;
};

enum class SendResult { Queued, Busy, Invalid };

// Stop-and-wait sender with retries and a receiver that acknowledges every
// copy but reports a repeated message id only once. Not thread-safe.
class Core {
public:
    Core(uint8_t self, uint8_t peer, uint16_t first_id);

    SendResult send(const std::string& text, uint32_t now_ms, Step& step);
    void on_frame(const stm32::Frame& frame, Step& step);
    void tick(uint32_t now_ms, Step& step);
    bool busy() const { return pending_; }

private:
    uint8_t self_;
    uint8_t peer_;
    uint16_t next_id_;
    bool pending_ = false;
    uint16_t pending_id_ = 0;
    stm32::Frame pending_frame_;
    uint32_t last_attempt_ms_ = 0;
    int attempts_ = 0;
    bool has_last_received_ = false;
    uint16_t last_received_id_ = 0;
};

} // namespace chat
