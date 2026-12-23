// The perfboard with everything that is wired to it: Waveshare C6, E22 pod, battery pack, buttons, cocoon.
// Copper is ideal for the circuit; currents inside copper are computed afterwards by copper_currents().
#pragma once

#include <cstdio>
#include <numeric>
#include <stdexcept>

#include "board_data.h"
#include "circuit.h"

inline constexpr int columns = 18, rows = 24, holes = columns * rows;
inline int hole_index(const std::string& name) { return (name[0] - 'A') * columns + std::stoi(name.substr(1)) - 1; }
inline std::string hole_name(int hole) {
    char text[8];
    std::snprintf(text, sizeof(text), "%c%02d", 'A' + hole / columns, hole % columns + 1);
    return text;
}

struct Pin {
    int hole;
    std::string net, name;
    bool soldered = true;
    int node = 0;
    double amp = 0; // into the part
};

struct Part {
    std::string id, label;
    char stage;
    Kind kind;
    double value;
    std::array<double, 4> body;
    bool round;
    std::vector<Pin> pins;
    bool present = true, reversed = false;
    double charge = 0;    // voltage of a capacitor
    double heat = 0;      // fuse: 1 is the trip point
    bool tripped = false; // fuse
    double watt = 0;
    double warm = 0;    // kelvin above the air
    bool burnt = false; // no longer conducts

    // Typical datasheet values: kelvin per watt, the hottest allowed point, seconds to warm up.
    struct Thermal {
        double resistance, limit, seconds;
    };
    Thermal thermal() const {
        switch (kind) {
        case Kind::Resistor: return {340, 155, 8}; // axial, 0.25 W
        case Kind::D1n4148: return {300, 175, 4};
        case Kind::D1n5819: return {80, 125, 10};
        case Kind::D1n5822: return {40, 125, 20};
        case Kind::Bc337: return {200, 150, 6};
        case Kind::Fuse: return {150, 125, 20};
        case Kind::Cd4013: return {100, 125, 10};
        case Kind::Header: return id == "J_C6" ? Thermal{60, 105, 30} : id == "J_E22" ? Thermal{18, 85, 40} : Thermal{0, 1000, 1};
        default: return {0, 1000, 1};
        }
    }

    bool polar() const { return kind != Kind::Resistor && kind != Kind::Capacitor && kind != Kind::Fuse; }
    size_t place(size_t pin) const { // which hole a pin sits in
        if (!reversed) return pin;
        return kind == Kind::Cd4013 ? (pin + 7) % 14 : pins.size() - 1 - pin;
    }
    double amp() const {
        double most = 0;
        for (const auto& p : pins) most = std::max(most, std::abs(p.amp));
        return most;
    }
};

struct Copper {
    int a, b;
    bool wire, whole = true;
    double amp = 0; // from a to b
};

struct Alarm {
    std::string part, text;
};

class Pcb {
public:
    std::vector<Part> parts;
    std::vector<Copper> copper;
    std::vector<std::pair<int, int>> shorts;

    // What a person sets.
    bool pack = true, usb = false, radio_switch = true;
    double battery = 3.95; // open-circuit voltage of the 18650 pair
    double boost = 5.05;   // MT3608 trimmer
    double celsius = 25;
    bool fragile = true; // parts far above their limit burn out
    enum Loop { LabJumper, Cocoon, Torn } loop = LabJumper;
    double cocoon_ohm = 2200; // 10 m of 0.01 mm copper at 25 degrees
    double cell_threshold = 0.5; // where CD4013 inputs switch, part of its supply: 0.3..0.7 by the datasheet
    bool panic = false, knob = false, phase_a = false, phase_b = false;

    // What the chips do.
    bool esp_on = false, backlight = false, wifi = false, tone = false, vibro = false, uart_high = true;
    int latch_drive = -1; // IO1 as an output: 0 or 1
    bool pod_on = false, pod_sends = false, pod_high = true;
    int pod_dbm = -5;

