// Two radios with their boards and up to fifteen bare pods between them in one window: the real firmware runs
// against the voltages of the solved circuit.
//   simulator <esp library> <release esp library> <pod library> <index.html> [--check | --test | port]
#include "http.h"

#include "check.h"
#include "json_escape.h"
#include "lora.h"
#include "qr_code.h"
#include "text_wrap.h"
#include "sim/world.h"
#include "../firmware/stm32/Core/Inc/pod_mesh.h"
#include "../firmware/stm32/Core/Inc/radio.h"

#include <chrono>
#include <fstream>
#include <future>
#include <iostream>
#include <list>
#include <sstream>

namespace {

std::filesystem::path lab_library, release_library;
uint16_t main_port = 8433; // the phones use the next one

std::string word(const std::string& s) { return "\"" + device_web::json_escape(s) + "\""; }
std::string number(double x) {
    if (!std::isfinite(x)) return "null";
    char text[40];
    std::snprintf(text, sizeof(text), "%.6g", x);
    return text;
}
std::string flag(bool x) { return x ? "true" : "false"; }
template <class List, class Each>
std::string array(const List& list, Each each) {
    std::string out = "[";
    for (const auto& item : list) out += (out.size() > 1 ? "," : "") + each(item);
    return out + "]";
}

// ---------------------------------------------------------------- one radio with its board
struct Unit : Radio {
    Pcb pcb;
    bool release = false, antenna = true;
    std::string crash;            // why the firmware stopped
    std::pair<bool, bool> wires{true, true}; // UART: to the pod, to the ESP32
    std::deque<std::pair<int, int>> sound; // tone in Hz and its length in ms
    bool shakes = false;
    std::map<std::string, std::pair<Alarm, int64_t>> alarms; // also those that lasted for one beep
    // The newer screen draws its menu in the browser. It gets the knob and the buttons as this board feels them,
    // and everything it shows about keys and messages comes from the texts of the firmware.
    struct Note {
        int id;
        bool mine;
        int state; // 0 on its way, 1 delivered, 2 no answer
        int64_t at;
        int tries;
        std::string text;
        int hops = 0; // other radios on its way
    };
    bool modern = false, boot_key = false;
    std::vector<std::pair<std::string, int>> events;
    std::deque<Note> notes;
    std::string vault = "locked", code, why, distress;
    bool paired = false, silent = false, beacon = false;
    int unread = 0, beacons = 0;
    int hops = 0, hop_limit = 0, relayed = 0; // what the firmware says about the mesh; limit 0: it has none
    bool relay = false;
    std::vector<int> probes;             // holes watched by the oscilloscope
    std::vector<std::deque<float>> scope; // the current of the battery, then every probe; 10 ms apart

    static inline void (*pod_writes)(void*, const uint8_t*, uint16_t) = nullptr;
    static Unit& of(void* self) { return *static_cast<Unit*>(static_cast<Radio*>(self)); }

    Unit(World& world, int number) : Radio(world, number) {
        pod_writes = chip.uart_tx;
        chip.uart_tx = [](void* s, const uint8_t* data, uint16_t size) {
            if (of(s).wires.second) pod_writes(s, data, size);
            else of(s).pod.now += size * 87;
        };
        pcb = assembled(Pcb::LabJumper, false);
        watch({hole_index("A04"), hole_index("A03")});
    }

    void repair() {
        const Pcb old = pcb;
        pcb = assembled(old.loop, armed_);
        pcb.pack = old.pack;
        pcb.usb = old.usb;
        pcb.battery = old.battery;
        pcb.celsius = old.celsius;
        pcb.cocoon_ohm = old.cocoon_ohm;
        pcb.cell_threshold = old.cell_threshold;
        pcb.fragile = old.fragile;
        alarms.clear();
        pcb.changed();
        rewired_ = true;
    }
    void watch(std::vector<int> holes_to_watch) {
        probes = std::move(holes_to_watch);
        scope.assign(probes.size() + 1, {});
    }
    void rewired() {
        pcb.changed();
        rewired_ = true;
    }

    void uart_write(const uint8_t* data, size_t size) override {
        if (wires.first) Radio::uart_write(data, size);
    }
    void fault(const std::string& what) override {
        crash = what;
        esp.wake = INT64_MAX / 2; // never gets its turn again
        throw PowerOff{};
    }

    void arm_latch() override { // and wait until IO1 has settled, as the firmware does
        pcb.arm();
        pcb.step(0.4);
        armed_ = true;
        sensors();
    }

