// A hundred radio pods in one place: the real rules of pod_mesh.h, an air with distance, fading and
// collisions, and people who write to each other in pairs the way the ESP32 does it.
//   mesh-network-tests [seeds] [minutes]
#include "pod_mesh.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <random>
#include <vector>

namespace {

using Bytes = std::vector<uint8_t>;

struct Setup {
    int devices = 100;
    double side = 3.0;          // of the square, in distances of a certain connection
    double pause_s = 300;       // between two messages of one person
    double minutes = 30;
    double moving = 0;          // speed of everybody, sides of the square per hour
    bool routes = true;         // false: every packet goes to everybody
    bool restart = false;       // everybody is switched on within half a minute instead of five
    int silent = 0;             // pods that are switched off after a third of the time
    uint32_t seed = 1;
};

struct Result {
    unsigned sent = 0, delivered = 0, shown = 0, twice = 0, attempts = 0, on_air = 0, floods = 0, met = 0, quiet = 0, all = 0;
    double latency_s = 0, busy = 0, hops = 0;
    unsigned calm_sent = 0, calm_delivered = 0; // written when everybody has been there for a while
    static double part(unsigned some, unsigned all_) { return all_ ? 100.0 * some / all_ : 100; }
};

struct Air {
    Bytes data;
    int from;
    uint32_t start, end;
};

struct Node {
    // pod
    pod_mesh_t mesh;
    pod_backoff_t backoff{};
    std::deque<Bytes> own;      // frames from the ESP32
    uint32_t tx_until = 0;
    int locked = -1;            // packet being received
    bool spoiled = false;
    double level = 0;
    bool on = true;
    // person and ESP32
    int friend_ = 0;
    uint32_t next_text = 0;
    bool waiting = false;
    Bytes text;
    uint32_t wrote = 0, timeout = 0;
    int attempts = 0;
    unsigned path = 0;
    uint32_t counter = 0, last_shown = 0;
    uint32_t call_at = 0;       // ResumeSession: calls the friend until it answers
    int calls = 0;
    bool linked = false;
    std::deque<std::pair<uint32_t, Bytes>> desk; // what the ESP32 will do a little later
    double x = 0, y = 0, dx = 0, dy = 0;
};

class Network {
public:
    explicit Network(const Setup& s) : setup(s), rng(s.seed), nodes(static_cast<size_t>(s.devices)) {
        const size_t n = nodes.size();
        shadow.assign(n * n, 0);
        std::normal_distribution<double> hills(0, 4);
        for (size_t a = 0; a < n; ++a) for (size_t b = 0; b < a; ++b) shadow[a * n + b] = shadow[b * n + a] = hills(rng);
        for (size_t k = 0; k < n; ++k) {
            Node& node = nodes[k];
            pod_mesh_init(&node.mesh, 0, rng());
            node.x = unit() * s.side;
            node.y = unit() * s.side;
            const double way = unit() * 6.28318;
            node.dx = std::cos(way) * s.moving * s.side / 3600;
            node.dy = std::sin(way) * s.moving * s.side / 3600;
            node.friend_ = static_cast<int>(k ^ 1);
            pod_mesh_rename(&node.mesh, static_cast<uint16_t>(1 + rng() % 65535));
            node.next_text = static_cast<uint32_t>(unit() * s.pause_s * 1000);
            node.call_at = static_cast<uint32_t>(unit() * (s.restart ? 30000 : 300000));
        }
    }

    Result run() {
        const uint32_t end = static_cast<uint32_t>(setup.minutes * 60000);
        for (now = 1; now < end + 60000; ++now) {
            if (now % 1000 == 0) second(now >= end);
            while (!ends.empty() && ends.front().first <= now) {
                const int id = ends.front().second;
                ends.pop_front();
                finish(id);
            }
            for (size_t k = 0; k < nodes.size(); ++k) step(static_cast<int>(k));
        }
        result.latency_s /= std::max(1U, result.delivered);
        result.hops /= std::max(1U, result.delivered);
        result.busy = 100 * busy_ms / static_cast<double>(end) / static_cast<double>(nodes.size());
        return result;
    }

    static constexpr uint32_t settled = 600000;

private:
    Setup setup;
    std::mt19937 rng;
    std::vector<Node> nodes;
    std::vector<double> shadow;
    std::deque<Air> air;        // recent packets, by number
    int first = 0;
    std::deque<std::pair<uint32_t, int>> ends; // sorted
    uint32_t now = 0;
    double busy_ms = 0;
    Result result;