    bool solved = true;
    bool q1 = false, q2 = false; // CD4013
    double pack_volt = 0, pack_amp = 0;

    Pcb() {
        for (const auto& d : board_parts) {
            Part p{d.id, d.label, d.stage, d.kind, d.value, d.body, d.round, {}};
            for (const auto& pin : d.pins) p.pins.push_back({hole_index(pin.hole), pin.net, pin.name});
            parts.push_back(std::move(p));
        }
        for (const auto& t : board_tracks) {
            for (size_t k = 1; k < t.size(); ++k) copper.push_back({hole_index(t[k - 1]), hole_index(t[k]), false});
        }
        for (const auto& w : board_wires) copper.push_back({hole_index(w.first), hole_index(w.second), true});
        hole_node_.assign(holes, -1);
    }

    Part& part(const std::string& id) {
        for (auto& p : parts) if (p.id == id) return p;
        throw std::out_of_range("no part " + id);
    }
    const Part& part(const std::string& id) const { return const_cast<Pcb*>(this)->part(id); }
    void changed() { dirty_ = true; } // call after touching parts, copper, shorts or the pack

    // One time step. A very long one gives the settled state.
    void step(double dt) {
        solved = true;
        for (int k = 0; k < 4; ++k) {
            solved = solve(dt) && solved;
            if (!update_latch()) break;
        }
        commit(dt);
    }
    void settle() {
        for (int k = 0; k < 3; ++k) step(1e7);
    }

    // 2 x 18650 in parallel, 3000 mAh each: open-circuit voltage against the charge left.
    static constexpr double pack_mah = 6000;
    static double charge_volt(double part) { return along(part, false); }
    static double volt_charge(double volt) { return along(volt, true); }
    double hours_left() const { // at the present load
        const double watt = pack_watt_ / 0.88;
        return watt > 1e-3 ? volt_charge(battery) * pack_mah / 1000 * 3.7 / watt : 0;
    }
    // The 2.5 ms pulse of Guard::hw_arm_cold_latch().
    void arm() {
        latch_drive = 1;
        step(0.0025);
        latch_drive = 0;
        step(1e-5);
        latch_drive = -1;
        step(1e-5);
    }

    const Circuit& circuit() const { return circuit_; }
    double hole_volt(int hole) const {
        const int node = hole_node_[static_cast<size_t>(hole)];
        return node < 0 ? NAN : circuit_.v[static_cast<size_t>(node)];
    }
    bool joined(int a, int b) const { return hole_node_[static_cast<size_t>(a)] == hole_node_[static_cast<size_t>(b)]; }
    // Voltage of a pin against the ground pin of the same module.
    double volt(const std::string& id, const std::string& pin) const {
        const Part& p = part(id);
        return at(find(p, pin)) - at(find(p, "GND"));
    }
    double v33() const { return volt("J_C6", "3V3"); }
    double pod_v33() const { return circuit_.v[static_cast<size_t>(inner_ + 2)] - at(find(part("J_E22"), "GND")); }
    int esp_mv(const std::string& pin) const { // as ADC1 would read it
        return static_cast<int>(std::lround(std::clamp(volt("J_C6", pin), 0.0, std::max(0.0, v33())) * 1000));
    }
    bool esp_high(const std::string& pin) const { return volt("J_C6", pin) > v33() / 2; }
    double latch_volt() const { return node_volt(part("U1_4013"), 13) - node_volt(part("U1_4013"), 6); }
    double latch_input(size_t pin) const { return node_volt(part("U1_4013"), pin) - node_volt(part("U1_4013"), 6); }
    // A CMOS input without a path for its own leakage reads whatever is near: one nanoampere moves it.
    bool latch_floats() {
        const Part& u = part("U1_4013");
        if (!u.present) return false;
        for (size_t pin : {2, 3, 4, 5, 7, 8, 9, 10}) {
            solve(1e7);
            const double calm = latch_input(pin);
            touched_ = u.pins[pin].node;
            solve(1e7);
            touched_ = 0;
            if (std::abs(latch_input(pin) - calm) > 0.5) return true;
        }
        return false;
    }

