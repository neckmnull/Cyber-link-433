#include "pod_mesh.h"
#include "radio.h"
#include "radio_events.h"
#include "json_escape.h"
#include "radio_hal.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

// Minimal board stubs for the actual optional OLED startup and I2C timeouts.
namespace oled {
struct u8g2_t {};
struct u8x8_t {};
enum { U8X8_MSG_BYTE_START_TRANSFER, U8X8_MSG_BYTE_SEND, U8X8_MSG_BYTE_END_TRANSFER,
       U8X8_MSG_DELAY_MILLI, U8G2_R1, HAL_OK };
int hi2c2, init_count;
bool connected;
void MX_I2C2_Init() {}
void HAL_Delay(int) {}
int HAL_I2C_IsDeviceReady(int*, int, int, int timeout) {
    assert(timeout > 0 && timeout <= 25);
    return connected ? HAL_OK : -1;
}
int HAL_I2C_Master_Transmit(int*, int, uint8_t*, uint16_t size, int timeout) {
    assert(size == 1 && timeout > 0 && timeout <= 25);
    return connected ? HAL_OK : -1;
}
using Callback = uint8_t (*)(u8x8_t*, uint8_t, uint8_t, void*);
void u8g2_Setup_ssd1306_i2c_128x64_noname_f(u8g2_t*, int, Callback, Callback) {}
void u8g2_InitDisplay(u8g2_t*) { ++init_count; }
void u8g2_SetPowerSave(u8g2_t*, int) {}
#include "pod_oled.h"

void test() {
    u8g2_t screen;
    start_screen(&screen);
    assert(!screen_ok && init_count == 0);
    connected = true;
    start_screen(&screen);
    assert(screen_ok && init_count == 1);
    uint8_t byte = 1;
    assert(screen_byte(nullptr, U8X8_MSG_BYTE_START_TRANSFER, 0, nullptr));
    assert(screen_byte(nullptr, U8X8_MSG_BYTE_SEND, 1, &byte));
    connected = false;
    assert(!screen_byte(nullptr, U8X8_MSG_BYTE_END_TRANSFER, 0, nullptr));
    assert(!screen_ok);
}
} // namespace oled

// The mesh of the pods: what goes on, when, how often and what must not.
struct Pod : pod_mesh_t {
    uint8_t frame[POD_MAX_FRAME], air[POD_MAX_AIR];
    explicit Pod(uint16_t number) {
        pod_mesh_init(this, 0, 1);
        pod_mesh_rename(this, number);
    }
    using Bytes = std::vector<uint8_t>;
    Bytes send(const Bytes& wire, uint32_t now = 0) { // what the ESP32 wants to say
        const uint8_t size = pod_mesh_wrap(this, wire.data(), static_cast<uint16_t>(wire.size()), 7, now, 1, air);
        return {air, air + size};
    }
    bool hear(const Bytes& packet, uint32_t now = 0, int8_t level = 0) { // does the ESP32 get it?
        got_ready = false;
        size_ = pod_mesh_receive(this, packet.data(), static_cast<uint16_t>(packet.size()), 7, level, now, now, frame);
        return size_ != 0;
    }
    bool read(const Bytes& packet, uint32_t now = 0, int8_t level = 0) { // and the ESP32 can read it
        if (!hear(packet, now, level)) return false;
        pod_mesh_taken(this, pod_get_crc(frame + size_ - POD_CRC_SIZE));
        return true;
    }
    Bytes given() const { return {frame, frame + size_}; }
    Bytes due(uint32_t now, uint8_t sf = 7) { // what it sends on, empty if nothing
        pod_relay_t* s = pod_mesh_due(this, sf, now);
        if (!s) return {};
        const uint8_t size = pod_mesh_forward(this, s, now, 1, air);
        return {air, air + size};
    }
    Bytes confirms() const { return got_ready ? Bytes(got, got + POD_AIR_GOT_SIZE) : Bytes(); }
private:
    uint16_t size_ = 0;
};

