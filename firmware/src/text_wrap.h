#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Splits UTF-8 text into lines of at most `columns` characters for a monospace font.
// A character is cut only at a code point boundary, never inside a multi-byte sequence.
inline std::vector<std::string> wrap_utf8(const std::string& text, size_t columns) {
    std::vector<std::string> lines(1);
    size_t count = 0;
    for (const char byte : text) {
        if ((static_cast<unsigned char>(byte) & 0xC0) != 0x80) {
            if (count == columns) {
                lines.emplace_back();
                count = 0;
            }
            ++count;
        }
        lines.back() += byte;
    }
    return lines;
}
