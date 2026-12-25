#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "chat_protocol.h"
#include "security_core.h"
#include "word_context.h"

namespace chat {

// Up to 8 radios with one key. Its creator is member 0: only this radio invites and removes, and after every change
// all the others get a new key from it. Their own keys for that come from the usual pairing with the comparison of
// six digits, so nobody can enter the group unseen. Every packet goes to everybody.
//
// On air:  type | number of the packet (4) | hint (2) | text | signature (8)
//   type    1 message, 2 "I have it", 3 leaving; with 0x80 readable by everybody: the callsign mode
//   hint    tells the members, and only them, who has sent it
// New key:  type 4 | nonce (13) | sealed for one member | signature (16)
// shortcut: with a common key a member can write in the name of another one, signatures of their own would need Ed25519.
class Group {
public:
    static constexpr size_t most = 8;
    static constexpr size_t name_size = 16; // bytes, 8 Russian letters
    enum Type : uint8_t { Message = 1, Have = 2, Leave = 3, NewKey = 4 };
    static constexpr uint8_t readable = 0x80;
    static constexpr uint8_t have_key = 0xFF; // in Have instead of the number of a member

    struct Keys { // kept in the flash, encrypted
        uint8_t version = 1;
        uint8_t self = 0;
        uint8_t present = 0;  // a bit for every member, 0: no group
        uint8_t waiting = 0;  // member 0: who has not confirmed the present key
        uint8_t shut = 0;     // somebody has been removed: the key before is worth nothing
        uint16_t epoch = 0;   // grows with every key
        std::array<uint8_t, 8> id{};
        security::Key32 key{};
        char name[most + 1][name_size + 1] = {}; // the last one is the name of the group
        security::Key32 pair[most]{};            // member 0 has one for everybody, the others only pair[0]
        uint32_t born_min = 0;                   // minutes from 1970, 0 = unknown
        uint32_t run_s = 0;
    };
    struct Count { // kept in the flash, not secret; written before a number is used
        std::array<uint8_t, 8> id{};
        uint16_t epoch = 0;
        uint32_t tx = 0;
        uint32_t seen[most]{}; // up to here everything has been read, as "last number + 1"
    };
    // Kept in the flash, not secret: with a recorded letter of a group that we have left the numbers would begin
    // again under the same key.
    // shortcut: 16 groups, a letter of an older one would be taken for an invitation; upgrade: a fresh key per pairing.
    struct Left {
        struct Last { std::array<uint8_t, 8> id{}; uint16_t epoch = 0; } last[16];
        bool knows(const Keys& keys) const {
            return std::any_of(std::begin(last), std::end(last), [&](const Last& l) { return l.id == keys.id && keys.epoch <= l.epoch; });
        }
        void add(const Keys& keys) {
            auto at = std::find_if(std::begin(last), std::end(last), [&](const Last& l) { return l.id == keys.id; });
            if (at == std::end(last)) --at;
            *at = {keys.id, keys.epoch};
            std::rotate(std::begin(last), at, at + 1);
        }
    };
    struct Packet {
        Type type = Message;
        uint8_t from = 0;
        uint32_t number = 0;
        uint16_t epoch = 0;    // of the key that it came under: the numbers begin again with every key
        bool open = false;
        bool repeated = false; // genuine, but it has been here before
        std::vector<uint8_t> body;
    };
    struct Offer { // a new key, or an invitation
        Keys keys;
        uint8_t mark = 0; // of the radio that has sent it: nobody takes his own letter for an invitation
    };

    ~Group() { clear(); }

    bool active() const { return keys_.present != 0; }
    bool leader() const { return active() && keys_.self == 0; }
    const Keys& keys() const { return keys_; }
    const Count& count() const { return count_; }
    const char* name(size_t member) const { return keys_.name[member]; }
    const char* title() const { return keys_.name[most]; }
    bool has(size_t member) const { return member < most && (keys_.present >> member & 1U); }
    uint8_t others() const { return static_cast<uint8_t>(keys_.present & ~(1U << keys_.self)); }

    void clear() {
        security::secure_zero(&keys_, sizeof(keys_));
        security::secure_zero(&old_, sizeof(old_));
        keys_ = {};
        old_ = {};
        count_ = {};
        std::fill(std::begin(window_), std::end(window_), 0);
    }
    // After the duress PIN the names stay, so that nothing on the screen changes; the keys do not.
    void shred(const security::Key32& noise) {
        keys_.key = noise;
        for (auto& pair : keys_.pair) pair = noise;
        security::secure_zero(&old_, sizeof(old_));
        old_ = {};
    }