void mesh_test() {
    using namespace radio_hal;
    using Bytes = Pod::Bytes;
    Adapter hal(1), peer(2);
    hal.configure_manual(240, 5470);
    const auto wire_of = [&](Adapter& from, EnvelopeKind kind, uint8_t slot, Bytes body) {
        Bytes wire;
        assert(from.encode_tx({kind, slot, std::move(body)}, wire));
        return wire;
    };
    const auto changed = [](Bytes air, size_t at, uint8_t value) {
        air[at] = value;
        pod_air_seal(air.data(), static_cast<uint16_t>(air.size()));
        return air;
    };
    const Bytes longest = wire_of(hal, EnvelopeKind::PairPacket, 1, Bytes(239, 0x5A));
    const Bytes sos = wire_of(hal, EnvelopeKind::Sos, 1, {'S', 'O', 'S'});
    const Bytes text = wire_of(hal, EnvelopeKind::SecureData, 1, {1, 2, 3, 4, 5, 6, 7, 8, 9});
    const Bytes text2 = wire_of(hal, EnvelopeKind::SecureData, 1, {9, 9, 9});
    const Bytes text3 = wire_of(hal, EnvelopeKind::SecureData, 1, {8, 8, 8});
    const Bytes receipt = wire_of(peer, EnvelopeKind::SecureAck, 2, {7, 7, 7, 7});
    const Bytes receipt2 = wire_of(peer, EnvelopeKind::SecureAck, 2, {6, 6, 6, 6});
    assert(longest.size() == POD_MAX_FRAME && POD_MAX_AIR <= 255);

    // Whatever the way, the ESP32 gets exactly the frame that the other ESP32 sent, and once.
    {
        Pod a(1), b(2);
        const Bytes air = a.send(longest);
        assert(air.size() == longest.size() + 5 && air[0] == 0x84 && air[1] == 0xA0 && (a.send(receipt)[0] & POD_AIR_NODE));
        assert(b.hear(air) && b.given() == longest && !b.hear(air));
        assert(!a.hear(air)); // its own packet has come back
        assert(b.hear(a.send(longest)) && !b.hear(air)); // a retry of the same bytes is a new packet
    }
    // Fifteen pods may send an SOS on, the next one only keeps it.
    {
        Bytes air = Pod(1).send(sos);
        for (uint8_t k = 0; k <= 15; ++k) {
            Pod r(static_cast<uint16_t>(10 + k));
            assert(r.hear(air) && r.given() == sos);
            assert(r.due(POD_MESH_WAIT_MS - 1).empty()); // time for the ESP32 to take it
            const Bytes next = r.due(1000);
            assert(next.empty() == (k == 15) && r.due(1000).empty());
            if (k == 15) break;
            assert(next[1] == ((14 - k) << 4 | (k + 1)) && pod_air_ring(next.data()) == 14 - k && pod_air_via(next.data()) == r.address && pod_air_from(next.data()) == 1);
            air = next;
        }
    }
    // Forged content with a copied salt does not hide the real packet. Broken and dishonest ones are refused.
    {
        const Bytes air = Pod(1).send(longest);
        const auto accepted = [&](size_t at, uint8_t value) { return Pod(3).hear(changed(air, at, value)); };
        Pod b(2);
        assert(b.hear(changed(air, 23, 1)) && b.hear(air) && b.given() == longest);
        Bytes broken = air;
        broken[30] ^= 1;
        assert(!Pod(3).hear(broken) && accepted(30, 1) && !accepted(0, 0) && !accepted(0, 0x81) && !accepted(0, 0x82) && accepted(0, 0xFC) &&
               !accepted(1, 0xFF) && !accepted(1, 0xF1) && accepted(1, 0xE1));
        for (unsigned kind = POD_ENV_GET_CAPS; kind <= POD_AIR_GOT; ++kind) { // nobody commands our pod over the air
            assert(accepted(POD_AIR_HEADER, static_cast<uint8_t>(kind)) == (kind == POD_ENV_SOS));
        }
        for (long n = 0; n < 16; ++n) assert(!Pod(3).hear(Bytes(air.begin(), air.begin() + n)));
        assert(!Pod(3).hear(longest)); // the frame of a pod without mesh
    }
    // An SOS says the same for hours. The salt comes back, but the packet from an hour ago is forgotten.
    {
        Pod a(1), b(2);
        uint32_t now = 0;
        for (int k = 0; k < 600; ++k, now += 15000) assert(b.hear(a.send(sos, now), now));
        const Bytes last = a.send(sos, now);
        assert(b.hear(last, now) && !b.hear(last, now + 59000) && b.hear(last, now + 70000));
    }
    // Pairing looks for the friend nearby first, then twice as far, and again nearby after a pause.
    {
        Pod a(1);
        for (const uint8_t ring : {1, 2, 4, 8, 15, 15}) {
            const Bytes air = a.send(longest);
            assert(pod_air_ring(air.data()) == ring && pod_air_left(air.data()) == 10);
        }
        for (const auto& [limit, left] : {std::pair(15, 15), std::pair(3, 3), std::pair(1, 1), std::pair(0, 1), std::pair(99, 15)}) {
            Pod c(1);
            pod_mesh_set_limit(&c, static_cast<uint8_t>(limit));
            assert(pod_air_left(c.send(longest).data()) == left && pod_air_left(c.send(sos).data()) == 15);
        }
        assert(pod_air_ring(a.send(longest, POD_MESH_CALL_MS + 1).data()) == 1);
        // The friend answers over two pods: from now on the search starts there.
        const Bytes call = wire_of(peer, EnvelopeKind::PairPacket, 2, {1, 2, 3});
        assert(a.read(changed(Pod(9).send(call), 1, 2)) && a.friend_ == 9 && a.friend_hops == 2);
        pod_route_forget(&a, 9);
        assert(pod_air_ring(a.send(longest, POD_MESH_CALL_MS + 2).data()) == 3);
    }
    {
        // Restarted, the friend repeats the same text from a new address: that is where the answer goes.
        Pod a(1);
        const Bytes other = wire_of(peer, EnvelopeKind::SecureData, 2, {9, 9, 9});
        for (int k = 0; k < 3; ++k) assert(a.read(Pod(static_cast<uint16_t>(20 + k)).send(other)));
        assert(a.read(Pod(8).send(longest)) && a.friend_ == 8);
        assert(a.read(Pod(9).send(longest)) && a.friend_ == 9);
        // A crowd of strangers does not push the way to the friend out.
        for (uint16_t k = 0; k < 400; ++k) a.hear(changed(Pod(static_cast<uint16_t>(1000 + k)).send(sos), 2, static_cast<uint8_t>(k)), 10U * k);
        assert(pod_route_find(&a, 9));
    }
    // Among many the far pod speaks first, one that hardly hears comes last, a crowd draws lots longer.
    assert(pod_mesh_delay_ms(-4, 7, 8, 3) < pod_mesh_delay_ms(12, 7, 8, 0) && pod_mesh_delay_ms(-9, 7, 8, 0) > pod_mesh_delay_ms(8, 7, 8, 0));
    assert(pod_mesh_delay_ms(-4, 7, 0, 0) == 0 && pod_mesh_delay_ms(12, 7, 60, 0) > 7 * pod_mesh_delay_ms(12, 7, 8, 0) - 100);
    for (const int8_t snr : {5, 6}) { // two copies silence a pod, a strong one is enough alone
        Pod b(2);
        const Bytes air = Pod(1).send(sos);
        b.hear(air);
        b.hear(air, 0, snr);
        Pod same = b;
        assert(same.due(1000).empty() == (snr == 6));
        b.hear(air, 0, snr);
        assert(b.due(1000).empty());
    }
    {
        Pod b(2);
        for (uint8_t via = 1; via <= 17; ++via) b.hear(changed(changed(changed(Pod(1).send(sos), 9, via), 10, 0), 2, via), via * 10U);
        assert(pod_mesh_neighbours(&b) == 17);
        b.met_at = 0;
        pod_mesh_meet(&b, 1, POD_MESH_MEET_MS);
        assert(pod_mesh_neighbours(&b) == 17);
        pod_mesh_meet(&b, 1, 2 * POD_MESH_MEET_MS);
        assert(pod_mesh_neighbours(&b) == 1); // the others are gone
    }

    // The first call shows the way, then every packet goes from pod to pod and is confirmed.
    {
        Pod a(1), r(2), b(3), stranger(4);
        const Bytes call = a.send(longest);
        assert(pod_air_next(call.data()) == 0 && pod_air_to(call.data()) == 0);
        assert(r.hear(call) && stranger.hear(call));
        const Bytes relayed = r.due(1000);
        assert(b.read(relayed, 1000) && b.given() == longest && b.due(3000).empty() && b.confirms().empty());

        const Bytes back = b.send(receipt, 1100); // knows the way at once
        assert(pod_air_next(back.data()) == r.address && pod_air_to(back.data()) == 1);
        assert(!r.hear(back, 1100)); // an ESP32 is not troubled with packets it cannot read
        const Bytes got = r.confirms();
        assert(got.size() == POD_AIR_GOT_SIZE && !b.hear(got, 1150) && b.due(4000).empty()); // no second try
        Pod aside(5);
        assert(!aside.hear(back) && aside.due(3000).empty()); // only the named pod sends it on
        assert(pod_route_next(&aside, 3) == b.address);          // but it has learned something
        const Bytes back2 = r.due(1300);
        assert(pod_air_next(back2.data()) == a.address && a.read(back2, 1300) && a.given() == receipt && a.friend_ == 3);
        r.hear(a.confirms(), 1350);
        assert(r.due(4000).empty());

        // The confirmation got lost: the same packet once more, and it is confirmed once more, not shown.
        const Bytes second = a.send(text2, 5000);
        assert(pod_air_next(second.data()) == r.address);
        r.hear(second, 5000);
        const Bytes again = a.due(5600), forwarded = r.due(5200);
        assert(again == second && pod_air_next(forwarded.data()) == b.address && !r.hear(again, 5600) && !r.confirms().empty());
        // The neighbour keeps silent: three times to it, then the pods around are asked.
        assert(a.due(6300) == second);
        const Bytes help = a.due(7200);
        assert(pod_air_next(help.data()) == 0 && pod_air_ring(help.data()) == 2 && pod_air_left(help.data()) == 10 && a.due(9000).empty());
        // One who knows the way goes on from pod to pod, one who does not asks further.
        assert(!aside.hear(help) && pod_air_next(aside.due(1000).data()) == b.address);
        assert(!stranger.hear(help) && pod_air_next(stranger.due(1000).data()) == 0);

        // No receipt at all: the ESP32 repeats, the search grows and in the end goes to whoever can read it.
        const Bytes retry = a.send(text2, 10000);
        assert(pod_air_next(retry.data()) == 0 && pod_air_to(retry.data()) == 3);
        const Bytes last = a.send(text2, 15000);
        assert(pod_air_ring(last.data()) == 15 && pod_air_to(last.data()) == 0);
        // The other side sees a retry: its receipt was lost on the way it knows, so it asks everybody.
        assert(b.read(a.send(text3, 16000), 16000) && pod_air_next(b.send(wire_of(peer, EnvelopeKind::SecureAck, 2, {5}), 16050).data()) != 0);
        assert(b.read(a.send(text3, 20000), 20000) && pod_air_next(b.send(receipt2, 20050).data()) == 0);
    }
    // The ESP32 repeats a message although all neighbours confirmed it: the way is broken further on.
    {
        Pod a(1), b(2);
        assert(a.read(b.send(receipt)) && pod_air_next(a.send(text).data()) == 2);
        assert(!a.due(1).size() && pod_air_next(a.send(text, 4000).data()) == 0 && a.due(4500).empty());
        // The answers of a pairing are repeated because the friend asks again: they go straight to it.
        for (int k = 0; k < 3; ++k) assert(pod_air_next(b.send(longest).data()) == 0);
        assert(b.read(a.send(longest), 9000));
        for (int k = 0; k < 2; ++k) assert(pod_air_next(b.send(longest, 9000).data()) == 1);
    }
    // The receipt passes by: the message must have arrived, although nobody has confirmed it to us.
    for (const bool same_pair : {false, true}) {
        Pod a(1), r(2), b(3);
        a.friend_ = 3;
        b.friend_ = 1;
        assert(!r.hear(a.send(text)) && !r.hear(changed(b.send(receipt), 5, same_pair ? 1 : 9)));
        bool text_goes_on = false;
        for (uint32_t t = 100; t < 2000; t += 100) {
            const Bytes one = r.due(t);
            text_goes_on |= !one.empty() && one[POD_AIR_HEADER] == POD_ENV_SECURE_DATA;
        }
        assert(text_goes_on == !same_pair);
    }
    // A search ends after its ring, but whoever knows the way sends the packet on, up to the limit of its sender.
    {
        Pod a(1), knows(2), other(3), far(9);
        a.friend_ = 9;
        knows.hear(far.send(receipt));
        Bytes search = a.send(text);
        assert(pod_air_next(search.data()) == 0 && pod_air_ring(search.data()) == 1);
        other.hear(search);
        const Bytes last = other.due(2000); // the ring is used up now
        assert(!last.empty() && pod_air_ring(last.data()) == 0 && pod_air_left(last.data()) == 9);
        Pod idle(4);
        idle.hear(last);
        assert(idle.due(2000).empty());
        knows.hear(last);
        const Bytes on = knows.due(2000);
        assert(pod_air_next(on.data()) == 9 && pod_air_left(on.data()) == 8);
        // The limit is used up: even the one who knows the way does not send it on.
        Pod full(6);
        full.hear(far.send(receipt2), 5000);
        while (!full.due(6000).empty()) {}
        full.hear(changed(a.send(text2, 7000), POD_AIR_WAY, 0x0A), 7000);
        assert(pod_route_next(&full, 9) == 9 && full.due(8000).empty());
    }
    // A pod that does not help says so by silence, and the packet finds another way.
    {
        Pod r(2), off(2);
        off.on = false;
        const Bytes named = changed(changed(changed(Pod(1).send(text), 7, 2), 8, 0), 5, 77);
        off.hear(named);
        r.hear(named);
        assert(off.confirms().empty() && off.due(1000).empty() && !r.confirms().empty() && !r.due(1000).empty());
        assert(off.hear(Pod(1).send(longest)) && off.due(1000).empty()); // but its own ESP32 gets what may be for it
    }
    // A sure way beats a doubtful one, then the shorter wins; an old way gives in, the longest unused one makes room.
    {
        Pod r(9);
        const auto from = [&](uint16_t who, uint8_t via, uint8_t hops, int8_t snr, uint8_t salt, uint32_t now = 0) {
            r.hear(changed(changed(changed(changed(Pod(who).send(sos), 1, hops), 2, salt), 9, via), 10, 0), now, snr);
        };
        from(500, 20, 1, -9, 1);
        from(500, 19, 3, 9, 1); // this copy was sent on by us and then by 19
        assert(pod_route_next(&r, 500) == 20);
        from(500, 21, 2, 3, 1);
        assert(pod_route_next(&r, 500) == 21);
        from(500, 22, 1, 3, 1);
        assert(pod_route_next(&r, 500) == 22);
        from(500, 23, 0, -9, 1);
        from(500, 24, 3, 3, 2);
        assert(pod_route_next(&r, 500) == 22 && pod_route_next(&r, 501) == 0);
        from(500, 25, 1, 3, 3);
        assert(pod_route_next(&r, 500) == 25); // as good and newer
        from(500, 26, 3, -9, 4, (POD_MESH_FRESH_S + 1) << 10U);
        assert(pod_route_next(&r, 500) == 26); // better than one from long ago
        for (uint16_t who = 1000; who < 1000 + POD_MESH_ROUTES - 1; ++who) from(who, 30, 0, 3, static_cast<uint8_t>(who));
        assert(pod_route_next(&r, 500) == 26);
        from(2000, 31, 0, 3, 1);
        assert(pod_route_next(&r, 500) == 26 && pod_route_next(&r, 1000) == 0 && pod_route_next(&r, 1001) == 30);
    }
    // In a crowded air searches of others are held back and our own stays short. Calm returns by itself.
    {
        Pod r(2), a(1);
        for (uint32_t t = 0; t < 10000; t += 100) pod_mesh_noise(&r, 90, t), pod_mesh_noise(&a, 90, t);
        unsigned helped = 0;
        for (uint32_t k = 0; k < 50; ++k) {
            r.hear(Pod(static_cast<uint16_t>(k + 100)).send(text), 10000 + k);
            helped += !r.due(11000).empty();
        }
        assert(helped < 10 && r.hear(Pod(3).send(sos), 11000) && !r.due(12000).empty()); // SOS always passes
        for (int k = 0; k < 3; ++k) a.send(text, 10000);
        assert(pod_air_ring(a.send(text, 10000).data()) == 8 && a.sent_times == 3);
        a.sent_crc = 0;
        for (const uint8_t left : {1, 2, 4}) assert(pod_air_ring(a.send(text, 10000).data()) == left);
        a.sent_crc = 0;
        pod_mesh_noise(&a, 0, 60000);
        for (const uint8_t left : {1, 2, 15}) assert(a.rush_ms == 0 && pod_air_ring(a.send(text, 60000).data()) == left);
        for (uint32_t t = 0; t < 1000; ++t) pod_mesh_noise(&r, 0, 12000 + t * 7); // short steps count too
        assert(r.rush_ms < 2600);
    }
    // A near neighbour gets less power step by step, a lost packet or a weak signal more. Everybody: full power.
    {
        Pod a(1), b(2);
        assert(b.read(a.send(longest)) && b.power_quiet == 0 && a.power_quiet == 0);
        uint32_t now = 1000;
        uint8_t before = 0;
        for (int k = 0; k < 6; ++k, now += 1000) {
            const Bytes air = b.send(wire_of(peer, EnvelopeKind::SecureData, 2, {static_cast<uint8_t>(k), 1, 1}), now);
            assert(pod_air_next(air.data()) == a.address && b.power_quiet >= before);
            before = b.power_quiet;
            assert(a.hear(air, now, 10) && !b.hear(a.confirms(), now + 200));
        }
        assert(before == POD_MESH_QUIET && b.due(now).empty());
        b.send(receipt, now);
        assert(b.power_quiet == POD_MESH_QUIET && !b.due(now + 1000).empty() && b.power_quiet == 0); // not confirmed: louder
        const Bytes air = b.send(receipt2, now + 5000);
        assert(a.hear(air, now + 5000, -6) && !b.hear(a.confirms(), now + 5200) && b.quiet[pod_mesh_mark(a.address)] == 0);
        b.quiet[pod_mesh_mark(a.address)] = 4;
        b.send(sos, now + 6000);
        assert(b.power_quiet == 0 && pod_mesh_louder(4, 3) == 1 && pod_mesh_louder(2, 3) == 0);
        pod_mesh_tune(&a, 5, 0, -2, 9);
        assert(a.quiet[pod_mesh_mark(5)] == 0);
        pod_mesh_tune(&a, 5, 0, 4, 9);
        assert(a.quiet[pod_mesh_mark(5)] == 3); // the slow mode hears weaker signals
    }
    // The callsign mode: 29 dB to lower. A forged "got it" costs only one step, the last try goes with full power.
    {
        Pod a(1), b(2);
        b.read(a.send(longest));
        pod_mesh_power(&b, 29);
        const uint8_t mark = pod_mesh_mark(a.address);
        pod_mesh_tune(&b, a.address, 0, 127, 7);
        assert(b.quiet[mark] == 6);
        for (int k = 0; k < 10; ++k) pod_mesh_tune(&b, a.address, b.quiet[mark], 20, 7);
        assert(b.quiet[mark] == 29);
        b.send(receipt, 1000);
        assert(b.power_quiet == 29 && !b.due(2000).empty() && b.power_quiet == 15 && !b.due(3000).empty() && b.power_quiet == 0);
        pod_mesh_power(&b, POD_MESH_QUIET);
        assert(b.quiet[mark] == 0);
    }
    // A new address after a restart: the friend is not known any more, and the old way leads nowhere.
    {
        pod_mesh_t fresh;
        for (uint32_t unique : {0U, 1U, 0x12345678U, 0xFFFFFFFFU}) {
            pod_mesh_init(&fresh, 0, unique);
            assert(fresh.address >= 0x8000U);  // never the number of a radio
        }
        Pod a(1);
        a.friend_ = 5;
        a.friend_hops = 3;
        pod_mesh_rename(&a, 1);
        pod_mesh_rename(&a, 0);
        assert(a.friend_ == 5 && a.address == 1);
        pod_mesh_rename(&a, 0x1234);
        assert(a.friend_ == 0 && a.friend_hops == 0 && a.address == 0x1234);
        for (uint32_t k = 0; k < 70000; k += 7) assert((pod_mesh_mark(static_cast<uint16_t>(k)) != 0) == (static_cast<uint16_t>(k) != 0));
    }

    // The ESP32 names the packet it could read. The commands exist only for a pod that has a mesh.
    pod_caps_t caps{};
    caps.mtu = POD_MAX_PAYLOAD;
    caps.flags = POD_FLAG_MESH | POD_FLAG_SOUND;
    caps.hops = 15;
    caps.relay = true;
    caps.load = 6;
    caps.relayed = 0x1234;
    std::strcpy(caps.name, "E22-SX1268");
    uint8_t announce[POD_MAX_FRAME];
    peer.feed_rx(longest.data(), longest.size());
    RxResult rx;
    assert(peer.poll_rx(rx) && peer.build_pod_taken(rx.packet).empty() && peer.build_pod_relay(true).empty() &&
           peer.build_pod_address(1, 10).empty());
    const auto packet = rx.packet;
    peer.feed_rx(announce, pod_encode_caps_response(2, &caps, announce));
    assert(peer.poll_rx(rx) && peer.caps().mesh() && peer.caps().relay && peer.caps().hops == 15 && peer.caps().load == 6);
    assert(peer.caps().relayed == 0x1234 && peer.caps().name == "E22-SX1268" && peer.caps().groups);
    const uint16_t size = pod_encode_caps_response(2, &caps, announce);
    announce[POD_HEADER_SIZE + 25U] = 0; // the firmware before the groups
    const uint16_t crc = pod_crc16_ccitt(announce + 1, size - 3U);
    announce[size - 2] = static_cast<uint8_t>(crc >> 8U);
    announce[size - 1] = static_cast<uint8_t>(crc);
    peer.feed_rx(announce, size);
    assert(peer.poll_rx(rx) && peer.caps().mesh() && !peer.caps().groups && peer.build_pod_rear(80, 1, 2).empty());
    peer.feed_rx(announce, pod_encode_caps_response(2, &caps, announce));
    assert(peer.poll_rx(rx) && peer.caps().rear);
    pod_filter_t uart;
    pod_filter_init(&uart);
    pod_event_t ev;
    const auto told = [&](const Bytes& command, pod_action_t action) {
        pod_filter_push(&uart, command.data(), command.size());
        return pod_filter_next(&uart, &ev) && ev.action == action;
    };
    assert(told(peer.build_pod_rear(80, 1, 2), POD_ACTION_LOCAL_REAR) && ev.rear[0] == 80 && ev.rear[1] == 1 && ev.rear[2] == 2);
    assert(told(peer.build_pod_relay(false), POD_ACTION_LOCAL_RELAY) && !ev.relay);
    assert(told(peer.build_pod_relay(true), POD_ACTION_LOCAL_RELAY) && ev.relay);
    assert(told(peer.build_pod_address(0xBEEF, 12), POD_ACTION_LOCAL_ADDRESS) && ev.address == 0xBEEF && ev.limit == 12);
    assert(told(peer.build_pod_taken(packet), POD_ACTION_LOCAL_TAKEN));
    for (bool mine : {false, true}) {
        Pod b(2);
        b.hear(Pod(1).send(longest));
        pod_mesh_taken(&b, static_cast<uint16_t>(ev.taken_crc ^ (mine ? 0 : 1)));
        assert(b.due(1000).empty() == mine);
    }

    // At another speed or late nothing is sent on; an SOS of our own passing by does not count.
    const auto waiting = [&] {
        Pod b(2);
        assert(b.hear(Pod(1).send(longest)));
        return b;
    };
    Pod b = waiting();
    assert(b.due(1000, 9).empty() && b.due(1000).empty());
    b = waiting();
    assert(b.due(50, 9).empty() && !b.due(1000).empty());
    b = waiting();
    assert(b.due(POD_MESH_EXPIRES_MS).empty());

    // A stranger who floods the network gets a tenth of the air and no more.
    b = Pod(2);
    uint64_t on_air = 0;
    uint32_t now = 0;
    for (; now < 3600000; now += 50) {
        Bytes junk(longest);
        std::memcpy(junk.data() + 10, &now, 4);
        const uint16_t crc = pod_crc16_ccitt(junk.data() + 1, junk.size() - 3);
        pod_put_crc(junk.data() + junk.size() - 2, crc);
        b.hear(Pod(1).send(junk), now);
        const Bytes relay = b.due(now);
        if (relay.empty()) continue;
        const uint32_t length = pod_airtime_ms(static_cast<uint16_t>(relay.size()), 7);
        on_air += length;
        pod_mesh_spend(&b, length);
    }
    assert(on_air > 200000 && on_air <= 3600000 / POD_MESH_DUTY + POD_MESH_STORE_MS);
    pod_mesh_spend(&b, 1000000);
    assert(b.store_ms == 0);
    pod_mesh_earn(&b, now + 4000000000U);
    assert(b.store_ms == POD_MESH_STORE_MS);

    for (int n : {1, 17, 38, 63, 253}) { // the usual formula of LoRa
        for (int sf : {7, 9}) {
            const double symbols = 20.25 + 5 * std::ceil(std::max(0, 8 * n - 4 * sf + 44) / (4.0 * sf));
            assert(std::abs(symbols * (1 << sf) / 125 - pod_airtime_ms(static_cast<uint16_t>(n), static_cast<uint8_t>(sf))) <= 1);
        }
    }
    // One relay on the way: message, pause, receipt, pause fit into the longer wait.
    const uint32_t one = hal.recommended_ack_timeout_ms(1) - hal.recommended_ack_timeout_ms(0);
    assert(one >= pod_airtime_ms(253, 7) + pod_airtime_ms(35, 7) + 2 * (POD_MESH_WAIT_MS + pod_mesh_delay_ms(9, 7, 8, 3)));
    std::cout << "Mesh of radio pods: PASS, " << sizeof(pod_mesh_t) << " bytes of memory\n";
}

