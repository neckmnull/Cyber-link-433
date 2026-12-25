#include "screen_view.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "menu.h"
#include "people.h"
#include "screen_look.h"

namespace screen {
namespace {

using namespace screen_look;
using std::string;
using Lines = std::vector<string>;

// How much of the pixel with this corner lies inside a circle around zero, 0..32.
int cover(int x, int y, int r) {
    const int x1 = x + 8, y1 = y + 8;
    const int far_x = std::max(std::abs(x), std::abs(x1));
    const int far_y = std::max(std::abs(y), std::abs(y1));
    if (far_x * far_x + far_y * far_y <= r * r) return 32;
    const int near_x = x > 0 ? x : x1 < 0 ? -x1 : 0;
    const int near_y = y > 0 ? y : y1 < 0 ? -y1 : 0;
    if (near_x * near_x + near_y * near_y >= r * r) return 0;
    int n = 0;
    for (int j = 1; j < 8; j += 2)
        for (int i = 1; i < 8; i += 2)
            n += (x + i) * (x + i) + (y + j) * (y + j) < r * r;
    return n * 2;
}

// The font has Russian and plain Latin letters. A letter of another alphabet becomes the nearest of them; the phone
// shows it as it is.
uint32_t plain_letter(uint32_t cp) {
    static constexpr char latin[] = // from U+00C0 to U+017F
        "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    static constexpr char vietnamese[] = // from U+1EA0 to U+1EF9
        "AaAaAaAaAaAaAaAaAaAaAaAaEeEeEeEeEeEeEeEeIiIiOoOoOoOoOoOoOoOoOoOoOoOoUuUuUuUuUuUuUuYyYyYyYy";
    static constexpr struct { uint16_t from, to; } others[] = {
        {0x402, 0x414}, {0x403, 0x413}, {0x404, 0x415}, {0x405, 'S'}, {0x406, 'I'}, {0x407, 'I'}, {0x408, 'J'}, {0x409, 0x41B}, {0x40A, 0x41D},
        {0x40B, 0x427}, {0x40C, 0x41A}, {0x40E, 0x423}, {0x40F, 0x426}, {0x452, 0x434}, {0x453, 0x433}, {0x454, 0x435}, {0x455, 's'}, {0x456, 'i'},
        {0x457, 'i'}, {0x458, 'j'}, {0x459, 0x43B}, {0x45A, 0x43D}, {0x45B, 0x447}, {0x45C, 0x43A}, {0x45E, 0x443}, {0x45F, 0x446},
        {0x490, 0x413}, {0x491, 0x433}, {0x492, 0x413}, {0x493, 0x433}, {0x496, 0x416}, {0x497, 0x436}, {0x49A, 0x41A}, {0x49B, 0x43A},
        {0x4A2, 0x41D}, {0x4A3, 0x43D}, {0x4AE, 0x423}, {0x4AF, 0x443}, {0x4B0, 0x423}, {0x4B1, 0x443}, {0x4B2, 0x425}, {0x4B3, 0x445},
        {0x4B6, 0x427}, {0x4B7, 0x447}, {0x4BA, 'h'}, {0x4BB, 'h'}, {0x4D8, 0x42D}, {0x4D9, 0x44D}, {0x4E2, 0x418}, {0x4E3, 0x438},
        {0x4E8, 0x41E}, {0x4E9, 0x43E}, {0x4EE, 0x423}, {0x4EF, 0x443}, {0x2018, '\''}, {0x2019, '\''}, {0x201C, '"'}, {0x201D, '"'}, {0x201E, '"'}};
    if (cp >= 0xC0 && cp < 0x180) return static_cast<uint8_t>(latin[cp - 0xC0]);
    if (cp >= 0x1EA0 && cp < 0x1EFA) return static_cast<uint8_t>(vietnamese[cp - 0x1EA0]);
    for (const auto& o : others)
        if (o.from == cp) return o.to;
    return cp;
}

template <class Each>
void each_glyph(const string& s, Each one) {
    for (size_t i = 0; i < s.size();) {
        const uint8_t b = static_cast<uint8_t>(s[i]);
        const size_t n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
        uint32_t cp = n == 1 ? b : b & (0x7F >> n);
        for (size_t k = 1; k < n && i + k < s.size(); ++k)
            cp = (cp << 6) | (static_cast<uint8_t>(s[i + k]) & 0x3F);
        cp = plain_letter(cp);
        int at = '?' - 32;
        if (cp >= 32 && cp < 127) at = static_cast<int>(cp) - 32;
        else if (cp >= 0x410 && cp < 0x450) at = 95 + static_cast<int>(cp) - 0x410;
        else {
            for (int k = 0; k < letters - 159; ++k)
                if (odd_letters[k] == cp) at = 159 + k;
        }
        one(at, i, n);
        i += n;
    }
}

int text_width(Font f, const string& s, int extra = 0) {
    int w = 0;
    each_glyph(s, [&](int g, size_t, size_t) { w += glyphs[f * letters + g].advance + extra; });
    return w;
}

int utf8_length(const string& s) {
    int n = 0;
    each_glyph(s, [&](int, size_t, size_t) { ++n; });
    return n;
}

void draw_mask(Canvas& c, const Mask& m, int x, int y, uint16_t col) {
    static constexpr uint8_t parts[2][16] = {
        {0, 2, 4, 6, 9, 11, 13, 15, 17, 19, 21, 23, 26, 28, 30, 32},
        {0, 1, 2, 4, 5, 7, 9, 11, 13, 16, 18, 21, 24, 26, 29, 32}
    };
    const uint8_t* part = parts[((col >> 5) & 63) < 24];
    const int step = (m.w + 1) / 2;
    const int y0 = y + m.y;
    const int y1 = y0 + m.h;
    int j_begin = 0, j_end = m.h;
    if (y0 >= 0 && y1 <= H) {
        if (y1 <= c.band_y || y0 >= c.band_y + c.band_h) return;
        j_begin = std::max(0, c.band_y - y0);
        j_end = std::min<int>(m.h, c.band_y + c.band_h - y0);
    }
    for (int j = j_begin; j < j_end; ++j)
        for (int i = 0; i < m.w; ++i) {
            const uint8_t two = shades[m.at + j * step + i / 2];
            if (const int a = part[(i & 1) ? (two & 15) : (two >> 4)])
                c.dot(x + m.x + i, y0 + j, col, a);
        }
}

void draw_icon(Canvas& c, Icon i, int x, int y, uint16_t col) {
    if (i != i_none) draw_mask(c, icons[i], x, y, col);
}

void draw_mark(Canvas& c, Icon i, int cx, int cy, uint16_t col) {
    if (i == i_none) return;
    const Mask& m = icons[i];
    if (i == i_sos22 || i == i_sos39) draw_mask(c, m, cx - m.w / 2 - m.x, cy - m.h / 2 - m.y, col);
    else draw_icon(c, i, cx - m.advance / 2, cy - m.advance / 2, col);
}

int draw_text(Canvas& c, Font f, int x64, int base, const string& s, uint16_t col, int extra = 0) {
    if (c.words) *c.words += s + " ";
    each_glyph(s, [&](int g, size_t, size_t) {
        const Mask& m = glyphs[f * letters + g];
        if (m.w) draw_mask(c, m, (x64 + 32) >> 6, base, col);
        x64 += m.advance + extra;
    });
    return x64;
}

void draw_left(Canvas& c, Font f, int x, int base, const string& s, uint16_t col, int extra = 0) {
    draw_text(c, f, x * 64, base, s, col, extra);
}

void draw_right(Canvas& c, Font f, int x, int base, const string& s, uint16_t col, int extra = 0) {
    draw_text(c, f, x * 64 - text_width(f, s, extra), base, s, col, extra);
}

void draw_centre(Canvas& c, Font f, int x, int base, const string& s, uint16_t col, int extra = 0) {
    draw_text(c, f, x * 64 - text_width(f, s, extra) / 2, base, s, col, extra);
}

// Truncates UTF-8 text to fit max_px with an ellipsis.
string fit(Font f, const string& s, int max_px, int extra = 0) {
    if (max_px <= 0) return "";
    const int limit = max_px * 64;
    if (text_width(f, s, extra) <= limit) return s;
    const int ell = text_width(f, "…", extra);
    if (ell > limit) return "";
    size_t best = 0;
    int w = 0;
    bool overflow = false;
    each_glyph(s, [&](int g, size_t from, size_t n) {
        if (overflow) return;
        const int a = glyphs[f * letters + g].advance + extra;
        if (w + a + ell <= limit) {
            w += a;
            best = from + n;
        } else {
            overflow = true;
        }
    });
    while (best > 0 && s[best - 1] == ' ') --best;
    return s.substr(0, best) + "…";
}

// Whole words while they fit, otherwise letters. `even`: lines of about the same length.
Lines wrap(Font f, const string& s, int limit, bool even = false) {
    Lines lines{""};
    int at = 0;
    const int most = limit * 64;
    for (size_t i = 0; i < s.size();) {
        const size_t end = std::min(s.find(' ', i), s.size());
        const string word = s.substr(i, end - i);
        const int w = text_width(f, word);
        const int space = lines.back().empty() ? 0 : text_width(f, " ");
        if (at + space + w <= most) {
            if (space) lines.back() += ' ';
            lines.back() += word;
            at += space + w;
        } else {
            if (!lines.back().empty()) lines.emplace_back(), at = 0;
            each_glyph(word, [&](int g, size_t from, size_t n) {
                const int a = glyphs[f * letters + g].advance;
                if (at + a > most && !lines.back().empty()) lines.emplace_back(), at = 0;
                lines.back().append(word, from, n);
                at += a;
            });
        }
        i = end + 1;
    }
    if (even && lines.size() > 1) {
        int max_word_px = 0;
        for (size_t i = 0; i < s.size();) {
            const size_t end = std::min(s.find(' ', i), s.size());
            max_word_px = std::max(max_word_px, (text_width(f, s.substr(i, end - i)) + 63) / 64);
            i = end + 1;
        }
        const int floor_px = std::max(limit / 3, max_word_px);
        for (int less = limit - 4; less >= floor_px; less -= 4) {
            Lines tighter = wrap(f, s, less);
            if (tighter.size() != lines.size()) break;
            lines = std::move(tighter);
        }
    }
    return lines;
}

Lines wrap_fit(Font f, const string& s, int limit, size_t max_lines, bool even = false) {
    Lines lines = wrap(f, s, limit, even);
    if (lines.size() <= max_lines) return lines;
    lines.resize(max_lines);
    string& last = lines.back();
    const int most = limit * 64;
    const int ell = text_width(f, "…");
    while (!last.empty() && text_width(f, last) + ell > most) {
        while (last.size() > 1 && (static_cast<uint8_t>(last.back()) & 0xC0) == 0x80) last.pop_back();
        last.pop_back();
    }
    while (!last.empty() && last.back() == ' ') last.pop_back();
    last += "…";
    return lines;
}

Lines split_lines(const string& s) {
    Lines all;
    for (size_t i = 0; i <= s.size();) {
        const size_t end = std::min(s.find('\n', i), s.size());
        all.push_back(s.substr(i, end - i));
        i = end + 1;
    }
    return all;
}

string of(size_t a, size_t b) { return std::to_string(a) + " / " + std::to_string(b); }

string zeroize_message(const string& reason) {
    if (reason == "PIN_LOCKOUT") return "Пять ошибок PIN.\nПерезагрузите\nрацию.";
    const auto begins = [&](const char* name) { return reason.rfind(name, 0) == 0; }; // names from tamper_guard.cpp
    if (begins("COLD_WIRE_CUT") || begins("MESH_"))
        return "Корпус вскрыт.\nПерезагрузите\nрацию.";
    if (begins("CR2032") || begins("LATCH_"))
        return "Сбой датчика.\nПерезагрузите\nрацию.";
    if (begins("PANIC_BUTTON")) return "Нажата тревога.\nПерезагрузите\nрацию.";
    if (reason == "BATTERIES_EMPTY") return "Сели батареи.\nПерезагрузите\nрацию.";
    if (reason == "WEB_ZEROIZE" || reason == "CONSOLE_PANIC")
        return "Сброс по команде.\nПерезагрузите\nрацию.";
    if (reason.empty()) return "Ключи удалены.\nПерезагрузите\nрацию.";
    return fit(p, reason, 152) + "\nПерезагрузите\nрацию.";
}

constexpr int read_lines = 7, read_width = 150;

struct Renderer {
    const State& s;
    Canvas& c;
    const Theme* t = &theme;

