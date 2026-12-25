// Scenarios for two complete radios, see sim/world.h. Every check looks at what a person, a phone
// or a stranger's receiver would see, not at the variables of the firmware.
//   two-radios-tests <esp library> <release esp library> <pod library> [scenario ...]
#include "sim/world.h"
#include "word_context.h"

#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>

namespace {

std::filesystem::path lab_library, release_library;

// A new radio with the phone connected and the codes 1234 (normal) and 9876 (under duress).
void set_up(Radio& r) {
    r.power_on();
    r.command("/wifi");
    CHECK(r.ap && r.post("/api/provision", "pin1=1234&pin2=9876") == 200);
    CHECK(r.post("/api/wifi", "ssid=" + r.ssid + "&pass=&idle=0") == 200); // stays on for the whole test
}
void enter_again(Radio& r) { // after a reboot
    r.power_on();
    r.command("/wifi");
    CHECK(r.state()["vault"].text == "Locked");
    CHECK(r.post("/api/pin", "pin=1234") == 200);
}
bool linked(Radio& r) { return r.state()["e2ee"].yes; }

void pair(World& w, Radio& a, Radio& b, const char* mode = "radio", int64_t second_waits_ms = 0) {
    CHECK(a.post("/api/pair", std::string("mode=") + mode) == 200);
    w.run(second_waits_ms);
    CHECK(b.post("/api/pair", std::string("mode=") + mode) == 200);
    CHECK_TEXT(w.until([&] { return a.state()["waiting_sas"].yes && b.state()["waiting_sas"].yes; }, 120000),
               a.shown + " / " + b.shown);
    const std::string code = a.state()["sas"].text;
    CHECK(code.size() == 7 && code == b.state()["sas"].text); // 123-456
    CHECK(!linked(a) && !linked(b));
    CHECK(a.post("/api/sas", "ok=1") == 200);
    w.run(1500); // two people never press at once
    CHECK(!linked(a) && b.post("/api/sas", "ok=1") == 200);
    CHECK(w.until([&] { return linked(a) && linked(b); }, 60000));
    w.run(12000); // the last confirmations and the end of ESP-NOW
}

// Sends and waits for the verdict of the radio itself.
std::string deliver(World& w, Radio& from, const std::string& text, int64_t wait_ms = 200000) {
    CHECK_TEXT(w.until([&] { return from.post("/api/send", "msg=" + text) == 202; }, 30000), from.shown);
    w.until([&] { return from.status_of(text) != "tx_wait"; }, wait_ms);
    return from.status_of(text);
}

// Counts packets, not transmissions: a pod repeats an unconfirmed one by itself, with the same salt.
struct Counter {
    std::set<int> salts;
    int count(const Packet& x) { // the number of this packet, from 1
        if (salts.insert(x.data[2]).second) ++last;
        return x.data[2] == latest ? last : (latest = x.data[2], last);
    }
    int last = 0, latest = -1;
};

// The file of tools/make_word_book.py lies next to the firmware images.
const std::vector<uint8_t>& dictionary() {
    static const std::vector<uint8_t> file = [] {
        std::ifstream in(Radio::esp_library.parent_path() / "WORDS.DIC", std::ios::binary);
        return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
    }();
    CHECK(!file.empty());
    return file;
}

struct Pair { // two radios that already talk
    World w;
    Radio a, b;
    explicit Pair(uint32_t seed = 1, const char* mode = "radio", std::vector<uint8_t> card_a = {}, std::vector<uint8_t> card_b = {})
        : w(seed), a(w, 1), b(w, 2) {
        a.card = std::move(card_a);
        b.card = std::move(card_b);
        set_up(a);
        set_up(b);
        pair(w, a, b, mode);
    }
};

// ---------------------------------------------------------------- link
void pairing_by_radio() {
    int seed = 0;
    for (int64_t late : {0, 200, 5000, 10000, 40000}) { // the second person presses later
        World w(++seed);
        w.loss = late == 5000 ? 30 : 0;
        Radio a(w, 1), b(w, 2);
        set_up(a);
        set_up(b);
        pair(w, a, b, "radio", late);
        CHECK(a.state()["peer_fp"].text.size() == 19);
        w.loss = 0;
        CHECK(deliver(w, a, "hello") == "tx_ack" && b.count_of("hello", "rx") == 1);
    }
}

void pairing_nearby() {
    Pair p(7, "prox");
    CHECK(!p.a.espnow && !p.b.espnow && p.a.ap); // the phone keeps its Wi-Fi
    CHECK(deliver(p.w, p.b, "near") == "tx_ack");
    // A radio across the street is ignored.
    World w(8);
    w.espnow_rssi = -60;
    Radio a(w, 1), b(w, 2);
    set_up(a);
    set_up(b);
    a.post("/api/pair", "mode=prox");
    b.post("/api/pair", "mode=prox");
    w.run(30000);
    CHECK(a.state()["pair"].number == 1 && b.state()["pair"].number == 1);
    w.run(100000);
    CHECK(a.state()["pair"].number == 0 && a.screen_has("не ответила"));
}

void pairing_can_be_refused() {
    World w(5);
    Radio a(w, 1), b(w, 2);
    set_up(a);
    set_up(b);
    a.post("/api/pair", "mode=radio");
    b.post("/api/pair", "mode=radio");
    CHECK(w.until([&] { return a.state()["waiting_sas"].yes && b.state()["waiting_sas"].yes; }, 60000));
    CHECK(a.post("/api/sas", "ok=1") == 200 && b.post("/api/sas", "ok=0") == 200);
    w.run(130000);
    CHECK(!linked(a) && !linked(b) && a.state()["pair"].number == 0);
    CHECK(a.post("/api/send", "msg=x") == 409);
}

// Every text shown as delivered was shown by the other radio, and nothing is shown twice.
void chat_with_loss() {
    unsigned delivered = 0, failed = 0;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        Pair p(seed);
        p.w.loss = seed * 7; // 7..42 %
        for (int i = 0; i < 20; ++i) {
            Radio& from = i % 3 ? p.a : p.b;
            Radio& to = i % 3 ? p.b : p.a;
            const std::string text = "s" + std::to_string(seed) + "n" + std::to_string(i);
            const std::string verdict = deliver(p.w, from, text);
            const int seen = to.count_of(text, "rx");
            CHECK_TEXT(verdict == "tx_ack" || verdict == "tx_fail", verdict);
            CHECK_TEXT(seen <= 1, text);
            if (verdict == "tx_ack") CHECK_TEXT(seen == 1, text);
            ++(verdict == "tx_ack" ? delivered : failed);
        }
    }
    CHECK(delivered > 90);
    std::cout << "  120 messages, 7-42 % loss: " << delivered << " delivered, " << failed << " honestly failed\n";
}

void both_send_at_once() {
    Pair p(3);
    for (int i = 0; i < 10; ++i) {
        const std::string a = "a" + std::to_string(i), b = "b" + std::to_string(i);
        CHECK(p.a.post("/api/send", "msg=" + a) == 202 && p.b.post("/api/send", "msg=" + b) == 202);
        CHECK_TEXT(p.w.until([&] { return p.a.status_of(a) == "tx_ack" && p.b.status_of(b) == "tx_ack"; }, 40000),
                   p.a.status_of(a) + " / " + p.b.status_of(b));
    }
}

void lost_receipt() {
    Pair p(4);
    Counter receipts;
    p.w.lose = [&](const Packet& x) { return x.kind() == 0xE2 && receipts.count(x) <= 2; };
    CHECK(deliver(p.w, p.a, "once") == "tx_ack" && receipts.last == 3);
    CHECK(p.b.count_of("once", "rx") == 1);
}

void long_silence() {
    Pair p(5);
    p.w.hear7 = p.w.hear9 = false;
    for (int i = 0; i < 12; ++i) CHECK(deliver(p.w, p.a, "lost" + std::to_string(i)) == "tx_fail");
    p.w.hear7 = p.w.hear9 = true;
    CHECK(deliver(p.w, p.a, "back") == "tx_ack" && deliver(p.w, p.b, "yes") == "tx_ack");
}

// The whole texts of a conversation; the packets are half as long as before.
const char* const talk[] = {
    "Вы где сейчас?", "Вышли к реке, идём вдоль берега на север", "Понял, мы у моста, ждём вас у моста",
    "До моста примерно час, у нас один отстал", "Кто отстал, нужна помощь?",
    "Андрей отстал, подвернул ногу, помощь пока не нужна", "Понял, Андрей подвернул ногу. Аптечка есть?",
    "Аптечка есть, перевязали, идём медленно", "Хорошо, ждём вас у моста, поставили чай", "Прошли поворот, видим мост",
    "Вышли к мосту, Андрей в порядке", "Отлично. Завтра выходим в шесть утра", "Принял, завтра в шесть утра выходим"};

// The same talk twice; `cards`: with the dictionary on the microSD cards of both radios.
void short_talk(bool cards) {
    for (unsigned loss : {0U, 30U}) {
        Pair p(40 + loss, "radio", cards ? dictionary() : std::vector<uint8_t>(), cards ? dictionary() : std::vector<uint8_t>());
        CHECK(p.a.command("/status").find(cards ? "Dictionary=4" : "Dictionary=0") != std::string::npos);
        size_t on_air = 0, plain = 0, never_came = 0;
        double was_ms = 0, is_ms = 0;
        p.w.loss = loss;
        std::set<std::vector<uint8_t>> once;
        p.w.overhear = [&](const Packet& x) {
            if (x.kind() == 0xE1 && once.insert(x.data).second) {
                on_air += x.data.size();
                is_ms += airtime_ms(x.data.size(), 7);
            }
        };
        for (int round = 0; round < 2; ++round) {
            int n = 0;
            for (const char* line : talk) {
                Radio &from = ++n % 2 ? p.a : p.b, &to = n % 2 ? p.b : p.a;
                const int before = to.count_of(line, "rx");
                const std::string verdict = deliver(p.w, from, line);
                const bool came = to.count_of(line, "rx") == before + 1;
                CHECK_TEXT(came || (verdict == "tx_fail" && loss), line);
                never_came += !came && &to == &p.a;
                CHECK(loss || verdict == "tx_ack");
                plain += 26 + std::strlen(line);
                was_ms += airtime_ms(26 + std::strlen(line), 7);
            }
        }
        CHECK(p.a.state()["msgs"].items.size() == 26 - never_came);
        if (!loss) {
            CHECK_TEXT(on_air * 100 < plain * (cards ? 60 : 70), std::to_string(on_air) + " of " + std::to_string(plain));
            std::printf("  26 texts: %zu bytes on air instead of %zu, %.0f ms instead of %.0f\n", on_air, plain, is_ms, was_ms);
        }
    }
}
// Everybody writes in their own language, and the other radio shows it exactly.
void other_languages() {
    Pair p(45, "radio", dictionary(), dictionary());
    CHECK(p.a.command("/status").find("Dictionary=4 ") != std::string::npos);
    size_t on_air = 0, plain = 0;
    std::set<std::vector<uint8_t>> texts; // two radios may begin at once, and a repeat says nothing about the words
    p.w.overhear = [&](const Packet& x) {
        if (x.kind() == 0xE1 && texts.insert({x.data.begin() + 11, x.data.end() - 2}).second) on_air += x.data.size();
    };
    for (const char* line : {"Where are you now?", "We reached the river, walking along the bank to the north", "Біз өзенге шықтық, солтүстікке қарай жүріп келеміз",
                             "我们到了河边，正沿着河岸往北走", "Идём к мосту, wait for us there", "¿Dónde estáis ahora?", "Πού είστε τώρα;"}) {
        CHECK_TEXT(deliver(p.w, p.a, line) == "tx_ack" && p.b.count_of(line, "rx") == 1, line);
        CHECK_TEXT(deliver(p.w, p.b, line) == "tx_ack" && p.a.count_of(line, "rx") == 1, line);
        plain += 2 * (32 + std::strlen(line));
    }
    CHECK_TEXT(on_air * 100 < plain * 75, std::to_string(on_air) + " of " + std::to_string(plain));
}
void texts_are_short() { short_talk(false); }
void words_from_the_card() { short_talk(true); }

// A radio without the same dictionary says so once, and the talk goes on as if there were no cards.
void different_cards() {
    std::vector<uint8_t> other = dictionary(), cut(dictionary().begin(), dictionary().end() - 1), damaged = dictionary();
    constexpr size_t language = 2244 * 512; // the first two languages change places
    std::swap_ranges(other.begin() + 16, other.begin() + 32, other.begin() + 32);
    std::swap_ranges(other.begin() + 1024, other.begin() + 1024 + language, other.begin() + 1024 + language);
    for (size_t at = 1024 + 36 * 512; at < damaged.size(); at += 512) damaged[at] ^= 1; // every sector with words
    for (const auto& card_b : {std::vector<uint8_t>(), other, cut, damaged}) {
        for (bool lose_request : {false, true}) {
            Pair p(43, "radio", dictionary(), card_b);
            Counter a, b;
            const int &from_a = a.last, &from_b = b.last;
            p.w.lose = [&](const Packet& x) {
                if (x.kind() != 0xE1) return false;
                return (x.from == &p.a ? a : b).count(x) == 1 && lose_request && x.from == &p.b;
            };
            CHECK(deliver(p.w, p.a, talk[1]) == "tx_ack" && p.b.count_of(talk[1], "rx") == 1);
            CHECK_TEXT(from_b == 1 + lose_request && from_a == 2 + lose_request, std::to_string(from_a) + "/" + std::to_string(from_b));
            for (const char* line : talk) {
                CHECK_TEXT(deliver(p.w, p.a, line) == "tx_ack" && deliver(p.w, p.b, line) == "tx_ack", line);
            }
            const int texts = static_cast<int>(std::size(talk));
            CHECK_TEXT(from_a == 2 + lose_request + texts && from_b == 1 + lose_request + texts, "nothing more is asked");
        }
    }
}

// The card is taken out while the radios talk, and is back after a restart.
void card_taken_out() {
    Pair p(44, "radio", dictionary(), dictionary());
    CHECK(deliver(p.w, p.a, talk[1]) == "tx_ack" && deliver(p.w, p.b, talk[2]) == "tx_ack");
    CHECK(p.a.card_reads > 0 && p.b.card_reads > 0);
    p.b.card.clear();
    for (const char* line : talk) {
        CHECK_TEXT(deliver(p.w, p.a, line) == "tx_ack" && p.b.count_of(line, "rx") >= 1, line);
        CHECK_TEXT(deliver(p.w, p.b, line) == "tx_ack" && p.a.count_of(line, "rx") >= 1, line);
    }
    CHECK(p.b.command("/status").find("Dictionary=0") != std::string::npos);
    p.b.card = dictionary();
    enter_again(p.b);
    CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 60000));
    const unsigned reads = p.b.card_reads;
    CHECK(p.w.until([&] { return deliver(p.w, p.a, talk[1]) == "tx_ack"; }, 60000)); // A learns of the new keys last
    CHECK(p.b.count_of(talk[1], "rx") == 2 && p.b.card_reads > reads); // the first one came back from the card
}

// What the phone can read: all pages from the card and then the memory of the radio.
std::vector<std::string> whole_talk(Radio& r) {
    std::vector<std::string> rows;
    const auto add_before = [&](const Json& page) {
        std::vector<std::string> part;
        for (const auto& m : page["msgs"].items) part.push_back(m["st"].text + ":" + m["text"].text);
        rows.insert(rows.begin(), part.begin(), part.end());
    };
    const Json now = r.state();
    add_before(now);
    for (int before = static_cast<int>(now["older"].number); before > 0;) {
        const auto reply = r.http("POST", "/api/history", "before=" + std::to_string(before));
        CHECK_TEXT(reply.status == 200, reply.body);
        const Json page = Json::parse(reply.body);
        CHECK(page["first"].number < before && page["msgs"].items.size() <= 32);
        add_before(page);
        before = static_cast<int>(page["first"].number);
    }
    return rows;
}

// 32 entries stay in the radio, the card has the whole talk: also after a restart and from a locked time.
void talk_on_the_card() {
    Pair p(48, "radio", dictionary(), dictionary());
    std::vector<std::string> sent, received;
    const auto say = [&](int from, int to) {
        for (int i = from; i < to; ++i) {
            const std::string text = "secret-" + std::to_string(i);
            CHECK(deliver(p.w, p.a, text) == "tx_ack");
            sent.push_back("tx_ack:" + text);
            received.push_back("rx:" + text);
        }
    };
    say(0, 5);
    CHECK(p.b.state()["older"].number == 0 && whole_talk(p.b) == received);
    say(5, 70);
    CHECK(p.a.state()["msgs"].items.size() == 32 && p.a.state()["older"].number == 38);
    CHECK(whole_talk(p.a) == sent && whole_talk(p.b) == received);

    CHECK(p.b.post("/api/lock") == 200 && p.b.post("/api/history", "before=38") == 403);
    say(70, 110);
    CHECK(p.b.post("/api/pin", "pin=1234") == 200);
    CHECK(whole_talk(p.b) == received && !p.b.state()["msgs"].items[0]["old"].yes);
    p.b.cookie.clear();
    CHECK(p.b.post("/api/history", "before=38") == 403); // another phone

    enter_again(p.b);
    CHECK(whole_talk(p.b) == received && p.b.state()["msgs"].items[0]["old"].yes && p.b.state()["older"].number == 78);
    CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 60000));
    CHECK(p.w.until([&] { return deliver(p.w, p.a, "again") == "tx_ack"; }, 60000));
    received.push_back("rx:again");
    CHECK(whole_talk(p.b) == received);

    // Nothing readable for a person who has only the card.
    size_t bytes = 0;
    for (const auto& f : p.b.card_files) {
        bytes += f.second.size();
        CHECK(std::string(f.second.begin(), f.second.end()).find("secret") == std::string::npos);
    }
    CHECK(p.b.card_files.size() == 3 && bytes == (3 + received.size()) * 512); // the keys go first in every file
    auto& file = p.b.card_files.begin()->second;
    // A damaged entry and two exchanged ones are left out, the others stay.
    file[4 * 512 + 200] ^= 1;
    std::swap_ranges(file.begin() + 6 * 512, file.begin() + 7 * 512, file.begin() + 7 * 512);
    received.erase(received.begin() + 5, received.begin() + 7);
    received.erase(received.begin() + 3);
    CHECK(whole_talk(p.b) == received);
}

// Without a card the talk is in the radio itself: not everything, but far more than 32, and it is there after a
// restart. A card that is put in later takes it over.
void talk_without_a_card() {
    Pair p(49);
    for (Radio* r : {&p.a, &p.b}) {
        r->flash_place = true;
        enter_again(*r);
    }
    CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 90000));
    std::vector<std::string> received;
    const auto say = [&](int from, int to) {
        for (int i = from; i < to; ++i) {
            CHECK(p.w.until([&] { return deliver(p.w, p.a, "secret-" + std::to_string(i)) == "tx_ack"; }, 60000));
            received.push_back("rx:secret-" + std::to_string(i));
        }
    };
    const auto last = [&](size_t n) { return std::vector<std::string>(received.end() - static_cast<long>(n), received.end()); };
    say(0, 60);
    CHECK(whole_talk(p.b) == received);
    say(60, 130); // files of 40 entries here, 700 in the radio: the last two stay
    CHECK_TEXT(whole_talk(p.b) == last(50), std::to_string(whole_talk(p.b).size()));
    CHECK(p.b.flash_files.size() == 2 && p.b.card_files.empty());
    for (const auto& f : p.b.flash_files) CHECK(std::string(f.second.begin(), f.second.end()).find("secret") == std::string::npos);

    enter_again(p.b);
    CHECK(whole_talk(p.b) == last(50));
    CHECK(p.w.until([&] { return linked(p.b); }, 5000)); // the keys are there too, no new exchange
    say(130, 133);

    p.b.card = dictionary();
    enter_again(p.b);
    CHECK(whole_talk(p.b) == last(53) && p.b.flash_files.empty() && p.b.card_files.size() == 2);
    say(133, 215);
    CHECK_TEXT(whole_talk(p.b) == last(135) && p.b.card_files.size() == 4, std::to_string(whole_talk(p.b).size())); // the card keeps all
    for (Radio* r : {&p.a, &p.b}) CHECK(r->post("/api/zeroize", "confirm=ZEROIZE") == 202);
    p.w.run(3000);
    CHECK(p.a.flash_files.empty() && p.b.card_files.empty());
}

// The card was away for a while: what has been said meanwhile goes behind the older entries.
void card_away_and_back() {
    Pair p(201, "radio", dictionary(), dictionary());
    p.b.flash_place = true;
    std::vector<std::string> received;
    const auto say = [&](const std::string& what, int n) {
        CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 60000));
        for (int i = 0; i < n; ++i) {
            const std::string text = what + std::to_string(i);
            CHECK(p.w.until([&] { return deliver(p.w, p.a, text) == "tx_ack"; }, 60000));
            received.push_back("rx:" + text);
        }
        p.w.run(1000);
    };
    say("card-", 45); // files of 40 entries here
    p.b.card.clear();
    enter_again(p.b);
    say("away-", 50);
    CHECK(p.b.flash_files.size() == 2);
    p.b.card = dictionary();
    enter_again(p.b);
    CHECK_TEXT(whole_talk(p.b) == received, std::to_string(whole_talk(p.b).size()));
    CHECK(p.b.flash_files.empty() && linked(p.b)); // the newer keys came along
    say("again-", 3);
    enter_again(p.b);
    CHECK(whole_talk(p.b) == received);
}