    // Both levels of both UART lines, seen by the receiver.
    std::pair<bool, bool> uart() {
        bool to_pod = true, to_esp = true;
        for (bool high : {false, true}) {
            uart_high = pod_high = high;
            solve(1e-4);
            const double pod = volt("J_E22", "PA10"), esp = volt("J_C6", "19"), v = v33();
            to_pod = to_pod && (high ? pod > 1.55 : pod < 1.17); // STM32F103, 5 V tolerant pin at 3.3 V
            to_esp = to_esp && (high ? esp > 0.75 * v : esp < 0.25 * v);
        }
        return {to_pod && esp_on && pod_on, to_esp && esp_on && pod_on};
    }
    // Levels of A and B during one click of the knob; clockwise EC11 closes A first.
    std::vector<std::pair<bool, bool>> click(bool clockwise) {
        std::vector<std::pair<bool, bool>> out;
        const bool order[4][2] = {{true, false}, {true, true}, {false, true}, {false, false}};
        for (const auto& phase : order) {
            phase_a = phase[clockwise ? 0 : 1];
            phase_b = phase[clockwise ? 1 : 0];
            solve(1e-4);
            out.emplace_back(esp_high("RXD"), esp_high("20"));
        }
        return out;
    }

    std::vector<Alarm> alarms() const {
        std::vector<Alarm> out;
        const auto say = [&out](const Part& p, const char* format, double x) {
            char text[160];
            std::snprintf(text, sizeof(text), format, x);
            out.push_back({p.id, text});
        };
        if (!solved) out.push_back({"", "расчёт не сошёлся: короткое замыкание"});
        for (const auto& p : parts) {
            if (!p.present) continue;
            const double i = p.amp(), first = node_volt(p, 0) - node_volt(p, p.pins.size() - 1);
            if (p.burnt) {
                say(p, "сгорела", 0);
                continue;
            }
            const auto heat = p.thermal();
            if (celsius + p.warm > heat.limit) {
                say(p, ("нагрев до %.0f °C при пределе " + std::to_string(static_cast<int>(heat.limit)) + " °C").c_str(), celsius + p.warm);
            }
            switch (p.kind) {
            case Kind::Resistor:
                if (p.watt > 0.25) say(p, "греется: %.2f Вт при норме 0,25 Вт", p.watt);
                break;
            case Kind::Fuse:
                if (p.tripped) say(p, "предохранитель сработал", 0);
                break;
            case Kind::D1n4148:
                if (i > 0.2) say(p, "ток %.2f А при норме 0,2 А", i);
                break;
            case Kind::D1n5819:
                if (i > 1) say(p, "ток %.2f А при норме 1 А", i);
                break;
            case Kind::D1n5822:
                if (i > 3) say(p, "ток %.2f А при норме 3 А", i);
                break;
            case Kind::Bc337:
                if (i > 0.8 || p.watt > 0.6) say(p, "перегружен: %.2f Вт при норме 0,6 Вт", p.watt);
                break;
            case Kind::Supercap:
                if (first > 5.5) say(p, "%.2f В при норме до 5,5 В", first);
                if (first < -0.3) say(p, "обратная полярность: %.2f В", first);
                break;
            case Kind::Cell:
                if (i > 0.003) say(p, "CR2032 разряжается током %.1f мА", i * 1000);
                break;
            case Kind::Cd4013:
                if (latch_volt() < -0.3) say(p, "обратная полярность питания: %.2f В", latch_volt());
                break;
            case Kind::Capacitor: break;
            case Kind::Header: module_alarms(p, say); break;
            }
        }
        for (const auto& c : copper) {
            if (c.wire && std::abs(c.amp) > 1.5) {
                char text[160];
                std::snprintf(text, sizeof(text), "провод %s–%s: %.2f А, для МГТФ 0,12 много", hole_name(c.a).c_str(),
                              hole_name(c.b).c_str(), std::abs(c.amp));
                out.push_back({"", text});
            }
        }
        return out;
    }

