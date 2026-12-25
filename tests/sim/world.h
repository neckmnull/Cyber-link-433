// Two or more complete radios on one computer: real ESP32 application, real web server, real pod
// firmware. Only the chips, the wires, the screen and the air are played by this file.
// Time is simulated, chips take turns, and one seed always gives the same run.
#pragma once

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <thread>
#include <utility>

#include "board.h"
extern "C" {
#include "pod_hal.h"
}

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#undef near
#undef far
#else
#include <dlfcn.h>
#include <unistd.h>
#endif

inline std::string scenario;
inline std::function<void()> describe; // what the radios of the current scenario show
inline const bool trace = std::getenv("SIM_TRACE") != nullptr; // prints every packet
[[noreturn]] inline void stop_test(const std::string& what, const char* file, int line) {
    if (describe) std::exchange(describe, nullptr)();
    std::fflush(stdout);
    std::fprintf(stderr, "FAIL [%s] %s:%d: %s\n", scenario.c_str(), file, line, what.c_str());
    std::fflush(stderr);
    std::_Exit(1);
}
#define CHECK(condition) \
    do { if (!(condition)) stop_test(#condition, __FILE__, __LINE__); } while (0)
#define CHECK_TEXT(condition, text) \
    do { if (!(condition)) stop_test(std::string(#condition) + "  <- " + (text), __FILE__, __LINE__); } while (0)

// ---------------------------------------------------------------- a loaded firmware
class Image {
public:
    explicit Image(const std::filesystem::path& original) {
        static int copies = 0;
        file_ = original;
#ifdef _WIN32
        const auto process = GetCurrentProcessId();
#else
        const auto process = getpid();
#endif
        file_ += "." + std::to_string(process) + "." + std::to_string(++copies);
        std::filesystem::copy_file(original, file_, std::filesystem::copy_options::overwrite_existing);
#ifdef _WIN32
        handle_ = reinterpret_cast<void*>(LoadLibraryW(file_.c_str()));
#else
        handle_ = dlopen(file_.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!handle_) std::fprintf(stderr, "%s\n", dlerror());
#endif
        CHECK_TEXT(handle_ != nullptr, original.string());
    }
    ~Image() {
#ifdef _WIN32
        FreeLibrary(static_cast<HMODULE>(handle_));
#else
        dlclose(handle_);
#endif
        std::error_code ignored;
        std::filesystem::remove(file_, ignored);
    }
    template <class F>
    F* get(const char* name) {
#ifdef _WIN32
        void* p = reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(handle_), name));
#else
        void* p = dlsym(handle_, name);
#endif
        CHECK_TEXT(p != nullptr, name);
        return reinterpret_cast<F*>(p);
    }

private:
    std::filesystem::path file_;
    void* handle_ = nullptr;
};

// ---------------------------------------------------------------- a chip with its own endless loop
struct PowerOff {};

class Chip {
public:
    int64_t now = 0, wake = 0; // microseconds
    ~Chip() { stop(); }
    bool on() const { return thread_.joinable(); }
    void start(int64_t at, std::function<void()> body) {
        now = wake = at;
        off_ = done_ = turn_ = false;
        thread_ = std::thread([this, body] {
            try {
                await();
                body();
            } catch (const PowerOff&) {
            }
            const std::lock_guard<std::mutex> hold(mutex_);
            done_ = true;
            turn_ = false;
            changed_.notify_all();
        });
    }
    void resume() { // until it sleeps again
        std::unique_lock<std::mutex> hold(mutex_);
        turn_ = true;
        changed_.notify_all();
        changed_.wait(hold, [this] { return !turn_; });
    }
    void sleep(int64_t until) { // called by the chip itself
        wake = until;
        {
            const std::lock_guard<std::mutex> hold(mutex_);
            turn_ = false;
            changed_.notify_all();
        }
        await();
        now = std::max(now, wake);
    }
    void stop() {
        if (!on()) return;
        off_ = true;
        if (!done_) resume();
        thread_.join();
    }

private:
    void await() {
        std::unique_lock<std::mutex> hold(mutex_);
        changed_.wait(hold, [this] { return turn_; });
        if (off_) throw PowerOff{};
    }
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable changed_;
    bool turn_ = false, off_ = false, done_ = false;
};

// ---------------------------------------------------------------- JSON, strict enough to catch bad output
struct Json {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool yes = false;
    double number = 0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> fields;

    const Json& operator[](const std::string& key) const {
        for (const auto& f : fields) if (f.first == key) return f.second;
        static const Json none;
        return none;
    }
    static Json parse(const std::string& s) {
        size_t at = 0;
        Json v = value(s, at);
        CHECK_TEXT(at == s.size(), s);
        return v;
    }

private:
    static Json value(const std::string& s, size_t& at) {
        CHECK_TEXT(at < s.size(), s);
        Json v;
        const char c = s[at];
        if (c == '{' || c == '[') {
            v.type = c == '{' ? Object : Array;
            const char end = c == '{' ? '}' : ']';
            ++at;
            while (s[at] != end) {
                std::string key;
                if (c == '{') {
                    key = string(s, at);
                    CHECK_TEXT(s[at] == ':', s);
                    ++at;
                }
                Json item = value(s, at);
                if (c == '{') v.fields.emplace_back(key, item);
                else v.items.push_back(item);
                CHECK_TEXT(s[at] == ',' || s[at] == end, s.substr(0, at + 1));
                if (s[at] == ',') ++at;
            }
            ++at;
        } else if (c == '"') {
            v.type = String;
            v.text = string(s, at);
        } else if (s.compare(at, 4, "true") == 0 || s.compare(at, 5, "false") == 0) {
            v.type = Bool;
            v.yes = c == 't';
            at += v.yes ? 4 : 5;
        } else if (s.compare(at, 4, "null") == 0) {
            at += 4;
        } else {
            v.type = Number;
            size_t used = 0;
            try {
                v.number = std::stod(s.substr(at), &used);
            } catch (const std::exception&) {
                CHECK_TEXT(false, s.substr(at, 40));
            }
            at += used;
        }
        return v;
    }
    static std::string string(const std::string& s, size_t& at) {
        CHECK_TEXT(s[at] == '"', s.substr(at, 40));
        std::string out;
        for (++at; s[at] != '"'; ++at) {
            CHECK_TEXT(at < s.size() && static_cast<unsigned char>(s[at]) >= 0x20, s);
            if (s[at] != '\\') {
                out += s[at];
                continue;
            }
            const char e = s[++at];
            if (e == 'u') {
                out += '?';
                at += 4;
            } else {
                CHECK_TEXT(std::string("\"\\/bfnrt").find(e) != std::string::npos, s);
                out += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
            }
        }
        ++at;
        return out;
    }
};

// ---------------------------------------------------------------- the air
struct Radio;

struct Packet {
    uint64_t id;
    Radio* from; // null: a stranger
    int sf;
    uint32_t freq_hz;
    std::vector<uint8_t> data;
    // An air packet of pod_mesh.h: 11 bytes, then 0xE1 message, 0xE2 receipt, 0xE3 pairing, 0xE7 SOS, 0xEC "got it".
    int kind() const { return data.size() > 11 ? data[11] : 0; }
    int hops() const { return data.size() > 1 ? data[1] & 15 : 0; }
};

// SX1268: explicit header, CRC, preamble 8, coding rate 4/5, 125 kHz.
inline double airtime_ms(size_t size, int sf) {
    const double n = std::max(0.0, 8.0 * static_cast<double>(size) - 4.0 * sf + 28 + 16);
    return (12.25 + 8 + 5 * std::ceil(n / (4.0 * sf))) * (1 << sf) / 125.0;
}

struct World {
    explicit World(uint32_t seed = 1) : rng(seed) {
        describe = [this] { print(); };
    }
    ~World() { describe = nullptr; }

    int64_t now = 0;
    std::multimap<int64_t, std::function<void()>> events;
    std::vector<Radio*> radios;
    std::mt19937 rng;
    unsigned loss = 0;                           // percent of packets that nobody hears
    bool hear7 = true, hear9 = true;             // is the distance short enough for this speed
    std::function<int(int from, int to)> link;   // SNR between two radios by their place, below -20: too far
    std::function<int(int from, int to)> rssi;   // dBm of the last packet between two radios, by their place
    std::function<bool(const Packet&)> lose;     // loses chosen packets
    std::function<void(const Packet&)> overhear; // a stranger's receiver
    int espnow_rssi = -30;
    uint64_t last_id = 0;

    void at(int64_t t, std::function<void()> f) { events.emplace(std::max(t, now), std::move(f)); }
    void transmit(Radio* from, int sf, uint32_t freq_hz, const std::vector<uint8_t>& data, int64_t start);
    void run(int64_t ms);
    void print() const;
    template <class Condition>
    bool until(Condition condition, int64_t ms) {
        for (int64_t t = 0; t < ms; t += 100) {
            if (condition()) return true;
            run(100);
        }
        return condition();
    }

private:
    bool step(int64_t limit);
};

// ---------------------------------------------------------------- one radio: ESP32-C6 + pod
struct Radio : EspBoard {
    static inline std::filesystem::path esp_library, pod_library;

    Radio(World& world, int number, int spot = 0) : w(world), node(number), place(spot ? spot : number) {
        chip.self = this;
        chip.unique = static_cast<uint32_t>(place) * 2654435761U;
        chip.tick_ms = [](void* s) { return static_cast<uint32_t>(static_cast<Radio*>(s)->pod.now / 1000); };
        chip.idle = [](void* s) {
            auto& r = *static_cast<Radio*>(s);
            r.chip.entropy = r.w.rng();
            r.pod.sleep(r.pod.now + (r.pod.now - r.pod_active < 300000 ? 1000 : 20000));
        };
        chip.uart_tx = [](void* s, const uint8_t* data, uint16_t size) {
            auto& r = *static_cast<Radio*>(s);
            r.pod.now += size * 87;
            r.w.at(r.pod.now, [&r, bytes = std::vector<uint8_t>(data, data + size)] { r.give_esp(bytes); });
        };
        chip.mode = [](void* s, int mode) { static_cast<Radio*>(s)->set_mode(mode); };
        give_number(place);
        w.radios.push_back(this);
    }
    ~Radio() override {
        power_off();
        pod_off();
        w.radios.erase(std::find(w.radios.begin(), w.radios.end(), this));
    }

    World& w;
    const int node;  // 1 or 2 in its pair
    const int place; // its own number in the whole network
    Chip esp, pod;
    sim_pod_t chip{};
    std::string cookie;
    int64_t uptime_us = 0; // the clock at power-on, to test its overflow

    void give_number(int n) { // as sector() of tools/radio_number.py
        number = {'C', 'L', 'N', 'O', static_cast<uint8_t>(n), static_cast<uint8_t>(n >> 8), static_cast<uint8_t>(~n), static_cast<uint8_t>(~n >> 8)};
    }

    // ---- power
    void power_on() {
        if (!pod.on()) pod_on();
        power_off();
        shown.clear();
        light = ap = espnow = vibro = false;
        tone = 0;
        to_esp.clear();
        cookie.clear();
        booted = w.now;
        esp_image = std::make_unique<Image>(esp_library);
        const auto run = esp_image->get<void(EspBoard*)>("sim_esp_run");
        esp.start(w.now, [this, run] { run(this); });
        w.run(800);
    }
    void power_off() {
        esp.stop();
        esp_image.reset();
        light = ap = espnow = false;
    }
    void pod_on() {
        pod_image = std::make_unique<Image>(pod_library);
        const auto run = pod_image->get<void(sim_pod_t*)>("sim_pod_run");
        pod.start(w.now, [this, run] { run(&chip); });
    }
    void pod_off() {
        pod.stop();
        pod_image.reset();
        locked = sending = 0;
        mode = SIM_STANDBY;
    }

    // ---- what a person or a phone does
    HttpReply http(const std::string& method, const std::string& path, const std::string& body = "", bool csrf = true) {
        esp.now = std::max(esp.now, w.now);
        const HttpRequest in{method, path, body, cookie, csrf};
        HttpReply out;
        esp_image->get<void(const HttpRequest*, HttpReply*)>("sim_esp_http")(&in, &out);
        if (!out.set_cookie.empty()) cookie = out.set_cookie;
        return out;
    }
    int post(const std::string& path, const std::string& body = "") { return http("POST", path, body).status; }
    Json state() {
        const auto reply = http("GET", "/api/state");
        CHECK_TEXT(reply.status == 200, std::to_string(reply.status));
        return Json::parse(reply.body);
    }
    std::string command(const std::string& text) {
        esp.now = std::max(esp.now, w.now);
        const size_t before = console.size();
        esp_image->get<void(const char*)>("sim_esp_command")(text.c_str());
        return console.substr(before);
    }
    void press(bool EspBoard::*button, int64_t ms = 100) {
        catch_up();
        this->*button = true;
        w.run(ms);
        this->*button = false;
        w.run(100);
    }
    void turn(int steps) {
        catch_up();
        turns = steps;
        w.run(100);
    }
    bool turn_to(const std::string& text) { // of the menu
        for (int k = 0; k < 24 && !screen_has(text); ++k) turn(1);
        return screen_has(text);
    }
    void catch_up() { // a person waits until the screen has changed
        if (esp.now > w.now) w.run((esp.now - w.now) / 1000 + 1);
    }
    void enter_pin(const std::string& digits) { // the wheel starts at 0
        w.run(60); // the screen follows
        if (screen_has("192.168.4.1") || !light) press(&EspBoard::ok); // the first touch only closes the QR code or lights the screen
        int at_digit = 0;
        for (char c : digits) {
            if (c - '0' != at_digit) turn(c - '0' - at_digit);
            at_digit = c - '0';
            press(&EspBoard::ok);
        }
    }
    bool screen_has(const std::string& text) const { return shown.find(text) != std::string::npos; }
    // Status of the last message with this text, "" if there is none.
    std::string status_of(const std::string& text) {
        std::string found;
        const Json now = state();
        for (const auto& m : now["msgs"].items) if (m["text"].text == text) found = m["st"].text;
        return found;
    }
    int count_of(const std::string& text, const std::string& status) {
        int n = 0;
        const Json now = state();
        for (const auto& m : now["msgs"].items) n += m["text"].text == text && m["st"].text == status;
        return n;
    }

    // ---- EspBoard
    int64_t now_us() override { return esp.now - booted + uptime_us; }
    void spend_us(uint32_t us) override { esp.now += us; }
    int uart_read(uint8_t* out, size_t max, uint32_t wait_ms) override {
        const uint32_t ticks = wait_ms / 10; // FreeRTOS counts in 10 ms
        if (to_esp.empty()) {
            if (ticks == 0 && ++spins > 500) fault("the main loop never sleeps: the console and the idle task starve");
            if (ticks != 0) spins = 0;
            listening = true;
            esp.sleep(esp.now + (ticks ? ticks * 10000 : 50));
            listening = false;
        } else {
            esp.sleep(esp.now + 100);
        }
        const size_t n = std::min(max, to_esp.size());
        std::copy_n(to_esp.begin(), n, out);
        to_esp.erase(to_esp.begin(), to_esp.begin() + static_cast<long>(n));
        return static_cast<int>(n);
    }
    void uart_write(const uint8_t* data, size_t size) override {
        wire_free = std::max(wire_free, esp.now) + static_cast<int64_t>(size) * 87;
        w.at(wire_free, [this, bytes = std::vector<uint8_t>(data, data + size)] { give_pod(bytes); });
    }
    void espnow_send(const uint8_t* data, size_t size) override {
        w.at(esp.now + 2000, [this, bytes = std::vector<uint8_t>(data, data + size)] {
            for (Radio* r : w.radios) {
                if (r == this || !r->espnow || !r->esp.on() || w.rng() % 100 < w.loss) continue;
                r->esp.now = std::max(r->esp.now, w.now);
                r->esp_image->get<void(const uint8_t*, int, int)>("sim_esp_espnow")(
                    bytes.data(), static_cast<int>(bytes.size()), w.espnow_rssi);
            }
        });
    }
    uint32_t random() override { return w.rng(); }
    void fault(const std::string& what) override {
        stop_test("radio " + std::to_string(node) + ": " + what, "firmware", 0);
    }

    // ---- wires; also used to inject noise
    void give_esp(const std::vector<uint8_t>& bytes) {
        for (uint8_t b : bytes) {
            if (to_esp.size() < 1024) to_esp.push_back(b);
        }
        if (listening) esp.wake = std::min(esp.wake, std::max(w.now, esp.now));
    }
    // What the pod shows on the back: battery, texts on their way, new ones; 255 = unknown.
    std::array<int, 3> rear() {
        const unsigned x = pod_image->get<unsigned()>("sim_pod_rear")();
        return {static_cast<int>(x & 255U), static_cast<int>(x >> 8 & 255U), static_cast<int>(x >> 16 & 255U)};
    }
    void give_pod(const std::vector<uint8_t>& bytes) {
        if (!pod.on()) return;
        const auto irq = pod_image->get<void(uint8_t)>("sim_pod_uart");
        for (uint8_t b : bytes) irq(b);
        poke_pod();
    }

    // ---- SX1268
    int mode = SIM_STANDBY;
    uint64_t locked = 0, sending = 0;
    bool spoiled = false;

    void hear(const Packet& p, double symbol_us, int snr) {
        if (!pod.on() || mode != SIM_RX || chip.sf != p.sf || chip.freq_hz != p.freq_hz) return;
        if (locked) {
            spoiled = true;
            return;
        }
        locked = p.id;
        spoiled = false;
        chip.snr = static_cast<int8_t>(snr);
        chip.irq |= SX126X_IRQ_PREAMBLE_DETECTED;
        poke_pod();
        w.at(w.now + static_cast<int64_t>(8 * symbol_us), [this, id = p.id] {
            if (locked == id) chip.irq |= SX126X_IRQ_HEADER_VALID;
        });
    }
    void finish(const Packet& p) {
        if (!pod.on() || locked != p.id) return;
        locked = 0;
        mode = SIM_STANDBY;
        chip.length = static_cast<uint8_t>(p.data.size());
        if (spoiled) {
            chip.irq |= SX126X_IRQ_CRC_ERROR | SX126X_IRQ_RX_DONE;
        } else {
            std::copy(p.data.begin(), p.data.end(), chip.buffer);
            chip.rssi = static_cast<int8_t>(p.from && w.rssi ? w.rssi(p.from->place, place) : -61);
            chip.irq |= SX126X_IRQ_RX_DONE;
        }
        interrupt();
    }
    void sent(uint64_t id) {
        if (!pod.on() || sending != id) return;
        sending = 0;
        mode = SIM_STANDBY;
        chip.irq |= SX126X_IRQ_TX_DONE;
        interrupt();
    }

private:
    void set_mode(int next) {
        mode = next;
        locked = sending = 0;
        if (next != SIM_TX) return;
        const std::vector<uint8_t> data(chip.buffer, chip.buffer + chip.length);
        w.transmit(this, chip.sf, chip.freq_hz, data, std::max(pod.now, w.now));
        sending = w.last_id;
    }
    void interrupt() {
        if (chip.irq & chip.irq_mask) pod_image->get<void()>("sim_pod_dio1")();
        poke_pod();
    }
    void poke_pod() {
        pod_active = w.now;
        pod.wake = std::min(pod.wake, std::max(w.now, pod.now));
    }

    std::unique_ptr<Image> esp_image, pod_image;
    std::deque<uint8_t> to_esp;
    bool listening = false;
    unsigned spins = 0;
    int64_t booted = 0, wire_free = 0, pod_active = 0;
};

inline void World::transmit(Radio* from, int sf, uint32_t freq_hz, const std::vector<uint8_t>& data, int64_t start) {
    const Packet p{++last_id, from, sf, freq_hz, data};
    const double symbol_us = (1 << sf) * 8.0;
    const int64_t end = start + static_cast<int64_t>(airtime_ms(data.size(), sf) * 1000);
    if (overhear) overhear(p);
    const bool chosen = lose && lose(p);
    if (trace) {
        const auto at = [&p](size_t k) { return p.data.size() > k ? unsigned{p.data[k]} : 0U; };
        std::printf("%9.3f s  radio %d  SF%d  %02x  %zu bytes  hops %d+%u  %02x%02x>%02x%02x  salt %02x  %02x%02x>%02x%02x%s\n", static_cast<double>(start) / 1e6,
                    from ? from->place : 0, sf, static_cast<unsigned>(p.kind()), data.size(), p.hops(), at(1) >> 4, at(4), at(3),
                    at(6), at(5), at(2), at(10), at(9), at(8), at(7), chosen ? "  LOST" : "");
    }
    for (Radio* r : radios) {
        if (r == from || chosen || rng() % 100 < loss) continue;
        if (from && !(sf == 7 ? hear7 : hear9)) continue;
        const int snr = from && link ? link(from->place, r->place) : 9;
        if (snr < -20) continue;
        at(start + static_cast<int64_t>(6 * symbol_us), [r, p, symbol_us, snr] { r->hear(p, symbol_us, snr); });
        at(end, [r, p] { r->finish(p); });
    }
    if (from) at(end, [from, id = p.id] { from->sent(id); });
}

inline bool World::step(int64_t limit) {
    Chip* next = nullptr;
    int64_t t = limit;
    for (Radio* r : radios) {
        for (Chip* c : {&r->esp, &r->pod}) {
            if (c->on() && std::max(c->wake, c->now) < t) {
                next = c;
                t = std::max(c->wake, c->now);
            }
        }
    }
    if (!events.empty() && events.begin()->first <= t) {
        const auto event = events.begin()->second;
        now = std::max(now, events.begin()->first);
        events.erase(events.begin());
        event();
        return true;
    }
    now = std::max(now, t);
    if (!next) return false;
    next->resume();
    return true;
}

inline void World::run(int64_t ms) {
    const int64_t end = now + ms * 1000;
    while (step(end)) {
    }
}

inline void World::print() const {
    std::printf("at %.3f s, loss %u %%\n", static_cast<double>(now) / 1e6, loss);
    for (const Radio* r : radios) {
        std::printf("radio %d (SF%d, light %d)\n", r->place, r->chip.sf, r->light);
        std::printf("  | %s\n", r->shown.c_str());
    }
}
