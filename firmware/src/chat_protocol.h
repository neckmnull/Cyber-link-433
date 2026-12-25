#pragma once

#include <cstddef>
#include <string>

// What may be sent as a text, and how often.
namespace chat {

constexpr size_t max_text = 200;
constexpr int max_attempts = 3;

bool valid_utf8(const std::string& text, bool reject_controls = false);
bool valid_text(const std::string& text);
bool pop_utf8_codepoint(std::string& text);

} // namespace chat
