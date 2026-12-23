// The solver and the board against answers that can be worked out by hand.
#include <iostream>
#include <map>

#include "check.h"
#include "lora.h"

static int failures = 0;
static void near_to(const char* what, double got, double expected, double tolerance) {
    if (std::abs(got - expected) <= tolerance) return;
    ++failures;
    std::cerr << "FAIL " << what << ": " << got << ", expected " << expected << " +- " << tolerance << "\n";
}
static void is_true(const char* what, bool ok) {
    if (ok) return;
    ++failures;
    std::cerr << "FAIL " << what << "\n";
}

static void solver() {
    Circuit c;
    c.begin(3); // 5 V, 1k over 2k
    c.source(0, 1, 5, 1e-3, 10);
    c.resistor(1, 2, 1000);
    c.resistor(2, 0, 2000);
    is_true("divider solves", c.solve());
    near_to("divider", c.v[2], 10.0 / 3, 1e-4);

    c = {};
    c.begin(3); // 1N4148 behind 1k from 5 V: about 0.6 V at 4.4 mA
    c.source(0, 1, 5, 1e-3, 10);
    c.resistor(1, 2, 1000);
    const int d = c.diode(2, 0, model_1n4148);
    is_true("diode solves", c.solve());
    near_to("diode voltage", c.v[2], 0.65, 0.05);
    near_to("diode current", c.current(d), (5 - c.v[2]) / 1000, 1e-6);

    c = {};
    c.begin(4); // BC337 as a switch: 3.3 V, load 42 ohm, base through 1k
    c.source(0, 1, 3.3, 1e-3, 10);
    c.resistor(1, 2, 42);
    c.resistor(1, 3, 1000);
    const int q = c.npn(2, 3, 0);
    is_true("transistor solves", c.solve());
    near_to("saturated collector", c.v[2], 0.05, 0.06);
    near_to("collector current", c.current(q), (3.3 - c.v[2]) / 42, 1e-5);

    double charge = 0; // 1 ms RC charged for one time constant
    for (int k = 0; k < 1000; ++k) {
        c = {};
        c.begin(3);
        c.source(0, 1, 1, 1e-3, 10);
        c.resistor(1, 2, 1000);
        const int item = c.capacitor(2, 0, 1e-6, 1e-3, charge, 1e-6);
        c.solve();
        charge += c.current(item) * 1e-6 / 1e-6;
    }
    near_to("RC after one time constant", charge, 1 - std::exp(-1), 0.002);

    c = {};
    c.begin(3); // overloaded source gives its limit and no more
    c.source(0, 1, 5, 0.05, 1.5);
    c.resistor(1, 0, 1);
    is_true("overload solves", c.solve());
    near_to("current limit", c.v[1], 1.5, 1e-3);

    c = {};
    c.begin(3); // regulator: 3.3 V from 5 V, then in dropout from 3 V
    c.source(0, 1, 5, 1e-3, 10);
    c.regulator(1, 2, 0, 3.3, 0.25, 0.1, 0.8);
    c.resistor(2, 0, 33);
    is_true("regulator solves", c.solve());
    near_to("regulator", c.v[2], 3.29, 0.01);
    c = {};
    c.begin(3);
    c.source(0, 1, 3, 1e-3, 10);
    c.regulator(1, 2, 0, 3.3, 0.25, 0.1, 0.8);
    c.resistor(2, 0, 33);
    is_true("dropout solves", c.solve());
    near_to("dropout", c.v[2], 2.74, 0.01);
}