    void render() {
        c.clear(t->surface);
        if (s.vault == Vault::Zeroized) draw_erased();
        else if (s.qr_visible) draw_qr();
        else if (s.sos_confirming) draw_sos_confirm();
        else if (s.incoming_sos) draw_incoming_sos();
        else if (s.vault == Vault::Uninitialized) draw_new_pin();
        else if (s.vault == Vault::Locked) draw_lock();
        else if (s.pair_phase == PairPhase::WaitSas) draw_sas();
        else if (!s.invite_group.empty()) draw_group_invite();
        else if (!s.call_nick.empty()) draw_call();
        else if (s.dialing) draw_dial();
        else if (s.composing) draw_compose();
        else if (s.reading) draw_read();
        else if (s.pair_phase == PairPhase::Mitm) draw_mitm();
        else if (s.pair_phase == PairPhase::Searching) draw_search();
        else if (s.find != FindPhase::None) draw_find();
        else if (s.range_phase == RangePhase::Switching) draw_switching();
        else if (s.sos_active && s.menu_idx == menu::Sos) draw_sos_beacon();
        else if (s.menu_idx >= menu::PairNear && s.menu_idx <= menu::Sos) draw_menu();
        else draw_chat();
        if (!s.hint.empty()) {
            c.box(0, 268, W, H - 268, 0, t->surface);
            draw_pill_button(i_none, s.hint);
        }
        draw_telemetry();
    }

    void draw_telemetry() {
        const bool heard = s.pod_ok && s.rssi < 0;
        const bool lost = !s.pod_ok;
        if (heard) {
            const int bars = 1 + (s.rssi >= -105) + (s.rssi >= -95) + (s.rssi >= -80);
            for (int i = 0; i < 4; ++i)
                c.box(11 + i * 5, 15 - i * 3, 3, 5 + i * 3, 1, i < bars ? t->primary : t->outlineVariant);
        } else {
            draw_icon(c, i_sensors_off_17, 11, 5, lost ? t->error : t->onSurfaceVariant);
        }
        const string rssi_text = heard ? ("−" + std::to_string(-s.rssi) + " dBm") : "— dBm";
        draw_left(c, tele, heard ? 34 : 33, 18, rssi_text, lost ? t->error : t->onSurfaceVariant);

        const bool low = s.bat_present && (s.bat_low || s.bat_pct <= 15);
        const uint16_t ink = low ? t->error : (s.bat_present && s.bat_charging) ? t->primary : t->onSurfaceVariant;
        const string bat_text = !s.bat_present
            ? "USB"
            : (s.bat_charging ? "+" : "") + std::to_string(s.bat_pct) + "%";
        draw_right(c, tele, 134, 18, bat_text, ink);
        c.box(139, 7, 22, 12, 3, ink);
        c.box(140, 8, 20, 10, 2, t->surface);
        c.box(162, 10, 2, 6, 1, ink);
        if (s.bat_present) {
            const int fill = std::max(1, 16 * static_cast<int>(std::min<uint8_t>(s.bat_pct, 100)) / 100);
            c.box(142, 10, fill, 6, 1, low ? t->error : t->primary);
        }
        c.box(6, 25, 160, 1, 0, t->outlineVariant);
    }

