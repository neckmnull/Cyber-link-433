#include "security_core.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>

#ifdef ESP_PLATFORM
#include "bootloader_random.h"
#include "esp_random.h"
#include "mbedtls/ccm.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#else
#include <random>
#endif

namespace security {
namespace {

uint32_t load_be32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24U) | (static_cast<uint32_t>(p[1]) << 16U) |
           (static_cast<uint32_t>(p[2]) << 8U) | static_cast<uint32_t>(p[3]);
}

void store_be32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>((v >> 24U) & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 16U) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
    p[3] = static_cast<uint8_t>(v & 0xFFU);
}

uint16_t load_le16(const uint8_t* p) {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8U));
}

void store_le16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
}

uint32_t load_le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) | (static_cast<uint32_t>(p[3]) << 24U);
}

void store_le32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 16U) & 0xFFU);
    p[3] = static_cast<uint8_t>((v >> 24U) & 0xFFU);
}

#ifndef ESP_PLATFORM
// ============================================================================
// Portable FIPS 180-4 SHA-256 (used on host; ESP-IDF uses hardware mbedtls_sha256)
// ============================================================================
constexpr uint32_t sha256_k[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

inline uint32_t rotr32(uint32_t x, unsigned n) { return (x >> n) | (x << (32U - n)); }

void sha256_transform(uint32_t state[8], const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) w[i] = load_be32(block + i * 4);
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
        const uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        const uint32_t ch = (e & f) ^ ((~e) & g);
        const uint32_t t1 = h + S1 + ch + sha256_k[i] + w[i];
        const uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

// ============================================================================
// Portable FIPS 197 AES-256 block encrypt + RFC 3610 AES-256-CCM (host tests)
// ============================================================================
constexpr uint8_t aes_sbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

inline uint8_t xtime(uint8_t x) { return static_cast<uint8_t>((x << 1U) ^ ((x & 0x80U) ? 0x1BU : 0x00U)); }

void aes256_expand_key(const Key32& key, uint8_t rk[240]) {
    std::memcpy(rk, key.data(), 32);
    uint8_t rcon = 0x01;
    size_t bytes = 32;
    while (bytes < 240) {
        uint8_t t[4];
        std::memcpy(t, rk + bytes - 4, 4);
        if (bytes % 32 == 0) {
            const uint8_t tmp = t[0];
            t[0] = aes_sbox[t[1]] ^ rcon;
            t[1] = aes_sbox[t[2]];
            t[2] = aes_sbox[t[3]];
            t[3] = aes_sbox[tmp];
            rcon = xtime(rcon);
        } else if (bytes % 32 == 16) {
            for (int i = 0; i < 4; ++i) t[i] = aes_sbox[t[i]];
        }
        for (int i = 0; i < 4; ++i) {
            rk[bytes] = rk[bytes - 32] ^ t[i];
            ++bytes;
        }
    }
}

void aes256_encrypt_block(const uint8_t rk[240], const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16];
    for (int i = 0; i < 16; ++i) s[i] = in[i] ^ rk[i];
    for (int r = 1; r <= 14; ++r) {
        for (int i = 0; i < 16; ++i) s[i] = aes_sbox[s[i]];
        // ShiftRows
        uint8_t t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
        t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
        t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
        if (r < 14) {
            for (int c = 0; c < 4; ++c) {
                uint8_t* col = s + c * 4;
                const uint8_t a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3];
                const uint8_t u = a0 ^ a1 ^ a2 ^ a3;
                col[0] ^= u ^ xtime(a0 ^ a1);
                col[1] ^= u ^ xtime(a1 ^ a2);
                col[2] ^= u ^ xtime(a2 ^ a3);
                col[3] ^= u ^ xtime(a3 ^ a0);
            }
        }
        for (int i = 0; i < 16; ++i) s[i] ^= rk[r * 16 + i];
    }
    std::memcpy(out, s, 16);
}

void ccm_cbcmac(const uint8_t rk[240], const Nonce13& nonce,
                const uint8_t* aad, size_t aad_len,
                const uint8_t* plain, size_t plain_len,
                size_t tag_len, uint8_t mac_out[16]) {
    uint8_t b[16] = {};
    // L = 2 (13-byte nonce), M' = (tag_len - 2) / 2
    b[0] = static_cast<uint8_t>((aad_len > 0 ? 0x40U : 0x00U) |
                                (((tag_len - 2U) / 2U) << 3U) | 1U);
    std::memcpy(b + 1, nonce.data(), 13);
    b[14] = static_cast<uint8_t>((plain_len >> 8U) & 0xFFU);
    b[15] = static_cast<uint8_t>(plain_len & 0xFFU);

    uint8_t x[16];
    aes256_encrypt_block(rk, b, x);

    if (aad_len > 0) {
        std::vector<uint8_t> aad_buf;
        aad_buf.reserve(aad_len + 18);
        aad_buf.push_back(static_cast<uint8_t>((aad_len >> 8U) & 0xFFU));
        aad_buf.push_back(static_cast<uint8_t>(aad_len & 0xFFU));
        aad_buf.insert(aad_buf.end(), aad, aad + aad_len);
        while (aad_buf.size() % 16 != 0) aad_buf.push_back(0);
        for (size_t off = 0; off < aad_buf.size(); off += 16) {
            for (int i = 0; i < 16; ++i) x[i] ^= aad_buf[off + i];
            aes256_encrypt_block(rk, x, x);
        }
    }
    for (size_t off = 0; off < plain_len; off += 16) {
        const size_t n = std::min<size_t>(16, plain_len - off);
        for (size_t i = 0; i < n; ++i) x[i] ^= plain[off + i];
        aes256_encrypt_block(rk, x, x);
    }
    std::memcpy(mac_out, x, 16);
}

void ccm_ctr_crypt(const uint8_t rk[240], const Nonce13& nonce, uint16_t start_ctr,
                   const uint8_t* in, uint8_t* out, size_t len) {
    uint8_t a[16] = {};
    a[0] = 1U; // L - 1 = 1
    std::memcpy(a + 1, nonce.data(), 13);
    uint16_t ctr = start_ctr;
    uint8_t s[16];
    for (size_t off = 0; off < len; off += 16) {
        a[14] = static_cast<uint8_t>((ctr >> 8U) & 0xFFU);
        a[15] = static_cast<uint8_t>(ctr & 0xFFU);
        ++ctr;
        aes256_encrypt_block(rk, a, s);
        const size_t n = std::min<size_t>(16, len - off);
        for (size_t i = 0; i < n; ++i) out[off + i] = in[off + i] ^ s[i];
    }
}
#endif

// ============================================================================
// Constant-time RFC 7748 X25519 (TweetNaCl 16x16-bit limb arithmetic)
// ============================================================================
using Fe = int64_t[16];

void car25519(Fe o) {
    for (int i = 0; i < 16; ++i) {
        o[i] += (1LL << 16);
        const int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c * 65536; // not a shift: c can be negative
    }
}

