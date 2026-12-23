// Shared words of two radios: whatever the air loses, delays or crosses, a text is either exact or asked for again.
#include "security_core.h"
#include "word_context.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <vector>

namespace {

using chat::WordBook;
using chat::WordContext;
using Read = WordContext::Read;
std::mt19937 rng(433175);
unsigned rnd(unsigned n) { return rng() % n; }

const std::vector<std::string> chat_sample = {
    "Вы где сейчас?", "Вышли к реке, идём вдоль берега на север", "Понял, мы у моста, ждём вас у моста",
    "До моста примерно час, у нас один отстал", "Кто отстал, нужна помощь?",
    "Андрей отстал, подвернул ногу, помощь пока не нужна", "Понял, Андрей подвернул ногу. Аптечка есть?",
    "Аптечка есть, перевязали, идём медленно", "Хорошо, ждём вас у моста, поставили чай", "Прошли поворот, видим мост",
    "Мы вас тоже видим, выходите к мосту", "Вышли к мосту, Андрей в порядке", "Отлично. Завтра выходим в шесть утра",
    "Принял, завтра в шесть утра выходим", "Проверьте батарейки перед выходом", "Батарейки проверили, заряд 80 процентов",
    "Связь на той же частоте?", "Да, частота та же, режим дальний", "Режим дальний включили, проверка связи",
    "Проверка связи, слышим вас хорошо"};

void table_and_signs() {
    // The same bytes as codec_clru.js: А, я, Ё, ё, №, an emoji.
    assert(WordContext::to_bytes("Ая") == "\x80\xBF" && WordContext::to_bytes("Ёё«»—–…№°±·") == "\xC0\xC1\xC2\xC3\xC4\xC5\xC6\xC7\xC8\xC9\xCA");
    assert(WordContext::to_bytes("a😀") == "a\xFF\xF0\x9F\x98\x80");
    std::string text;
    for (const char* s : {"Привет, Ёжик! №5 «ок» — 20°", "😀Ю中", "plain ASCII 123", ""}) {
        assert(WordContext::from_bytes(WordContext::to_bytes(s), text) && text == s);
    }
    for (const char* bad : {"\xCB", "\xE0\x01", "\xFF", "\xFF\xD0"}) assert(!WordContext::from_bytes(bad, text));
}

void sample_conversation() {
    WordContext a, b;
    size_t before = 0, after = 0, references = 0;
    std::string text;
    for (size_t i = 0; i < chat_sample.size(); ++i) {
        WordContext &from = i % 2 ? b : a, &to = i % 2 ? a : b;
        const std::string wire = from.send(chat_sample[i], static_cast<uint32_t>(i));
        assert(!chat::valid_text(wire)); // older firmware discards it instead of showing nonsense
        assert(to.receive(wire, static_cast<uint32_t>(i), text) == Read::Text && text == chat_sample[i]);
        from.delivered();
        before += chat_sample[i].size();
        after += wire.size();
        for (char c : wire) references += static_cast<uint8_t>(c) >= 0xE0 && static_cast<uint8_t>(c) <= 0xE3;
    }
    std::cout << "Sample conversation: " << before << " -> " << after << " bytes, " << references << " references\n";
    assert(after * 100 < before * 51 && references >= 27);
    // Capital letters come back, other spellings are not touched.
    uint32_t n = 100;
    for (const char* s : {"Моста", "МОСТА", "мОста", "моста.", "мостам"}) {
        ++n;
        assert(b.receive(a.send(s, n), n, text) == Read::Text && text == s);
        a.delivered();
    }
    // Text that gains nothing goes as it is.
    assert(a.send("ok 12", ++n) == "ok 12" && a.send("hello", ++n) == "hello");
}

// Two words with the same place in the table.
std::pair<std::string, std::string> twins() {
    std::vector<std::string> seen(256);
    for (unsigned i = 0;; ++i) {
        std::string w = "слово";
        for (unsigned k = i; k; k /= 32) {
            w += static_cast<char>(0xD0);
            w += static_cast<char>(0xB0 + k % 16);
        }
        auto& s = seen[WordContext::place(WordContext::to_bytes(w))];
        if (!s.empty() && s != w) return {s, w};
        s = w;
    }
}

void doubtful_words_are_not_used() {
    const auto [first, second] = twins();
    std::string text;
    uint16_t id = 0;
    // A sent `second` over `first` and got no receipt. If B answers with the word it really has:
    for (bool arrived : {true, false}) {
        WordContext a, b;
        assert(b.receive(a.send(first, 1), 1, text) == Read::Text);
        a.delivered();
        const auto wire = a.send(second, 2);
        if (arrived) assert(b.receive(wire, 2, text) == Read::Text);
        const std::string reply = arrived ? second : first;
        const auto answer = b.send(reply, 1);
        assert(answer.size() == 5 && static_cast<uint8_t>(answer[3]) == 0xE2);
        const auto read = a.receive(answer, 1, text);
        if (arrived) { // B says that it has seen packet 2, and that is as good as a receipt
            assert(read == Read::Text && text == second);
        } else {
            assert(read == Read::Lost);
            assert(b.requested(a.request(77), id) && id == 77);
            assert(a.receive(b.send(reply, 2), 2, text) == Read::Text && text == reply);
        }
    }
    { // Texts cross: B refers to `first` while A replaces it and even gets the receipt.
        WordContext a, b;
        assert(b.receive(a.send(first, 1), 1, text) == Read::Text);
        a.delivered();
        const auto crossing = b.send(first, 1);
        assert(b.receive(a.send(second, 2), 2, text) == Read::Text);
        a.delivered();
        assert(a.receive(crossing, 1, text) == Read::Lost);
    }
    { // Our request to repeat is lost many times: the numbers of the contexts must not run around.
        WordContext a, b;
        assert(b.receive(a.send(first, 1), 1, text) == Read::Text);
        a.delivered();
        assert(a.receive("\x10\xE0\x01", 1, text) == Read::Lost);
        for (uint32_t n = 2; n < 20; ++n) assert(a.receive(b.send(first, n), n, text) == Read::Lost);
        assert(b.requested(a.request(1), id));
        assert(a.receive(b.send(first, 20), 20, text) == Read::Text && text == first);
    }
    for (uint32_t lost = 0; lost < 9; ++lost) { // or an old table would pass for a new one
        WordContext a, b;
        assert(b.receive(a.send(first, 1), 1, text) == Read::Text);
        a.delivered();
        assert(a.receive("\x10\xE0\x01", 1, text) == Read::Lost);
        for (uint32_t n = 0; n < lost; ++n) assert(a.receive(b.send(first, n + 2), n + 2, text) == Read::Lost);
        assert(a.receive(b.send("другое", 20), 20, text) == Read::Text);
        a.send(second, 21); // lost on air
        assert(a.receive(b.send(first, 22), 22, text) == Read::Lost);
    }
    { // A text that somebody held back and released later changes nothing.
        WordContext a, b;
        const auto held = a.send(first, 5);
        const auto next = a.send(second, 6);
        assert(b.receive(next, 6, text) == Read::Text);
        a.delivered();
        assert(b.receive(held, 5, text) == Read::Text && text == first);
        assert(b.receive(a.send(second, 7), 7, text) == Read::Text && text == second);
    }
}

// ---- the dictionaries on the card
std::vector<uint8_t> card, swapped; // the file of tools/make_word_book.py; the same with English in the place of Russian
size_t broken = SIZE_MAX;           // this byte of the card is damaged
bool read_file(const std::vector<uint8_t>& file, uint32_t offset, uint8_t* out, size_t size) {
    assert(offset % WordBook::sector == 0 && size == WordBook::sector && offset + size <= file.size());
    std::copy_n(file.begin() + offset, size, out);
    if (broken >= offset && broken < offset + size) out[broken - offset] ^= 0x01;
    return true;
}
bool read_card(uint32_t offset, uint8_t* out, size_t size) { return read_file(card, offset, out, size); }
bool read_other(uint32_t offset, uint8_t* out, size_t size) { return read_file(swapped, offset, out, size); }
bool bad_card(uint32_t, uint8_t*, size_t) { return false; }
enum Kind { same, other };

WordBook book_of(Kind kind) {
    WordBook b;
    b.open(kind == other ? read_other : read_card, security::sha256, static_cast<uint32_t>(card.size()));
    return b;
}
int language_of(WordBook& book, const std::string& code) {
    for (uint8_t l = 0; l < book.languages(); ++l)
        if (book.code(l) == code) return l;
    return -1;
}

void every_word_has_its_number() {
    WordBook book = book_of(same);
    assert(book.languages() == 60 && language_of(book, "ru") == 0 && card.size() == 68936704);
    unsigned russian = 0, near = 0;
    for (uint8_t l = 0; l < book.languages(); ++l) {
        assert(book.select(l));
        const chat::Alphabet& a = book.alphabet();
        for (size_t i = 0; i < a.size; ++i) // a small letter is its own small letter, and only one capital leads to it
            if (a.low[i] < a.size) {
                assert(a.letters[i] && a.low[a.low[i]] == a.low[i]);
                for (size_t k = 0; k < i; ++k) assert(a.low[k] != a.low[i] || a.low[i] == i || a.low[k] == k);
            }
        if (!l) assert(a.letters == chat::Alphabet::russian().letters && a.low == chat::Alphabet::russian().low);
        const bool all = std::string(book.code(l)) == "ru" || std::string(book.code(l)) == "th";
        for (uint32_t n = l; n < WordBook::all_words; n += all ? 1 : 61) {
            const std::string w = book.word(n);
            if (w.empty()) continue;
            assert(book.find(w) == static_cast<int>(n) && (book.find(w, true) >= 0) == (n < WordBook::near_words));
            russian += !l;
            near += !l && n < WordBook::near_words;
        }
    }
    std::cout << "Dictionaries: " << static_cast<int>(book.languages()) << " languages, Russian " << russian << " words, " << near << " of them near\n";
    assert(russian == 47950 && near == WordBook::near_words);
    assert(book.select(0) && book.word(WordBook::all_words).empty() && book.find(WordContext::to_bytes("жжжжжж")) < 0);
    assert(book.find("") < 0 && book.find(std::string(17, 'a')) < 0 && !book.select(60) && book.ready());
    assert(!book.open(bad_card, security::sha256, static_cast<uint32_t>(card.size())) && !book.ready() && book.find("a") < 0);
    assert(!book.open(read_card, security::sha256, static_cast<uint32_t>(card.size()) - 512) && !book.ready()); // the copy was cut off
}

// Every language: the text is exact, the radio finds the language itself, and the packet is much shorter.
void all_languages() {
    struct Sample { const char* code; unsigned part; std::vector<std::string> texts; }; // at most this part of the text, %
    const std::vector<Sample> samples = {
        {"ru", 34, {"Вы где сейчас?", "Вышли к реке, идём вдоль берега на север", "До моста примерно час, у нас один отстал"}},
        {"en", 58, {"Where are you now?", "We reached the river, walking along the bank to the north", "One of us fell behind, he hurt his leg, no help needed yet"}},
        {"es", 52, {"¿Dónde estáis ahora?", "Hemos llegado al río, vamos por la orilla hacia el norte", "Mañana salimos a las seis de la mañana"}},
        {"de", 55, {"Wo seid ihr jetzt?", "Wir sind am Fluss und gehen am Ufer entlang nach Norden", "Morgen gehen wir um sechs Uhr früh los"}},
        {"fr", 58, {"Où êtes-vous maintenant ?", "Nous sommes arrivés à la rivière, nous allons vers le nord", "Demain nous partons à six heures du matin"}},
        {"pt_br", 55, {"Onde vocês estão agora?", "Chegamos ao rio, vamos pela margem para o norte", "Um de nós ficou para trás, machucou a perna"}},
        {"pl", 52, {"Gdzie teraz jesteście?", "Doszliśmy do rzeki, idziemy brzegiem na północ", "Dobrze, jesteśmy przy moście, czekamy tam na was"}},
        {"tr", 50, {"Şimdi neredesiniz?", "Nehre ulaştık, kıyı boyunca kuzeye yürüyoruz", "Yarın sabah altıda yola çıkıyoruz"}},
        {"vi", 52, {"Bây giờ các bạn đang ở đâu?", "Chúng tôi đã đến sông, đang đi về phía bắc"}},
        {"uk", 38, {"Де ви зараз?", "Ми вийшли до річки, йдемо вздовж берега на північ", "Один відстав, він пошкодив ногу, допомога поки не потрібна"}},
        {"kk", 48, {"Қазір қайдасыңдар?", "Біз өзенге шықтық, солтүстікке қарай жүріп келеміз", "Жарайды, біз көпірдің жанындамыз, сендерді күтеміз"}},
        {"el", 34, {"Πού είστε τώρα;", "Φτάσαμε στο ποτάμι και πάμε προς τον βορρά", "Αύριο φεύγουμε στις έξι το πρωί"}},
        {"ka", 38, {"სად ხართ ახლა?", "მდინარესთან მივედით, ჩრდილოეთით მივდივართ", "კარგი, ხიდთან ვართ და გელოდებით"}},
        {"he", 40, {"איפה אתם עכשיו?", "הגענו לנהר ואנחנו הולכים צפונה", "בסדר, אנחנו ליד הגשר ומחכים לכם שם"}},
        {"ar", 45, {"أين أنتم الآن؟", "وصلنا إلى النهر ونسير نحو الشمال", "غدا سنغادر في السادسة صباحا"}},
        {"hi", 30, {"तुम लोग अभी कहाँ हो?", "हम नदी तक पहुँच गए हैं और उत्तर की ओर जा रहे हैं"}},
        {"th", 25, {"ตอนนี้คุณอยู่ที่ไหน", "ตกลง เราอยู่ที่สะพาน กำลังรอคุณอยู่"}},
        {"ko", 37, {"지금 어디에 있어요?", "강에 도착했어요, 강을 따라 북쪽으로 가고 있어요"}},
        {"zh_cn", 49, {"你们现在在哪里？", "我们到了河边，正沿着河岸往北走", "好的，我们在桥边等你们"}},
        {"ja", 38, {"今どこにいますか？", "川に着きました。川に沿って北へ歩いています", "わかりました。橋のところで待っています"}}};
    WordBook names = book_of(same);
    std::string text;
    for (const Sample& sample : samples) {
        WordBook left = book_of(same), right = book_of(same);
        WordContext a(&left), b(&right);
        assert(b.receive(a.send("Вышли к реке, идём вдоль берега на север", 1), 1, text) == Read::Text); // the id of the card has been told
        a.delivered();
        size_t before = 0, after = 0;
        uint32_t n = 1;
        for (const std::string& line : sample.texts) {
            const std::string wire = a.send(line, ++n);
            assert(b.receive(wire, n, text) == Read::Text && text == line);
            a.delivered();
            const int language = static_cast<uint8_t>(wire[1]) == 0xFA ? wire[2] : 0;
            if (language != language_of(names, sample.code)) std::cout << "  " << sample.code << " taken for " << names.code(static_cast<uint8_t>(language)) << ": " << line << '\n';
            before += line.size();
            after += wire.size();
        }
        std::cout << "  " << sample.code << ": " << before << " -> " << after << " bytes, " << after * 100 / before << " %\n";
        assert(after * 100 <= before * sample.part);
    }
}

// One wrong byte anywhere on the card: the words of that place are not used, and nothing wrong is ever shown.
void damaged_card() {
    const std::vector<std::string> texts = {"Вышли к реке, идём вдоль берега", "We reached the river near the old bridge", "Мы у моста", "Where are you now?"};
    unsigned refused = 0;
    std::string text;
    uint16_t id = 0;
    constexpr size_t language = 2244 * 512;
    for (int run = 0; run < 3000; ++run) {
        WordBook left = book_of(same);
        const size_t part = 1024 + rnd(2) * language; // Russian or English: the beginning, the tables, the near words
        broken = run % 10 ? part + (run % 10 < 3 ? rnd(512) : run % 10 < 6 ? rnd(36 * 512) : rnd(196 * 512)) : rnd(1024);
        WordBook right;
        right.open(read_card, security::sha256, static_cast<uint32_t>(card.size()));
        const size_t place = broken;
        WordContext a(&left), b(&right);
        uint32_t n = 0;
        for (int k = 0; k < 4; ++k) {
            const std::string& line = texts[rnd(4)];
            broken = SIZE_MAX;
            std::string wire = a.send(line, ++n);
            broken = place;
            Read read = b.receive(wire, n, text);
            if (read == Read::Lost) {
                ++refused;
                assert(a.requested(b.request(1), id));
                broken = SIZE_MAX;
                wire = a.send(line, ++n);
                broken = place;
                read = b.receive(wire, n, text);
            }
            assert(read == Read::Text && text == line);
            a.delivered();
        }
    }
    broken = SIZE_MAX;
    std::cout << "Damaged cards: 3000, the words refused " << refused << " times, nothing wrong shown\n";
    assert(refused > 300);
}

void first_words_are_short() {
    WordBook left = book_of(same), right = book_of(same);
    WordContext a(&left), b(&right), plain_a, plain_b;
    std::string text;
    size_t before = 0, without = 0, with = 0;
    for (size_t i = 0; i < chat_sample.size(); ++i) {
        WordContext &from = i % 2 ? b : a, &to = i % 2 ? a : b, &from2 = i % 2 ? plain_b : plain_a, &to2 = i % 2 ? plain_a : plain_b;
        const auto n = static_cast<uint32_t>(i);
        const std::string wire = from.send(chat_sample[i], n), wire2 = from2.send(chat_sample[i], n);
        assert(to.receive(wire, n, text) == Read::Text && text == chat_sample[i]);
        assert(to2.receive(wire2, n, text) == Read::Text && text == chat_sample[i]);
        from.delivered();
        from2.delivered();
        before += chat_sample[i].size();
        without += wire2.size();
        with += wire.size();
    }
    std::cout << "With the dictionary: " << before << " -> " << with << " bytes, without it " << without << '\n';
    assert(with * 100 < without * 80);
    uint32_t last = 100;
    for (const char* s : {"Река", "РЕКА", "рЕка", "Берега, берег.", "что?", "Ёлка и ёлка", "The  bridge", "у  моста", "я и ты"}) {
        ++last;
        assert(b.receive(a.send(s, last), last, text) == Read::Text && text == s);
        a.delivered();
    }
    // A cut packet is never read as something else.
    const std::string wire = a.send("Берега и берег реки", ++last);
    for (size_t n = 1; n < wire.size(); ++n) {
        WordBook book = book_of(same);
        WordContext c(&book);
        if (c.receive(wire.substr(0, n), 1, text) == Read::Text) assert(std::string("Берега и берег реки").compare(0, text.size(), text) == 0);
    }
}

// Who has no such dictionary says so once, and the talk goes on without it.
void different_cards() {
    std::string text;
    uint16_t id = 0;
    const std::string line = "Вышли к реке, идём вдоль берега на север";
    for (int kind = 0; kind < 4; ++kind) {
        WordBook left = book_of(same), right = book_of(kind == 1 ? other : same), none;
        WordContext a(&left), b(kind == 0 ? nullptr : kind == 3 ? &none : &right);
        uint32_t n = 1;
        if (kind == 2) { // the card of B fails in the middle of the talk
            assert(b.receive(a.send(line, n), n, text) == Read::Text);
            a.delivered();
            ++n;
            assert(b.receive(a.send("Завтра вернёмся домой", n), n, text) == Read::Text);
            a.delivered();
            ++n;
            right.close();
        }
        assert(b.receive(a.send("Дорога закрыта, объезжайте через деревню", n), n, text) == Read::Lost);
        assert(a.requested(b.request(3), id) && id == 3);
        for (const char* s : {"Дорога закрыта, объезжайте через деревню", "Нужен врач, сильная боль в животе"}) {
            ++n;
            assert(b.receive(a.send(s, n), n, text) == Read::Text && text == s);
            a.delivered();
            assert(a.receive(b.send(s, n), n, text) == Read::Text && text == s);
            b.delivered();
        }
        // New keys: another card may be in the slot now.
        a.reset();
        WordBook fresh = book_of(same);
        WordContext c(&fresh);
        const std::string wire = a.send(line, 1);
        assert(static_cast<uint8_t>(wire[1]) == 0xFE); // the dictionary is offered again
        assert(c.receive(wire, 1, text) == Read::Text && text == line);
    }
}

// A receipt speaks only about the text it belongs to: here the id of the dictionary has never arrived.
void receipt_of_another_text() {
    WordBook left = book_of(same), right = book_of(other);
    WordContext a(&left), b(&right);
    std::string text;
    a.send("Вышли к реке, идём вдоль берега на север", 1); // lost
    assert(b.receive(a.send("ok 12", 2), 2, text) == Read::Text && text == "ok 12");
    a.delivered();
    assert(b.receive(a.send("Сейчас, завтра", 3), 3, text) == Read::Lost); // both are near, so B has other words there
}

// Random conversation of two radios over a bad link; every lost, repeated, crossed and delayed packet.
void random_conversations() {
    std::vector<std::string> words = {"мост", "река", "Андрей", "помощь", "лагерь", "север", "ждём", "выходим", "Ёлка", "зажгли", "NORD", "camp"};
    const auto [w1, w2] = twins();
    for (const auto& w : {w1, w2, w1, w2}) words.push_back(w);
    WordBook book = book_of(same);
    for (int i = 0; i < 600;) { // half of them Russian, the rest in any language
        assert(book.select(static_cast<uint8_t>(i % 2 ? 0 : rnd(book.languages()))));
        const std::string w = book.word(rnd(3) ? rnd(WordBook::near_words) : rnd(WordBook::all_words));
        std::string text;
        if (!w.empty() && WordContext::from_bytes(w, text, book.alphabet())) words.push_back(text), ++i;
    }
    for (int i = 0; i < 300; ++i) { // enough for many equal places
        std::string w;
        for (unsigned n = 3 + rnd(12); n; --n) (w += static_cast<char>(0xD0)) += static_cast<char>(0xB0 + rnd(16));
        words.push_back(w);
    }
    struct Side {
        WordBook book;
        WordContext words{&book};
        std::string text;     // waits for a receipt
        std::string wire;
        uint32_t counter = 0, wire_counter = 0;
        int left = 0, asked = 0;
        struct Held { uint32_t counter; std::string wire, text; };
        std::vector<Held> old; // can be released later
        std::string lost;
    };
    unsigned shown = 0, requests = 0, referred = 0, coded = 0, from_card = 0;
    for (int run = 0; run < 400; ++run) {
        Side side[2];
        const unsigned cards = rnd(4); // none, one, two equal, two different
        if (cards) side[rnd(2)].book = book_of(same);
        if (cards > 1) side[side[0].book.ready()].book = book_of(cards == 2 ? same : other);
        const int fails_at = rnd(3) ? -1 : static_cast<int>(rnd(300));
        const unsigned loss = rnd(70), pool = 5 + rnd(static_cast<unsigned>(words.size()) - 5);
        for (int step = 0; step < 300; ++step) {
            if (step == fails_at) side[0].book.close();
            const int me = static_cast<int>(rnd(2));
            Side &a = side[me], &b = side[1 - me];
            if (a.left == 0) { // a new message
                a.text.clear();
                for (unsigned n = 1 + rnd(5); n; --n) a.text += (a.text.empty() ? "" : rnd(8) ? " " : rnd(2) ? ", " : "  ") + words[rnd(pool)];
                a.wire_counter = ++a.counter;
                a.wire = a.words.send(a.text, a.wire_counter);
                a.left = 3;
                a.asked = 0;
                a.old.push_back({a.wire_counter, a.wire, a.text});
                ++coded;
                for (char c : a.wire) referred += static_cast<uint8_t>(c) >= 0xE0 && static_cast<uint8_t>(c) <= 0xE3;
                for (char c : a.wire) from_card += static_cast<uint8_t>(c) >= 0xE4 && static_cast<uint8_t>(c) <= 0xF9;
            }
            --a.left;
            if (rnd(100) < loss) continue; // the message is lost
            std::string text;
            Read read = Read::Ignore;
            const bool repeated = b.lost == a.wire;
            if (repeated) read = Read::Lost;
            else read = b.words.receive(a.wire, a.wire_counter, text);
            if (read == Read::Text) {
                assert(text == a.text); // the whole point
                ++shown;
                if (rnd(100) < loss) { // the receipt is lost: the same packet is only acknowledged again
                    while (a.left > 0 && rnd(100) < loss) --a.left;
                    if (a.left <= 0) {
                        a.left = 0;
                        continue;
                    }
                }
                a.words.delivered();
                a.left = 0;
            } else {
                assert(read == Read::Lost); // the newest text is never ignored
                b.lost = a.wire;
                ++requests;
                if (rnd(100) < loss) continue; // the request is lost
                uint16_t id = 0;
                assert(a.words.requested(b.words.request(5), id) && id == 5);
                assert(++a.asked <= 2); // after an answer nothing is left to refer to
                a.wire_counter = ++a.counter;
                a.wire = a.words.send(a.text, a.wire_counter);
                a.old.push_back({a.wire_counter, a.wire, a.text});
                a.left = 3;
            }
            if (rnd(10) == 0 && a.old.size() > 1) { // an old packet is released or repeated
                const auto& held = a.old[rnd(static_cast<unsigned>(a.old.size()) - 1)];
                if (b.words.receive(held.wire, held.counter, text) == Read::Text) assert(text == held.text); // seen or not
            }
        }
    }
    std::cout << "Random conversations: " << coded << " texts, " << referred << " references, " << from_card << " to the card, " << shown
              << " shown exactly, " << requests << " asked again: PASS\n";
    assert(referred > 20000 && requests > 100);
}

} // namespace

int main(int argc, char** argv) {
    std::cout << std::unitbuf; // the last line before a failure must be seen
    assert(argc == 2);
    std::ifstream file(argv[1], std::ios::binary);
    card.assign(std::istreambuf_iterator<char>(file), {});
    swapped = card; // a card made of other lists: another id and other words under the same numbers
    std::swap_ranges(swapped.begin() + 16, swapped.begin() + 32, swapped.begin() + 32);
    constexpr size_t language = 2244 * 512;
    std::swap_ranges(swapped.begin() + 1024, swapped.begin() + 1024 + language, swapped.begin() + 1024 + language);
    table_and_signs();
    sample_conversation();
    doubtful_words_are_not_used();
    every_word_has_its_number();
    first_words_are_short();
    all_languages();
    damaged_card();
    different_cards();
    receipt_of_another_text();
    random_conversations();
}