    void draw_header(Icon i, const string& title_text, const string& pager = "", bool bad = false, bool icon_bad = false) {
        draw_icon(c, i, 9, 29, icon_bad ? t->error : t->primary);
        const string shown_pager = pager.empty() ? "" : fit(info, pager, 68);
        const int pager_px = shown_pager.empty() ? 0 : (text_width(info, shown_pager) + 63) / 64 + 6;
        const int title_max = std::max(24, 163 - 37 - pager_px);
        draw_left(c, title, 37, 46, fit(title, title_text, title_max), t->onSurface);
        if (!shown_pager.empty())
            draw_right(c, info, 163, 45, shown_pager, bad ? t->error : t->onSurfaceVariant);
    }

    void draw_alarm(const string& label) {
        c.box(6, 29, 160, 85, 22, t->critical);
        draw_text(c, sos, 87 * 64 - text_width(sos, "SOS") / 2, 75, "SOS", 0xFFFF);
        draw_centre(c, alert, 86, 104, fit(alert, label, 148), 0xFFFF);
    }

    void draw_foot(const string& label, const string& key = "OK") {
        const string shown_key = key.empty() ? "" : fit(key14, key, 72);
        const int kw = shown_key.empty() ? 0 : text_width(key14, shown_key) + 12 * 64;
        const int max_label_px = std::max(20, 158 - (kw ? (kw + 5 * 64 + 63) / 64 : 0));
        const string shown_label = fit(cap, label, max_label_px);
        const int w = kw + (kw ? 5 * 64 : 0) + text_width(cap, shown_label);
        const int x = W * 32 - w / 2;
        if (kw) {
            const int left = (x + 32) >> 6, wide = (kw + 32) >> 6;
            c.box(left, 291, wide, 20, 10, t->primary);
            c.box(left + 1, 292, wide - 2, 18, 9, t->surface);
            draw_text(c, key14, x + 6 * 64, 306, shown_key, t->primary);
        }
        draw_text(c, cap, x + (kw ? kw + 5 * 64 : 0), 306, shown_label, t->onSurfaceVariant);
    }

    void draw_pill_button(Icon icon, const string& label, bool alarm = false, bool arrows = false) {
        const uint16_t back = alarm ? t->error : t->primary;
        const uint16_t ink = alarm ? t->onError : t->onPrimary;
        c.box(6, 271, 160, 43, 21, back);
        const bool draw_arrows = arrows && text_width(action, label) <= 116 * 64;
        int inner_w = 148;
        if (draw_arrows) {
            draw_icon(c, i_chevron_left_22, 8, 281, ink);
            draw_icon(c, i_chevron_right_22, 142, 281, ink);
            inner_w = 116;
        }
        const bool show_icon = icon != i_none && text_width(action, label) + 26 * 64 <= inner_w * 64;
        const int iw = show_icon ? 25 * 64 : 0;
        const string shown = fit(action, label, inner_w - (show_icon ? 25 : 0));
        const int tw = text_width(action, shown);
        const int at = 86 * 64 - (tw + iw) / 2;
        if (show_icon) draw_mark(c, icon, ((at + 32) >> 6) + 10, 292, ink);
        draw_text(c, action, at + iw, 298, shown, ink);
    }

    void draw_action_pair(Icon i1, const string& t1, const string& k1,
                          Icon i2, const string& t2, const string& k2) {
        // Two stacked pills at y=234..311 matching screens.png SAS view.
        const int y1 = 234, y2 = 274, h = 37;
        c.box(6, y1, 160, h, 18, t->primary);
        draw_mark(c, i1, 24, y1 + h / 2, t->onPrimary);
        draw_left(c, action, 40, y1 + 24, fit(action, t1, 82), t->onPrimary);
        draw_right(c, info, 155, y1 + 23, k1, t->onPrimary);

        c.box(6, y2, 160, h, 18, t->surfaceContainerHigh);
        draw_mark(c, i2, 24, y2 + h / 2, t->onSurfaceVariant);
        draw_left(c, action, 40, y2 + 24, fit(action, t2, 74), t->onSurface);
        draw_right(c, info, 155, y2 + 23, k2, t->onSurfaceVariant);
    }

    int draw_banner_pill(int y, const string& text, uint16_t back, uint16_t ink, bool bold) {
        const Font f1 = bold ? statusBad : status;
        if (text_width(f1, text) <= 150 * 64) {
            c.box(6, y, 160, 19, 9, back);
            draw_centre(c, f1, 86, y + 14, text, ink);
            return y + 22;
        }
        if (text_width(tele, text) <= 152 * 64) {
            c.box(6, y, 160, 19, 9, back);
            draw_centre(c, tele, 86, y + 14, text, ink);
            return y + 22;
        }
        const Lines wl = wrap_fit(tele, text, 150, 2);
        const int h = wl.size() > 1 ? 33 : 19;
        c.box(6, y, 160, h, 9, back);
        for (size_t i = 0; i < wl.size(); ++i)
            draw_centre(c, tele, 86, y + 14 + static_cast<int>(i) * 14, wl[i], ink);
        return y + h + 3;
    }

    // Draws top status/warning pills below header and returns the new content top Y.
    int draw_banners(bool allow_notice, bool show_pod_warn) {
        int y = 55;
        const bool open = !s.callsign.empty() || s.power_1w;
        if (open) {
            string text;
            if (!s.callsign.empty()) {
                text = s.callsign + (s.power_1w ? " 1Вт ОТКРЫТО" : " ОТКРЫТО");
            } else {
                text = "1 Вт";
            }
            y = draw_banner_pill(y, text, t->errorContainer, t->onErrorContainer, true);
        }
        if (s.sos_active) {
            const string text = "SOS · Маяк (" + std::to_string(s.sos_sent) + ")";
            y = draw_banner_pill(y, text, t->critical, 0xFFFF, true);
        }
        if (allow_notice) {
            string msg;
            Tone tone = Tone::Info;
            if (show_pod_warn && !s.pod_ok) {
                msg = "Радиомодуль не отвечает";
                tone = Tone::Bad;
            } else if (!s.power_warn.empty()) {
                msg = s.power_warn;
                tone = Tone::Warn;
            } else if (!s.notice.empty()) {
                msg = s.notice;
                tone = s.notice_tone;
            }
            if (!msg.empty() && y <= 82) {
                const bool bad = tone == Tone::Bad || tone == Tone::Warn;
                y = draw_banner_pill(y, msg,
                                     bad ? t->errorContainer : t->primaryContainer,
                                     bad ? t->onErrorContainer : t->onPrimaryContainer, bad);
            }
        }
        return y;
    }

    // ---- centered panel helper (matches screen.h geometry)
    enum What : uint8_t { Stamp, BadStamp, SmallStamp, Head, Say, Bad, Meter, BadMeter, Pins, Dial, Digits, Count };
    struct Part {
        What what;
        string text;
        Icon icon = i_none;
        int value = 0;
    };

    static float part_height(const Part& part) {
        const auto n = static_cast<float>(1 + std::count(part.text.begin(), part.text.end(), '\n'));
        switch (part.what) {
        case Stamp: case BadStamp: return 62;
        case SmallStamp: return 46;
        case Head: return 25.44f * n;
        case Say: case Bad: return 19.9f * n;
        case Meter: case BadMeter: return 8;
        case Pins: return 40;
        case Dial: return 74;
        case Digits: return 128;
        case Count: return 46.4f;
        }
        return 20;
    }

