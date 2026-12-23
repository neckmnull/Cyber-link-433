// Tries every single assembly mistake on the board and says what the owner would notice.
// Tamper decisions are made by the firmware's own tamper::Guard in the release mode.
#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <thread>

#include "c6_peripherals.h"
#include "pcb.h"
#include "tamper_guard.h"

struct Fault {
    int level;                 // 0 breaks parts, 1 erases keys, 2 leaves the keys unprotected, 3 does not work, 4 unnoticed
    std::string what, effect;
    std::string command;       // makes the same mistake in the interactive board
};

struct Report {
    std::vector<std::string> healthy; // what is wrong even on a perfect board
    std::vector<Fault> faults;        // the worst first
};

// Texts that differ only in their digits are the same trouble.
struct Texts : std::map<std::string, std::string> {
    static std::string kind(std::string text) {
        text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return (c >= '0' && c <= '9') || c == '-'; }), text.end());
        return text;
    }
    void add(const std::string& text) { emplace(kind(text), text); }
};

struct Verdict {
    Texts burns, erases, blind, broken;
};

// `p` was assembled, powered and armed; the mistake has just been made.
inline Verdict examine(Pcb p, const tamper::Guard& guard) {
    Verdict out;
    const auto listen = [&] {
        for (const auto& a : p.alarms()) {
            const bool named = !a.part.empty() && p.part(a.part).kind != Kind::Header;
            out.burns.add((named ? p.part(a.part).label + " " : "") + a.text);
        }
    };
    const auto settle = [&] {
        p.settle();
        p.copper_currents();
        listen();
    };
    settle();
    p.esp_on = p.v33() > 3.0;
    p.pod_on = p.pod_v33() > 3.0;
    settle();
    if (!p.esp_on) out.broken.add("рация не включается");
    if (!p.pod_on) out.broken.add("радиоплата без питания");
    if (!p.esp_on) return out;

    const auto battery = p.esp_mv("3") * 2;
    if (std::abs(battery - p.battery * 1000) > 150) out.broken.add("заряд батареи показан неверно");
    const auto live = [&] { return guard.sample(p.esp_mv("0"), 1200, static_cast<float>(p.celsius), {battery >= 800, battery}); };
    const auto idle = live();
    const bool loop_ok = idle == tamper::LiveEvent::None;
    if (guard.should_zeroize(idle)) out.erases.add(std::string("сразу сотрёт ключи: ") + tamper::live_event_name(idle));
    else if (!loop_ok) out.broken.add("рация блокируется: " + std::string(tamper::live_event_name(idle)));

    if (p.pod_on) {
        const auto [to_pod, to_esp] = p.uart();
        if (!to_pod) out.broken.add("радиоплата не слышит команды");
        if (!to_esp) out.broken.add("рация не слышит радиоплату");
        p.pod_sends = true;
        p.pod_dbm = 22;
        settle();
        if (p.v33() < 3.0) out.broken.add("перезагрузка при передаче");
        p.pod_sends = false;
        p.pod_dbm = -5;
    }
    p.tone = p.vibro = false;
    settle();
    if (p.part("J_BUZ").amp() > 0.005) out.broken.add("зуммер включён постоянно");
    if (p.part("J_VIB").amp() > 0.02) out.broken.add("вибро включено постоянно");
    p.tone = p.vibro = true;
    settle();
    if (p.part("J_BUZ").amp() < 0.02) out.broken.add("нет звука");
    if (p.part("J_VIB").amp() < 0.05) out.broken.add("нет вибрации");
    p.tone = p.vibro = false;

    if (!p.esp_high("TXD")) out.broken.add("кнопка ручки нажата постоянно");
    p.knob = true;
    settle();
    if (p.esp_high("TXD")) out.broken.add("ручка не нажимается");
    p.knob = false;
    settle();
    peripherals::QuadratureDecoder decoder;
    decoder.update(p.esp_high("RXD"), p.esp_high("20"));
    int clicks = 0;
    for (int k = 0; k < 3; ++k) for (const auto& [a, b] : p.click(true)) clicks += decoder.update(a, b);
    if (std::abs(clicks) != 3) out.broken.add("ручка не крутится");
    settle();

    p.panic = true;
    settle();
    if (live() != tamper::LiveEvent::PanicButton) out.blind.add("кнопка PANIC не сработает");
    p.panic = false;
    settle();

    // Power off for a day and on again; then the same with the cocoon torn in between.
    const auto boot = [&](Pcb::Loop loop) {
        Pcb q = p;
        q.esp_on = q.pod_on = q.pack = false;
        q.changed();
        q.settle();
        q.loop = loop;
        q.settle();
        q.loop = Pcb::LabJumper; // the thief repairs the wire
        q.settle();
        q.pack = true;
        q.changed();
        q.settle();
        q.esp_on = true;
        q.settle();
        return guard.evaluate_boot_cold(q.esp_mv("1"));
    };
    const auto untouched = boot(p.loop), torn = boot(Pcb::Torn);
    if (guard.should_zeroize_cold(untouched)) {
        out.erases.add(std::string("сотрёт ключи при включении: ") + tamper::cold_status_name(untouched));
    } else if (untouched != tamper::ColdStatus::ArmedOk) {
        out.broken.add(std::string("при включении защёлка читается как ") + tamper::cold_status_name(untouched) + ": на IO1 " +
                       std::to_string(p.esp_mv("1")) + " мВ, исправной прошивка считает 1031-1440 мВ");
    }
    if (!guard.should_zeroize_cold(torn)) out.blind.add("вскрытие выключенной рации не заметит");
    p.loop = Pcb::Torn;
    settle();
    if (!guard.should_zeroize(live())) out.blind.add("обрыв кокона при работе не заметит");
    if (p.latch_floats()) out.erases.add("вход защёлки висит в воздухе: может случайно стереть ключи");
    return out;
}

