#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "qr_code.h"

// Pure host-compilable graphical screen renderer for the Waveshare ESP32-C6-LCD-1.47 (172x320).
// Draws only from a State snapshot; makes no UI/security decisions and stores no secrets.
namespace screen {

constexpr int W = 172;
constexpr int H = 320;
constexpr int kBandHeight = 40; // 172 * 40 * 2 = 13,760 bytes (<= 16 KB DMA buffer)

class Canvas {
public:
    uint16_t* px = nullptr;
    int band_y = 0;   // first panel row backed by px
    int band_h = H;   // number of rows in px (kBandHeight on ESP32-C6, H for full-frame tests)
    bool cut = false; // true if any visible pixel fell outside [0..W-1] x [0..H-1]
    std::string* words = nullptr; // for tests: every text that is drawn

    Canvas(uint16_t* buf, int y0 = 0, int h = H) : px(buf), band_y(y0), band_h(h) {}

    void clear(uint16_t c);
    void dot(int x, int y, uint16_t c, int a); // a: 0..32
    void disc(int cx, int cy, int r, uint16_t c, int inner = 0); // eighths of a pixel
    struct Round { int tl, tr, br, bl; };
    void box(int x, int y, int w, int h, Round r, uint16_t c);
    void box(int x, int y, int w, int h, int r, uint16_t c);
};

// Armed and DecoyMode both map to Vault::Open so duress is visually indistinguishable.
enum class Vault : uint8_t { Uninitialized, Locked, Open, Zeroized };
enum class Tone : uint8_t { Info, Good, Warn, Bad };
enum class PairPhase : uint8_t { Idle, Searching, WaitSas, Mitm };
enum class RangePhase : uint8_t { Idle, Switching, Failed };
enum class FindPhase : uint8_t { None, Asking, Found, Silent };
enum class NoteStatus : uint8_t { Rx, Sending, Delivered, Partial, Failed, Unknown };

struct Note {
    std::string text;
    std::string author;    // member name for incoming group messages
    NoteStatus status = NoteStatus::Rx;
    bool mine = false;
    bool open = false;     // transmitted/received without encryption (callsign mode)
    bool group = false;
    uint8_t hops = 0;      // relay count
    uint8_t attempts = 1;  // 1..3 while Sending
    uint8_t got = 0;       // group confirmations received
    uint8_t of = 0;        // group recipients total
    int age_min = 0;       // -1 = "раньше" (from SD), 0 = "сейчас", >0 = minutes

    bool operator==(const Note&) const = default;
};

struct State {
    // Device & telemetry
    std::string name; // of this radio
    bool pod_ok = true;
    std::string pod_name;
    int rssi = 0;          // < 0 when a packet was heard
    bool bat_present = false;
    uint8_t bat_pct = 0;
    bool bat_charging = false;
    bool bat_low = false;

    // Security & vault (entered PIN digits are never exposed here)
    Vault vault = Vault::Uninitialized;
    uint8_t pin_stage = 0;        // 0 = PIN1 / Unlock, 1 = Duress PIN2
    uint8_t pin_entered = 0;      // count of entered digits, 0..4
    char pin_wheel = '0';         // current wheel symbol: '0'..'9' or '<'
    bool pin_same_error = false;
    uint8_t pin_failed = 0;       // wrong attempts so far, 0..4
    bool locked_new_msg = false;  // true only if a message arrived while locked (never a count)
    std::string zeroize_reason;

    // Link, pairing & radio modes
    bool linked = false;
    bool resuming = false;
    PairPhase pair_phase = PairPhase::Idle;
    bool pair_proximity = true;
    uint8_t pair_progress = 0;    // 0..156
    uint16_t pair_left_s = 0;
    std::string sas_code;         // 6 digits when WaitSas
    bool range_far = false;
    RangePhase range_phase = RangePhase::Idle;
    bool range_target_far = false;
    uint8_t range_progress = 0;   // 0..156
    bool silent = false;
    bool wifi_ap = false;

    // Callsign / open air / 1 W
    std::string callsign;         // non-empty = unencrypted amateur mode
    bool power_1w = false;

    // Group (always empty when Locked or Zeroized)
    std::string group_name;
    bool to_group = false;
    std::string invite_group;     // non-empty while awaiting accept/decline

    // People
    std::string nick;             // our own
    std::string friend_name;      // the nick of the other radio, "" if it has told none
    bool dialing = false;         // the number of a radio is being entered
    std::string dialed;
    FindPhase find = FindPhase::None;
    std::string find_number;      // "0017"
    std::string find_nick;
    uint8_t find_hops = 0;
    std::string call_nick;        // non-empty: somebody wants to be friends
    std::string call_number;      // "" if that radio has none

    // SOS
    bool sos_confirming = false;
    uint16_t sos_confirm_left_ms = 0;
    bool sos_active = false;
    uint16_t sos_next_s = 0;
    uint32_t sos_sent = 0;
    bool incoming_sos = false;
    std::string incoming_sos_text;

    // QR overlay
    bool qr_visible = false;
    qr::Matrix qr_matrix{};
    std::string qr_ssid;
    std::string qr_pass;

    // HandheldUi carousel & composer
    int menu_idx = 0;             // a phrase or menu::Item
    std::string hint;             // one button only: what a release would do now

    // Reading one text, page by page
    bool reading = false;
    Note read_note;
    int read_page = 0, read_pages = 1;
    int read_index = 0, read_count = 0; // 1 = the newest
    bool composing = false;
    bool naming = false;          // the text is our own nick
    std::string compose_text;
    int compose_idx = 1;          // 0..50

    // Latest messages (at most 2; always empty when Locked, Zeroized, or Duress without new messages)
    std::vector<Note> notes;
    uint8_t spinner = 0;          // 0..11 while sending

    // Warnings & status banner
    std::string power_warn;       // CR2032 / battery warning
    std::string notice;           // transient/error/status notice
    Tone notice_tone = Tone::Info;

    bool operator==(const State&) const = default;
};

void draw(const State& state, Canvas& canvas);
int pages_of(const std::string& text); // for reading

} // namespace screen