    void draw_panel(float top, float bottom, const std::vector<Part>& parts, float gap = 6) {
        float raw = 0;
        for (const Part& part : parts) raw += part_height(part);
        if (parts.size() > 1 && raw + gap * static_cast<float>(parts.size() - 1) > bottom - top) {
            gap = std::max(2.0f, (bottom - top - raw) / static_cast<float>(parts.size() - 1));
        }
        const float sum = raw + gap * static_cast<float>(parts.size() > 1 ? parts.size() - 1 : 0);
        float y = std::max(top, (top + bottom - sum) / 2);
        for (const Part& part : parts) {
            const int a = static_cast<int>(std::lround(y));
            switch (part.what) {
            case Stamp: case BadStamp: case SmallStamp: {
                const int r = part.what == SmallStamp ? 23 : 31;
                c.disc(86 * 8, (a + r) * 8, r * 8, part.what == Stamp ? t->primaryContainer : t->errorContainer);
                draw_icon(c, part.icon, 69, a + r - 17, part.what == Stamp ? t->onPrimaryContainer : t->onErrorContainer);
                break;
            }
            case Head: case Say: case Bad: {
                float line = y;
                const Font f = part.what == Head ? h2 : p;
                const uint16_t col = part.what == Head ? t->onSurface
                                   : part.what == Say ? t->onSurfaceVariant : t->error;
                for (const string& line_s : split_lines(part.text)) {
                    draw_centre(c, f, 86, static_cast<int>(std::lround(line + (part.what == Head ? 20 : 15))),
                                fit(f, line_s, 156), col);
                    line += part.what == Head ? 25.44f : 19.9f;
                }
                break;
            }
            case Meter: case BadMeter: {
                c.box(8, a, 156, 8, 4, t->surfaceContainerHighest);
                const int v = std::min(std::max(part.value, 0), 156);
                if (v > 1) c.box(8, a, v, 8, 4, part.what == Meter ? t->primary : t->error);
                break;
            }
            case Pins: {
                // Count only: entered digits are never shown or stored here.
                const int have = static_cast<int>(std::min<uint8_t>(s.pin_entered, 4));
                for (int i = 0; i < 4; ++i) {
                    const int x = (44 + i * 28) * 8, m = (a + 20) * 8;
                    c.disc(x, m, 68, i <= have ? t->primary : t->surfaceContainerHighest, i == have ? 52 : 0);
                }
                break;
            }
            case Dial: {
                int idx = 0;
                for (int k = 0; k < menu::pin_wheel_count; ++k)
                    if (menu::pin_wheel[k] == s.pin_wheel) idx = k;
                const int xs[] = {18, 44, 0, 128, 153};
                for (int i = 0; i < 5; ++i) {
                    if (i == 2) continue;
                    const char sym = menu::pin_wheel[(idx + i - 2 + menu::pin_wheel_count) % menu::pin_wheel_count];
                    if (sym == '<') draw_mark(c, i_arrow_back_22, xs[i], a + 37, t->onSurfaceVariant);
                    else draw_centre(c, dial, xs[i], a + 46, string(1, sym), t->onSurfaceVariant);
                }
                c.box(59, a + 2, 55, 70, 26, t->primary);
                if (s.pin_wheel == '<') draw_mark(c, i_arrow_back_22, 86, a + 37, t->onPrimary);
                else draw_centre(c, dialOn, 86, a + 56, string(1, s.pin_wheel), t->onPrimary);
                break;
            }
            case Digits: {
                c.box(8, a + 3, 156, 122, 20, t->surfaceContainerHigh);
                const size_t dash = std::min(s.sas_code.find('-'), s.sas_code.size()); // "123-456"
                const string top3 = s.sas_code.substr(0, dash);
                const string bot3 = dash < s.sas_code.size() ? s.sas_code.substr(dash + 1) : "";
                draw_text(c, digits, 88 * 64 - text_width(digits, top3) / 2, a + 55, top3, t->primary);
                draw_text(c, digits, 88 * 64 - text_width(digits, bot3) / 2, a + 109, bot3, t->primary);
                break;
            }
            case Count:
                draw_centre(c, count, 86, a + 38, fit(count, part.text, 156), t->onSurface);
                break;
            }
            y += part_height(part) + gap;
        }
    }

    // ---- chat bubbles
    struct Bubble {
        const Note* note = nullptr;
        Font font = hero18;
        Lines lines;
        string header_author;
        string status_line;
        float line_h = 0;
        float height = 0;
        int width = 0;
        bool small = false;
    };

    static string note_status_text(const Note& n) {
        string out;
        if (n.open) out = "ОТКРЫТО · ";
        if (n.mine) {
            switch (n.status) {
            case NoteStatus::Sending:
                if (n.group && n.got > 0)
                    out += std::to_string(n.got) + " из " + std::to_string(n.of);
                else
                    out += (n.open ? "" : "Передача ") + std::to_string(std::max<uint8_t>(n.attempts, 1)) + "/3";
                break;
            case NoteStatus::Delivered:
                if (n.group && n.of > 0)
                    out += (n.open ? "" : "Дошло ") + std::to_string(n.of) + " из " + std::to_string(n.of);
                else if (n.hops > 0)
                    out += (n.open ? "ч/з " : "Дошло через ") + std::to_string(n.hops);
                else
                    return n.open ? "ОТКРЫТО" : "Доставлено";
                break;
            case NoteStatus::Partial:
                out += (n.open ? "" : "Дошло ") + std::to_string(n.got) + " из " + std::to_string(n.of);
                break;
            case NoteStatus::Failed:
                out += "Нет ответа";
                break;
            case NoteStatus::Unknown:
                out += n.open ? "Неизв." : "Статус неизвестен";
                break;
            case NoteStatus::Rx:
                break;
            }
            return out;
        }
        if (n.age_min < 0) out += "раньше";
        else if (n.age_min == 0) out += "сейчас";
        else if (n.age_min < 60) out += std::to_string(n.age_min) + " мин";
        else out += std::to_string(n.age_min / 60) + " ч";
        if (n.hops > 0) out += " · ч/з " + std::to_string(n.hops);
        return out;
    }

    static bool note_is_bad(const Note& n) {
        return n.mine && (n.status == NoteStatus::Failed || n.status == NoteStatus::Partial);
    }

    static int note_icon_size(const Note& n) {
        if (!n.mine || n.status == NoteStatus::Sending || n.status == NoteStatus::Unknown) return 17;
        if (note_is_bad(n)) return 18;
        return 19;
    }

    Bubble measure_bubble(const Note& n, Font f, bool small) const {
        Bubble b;
        b.note = &n;
        b.font = f;
        b.small = small;
        b.lines = wrap(f, n.text, 138, true);
        if (!n.mine && !n.author.empty()) b.header_author = fit(info, n.author, 138);
        else if (n.mine && n.group && !s.to_group && !s.group_name.empty()) b.header_author = fit(info, s.group_name, 138);
        const int icon_sz = note_icon_size(n);
        const Font sf = note_is_bad(n) ? statusBad : status;
        b.status_line = fit(sf, note_status_text(n), 138 - icon_sz - 4);
        b.line_h = small ? 21.0f : sizes[f] * 1.075f;
        const int author_h = b.header_author.empty() ? 0 : 18;
        const int st_h = std::max(18, icon_sz);
        b.height = static_cast<float>(author_h) + b.line_h * static_cast<float>(b.lines.size()) +
                   static_cast<float>(st_h + (small ? 17 : 22));
        int w = text_width(sf, b.status_line) + (icon_sz + 4) * 64;
        if (!b.header_author.empty()) w = std::max(w, text_width(info, b.header_author));
        for (const string& line_s : b.lines) w = std::max(w, text_width(f, line_s));
        b.width = std::min((w + 63) / 64 + 22, 160);
        return b;
    }

