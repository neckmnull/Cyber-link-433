#include "c6_peripherals.h"
#include "security_core.h"
#include "tamper_guard.h"
#include "radio_events.h"
#include "range_agreement.h"

#include <cassert>
#include <cstring>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> from_hex(const char* hex) {
    std::vector<uint8_t> out;
    auto nibble = [](char c) -> uint8_t {
        if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(c - 'a' + 10);
        if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(c - 'A' + 10);
        return 0;
    };
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2) {
        out.push_back(static_cast<uint8_t>((nibble(hex[i]) << 4U) | nibble(hex[i + 1])));
    }
    return out;
}

void test_rfc_primitives() {
    using namespace security;
    // 1. FIPS 180-4 SHA-256("abc")
    uint8_t digest[32];
    sha256(reinterpret_cast<const uint8_t*>("abc"), 3, digest);
    const auto exp_sha = from_hex("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(constant_time_eq(digest, exp_sha.data(), 32));

    // 2. RFC 5869 HKDF-SHA256 Test Case 1
    const std::vector<uint8_t> ikm(22, 0x0b);
    const auto salt = from_hex("000102030405060708090a0b0c");
    const auto info = from_hex("f0f1f2f3f4f5f6f7f8f9");
    uint8_t okm[42];
    hkdf_sha256(salt.data(), salt.size(), ikm.data(), ikm.size(), info.data(), info.size(), okm, sizeof(okm));
    const auto exp_okm = from_hex(
        "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865");
    assert(constant_time_eq(okm, exp_okm.data(), sizeof(okm)));

    // 3. RFC 7748 Section 6.1 X25519 Test Vectors
    const auto a_hex = from_hex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    const auto b_hex = from_hex("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    const auto exp_apub = from_hex("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    const auto exp_bpub = from_hex("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
    const auto exp_shared = from_hex("4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742");
    Key32 a_priv{}, b_priv{}, a_pub{}, b_pub{}, sh_ab{}, sh_ba{}, zero_pub{};
    std::memcpy(a_priv.data(), a_hex.data(), 32);
    std::memcpy(b_priv.data(), b_hex.data(), 32);
    x25519_public_from_private(a_priv, a_pub);
    x25519_public_from_private(b_priv, b_pub);
    assert(constant_time_eq(a_pub.data(), exp_apub.data(), 32));
    assert(constant_time_eq(b_pub.data(), exp_bpub.data(), 32));
    assert(x25519_shared_secret(a_priv, b_pub, sh_ab));
    assert(x25519_shared_secret(b_priv, a_pub, sh_ba));
    assert(constant_time_eq(sh_ab.data(), exp_shared.data(), 32));
    assert(constant_time_eq(sh_ba.data(), exp_shared.data(), 32));
    assert(!x25519_shared_secret(a_priv, zero_pub, sh_ab)); // Low-order rejection

    // RFC 7748 Section 5.2: 1 and 1000 iterations, each result is the next scalar.
    Key32 k{}, u{};
    k[0] = u[0] = 9;
    const uint8_t after_1[4] = {0x42, 0x2c, 0x8e, 0x7a}, after_1000[4] = {0x68, 0x4c, 0xf5, 0x9b};
    for (int i = 0; i < 1000; ++i) {
        Key32 r{};
        assert(x25519_shared_secret(k, u, r));
        u = k;
        k = r;
        if (i == 0) assert(std::memcmp(k.data(), after_1, 4) == 0);
    }
    assert(std::memcmp(k.data(), after_1000, 4) == 0);

    // 4. AES-256-CCM encrypt/decrypt and integrity checks (8B & 16B tags)
    Key32 key{};
    for (size_t i = 0; i < 32; ++i) key[i] = static_cast<uint8_t>(i * 7 + 3);
    Nonce13 nonce{};
    for (size_t i = 0; i < 13; ++i) nonce[i] = static_cast<uint8_t>(0xA0 + i);
    const std::string msg = "StealthMesh RED CORE AES-256-CCM";
    const uint8_t aad[] = {0x02, 0x11, 0x22, 0x33};
    std::vector<uint8_t> ct(msg.size()), pt(msg.size());
    uint8_t tag[16];
    for (size_t tlen : {size_t{8}, size_t{16}}) {
        assert(aes256_ccm_encrypt(key, nonce, aad, sizeof(aad),
                                  reinterpret_cast<const uint8_t*>(msg.data()), msg.size(),
                                  ct.data(), tag, tlen));
        assert(aes256_ccm_decrypt(key, nonce, aad, sizeof(aad),
                                  ct.data(), ct.size(), tag, tlen, pt.data()));
        assert(std::memcmp(pt.data(), msg.data(), msg.size()) == 0);
        ct[0] ^= 0x01;
        assert(!aes256_ccm_decrypt(key, nonce, aad, sizeof(aad),
                                   ct.data(), ct.size(), tag, tlen, pt.data()));
        ct[0] ^= 0x01;
        tag[tlen - 1] ^= 0x80;
        assert(!aes256_ccm_decrypt(key, nonce, aad, sizeof(aad),
                                   ct.data(), ct.size(), tag, tlen, pt.data()));
    }
}

void test_vault_pin_duress_and_crypto_shred() {
    using namespace security;
    uint8_t ent[64], noise[32];
    for (size_t i = 0; i < 64; ++i) ent[i] = static_cast<uint8_t>(0x31 + i);
    for (size_t i = 0; i < 32; ++i) noise[i] = static_cast<uint8_t>(0xEE - i);

    SecurityVault v;
    assert(!v.provision("1234", "1234", ent, 16)); // Identical normal & duress rejected
    assert(v.provision("4829", "9110", ent, 16));
    assert(v.state() == VaultState::Armed);

    // Encrypt microSD chunk while Armed
    const std::vector<uint8_t> secret_log = {'C', 'H', 'A', 'T', '1'};
    std::vector<uint8_t> sd_chunk, sd_plain;
    assert(v.encrypt_storage_chunk(7, secret_log, sd_chunk));
    const VaultBlob saved = v.blob();

    // Reload locked blob: 4 wrong attempts stay Locked, normal PIN unlocks & recovers microSD chunk
    SecurityVault v2;
    assert(v2.load_blob(saved));
    assert(v2.state() == VaultState::Locked);
    assert(!v2.decrypt_storage_chunk(7, sd_chunk, sd_plain));
    for (int i = 0; i < 4; ++i) assert(v2.unlock("0000", noise) == VaultState::Locked);
    assert(v2.unlock("4829", noise) == VaultState::Armed);
    assert(v2.decrypt_storage_chunk(7, sd_chunk, sd_plain));
    assert(sd_plain == secret_log);

    // 5 wrong attempts -> permanent Zeroized
    SecurityVault v3;
    v3.load_blob(saved);
    for (int i = 0; i < 4; ++i) assert(v3.unlock("9999", noise) == VaultState::Locked);
    assert(v3.unlock("9999", noise) == VaultState::Zeroized);
    assert(!v3.blob().provisioned);

    // Duress PIN silently Crypto-Shreds real KEK and enters DecoyMode
    SecurityVault v4;
    v4.load_blob(saved);
    assert(v4.unlock("9110", noise) == VaultState::DecoyMode);
    assert(!v4.blob().provisioned);
    assert(!v4.decrypt_storage_chunk(7, sd_chunk, sd_plain));
    // A decoy checks its PIN too: accepting any code would give it away. It locks like a real vault.
    assert(v4.last_pin_ok());
    assert(v4.unlock("1111", noise) == VaultState::DecoyMode && !v4.last_pin_ok());
    assert(v4.failed_attempts() == 1);
    v4.lock();
    assert(v4.state() == VaultState::Locked);
    assert(v4.unlock("9110", noise) == VaultState::DecoyMode && v4.last_pin_ok());
    // Re-loading shredded blob cannot be unlocked even with original normal PIN
    SecurityVault v5;
    assert(!v5.load_blob(v4.blob()));
}

void test_open_vault_checks_pin() {
    using namespace security;
    uint8_t ent[64], noise[32];
    for (size_t i = 0; i < 64; ++i) ent[i] = static_cast<uint8_t>(i * 5 + 1);
    for (size_t i = 0; i < 32; ++i) noise[i] = static_cast<uint8_t>(i);
    SecurityVault v;
    assert(v.provision("4829", "9110", ent, 10));
    assert(v.unlock("0000", noise) == VaultState::Armed && !v.last_pin_ok());
    assert(v.failed_attempts() == 1);
    assert(v.unlock("4829", noise) == VaultState::Armed && v.last_pin_ok());
    assert(v.failed_attempts() == 0);
    v.lock();
    Key32 priv{}, pub{};
    assert(v.state() == VaultState::Locked && !v.derive_identity_x25519(priv, pub));
    assert(v.unlock("4829", noise) == VaultState::Armed && v.last_pin_ok());
    // The duress PIN works on an open vault as well.
    assert(v.unlock("9110", noise) == VaultState::DecoyMode && v.last_pin_ok());
    assert(!v.blob().provisioned);
}

using Packets = std::vector<std::vector<uint8_t>>;

// Runs both radios on a 2 s retry timer; `lose(n)` drops the n-th packet in the air.
template <typename Lose>
int run_pairing(security::PairingSession& a, security::PairingSession& b, Packets to_b, Packets to_a,
                security::PairState goal, Lose& lose, int max_rounds = 60) {
    int sent = 0;
    for (int round = 0; round < max_rounds; ++round) {
        for (int hop = 0; hop < 6 && !(to_a.empty() && to_b.empty()); ++hop) {
            Packets next_a, next_b;
            for (const auto& p : to_b) {
                if (lose(sent++)) continue;
                for (auto& r : b.on_packet(p, 0)) next_a.push_back(r);
            }
            for (const auto& p : to_a) {
                if (lose(sent++)) continue;
                for (auto& r : a.on_packet(p, 0)) next_b.push_back(r);
            }
            to_a = next_a;
            to_b = next_b;
        }
        if (a.state() == goal && b.state() == goal) {
            assert(to_a.empty() && to_b.empty()); // no endless exchange once both are done
            return round;
        }
        to_b = a.build_sack_or_retry();
        to_a = b.build_sack_or_retry();
    }
    return -1;
}

void test_pairing_survives_late_start_and_loss() {
    using namespace security;
    Key32 pa{}, pb{};
    pa.fill(7);
    pb.fill(9);
    uint8_t ea[48], eb[48];
    for (size_t i = 0; i < 48; ++i) {
        ea[i] = static_cast<uint8_t>(i + 1);
        eb[i] = static_cast<uint8_t>(200 - i);
    }
    for (size_t mtu : {size_t{220}, size_t{48}}) {
        for (uint32_t seed = 0; seed < 300; ++seed) { // seed 0 loses nothing, the rest 30% at random
            uint32_t x = seed * 2654435761U + 1U;
            auto lose = [seed, x](int) mutable {
                x ^= x << 13U;
                x ^= x >> 17U;
                x ^= x << 5U;
                return seed != 0 && x % 10U < 3U;
            };
            PairingSession a, b;
            for (const auto& p : a.start(PairingMedium::RadioPod, pa, ea, mtu)) b.on_packet(p, 0);
            const Packets first = b.start(PairingMedium::RadioPod, pb, eb, mtu);
            assert(run_pairing(a, b, {}, first, PairState::WaitSasConfirm, lose) >= 0);
            assert(a.sas_code() == b.sas_code());
            assert(a.peer_fingerprint().size() == 19 && a.peer_fingerprint() != b.peer_fingerprint());

            // The first person confirms, the second one a while later.
            Packets confirm = a.confirm_sas();
            for (int i = 0; i < 3; ++i) {
                for (const auto& p : a.build_sack_or_retry()) b.on_packet(p, 0);
            }
            assert(b.state() == PairState::WaitSasConfirm);
            assert(run_pairing(a, b, confirm, b.confirm_sas(), PairState::Established, lose) >= 0);
            SessionKeys ka{}, kb{};
            assert(a.export_session_keys(ka) && b.export_session_keys(kb));
            assert(constant_time_eq(ka.tx_chain.data(), kb.rx_chain.data(), 32));
        }
    }
}

void test_lost_ack_and_long_silence() {
    using namespace security;
    SessionKeys ka{}, kb{};
    ka.tx_chain.fill(1);
    ka.rx_chain.fill(2);
    kb.tx_chain.fill(2);
    kb.rx_chain.fill(1);
    RatchetChannel a, b;
    a.activate(ka);
    b.activate(kb);
    AckCache acks;
    std::vector<uint8_t> m;
    std::string text;
    uint16_t id = 0;
    assert(a.encrypt_message(5, "привет", m));
    chat::PendingSends sends;
    sends.submit([] { return false; });
    assert(!sends.busy());
    sends.submit([] { return true; });
    sends.submit([] { return true; });
    sends.complete();
    assert(sends.busy()); // even a late final confirmation must leave before ESP-NOW stops
    sends.complete();
    assert(!sends.busy());
    chat::LinkActivity link;
    assert(link.seconds(1000) == "null");
    using Kind = radio_hal::EnvelopeKind;
    assert(!link.decrypt(b, {Kind::Sos, 1, m}, id, text, 20));
    auto bad = m;
    bad.back() ^= 1;
    assert(!link.decrypt(b, {Kind::SecureData, 1, bad}, id, text, 30));
    assert(link.seconds(1000) == "null");
    assert(link.decrypt(b, {Kind::SecureData, 1, m}, id, text, 1000) && id == 5);
    assert(!link.decrypt(b, {Kind::SecureData, 1, m}, id, text, 2000));
    assert(link.seconds(45000) == "44");
    std::vector<uint8_t> ack;
    assert(b.encrypt_ack(5, ack));
    assert(link.decrypt(a, {Kind::SecureAck, 2, ack}, id, text, 45000));
    assert(link.seconds(46001) == "1");
    chat::RangeAgreement range;
    std::vector<uint8_t> request;
    assert(range.start(true, 456, 46001, [&](const auto& record) {
        return a.encrypt_message(0, record, request);
    }));
    assert(link.decrypt(b, {Kind::SecureData, 1, request}, id, text, 46500));
    assert(id == 0 && !chat::valid_text(text)); // previous firmware silently discards it
    assert(link.seconds(47000) == "0");
    range.tick(62001, [](const auto&) { return false; });
    assert(!range.far() && range.state() == chat::RangeAgreement::State::Failed);
    assert(a.encrypt_message(5, "привет", m));
    assert(b.decrypt_message(m, id, text) && id == 5);
    acks.remember(m, id);
    // The ACK was lost: the same frame comes again and is acknowledged, not shown twice.
    assert(!b.decrypt_message(m, id, text));
    id = 0;
    assert(acks.repeated(m, id) && id == 5);
    std::vector<uint8_t> forged = m;
    forged.back() ^= 1;
    assert(!acks.repeated(forged, id));
    assert(acks.repeated(m, id) && acks.repeated(m, id) && !acks.repeated(m, id)); // bounded

    // 300 messages are lost out of range; the channel works again without pairing.
    for (int i = 0; i < 300; ++i) assert(a.encrypt_message(6, "x", m));
    assert(a.encrypt_message(7, "снова на связи", m));
    assert(b.decrypt_message(m, id, text) && id == 7);
    // Any gap up to the limit is caught up with, and the channel goes on as before.
    for (uint32_t lost : {1U, 7U, 8U, 9U, 11U, 63U, 64U, 65U, 1023U, max_rx_gap, max_rx_gap + 1}) {
        a.activate(ka);
        b.activate(kb);
        for (uint32_t i = 0; i < lost; ++i) assert(a.encrypt_message(1, "x", m));
        for (uint16_t i = 0; i < 1000; ++i) {
            assert(a.encrypt_message(i, "y", m));
            assert(b.decrypt_message(m, id, text) == (lost <= max_rx_gap));
        }
    }
}

int persisted_attempts = 0;
security::SecurityVault* persisted_vault = nullptr;
void persist_probe() { persisted_attempts = persisted_vault->blob().failed_attempts; }

void test_power_cut_does_not_give_free_attempts() {
    using namespace security;
    uint8_t ent[64], noise[32] = {};
    for (size_t i = 0; i < 64; ++i) ent[i] = static_cast<uint8_t>(i * 3 + 1);
    SecurityVault v;
    assert(v.provision("4829", "9110", ent, 10));
    v.lock();
    persisted_vault = &v;
    assert(v.unlock("4829", noise, persist_probe) == VaultState::Armed);
    assert(persisted_attempts == 1 && v.failed_attempts() == 0); // counted first, forgiven after
    // Power was cut during the fifth attempt: the next one erases the keys, even with the right PIN.
    VaultBlob cut = v.blob();
    cut.failed_attempts = max_pin_attempts;
    SecurityVault w;
    assert(w.load_blob(cut));
    assert(w.unlock("4829", noise) == VaultState::Zeroized && !w.last_pin_ok());
}

void test_resume_after_reboot() {
    using namespace security;
    Key32 pa{}, pb{}, A{}, B{};
    pa.fill(7);
    pb.fill(9);
    x25519_public_from_private(pa, A);
    x25519_public_from_private(pb, B);
    uint32_t x = 12345;
    const auto rnd = [&x] {
        x ^= x << 13U;
        x ^= x >> 17U;
        x ^= x << 5U;
        return x;
    };
    uint8_t ent[32];
    const auto fresh = [&] {
        for (uint8_t& b : ent) b = static_cast<uint8_t>(rnd() >> 11U);
        return ent;
    };
    std::vector<uint8_t> old_hello;
    for (int seed = 0; seed < 60; ++seed) {
        ResumeSession a, b;
        a.configure(pa, B);
        b.configure(pb, A);
        a.begin(fresh()); // A has rebooted; B still works and starts only in odd runs
        if (seed % 2) b.begin(fresh());
        bool a_up = false, b_up = false;
        SessionKeys ka{}, kb{};
        int round = 0;
        for (; round < 80 && (!a_up || !b_up || a.running() || b.running()); ++round) {
            if (round % 4 == 3) { // the radios restart a stuck exchange
                if (a.running()) a.begin(fresh());
                if (b.running()) b.begin(fresh());
            }
            std::vector<std::vector<uint8_t>> to_a{b.packet()}, to_b{a.packet()};
            if (!b.running()) to_a.clear();
            if (!a.running()) to_b.clear();
            if (round == 0) old_hello = seed ? old_hello : a.packet();
            if (round == 1 && seed) to_b.push_back(old_hello); // replay from an earlier run
            for (int hop = 0; hop < 6; ++hop) {
                std::vector<std::vector<uint8_t>> na, nb;
                for (const auto& p : to_b) {
                    if (seed && rnd() % 10U < 3U) continue;
                    const auto r = b.on_packet(p, fresh());
                    if (!r.empty()) na.push_back(r);
                    if (b.take_keys(kb)) b_up = true;
                }
                for (const auto& p : to_a) {
                    if (seed && rnd() % 10U < 3U) continue;
                    const auto r = a.on_packet(p, fresh());
                    if (!r.empty()) nb.push_back(r);
                    if (a.take_keys(ka)) a_up = true;
                }
                to_a = na;
                to_b = nb;
                if (hop == 5) assert(to_a.empty() && to_b.empty()); // no endless exchange
            }
        }
        assert(a_up && b_up && !a.running() && !b.running());
        assert(ka.tx_chain == kb.rx_chain && ka.rx_chain == kb.tx_chain && ka.tag_key == kb.tag_key);
        assert(ka.tx_chain != ka.rx_chain);
    }

    // A stranger who knows both public keys cannot start or finish an exchange.
    Key32 pm{};
    pm.fill(3);
    ResumeSession b, m;
    b.configure(pb, A);
    m.configure(pm, B);
    m.begin(fresh());
    assert(b.on_packet(m.packet(), fresh()).empty() && !b.running());
    // A replayed first packet gets an answer but never replaces the keys in use.
    SessionKeys unused{};
    b.on_packet(old_hello, fresh());
    assert(!b.take_keys(unused));
    // A changed or reflected packet is ignored.
    ResumeSession a;
    a.configure(pa, B);
    a.begin(fresh());
    auto p = a.packet();
    assert(a.on_packet(p, fresh()).empty());
    p[10] ^= 1;
    ResumeSession c;
    c.configure(pb, A);
    assert(c.on_packet(p, fresh()).empty() && !c.running());
}

// The callsign mode: everybody can read the packet, nobody can change or repeat it.
void test_open_packets(const security::SessionKeys& ka, const security::SessionKeys& kb) {
    security::RatchetChannel a, b;
    a.activate(ka);
    b.activate(kb);
    std::vector<uint8_t> packet, answer;
    uint16_t id = 0;
    std::string text;
    assert(a.encrypt_message(1, "secret", packet));
    assert(std::string(packet.begin(), packet.end()).find("secret") == std::string::npos);
    assert(b.decrypt_message(packet, id, text) && text == "secret" && !b.last_open());
    a.set_callsign("R1ABC");
    const std::string longest = "a:b " + std::string(196, 'x');
    assert(a.encrypt_message(2, longest, packet) && !a.encrypt_message(3, longest + "x", answer));
    assert(std::string(packet.begin(), packet.end()).find("R1ABC:" + longest) == 9 && packet.size() == 7 + 2 + 6 + 200 + 8);
    for (size_t k = 0; k < packet.size(); ++k) {
        auto forged = packet;
        forged[k] ^= 1; // the version too: an open packet does not pass for an encrypted one
        assert(!b.decrypt_message(forged, id, text));
    }
    assert(!b.decrypt_ack(packet, id));
    assert(b.decrypt_message(packet, id, text) && id == 2 && text == longest && b.last_open());
    assert(!b.decrypt_message(packet, id, text));
    b.set_callsign("UA9/R1ABC");
    assert(b.encrypt_ack(2, answer) && !a.decrypt_message(answer, id, text));
    assert(b.encrypt_ack(4, answer) && a.decrypt_ack(answer, id) && id == 4 && a.last_open());
    for (const char* bad : {"A", "AB", "R1ABCDEFGHI", "R1\nBC", "r1abc"}) {
        a.set_callsign(bad);
        assert(a.encrypt_message(5, "x", packet) && !b.decrypt_message(packet, id, text));
    }
    a.set_callsign("");
    assert(a.encrypt_message(5, "secret", packet) && b.decrypt_message(packet, id, text) && !b.last_open());
}

security::RatchetChannel::Mark flash_mark;
bool flash_works = true;

// The keys stay on the card over a restart. An old copy of the card must not bring used numbers back.
void test_kept_keys(const security::SessionKeys& ka, const security::SessionKeys& kb) {
    using security::RatchetChannel;
    const auto store = [](const RatchetChannel::Mark& m) { return flash_works && (flash_mark = m, true); };
    RatchetChannel a, b;
    a.on_mark(store);
    a.activate(ka);
    b.activate(kb);
    std::vector<uint8_t> packet, from_b, replay;
    uint16_t id = 0;
    std::string text;
    std::set<uint32_t> numbers;
    const auto talk = [&](RatchetChannel& from, RatchetChannel& to) {
        assert(from.encrypt_message(7, "text", packet) && to.decrypt_message(packet, id, text) && text == "text");
        return RatchetChannel::counter_of(packet);
    };
    RatchetChannel::State fresh, kept, stale;
    a.save(fresh);
    { // restarted before the first packet
        RatchetChannel c;
        assert(c.load(fresh, flash_mark));
    }
    for (int restart = 0; restart < 40; ++restart) {
        for (int k = 0; k < restart % 19; ++k) assert(numbers.insert(talk(a, b)).second);
        for (int k = 0; k < restart % 3; ++k) talk(b, a);
        if (restart == 20) replay = packet;
        a.save(kept);
        a = RatchetChannel();
        a.on_mark(store);
        assert(!a.active() && a.load(kept, flash_mark) && a.active());
        assert(numbers.insert(talk(a, b)).second); // no number is ever used twice
        talk(b, a);
        assert(!a.decrypt_message(packet, id, text));
        from_b = packet;
        if (restart == 30) a.save(stale);
    }
    assert(!replay.empty() && !a.decrypt_message(replay, id, text));
    // An old copy of the card goes on where the radio was: no number is used again, nothing is read twice.
    for (const auto& copy : {fresh, stale}) {
        RatchetChannel c;
        assert(c.load(copy, flash_mark) && c.tx_counter() == flash_mark.tx && c.rx_counter() == flash_mark.rx);
        assert(!c.decrypt_message(replay, id, text) && !c.decrypt_message(from_b, id, text));
    }
    auto far = flash_mark;
    far.rx += 5000;
    assert(!RatchetChannel().load(stale, far));
    auto other = flash_mark;
    other.epoch[0] ^= 1; // the keys have been changed since then
    a.save(kept);
    RatchetChannel c;
    assert(!c.load(kept, other));
    flash_works = false;
    int sent = 0;
    while (sent < 100 && a.encrypt_message(1, "x", packet)) ++sent;
    assert(sent < 16); // what cannot be remembered is not used
    assert(b.encrypt_message(1, "later", packet) && !a.decrypt_message(packet, id, text)); // and not read
    flash_works = true;
    assert(a.decrypt_message(packet, id, text) && text == "later");
    flash_works = true;
}

void test_contactless_pairing_and_ratchet() {
    using namespace security;
    Key32 a_stat{}, b_stat{};
    for (size_t i = 0; i < 32; ++i) {
        a_stat[i] = static_cast<uint8_t>(0x10 + i);
        b_stat[i] = static_cast<uint8_t>(0x50 + i);
    }
    uint8_t ent_a[48], ent_b[48];
    for (size_t i = 0; i < 48; ++i) {
        ent_a[i] = static_cast<uint8_t>(0x80 + i);
        ent_b[i] = static_cast<uint8_t>(0xC0 - i);
    }

    // 1. Proximity ESP-NOW: distant packet (-65 dBm) must be ignored; near (-30 dBm) succeeds.
    PairingSession pa, pb;
    auto a1 = pa.start(PairingMedium::ProximityEspNow, a_stat, ent_a, 200);
    auto b1 = pb.start(PairingMedium::ProximityEspNow, b_stat, ent_b, 200);
    assert(pb.on_packet(a1[0], -65).empty());
    assert(pb.state() == PairState::WaitCommit);

    auto b_rev = pb.on_packet(a1[0], -30);
    auto a_rev = pa.on_packet(b1[0], -28);
    assert(!b_rev.empty() && !a_rev.empty());
    for (const auto& p : b_rev) pa.on_packet(p, -29);
    for (const auto& p : a_rev) pb.on_packet(p, -31);
    assert(pa.state() == PairState::WaitSasConfirm);
    assert(pb.state() == PairState::WaitSasConfirm);
    assert(pa.sas_code() == pb.sas_code());
    assert(pa.sas_string() == pb.sas_string());

    // Confirm SAS on both sides -> identical mirrored SessionKeys
    auto a_cfm = pa.confirm_sas();
    auto b_cfm = pb.confirm_sas();
    for (const auto& p : b_cfm) pa.on_packet(p, -29);
    for (const auto& p : a_cfm) pb.on_packet(p, -29);
    assert(pa.state() == PairState::Established && pb.state() == PairState::Established);

    // Another pair with the same numbers 1 and 2 confirms its own code nearby: no alarm and no answer here.
    {
        uint8_t ent_c[48], ent_d[48];
        for (size_t i = 0; i < 48; ++i) ent_c[i] = static_cast<uint8_t>(i * 3 + 1), ent_d[i] = static_cast<uint8_t>(i * 5 + 2);
        PairingSession pc, pd;
        const auto c1 = pc.start(PairingMedium::ProximityEspNow, b_stat, ent_c, 200);
        const auto d1 = pd.start(PairingMedium::ProximityEspNow, a_stat, ent_d, 200);
        const auto d2 = pd.on_packet(c1[0], -30), c2 = pc.on_packet(d1[0], -30);
        for (const auto& p : d2) pc.on_packet(p, -30);
        for (const auto& p : c2) pd.on_packet(p, -30);
        for (PairingSession* other : {&pc, &pd}) { // whichever of them has the side of our friend
            const auto foreign = other->confirm_sas();
            assert(!foreign.empty());
            for (const auto& p : foreign) assert(pa.on_packet(p, -30).empty());
        }
        assert(pa.state() == PairState::Established);
    }

    SessionKeys ka{}, kb{};
    assert(pa.export_session_keys(ka) && pb.export_session_keys(kb));
    assert(constant_time_eq(ka.tx_chain.data(), kb.rx_chain.data(), 32));
    assert(constant_time_eq(ka.rx_chain.data(), kb.tx_chain.data(), 32));

    // 2. Radio Pod HS_FRAG + SACK with narrow MTU=48 and dropped middle fragment
    PairingSession ra, rb;
    auto ra_c = ra.start(PairingMedium::RadioPod, a_stat, ent_a, 48);
    auto rb_c = rb.start(PairingMedium::RadioPod, b_stat, ent_b, 48);
    auto rb_r = rb.on_packet(ra_c[0], 0);
    auto ra_r = ra.on_packet(rb_c[0], 0);
    assert(ra_r.size() >= 2 && rb_r.size() >= 2);
    // Drop fragment 0 of ra_r, deliver fragments 1..N-1 -> rb sends SACK -> ra resends only fragment 0
    for (size_t i = 1; i < ra_r.size(); ++i) rb.on_packet(ra_r[i], 0);
    auto sacks = rb.build_sack_or_retry();
    assert(sacks.size() == 1);
    auto resent = ra.on_packet(sacks[0], 0);
    assert(resent.size() == 1);
    rb.on_packet(resent[0], 0);
    for (const auto& f : rb_r) ra.on_packet(f, 0);
    assert(ra.state() == PairState::WaitSasConfirm && rb.state() == PairState::WaitSasConfirm);
    assert(ra.sas_code() == rb.sas_code());

    // 3. Active MITM test: tampering with Bob's public key in Reveal after Commit is caught!
    PairingSession ma, mb;
    auto mc_a = ma.start(PairingMedium::RadioPod, a_stat, ent_a, 200);
    auto mc_b = mb.start(PairingMedium::RadioPod, b_stat, ent_b, 200);
    auto mr_b = mb.on_packet(mc_a[0], 0);
    (void)ma.on_packet(mc_b[0], 0);
    mr_b[0][25] ^= 0xFF; // Mallory substitutes Bob's ephemeral public key
    ma.on_packet(mr_b[0], 0);
    assert(ma.state() == PairState::MitmDetected);

    // All radios have one firmware. Own packets that somebody sends back change nothing, whoever has the lower key.
    for (bool swapped : {false, true}) {
        PairingSession x, y;
        const auto xc = x.start(PairingMedium::RadioPod, swapped ? b_stat : a_stat, ent_a, 200);
        const auto yc = y.start(PairingMedium::RadioPod, swapped ? a_stat : b_stat, ent_b, 200);
        assert(x.on_packet(xc[0], 0).empty() && x.state() == PairState::WaitCommit);
        const auto yr = y.on_packet(xc[0], 0), xr = x.on_packet(yc[0], 0);
        assert(x.on_packet(xr[0], 0).empty() && x.state() == PairState::WaitReveal);
        x.on_packet(yr[0], 0);
        y.on_packet(xr[0], 0);
        assert(x.state() == PairState::WaitSasConfirm && x.sas_code() == y.sas_code());
        const auto xf = x.confirm_sas();
        assert(x.on_packet(xf[0], 0).empty() && x.state() == PairState::WaitPeerConfirm);
        const auto yf = y.confirm_sas();
        x.on_packet(yf[0], 0);
        y.on_packet(xf[0], 0);
        SessionKeys kx{}, ky{};
        assert(x.export_session_keys(kx) && y.export_session_keys(ky));
        assert(kx.tx_chain == ky.rx_chain && kx.rx_chain == ky.tx_chain && kx.tx_chain != kx.rx_chain);
    }

    // 4. RatchetChannel: E2EE, out-of-order, anti-replay, forged-packet resilience, rolling tag
    RatchetChannel ca, cb;
    ca.activate(ka);
    cb.activate(kb);
    std::vector<uint8_t> m0, m1, m2, ack0;
    assert(ca.encrypt_message(10, "Привет 0", m0));
    assert(ca.encrypt_message(11, "Привет 1", m1));
    assert(ca.encrypt_message(12, "Привет 2", m2));

    uint16_t id = 0;
    std::string out;
    // Deliver m2 BEFORE m0 and m1 (out of order via skipped-key cache)
    assert(cb.decrypt_message(m2, id, out) && id == 12 && out == "Привет 2");
    assert(cb.decrypt_message(m0, id, out) && id == 10 && out == "Привет 0");
    // Replay of m0 rejected
    assert(!cb.decrypt_message(m0, id, out));
    // Forged ciphertext rejected without desynchronizing m1
    std::vector<uint8_t> forged = m1;
    forged[8] ^= 0x40;
    assert(!cb.decrypt_message(forged, id, out));
    // Original m1 still decrypts cleanly
    assert(cb.decrypt_message(m1, id, out) && id == 11 && out == "Привет 1");
    // Plaintext injection rejected
    std::vector<uint8_t> plain_attack = {'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd', '1', '2', '3', '4', '5', '6', '7'};
    assert(!cb.decrypt_message(plain_attack, id, out));
    // Encrypted ACK round-trip
    assert(cb.encrypt_ack(10, ack0));
    assert(ca.decrypt_ack(ack0, id) && id == 10);
    assert(!ca.decrypt_ack(ack0, id)); // ACK replay rejected
    // Rolling tag rotates every 16 frames
    assert(ca.rolling_tag_for(0) != ca.rolling_tag_for(16));
    test_open_packets(ka, kb);
    test_kept_keys(ka, kb);
}

// The assembled board gives 690 mV where the calculation promised 1220: the limits follow the board.
void test_learned_latch() {
    using namespace tamper;
    for (int armed : {690, 1220}) {
        Guard guard(false);
        assert(!guard.latch_lost(0)); // a board that never had a latch loses nothing
        for (int bad : {0, 399, 1441, 3300}) assert(!guard.learn_latch(bad) && guard.latch_learned_mv() == 0);
        assert(guard.learn_latch(armed) && guard.calibrate(1953, 25));
        const auto at = [&](double part) { return static_cast<int>(armed * part); };
        assert(guard.evaluate_boot_cold(armed) == ColdStatus::ArmedOk);
        assert(guard.sample(1953, armed, 25) == LiveEvent::None);
        for (double drift : {0.86, 0.95, 1.1, 1.17}) assert(guard.evaluate_boot_cold(at(drift)) == ColdStatus::ArmedOk);
        for (double cell : {0.3, 0.6, 0.83}) {
            assert(guard.evaluate_boot_cold(at(cell)) == ColdStatus::WeakCell && !guard.latch_lost(at(cell)));
            assert(guard.sample(1953, at(cell), 25) == LiveEvent::WeakCell);
        }
        for (double cell : {1.0, 0.85}) assert(guard.should_zeroize_cold(guard.evaluate_boot_cold(at(1.43 * cell)))); // cut wire
        assert(guard.latch_lost(0) && guard.latch_lost(at(0.2)));
    }
}

void test_removed_cell() {
    using namespace tamper;
    Guard guard(false);
    for (int mv : {0, 100, 299}) {
        assert(guard.should_zeroize_cold(guard.evaluate_boot_cold(mv)));
        assert(!Guard(true).should_zeroize_cold(guard.evaluate_boot_cold(mv)));
    }
    for (int mv : {300, 550, 995, 1030}) {
        assert(guard.evaluate_boot_cold(mv) == ColdStatus::WeakCell);
        assert(!guard.should_zeroize_cold(guard.evaluate_boot_cold(mv)));
    }
}

void test_warning_unlock() {
    using namespace tamper;
    Guard guard(false);
    security::SecurityVault vault;
    uint8_t entropy[64]{};
    assert(vault.provision("1234", "4321", entropy, 16));
    int locks = 0;
    auto step = [&](int mv) {
        auto ev = guard.confirm(guard.sample(1440, mv, 25), 20);
        if (guard.should_lock(ev)) {
            vault.lock();
            ++locks;
        }
    };
    for (int i = 0; i < 3; ++i) step(980);
    assert(locks == 1 && guard.power_warning());
    assert(vault.unlock("1234", entropy) == security::VaultState::Armed);
    for (int i = 0; i < 500; ++i) step(980);
    assert(locks == 1 && vault.state() == security::VaultState::Armed);
    for (int i = 0; i < 3; ++i) step(1220);
    assert(!guard.power_warning());
    for (int i = 0; i < 3; ++i) step(980);
    assert(locks == 2 && vault.state() == security::VaultState::Locked);
}

void test_sag_duration() {
    using namespace tamper;
    Guard guard(false);
    assert(guard.calibrate(1440, 25));
    for (int mv : {1378, 1339, 1440}) assert(guard.evaluate_live(mv, 25) == LiveEvent::None);
    for (int mv : {1338, 1296}) assert(guard.evaluate_live(mv, 25) == LiveEvent::SupplySag);
    for (Supply supply : {Supply{false, 3100}, Supply{true, 3400}, Supply{true, 4100}})
        assert(guard.should_zeroize(guard.evaluate_live(1295, 25, supply)));
    const Supply low{true, 3399};
    assert(guard.sample(1295, 1220, 25, low) == LiveEvent::SupplySag);
    for (int mv : {0, 119, 3120, 3280, 1700}) assert(guard.should_zeroize(guard.sample(mv, 900, 25, low)));
    const auto sag = LiveEvent::SupplySag;
    for (unsigned t = 0; t <= 1300; t += 20) assert(guard.confirm(sag, t) == LiveEvent::None);
    guard.confirm(LiveEvent::None, 1320);
    const uint32_t start = UINT32_MAX - 1000;
    for (unsigned t = 0; t < 2000; t += 20) assert(guard.confirm(sag, start + t) == LiveEvent::None);
    assert(guard.confirm(sag, start + 2000) == sag);
    assert(guard.confirm(sag, start + 2020) == LiveEvent::None);
    for (unsigned t = 0; t < 2; ++t) assert(guard.confirm(LiveEvent::LiveWireOpen, t) == LiveEvent::None);
    assert(guard.confirm(LiveEvent::LiveWireOpen, 2) == LiveEvent::LiveWireOpen);
}

void test_offline_peer() {
    using namespace security;
    chat::OfflinePeer peer;
    peer.enter(false, true, PairState::Idle);
    assert(!peer.show_channel(false) && peer.saved_peer);
    peer.resuming = true;
    assert(peer.show_resume(false, false));
    peer.begin_pair();
    assert(peer.pair == PairState::WaitCommit && !peer.show_resume(false, false));
    peer.enter(true, true, PairState::Established);
    assert(peer.show_channel(false) && !peer.show_resume(true, false));
    chat::PendingMessage p;
    int retries = 0;
    p.start(1000, 2500);
    for (unsigned t = 1000; t < 9100; ++t) {
        assert(!p.timed_out(t, [] { return 2800; }, [&] { ++retries; }));
        assert(p.active);
    }
    assert(retries == 2 && p.timed_out(9100, [] { return 1; }, [] { assert(false); }));
    assert(!p.active);
}

void test_tamper_guard_and_peripherals() {
    using namespace tamper;
    // Cold CD4013BE differential latch zones on IO1
    assert(evaluate_cold_latch_mv(1220) == ColdStatus::ArmedOk);
    assert(evaluate_cold_latch_mv(1780) == ColdStatus::ColdWireCut);
    assert(evaluate_cold_latch_mv(0) == ColdStatus::ColdBatteryRemoved);
    assert(evaluate_cold_latch_mv(550) == ColdStatus::WeakCell);

    // Live 0.01mm copper mesh (~10 m -> ~2190 Ohm + 1000 Ohm base = 3190 Ohm -> ~1953 mV at 25C)
    Guard armed_guard(false);
    assert(armed_guard.calibrate(1953, 25.0f));
    assert(armed_guard.evaluate_live(1953, 25.0f) == LiveEvent::None);

    // Uniform ambient warming to +55C (both CPU die and copper wire at +55C) stays inside window
    const int exp_55 = armed_guard.expected_mv(55.0f);
    assert(armed_guard.evaluate_live(exp_55, 55.0f) == LiveEvent::None);

    // Localized hot-air gun attack (+125C shell -> ~2139 mV while internal CPU die is still +30C)
    assert(armed_guard.evaluate_live(2139, 30.0f) == LiveEvent::LiveBridgeOrThermal);
    assert(armed_guard.should_zeroize(LiveEvent::LiveBridgeOrThermal));

    // Needle shunt / drill shorting half of the turns (~1612 mV)
    assert(armed_guard.evaluate_live(1612, 25.0f) == LiveEvent::LiveBridgeOrThermal);

    // Broken 0.01mm wire or lid opened > 0.5 mm (> 3050 mV)
    assert(armed_guard.evaluate_live(3280, 25.0f) == LiveEvent::LiveWireOpen);

    // Red PANIC button under 3D flip-cover (< 120 mV) zeroizes even in lab_mode!
    for (int cell : {2450, 2300, 2000, 1500}) {
        const int latch = 1220 * cell / 3000;
        assert(!armed_guard.should_zeroize_cold(armed_guard.evaluate_boot_cold(latch)));
        const auto weak = armed_guard.sample(1953, latch, 25);
        assert(weak == LiveEvent::WeakCell && armed_guard.should_lock(weak) && !armed_guard.should_zeroize(weak));
        assert(armed_guard.should_zeroize(armed_guard.sample(15, latch, 25)));
        assert(armed_guard.should_zeroize(armed_guard.sample(3260, latch, 25)));
    }
    assert(armed_guard.should_zeroize_cold(armed_guard.evaluate_boot_cold(1520)));
    Guard lab_guard(true);
    assert(lab_guard.calibrate(1953, 25.0f));
    assert(!lab_guard.should_zeroize(LiveEvent::LiveWireOpen));
    assert(lab_guard.evaluate_live(20, 25.0f) == LiveEvent::PanicButton);
    // Without a sensor loop at boot the pin floats, and a "pressed button" means nothing.
    assert(!Guard(true).should_zeroize(LiveEvent::PanicButton));
    assert(Guard(false).should_zeroize(LiveEvent::PanicButton));
    assert(lab_guard.calibrate(1031, 25.0f));
    assert(lab_guard.should_zeroize(LiveEvent::PanicButton));
    // One or two bad samples are noise.
    assert(lab_guard.confirm(LiveEvent::PanicButton) == LiveEvent::None);
    assert(lab_guard.confirm(LiveEvent::PanicButton) == LiveEvent::None);
    assert(lab_guard.confirm(LiveEvent::None) == LiveEvent::None);
    for (int i = 0; i < 2; ++i) assert(lab_guard.confirm(LiveEvent::PanicButton) == LiveEvent::None);
    assert(lab_guard.confirm(LiveEvent::PanicButton) == LiveEvent::PanicButton);

    // EC11 quadrature decoder (1 CW detent = 4 Gray transitions) & Stealth Silent sequencer
    peripherals::QuadratureDecoder enc;
    assert(enc.update(false, false) == 0);
    assert(enc.update(true, false) == 0);
    assert(enc.update(true, true) == 0);
    assert(enc.update(false, true) == 0);
    assert(enc.update(false, false) == 1);

    peripherals::AlertSequencer seq;
    seq.set_stealth_silent(true);
    seq.trigger(peripherals::AlertKind::MsgReceived);
    const auto out = seq.tick(110);
    assert(out.tone_hz == 0 && out.vibro_on); // Silent suppresses buzzer but keeps haptic vibro!
}

void test_battery_monitor_and_handheld_ui() {
    using namespace peripherals;

    // 1. BatteryMonitor: USB-only (detached Power Pod), 4.20V full, 3.75V nominal, 3.36V low hysteresis, CHRG
    BatteryMonitor bm;
    auto r_usb = bm.update(0, false);
    assert(!r_usb.present && r_usb.badge == "USB");

    auto r_full = bm.update(2100, false); // 4200 mV
    assert(r_full.present && r_full.percent == 100 && !r_full.low_battery && !r_full.charging);
    assert(r_full.badge == "100% 4.20V");

    // Charging flag clears low_battery and formats CHG badge
    BatteryMonitor bm_low;
    auto r_low = bm_low.update(1690, false); // 3380 mV -> low_battery
    assert(r_low.present && r_low.low_battery && r_low.percent < 15);
    assert(r_low.badge.find("LOW ") == 0);

    // Stays low_battery inside hysteresis band (3460 mV < 3520 mV)
    for (int i = 0; i < 8; ++i) r_low = bm_low.update(1730, false);
    assert(r_low.low_battery);
    // Clears when charging or >= 3520 mV
    auto r_chg = bm_low.update(1730, true);
    assert(r_chg.charging && !r_chg.low_battery);
    assert(r_chg.badge.find("CHG ") == 0);

    // Detaching Power Pod resets EMA immediately to USB
    auto r_detach = bm_low.update(50, false);
    assert(!r_detach.present && r_detach.badge == "USB");

    // 2. HandheldUi: Cold-boot PIN1 + Duress PIN2 dialer (with duplicate PIN rejection)
    HandheldUi ui;
    UiContext ctx;
    ctx.vault_state = UiVaultState::Uninitialized;

    // Dial PIN1 = "1234"
    auto dial_digit = [&](int current_idx, int target_digit) {
        const int delta = target_digit - current_idx;
        if (delta != 0) ui.step(ctx, static_cast<int8_t>(delta), ButtonEvent::None, ButtonEvent::None);
        return ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None);
    };
    assert(dial_digit(0, 1).kind == UiAction::Kind::None);
    assert(dial_digit(1, 2).kind == UiAction::Kind::None);
    assert(dial_digit(2, 3).kind == UiAction::Kind::None);
    assert(dial_digit(3, 4).kind == UiAction::Kind::None); // Advances to Duress stage, resets wheel to 0

    // Attempt identical Duress PIN = "1234" -> must be rejected cleanly
    assert(dial_digit(0, 1).kind == UiAction::Kind::None);
    assert(dial_digit(1, 2).kind == UiAction::Kind::None);
    assert(dial_digit(2, 3).kind == UiAction::Kind::None);
    assert(dial_digit(3, 4).kind == UiAction::Kind::None);
    assert(ui.pin_same_error() && ui.pin_stage() == 1 && ui.pin_entered_count() == 0);

    // Dial distinct Duress PIN = "4321" (wheel is currently at 4)
    assert(dial_digit(4, 4).kind == UiAction::Kind::None);
    assert(dial_digit(4, 3).kind == UiAction::Kind::None);
    assert(dial_digit(3, 2).kind == UiAction::Kind::None);
    const auto prov = dial_digit(2, 1);
    assert(prov.kind == UiAction::Kind::ProvisionPins && prov.arg1 == "1234" && prov.arg2 == "4321");

    // 3. Locked vault masked unlock ("0000")
    ctx.vault_state = UiVaultState::Locked;
    ui.step(ctx, 0, ButtonEvent::None, ButtonEvent::None);
    assert(ui.pin_entered_count() == 0);
    assert(ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None).kind == UiAction::Kind::None);
    assert(ui.pin_entered_count() == 1);
    assert(ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None).kind == UiAction::Kind::None);
    assert(ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None).kind == UiAction::Kind::None);
    const auto unl = ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None);
    assert(unl.kind == UiAction::Kind::UnlockPin && unl.arg1 == "0000");

    // 4. Armed vault: SAS confirm & abort
    ctx.vault_state = UiVaultState::Armed;
    ctx.waiting_sas = true;
    assert(ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None).kind == UiAction::Kind::ConfirmSas);
    assert(ui.step(ctx, 0, ButtonEvent::None, ButtonEvent::ShortPress).kind == UiAction::Kind::CancelPair);

    // 5. E2EE active -> auto-focuses Quick Message #0 ("На связи, ОК"), plus Rotary Cyrillic Composer
    ctx.waiting_sas = false;
    ctx.e2ee_active = true;
    const auto qmsg = ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None);
    assert(qmsg.kind == UiAction::Kind::SendText && qmsg.arg1 == "На связи, ОК");

    // Past the phrases to the composer
    ui.step(ctx, menu::Write, ButtonEvent::None, ButtonEvent::None);
    assert(ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None).kind == UiAction::Kind::None);
    assert(ui.is_composing());
    // Composer starts on 'А' (idx 1): append 'А', step +1 to 'Б', append 'Б', backspace via PAIR, append 'В', long-press OK to send!
    ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None); // "А"
    ui.step(ctx, 1, ButtonEvent::ShortPress, ButtonEvent::None); // "АБ"
    ui.step(ctx, 0, ButtonEvent::None, ButtonEvent::ShortPress); // backspace -> "А"
    ui.step(ctx, 1, ButtonEvent::ShortPress, ButtonEvent::None); // "АВ"
    const auto composed = ui.step(ctx, 0, ButtonEvent::LongPress, ButtonEvent::None);
    assert(composed.kind == UiAction::Kind::SendText && composed.arg1 == "АВ");
    assert(ui.is_composing() && ui.compose_text() == "АВ"); // it may be refused: the text stays until it has gone
    ui.sent();
    assert(!ui.is_composing() && ui.compose_text().empty());

    // The alarm about a stranger: OK does what is written there, PAIR closes it, turning does nothing.
    ctx.mitm = true;
    const int menu = ui.menu_index();
    ui.step(ctx, 3, ButtonEvent::None, ButtonEvent::None);
    assert(ui.menu_index() == menu);
    assert(ui.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None).kind == UiAction::Kind::PairProximity);
    assert(ui.step(ctx, 0, ButtonEvent::None, ButtonEvent::ShortPress).kind == UiAction::Kind::CancelPair);
}