// A card that is full or write-protected: the talk goes on in the radio and moves later.
void card_that_only_reads() {
    for (bool restarted : {false, true}) {
        Pair p(202, "radio", dictionary(), dictionary());
        p.b.flash_place = true;
        for (int i = 0; i < 36; ++i) CHECK(deliver(p.w, p.a, "old-" + std::to_string(i)) == "tx_ack");
        p.b.card_refuses = true;
        if (restarted) enter_again(p.b);
        CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 60000));
        for (int i = 0; i < 4; ++i) CHECK(p.w.until([&] { return deliver(p.w, p.a, "new-" + std::to_string(i)) == "tx_ack"; }, 60000));
        CHECK_TEXT(p.b.shown.find("Карта не пишет") != std::string::npos || restarted, p.b.shown);
        CHECK(!p.b.flash_files.empty() && p.b.count_of("new-3", "rx") == 1);
        enter_again(p.b);
        CHECK(p.b.count_of("new-0", "rx") == 1 && p.b.count_of("new-3", "rx") == 1);
        p.b.card_refuses = false; // some place has been made
        enter_again(p.b);
        const auto talk = whole_talk(p.b);
        CHECK_TEXT(talk.size() == 40 && talk.front() == "rx:old-0" && talk.back() == "rx:new-3", std::to_string(talk.size()));
        CHECK(p.b.flash_files.empty());
    }
}

// What must not stay on the card, and a card that is not ours or is gone.
void card_keeps_only_the_talk() {
    Pair p(49, "radio", dictionary(), dictionary());
    CHECK(deliver(p.w, p.a, "@TTL60 burn") == "tx_ack" && p.b.count_of("@TTL60 burn", "rx") == 1);
    CHECK(p.a.post("/api/sos", "active=1&msg=help") == 200);
    CHECK(p.w.until([&] { return p.b.count_of("help", "sos") == 1; }, 60000));
    CHECK(p.a.post("/api/sos", "active=0") == 200);
    p.w.run(1000);
    for (Radio* r : {&p.a, &p.b}) CHECK(r->card_files.size() == 1 && r->card_files.begin()->second.size() == 512);

    // The power is cut before the answer: nobody knows whether the text has arrived.
    p.w.hear7 = p.w.hear9 = false;
    CHECK(p.a.post("/api/send", "msg=on the way") == 202);
    p.w.run(500);
    enter_again(p.a);
    CHECK(p.a.status_of("on the way") == "unknown");
    p.w.hear7 = p.w.hear9 = true;

    // The card of the friend: a file of its own, the old one is not touched.
    const auto own = p.a.card_files;
    p.b.card_files.insert(own.begin(), own.end());
    enter_again(p.b);
    CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 60000));
    CHECK(p.w.until([&] { return deliver(p.w, p.a, "both files") == "tx_ack"; }, 60000));
    p.w.run(1000);
    CHECK(p.b.card_files.size() == 2 && p.b.card_files[own.begin()->first] == own.begin()->second);
    CHECK(whole_talk(p.b) == std::vector<std::string>{"rx:both files"});

    // The card is taken out: the radio says so once and goes on with the last entries.
    p.b.card.clear();
    for (int i = 0; i < 40; ++i) CHECK(deliver(p.w, p.a, "no card " + std::to_string(i)) == "tx_ack");
    CHECK(p.b.state()["msgs"].items.size() == 32 && p.b.state()["older"].number == 0);
    CHECK(p.b.post("/api/history", "before=8") == 200 && p.b.post("/api/history") == 200);
}

// Every way to erase the keys also removes the talk from the card, even before the first PIN after the start.
void erase_removes_the_talk() {
    for (const char* way : {"web", "panic", "codes", "duress", "duress at start", "codes at start", "cut wire", "batteries"}) {
        Pair p(50, "radio", dictionary(), dictionary());
        const std::string what = way;
        CHECK(deliver(p.w, p.b, "secret") == "tx_ack");
        p.w.run(1000);
        CHECK(p.a.card_files.size() == 1 && p.a.card_files.begin()->second.size() == 1024);
        if (what.find("start") != std::string::npos) p.a.power_on();
        if (what == "web") CHECK(p.a.post("/api/zeroize", "confirm=ZEROIZE") == 202);
        if (what == "panic") p.a.command("/panic");
        if (what.find("codes") == 0) for (int i = 0; i < 5; ++i) p.a.command("/pin 0000");
        if (what.find("duress") == 0) p.a.command("/pin 9876");
        if (what == "cut wire") p.a.power_off(), p.a.latch_mv = 0, p.a.power_on();
        if (what == "batteries") p.a.power_off(), p.a.cell = false, p.a.latch_mv = 0, p.a.power_on();
        p.w.run(3000);
        CHECK_TEXT(p.a.card_files.empty(), way);
        if (what == "duress") CHECK(p.a.state()["older"].number == 0 && p.a.state()["msgs"].items.empty());
    }
}

bool hears_text(const Packet& x, const std::string& text) { // what a stranger can read in the air
    return std::string(x.data.begin(), x.data.end()).find(text) != std::string::npos;
}
void restart(Radio& r, const std::string& clock = "") {
    r.power_on();
    r.command("/wifi");
    CHECK(r.post("/api/pin", "pin=1234" + clock) == 200);
}
int session(Radio& r) { return static_cast<int>(r.state()["session"].number); }

// The keys lie on the card: after a restart the talk goes on at once, without a word to the other radio.
void keys_survive_a_restart() {
    Pair p(51, "radio", dictionary(), dictionary());
    int exchanges = 0;
    p.w.overhear = [&](const Packet& x) { exchanges += x.kind() == 0xE3; };
    int n = 0;
    const auto talk = [&](Radio& from, Radio& to) {
        const std::string text = std::string("идём к реке, ждём помощь ") + std::to_string(++n);
        CHECK_TEXT(deliver(p.w, from, text) == "tx_ack" && to.count_of(text, "rx") == 1, text);
    };
    for (int round = 0; round < 6; ++round) {
        for (int k = 0; k <= round; ++k) talk(k % 2 ? p.a : p.b, k % 2 ? p.b : p.a);
        if (round % 3 != 1) restart(p.a);
        if (round % 3 != 0) restart(p.b);
        CHECK(linked(p.a) && linked(p.b) && p.a.state()["peer_fp"].text.size() == 19);
        talk(round % 2 ? p.a : p.b, round % 2 ? p.b : p.a);
    }
    CHECK(exchanges == 0);
    // Received while locked, and the power goes at once.
    CHECK(p.a.post("/api/lock") == 200);
    CHECK(deliver(p.w, p.b, "while locked") == "tx_ack");
    p.w.run(100);
    restart(p.a);
    CHECK(p.a.count_of("while locked", "rx") == 1);
    talk(p.b, p.a);
    talk(p.a, p.b);
    CHECK(exchanges == 0);

    // An old copy of the card does not bring old numbers back, see old_card_brings_nothing_back.
    const auto copy = p.a.card_files;
    for (int k = 0; k < 20; ++k) talk(p.a, p.b);
    p.a.power_off();
    p.a.card_files = copy;
    restart(p.a);
    CHECK(linked(p.a));
    talk(p.a, p.b);
    talk(p.b, p.a);
    CHECK(exchanges == 0);

    // The other radio has lost its card and waited in vain: the first text that does not arrive brings both together.
    p.a.power_off();
    p.b.card.clear();
    restart(p.b);
    p.w.run(700000);
    CHECK(!linked(p.b));
    restart(p.a);
    CHECK(linked(p.a) && deliver(p.w, p.a, "nobody", 120000) == "tx_fail");
    CHECK(p.w.until([&] { return linked(p.a) && linked(p.b) && !p.a.state()["resuming"].yes; }, 120000));
    p.w.run(15000);
    talk(p.a, p.b);
    talk(p.b, p.a);
}

// As a stranger would send a recorded packet: with a new salt, for everybody, and with a right check sum.
std::vector<uint8_t> sent_again(std::vector<uint8_t> air, uint8_t salt) {
    air[2] = salt;
    air[5] = air[6] = air[7] = air[8] = 0;
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i + 2 < air.size(); ++i) {
        crc ^= static_cast<uint16_t>(air[i] << 8);
        for (int b = 0; b < 8; ++b) crc = static_cast<uint16_t>(crc & 0x8000U ? crc << 1 ^ 0x1021 : crc << 1);
    }
    air[air.size() - 2] = static_cast<uint8_t>(crc >> 8);
    air[air.size() - 1] = static_cast<uint8_t>(crc);
    return air;
}

// Somebody has copied the card, puts the copy back and sends the recorded packets of the time in between.
void old_card_brings_nothing_back() {
    for (const bool whole : {true, false}) {
        Pair p(54, "radio", dictionary(), dictionary());
        CHECK(deliver(p.w, p.a, "first") == "tx_ack");
        p.w.run(200);
        const auto copy = p.a.card_files.begin()->second;
        std::vector<Packet> air;
        p.w.overhear = [&](const Packet& x) { if (x.from == &p.b && x.kind() == 0xE1) air.push_back(x); };
        for (int i = 0; i < 5; ++i) CHECK(deliver(p.w, p.b, "order-" + std::to_string(i)) == "tx_ack");
        const auto recorded = air;
        CHECK(recorded.size() >= 5);
        p.a.power_off();
        auto& file = p.a.card_files.begin()->second;
        if (whole) file = copy;
        else std::copy_n(copy.begin(), 512, file.begin()); // only the keys
        restart(p.a);
        CHECK(linked(p.a));
        uint8_t salt = 100;
        for (const Packet& x : recorded) {
            p.w.transmit(nullptr, x.sf, x.freq_hz, sent_again(x.data, ++salt), p.w.now);
            p.w.run(2000);
        }
        for (int i = 0; i < 5; ++i) CHECK(p.a.count_of("order-" + std::to_string(i), "rx") == (whole ? 0 : 1));
        CHECK(deliver(p.w, p.a, "goes on") == "tx_ack" && deliver(p.w, p.b, "here too") == "tx_ack");
    }
}

// The power goes at the worst moments: what the other radio has been told is true after the start as well.
void power_cuts_lose_nothing() {
    Pair p(55, "radio", dictionary(), dictionary());
    for (int i = 0; i < 36; ++i) CHECK(deliver(p.w, p.a, "fill-" + std::to_string(i)) == "tx_ack");
    p.a.number.clear(); // a radio without a number repeats everything from a new address
    bool busy = false;
    p.w.overhear = [&](const Packet& x) {
        if (x.from != &p.a || x.kind() != 0xE2 || busy) return;
        busy = true; // the phone reads the old pages just now
        for (int k = 0; k < 2; ++k) p.a.http("POST", "/api/history", "before=32");
    };
    CHECK(p.b.post("/api/send", "msg=told") == 202);
    for (int t = 0; t < 5000 && p.b.status_of("told") != "tx_ack"; ++t) p.w.run(5);
    restart(p.a);
    CHECK(p.a.count_of("told", "rx") == 1);
    CHECK(p.a.post("/api/send", "msg=mine") == 202);
    for (int t = 0; t < 5000 && p.a.status_of("mine") != "tx_ack"; ++t) p.w.run(5);
    restart(p.a);
    CHECK(p.a.status_of("mine") == "tx_ack");
    // Right after the start, before anything has been written.
    for (int k = 0; k < 5; ++k) {
        CHECK(p.a.post("/api/send", "msg=quick" + std::to_string(k)) == 202);
        restart(p.a);
        CHECK(linked(p.a));
    }
    CHECK(deliver(p.w, p.a, "still here") == "tx_ack" && deliver(p.w, p.b, "me too") == "tx_ack");
}

int group_action(Radio& r, const std::string& what, const std::string& name = "", const std::string& me = "") {
    return r.post("/api/group", "do=" + what + "&name=" + name + "&me=" + me);
}

// The number given at flashing is the address on air and the name on the screen, and no erase changes it.
void numbers() {
    World w(213);
    Radio a(w, 1, 17), b(w, 2, 18), c(w, 2, 19), blank(w, 1, 20);
    const auto address = [](const Packet& x, size_t at) { return x.data[at] | (x.data[at + 1] << 8); };
    const auto named = [](Radio& r, const std::string& name) { return r.state()["name"].text == name && r.ssid == "CyberLink-" + name; };
    int for_b = 0;
    w.overhear = [&](const Packet& x) {
        CHECK(address(x, 9) == x.from->place); // who has sent this copy
        for_b += x.from == &a && x.kind() != 0xEC && (address(x, 5) == b.place || address(x, 7) == b.place);
    };
    for (Radio* r : {&a, &b, &c}) set_up(*r);
    CHECK(named(a, "0017") && named(b, "0018") && named(c, "0019"));
    pair(w, a, b);
    CHECK(deliver(w, a, "one") == "tx_ack" && for_b > 0);
    restart(a);
    CHECK(w.until([&] { return linked(a); }, 60000) && named(a, "0017"));
    CHECK(w.until([&] { return deliver(w, b, "two") == "tx_ack"; }, 60000));

    // Erased and paired with another radio: nothing is sent to the friend of before.
    a.command("/panic");
    b.power_off();
    w.run(3000);
    for_b = 0;
    set_up(a);
    pair(w, a, c);
    CHECK(deliver(w, a, "three") == "tx_ack" && for_b == 0 && named(a, "0017"));
    a.power_off();
    a.cell = false;
    a.latch_mv = 0;
    a.power_on();
    a.command("/wifi");
    CHECK(a.screen_has("Сброс: сели АКБ") && named(a, "0017"));

    // A board that was flashed without a number draws a name, and an address that no number reaches.
    std::set<int> drawn;
    w.overhear = [&](const Packet& x) { if (x.from == &blank) drawn.insert(address(x, 9)); };
    blank.number[6] ^= 1; // a spoiled sector is no number
    set_up(blank);
    const std::string name = blank.state()["name"].text;
    CHECK(name.size() == 4 && name != "0020" && named(blank, name));
    for (int k = 0; k < 2; ++k) {
        CHECK(blank.post("/api/pair", "mode=radio") == 200);
        w.run(5000);
        restart(blank);
    }
    CHECK(drawn.size() == 2 && *drawn.begin() >= 0x8000 && named(blank, name));
}

// The battery goes just when a text of the group has come: it is there after the start.
void group_power_cut() {
    Pair p(205, "radio", dictionary(), dictionary());
    CHECK(group_action(p.a, "create", "Поход", "А") == 200 && group_action(p.a, "invite", "Б") == 200);
    CHECK(p.w.until([&] { return p.b.state()["invite"].text == "Поход"; }, 30000));
    CHECK(group_action(p.b, "accept") == 200);
    CHECK(p.w.until([&] { return p.a.state()["group"]["members"].items.size() == 2 && p.a.state()["group"]["members"].items[1]["in"].yes; }, 30000));
    CHECK(p.a.post("/api/send", "group=1&msg=in the group") == 202);
    for (int t = 0; t < 10000 && p.b.console.find("in the group") == std::string::npos; ++t) p.w.run(1);
    CHECK(p.b.console.find("in the group") != std::string::npos);
    enter_again(p.b);
    CHECK(p.b.count_of("in the group", "rx") == 1);
    p.w.run(40000); // its repeats are not shown again
    CHECK(p.b.count_of("in the group", "rx") == 1);
}

// One radio has lost its keys while it was far away, the other one has not been restarted: they meet again by themselves.
void other_radio_without_keys() {
    Pair p(212, "radio", dictionary(), {});
    CHECK(deliver(p.w, p.a, "initial") == "tx_ack");
    p.w.hear7 = false;
    enter_again(p.b);
    p.w.run(11 * 60000);
    CHECK(!linked(p.b) && !p.b.state()["resuming"].yes);
    p.w.hear7 = true;
    CHECK(deliver(p.w, p.a, "one") == "tx_fail" && deliver(p.w, p.a, "two") == "tx_fail");
    CHECK(p.w.until([&] { return linked(p.b); }, 60000));
    CHECK(p.w.until([&] { return deliver(p.w, p.a, "three") == "tx_ack"; }, 60000));
}

// Without a phone only the time when the radio is on tells how old the keys are; a phone may also have a wrong date.
void ages_of_the_keys() {
    constexpr int64_t minute = 60LL * 1000000;
    {
        Pair p(207, "radio", dictionary(), dictionary());
        for (int k = 0; k < 6; ++k) {
            p.a.uptime_us += 50 * minute;
            p.w.run(1000);
            p.a.uptime_us = 0;
            restart(p.a);
        }
        CHECK_TEXT(p.a.state()["key_age_h"].number >= 4, std::to_string(p.a.state()["key_age_h"].number));
    }
    {
        constexpr int day = 24 * 60, start = 29874240;
        Pair p(208, "radio", dictionary(), dictionary());
        CHECK(p.a.post("/api/radio", "key_days=1") == 200);
        CHECK(p.a.post("/api/pin", "pin=1234&min=" + std::to_string(start + 365 * day)) == 200);
        p.w.run(1000);
        restart(p.a, "&min=" + std::to_string(start));
        p.w.run(1000);
        restart(p.a, "&min=" + std::to_string(start + 2 * day));
        CHECK_TEXT(p.w.until([&] { return p.a.state()["key_age_h"].number == 0; }, 60000), std::to_string(p.a.state()["key_age_h"].number));
    }
    {
        Pair p(206, "radio", dictionary(), dictionary());
        CHECK(p.a.post("/api/radio", "key_days=1") == 200);
        CHECK(group_action(p.a, "create", "Поход", "А") == 200 && group_action(p.a, "invite", "Б") == 200);
        CHECK(p.w.until([&] { return p.b.state()["invite"].text == "Поход"; }, 30000));
        CHECK(group_action(p.b, "accept") == 200);
        CHECK(p.w.until([&] { return p.a.state()["group"]["members"].items[1]["in"].yes; }, 30000));
        p.w.run(5000);
        int letters = 0;
        p.w.overhear = [&](const Packet& x) { letters += x.from == &p.a && x.kind() == 0xED && x.data.size() > 12 && x.data[12] == 4; };
        for (int k = 0; k < 3 && !letters; ++k) {
            p.a.uptime_us += 12 * 60 * minute;
            p.w.run(3000);
            restart(p.a);
        }
        CHECK(p.w.until([&] { return letters > 0; }, 5000));
    }
}

// Many restarts without a talk: no wrong word, and the radios find each other again.
void restarts_by_the_dozen() {
    std::string first, second;
    std::map<uint8_t, std::string> places;
    for (unsigned i = 1; second.empty(); ++i) {
        std::string w = "слово";
        for (unsigned k = i; k; k /= 16) (w += static_cast<char>(0xD0)) += static_cast<char>(0xB0 + k % 16);
        const auto found = places.emplace(chat::WordContext::place(chat::WordContext::to_bytes(w)), w);
        if (!found.second) first = found.first->second, second = w;
    }
    Pair p(56, "radio", dictionary(), dictionary());
    CHECK(deliver(p.w, p.a, first) == "tx_ack");
    p.w.run(200);
    for (int i = 0; i < 8; ++i) { // the tables of the words are counted modulo 8
        restart(p.a);
        p.a.catch_up();
        p.w.run(200);
    }
    CHECK(deliver(p.w, p.a, "ok") == "tx_ack"); // now a lost text does not lead to new keys
    p.w.lose = [&](const Packet& x) { return x.from == &p.a; };
    CHECK(deliver(p.w, p.a, second) == "tx_fail");
    p.w.lose = nullptr;
    CHECK(deliver(p.w, p.b, first) == "tx_ack");
    CHECK_TEXT(p.a.count_of(first, "rx") == 1 && p.a.count_of(second, "rx") == 0, p.a.http("GET", "/api/state").body);

    // Each restart skips up to 16 numbers; after 65 of them the other radio cannot follow. It writes first.
    p.w.hear7 = p.w.hear9 = false;
    for (int i = 0; i < 65; ++i) {
        CHECK(p.a.post("/api/send", "msg=m" + std::to_string(i)) == 202);
        p.a.catch_up();
        p.w.run(200);
        restart(p.a);
        p.a.catch_up();
        p.w.run(200);
    }
    p.w.hear7 = p.w.hear9 = true;
    deliver(p.w, p.b, "from b");
    deliver(p.w, p.a, "from a", 60000);
    CHECK(p.w.until([&] { return deliver(p.w, p.a, "again") == "tx_ack"; }, 200000));
    CHECK(p.w.until([&] { return deliver(p.w, p.b, "and back") == "tx_ack"; }, 60000));
}