void sel25519(Fe p, Fe q, int b) {
    const int64_t c = ~(static_cast<int64_t>(b) - 1);
    for (int i = 0; i < 16; ++i) {
        const int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

void pack25519(uint8_t o[32], const Fe n) {
    Fe m, t;
    for (int i = 0; i < 16; ++i) t[i] = n[i];
    car25519(t);
    car25519(t);
    car25519(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        const int b = static_cast<int>((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (int i = 0; i < 16; ++i) {
        o[2 * i] = static_cast<uint8_t>(t[i] & 0xff);
        o[2 * i + 1] = static_cast<uint8_t>((t[i] >> 8) & 0xff);
    }
}

void unpack25519(Fe o, const uint8_t n[32]) {
    for (int i = 0; i < 16; ++i) {
        o[i] = static_cast<int64_t>(n[2 * i]) + (static_cast<int64_t>(n[2 * i + 1]) << 8);
    }
    o[15] &= 0x7fff;
}

void fe_add(Fe o, const Fe a, const Fe b) { for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i]; }
void fe_sub(Fe o, const Fe a, const Fe b) { for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i]; }

void fe_mul(Fe o, const Fe a, const Fe b) {
    int64_t t[31] = {};
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; ++i) o[i] = t[i];
    car25519(o);
    car25519(o);
}

void fe_sq(Fe o, const Fe a) { fe_mul(o, a, a); }

void inv25519(Fe o, const Fe i) {
    Fe c;
    for (int a = 0; a < 16; ++a) c[a] = i[a];
    for (int a = 253; a >= 0; --a) {
        fe_sq(c, c);
        if (a != 2 && a != 4) fe_mul(c, c, i);
    }
    for (int a = 0; a < 16; ++a) o[a] = c[a];
}

void scalarmult_25519(uint8_t q[32], const uint8_t n[32], const uint8_t p[32]) {
    uint8_t z[32];
    std::memcpy(z, n, 32);
    z[31] = static_cast<uint8_t>((z[31] & 127U) | 64U);
    z[0] &= 248U;

    Fe a = {}, b = {}, c = {}, d = {}, e = {}, f = {}, x = {};
    unpack25519(x, p);
    for (int i = 0; i < 16; ++i) b[i] = x[i];
    a[0] = 1;
    d[0] = 1;
    const Fe k121665 = {0xdb41, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

    for (int i = 254; i >= 0; --i) {
        const int r = (z[i >> 3] >> (i & 7)) & 1;
        sel25519(a, b, r);
        sel25519(c, d, r);
        fe_add(e, a, c);
        fe_sub(a, a, c);
        fe_add(c, b, d);
        fe_sub(b, b, d);
        fe_sq(d, e);
        fe_sq(f, a);
        fe_mul(a, c, a);
        fe_mul(c, b, e);
        fe_add(e, a, c);
        fe_sub(a, a, c);
        fe_sq(b, a);
        fe_sub(c, d, f);
        fe_mul(a, c, k121665);
        fe_add(a, a, d);
        fe_mul(c, c, a);
        fe_mul(a, d, f);
        fe_mul(d, b, x);
        fe_sq(b, e);
        sel25519(a, b, r);
        sel25519(c, d, r);
    }
    inv25519(c, c);
    fe_mul(a, a, c);
    pack25519(q, a);
    secure_zero(z, sizeof(z));
}

// Logical pairing sub-messages inside PairPacket / HS_FRAG.
constexpr uint8_t pair_wire_frag = 0x01;
constexpr uint8_t pair_wire_sack = 0x02;

constexpr uint8_t pair_msg_commit = 0x10;
constexpr uint8_t pair_msg_reveal = 0x11;
constexpr uint8_t pair_msg_confirm = 0x12;
constexpr uint8_t pair_msg_confirm_reply = 0x13; // answers a repeated confirm; never answered itself

void compute_commit(const std::array<uint8_t, 16>& nonce, const Key32& ephem_pub,
                    const Key32& static_pub, uint8_t out[32]) {
    uint8_t buf[10 + 16 + 32 + 32];
    std::memcpy(buf, "SM-PAIR-V1", 10);
    std::memcpy(buf + 10, nonce.data(), 16);
    std::memcpy(buf + 26, ephem_pub.data(), 32);
    std::memcpy(buf + 58, static_pub.data(), 32);
    sha256(buf, sizeof(buf), out);
}

} // namespace

void secure_zero(void* ptr, size_t len) {
    if (!ptr || len == 0) return;
#ifdef ESP_PLATFORM
    mbedtls_platform_zeroize(ptr, len);
#else
    volatile uint8_t* p = static_cast<volatile uint8_t*>(ptr);
    while (len--) *p++ = 0;
#endif
}

bool constant_time_eq(const uint8_t* a, const uint8_t* b, size_t len) {
    uint8_t diff = 0;
    for (size_t i = 0; i < len; ++i) diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    return diff == 0;
}

void fill_random(uint8_t* out, size_t len) {
    if (!out || len == 0) return;
#ifdef ESP_PLATFORM
    static std::mutex guard;
    static Key32 state{};
    static bool seeded = false;
    const std::lock_guard<std::mutex> hold(guard);
    if (!seeded) {
        bootloader_random_enable();
        esp_fill_random(state.data(), state.size());
        bootloader_random_disable();
        seeded = true;
    }
    // Every block and the next state are HMACs of the secret state, so output reveals neither
    // earlier nor later values. Fresh hardware bits are mixed in; they need not be perfect.
    uint8_t input[1 + 16];
    while (len > 0) {
        Key32 block{};
        esp_fill_random(input + 1, 16);
        input[0] = 0x01;
        hmac_sha256(state.data(), state.size(), input, sizeof(input), block.data());
        input[0] = 0x02;
        Key32 next{};
        hmac_sha256(state.data(), state.size(), input, sizeof(input), next.data());
        state = next;
        const size_t n = std::min(len, block.size());
        std::memcpy(out, block.data(), n);
        out += n;
        len -= n;
        secure_zero(block.data(), block.size());
        secure_zero(next.data(), next.size());
    }
#else
    std::random_device rd;
    for (size_t i = 0; i < len; ++i) out[i] = static_cast<uint8_t>(rd() & 0xFFU);
#endif
}

void sha256(const uint8_t* data, size_t len, uint8_t out[32]) {
#ifdef ESP_PLATFORM
    mbedtls_sha256(data, len, out, 0);
#else
    uint32_t state[8] = {
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
    };
    uint8_t block[64];
    size_t off = 0;
    while (len - off >= 64) {
        sha256_transform(state, data + off);
        off += 64;
    }
    const size_t rem = len - off;
    std::memset(block, 0, sizeof(block));
    if (rem > 0) std::memcpy(block, data + off, rem);
    block[rem] = 0x80;
    if (rem >= 56) {
        sha256_transform(state, block);
        std::memset(block, 0, sizeof(block));
    }
    const uint64_t bit_len = static_cast<uint64_t>(len) * 8ULL;
    for (int i = 0; i < 8; ++i) {
        block[63 - i] = static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFFU);
    }
    sha256_transform(state, block);
    for (int i = 0; i < 8; ++i) store_be32(out + i * 4, state[i]);
#endif
}

void hmac_sha256(const uint8_t* key, size_t key_len, const uint8_t* data, size_t data_len, uint8_t out[32]) {
    uint8_t k_pad[64] = {};
    if (key_len > 64) {
        sha256(key, key_len, k_pad);
    } else if (key_len > 0) {
        std::memcpy(k_pad, key, key_len);
    }
    uint8_t small[64 + 64]; // the PIN goes this way 20 000 times
    std::vector<uint8_t> large(data_len > 64 ? 64 + data_len : 0);
    uint8_t* const inner = data_len > 64 ? large.data() : small;
    for (int i = 0; i < 64; ++i) inner[i] = static_cast<uint8_t>(k_pad[i] ^ 0x36U);
    if (data_len > 0) std::memcpy(inner + 64, data, data_len);
    uint8_t inner_hash[32];
    sha256(inner, 64 + data_len, inner_hash);

    uint8_t outer[64 + 32];
    for (int i = 0; i < 64; ++i) outer[i] = static_cast<uint8_t>(k_pad[i] ^ 0x5CU);
    std::memcpy(outer + 64, inner_hash, 32);
    sha256(outer, sizeof(outer), out);

    secure_zero(k_pad, sizeof(k_pad));
    secure_zero(small, sizeof(small));
    secure_zero(inner_hash, sizeof(inner_hash));
    secure_zero(outer, sizeof(outer));
}

void hkdf_sha256(const uint8_t* salt, size_t salt_len, const uint8_t* ikm, size_t ikm_len,
                 const uint8_t* info, size_t info_len, uint8_t* okm, size_t okm_len) {
    uint8_t zero_salt[32] = {};
    const uint8_t* use_salt = (salt && salt_len > 0) ? salt : zero_salt;
    const size_t use_salt_len = (salt && salt_len > 0) ? salt_len : sizeof(zero_salt);
    uint8_t prk[32];
    hmac_sha256(use_salt, use_salt_len, ikm, ikm_len, prk);

    uint8_t prev[32] = {};
    size_t prev_len = 0;
    size_t produced = 0;
    uint8_t counter = 1;
    std::vector<uint8_t> t_in;
    while (produced < okm_len) {
        t_in.clear();
        t_in.insert(t_in.end(), prev, prev + prev_len);
        if (info && info_len > 0) t_in.insert(t_in.end(), info, info + info_len);
        t_in.push_back(counter++);
        hmac_sha256(prk, 32, t_in.data(), t_in.size(), prev);
        prev_len = 32;
        const size_t take = std::min<size_t>(32, okm_len - produced);
        std::memcpy(okm + produced, prev, take);
        produced += take;
    }
    secure_zero(prk, sizeof(prk));
    secure_zero(prev, sizeof(prev));
}

void pbkdf2_hmac_sha256(const uint8_t* pass, size_t pass_len, const uint8_t* salt, size_t salt_len,
                        uint32_t iterations, uint8_t* out, size_t out_len) {
    if (iterations == 0) iterations = 1;
    uint32_t block_idx = 1;
    size_t produced = 0;
    std::vector<uint8_t> salt_block(salt_len + 4);
    if (salt_len > 0) std::memcpy(salt_block.data(), salt, salt_len);

    uint8_t u[32], t[32];
    while (produced < out_len) {
        store_be32(salt_block.data() + salt_len, block_idx++);
        hmac_sha256(pass, pass_len, salt_block.data(), salt_block.size(), u);
        std::memcpy(t, u, 32);
        for (uint32_t iter = 1; iter < iterations; ++iter) {
            hmac_sha256(pass, pass_len, u, 32, u);
            for (int i = 0; i < 32; ++i) t[i] ^= u[i];
        }
        const size_t take = std::min<size_t>(32, out_len - produced);
        std::memcpy(out + produced, t, take);
        produced += take;
    }
    secure_zero(u, sizeof(u));
    secure_zero(t, sizeof(t));
}

bool aes256_ccm_encrypt(const Key32& key, const Nonce13& nonce,
                        const uint8_t* aad, size_t aad_len,
                        const uint8_t* plain, size_t plain_len,
                        uint8_t* cipher, uint8_t* tag, size_t tag_len) {
    if ((tag_len != 8 && tag_len != 16) || plain_len > 65535 || aad_len > 65000) return false;
#ifdef ESP_PLATFORM
    mbedtls_ccm_context ctx;
    mbedtls_ccm_init(&ctx);
    int rc = mbedtls_ccm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key.data(), 256);
    if (rc == 0) {
        rc = mbedtls_ccm_encrypt_and_tag(&ctx, plain_len, nonce.data(), nonce.size(),
                                         aad, aad_len, plain, cipher, tag, tag_len);
    }
    mbedtls_ccm_free(&ctx);
    return rc == 0;
#else
    uint8_t rk[240];
    aes256_expand_key(key, rk);
    uint8_t mac[16];
    ccm_cbcmac(rk, nonce, aad, aad_len, plain, plain_len, tag_len, mac);
    uint8_t enc_mac[16];
    ccm_ctr_crypt(rk, nonce, 0, mac, enc_mac, tag_len);
    std::memcpy(tag, enc_mac, tag_len);
    if (plain_len > 0) ccm_ctr_crypt(rk, nonce, 1, plain, cipher, plain_len);
    secure_zero(rk, sizeof(rk));
    secure_zero(mac, sizeof(mac));
    secure_zero(enc_mac, sizeof(enc_mac));
    return true;
#endif
}