    void draw_bubble(const Bubble& b, float y) {
        const Note& n = *b.note;
        const int x = n.mine ? 166 - b.width : 6;
        const int a = static_cast<int>(std::lround(y));
        const int h = static_cast<int>(std::lround(y + b.height)) - a;
        const bool bad = note_is_bad(n);
        const bool plain = !n.mine || bad;
        const uint16_t ink = plain ? t->onSurface : t->onPrimaryContainer;
        c.box(x, a, b.width, h,
              n.mine ? Canvas::Round{18, 18, 5, 18} : Canvas::Round{18, 18, 18, 5},
              plain ? t->surfaceContainerHigh : t->primaryContainer);
        float text_y = y;
        if (!b.header_author.empty()) {
            draw_left(c, info, x + 11, static_cast<int>(std::lround(y + 18)),
                      b.header_author, n.mine ? ink : t->primary);
            text_y += 18;
        }
        const float first_base = b.small ? 23.0f : 9.0f + b.line_h / 2 + sizes[b.font] * 0.315f;
        for (size_t i = 0; i < b.lines.size(); ++i) {
            draw_left(c, b.font, x + 11,
                      static_cast<int>(std::lround(text_y + first_base + b.line_h * static_cast<float>(i))),
                      b.lines[i], ink);
        }
        const int icon_sz = note_icon_size(n), high = std::max(18, icon_sz);
        const float at = y + b.height - static_cast<float>(high + (b.small ? 7 : 8));
        const Font sf = bad ? statusBad : status;
        const uint16_t pale = bad ? t->error : n.mine ? ink : t->onSurfaceVariant;
        const int tx = n.mine ? (x + b.width - 11) * 64 - text_width(sf, b.status_line)
                              : (x + 11 + icon_sz + 4) * 64;
        Icon ic = i_south_west_17;
        if (n.mine) {
            if (bad) ic = i_error_outline_18;
            else if (n.status == NoteStatus::Delivered) ic = i_done_all_19;
            else if (n.status == NoteStatus::Sending) {
                const uint8_t frame = s.spinner % 12;
                ic = frame ? static_cast<Icon>(i_sync1_17 + frame - 1) : i_sync_17;
            } else ic = i_sync_17;
        }
        draw_icon(c, ic, ((tx + 32) >> 6) - icon_sz - 4,
                  static_cast<int>(std::lround(at + static_cast<float>(high - icon_sz) / 2)), pale);
        draw_text(c, sf, tx, static_cast<int>(std::lround(at + static_cast<float>(high) / 2 + 4)),
                  b.status_line, pale);
    }

    void draw_feed(float top, float bottom, const Note* before, const Note& now) {
        const float room = std::max(56.0f, bottom - top - 8);
        const auto fits_word = [&](Font f) {
            for (size_t i = 0; i < now.text.size();) {
                const size_t end = std::min(now.text.find(' ', i), now.text.size());
                if (text_width(f, now.text.substr(i, end - i)) > 132 * 64) return false;
                i = end + 1;
            }
            return true;
        };
        static constexpr Font kHeroes[] = {hero18, hero20, hero22, hero24, hero26};
        int idx = 4;
        while (idx > 0 && !fits_word(kHeroes[idx])) --idx;
        Bubble b = measure_bubble(now, kHeroes[idx], false);
        Bubble old{};
        if (before) old = measure_bubble(*before, draft, true);
        if (before && old.height + 7 + b.height > room) before = nullptr;
        while (b.height > room && idx > 0) b = measure_bubble(now, kHeroes[--idx], false);
        Note shorter = now;
        while (b.height > room && !shorter.text.empty()) {
            size_t cut = shorter.text.size();
            for (int k = 0; k < 6 && cut; ++k)
                while (cut && (static_cast<uint8_t>(shorter.text[--cut]) & 0xC0) == 0x80) {}
            shorter.text.resize(cut);
            Note shown = shorter;
            shown.text += "…";
            b = measure_bubble(shown, hero18, false);
        }
        b.note = &now;
        float y = top + 4 + std::max(0.0f, (room - b.height - (before ? old.height + 7 : 0)) / 2);
        if (before) {
            draw_bubble(old, y);
            y += old.height + 7;
        }
        draw_bubble(b, y);
    }

    // ---- individual views
    void draw_erased() {
        draw_header(i_lock_23, "Сброс", s.name, false, true);
        draw_panel(59, 284, {
            {BadStamp, "", i_key_35},
            {Head, "Ключи\nстёрты"},
            {Say, zeroize_message(s.zeroize_reason)}
        });
        draw_foot("Нужна перезагрузка", "");
    }

    void draw_qr() {
        draw_header(i_wifi_23, "Телефон", s.name);
        // 33x33 QR at 4px/module = 132px, centered inside 160x160 white square (14px = 3.5-module quiet zone).
        constexpr int box_x = 6, box_y = 56, box_s = 160, mod = 4;
        constexpr int qr_x = box_x + (box_s - qr::size * mod) / 2;
        constexpr int qr_y = box_y + (box_s - qr::size * mod) / 2;
        c.box(box_x, box_y, box_s, box_s, 10, 0xFFFF);
        for (int r = 0; r < qr::size; ++r) {
            for (int col = 0; col < qr::size; ++col) {
                if (s.qr_matrix[r][col])
                    c.box(qr_x + col * mod, qr_y + r * mod, mod, mod, 0, 0x0000);
            }
        }
        const Font sf = text_width(p, s.qr_ssid) <= 160 * 64 ? p : tele;
        draw_centre(c, sf, 86, 234, fit(sf, s.qr_ssid, 160), t->onSurface);
        if (text_width(p, s.qr_pass) <= 160 * 64) {
            draw_centre(c, p, 86, 254, s.qr_pass, t->onSurfaceVariant);
        } else if (text_width(tele, s.qr_pass) <= 160 * 64) {
            draw_centre(c, tele, 86, 253, s.qr_pass, t->onSurfaceVariant);
        } else {
            // Split long passwords across two lines so every character stays readable.
            const size_t half = s.qr_pass.size() / 2;
            draw_centre(c, tele, 86, 250, fit(tele, s.qr_pass.substr(0, half), 160), t->onSurfaceVariant);
            draw_centre(c, tele, 86, 266, fit(tele, s.qr_pass.substr(half), 160), t->onSurfaceVariant);
        }
        draw_centre(c, info, 86, 283, "192.168.4.1", t->primary);
        draw_foot("Скрыть", "Любая");
    }

    void draw_sos_confirm() {
        draw_alarm("Включить маяк?");
        const int left_s = std::max(1, (static_cast<int>(s.sos_confirm_left_ms) + 999) / 1000);
        const int bar = static_cast<int>(std::min<uint32_t>(s.sos_confirm_left_ms, 5000)) * 156 / 5000;
        draw_panel(118, 284, {
            {Head, "Открытый\nэфир"},
            {Say, "Сигнал доступен\nвсем рядом."},
            {BadMeter, "", i_none, bar},
            {Say, "Отмена через " + std::to_string(left_s) + " с"}
        });
        draw_foot("Включить", "Долг. OK");
    }

    void draw_sos_beacon() {
        draw_alarm("Маяк включён");
        const int next_s = static_cast<int>(std::min<uint16_t>(s.sos_next_s, 30));
        draw_panel(118, 284, {
            {Count, std::to_string(next_s) + " с"},
            {Say, "До повтора"},
            {BadMeter, "", i_none, next_s * 156 / 30},
            {Say, "Передач · " + std::to_string(s.sos_sent)}
        });
        draw_foot("Стоп", "Долг. OK");
    }

    void draw_incoming_sos() {
        draw_alarm("Входящий");
        const Lines lines = wrap_fit(p, s.incoming_sos_text, 154, 2);
        string joined;
        for (size_t i = 0; i < lines.size(); ++i) {
            if (i) joined += '\n';
            joined += lines[i];
        }
        draw_panel(118, 267, {
            {SmallStamp, "", i_gpp_maybe_35},
            {Head, "Отправитель\nне проверен"},
            {Say, joined}
        }, 5);
        draw_pill_button(i_done_22, "Понятно");
    }