// New keys after so many days; the radio learns the date from the phone.
void keys_change_in_time() {
    constexpr int day = 24 * 60, start = 29874240;
    const auto at = [&](int minutes) { return "&min=" + std::to_string(start + minutes); };
    Pair p(52, "radio", dictionary(), dictionary());
    CHECK(p.a.state()["key_days"].number == 7);
    for (const char* bad : {"key_days=0", "key_days=31", "key_days=x", "key_days="}) CHECK_TEXT(p.a.post("/api/radio", bad) == 409, bad);
    CHECK(p.a.post("/api/radio", "key_days=3") == 200 && p.b.post("/api/radio", "key_days=30") == 200);
    CHECK(p.a.post("/api/pin", "pin=1234" + at(0)) == 200 && p.b.post("/api/pin", "pin=1234" + at(0)) == 200);
    const int first = session(p.a);
    p.w.run(1000);
    restart(p.a, at(2 * day));
    CHECK(p.a.state()["key_age_h"].number == 48 && p.a.state()["key_days"].number == 3); // remembered
    p.w.run(60000);
    CHECK(linked(p.a) && deliver(p.w, p.a, "old keys") == "tx_ack");
    CHECK(session(p.b) == first);

    // Three days are over, but the other radio is out of reach: the old keys work on.
    p.w.hear7 = p.w.hear9 = false;
    CHECK(p.a.post("/api/pin", "pin=1234" + at(3 * day + 60)) == 200);
    p.w.run(60000);
    p.a.press(&EspBoard::ok); // it is dark: this only lights the screen
    CHECK_TEXT(p.a.screen_has("Пора менять ключи") && linked(p.a), p.a.shown);
    p.w.run(700000);
    CHECK(linked(p.a) && session(p.b) == first);
    p.w.hear7 = p.w.hear9 = true;
    CHECK(deliver(p.w, p.a, "still old") == "tx_ack" && session(p.b) == first);
    CHECK(p.w.until([&] { return session(p.b) == first + 1; }, 3700000)); // an hour later it tries again
    p.w.run(15000);
    CHECK(p.a.state()["key_age_h"].number == 0 && p.b.state()["key_age_h"].number == 0);
    CHECK(deliver(p.w, p.a, "new keys") == "tx_ack" && deliver(p.w, p.b, "new too") == "tx_ack");
    // Somebody is pairing just now: that comes first.
    CHECK(p.a.post("/api/pin", "pin=1234" + at(9 * day)) == 200 && p.a.post("/api/pair", "mode=radio") == 200);
    p.w.run(3000);
    CHECK_TEXT(!p.a.screen_has("Пора менять"), p.a.shown);
    CHECK(p.a.post("/api/sas", "ok=0") == 200);
    CHECK(p.w.until([&] { return session(p.b) == first + 2; }, 3700000));
    p.w.run(15000);
    // The clock of a phone that is wrong changes nothing.
    CHECK(p.a.post("/api/pin", "pin=1234&min=29000001") == 200 && p.a.post("/api/pin", "pin=1234&min=5") == 200);
    p.w.run(60000);
    CHECK(session(p.b) == first + 2);
}

// A licensed operator: 1 W and the callsign in every packet, but nothing is encrypted.
void callsign_mode() {
    Pair p(53, "radio", dictionary(), dictionary());
    std::vector<Packet> air;
    p.w.overhear = [&](const Packet& x) { air.push_back(x); };
    const auto heard = [&](Radio& from, const std::string& text) {
        return std::any_of(air.begin(), air.end(), [&](const Packet& x) { return x.from == &from && hears_text(x, text); });
    };
    CHECK(p.a.state()["callsign"].text.empty() && p.a.state()["power_mw"].number == 10);
    for (const char* bad : {"R1", "ABCDE", "12345", "R1ABC-1", "R1ABCDEFGHI", "Р1АБВ", "R1 ABC", "R1\"BC"})
        CHECK_TEXT(p.a.post("/api/radio", std::string("callsign=") + bad) == 409, bad);
    CHECK(p.a.state()["callsign"].text.empty());
    CHECK(p.a.post("/api/radio", "callsign=r1abc") == 200);
    p.w.run(8000);
    CHECK(p.a.state()["callsign"].text == "R1ABC" && p.a.state()["power_mw"].number == 1000 && p.b.state()["power_mw"].number == 10);
    CHECK_TEXT(p.a.screen_has("R1ABC 1Вт ОТКРЫТО"), p.a.shown);
    air.clear();
    CHECK(deliver(p.w, p.a, "Встреча у моста") == "tx_ack" && p.b.count_of("Встреча у моста", "rx") == 1);
    CHECK(heard(p.a, "R1ABC:Встреча у моста"));
    CHECK(p.b.state()["msgs"].items.back()["open"].yes && p.a.state()["msgs"].items.back()["open"].yes);
    CHECK(deliver(p.w, p.b, "Иду к вам") == "tx_ack" && !heard(p.b, "Иду к вам")); // the other one still encrypts
    CHECK(!p.a.state()["msgs"].items.back()["open"].yes);
    for (const Packet& x : air) CHECK(x.from != &p.a || x.kind() == 0xEC || hears_text(x, "R1ABC")); // 0xEC is not ours to sign
    CHECK(p.a.chip.power_dbm <= 20 && !p.a.state()["relay"].yes && p.a.post("/api/radio", "relay=on") == 409);
    CHECK(deliver(p.w, p.a, std::string(200, 'y')) == "tx_ack" && p.b.count_of(std::string(200, 'y'), "rx") == 1);

    restart(p.a); // remembered, with the open mark on the card
    p.w.run(8000);
    CHECK(p.a.state()["callsign"].text == "R1ABC" && p.a.state()["power_mw"].number == 1000);
    CHECK(p.a.state()["msgs"].items[0]["open"].yes && !p.a.state()["msgs"].items[1]["open"].yes);
    CHECK(p.a.post("/api/sos", "active=1&msg=help") == 200);
    CHECK(p.w.until([&] { return p.b.count_of("R1ABC: help", "sos") == 1; }, 60000));
    CHECK(p.a.post("/api/sos", "active=0") == 200);
    p.w.run(20000);
    CHECK(p.a.post("/api/sos", "active=1&msg=") == 200); // as with the knob
    CHECK(p.w.until([&] { return p.b.count_of("R1ABC: SOS", "sos") == 1; }, 60000));
    CHECK(p.a.post("/api/sos", "active=0") == 200);
    p.w.run(3000);

    CHECK(p.a.post("/api/lock") == 200);
    p.a.command("/call UA9ZZZ"); // the USB port is open to everybody, the mode is not
    CHECK(p.a.post("/api/pin", "pin=1234") == 200 && p.a.state()["callsign"].text == "R1ABC");
    CHECK(p.a.post("/api/radio", "callsign=") == 200);
    p.w.run(8000);
    restart(p.a);
    p.w.run(8000);
    CHECK(p.a.state()["callsign"].text.empty());
    air.clear();
    CHECK(deliver(p.w, p.a, "Снова тайно") == "tx_ack" && !heard(p.a, "Снова тайно") && !heard(p.a, "R1ABC"));
    CHECK(p.a.state()["power_mw"].number == 10 && p.a.chip.power_dbm <= -5 && !p.a.screen_has("ОТКРЫТО"));
    CHECK(p.a.state()["relay"].yes);

    // Erased with the keys: it is the name of a person. The power goes down at once.
    CHECK(p.a.post("/api/radio", "callsign=R1ABC") == 200);
    p.w.run(8000);
    CHECK(p.a.post("/api/zeroize", "confirm=ZEROIZE") == 202);
    p.w.run(1000);
    CHECK(!p.a.screen_has("R1ABC") && p.a.nvs.count("sm_net/more") == 0);
    CHECK_TEXT(p.a.command("/status").find("Power=-5 dBm at the chip | Callsign=none") != std::string::npos, p.a.command("/status"));

    // After the duress PIN nothing changes on the screen, but the name is not there after a restart.
    CHECK(p.b.post("/api/radio", "callsign=R2DEF") == 200);
    p.w.run(8000);
    CHECK(p.b.post("/api/pin", "pin=9876") == 200);
    p.w.run(8000);
    p.b.press(&EspBoard::ok); // the call for help from before
    CHECK(p.b.state()["callsign"].text == "R2DEF" && p.b.screen_has("R2DEF"));
    p.b.power_on();
    p.w.run(8000);
    CHECK(!p.b.screen_has("R2DEF") && p.b.nvs.count("sm_net/more") == 0);
}

// ---------------------------------------------------------------- group
const Json* last_text(Json& state, const std::string& text) {
    const Json* found = nullptr;
    for (const auto& m : state["msgs"].items) if (m["text"].text == text) found = &m;
    return found;
}
bool text_flag(Radio& r, const std::string& text, const char* key) {
    Json now = r.state();
    const Json* m = last_text(now, text);
    CHECK_TEXT(m, text);
    return (*m)[key].yes;
}
struct Verdict { std::string status; int got = 0, of = 0; };
Verdict verdict(Radio& from, const std::string& text) {
    Json now = from.state();
    const Json* m = last_text(now, text);
    if (!m) return {};
    return {(*m)["st"].text, static_cast<int>((*m)["got"].number), static_cast<int>((*m)["of"].number)};
}
Verdict tell_group(World& w, Radio& from, const std::string& text) {
    CHECK_TEXT(w.until([&] { return from.post("/api/send", "group=1&msg=" + text) == 202; }, 60000), from.shown);
    w.until([&] { return verdict(from, text).status != "tx_wait"; }, 90000);
    return verdict(from, text);
}
int heard_from(Radio& r, const std::string& text, const std::string& who) {
    int n = 0;
    const Json now = r.state();
    for (const auto& m : now["msgs"].items) n += m["text"].text == text && m["who"].text == who && m["g"].yes && m["st"].text == "rx";
    return n;
}

struct Camp { // four radios in one group, Lev has created it
    World w;
    Radio a, b, c, d;
    std::vector<Radio*> all;
    const char* const names[4] = {"Лев", "Фёдор", "Аня", "Ира"};
    explicit Camp(uint32_t seed, bool cards = false) : w(seed), a(w, 1, 1), b(w, 2, 2), c(w, 2, 3), d(w, 2, 4), all{&a, &b, &c, &d} {
        for (Radio* r : all) {
            if (cards) r->card = dictionary();
            set_up(*r);
        }
        CHECK(group_action(b, "invite", "x") == 409 && group_action(a, "create", "Поход", "") == 409);
        CHECK(group_action(a, "create", "Поход", names[0]) == 200 && group_action(a, "invite", names[1]) == 409);
        for (int k = 1; k < 4; ++k) join(*all[k], names[k]);
    }
    void join(Radio& r, const std::string& name) {
        const std::string friend_before = a.state()["peer_fp"].text;
        CHECK(a.post("/api/pair", "mode=radio") == 200 && r.post("/api/pair", "mode=radio") == 200);
        CHECK_TEXT(w.until([&] { return a.state()["waiting_sas"].yes && r.state()["waiting_sas"].yes; }, 60000), a.shown + " / " + r.shown);
        CHECK(a.state()["sas"].text == r.state()["sas"].text);
        CHECK(a.post("/api/sas", "ok=1") == 200 && r.post("/api/sas", "ok=1") == 200);
        CHECK(w.until([&] { return linked(r) && linked(a) && a.state()["peer_fp"].text != friend_before; }, 60000));
        w.run(12000);
        CHECK(group_action(a, "invite", name) == 200);
        CHECK_TEXT(w.until([&] { return r.state()["invite"].text == "Поход"; }, 60000), a.shown + " / " + r.shown);
        CHECK(r.state()["group"].fields.empty());
        CHECK(group_action(r, "accept") == 200);
        CHECK_TEXT(w.until([&] { return settled(); }, 120000), r.shown);
    }
    bool settled() { // everybody has the present key
        const Json now = a.state();
        for (const auto& m : now["group"]["members"].items) if (m["i"].number > 0 && !m["in"].yes) return false;
        return true;
    }
};

void group_talk() {
    Camp p(61);
    std::vector<Packet> air;
    p.w.overhear = [&](const Packet& x) { air.push_back(x); };
    for (int k = 0; k < 4; ++k) {
        const std::string text = "Все к мосту, " + std::string(p.names[k]);
        const Verdict v = tell_group(p.w, *p.all[k], text);
        CHECK_TEXT(v.status == "tx_ack" && v.got == 3 && v.of == 3, v.status + " " + std::to_string(v.got));
        for (int other = 0; other < 4; ++other)
            if (other != k) CHECK_TEXT(heard_from(*p.all[other], text, p.names[k]) == 1, text);
    }
    for (const Packet& x : air) CHECK(!hears_text(x, "мосту") && !hears_text(x, "Поход") && !hears_text(x, "Лев"));
    CHECK(p.b.state()["group"]["members"].items.size() == 4 && p.b.state()["group"]["me"].number == 1);
    // The pair of the creator still talks alone.
    CHECK(deliver(p.w, p.a, "только Ире") == "tx_ack" && p.d.count_of("только Ире", "rx") == 1 && p.b.count_of("только Ире", "rx") == 0);
    CHECK(!text_flag(p.d, "только Ире", "g") && text_flag(p.d, "Все к мосту, Лев", "g"));

    // A packet that is sent again by a stranger is shown once, a changed one never.
    const auto it = std::find_if(air.begin(), air.end(), [](const Packet& x) { return x.kind() == 0xED; });
    CHECK(it != air.end());
    const Packet recorded = *it;
    const size_t before = p.b.state()["msgs"].items.size();
    for (int k = 0; k < 20; ++k) {
        Packet x = recorded;
        x.data[2] = static_cast<uint8_t>(100 + k);
        if (k % 2) x.data[13 + static_cast<size_t>(k)] ^= 1;
        p.w.transmit(nullptr, x.sf, x.freq_hz, x.data, p.w.now);
        p.w.run(1000);
    }
    CHECK(p.b.state()["msgs"].items.size() == before);

    // One radio is switched off: the sender sees how many have it, and the count goes up no further.
    p.c.power_off();
    Verdict v = tell_group(p.w, p.a, "Аня спит");
    CHECK_TEXT(v.status == "tx_part" && v.got == 2 && v.of == 3, v.status + " " + std::to_string(v.got));
    p.b.power_off();
    p.d.power_off();
    v = tell_group(p.w, p.a, "Никого");
    CHECK(v.status == "tx_fail" && v.got == 0);
    // After a restart everybody is in the group again, without any exchange, and no old text comes twice.
    for (Radio* r : p.all) restart(*r);
    air.clear();
    v = tell_group(p.w, p.c, "Снова все");
    CHECK_TEXT(v.status == "tx_ack" && v.got == 3, v.status + " " + std::to_string(v.got));
    for (const Packet& x : air) CHECK(x.kind() != 0xED || x.data[12] != 4);
}

// Nobody is counted who does not have the text.
void group_with_loss() {
    int full = 0, part = 0;
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        Camp p(70 + seed);
        p.w.loss = seed * 12; // 12..36 %
        for (int i = 0; i < 12; ++i) {
            Radio& from = *p.all[static_cast<size_t>(i) % 4];
            const std::string text = "n" + std::to_string(seed) + "-" + std::to_string(i);
            const Verdict v = tell_group(p.w, from, text);
            int have = 0;
            for (Radio* r : p.all) {
                const int seen = r == &from ? 0 : heard_from(*r, text, p.names[i % 4]);
                CHECK_TEXT(seen <= 1, text);
                have += seen;
            }
            CHECK_TEXT(v.of == 3 && v.got <= have && (v.status != "tx_ack" || have == 3), text + " " + v.status);
            ++(v.status == "tx_ack" ? full : part);
        }
    }
    std::cout << "  36 texts for 3 members each, 12-36 % loss: " << full << " reached all, " << part << " honestly counted\n";
    CHECK(full >= 20);
}

// Whoever is removed reads nothing more and cannot write; the others notice only a new key.
void group_without_one() {
    Camp p(62, true);
    CHECK(group_action(p.b, "remove", "2") == 409 && group_action(p.a, "remove", "0") == 409 && group_action(p.a, "remove", "7") == 409);
    CHECK(p.b.post("/api/lock") == 200); // the new key has to wait for the PIN of Fyodor
    CHECK(group_action(p.a, "remove", "2") == 200);
    p.w.run(30000);
    CHECK(!p.settled());
    Verdict v = tell_group(p.w, p.a, "без Ани");
    CHECK_TEXT(v.status == "tx_part" && v.got == 1 && v.of == 2, v.status + " " + std::to_string(v.got));
    CHECK(p.c.count_of("без Ани", "rx") == 0);
    CHECK(p.b.post("/api/pin", "pin=1234") == 200);
    CHECK(p.w.until([&] { return p.settled(); }, 700000));
    v = tell_group(p.w, p.b, "снова вместе");
    CHECK_TEXT(v.status == "tx_ack" && v.of == 2 && p.c.count_of("снова вместе", "rx") == 0, v.status);
    CHECK(tell_group(p.w, p.c, "я ещё тут").status == "tx_fail");
    for (Radio* r : {&p.a, &p.b, &p.d}) CHECK(r->count_of("я ещё тут", "rx") == 0);

    // Leaving: the creator removes this radio and changes the key.
    CHECK(group_action(p.d, "leave") == 200 && p.d.state()["group"].fields.empty());
    CHECK(p.w.until([&] { return p.a.state()["group"]["members"].items.size() == 2 && p.settled(); }, 120000));
    v = tell_group(p.w, p.a, "нас двое");
    CHECK(v.status == "tx_ack" && v.of == 1 && p.d.count_of("нас двое", "rx") == 0);
    // Aня comes back with a new invitation, after she has left the old group.
    CHECK(group_action(p.c, "leave") == 200);
    p.join(p.c, "Аня");
    CHECK(tell_group(p.w, p.c, "вернулась").status == "tx_ack" && heard_from(p.b, "вернулась", "Аня") == 1);
    // The card keeps the names.
    restart(p.b);
    CHECK(heard_from(p.b, "вернулась", "Аня") == 1);
}

void group_secrets() {
    Camp p(63);
    CHECK(tell_group(p.w, p.a, "тайна").status == "tx_ack");
    const auto fields = [](const Json& j) {
        std::string names;
        for (const auto& f : j.fields) names += f.first + ",";
        return names;
    };
    const Json before = p.d.state();
    CHECK(p.d.nvs.count("sm_group/keys") == 1);
    CHECK(p.d.post("/api/pin", "pin=9876") == 200);
    p.w.run(3000);
    const Json after = p.d.state();
    CHECK(fields(before) == fields(after) && after["group"]["name"].text == "Поход" && after["group"]["members"].items.size() == 4);
    CHECK(after["msgs"].items.empty() && p.d.nvs.count("sm_group/keys") == 0 && p.d.nvs.count("sm_group/count") == 0);
    int sent = 0;
    p.w.overhear = [&](const Packet& x) { sent += x.from == &p.d && x.kind() == 0xED; };
    CHECK(tell_group(p.w, p.d, "всё хорошо").status == "tx_fail" && sent == 0);
    CHECK(tell_group(p.w, p.a, "Ира, ответь").got == 2 && p.d.count_of("Ира, ответь", "rx") == 0);
    p.d.power_on();
    CHECK(p.d.command("/status").find("Vault=Uninitialized") != std::string::npos || p.d.command("/status").find("Zeroized") != std::string::npos);

    // A locked radio takes the text, but shows and says nothing.
    CHECK(p.b.post("/api/lock") == 200);
    CHECK(tell_group(p.w, p.a, "под замком").got == 2);
    CHECK(!p.b.screen_has("под замком") && p.b.http("GET", "/api/state").body.find("замком") == std::string::npos);
    CHECK(p.b.post("/api/send", "group=1&msg=x") == 403 && group_action(p.b, "leave") == 403);
    CHECK(p.b.post("/api/pin", "pin=1234") == 200 && heard_from(p.b, "под замком", "Лев") == 1);
    CHECK(p.b.post("/api/zeroize", "confirm=ZEROIZE") == 202);
    p.w.run(3000);
    CHECK(p.b.nvs.count("sm_group/keys") == 0 && !p.b.screen_has("Поход"));

    // The callsign mode is open here too, and no key goes on air in it.
    std::vector<Packet> air;
    p.w.overhear = [&](const Packet& x) { air.push_back(x); };
    CHECK(p.a.post("/api/radio", "callsign=R1ABC") == 200);
    p.w.run(8000);
    CHECK(tell_group(p.w, p.a, "Всем привет").got == 1 && heard_from(p.c, "Всем привет", "Лев") == 1);
    CHECK(std::any_of(air.begin(), air.end(), [](const Packet& x) { return hears_text(x, "R1ABC:") && hears_text(x, "Всем привет"); }));
    CHECK(text_flag(p.c, "Всем привет", "open"));
    CHECK(group_action(p.a, "remove", "1") == 409);
    p.w.run(30000);
    CHECK(std::none_of(air.begin(), air.end(), [](const Packet& x) { return x.kind() == 0xED && x.data.size() > 100; }));
}