    // The board after `dt` seconds of the world, then what the chips feel.
    void tick(double dt) {
        pcb.esp_on = esp.on();
        pcb.backlight = light;
        pcb.wifi = ap || espnow;
        pcb.tone = tone != 0;
        pcb.vibro = vibro;
        pcb.pod_on = pod.on();
        pcb.pod_sends = mode == SIM_TX;
        pcb.pod_dbm = chip.power_dbm;
        pcb.step(dt);
        for (size_t k = 0; k < scope.size(); ++k) {
            const double volt = k ? pcb.hole_volt(probes[k - 1]) : pcb.pack_amp;
            scope[k].push_back(static_cast<float>(std::isnan(volt) ? 0 : volt));
            if (scope[k].size() > 600) scope[k].pop_front();
        }
        if (rewired_ || pcb.esp_on != was_on_ || pcb.pod_on != pod_was_on_ || w.now > wires_at_ + 500000) {
            wires = pcb.uart();
            wires_at_ = w.now;
            rewired_ = false;
            was_on_ = pcb.esp_on;
            pod_was_on_ = pcb.pod_on;
        }
        for (const auto& a : pcb.alarms()) alarms[a.part + Texts::kind(a.text)] = {a, w.now};
        for (auto a = alarms.begin(); a != alarms.end();) a = a->second.second < w.now - 5000000 ? alarms.erase(a) : std::next(a);
        sensors();
        controls(pcb.esp_on && !pcb.esp_high("TXD"));
        follow();
        shakes = pcb.part("J_VIB").amp() > 0.05;
        const int heard = pcb.part("J_BUZ").amp() > 0.005 ? tone : 0;
        if (!sound.empty() && sound.back().first == heard) sound.back().second += static_cast<int>(dt * 1000);
        else sound.emplace_back(heard, static_cast<int>(dt * 1000));
        if (sound.size() > 100) sound.pop_front();
        if (console.size() > 6000) {
            console.erase(0, console.size() - 4000);
            read_ = console.size();
        }

        const double pod_volt = pcb.pod_v33();
        if (!pod.on() && pod_volt > 3.0) pod_on();
        if (pod.on() && pod_volt < 2.5) pod_off();
        if (!crash.empty() && esp.on()) power_off();
        if (esp.on() && pcb.v33() < 2.5) { // brownout reset
            power_off();
            powered_at_ = -1;
        }
        if (!esp.on() && crash.empty()) {
            if (pcb.v33() < 3.0) powered_at_ = -1;
            else if (powered_at_ < 0) powered_at_ = w.now;
            else if (w.now - powered_at_ > 300000) boot(); // ROM and bootloader
        }
    }
    void reset() {
        crash.clear();
        power_off();
        powered_at_ = -1;
    }
    void put_card(bool in) { // the radio looks for it only when it starts
        std::ifstream file(lab_library.parent_path() / "WORDS.DIC", std::ios::binary);
        card.clear();
        if (in) card.assign(std::istreambuf_iterator<char>(file), {});
    }
    void turn_knob(int clicks) {
        for (int k = 0; k < std::min(std::abs(clicks), 16); ++k)
            for (const auto& [a, b] : pcb.click(clicks > 0)) {
                const int step = decoder_.update(a, b);
                if (!modern) turns += step;
                else if (step) touch("turn", step);
            }
    }
    void keep_awake() { if (plan_ == Plan::None) turns = nudge_ = -nudge_; } // a step there and back
    std::function<void(size_t)> whispers; // a packet of ESP-NOW, 2.4 GHz
    void espnow_send(const uint8_t* data, size_t size) override {
        if (whispers) whispers(size);
        Radio::espnow_send(data, size);
    }
    void call_for_help() { plan_ = Plan::Find, plan_at_ = w.now, plan_steps_ = 0; }
    void refuse() { refuse_until_ = w.now + 120000; }
    void on_air(const Packet& p) { // one packet has left the antenna
        if (p.hops()) return; // of another radio
        const int salt = p.data[POD_AIR_SALT]; // the pod itself repeats a packet with the same salt
        if (p.kind() == POD_ENV_SECURE_DATA && salt != salt_ && !notes.empty() && notes.back().mine && !notes.back().state) ++notes.back().tries;
        salt_ = salt;
        if (p.kind() != POD_ENV_SOS) return;
        beacon = true;
        ++beacons;
    }
    std::string console_line(const std::string& text) {
        if (!esp.on()) return "";
        try {
            return command(text);
        } catch (const PowerOff&) {
            return "";
        }
    }
    std::string status() { // without a trace in the console
        const std::string before = console, now = console_line("/status");
        console = before;
        return now;
    }
    void ask_mesh() {
        const std::string now = status();
        const size_t at = now.find("Mesh=");
        char state[8] = "none";
        unsigned sent_on = 0, way = 0, most = 0;
        if (at != std::string::npos) std::sscanf(now.c_str() + at, "Mesh=%7s | Relayed=%u | Hops=%u of %u", state, &sent_on, &way, &most);
        relay = std::string(state) == "on";
        relayed = static_cast<int>(sent_on);
        hops = static_cast<int>(way);
        hop_limit = std::string(state) == "none" ? 0 : static_cast<int>(most);
    }

private:
    // What the hand does reaches the firmware's own menu or the newer screen, never both.
    void controls(bool pressed) {
        ok = pair = false;
        if (!modern) {
            ok = pressed;
            pair = boot_key;
        } else {
            using peripherals::ButtonEvent;
            const auto now = static_cast<uint32_t>(w.now / 1000);
            const auto a = knob_key_.update(pressed, now), b = pair_key_.update(boot_key, now);
            if (a != ButtonEvent::None) touch(a == ButtonEvent::ShortPress ? "ok" : "hold", 0);
            if (b != ButtonEvent::None) touch(b == ButtonEvent::ShortPress ? "back" : "backhold", 0);
        }
        if (refuse_until_ > w.now) pair = true;
        if (plan_ == Plan::None) return;
        // SOS has no console command: its line is found in the menu and held, as a person would do.
        const auto wait = [this](Plan next, int64_t ms) { plan_ = next, plan_at_ = w.now + ms * 1000; };
        const bool due = w.now >= plan_at_;
        switch (plan_) {
        case Plan::Find:
            if (!due) break;
            if (line[3].find("SOS") != std::string::npos) wait(Plan::Hold, 1300);
            else if (++plan_steps_ > 60 || !esp.on()) plan_ = Plan::None;
            else turns = 1, wait(Plan::Find, 80);
            break;
        case Plan::Hold:
            ok = !due;
            if (due) wait(Plan::Look, 250);
            break;
        case Plan::Look:
            if (!due) break;
            if (line[3].find("ещё раз") != std::string::npos) {
                wait(Plan::Hold, 1300);
            } else {
                beacon = line[3].find("Стоп") != std::string::npos || line[3].find("стоп") != std::string::npos;
                if (!beacon) beacons = 0;
                plan_ = Plan::None;
            }
            break;
        case Plan::None: break;
        }
    }
    void touch(const char* what, int step) {
        if (light) events.emplace_back(what, step); // the first touch only lights the screen
        keep_awake();
    }
    void follow() {
        if (!esp.on()) return;
        const auto starts = [](const std::string& s, const char* with) { return s.rfind(with, 0) == 0; };
        const std::string& foot = line[3];
        if (starts(foot, "PIN1:") || starts(foot, "ДУР")) vault = "new";
        else if (starts(foot, "PIN:")) vault = "locked";
        else if (starts(foot, "КЛЮЧИ")) vault = "erased";
        else if (starts(foot, "[") || starts(foot, "> ") || starts(foot, "SAS ") || starts(foot, "Т:")) vault = "open";
        if (vault == "open") unread = 0;
        if (starts(line[2], "Режим:")) silent = line[2].find("SILENT") != std::string::npos;

        const size_t fresh = std::min<size_t>(logged - logged_seen_, log.size());
        logged_seen_ = logged;
        for (size_t k = log.size() - fresh; k < log.size(); ++k) {
            const std::string& text = log[k];
            if (starts(text, "> ")) {
                const size_t mark = line[2].find('#');
                notes.push_back({mark == std::string::npos ? 0 : std::atoi(line[2].c_str() + mark + 1), true, 0, w.now, 0, text.substr(2)});
            } else if (text == "< Новое сообщение") {
                ++unread;
            } else if (starts(text, "< ")) {
                notes.push_back({0, false, 1, w.now, 0, text.substr(2), through(line[2])});
            } else if (starts(text, "SOS: ")) {
                distress = text.substr(5);
            } else if (text == "Сессия E2EE активна" || text == "Связь восстановлена") {
                paired = true;
                code.clear();
            } else if (starts(text, "КЛЮЧИ УНИЧТОЖЕНЫ: ")) {
                forget();
                why = text.substr(text.find(": ") + 2);
            } else if (starts(text, "Батареи сели")) {
                why = "BATTERIES_EMPTY";
            }
            if (notes.size() > 32) notes.pop_front();
        }

        const std::string said = console.substr(std::min(read_, console.size()));
        read_ = console.size();
        for (const auto& [words, state] : {std::pair<const char*, int>{" delivered E2EE)", 1}, {" NOT delivered", 2}}) {
            for (size_t at = said.find(words); at != std::string::npos; at = said.find(words, at + 1)) {
                const size_t mark = said.rfind('#', at);
                if (mark == std::string::npos) continue;
                const int id = std::atoi(said.c_str() + mark + 1);
                for (auto& n : notes) if (n.mine && n.id == id && !n.state) n.state = state, n.hops = state == 1 ? through(line[2]) : 0;
            }
        }
        static const std::string verify = "6-DIGIT SAS: ";
        const size_t at = said.rfind(verify);
        if (at != std::string::npos) code = said.substr(at + verify.size(), 7);
        if (line[2] == "Вторая рация не ответила" || line[2] == "Спаривание отменено" || starts(line[2], "ТРЕВОГА")) code.clear();
    }
    static int through(const std::string& text) { // "Доставлено E2EE #5 через 2"
        const size_t at = text.find(" через ");
        return at == std::string::npos ? 0 : std::atoi(text.c_str() + at + std::string(" через ").size());
    }
    void forget() { // what lives only in the memory of a running radio
        notes.clear();
        events.clear();
        code.clear();
        why.clear();
        distress.clear();
        paired = beacon = false;
        unread = beacons = 0;
        plan_ = Plan::None;
    }

    void sensors() {
        loop_mv = pcb.esp_mv("0");
        latch_mv = pcb.esp_mv("1");
        battery_pin_mv = pcb.esp_mv("3");
        die_c = static_cast<float>(pcb.celsius);
    }
    void boot() {
        forget();
        silent = false;
        esp_library = release ? release_library : lab_library;
        const bool pod_powered = pod.on();
        try {
            power_on();
        } catch (const PowerOff&) {
        }
        if (!pod_powered) pod_off(); // the world always starts both
        logged_seen_ = logged = 0;
        logged = static_cast<unsigned>(log.size());
        read_ = 0;
        pcb.esp_on = esp.on(); // the firmware switches the pull-ups on before it looks at the knob
        pcb.step(0.001);
        decoder_.reset();
        decoder_.update(pcb.esp_high("RXD"), pcb.esp_high("20"));
    }