static void board() {
    Pcb p;
    p.settle();
    near_to("5 V rail behind the diode", p.volt("J_C6", "5V"), 4.8, 0.15);
    near_to("3.3 V rail", p.v33(), 3.3, 0.02);
    near_to("half of the battery", p.esp_mv("3"), 1000 * p.battery / 2, 15);
    near_to("tamper bridge with the jumper", p.esp_mv("0"), 1426, 15);
    p.loop = Pcb::Cocoon;
    p.settle();
    near_to("tamper bridge with 2.2k of copper", p.esp_mv("0"), 2175, 40);
    p.loop = Pcb::Torn;
    p.settle();
    is_true("torn cocoon", p.esp_mv("0") > tamper::open_threshold_mv);
    p.loop = Pcb::LabJumper;
    p.panic = true;
    p.settle();
    is_true("PANIC", p.esp_mv("0") < tamper::panic_threshold_mv);
    p.panic = false;

    p.esp_on = p.pod_on = true;
    p.settle();
    is_true("UART works", p.uart() == std::make_pair(true, true));
    p.knob = true;
    p.settle();
    is_true("knob button", !p.esp_high("TXD"));
    p.knob = false;
    peripherals::QuadratureDecoder decoder;
    decoder.update(true, true);
    int steps = 0;
    for (const auto& [a, b] : p.click(true)) steps += decoder.update(a, b);
    is_true("clockwise is one step forward", steps == 1);
    p.tone = true;
    p.settle();
    near_to("buzzer current", p.part("J_BUZ").amp(), 0.075, 0.01);
    p.tone = false;
    p.settle();
    is_true("no alarms on a healthy board", p.alarms().empty());

    // Every current that enters a net leaves it: the 5 V wire carries what C6 and the pod take.
    p.pod_sends = true;
    p.pod_dbm = 22;
    p.settle();
    p.copper_currents();
    double wire = 0;
    for (const auto& c : p.copper) if (c.a == hole_index("E13")) wire = std::abs(c.amp);
    near_to("wire to the pod", wire, 0.69, 0.03);
    p.pod_sends = false;

    Pcb cut = p; // the wire to PA10
    for (auto& c : cut.copper) if (c.a == hole_index("E15") && c.b == hole_index("X06")) c.whole = false;
    cut.changed();
    cut.settle();
    is_true("cut TX wire", cut.uart() == std::make_pair(false, true));

    Pcb dead = p; // 5 V to ground
    dead.shorts.push_back({hole_index("A04"), hole_index("A05")});
    dead.changed();
    dead.settle();
    is_true("short circuit kills 3.3 V", dead.v33() < 1);
    is_true("short circuit is reported", !dead.alarms().empty());

    Pcb backwards = p;
    backwards.part("D1_5822").reversed = true;
    backwards.changed();
    backwards.settle();
    is_true("reversed D1 cuts the power", backwards.v33() < 0.5);

    Pcb loose = p; // a missing resistor must not leave a random voltage
    loose.part("R_BAT").present = false;
    loose.changed();
    loose.settle();
    is_true("divider without its lower half reads high", loose.esp_mv("3") > 3000);

    Pcb usb = p;
    usb.pack = false;
    usb.usb = true;
    usb.changed();
    usb.settle();
    near_to("USB only", usb.v33(), 3.3, 0.02);
    near_to("USB only, no battery", usb.esp_mv("3"), 0, 5);
}

static void waves() {
    std::mt19937 dice(433);
    std::vector<uint8_t> text(40);
    for (auto& byte : text) byte = static_cast<uint8_t>(dice());
    for (int sf : {7, 9}) {
        const auto symbols = lora::symbols(text, sf);
        const double limit = sf == 7 ? -7.5 : -12.5;
        const int expected = 8 + 5 * static_cast<int>(std::ceil((8.0 * 40 - 4 * sf + 44) / (4 * sf)));
        is_true("as many chirps as in the datasheet", static_cast<int>(symbols.size()) == expected);
        const auto lost = [&](double snr) {
            int n = 0;
            for (int k = 0; k < 300; ++k) n += !lora::receive(symbols, sf, snr, dice).readable();
            return n / 300.0;
        };
        is_true("a quiet channel loses nothing", lost(5) == 0);
        is_true("at the datasheet limit most packets are read", lost(limit) < 0.15);
        is_true("3.5 dB below it none", lost(limit - 3.5) > 0.95);
    }
}

