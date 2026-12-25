#include "stm32_protocol.h"

#include <algorithm>

namespace stm32 {

uint16_t crc16_ccitt(const uint8_t* data, size_t size) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < size; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit)
            crc = static_cast<uint16_t>((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
    }
    return crc;
}

bool valid_frame_fields(const Frame& frame) {
    return (frame.node == static_cast<uint8_t>(Node::A) ||
            frame.node == static_cast<uint8_t>(Node::B)) &&
           frame.type >= static_cast<uint8_t>(Type::Data) &&
           frame.type <= static_cast<uint8_t>(Type::Error) &&
           frame.payload.size() <= max_payload;
}

bool encode(const Frame& frame, std::vector<uint8_t>& output) {
    if (!valid_frame_fields(frame)) return false;
    output.assign(header_size + frame.payload.size() + crc_size, 0);
    output[0] = frame_start;
    output[1] = protocol_version;
    output[2] = frame.node;
    output[3] = frame.type;
    output[4] = static_cast<uint8_t>(frame.payload.size() & 0xFF);
    output[5] = static_cast<uint8_t>((frame.payload.size() >> 8) & 0xFF);
    std::copy(frame.payload.begin(), frame.payload.end(), output.begin() + header_size);
    const uint16_t crc = crc16_ccitt(output.data() + 1, header_size - 1 + frame.payload.size());
    output[header_size + frame.payload.size()] = static_cast<uint8_t>(crc >> 8);
    output[header_size + frame.payload.size() + 1] = static_cast<uint8_t>(crc & 0xFF);
    return true;
}

void Decoder::reset() {
    size_ = 0;
    expected_ = 0;
}

DecodeResult Decoder::consume(uint8_t byte, Frame& output) {
    if (size_ == 0) {
        if (byte != frame_start) return DecodeResult::NeedMore;
        buffer_[size_++] = byte;
        return DecodeResult::NeedMore;
    }
    if (size_ >= buffer_.size()) {
        reset();
        return byte == frame_start ? consume(byte, output) : DecodeResult::Invalid;
    }
    buffer_[size_++] = byte;
    if (size_ == header_size) {
        const size_t payload_size = static_cast<size_t>(buffer_[4]) |
                                    (static_cast<size_t>(buffer_[5]) << 8);
        if (buffer_[1] != protocol_version || payload_size > max_payload ||
            buffer_[2] < static_cast<uint8_t>(Node::A) ||
            buffer_[2] > static_cast<uint8_t>(Node::B) ||
            buffer_[3] < static_cast<uint8_t>(Type::Data) ||
            buffer_[3] > static_cast<uint8_t>(Type::Error)) {
            const bool restart = byte == frame_start;
            reset();
            return restart ? consume(byte, output) : DecodeResult::Invalid;
        }
        expected_ = header_size + payload_size + crc_size;
    }
    if (expected_ == 0 || size_ < expected_) return DecodeResult::NeedMore;
    const size_t body_size = expected_ - crc_size - 1;
    const uint16_t actual = crc16_ccitt(buffer_.data() + 1, body_size);
    const uint16_t received = static_cast<uint16_t>(buffer_[expected_ - 2] << 8) |
                               buffer_[expected_ - 1];
    if (actual != received) {
        const bool restart = byte == frame_start;
        reset();
        return restart ? consume(byte, output) : DecodeResult::Invalid;
    }
    output.node = buffer_[2];
    output.type = buffer_[3];
    const size_t payload_size = expected_ - header_size - crc_size;
    output.payload.assign(buffer_.begin() + header_size,
                          buffer_.begin() + header_size + payload_size);
    reset();
    return DecodeResult::FrameReady;
}

DecodeResult Decoder::feed(const uint8_t* data, size_t size, Frame& output) {
    if (!data && size != 0) return DecodeResult::Invalid;
    for (size_t i = 0; i < size; ++i) {
        const DecodeResult result = consume(data[i], output);
        if (result != DecodeResult::NeedMore) return result;
    }
    return DecodeResult::NeedMore;
}

void FrameReader::push(const uint8_t* data, size_t size) {
    if (!data || size == 0) return;
    const size_t keep_from = has_sof_ ? sof_pos_ : position_;
    if (keep_from > 0) {
        std::copy(buffer_.begin() + keep_from, buffer_.begin() + size_, buffer_.begin());
        size_ -= keep_from;
        position_ -= keep_from;
        sof_pos_ = has_sof_ ? (sof_pos_ - keep_from) : 0;
    }
    const size_t room = buffer_.size() - size_;
    if (size > room) {
        ++errors_;
        size = room;
    }
    std::copy(data, data + size, buffer_.begin() + size_);
    size_ += size;
}

bool FrameReader::next(Frame& output) {
    while (position_ < size_) {
        const size_t before = decoder_.buffered();
        const uint8_t byte = buffer_[position_];
        if (before == 0 && byte == frame_start) {
            has_sof_ = true;
            sof_pos_ = position_;
        }
        const DecodeResult result = decoder_.feed(&buffer_[position_++], 1, output);
        if (result == DecodeResult::FrameReady) {
            has_sof_ = false;
            return true;
        }
        if (result == DecodeResult::Invalid ||
            (result == DecodeResult::NeedMore && before > 0 && decoder_.buffered() == 1)) {
            ++errors_;
            decoder_.reset();
            if (has_sof_) {
                position_ = sof_pos_ + 1;
                has_sof_ = false;
            }
        }
    }
    return false;
}

void FrameReader::reset() {
    decoder_.reset();
    size_ = 0;
    position_ = 0;
    sof_pos_ = 0;
    has_sof_ = false;
}

} // namespace stm32