    void draw_new_pin() {
        const bool second = s.pin_stage != 0;
        draw_header(i_pin_23, "Новый PIN", of(second ? 2 : 1, 2));
        Part sub{Say, second ? "Введёте его,\nи ключи сотрутся" : "Им вы открываете\nрацию"};
        if (s.pin_same_error) sub = {Bad, "Нужен другой,\nне как первый"};
        else if (!s.power_warn.empty()) // the notice says why the radio is empty: "the batteries were flat"
            sub = {Bad, (s.notice.empty() ? "" : fit(p, s.notice, 152) + "\n") + fit(p, s.power_warn, 152)};
        else if (s.sos_active) sub = {Bad, "Маяк SOS включён"};
        else if (!s.notice.empty()) {
            const Lines wl = wrap_fit(p, s.notice, 152, 2);
            sub = {s.notice_tone == Tone::Bad || s.notice_tone == Tone::Warn ? Bad : Say,
                   wl.size() > 1 ? wl[0] + "\n" + wl[1] : wl[0]};
        }
        draw_panel(59, 284, {
            {Head, second ? "Второй PIN" : "Первый PIN"},
            {Pins, ""},
            {Dial, ""},
            sub
        });
        draw_foot(s.pin_wheel == '<' ? "Стереть" : "Ввести", "OK");
    }

    void draw_lock() {
        const string pager = s.wifi_ap ? "Wi-Fi" : s.name;
        draw_header(i_lock_23, "Замок", pager);
        const int top = (!s.callsign.empty() || s.power_1w) ? draw_banners(false, false) : 59;
        Part sub{Say, s.locked_new_msg ? "Новое сообщение" : "4 цифры"};
        if (s.pin_failed > 0) {
            const int left = std::max(1, 5 - static_cast<int>(s.pin_failed));
            sub = {Bad, "Ещё попыток: " + std::to_string(left) + "\nПотом сброс"};
        } else if (!s.power_warn.empty()) {
            sub = {Bad, fit(p, s.power_warn, 152)};
        } else if (s.sos_active) {
            sub = {Bad, "Маяк SOS включён"};
        } else if (!s.notice.empty() && (s.notice_tone == Tone::Bad || s.notice_tone == Tone::Warn)) {
            sub = {Bad, fit(p, s.notice, 152)};
        }
        draw_panel(static_cast<float>(top), 284, {
            {Head, "Введите PIN"},
            {Pins, ""},
            {Dial, ""},
            sub
        });
        draw_foot(s.pin_wheel == '<' ? "Стереть" : "Ввести", "OK");
    }

    void draw_sas() {
        draw_header(i_key_23, "Сверка", s.name);
        draw_panel(59, 227, {
            {Digits, ""},
            {Say, "Коды совпали?"}
        });
        draw_action_pair(i_done_21, "Да", "OK", i_close_21, "Нет", "PAIR");
    }

    void draw_group_invite() {
        draw_header(i_hub_23, "Группа", s.name);
        draw_panel(59, 227, {
            {Stamp, "", i_hub_35},
            {Head, fit(h2, s.invite_group, 156)},
            {Say, "Вас приглашают\nв группу"}
        });
        draw_action_pair(i_done_21, "Принять", "OK", i_close_21, "Отказ", "PAIR");
    }

    void draw_call() {
        draw_header(i_link_23, "Запрос", s.name);
        draw_panel(59, 227, {
            {Stamp, "", i_chat_35},
            {Head, fit(h2, s.call_nick, 156)},
            {Say, (s.call_number.empty() ? "Рация без номера" : "Рация " + s.call_number) + "\nхочет связаться"}
        });
        draw_action_pair(i_done_21, "Принять", "OK", i_close_21, "Отказ", "PAIR");
    }

    void draw_dial() {
        draw_header(i_sensors_21, "Найти", s.name);
        string number = s.dialed;
        for (size_t k = s.dialed.size(); k < 4; ++k) number += "·";
        draw_panel(59, 284, {
            {Head, "Номер рации"},
            {Count, number},
            {Dial, ""},
            {Say, "Он вверху\nеё экрана"}
        });
        draw_foot(s.pin_wheel != '<' ? "Ввести" : s.dialed.empty() ? "Выход" : "Стереть", "OK");
    }

    void draw_find() {
        draw_header(i_sensors_21, "Найти", s.find_number);
        if (s.find == FindPhase::Asking) {
            draw_panel(59, 284, {
                {Stamp, "", i_sensors_35},
                {Head, "Ищу рацию\n" + s.find_number},
                {Say, "Рядом, потом\nчерез другие рации"}
            });
            draw_foot("Отмена", "PAIR");
            return;
        }
        const bool found = s.find == FindPhase::Found;
        draw_panel(59, 227, {
            {found ? Stamp : BadStamp, "", found ? i_device_35 : i_sensors_off_35},
            {Head, found ? fit(h2, s.find_nick, 156) : "Не отвечает"},
            {Say, !found ? "Далеко, закрыта\nPIN-кодом или\nбез ника"
                 : "Рация " + s.find_number + "\n" + (s.find_hops ? "через " + std::to_string(s.find_hops) : "рядом, напрямую")}
        });
        draw_action_pair(found ? i_done_21 : i_sensors_21, found ? "Связать" : "Ещё раз", "OK", i_close_21, "Закрыть", "PAIR");
    }

    void draw_compose() {
        const bool open = !s.callsign.empty() && !s.naming;
        const size_t most = s.naming ? chat::max_nick : 160;
        const auto& keys = s.naming ? menu::nick_keys : menu::text_keys;
        const int rows = keys.letters / keys.columns;
        const string head_title = s.naming ? "Мой ник" : (s.to_group && !s.group_name.empty()) ? s.group_name : "Текст";
        const string counter = (open ? "ОТКР " : "") + std::to_string(s.compose_text.size()) + "/" + std::to_string(most);
        c.box(6, 55, 160, 52, Canvas::Round{12, 12, 2, 2}, t->surfaceContainerHigh);
        if (s.notice.empty()) draw_header(i_edit_23, head_title, counter, open || s.compose_text.size() + 1 >= most);
        else draw_banner_pill(30, s.notice, t->errorContainer, t->onErrorContainer, true); // why the text has not gone
        c.box(6, 105, 160, 2, 0, open ? t->error : t->primary);

        Lines lines{""};
        int at = 0;
        each_glyph(s.compose_text, [&](int g, size_t from, size_t n) {
            const int a = glyphs[draft * letters + g].advance;
            if (at + a > 142 * 64) lines.emplace_back(), at = 0;
            lines.back().append(s.compose_text, from, n);
            at += a;
        });
        const size_t first = lines.size() > 2 ? lines.size() - 2 : 0;
        for (size_t i = first; i < lines.size(); ++i) {
            const int base = 97 - 21 * static_cast<int>(lines.size() - 1 - i);
            draw_left(c, draft, 13, base, lines[i], t->onSurface);
        }
        const int cursor_x = std::min(13 + (at + 32) / 64, 157);
        c.box(cursor_x, 81, 2, 19, 0, open ? t->error : t->primary);

        const int idx = std::min(std::max(s.compose_idx, 0), keys.stops() - 1);
        const int sel_row = idx < keys.letters ? idx / keys.columns : rows;
        const int sel_col = idx < keys.letters ? idx % keys.columns : idx - keys.erase();

        int y = 111;
        for (int r = 0; r < rows; ++r) {
            const bool chosen = r == sel_row;
            const int h = chosen ? 24 : 20;
            c.box(6, y, 160, h, 6, chosen ? t->primaryContainer : t->surfaceContainer);
            for (int col = 0; col < keys.columns; ++col) {
                const int mid = 6 + (160 * (2 * col + 1) + keys.columns) / (2 * keys.columns);
                const bool here = chosen && col == sel_col;
                if (here) c.box(mid - 11, y, 23, h, 8, t->primary);
                const uint16_t ink = here ? t->onPrimary : chosen ? t->onPrimaryContainer : t->onSurfaceVariant;
                const char* glyph = keys.letter[r * keys.columns + col];
                if (glyph[0] == ' ') draw_icon(c, i_space_bar_17, mid - 8, y + h / 2 - 8, ink);
                else draw_centre(c, here ? keyOn : key, mid, y + (chosen ? 18 : 15), glyph, ink);
            }
            y += h + 1;
        }

        // The last row: "erase" and "send".
        y += 2;
        const int act_h = sel_row == rows ? 27 : 23;
        const bool erase_on = idx == keys.erase();
        const bool send_on = idx == keys.send();
        c.box(6, y, 86, act_h, 10, erase_on ? t->primary : t->surfaceContainerHigh);
        draw_mark(c, i_arrow_back_22, 18, y + act_h / 2, erase_on ? t->onPrimary : t->onSurfaceVariant);
        draw_left(c, info, 29, y + act_h / 2 + 5, "Стереть", erase_on ? t->onPrimary : t->onSurface);

        c.box(95, y, 71, act_h, 10, send_on ? t->primary : t->surfaceContainerHigh);
        draw_mark(c, i_done_22, 107, y + act_h / 2, send_on ? t->onPrimary : t->onSurfaceVariant);
        draw_left(c, info, 118, y + act_h / 2 + 5, s.naming ? "ОК" : "Отпр.", send_on ? t->onPrimary : t->onSurface);

        if (erase_on) draw_foot(s.compose_text.empty() ? "Выход" : "Стереть", "OK");
        else if (send_on) draw_foot(s.naming ? "Сохранить" : "Отправить", "OK");
        else if (s.compose_text.size() >= most) draw_foot(s.naming ? "Больше не войдёт" : "Лимит 160 байт", "");
        else draw_foot("Ввести", "OK");
    }

