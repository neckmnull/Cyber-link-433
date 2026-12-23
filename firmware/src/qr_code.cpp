#include "qr_code.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace qr {
namespace {

constexpr int data_words = 80, ecc_words = 20;

uint8_t gf_mul(uint8_t a, uint8_t b) {
    int r = 0;
    for (int i = 7; i >= 0; --i) {
        r = (r << 1) ^ ((r >> 7) * 0x11D);
        r ^= ((b >> i) & 1) * a;
    }
    return static_cast<uint8_t>(r);
}

// Reed-Solomon remainder for one block.
void append_ecc(std::vector<uint8_t>& words) {
    std::array<uint8_t, ecc_words> divisor{};
    divisor[ecc_words - 1] = 1;
    uint8_t root = 1;
    for (int i = 0; i < ecc_words; ++i) {
        for (int j = 0; j < ecc_words; ++j) {
            divisor[j] = gf_mul(divisor[j], root);
            if (j + 1 < ecc_words) divisor[j] ^= divisor[j + 1];
        }
        root = gf_mul(root, 2);
    }
    std::array<uint8_t, ecc_words> rem{};
    for (int i = 0; i < data_words; ++i) {
        const uint8_t factor = words[i] ^ rem[0];
        for (int j = 0; j + 1 < ecc_words; ++j) rem[j] = rem[j + 1];
        rem[ecc_words - 1] = 0;
        for (int j = 0; j < ecc_words; ++j) rem[j] ^= gf_mul(divisor[j], factor);
    }
    words.insert(words.end(), rem.begin(), rem.end());
}

} // namespace

bool encode(const std::string& text, Matrix& out) {
    if (text.empty() || text.size() > max_text) return false;

    std::vector<uint8_t> words;
    // Mode 0100, 8-bit length, data, 0000: everything is shifted by half a byte.
    uint8_t carry = 0x4;
    const auto put = [&](uint8_t b) {
        words.push_back(static_cast<uint8_t>((carry << 4) | (b >> 4)));
        carry = b & 0x0F;
    };
    put(static_cast<uint8_t>(text.size()));
    for (char c : text) put(static_cast<uint8_t>(c));
    words.push_back(static_cast<uint8_t>(carry << 4));
    for (uint8_t pad = 0xEC; words.size() < data_words; pad ^= 0xEC ^ 0x11) words.push_back(pad);
    append_ecc(words);

    Matrix fixed{}; // cells that belong to patterns, not to data
    out = Matrix{};
    const auto set = [&](int row, int col, bool dark) {
        out[row][col] = dark;
        fixed[row][col] = true;
    };
    for (int i = 0; i < size; ++i) {
        set(6, i, i % 2 == 0);
        set(i, 6, i % 2 == 0);
    }
    const int corners[3][2] = {{3, 3}, {3, size - 4}, {size - 4, 3}};
    for (const auto& c : corners)
        for (int dr = -4; dr <= 4; ++dr)
            for (int dc = -4; dc <= 4; ++dc) {
                const int r = c[0] + dr, k = c[1] + dc;
                if (r < 0 || r >= size || k < 0 || k >= size) continue;
                const int ring = std::max(std::abs(dr), std::abs(dc));
                set(r, k, ring != 2 && ring != 4);
            }
    for (int dr = -2; dr <= 2; ++dr)
        for (int dc = -2; dc <= 2; ++dc) set(26 + dr, 26 + dc, std::max(std::abs(dr), std::abs(dc)) != 1);

    // Format bits for level L and mask 0, twice.
    constexpr int format = 0x77C4;
    const auto bit = [](int i) { return ((format >> i) & 1) != 0; };
    for (int i = 0; i <= 5; ++i) set(i, 8, bit(i));
    set(7, 8, bit(6));
    set(8, 8, bit(7));
    set(8, 7, bit(8));
    for (int i = 9; i < 15; ++i) set(8, 14 - i, bit(i));
    for (int i = 0; i < 8; ++i) set(8, size - 1 - i, bit(i));
    for (int i = 8; i < 15; ++i) set(size - 15 + i, 8, bit(i));
    set(size - 8, 8, true);

    // Data in two-column strips from the right, going up and down in turn.
    size_t index = 0;
    const size_t total = words.size() * 8;
    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int step = 0; step < size; ++step) {
            for (int j = 0; j < 2; ++j) {
                const int col = right - j;
                const bool up = ((right + 1) & 2) == 0;
                const int row = up ? size - 1 - step : step;
                if (fixed[row][col]) continue;
                bool dark = false;
                if (index < total) dark = ((words[index / 8] >> (7 - index % 8)) & 1) != 0;
                ++index;
                out[row][col] = dark != ((row + col) % 2 == 0);
            }
        }
    }
    return true;
}

std::string wifi_login(const std::string& ssid, const std::string& pass) {
    return "WIFI:T:WPA;S:" + ssid + ";P:" + pass + ";;";
}

} // namespace qr
