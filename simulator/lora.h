// LoRa as a wave: the bytes of a packet become chirps, the chirps get noise, an FFT reads them back.
// Bandwidth 125 kHz, one complex sample per chip, explicit header, coding rate 4/5, CRC, as the pod sets SX1268.
#pragma once

#include <cmath>
#include <complex>
#include <cstdint>
#include <random>
#include <vector>

namespace lora {

using Complex = std::complex<double>;

inline void fft(std::vector<Complex>& x) {
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t size = 2; size <= n; size *= 2) {
        const Complex turn = std::polar(1.0, -2 * std::acos(-1.0) / static_cast<double>(size));
        for (size_t at = 0; at < n; at += size) {
            Complex w = 1;
            for (size_t k = 0; k < size / 2; ++k, w *= turn) {
                const Complex a = x[at + k], b = x[at + k + size / 2] * w;
                x[at + k] = a + b;
                x[at + k + size / 2] = a - b;
            }
        }
    }
}

// Whitening, Hamming code, diagonal interleaving and Gray code, the order of the public descriptions of LoRa.
// Not compared bit by bit with a real chip; the number of symbols is the one of its datasheet.
inline std::vector<int> symbols(const std::vector<uint8_t>& data, int sf) {
    std::vector<int> nibbles;
    const int length = static_cast<int>(data.size());
    const int h[3] = {length >> 4 & 15, length & 15, 1 << 1 | 1}; // coding rate 4/5, CRC on
    const auto bit = [&h](int word, int k) { return h[word] >> k & 1; };
    const int check = (bit(0, 3) ^ bit(0, 2) ^ bit(0, 1) ^ bit(0, 0)) << 4 | (bit(0, 3) ^ bit(1, 3) ^ bit(1, 2) ^ bit(1, 1) ^ bit(2, 0)) << 3 |
                      (bit(0, 2) ^ bit(1, 3) ^ bit(1, 0) ^ bit(2, 3) ^ bit(2, 1)) << 2 |
                      (bit(0, 1) ^ bit(1, 2) ^ bit(1, 0) ^ bit(2, 2) ^ bit(2, 1) ^ bit(2, 0)) << 1 |
                      (bit(0, 0) ^ bit(1, 1) ^ bit(2, 3) ^ bit(2, 2) ^ bit(2, 1) ^ bit(2, 0));
    nibbles.insert(nibbles.end(), {h[0], h[1], h[2], check >> 4, check & 15});
    uint8_t white = 0xFF;
    uint16_t crc = 0;
    for (uint8_t byte : data) {
        crc ^= static_cast<uint16_t>(byte << 8);
        for (int k = 0; k < 8; ++k) crc = static_cast<uint16_t>(crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1);
        const int mixed = byte ^ white;
        nibbles.push_back(mixed & 15);
        nibbles.push_back(mixed >> 4);
        white = static_cast<uint8_t>(white << 1 | ((white >> 7 ^ white >> 5 ^ white >> 4 ^ white >> 3) & 1));
    }
    for (int k = 0; k < 16; k += 4) nibbles.push_back(crc >> k & 15);

    std::vector<int> out;
    for (size_t at = 0; at < nibbles.size();) {
        // The first block carries the header: two bits fewer in a symbol and a stronger code.
        const bool first = at == 0;
        const int words = first ? sf - 2 : sf, bits = first ? 8 : 5;
        std::vector<int> code(static_cast<size_t>(words), 0);
        for (auto& c : code) {
            const int n = at < nibbles.size() ? nibbles[at] : 0;
            ++at;
            const int a = n >> 3 & 1, b = n >> 2 & 1, d = n >> 1 & 1, e = n & 1;
            c = first ? n << 4 | (a ^ b ^ d) << 3 | (b ^ d ^ e) << 2 | (a ^ b ^ e) << 1 | (a ^ d ^ e) : n << 1 | (a ^ b ^ d ^ e);
        }
        for (int i = 0; i < bits; ++i) {
            int value = 0;
            for (int j = 0; j < words; ++j) value = value << 1 | (code[static_cast<size_t>(((i - j - 1) % words + words) % words)] >> (bits - 1 - i) & 1);
            if (first) value <<= 2;
            for (int shift = 1; shift < sf; shift *= 2) value ^= value >> shift;
            out.push_back((value + 1) % (1 << sf));
        }
    }
    return out;
}

struct Reception {
    std::vector<int> sent, heard;
    int header_errors = 0, payload_errors = 0;
    // The header code repairs one broken symbol, the 4/5 code of the text only notices it: the CRC fails.
    bool readable() const { return header_errors <= 1 && payload_errors == 0; }
};

// Every symbol is played, mixed with noise of the given signal-to-noise ratio and found again.
template <class Random>
Reception receive(std::vector<int> sent, int sf, double snr_db, Random& dice) {
    const int n = 1 << sf;
    const double pi = std::acos(-1.0);
    std::vector<Complex> chirp(static_cast<size_t>(n)), heard(chirp.size());
    for (int k = 0; k < n; ++k) chirp[static_cast<size_t>(k)] = std::polar(1.0, pi * (static_cast<double>(k) * k / n - k));
    std::normal_distribution<double> noise(0, std::sqrt(std::pow(10, -snr_db / 10) / 2));
    Reception out;
    for (size_t at = 0; at < sent.size(); ++at) {
        for (int k = 0; k < n; ++k) {
            const Complex wave = chirp[static_cast<size_t>((k + sent[at]) % n)] + Complex(noise(dice), noise(dice));
            heard[static_cast<size_t>(k)] = wave * std::conj(chirp[static_cast<size_t>(k)]);
        }
        fft(heard);
        int best = 0;
        for (int k = 1; k < n; ++k) if (std::norm(heard[static_cast<size_t>(k)]) > std::norm(heard[static_cast<size_t>(best)])) best = k;
        out.heard.push_back(best);
        if (best != sent[at]) ++(at < 8 ? out.header_errors : out.payload_errors);
    }
    out.sent = std::move(sent);
    return out;
}

} // namespace lora