void test_sos_confirmation() {
    using namespace peripherals;
    UiContext ctx;
    ctx.e2ee_active = true;
    for (auto st : {UiVaultState::Armed, UiVaultState::DecoyMode, UiVaultState::Locked, UiVaultState::Uninitialized}) {
        HandheldUi handheld;
        ctx.vault_state = st;
        ctx.sos = false;
        ctx.now_ms = UINT32_MAX - 500;
        const int delta = (st == UiVaultState::Armed || st == UiVaultState::DecoyMode) ? -1 : 0;
        assert(handheld.step(ctx, delta, ButtonEvent::ShortPress, ButtonEvent::None).kind == UiAction::Kind::None);
        auto hold = [&] { return handheld.step(ctx, 0, ButtonEvent::LongPress, ButtonEvent::None).kind; };
        assert(hold() == UiAction::Kind::None);
        assert(handheld.confirming_sos() && handheld.sos_confirm_left_ms(ctx.now_ms) == 5000);
        ctx.now_ms += 5000;
        assert(hold() == UiAction::Kind::None); // first prompt expired, new prompt starts
        assert(handheld.step(ctx, 1, ButtonEvent::None, ButtonEvent::None).kind == UiAction::Kind::None);
        assert(!handheld.confirming_sos());
        assert(hold() == UiAction::Kind::None);
        handheld.step(ctx, 0, ButtonEvent::ShortPress, ButtonEvent::None);
        assert(!handheld.confirming_sos());
        assert(hold() == UiAction::Kind::None);
        ctx.now_ms += 4999;
        assert(hold() == UiAction::Kind::ToggleSos);
        ctx.sos = true;
        assert(handheld.step(ctx, 0, ButtonEvent::LongPress, ButtonEvent::None).kind == UiAction::Kind::ToggleSos);
    }
}

} // namespace

