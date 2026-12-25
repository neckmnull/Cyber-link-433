#include "range_agreement.h"

#include <cassert>
#include <deque>
#include <iostream>
#include <random>

using Radio = chat::RangeAgreement;

struct Packet {
    unsigned src;
    bool far;
    std::string msg;
    unsigned arrival;
};

// Air delivery depends on SF at both ends. A reboot invalidates both old session directions.
static bool run(std::mt19937& rng, unsigned loss, int drop, int reboot, unsigned when, bool base,
                unsigned silence = 0, bool traffic = false) {
    Radio radios[] = {Radio(base), Radio(base)};
    std::deque<Packet> air;
    unsigned t = 0;
    bool session = true;
    const unsigned outage = 120000;
    const unsigned back = outage + silence;
    auto connected = [&] { return session && (t < outage || t >= back); };
    int count = 0;
    auto sender = [&](unsigned i) {
        return [&, i](const std::string& msg) {
            assert(msg.size() == 9 && msg[0] == 0);
            const bool far = radios[i].far();
            if (msg[3] == 'Q' || msg[3] == 'A') assert(far == base);
            else assert(far != base);
            if (connected() && ++count != drop && rng() % 100 >= loss)
                air.push_back({i, far, msg, t + (far ? 300U : 100U)});
            return true;
        };
    };
    assert(radios[0].start(!base, rng(), 0, sender(0)));
    assert(!radios[0].start(!base, rng(), 0, sender(0)));
    for (t = 100; t <= back + 31 * 60000; t += t < outage ? 100 : 500) {
        if (t == outage) air.clear();
        if (traffic && t % 30000 == 0 && radios[0].far() == radios[1].far() && connected()) {
            for (auto& r : radios) if (rng() % 100 >= loss) r.authenticated(t);
        }
        if (reboot >= 0 && t == when) {
            radios[reboot] = Radio(base);
            air.clear();
            session = false;
        }
        while (!air.empty() && air.front().arrival <= t) {
            const auto p = air.front();
            air.pop_front();
            const unsigned dst = 1 - p.src;
            if (radios[dst].far() == p.far && connected()) {
                radios[dst].authenticated(t);
                radios[dst].receive(p.msg, t, sender(dst));
            }
        }
        for (unsigned i : {0U, 1U}) radios[i].tick(t, sender(i));
    }
    assert(!radios[0].busy() && !radios[1].busy());
    if (radios[0].far() != radios[1].far())
        std::cerr << "loss=" << loss << " reboot=" << reboot << " t=" << when << " count=" << count
                  << " drop=" << drop << " states " << radios[0].name() << "/" << radios[1].name() << "\n";
    assert(radios[0].far() == radios[1].far());
    if (reboot >= 0 || loss == 100 || silence >= 1800000) assert(radios[0].far() == base);
    if (loss == 100) assert(radios[0].state() == Radio::State::Failed);
    return radios[0].far() != base;
}

// Start a second negotiation on an existing lease. Also exercise a prolonged
// one-way outage after success and the millisecond timer wrap.
static void reverse_or_disconnect(int failure) {
    Radio a, b;
    std::string ab, ba;
    const auto from_a = [&](const std::string& msg) { ab = msg; return true; };
    const auto from_b = [&](const std::string& msg) { ba = msg; return true; };
    const uint32_t start = UINT32_MAX - 4000;
    assert(a.start(true, 1, start, from_a));
    for (unsigned t = 0; t <= 2000000; t += 100) {
        const auto now = start + t;
        if (t == 10000) {
            assert(a.far() && b.far());
            if (failure < 2) assert(b.start(false, 2, now, from_b));
        }
        if (!ab.empty()) {
            if (!(failure == 1 && ab[3] == 'A') && !(failure == 2 && t >= 10000)) {
                b.authenticated(now);
                b.receive(ab, now, from_b);
            }
            ab.clear();
        }
        if (!ba.empty()) {
            if (!(failure == 3 && t >= 10000)) {
                a.authenticated(now);
                a.receive(ba, now, from_a);
            }
            ba.clear();
        }
        a.tick(now, from_a);
        b.tick(now, from_b);
    }
    assert(a.far() == b.far() && a.far() == (failure == 1));
}

