#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace stm32 {

constexpr uint8_t frame_start = 0xA5;
constexpr uint8_t protocol_version = 1;
constexpr size_t max_payload = 256;
constexpr size_t header_size = 6; // SOF, version, node, type, length LE
constexpr size_t crc_size = 2;
constexpr size_t max_frame_size = header_size + max_payload + crc_size;

enum class Node : uint8_t { A = 1, B = 2 };
enum class Type : uint8_t { Data = 1, Ack = 2, Error = 3 };

struct Frame {
    uint8_t node = 0;
    uint8_t type = 0;
    std::vector<uint8_t> payload;
};

enum class DecodeResult { NeedMore, FrameReady, Invalid };

uint16_t crc16_ccitt(const uint8_t* data, size_t size);
bool valid_frame_fields(const Frame& frame);
bool encode(const Frame& frame, std::vector<uint8_t>& output);

class Decoder {
public:
    DecodeResult feed(const uint8_t* data, size_t size, Frame& output);
    void reset();
    size_t buffered() const { return size_; }

private:
    DecodeResult consume(uint8_t byte, Frame& output);
    std::array<uint8_t, max_frame_size> buffer_{};
    size_t size_ = 0;
    size_t expected_ = 0;
};

// Reassembles frames from arbitrary chunks and keeps the bytes that follow a
// complete frame, rewinding to the next byte after a false 0xA5 SOF on error.
class FrameReader {
public:
    void push(const uint8_t* data, size_t size);
    bool next(Frame& output);
    void reset();
    uint32_t errors() const { return errors_; }

private:
    Decoder decoder_;
    std::array<uint8_t, 2 * max_frame_size> buffer_{};
    size_t size_ = 0;
    size_t position_ = 0;
    size_t sof_pos_ = 0;
    bool has_sof_ = false;
    uint32_t errors_ = 0;
};

} // namespace stm32