static void test_composer_has_every_letter() {
    peripherals::HandheldUi ui;
    peripherals::UiContext ctx;
    ctx.vault_state = peripherals::UiVaultState::Armed;
    ctx.e2ee_active = true;
    using Btn = peripherals::ButtonEvent;
    ui.step(ctx, 0, Btn::None, Btn::None);
    ui.step(ctx, menu::Write, Btn::ShortPress, Btn::None);
    assert(ui.is_composing());
    for (int i = 0; i < menu::text_keys.letters; ++i) { // all around the wheel
        if (ui.compose_index() < menu::text_keys.letters) ui.step(ctx, 0, Btn::ShortPress, Btn::None);
        ui.step(ctx, 1, Btn::None, Btn::None);
    }
    for (const char* letter : {"А", "Ё", "Ъ", "Ь", "Я", "0"}) assert(ui.compose_text().find(letter) != std::string::npos);
}

int main() {
    test_composer_has_every_letter();
    test_rfc_primitives();
    test_vault_pin_duress_and_crypto_shred();
    test_open_vault_checks_pin();
    test_power_cut_does_not_give_free_attempts();
    test_resume_after_reboot();
    test_contactless_pairing_and_ratchet();
    test_pairing_survives_late_start_and_loss();
    test_lost_ack_and_long_silence();
    test_removed_cell();
    test_learned_latch();
    test_warning_unlock();
    test_sag_duration();
    test_sos_confirmation();
    test_offline_peer();
    test_tamper_guard_and_peripherals();
    test_battery_monitor_and_handheld_ui();
    std::cout << "RED CORE crypto, Duress PIN, contactless SAS pairing, 0.01mm tamper, battery & EC11 UI: PASS\n";
    return 0;
}
