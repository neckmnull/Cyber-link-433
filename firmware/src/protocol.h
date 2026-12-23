#pragma once
#include <string>
#include <vector>
#include <map>

namespace protocol {
constexpr size_t max_message = 512;
constexpr size_t max_frame = 1024;
struct Frame { std::string type, sender, target, payload; };
bool valid_id(const std::string& value);
std::string checksum(const std::string& body);
bool parse(const std::string& line, Frame& frame);
std::string html_escape(const std::string& text);
std::string json_escape(const std::string& text);
bool url_decode(const std::string& input, std::string& output);
bool parse_form(const std::string& body, std::map<std::string, std::string>& fields);
}