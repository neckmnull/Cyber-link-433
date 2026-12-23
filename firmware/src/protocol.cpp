#include "protocol.h"
#include <cstdio>

namespace protocol {
bool valid_id(const std::string& value) {
    if (value.empty() || value.size() > 32) return false;
    for (unsigned char c : value)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    return true;
}
std::string checksum(const std::string& body) {
    unsigned char sum = 0;
    for (unsigned char c : body) sum ^= c;
    char result[3];
    std::snprintf(result, sizeof(result), "%02x", sum);
    return result;
}
bool parse(const std::string& line, Frame& frame) {
    if (line.size() > max_frame) return false;
    for (unsigned char c : line) if (c < 32 || c > 126) return false;
    const auto last = line.rfind('|');
    if (last == std::string::npos || line.substr(last + 1) != checksum(line.substr(0, last))) return false;
    std::vector<std::string> fields;
    size_t start = 0;
    while (start <= last) {
        const auto end = line.find('|', start);
        if (end == std::string::npos || end > last) return false;
        fields.push_back(line.substr(start, end - start));
        if (fields.size() > 4) return false;
        start = end + 1;
    }
    if (fields.size() < 3 || !valid_id(fields[1]) || !valid_id(fields[2])) return false;
    const bool ack = fields[0] == "K";
    if (ack ? fields.size() != 3 : fields.size() != 4) return false;
    if (!ack && fields[0] != "H1" && fields[0] != "H2" && fields[0] != "M") return false;
    if (!ack && fields[3].empty()) return false;
    frame = {fields[0], fields[1], fields[2], ack ? "" : fields[3]};
    return true;
}
std::string html_escape(const std::string& text) {
    std::string out;
    for (char c : text) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out += c;
        }
    }
    return out;
}
std::string json_escape(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 32) {
            char escaped[7];
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", c);
            out += escaped;
        } else out += static_cast<char>(c);
    }
    return out;
}
bool url_decode(const std::string& input, std::string& output) {
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    output.clear();
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == '%') {
            if (i + 2 >= input.size()) return false;
            const int a = hex(input[i + 1]), b = hex(input[i + 2]);
            if (a < 0 || b < 0) return false;
            c = static_cast<char>((a << 4) | b);
            i += 2;
        } else if (c == '+') c = ' ';
        if (c == '\0') return false;
        output += c;
    }
    return true;
}
bool parse_form(const std::string& body, std::map<std::string, std::string>& fields) {
    fields.clear();
    if (body.size() > 4096) return false;
    if (body.empty()) return true;
    std::map<std::string, std::string> parsed;
    size_t start = 0;
    while (start < body.size()) {
        auto end = body.find('&', start);
        if (end == std::string::npos) end = body.size();
        const auto equal = body.find('=', start);
        if (equal == std::string::npos || equal >= end || equal == start) return false;
        std::string key, value;
        if (!url_decode(body.substr(start, equal - start), key) ||
            !url_decode(body.substr(equal + 1, end - equal - 1), value) ||
            key.empty() || key.size() > 32 || parsed.size() >= 8 || !parsed.emplace(key, value).second) return false;
        start = end + 1;
        if (start == body.size()) return false; // trailing ampersand
    }
    fields.swap(parsed);
    return true;
}
}