// In a line, everybody hears only the next one: the radios between send the texts and the answers on.
void group_in_a_line() {
    Camp p(65);
    p.w.link = [](int from, int to) { return std::abs(from - to) == 1 ? 8 : -30; };
    p.w.run(5000);
    int all = 0;
    for (int k = 0; k < 8; ++k) {
        const std::string text = "цепочка " + std::to_string(k);
        const Verdict v = tell_group(p.w, *p.all[static_cast<size_t>(k) % 4], text);
        int have = 0;
        for (int other = 0; other < 4; ++other) if (other != k % 4) have += heard_from(*p.all[static_cast<size_t>(other)], text, p.names[k % 4]);
        CHECK_TEXT(have == 3 && v.got <= 3, text + ": " + std::to_string(have));
        all += v.status == "tx_ack";
    }
    std::cout << "  8 texts along a line of four radios reached everybody, " << all << " fully confirmed\n";
    CHECK(all >= 6);
    // Without anybody between them it is honest too.
    p.b.pod_off();
    const Verdict v = tell_group(p.w, p.a, "дальше никак");
    CHECK_TEXT(v.status == "tx_fail" && p.c.count_of("дальше никак", "rx") == 0, v.status);
}

// The invitation with the knob, a refusal, and a radio that is called while it is in a group already.
void group_by_knob() {
    World w(66);
    Radio a(w, 1, 1), b(w, 2, 2);
    set_up(a);
    set_up(b);
    pair(w, a, b);
    CHECK(a.command("/group create Поход Лев").find("Группа создана") != std::string::npos);
    CHECK(a.command("/group invite Фёдор").find("Приглашение отправлено") != std::string::npos);
    CHECK(w.until([&] { return b.screen_has("Поход Вас приглашают в группу"); }, 60000));
    b.press(&EspBoard::pair, 1500); // no knob has been touched yet: BOOT does everything, this long means "no"
    CHECK(b.state()["invite"].text.empty() && b.state()["group"].type == Json::Null);
    w.run(60000); // the letters still come, the question does not
    CHECK(b.state()["invite"].text.empty());
    CHECK(group_action(a, "remove", "1") == 200 && group_action(a, "invite", "Фёдор") == 200);
    CHECK(w.until([&] { return b.screen_has("Поход Вас приглашают"); }, 60000));
    b.press(&EspBoard::ok);
    CHECK_TEXT(b.state()["group"]["name"].text == "Поход" && b.screen_has("Вы в группе Поход"), b.shown);
    CHECK(tell_group(w, b, "я здесь").status == "tx_ack" && heard_from(a, "я здесь", "Фёдор") == 1);
    CHECK(group_action(b, "create", "Другая", "Я") == 409 && b.command("/group accept").find("Приглашения нет") != std::string::npos);
    w.run(5000); // the pods are still sending the answers on
    CHECK(a.post("/api/radio", "range=far") == 200);
    w.run(30000);
    CHECK(a.post("/api/send", "group=1&msg=x") == 409);
    CHECK(group_action(a, "send", "x") == 400 && group_action(a, "nonsense") == 409);
}

// The same days as for the pair; and everything with the knob, without a phone.
void group_keys_change() {
    Camp p(64);
    constexpr int day = 24 * 60, start = 29874240;
    const auto at = [&](int minutes) { return "&min=" + std::to_string(start + minutes); };
    CHECK(p.a.post("/api/radio", "key_days=2") == 200 && p.a.post("/api/pin", "pin=1234" + at(0)) == 200);
    int offers = 0;
    p.w.overhear = [&](const Packet& x) { offers += x.kind() == 0xED && x.data[12] == 4; };
    p.w.run(60000);
    CHECK(offers == 0);
    p.d.power_off(); // comes later and gets the new key too
    CHECK(p.a.post("/api/pin", "pin=1234" + at(2 * day + 5)) == 200);
    p.w.run(60000);
    CHECK(offers >= 3 && !p.settled());
    Verdict v = tell_group(p.w, p.c, "новый ключ");
    CHECK_TEXT(v.status == "tx_part" && v.got == 2, v.status);
    restart(p.d);
    CHECK(p.w.until([&] { return p.settled(); }, 1300000));
    CHECK(tell_group(p.w, p.d, "я тоже").status == "tx_ack");

    // The knob: the last item says whom the phrases go to.
    p.b.turn(-1);
    p.w.run(200);
    for (int k = 0; k < 20 && !p.b.screen_has("Кому"); ++k) p.b.turn(1);
    CHECK_TEXT(p.b.screen_has("Кому: собеседник"), p.b.shown);
    p.b.press(&EspBoard::ok);
    p.w.run(1000);
    CHECK_TEXT(p.b.screen_has("Кому: Поход"), p.b.shown);
    p.b.turn(1);
    p.b.press(&EspBoard::ok);
    p.w.run(15000);
    CHECK(heard_from(p.a, "На связи, ОК", "Фёдор") == 1 && heard_from(p.d, "На связи, ОК", "Фёдор") == 1);
}

bool of_group(const Packet& x, const Radio& from, int type) { return x.from == &from && x.kind() == 0xED && x.data[12] == type; }
// The same packet once more, as a stranger would send it.
void again(World& w, const Packet& recorded, uint8_t salt) {
    std::vector<uint8_t> air = recorded.data;
    air[2] = salt;
    std::fill(air.begin() + 5, air.begin() + 9, static_cast<uint8_t>(0));
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i + 2 < air.size(); ++i) {
        crc ^= static_cast<uint16_t>(air[i] << 8);
        for (int b = 0; b < 8; ++b) crc = static_cast<uint16_t>(crc & 0x8000U ? crc << 1 ^ 0x1021 : crc << 1);
    }
    air[air.size() - 2] = static_cast<uint8_t>(crc >> 8);
    air[air.size() - 1] = static_cast<uint8_t>(crc);
    w.transmit(nullptr, recorded.sf, recorded.freq_hz, air, w.now);
}

// Whoever has left does not come back with an old letter: the numbers would begin again under the same key.
void group_old_letter() {
    for (const bool recorded : {false, true}) {
        World w(201);
        Radio a(w, 1, 1), b(w, 2, 2);
        set_up(a);
        set_up(b);
        pair(w, a, b);
        std::vector<Packet> letters;
        int answers = 0;
        w.overhear = [&](const Packet& x) {
            if (of_group(x, a, 4)) letters.push_back(x);
            answers += of_group(x, b, 2);
        };
        if (!recorded) w.lose = [&](const Packet& x) { return of_group(x, b, 2) || of_group(x, b, 3); }; // the creator does not hear him
        CHECK(group_action(a, "create", "Поход", "Лев") == 200 && group_action(a, "invite", "Фёдор") == 200);
        CHECK(w.until([&] { return b.state()["invite"].text == "Поход"; }, 60000));
        CHECK(group_action(b, "accept") == 200);
        w.run(8000);
        // One letter again and again does not make the radio talk without end.
        if (recorded) {
            const int before = answers;
            for (int k = 0; k < 30; ++k) again(w, letters.back(), static_cast<uint8_t>(60 + k)), w.run(1500);
            CHECK_TEXT(answers - before <= 6, std::to_string(answers - before));
        }
        CHECK(group_action(b, "leave") == 200);
        if (recorded) {
            restart(b);
            for (const Packet& x : std::vector<Packet>(letters)) again(w, x, 200), w.run(1500);
        } else {
            w.run(700000); // the creator goes on asking
        }
        CHECK_TEXT(b.state()["invite"].text.empty() && b.state()["group"].type == Json::Null, b.state()["invite"].text);
        // A real new invitation is taken.
        w.lose = nullptr;
        if (!recorded) CHECK(group_action(a, "remove", "1") == 200);
        CHECK(w.until([&] { return group_action(a, "invite", "Фёдор") == 200; }, 10000));
        CHECK(w.until([&] { return b.state()["invite"].text == "Поход"; }, 60000));
        CHECK(group_action(b, "accept") == 200);
        CHECK(w.until([&] { return a.state()["group"]["members"].items[1]["in"].yes; }, 60000));
        CHECK(tell_group(w, b, "я снова здесь").status == "tx_ack");
    }
}

// Fyodor was away while Anya was removed and Dave has got her place: her old key is worth nothing to him either.
void group_missed_removal() {
    Camp p(203);
    p.b.power_off();
    CHECK(group_action(p.a, "remove", "2") == 200 && group_action(p.a, "remove", "3") == 200);
    CHECK(group_action(p.d, "leave") == 200);
    const std::string before = p.a.state()["peer_fp"].text;
    CHECK(group_action(p.a, "invite", "Дэйв") == 200); // the radio of the pair is still that of Ira
    CHECK(p.w.until([&] { return p.d.state()["invite"].text == "Поход"; }, 60000));
    CHECK(group_action(p.d, "accept") == 200);
    restart(p.b);
    CHECK(p.w.until([&] { return p.settled(); }, 700000));
    CHECK(tell_group(p.w, p.c, "ложный приказ").status == "tx_fail" && p.b.count_of("ложный приказ", "rx") == 0);
    CHECK(tell_group(p.w, p.b, "мы втроём").status == "tx_ack" && p.a.state()["peer_fp"].text == before);
}

// "I have it" for a text under the key before says nothing about a text with the same number under the present one.
void group_old_answers() {
    Camp p(204);
    std::vector<Packet> answers;
    p.w.overhear = [&](const Packet& x) { if (x.from != &p.a && x.kind() == 0xED && x.data[12] == 2) answers.push_back(x); };
    CHECK(tell_group(p.w, p.a, "первое").status == "tx_ack" && !answers.empty());
    p.w.overhear = nullptr;
    constexpr int day = 24 * 60, start = 29874240;
    CHECK(p.a.post("/api/radio", "key_days=1") == 200 && p.a.post("/api/pin", "pin=1234&min=" + std::to_string(start)) == 200);
    p.w.run(1000);
    CHECK(p.a.post("/api/pin", "pin=1234&min=" + std::to_string(start + day + 10)) == 200);
    p.w.run(1000);
    CHECK(!p.settled() && p.w.until([&] { return p.settled(); }, 120000));
    for (Radio* r : {&p.b, &p.c, &p.d}) r->power_off();
    p.w.run(120000);
    CHECK(p.a.post("/api/send", "group=1&msg=Срочно") == 202);
    uint8_t salt = 100;
    for (const Packet& x : answers) again(p.w, x, ++salt), p.w.run(300);
    const Verdict v = verdict(p.a, "Срочно");
    CHECK_TEXT(v.got == 0 && v.status != "tx_ack", v.status + " " + std::to_string(v.got));
    const Json now = p.a.state();
    for (const auto& m : now["group"]["members"].items) CHECK(m["i"].number == 0 || m["s"].number > 60);
}

// The key changes while a text is on its way: the text ends honestly and the next ones go out.
void group_text_and_new_key() {
    Camp p(205);
    p.c.power_off();
    CHECK(p.a.post("/api/send", "group=1&msg=раз") == 202);
    p.w.run(500);
    CHECK(verdict(p.a, "раз").status == "tx_wait" && group_action(p.d, "leave") == 200);
    CHECK(p.w.until([&] { return p.a.state()["group"]["members"].items.size() == 3; }, 30000));
    Verdict v = verdict(p.a, "раз");
    CHECK_TEXT(v.of == 3 && v.status == (v.got ? "tx_part" : "tx_fail"), v.status + " " + std::to_string(v.got));

    // Not the creator: whoever has confirmed it stays counted, whoever has come later is not.
    CHECK(p.w.until([&] { return tell_group(p.w, p.b, "проверка").got >= 1; }, 200000));
    CHECK(p.b.post("/api/send", "group=1&msg=два") == 202);
    CHECK(p.w.until([&] { return verdict(p.b, "два").got == 1; }, 10000));
    CHECK(group_action(p.a, "remove", "2") == 200);
    CHECK(p.w.until([&] { return p.b.state()["group"]["members"].items.size() == 2; }, 60000));
    v = verdict(p.b, "два");
    CHECK_TEXT(v.status == "tx_part" && v.got == 1 && v.of == 2, v.status + " " + std::to_string(v.got));
    CHECK(tell_group(p.w, p.b, "дальше").status == "tx_ack");

    p.w.lose = [&](const Packet& x) { return of_group(x, p.b, 1); };
    CHECK(p.b.post("/api/send", "group=1&msg=никто не слышит") == 202);
    p.w.run(200);
    CHECK(group_action(p.a, "invite", "Ира") == 200); // the radio of the pair
    CHECK(p.w.until([&] { return p.b.state()["group"]["members"].items.size() == 3; }, 20000));
    v = verdict(p.b, "никто не слышит");
    CHECK_TEXT(v.status == "tx_fail" && v.got == 0 && v.of == 1 && p.b.screen_has("никто не слышит Нет ответа"), p.b.shown);
}

// Behind the PIN nobody leaves or invites, and no name is on the screen. A leaving is not lost with the power.
void group_locked() {
    Camp p(208);
    CHECK(p.b.post("/api/lock") == 200);
    CHECK(p.b.command("/group leave").find("Сначала разблокируйте PIN") != std::string::npos);
    CHECK(p.a.post("/api/lock") == 200);
    CHECK(p.a.command("/group invite Ева").find("Сначала разблокируйте PIN") != std::string::npos);
    CHECK(group_action(p.d, "leave") == 200);
    p.w.run(20000);
    CHECK(tell_group(p.w, p.c, "Ира ушла").status == "tx_part");
    for (const char* name : p.names) CHECK_TEXT(!p.a.screen_has(name) && !p.b.screen_has(name), name);
    CHECK(p.a.post("/api/pin", "pin=1234") == 200);
    CHECK(p.w.until([&] { return p.a.state()["group"]["members"].items.size() == 3; }, 20000));
    CHECK(p.b.post("/api/pin", "pin=1234") == 200);
    CHECK(p.w.until([&] { return p.settled(); }, 700000));

    CHECK(p.a.post("/api/lock") == 200 && group_action(p.c, "leave") == 200);
    p.w.run(20000);
    tell_group(p.w, p.b, "и Аня");
    restart(p.a); // the power was gone before the PIN
    CHECK_TEXT(p.a.state()["group"]["name"].text == "Поход", "the group of the creator is lost");
    CHECK(heard_from(p.a, "и Аня", "Фёдор") == 0 && tell_group(p.w, p.a, "я вернулся").got >= 1);
}

// The invitation goes to the radio whose digits have been compared, never to the one before it.
void group_invite_while_pairing() {
    World w(211);
    Radio a(w, 1, 1), b(w, 2, 2), c(w, 2, 3);
    for (Radio* r : {&a, &b, &c}) set_up(*r);
    pair(w, a, b);
    CHECK(group_action(a, "create", "Поход", "Лев") == 200);
    CHECK(a.post("/api/pair", "mode=radio") == 200 && c.post("/api/pair", "mode=radio") == 200);
    CHECK(w.until([&] { return a.state()["waiting_sas"].yes && c.state()["waiting_sas"].yes; }, 60000));
    CHECK(group_action(a, "invite", "Аня") == 409);
    w.run(10000);
    CHECK(b.state()["invite"].text.empty() && a.state()["group"]["members"].items.size() == 1);
}

// The packets of the group come between the repeats of a text for the pair: its new way is still found.
void group_beside_the_pair() {
    Camp p(210, true);
    p.c.power_off();
    CHECK(group_action(p.a, "remove", "1") == 200); // Anya is asked again and again
    p.w.run(2000);
    p.d.number.clear();
    restart(p.d); // the radio of the pair has got another address
    CHECK(linked(p.d) && deliver(p.w, p.a, "после перезагрузки") == "tx_ack");

    // In the callsign mode nothing encrypted goes out with full power.
    CHECK(p.a.post("/api/send", "group=1&msg=тайно") == 202);
    CHECK(p.a.post("/api/radio", "callsign=R1ABC") == 409 && p.a.post("/api/radio", "range=far") == 409);
    CHECK(p.w.until([&] { return verdict(p.a, "тайно").status != "tx_wait"; }, 60000));
    CHECK(p.a.post("/api/radio", "callsign=R1ABC") == 200);
}

// The screen on the back: everybody can see it, so behind the PIN there is nothing about the texts.
void screen_on_the_back() {
    Pair p(77);
    p.w.run(6000);
    const auto shows = [](Radio& r, int queue, int unread) { return r.rear()[1] == queue && r.rear()[2] == unread; };
    CHECK(shows(p.a, 0, 0) && p.a.rear()[0] == 255); // from USB
    p.a.battery_pin_mv = p.b.battery_pin_mv = 1950;
    p.w.run(30000);
    CHECK_TEXT(p.a.rear()[0] > 40 && p.a.rear()[0] <= 100, std::to_string(p.a.rear()[0]));
    p.b.power_off();
    CHECK(p.a.post("/api/send", "msg=ждёт") == 202);
    p.w.run(1500);
    CHECK(shows(p.a, 1, 0));
    restart(p.b);
    CHECK(p.w.until([&] { return linked(p.b); }, 60000));
    CHECK(p.w.until([&] { return p.a.status_of("ждёт") != "tx_wait"; }, 60000));
    for (int k = 0; k < 3; ++k) CHECK(deliver(p.w, p.a, "новое " + std::to_string(k)) == "tx_ack");
    p.w.run(1500);
    CHECK_TEXT(shows(p.b, 0, 3) && shows(p.a, 0, 0), std::to_string(p.b.rear()[2]));
    CHECK(p.b.post("/api/lock") == 200);
    CHECK(deliver(p.w, p.a, "под замком") == "tx_ack");
    p.w.run(1500);
    CHECK(shows(p.b, 255, 255) && p.b.rear()[0] <= 100);
    CHECK(p.b.post("/api/pin", "pin=9876") == 200); // the duress PIN: nothing tells that there was something
    p.w.run(1500);
    CHECK(shows(p.b, 0, 0));
    CHECK(p.a.state()["msgs"].items.size() > 3 && deliver(p.w, p.a, "дальше") == "tx_fail");
    p.a.power_off();
    p.w.run(20000);
    CHECK(p.a.rear()[0] == 255 && shows(p.a, 255, 255));
}

// The Android app from the card, before any PIN. A file that somebody has changed never arrives whole.
void app_from_the_radio() {
    std::vector<uint8_t> app(20000);
    for (size_t k = 0; k < app.size(); ++k) app[k] = static_cast<uint8_t>('0' + k % 10);
    const auto radio = [&](World& w, const std::vector<uint8_t>& file) {
        auto r = std::make_unique<Radio>(w, 1, 1);
        r->card = dictionary();
        if (!file.empty()) r->card_files["CYBERLNK.APK"] = file;
        r->power_on();
        r->command("/wifi");
        return r;
    };
    {
        World w(301);
        const auto r = radio(w, app);
        CHECK(r->state()["app"].number == 20000);
        const auto got = r->http("GET", "/app.apk");
        const size_t body = got.raw.find("\r\n\r\n") + 4;
        CHECK_TEXT(got.raw.find("HTTP/1.1 200 OK") == 0 && got.raw.find("Content-Length: 20000\r\n") < body, got.raw.substr(0, 200));
        CHECK(got.raw.size() - body == app.size() && std::equal(app.begin(), app.end(), got.raw.begin() + static_cast<long>(body)));
        CHECK(r->http("GET", "/app.apk").raw == got.raw); // and once more
        CHECK(r->post("/api/provision", "pin1=1234&pin2=9876") == 200);
        r->card.clear(); // taken out
        CHECK(r->http("GET", "/app.apk").raw.empty());
    }
    for (const size_t at : {size_t{0}, size_t{9000}, size_t{19999}}) {
        World w(302);
        auto changed = app;
        changed[at] ^= 1;
        const auto r = radio(w, changed);
        const auto got = r->http("GET", "/app.apk");
        CHECK(got.raw.size() - got.raw.find("\r\n\r\n") - 4 < app.size());
    }
    for (const bool none : {true, false}) {
        World w(303);
        const auto r = radio(w, none ? std::vector<uint8_t>() : std::vector<uint8_t>(app.begin(), app.end() - 1));
        CHECK(r->state()["app"].type == Json::Null && r->http("GET", "/app.apk").status == 404);
    }
}

// Two words that share a place in the table. The radio that has the older one refers to it, the other
// one cannot be sure which is meant: it asks again, and the text is still exact.
void doubtful_word_is_asked_again() {
    std::string first, second;
    std::map<uint8_t, std::string> places;
    for (unsigned i = 1; second.empty(); ++i) {
        std::string w = "слово";
        for (unsigned k = i; k; k /= 16) (w += static_cast<char>(0xD0)) += static_cast<char>(0xB0 + k % 16);
        const auto found = places.emplace(chat::WordContext::place(chat::WordContext::to_bytes(w)), w);
        if (!found.second) first = found.first->second, second = w;
    }
    for (int lost_requests : {0, 1}) {
        Pair p(42);
        CHECK(deliver(p.w, p.a, first) == "tx_ack");
        p.w.lose = [&](const Packet& x) { return x.from == &p.a; };
        CHECK(deliver(p.w, p.a, second) == "tx_fail" && p.b.count_of(second, "rx") == 0);
        Counter requests, texts;
        const int &asked = requests.last, &sent = texts.last;
        p.w.lose = [&](const Packet& x) { return x.from == &p.a && x.kind() == 0xE1 && requests.count(x) <= lost_requests; };
        p.w.overhear = [&](const Packet& x) { if (x.from == &p.b && x.kind() == 0xE1) texts.count(x); };
        CHECK(deliver(p.w, p.b, first) == "tx_ack" && p.a.count_of(first, "rx") == 1);
        CHECK_TEXT(asked == lost_requests + 1 && sent == lost_requests + 2, std::to_string(asked) + "/" + std::to_string(sent));
        CHECK(deliver(p.w, p.a, second) == "tx_ack" && deliver(p.w, p.b, second) == "tx_ack");
        CHECK(p.a.count_of(second, "rx") == 1);
    }
}