    static bool valid_name(const std::string& s) {
        return s.find_first_not_of(' ') != std::string::npos && s.size() <= name_size && valid_utf8(s, true) && s.find_first_of("\"\\") == std::string::npos;
    }

    // From the flash. Numbers of another key say nothing about this one: it has never been used.
    bool load(const Keys& keys, const Count& count) {
        clear();
        if (keys.version != 1 || !keys.present || keys.self >= most || !(keys.present >> keys.self & 1U)) return false;
        const bool same = count.id == keys.id && count.epoch == keys.epoch;
        if (count.id == keys.id && count.epoch > keys.epoch) return false; // cannot be, and guessing could repeat a number
        keys_ = keys;
        for (auto& n : keys_.name) n[name_size] = '\0';
        if (same) count_ = count;
        else begin_count();
        std::fill(std::begin(window_), std::end(window_), ~0ULL);
        return true;
    }

    void create(const std::string& title, const std::string& me, uint32_t now_min) {
        clear();
        security::fill_random(keys_.id.data(), keys_.id.size());
        keys_.present = 1;
        copy_name(most, title);
        copy_name(0, me);
        change_key(now_min);
        keys_.waiting = 0;
    }

    // The place of the new member, or -1.
    int invite(const security::Key32& pair, const std::string& who, uint32_t now_min) {
        for (size_t m = 1; m < most; ++m)
            if (has(m) && keys_.pair[m] == pair) return -1;
        for (size_t m = 1; m < most; ++m) {
            if (has(m)) continue;
            keys_.present |= static_cast<uint8_t>(1U << m);
            keys_.pair[m] = pair;
            copy_name(m, who);
            change_key(now_min);
            return static_cast<int>(m);
        }
        return -1;
    }

    bool remove(size_t member, uint32_t now_min) {
        if (!leader() || member == 0 || !has(member)) return false;
        keys_.present &= static_cast<uint8_t>(~(1U << member));
        security::secure_zero(keys_.pair[member].data(), keys_.pair[member].size());
        copy_name(member, "");
        change_key(now_min);
        old_ = {};
        keys_.shut = 1;
        return true;
    }

    // For member 0: another key for everybody.
    void change_key(uint32_t now_min) {
        keep_old();
        ++keys_.epoch;
        security::fill_random(keys_.key.data(), keys_.key.size());
        keys_.waiting = others();
        keys_.born_min = now_min;
        keys_.run_s = 0;
        keys_.shut = 0;
        begin_count();
    }
    void set_age(uint32_t run_s, uint32_t born_min) {
        keys_.run_s = run_s;
        keys_.born_min = born_min;
    }
    void confirmed(uint8_t member) { keys_.waiting &= static_cast<uint8_t>(~(1U << member)); }

    // ---- new key
    static security::Key32 pair_key(const security::Key32& own, const security::Key32& other) {
        security::Key32 shared{}, out{};
        security::x25519_shared_secret(own, other, shared);
        const uint8_t info[] = {'C', 'L', '-', 'G', 'R', 'O', 'U', 'P', '-', 'P', 'A', 'I', 'R'};
        security::hkdf_sha256(nullptr, 0, shared.data(), shared.size(), info, sizeof(info), out.data(), out.size());
        security::secure_zero(shared.data(), shared.size());
        return out;
    }

    std::vector<uint8_t> offer_for(size_t member, uint8_t mark) const {
        std::vector<uint8_t> plain;
        plain.insert(plain.end(), keys_.id.begin(), keys_.id.end());
        put(plain, keys_.epoch, 2);
        plain.insert(plain.end(), keys_.key.begin(), keys_.key.end());
        plain.push_back(static_cast<uint8_t>(member));
        plain.push_back(keys_.present);
        plain.push_back(static_cast<uint8_t>(mark | (keys_.shut ? 0x80U : 0U)));
        for (const auto& n : keys_.name) {
            const size_t size = std::strlen(n);
            plain.push_back(static_cast<uint8_t>(size));
            plain.insert(plain.end(), n, n + size);
        }
        security::Nonce13 nonce{};
        security::fill_random(nonce.data(), nonce.size());
        std::vector<uint8_t> out(1 + nonce.size() + plain.size() + 16);
        out[0] = NewKey;
        std::memcpy(out.data() + 1, nonce.data(), nonce.size());
        const bool ok = security::aes256_ccm_encrypt(keys_.pair[member], nonce, out.data(), 1, plain.data(), plain.size(), out.data() + 14,
                                                     out.data() + 14 + plain.size(), 16);
        security::secure_zero(plain.data(), plain.size());
        return ok ? out : std::vector<uint8_t>();
    }

