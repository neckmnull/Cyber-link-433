#pragma once
#include <array>
#include <cstdint>
#include <string>

// Compatibility only: small unauthenticated DH and CBC are NOT secure messaging.
namespace legacy_crypto {
using Key = std::array<uint8_t, 32>;
constexpr uint64_t prime = 2147483647;
uint64_t power(uint64_t base, uint64_t exponent);
uint64_t private_value();
bool public_value(const std::string& text, uint64_t& value);
bool master_key(const std::string& password, Key& key);
bool session_key(uint64_t secret, Key& key);
bool encrypt(const std::string& text, const Key& key, std::string& encoded);
bool decrypt(const std::string& encoded, const Key& key, std::string& text);
void clear(Key& key);
}