bool aes256_ccm_decrypt(const Key32& key, const Nonce13& nonce,
                        const uint8_t* aad, size_t aad_len,
                        const uint8_t* cipher, size_t cipher_len,
                        const uint8_t* tag, size_t tag_len, uint8_t* plain) {
    if ((tag_len != 8 && tag_len != 16) || cipher_len > 65535 || aad_len > 65000) return false;
#ifdef ESP_PLATFORM
    mbedtls_ccm_context ctx;
    mbedtls_ccm_init(&ctx);
    int rc = mbedtls_ccm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key.data(), 256);
    if (rc == 0) {
        rc = mbedtls_ccm_auth_decrypt(&ctx, cipher_len, nonce.data(), nonce.size(),
                                      aad, aad_len, cipher, plain, tag, tag_len);
    }
    mbedtls_ccm_free(&ctx);
    return rc == 0;
#else
    uint8_t rk[240];
    aes256_expand_key(key, rk);
    std::vector<uint8_t> tmp(cipher_len);
    if (cipher_len > 0) ccm_ctr_crypt(rk, nonce, 1, cipher, tmp.data(), cipher_len);
    uint8_t mac[16], expected_tag[16];
    ccm_cbcmac(rk, nonce, aad, aad_len, tmp.data(), cipher_len, tag_len, mac);
    ccm_ctr_crypt(rk, nonce, 0, mac, expected_tag, tag_len);
    const bool ok = constant_time_eq(expected_tag, tag, tag_len);
    if (ok && cipher_len > 0) std::memcpy(plain, tmp.data(), cipher_len);
    if (!ok && cipher_len > 0) secure_zero(plain, cipher_len);
    secure_zero(tmp.data(), tmp.size());
    secure_zero(rk, sizeof(rk));
    secure_zero(mac, sizeof(mac));
    secure_zero(expected_tag, sizeof(expected_tag));
    return ok;
#endif
}

void x25519_public_from_private(const Key32& priv, Key32& pub_out) {
    uint8_t basepoint[32] = {9};
    scalarmult_25519(pub_out.data(), priv.data(), basepoint);
}

bool x25519_shared_secret(const Key32& priv, const Key32& peer_pub, Key32& shared_out) {
    scalarmult_25519(shared_out.data(), priv.data(), peer_pub.data());
    uint8_t acc = 0;
    for (uint8_t b : shared_out) acc |= b;
    return acc != 0; // RFC 7748 low-order point check
}

// ============================================================================
// SecurityVault
// ============================================================================
SecurityVault::SecurityVault() = default;
SecurityVault::~SecurityVault() {
    secure_zero(kek_.data(), kek_.size());
    secure_zero(dek_.data(), dek_.size());
}

namespace {
void derive_pin_key(const std::string& pin, const VaultBlob& blob, Key32& out) {
    pbkdf2_hmac_sha256(reinterpret_cast<const uint8_t*>(pin.data()), pin.size(), blob.salt.data(),
                       blob.salt.size(), blob.pbkdf2_iters, out.data(), out.size());
}

void duress_digest_of(const Key32& pin_key, uint8_t out[32]) {
    const uint8_t label[] = {'S', 'M', '-', 'D', 'U', 'R', 'E', 'S', 'S', '-', 'V', '2'};
    hmac_sha256(pin_key.data(), pin_key.size(), label, sizeof(label), out);
}

void duress_digest(const std::string& pin, const VaultBlob& blob, uint8_t out[32]) {
    Key32 key{};
    derive_pin_key(pin, blob, key);
    duress_digest_of(key, out);
    secure_zero(key.data(), key.size());
}
} // namespace

bool SecurityVault::provision(const std::string& normal_pin, const std::string& duress_pin,
                              const uint8_t entropy64[64], uint32_t pbkdf2_iters) {
    if (normal_pin.size() < 4 || duress_pin.size() < 4 || normal_pin == duress_pin) return false;
    decoy_ = false;
    blob_ = VaultBlob{};
    blob_.provisioned = true;
    blob_.pbkdf2_iters = std::max<uint32_t>(pbkdf2_iters, 1U);
    blob_.failed_attempts = 0;
    std::memcpy(blob_.salt.data(), entropy64, 16);
    std::memcpy(blob_.wrap_nonce.data(), entropy64 + 16, 13);
    std::memcpy(kek_.data(), entropy64 + 32, 32);

    Key32 pin_key{};
    pbkdf2_hmac_sha256(reinterpret_cast<const uint8_t*>(normal_pin.data()), normal_pin.size(),
                       blob_.salt.data(), blob_.salt.size(), blob_.pbkdf2_iters,
                       pin_key.data(), pin_key.size());
    const uint8_t aad[] = {'S', 'M', '-', 'V', 'A', 'U', 'L', 'T', '1'};
    const bool ok = aes256_ccm_encrypt(pin_key, blob_.wrap_nonce, aad, sizeof(aad),
                                       kek_.data(), kek_.size(),
                                       blob_.wrapped_kek.data(), blob_.wrap_tag.data(), 16);
    secure_zero(pin_key.data(), pin_key.size());
    if (!ok) {
        secure_zero(kek_.data(), kek_.size());
        return false;
    }

    duress_digest(duress_pin, blob_, blob_.duress_hash.data());

    const uint8_t info[] = {'S', 'M', '-', 'D', 'E', 'K', '-', 'V', '1'};
    hkdf_sha256(blob_.salt.data(), blob_.salt.size(), kek_.data(), kek_.size(),
                info, sizeof(info), dek_.data(), dek_.size());
    state_ = VaultState::Armed;
    return true;
}

bool SecurityVault::load_blob(const VaultBlob& blob) {
    secure_zero(kek_.data(), kek_.size());
    secure_zero(dek_.data(), dek_.size());
    decoy_ = false;
    blob_ = blob;
    state_ = blob_.provisioned ? VaultState::Locked : VaultState::Uninitialized;
    return blob_.provisioned;
}