    void draw_mitm() {
        draw_header(i_gpp_maybe_23, "Пара", s.name, true, true);
        draw_panel(59, 267, {
            {BadStamp, "", i_report_problem_35},
            {Head, "ТРЕВОГА\nПодмена!"},
            {Say, "Кто-то вмешался.\nПовторите рядом,\nа не по радио."}
        });
        draw_pill_button(i_refresh_22, s.menu_idx == menu::PairRadio ? "Пара 433 МГц" : "Пара 2.4 ГГц", true);
    }

    void draw_search() {
        draw_header(i_link_23, s.pair_proximity ? "Пара 2.4" : "Пара 433",
                    s.pair_left_s ? std::to_string(s.pair_left_s) + " с" : "");
        const int top = draw_banners(false, true);
        draw_panel(static_cast<float>(top), 284, {
            {Stamp, "", i_sensors_35},
            {Head, "Ищем рацию"},
            {Say, s.linked ? "Личный чат\nперейдёт к ней" : "Сверьте код\nпри подключении."},
            {Meter, "", i_none, s.pair_progress}
        });
        draw_foot("Ждём вторую рацию", "");
    }

    void draw_switching() {
        draw_header(i_cell_tower_23, "Радио", s.range_target_far ? "Дальн." : "Обычн.");
        draw_panel(59, 284, {
            {Stamp, "", i_sync_35},
            {Head, "Ждём\nответа"},
            {Say, "Она тоже должна\nсменить режим."},
            {Meter, "", i_none, s.range_progress}
        });
        draw_foot(s.range_target_far ? "Переход: Дальний" : "Переход: Обычный", "");
    }

    void draw_menu() {
        constexpr int kItems = menu::Sos - menu::PairNear + 1, sos_at = menu::Sos - menu::PairNear, pod_at = menu::Pod - menu::PairNear;
        const int sel = std::min(std::max(s.menu_idx - menu::PairNear, 0), kItems - 1);
        draw_header(i_tune_23, "Меню", of(static_cast<size_t>(sel) + 1, kItems));
        const int top = draw_banners(true, true);
        const bool tight = top > 60;

        const Icon ring_icon[kItems] = {
            i_sensors_21, i_link_22, i_pin_22, i_edit_22, i_wifi_22, i_refresh_22,
            s.silent ? i_volume_off_22 : i_volume_up_22, i_lock_22,
            i_phone_android_22, i_cell_tower_22, i_sos22
        };
        const Icon big_icon[kItems] = {
            i_sensors_35, i_link_39, i_sensors_35, i_chat_35, i_phone_android_35, i_device_35,
            s.silent ? i_volume_off_39 : i_volume_up_39, i_lock_39,
            i_phone_android_39, i_cell_tower_39, i_sos39
        };
        const char* names[kItems] = {
            "Пара 2.4", "Пара 433", "Найти", "Мой ник", "Wi-Fi", "Радиомодуль",
            "Звук", "Закрыть", "QR телефона", "Дальность", "Маяк SOS"
        };
        const string notes[kItems] = {
            s.linked ? "Рядом (до 40 см)" : "Нет пары · Рядом",
            "По радио (433 МГц)",
            "По номеру рации",
            s.nick.empty() ? "Виден собеседнику" : s.nick,
            s.wifi_ap ? "Включён" : "Выключен",
            s.pod_ok ? (s.pod_name.empty() ? "Готов" : s.pod_name) : "Не отвечает",
            s.silent ? "Тихий режим" : "Звук и вибро",
            "Блокировка PIN",
            s.wifi_ap ? (s.qr_ssid.empty() ? "Показать QR" : s.qr_ssid) : "Включит Wi-Fi",
            s.range_far ? "Дальний (SF9)" : "Обычный (SF7)",
            s.sos_active ? "Включён · Стоп" : "Открытый эфир"
        };

        const int cx = 86;
        const int avail = std::max(96, 228 - top);
        const int cy = tight ? top + avail / 2 : 145;
        const int dot_on = top > 80 ? 120 : tight ? 136 : 152;
        const int dot_off = top > 80 ? 104 : tight ? 116 : 132;
        const int radius = tight ? std::min(54, avail / 2 - (dot_on + 7) / 8) : 61;
        const int center_r = top > 80 ? 25 : tight ? 29 : 34;
        constexpr float step = 6.2831853f / kItems;

        c.disc(cx * 8, cy * 8, (radius + 1) * 8, t->surfaceContainerHighest, (radius - 1) * 8);
        for (int i = 0; i < kItems; ++i) {
            const float a = static_cast<float>(i - sel) * step;
            const int x = static_cast<int>(std::lround((static_cast<float>(cx) + static_cast<float>(radius) * std::sin(a)) * 8));
            const int y = static_cast<int>(std::lround((static_cast<float>(cy) - static_cast<float>(radius) * std::cos(a)) * 8));
            const bool on = i == sel;
            const bool is_sos = i == sos_at;
            c.disc(x, y, on ? dot_on : dot_off, on ? (is_sos ? t->error : t->primary) : t->surfaceContainerHigh);
            draw_mark(c, ring_icon[i], (x + 4) / 8, (y + 4) / 8,
                      on ? (is_sos ? t->onError : t->onPrimary) : is_sos ? t->error : t->onSurfaceVariant);
        }
        c.disc(cx * 8, cy * 8, center_r * 8, sel == sos_at ? t->errorContainer : t->primaryContainer);
        draw_mark(c, big_icon[sel], cx, cy, sel == sos_at ? t->onErrorContainer : t->onPrimaryContainer);
        const Font name_font = text_width(big, names[sel]) <= 156 * 64 ? big
                             : text_width(h2, names[sel]) <= 156 * 64 ? h2 : title;
        draw_centre(c, name_font, cx, 252, fit(name_font, names[sel], 156), t->onSurface);
        draw_centre(c, cap, cx, 274, fit(cap, notes[sel], 156),
                    (sel == pod_at && !s.pod_ok) || (sel == sos_at && s.sos_active) ? t->error : t->onSurfaceVariant);
        if (sel == sos_at) draw_foot(s.sos_active ? "Стоп" : "Включить", "Долг. OK");
        else draw_foot("Выбрать", "OK");
    }

