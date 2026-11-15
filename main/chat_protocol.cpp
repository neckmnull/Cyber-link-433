#include "chat_protocol.h"

namespace chat {
namespace {

uint16_t read_id(const std::vector<uint8_t>& payload) {
    return static_cast<uint16_t>(payload[0] | (payload[1] << 8));
}

void write_id(uint16_t id, std::vector<uint8_t>& payload) {
    payload.push_back(static_cast<uint8_t>(id & 0xFF));
    payload.push_back(static_cast<uint8_t>(id >> 8));
}

} // namespace

bool valid_text(const std::string& text) {
    if (text.empty() || text.size() > max_text) return false;
    for (unsigned char c : text)
        if (c < 0x20 || c == 0x7F) return false;
    return true;
}

bool make_message(uint8_t self, uint16_t id, const std::string& text, stm32::Frame& frame) {
    if (!valid_text(text)) return false;
    frame.node = self;
    frame.type = static_cast<uint8_t>(stm32::Type::Data);
    frame.payload.clear();
    write_id(id, frame.payload);
    frame.payload.insert(frame.payload.end(), text.begin(), text.end());
    return stm32::valid_frame_fields(frame);
}

bool make_ack(uint8_t self, uint16_t id, stm32::Frame& frame) {
    frame.node = self;
    frame.type = static_cast<uint8_t>(stm32::Type::Ack);
    frame.payload.clear();
    write_id(id, frame.payload);
    return stm32::valid_frame_fields(frame);
}

Core::Core(uint8_t self, uint8_t peer, uint16_t first_id)
    : self_(self), peer_(peer), next_id_(first_id) {}

SendResult Core::send(const std::string& text, uint32_t now_ms, Step& step) {
    if (pending_) return SendResult::Busy;
    stm32::Frame frame;
    if (!make_message(self_, next_id_, text, frame)) return SendResult::Invalid;
    pending_ = true;
    pending_id_ = next_id_++;
    pending_frame_ = frame;
    attempts_ = 1;
    last_attempt_ms_ = now_ms;
    step.transmit.push_back(frame);
    step.events.push_back({Event::Type::Sent, pending_id_, text});
    return SendResult::Queued;
}

void Core::on_frame(const stm32::Frame& frame, Step& step) {
    if (frame.node != peer_) return; // Own echo or a third node.
    if (frame.type == static_cast<uint8_t>(stm32::Type::Data)) {
        if (frame.payload.size() < 3) return;
        const uint16_t id = read_id(frame.payload);
        const std::string text(frame.payload.begin() + 2, frame.payload.end());
        if (!valid_text(text)) return;
        stm32::Frame ack;
        if (make_ack(self_, id, ack)) step.transmit.push_back(ack);
        // A retransmission after a lost ACK is acknowledged again but shown once.
        if (has_last_received_ && id == last_received_id_) return;
        has_last_received_ = true;
        last_received_id_ = id;
        step.events.push_back({Event::Type::Received, id, text});
    } else if (frame.type == static_cast<uint8_t>(stm32::Type::Ack)) {
        if (frame.payload.size() != 2 || !pending_) return;
        if (read_id(frame.payload) != pending_id_) return;
        pending_ = false;
        step.events.push_back({Event::Type::Delivered, pending_id_, {}});
    }
}

void Core::tick(uint32_t now_ms, Step& step) {
    if (!pending_ || now_ms - last_attempt_ms_ < retry_interval_ms) return;
    if (attempts_ >= max_attempts) {
        pending_ = false;
        step.events.push_back({Event::Type::Failed, pending_id_, {}});
        return;
    }
    ++attempts_;
    last_attempt_ms_ = now_ms;
    step.transmit.push_back(pending_frame_);
}

} // namespace chat