    double unit() { return std::uniform_real_distribution<double>(0, 1)(rng); }
    Air& packet(int id) { return air[static_cast<size_t>(id - first)]; }

    // SNR in dB. At distance 1 half of the packets are 6 dB above the limit of SF7.
    double snr(int a, int b) {
        const Node &p = nodes[static_cast<size_t>(a)], &q = nodes[static_cast<size_t>(b)];
        const double d = std::max(0.02, std::hypot(p.x - q.x, p.y - q.y));
        return -1.5 - 40 * std::log10(d) + shadow[static_cast<size_t>(a) * nodes.size() + static_cast<size_t>(b)];
    }

    // ---- people
    void second(bool over) {
        for (size_t k = 0; k < nodes.size(); ++k) {
            Node& n = nodes[k];
            n.x += n.dx;
            n.y += n.dy;
            if (n.x < 0 || n.x > setup.side) n.dx = -n.dx;
            if (n.y < 0 || n.y > setup.side) n.dy = -n.dy;
            if (static_cast<int>(k) >= setup.devices - setup.silent && now > setup.minutes * 20000) n.on = false;
            if (!n.linked && n.on && now >= n.call_at) {
                n.own.push_back(frame(n, k, 0xE3, 52));
                n.call_at = now + (3000U << std::min(n.calls++ / 2, 4)) + rng() % 2048;
            }
            if (over || !n.linked || !n.on || !nodes[static_cast<size_t>(n.friend_)].on || n.waiting || now < n.next_text) continue;
            n.text = frame(n, k, 0xE1, 30 + rng() % 60);
            n.waiting = true;
            n.wrote = now;
            n.attempts = 1;
            n.timeout = now + patience(n);
            n.own.push_back(n.text);
            ++result.sent;
            result.calm_sent += now > settled;
            ++result.attempts;
        }
    }
    // As next_ack_timeout_ms() of the ESP32.
    uint32_t patience(const Node& n) {
        const unsigned hops = std::min<unsigned>(n.path + static_cast<unsigned>(n.attempts) - 1, POD_MESH_LIMIT);
        return 3357 + hops * 1395 + (rng() % 256) * 6;
    }
    Bytes frame(Node& n, size_t k, uint8_t kind, size_t size) {
        Bytes f(POD_HEADER_SIZE + 1 + size + POD_CRC_SIZE);
        f[0] = POD_FRAME_SOF;
        f[1] = POD_FRAME_VER;
        f[2] = static_cast<uint8_t>(1 + (k & 1));
        f[3] = 1;
        f[4] = static_cast<uint8_t>(size + 1);
        f[5] = 0;
        f[6] = kind;
        for (size_t i = 7; i < 7 + size; ++i) f[i] = static_cast<uint8_t>(rng());
        ++n.counter;
        for (int i = 0; i < 4; ++i) f[7 + static_cast<size_t>(i)] = static_cast<uint8_t>(n.counter >> (8 * i));
        f[11] = static_cast<uint8_t>(k);
        f[12] = static_cast<uint8_t>((f[12] & 0xFE) | n.linked);
        const uint16_t crc = pod_crc16_ccitt(f.data() + 1, f.size() - 3);
        f[f.size() - 2] = static_cast<uint8_t>(crc >> 8);
        f[f.size() - 1] = static_cast<uint8_t>(crc);
        return f;
    }
    void read(Node& n, const Bytes& f, unsigned hops) { // the ESP32 got a frame
        if (f[11] != static_cast<uint8_t>(n.friend_) || !n.on) return;
        pod_mesh_taken(&n.mesh, static_cast<uint16_t>(f[f.size() - 2] << 8 | f[f.size() - 1]));
        if (f[6] == 0xE3) { // the friend calls: answer, and both have new keys
            if (!n.linked) {
                n.linked = true;
                result.met += now < 600000;
            } else if (f[12] & 1) {
                return; // the friend has the new keys too
            }
            n.own.push_back(frame(n, static_cast<size_t>(&n - nodes.data()), 0xE3, 52));
            return;
        }
        n.path = hops;
        uint32_t counter = 0;
        for (int i = 0; i < 4; ++i) counter |= static_cast<uint32_t>(f[7 + static_cast<size_t>(i)]) << (8 * i);
        if (f[6] == 0xE2) {
            if (!n.waiting) return;
            n.waiting = false;
            n.next_text = now + static_cast<uint32_t>(std::exponential_distribution<double>(1 / setup.pause_s)(rng) * 1000);
            ++result.delivered;
            result.calm_delivered += n.wrote > settled;
            result.latency_s += (now - n.wrote) / 1000.0;
            result.hops += hops;
            return;
        }
        if (counter == n.last_shown) ++result.twice;  // the ESP32 hides it, but the receipt was lost
        else ++result.shown;
        n.last_shown = counter;
        n.own.push_back(frame(n, static_cast<size_t>(&n - nodes.data()), 0xE2, 24));
    }

