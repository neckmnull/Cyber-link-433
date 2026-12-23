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
    return !text.empty() && text.size() <= max_text && valid_utf8(text, true);
}

bool valid_utf8(const std::string& text, bool reject_controls) {
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char b0 = static_cast<unsigned char>(text[i]);
        if (b0 < 0x80) {
            if (reject_controls && (b0 < 0x20 || b0 == 0x7F)) return false;
            ++i;
            continue;
        }
        if (b0 >= 0xC2 && b0 <= 0xDF) {
            if (i + 1 >= text.size()) return false;
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
            if ((b1 & 0xC0) != 0x80) return false;
            if (reject_controls && b0 == 0xC2 && b1 < 0xA0) return false;
            i += 2;
        } else if (b0 >= 0xE0 && b0 <= 0xEF) {
            if (i + 2 >= text.size()) return false;
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2]);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) return false;
            if (b0 == 0xE0 && b1 < 0xA0) return false;  // overlong
            if (b0 == 0xED && b1 >= 0xA0) return false; // UTF-16 surrogate
            i += 3;
        } else if (b0 >= 0xF0 && b0 <= 0xF4) {
            if (i + 3 >= text.size()) return false;
            const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
            const unsigned char b2 = static_cast<unsigned char>(text[i + 2]);
            const unsigned char b3 = static_cast<unsigned char>(text[i + 3]);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) return false;
            if (b0 == 0xF0 && b1 < 0x90) return false;  // overlong
            if (b0 == 0xF4 && b1 > 0x8F) return false;  // > U+10FFFF
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

bool pop_utf8_codepoint(std::string& text) {
    if (text.empty()) return false;
    while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) {
        text.pop_back();
    }
    if (!text.empty()) text.pop_back();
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