// Another pair meets nearby and a stranger repeats everything it heard.
void strangers_on_air() {
    Pair p(6);
    CHECK(deliver(p.w, p.a, "first") == "tx_ack");
    std::set<std::vector<uint8_t>> sent;
    std::vector<Packet> heard;
    bool repeated = false;
    p.w.overhear = [&](const Packet& x) {
        if (x.kind() == 0xE1 || x.kind() == 0xE2) {
            // The counter is in the clear: the same one twice with another text means a reused key.
            const std::vector<uint8_t> id{static_cast<uint8_t>(x.data[0] & 64), x.data[15], x.data[16], x.data[17], x.data[18]};
            const std::vector<uint8_t> body(x.data.begin() + 19, x.data.end() - 2); // the CRC covers the hops
            static std::map<std::vector<uint8_t>, std::vector<uint8_t>> bodies;
            const auto it = bodies.emplace(id, body).first;
            if (x.from && it->second != body) repeated = true;
        }
        if (x.from) heard.push_back(x);
    };
    {
        Radio c(p.w, 1), d(p.w, 2);
        set_up(c);
        set_up(d);
        pair(p.w, c, d);
        CHECK(deliver(p.w, c, "other") == "tx_ack");
        CHECK(p.a.count_of("other", "rx") == 0 && p.b.count_of("other", "rx") == 0);
        CHECK(deliver(p.w, p.a, "second") == "tx_ack" && deliver(p.w, p.b, "third") == "tx_ack");
    }
    const auto old = heard;
    for (const auto& x : old) {
        p.w.transmit(nullptr, x.sf, x.freq_hz, x.data, p.w.now);
        p.w.run(700);
    }
    CHECK_TEXT(!p.a.screen_has("ТРЕВОГА") && !p.b.screen_has("ТРЕВОГА"), p.a.shown + " / " + p.b.shown);
    CHECK(deliver(p.w, p.a, "fourth") == "tx_ack" && deliver(p.w, p.b, "fifth") == "tx_ack");
    CHECK(!repeated);
    for (const char* text : {"second", "fourth"}) CHECK(p.b.count_of(text, "rx") == 1);
}

void nothing_readable_on_air() {
    World w(9);
    std::string air;
    w.overhear = [&](const Packet& x) { air.append(x.data.begin(), x.data.end()); };
    Radio a(w, 1), b(w, 2);
    set_up(a);
    set_up(b);
    pair(w, a, b);
    CHECK(deliver(w, a, "attack-at-dawn") == "tx_ack");
    for (const char* secret : {"attack", "1234", "9876"}) CHECK(air.find(secret) == std::string::npos);
    CHECK(air.find(a.pass) == std::string::npos);
}

// ---------------------------------------------------------------- reboot and range
void reboot_without_new_pairing() {
    Pair p(10);
    CHECK(deliver(p.w, p.a, "before") == "tx_ack");
    const std::string friend_key = p.a.state()["peer_fp"].text;
    for (int round = 0; round < 3; ++round) {
        Radio& r = round % 2 ? p.a : p.b;
        enter_again(r);
        CHECK(r.state()["msgs"].items.empty());
        CHECK_TEXT(p.w.until([&] { return linked(p.a) && linked(p.b); }, 60000), p.a.shown + " / " + p.b.shown);
        CHECK(p.w.until([&] { return deliver(p.w, p.a, "r" + std::to_string(round)) == "tx_ack"; }, 60000));
        CHECK(p.a.state()["peer_fp"].text == friend_key);
    }
    enter_again(p.a); // both at once
    enter_again(p.b);
    CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 90000));
    CHECK(deliver(p.w, p.b, "after") == "tx_ack");
    // Others know a radio without a number by an address that is new after every start and does not change in between.
    World w(171);
    Radio a(w, 1), b(w, 2);
    a.number.clear();
    set_up(a);
    set_up(b);
    std::set<int> numbers, before;
    w.overhear = [&](const Packet& x) {
        if (x.from == &a && x.kind() != 0xEC && !x.hops()) numbers.insert(x.data[3] | x.data[4] << 8);
    };
    pair(w, a, b);
    CHECK(deliver(w, a, "one") == "tx_ack" && numbers.size() == 1);
    before.swap(numbers);
    enter_again(a);
    CHECK(w.until([&] { return linked(a); }, 60000));
    w.run(10000);
    CHECK(deliver(w, a, "two") == "tx_ack" && numbers.size() == 1 && numbers != before);
}

void range_is_agreed() {
    Pair p(11);
    CHECK(p.a.post("/api/radio", "range=far") == 200);
    CHECK(p.a.state()["range_state"].text == "asking");
    CHECK(p.w.until([&] { return p.a.state()["range"].text == "far" && p.b.state()["range"].text == "far"; }, 30000));
    p.w.run(30000);
    CHECK(p.a.chip.sf == 9 && p.b.chip.sf == 9 && p.a.state()["range_state"].text == "ok");
    p.w.hear7 = false; // now only the slow mode reaches
    CHECK(deliver(p.w, p.a, "far") == "tx_ack" && deliver(p.w, p.b, "far2") == "tx_ack");
    CHECK(p.a.post("/api/radio", "range=near") == 200); // does not work from here: both come back
    p.w.run(40000);
    CHECK(p.a.state()["range"].text == "far" && p.b.state()["range"].text == "far");
    CHECK(p.a.state()["range_state"].text == "failed" && deliver(p.w, p.b, "still") == "tx_ack");
    p.w.hear7 = true;
    CHECK(p.b.post("/api/radio", "range=near") == 200);
    p.w.run(40000);
    CHECK(p.a.chip.sf == 7 && p.b.chip.sf == 7 && deliver(p.w, p.a, "near") == "tx_ack");
}

void range_after_reboot() {
    Pair p(12);
    CHECK(p.a.post("/api/radio", "range=far") == 200);
    p.w.run(60000);
    CHECK(p.a.chip.sf == 9 && p.b.chip.sf == 9);
    enter_again(p.b);
    CHECK(p.b.chip.sf == 9 || p.b.state()["range"].text == "near");
    p.w.run(32 * 60000); // the documented limit is 31 minutes
    CHECK(p.a.state()["range"].text == "near" && p.a.chip.sf == 7 && p.b.chip.sf == 7);
    p.b.post("/api/pair", "mode=resume");
    p.w.run(3000); // the new keys replace the old ones, a message sent meanwhile would fail
    CHECK(p.w.until([&] { return linked(p.b); }, 60000));
    CHECK(deliver(p.w, p.b, "together") == "tx_ack");
}

void half_an_hour_out_of_range() {
    Pair p(13);
    CHECK(p.a.post("/api/radio", "range=far") == 200);
    p.w.run(60000);
    p.w.hear7 = p.w.hear9 = false;
    p.w.run(20 * 60000);
    CHECK(p.a.chip.sf == 9 && p.b.chip.sf == 9); // a hill must not end the agreement
    p.w.hear7 = p.w.hear9 = true;
    CHECK(deliver(p.w, p.a, "hill") == "tx_ack");
}

void last_heard() {
    Pair p(14);
    CHECK(deliver(p.w, p.a, "x") == "tx_ack");
    const double at_first = p.a.state()["last_rx_s"].number;
    p.w.hear7 = false;
    p.w.run(120000);
    CHECK(at_first < 15 && p.a.state()["last_rx_s"].number >= 119);
    p.w.transmit(nullptr, 7, p.a.chip.freq_hz, {0xC0, 0xF0, 0, 0, 0, 0, 0, 0, 0, 9, 0, 0xE1, 0, 0}, p.w.now); // a stranger
    p.w.run(2000);
    CHECK(p.a.state()["last_rx_s"].number >= 120);
}

// ---------------------------------------------------------------- mesh
// Radios stand in a line and hear only their neighbours: 1 - 3 - 4 - 5 - 2.
int in_a_line(int from, int to, int relays) {
    const auto at = [&](int place) { return place == 1 ? 0 : place == 2 ? relays + 1 : place - 2; };
    return std::abs(at(from) - at(to)) == 1 ? 2 : -99;
}

// Two radios that never hear each other pair, talk, restart and call for help through bare pods with power.
void mesh_line() {
    for (int relays : {1, 2, 5, 10, 15}) {
        World w(100 + static_cast<uint32_t>(relays));
        w.link = [=](int from, int to) { return in_a_line(from, to, relays); };
        Radio a(w, 1), b(w, 2);
        std::deque<Radio> stations;
        for (int k = 0; k < relays; ++k) {
            stations.emplace_back(w, 1, 3 + k);
            stations.back().pod_on();
        }
        set_up(a);
        set_up(b);
        if (relays > 10) {
            for (Radio* r : {&a, &b}) CHECK(r->post("/api/radio", "hops=15") == 200 && r->state()["hop_limit"].number == 15);
        }
        pair(w, a, b);
        const double helped = a.state()["relayed"].number;
        const std::string first = "Группа вышла к реке", second = "Принял, ждём у моста";
        unsigned to_all = 0, named = 0;
        w.overhear = [&](const Packet& p) { if (p.kind() == 0xE1 || p.kind() == 0xE2) ++(p.data[7] | p.data[8] ? named : to_all); };
        CHECK(deliver(w, a, first) == "tx_ack");
        CHECK(a.state()["hops"].number == relays && b.state()["hops"].number == relays); // known from the answer at once
        CHECK(deliver(w, b, second) == "tx_ack" && b.count_of(first, "rx") == 1 && a.count_of(second, "rx") == 1);
        CHECK(a.state()["hops"].number == relays && b.state()["hops"].number == relays);
        CHECK_TEXT(a.screen_has("ч/з " + std::to_string(relays)), a.shown);
        CHECK(a.command("/status").find("Hops=" + std::to_string(relays)) != std::string::npos);
        CHECK(a.state()["relayed"].number == helped); // the two ends only talk
        to_all = named = 0;
        CHECK(deliver(w, a, "the way is known") == "tx_ack" && to_all == 0);
        CHECK_TEXT(named == 2U * static_cast<unsigned>(relays + 1), std::to_string(named)); // each pod once there and once back
        if (relays > 2) { // a pod in the middle was replaced
            stations[1].pod_off();
            CHECK(deliver(w, b, "gone", 200000) == "tx_fail");
            stations[1].pod_on();
            CHECK(deliver(w, b, "new pod", 200000) == "tx_ack");
        }
        w.overhear = nullptr;
        const std::string longest(200, 'x');
        CHECK(deliver(w, a, longest) == "tx_ack" && b.count_of(longest, "rx") == 1);
        enter_again(a);
        CHECK(w.until([&] { return linked(a); }, 120000));
        w.run(10000);
        // Over many radios the new keys and the first text may meet on the way: a person sends it once more.
        CHECK(w.until([&] { return deliver(w, a, "again") == "tx_ack"; }, 60000) && deliver(w, b, "yes") == "tx_ack");
        CHECK(a.post("/api/sos", "active=1&msg=HELP") == 200);
        CHECK(w.until([&] { return b.count_of("HELP", "sos") == 1; }, 40000));
        CHECK(a.post("/api/sos", "active=0") == 200);
    }
}

// How far a packet may go is a setting: ten radios on the way at first, from one to fifteen by choice.
void mesh_limit() {
    const auto meet = [](int relays, const char* setting, int64_t wait_ms) {
        World w(160 + static_cast<uint32_t>(relays));
        w.link = [=](int from, int to) { return in_a_line(from, to, relays); };
        Radio a(w, 1), b(w, 2);
        std::deque<Radio> stations;
        for (int k = 0; k < relays; ++k) {
            stations.emplace_back(w, 1, 3 + k);
            stations.back().pod_on();
        }
        for (Radio* r : {&a, &b}) {
            set_up(*r);
            CHECK(r->state()["hop_limit"].number == 10);
            if (*setting) CHECK(r->post("/api/radio", std::string("hops=") + setting) == 200);
        }
        a.post("/api/pair", "mode=radio");
        b.post("/api/pair", "mode=radio");
        return w.until([&] { return a.state()["waiting_sas"].yes && b.state()["waiting_sas"].yes; }, wait_ms);
    };
    CHECK(meet(2, "2", 40000) && !meet(2, "1", 40000));
    CHECK(!meet(11, "", 60000) && meet(11, "11", 60000) && !meet(16, "15", 60000));

    World w(170);
    Radio a(w, 1);
    set_up(a);
    const std::string ssid = a.ssid;
    for (const char* bad : {"0", "16", "99", "x", ""}) CHECK_TEXT(a.post("/api/radio", std::string("hops=") + bad) == 409, bad);
    CHECK(a.post("/api/radio", "hops=5&relay=on") != 200 && a.state()["hop_limit"].number == 10);
    CHECK(a.command("/mesh 3").find("до 3") != std::string::npos && a.command("/mesh 20").find("от 1 до 15") != std::string::npos);
    enter_again(a);
    CHECK(a.state()["hop_limit"].number == 3);
    CHECK(a.command("/mesh off").find("не пересылает") != std::string::npos);
    enter_again(a);
    w.run(1000);
    CHECK(a.state()["hop_limit"].number == 3 && !a.state()["relay"].yes && a.ssid == ssid); // all of it is kept
    CHECK(a.command("/status").find("of 3") != std::string::npos);
}

// The radio in the middle belongs to other people: it helps, shows nothing and may refuse.
void mesh_strangers_help() {
    World w(110);
    bool hill = false;
    w.link = [&](int from, int to) { return hill && std::min(from, to) == 1 && std::max(from, to) == 2 ? -99 : 5; };
    Radio a(w, 1), b(w, 2), c(w, 1, 3);
    for (Radio* r : {&a, &b, &c}) set_up(*r);
    pair(w, a, b);
    CHECK(deliver(w, a, "direct") == "tx_ack" && a.state()["hops"].number == 0);
    hill = true;
    CHECK(deliver(w, a, "secret") == "tx_ack" && a.state()["hops"].number == 1); // the answer has shown it at once
    CHECK(deliver(w, b, "answer") == "tx_ack");
    CHECK(a.state()["hops"].number == 1 && b.count_of("secret", "rx") == 1);
    w.run(6000); // the pod reports its counter every five seconds
    CHECK(c.state()["relayed"].number >= 4 && c.state()["msgs"].items.empty() && !c.screen_has("secret"));
    CHECK(c.post("/api/lock") == 200 && deliver(w, a, "locked") == "tx_ack"); // a locked radio helps too

    CHECK(c.post("/api/pin", "pin=1234") == 200 && c.post("/api/radio", "relay=off") == 200);
    w.run(1000);
    CHECK(!c.state()["relay"].yes && deliver(w, a, "nobody") == "tx_fail");
    c.pod_off();
    c.pod_on();
    w.run(8000);
    CHECK(!c.state()["relay"].yes); // a restarted pod is told again
    enter_again(c);
    w.run(8000);
    CHECK(!c.state()["relay"].yes); // and so is the radio
    CHECK(c.command("/mesh on").find("пересылает") != std::string::npos);
    w.run(1000);
    CHECK(c.state()["relay"].yes && deliver(w, a, "back") == "tx_ack");
    for (const char* body : {"relay=1", "relay=", "relay=on&range=far", "relay=on&x=1"}) {
        CHECK_TEXT(c.post("/api/radio", body) != 200, body);
    }
}

// A radio that has finished its own pairing helps another pair to meet: they hear only this one.
void mesh_helps_to_pair() {
    World w(115);
    w.link = [](int from, int to) { return std::min(from, to) == 1 ? 3 : -99; };
    Radio a(w, 1), b(w, 2), c(w, 1, 3), d(w, 2, 4);
    for (Radio* r : {&a, &b, &c, &d}) set_up(*r);
    pair(w, a, b);
    pair(w, c, d);
    CHECK(deliver(w, c, "over your radio") == "tx_ack" && c.state()["hops"].number == 1);
    CHECK(deliver(w, a, "still ours") == "tx_ack" && a.state()["msgs"].items.size() == 1);
}

// Everybody hears everybody: neighbours must not slow down two radios that need no help.
void mesh_crowd() {
    World w(120);
    Radio a(w, 1), b(w, 2);
    set_up(a);
    set_up(b);
    pair(w, a, b);
    std::deque<Radio> crowd;
    for (int k = 0; k < 5; ++k) {
        crowd.emplace_back(w, 1, 3 + k);
        crowd.back().pod_on();
    }
    w.run(1000);
    unsigned own = 0, copies = 0;
    w.overhear = [&](const Packet& p) { if (p.kind() != 0xEC) ++(p.hops() ? copies : own); };
    const int64_t start = w.now;
    for (int k = 0; k < 20; ++k) {
        const std::string text = "Сообщение номер " + std::to_string(k);
        CHECK(deliver(w, k % 2 ? a : b, text) == "tx_ack" && (k % 2 ? b : a).count_of(text, "rx") == 1);
        w.run(2000); // people type
    }
    std::printf("  20 texts among 5 others: %.0f s with pauses, %u own packets, %u copies\n", static_cast<double>(w.now - start) / 1e6, own, copies);
    CHECK(own <= 44 && copies < 5); // the ways are known, nobody interferes
}

// Six radios on uneven ground, every seventh packet lost: nothing is shown twice or falsely.
void mesh_ground() {
    unsigned sent = 0, came = 0;
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        World w(130 + seed);
        // 1 and 2 stand at the ends, two ways of two radios lead between them, and the ways hear each other badly.
        const auto spot = [](int place) { return place == 1 ? std::pair(0, 0) : place == 2 ? std::pair(3, 0)
                                                 : std::pair(1 + (place - 3) % 2, (place - 3) / 2 ? 1 : -1); };
        w.link = [=](int from, int to) {
            const auto p = spot(from), q = spot(to);
            const int far = std::abs(p.first - q.first) * 2 + std::abs(p.second - q.second);
            return far <= 3 ? 8 - 5 * far : -99;
        };
        Radio a(w, 1), b(w, 2);
        std::deque<Radio> way;
        for (int k = 0; k < 4; ++k) {
            way.emplace_back(w, 1, 3 + k);
            way.back().pod_on();
        }
        set_up(a);
        set_up(b);
        pair(w, a, b);
        w.loss = 15;
        for (int k = 0; k < 15; ++k) {
            const std::string text = "ground " + std::to_string(k);
            Radio &from = k % 2 ? a : b, &to = k % 2 ? b : a;
            const bool delivered = deliver(w, from, text) == "tx_ack";
            CHECK(to.count_of(text, "rx") <= 1 && (!delivered || to.count_of(text, "rx") == 1));
            ++sent;
            came += delivered;
        }
    }
    std::printf("  two hops, 15 %% of packets lost: %u of %u delivered\n", came, sent);
    CHECK(came * 100 >= sent * 90);
}

// Twelve complete radios stand in a field, four in a row, and hear only those beside them. The friends stand
// in opposite corners, everybody writes at the same time, then the power fails for all of them.
void mesh_many() {
    World w(150);
    w.link = [](int from, int to) {
        const int dx = std::abs((from - 1) % 4 - (to - 1) % 4), dy = std::abs((from - 1) / 4 - (to - 1) / 4);
        return dx + dy == 1 ? 4 : dx + dy == 2 ? -6 : -99;
    };
    std::deque<Radio> field;
    for (int place = 1; place <= 12; ++place) field.emplace_back(w, place <= 6 ? 1 : 2, place);
    const auto friend_of = [&](size_t k) -> Radio& { return field[11 - k]; };
    for (auto& r : field) set_up(r);
    for (size_t k = 0; k < 6; ++k) pair(w, field[k], friend_of(k));
    for (const int64_t apart_ms : {0, 2500}) { // everybody in the same moment, then one after another
        unsigned sent = 0, came = 0;
        for (int round = 0; round < 3; ++round) {
            const auto text = [&](size_t k) {
                return std::to_string(apart_ms) + " round " + std::to_string(round) + " from " + std::to_string(k);
            };
            for (size_t k = 0; k < 12; ++k) {
                CHECK(field[k].post("/api/send", "msg=" + text(k)) == 202);
                w.run(apart_ms);
            }
            CHECK(w.until([&] {
                for (size_t k = 0; k < 12; ++k) if (field[k].status_of(text(k)) == "tx_wait") return false;
                return true;
            }, 90000));
            for (size_t k = 0; k < 12; ++k) {
                const bool delivered = field[k].status_of(text(k)) == "tx_ack";
                const int shown = friend_of(k).count_of(text(k), "rx");
                CHECK(shown <= 1 && (!delivered || shown == 1));
                ++sent;
                came += delivered;
            }
            w.run(5000);
        }
        std::printf("  12 radios, one writes every %.1f s: %u of %u delivered\n", static_cast<double>(apart_ms) / 1000, came, sent);
        CHECK(came * 100 >= sent * (apart_ms ? 95 : 65));
    }
    for (auto& r : field) enter_again(r);
    CHECK(w.until([&] {
        for (auto& r : field) if (!linked(r)) return false;
        return true;
    }, 120000));
    w.run(20000); // the end of the key exchange replaces the keys once more
    for (size_t k = 0; k < 12; ++k) CHECK(deliver(w, field[k], "after the start") == "tx_ack");
}