    // Splits the current of every net between its tracks and wires.
    void copper_currents() {
        if (dirty_) connect();
        std::vector<int> local(holes, -1);
        std::vector<Circuit> nets(static_cast<size_t>(inner_));
        std::vector<int> size(nets.size(), 0), items(copper.size(), -1);
        const auto place = [&](int hole) {
            int& at = local[static_cast<size_t>(hole)];
            if (at < 0) at = size[static_cast<size_t>(hole_node_[static_cast<size_t>(hole)])]++;
            return at;
        };
        const auto net = [&](int hole) { return hole_node_[static_cast<size_t>(hole)]; };
        for (const auto& c : copper) if (net(c.a) >= 0 && c.whole) place(c.a), place(c.b);
        for (const auto& s : shorts) if (net(s.first) >= 0) place(s.first), place(s.second);
        for (const auto& p : parts) for (const auto& pin : p.pins) if (net(pin.hole) >= 0) place(pin.hole);
        for (size_t k = 0; k < nets.size(); ++k) nets[k].begin(static_cast<size_t>(std::max(1, size[k])));
        for (size_t k = 0; k < copper.size(); ++k) {
            auto& c = copper[k];
            c.amp = 0;
            if (c.whole && net(c.a) >= 0)
                items[k] = nets[static_cast<size_t>(net(c.a))].resistor(place(c.a), place(c.b), c.wire ? 0.008 : 0.0015);
        }
        for (const auto& s : shorts)
            if (net(s.first) >= 0) nets[static_cast<size_t>(net(s.first))].resistor(place(s.first), place(s.second), 0.005);
        for (const auto& p : parts) {
            if (!p.present) continue;
            for (size_t k = 0; k < p.pins.size(); ++k) {
                const int hole = p.pins[p.place(k)].hole;
                if (p.pins[k].soldered && net(hole) >= 0)
                    nets[static_cast<size_t>(net(hole))].inject(place(hole), 0, p.pins[k].amp);
            }
        }
        for (auto& n : nets) if (n.v.size() > 1) n.solve();
        for (size_t k = 0; k < copper.size(); ++k)
            if (items[k] >= 0) copper[k].amp = nets[static_cast<size_t>(net(copper[k].a))].current(items[k]);
    }

private:
    static const Pin& find(const Part& p, const std::string& name) {
        for (const auto& pin : p.pins) if (pin.name == name) return pin;
        throw std::out_of_range("no pin " + name + " on " + p.id);
    }
    double at(const Pin& p) const { return circuit_.v[static_cast<size_t>(p.node)]; }
    double node_volt(const Part& p, size_t pin) const { return at(p.pins[pin]); }

    template <class Say>
    void module_alarms(const Part& p, const Say& say) const {
        if (p.id == "J_PWR" && pack) {
            if (pack_amp > 0.98 * boost_limit()) say(p, "преобразователь MT3608 перегружен: %.2f А", pack_amp);
        } else if (p.id == "J_E22") {
            const double v = volt(p.id, "+5V");
            if (v > 5.5) say(p, "на радиоплате %.2f В при норме до 5,5 В", v);
            if (v < -0.3) say(p, "радиоплата включена наоборот: %.2f В", v);
            for (const char* name : {"PA10", "PA9"})
                if (volt(p.id, name) > 5.5) say(p, "на ножке радиоплаты %.2f В", volt(p.id, name));
        } else if (p.id == "J_C6") {
            if (volt(p.id, "5V") > 6) say(p, "на входе 5V платы C6 %.2f В", volt(p.id, "5V"));
            if (volt(p.id, "5V") < -0.3) say(p, "плата C6 включена наоборот: %.2f В", volt(p.id, "5V"));
            if (v33() > 3.6) say(p, "на шине 3,3 В напряжение %.2f В", v33());
            if (circuit_.current(regulator_) > 0.78) say(p, "стабилизатор 3,3 В перегружен: %.2f А", circuit_.current(regulator_));
            for (const auto& pin : p.pins) {
                if (pin.name == "5V" || pin.name == "3V3" || pin.name == "GND") continue;
                const double v = volt(p.id, pin.name);
                const std::string name = "ножка " + pin.net;
                if (std::abs(pin.amp) > 0.04) say(p, (name + ": ток %.0f мА при норме 40 мА").c_str(), std::abs(pin.amp) * 1000);
                else if (v > v33() + 0.5 && std::abs(pin.amp) > 0.001) say(p, (name + ": %.2f В, выше питания чипа").c_str(), v);
                else if (v < -0.5 && std::abs(pin.amp) > 0.001) say(p, (name + ": %.2f В, ниже нуля").c_str(), v);
            }
        }
    }