    enum class Plan { None, Find, Hold, Look };
    Plan plan_ = Plan::None;
    int64_t plan_at_ = 0, refuse_until_ = 0;
    int plan_steps_ = 0, nudge_ = 1, salt_ = -1;
    unsigned logged_seen_ = 0;
    size_t read_ = 0;
    peripherals::ButtonTracker knob_key_{1000, 35}, pair_key_{1500, 35}; // as in c6_peripherals.cpp
    peripherals::QuadratureDecoder decoder_;
    int64_t powered_at_ = -1, wires_at_ = 0;
    bool rewired_ = true, was_on_ = false, pod_was_on_ = false, armed_ = false;
};

// A radio pod with power and nothing else: no ESP32, no keys. The firmware of the pod sends packets on by itself.
struct Station : Radio {
    unsigned helped = 0; // packets sent on
    Station(World& world, int place) : Radio(world, 1, place) {}
};

// ---------------------------------------------------------------- the air at 433 MHz
struct Air {
    enum Place { Peaks, Field, Forest, City };
    int place = Field;
    double metres = 100, height = 1.5, noise = 0, loss = 0;
    struct Line {
        double at;
        int from, sf, kind;
        size_t size;
        double rssi, snr; // at the receiver `to`, or at the best one
        bool lost;
        double fade;
        int to = 0, hops = 0, dbm = 0; // to 0: everybody
        std::vector<int> read{};       // who has read it
        int serial = 0;
    };
    std::deque<Line> log;
    void write(Line line) {
        line.serial = ++serial_;
        log.push_back(std::move(line));
        if (log.size() > 120) log.pop_front();
    }
    lora::Reception heard; // the last packet, symbol by symbol
    std::mt19937 dice{7};

    // Median path loss in dB at 433.175 MHz between two antennas `height` metres above the ground.
    double path(double d) const {
        d = std::max(d, 0.3);
        // The curve of the Earth: about 0.7 dB for every kilometre behind the radio horizon (ITU-R P.526).
        const double top = place == Peaks ? 300 + height : height, horizon = 2 * 4120 * std::sqrt(top);
        const double free = 25.2 + 20 * std::log10(d) + 0.0007 * std::max(0.0, d - horizon);
        if (place == Peaks) return free; // from one 300 m summit to another, nothing in the way
        const double ground = std::max(free, 40 * std::log10(d) - 40 * std::log10(height) + 0.0007 * std::max(0.0, d - horizon)); // plane earth
        if (place == Forest) return ground + 17.3 * (1 - std::exp(-0.06 * d / 17.3));      // ITU-R P.833
        if (place == City) return std::max(ground, 134.9 + 40 * std::log10(d / 1000));      // ITU-R P.1411, streets below the roofs
        return ground;
    }
    // Echoes of the hills, trees and walls add to the direct wave and change slowly: Rician fading, the same
    // in both directions. `direct` is the power of the direct wave against all echoes.
    double fade(double seconds, int a, int b) {
        static constexpr double direct[] = {30, 8, 2.5, 0.3}, steady[] = {20, 6, 0.8, 2.5};
        Echo& e = echoes_[{std::min(a, b), std::max(a, b)}];
        const double k = direct[place], keep = std::exp(-std::max(0.0, seconds - e.at) / steady[place]);
        std::normal_distribution<double> part(0, std::sqrt(0.5));
        e.wave = keep * e.wave + std::sqrt(1 - keep * keep) * std::complex<double>(part(dice), part(dice));
        e.at = seconds;
        return 20 * std::log10(std::abs(std::sqrt(k / (k + 1)) + e.wave / std::sqrt(k + 1)) + 1e-6);
    }
    static double limit(int sf) { return sf == 7 ? -7.5 : -12.5; } // SNR that SX1268 still reads at 125 kHz
    double level(double sent, double d) const { return sent - path(d); }
    // The distance where half of the packets arrive.
    double reach(double sent, int sf) const {
        double near = 1, far = 3e5;
        for (int k = 0; k < 40; ++k) {
            const double d = std::sqrt(near * far);
            (level(sent, d) - (noise_floor + noise) > limit(sf) ? near : far) = d;
        }
        return near;
    }
    static double power(int dbm) { return std::min(30, dbm + 15); } // the amplifier of E22-400M30S
    static constexpr double noise_floor = -117; // 125 kHz, 6 dB noise figure

    // One packet on its way from `a` to `b`, `d` metres apart. Returns the SNR for the chip, -99 if it reads nothing.
    int carry(const Packet& p, double sent, double d, int a, int b, bool listens) {
        Line& line = log.back();
        const double faded = fade(line.at, a, b), level = this->level(sent, d) + faded, snr = level - (noise_floor + noise);
        // The packet is played chirp by chirp only where the result is not clear, or where the page shows it.
        const bool shown = line.to == b || (!line.to && (line.snr < -90 || level > line.rssi)), clear = std::abs(snr - limit(p.sf) - 2) > 8;
        bool read = snr > limit(p.sf);
        if (shown || !clear) {
            const auto played = lora::receive(lora::symbols(p.data, p.sf), p.sf, snr, dice);
            read = played.readable();
            if (shown) heard = played;
        }
        read = read && listens && std::uniform_real_distribution<double>(0, 100)(dice) >= loss;
        if (read) line.read.push_back(b);
        if (shown) line.rssi = level, line.snr = std::min(snr, 12.0), line.fade = faded; // the chip reports no more
        line.lost = line.to ? std::find(line.read.begin(), line.read.end(), line.to) == line.read.end() : line.read.empty();
        levels_[{a, b}] = level;
        return read ? static_cast<int>(std::lround(std::min(snr, 12.0))) : -99;
    }
    int rssi(int a, int b) { return static_cast<int>(std::clamp(levels_[{a, b}], -127.0, 0.0)); }

private:
    struct Echo {
        std::complex<double> wave{0.3, 0.3};
        double at = 0;
    };
    std::map<std::pair<int, int>, Echo> echoes_;
    std::map<std::pair<int, int>, double> levels_;
    int serial_ = 0;
};

// ---------------------------------------------------------------- the bench
class Bench {
public:
    World world;
    Unit first{world, 1}, second{world, 2};
    std::deque<Station> stations; // never destroyed: packets on air still point to them
    int between = 0;              // so many of them stand between the radios
    std::vector<int> way;         // places that the last message or its receipt has passed
    Air air;
    double speed = 1;
    std::future<Report> checking;
    Report report;
    bool checked = false;

    explicit Bench(uint32_t seed) : world(seed) {
        for (Unit* u : {&first, &second}) {
            u->whispers = [this, u](size_t size) { // the firmware hears it only at arm's length: -45 dBm and stronger
                const double level = world.espnow_rssi;
                air.write({static_cast<double>(world.now) / 1e6, u->node, 0, 0xE3, size, level, level + 95, level < -45, 0, 3 - u->node});
            };
        }
        world.overhear = [this](const Packet& p) { leaves(p); };
        world.link = [this](int from, int to) { return arrives(from, to); };
        world.rssi = [this](int from, int to) { return air.rssi(from, to); };
    }
    Radio& at(int place) {
        if (place < 3) return unit(place);
        return stations.at(static_cast<size_t>(place) - 3);
    }
    double metre(int place) const { return place == 1 ? 0 : place == 2 ? air.metres : air.metres * (place - 2) / (between + 1); }
    std::vector<const Station*> standing() const {
        std::vector<const Station*> all;
        for (int k = 0; k < between; ++k) all.push_back(&stations[static_cast<size_t>(k)]);
        return all;
    }
    // The first `count` pods get power, the others lose it.
    void stand(int count) {
        between = count;
        way.clear();
        while (static_cast<int>(stations.size()) < count) stations.emplace_back(world, 3 + static_cast<int>(stations.size()));
        for (int k = 0; k < static_cast<int>(stations.size()); ++k) {
            Station& s = stations[static_cast<size_t>(k)];
            s.helped = 0;
            if (k >= count) s.pod_off();
            else if (!s.pod.on()) s.pod_on();
        }
    }
    Unit& unit(int n) { return n == 1 ? first : n == 2 ? second : throw std::out_of_range("radio"); }

