// The key and the packets of a group, see group.h: without the radio and the air.
#include "group.h"

#include <cassert>
#include <cstdio>
#include <random>
#include <set>

using chat::Group;
using security::Key32;

namespace {

std::mt19937 rng(433);

struct Radio {
    Key32 priv{}, pub{};
    Group group;
    Group::Keys flash_keys;
    Group::Count flash_count;
    bool flash_works = true;

    Radio() {
        security::fill_random(priv.data(), priv.size());
        security::x25519_public_from_private(priv, pub);
    }
    void save_keys() { flash_keys = group.keys(); }
    std::vector<uint8_t> say(const std::string& text, const std::string& callsign = "") {
        std::vector<uint8_t> out;
        const auto store = [&] { return flash_works && (flash_count = group.count(), true); };
        if (!group.seal(Group::Message, Group::body_of(text, !callsign.empty()), callsign, store, out)) out.clear();
        return out;
    }
    // "" if it is not for us, "=" if it has been here before
    std::string hear(const std::vector<uint8_t>& bytes, uint8_t* from = nullptr) {
        Group::Packet p;
        if (!group.open(bytes, p)) return "";
        if (from) *from = p.from;
        if (p.repeated) return "=";
        flash_count = group.count();
        std::string text;
        return Group::text_of(p.body, text) ? text : "?";
    }
    void restart() {
        const auto keys = flash_keys;
        const auto count = flash_count;
        group.clear();
        assert(group.load(keys, count));
    }
};

void give_key(Radio& leader, Radio& to, size_t place) {
    Group::Offer offer;
    assert(Group::read_offer(Group::pair_key(to.priv, leader.pub), leader.group.offer_for(place, 1), offer));
    assert(offer.keys.self == place && offer.mark == 1);
    to.group.take(offer, 0);
    to.save_keys();
    leader.group.confirmed(static_cast<uint8_t>(place));
    leader.save_keys();
}

int invite(Radio& leader, Radio& who, const std::string& name) {
    return leader.group.invite(Group::pair_key(leader.priv, who.pub), name, 0);
}

void test_life_of_a_group() {
    Radio a, b, c, d;
    a.group.create("Поход", "Лев", 0);
    assert(a.group.leader() && a.group.others() == 0 && a.group.keys().waiting == 0);
    assert(invite(a, b, "Фёдор") == 1 && invite(a, b, "Фёдор") == -1);
    give_key(a, b, 1);
    const auto early = a.say("до Ани");
    assert(b.hear(early) == "до Ани");
    assert(invite(a, c, "Аня") == 2 && a.group.keys().waiting == 6);
    give_key(a, c, 2);
    assert(c.hear(early).empty()); // a new member does not read what was said before
    const auto old_key = b.say("старым ключом");
    assert(a.hear(old_key) == "старым ключом" && a.hear(old_key) == "="); // was on its way
    give_key(a, b, 1);
    uint8_t from = 0;
    for (int k = 0; k < 100; ++k) {
        const std::string text = "текст " + std::to_string(k);
        Radio* all[] = {&a, &b, &c};
        Radio& who = *all[k % 3];
        const auto packet = who.say(text);
        for (Radio* r : all) {
            if (r == &who) assert(r->hear(packet).empty());
            else assert(r->hear(packet, &from) == text && from == k % 3 && r->hear(packet) == "=");
        }
        assert(d.hear(packet).empty());
        if (k % 10 == 9) for (Radio* r : all) r->restart();
    }

    // Without Anya: neither the new key nor the old one opens anything for her or from her.
    const auto spare = c.say("заранее");
    assert(!b.group.remove(2, 0) && !a.group.remove(0, 0) && !a.group.remove(5, 0) && a.group.remove(2, 0));
    give_key(a, b, 1);
    assert(a.hear(spare).empty() && b.hear(spare).empty() && c.hear(a.say("без Ани")).empty());
    Group::Offer offer;
    assert(!Group::read_offer(Group::pair_key(c.priv, a.pub), a.group.offer_for(1, 1), offer));
    assert(!Group::read_offer(Group::pair_key(d.priv, a.pub), a.group.offer_for(1, 1), offer));
    assert(b.hear(a.say("ещё")) == "ещё");

    // Eight is the end.
    std::vector<Radio> more(8);
    int placed = 0;
    for (auto& r : more) placed += invite(a, r, "x") > 0;
    assert(placed == 6);
}

// No number is ever used twice with one key, whatever happens to the power and the flash.
void test_numbers() {
    Radio a, b;
    a.group.create("G", "A", 0);
    invite(a, b, "B");
    give_key(a, b, 1);
    std::set<std::vector<uint8_t>> heads;
    for (int k = 0; k < 500; ++k) {
        if (rng() % 7 == 0) b.restart();
        b.flash_works = rng() % 5 != 0;
        const auto packet = b.say("одно и то же");
        if (!packet.empty()) assert(heads.insert({packet.begin(), packet.begin() + 7}).second && a.hear(packet) == "одно и то же");
    }
    assert(heads.size() > 300);
    // The power goes after the keys and before the numbers have been written: the new key has not been used yet.
    const auto stale = a.flash_count;
    a.group.change_key(0);
    a.save_keys();
    a.flash_count = stale;
    a.restart();
    assert(a.group.count().tx == 0 && a.group.count().epoch == a.group.keys().epoch);
    // Numbers of a later key with an earlier key: something is wrong, better no group than a used number.
    Group::Count later = a.group.count();
    ++later.epoch;
    Group g;
    assert(!g.load(a.flash_keys, later) && !g.active());
    // Late and lost packets.
    a.group.create("G", "A", 0);
    invite(a, b, "B");
    b.flash_works = true;
    give_key(a, b, 1);
    std::vector<std::vector<uint8_t>> sent;
    for (int k = 0; k < 200; ++k) sent.push_back(b.say("n" + std::to_string(k)));
    assert(a.hear(sent[100]) == "n100" && a.hear(sent[40]) == "n40" && a.hear(sent[40]) == "=" && a.hear(sent[36]) == "=");
    assert(a.hear(sent[199]) == "n199" && a.hear(sent[136]) == "n136" && a.hear(sent[135]) == "=");
}

// The last number of all, and the letters of groups that have been left.
void test_the_end_of_the_numbers() {
    Radio a, b;
    a.group.create("G", "A", 0);
    invite(a, b, "B");
    give_key(a, b, 1);
    const auto first = b.say("первое");
    assert(a.hear(first) == "первое");
    b.flash_count.tx = UINT32_MAX - 1;
    b.restart();
    const auto last = b.say("последнее");
    assert(!last.empty() && b.say("лишнее").empty() && b.say("лишнее").empty());
    assert(a.hear(last) == "последнее" && a.hear(last) == "=" && a.hear(first) == "=");
    assert(a.group.count().seen[1] == UINT32_MAX);

    Group::Left left;
    Group::Keys keys = b.group.keys();
    left.add(keys);
    assert(left.knows(keys) && (++keys.epoch, !left.knows(keys)));
    left.add(keys);
    assert(left.knows(keys) && left.last[1].epoch == 0); // one place for a group
    for (int k = 0; k < 15; ++k) {
        Radio other;
        other.group.create("X", "Y", 0);
        left.add(other.group.keys());
    }
    assert(left.knows(keys));
}

void test_open_text() {
    Radio a, b;
    a.group.create("G", "A", 0);
    invite(a, b, "B");
    give_key(a, b, 1);
    const std::string longest = std::string(199, 'x') + "y";
    const auto packet = a.say(longest, "R1ABCDEFGH");
    assert(packet.size() == 7 + 11 + 1 + 200 + 8 && std::string(packet.begin(), packet.end()).find("R1ABCDEFGH:") == 7);
    for (size_t k = 0; k < packet.size(); ++k) {
        auto forged = packet;
        forged[k] ^= 1;
        assert(b.hear(forged).empty());
    }
    Group::Packet p;
    assert(b.group.open(packet, p) && p.open && !p.repeated);
    std::string text;
    assert(Group::text_of(p.body, text) && text == longest);
    assert(b.group.open(a.say("тайна"), p) && !p.open);
}

// Whatever comes from the air: nothing is read outside of it, and nothing changed is taken for genuine.
void test_random_input() {
    Radio a, b;
    a.group.create("Поход", "Лев", 0);
    invite(a, b, "Фёдор");
    const Key32 pair = Group::pair_key(b.priv, a.pub);
    const auto letter = a.group.offer_for(1, 1);
    give_key(a, b, 1);
    const auto packet = a.say("Встреча у моста");
    Group::Offer offer;
    Group::Packet p;
    for (int k = 0; k < 100000; ++k) {
        auto x = k % 2 ? letter : packet;
        if (k % 5 == 0) x.resize(rng() % (x.size() + 1));
        else if (k % 5 == 1) x.resize(x.size() + 1 + rng() % 20);
        else x[rng() % x.size()] ^= static_cast<uint8_t>(1U << rng() % 8);
        if (x == letter || x == packet) continue;
        assert(!Group::read_offer(pair, x, offer) && !b.group.open(x, p));
    }
    std::vector<uint8_t> noise(260);
    for (int k = 0; k < 100000; ++k) {
        noise.resize(rng() % 260);
        for (auto& c : noise) c = static_cast<uint8_t>(rng());
        if (!noise.empty() && k % 2) noise[0] = static_cast<uint8_t>(1 + rng() % 4);
        assert(!Group::read_offer(pair, noise, offer) && !b.group.open(noise, p));
    }
    // A genuine letter with impossible contents, as from a member with another program.
    for (int k = 0; k < 20000; ++k) {
        std::vector<uint8_t> plain(8 + 2 + 32 + 3 + rng() % 160), sealed;
        for (auto& c : plain) c = static_cast<uint8_t>(rng() % 3 ? rng() : rng() % 20);
        security::Nonce13 nonce{};
        sealed.assign(14 + plain.size() + 16, 0);
        sealed[0] = Group::NewKey;
        assert(security::aes256_ccm_encrypt(pair, nonce, sealed.data(), 1, plain.data(), plain.size(), sealed.data() + 14,
                                            sealed.data() + 14 + plain.size(), 16));
        if (!Group::read_offer(pair, sealed, offer)) continue;
        assert(offer.keys.self > 0 && offer.keys.self < Group::most && (offer.keys.present & 1U));
        for (const auto& n : offer.keys.name) assert(std::string(n).empty() || Group::valid_name(n));
    }
    for (const char* bad : {"", "12345678901234567", "a\"b", "a\\b", "a\nb", "\xC3"}) assert(!Group::valid_name(bad));
    assert(Group::valid_name("Восемьбу") && Group::valid_name("1234567890123456"));
}

} // namespace

int main() {
    test_life_of_a_group();
    test_numbers();
    test_the_end_of_the_numbers();
    test_open_text();
    test_random_input();
    std::puts("Group: members, keys, numbers, 220000 random packets: PASS");
}