    // ---- the pod: the loop of main.c
    void step(int k) {
        Node& n = nodes[static_cast<size_t>(k)];
        if (!n.on) return;
        while (!n.desk.empty() && n.desk.front().first <= now) {
            const Bytes f = n.desk.front().second;
            n.desk.pop_front();
            read(n, Bytes(f.begin() + 1, f.end()), f[0]);
        }
        if (n.waiting && now >= n.timeout) {
            if (n.attempts >= 3) {
                n.waiting = false;
                n.next_text = now + static_cast<uint32_t>(setup.pause_s * 1000 * unit());
            } else {
                ++n.attempts;
                ++result.attempts;
                n.timeout = now + patience(n);
                n.own.push_back(n.text);
            }
        }
        if (now < n.tx_until) return;
        if (n.mesh.got_ready && n.locked < 0) {
            n.mesh.got_ready = false;
            send(k, Bytes(n.mesh.got, n.mesh.got + POD_AIR_GOT_SIZE), pod_mesh_louder(n.mesh.quiet[pod_mesh_mark(pod_air_next(n.mesh.got))], 3));
            return;
        }
        pod_relay_t* relay = n.own.empty() ? pod_mesh_due(&n.mesh, 7, now) : nullptr;
        if (n.own.empty() && !relay) return;
        if (!pod_can_send(&n.backoff, n.locked >= 0, now, rng(), pod_mesh_window_ms(&n.mesh))) return;
        uint8_t out[POD_MAX_AIR];
        uint8_t size;
        if (relay) {
            size = pod_mesh_forward(&n.mesh, relay, now, rng(), out);
        } else {
            size = pod_mesh_wrap(&n.mesh, n.own.front().data(), static_cast<uint16_t>(n.own.front().size()), 7, now, rng(), out);
            n.own.pop_front();
        }
        send(k, Bytes(out, out + size), n.mesh.power_quiet);
    }
    void send(int k, Bytes data, unsigned quiet) {
        result.quiet += quiet;
        ++result.all;
        Node& n = nodes[static_cast<size_t>(k)];
        const uint32_t length = pod_airtime_ms(static_cast<uint16_t>(data.size()), 7);
        pod_mesh_spend(&n.mesh, length);
        pod_mesh_noise(&n.mesh, length, now);
        if (data[POD_AIR_HEADER] != POD_AIR_GOT) {
            ++result.on_air;
            result.floods += pod_air_next(data.data()) == 0;
        }
        const int id = first + static_cast<int>(air.size());
        n.tx_until = now + length;
        n.locked = -1; // half duplex
        air.push_back({std::move(data), k, now, now + length});
        auto at = std::upper_bound(ends.begin(), ends.end(), std::pair(now + length, id));
        ends.insert(at, {now + length, id});
        for (size_t r = 0; r < nodes.size(); ++r) {
            Node& to = nodes[r];
            if (static_cast<int>(r) == k || !to.on) continue;
            const double level = snr(k, static_cast<int>(r)) - quiet + std::normal_distribution<double>(0, 2)(rng);
            if (level < -13) continue; // too weak even to disturb
            busy_ms += level > -7.5 ? length : 0;
            if (now < to.tx_until) continue;
            if (to.locked >= 0) { // LoRa keeps the stronger of two packets if the difference is 6 dB
                if (level > to.level - 6) to.spoiled = true;
            } else if (level > -7.5) {
                to.locked = id;
                to.level = level;
                to.spoiled = false;
            }
        }
    }
    void finish(int id) {
        const Air& p = packet(id);
        for (size_t r = 0; r < nodes.size(); ++r) {
            Node& n = nodes[r];
            if (n.locked != id) continue;
            n.locked = -1;
            pod_mesh_noise(&n.mesh, p.end - p.start, now);
            if (n.spoiled || !n.on) continue;
            uint8_t frame[POD_MAX_FRAME];
            const auto level = static_cast<int8_t>(std::clamp(n.level, -20.0, 12.0));
            const uint16_t size = pod_mesh_receive(&n.mesh, p.data.data(), static_cast<uint16_t>(p.data.size()), 7, level, now, rng(), frame);
            if (!setup.routes) { // forgets everything at once
                std::fill(std::begin(n.mesh.route), std::end(n.mesh.route), pod_route_t{});
                n.mesh.friend_ = 0;
            }
            if (!size) continue;
            Bytes f{pod_air_hops(p.data.data())};
            f.insert(f.end(), frame, frame + size);
            n.desk.emplace_back(now + 40 + rng() % 30, std::move(f)); // UART and the loop of the ESP32
        }
        while (air.size() > 400) {
            air.pop_front();
            ++first;
        }
    }
};

Result average(Setup s, int seeds) {
    Result sum;
    for (int k = 1; k <= seeds; ++k) {
        s.seed = static_cast<uint32_t>(k);
        const Result r = Network(s).run();
        sum.sent += r.sent;
        sum.delivered += r.delivered;
        sum.shown += r.shown;
        sum.twice += r.twice;
        sum.attempts += r.attempts;
        sum.on_air += r.on_air;
        sum.floods += r.floods;
        sum.met += r.met;
        sum.calm_sent += r.calm_sent;
        sum.calm_delivered += r.calm_delivered;
        sum.quiet += r.quiet;
        sum.all += r.all;
        sum.latency_s += r.latency_s / seeds;
        sum.busy += r.busy / seeds;
        sum.hops += r.hops / seeds;
    }
    return sum;
}

} // namespace

