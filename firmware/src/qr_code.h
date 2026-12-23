#pragma once

#include <array>
#include <cstdint>
#include <string>

// QR code of one fixed size for the Wi-Fi login: version 4 (33x33), error correction L,
// byte mode, mask 0. It holds up to 78 bytes.
namespace qr {

constexpr int size = 33;
constexpr size_t max_text = 78;
using Matrix = std::array<std::array<bool, size>, size>; // [row][column], true = dark

// False if the text is empty or too long.
bool encode(const std::string& text, Matrix& out);

// "WIFI:T:WPA;S:<ssid>;P:<pass>;;" as phone cameras expect it. The caller allows only letters,
// digits, '-' and '_' in both fields, so nothing has to be escaped.
std::string wifi_login(const std::string& ssid, const std::string& pass);

} // namespace qr