VaultState SecurityVault::unlock(const std::string& pin, const uint8_t wipe_noise32[32],
                                 void (*persist)()) {
    last_pin_ok_ = false;
    if (!decoy_ && !blob_.provisioned) return state_;

    if (!decoy_) {
        // The attempt counts before the result is known. A stored full counter means that the
        // power was cut during the last attempt.
        if (blob_.failed_attempts >= max_pin_attempts) {
            zeroize(wipe_noise32);
            return state_;
        }
        ++blob_.failed_attempts;
        if (persist) persist();
    }

    // The real and the duress PIN take the same path and the same time.
    VaultBlob check = blob_;
    if (decoy_) {
        check.salt = decoy_salt_;
        check.duress_hash = decoy_hash_;
        check.pbkdf2_iters = decoy_iters_;
    }
    Key32 pin_key{};
    derive_pin_key(pin, check, pin_key);
    uint8_t digest[32];
    duress_digest_of(pin_key, digest);
    const bool is_duress = constant_time_eq(digest, check.duress_hash.data(), 32);
    secure_zero(digest, sizeof(digest));

    if (decoy_) {
        secure_zero(pin_key.data(), pin_key.size());
        if (is_duress) {
            last_pin_ok_ = true;
            decoy_failed_ = 0;
            state_ = VaultState::DecoyMode;
        } else if (++decoy_failed_ >= max_pin_attempts) {
            zeroize(wipe_noise32);
        }
        return state_;
    }
    if (is_duress) {
        secure_zero(pin_key.data(), pin_key.size());
        zeroize(wipe_noise32);
        decoy_ = true;
        decoy_failed_ = 0;
        decoy_salt_ = check.salt;
        decoy_hash_ = check.duress_hash;
        decoy_iters_ = check.pbkdf2_iters;
        last_pin_ok_ = true;
        state_ = VaultState::DecoyMode;
        return state_;
    }

    const uint8_t aad[] = {'S', 'M', '-', 'V', 'A', 'U', 'L', 'T', '1'};
    Key32 candidate{};
    const bool ok = aes256_ccm_decrypt(pin_key, blob_.wrap_nonce, aad, sizeof(aad),
                                       blob_.wrapped_kek.data(), blob_.wrapped_kek.size(),
                                       blob_.wrap_tag.data(), 16, candidate.data());
    secure_zero(pin_key.data(), pin_key.size());
    if (ok) {
        kek_ = candidate;
        blob_.failed_attempts = 0;
        const uint8_t info[] = {'S', 'M', '-', 'D', 'E', 'K', '-', 'V', '1'};
        hkdf_sha256(blob_.salt.data(), blob_.salt.size(), kek_.data(), kek_.size(),
                    info, sizeof(info), dek_.data(), dek_.size());
        last_pin_ok_ = true;
        state_ = VaultState::Armed;
    } else if (blob_.failed_attempts >= max_pin_attempts) {
        zeroize(wipe_noise32);
    }
    secure_zero(candidate.data(), candidate.size());
    return state_;
}

void SecurityVault::lock() {
    if (state_ != VaultState::Armed && state_ != VaultState::DecoyMode) return;
    secure_zero(kek_.data(), kek_.size());
    secure_zero(dek_.data(), dek_.size());
    state_ = VaultState::Locked;
}

void SecurityVault::zeroize(const uint8_t wipe_noise32[32]) {
    decoy_ = false;
    secure_zero(decoy_salt_.data(), decoy_salt_.size());
    secure_zero(decoy_hash_.data(), decoy_hash_.size());
    secure_zero(kek_.data(), kek_.size());
    secure_zero(dek_.data(), dek_.size());
    blob_.provisioned = false;
    blob_.failed_attempts = max_pin_attempts;
    if (wipe_noise32) {
        std::memcpy(blob_.wrapped_kek.data(), wipe_noise32, 32);
        std::memcpy(blob_.salt.data(), wipe_noise32, 16);
        std::memcpy(blob_.wrap_tag.data(), wipe_noise32 + 16, 16);
        std::memcpy(blob_.duress_hash.data(), wipe_noise32, 32);
    } else {
        secure_zero(blob_.wrapped_kek.data(), blob_.wrapped_kek.size());
        secure_zero(blob_.salt.data(), blob_.salt.size());
        secure_zero(blob_.wrap_tag.data(), blob_.wrap_tag.size());
        secure_zero(blob_.duress_hash.data(), blob_.duress_hash.size());
    }
    state_ = VaultState::Zeroized;
}

bool SecurityVault::encrypt_storage_chunk(uint32_t chunk_id, const std::vector<uint8_t>& plain,
                                          std::vector<uint8_t>& out) const {
    if (state_ != VaultState::Armed) return false;
    Nonce13 nonce{};
    std::memcpy(nonce.data(), blob_.salt.data(), 9);
    store_le32(nonce.data() + 9, chunk_id);
    uint8_t aad[8] = {'S', 'M', 'S', 'D', 0, 0, 0, 0};
    store_le32(aad + 4, chunk_id);
    out.resize(plain.size() + 16);
    return aes256_ccm_encrypt(dek_, nonce, aad, sizeof(aad),
                              plain.data(), plain.size(),
                              out.data(), out.data() + plain.size(), 16);
}

bool SecurityVault::decrypt_storage_chunk(uint32_t chunk_id, const std::vector<uint8_t>& in,
                                          std::vector<uint8_t>& plain) const {
    if (state_ != VaultState::Armed || in.size() < 16) return false;
    Nonce13 nonce{};
    std::memcpy(nonce.data(), blob_.salt.data(), 9);
    store_le32(nonce.data() + 9, chunk_id);
    uint8_t aad[8] = {'S', 'M', 'S', 'D', 0, 0, 0, 0};
    store_le32(aad + 4, chunk_id);
    const size_t plain_len = in.size() - 16;
    plain.resize(plain_len);
    return aes256_ccm_decrypt(dek_, nonce, aad, sizeof(aad),
                              in.data(), plain_len,
                              in.data() + plain_len, 16, plain.data());
}

bool SecurityVault::derive_identity_x25519(Key32& priv_out, Key32& pub_out) const {
    if (state_ != VaultState::Armed) return false;
    const uint8_t info[] = {'S', 'M', '-', 'I', 'D', '-', 'X', '2', '5', '5', '1', '9'};
    hkdf_sha256(blob_.salt.data(), blob_.salt.size(), kek_.data(), kek_.size(),
                info, sizeof(info), priv_out.data(), priv_out.size());
    x25519_public_from_private(priv_out, pub_out);
    return true;
}

bool SecurityVault::derive_history_key(Key32& out) const {
    if (state_ != VaultState::Armed) return false;
    const uint8_t info[] = {'S', 'M', '-', 'H', 'I', 'S', 'T', 'O', 'R', 'Y', '1'};
    hkdf_sha256(blob_.salt.data(), blob_.salt.size(), dek_.data(), dek_.size(), info, sizeof(info), out.data(), out.size());
    return true;
}

// ============================================================================
// RatchetChannel
// ============================================================================
RatchetChannel::~RatchetChannel() { clear(); }

void RatchetChannel::activate(const SessionKeys& keys) {
    clear();
    keys_ = keys;
    active_ = true;
    if (store_) store_({keys_.epoch, 0, 0});
}

void RatchetChannel::clear() {
    active_ = false;
    secure_zero(keys_.tx_chain.data(), keys_.tx_chain.size());
    secure_zero(keys_.rx_chain.data(), keys_.rx_chain.size());
    secure_zero(keys_.tag_key.data(), keys_.tag_key.size());
    secure_zero(keys_.epoch.data(), keys_.epoch.size());
    tx_counter_ = 0;
    tx_marked_ = 0;
    rx_chain_counter_ = 0;
    has_rx_highest_ = false;
    rx_highest_ = 0;
    rx_window_mask_ = 0;
    for (auto& s : skipped_) {
        s.used = false;
        s.counter = 0;
        secure_zero(s.key.data(), s.key.size());
    }
}

void RatchetChannel::step_chain(Key32& chain_key, Key32& msg_key_out) {
    const uint8_t m_label = 0x01;
    const uint8_t c_label = 0x02;
    Key32 next_chain{};
    hmac_sha256(chain_key.data(), chain_key.size(), &m_label, 1, msg_key_out.data());
    hmac_sha256(chain_key.data(), chain_key.size(), &c_label, 1, next_chain.data());
    chain_key = next_chain;
    secure_zero(next_chain.data(), next_chain.size());
}

uint16_t RatchetChannel::rolling_tag_for(uint32_t counter) const {
    uint8_t msg[8] = {'T', 'A', 'G', 0, 0, 0, 0, 0};
    store_le32(msg + 4, counter >> 4U);
    uint8_t mac[32];
    hmac_sha256(keys_.tag_key.data(), keys_.tag_key.size(), msg, sizeof(msg), mac);
    return load_le16(mac);
}