int main(int argc, char** argv) {
    const int seeds = argc > 1 ? std::atoi(argv[1]) : 1;
    const double minutes = argc > 2 ? std::atof(argv[2]) : 25;
    std::printf("%-44s %5s %6s %6s %6s %7s %6s %5s %5s\n", "arrived, % :", "sent", "all", "later", "wait s", "air/msg",
                "search", "hops", "-dB");
    bool good = true;
    // `least`: percent of the messages written after the first ten minutes.
    const auto check = [&](const char* name, double least, Setup s) {
        s.minutes = minutes;
        const Result r = average(s, seeds);
        const double later = Result::part(r.calm_delivered, r.calm_sent);
        std::printf("%-44s %5u %6.1f %6.1f %6.1f %7.1f %5.0f%% %5.1f %5.1f\n", name, r.sent, Result::part(r.delivered, r.sent), later,
                    r.latency_s, static_cast<double>(r.on_air) / std::max(1U, r.sent), Result::part(r.floods, r.on_air), r.hops,
                    static_cast<double>(r.quiet) / std::max(1U, r.all));
        if (later < least || r.shown < r.delivered) {
            std::printf("FAIL: at least %.0f %% must arrive\n", least);
            good = false;
        }
        std::fflush(stdout);
        return r;
    };
    Setup s;
    check("100 devices, a message every 5 min", 95, s);
    s.pause_s = 120;
    check("100 devices, a message every 2 min", 80, s);
    s.pause_s = 60;
    check("100 devices, a message every minute", 55, s); // too much for one channel, but it does not break down
    s = Setup{};
    s.side = 1;
    check("100 devices in one spot, every 5 min", 99, s);
    s = Setup{};
    s.side = 4.5;
    check("100 devices far apart, every 5 min", 90, s);
    s = Setup{};
    s.moving = 2;
    check("100 devices walking, every 5 min", 92, s);
    s = Setup{};
    s.silent = 30;
    check("100 devices, 30 are switched off on the way", 93, s);
    s = Setup{};
    s.restart = true;
    const Result r = check("100 devices switched on at once, every 5 min", 95, s);
    std::printf("  %u of %d found the friend within 10 minutes\n", r.met / static_cast<unsigned>(seeds), s.devices);
    good &= r.met >= 97U * static_cast<unsigned>(seeds);
    s = Setup{};
    s.devices = 20;
    s.side = 1.5;
    check("20 devices, every 5 min", 99, s);
    std::puts(good ? "Network of 100 devices: PASS" : "Network of 100 devices: FAIL");
    return good ? 0 : 1;
}