    // The input switch of MT3608 carries about 2 A.
    double boost_limit() const { return 2.0 * 0.88 * std::max(pack_volt, 0.1) / boost; }

    void connect() {
        dirty_ = false;
        std::vector<double> before(holes, 0.0);
        for (int h = 0; h < holes; ++h) if (hole_node_[static_cast<size_t>(h)] >= 0) before[static_cast<size_t>(h)] = hole_volt(h);
        std::vector<int> up(holes + 1);
        std::iota(up.begin(), up.end(), 0);
        const auto root = [&up](int h) {
            while (up[static_cast<size_t>(h)] != h) h = up[static_cast<size_t>(h)] = up[static_cast<size_t>(up[static_cast<size_t>(h)])];
            return h;
        };
        const auto join = [&](int a, int b) { up[static_cast<size_t>(root(a))] = root(b); };
        for (const auto& c : copper) if (c.whole) join(c.a, c.b);
        for (const auto& s : shorts) join(s.first, s.second);

        // The reference is the minus of the pack, without the pack the ground of the C6 board.
        powered_ = pack && part("J_PWR").present;
        const Part& base = part(powered_ ? "J_PWR" : "J_C6");
        const auto is_reference = [](const Pin& p) { return p.name == "GND" || p.name == "G2"; };
        for (size_t k = 0; k < base.pins.size(); ++k)
            if (is_reference(base.pins[k]) && base.pins[k].soldered) join(base.pins[base.place(k)].hole, holes);

        std::vector<int> number(holes + 1, -1);
        number[static_cast<size_t>(root(holes))] = 0;
        int next = 1;
        for (auto& p : parts) {
            for (size_t k = 0; k < p.pins.size(); ++k) {
                Pin& pin = p.pins[k];
                pin.node = 0;
                if (!p.present) continue;
                if (!pin.soldered) {
                    pin.node = &p == &base && is_reference(pin) ? 0 : next++;
                    continue;
                }
                int& n = number[static_cast<size_t>(root(p.pins[p.place(k)].hole))];
                if (n < 0) n = next++;
                pin.node = n;
            }
        }
        inner_ = next;
        circuit_.v.assign(static_cast<size_t>(inner_ + 3), 0.0);
        for (int h = 0; h < holes; ++h) {
            const int n = hole_node_[static_cast<size_t>(h)] = number[static_cast<size_t>(root(h))];
            if (n > 0) circuit_.v[static_cast<size_t>(n)] = before[static_cast<size_t>(h)];
        }
    }

    struct Mark {
        int item;
        Part* part;
        size_t a, b;
        int base; // third pin of a transistor
    };
    void mark(Part& p, int item, size_t a, size_t b, int base = -1) { marks_.push_back({item, &p, a, b, base}); }
    static size_t index(const Part& p, const std::string& name) {
        return static_cast<size_t>(&find(p, name) - p.pins.data());
    }