Nonce13 RatchetChannel::make_nonce(uint8_t dir_flag, uint32_t counter) const {
    Nonce13 nonce{};
    std::memcpy(nonce.data(), keys_.epoch.data(), 5);
    nonce[5] = dir_flag;
    store_le32(nonce.data() + 9, counter);
    return nonce;
}

bool RatchetChannel::obtain_rx_key(uint32_t counter, Key32& msg_key_out) {
    // Check skipped-key cache first for out-of-order frames.
    for (auto& s : skipped_) {
        if (s.used && s.counter == counter) {
            msg_key_out = s.key;
            s.used = false;
            secure_zero(s.key.data(), s.key.size());
            return true;
        }
    }
    if (counter < rx_chain_counter_) return false;
    const uint32_t gap = counter - rx_chain_counter_;
    if (gap > max_rx_gap) return false;

    while (rx_chain_counter_ < counter) {
        Key32 skipped_key{};
        step_chain(keys_.rx_chain, skipped_key);
        // Place in free slot (evicting oldest if full).
        size_t slot = 0;
        for (size_t i = 0; i < skipped_.size(); ++i) {
            if (!skipped_[i].used) { slot = i; break; }
            if (skipped_[i].counter < skipped_[slot].counter) slot = i;
        }
        skipped_[slot].used = true;
        skipped_[slot].counter = rx_chain_counter_;
        skipped_[slot].key = skipped_key;
        secure_zero(skipped_key.data(), skipped_key.size());
        ++rx_chain_counter_;
    }
    step_chain(keys_.rx_chain, msg_key_out);
    ++rx_chain_counter_;
    return true;
}

bool RatchetChannel::check_and_mark_replay(uint32_t counter) {
    if (!has_rx_highest_) {
        has_rx_highest_ = true;
        rx_highest_ = counter;
        rx_window_mask_ = 1ULL;
        return true;
    }
    if (counter > rx_highest_) {
        const uint32_t shift = counter - rx_highest_;
        rx_window_mask_ = (shift >= 64U) ? 1ULL : ((rx_window_mask_ << shift) | 1ULL);
        rx_highest_ = counter;
        return true;
    }
    const uint32_t age = rx_highest_ - counter;
    if (age >= 64U) return false;
    const uint64_t bit = 1ULL << age;
    if (rx_window_mask_ & bit) return false;
    rx_window_mask_ |= bit;
    return true;
}

bool RatchetChannel::seal(uint8_t dir, uint16_t msg_id, const std::string& text, std::vector<uint8_t>& out_payload) {
    if (!active_) return false;
    if (tx_counter_ >= tx_marked_) {
        if (tx_counter_ > UINT32_MAX - mark_step) return false;
        if (store_ && !store_({keys_.epoch, tx_counter_ + mark_step, rx_chain_counter_})) return false;
        tx_marked_ = tx_counter_ + mark_step;
    }
    const uint32_t ctr = tx_counter_++;
    Key32 msg_key{};
    step_chain(keys_.tx_chain, msg_key);

    const bool readable = !callsign_.empty();
    std::vector<uint8_t> plain(2);
    store_le16(plain.data(), msg_id);
    if (readable) {
        plain.insert(plain.end(), callsign_.begin(), callsign_.end());
        plain.push_back(':');
    }
    plain.insert(plain.end(), text.begin(), text.end());

    constexpr size_t hdr = 7;
    out_payload.resize(hdr + plain.size() + 8);
    out_payload[0] = readable ? open_wire_version : secure_wire_version;
    store_le16(out_payload.data() + 1, rolling_tag_for(ctr));
    store_le32(out_payload.data() + 3, ctr);
    std::memcpy(out_payload.data() + hdr, plain.data(), plain.size());
    // An open packet has nothing to encrypt, all of it is only signed.
    const size_t signed_size = readable ? hdr + plain.size() : hdr;
    const bool ok = aes256_ccm_encrypt(msg_key, make_nonce(dir, ctr), out_payload.data(), signed_size,
                                       plain.data(), readable ? 0 : plain.size(),
                                       out_payload.data() + hdr, out_payload.data() + hdr + plain.size(), 8);
    secure_zero(msg_key.data(), msg_key.size());
    secure_zero(plain.data(), plain.size());
    return ok;
}

