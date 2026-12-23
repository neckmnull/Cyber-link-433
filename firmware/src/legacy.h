#pragma once
#include <cstdint>
#include <string>

namespace legacy {
// One versioned NVS blob makes a settings update atomic. Never expose password.
struct Settings {
    uint32_t version = 1;
    char ssid[33] = {};
    char password[64] = {};
    int32_t frequency = 2000;
    int32_t duration = 150;
    uint8_t power = 0x44;
    uint8_t mute = 0;
    uint8_t reserved[2] = {};
};
struct Result { int status; const char* message; };
void run();
std::string snapshot_json();
Settings public_settings();
Result send(const std::string& target, const std::string& message);
Result rekey(const std::string& target);
Result save(Settings settings);
Result test_sound();
}