    bool solve(double dt) {
        if (dirty_) connect();
        auto& c = circuit_;
        c.celsius = celsius;
        c.begin(static_cast<size_t>(inner_ + 3));
        marks_.clear();
        const auto resistor = [&](Part& p, size_t a, size_t b, double ohm) {
            if (p.pins[a].node != p.pins[b].node) mark(p, c.resistor(p.pins[a].node, p.pins[b].node, ohm), a, b);
        };
        const auto diode = [&](Part& p, size_t a, size_t k, const DiodeModel& m) {
            mark(p, c.diode(p.pins[a].node, p.pins[k].node, m), a, k);
        };
        for (auto& p : parts) {
            if (!p.present || p.burnt) continue;
            const size_t last = p.pins.size() - 1;
            if (p.pins.size() == 4 && p.kind != Kind::Header) { // two holes for each lead
                resistor(p, 0, 1, 0.001);
                resistor(p, 2, 3, 0.001);
            }
            switch (p.kind) {
            case Kind::Resistor: resistor(p, 0, last, p.value); break;
            case Kind::Fuse: resistor(p, 0, last, p.tripped ? 50 : p.value); break;
            case Kind::Capacitor:
            case Kind::Supercap:
                mark(p, c.capacitor(p.pins[0].node, p.pins[last].node, p.value, p.kind == Kind::Supercap ? 30 : 0.05, p.charge, dt), 0, last);
                break;
            case Kind::D1n4148: diode(p, 0, last, model_1n4148); break;
            case Kind::D1n5819: diode(p, 0, last, model_1n5819); break;
            case Kind::D1n5822: diode(p, 0, last, model_1n5822); break;
            case Kind::Bc337: mark(p, c.npn(p.pins[0].node, p.pins[1].node, p.pins[2].node), 0, 2, 1); break;
            case Kind::Cell: mark(p, c.source(p.pins[0].node, p.pins[last].node, p.value, 15, 0.2), 0, last); break;
            case Kind::Cd4013: {
                resistor(p, 0, q1 ? 13 : 6, 1000);
                resistor(p, 1, q1 ? 6 : 13, 1000);
                resistor(p, 12, q2 ? 13 : 6, 1000);
                resistor(p, 11, q2 ? 6 : 13, 1000);
                diode(p, 6, 13, model_clamp);
                for (size_t in : {3, 5, 7, 9}) {
                    diode(p, 6, in, model_clamp);
                    diode(p, in, 13, model_clamp);
                }
                break;
            }
            case Kind::Header: module(p, resistor, diode); break;
            }
        }
        if (touched_) c.inject(0, touched_, 1e-9);
        return c.solve();
    }