// SX1268, explicit header, CRC, preamble 8, CR 4/5, BW 125 kHz, LDRO off.
// 9-byte record + 17 secure + 1 envelope + 8 framing.
static double airtime_ms(unsigned sf) {
    const unsigned n = 8 * 35 - 4 * sf + 28 + 16;
    const unsigned payload_symbols = 8 + 5 * ((n + 4 * sf - 1) / (4 * sf));
    return (12.25 + payload_symbols) * (1U << sf) / 125.0;
}

static void test_settled_lease(bool base) {
    Radio a(base), b(base);
    std::string ab, ba;
    unsigned probes = 0, last_probe = 0, now = 0;
    bool reachable = true;
    auto queue = [&](std::string& slot, const std::string& msg) {
        if (msg[3] == 'H' || msg[3] == 'B') {
            ++probes;
            if (!reachable && msg[3] == 'H' && &slot == &ab) {
                assert(!last_probe || now - last_probe >= 60000);
                last_probe = now;
            }
        }
        if (reachable) slot = msg;
        return true;
    };
    auto from_a = [&](const std::string& msg) { return queue(ab, msg); };
    auto from_b = [&](const std::string& msg) { return queue(ba, msg); };
    assert(a.start(!base, 42, now, from_a));
    auto step = [&] {
        a.tick(now, from_a);
        b.tick(now, from_b);
        if (!ab.empty()) { b.authenticated(now); b.receive(ab, now, from_b); ab.clear(); }
        if (!ba.empty()) { a.authenticated(now); a.receive(ba, now, from_a); ba.clear(); }
    };
    for (; now < 20000; now += 100) step();
    assert(!a.settled() && !b.settled());
    for (; now < 25000; now += 100) step();
    assert(a.settled() && b.settled());
    probes = 0;
    const auto end = now + 3600000;
    for (; now < end; now += 100) step();
    const unsigned sf = base ? 7 : 9;
    assert(probes == 24);
    std::cout << "SF" << sf << " settled, no chat/loss: " << probes << " frames/pair/hour, "
              << probes * airtime_ms(sf) / 1000 << " s/hour\n";
    probes = 0;
    for (int i = 0; i < 50; ++i) {
        now += 60000;
        a.authenticated(now);
        b.authenticated(now);
        step();
    }
    assert(!probes);
    reachable = false;
    const auto last = now;
    for (; now < last + 1800000; now += 1000) {
        step();
        assert(a.far() != base && b.far() != base);
    }
    step();
    assert(a.far() == base && b.far() == base);
}

int main() {
    test_settled_lease(false);
    test_settled_lease(true);
    for (int i = 0; i < 4; ++i) reverse_or_disconnect(i);
    std::mt19937 rng(433175);
    for (bool base : {false, true}) {
        assert(run(rng, 0, 0, -1, 0, base));
        assert(!run(rng, 100, 0, -1, 0, base)); // old peer silently discards the records
        for (int n = 1; n <= 8; ++n) {
            const bool changed = run(rng, 0, n, -1, 0, base);
            assert(changed == (n != 2)); // lost ACK on the old SF -> both revert
        }
    }
    unsigned changed = 0;
    for (unsigned i = 0; i < 12000; ++i) {
        const int reboot = int(i % 3) - 1;
        const unsigned when = (1 + rng() % 300) * 100;
        changed += run(rng, i % 41, 0, reboot, when, i % 2);
    }
    assert(changed > 2000);
    for (unsigned minutes : {2U, 10U, 40U}) {
        for (unsigned i = 0; i < 4000; ++i) {
            const int reboot = int(i % 4) - 2;
            const unsigned silence = minutes * 60000;
            const bool result = run(rng, i % 41, 0, reboot, 120000 + silence / 2, i % 2, silence, i % 3);
            if (i % 41 == 0 && reboot < 0) assert(result == (minutes < 30));
        }
    }
    std::cout << "12000 outages (2/10/40 min, traffic, 6000 reboots), 0 divergent pairs by +31 min: PASS\n";
    std::cout << "Range: 12000 runs (8000 reboots), 0-40% loss, " << changed
              << " switches, 0 divergent pairs; 24 deterministic cases: PASS\n";
}
