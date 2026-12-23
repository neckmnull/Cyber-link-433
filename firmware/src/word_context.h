#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "chat_protocol.h"
#include "word_book.h"

namespace chat {

// Makes texts shorter before encryption: a Cyrillic letter takes one byte (the CL-RU table of the web
// page), and a word that both radios already have from this conversation takes two. The space between two
// words that go as references is not sent.
//
// Each radio keeps two tables of words, its own and the other's; the place of a word is its hash. A
// reference is allowed only when the other radio is known to have the same word in the same place.
// Every coded text carries the number of the context it was made in. When a radio cannot resolve a
// reference it starts the next context and asks for the text again, so a wrong word is never shown.
// Texts cross on their way, so a reference to a word of the receiver also says which of its texts was
// the last one seen: the receiver may have changed that word since.
//
// With the dictionaries on the microSD card (word_book.h) a word is short from the first time, and the letters
// of every language take one byte. A text that is not Russian names its language. The first text that needs the
// card carries the id of the file. A radio without the same file asks for the text again and says so, and then
// neither side uses the card until the next keys.
class WordContext {
public:
    enum class Read { Text, Lost, Ignore };

    explicit WordContext(WordBook* book = nullptr) : book_(book) {}

    // New keys: the other radio starts from nothing too.
    void reset() {
        clear();
        context_ = 0;
        has_counter_ = false;
        flying_.clear();
        flying_id_ = same_book_ = no_book_ = false;
        last_ = 0;
    }

    uint8_t context() const { return context_; }
    // The same keys go on after a restart, but our tables are gone: the other radio drops its own ones too.
    void restart(uint8_t was) {
        reset();
        context_ = (was + 1U) & 7U;
    }
    // The next text goes as it is.
    void skip() {
        flying_.clear();
        flying_id_ = false;
    }

    // What to encrypt instead of `text` in the packet number `counter`. Remembers the text until
    // delivered() or the next send().
    std::string send(const std::string& text, uint32_t counter) {
        flying_.clear();
        flying_id_ = false;
        uint8_t language = choose(text);
        letters_ = language ? &book_->alphabet() : &Alphabet::russian();
        std::string coded = to_bytes(text, *letters_);
        std::string out = shortest(pieces_of(coded, language, true), language);
        if (out.size() >= text.size()) { // the id of the dictionary may be too long for a short text
            language = 0;
            letters_ = &Alphabet::russian();
            coded = to_bytes(text);
            out = shortest(pieces_of(coded, 0, false), 0);
        }
        if (out.size() >= text.size()) return text; // Latin letters and digits gain nothing
        last_ = language;
        flying_ = words_of(coded);
        flying_id_ = static_cast<uint8_t>(out[header(out)]) == book_id;
        flying_at_ = static_cast<uint16_t>(counter);
        for (const Word& w : flying_) {
            Slot& s = own_[w.at];
            if (!s.is(w.low)) s.set(w.low, s.state == Empty ? Sent : Unsure, flying_at_);
        }
        return out;
    }
    // The receipt came: the other radio has the text.
    void delivered() {
        for (const Word& w : flying_) {
            Slot& s = own_[w.at];
            if (s.is(w.low) && s.state != Known) s.set(w.low, Known, flying_at_);
        }
        flying_.clear();
        if (flying_id_) same_book_ = true;
        flying_id_ = false;
    }