    static bool read_offer(const security::Key32& pair, const std::vector<uint8_t>& in, Offer& out) {
        constexpr size_t fixed = 8 + 2 + 32 + 3;
        if (in.size() < 14 + fixed + most + 1 + 16 || in[0] != NewKey) return false;
        security::Nonce13 nonce{};
        std::memcpy(nonce.data(), in.data() + 1, nonce.size());
        std::vector<uint8_t> plain(in.size() - 14 - 16);
        if (!security::aes256_ccm_decrypt(pair, nonce, in.data(), 1, in.data() + 14, plain.size(), in.data() + in.size() - 16, 16,
                                          plain.data())) return false;
        out = {};
        Keys& k = out.keys;
        std::memcpy(k.id.data(), plain.data(), 8);
        k.epoch = static_cast<uint16_t>(plain[8] | plain[9] << 8);
        std::memcpy(k.key.data(), plain.data() + 10, 32);
        k.self = plain[42];
        k.present = plain[43];
        out.mark = plain[44] & 0x7FU;
        k.shut = plain[44] >> 7;
        bool good = k.self > 0 && k.self < most && (k.present & 1U) && (k.present >> k.self & 1U);
        size_t at = fixed;
        for (auto& n : k.name) {
            const size_t size = at < plain.size() ? plain[at++] : name_size + 1;
            good = good && size <= name_size && at + size <= plain.size();
            if (!good) break;
            const std::string text(reinterpret_cast<const char*>(plain.data() + at), size);
            good = text.empty() || valid_name(text);
            std::memcpy(n, text.data(), size);
            at += size;
        }
        k.pair[0] = pair;
        security::secure_zero(plain.data(), plain.size());
        return good;
    }

    bool same_group(const Offer& offer) const { return active() && offer.keys.id == keys_.id; }

    // An invitation that the owner has accepted, or a new key of our group.
    void take(const Offer& offer, uint32_t now_min) {
        // Whoever has missed a key does not know whether somebody was removed with it.
        if (same_group(offer) && !offer.keys.shut && offer.keys.epoch == keys_.epoch + 1) keep_old();
        else old_ = {};
        keys_ = offer.keys;
        keys_.born_min = now_min;
        begin_count();
    }

    // ---- packets
    // `store` writes count() to the flash; if it cannot, the number is not used.
    template <class Store>
    bool seal(Type type, const std::vector<uint8_t>& body, const std::string& callsign, Store store, std::vector<uint8_t>& out) {
        if (!active() || count_.tx == UINT32_MAX) return false;
        const uint32_t number = count_.tx++;
        if (!store()) return false;
        const bool open = !callsign.empty();
        std::vector<uint8_t> plain;
        if (open) {
            plain.assign(callsign.begin(), callsign.end());
            plain.push_back(':');
        }
        plain.insert(plain.end(), body.begin(), body.end());
        out.assign(header, 0);
        out[0] = static_cast<uint8_t>(type | (open ? readable : 0U));
        for (size_t k = 0; k < 4; ++k) out[1 + k] = static_cast<uint8_t>(number >> (8 * k));
        const uint16_t mark = hint(keys_.key, keys_.self, number);
        out[5] = static_cast<uint8_t>(mark);
        out[6] = static_cast<uint8_t>(mark >> 8);
        out.insert(out.end(), plain.begin(), plain.end());
        out.resize(out.size() + 8);
        const auto key = packet_key(keys_.key, keys_.self, number);
        const bool ok = security::aes256_ccm_encrypt(key, nonce(keys_), out.data(), open ? header + plain.size() : header, plain.data(),
                                                     open ? 0 : plain.size(), out.data() + header, out.data() + header + plain.size(), 8);
        security::secure_zero(plain.data(), plain.size());
        return ok;
    }

    // The caller stores count() after a packet that is not repeated.
    bool open(const std::vector<uint8_t>& in, Packet& out) {
        if (!active() || in.size() < header + 8) return false;
        if (read(keys_, count_.seen, window_, in, out)) return true;
        return old_.keys.present && read(old_.keys, old_.seen, old_.window, in, out) && has(out.from);
    }

    static std::vector<uint8_t> body_of(const std::string& text, bool plain) {
        const std::string coded = plain ? text : WordContext::to_bytes(text);
        const bool shorter = coded.size() < text.size();
        std::vector<uint8_t> body(1, shorter ? 1 : 0);
        const std::string& used = shorter ? coded : text;
        body.insert(body.end(), used.begin(), used.end());
        return body;
    }
    static bool text_of(const std::vector<uint8_t>& body, std::string& text) {
        if (body.size() < 2 || body[0] > 1) return false;
        text.assign(body.begin() + 1, body.end());
        if (body[0] == 1) {
            const std::string coded = text;
            if (!WordContext::from_bytes(coded, text)) return false;
        }
        return valid_text(text);
    }

private:
    static constexpr size_t header = 7;
    struct Old { // the key before: packets on their way and members that have not got the new one
        Keys keys;
        uint32_t seen[most]{};
        uint64_t window[most]{};
    };

