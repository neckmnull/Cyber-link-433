#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "stm32_protocol.h"

// What the radios tell each other about their owners. The friend gets the nick under the keys of the talk. A radio is
// looked for by its number, and that goes openly: the two have no keys yet. Described in docs/NICKS_RU.md.
namespace chat {

constexpr size_t max_nick = 16;
constexpr unsigned max_number = 9999;

// English letters and digits only: they are on every keyboard, and no Russian letter can pass for one of them.
inline bool valid_nick(const std::string& s) {
    return s.size() <= max_nick && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); });
}

// Both sides repeat their letter until the other one has named the same nick, so a lost letter does no harm. Radios
// without a nick send nothing.
class Nicks {
public:
    struct Friend { // as it lies in the flash
        uint16_t number = 0; // of the radio, 0: it has none
        uint16_t has = 0;    // mark of our nick that it has confirmed
        char nick[max_nick + 1] = {};
    } peer;
    std::string mine;

    static uint16_t mark(const std::string& nick) {
        return nick.empty() ? 0 : stm32::crc16_ccitt(reinterpret_cast<const uint8_t*>(nick.data()), nick.size()) | 1U;
    }
    // What the friend has confirmed before says nothing now, even if the nick returns to an older one.
    void rename(const std::string& nick, uint32_t now) {
        if (nick == mine) return;
        mine = nick;
        peer.has = nobody_knows;
        again(now);
    }
    // There are new keys, or the friend is heard again after a silence.
    void again(uint32_t now) {
        tries_ = 0;
        next_ = now + 1000;
    }
    void heard(uint32_t now) { if (tries_ >= most) again(now); }

    // The letter that has to go now, "" if none. A leading NUL: older radios drop it. `dice`: 0..255.
    template <class Dice>
    std::string due(uint32_t now, uint16_t number, Dice dice) {
        if ((!owe_ && peer.has == mark(mine)) || tries_ >= most || static_cast<int32_t>(now - next_) < 0) return "";
        next_ = now + (4000U << tries_++) + dice() * 8U;
        owe_ = false;
        const uint16_t known = mark(peer.nick);
        std::string s("\0N1", 3);
        for (uint16_t v : {known, number}) s += {static_cast<char>(v & 0xFF), static_cast<char>(v >> 8)};
        return s + mine;
    }
    // False: this is no such letter. `news`: something about the friend has changed.
    bool read(const std::string& s, uint32_t now, bool& news) {
        if (s.size() < 7 || s.compare(0, 3, "\0N1", 3) != 0) return false;
        const auto at = [&s](size_t i) { return static_cast<uint16_t>(static_cast<uint8_t>(s[i]) | static_cast<uint8_t>(s[i + 1]) << 8); };
        const std::string nick = s.substr(7);
        if (!valid_nick(nick)) return true;
        const uint16_t has = at(3), number = at(5) <= max_number ? at(5) : 0;
        const bool renamed = nick != peer.nick;
        news = renamed || number != peer.number || has != peer.has;
        peer.has = has;
        peer.number = number;
        std::fill(std::copy(nick.begin(), nick.end(), peer.nick), std::end(peer.nick), '\0');
        if (renamed || has != mark(mine)) { // it waits for our answer
            owe_ = true;
            again(now);
        }
        return true;
    }

private:
    static constexpr uint16_t nobody_knows = 2; // no mark is such a number
    static constexpr unsigned most = 8; // letters in a row without an answer, over 17 minutes
    bool owe_ = false;
    unsigned tries_ = 0;
    uint32_t next_ = 0;
};

// An open packet between two radios that need not know each other:
//   to (2 bytes) | what | from (2 bytes) | nick
// The pod reads `to` and sends the packet this way, see pod_mesh_wrap().
struct Hail {
    enum What : uint8_t { Ask = 'A', Here = 'H', Call = 'C' }; // who has this number? | it is me | let us be friends
    uint16_t to = 0, from = 0;
    uint8_t what = 0;
    std::string nick;

    std::vector<uint8_t> bytes() const {
        std::vector<uint8_t> out{static_cast<uint8_t>(to), static_cast<uint8_t>(to >> 8), what, static_cast<uint8_t>(from), static_cast<uint8_t>(from >> 8)};
        out.insert(out.end(), nick.begin(), nick.end());
        return out;
    }
    bool read(const std::vector<uint8_t>& in) {
        if (in.size() < 5) return false;
        to = static_cast<uint16_t>(in[0] | in[1] << 8);
        what = in[2];
        from = static_cast<uint16_t>(in[3] | in[4] << 8);
        nick.assign(in.begin() + 5, in.end());
        return valid_nick(nick) && from != 0 && (what == Ask || what == Here || what == Call);
    }
};

// Looking for one number: the pods ask nearby first, then further and further away.
struct Search {
    enum class State : uint8_t { Idle, Asking, Found, Silent } state = State::Idle;
    uint16_t number = 0;
    std::string nick;
    uint8_t hops = 0;

    void start(uint16_t wanted, uint32_t now) {
        *this = {};
        state = State::Asking;
        number = wanted;
        next_ = now;
    }
    // True: ask now.
    template <class Dice>
    bool due(uint32_t now, Dice dice) {
        if (state != State::Asking || static_cast<int32_t>(now - next_) < 0) return false;
        if (tries_ == 5) {
            state = State::Silent;
            return false;
        }
        next_ = now + 3000 + 500U * tries_++ + dice() * 6U;
        return true;
    }
    bool answered(const Hail& hail, uint8_t way) {
        if (hail.what != Hail::Here || hail.from != number || (state != State::Asking && state != State::Silent)) return false;
        state = State::Found;
        nick = hail.nick;
        hops = way;
        return true;
    }

private:
    unsigned tries_ = 0;
    uint32_t next_ = 0;
};

} // namespace chat