// A relay at the usual speed cannot follow two radios to the slow one: they notice it and come back.
void mesh_and_range() {
    World w(140);
    w.link = [](int from, int to) { return in_a_line(from, to, 1); };
    Radio a(w, 1), b(w, 2), c(w, 1, 3);
    c.pod_on();
    set_up(a);
    set_up(b);
    pair(w, a, b);
    CHECK(a.post("/api/radio", "range=far") == 200);
    w.run(40000);
    CHECK(a.state()["range"].text == "near" && b.state()["range"].text == "near");
    CHECK(deliver(w, a, "still here") == "tx_ack");
}

// ---------------------------------------------------------------- SOS
void sos_without_pairing() {
    World w(15);
    Radio a(w, 1), b(w, 2), c(w, 2);
    set_up(a);
    b.power_on(); // not even set up
    set_up(c);
    c.post("/api/lock");
    int near = 0, far = 0;
    w.overhear = [&](const Packet& x) {
        if (x.kind() == 0xE7 && !x.hops()) ++(x.sf == 7 ? near : far);
    };
    CHECK(a.post("/api/sos", "active=1&msg=SOS help") == 200);
    w.run(95000);
    CHECK_TEXT(near == 4 && far == 4, std::to_string(near) + "/" + std::to_string(far));
    CHECK(a.state()["sos"].yes && a.state()["sos_sent"].number == 4);
    CHECK(b.screen_has("SOS help") && c.screen_has("SOS help") && b.light);
    CHECK(a.count_of("SOS help", "tx_ack") == 0 && a.count_of("SOS help", "sos_tx") == 4);
    a.post("/api/lock"); // the phone may be gone, the radio goes on
    a.power_off();
    a.power_on();
    near = 0;
    w.run(60000);
    CHECK(near == 0); // a reboot ends it, as the manual says
}

void sos_from_the_knob() {
    World w(16);
    Radio a(w, 1), b(w, 2);
    a.power_on();
    b.power_on();
    a.press(&EspBoard::ok, 1200);
    CHECK(a.screen_has("Включить маяк?"));
    w.run(35000);
    CHECK(!b.screen_has("Отправитель не проверен"));
    a.press(&EspBoard::ok, 1200);
    a.press(&EspBoard::ok, 1200);
    w.run(8000);
    CHECK(b.screen_has("Отправитель не проверен"));
    CHECK(b.beeps > 0 && b.buzzes > 0);
    a.press(&EspBoard::ok, 1200); // one press stops it
    int sent = 0;
    w.overhear = [&](const Packet& x) { sent += x.kind() == 0xE7; };
    w.run(65000);
    CHECK(sent == 0);
}

void sos_does_not_break_the_chat() {
    Pair p(17);
    CHECK(p.a.post("/api/radio", "range=far") == 200);
    p.w.run(60000);
    CHECK(p.a.post("/api/sos", "active=1&msg=") == 200);
    for (int i = 0; i < 10; ++i) {
        const std::string text = "during" + std::to_string(i);
        CHECK_TEXT(deliver(p.w, i % 2 ? p.a : p.b, text) == "tx_ack", text);
        p.w.run(7000);
    }
    CHECK(p.a.chip.sf == 9 && p.b.chip.sf == 9 && p.b.count_of("SOS", "sos") >= 2);
    CHECK(p.a.post("/api/sos", "active=1") == 409 && p.a.post("/api/sos", "active=0") == 200);
}

void sos_needs_a_working_pod() {
    World w(18);
    Radio a(w, 1);
    a.chip.broken = true;
    set_up(a);
    w.run(3000);
    CHECK(a.post("/api/sos", "active=1&msg=x") == 409 && !a.state()["sos"].yes && !a.state()["pod_ok"].yes);
    a.chip.broken = false; // the pod tries again every 5 s
    CHECK(w.until([&] { return a.state()["pod_ok"].yes; }, 15000));
    CHECK(a.post("/api/sos", "active=1&msg=x") == 200);
    a.pod_off();
    w.run(25000);
    CHECK(!a.state()["pod_ok"].yes && a.screen_has("Радиомодуль не отвечает"));
}

// ---------------------------------------------------------------- owner and phone
void wrong_codes() {
    World w(19);
    Radio a(w, 1);
    set_up(a);
    a.cookie.clear(); // another phone; the radio itself is open
    CHECK(a.state()["vault"].text == "Locked");
    CHECK(a.post("/api/pin", "pin=0000") == 403 && a.state()["vault"].text == "Locked");
    CHECK(a.post("/api/provision", "pin1=5555&pin2=6666") == 400);
    CHECK(a.post("/api/pin", "pin=1234") == 200 && a.state()["vault"].text == "Armed");
    for (int i = 0; i < 4; ++i) {
        a.power_on(); // cutting the power does not give new attempts
        a.command("/wifi");
        CHECK(a.post("/api/pin", "pin=0000") == 403);
    }
    CHECK(a.post("/api/pin", "pin=0000") == 403);
    CHECK(a.state()["vault"].text == "Zeroized");
    a.power_on();
    a.command("/wifi");
    CHECK(a.post("/api/pin", "pin=1234") == 403 && a.state()["vault"].text == "Uninitialized");
}

void codes_are_four_digits() {
    World w(20);
    Radio a(w, 1);
    a.power_on();
    a.command("/wifi");
    for (const char* bad : {"pin1=123456&pin2=9876", "pin1=1234&pin2=98765", "pin1=123&pin2=9876", "pin1=12a4&pin2=9876",
                            "pin1=1234&pin2=1234", "pin1=&pin2=", ""}) {
        CHECK_TEXT(a.post("/api/provision", bad) == 400 && a.state()["vault"].text == "Uninitialized", bad);
    }
    a.enter_pin("1234");
    a.enter_pin("9876");
    CHECK(a.nvs.count("sm_vault/blob") == 1);
    a.power_on();
    a.enter_pin("1234"); // what was set can be typed with the knob
    CHECK(a.screen_has("Нет пары"));
}

// The screen, the console and a phone without the code show no texts of a locked radio.
void lock_hides_the_chat() {
    Pair p(21);
    CHECK(deliver(p.w, p.a, "secret-one") == "tx_ack" && deliver(p.w, p.b, "secret-two") == "tx_ack");
    CHECK(p.a.screen_has("secret-one") && p.a.screen_has("secret-two"));
    CHECK(p.a.post("/api/lock") == 200);
    p.w.run(1000);
    CHECK(!p.a.screen_has("secret"));
    const size_t console = p.a.console.size();
    CHECK(deliver(p.w, p.b, "secret-three") == "tx_ack"); // still received
    CHECK(!p.a.screen_has("secret") && p.a.console.find("secret", console) == std::string::npos);
    const auto body = p.a.http("GET", "/api/state").body;
    CHECK_TEXT(body.find("secret") == std::string::npos && Json::parse(body)["vault"].text == "Locked", body);
    CHECK(p.a.post("/api/send", "msg=x") == 403);
    CHECK(p.a.post("/api/pin", "pin=1234") == 200 && p.a.count_of("secret-three", "rx") == 1);
}

void erase_leaves_nothing() {
    for (const char* way : {"web", "console", "codes"}) {
        Pair p(22);
        CHECK(deliver(p.w, p.b, "secret-text") == "tx_ack" && p.a.screen_has("secret-text"));
        const auto before = p.a.nvs;
        if (way[0] == 'w') CHECK(p.a.post("/api/zeroize", "confirm=ZEROIZE") == 202);
        if (way[0] == 'c' && way[2] == 'n') p.a.command("/panic");
        for (int i = 0; way[2] == 'd' && i < 5; ++i) p.a.command("/pin 0000");
        p.w.run(3000);
        CHECK_TEXT(!p.a.screen_has("secret"), way); // also on the screen of the radio
        CHECK(p.a.screen_has("Ключи стёрты") && !p.a.ap && p.a.light && p.a.beeps > 0);
        CHECK(p.a.nvs.count("sm_peer/key") == 0);
        for (const auto& old : before) {
            if (old.first == "sm_net/cfg" || old.first == "sm_net/name" || old.first == "sm_vault/latch") continue; // no secrets
            const auto it = p.a.nvs.find(old.first);
            CHECK_TEXT(it == p.a.nvs.end() || it->second != old.second, old.first);
        }
        p.a.power_on();
        CHECK(p.a.command("/pin 1234").find("ARMED") == std::string::npos);
    }
    World w(23);
    Radio a(w, 1);
    set_up(a);
    CHECK(a.post("/api/zeroize") == 400 && a.post("/api/zeroize", "confirm=yes") == 400);
    w.run(1000);
    CHECK(a.state()["vault"].text == "Armed");
}

// ---------------------------------------------------------------- people
std::string friend_of(Radio& r) { return r.state()["friend"]["nick"].text; }
int nick(Radio& r, const std::string& name) { return r.post("/api/radio", "nick=" + name); }
int people(Radio& r, const std::string& what, const std::string& number = "") { return r.post("/api/find", "do=" + what + "&no=" + number); }
std::string find(World& w, Radio& r, const std::string& number) {
    CHECK_TEXT(people(r, "find", number) == 200, r.shown);
    w.until([&] { return r.state()["find"]["st"].text != "ask"; }, 60000);
    return r.state()["find"]["st"].text;
}

// The friend sees the nick on the radio and on the phone, also after a new one, lost packets and a restart.
void nick_of_the_friend() {
    for (unsigned loss : {0U, 30U}) {
        Pair p(220 + loss);
        CHECK(p.a.state()["nick"].text.empty() && p.a.state()["friend"].type == Json::Null && p.b.screen_has("Чат"));
        for (const char* bad : {"Лев", "Lev 2", "Lev_2", "Lev%0A", "%D0", "abcdefghijklmnopq"}) CHECK_TEXT(nick(p.a, bad) != 200, bad);
        p.w.loss = loss;
        CHECK(nick(p.a, "Lev") == 200 && p.a.state()["nick"].text == "Lev");
        CHECK_TEXT(p.w.until([&] { return friend_of(p.b) == "Lev"; }, 200000), p.b.shown);
        CHECK(p.b.state()["friend"]["no"].number == 1);
        p.b.press(&EspBoard::ok, 50); // lights the screen
        CHECK_TEXT(p.b.screen_has("Lev"), p.b.shown);
        CHECK(nick(p.b, "ANYAanya01234567") == 200 && p.w.until([&] { return friend_of(p.a) == "ANYAanya01234567"; }, 200000));
        CHECK(nick(p.a, "Lev2") == 200 && p.w.until([&] { return friend_of(p.b) == "Lev2"; }, 200000));
        p.w.loss = 0;
        CHECK(deliver(p.w, p.a, "hello") == "tx_ack" && p.b.count_of("hello", "rx") == 1);
        p.w.run(60000);
        int sent = 0;
        p.w.overhear = [&](const Packet& x) { sent += x.kind() == 0xE1; };
        p.w.run(600000);
        CHECK(sent == 0); // both know everything

        // The names are there before the first packet, but not without the PIN.
        p.a.pod_off();
        p.b.power_on();
        p.b.command("/wifi");
        CHECK(p.b.state()["friend"].type == Json::Null && p.b.state()["nick"].type == Json::Null && !p.b.screen_has("Lev"));
        CHECK(p.b.post("/api/pin", "pin=1234") == 200);
        CHECK(friend_of(p.b) == "Lev2" && p.b.state()["nick"].text == "ANYAanya01234567");
        p.a.pod_on();
        CHECK(p.w.until([&] { return linked(p.a) && linked(p.b); }, 120000));
        CHECK(nick(p.a, "") == 200 && p.w.until([&] { return friend_of(p.b).empty(); }, 100000)); // taken back
    }
    // A name that comes while the radio is locked is kept too.
    Pair p(221);
    CHECK(p.b.post("/api/lock") == 200 && nick(p.a, "Lev") == 200);
    p.w.run(20000);
    CHECK(p.b.post("/api/pin", "pin=1234") == 200 && friend_of(p.b) == "Lev");
    restart(p.b);
    CHECK(friend_of(p.b) == "Lev");
    // Another friend is not called by the old name.
    Radio c(p.w, 1, 3);
    set_up(c);
    CHECK(c.post("/api/pair", "mode=radio") == 200 && p.b.post("/api/pair", "mode=radio") == 200);
    CHECK(p.w.until([&] { return c.state()["waiting_sas"].yes && p.b.state()["waiting_sas"].yes; }, 60000));
    CHECK(c.post("/api/sas", "ok=1") == 200 && p.b.post("/api/sas", "ok=1") == 200);
    CHECK(p.w.until([&] { return linked(c) && friend_of(p.b).empty(); }, 60000));
}

// By its number a radio is found, told who asks, and both compare the code as always.
void find_by_number() {
    World w(222);
    Radio a(w, 1, 1), b(w, 2, 2);
    set_up(a);
    set_up(b);
    for (const char* bad : {"", "0", "1", "10000", "x7", "-2"}) CHECK_TEXT(people(a, "find", bad) == 409, bad); // 1 is its own number
    CHECK(find(w, a, "2") == "none"); // without a nick nobody is found
    CHECK_TEXT(a.screen_has("Не отвечает"), a.shown);
    CHECK(nick(b, "Anya") == 200 && find(w, a, "0002") == "found");
    CHECK(a.state()["find"]["nick"].text == "Anya" && a.state()["find"]["no"].number == 2 && a.screen_has("Anya Рация 0002"));
    CHECK(find(w, a, "3") == "none");
    CHECK(b.post("/api/lock") == 200 && find(w, a, "2") == "none"); // a locked radio does not answer
    CHECK(b.post("/api/pin", "pin=1234") == 200 && find(w, a, "2") == "found");

    CHECK(people(a, "call") == 409); // the other one has to see who it is
    CHECK(nick(a, "Lev") == 200 && people(a, "call") == 200);
    CHECK_TEXT(w.until([&] { return b.state()["call"]["nick"].text == "Lev"; }, 30000), b.shown);
    CHECK_TEXT(b.state()["call"]["no"].number == 1 && b.screen_has("Lev Рация 0001 хочет связаться"), b.shown);
    CHECK(people(b, "decline") == 200 && b.state()["call"].type == Json::Null);
    w.run(60000);
    CHECK(b.state()["call"].type == Json::Null); // "no" is no
    CHECK(w.until([&] { return a.state()["pair"].number == 0; }, 120000) && a.screen_has("не ответила"));
    CHECK(people(b, "accept") == 409);

    Radio c(w, 2, 3); // another one may be accepted
    set_up(c);
    CHECK(nick(c, "Ira") == 200 && find(w, a, "3") == "found" && people(a, "call") == 200);
    CHECK_TEXT(w.until([&] { return c.screen_has("хочет связаться"); }, 30000), c.shown);
    c.press(&EspBoard::ok);
    CHECK_TEXT(w.until([&] { return a.state()["waiting_sas"].yes && c.state()["waiting_sas"].yes; }, 60000), a.shown + " / " + c.shown);
    CHECK(a.state()["sas"].text == c.state()["sas"].text && a.state()["call"].type == Json::Null && b.state()["call"].type == Json::Null);
    CHECK(a.post("/api/sas", "ok=1") == 200 && c.post("/api/sas", "ok=1") == 200);
    CHECK(w.until([&] { return friend_of(a) == "Ira" && friend_of(c) == "Lev"; }, 60000));
    CHECK(deliver(w, a, "привет") == "tx_ack" && c.count_of("привет", "rx") == 1);
}

// The one who is looked for may be several radios away.
void find_far_away() {
    for (int relays : {3, 8}) {
        World w(223 + static_cast<uint32_t>(relays));
        w.link = [](int from, int to) { return std::abs(from - to) == 1 ? 3 : -99; };
        std::vector<std::unique_ptr<Radio>> line;
        for (int k = 0; k <= relays + 1; ++k) line.push_back(std::make_unique<Radio>(w, 1 + k % 2, k + 1));
        for (int k = 1; k <= relays; ++k) line[static_cast<size_t>(k)]->pod_on(); // only power, no ESP32
        Radio &a = *line.front(), &b = *line.back();
        set_up(a);
        set_up(b);
        CHECK(nick(b, "Anya") == 200 && nick(a, "Lev") == 200);
        w.run(5000);
        CHECK_TEXT(find(w, a, std::to_string(relays + 2)) == "found", std::to_string(relays));
        CHECK(a.state()["find"]["hops"].number == relays && people(a, "call") == 200);
        CHECK_TEXT(w.until([&] { return b.state()["call"]["nick"].text == "Lev"; }, 60000), b.shown);
        CHECK(people(b, "accept") == 200);
        CHECK_TEXT(w.until([&] { return a.state()["waiting_sas"].yes && b.state()["waiting_sas"].yes; }, 120000), a.shown + " / " + b.shown);
    }
}

// Everything without a phone: the own nick, the number, the answer.
void people_by_knob() {
    World w(224);
    Radio a(w, 1, 1), b(w, 2, 2);
    set_up(a);
    set_up(b);
    for (Radio* r : {&a, &b}) {
        r->press(&EspBoard::ok, 50);
        CHECK_TEXT(r->turn_to("Мой ник"), r->shown);
        r->press(&EspBoard::ok);
        CHECK_TEXT(r->screen_has("Мой ник") && r->screen_has("0/16"), r->shown);
        r->press(&EspBoard::ok); // "A"
        r->turn(r == &a ? 1 : 2);
        r->press(&EspBoard::ok);
        r->press(&EspBoard::ok, 1500);
        CHECK_TEXT(r->state()["nick"].text == (r == &a ? "AB" : "AC") && r->screen_has("Мой ник " + r->state()["nick"].text), r->shown);
    }
    a.turn(-1);
    CHECK_TEXT(a.screen_has("Найти"), a.shown);
    a.press(&EspBoard::ok);
    CHECK_TEXT(a.screen_has("Номер рации ····"), a.shown);
    a.enter_pin("0002");
    CHECK_TEXT(a.screen_has("Ищу рацию 0002"), a.shown);
    CHECK_TEXT(w.until([&] { return a.screen_has("AC Рация 0002 рядом, напрямую"); }, 30000), a.shown);
    a.press(&EspBoard::ok);
    CHECK_TEXT(w.until([&] { return b.screen_has("AB Рация 0001 хочет связаться"); }, 30000), b.shown);
    b.press(&EspBoard::ok);
    CHECK_TEXT(w.until([&] { return a.screen_has("Коды совпали?") && b.screen_has("Коды совпали?"); }, 60000), a.shown + " / " + b.shown);
    a.press(&EspBoard::ok);
    b.press(&EspBoard::ok);
    CHECK_TEXT(w.until([&] { return a.screen_has("AC") && b.screen_has("AB") && linked(a) && linked(b); }, 60000), a.shown + " / " + b.shown);
    CHECK(a.turn_to("Найти"));
    a.press(&EspBoard::ok);
    a.enter_pin("0009");
    CHECK_TEXT(w.until([&] { return a.screen_has("Не отвечает"); }, 60000), a.shown);
    a.press(&EspBoard::pair);
    CHECK_TEXT(!a.screen_has("Не отвечает"), a.shown);
}

// The search shows nothing after the duress code, and the nick does not stay in the flash.
void people_under_duress() {
    Pair p(225);
    CHECK(nick(p.a, "Lev") == 200 && nick(p.b, "Anya") == 200);
    CHECK(p.w.until([&] { return friend_of(p.a) == "Anya" && friend_of(p.b) == "Lev"; }, 60000));
    p.w.run(30000);
    CHECK(p.a.nvs.count("sm_net/nick") == 1 && p.a.nvs.count("sm_peer/nick") == 1);
    CHECK(p.a.post("/api/pin", "pin=9876") == 200);
    p.w.run(3000);
    CHECK(p.a.nvs.count("sm_net/nick") == 0 && p.a.nvs.count("sm_peer/nick") == 0);
    CHECK(friend_of(p.a) == "Anya" && p.a.state()["nick"].text == "Lev");
    int sent = 0;
    p.w.overhear = [&](const Packet& x) { sent += x.from == &p.a && x.data[3] == 1; }; // not what it sends on for others
    CHECK(find(p.w, p.a, "2") == "none" && nick(p.a, "Lev3") == 200);
    CHECK(find(p.w, p.b, "1") == "none");
    p.w.run(30000);
    CHECK_TEXT(sent == 0 && p.a.nvs.count("sm_net/nick") == 0, std::to_string(sent));
    p.b.command("/panic");
    p.w.run(3000);
    CHECK(p.b.nvs.count("sm_net/nick") == 0 && p.b.nvs.count("sm_peer/nick") == 0 && !p.b.screen_has("Anya"));
}