    // `counter` is the number of the packet. A text not newer than the last one was held back or repeated by
    // somebody: the tables have moved on, so it may neither refer to them nor change them.
    Read receive(const std::string& wire, uint32_t counter, std::string& text) {
        const bool late = has_counter_ && counter <= counter_;
        letters_ = &Alphabet::russian();
        if (wire.empty() || (static_cast<uint8_t>(wire[0]) & 0xF0U) != marker) {
            text = wire;
            return Read::Text;
        }
        const uint8_t theirs = static_cast<uint8_t>(wire[0]) & 7U;
        if (!late && is_newer(theirs)) adopt(theirs);
        std::string coded;
        size_t start = 1;
        uint16_t seen = 0;
        const bool with_seen = static_cast<uint8_t>(wire[0]) & 8U;
        if (with_seen) {
            if (wire.size() < 3) return lost(late, theirs);
            seen = static_cast<uint16_t>(static_cast<uint8_t>(wire[1]) | (static_cast<uint8_t>(wire[2]) << 8U));
            start = 3;
        }
        if (start < wire.size() && static_cast<uint8_t>(wire[start]) == book_id) {
            if (!book_ || !book_->ready() || wire.compare(start + 1, book_->id().size(), id_text()) != 0) return no_book(late, theirs);
            same_book_ = true;
            start += 1 + book_->id().size();
        }
        uint8_t language = 0;
        if (start < wire.size() && static_cast<uint8_t>(wire[start]) == language_mark) {
            if (start + 1 >= wire.size()) return lost(late, theirs);
            language = static_cast<uint8_t>(wire[start + 1]);
            if (!book_ || !book_->select(language)) return no_book(late, theirs);
            letters_ = &book_->alphabet();
            start += 2;
        } else if (book_) {
            book_->select(0); // a failure shows up at the first word that needs it
        }
        const bool spaces = language == 0 || book_->spaces(language);
        size_t after_reference = 0; // the place in the packet where the last reference ended
        for (size_t i = start; i < wire.size(); ++i) {
            const uint8_t b = static_cast<uint8_t>(wire[i]);
            uint32_t number = 0;
            bool capital = false;
            if (const size_t n = book_reference(wire, i, number, capital)) {
                std::string word = book_ ? book_->word(number) : std::string();
                if (word.empty()) return no_book(late, theirs);
                if (capital) word[0] = static_cast<char>(upper(static_cast<uint8_t>(word[0])));
                if (spaces && after_reference == i) coded += ' ';
                coded += word;
                i += n - 1;
                after_reference = i + 1;
                continue;
            }
            if (b < first_ref || b > first_ref + 3) {
                const size_t n = b == escape ? 1 + utf8_size(wire, i + 1) : 1;
                if (i + n > wire.size()) return lost(late, theirs);
                coded.append(wire, i, n);
                i += n - 1;
                continue;
            }
            const bool space = spaces && after_reference == i;
            if (late || theirs != context_ || ++i >= wire.size()) return lost(late, theirs);
            const Slot& s = ((b & 2U) ? own_ : peer_)[static_cast<uint8_t>(wire[i])];
            if (!((b & 2U) ? with_seen && had(s, seen) : s.state == Known)) return lost(late, theirs);
            std::string word(s.word.data(), s.size);
            if (b & 1U) word[0] = static_cast<char>(upper(static_cast<uint8_t>(word[0])));
            if (space) coded += ' ';
            coded += word;
            after_reference = i + 1;
        }
        if (!from_bytes(coded, text, *letters_)) return lost(late, theirs);
        if (!late) {
            last_ = language;
            counter_ = counter;
            has_counter_ = true;
            if (theirs == context_) {
                for (const Word& w : words_of(coded)) peer_[w.at].set(w.low, Known, 0);
                seen_ = static_cast<uint16_t>(counter);
            }
        }
        return Read::Text;
    }

    // The request to send message `id` again. Older receivers discard it like the range records.
    std::string request(uint16_t id) const {
        std::string s("\0W1", 3);
        s += static_cast<char>(context_ | (no_book_ ? 8U : 0U));
        s += static_cast<char>(id & 0xFF);
        s += static_cast<char>(id >> 8);
        return s;
    }
    // Moves to the context of the radio that asks. False if this is not such a request.
    bool requested(const std::string& s, uint16_t& id) {
        if (s.size() != 6 || s.compare(0, 3, "\0W1", 3) != 0) return false;
        flying_id_ = false;
        id = static_cast<uint16_t>(static_cast<uint8_t>(s[4]) | (static_cast<uint8_t>(s[5]) << 8));
        if (is_newer(static_cast<uint8_t>(s[3]) & 7U)) adopt(static_cast<uint8_t>(s[3]) & 7U);
        if (static_cast<uint8_t>(s[3]) & 8U) no_book_ = true;
        return true;
    }

