// Nicks and the search by number, see people.h: what two radios know about each other after lost, repeated and
// damaged letters.
#undef NDEBUG
#include <cassert>
#include <iostream>
#include <random>

#include "people.h"

using chat::Hail;
using chat::Nicks;
using chat::Search;

namespace {

unsigned no_luck() { return 255; }

void test_what_a_nick_may_be() {
    for (const char* good : {"", "Lev", "7", "R2D2", "ABCDEFGHIJKLMnop"}) assert(chat::valid_nick(good));
    for (const char* bad : {" ", "Lev 2", "Lev_2", "a\nb", "Лев", "\xD0", "ABCDEFGHIJKLMnopq"}) assert(!chat::valid_nick(bad));
}

// Two radios rename themselves while up to 39 % of the letters get lost. At the end both know the last nicks and are silent.
void test_letters() {
    std::mt19937 rng(5);
    const char* const names[] = {"Lev", "Anya", "Fedor", "", "R2D2"};
    unsigned most = 0;
    for (int round = 0; round < 2000; ++round) {
        Nicks a, b;
        uint32_t now = rng(); // the clock overflows in some of the rounds
        a.again(now), b.again(now);
        unsigned letters = 0, quiet = 0;
        const unsigned loss = round % 40;
        for (int step = 0; step < 24000; ++step, now += 200) {
            if (step < 600 && rng() % 100 == 0) {
                Nicks& who = rng() % 2 ? a : b;
                who.rename(names[rng() % 5], now);
            }
            if (step % 6000 == 5999) a.heard(now), b.heard(now); // a text now and then
            for (auto [from, to, number] : {std::tuple{&a, &b, 17}, std::tuple{&b, &a, 18}}) {
                const std::string letter = from->due(now, static_cast<uint16_t>(number), [&] { return rng() % 256; });
                if (letter.empty()) continue;
                ++letters, quiet = 0;
                bool news = false;
                if (rng() % 100 >= loss) assert(to->read(letter, now, news));
            }
            ++quiet;
        }
        assert(b.peer.nick == a.mine && a.peer.nick == b.mine);
        assert(a.mine.empty() || b.peer.number == 17);
        assert(quiet > 1000);
        most = std::max(most, letters);
    }
    Nicks silent; // without a nick there is nothing to tell
    silent.again(0);
    for (uint32_t now = 0; now < 3600000; now += 1000) assert(silent.due(now, 17, no_luck).empty());
    Nicks alone; // the friend is away: eight letters, then only when he is heard
    alone.mine = "Lev";
    alone.again(0);
    unsigned sent = 0;
    for (uint32_t now = 0; now < 7200000; now += 1000) sent += !alone.due(now, 17, no_luck).empty();
    assert(sent == 8);
    alone.heard(7200000);
    assert(!alone.due(7201000, 17, no_luck).empty());
    std::cout << "Nicks: 2000 friendships with up to 39 % loss, at most " << most << " letters\n";
}

void test_damaged() {
    std::mt19937 rng(6);
    Nicks n;
    for (int i = 0; i < 200000; ++i) {
        std::string s(rng() % 40, '\0');
        for (char& c : s) c = static_cast<char>(rng());
        if (i % 2 && s.size() >= 3) s.replace(0, 3, std::string("\0N1", 3));
        bool news = false;
        n.read(s, 0, news);
        assert(chat::valid_nick(n.peer.nick) && n.peer.number <= 9999);
        Hail h;
        if (h.read({s.begin(), s.end()})) {
            Hail again;
            assert(chat::valid_nick(h.nick) && h.from && again.read(h.bytes()) && again.nick == h.nick && again.to == h.to && again.from == h.from);
        }
    }
}

void test_search() {
    Search s;
    s.start(17, 1000);
    int asked = 0;
    uint32_t now = 1000;
    for (; s.state == Search::State::Asking; now += 100) asked += s.due(now, no_luck);
    assert(asked == 5 && now < 31000 && s.state == Search::State::Silent); // half a minute, as the documents say
    assert(!s.answered({1, 18, Hail::Here, "Anya"}, 2) && !s.answered({1, 17, Hail::Ask, ""}, 2));
    assert(s.answered({1, 17, Hail::Here, "Lev"}, 2) && s.nick == "Lev" && s.hops == 2); // late, but better than "no answer"
    assert(!s.answered({1, 17, Hail::Here, "Other"}, 2) && s.nick == "Lev");
    s.start(18, now);
    assert(s.state == Search::State::Asking && s.nick.empty() && s.due(now, no_luck) && !s.due(now + 100, no_luck));
}

} // namespace

int main() {
    test_what_a_nick_may_be();
    test_letters();
    test_damaged();
    test_search();
    std::cout << "People: nicks and the search by number: PASS\n";
}