    void advance() { // 10 ms
        const int64_t before = world.now;
        world.espnow_rssi = static_cast<int>(-50 - 20 * std::log10(std::max(air.metres, 0.05)));
        world.run(10);
        const double dt = static_cast<double>(world.now - before) / 1e6;
        first.tick(dt);
        second.tick(dt);
        if (pairing_until_ > world.now) pair_step();
        if (world.now > told_at_ + 2000000) {
            told_at_ = world.now;
            first.ask_mesh();
            second.ask_mesh();
        }
    }
    void run(double seconds) {
        for (const int64_t end = world.now + static_cast<int64_t>(seconds * 1e6); world.now < end;) advance();
    }
    // Does what two people do to connect their radios.
    void pair(bool fresh) {
        if (pairing_until_ > world.now) return; // an exchange that has begun goes on to its end
        fresh_ = fresh;
        code_at_ = 0;
        pairing_until_ = world.now + 60000000;
        pair_next_ = 0;
        asked_ = false;
    }

    // One page steers, the others watch: two pages would answer the same turn of the knob twice. A page that has been
    // silent for four seconds is closed. Guests come through guests.py and steer only if this computer allows it.
    bool steers(const std::string& page, bool guest, bool take) {
        const auto now = std::chrono::steady_clock::now();
        if (guest && watching_.size() < 200) watching_[page] = now;
        for (auto w = watching_.begin(); w != watching_.end();) w = now - w->second > std::chrono::seconds(4) ? watching_.erase(w) : std::next(w);
        if (guest && !guests_steer) return false;
        if (!take && page != pilot_ && !pilot_.empty() && now - seen_ < std::chrono::seconds(4)) return false;
        pilot_ = page;
        seen_ = now;
        return true;
    }
    size_t watching() const { return watching_.size(); }
    std::string link; // the way in for guests
    bool guests_steer = false;

    void act(const std::string& line);
    std::string state(int shown, bool screens);
    std::string board() const;
    std::string check_state();

private:
    double sent_with(int place) {
        return Air::power(at(place).chip.power_dbm) - (place > 2 || unit(place).antenna ? 0 : 35);
    }
    void leaves(const Packet& p) {
        const int from = p.from ? p.from->place : 0, kind = p.kind(), hops = p.hops();
        if (!from || p.data.size() < POD_AIR_HEADER) return;
        packet_ = &p;
        names_[pod_air_via(p.data.data())] = from;
        const uint16_t next = pod_air_next(p.data.data());
        const int to = next ? names_[next] : between ? 0 : 3 - from;
        air.write({static_cast<double>(world.now) / 1e6, from, p.sf, kind, p.data.size(), -200, -99, true, 0, to, hops, p.from->chip.power_dbm + 15});
        if (from < 3) unit(from).on_air(p);
        else if (kind != POD_AIR_GOT) ++stations[static_cast<size_t>(from) - 3].helped;
        if (!to || (kind != POD_ENV_SECURE_DATA && kind != POD_ENV_SECURE_ACK)) return;
        if (static_cast<int>(way.size()) < hops) return way.clear(); // the beginning was a search
        way.resize(static_cast<size_t>(hops));
        way.push_back(from);
        way.push_back(to);
    }
    int arrives(int from, int to) {
        Radio& r = at(to);
        if (to > 2 + between || !r.pod.on()) return -99;
        const bool listens = r.mode != SIM_TX && r.chip.sf == packet_->sf;
        return air.carry(*packet_, sent_with(from) - (to > 2 || unit(to).antenna ? 0 : 35), std::abs(metre(from) - metre(to)), from, to, listens);
    }

    void pair_step() {
        if (world.now < pair_next_) return;
        pair_next_ = world.now + 1000000;
        const std::string a = first.status(), b = second.status();
        const auto has = [](const std::string& s, const char* what) { return s.find(what) != std::string::npos; };
        const auto busy = [&has](const std::string& s) { return has(s, "Pair=1") || has(s, "Pair=2") || has(s, "Pair=3") || has(s, "Pair=4"); };
        if (has(a, "E2EE=1") && has(b, "E2EE=1") && (!fresh_ || (code_at_ && !busy(a) && !busy(b)))) {
            pairing_until_ = 0;
            return;
        }
        bool open = true;
        for (auto [u, s] : {std::pair<Unit*, const std::string*>{&first, &a}, {&second, &b}}) {
            if (has(*s, "Vault=Armed")) continue;
            open = false;
            if (has(*s, "Vault=")) u->console_line(has(*s, "Vault=Locked") ? "/pin 1234" : "/provision 1234 9876");
        }
        if (!open) return;
        if (!asked_) {
            asked_ = true;
            first.console_line("/pair radio");
            second.console_line("/pair radio");
        } else { // both screens show the code
            const bool x = has(a, "Pair=3"), y = has(b, "Pair=3");
            if (!code_at_ && x && y) code_at_ = world.now;
            if (!code_at_ || world.now - code_at_ < 2000000) return; // two people compare six digits
            if (x) first.console_line("/sas");
            if (y) second.console_line("/sas");
        }
    }