bool RatchetChannel::open(uint8_t dir, const std::vector<uint8_t>& in_payload, uint16_t& msg_id_out, std::string& text_out) {
    if (!active_ || in_payload.size() < 7 + 2 + 8) return false;
    const bool readable = in_payload[0] == open_wire_version;
    if (!readable && in_payload[0] != secure_wire_version) return false;
    const uint32_t ctr = load_le32(in_payload.data() + 3);
    if (load_le16(in_payload.data() + 1) != rolling_tag_for(ctr)) return false;

    // Peek replay without advancing ratchet if already seen.
    if (has_rx_highest_ && ctr <= rx_highest_) {
        const uint32_t age = rx_highest_ - ctr;
        if (age >= 64U || (rx_window_mask_ & (1ULL << age))) return false;
    }

    // Save ratchet state in case authentication fails (prevents forged DoS desync).
    const Key32 saved_chain = keys_.rx_chain;
    const uint32_t saved_ctr = rx_chain_counter_;
    const auto saved_skipped = skipped_;

    Key32 msg_key{};
    if (!obtain_rx_key(ctr, msg_key)) return false;

    const size_t size = in_payload.size() - 7 - 8;
    const uint8_t* body = in_payload.data() + 7;
    std::vector<uint8_t> plain(body, body + size);
    const bool ok = aes256_ccm_decrypt(msg_key, make_nonce(dir, ctr), in_payload.data(), readable ? 7 + size : 7,
                                       body, readable ? 0 : size, body + size, 8, plain.data());
    secure_zero(msg_key.data(), msg_key.size());
    // Without the mark an old copy of the card could show this text a second time.
    const bool marked = ok && (rx_chain_counter_ == saved_ctr || !store_ || store_({keys_.epoch, tx_marked_, rx_chain_counter_}));
    if (!marked) {
        keys_.rx_chain = saved_chain;
        rx_chain_counter_ = saved_ctr;
        skipped_ = saved_skipped;
        return false;
    }
    if (!check_and_mark_replay(ctr)) return false;
    msg_id_out = load_le16(plain.data());
    text_out.assign(reinterpret_cast<const char*>(plain.data() + 2), size - 2);
    secure_zero(plain.data(), plain.size());
    if (readable) { // the name of the sender goes first
        const size_t colon = text_out.find(':');
        if (colon < 3 || colon > max_callsign || text_out.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/") != colon) return false;
        text_out.erase(0, colon + 1);
    }
    last_open_ = readable;
    return true;
}

bool RatchetChannel::encrypt_message(uint16_t msg_id, const std::string& text,
                                     std::vector<uint8_t>& out_payload) {
    return !text.empty() && text.size() <= 200 && seal(0x01, msg_id, text, out_payload);
}

bool RatchetChannel::decrypt_message(const std::vector<uint8_t>& in_payload,
                                     uint16_t& msg_id_out, std::string& text_out) {
    return open(0x01, in_payload, msg_id_out, text_out) && !text_out.empty();
}

void RatchetChannel::save(State& out) const {
    uint8_t* p = out.data();
    const auto put = [&p](const void* from, size_t size) { std::memcpy(p, from, size), p += size; };
    put(keys_.tx_chain.data(), 32);
    put(keys_.rx_chain.data(), 32);
    put(keys_.tag_key.data(), 32);
    put(keys_.epoch.data(), 5);
    for (const uint32_t x : {tx_counter_, rx_chain_counter_, rx_highest_}) store_le32(p, x), p += 4;
    *p++ = has_rx_highest_;
    store_le32(p, static_cast<uint32_t>(rx_window_mask_));
    store_le32(p + 4, static_cast<uint32_t>(rx_window_mask_ >> 32U));
}

bool RatchetChannel::load(const State& in, const Mark& mark) {
    clear();
    const uint8_t* p = in.data();
    const auto get = [&p](void* to, size_t size) { std::memcpy(to, p, size), p += size; };
    get(keys_.tx_chain.data(), 32);
    get(keys_.rx_chain.data(), 32);
    get(keys_.tag_key.data(), 32);
    get(keys_.epoch.data(), 5);
    for (uint32_t* x : {&tx_counter_, &rx_chain_counter_, &rx_highest_}) *x = load_le32(p), p += 4;
    has_rx_highest_ = *p++ != 0;
    rx_window_mask_ = load_le32(p) | static_cast<uint64_t>(load_le32(p + 4)) << 32U;
    if (keys_.epoch != mark.epoch || tx_counter_ > mark.tx || mark.tx - tx_counter_ > max_behind ||
        (mark.rx > rx_chain_counter_ && mark.rx - rx_chain_counter_ > max_behind)) {
        clear();
        return false;
    }
    // The card missed the last packets, or it is an older copy: what has been used since then stays used.
    Key32 skipped{};
    for (; tx_counter_ < mark.tx; ++tx_counter_) step_chain(keys_.tx_chain, skipped);
    for (; rx_chain_counter_ < mark.rx; ++rx_chain_counter_) step_chain(keys_.rx_chain, skipped);
    secure_zero(skipped.data(), skipped.size());
    tx_marked_ = tx_counter_;
    active_ = true;
    return true;
}

uint32_t RatchetChannel::counter_of(const std::vector<uint8_t>& payload) {
    return payload.size() < 7 ? 0 : load_le32(payload.data() + 3);
}

bool RatchetChannel::encrypt_ack(uint16_t msg_id, std::vector<uint8_t>& out_payload) {
    return seal(0x02, msg_id, std::string(), out_payload);
}

bool RatchetChannel::decrypt_ack(const std::vector<uint8_t>& in_payload, uint16_t& msg_id_out) {
    std::string text;
    return open(0x02, in_payload, msg_id_out, text) && text.empty();
}

// ============================================================================
// PairingSession (Commit-then-Reveal + 6-digit SAS + HS_FRAG / 32-bit SACK)
// ============================================================================
namespace {
constexpr uint8_t no_side = 0; // before the keys are known nobody is "1" or "2"
} // namespace

uint8_t side_of(const Key32& own_pub, const Key32& peer_pub) { return own_pub < peer_pub ? 1 : 2; }

PairingSession::~PairingSession() { reset(); }

void AckCache::remember(const std::vector<uint8_t>& payload, uint16_t msg_id) {
    Entry& e = entries_[next_];
    next_ = (next_ + 1U) % entries_.size();
    sha256(payload.data(), payload.size(), e.digest.data());
    e.msg_id = msg_id;
    e.left = max_repeats;
}

bool AckCache::repeated(const std::vector<uint8_t>& payload, uint16_t& msg_id_out) {
    uint8_t digest[32];
    sha256(payload.data(), payload.size(), digest);
    for (Entry& e : entries_) {
        if (e.left > 0 && constant_time_eq(digest, e.digest.data(), 32)) {
            --e.left;
            msg_id_out = e.msg_id;
            return true;
        }
    }
    return false;
}

void AckCache::clear() {
    entries_ = {};
    next_ = 0;
}

void PairingSession::reset() {
    state_ = PairState::Idle;
    secure_zero(self_static_priv_.data(), self_static_priv_.size());
    secure_zero(self_ephem_priv_.data(), self_ephem_priv_.size());
    secure_zero(confirm_key_.data(), confirm_key_.size());
    secure_zero(derived_keys_.tx_chain.data(), derived_keys_.tx_chain.size());
    secure_zero(derived_keys_.rx_chain.data(), derived_keys_.rx_chain.size());
    secure_zero(derived_keys_.tag_key.data(), derived_keys_.tag_key.size());
    has_peer_commit_ = false;
    has_peer_reveal_ = false;
    sas_confirmed_local_ = false;
    sas_confirmed_peer_ = false;
    sas_code_ = 0;
    last_tx_frags_.clear();
    rx_frags_.clear();
    rx_frag_mask_ = 0;
    rx_frag_total_ = 0;
}

std::vector<std::vector<uint8_t>> PairingSession::fragment_message(uint8_t msg_id,
                                                                   const std::vector<uint8_t>& body) const {
    const size_t chunk_cap = std::max<size_t>(16, (max_payload_ > 4) ? (max_payload_ - 4) : 16);
    const size_t total = std::max<size_t>(1, (body.size() + chunk_cap - 1) / chunk_cap);
    std::vector<std::vector<uint8_t>> frags;
    frags.reserve(total);
    for (size_t i = 0; i < total; ++i) {
        const size_t off = i * chunk_cap;
        const size_t n = std::min<size_t>(chunk_cap, body.size() - off);
        std::vector<uint8_t> pkt(4 + n);
        pkt[0] = pair_wire_frag;
        pkt[1] = msg_id;
        pkt[2] = static_cast<uint8_t>(i);
        pkt[3] = static_cast<uint8_t>(total);
        if (n > 0) std::memcpy(pkt.data() + 4, body.data() + off, n);
        frags.push_back(std::move(pkt));
    }
    return frags;
}

std::vector<std::vector<uint8_t>> PairingSession::start(PairingMedium medium,
                                                        const Key32& self_static_priv,
                                                        const uint8_t entropy48[48],
                                                        size_t max_payload_bytes) {
    reset();
    medium_ = medium;
    max_payload_ = std::clamp<size_t>(max_payload_bytes, 32, 239);
    self_static_priv_ = self_static_priv;
    x25519_public_from_private(self_static_priv_, self_static_pub_);
    std::memcpy(self_ephem_priv_.data(), entropy48, 32);
    x25519_public_from_private(self_ephem_priv_, self_ephem_pub_);
    std::memcpy(self_nonce_.data(), entropy48 + 32, 16);
    compute_commit(self_nonce_, self_ephem_pub_, self_static_pub_, self_commit_.data());

    self_reveal_body_.resize(1 + 1 + 16 + 32 + 32);
    self_reveal_body_[0] = pair_msg_reveal;
    self_reveal_body_[1] = no_side;
    std::memcpy(self_reveal_body_.data() + 2, self_nonce_.data(), 16);
    std::memcpy(self_reveal_body_.data() + 18, self_ephem_pub_.data(), 32);
    std::memcpy(self_reveal_body_.data() + 50, self_static_pub_.data(), 32);

    std::vector<uint8_t> commit_body(1 + 1 + 32);
    commit_body[0] = pair_msg_commit;
    commit_body[1] = no_side;
    std::memcpy(commit_body.data() + 2, self_commit_.data(), 32);
    self_commit_body_ = commit_body;

    state_ = PairState::WaitCommit;
    last_tx_msg_id_ = 1;
    last_tx_frags_ = fragment_message(last_tx_msg_id_, commit_body);
    return last_tx_frags_;
}

bool PairingSession::ingest_fragment(const std::vector<uint8_t>& pkt, uint8_t& out_msg_id,
                                     std::vector<uint8_t>& full_body,
                                     std::vector<std::vector<uint8_t>>& replies) {
    if (pkt.size() < 4) return false;
    if (pkt[0] == pair_wire_sack && pkt.size() == 6) {
        const uint8_t msg_id = pkt[1];
        const uint32_t mask = load_le32(pkt.data() + 2);
        if (msg_id == last_tx_msg_id_) {
            for (size_t i = 0; i < last_tx_frags_.size() && i < 32; ++i) {
                if ((mask & (1U << i)) == 0U) replies.push_back(last_tx_frags_[i]);
            }
        }
        return false;
    }
    if (pkt[0] != pair_wire_frag) return false;
    const uint8_t msg_id = pkt[1];
    const uint8_t idx = pkt[2];
    const uint8_t total = pkt[3];
    if (total == 0 || total > 32 || idx >= total) return false;

    if (msg_id != rx_frag_msg_id_ || total != rx_frag_total_) {
        rx_frag_msg_id_ = msg_id;
        rx_frag_total_ = total;
        rx_frag_mask_ = 0;
        rx_frags_.assign(total, {});
    }
    rx_frags_[idx].assign(pkt.begin() + 4, pkt.end());
    rx_frag_mask_ |= (1U << idx);

    const uint32_t all_mask = (total == 32) ? 0xFFFFFFFFU : ((1U << total) - 1U);
    if (rx_frag_mask_ != all_mask) return false;

    full_body.clear();
    for (const auto& f : rx_frags_) full_body.insert(full_body.end(), f.begin(), f.end());
    out_msg_id = msg_id;
    rx_frag_mask_ = 0;
    return true;
}

std::vector<std::vector<uint8_t>> PairingSession::build_sack_or_retry() {
    std::vector<std::vector<uint8_t>> out;
    if (rx_frag_total_ > 1 && rx_frag_mask_ != 0) {
        std::vector<uint8_t> sack(6);
        sack[0] = pair_wire_sack;
        sack[1] = rx_frag_msg_id_;
        store_le32(sack.data() + 2, rx_frag_mask_);
        out.push_back(std::move(sack));
        return out;
    }
    // While waiting for the reveal the peer may still lack our commit, so both are repeated.
    if (state_ == PairState::WaitCommit || state_ == PairState::WaitReveal) out = fragment_message(1, self_commit_body_);
    if (state_ == PairState::WaitReveal || state_ == PairState::WaitPeerConfirm) {
        out.insert(out.end(), last_tx_frags_.begin(), last_tx_frags_.end());
    }
    return out;
}

void PairingSession::compute_transcript_and_sas() {
    const bool self_first = self_id_ < peer_id_;
    std::vector<uint8_t> tr;
    const char label[] = "SM-PAIR-TR";
    tr.insert(tr.end(), label, label + 10);
    auto append_side = [&](uint8_t id, const std::array<uint8_t, 32>& c, const std::vector<uint8_t>& r) {
        tr.push_back(id);
        tr.insert(tr.end(), c.begin(), c.end());
        tr.insert(tr.end(), r.begin(), r.end());
    };
    if (self_first) {
        append_side(self_id_, self_commit_, self_reveal_body_);
        append_side(peer_id_, peer_commit_, peer_reveal_body_);
    } else {
        append_side(peer_id_, peer_commit_, peer_reveal_body_);
        append_side(self_id_, self_commit_, self_reveal_body_);
    }
    sha256(tr.data(), tr.size(), transcript_.data());

    Key32 dh_ephem{}, dh_static{};
    if (!x25519_shared_secret(self_ephem_priv_, peer_ephem_pub_, dh_ephem) ||
        !x25519_shared_secret(self_static_priv_, peer_static_pub_, dh_static)) {
        state_ = PairState::MitmDetected;
        return;
    }
    uint8_t ikm[64];
    std::memcpy(ikm, dh_ephem.data(), 32);
    std::memcpy(ikm + 32, dh_static.data(), 32);

    uint8_t sas_bytes[4];
    const uint8_t sas_info[] = {'S', 'M', '-', 'S', 'A', 'S', '-', 'V', '1'};
    hkdf_sha256(transcript_.data(), 32, ikm, sizeof(ikm), sas_info, sizeof(sas_info), sas_bytes, 4);
    sas_code_ = load_be32(sas_bytes) % 1000000U;

    const uint8_t cfg_info[] = {'S', 'M', '-', 'C', 'F', 'M', '-', 'V', '1'};
    hkdf_sha256(transcript_.data(), 32, ikm, sizeof(ikm), cfg_info, sizeof(cfg_info), confirm_key_.data(), 32);

    uint8_t key_mat[32 + 32 + 32 + 5];
    const uint8_t ses_info[] = {'S', 'M', '-', 'S', 'E', 'S', '-', 'V', '1'};
    hkdf_sha256(transcript_.data(), 32, ikm, sizeof(ikm), ses_info, sizeof(ses_info), key_mat, sizeof(key_mat));
    // The side tells which chain is for sending and which for receiving.
    if (self_first) {
        std::memcpy(derived_keys_.tx_chain.data(), key_mat, 32);
        std::memcpy(derived_keys_.rx_chain.data(), key_mat + 32, 32);
    } else {
        std::memcpy(derived_keys_.rx_chain.data(), key_mat, 32);
        std::memcpy(derived_keys_.tx_chain.data(), key_mat + 32, 32);
    }
    std::memcpy(derived_keys_.tag_key.data(), key_mat + 64, 32);
    std::memcpy(derived_keys_.epoch.data(), key_mat + 96, 5);

    secure_zero(dh_ephem.data(), 32);
    secure_zero(dh_static.data(), 32);
    secure_zero(ikm, sizeof(ikm));
    secure_zero(key_mat, sizeof(key_mat));
    state_ = PairState::WaitSasConfirm;
}

std::vector<std::vector<uint8_t>> PairingSession::handle_logical_message(const std::vector<uint8_t>& body) {
    if (body.size() < 2 || state_ == PairState::Idle || state_ == PairState::MitmDetected) return {};
    const uint8_t kind = body[0];
    // Only a finished exchange tells the sides apart; the confirmations of others are dropped here too.
    if (body[1] != (kind == pair_msg_commit || kind == pair_msg_reveal ? no_side : peer_id_)) return {};

    if (kind == pair_msg_commit && body.size() == 34) {
        if (constant_time_eq(self_commit_.data(), body.data() + 2, 32)) return {}; // our own, sent back
        if (!has_peer_commit_) {
            std::memcpy(peer_commit_.data(), body.data() + 2, 32);
            has_peer_commit_ = true;
            state_ = PairState::WaitReveal;
            last_tx_msg_id_ = 2;
            last_tx_frags_ = fragment_message(last_tx_msg_id_, self_reveal_body_);
            return last_tx_frags_;
        }
        // The peer repeats its commit until it has our reveal, and we already moved on.
        if (has_peer_reveal_ && constant_time_eq(peer_commit_.data(), body.data() + 2, 32)) {
            return fragment_message(2, self_reveal_body_);
        }
        return {};
    }

    if (kind == pair_msg_reveal && body.size() == 82) {
        if (!has_peer_commit_ || has_peer_reveal_) return {};
        std::array<uint8_t, 16> nonce{};
        Key32 ephem{}, stat{};
        std::memcpy(nonce.data(), body.data() + 2, 16);
        std::memcpy(ephem.data(), body.data() + 18, 32);
        std::memcpy(stat.data(), body.data() + 50, 32);
        if (ephem == self_ephem_pub_ || stat == self_static_pub_) return {}; // our own keys sent back

        uint8_t expected_commit[32];
        compute_commit(nonce, ephem, stat, expected_commit);
        if (!constant_time_eq(expected_commit, peer_commit_.data(), 32)) {
            state_ = PairState::MitmDetected;
            return {};
        }
        peer_nonce_ = nonce;
        peer_ephem_pub_ = ephem;
        peer_static_pub_ = stat;
        peer_reveal_body_ = body;
        has_peer_reveal_ = true;
        self_id_ = side_of(self_static_pub_, peer_static_pub_);
        peer_id_ = 3 - self_id_;
        compute_transcript_and_sas();
        return {};
    }

    if ((kind == pair_msg_confirm || kind == pair_msg_confirm_reply) && body.size() == 34) {
        if (!has_peer_reveal_) return {};
        uint8_t msg[7 + 1 + 32];
        std::memcpy(msg, "CONFIRM", 7);
        msg[7] = peer_id_;
        std::memcpy(msg + 8, transcript_.data(), 32);
        uint8_t expected_mac[32];
        hmac_sha256(confirm_key_.data(), 32, msg, sizeof(msg), expected_mac);
        if (!constant_time_eq(expected_mac, body.data() + 2, 32)) {
            // Another pair may be pairing nearby: that says nothing about our finished pairing.
            if (state_ != PairState::Established) state_ = PairState::MitmDetected;
            return {};
        }
        const bool was_established = state_ == PairState::Established;
        sas_confirmed_peer_ = true;
        if (sas_confirmed_local_) state_ = PairState::Established;
        // A confirm that repeats after we finished means ours was lost.
        if (was_established && kind == pair_msg_confirm) return build_confirm(pair_msg_confirm_reply);
        return {};
    }
    return {};
}

std::vector<std::vector<uint8_t>> PairingSession::on_packet(const std::vector<uint8_t>& pkt,
                                                            int8_t rssi_dbm) {
    if (medium_ == PairingMedium::ProximityEspNow && rssi_dbm < proximity_min_rssi_dbm) {
        return {}; // Reject distant transmitters outside 10-40 cm proximity tap zone.
    }
    std::vector<std::vector<uint8_t>> replies;
    uint8_t msg_id = 0;
    std::vector<uint8_t> body;
    if (ingest_fragment(pkt, msg_id, body, replies)) {
        auto logical_replies = handle_logical_message(body);
        replies.insert(replies.end(), logical_replies.begin(), logical_replies.end());
    }
    return replies;
}

std::vector<std::vector<uint8_t>> PairingSession::build_confirm(uint8_t kind) {
    uint8_t msg[7 + 1 + 32];
    std::memcpy(msg, "CONFIRM", 7);
    msg[7] = self_id_;
    std::memcpy(msg + 8, transcript_.data(), 32);
    std::vector<uint8_t> body(34);
    body[0] = kind;
    body[1] = self_id_;
    hmac_sha256(confirm_key_.data(), 32, msg, sizeof(msg), body.data() + 2);
    last_tx_msg_id_ = 3;
    last_tx_frags_ = fragment_message(last_tx_msg_id_, body);
    return last_tx_frags_;
}

std::vector<std::vector<uint8_t>> PairingSession::confirm_sas() {
    if (state_ != PairState::WaitSasConfirm) return {};
    sas_confirmed_local_ = true;
    state_ = sas_confirmed_peer_ ? PairState::Established : PairState::WaitPeerConfirm;
    return build_confirm(pair_msg_confirm);
}

std::string PairingSession::peer_fingerprint() const {
    return has_peer_reveal_ ? key_fingerprint(peer_static_pub_) : std::string();
}

bool PairingSession::peer_static(Key32& out) const {
    if (!has_peer_reveal_) return false;
    out = peer_static_pub_;
    return true;
}

std::string key_fingerprint(const Key32& static_pub) {
    uint8_t digest[32];
    sha256(static_pub.data(), static_pub.size(), digest);
    char buf[20];
    std::snprintf(buf, sizeof(buf), "%02x%02x-%02x%02x-%02x%02x-%02x%02x", digest[0], digest[1], digest[2],
                  digest[3], digest[4], digest[5], digest[6], digest[7]);
    return buf;
}

std::string PairingSession::sas_string() const {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%03u-%03u",
                  static_cast<unsigned>(sas_code_ / 1000U),
                  static_cast<unsigned>(sas_code_ % 1000U));
    return buf;
}