    template <class R, class D>
    void module(Part& p, const R& resistor, const D& diode) {
        auto& c = circuit_;
        const auto pin = [&p](const char* name) { return index(p, name); };
        const auto node = [&p](size_t k) { return p.pins[k].node; };
        static constexpr DiodeModel body{1e-12, 1.1, 0.2}; // a supply connected backwards
        if (p.id == "J_PWR") {
            if (!powered_ || battery < 2.5) return; // DW01 switches an empty battery off
            const size_t plus = pin("+5V"), minus = p.pins[pin("GND")].soldered ? pin("GND") : pin("G2");
            // Cells, protection and wires; lithium cells resist more in the cold.
            const double watt = boost * pack_amp / 0.88, inside = 0.1 * (1 + 0.04 * std::max(0.0, 25 - celsius));
            pack_volt = (battery + std::sqrt(std::max(0.0, battery * battery - 4 * inside * watt))) / 2;
            boost_ = c.source(node(minus), node(plus), boost, 0.05, boost_limit());
            mark(p, boost_, minus, plus);
            const int sense = inner_;
            mark(p, c.source(node(minus), sense, pack_volt, 0.1, 1), minus, none);
            mark(p, c.resistor(sense, node(pin("VBAT")), 100e3), none, pin("VBAT"));
        } else if (p.id == "J_C6") {
            const size_t v5 = pin("5V"), v33 = pin("3V3"), gnd = pin("GND");
            regulator_ = c.regulator(node(v5), node(v33), node(gnd), 3.3, 0.25, 0.1, 0.8);
            mark(p, regulator_, v5, v33);
            diode(p, gnd, v5, body);
            if (usb) mark(p, c.source(node(gnd), node(v5), 5.0, 0.1, 1.0), gnd, v5);
            // Typical currents of ESP32-C6: awake, backlight at 50 %, Wi-Fi on.
            mark(p, c.load(node(v33), node(gnd), esp_on ? 0.03 + 0.02 * backlight + 0.09 * wifi : 0.003), v33, gnd);
            for (const char* name : {"0", "1", "2", "3", "18", "19", "20", "23", "RXD"}) {
                diode(p, gnd, pin(name), model_clamp);
                diode(p, pin(name), v33, model_clamp);
            }
            const int io16 = inner_ + 1; // behind R11 of the Waveshare board
            mark(p, c.resistor(node(pin("TXD")), io16, 499), pin("TXD"), none);
            mark(p, c.diode(node(gnd), io16, model_clamp), gnd, none);
            mark(p, c.diode(io16, node(v33), model_clamp), none, v33);
            if (!esp_on) return;
            for (const char* name : {"RXD", "20", "19"}) resistor(p, v33, pin(name), 45e3);
            mark(p, c.resistor(node(v33), io16, 45e3), v33, none);
            const auto drive = [&](const char* name, bool high) { resistor(p, high ? v33 : gnd, pin(name), 40); };
            drive("18", uart_high);
            drive("2", tone);
            drive("23", vibro);
            if (latch_drive >= 0) drive("1", latch_drive == 1);
        } else if (p.id == "J_E22") {
            const size_t v5 = pin("+5V"), gnd = pin("GND"), rx = pin("PA10"), tx = pin("PA9");
            const int inside = inner_ + 2;
            mark(p, c.regulator(node(v5), inside, node(gnd), 3.3, 0.2, 0.1, 0.3), v5, none);
            mark(p, c.load(inside, node(gnd), pod_on ? 0.03 : 0.002), none, gnd);
            // 650 mA at 22 dBm is from the datasheet of E22-400M30S; lower levels are an estimate.
            mark(p, c.load(node(v5), node(gnd), !pod_on ? 0 : !pod_sends ? 0.012 : 0.05 + 0.6 * std::pow(10, (pod_dbm - 22) / 20.0)), v5, gnd);
            diode(p, gnd, v5, body);
            diode(p, gnd, rx, model_clamp);
            diode(p, gnd, tx, model_clamp);
            if (!pod_on) return;
            mark(p, c.resistor(inside, node(rx), 40e3), none, rx);
            if (pod_high) mark(p, c.resistor(inside, node(tx), 30), none, tx);
            else resistor(p, gnd, tx, 30);
        } else if (p.id == "J_MTS") {
            if (!radio_switch) return;
            resistor(p, pin("P1i"), pin("P1o"), 0.02);
            resistor(p, pin("P2i"), pin("P2o"), 0.02);
        } else if (p.id == "J_EC11") {
            if (phase_a) resistor(p, pin("A"), pin("C"), 0.5);
            if (phase_b) resistor(p, pin("B"), pin("C"), 0.5);
            if (knob) resistor(p, pin("SW"), pin("SG"), 0.5);
        } else if (p.id == "J_PANIC") {
            if (panic) resistor(p, 0, 1, 0.1);
        } else if (p.id == "J_TAMPER") {
            if (loop == LabJumper) resistor(p, 0, 1, 0.05);
            if (loop == Cocoon) resistor(p, 0, 1, cocoon_ohm * (1 + 0.00393 * (celsius - 25)));
        } else if (p.id == "J_BUZ") {
            resistor(p, 0, 1, 42); // passive buzzer
        } else if (p.id == "J_VIB") {
            resistor(p, 0, 1, 37); // motor 1027
        }
    }