    static uint8_t place(const std::string& word) { return place(word, Alphabet::russian()); }
    static uint8_t place(const std::string& word, const Alphabet& a) {
        const uint32_t h = WordBook::hash(lowered(word, a));
        return static_cast<uint8_t>(h ^ (h >> 8U) ^ (h >> 16U) ^ (h >> 24U));
    }
    // CL-RU, the same table as frontend/companion/js/codec_clru.js, or the same with the letters of another language.
    static std::string to_bytes(const std::string& text, const Alphabet& a = Alphabet::russian()) {
        std::string out;
        for (size_t i = 0; i < text.size();) {
            const size_t n = utf8_size(text, i);
            const uint32_t cp = code_point(text, i, n);
            if (cp < 0x80) out += static_cast<char>(cp);
            else if (const auto it = std::find(a.letters.begin(), a.letters.end(), cp); it != a.letters.end())
                out += static_cast<char>(0x80 + (it - a.letters.begin()));
            else if (const uint8_t b = sign(cp)) out += static_cast<char>(b);
            else (out += static_cast<char>(escape)).append(text, i, n);
            i += n;
        }
        return out;
    }
    static bool from_bytes(const std::string& bytes, std::string& text, const Alphabet& a = Alphabet::russian()) {
        text.clear();
        for (size_t i = 0; i < bytes.size(); ++i) {
            const uint8_t b = static_cast<uint8_t>(bytes[i]);
            if (b == escape) {
                const size_t n = utf8_size(bytes, i + 1);
                if (i + n >= bytes.size()) return false;
                text.append(bytes, i + 1, n);
                i += n;
            } else if (b < 0x80) {
                text += static_cast<char>(b);
            } else {
                const size_t k = b - 0x80U;
                const uint32_t cp = k < Alphabet::size ? a.letters[k] : k - Alphabet::size < signs.size() ? signs[k - Alphabet::size] : 0;
                if (cp == 0) return false;
                if (cp >= 0x800) text += static_cast<char>(0xE0U | (cp >> 12U));
                text += static_cast<char>((cp >= 0x800 ? 0x80U : 0xC0U) | ((cp >> 6U) & (cp >= 0x800 ? 0x3FU : 0x1FU)));
                text += static_cast<char>(0x80U | (cp & 0x3FU));
            }
        }
        return true;
    }

private:
    static constexpr uint8_t marker = 0x10; // 0x10-0x1F: not allowed in a plain text; bit 3: `seen` follows
    static constexpr uint8_t first_ref = 0xE0; // bit 0: capital letter, bit 1: a word of the receiver
    static constexpr uint8_t near_big = 0xCB, near_small = 0xE4, far_small = 0xF8, far_big = 0xF9; // words of the dictionary
    static constexpr uint8_t book_id = 0xFE, language_mark = 0xFA; // only right after the header, in this order
    static constexpr uint8_t escape = 0xFF;
    static constexpr size_t min_word = 4, max_word = 14;
    static constexpr std::array<uint32_t, 9> signs = {0xAB, 0xBB, 0x2014, 0x2013, 0x2026, 0x2116, 0xB0, 0xB1, 0xB7};

    // Known: the other radio has this word here. Sent: it has this word or none. Unsure: it may have
    // an older word instead.
    enum State : uint8_t { Empty, Sent, Unsure, Known };
    struct Slot {
        std::array<char, max_word> word{};
        uint8_t size = 0;
        State state = Empty;
        uint16_t at = 0; // number of the packet that brought the word to this state
        bool is(const std::string& w) const { return size == w.size() && !std::memcmp(word.data(), w.data(), size); }
        void set(const std::string& w, State s, uint16_t counter) {
            std::copy(w.begin(), w.end(), word.begin());
            size = static_cast<uint8_t>(w.size());
            state = s;
            at = counter;
        }
    };
    // Did the other radio have this word of ours when it had seen our packet `seen`?
    static bool had(const Slot& s, uint16_t seen) {
        if (s.state == Known) return static_cast<int16_t>(seen - s.at) >= 0;
        // Not confirmed: it can only mean this word if exactly that packet has arrived. After a restart our tables are
        // empty and those of the other radio are not.
        return (s.state == Sent || s.state == Unsure) && seen == s.at;
    }
    using Table = std::array<Slot, 256>;
    struct Word {
        uint8_t at; // the place in a table
        std::string low;
    };
    struct Piece {
        std::string text;
        bool word;
        int number; // in the dictionary
    };

    bool is_newer(uint8_t other) const { return ((other - context_) & 7U) - 1U < 4U; }
    void clear() {
        own_ = {};
        peer_ = {};
    }
    void adopt(uint8_t context) {
        clear();
        context_ = context;
    }
    Read lost(bool late, uint8_t theirs) {
        if (late) return Read::Ignore; // its sender gave it up long ago
        // An older context means that our last request did not arrive: ask again, there is nothing new to drop.
        if (theirs == context_) adopt((context_ + 1U) & 7U);
        return Read::Lost;
    }
    Read no_book(bool late, uint8_t theirs) {
        no_book_ = true;
        return lost(late, theirs);
    }
    std::string id_text() const { return std::string(reinterpret_cast<const char*>(book_->id().data()), book_->id().size()); }
    static size_t header(const std::string& out) { return static_cast<uint8_t>(out[0]) & 8U ? 3 : 1; }

