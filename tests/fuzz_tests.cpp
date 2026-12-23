// Random and damaged input for everything that reads bytes from the wire or the air.
//   fuzz-tests [inputs per parser, 100000 by default] [seed]
#include "json_escape.h"
#include "pod_mesh.h"
#include "radio_events.h"
#include "radio_hal.h"
#include "range_agreement.h"
#include "security_core.h"

#include <cassert>
#include <cstdlib>
#include <iostream>
#include <random>

namespace {

using Bytes = std::vector<uint8_t>;
std::mt19937 rng;
unsigned rnd(unsigned n) { return rng() % n; }

Bytes noise(size_t most) {
    Bytes out(rnd(static_cast<unsigned>(most) + 1));
    for (auto& b : out) b = static_cast<uint8_t>(rnd(6) ? rnd(256) : (rnd(2) ? 0xA5 : 0xC0));
    return out;
}

// A damaged copy of a real packet reaches much deeper than pure noise.
Bytes damage(Bytes b) {
    for (unsigned n = 1 + rnd(3); n && !b.empty(); --n) {
        switch (rnd(4)) {
        case 0: b[rnd(static_cast<unsigned>(b.size()))] ^= static_cast<uint8_t>(1U << rnd(8)); break;
        case 1: b.resize(rnd(static_cast<unsigned>(b.size()) + 1)); break;
        case 2: b.insert(b.begin() + rnd(static_cast<unsigned>(b.size())), static_cast<uint8_t>(rnd(256))); break;
        default: b[rnd(static_cast<unsigned>(std::min<size_t>(b.size(), 8)))] = static_cast<uint8_t>(rnd(256));
        }
    }
    return b;
}

void feed_in_pieces(radio_hal::Adapter& hal, const Bytes& stream) {
    for (size_t at = 0; at < stream.size();) {
        const size_t n = std::min<size_t>(1 + rnd(90), stream.size() - at);
        hal.feed_rx(stream.data() + at, n);
        at += n;
    }
}

// Frames survive any noise around them and any way of cutting the stream; nothing is invented.
void framing(unsigned runs) {
    using namespace radio_hal;
    unsigned found = 0, sent = 0;
    for (Profile profile : {Profile::SrpV2, Profile::KissTnc, Profile::RawTransparent}) {
        Adapter hal(1, profile), out(2, profile);
        pod_filter_t pod;
        pod_filter_init(&pod);
        for (unsigned i = 0; i < runs; ++i) {
            Bytes payload = noise(120), wire;
            payload.push_back(static_cast<uint8_t>(i));
            assert(out.encode_tx({EnvelopeKind::SecureData, 2, payload}, wire));
            const bool intact = rnd(4) != 0;
            const Bytes piece = intact ? wire : damage(wire);
            feed_in_pieces(hal, rnd(3) ? piece : noise(200));
            RxResult rx;
            while (hal.poll_rx(rx)) {
                if (rx.event == RxResult::Event::PodCapsUpdated) assert(rx.caps.mtu >= min_mtu && rx.caps.mtu <= max_mtu);
                else assert(!rx.packet.bytes.empty() && rx.packet.bytes.size() <= max_mtu);
            }
            // On a quiet wire the same frame always arrives.
            if (intact && i % 8 == 0) {
                Adapter fresh(1, profile);
                feed_in_pieces(fresh, wire);
                ++sent;
                found += fresh.poll_rx(rx) && rx.packet.bytes == payload && !fresh.poll_rx(rx);
            }
            pod_filter_push(&pod, piece.data(), piece.size());
            pod_event_t ev;
            while (pod_filter_next(&pod, &ev)) {
                assert(ev.raw_len <= POD_MAX_FRAME);
                if (ev.action == POD_ACTION_RF_TX) assert(pod_air_valid(ev.raw_frame, ev.raw_len) || ev.raw_frame[6] == POD_ENV_CAPS_RESP);
            }
            // Damaged air packets: refused or, if whole, exactly what was sent.
            static pod_mesh_t mesh, sender;
            if (i == 0) pod_mesh_init(&mesh, 0, 1), pod_mesh_init(&sender, 0, 2);
            pod_mesh_rename(&mesh, static_cast<uint16_t>(1 + rnd(3)));
            pod_mesh_rename(&sender, static_cast<uint16_t>(1 + rnd(3)));
            sender.friend_ = static_cast<uint16_t>(rnd(4));
            uint8_t air[POD_MAX_AIR], frame[POD_MAX_FRAME];
            if (profile == Profile::SrpV2) {
                const uint8_t size = pod_mesh_wrap(&sender, wire.data(), static_cast<uint16_t>(wire.size()), 7, i * 100, rnd(1000), air);
                const Bytes packet(air, air + size), heard = intact ? packet : damage(packet);
                if (heard.size() <= 255) {
                    const uint16_t got = pod_mesh_receive(&mesh, heard.data(), static_cast<uint16_t>(heard.size()), 7,
                                                          static_cast<int8_t>(rnd(256)), i * 100, rnd(1000), frame);
                    if (intact) assert(got ? Bytes(frame, frame + got) == wire : pod_air_to(air) && pod_air_to(air) != mesh.address);
                    else if (got && heard.size() == size) assert(heard != packet || Bytes(frame, frame + got) == wire);
                    if (pod_relay_t* relay = pod_mesh_due(&mesh, 7, i * 100)) {
                        uint8_t next[POD_MAX_AIR];
                        const uint8_t next_size = pod_mesh_forward(&mesh, relay, i * 100, rnd(1000), next);
                        assert(pod_mesh_unwrap(next, next_size, frame));
                    }
                }
            }
            if (piece.size() <= POD_MAX_AIR) pod_mesh_unwrap(piece.data(), static_cast<uint16_t>(piece.size()), frame);
        }
    }
    assert(found == sent);
}

void ratchet(unsigned runs) {
    using namespace security;
    SessionKeys ka{}, kb{};
    for (size_t i = 0; i < 32; ++i) ka.tx_chain[i] = kb.rx_chain[i] = static_cast<uint8_t>(i + 1);
    for (size_t i = 0; i < 32; ++i) ka.rx_chain[i] = kb.tx_chain[i] = static_cast<uint8_t>(99 - i);
    ka.tag_key.fill(5);
    kb.tag_key.fill(5);
    RatchetChannel a, b;
    a.activate(ka);
    b.activate(kb);
    AckCache acks;
    uint16_t id = 0;
    std::string text;
    Bytes wire;
    for (unsigned i = 0; i < runs; ++i) {
        const std::string sent = "message " + std::to_string(i);
        assert(a.encrypt_message(static_cast<uint16_t>(i), sent, wire));
        for (unsigned k = rnd(3); k; --k) {
            const Bytes bad = damage(wire);
            assert(bad == wire || !b.decrypt_message(bad, id, text)); // nothing damaged is ever accepted
            b.decrypt_ack(bad, id);
            acks.repeated(bad, id);
        }
        b.decrypt_message(noise(240), id, text);
        if (rnd(10) == 0) continue; // lost on air
        assert(b.decrypt_message(wire, id, text) && id == static_cast<uint16_t>(i) && text == sent);
        assert(!b.decrypt_message(wire, id, text)); // and only once
    }
}

void handshakes(unsigned runs) {
    using namespace security;
    uint8_t entropy[48];
    const auto fresh = [&] {
        for (auto& b : entropy) b = static_cast<uint8_t>(rng());
        return entropy;
    };
    Key32 pa{}, pb{}, A{}, B{};
    pa.fill(7);
    pb.fill(9);
    x25519_public_from_private(pa, A);
    x25519_public_from_private(pb, B);
    unsigned finished = 0;
    // Key exchange is slow, so there are fewer runs, each with many packets.
    for (unsigned run = 0; run < 1 + runs / 4000; ++run) {
        PairingSession a, b;
        std::vector<Bytes> to_b = a.start(1, 2, PairingMedium::RadioPod, pa, fresh(), 48 + rnd(180)), to_a;
        to_a = b.start(2, 1, PairingMedium::RadioPod, pb, fresh(), 48 + rnd(180));
        std::vector<Bytes> heard;
        for (int step = 0; step < 60; ++step) {
            std::vector<Bytes> next_a, next_b;
            for (auto* side : {&to_b, &to_a}) {
                for (const auto& p : *side) {
                    heard.push_back(p);
                    if (rnd(3) == 0) heard.push_back(damage(p));
                }
            }
            for (const auto& p : to_b) for (auto& r : b.on_packet(p, 0)) next_a.push_back(r);
            for (const auto& p : to_a) for (auto& r : a.on_packet(p, 0)) next_b.push_back(r);
            // Fragments of another shape and noise; a session never leaves its documented states.
            if (run % 2) {
                for (int k = 0; k < 20; ++k) {
                    const Bytes odd = rnd(2) ? noise(240) : damage(heard[rnd(static_cast<unsigned>(heard.size()))]);
                    for (auto* s : {&a, &b}) {
                        s->on_packet(odd, 0);
                        assert(static_cast<unsigned>(s->state()) <= 6);
                    }
                }
            }
            to_a = next_a;
            to_b = next_b;
            if (to_a.empty()) to_a = b.build_sack_or_retry();
            if (to_b.empty()) to_b = a.build_sack_or_retry();
        }
        if (a.state() == PairState::WaitSasConfirm && b.state() == PairState::WaitSasConfirm) {
            ++finished;
            assert(a.sas_code() == b.sas_code()); // whatever was injected, equal screens mean equal keys
        }
        ResumeSession ra, rb;
        ra.configure(1, 2, pa, B);
        rb.configure(2, 1, pb, A);
        ra.begin(fresh());
        const Bytes hello = ra.packet();
        for (int k = 0; k < 200; ++k) rb.on_packet(rnd(2) ? damage(hello) : noise(80), fresh());
        SessionKeys k1{}, k2{};
        assert(!rb.take_keys(k1));
        auto answer = rb.on_packet(hello, fresh());
        for (int k = 0; k < 6 && !answer.empty(); ++k) answer = k % 2 ? rb.on_packet(answer, fresh()) : ra.on_packet(answer, fresh());
        assert(ra.take_keys(k1) && rb.take_keys(k2) && k1.tx_chain == k2.rx_chain);
    }
    assert(finished);
}

void texts_and_records(unsigned runs) {
    chat::RangeAgreement range;
    const auto send = [](const std::string& s) { return s.size() == 9; };
    uint32_t now = 0;
    for (unsigned i = 0; i < runs; ++i) {
        const Bytes b = noise(60);
        const std::string s(b.begin(), b.end());
        const std::string safe = device_web::json_escape(s);
        assert(chat::valid_utf8(safe));
        for (size_t k = 0; k < safe.size(); ++k) {
            assert(static_cast<uint8_t>(safe[k]) >= 0x20);
            if (safe[k] == '"') assert(k && safe[k - 1] == '\\');
            if (safe[k] == '\\') ++k;
        }
        if (chat::valid_text(s)) assert(chat::valid_utf8(s, true) && s.size() <= chat::max_text);
        std::string record("\0R1", 3);
        for (int k = 0; k < 6; ++k) record += static_cast<char>(k == 0 ? "QAHBPCRD"[rnd(8)] : k == 1 ? (rnd(8) ? (rnd(2) ? 7 : 9) : rnd(256)) : rnd(4));
        now += rnd(20000);
        range.receive(rnd(8) ? record : s, now, send);
        range.tick(now, send);
        if (rnd(50) == 0) range.start(rnd(2), rnd(4), now, send);
    }
    for (int i = 0; i < 40000; ++i) range.tick(now += 100, send); // no record can hold it in the middle
    assert(!range.busy());
}

} // namespace

int main(int argc, char** argv) {
    const unsigned runs = argc > 1 ? static_cast<unsigned>(std::atoi(argv[1])) : 100000;
    rng.seed(argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 433175U);
    framing(runs);
    ratchet(runs);
    handshakes(runs);
    texts_and_records(runs);
    std::cout << "Random and damaged input, " << runs << " per parser: PASS\n";
}
