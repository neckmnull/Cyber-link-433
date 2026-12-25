// The world around one powered chip. The test program implements it and loads the firmware image
// as a library; the image calls back here instead of the real hardware.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

#ifdef _WIN32
#define SIM_EXPORT extern "C" __declspec(dllexport)
#else
#define SIM_EXPORT extern "C" __attribute__((visibility("default")))
#endif

struct HttpRequest {
    std::string method, path, body, cookie;
    bool csrf = true;
};

struct HttpReply {
    int status = 0; // 0: the server is not running
    std::string body, set_cookie, raw; // raw: written past the server
    std::map<std::string, std::string> headers;
};

struct EspBoard {
    virtual ~EspBoard() = default;
    virtual int64_t now_us() = 0;
    virtual void spend_us(uint32_t us) = 0; // the processor is busy
    // The only place where the radio task sleeps.
    virtual int uart_read(uint8_t* out, size_t max, uint32_t wait_ms) = 0;
    virtual void uart_write(const uint8_t* data, size_t size) = 0;
    virtual void espnow_send(const uint8_t* data, size_t size) = 0;
    virtual uint32_t random() = 0;
    // Something that would hang or crash the real chip.
    virtual void fault(const std::string& what) = 0;

    std::map<std::string, std::vector<uint8_t>> nvs; // survives a reboot
    std::vector<uint8_t> number;                     // the sector of tools/radio_number.py; empty: never written
    std::vector<uint8_t> card;                       // WORDS.DIC on the microSD card, empty without a card
    unsigned card_reads = 0;
    std::map<std::string, std::vector<uint8_t>> card_files; // what the radio writes to it
    bool flash_place = false;                        // the partition for the talk works; off in the older scenarios
    bool card_refuses = false;                       // full or write-protected: it can only be read
    std::map<std::string, std::vector<uint8_t>> flash_files;

    // Sensors and controls.
    int loop_mv = 1440, latch_mv = 1220, battery_pin_mv = 0;
    float die_c = 25;
    bool cell = true; // the CR2032 is alive
    virtual void arm_latch() { latch_mv = cell ? 1220 : 0; }
    int turns = 0;
    bool ok = false, pair = false;

    // What a person would see and hear.
    std::string shown; // every text of the last frame, as it is drawn
    std::vector<uint16_t> picture; // its pixels, if somebody has made room for them
    unsigned frames = 0;
    bool light = false;
    uint16_t tone = 0;
    bool vibro = false;
    unsigned beeps = 0, buzzes = 0, light_offs = 0;
    std::string console;
    bool ap = false, espnow = false;
    std::string ssid, pass;
};