// The second code erases the keys, and nothing the radio says gives that away.
void duress() {
    Pair p(24);
    p.w.run(3000);
    p.w.hear7 = false; // as if the friend were out of reach
    const auto fields = [](const Json& j) {
        std::string names;
        for (const auto& f : j.fields) names += f.first + ",";
        return names;
    };
    const auto status = [&] {
        const auto text = p.a.command("/status");
        return text.substr(0, text.find(" | Bat="));
    };
    const Json before = p.a.state();
    const std::string console = status();
    const std::string normal = p.a.http("POST", "/api/pin", "pin=1234").body;
    const auto opened = p.a.http("POST", "/api/pin", "pin=9876");
    CHECK(opened.status == 200 && opened.body == normal);
    p.w.run(3000);
    CHECK(p.a.nvs.count("sm_peer/key") == 0);
    const Json after = p.a.state();
    CHECK(fields(before) == fields(after));
    for (const char* key : {"vault", "e2ee", "session", "peer_fp", "pair", "waiting_sas", "resuming", "range", "range_state"}) {
        const Json &x = before[key], &y = after[key];
        CHECK_TEXT(x.text == y.text && x.number == y.number && x.yes == y.yes, key);
    }
    CHECK_TEXT(status() == console, console + " -> " + status());
    CHECK(p.a.post("/api/pin", "pin=1111") == 403); // a decoy that takes any code would be recognized
    CHECK(deliver(p.w, p.a, "fine") == "tx_fail");
    int sent = 0;
    p.w.overhear = [&](const Packet& x) { sent += x.from == &p.a && x.kind() != 0xE7; };
    CHECK(p.a.post("/api/radio", "range=far") == 200);
    CHECK(p.a.post("/api/pair", "mode=radio") == 200);
    p.w.run(60000);
    CHECK(p.a.state()["range_state"].text == "failed" && p.a.state()["pair"].number == 1); // as with a friend who is too far away
    p.w.run(65000);
    CHECK(p.a.state()["pair"].number == 0 && p.a.post("/api/pair", "mode=resume") == 200);
    p.w.run(5000);
    CHECK(sent == 0); // the decoy has no keys to send with
    // Entered right after the start: the radio seems to look for its friend, so it cannot take a text yet.
    enter_again(p.b);
    CHECK(p.b.post("/api/lock") == 200);
    p.b.power_on();
    p.b.command("/wifi");
    CHECK(p.b.post("/api/pin", "pin=9876") == 200);
    CHECK(!linked(p.b) && p.b.state()["resuming"].yes && p.b.post("/api/send", "msg=x") == 409);
}

void one_phone_at_a_time() {
    Pair p(25);
    const std::string first = p.a.cookie;
    p.a.cookie.clear();
    for (const char* path : {"/api/send", "/api/pair", "/api/sas", "/api/radio", "/api/stealth", "/api/sos",
                             "/api/haptic_test", "/api/lock", "/api/wifi", "/api/zeroize"}) {
        CHECK_TEXT(p.a.post(path, "confirm=ZEROIZE&off=1&msg=x&active=1&ok=1") == 403, path);
        p.a.cookie = "sid=00000000000000000000000000000000";
        CHECK_TEXT(p.a.post(path) == 403, path);
        CHECK_TEXT(p.a.http("POST", path, "", false).status == 403, path); // a page from the internet
        CHECK(p.a.http("GET", path).status == 404);
        p.a.cookie.clear();
    }
    CHECK(p.a.http("POST", "/api/pin", "pin=1234", false).status == 403);
    CHECK(p.a.post("/api/pin", "pin=1234") == 200 && p.a.cookie != first && p.a.cookie.size() == 36);
    p.a.cookie = first;
    CHECK(p.a.state()["vault"].text == "Locked" && p.a.post("/api/send", "msg=x") == 403);
}

void bad_requests() {
    Pair p(26);
    CHECK(p.a.post("/api/send", "msg=" + std::string(2100, 'x')) == 413);
    for (const char* body : {"msg=%", "msg=%4", "msg=%zz", "%=1"}) CHECK_TEXT(p.a.post("/api/send", body) == 400, body);
    for (const std::string& body : {std::string(""), std::string("msg="), std::string("msg=%00"), std::string("msg=a%0Ab"),
                                    std::string("msg=%C0%AF"), std::string("msg=%ED%A0%80"), "msg=" + std::string(201, 'x')}) {
        CHECK_TEXT(p.a.post("/api/send", body) == 409, body);
    }
    CHECK(deliver(p.w, p.a, std::string(200, 'y')) == "tx_ack");
    CHECK(p.b.count_of(std::string(200, 'y'), "rx") == 1);
    CHECK(p.a.post("/api/send", "msg=%22%5C%3Cb%3E%D1%8F") == 202); // "\<b>я
    p.w.run(5000);
    CHECK(p.b.count_of("\"\\<b>я", "rx") == 1);
    for (const char* body : {"", "active=2", "active=1&msg=%0A"}) CHECK_TEXT(p.a.post("/api/sos", body) == 400, body);
    CHECK(p.a.post("/api/sos", "active=1&msg=" + std::string(97, 'x')) == 400 && !p.a.state()["sos"].yes);
    CHECK(p.a.post("/api/radio", "range=sideways") == 501 && p.a.post("/api/radio", "profile=rescue") == 501);
    CHECK(p.a.post("/api/wifi", "ssid=a b&pass=") == 400 && p.a.post("/api/wifi", "ssid=ok&pass=short") == 400);
    CHECK(p.a.http("GET", "/").status == 200 && p.a.http("GET", "/nothing").status == 404);
}

void wifi_settings() {
    World w(27);
    Radio a(w, 1);
    a.power_on();
    a.command("/wifi");
    w.run(300);
    const std::string qr_code = a.shown;
    set_up(a);
    const std::string old = a.pass;
    CHECK(old.size() == 12 && a.ssid == "CyberLink-" + a.state()["name"].text && a.ssid.size() == 14);
    CHECK_TEXT(qr_code.find(a.ssid + " " + old + " 192.168.4.1") != std::string::npos, qr_code);
    CHECK(a.post("/api/wifi", "ssid=Camp&pass=long-password-1&idle=1") == 200);
    CHECK(w.until([&] { return a.ap && a.ssid == "Camp" && a.pass == "long-password-1"; }, 10000));
    w.run(30000);
    a.state();
    w.run(45000);
    CHECK(a.ap); // the phone was here less than a minute ago
    w.run(30000);
    CHECK(!a.ap);
    a.power_on();
    a.command("/wifi");
    CHECK(a.ap && a.ssid == "Camp"); // remembered
    CHECK(a.post("/api/pin", "pin=1234") == 200 && a.post("/api/wifi", "off=1") == 200);
    w.run(3000);
    CHECK(!a.ap && a.http("GET", "/api/state").status == 0);
}

// ---------------------------------------------------------------- screen, sound, sensors
void screen_wakes_and_stays() {
    World w(28);
    Radio a(w, 1);
    a.power_on();
    for (int i = 0; i < 200; ++i) { // turning the knob for 20 s
        a.turn(i % 2 ? 1 : -1);
        CHECK_TEXT(a.light, "after " + std::to_string(i) + " turns");
    }
    w.run(55000);
    CHECK(a.light);
    w.run(10000);
    CHECK(!a.light && a.light_offs == 1);
    a.press(&EspBoard::ok);
    CHECK(a.light && a.light_offs == 1);
    Pair p(29);
    p.w.run(70000);
    CHECK(!p.a.light);
    CHECK(deliver(p.w, p.b, "wake") == "tx_ack" && p.a.light);
}

void screen_shows_the_code() {
    World w(30);
    Radio a(w, 1), b(w, 2);
    set_up(a);
    set_up(b);
    a.post("/api/pair", "mode=radio");
    b.post("/api/pair", "mode=radio");
    CHECK(w.until([&] { return a.state()["waiting_sas"].yes && b.state()["waiting_sas"].yes; }, 60000));
    a.light_offs = 0;
    w.run(90000); // comparing takes time
    CHECK_TEXT(a.light && a.light_offs == 0, std::to_string(a.light_offs) + " blackouts");
    const std::string sas = a.state()["sas"].text; // 123-456
    CHECK_TEXT(a.screen_has(sas.substr(0, 3) + " " + sas.substr(4)), a.shown);
}

void buttons_make_sounds() {
    World w(31);
    Radio a(w, 1);
    set_up(a);
    a.command("/lock");
    w.run(2000);
    const auto heard = [&](const std::function<void()>& action) {
        const unsigned beeps = a.beeps, buzzes = a.buzzes;
        action();
        w.run(2000);
        return a.beeps > beeps && a.buzzes > buzzes;
    };
    CHECK_TEXT(heard([&] { a.enter_pin("1234"); }), "unlocking");
    CHECK_TEXT(heard([&] { a.press(&EspBoard::pair); }), "pairing"); // by the PAIR button
    a.command("/silent");
    const unsigned beeps = a.beeps;
    CHECK_TEXT(heard([&] { a.press(&EspBoard::pair); }) == false && a.beeps == beeps, "silent mode");
}

// A bare board on the table: nothing is connected to the sensor input.
void bench_without_sensor() {
    for (int mv : {0, 60, 3200}) {
        World w(32);
        Radio a(w, 1);
        a.loop_mv = mv;
        a.power_on();
        w.run(5000);
        CHECK_TEXT(a.screen_has("Первый PIN"), a.shown); // the prompt is visible
        const unsigned frames = a.frames;
        for (int s = 0; s < 10; ++s) {
            w.run(1000);
            CHECK_TEXT(!a.screen_has("LAB"), a.shown); // told once, not for ever
        }
        CHECK_TEXT(a.frames - frames < 5, std::to_string(a.frames - frames) + " frames in 10 s");
        a.enter_pin("1234");
        a.enter_pin("9876");
        w.run(60000);
        CHECK(a.nvs.count("sm_vault/blob") == 1 && !a.screen_has("Ключи стёрты"));
    }
}

// The second radio is only an ESP32-C6 and a radio module on wires: no knob, no sensor, no battery, no
// buzzer. A jumper holds IO0 at 3V3. Everything is done with the BOOT button and a phone.
void bare_radio() {
    World w(45);
    Radio a(w, 1), b(w, 2);
    b.loop_mv = 3300;
    b.latch_mv = 0;
    set_up(a);
    b.power_on();
    w.run(5000);
    const auto phone_comes = [&] {
        CHECK(!b.ap);
        b.press(&EspBoard::pair, 2000); // long BOOT
        w.run(1000);
        CHECK_TEXT(b.ap && b.screen_has(b.pass), b.shown);
    };
    phone_comes();
    CHECK(b.post("/api/provision", "pin1=1234&pin2=9876") == 200);
    pair(w, a, b);
    w.run(5000);
    unsigned beeps = b.chip.beeps;
    CHECK(beeps > 0 && b.chip.tone == 0);
    CHECK(deliver(w, a, "Слышишь меня?") == "tx_ack");
    CHECK(w.until([&] { return b.chip.beeps > beeps; }, 2000)); // the buzzer of the radio module
    w.run(3000);
    CHECK(b.chip.tone == 0 && b.post("/api/stealth", "silent=1") == 200);
    beeps = b.chip.beeps;
    CHECK(deliver(w, a, "Тихо") == "tx_ack" && deliver(w, b, "Да, хорошо слышу") == "tx_ack");
    w.run(3000);
    CHECK(b.chip.beeps == beeps);
    CHECK(b.post("/api/sos", "active=1&msg=SOS") == 200);
    CHECK(w.until([&] { return a.count_of("SOS", "sos") == 1; }, 60000));
    CHECK(b.post("/api/sos", "active=0") == 200);
    for (int i = 0; i < 300; ++i) { // the open inputs pick up noise
        b.latch_mv = static_cast<int>(w.rng() % 3300);
        b.battery_pin_mv = static_cast<int>(w.rng() % 3300);
        w.run(200);
    }
    CHECK(b.state()["vault"].text == "Armed" && !b.screen_has("Ключи стёрты") && linked(b));
    b.power_on();
    w.run(3000);
    phone_comes();
    CHECK(b.post("/api/pin", "pin=1234") == 200);
    CHECK(w.until([&] { return linked(a) && linked(b); }, 60000));
    CHECK(w.until([&] { return deliver(w, b, "Снова на связи") == "tx_ack"; }, 60000));
}

// Only the two boards and the button BOOT, no knob and no phone: everything can be done.
void one_button() {
    World w(46);
    Radio a(w, 1), b(w, 2);
    b.loop_mv = 3300;
    b.latch_mv = 0;
    set_up(a);
    b.power_on();
    w.run(5000);
    const auto click = [&](int n) { for (int k = 0; k < n; ++k) b.press(&EspBoard::pair, 100); };
    const auto ok = [&] { b.press(&EspBoard::pair, 700); };
    const auto digits = [&](const char* pin) {
        for (int at = 0; *pin; ++pin) {
            click((*pin - '0' - at + 11) % 11);
            at = *pin - '0';
            ok();
        }
    };
    const auto status = [&](const char* text) { return b.command("/status").find(text) != std::string::npos; };
    digits("1234");
    digits("9876");
    w.run(1000);
    CHECK_TEXT(status("Vault=Armed"), b.shown);
    click(1); // from "2.4 GHz" to "433 MHz"
    CHECK_TEXT(b.screen_has("Пара 433"), b.shown);
    ok();
    CHECK(a.post("/api/pair", "mode=radio") == 200);
    CHECK_TEXT(w.until([&] { return b.screen_has("Коды совпали?") && a.state()["waiting_sas"].yes; }, 60000), b.shown);
    ok();
    CHECK(a.post("/api/sas", "ok=1") == 200 && w.until([&] { return linked(a) && b.screen_has("На связи, ОК"); }, 60000));
    w.run(8000);
    ok();
    CHECK_TEXT(w.until([&] { return a.count_of("На связи, ОК", "rx") == 1; }, 20000), b.shown);
    w.run(8000);

    // A text that does not fit on the screen is read to its end.
    std::string text;
    for (int k = 0; k < 14; ++k) text += "слово" + std::to_string(k) + " ";
    text += "конец";
    CHECK(deliver(w, a, text) == "tx_ack");
    for (int k = 0; k < 20 && !b.screen_has("Читать"); ++k) click(1);
    CHECK_TEXT(b.screen_has("Читать"), b.shown);
    ok();
    CHECK_TEXT(b.screen_has("Чтение 1 / ") && b.screen_has("слово0"), b.shown);
    click(1);
    CHECK_TEXT(b.screen_has("2 / 2") && b.screen_has("конец"), b.shown);
    b.press(&EspBoard::pair, 1500);
    CHECK_TEXT(b.screen_has("Читать"), b.shown);

    // What a release would do is on the screen while the button is down.
    b.pair = true;
    w.run(3000);
    CHECK_TEXT(b.shown.find("SOS") != std::string::npos, b.shown);
    b.pair = false;
    w.run(300);
    CHECK_TEXT(b.screen_has("Включить маяк?"), b.shown);
    b.press(&EspBoard::pair, 3000);
    CHECK(w.until([&] { return a.count_of("SOS", "sos") == 1; }, 60000));
    b.press(&EspBoard::pair, 3000);
    w.run(1000);
    CHECK_TEXT(b.screen_has("Маяк SOS выключен"), b.shown);

    // Locked: the PIN again, and 1.5 s call the phone.
    b.power_on();
    w.run(3000);
    digits("1234");
    w.run(1000);
    CHECK(status("Vault=Armed"));
    b.power_on();
    w.run(3000);
    b.press(&EspBoard::pair, 1500);
    w.run(1000);
    CHECK(b.ap && b.screen_has(b.pass));
}

// What a hand does on a dark evening: a press in the dark, the way back to the phone, a text that cannot go yet.
void buttons_of_every_day() {
    {
        Pair p(222); // no knob has been used: BOOT does everything
        p.w.run(65000);
        CHECK(!p.a.light);
        p.a.press(&EspBoard::pair, 600);
        p.w.run(5000);
        CHECK(p.a.light && p.a.state()["msgs"].items.empty()); // it only lit the screen
        CHECK(p.a.post("/api/wifi", "off=1") == 200);
        p.w.run(2000);
        CHECK(!p.a.ap);
        p.a.press(&EspBoard::pair, 1500);
        p.w.run(1000);
        CHECK(p.a.ap && p.a.screen_has("192.168.4.1"));

        p.b.turn(1); // only a press is remembered: an open pin may seem to turn
        restart(p.b);
        p.w.run(1000);
        p.b.press(&EspBoard::pair); // closes the QR code
        p.b.press(&EspBoard::pair);
        CHECK(p.b.state()["pair"].number == 0);
        p.b.press(&EspBoard::ok);
        restart(p.b);
        p.w.run(1000);
        p.b.press(&EspBoard::ok); // closes the QR code
        p.b.press(&EspBoard::pair);
        p.w.run(500);
        CHECK_TEXT(p.b.state()["pair"].number == 1, p.b.shown);
        p.w.run(65000);
        CHECK(p.b.light && p.b.state()["pair"].number == 1); // it is searching: the screen stays on
    }
    {
        Pair p(209);
        p.w.hear7 = false;
        CHECK(p.a.post("/api/send", "msg=on its way") == 202);
        p.a.turn(6);
        p.a.press(&EspBoard::ok, 200);
        for (int i = 0; i < 3; ++i) p.a.press(&EspBoard::ok, 200), p.a.turn(1);
        p.a.press(&EspBoard::ok, 1200);
        CHECK_TEXT(p.a.screen_has("Отпр.") && p.a.screen_has("Прошлое ещё"), p.a.shown); // the text is still there
        p.w.hear7 = true;
        CHECK(p.w.until([&] { return p.a.status_of("on its way") != "tx_wait"; }, 40000));
        p.a.press(&EspBoard::ok, 1200);
        CHECK(!p.a.screen_has("Отпр.") && p.w.until([&] { return p.a.state()["msgs"].items.size() == 2; }, 5000));
        CHECK(p.a.post("/api/send", "msg=%20%20") == 409);
    }
    {
        World w(213); // 49.7 days: the clock of the radio begins anew
        Radio a(w, 1);
        a.uptime_us = (int64_t{1} << 32) * 1000 - 20 * 1000000;
        set_up(a);
        w.run(25000);
        CHECK(a.now_us() / 1000 > (int64_t{1} << 32));
        a.turn(-7); // a phrase, but there is nobody to send it to: the screen says so
        a.press(&EspBoard::ok);
        w.run(300);
        CHECK_TEXT(a.screen_has("Сначала выполните спаривание"), a.shown);
        CHECK(a.turn_to("QR телефона"));
        a.press(&EspBoard::ok);
        w.run(3000);
        CHECK_TEXT(a.screen_has("192.168.4.1"), a.shown);
    }
}

// The texts page by page on the radio, with the knob; what is not in the memory comes from the card.
void reading_on_the_radio() {
    Pair p(47);
    for (const char* text : {"первое", "второе", "третье", "четвёртое"}) CHECK(deliver(p.w, p.a, text) == "tx_ack");
    const auto on = [&](const char* text) { return p.b.shown.find(text) != std::string::npos; };
    p.b.turn(-1);
    CHECK_TEXT(p.b.screen_has("Читать"), p.b.shown);
    CHECK(!on("первое")); // only the last two are in the chat
    p.b.press(&EspBoard::ok);
    p.b.turn(2);
    CHECK_TEXT(on("Чтение 3 / 4") && on("второе") && !on("первое"), p.b.shown);
    CHECK(deliver(p.w, p.a, "пятое") == "tx_ack"); // the place stays
    CHECK_TEXT(on("Чтение 4 / 5") && on("второе") && !on("первое"), p.b.shown);
    p.b.turn(5);
    CHECK(on("Чтение 5 / 5") && on("первое"));
    CHECK(p.b.post("/api/lock") == 200);
    p.w.run(500);
    CHECK_TEXT(!on("первое") && !on("пятое"), p.b.shown);
    CHECK(p.b.post("/api/pin", "pin=1234") == 200);
    p.w.run(500);
    CHECK_TEXT(!on("Чтение"), p.b.shown);
    {
        Pair q(220, "radio", dictionary(), dictionary());
        for (int i = 0; i < 40; ++i) CHECK(deliver(q.w, q.a, "msg-" + std::to_string(i)) == "tx_ack");
        q.b.turn(-1);
        q.b.press(&EspBoard::ok);
        q.b.turn(100);
        CHECK_TEXT(q.b.screen_has("Чтение 40 / 40") && q.b.screen_has("msg-0"), q.b.shown);
        q.b.turn(-5);
        CHECK_TEXT(q.b.shown.find("msg-5") != std::string::npos, q.b.shown);
        q.b.press(&EspBoard::pair);
        CHECK(!q.b.screen_has("Чтение"));
    }

    // A long press of the knob calls for help from anywhere in the menu, but asks first.
    p.b.turn(3);
    p.b.press(&EspBoard::ok, 1300), p.w.run(400);
    CHECK_TEXT(p.b.screen_has("Включить маяк?") && !p.b.state()["sos"].yes, p.b.shown);
    p.b.press(&EspBoard::ok, 1300), p.w.run(400);
    CHECK(p.b.state()["sos"].yes);
    p.b.turn(3);
    p.b.press(&EspBoard::ok, 1300), p.w.run(400); // from somewhere else it is only shown
    CHECK(p.b.state()["sos"].yes);
    p.b.press(&EspBoard::ok, 1300), p.w.run(400);
    CHECK(!p.b.state()["sos"].yes);
}