int main() {
    oled::test();
    mesh_test();
    using namespace radio_hal;

    // 1. Verify STM32 BLACK RADIO POD filter blocks ESP32-C6 ROM boot text & stray 0xA5
    //    while handling SRP v2 GET_CAPS / CONFIG locally and forwarding encrypted frames on air.
    Adapter hal(1, Profile::SrpV2);
    pod_filter_t stm_filter;
    pod_filter_init(&stm_filter);

    const char* rom_banner = "ESP-ROM:esp32c6-20220919\r\nBuild:Sep 19 2022\r\n";
    pod_filter_push(&stm_filter, reinterpret_cast<const uint8_t*>(rom_banner), std::strlen(rom_banner));
    const uint8_t stray_sof = 0xA5;
    pod_filter_push(&stm_filter, &stray_sof, 1);

    // Hot-swap probe from RED CORE
    const auto probe_bytes = hal.on_pod_hot_swap();
    assert(!probe_bytes.empty());
    pod_filter_push(&stm_filter, probe_bytes.data(), probe_bytes.size());

    pod_event_t ev;
    assert(pod_filter_next(&stm_filter, &ev));
    assert(ev.action == POD_ACTION_LOCAL_GET_CAPS);
    assert(stm_filter.dropped_noise_bytes >= std::strlen(rom_banner));

    // STM32 replies with E22-SX1268 capability passport (never transmitted on air)
    pod_caps_t pod_caps{};
    pod_caps.mtu = POD_MAX_PAYLOAD;
    pod_caps.air_bps = 5470;
    pod_caps.freq_hz = 433175000U;
    pod_caps.power_dbm = -5;
    pod_caps.last_rssi = -42;
    pod_caps.last_snr = 11;
    pod_caps.flags = POD_FLAG_RSSI_SNR | POD_FLAG_FREQ_CTRL | POD_FLAG_PWR_CTRL | POD_FLAG_SOUND;
    std::strncpy(pod_caps.name, "E22-SX1268", sizeof(pod_caps.name) - 1);
    pod_caps.name[sizeof(pod_caps.name) - 1] = 0;

    uint8_t resp_wire[POD_MAX_FRAME];
    const uint16_t resp_len = pod_encode_caps_response(1, &pod_caps, resp_wire);
    hal.feed_rx(resp_wire, resp_len);
    RxResult rx;
    assert(hal.poll_rx(rx));
    assert(rx.event == RxResult::Event::PodCapsUpdated);
    assert(rx.caps.discovered && rx.caps.name == "E22-SX1268");
    assert(hal.effective_mtu() == POD_MAX_PAYLOAD - 1);

    // Local CONFIG frame (-9 dBm low-power mode) is intercepted locally by STM32
    const auto cfg_bytes = hal.build_pod_config(433175000U, -9, 9);
    pod_filter_push(&stm_filter, cfg_bytes.data(), cfg_bytes.size());
    assert(pod_filter_next(&stm_filter, &ev));
    assert(ev.action == POD_ACTION_LOCAL_CONFIG);
    assert(ev.cfg_freq_hz == 433175000U && ev.cfg_power_dbm == -9 && ev.cfg_sf == 9);

    // A config frame of another length is dropped, not transmitted
    stm32::Frame old_cfg;
    old_cfg.node = 1;
    old_cfg.type = static_cast<uint8_t>(stm32::Type::Data);
    old_cfg.payload = {POD_ENV_CONFIG, 0, 0, 0, 0, 0};
    std::vector<uint8_t> old_wire;
    assert(stm32::encode(old_cfg, old_wire));
    pod_filter_push(&stm_filter, old_wire.data(), old_wire.size());
    assert(pod_filter_next(&stm_filter, &ev) && ev.action == POD_ACTION_NONE);

    // The sound command stays inside the pod: it is not sent, and nobody can give it over the air
    assert(Adapter(1, Profile::SrpV2).build_pod_sound(2000, 150).empty()); // a pod that has not announced a buzzer
    const auto sound = hal.build_pod_sound(2000, 150);
    pod_filter_push(&stm_filter, sound.data(), sound.size());
    assert(pod_filter_next(&stm_filter, &ev));
    assert(ev.action == POD_ACTION_LOCAL_SOUND && ev.tone_hz == 2000 && ev.tone_ms == 150);
    assert(!pod_air_valid(sound.data(), sound.size()));
    old_cfg.payload = {POD_ENV_SOUND, 1};
    assert(stm32::encode(old_cfg, old_wire));
    pod_filter_push(&stm_filter, old_wire.data(), old_wire.size());
    assert(pod_filter_next(&stm_filter, &ev) && ev.action == POD_ACTION_NONE);

    // Encrypted ciphertext frame is forwarded to SX1268 on air and decoded cleanly on peer RED CORE
    OpaquePacket tx_pkt{EnvelopeKind::SecureData, 1, {0x02, 0xAA, 0xBB, 0xA5, 0xC0, 0xDB, 0x42}};
    std::vector<uint8_t> wire;
    assert(hal.encode_tx(tx_pkt, wire));
    pod_filter_push(&stm_filter, wire.data(), wire.size());
    assert(pod_filter_next(&stm_filter, &ev));
    assert(ev.action == POD_ACTION_RF_TX && ev.raw_len == wire.size());

    Adapter peer_hal(2, Profile::SrpV2);
    peer_hal.feed_rx(ev.raw_frame, ev.raw_len);
    assert(peer_hal.poll_rx(rx));
    assert(rx.event == RxResult::Event::PacketReady);
    assert(rx.packet.kind == EnvelopeKind::SecureData && rx.packet.bytes == tx_pkt.bytes);

    // 2. Swappable custom KISS TNC (0xC0) modem with FEND/FESC bytes inside ciphertext
    Adapter kiss_tx(1, Profile::KissTnc);
    Adapter kiss_rx(2, Profile::KissTnc);
    kiss_tx.configure_manual(96, 1200);
    assert(kiss_tx.effective_mtu() == 95);
    assert(kiss_tx.recommended_ack_timeout_ms() > 3000U);
    assert(kiss_tx.encode_tx(tx_pkt, wire));
    assert(wire.front() == 0xC0 && wire.back() == 0xC0);
    kiss_rx.feed_rx(wire.data(), wire.size());
    assert(kiss_rx.poll_rx(rx));
    assert(rx.event == RxResult::Event::PacketReady && rx.packet.bytes == tx_pkt.bytes);

    for (int i = 0; i < 100; ++i) kiss_rx.feed_rx(wire.data(), wire.size());
    assert(kiss_rx.rx_errors() == 84);
    for (int i = 0; i < 16; ++i) assert(kiss_rx.poll_rx(rx));
    assert(!kiss_rx.poll_rx(rx));
    assert(!pod_air_valid(probe_bytes.data(), probe_bytes.size()));
    assert(!pod_air_valid(resp_wire, resp_len));
    assert(!pod_air_valid(cfg_bytes.data(), cfg_bytes.size()));
    assert(!pod_air_valid(old_wire.data(), old_wire.size()));
    assert(pod_air_valid(ev.raw_frame, ev.raw_len));
    assert(!pod_air_valid(ev.raw_frame, ev.raw_len - 1));
    ev.raw_frame[6] ^= 1;
    assert(!pod_air_valid(ev.raw_frame, ev.raw_len));

    for (auto bad : {"\xc0\xaf", "\xf4\x90\x80\x80", "\xed\xa0\x80", "bad\xd0"}) {
        assert(device_web::json_escape(bad) == "\\ufffd");
        assert(!chat::Beacon::valid(bad));
    }
    assert(device_web::json_escape("я\n\"") == "я\\n\\\"");
    assert(!chat::Beacon::valid("x\n") && !chat::Beacon::valid("\xc2\x81"));
    assert(chat::Beacon::valid(std::string(96, 'x')) && !chat::Beacon::valid(std::string(97, 'x')));
    chat::Beacon beacon;
    assert(beacon.receive("SOS", 0));
    assert(!beacon.receive("SOS", 14999));
    assert(beacon.receive("SOS 55.1,37.2", 14999)); // somebody else
    assert(beacon.receive("SOS", 15000));
    assert(beacon.receive("a", 15000) && beacon.receive("b", 15000) && !beacon.receive("c", 15000)); // a flood
    assert(beacon.receive("c", 30000));
    std::deque<chat::ChatEntry> history;
    for (unsigned i = 0; i < 32; ++i) chat::append_message(history, {1, "real", "rx"});
    chat::append_message(history, {2, "SOS", "sos"});
    assert(history.size() == 32 && history.back().status == "rx");
    history.pop_front();
    chat::append_message(history, {2, "SOS", "sos"});
    chat::append_message(history, {3, "SOS", "sos_tx"});
    assert(history.size() == 32 && history.back().status == "sos_tx");
    chat::append_message(history, {4, "new", "tx_wait"});
    for (const auto& row : history) assert(!row.beacon());

    for (bool far : {false, true}) {
        beacon.set(true, "SOS @GEO", 100);
        const auto batch = beacon.batch(hal, 1, far, 100);
        assert(!batch.empty() && beacon.sent == 0);
        pod_filter_push(&stm_filter, batch.data(), batch.size());
        for (int sf : {7, 9}) {
            assert(pod_next_idle(&stm_filter, &ev, false) && ev.action == POD_ACTION_LOCAL_CONFIG);
            assert(ev.cfg_sf == sf && ev.cfg_power_dbm == RADIO_POWER_DBM);
            assert(pod_next_idle(&stm_filter, &ev, false) && ev.action == POD_ACTION_RF_TX);
            assert(pod_air_valid(ev.raw_frame, ev.raw_len) && ev.raw_frame[6] == 0xe7);
            peer_hal.feed_rx(ev.raw_frame, ev.raw_len);
            assert(peer_hal.poll_rx(rx) && rx.packet.kind == EnvelopeKind::Sos);
            assert(std::string(rx.packet.bytes.begin(), rx.packet.bytes.end()) == "SOS @GEO");
            assert(!pod_next_idle(&stm_filter, &ev, true));
        }
        assert(pod_next_idle(&stm_filter, &ev, false) && ev.cfg_sf == (far ? 9 : 7));
        assert(!stm_filter.len);
        beacon.awaiting = true;
        assert(beacon.transmitted() && !beacon.transmitted() && beacon.sent == 1);
        assert(beacon.batch(hal, 1, far, 30099).empty());
        assert(!beacon.batch(hal, 1, far, 30100).empty());
        beacon.set(false, "", 30200);
        assert(beacon.batch(hal, 1, far, 70000).empty());
    }

    assert(radio_rx_limit_ms(9, true) >= 1300 && radio_rx_limit_ms(9, false) >= 200);
    pod_backoff_t wait{};
    assert(!pod_can_send(&wait, true, 0, 42, 181));
    assert(!pod_can_send(&wait, false, 66, 0, 181));
    assert(pod_can_send(&wait, false, 67, 0, 181));
    assert(!pod_can_send(&wait, true, 100, 90, 181));
    assert(!pod_can_send(&wait, false, 169, 0, 181));
    assert(pod_can_send(&wait, false, 215, 0, 181));

    // 3. Swappable Raw Transparent UART profile (e.g. bare E32 or custom transceiver)
    Adapter raw_tx(1, Profile::RawTransparent);
    Adapter raw_rx(2, Profile::RawTransparent);
    raw_tx.configure_manual(58, 2400);
    assert(raw_tx.encode_tx(tx_pkt, wire));
    raw_rx.feed_rx(wire.data(), wire.size());
    assert(raw_rx.poll_rx(rx));
    assert(rx.event == RxResult::Event::PacketReady && rx.packet.bytes == tx_pkt.bytes);

    std::cout << "RED/BLACK modular Radio HAL (SRP v2, KISS, Raw) & STM32 pod filter: PASS\n";
    return 0;
}