bool PairingSession::export_session_keys(SessionKeys& out) const {
    if (state_ != PairState::Established) return false;
    out = derived_keys_;
    return true;
}

// ============================================================================
// ResumeSession
//   Packet: 0x03 | sender id | flags | ephemeral public key (32) | tag (16)
//   flags bit 0: the tag is made with the key of this exchange, so the sender has our packet;
//   flags bit 1: the sender already uses the new keys and needs no answer.
// ============================================================================
namespace {
constexpr uint8_t resume_confirmed = 0x01;
constexpr uint8_t resume_done = 0x02;
} // namespace

ResumeSession::~ResumeSession() { clear(); }

void ResumeSession::clear() {
    stop();
    configured_ = false;
    secure_zero(static_priv_.data(), static_priv_.size());
    secure_zero(hello_key_.data(), hello_key_.size());
}

void ResumeSession::stop() {
    running_ = have_peer_ = done_ = keys_ready_ = false;
    secure_zero(ephem_priv_.data(), ephem_priv_.size());
    secure_zero(confirm_key_.data(), confirm_key_.size());
    secure_zero(&keys_, sizeof(keys_));
}

void ResumeSession::configure(const Key32& self_static_priv, const Key32& peer_static_pub) {
    clear();
    Key32 self_static_pub{};
    x25519_public_from_private(self_static_priv, self_static_pub);
    self_id_ = side_of(self_static_pub, peer_static_pub);
    peer_id_ = 3 - self_id_;
    static_priv_ = self_static_priv;
    peer_static_pub_ = peer_static_pub;
    Key32 ss{};
    configured_ = x25519_shared_secret(static_priv_, peer_static_pub_, ss);
    const uint8_t info[] = {'S', 'M', '-', 'R', 'E', 'S', '-', 'H', '1'};
    hkdf_sha256(info, sizeof(info), ss.data(), ss.size(), info, sizeof(info), hello_key_.data(), hello_key_.size());
    secure_zero(ss.data(), ss.size());
}

