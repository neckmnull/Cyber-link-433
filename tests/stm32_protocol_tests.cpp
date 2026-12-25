#include "stm32_protocol.h"

#include <cassert>
#include <iostream>

int main() {
    using namespace stm32;
    Frame input{static_cast<uint8_t>(Node::A), static_cast<uint8_t>(Type::Data), {0, 1, 2, 0xA5}};
    std::vector<uint8_t> encoded;
    assert(encode(input, encoded));
    assert(encoded.size() == header_size + input.payload.size() + crc_size);

    Decoder decoder;
    Frame output;
    assert(decoder.feed(encoded.data(), 2, output) == DecodeResult::NeedMore);
    assert(decoder.feed(encoded.data() + 2, encoded.size() - 2, output) == DecodeResult::FrameReady);
    assert(output.node == input.node && output.type == input.type && output.payload == input.payload);

    encoded[encoded.size() - 1] ^= 0x01;
    decoder.reset();
    assert(decoder.feed(encoded.data(), encoded.size(), output) == DecodeResult::Invalid);

    auto invalid_header = input;
    assert(encode(invalid_header, encoded));
    encoded[1] = protocol_version + 1;
    decoder.reset();
    assert(decoder.feed(encoded.data(), encoded.size(), output) == DecodeResult::Invalid);
    assert(encode(invalid_header, encoded));
    encoded[2] = 3;
    decoder.reset();
    assert(decoder.feed(encoded.data(), encoded.size(), output) == DecodeResult::Invalid);
    assert(encode(invalid_header, encoded));
    encoded[3] = static_cast<uint8_t>(Type::Error) + 1;
    decoder.reset();
    assert(decoder.feed(encoded.data(), encoded.size(), output) == DecodeResult::Invalid);
    assert(encode(invalid_header, encoded));
    encoded[4] = 1;
    encoded[5] = 1; // 257 bytes, beyond the bounded payload.
    decoder.reset();
    assert(decoder.feed(encoded.data(), header_size, output) == DecodeResult::Invalid);

    assert(encode(input, encoded));
    decoder.reset();
    const uint8_t noise[] = {0x00, 0x7E, 0x11};
    assert(decoder.feed(noise, sizeof(noise), output) == DecodeResult::NeedMore);
    assert(decoder.feed(encoded.data(), encoded.size(), output) == DecodeResult::FrameReady);
    assert(output.payload == input.payload);

    std::vector<uint8_t> damaged = encoded;
    damaged[damaged.size() - 1] ^= 0x01;
    decoder.reset();
    assert(decoder.feed(damaged.data(), damaged.size(), output) == DecodeResult::Invalid);
    assert(decoder.feed(encoded.data(), encoded.size(), output) == DecodeResult::FrameReady);

    Frame invalid{3, static_cast<uint8_t>(Type::Data), {}};
    assert(!encode(invalid, encoded));
    Frame oversized{static_cast<uint8_t>(Node::B), static_cast<uint8_t>(Type::Data),
                    std::vector<uint8_t>(max_payload + 1, 0)};
    assert(!encode(oversized, encoded));

    // Three frames and noise in one chunk: none of them may be lost.
    std::vector<uint8_t> stream;
    for (uint8_t i = 0; i < 3; ++i) {
        Frame item{static_cast<uint8_t>(Node::B), static_cast<uint8_t>(Type::Data), {i, 0xA5}};
        assert(encode(item, encoded));
        stream.insert(stream.end(), encoded.begin(), encoded.end());
        stream.push_back(0x00);
    }
    FrameReader reader;
    reader.push(stream.data(), stream.size());
    for (uint8_t i = 0; i < 3; ++i) {
        assert(reader.next(output));
        assert(output.payload.size() == 2 && output.payload[0] == i);
    }
    assert(!reader.next(output));

    // The same stream split byte by byte across pushes.
    FrameReader split;
    int frames = 0;
    for (uint8_t byte : stream) {
        split.push(&byte, 1);
        while (split.next(output)) ++frames;
    }
    assert(frames == 3);
    assert(split.errors() == 0);

    // Sync-slip regression: stray 0xA5 noise immediately before a valid frame must not swallow it.
    Frame sync_target{static_cast<uint8_t>(Node::A), static_cast<uint8_t>(Type::Data), {0xDE, 0xAD, 0xBE, 0xEF}};
    assert(encode(sync_target, encoded));
    std::vector<uint8_t> slip = {0xA5};
    slip.insert(slip.end(), encoded.begin(), encoded.end());
    FrameReader slip_reader;
    slip_reader.push(slip.data(), slip.size());
    assert(slip_reader.next(output));
    assert(output.node == sync_target.node && output.payload == sync_target.payload);
    assert(slip_reader.errors() >= 1);

    std::cout << "STM32 framing, CRC, malformed input and resynchronization: PASS\n";
}