    static void put(std::vector<uint8_t>& out, uint32_t x, size_t bytes) {
        for (size_t k = 0; k < bytes; ++k) out.push_back(static_cast<uint8_t>(x >> (8 * k)));
    }
    void copy_name(size_t at, const std::string& s) {
        std::memset(keys_.name[at], 0, sizeof(keys_.name[at]));
        std::memcpy(keys_.name[at], s.data(), std::min(s.size(), name_size));
    }
    void begin_count() {
        count_ = {};
        count_.id = keys_.id;
        count_.epoch = keys_.epoch;
        std::fill(std::begin(window_), std::end(window_), 0);
    }
    void keep_old() {
        old_ = {};
        if (keys_.epoch == 0) return;
        old_.keys = keys_;
        std::copy(std::begin(count_.seen), std::end(count_.seen), old_.seen);
        std::copy(std::begin(window_), std::end(window_), old_.window);
    }

    static security::Key32 derive(const security::Key32& key, char what, uint8_t member, uint32_t number) {
        const uint8_t label[] = {'C', 'L', 'G', static_cast<uint8_t>(what), member, static_cast<uint8_t>(number), static_cast<uint8_t>(number >> 8),
                                 static_cast<uint8_t>(number >> 16), static_cast<uint8_t>(number >> 24)};
        security::Key32 out{};
        security::hmac_sha256(key.data(), key.size(), label, sizeof(label), out.data());
        return out;
    }
    static security::Key32 packet_key(const security::Key32& key, uint8_t member, uint32_t number) { return derive(key, 'P', member, number); }
    static uint16_t hint(const security::Key32& key, uint8_t member, uint32_t number) {
        const auto h = derive(key, 'H', member, number);
        return static_cast<uint16_t>(h[0] | h[1] << 8);
    }
    static security::Nonce13 nonce(const Keys& keys) { // every packet has a key of its own
        security::Nonce13 n{};
        std::copy(keys.id.begin(), keys.id.end(), n.begin());
        return n;
    }

    static bool read(const Keys& keys, uint32_t* seen, uint64_t* window, const std::vector<uint8_t>& in, Packet& out) {
        const bool open = (in[0] & readable) != 0;
        const uint8_t type = in[0] & 0x7FU;
        if (type < Message || type > Leave) return false;
        const uint32_t number = in[1] | in[2] << 8 | in[3] << 16 | static_cast<uint32_t>(in[4]) << 24;
        const uint16_t mark = static_cast<uint16_t>(in[5] | in[6] << 8);
        const size_t size = in.size() - header - 8;
        for (uint8_t m = 0; m < most; ++m) {
            if (m == keys.self || !(keys.present >> m & 1U) || hint(keys.key, m, number) != mark) continue;
            std::vector<uint8_t> body(in.begin() + header, in.begin() + static_cast<long>(header + size));
            if (!security::aes256_ccm_decrypt(packet_key(keys.key, m, number), nonce(keys), in.data(), open ? header + size : header,
                                              in.data() + header, open ? 0 : size, in.data() + header + size, 8, body.data())) continue;
            if (open) { // the name of the sender goes first
                const auto colon = std::find(body.begin(), body.end(), ':');
                if (colon == body.end() || colon - body.begin() > static_cast<long>(security::max_callsign)) return false;
                body.erase(body.begin(), colon + 1);
            }
            out.type = static_cast<Type>(type);
            out.from = m;
            out.number = number;
            out.epoch = keys.epoch;
            out.open = open;
            out.repeated = !fresh(seen[m], window[m], number);
            out.body = std::move(body);
            return true;
        }
        return false;
    }
    // `next`: the highest number so far + 1; `window`: bit k is the number next - 1 - k.
    static bool fresh(uint32_t& next, uint64_t& window, uint32_t number) {
        if (number == UINT32_MAX) return false; // is never used, and the next one would be 0
        if (number >= next) {
            const uint32_t shift = number + 1 - next;
            window = shift >= 64 ? 1ULL : window << shift | 1ULL;
            next = number + 1;
            return true;
        }
        const uint32_t age = next - 1 - number;
        if (age >= 64 || (window >> age & 1U)) return false;
        window |= 1ULL << age;
        return true;
    }

    Keys keys_;
    Count count_;
    uint64_t window_[most]{};
    Old old_;
};

} // namespace chat