static void heat_and_battery() {
    Pcb p = assembled();
    is_true("healthy parts stay cool", p.part("R_TX").warm < 5 && p.part("J_C6").warm < 30);
    p.part("R_REF").value = 10; // a wrong resistor: the PANIC button puts 3.3 V across it
    p.panic = true;
    for (int k = 0; k < 100; ++k) p.step(0.1);
    is_true("an overloaded resistor burns out", p.part("R_REF").burnt);
    p.panic = false;
    p.settle();
    is_true("and conducts no more", p.part("R_REF").amp() == 0);

    Pcb b = assembled();
    b.battery = Pcb::charge_volt(0.5);
    const double hours = [&b] {
        for (int k = 0; k < 100; ++k) b.step(1);
        return b.hours_left();
    }();
    for (int k = 0; k < 360; ++k) b.step(9.99); // one hour
    near_to("one hour takes one hour of charge", hours - b.hours_left(), 1, 0.15);
    near_to("the charge curve goes both ways", Pcb::volt_charge(Pcb::charge_volt(0.37)), 0.37, 1e-9);
    b.celsius = -20;
    b.pod_sends = true;
    b.pod_dbm = 22;
    b.settle();
    const double cold = b.pack_volt;
    b.celsius = 25;
    b.settle();
    is_true("frost pulls the battery down", b.pack_volt - cold > 0.1);
}

static void automatic_check() {
    const auto report = check_board(2);
    std::map<std::string, std::string> found;
    for (const auto& f : report.faults) found[f.what] = f.effect;
    const auto has = [&](const std::string& what, const std::string& effect) {
        if (found[what].find(effect) == std::string::npos) {
            ++failures;
            std::cerr << "FAIL " << what << " -> '" << found[what] << "', expected '" << effect << "'\n";
        }
    };
    has("не припаяна ножка J_C6 5V (A04)", "не включается");
    has("замкнуты A04 и A05", "не включается");
    has("не припаяна ножка J_TAMPER IN (W02)", "сотрёт ключи");
    has("не припаяна ножка J_EC11 SW (X15)", "ручка не нажимается");
    has("оборван провод E08–X07", "не слышит радиоплату");
}

// Circuits and our answers for spice_check.py.
static void print_spice() {
    const auto print = [](const std::string& name, const Pcb& p) {
        std::cout << "# " << name << "\n" << p.circuit().spice() << "=";
        for (double v : p.circuit().v) std::cout << " " << std::to_string(v);
        std::cout << "\n";
    };
    for (double celsius : {-30.0, 25.0, 60.0}) {
        for (int k = 0; k < 6; ++k) {
            Pcb p = assembled(k == 1 ? Pcb::Cocoon : k == 2 ? Pcb::Torn : Pcb::LabJumper);
            p.celsius = celsius;
            p.pod_sends = k == 3;
            p.pod_dbm = 22;
            p.tone = p.vibro = k == 4;
            p.panic = p.knob = k == 5;
            p.settle();
            print("healthy " + std::to_string(k) + " at " + std::to_string(static_cast<int>(celsius)), p);
        }
    }
    const Pcb ready = assembled();
    for (const auto& m : mistakes(ready)) {
        for (bool loud : {false, true}) {
            Pcb p = ready;
            m.spoil(p);
            p.changed();
            p.tone = p.vibro = p.pod_sends = loud;
            p.pod_dbm = 22;
            p.settle();
            if (p.solved) print(m.what + (loud ? ", everything on" : ""), p);
            else std::cout << "! " << m.what << "\n";
        }
    }
}

int main(int count, char**) {
    if (count > 1) {
        print_spice();
        return 0;
    }
    solver();
    board();
    waves();
    heat_and_battery();
    if (!failures) automatic_check();
    if (failures) return 1;
    std::cout << "simulator: PASS\n";
}