    int64_t pairing_until_ = 0, pair_next_ = 0, code_at_ = 0;
    bool asked_ = false, fresh_ = false;
    int64_t told_at_ = 0;
    std::string pilot_;
    std::chrono::steady_clock::time_point seen_{};
    std::map<std::string, std::chrono::steady_clock::time_point> watching_;
    const Packet* packet_ = nullptr; // on air at this moment
    std::map<uint16_t, int> names_;  // address in the packets: place
};

double value(std::istringstream& in, double lowest, double highest) {
    double x = 0;
    if (!(in >> x) || !(x >= lowest && x <= highest)) throw std::invalid_argument("число вне допустимых пределов");
    return x;
}
size_t place(std::istringstream& in, size_t count) {
    size_t k = 0;
    if (!(in >> k) || k >= count) throw std::out_of_range("нет такого номера");
    return k;
}

// "<radio> <what> <arguments>"; radio 0 is the bench itself.
void Bench::act(const std::string& line) {
    std::istringstream in(line);
    int who = -1;
    std::string what;
    if (!(in >> who >> what)) throw std::invalid_argument("пустая команда");
    if (who == 0) {
        if (what == "speed") speed = value(in, 0, 60);
        else if (what == "distance") air.metres = value(in, 0.05, 100000);
        else if (what == "place") air.place = static_cast<int>(place(in, 4));
        else if (what == "height") air.height = value(in, 0.5, 100);
        else if (what == "noise") air.noise = value(in, 0, 60);
        else if (what == "loss") air.loss = value(in, 0, 100);
        else if (what == "pair") pair(false);
        else if (what == "exchange") pair(true); // new keys even if the radios already talk
        else if (what == "stations") stand(static_cast<int>(value(in, 0, 15)));
        else if (what == "station") { // its power switch
            Station& s = stations.at(place(in, static_cast<size_t>(between)));
            if (s.pod.on()) s.pod_off();
            else s.pod_on();
        } else if (what == "hops") { // how many radios a message may pass, on both radios
            const int most = static_cast<int>(value(in, 1, 15));
            for (Unit* u : {&first, &second}) {
                u->console_line("/mesh " + std::to_string(most));
                u->ask_mesh();
            }
        }
        else throw std::invalid_argument("нет такой команды: " + what);
        return;
    }
    Unit& u = unit(who);
    Pcb& p = u.pcb;
    const auto on = [&in] { return value(in, 0, 1) != 0; };
    const auto part = [&]() -> Part& {
        std::string id;
        in >> id;
        return p.part(id);
    };
    if (what == "knob") p.knob = on();
    else if (what == "panic") p.panic = on();
    else if (what == "pair") u.boot_key = on();
    else if (what == "modern") u.modern = on();
    else if (what == "sos") u.call_for_help();
    else if (what == "refuse") u.refuse();
    else if (what == "heard") u.distress.clear();
    else if (what == "wake") u.keep_awake();
    else if (what == "turn") u.turn_knob(static_cast<int>(value(in, -16, 16)));
    else if (what == "reset") u.reset();
    else if (what == "antenna") u.antenna = on();
    else if (what == "card") u.put_card(on());
    else if (what == "release") {
        u.release = on();
        u.reset();
    } else if (what == "battery") p.battery = value(in, 0, 4.3);
    else if (what == "boost") p.boost = value(in, 3, 28);
    else if (what == "celsius") p.celsius = value(in, -40, 85);
    else if (what == "fragile") p.fragile = on();
    else if (what == "probe") { // the hole joins the oscilloscope or leaves it
        const int hole = static_cast<int>(place(in, holes));
        auto now = u.probes;
        const auto at = std::find(now.begin(), now.end(), hole);
        if (at != now.end()) now.erase(at);
        else now.push_back(hole);
        if (now.size() > 4) now.erase(now.begin());
        u.watch(now);
    }
    else if (what == "threshold") p.cell_threshold = value(in, 0.3, 0.7);
    else if (what == "cocoon") p.cocoon_ohm = value(in, 1, 1e6);
    else if (what == "loop") p.loop = static_cast<Pcb::Loop>(place(in, 3));
    else if (what == "console") {
        std::string text;
        std::getline(in >> std::ws, text);
        if (!text.empty()) u.console_line(text);
    } else if (what == "repair") u.repair();
    else {
        if (what == "pack") p.pack = on();
        else if (what == "usb") p.usb = on();
        else if (what == "switch") p.radio_switch = on();
        else if (what == "remove") {
            Part& x = part();
            x.present = !x.present;
        } else if (what == "reverse") {
            Part& x = part();
            x.reversed = !x.reversed;
        } else if (what == "value") {
            Part& x = part();
            x.value = value(in, 1e-12, 1e9);
        } else if (what == "pin") {
            Part& x = part();
            Pin& pin = x.pins[place(in, x.pins.size())];
            pin.soldered = !pin.soldered;
        } else if (what == "copper") {
            Copper& c = p.copper[place(in, p.copper.size())];
            c.whole = !c.whole;
        } else if (what == "short") {
            const int a = static_cast<int>(place(in, holes)), b = static_cast<int>(place(in, holes));
            const auto at = std::find(p.shorts.begin(), p.shorts.end(), std::pair<int, int>(a, b));
            if (at == p.shorts.end()) p.shorts.emplace_back(a, b);
            else p.shorts.erase(at);
        } else if (what == "stages") { // only the parts of these assembly stages
            std::string stages;
            in >> stages;
            for (auto& x : p.parts) x.present = stages.find(x.stage) != std::string::npos || x.id == "J_TAMPER";
        } else {
            throw std::invalid_argument("нет такой команды: " + what);
        }
        u.rewired();
    }
}

std::string Bench::board() const {
    return "{\"parts\":" + array(first.pcb.parts, [](const Part& p) {
               return "{\"id\":" + word(p.id) + ",\"label\":" + word(p.label) + ",\"stage\":\"" + p.stage + "\",\"kind\":" +
                      std::to_string(static_cast<int>(p.kind)) + ",\"round\":" + flag(p.round) + ",\"body\":" + array(p.body, number) +
                      ",\"pins\":" + array(p.pins, [](const Pin& n) {
                          return "[" + std::to_string(n.hole) + "," + word(n.net) + "," + word(n.name) + "]";
                      }) + "}";
           }) +
           ",\"copper\":" + array(first.pcb.copper, [](const Copper& c) {
               return "[" + std::to_string(c.a) + "," + std::to_string(c.b) + "," + flag(c.wire) + "]";
           }) + "}";
}

std::string Bench::state(int shown, bool screens) {
    const auto whole = [](int x) { return std::to_string(x); };
    // Full power: a radio lowers it by itself when the neighbour is near.
    const double full = Air::power(first.chip.power_dbm > RADIO_POWER_DBM ? RADIO_POWER_MAX_DBM : RADIO_POWER_DBM) - (first.antenna ? 0 : 35), ear = full - (second.antenna ? 0 : 35);
    const double level = air.level(ear, air.metres), pace = air.metres / (between + 1), need = Air::noise_floor + air.noise + Air::limit(first.chip.sf);
    std::vector<double> curve; // margin in dB against the distance, 0.1 m .. 100 km in equal steps of the logarithm
    for (int k = 0; k <= 60; ++k)
        curve.push_back(std::round(air.level(ear, std::pow(10, k / 10.0 - 1)) - need));
    std::string out = "{\"now\":" + number(static_cast<double>(world.now) / 1e6) + ",\"speed\":" + number(speed) +
                      ",\"distance\":" + number(air.metres) + ",\"place\":" + std::to_string(air.place) + ",\"height\":" + number(air.height) +
                      ",\"path\":" + number(air.path(air.metres)) + ",\"level\":" + number(level) + ",\"margin\":" +
                      number(level - need) + ",\"reach\":[" + number(air.reach(ear, 7)) + "," + number(air.reach(ear, 9)) + "],\"noise\":" + number(air.noise) +
                      ",\"stations\":" + array(standing(), [](const Station* s) { return "[" + flag(s->pod.on()) + "," + std::to_string(s->helped) + "]"; }) +
                      ",\"pace\":" + number(pace) + ",\"paceLevel\":" + number(air.level(full, pace)) + ",\"paceMargin\":" + number(air.level(full, pace) - need) +
                      ",\"way\":" + array(way, whole) +
                      ",\"loss\":" + number(air.loss) + ",\"pairing\":" + flag(pairing_until_ > world.now) +
                      ",\"air\":" + array(air.log, [](const Air::Line& l) {
                          return "[" + number(l.at) + "," + std::to_string(l.from) + "," + std::to_string(l.sf) + "," + std::to_string(l.kind) +
                                 "," + std::to_string(l.size) + "," + number(l.rssi) + "," + number(l.snr) + "," + flag(l.lost) + "," + number(l.fade) + "," + std::to_string(l.to) +
                                 "," + std::to_string(l.hops) + "," + std::to_string(l.dbm) + "," + array(l.read, [](int x) { return std::to_string(x); }) + "," + std::to_string(l.serial) + "]";
                      }) + ",\"curve\":" + array(curve, number) + ",\"chirps\":" + array(air.heard.sent, whole) + ",\"heard\":" + array(air.heard.heard, whole) + ",\"radios\":[";
    for (Unit* u : {&first, &second}) {
        Pcb& p = u->pcb;
        std::vector<std::string> rows; // the screen shows the last 20 rows of 28 letters
        std::vector<int> tints;
        for (size_t k = 0; k < u->log.size(); ++k) {
            for (auto& row : wrap_utf8(u->log[k], 28)) {
                rows.push_back(std::move(row));
                tints.push_back(k < u->log_color.size() ? u->log_color[k] : 0);
            }
        }
        if (rows.size() > 20) {
            rows.erase(rows.begin(), rows.end() - 20);
            tints.erase(tints.begin(), tints.end() - 20);
        }
        std::string code; // the same matrix as on the real screen
        qr::Matrix matrix{};
        if ((u->qr || u->ap) && qr::encode(qr::wifi_login(u->ssid, u->pass), matrix)) {
            for (const auto& line : matrix) for (bool dark : line) code += dark ? '1' : '0';
        }
        p.copper_currents();
        out += std::string(u == &first ? "" : ",") + "{\"on\":" + flag(u->esp.on()) + ",\"crash\":" + word(u->crash) +
               ",\"light\":" + flag(u->light) + ",\"lines\":" + array(u->line, word) + ",\"rows\":" + array(rows, word) +
               ",\"tints\":" + array(u->line_color, whole) + ",\"rowtints\":" + array(tints, whole) + ",\"code\":\"" + code + "\"" +
               ",\"modern\":" + flag(u->modern) + ",\"vault\":" + word(u->vault) + ",\"paired\":" + flag(u->paired) + ",\"sas\":" + word(u->code) +
               ",\"why\":" + word(u->why) + ",\"silent\":" + flag(u->silent) + ",\"beacon\":" + flag(u->beacon) + ",\"beacons\":" + whole(u->beacons) +
               ",\"distress\":" + word(u->distress) + ",\"unread\":" + whole(u->unread) +
               ",\"relay\":" + flag(u->relay) + ",\"limit\":" + whole(u->hop_limit) + ",\"hops\":" + whole(u->hops) + ",\"relayed\":" + whole(u->relayed) +
               ",\"notes\":" + array(u->notes, [this](const Unit::Note& n) {
                   return "[" + std::to_string(n.id) + "," + flag(n.mine) + "," + std::to_string(n.state) + "," + number(static_cast<double>(world.now - n.at) / 1e6) + "," +
                          std::to_string(n.tries) + "," + word(n.text) + "," + std::to_string(n.hops) + "]";
               }) +
               ",\"events\":" + (screens ? array(u->events, [](const std::pair<std::string, int>& e) { return "[" + word(e.first) + "," + std::to_string(e.second) + "]"; }) : "[]") +
               ",\"fragile\":" + flag(p.fragile) + ",\"hours\":" + number(p.hours_left()) + ",\"charge\":" + number(Pcb::volt_charge(p.battery)) +
               ",\"probes\":" + array(u->probes, whole) + ",\"scope\":" +
               array(u->scope, [](const std::deque<float>& line) { return array(line, [](float x) { return number(std::round(x * 1000) / 1000); }); }) +
               ",\"qr\":" + flag(u->qr) + ",\"ap\":" + flag(u->ap) + ",\"ssid\":" + word(u->ssid) + ",\"pass\":" + word(u->pass) +
               ",\"phone\":\"http://127.0.0." + std::to_string(u->node + 1) + ":" + std::to_string(main_port + 1) + "/\"" +
               ",\"pod\":" + flag(u->pod.on()) + ",\"sends\":" + flag(u->mode == SIM_TX) + ",\"sf\":" + std::to_string(u->chip.sf) +
               ",\"wires\":[" + flag(u->wires.first) + "," + flag(u->wires.second) + "]" + ",\"shakes\":" + flag(u->shakes) +
               ",\"sound\":" + array(u->sound, [](const std::pair<int, int>& s) {
                   return "[" + std::to_string(s.first) + "," + std::to_string(s.second) + "]";
               }) +
               ",\"console\":" + word(u->console) + ",\"release\":" + flag(u->release) + ",\"antenna\":" + flag(u->antenna) + ",\"card\":" + flag(!u->card.empty()) +
               ",\"pack\":" + flag(p.pack) + ",\"usb\":" + flag(p.usb) + ",\"switch\":" + flag(p.radio_switch) + ",\"panic\":" + flag(p.panic) +
               ",\"battery\":" + number(p.battery) + ",\"boost\":" + number(p.boost) + ",\"celsius\":" + number(p.celsius) +
               ",\"loop\":" + std::to_string(p.loop) + ",\"cocoon\":" + number(p.cocoon_ohm) + ",\"threshold\":" + number(p.cell_threshold) +
               ",\"v5\":" + number(p.volt("J_C6", "5V")) + ",\"v33\":" + number(p.v33()) + ",\"amp\":" + number(p.pack_amp) +
               ",\"io0\":" + std::to_string(p.esp_mv("0")) + ",\"io1\":" + std::to_string(p.esp_mv("1")) + ",\"q\":[" + flag(p.q1) + "," + flag(p.q2) + "]" +
               ",\"alarms\":" + array(u->alarms, [](const auto& a) { return "[" + word(a.second.first.part) + "," + word(a.second.first.text) + "]"; }) + "}";
        u->sound.clear();
        if (screens) u->events.clear(); // only the page that draws the screens may take them
    }
    const Pcb& p = unit(shown).pcb;
    out += "],\"holes\":[";
    for (int h = 0; h < holes; ++h) out += (h ? "," : "") + (std::isnan(p.hole_volt(h)) ? "null" : number(std::round(p.hole_volt(h) * 1000) / 1000));
    out += "],\"parts\":" + array(p.parts, [&p](const Part& x) {
        return "[" + flag(x.present) + "," + flag(x.reversed) + "," + number(x.value) + "," + number(x.amp()) + "," + number(x.watt) + "," +
               array(x.pins, [](const Pin& n) { return flag(n.soldered); }) + "," + number(p.celsius + x.warm) + "," + flag(x.burnt) + "," +
               number(x.thermal().limit) + "]";
    }) + ",\"copper\":" + array(p.copper, [](const Copper& c) { return c.whole ? number(c.amp) : std::string("null"); }) +
           ",\"shorts\":" + array(p.shorts, [](const std::pair<int, int>& s) {
               return "[" + std::to_string(s.first) + "," + std::to_string(s.second) + "]";
           });
    return out + "}";
}

std::string Bench::check_state() {
    if (!checked) {
        if (!checking.valid()) checking = std::async(std::launch::async, [] { return check_board(); });
        if (checking.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return "{\"running\":true}";
        report = checking.get();
        checked = true;
    }
    return "{\"healthy\":" + array(report.healthy, word) + ",\"faults\":" + array(report.faults, [](const Fault& f) {
        return "[" + std::to_string(f.level) + "," + word(f.what) + "," + word(f.effect) + "," + word(f.command) + "]";
    }) + "}";
}

// ---------------------------------------------------------------- web pages
WebReply serve_bench(Bench& bench, const std::filesystem::path& page, const WebRequest& in) {
    WebReply out;
    const auto header = [&in](const char* name) {
        const auto at = in.headers.find(name);
        return at == in.headers.end() ? std::string() : at->second;
    };
    const std::string origin = header("origin"), id = header("x-page").substr(0, 32);
    const bool guest = in.headers.count("x-guest") != 0;
    if (in.method == "POST") {
        out.body = "{}";
        // Other sites open in the same browser must not press buttons here.
        if ((!origin.empty() && origin != "http://127.0.0.1:" + std::to_string(main_port)) || (guest && id.empty())) {
            out.status = 403;
        } else if (in.path == "/api/do") {
            if (!id.empty() && !bench.steers(id, guest, false)) {
                out.status = 409;
                return out;
            }
            try {
                bench.act(in.body);
            } catch (const std::exception& e) {
                out.status = 400;
                out.body = "{\"error\":" + word(e.what()) + "}";
            }
        } else if (in.path == "/api/take") {
            if (id.empty() || !bench.steers(id, guest, true)) out.status = 409;
        } else if (in.path == "/api/link" && !guest) {
            bench.link = in.body;
        } else if (in.path == "/api/guests" && !guest) {
            bench.guests_steer = in.body == "1";
        } else {
            out.status = 404;
        }
    } else if (in.path == "/api/state") {
        const bool pilot = id.empty() || bench.steers(id, guest, false);
        out.body = "{\"steers\":" + flag(pilot) + ",\"maySteer\":" + flag(!guest || bench.guests_steer) + ",\"watching\":" + std::to_string(bench.watching()) +
                   ",\"guestsSteer\":" + flag(bench.guests_steer) + ",\"link\":" + word(guest ? "" : bench.link) + "," +
                   bench.state(in.query.rfind("2", 0) == 0 ? 2 : 1, pilot && in.query.find("screens") != std::string::npos).substr(1);
    } else if (in.path == "/api/board") {
        out.body = bench.board();
    } else if (in.path == "/api/check") {
        out.body = bench.check_state();
    } else {
        // Only files found next to the page are served, whatever the address says.
        const auto folder = page.parent_path();
        const std::string wanted = in.path == "/" ? page.filename().string() : in.path.substr(1);
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (!entry.is_regular_file() || entry.path().lexically_relative(folder).generic_string() != wanted) continue;
            static const std::map<std::string, std::string> types = {
                {".html", "text/html; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"}, {".css", "text/css; charset=utf-8"},
                {".woff", "font/woff"}, {".svg", "image/svg+xml"}};
            const auto type = types.find(entry.path().extension().string());
            std::ifstream file(entry.path(), std::ios::binary);
            out.body.assign(std::istreambuf_iterator<char>(file), {});
            out.headers["Content-Type"] = type == types.end() ? "application/octet-stream" : type->second;
            return out;
        }
        out.status = 404;
    }
    return out;
}

// The phone joined to the Wi-Fi of the radio: its requests go to the real web server of the firmware.
WebReply serve_phone(Unit& u, const WebRequest& in) {
    WebReply out;
    HttpReply reply;
    if (u.esp.on() && u.ap) {
        const auto header = [&in](const char* name) {
            const auto at = in.headers.find(name);
            return at == in.headers.end() ? std::string() : at->second;
        };
        u.cookie = header("cookie");
        try {
            reply = u.http(in.method, in.path, in.body, !header("x-cyberlink").empty());
        } catch (const PowerOff&) {
        }
    }
    if (reply.status) {
        out.status = reply.status;
        out.body = reply.body;
        out.headers = reply.headers;
        return out;
    }
    out.status = 503;
    out.headers["Content-Type"] = "text/html; charset=utf-8";
    out.body = "<!doctype html><meta charset=utf-8><meta http-equiv=refresh content=3><title>Нет Wi-Fi</title>"
               "<body style='font:18px system-ui;margin:3em'><h1>Рация " + std::to_string(u.node) + " не раздаёт Wi-Fi</h1>"
               "<p>Включите его в меню рации: ручкой выберите «Wi-Fi чат» и нажмите. Страница откроется сама.";
    return out;
}

// ---------------------------------------------------------------- without a window
template <class Expect>
void test_mesh(Expect expect) {
    Bench b(433);
    describe = nullptr;
    const auto text = [&b](const std::string& words, double seconds) { // true if the receipt has come
        b.first.console_line(words);
        for (double t = 0; t < seconds && (b.first.notes.empty() || b.first.notes.back().text != words || !b.first.notes.back().state); t += 0.1) b.run(0.1);
        return !b.first.notes.empty() && b.first.notes.back().text == words && b.first.notes.back().state == 1;
    };
    const auto sooner_or_later = [&text](const std::string& words, double seconds) { // a person repeats what was not delivered
        for (int k = 0; k < 4; ++k) if (text(words + " " + std::to_string(k), seconds)) return true;
        return false;
    };
    b.act("0 distance 50");
    b.run(3);
    b.pair(false);
    b.run(45);
    for (int k = 0; k < 3; ++k) text("near " + std::to_string(k), 20);
    int quietest = 99;
    for (const auto& l : b.air.log) if (l.from == 1 && l.kind == POD_ENV_SECURE_DATA) quietest = l.dbm;
    expect("соседу рядом рация говорит тише: 6 дБм вместо 10", quietest == Air::power(RADIO_POWER_MIN_DBM));

    b.act("0 distance 9000");
    expect("на 9 км напрямую связи нет", !text("direct", 40));
    b.act("0 stations 3"); // 2.25 km apart
    b.run(1);
    const bool came = sooner_or_later("over three pods", 60) && sooner_or_later("the way is known", 60);
    b.run(3);
    expect("через три платы сообщение доходит, рация пишет, через сколько", came && b.first.hops == b.first.notes.back().hops && b.first.notes.back().hops > 0 && b.first.notes.back().hops <= 3);
    expect("путь на сцене тот же, что в прошивке", static_cast<int>(b.way.size()) == b.first.notes.back().hops + 2 && b.way.front() == 2 && b.way.back() == 1);
    expect("платы считают пересланное", b.stations[1].helped > 0);
    b.act("0 station 1");
    expect("без средней платы пути нет", !text("one is off", 60));
    b.act("0 station 1");
    expect("плата вернулась, путь найден снова", sooner_or_later("one is back", 60));
    b.act("0 hops 1");
    b.run(3);
    expect("предел раций по пути действует", b.first.hop_limit == 1 && !text("too far", 60));
    b.act("0 hops 10");
    b.act("0 stations 10");
    b.act("0 distance 22000");
    b.run(1);
    expect("цепочка из десяти плат", sooner_or_later("ten", 90) && b.first.notes.back().hops >= 8);
    Json::parse(b.state(1, true));

    // Both batteries of the second radio die: it is as new. One alive battery keeps the keys.
    b.act("0 stations 0");
    b.act("0 distance 50");
    b.act("2 pack 0");
    b.run(30);
    b.act("2 pack 1");
    b.run(4);
    expect("пока жива CR2032, ключи остаются", b.second.vault == "locked");
    b.act("2 remove BT_CR2032");
    b.act("2 pack 0");
    b.run(10);
    b.act("2 remove BT_CR2032");
    b.act("2 pack 1");
    b.run(4);
    expect("сели обе батареи выключенной рации: она как новая", b.second.vault == "new" && b.second.why == "BATTERIES_EMPTY");
    b.pair(false);
    b.run(45);
    b.act("2 remove BT_CR2032");
    b.act("2 battery 3.0");
    b.run(60);
    expect("садятся на ходу: ключи стёрты", b.second.vault == "erased" && b.second.why == "BATTERIES_EMPTY");
}

int self_test() {
    int failures = 0;
    const auto expect = [&failures](const char* what, bool good) {
        std::cout << (good ? "  ok    " : "  FAIL  ") << what << "\n";
        failures += !good;
    };
    Bench b(868);
    describe = nullptr;
    const auto shows = [](Unit& u, const char* text) { return u.screen_has(text); };
    const auto linked = [&b] { return b.first.status().find("E2EE=1") != std::string::npos && b.second.status().find("E2EE=1") != std::string::npos; };
    b.run(3);
    expect("обе рации включились от платы", b.first.esp.on() && b.second.esp.on() && b.first.pod.on());
    b.pair(false);
    b.run(45);
    expect("рации сопряжены", linked());
    b.first.console_line("hello");
    b.run(8);
    expect("сообщение дошло", shows(b.second, "hello") && shows(b.first, "Доставлено"));
    expect("новый экран знает о доставке", !b.first.notes.empty() && b.first.notes.back().state == 1 && !b.second.notes.empty() && b.second.notes.back().text == "hello");

    b.act("1 modern 1");
    const auto touched = [&b](const char* what) {
        for (const auto& e : b.first.events) if (e.first == what) return true;
        return false;
    };
    const auto press = [&b](double seconds) {
        b.act("1 knob 1");
        b.run(seconds);
        b.act("1 knob 0");
        b.run(0.2);
    };
    b.act("1 turn 1"); // lights the screen
    b.run(0.5);
    b.first.events.clear();
    int right = 0, left = 0;
    for (int way : {1, -1, -1, 1, 1, -1}) {
        b.act("1 turn " + std::to_string(way));
        b.run(0.05);
    }
    for (const auto& e : b.first.events) (e.second > 0 ? right : left) += e.second;
    expect("ни один щелчок ручки не теряется, даже при развороте", right == 3 && left == -3);
    press(0.1);
    expect("ручка доходит до нового экрана через плату", touched("turn") && touched("ok") && !touched("hold"));
    press(1.3);
    expect("долгое нажатие отличается от короткого", touched("hold"));
    b.first.events.clear();
    b.act("1 pin J_EC11 3");
    press(0.1);
    expect("с отпаянным проводом SW нажатия нет", !touched("ok"));
    b.act("1 repair");
    b.act("1 modern 0");

    b.act("2 sos");
    b.run(12);
    expect("SOS со второй рации слышен на первой", b.second.beacon && !b.first.distress.empty());
    b.act("2 sos");
    b.run(6);
    expect("маяк SOS выключается", !b.second.beacon);
    b.pair(true);
    b.run(30);
    expect("новый обмен ключами при живом канале", linked() && std::any_of(b.air.log.begin(), b.air.log.end(), [&b](const auto& l) { return l.kind == 0xE3 && l.at > static_cast<double>(b.world.now) / 1e6 - 30; }));

    b.act("1 reverse D_F1");
    b.second.console_line("beep");
    b.run(4);
    expect("перегрузка во время писка остаётся в списке тревог", !b.first.alarms.empty());
    b.act("1 repair");

    b.act("1 panic 1");
    b.run(1);
    expect("PANIC стирает ключи", b.first.loop_mv < 120 && b.first.status().find("Vault=Zeroized") != std::string::npos);
    b.act("1 panic 0");

    b.act("2 remove R_RX"); // the pod answers into nothing
    b.run(20);
    expect("без R_RX рация теряет радиоплату", shows(b.second, "не отвечает"));
    b.act("2 repair");
    b.run(15);
    expect("после ремонта радиоплата вернулась", !shows(b.second, "не отвечает"));

    {
        Air air;
        const auto reach = [&air](int where, double height, int sf) {
            air.place = where;
            air.height = height;
            return air.reach(10, sf);
        };
        const double field = reach(Air::Field, 1.5, 7);
        expect("в поле без преград предел SF7 около 3,5 км", std::abs(field - 3456) < 40);
        expect("SF9 на 5 дБ чувствительнее: дальше на треть", std::abs(reach(Air::Field, 1.5, 9) / field - 1.334) < 0.01);
        expect("лес ближе поля, город ближе леса", reach(Air::Forest, 1.5, 7) < field && reach(Air::City, 1.5, 7) < reach(Air::Forest, 1.5, 7));
        expect("поднятые антенны дают больше", reach(Air::Field, 10, 7) > 5 * field);
        expect("горизонт ограничивает связь между вершинами", reach(Air::Peaks, 1.5, 9) < 170000);
    }

    const auto keys = b.second.nvs.size();
    b.act("2 pack 0");
    b.run(1);
    expect("без батареи рация гаснет", !b.second.esp.on() && !b.second.light);
    b.act("2 pack 1");
    b.run(3);
    expect("после возврата батареи включается, ключи целы", b.second.esp.on() && keys && b.second.nvs.size() == keys);

    b.act("0 distance 60000");
    b.air.log.clear();
    b.second.console_line("/pin 1234");
    b.first.console_line("far away");
    b.run(5);
    expect("на 60 км пакеты теряются", !b.air.log.empty() && std::all_of(b.air.log.begin(), b.air.log.end(), [](const auto& l) { return l.lost; }));

    b.second.crash = "test"; // a crash of the firmware stays inside one radio
    b.run(1);
    expect("падение одной рации не останавливает стенд", !b.second.esp.on() && b.first.esp.on());
    b.act("2 reset");
    b.run(2);
    expect("сброс поднимает её снова", b.second.esp.on());
    for (const char* bad : {"", "3 knob 1", "1 copper 9999", "1 pin R_RX 7", "1 battery nan", "1 value R_RX -5", "0 speed 1e9", "1 short 1 5000"}) {
        bool refused = false;
        try {
            b.act(bad);
        } catch (const std::exception&) {
            refused = true;
        }
        expect(("отклонена команда '" + std::string(bad) + "'").c_str(), refused);
    }
    Json::parse(b.state(1, true));
    Json::parse(b.board());
    expect("управляет одна страница, вторая смотрит", b.steers("one", false, false) && !b.steers("two", false, false) && b.steers("one", false, false));
    expect("вторая может взять управление", b.steers("two", false, true) && !b.steers("one", false, false));
    expect("гость без разрешения только смотрит", !b.steers("guest", true, true) && b.watching() == 1 && b.steers("two", false, false));
    b.guests_steer = true;
    expect("с разрешением гость берёт управление, но не отнимает сам", !b.steers("guest", true, false) && b.steers("guest", true, true));
    test_mesh(expect);
    return failures ? 1 : 0;
}

int print_check() {
    const Report r = check_board();
    static const char* titles[] = {"ПОРТИТ ДЕТАЛИ", "СТИРАЕТ КЛЮЧИ", "НЕТ ЗАЩИТЫ", "НЕ РАБОТАЕТ", "НЕЗАМЕТНО"};
    std::cout << "Исправная плата:\n";
    for (const auto& h : r.healthy) std::cout << "  - " << h << "\n";
    int shown = -1;
    for (const auto& f : r.faults) {
        if (f.level != shown) std::cout << "\n" << titles[shown = f.level] << "\n";
        std::cout << "  " << f.what << ": " << f.effect << "\n";
    }
    return 0;
}

} // namespace