    // The size of the reference to the dictionary at wire[i], 0 if it is something else.
    static size_t book_reference(const std::string& wire, size_t i, uint32_t& number, bool& capital) {
        const auto byte = [&](size_t k) { return static_cast<uint32_t>(static_cast<uint8_t>(wire[i + k])); };
        constexpr uint32_t leads = WordBook::near_words / 256;
        const uint32_t b = byte(0), left = static_cast<uint32_t>(wire.size() - i);
        capital = b == far_big || b - near_big < leads;
        if (b == far_small || b == far_big) {
            if (left < 3) return 0;
            number = WordBook::near_words + (byte(1) << 8U | byte(2));
            return 3;
        }
        const uint32_t lead = b - (capital ? near_big : near_small);
        if (lead >= leads || left < 2) return 0;
        number = lead << 8U | byte(1);
        return 2;
    }

    static size_t utf8_size(const std::string& s, size_t i) {
        const uint8_t b = i < s.size() ? static_cast<uint8_t>(s[i]) : 0;
        return b < 0xC0 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
    }
    static uint32_t code_point(const std::string& s, size_t i, size_t n) {
        uint32_t cp = static_cast<uint8_t>(s[i]);
        if (n > 1) cp &= 0x7FU >> n;
        for (size_t k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6U) | (static_cast<uint8_t>(s[i + k]) & 0x3FU);
        return cp;
    }
    static uint8_t sign(uint32_t cp) {
        const auto it = std::find(signs.begin(), signs.end(), cp);
        return it == signs.end() ? 0 : static_cast<uint8_t>(0x80 + Alphabet::size + (it - signs.begin()));
    }
    // The place in the alphabet, or its size if the byte is something else.
    static size_t index(uint8_t b) { return b >= 0x80 && b < 0x80 + Alphabet::size ? b - 0x80U : Alphabet::size; }
    static uint8_t lower(uint8_t b, const Alphabet& a) {
        const size_t k = index(b);
        if (k < Alphabet::size) return a.low[k] < Alphabet::size ? static_cast<uint8_t>(0x80 + a.low[k]) : b;
        return b >= 'A' && b <= 'Z' ? static_cast<uint8_t>(b + 0x20) : b;
    }
    uint8_t upper(uint8_t b) const {
        const size_t k = index(b);
        for (size_t i = 0; k < Alphabet::size && i < Alphabet::size; ++i)
            if (i != k && letters_->low[i] == k) return static_cast<uint8_t>(0x80 + i);
        return b >= 'a' && b <= 'z' ? static_cast<uint8_t>(b - 0x20) : b;
    }
    // How many bytes the letter at coded[i] takes, 0 if it is not a letter. Chinese, Japanese and Korean have more
    // letters than an alphabet has places, so theirs may also stand in UTF-8 after `escape`.
    static size_t letter(const std::string& coded, size_t i, const Alphabet& a) {
        const uint8_t b = static_cast<uint8_t>(coded[i]);
        const size_t k = index(b);
        if ((b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z') || (k < Alphabet::size && a.low[k] < Alphabet::size)) return 1;
        const size_t n = b == escape ? utf8_size(coded, i + 1) : 0;
        if (n != 3 || i + 3 >= coded.size()) return 0;
        const uint32_t cp = code_point(coded, i + 1, n);
        return cp >= 0x3040 && cp < 0xD7A4 ? 4 : 0;
    }
    static std::string lowered(std::string w, const Alphabet& a) {
        for (char& c : w) c = static_cast<char>(lower(static_cast<uint8_t>(c), a));
        return w;
    }

    // Splits coded bytes into words and everything between them.
    template <class Visit>
    void walk(const std::string& coded, Visit visit) const {
        for (size_t i = 0; i < coded.size();) {
            size_t end = i;
            while (end < coded.size()) {
                const size_t n = letter(coded, end, *letters_);
                if (!n) break;
                end += n;
            }
            const bool word = end > i;
            if (!word) end = std::min(coded.size(), i + (static_cast<uint8_t>(coded[i]) == escape ? 1 + utf8_size(coded, i + 1) : 1));
            visit(coded.substr(i, end - i), word);
            i = end;
        }
    }
    std::vector<Word> words_of(const std::string& coded) const {
        std::vector<Word> out;
        walk(coded, [&](const std::string& piece, bool word) {
            if (word && piece.size() >= min_word && piece.size() <= max_word) out.push_back({place(piece, *letters_), lowered(piece, *letters_)});
        });
        return out;
    }

    // The words of the text with their numbers in the dictionary of the language that is selected in the book.
    std::vector<Piece> pieces_of(const std::string& coded, uint8_t language, bool with_book, bool common = false) {
        std::vector<Piece> out;
        with_book = with_book && book_ && !no_book_ && book_->ready();
        const auto find = [&](const std::string& w) { return with_book ? book_->find(lowered(w, *letters_), common) : -1; };
        walk(coded, [&](const std::string& piece, bool word) {
            if (!word || !language || book_->spaces(language)) {
                out.push_back({piece, word, word ? find(piece) : -1});
                return;
            }
            // No spaces between the words: the longest one that the dictionary has, up to eight letters.
            for (size_t i = 0; i < piece.size();) {
                std::array<size_t, 9> ends{i};
                size_t n = 0;
                while (n < 8 && ends[n] < piece.size() && ends[n] - i < WordBook::max_word) ends[n + 1] = ends[n] + letter(piece, ends[n], *letters_), ++n;
                int number = -1;
                while (n && (number = find(piece.substr(i, ends[n] - i))) < 0 && n > 1) --n;
                out.push_back({piece.substr(i, ends[n] - i), true, number});
                i = ends[n];
            }
        });
        return out;
    }
    // The language that makes the beginning of the text the shortest; it is selected in the book. A wrong guess
    // only costs some bytes.
    uint8_t choose(const std::string& text) {
        if (!book_ || no_book_ || !book_->ready()) return 0;
        const uint8_t count = book_->languages();
        uint8_t script = 0;
        for (size_t i = 0; i < text.size() && !script;) {
            const size_t n = utf8_size(text, i);
            const uint8_t s = WordBook::script_of(code_point(text, i, n));
            for (uint8_t l = 0; l < count; ++l)
                if (book_->script(l) == s) script = s;
            i += n;
        }
        size_t end = text.size();
        if (end > 40) {
            end = 40;
            while (end < text.size() && (static_cast<uint8_t>(text[end]) & 0xC0U) == 0x80U) ++end;
            if (const size_t space = text.rfind(' ', end); space != std::string::npos && space > 0) end = space;
        }
        const std::string start = text.substr(0, end);
        uint8_t best = 0;
        size_t least = SIZE_MAX;
        for (int k = -1; k < count; ++k) { // the language of the last text comes first
            const uint8_t l = k < 0 ? last_ : static_cast<uint8_t>(k);
            if (l >= count || (k >= 0 && l == last_) || book_->script(l) != script) continue;
            if (!book_->select(l)) return 0;
            letters_ = &book_->alphabet();
            size_t covered = 0, all = 0, bytes = 0;
            for (const Piece& p : pieces_of(to_bytes(start, *letters_), l, true, k >= 0)) { // of the others only the common words
                bytes += p.number >= 0 ? 2 : p.text.size();
                if (!p.word) continue;
                all += p.text.size();
                covered += p.number >= 0 ? p.text.size() : 0;
            }
            if (bytes < least) least = bytes, best = l;
            if (!all || (k < 0 && covered * 3 >= all * 2)) break;
        }
        return book_->select(best) ? best : uint8_t{0};
    }

    std::string shortest(const std::vector<Piece>& pieces, uint8_t language) const {
        const std::string out = write(pieces, language, false), both = write(pieces, language, true);
        return both.size() < out.size() ? both : out;
    }
    std::string write(const std::vector<Piece>& pieces, uint8_t language, bool their_words) const {
        std::string out(1, static_cast<char>(marker | context_));
        if (their_words) {
            out[0] = static_cast<char>(out[0] | 8);
            out += static_cast<char>(seen_ & 0xFF);
            out += static_cast<char>(seen_ >> 8U);
        }
        const size_t start = out.size(), n = pieces.size();
        const bool spaces = language == 0 || book_->spaces(language);
        std::vector<Reference> refs;
        for (const Piece& p : pieces) refs.push_back(reference(p, their_words));

        // way[i][r]: the shortest way through the first i pieces; r: the last of them is a reference. Two
        // references in a row mean a space between them, so a short word may be worth a reference or not.
        struct Step { size_t bytes; uint8_t taken; bool was; };
        constexpr size_t never = 0xFFFFFF;
        std::vector<std::array<Step, 2>> way(n + 1, {Step{never, 0, false}, Step{never, 0, false}});
        way[0][0].bytes = 0;
        const auto go = [&](size_t i, bool r, uint8_t taken, bool to, size_t bytes) {
            Step& next = way[i + taken][to];
            if (way[i][r].bytes + bytes < next.bytes) next = {way[i][r].bytes + bytes, taken, r};
        };
        for (size_t i = 0; i < n; ++i)
            for (const bool r : {false, true}) {
                if (way[i][r].bytes >= never) continue;
                go(i, r, 1, false, pieces[i].text.size());
                if (refs[i].size) go(i, r, 1, true, refs[i].size);
                if (r && spaces && pieces[i].text == " " && i + 1 < n && refs[i + 1].size) go(i, r, 2, true, refs[i + 1].size);
            }
        std::vector<bool> as_ref(n), sent(n, true);
        for (size_t i = n, r = way[n][1].bytes < way[n][0].bytes; i > 0;) {
            const Step& s = way[i][r];
            as_ref[i - 1] = r;
            if (s.taken == 2) sent[i - 2] = false;
            i -= s.taken;
            r = s.was;
        }
        bool with_book = language != 0;
        for (size_t i = 0; i < n; ++i) {
            if (!sent[i]) continue;
            if (as_ref[i]) out.append(refs[i].bytes.data(), refs[i].size);
            else out += pieces[i].text;
            with_book = with_book || (as_ref[i] && refs[i].from_book);
        }
        if (language) out.insert(start, {static_cast<char>(language_mark), static_cast<char>(language)});
        if (with_book && !same_book_) out.insert(start, static_cast<char>(book_id) + id_text());
        return out;
    }
    struct Reference {
        std::array<char, 3> bytes{};
        size_t size = 0; // 0: only as it is
        bool from_book = false;
    };
    Reference reference(const Piece& p, bool their_words) const {
        Reference r;
        if (!p.word) return r;
        const std::string low = lowered(p.text, *letters_);
        const bool capital = p.text[0] != low[0];
        if (p.text.compare(1, std::string::npos, low, 1, std::string::npos) != 0) return r; // ABC, aBc
        const uint32_t number = static_cast<uint32_t>(p.number), rest = number - WordBook::near_words;
        std::string shared;
        if (p.number >= 0 && number < WordBook::near_words) {
            r = {{static_cast<char>((capital ? near_big : near_small) + (number >> 8U)), static_cast<char>(number & 0xFFU)}, 2, true};
        } else if (refer(low, capital, their_words, shared)) {
            r = {{shared[0], shared[1]}, 2, false};
        } else if (p.number >= 0) {
            r = {{static_cast<char>(capital ? far_big : far_small), static_cast<char>(rest >> 8U), static_cast<char>(rest & 0xFFU)}, 3, true};
        }
        return r;
    }
    bool refer(const std::string& low, bool capital, bool their_words, std::string& out) const {
        if (low.size() < min_word || low.size() > max_word) return false;
        const uint8_t at = place(low, *letters_);
        const bool mine = own_[at].state == Known && own_[at].is(low);
        if (!mine && !(their_words && peer_[at].state == Known && peer_[at].is(low))) return false;
        out += static_cast<char>(first_ref | (mine ? 0U : 2U) | (capital ? 1U : 0U));
        out += static_cast<char>(at);
        return true;
    }

    Table own_{}, peer_{};
    std::vector<Word> flying_; // of the text that waits for its receipt
    uint16_t flying_at_ = 0;
    bool flying_id_ = false; // it carries the id of the dictionary
    WordBook* book_;
    const Alphabet* letters_ = &Alphabet::russian(); // of the text in work
    uint8_t last_ = 0;       // the language of the last text, sent or received
    bool same_book_ = false; // the other radio has our dictionary
    bool no_book_ = false;   // it has not, or our card does not answer
    uint16_t seen_ = 0; // the last text of the other radio in the table
    uint8_t context_ = 0;
    bool has_counter_ = false;
    uint32_t counter_ = 0;
};

} // namespace chat