void sensor_in_release() {
    Radio::esp_library = release_library;
    const auto erased = [](Radio& r) { return r.screen_has("Ключи стёрты"); };
    {
        World w(33);
        Radio a(w, 1);
        a.battery_pin_mv = 2000;
        set_up(a);
        a.command("/wifi"); // off
        w.run(1000);
        for (int i = 0; i < 50; ++i) { // single bad readings are noise
            a.loop_mv = i % 2 ? 3200 : 0;
            w.run(20);
            a.loop_mv = 1440;
            w.run(200);
        }
        CHECK(!erased(a));
        a.latch_mv = 900; // the coin cell is weak: lock once, open again with the code
        w.run(500);
        CHECK(a.screen_has("CR2032") && !erased(a));
        a.enter_pin("1234");
        w.run(5000);
        CHECK(a.screen_has("Нет пары") && !erased(a));
        a.latch_mv = 1220;
        w.run(60000);
        a.light = false;
        const unsigned beeps = a.beeps;
        a.loop_mv = 0; // PANIC
        w.run(2000);
        CHECK(erased(a) && a.light && a.beeps > beeps);
        a.loop_mv = 1440;
        a.latch_mv = 900; // the reason stays on the screen, there is no code to enter any more
        w.run(3000);
        CHECK(erased(a) && !a.screen_has("Замок"));
    }
    for (int mv : {3200, 700, 2100}) { // open, shorted, heated
        World w(34);
        Radio a(w, 1);
        set_up(a);
        w.run(1000);
        a.loop_mv = mv;
        w.run(1000);
        CHECK_TEXT(erased(a), std::to_string(mv));
    }
    for (int mv : {0, 900, 1220, 1700}) { // the latch at power-on
        World w(35);
        Radio a(w, 1);
        set_up(a);
        a.power_off();
        a.latch_mv = mv;
        a.power_on();
        CHECK_TEXT(erased(a) == (mv == 1700) && a.screen_has("Сброс: сели") == (mv == 0), std::to_string(mv));
        w.run(2000);
        if (mv == 0) CHECK(a.screen_has("Замените CR2032") && !a.screen_has("Замок"));
    }
    {
        Pair p(36); // the whole path in the release build; its console shows no texts
        CHECK(deliver(p.w, p.a, "quiet") == "tx_ack" && p.b.console.find("quiet") == std::string::npos);
        CHECK(p.b.console.find(p.b.pass) == std::string::npos);
    }
    Radio::esp_library = lab_library;
}

// 18650, supercapacitor and coin cell: while one of them lives the keys stay, without all three the radio is new.
void all_batteries_empty() {
    const auto fresh = [](Radio& r, const std::string& old_pass) {
        r.command("/wifi");
        return r.state()["vault"].text == "Uninitialized" && r.pass != old_pass && r.ssid == "CyberLink-" + r.state()["name"].text && !r.nvs.count("sm_peer/key") &&
               !r.nvs.count("sm_vault/blob") && r.command("/pin 1234").find("ARMED") == std::string::npos;
    };
    const auto keeps = [](World& w, Radio& r, Radio& friend_) {
        enter_again(r);
        return w.until([&] { return linked(r); }, 60000) && deliver(w, r, "alive") == "tx_ack" && !friend_.screen_has("Ключи стёрты");
    };
    for (const auto& library : {lab_library, release_library}) {
        Radio::esp_library = library;
        Pair p(38);
        const std::string pass = p.a.pass;
        p.a.battery_pin_mv = 1900;

        // Only the 18650 is empty: the coin cell keeps the latch.
        p.a.battery_pin_mv = 1500;
        p.w.run(30000);
        CHECK(!p.a.screen_has("Ключи стёрты") && linked(p.a));
        p.a.power_off();
        p.a.battery_pin_mv = 2000;
        CHECK(keeps(p.w, p.a, p.b));

        // Only the coin cell is empty: the radio warns. A new one is armed again, and the radio may be switched off.
        p.a.cell = false;
        p.a.latch_mv = 0;
        p.w.run(30000);
        CHECK(!p.a.screen_has("Ключи стёрты") && !p.a.screen_has("Сброс: сели"));
        p.a.cell = true;
        p.a.post("/api/pin", "pin=1234"); // the release build has locked itself
        p.w.run(11000);
        CHECK(p.a.latch_mv == 1220);
        p.a.power_off();
        CHECK(keeps(p.w, p.a, p.b));

        // Both are empty while it runs: erased with the last charge.
        p.a.cell = false;
        p.a.latch_mv = 0;
        p.a.battery_pin_mv = 1520;
        p.w.run(14000); // the average falls below the limit after ten seconds
        CHECK(!p.a.screen_has("Ключи стёрты")); // a moment is not enough
        p.w.run(12000);
        CHECK(p.a.screen_has("Сели батареи.") && !p.a.nvs.count("sm_vault/blob"));
        const auto beeps = p.a.beeps;
        p.w.run(40000);
        CHECK(p.a.beeps == beeps); // once: there is nothing left to erase
        p.a.power_off();
        p.a.battery_pin_mv = 2000;
        p.a.power_on();
        CHECK(fresh(p.a, pass) && !p.a.screen_has("Сброс: сели")); // there was nothing left to erase

        // The other radio loses everything at once and finds out when it is switched on.
        const std::string other = p.b.pass;
        p.b.power_off();
        p.b.cell = false;
        p.b.latch_mv = 0;
        p.b.power_on();
        CHECK(p.b.screen_has("Сброс: сели АКБ") && fresh(p.b, other));
        p.b.cell = true;
        CHECK(p.b.post("/api/provision", "pin1=1234&pin2=9876") == 200);
        p.b.power_on();
        CHECK(p.b.command("/pin 1234").find("ARMED") != std::string::npos); // and serves again

        // A board without the latch never had anything on this pin.
        World w(39);
        Radio c(w, 1);
        c.cell = false;
        c.latch_mv = 0;
        set_up(c);
        c.power_on();
        CHECK(!c.screen_has("Сброс: сели"));
        if (library == lab_library) CHECK(c.command("/pin 1234").find("ARMED") != std::string::npos);
    }
    Radio::esp_library = lab_library;
}

void clock_overflow() {
    World w(37); // 49.7 days after power-on the millisecond counter starts again
    Radio a(w, 1), b(w, 2);
    a.uptime_us = b.uptime_us = (int64_t{1} << 32) * 1000 - 60 * 1000000;
    set_up(a);
    set_up(b);
    pair(w, a, b);
    for (int i = 0; i < 12; ++i) {
        CHECK(deliver(w, i % 2 ? a : b, "t" + std::to_string(i)) == "tx_ack");
        w.run(5000);
        CHECK(a.state()["last_rx_s"].number < 20 && a.ap && a.light);
    }
    CHECK(a.uptime_us + w.now > (int64_t{1} << 32) * 1000);
    for (int64_t days : {0, 10, 20, 30, 45, 60}) { // the whole circle of the counter
        World calm(38);
        Radio c(calm, 1);
        c.uptime_us = days * 86400 * 1000000;
        c.power_on();
        c.press(&EspBoard::ok); // somebody picks the radio up after all that time
        calm.run(5000);
        CHECK_TEXT(c.light, std::to_string(days));
        c.command("/wifi");
        calm.run(14 * 60000);
        CHECK_TEXT(c.ap, std::to_string(days) + " days: Wi-Fi went off by itself");
        calm.run(2 * 60000);
        CHECK_TEXT(!c.ap && !c.light, std::to_string(days));
    }
}

// ---------------------------------------------------------------- everything at random
void random_use() {
    unsigned acts = 0, delivered = 0;
    const char* base = std::getenv("SIM_SEED"); // another number gives other runs
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        // Two cards, one, none; they are also taken out and put in below.
        Pair p((base ? static_cast<uint32_t>(std::atoi(base)) : 1000U) + seed, "radio",
               seed % 4 < 3 ? dictionary() : std::vector<uint8_t>(), seed % 4 < 2 ? dictionary() : std::vector<uint8_t>());
        World& w = p.w;
        Radio &a = p.a, &b = p.b;
        a.flash_place = seed % 2, b.flash_place = seed % 3 == 0; // from the next restart on
        const auto rnd = [&](unsigned n) { return w.rng() % n; };
        std::vector<Packet> heard;
        w.overhear = [&](const Packet& x) {
            if (heard.size() < 200) heard.push_back(x);
        };
        size_t read[2] = {a.console.size(), b.console.size()};
        std::set<std::string> shown[2], numbers[2]; // numbers start anew at random after a reboot
        std::map<std::string, std::string> written[2]; // what was given to the radio, by number
        const std::string vocabulary[] = {"моста", "Андрей", "помощь", "ждём", "лагерь", "север", "выходим", "ёлка", "camp",
                                          "подвернул", "НОГУ", "батарейки", "@GEO", "42", "—", "завтра"};
        const auto watch = [&] {
            Radio* radios[] = {&a, &b};
            for (int i : {0, 1}) { // receipts first need the texts of the other side
                std::string text = radios[i]->console.substr(read[i]);
                for (size_t at = 0; (at = text.find("[E2EE #", at)) != std::string::npos; ++at) {
                    const size_t hash = text.find('#', at);
                    numbers[i].insert(text.substr(hash + 1, text.find(']', hash) - hash - 1));
                    const std::string whole = text.substr(hash, text.find('\n', hash) - hash);
                    CHECK_TEXT(shown[i].insert(whole).second, "shown twice: " + whole);
                    const size_t space = whole.find("] ");
                    const auto original = written[1 - i].find(whole.substr(1, space - 1));
                    const std::string seen = whole.substr(space + 2);
                    if (original != written[1 - i].end() && seen != "(текст скрыт)")
                        CHECK_TEXT(seen == original->second, seen + " <- " + original->second);
                }
            }
            for (int i : {0, 1}) {
                const std::string text = radios[i]->console.substr(read[i]);
                read[i] = radios[i]->console.size();
                for (size_t at = 0; (at = text.find(" delivered E2EE)", at)) != std::string::npos; ++at) {
                    const size_t hash = text.rfind('#', at);
                    const std::string id = text.substr(hash + 1, at - hash - 1);
                    CHECK_TEXT(numbers[1 - i].count(id), "delivered but never shown: #" + id);
                    ++delivered;
                }
                const auto reply = radios[i]->http("GET", "/api/state");
                if (reply.status == 0) continue; // Wi-Fi is off
                const Json s = Json::parse(reply.body);
                const bool open = s["vault"].text == "Armed";
                CHECK_TEXT(open || (s["msgs"].items.empty() && s["sas"].text.empty() && s["peer_fp"].text.empty()),
                           reply.body);
                CHECK(s["msgs"].items.size() <= 32);
                if (open && s["older"].number > 0) {
                    const auto page = radios[i]->http("POST", "/api/history", "before=" + std::to_string(static_cast<int>(s["older"].number)));
                    CHECK_TEXT(page.status == 409 ? radios[i]->card.empty() : !Json::parse(page.body)["msgs"].items.empty(), page.body);
                }
            }
        };
        static const char* const posts[][2] = {
            {"/api/pin", "pin=1234"}, {"/api/pin", "pin=1234"}, {"/api/pin", "pin=1234"}, {"/api/pin", "pin=0000"},
            {"/api/pair", "mode=radio"}, {"/api/pair", "mode=prox"}, {"/api/pair", "mode=resume"},
            {"/api/sas", "ok=1"}, {"/api/sas", "ok=1"}, {"/api/sas", "ok=1"}, {"/api/sas", "ok=0"},
            {"/api/radio", "range=far"}, {"/api/radio", "range=near"}, {"/api/sos", "active=1&msg=SOS"},
            {"/api/sos", "active=0"}, {"/api/stealth", "silent=1"}, {"/api/stealth", "silent=0"}, {"/api/lock", ""},
            {"/api/radio", "callsign=R1ABC"}, {"/api/radio", "callsign="}, {"/api/radio", "key_days=1"},
            {"/api/group", "do=create&name=G&me=Me"}, {"/api/group", "do=invite&name=You"}, {"/api/group", "do=accept"},
            {"/api/group", "do=remove&name=1"}, {"/api/group", "do=leave"}, {"/api/send", "group=1&msg=group text"},
            {"/api/send", "group=1&msg=group text"}, {"/api/group", "do=decline"},
            {"/api/radio", "nick=Lev"}, {"/api/radio", "nick="}, {"/api/find", "do=find&no=1"}, {"/api/find", "do=find&no=2"},
            {"/api/find", "do=call"}, {"/api/find", "do=accept"}, {"/api/find", "do=decline"},
            {"/api/haptic_test", ""}, {"/api/wifi", "off=1"}, {"/api/wifi", "ssid=Net&pass=&idle=1"},
            {"/api/provision", "pin1=1234&pin2=9876"}, {"/api/zeroize", "confirm=ZEROIZE"}, {"/api/pin", "pin=9876"}};
        for (int i = 0; i < 400; ++i, ++acts) {
            Radio& r = rnd(2) ? a : b;
            if (i % 40 == 39) { // people come back to each other and enter the right code
                w.loss = 0;
                w.hear7 = w.hear9 = true;
                for (Radio* x : {&a, &b}) {
                    if (!x->ap) x->command("/wifi");
                    x->post("/api/pin", "pin=1234");
                }
                w.run(20000);
                watch();
            }
            switch (rnd(i < 100 ? 9 : 14)) {
            case 0: case 1: case 2: case 3: {
                const auto& p = posts[rnd(i < 300 ? 40 : 42)]; // erasing only near the end
                r.http("POST", p[0], p[1]);
                break;
            }
            case 4: case 5: case 6: {
                std::string text = "т" + std::to_string(i);
                for (unsigned n = rnd(6); n; --n) text += " " + vocabulary[rnd(16)];
                const auto reply = r.http("POST", "/api/send", "msg=" + text);
                if (reply.status == 202) written[&r == &b][reply.body.substr(reply.body.find('#') + 1)] = text;
                break;
            }
            case 7: if (!r.ap) r.command("/wifi"); break;
            case 8: r.turn(static_cast<int>(rnd(9)) - 4); break;
            case 9: r.press(&EspBoard::ok, rnd(4) ? 100 : 1200); break;
            case 10: r.press(rnd(2) ? &EspBoard::pair : &EspBoard::ok, 100); break;
            case 11: // a power cut, sometimes of the pod too, or another card
                if (rnd(4) == 0) r.card = r.card.empty() ? dictionary() : std::vector<uint8_t>();
                if (rnd(4) == 0) break;
                if (rnd(4) == 0) r.pod_off();
                r.power_on();
                break;
            case 12: {
                w.loss = rnd(3) ? rnd(40) : 0;
                w.hear7 = rnd(8) != 0;
                w.hear9 = w.hear7 || rnd(4) != 0;
                w.espnow_rssi = rnd(5) ? -30 : -70;
                break;
            }
            default: { // noise on the wires, damaged and repeated packets on air
                std::vector<uint8_t> noise(rnd(300));
                for (auto& x : noise) x = static_cast<uint8_t>(rnd(8) ? rnd(256) : 0xA5);
                if (rnd(2)) r.give_esp(noise);
                else r.give_pod(noise);
                if (!heard.empty()) {
                    Packet x = heard[rnd(static_cast<unsigned>(heard.size()))];
                    if (rnd(2)) x.data[rnd(static_cast<unsigned>(x.data.size()))] ^= static_cast<uint8_t>(1U << rnd(8));
                    w.transmit(nullptr, x.sf, x.freq_hz, x.data, w.now);
                }
            }
            }
            w.run(rnd(5) ? rnd(700) : rnd(9000));
            watch();
        }
    }
    std::cout << "  " << acts << " random actions on 24 radios, " << delivered << " receipts checked\n";
    CHECK(delivered > 100);
}

struct Case {
    const char* name;
    void (*run)();
};
const Case cases[] = {
    {"pairing_by_radio", pairing_by_radio}, {"pairing_nearby", pairing_nearby},
    {"pairing_can_be_refused", pairing_can_be_refused}, {"chat_with_loss", chat_with_loss},
    {"both_send_at_once", both_send_at_once}, {"lost_receipt", lost_receipt}, {"long_silence", long_silence},
    {"texts_are_short", texts_are_short}, {"words_from_the_card", words_from_the_card},
    {"different_cards", different_cards}, {"other_languages", other_languages}, {"card_taken_out", card_taken_out}, {"talk_on_the_card", talk_on_the_card}, {"talk_without_a_card", talk_without_a_card},
    {"card_away_and_back", card_away_and_back}, {"card_that_only_reads", card_that_only_reads}, {"group_power_cut", group_power_cut},
    {"numbers", numbers}, {"other_radio_without_keys", other_radio_without_keys}, {"ages_of_the_keys", ages_of_the_keys},
    {"card_keeps_only_the_talk", card_keeps_only_the_talk}, {"erase_removes_the_talk", erase_removes_the_talk},
    {"keys_survive_a_restart", keys_survive_a_restart}, {"keys_change_in_time", keys_change_in_time},
    {"old_card_brings_nothing_back", old_card_brings_nothing_back}, {"power_cuts_lose_nothing", power_cuts_lose_nothing},
    {"restarts_by_the_dozen", restarts_by_the_dozen}, {"callsign_mode", callsign_mode},
    {"group_talk", group_talk}, {"group_with_loss", group_with_loss}, {"group_without_one", group_without_one},
    {"group_secrets", group_secrets}, {"group_old_letter", group_old_letter}, {"group_missed_removal", group_missed_removal}, {"group_old_answers", group_old_answers}, {"group_text_and_new_key", group_text_and_new_key},
    {"group_locked", group_locked}, {"group_invite_while_pairing", group_invite_while_pairing}, {"group_beside_the_pair", group_beside_the_pair},
    {"screen_on_the_back", screen_on_the_back}, {"app_from_the_radio", app_from_the_radio}, {"group_keys_change", group_keys_change},
    {"group_in_a_line", group_in_a_line}, {"group_by_knob", group_by_knob}, {"doubtful_word_is_asked_again", doubtful_word_is_asked_again},
    {"strangers_on_air", strangers_on_air}, {"nothing_readable_on_air", nothing_readable_on_air},
    {"reboot_without_new_pairing", reboot_without_new_pairing}, {"range_is_agreed", range_is_agreed},
    {"range_after_reboot", range_after_reboot}, {"half_an_hour_out_of_range", half_an_hour_out_of_range},
    {"last_heard", last_heard}, {"mesh_line", mesh_line}, {"mesh_limit", mesh_limit}, {"mesh_strangers_help", mesh_strangers_help},
    {"mesh_helps_to_pair", mesh_helps_to_pair}, {"mesh_crowd", mesh_crowd}, {"mesh_ground", mesh_ground}, {"mesh_and_range", mesh_and_range}, {"mesh_many", mesh_many},
    {"sos_without_pairing", sos_without_pairing}, {"sos_from_the_knob", sos_from_the_knob},
    {"sos_does_not_break_the_chat", sos_does_not_break_the_chat}, {"sos_needs_a_working_pod", sos_needs_a_working_pod},
    {"wrong_codes", wrong_codes}, {"codes_are_four_digits", codes_are_four_digits},
    {"lock_hides_the_chat", lock_hides_the_chat}, {"erase_leaves_nothing", erase_leaves_nothing}, {"duress", duress},
    {"one_phone_at_a_time", one_phone_at_a_time}, {"bad_requests", bad_requests}, {"wifi_settings", wifi_settings},
    {"screen_wakes_and_stays", screen_wakes_and_stays}, {"screen_shows_the_code", screen_shows_the_code},
    {"buttons_make_sounds", buttons_make_sounds}, {"bench_without_sensor", bench_without_sensor},
    {"nick_of_the_friend", nick_of_the_friend}, {"find_by_number", find_by_number}, {"find_far_away", find_far_away},
    {"people_by_knob", people_by_knob}, {"people_under_duress", people_under_duress},
    {"bare_radio", bare_radio}, {"one_button", one_button}, {"buttons_of_every_day", buttons_of_every_day}, {"reading_on_the_radio", reading_on_the_radio}, {"sensor_in_release", sensor_in_release}, {"all_batteries_empty", all_batteries_empty},
    {"clock_overflow", clock_overflow}, {"random_use", random_use}};

} // namespace

int main(int argc, char** argv) {
    CHECK(argc >= 4);
    lab_library = Radio::esp_library = argv[1];
    release_library = argv[2];
    Radio::pod_library = argv[3];
    if (argc == 5 && std::string(argv[4]) == "--list") {
        for (const auto& c : cases) std::puts(c.name);
        return 0;
    }
    const std::set<std::string> chosen(argv + 4, argv + argc);
    size_t done = 0;
    for (const auto& c : cases) {
        if (!chosen.empty() && !chosen.count(c.name)) continue;
        scenario = c.name;
        const auto start = std::chrono::steady_clock::now();
        c.run();
        const std::chrono::duration<double> spent = std::chrono::steady_clock::now() - start;
        std::printf("%s: PASS (%.1f s)\n", c.name, spent.count());
        std::fflush(stdout);
        ++done;
    }
    CHECK(done && (chosen.empty() || done == chosen.size()));
}
