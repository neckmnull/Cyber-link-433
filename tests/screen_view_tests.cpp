// Host tests for the graphical screen renderer: banded/full pixel equivalence, bounds checking
// (!canvas.cut), longest-text truncation, HandheldUi PIN secrecy, and zero leakage on Lock /
// Erased / Duress. Optional argv[1] writes labeled raw RGB565 frames for tools/check_screen.py.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "c6_peripherals.h"
#include "qr_code.h"
#include "screen_view.h"

namespace {

static_assert(screen::W * screen::kBandHeight * sizeof(uint16_t) <= 16384,
              "band buffer must stay within 16 KB");

void expect(bool ok, const std::string& msg) {
    if (ok) return;
    std::fprintf(stderr, "FAILED: %s\n", msg.c_str());
    std::exit(1);
}

void render_full(const screen::State& s, uint16_t* out, bool& cut_out) {
    screen::Canvas c(out, 0, screen::H);
    screen::draw(s, c);
    cut_out = c.cut;
}

void render_banded(const screen::State& s, uint16_t* out, bool& cut_out) {
    uint16_t strip[screen::W * screen::kBandHeight];
    cut_out = false;
    for (int y0 = 0; y0 < screen::H; y0 += screen::kBandHeight) {
        std::fill(strip, strip + screen::W * screen::kBandHeight, uint16_t{0xDEAD});
        screen::Canvas c(strip, y0, screen::kBandHeight);
        screen::draw(s, c);
        cut_out = cut_out || c.cut;
        std::memcpy(out + y0 * screen::W, strip, sizeof(strip));
    }
}

screen::State base_open() {
    screen::State s;
    s.name = "0017";
    s.pod_ok = true;
    s.pod_name = "E22-400MBH";
    s.rssi = -86;
    s.bat_present = true;
    s.bat_pct = 84;
    s.vault = screen::Vault::Open;
    s.linked = true;
    s.menu_idx = 1; // "Принял +"
    return s;
}

void verify_scene(const std::string& name, const screen::State& s, const char* dump_dir) {
    static uint16_t full[screen::W * screen::H];
    static uint16_t banded[screen::W * screen::H];
    std::fill(full, full + screen::W * screen::H, uint16_t{0xBEEF});
    std::fill(banded, banded + screen::W * screen::H, uint16_t{0xCAFE});
    bool cut_full = false, cut_band = false;
    render_full(s, full, cut_full);
    render_banded(s, banded, cut_band);
    expect(!cut_full, "pixel left 172x320 in full render: " + name);
    expect(!cut_band, "pixel left 172x320 in banded render: " + name);
    expect(std::memcmp(full, banded, sizeof(full)) == 0,
           "banded render differs from full render in: " + name);
    if (dump_dir) {
        std::ofstream(std::string(dump_dir) + "/" + name + ".rgb", std::ios::binary)
            .write(reinterpret_cast<const char*>(full), sizeof(full));
    }
}

void test_security_and_no_leakage() {
    static uint16_t dirty_buf[screen::W * screen::H];
    static uint16_t clean_buf[screen::W * screen::H];
    bool cut1 = false, cut2 = false;

    // 1. Render a chat frame containing a secret message into dirty_buf.
    screen::State secret = base_open();
    secret.group_name = "Отряд";
    secret.notes.push_back({"СЕКРЕТ 7749", "", screen::NoteStatus::Rx, false, false, false, 0, 1, 0, 0, 1});
    render_full(secret, dirty_buf, cut1);
    expect(!cut1, "secret chat frame must fit");

    // 2. Lock screen drawn directly over dirty_buf must match a fresh clean buffer bit-for-bit.
    screen::State locked = base_open();
    locked.vault = screen::Vault::Locked;
    locked.pin_entered = 2;
    locked.pin_wheel = '5';
    locked.notes.clear();
    locked.group_name.clear();
    locked.invite_group.clear();
    render_full(locked, dirty_buf, cut1);
    std::memset(clean_buf, 0, sizeof(clean_buf));
    render_full(locked, clean_buf, cut2);
    expect(!cut1 && !cut2 && std::memcmp(dirty_buf, clean_buf, sizeof(dirty_buf)) == 0,
           "Lock screen retained old message pixels");

    // Letters that the font has not got are read as the nearest ones.
    for (const auto& pair : {std::pair("Қазақстан, ңғүұөі", "Казакстан, нгууоi"), std::pair("Įżółty kôň çığ ñ Việt", "Izolty kon cig n Viet"), std::pair("Привіт, їжак", "Привiт, iжак")}) {
        screen::State one = base_open();
        one.notes = {screen::Note{}};
        one.notes[0].text = pair.first;
        screen::State two = one;
        two.notes[0].text = pair.second;
        render_full(one, dirty_buf, cut1);
        render_full(two, clean_buf, cut2);
        expect(std::memcmp(dirty_buf, clean_buf, sizeof(dirty_buf)) == 0, "A foreign letter is not shown as the nearest one");
    }

    // All six digits are on the screen: one that is missing would let a stranger in.
    for (size_t at : {0U, 1U, 2U, 4U, 5U, 6U}) {
        screen::State one = base_open();
        one.pair_phase = screen::PairPhase::WaitSas;
        one.sas_code = "482-917";
        screen::State two = one;
        two.sas_code[at] = '5';
        render_full(one, dirty_buf, cut1);
        render_full(two, clean_buf, cut2);
        expect(std::memcmp(dirty_buf, clean_buf, sizeof(dirty_buf)) != 0, "A digit of the code is not on the screen");
    }

    // 3. Erased screen drawn over secret frame must match clean buffer bit-for-bit.
    render_full(secret, dirty_buf, cut1);
    screen::State erased = base_open();
    erased.vault = screen::Vault::Zeroized;
    erased.zeroize_reason = "COLD_WIRE_CUT [1,1]";
    erased.notes.clear();
    erased.group_name.clear();
    render_full(erased, dirty_buf, cut1);
    std::memset(clean_buf, 0, sizeof(clean_buf));
    render_full(erased, clean_buf, cut2);
    expect(!cut1 && !cut2 && std::memcmp(dirty_buf, clean_buf, sizeof(dirty_buf)) == 0,
           "Erased screen retained old message pixels");

    // 4. Duress unlock (empty notes, Vault::Open) drawn over secret frame matches normal empty open radio.
    render_full(secret, dirty_buf, cut1);
    screen::State after_duress = base_open();
    after_duress.notes.clear();
    screen::State normal_empty = base_open();
    normal_empty.notes.clear();
    render_full(after_duress, dirty_buf, cut1);
    std::memset(clean_buf, 0, sizeof(clean_buf));
    render_full(normal_empty, clean_buf, cut2);
    expect(!cut1 && !cut2 && std::memcmp(dirty_buf, clean_buf, sizeof(dirty_buf)) == 0,
           "Duress screen differs from normal empty screen or retains old pixels");

    // 5. HandheldUi never exposes entered PIN digits: entering 1-2-3 vs 9-8-7 yields identical pixels.
    peripherals::HandheldUi ui_a, ui_b;
    peripherals::UiContext ctx;
    ctx.vault_state = peripherals::UiVaultState::Uninitialized;
    auto enter = [](peripherals::HandheldUi& ui, const peripherals::UiContext& c, int d1, int d2, int d3) {
        int cur = 0;
        for (int target : {d1, d2, d3}) {
            ui.step(c, static_cast<int8_t>(target - cur), peripherals::ButtonEvent::None, peripherals::ButtonEvent::None);
            cur = target;
            ui.step(c, 0, peripherals::ButtonEvent::ShortPress, peripherals::ButtonEvent::None);
        }
        // Return wheel to '0' so only entered digits could differ.
        ui.step(c, static_cast<int8_t>(-cur), peripherals::ButtonEvent::None, peripherals::ButtonEvent::None);
    };
    enter(ui_a, ctx, 1, 2, 3);
    enter(ui_b, ctx, 9, 8, 7);
    expect(ui_a.pin_entered_count() == 3 && ui_b.pin_entered_count() == 3, "pin count must be 3");
    expect(ui_a.pin_wheel_char() == '0' && ui_b.pin_wheel_char() == '0', "wheel must be at 0");

    screen::State pin_a = base_open();
    pin_a.vault = screen::Vault::Uninitialized;
    pin_a.pin_stage = static_cast<uint8_t>(ui_a.pin_stage());
    pin_a.pin_entered = static_cast<uint8_t>(ui_a.pin_entered_count());
    pin_a.pin_wheel = ui_a.pin_wheel_char();

    screen::State pin_b = pin_a;
    pin_b.pin_stage = static_cast<uint8_t>(ui_b.pin_stage());
    pin_b.pin_entered = static_cast<uint8_t>(ui_b.pin_entered_count());
    pin_b.pin_wheel = ui_b.pin_wheel_char();

    render_full(pin_a, dirty_buf, cut1);
    render_full(pin_b, clean_buf, cut2);
    expect(!cut1 && !cut2 && std::memcmp(dirty_buf, clean_buf, sizeof(dirty_buf)) == 0,
           "NewPin screen leaked entered PIN digits");
}

} // namespace

