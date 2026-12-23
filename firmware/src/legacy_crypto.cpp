#include "legacy_crypto.h"
#include "protocol.h"
#include <algorithm>
#include <cstring>
#include <vector>
#include "esp_random.h"
#include "mbedtls/aes.h"
#include "mbedtls/base64.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"

namespace legacy_crypto {
uint64_t power(uint64_t base, uint64_t exponent) {
    uint64_t result = 1;
    base %= prime;
    while (exponent) {
        if (exponent & 1) result = result * base % prime;
        base = base * base % prime;
        exponent >>= 1;
    }
    return result;
}
uint64_t private_value() { return 1000 + esp_random() % 49000; }
bool public_value(const std::string& text, uint64_t& value) {
    if (text.empty() || text.size() > 10) return false;
    value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + (c - '0');
    }
    return value > 1 && value < prime - 1;
}
bool master_key(const std::string& password, Key& key) {
    return mbedtls_sha256(reinterpret_cast<const uint8_t*>(password.data()),
                          password.size(), key.data(), 0) == 0;
}
bool session_key(uint64_t secret, Key& key) {
    // Original ESP32 sketch hashed the little-endian uint64_t, not decimal text.
    uint8_t bytes[8];
    for (unsigned i = 0; i < 8; ++i) bytes[i] = static_cast<uint8_t>(secret >> (8 * i));
    const bool ok = mbedtls_sha256(bytes, sizeof(bytes), key.data(), 0) == 0;
    mbedtls_platform_zeroize(bytes, sizeof(bytes));
    return ok;
}
void clear(Key& key) { mbedtls_platform_zeroize(key.data(), key.size()); }
bool encrypt(const std::string& text, const Key& key, std::string& encoded) {
    encoded.clear();
    if (text.empty() || text.size() > protocol::max_message) return false;
    const size_t size = (text.size() / 16 + 1) * 16;
    std::vector<uint8_t> plain(size, static_cast<uint8_t>(size - text.size()));
    std::copy(text.begin(), text.end(), plain.begin());
    std::vector<uint8_t> packet(16 + size);
    esp_fill_random(packet.data(), 16);
    uint8_t iv[16];
    std::memcpy(iv, packet.data(), 16);
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    int rc = mbedtls_aes_setkey_enc(&aes, key.data(), 256);
    if (!rc) rc = mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, size, iv,
                                      plain.data(), packet.data() + 16);
    mbedtls_aes_free(&aes);
    mbedtls_platform_zeroize(plain.data(), plain.size());
    if (rc) return false;
    std::vector<uint8_t> output((packet.size() + 2) / 3 * 4 + 1);
    size_t written = 0;
    if (mbedtls_base64_encode(output.data(), output.size(), &written,
                              packet.data(), packet.size())) return false;
    encoded.assign(reinterpret_cast<char*>(output.data()), written);
    return true;
}
bool decrypt(const std::string& encoded, const Key& key, std::string& text) {
    text.clear();
    if (encoded.empty() || encoded.size() > 728 || encoded.size() % 4) return false;
    // Reject whitespace and noncanonical alphabet before passing to mbedTLS.
    size_t padding = 0;
    for (char c : encoded) {
        if (c == '=') { if (++padding > 2) return false; }
        else if (padding || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                              (c >= '0' && c <= '9') || c == '+' || c == '/')) return false;
    }
    std::vector<uint8_t> packet(encoded.size());
    size_t size = 0;
    if (mbedtls_base64_decode(packet.data(), packet.size(), &size,
            reinterpret_cast<const uint8_t*>(encoded.data()), encoded.size())) return false;
    if (size < 32 || size > 544 || size % 16) return false;
    std::vector<uint8_t> plain(size - 16);
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    int rc = mbedtls_aes_setkey_dec(&aes, key.data(), 256);
    if (!rc) rc = mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, plain.size(),
                                      packet.data(), packet.data() + 16, plain.data());
    mbedtls_aes_free(&aes);
    const uint8_t pad = plain.back();
    bool valid = !rc && pad >= 1 && pad <= 16;
    if (valid) {
        for (size_t i = plain.size() - pad; i < plain.size(); ++i)
            if (plain[i] != pad) valid = false;
        if (plain.size() - pad > protocol::max_message) valid = false;
    }
    if (valid) {
        text.assign(reinterpret_cast<char*>(plain.data()), plain.size() - pad);
        valid = !text.empty() && text.find('\0') == std::string::npos;
    }
    mbedtls_platform_zeroize(plain.data(), plain.size());
    if (!valid) text.clear();
    return valid;
}
}