void ResumeSession::begin(const uint8_t entropy32[32]) {
    stop();
    if (!configured_) return;
    std::memcpy(ephem_priv_.data(), entropy32, 32);
    x25519_public_from_private(ephem_priv_, ephem_pub_);
    running_ = true;
}

void ResumeSession::tag(uint8_t id, uint8_t flags, const Key32& ephem_pub, uint8_t out16[16]) const {
    uint8_t msg[3 + 32] = {resume_wire, id, flags};
    std::memcpy(msg + 3, ephem_pub.data(), 32);
    const Key32& key = (flags & resume_confirmed) ? confirm_key_ : hello_key_;
    uint8_t mac[32];
    hmac_sha256(key.data(), key.size(), msg, sizeof(msg), mac);
    std::memcpy(out16, mac, 16);
}

std::vector<uint8_t> ResumeSession::packet() const {
    if (!running_ && !done_) return {};
    std::vector<uint8_t> out(resume_packet_size);
    out[0] = resume_wire;
    out[1] = self_id_;
    out[2] = static_cast<uint8_t>((have_peer_ ? resume_confirmed : 0) | (done_ ? resume_done : 0));
    std::memcpy(out.data() + 3, ephem_pub_.data(), 32);
    tag(self_id_, out[2], ephem_pub_, out.data() + 35);
    return out;
}

void ResumeSession::derive() {
    const bool first = self_id_ < peer_id_;
    Key32 ee{}, es{}, se{}, ss{};
    // es/se are named from the side of the lower id, so both radios build the same input.
    have_peer_ = x25519_shared_secret(ephem_priv_, peer_ephem_pub_, ee) &&
                 x25519_shared_secret(first ? ephem_priv_ : static_priv_, first ? peer_static_pub_ : peer_ephem_pub_, es) &&
                 x25519_shared_secret(first ? static_priv_ : ephem_priv_, first ? peer_ephem_pub_ : peer_static_pub_, se) &&
                 x25519_shared_secret(static_priv_, peer_static_pub_, ss);
    uint8_t ikm[128];
    std::memcpy(ikm, ee.data(), 32);
    std::memcpy(ikm + 32, es.data(), 32);
    std::memcpy(ikm + 64, se.data(), 32);
    std::memcpy(ikm + 96, ss.data(), 32);
    uint8_t salt[64];
    std::memcpy(salt, (first ? ephem_pub_ : peer_ephem_pub_).data(), 32);
    std::memcpy(salt + 32, (first ? peer_ephem_pub_ : ephem_pub_).data(), 32);

    const uint8_t cfm_info[] = {'S', 'M', '-', 'R', 'E', 'S', '-', 'C', '1'};
    hkdf_sha256(salt, sizeof(salt), ikm, sizeof(ikm), cfm_info, sizeof(cfm_info), confirm_key_.data(), 32);
    uint8_t mat[32 * 3 + 5];
    const uint8_t ses_info[] = {'S', 'M', '-', 'R', 'E', 'S', '-', 'K', '1'};
    hkdf_sha256(salt, sizeof(salt), ikm, sizeof(ikm), ses_info, sizeof(ses_info), mat, sizeof(mat));
    std::memcpy((first ? keys_.tx_chain : keys_.rx_chain).data(), mat, 32);
    std::memcpy((first ? keys_.rx_chain : keys_.tx_chain).data(), mat + 32, 32);
    std::memcpy(keys_.tag_key.data(), mat + 64, 32);
    std::memcpy(keys_.epoch.data(), mat + 96, 5);
    for (Key32* k : {&ee, &es, &se, &ss}) secure_zero(k->data(), k->size());
    secure_zero(ikm, sizeof(ikm));
    secure_zero(mat, sizeof(mat));
}

std::vector<uint8_t> ResumeSession::on_packet(const std::vector<uint8_t>& pkt, const uint8_t entropy32[32]) {
    if (!configured_ || pkt.size() != resume_packet_size || pkt[0] != resume_wire || pkt[1] != peer_id_) return {};
    const uint8_t flags = pkt[2];
    Key32 ephem{};
    std::memcpy(ephem.data(), pkt.data() + 3, 32);
    uint8_t expected[16];
    const bool same = have_peer_ && ephem == peer_ephem_pub_;

    if (!(flags & resume_confirmed)) {
        tag(peer_id_, flags, ephem, expected);
        if (!constant_time_eq(expected, pkt.data() + 35, 16)) return {};
        // A new key from the peer: it has just started. Finished exchanges need a new key of ours.
        if (!same) {
            if (!running_ || have_peer_) begin(entropy32);
            peer_ephem_pub_ = ephem;
            derive();
            if (!have_peer_) return {};
        }
        return packet();
    }

    // The peer has our key. If we have not seen its first packet, this one carries its key too.
    if (!same) {
        if (!running_ || have_peer_) return {};
        peer_ephem_pub_ = ephem;
        derive();
        if (!have_peer_) return {};
    }
    tag(peer_id_, flags, ephem, expected);
    if (!constant_time_eq(expected, pkt.data() + 35, 16)) {
        if (!same) have_peer_ = false; // forged: forget it and keep waiting for the real peer
        return {};
    }
    if (!done_) {
        done_ = true;
        running_ = false;
        keys_ready_ = true;
        secure_zero(ephem_priv_.data(), ephem_priv_.size());
    }
    return (flags & resume_done) ? std::vector<uint8_t>{} : packet();
}

bool ResumeSession::take_keys(SessionKeys& out) {
    if (!keys_ready_) return false;
    out = keys_;
    secure_zero(&keys_, sizeof(keys_));
    keys_ready_ = false;
    return true;
}

} // namespace security