    // Set and reset of CD4013 win over everything else; both together give two ones.
    bool update_latch() {
        const Part& u = part("U1_4013");
        const bool before1 = q1, before2 = q2;
        const double vdd = u.present ? latch_volt() : 0;
        if (vdd < 1.2) {
            q1 = q2 = false;
        } else {
            const auto high = [&](size_t pin) { return latch_input(pin) > cell_threshold * vdd; };
            if (high(5)) q1 = true;
            else if (high(3)) q1 = false;
            if (high(7)) q2 = true;
            else if (high(9)) q2 = false;
        }
        return q1 != before1 || q2 != before2;
    }

    void commit(double dt) {
        for (auto& p : parts) {
            p.watt = 0;
            for (auto& pin : p.pins) pin.amp = 0;
        }
        for (const auto& m : marks_) {
            const double i = circuit_.current(m.item), base = m.base < 0 ? 0 : circuit_.base_current(m.item);
            if (m.a != none) m.part->pins[m.a].amp += i;
            if (m.b != none) m.part->pins[m.b].amp -= i + base;
            if (m.base >= 0) m.part->pins[static_cast<size_t>(m.base)].amp += base;
        }
        pack_amp = powered_ && battery >= 2.5 ? circuit_.current(boost_) : 0;
        if (dt < 10) { // the settled state is not a real length of time
            pack_watt_ += (boost * pack_amp - pack_watt_) * (1 - std::exp(-dt / 10));
            const double used = boost * pack_amp / 0.88 / 3.7 * 1000 * dt / 3600;
            if (used > 0) battery = charge_volt(std::max(0.0, volt_charge(battery) - used / pack_mah));
        }
        for (auto& p : parts) {
            if (!p.present) continue;
            for (const auto& pin : p.pins) p.watt += at(pin) * pin.amp;
            const auto heat = p.thermal();
            p.warm += (std::max(0.0, p.watt) * heat.resistance - p.warm) * (1 - std::exp(-dt / heat.seconds));
            if (fragile && dt < 10 && celsius + p.warm > heat.limit + 60) p.burnt = dirty_ = true;
            if (p.kind == Kind::Capacitor || p.kind == Kind::Supercap) {
                p.charge += p.pins[0].amp * dt / p.value;
            } else if (p.kind == Kind::Fuse) { // MF-R075: trips at 1.5 A, in about 6 s at 3.75 A
                const double load = p.pins[0].amp / 1.5;
                p.heat += (load * load - p.heat) * (1 - std::exp(-dt / 36));
                if (p.heat >= 1) p.tripped = true;
                else if (p.heat < 0.2) p.tripped = false;
            }
        }
    }

    static double along(double x, bool back) {
        static constexpr double curve[][2] = {{0, 3.0}, {.05, 3.4}, {.1, 3.5}, {.2, 3.6}, {.3, 3.66}, {.4, 3.71}, {.5, 3.78},
                                              {.6, 3.87}, {.7, 3.95}, {.8, 4.03}, {.9, 4.1}, {1, 4.2}};
        const int from = back ? 1 : 0;
        for (size_t k = 1; k < std::size(curve); ++k) {
            const double a = curve[k - 1][from], b = curve[k][from];
            if (x < b || k + 1 == std::size(curve)) // beyond the ends the last piece goes on
                return curve[k - 1][1 - from] + (x - a) / (b - a) * (curve[k][1 - from] - curve[k - 1][1 - from]);
        }
        return 0;
    }

    static constexpr size_t none = static_cast<size_t>(-1);
    Circuit circuit_;
    std::vector<int> hole_node_;
    std::vector<Mark> marks_;
    int inner_ = 0; // first of three nodes inside the modules
    int regulator_ = 0, boost_ = 0, touched_ = 0;
    double pack_watt_ = 0;
    bool dirty_ = true, powered_ = false;
};