// Freshly soldered; `armed` after the firmware has created its keys.
inline Pcb assembled(Pcb::Loop loop = Pcb::LabJumper, bool armed = true) {
    Pcb p;
    p.loop = loop;
    p.pack = false;
    p.step(0.02); // the coin cell goes in first
    p.pack = true;
    p.changed();
    for (int k = 0; k < 3; ++k) p.step(0.1);
    p.esp_on = p.pod_on = true;
    p.settle();
    if (armed) p.arm();
    p.settle();
    return p;
}

struct Mistake {
    std::string what, command;
    std::function<void(Pcb&)> spoil;
};

// Every single open pin, missing or reversed part, broken copper and short between neighbours.
inline std::vector<Mistake> mistakes(const Pcb& ready) {
    std::vector<Mistake> cases;
    for (size_t k = 0; k < ready.parts.size(); ++k) {
        const auto& part = ready.parts[k];
        for (size_t n = 0; n < part.pins.size(); ++n) {
            cases.push_back({"не припаяна ножка " + part.id + " " + part.pins[n].name + " (" + hole_name(part.pins[n].hole) + ")",
                             "pin " + part.id + " " + std::to_string(n), [k, n](Pcb& p) { p.parts[k].pins[n].soldered = false; }});
        }
        if (part.polar() && part.id != "J_C6") {
            cases.push_back({"наоборот " + part.label, "reverse " + part.id, [k](Pcb& p) { p.parts[k].reversed = true; }});
        }
        if (part.kind != Kind::Header) {
            cases.push_back({"нет детали " + part.label, "remove " + part.id, [k](Pcb& p) { p.parts[k].present = false; }});
        }
    }
    for (size_t k = 0; k < ready.copper.size(); ++k) {
        const auto& c = ready.copper[k];
        cases.push_back({std::string(c.wire ? "оборван провод " : "нет дорожки ") + hole_name(c.a) + "–" + hole_name(c.b),
                         "copper " + std::to_string(k), [k](Pcb& p) { p.copper[k].whole = false; }});
    }
    for (int h = 0; h < holes; ++h) {
        for (int other : {h % columns + 1 < columns ? h + 1 : holes, h + columns}) {
            if (other >= holes || std::isnan(ready.hole_volt(h)) || std::isnan(ready.hole_volt(other)) || ready.joined(h, other)) continue;
            cases.push_back({"замкнуты " + hole_name(h) + " и " + hole_name(other),
                             "short " + std::to_string(h) + " " + std::to_string(other),
                             [h, other](Pcb& p) { p.shorts.push_back({h, other}); }});
        }
    }
    cases.push_back({"MT3608 выставлен на 12 В", "boost 12", [](Pcb& p) { p.boost = 12; }});
    return cases;
}

inline Report check_board(unsigned threads = std::max(2U, std::thread::hardware_concurrency() / 2)) {
    const Pcb ready = assembled();
    const auto cases = mistakes(ready);
    tamper::Guard guard(false);
    guard.calibrate(ready.esp_mv("0"), 25);
    guard.learn_latch(ready.esp_mv("1"));
    const Verdict normal = examine(ready, guard);

    Report report;
    for (const auto* group : {&normal.burns, &normal.erases, &normal.blind, &normal.broken}) {
        for (const auto& text : *group) report.healthy.push_back(text.second);
    }
    // The cocoon of the guide instead of the bench jumper.
    for (double ohm : {1000.0, 2200.0, 5000.0}) {
        for (double threshold : {0.3, 0.5}) {
            Pcb p = assembled(Pcb::Cocoon);
            p.cocoon_ohm = ohm;
            p.cell_threshold = threshold;
            p.settle();
            p.arm();
            p.settle();
            if (!p.q2) continue;
            char text[200];
            std::snprintf(text, sizeof(text), "целый кокон %.1f кОм читается защёлкой как обрыв: на входе %.2f В, порог %.2f В (%s)",
                          ohm / 1000, p.latch_input(7), threshold * p.latch_volt(), threshold < 0.5 ? "худший по даташиту" : "обычный");
            report.healthy.push_back(text);
        }
    }

    report.faults.resize(cases.size());
    std::atomic<size_t> next{0};
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t) {
        pool.emplace_back([&] {
            for (size_t k; (k = next++) < cases.size();) {
                Pcb p = ready;
                cases[k].spoil(p);
                p.changed();
                const Verdict v = examine(p, guard);
                Fault& f = report.faults[k];
                f = {4, cases[k].what, "", cases[k].command};
                int level = 0;
                const Texts* now[] = {&v.burns, &v.erases, &v.blind, &v.broken};
                const Texts* usual[] = {&normal.burns, &normal.erases, &normal.blind, &normal.broken};
                for (; level < 4; ++level) {
                    for (const auto& [kind, text] : *now[level]) {
                        if (usual[level]->count(kind)) continue;
                        f.level = std::min(f.level, level);
                        f.effect += (f.effect.empty() ? "" : "; ") + text;
                    }
                }
                if (f.effect.empty()) f.effect = "работает как прежде";
            }
        });
    }
    for (auto& t : pool) t.join();
    std::stable_sort(report.faults.begin(), report.faults.end(), [](const Fault& a, const Fault& b) { return a.level < b.level; });
    return report;
}