int main(int count, char** words) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    if (count < 5) {
        std::cerr << "usage: simulator <esp> <release esp> <pod> <index.html> [--check | --test | port]; run tools/simulator.py\n";
        return 2;
    }
    lab_library = words[1];
    release_library = words[2];
    Radio::esp_library = lab_library;
    Radio::pod_library = words[3];
    const std::filesystem::path page = words[4];
    const std::string way = count > 5 ? words[5] : "";
    scenario = "simulator";
    if (way == "--check") return print_check();
    if (way == "--test") return self_test();
    if (!way.empty()) main_port = static_cast<uint16_t>(std::clamp(std::atoi(way.c_str()), 1024, 65000));

    Bench bench(static_cast<uint32_t>(std::chrono::system_clock::now().time_since_epoch().count()));
    describe = nullptr;
    WebServer server;
    try {
        server.listen("127.0.0.1", main_port, [&](const WebRequest& in) { return serve_bench(bench, page, in); });
        server.listen("127.0.0.2", static_cast<uint16_t>(main_port + 1), [&](const WebRequest& in) { return serve_phone(bench.first, in); });
        server.listen("127.0.0.3", static_cast<uint16_t>(main_port + 1), [&](const WebRequest& in) { return serve_phone(bench.second, in); });
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    std::cout << "http://127.0.0.1:" << main_port << "/" << std::endl;
    auto last = std::chrono::steady_clock::now();
    double owed = 0; // microseconds of the world that must still pass
    for (;;) {
        server.poll(5);
        const auto now = std::chrono::steady_clock::now();
        owed += std::chrono::duration<double, std::micro>(now - last).count() * bench.speed;
        last = now;
        for (int k = 0; k < 20 && owed > 0; ++k) {
            const int64_t before = bench.world.now;
            bench.advance();
            owed -= static_cast<double>(bench.world.now - before);
        }
        owed = std::min(owed, 200000.0); // a slow computer runs slower instead of freezing
    }
}