    void draw_read() {
        const Note& n = s.read_note;
        draw_header(i_device_23, "Чтение", of(static_cast<size_t>(s.read_index), static_cast<size_t>(s.read_count)));
        const string pages = s.read_pages > 1 ? of(static_cast<size_t>(s.read_page) + 1, static_cast<size_t>(s.read_pages)) : "";
        const string who = n.mine ? (n.group && !s.group_name.empty() ? "Вы · " + s.group_name : "Вы")
                                  : !n.author.empty() ? n.author : s.friend_name.empty() ? "Собеседник" : s.friend_name;
        draw_left(c, info, 11, 72, fit(info, who, pages.empty() ? 150 : 100), t->primary);
        if (!pages.empty()) draw_right(c, info, 161, 72, pages, t->onSurfaceVariant);
        draw_left(c, status, 11, 91, fit(status, note_status_text(n), 150), note_is_bad(n) ? t->error : t->onSurfaceVariant);
        const Lines lines = wrap(title, n.text, read_width);
        for (int k = 0; k < read_lines; ++k) {
            const size_t line = static_cast<size_t>(s.read_page * read_lines + k);
            if (line < lines.size()) draw_left(c, title, 11, 118 + k * 22, lines[line], t->onSurface);
        }
        const bool last = s.read_page + 1 >= s.read_pages && s.read_index >= s.read_count;
        draw_foot(last ? "Закрыть" : "Дальше");
    }

    void draw_chat() {
        const bool group_mode = s.to_group && !s.group_name.empty();
        const string title_text = group_mode ? s.group_name : s.friend_name.empty() ? "Чат" : s.friend_name;
        string pager;
        if (s.range_far) pager = "Дальн.";
        else if (s.silent) pager = "Тихо";
        else if (s.wifi_ap) pager = "Wi-Fi";
        else pager = s.name;
        draw_header(group_mode ? i_hub_23 : i_device_23, title_text, pager);

        const bool has_msgs = !s.notes.empty();
        const bool show_noanswer_panel = !group_mode && !s.linked && !s.resuming && s.pod_ok &&
                                         s.notice.find("не ответила") != string::npos;
        const bool redundant_partial = has_msgs && s.notes.back().status == NoteStatus::Partial &&
                                       s.notice.find("дошло") != string::npos;
        const int top = draw_banners(!show_noanswer_panel && !redundant_partial, has_msgs);
        const bool sending = has_msgs && s.notes.back().mine && s.notes.back().status == NoteStatus::Sending;

        if (!has_msgs && !s.pod_ok) {
            draw_panel(static_cast<float>(top), 267, {
                {BadStamp, "", i_sensors_off_35},
                {Head, "Нет радио"},
                {Say, "Проверьте\nкрепление модуля."}
            });
        } else if (!group_mode && !s.linked) {
            if (s.resuming) {
                draw_panel(static_cast<float>(top), 267, {
                    {Stamp, "", i_sync_35},
                    {Head, "Поиск связи"},
                    {Say, "Восстанавливаю\nсоединение…"}
                });
            } else if (show_noanswer_panel) {
                draw_panel(static_cast<float>(top), 267, {
                    {BadStamp, "", i_sensors_off_35},
                    {Head, "Нет ответа"},
                    {Say, "Вторая рация\nне ответила."}
                });
            } else {
                draw_panel(static_cast<float>(top), 267, {
                    {Stamp, "", i_link_off_35},
                    {Head, "Нет пары"},
                    {Say, "Спарьте рацию\nв меню 2.4 / 433."}
                });
            }
        } else if (!has_msgs) {
            draw_panel(static_cast<float>(top), 267, {
                {Stamp, "", i_chat_35},
                {Head, "Пока пусто"},
                {Say, "Выберите\nфразу или\nнаберите текст."}
            });
        } else {
            const Note& latest = s.notes.back();
            const Note* prev = s.notes.size() > 1 ? &s.notes[s.notes.size() - 2] : nullptr;
            if (prev && (utf8_length(prev->text) >= 26 || utf8_length(latest.text) >= 27))
                prev = nullptr;
            draw_feed(static_cast<float>(top), sending ? 286.0f : 268.0f, prev, latest);
        }

        if (sending) {
            draw_foot("Ждём ответ", "");
            return;
        }
        if (s.menu_idx >= 0 && s.menu_idx < menu::phrases) {
            draw_pill_button(i_reply_22, menu::phrase[s.menu_idx], false, true);
        } else if (s.menu_idx == menu::Write) {
            draw_pill_button(i_edit_22, "Набрать текст", false, true);
        } else if (s.menu_idx == menu::Read) {
            draw_pill_button(i_chat_22, "Читать", false, true);
        } else if (s.menu_idx == menu::Target && !s.group_name.empty()) {
            const string target = s.to_group ? ("Кому: " + s.group_name) : "Кому: " + (s.friend_name.empty() ? "собеседник" : s.friend_name);
            draw_pill_button(i_groups_21, target, false, true);
        } else {
            draw_pill_button(i_reply_22, menu::phrase[0], false, true);
        }
    }
};

} // namespace

void Canvas::clear(uint16_t c) {
    std::fill(px, px + W * band_h, c);
}

void Canvas::dot(int x, int y, uint16_t c, int a) {
    if (x < 0 || y < 0 || x >= W || y >= H) {
        cut = cut || (a != 0);
        return;
    }
    if (y < band_y || y >= band_y + band_h) return;
    uint16_t& p = px[(y - band_y) * W + x];
    if (a >= 32) {
        p = c;
        return;
    }
    constexpr uint32_t apart = 0x07E0F81F; // green away from red and blue: one multiply for all three
    uint32_t b = (p | static_cast<uint32_t>(p) << 16) & apart;
    const uint32_t f = (c | static_cast<uint32_t>(c) << 16) & apart;
    b = (b + (((f - b) * static_cast<uint32_t>(a)) >> 5)) & apart;
    p = static_cast<uint16_t>(b | (b >> 16));
}

void Canvas::disc(int cx, int cy, int r, uint16_t c, int inner) {
    const int y_min = (cy - r) >> 3;
    const int y_max = (cy + r) >> 3;
    int yb = y_min, ye = y_max;
    if (y_min >= 0 && y_max < H) {
        if (y_max < band_y || y_min >= band_y + band_h) return;
        yb = std::max(y_min, band_y);
        ye = std::min(y_max, band_y + band_h - 1);
    }
    const int x_min = (cx - r) >> 3;
    const int x_max = (cx + r) >> 3;
    for (int y = yb; y <= ye; ++y)
        for (int x = x_min; x <= x_max; ++x) {
            const int a = cover(x * 8 - cx, y * 8 - cy, r) - (inner ? cover(x * 8 - cx, y * 8 - cy, inner) : 0);
            if (a > 0) dot(x, y, c, a);
        }
}

void Canvas::box(int x, int y, int w, int h, Round r, uint16_t c) {
    if (w <= 0 || h <= 0) return;
    const int most = std::min(w, h) / 2;
    for (int* k : {&r.tl, &r.tr, &r.br, &r.bl}) *k = std::min(*k, most);
    int jb = 0, je = h;
    if (y >= 0 && y + h <= H) {
        if (y + h <= band_y || y >= band_y + band_h) return;
        jb = std::max(0, band_y - y);
        je = std::min(h, band_y + band_h - y);
    }
    for (int j = jb; j < je; ++j) {
        const int left = j < r.tl ? r.tl : j >= h - r.bl ? r.bl : 0;
        const int right = j < r.tr ? r.tr : j >= h - r.br ? r.br : 0;
        for (int i = 0; i < left; ++i)
            dot(x + i, y + j, c, cover((i - left) * 8, (j < r.tl ? j - left : j - h + left) * 8, left * 8));
        for (int i = left; i < w - right; ++i)
            dot(x + i, y + j, c, 32);
        for (int i = 0; i < right; ++i)
            dot(x + w - right + i, y + j, c, cover(i * 8, (j < r.tr ? j - right : j - h + right) * 8, right * 8));
    }
}

void Canvas::box(int x, int y, int w, int h, int r, uint16_t c) {
    box(x, y, w, h, Round{r, r, r, r}, c);
}

int pages_of(const string& text) {
    return std::max(1, (static_cast<int>(wrap(title, text, read_width).size()) + read_lines - 1) / read_lines);
}

void draw(const State& state, Canvas& canvas) {
    Renderer{state, canvas}.render();
}

} // namespace screen