int main(int argc, char** argv) {
    const char* dump_dir = argc > 1 ? argv[1] : nullptr;

    std::vector<std::pair<std::string, screen::State>> scenes;
    auto add = [&](const std::string& name, screen::State s) { scenes.emplace_back(name, std::move(s)); };

    // 1. Circular menu views
    {
        auto s = base_open();
        s.menu_idx = menu::Range;
        add("01_menu_radio", s);
    }
    {
        auto s = base_open();
        s.menu_idx = menu::PairNear;
        s.linked = false;
        add("02_menu_pair", s);
    }
    {
        auto s = base_open();
        s.menu_idx = menu::Sos;
        s.bat_present = false; // USB power
        add("03_menu_sos_usb", s);
    }

    // 2. Chat dialogue states
    {
        auto s = base_open();
        s.notes = {
            {"Вы уже там?", "", screen::NoteStatus::Delivered, true, false, false, 0, 1, 0, 0, 4},
            {"Да, ждём у моста.", "", screen::NoteStatus::Rx, false, false, false, 0, 1, 0, 0, 1}
        };
        add("04_chat_dialog", s);
    }
    {
        auto s = base_open();
        s.menu_idx = 5; // "Проверка связи 433" (longest quick phrase)
        s.notes = {
            {"Да, ждём у моста.", "", screen::NoteStatus::Rx, false, false, false, 0, 1, 0, 0, 1},
            {"Выдвигаюсь", "", screen::NoteStatus::Sending, true, false, false, 0, 2, 0, 0, 0}
        };
        s.spinner = 3;
        add("05_chat_sending", s);
    }
    {
        auto s = base_open();
        s.rssi = 0;
        s.notes = {
            {"Да, ждём у моста.", "", screen::NoteStatus::Rx, false, false, false, 0, 1, 0, 0, 1},
            {"Выдвигаюсь", "", screen::NoteStatus::Failed, true, false, false, 0, 3, 0, 0, 0}
        };
        add("06_chat_failed", s);
    }
    {
        auto s = base_open();
        s.notes = {
            {"Да, ждём у моста.", "", screen::NoteStatus::Rx, false, false, false, 0, 1, 0, 0, 1},
            {"Выдвигаюсь", "", screen::NoteStatus::Delivered, true, false, false, 2, 1, 0, 0, 0}
        };
        add("07_chat_relay", s);
    }
    {
        auto s = base_open();
        s.rssi = 0;
        add("08_chat_empty", s);
    }
    {
        auto s = base_open();
        s.linked = false;
        s.rssi = 0;
        s.notice = "Сначала выполните спаривание";
        s.notice_tone = screen::Tone::Warn;
        add("09_chat_unpaired", s);
    }
    {
        auto s = base_open();
        s.pod_ok = false;
        s.rssi = 0;
        s.bat_pct = 11;
        s.bat_low = true;
        add("10_chat_offline", s);
    }
    {
        auto s = base_open();
        s.linked = false;
        s.resuming = true;
        add("11_chat_resuming", s);
    }
    {
        auto s = base_open();
        s.linked = false;
        s.notice = "Вторая рация не ответила";
        s.notice_tone = screen::Tone::Warn;
        add("12_chat_noanswer", s);
    }

    // 3. Group & Callsign / Open-air / Warnings
    {
        auto s = base_open();
        s.group_name = "Поход";
        s.to_group = true;
        s.menu_idx = menu::Target;
        s.notes = {
            {"Выходим к реке!", "Борис", screen::NoteStatus::Rx, false, false, true, 1, 1, 0, 0, 2},
            {"Принял +", "", screen::NoteStatus::Partial, true, false, true, 0, 3, 2, 3, 0}
        };
        s.notice = "Группа: дошло 2 из 3";
        s.notice_tone = screen::Tone::Bad;
        add("13_group_partial", s);
    }
    {
        auto s = base_open();
        s.callsign = "R1ABC";
        s.power_1w = true;
        s.bat_charging = true;
        s.bat_pct = 92;
        s.notes = {
            {"Проверка связи на 1 Вт.", "", screen::NoteStatus::Delivered, true, true, false, 0, 1, 0, 0, 0}
        };
        s.notice = "Карта не пишет: последние 32";
        s.notice_tone = screen::Tone::Warn;
        add("14_open_air_card", s);
    }
    {
        auto s = base_open();
        s.invite_group = "Поход";
        add("15_group_invite", s);
    }

    // 4. Compose
    {
        auto s = base_open();
        s.composing = true;
        s.compose_text = "ИДУ К МО";
        s.compose_idx = 15; // 'Н'
        add("16_compose_grid", s);
    }
    {
        auto s = base_open();
        s.composing = true;
        s.compose_text = "ПРИВЕТ";
        s.compose_idx = 50; // Send button
        add("17_compose_send", s);
    }

    // 5. Pairing, SAS, MITM, Range switching
    {
        auto s = base_open();
        s.pair_phase = screen::PairPhase::Searching;
        s.pair_proximity = true;
        s.pair_progress = 96;
        s.pair_left_s = 46;
        add("pair_again", s); // the radio has a friend already
        s.linked = false;
        add("18_pair_search", s);
    }
    {
        auto s = base_open();
        s.pair_phase = screen::PairPhase::WaitSas;
        s.sas_code = "482-917"; // as PairingSession::sas_string() gives it
        add("19_sas_verify", s);
    }
    {
        auto s = base_open();
        s.pair_phase = screen::PairPhase::Mitm;
        add("20_pair_mitm", s);
    }
    {
        auto s = base_open();
        s.range_phase = screen::RangePhase::Switching;
        s.range_target_far = true;
        s.range_progress = 88;
        add("21_range_switch", s);
    }

    // 6. PIN, Lock, Erased
    {
        auto s = base_open();
        s.vault = screen::Vault::Uninitialized;
        s.pin_stage = 0;
        s.pin_entered = 2;
        s.pin_wheel = '3';
        add("22_newpin_1", s);
    }
    {
        auto s = base_open();
        s.vault = screen::Vault::Uninitialized;
        s.pin_stage = 1;
        s.pin_entered = 0;
        s.pin_wheel = '<';
        s.pin_same_error = true;
        add("23_newpin_same", s);
    }
    {
        auto s = base_open();
        s.vault = screen::Vault::Locked;
        s.pin_entered = 1;
        s.pin_wheel = '1';
        s.locked_new_msg = true;
        add("24_lock_msg", s);
    }
    {
        auto s = base_open();
        s.vault = screen::Vault::Locked;
        s.pin_entered = 2;
        s.pin_wheel = '4';
        s.pin_failed = 2;
        add("25_lock_err", s);
    }
    {
        auto s = base_open();
        s.vault = screen::Vault::Locked;
        s.pin_entered = 0;
        s.pin_wheel = '1';
        s.power_warn = "Замените CR2032";
        add("26_lock_cr2032", s);
    }
    {
        auto s = base_open();
        s.vault = screen::Vault::Zeroized;
        s.zeroize_reason = "COLD_WIRE_CUT [1,1]";
        add("27_erased_tamper", s);
    }

    // 7. SOS views
    {
        auto s = base_open();
        s.sos_confirming = true;
        s.sos_confirm_left_ms = 3500;
        add("28_sos_confirm", s);
    }
    {
        auto s = base_open();
        s.sos_active = true;
        s.sos_next_s = 23;
        s.sos_sent = 2;
        s.menu_idx = menu::Sos;
        add("29_sos_beacon", s);
    }
    {
        auto s = base_open();
        s.incoming_sos = true;
        s.incoming_sos_text = "Нужна помощь у переправы!";
        add("30_sos_incoming", s);
    }

    // 8. QR Wi-Fi (real encoded matrix)
    {
        auto s = base_open();
        s.qr_visible = true;
        s.qr_ssid = "CyberLink-0017";
        s.qr_pass = "primer-parol-12";
        expect(qr::encode(qr::wifi_login(s.qr_ssid, s.qr_pass), s.qr_matrix), "QR encode failed");
        add("31_qr_wifi", s);
    }

    // Reading a text page by page, and the hint for one button.
    {
        screen::State s = base_open();
        s.reading = true;
        s.read_note.text = "Группа вышла к мосту. Идём медленно. Перейдите реку по верхней тропе и ждите у большой сосны, там сухо и есть связь. "
                           "Кто отстал, отзовитесь.";
        s.read_note.age_min = 7;
        s.read_pages = screen::pages_of(s.read_note.text);
        s.read_index = 3;
        s.read_count = 12;
        add("read_first", s);
        s.read_page = s.read_pages - 1;
        add("read_last", s);
        s.read_note.text = std::string(200, 'W');
        s.read_pages = screen::pages_of(s.read_note.text);
        s.read_page = 1;
        s.read_note.author = "ЩЩЩЩЩЩЩЩ";
        s.read_index = 32;
        s.read_count = 32;
        add("read_stress", s);
        s = base_open();
        s.menu_idx = menu::Read;
        add("chat_read_item", s);
        s.hint = "Выбрать";
        add("one_button_hint", s);
    }

    // 9. Extreme longest-text & wide-glyph stress scenes (must fit or truncate with ellipsis, !cut)
    {
        auto s = base_open();
        s.group_name = "ЩЩЩЩЩЩЩЩ";
        s.to_group = true;
        s.menu_idx = menu::Target;
        s.callsign = "RA1ABC/MM0";
        s.power_1w = true;
        s.notice = "Очень длинное предупреждение об ошибке радиомодуля и карты памяти";
        s.notice_tone = screen::Tone::Bad;
        s.notes = {
            {"Группа вышла к мосту. Идём медленно. Перейдите реку по верхней тропе и ждите нас у старой палатки рядом с переправой, связь держим каждые десять минут.",
             "ЩЩЩЩЩЩЩЩ", screen::NoteStatus::Rx, false, true, true, 15, 1, 0, 0, 125}
        };
        add("32_stress_long_chat", s);
    }
    {
        auto s = base_open();
        s.qr_visible = true;
        s.qr_ssid = "CyberLink-MaxLength-24ch";
        s.qr_pass = "abcd2345efgh6789jkmnpqrs23456789";
        expect(qr::encode(qr::wifi_login(s.qr_ssid, s.qr_pass), s.qr_matrix), "long QR encode failed");
        add("33_stress_long_qr", s);
    }
    {
        auto s = base_open();
        s.callsign = "RA1ABC/MM0";
        s.power_1w = true;
        s.pod_ok = false;
        s.menu_idx = menu::Pod;
        s.pod_name = "E22-400MBH-SC-EXTENDED-POD-V2";
        add("34_stress_menu_banners", s);
    }
    {
        auto s = base_open();
        s.composing = true;
        s.group_name = "ЩЩЩЩЩЩЩЩ";
        s.to_group = true;
        s.callsign = "RA1ABC/MM0";
        s.compose_text = std::string(160, 'W');
        s.compose_idx = 49;
        add("35_stress_compose_160", s);
    }

    // 10. People: the nick, the search by number, somebody who wants to be friends
    {
        auto s = base_open();
        s.friend_name = "Anya";
        s.notes = {{"Да, ждём у моста.", "", screen::NoteStatus::Rx, false, false, false, 0, 1, 0, 0, 1}};
        add("40_chat_friend", s);
        s.friend_name = "WWWWWWWWWWWWWWWW";
        s.menu_idx = menu::Target;
        s.group_name = "Поход";
        add("41_chat_long_friend", s);
        s = base_open();
        s.menu_idx = menu::Find;
        add("42_menu_find", s);
        s.menu_idx = menu::Nick;
        s.nick = "Lev";
        add("43_menu_nick", s);
        s.composing = s.naming = true;
        s.compose_text = "LEV17";
        s.compose_idx = 21; // "L"
        add("44_nick_edit", s);
        s.compose_text = "WWWWWWWWWWWWWWWW";
        s.compose_idx = menu::nick_keys.send();
        add("44_nick_full", s);
        s = base_open();
        s.dialing = true;
        s.dialed = "00";
        s.pin_wheel = '1';
        add("45_find_dial", s);
        s.dialing = false;
        s.find = screen::FindPhase::Asking;
        s.find_number = "0017";
        add("46_find_asking", s);
        s.find = screen::FindPhase::Found;
        s.find_nick = "WWWWWWWWWWWWWWWW";
        s.find_hops = 15;
        add("47_find_long", s);
        s.find_nick = "Anya";
        s.find_hops = 0;
        add("48_find_found", s);
        s.find = screen::FindPhase::Silent;
        add("49_find_silent", s);
        s.find = screen::FindPhase::None;
        s.call_nick = "Lev";
        s.call_number = "0001";
        add("50_call", s);
        s.call_nick = "Wwwwwwwwwwwwwwww";
        s.call_number.clear();
        add("51_call_long", s);
    }

    for (const auto& [name, state] : scenes) {
        verify_scene(name, state, dump_dir);
    }
    test_security_and_no_leakage();

    std::printf("Screen view tests (%zu scenes, banded==full, bounds, truncation, privacy): PASS\n",
                scenes.size());
    return 0;
}
