#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace chat {

// The letters of one language outside ASCII: byte 0x80 + place on air. `low` is the place of the small letter,
// 0xFF for a sign such as a quotation mark and for an empty place.
struct Alphabet {
    static constexpr size_t size = 66;
    std::array<uint16_t, size> letters{};
    std::array<uint8_t, size> low{};

    // CL-RU of the web page: А-я, Ё, ё. It needs no card.
    static const Alphabet& russian() {
        static const Alphabet a = [] {
            Alphabet r;
            for (uint8_t i = 0; i < 64; ++i) {
                r.letters[i] = static_cast<uint16_t>(0x410 + i);
                r.low[i] = static_cast<uint8_t>(i < 32 ? i + 32 : i);
            }
            r.letters[64] = 0x401, r.letters[65] = 0x451;
            r.low[64] = r.low[65] = 65;
            return r;
        }();
        return a;
    }
};

// Ready dictionaries of many languages on the microSD card, one file made by tools/make_word_book.py. It is the
// same for everybody and holds nothing from the conversations.
//
// The number of a word is its place in the part of its language: 16 bytes each, small letters, one byte per
// letter of the alphabet, zeros at the end. The hash of a word names the sectors it can be in, so finding a word
// takes a few reads and no memory. Every sector is checked before use: the first ones hold hashes of the languages,
// a language holds hashes of its tables, and those hold hashes of the words. The id is the hash of the beginning,
// so equal ids mean equal words, and a damaged or altered card cannot give a wrong one.
class WordBook {
public:
    using Reader = bool (*)(uint32_t offset, uint8_t* out, size_t size);
    using Hash = void (*)(const uint8_t* data, size_t size, uint8_t out[32]);
    using Id = std::array<uint8_t, 8>;
    static constexpr uint32_t near_words = 5120, all_words = near_words + 65536; // a near word has a short number
    static constexpr size_t max_word = 16, sector = 512, top = 2 * sector;

    // False if this is not a dictionary of this version or the file is cut off.
    bool open(Reader reader, Hash hash, uint32_t file_size) {
        reader_ = nullptr;
        languages_ = 0;
        for (Sector* s : {&language_, &table_, &words_}) s->number = nothing;
        std::array<uint8_t, top> head;
        if (!reader(0, head.data(), sector) || !reader(sector, head.data() + sector, sector)) return false;
        const uint32_t n = head[8];
        if (std::memcmp(head.data(), "CLWORDS1", 8) != 0 || n == 0 || n > list_.size() || file_size != top + n * language_sectors * sector) return false;
        for (uint32_t i = 0; i < n; ++i) std::copy_n(head.begin() + 16 + 16 * i, 16, reinterpret_cast<uint8_t*>(&list_[i]));
        uint8_t digest[32];
        hash(head.data(), head.size(), digest);
        std::copy_n(digest, id_.size(), id_.begin());
        reader_ = reader;
        hash_ = hash;
        languages_ = static_cast<uint8_t>(n);
        return true;
    }
    void close() { reader_ = nullptr; }
    bool ready() const { return reader_ != nullptr; }
    const Id& id() const { return id_; }
    uint8_t languages() const { return ready() ? languages_ : uint8_t{0}; }
    const char* code(uint8_t language) const { return list_[language].code; }
    uint8_t script(uint8_t language) const { return list_[language].script; }
    bool spaces(uint8_t language) const { return !(list_[language].flags & 1U); }

    // The language for the calls below. A card that failed once is not asked again until the next start.
    bool select(uint8_t language) {
        if (!ready() || language >= languages_) return false;
        if (!load(language_, top / sector + language * language_sectors, list_[language].hash)) return false;
        for (size_t i = 0; i < Alphabet::size; ++i) {
            alphabet_.letters[i] = static_cast<uint16_t>(language_.data[2 * i] | language_.data[2 * i + 1] << 8U);
            alphabet_.low[i] = language_.data[2 * Alphabet::size + i];
        }
        return true;
    }
    const Alphabet& alphabet() const { return alphabet_; }

    // The number of a word in small letters, -1 if there is no such word. `common`: look only among the near ones.
    int find(const std::string& word, bool common = false) {
        if (word.empty() || word.size() > max_word) return -1;
        const uint32_t h = hash(word);
        for (const uint32_t s : {h % near_sectors, near_sectors + (h >> 8U) % far_sectors}) {
            if (!load_words(s)) return -1;
            for (uint32_t i = 0; i < per_sector; ++i)
                if (at(i) == word) return static_cast<int>(s * per_sector + i);
            if (common) break;
        }
        return -1;
    }
    // Empty if there is no such word or the card does not answer.
    std::string word(uint32_t number) {
        return number < all_words && load_words(number / per_sector) ? at(number % per_sector) : std::string();
    }

    static uint32_t hash(const std::string& word) {
        uint32_t h = 2166136261U;
        for (char c : word) h = (h ^ static_cast<uint8_t>(c)) * 16777619U;
        return h;
    }
    // Languages with the same number are written with the same letters: 0 Latin, 4 Cyrillic, 0x30 Chinese and Japanese...
    static uint8_t script_of(uint32_t code_point) {
        const uint32_t b = code_point >> 8U;
        if (b < 3 || b == 0x1E) return 0;
        return static_cast<uint8_t>(b >= 0x30 && b < 0xA0 ? 0x30U : b >= 0xAC && b < 0xD8 ? 0xACU : std::min<uint32_t>(b, 0xFF));
    }

private:
    static constexpr uint32_t per_sector = sector / max_word, near_sectors = near_words / per_sector,
                              far_sectors = (all_words - near_words) / per_sector, nothing = 0xFFFFFFFFU;
    static constexpr size_t hash_size = 8, hashes = sector / hash_size; // hashes in one sector of a table
    static constexpr uint32_t tables = (near_sectors + far_sectors + hashes - 1) / hashes,
                              language_sectors = 1 + tables + near_sectors + far_sectors;
    static constexpr size_t tables_at = sector - tables * hash_size; // in the first sector of a language
    static_assert(tables_at >= 3 * Alphabet::size, "the alphabet must fit too");

    struct Sector {
        uint32_t number = nothing;
        std::array<uint8_t, sector> data{};
    };
    struct Language {
        char code[6];
        uint8_t script, flags; // bit 0: no spaces between words
        uint8_t hash[hash_size];
    };
    static_assert(sizeof(Language) == 16);

    bool load(Sector& s, uint32_t number, const uint8_t* expected) {
        if (!ready()) return false;
        if (s.number == number) return true;
        uint8_t digest[32];
        s.number = nothing;
        if (reader_(number * sector, s.data.data(), sector)) {
            hash_(s.data.data(), sector, digest);
            if (std::memcmp(digest, expected, hash_size) == 0) s.number = number;
        }
        if (s.number == nothing) close();
        return ready();
    }
    bool load_words(uint32_t s) {
        const uint32_t start = language_.number;
        if (start == nothing) return false;
        return load(table_, start + 1 + s / hashes, language_.data.data() + tables_at + s / hashes * hash_size) &&
               load(words_, start + 1 + tables + s, table_.data.data() + s % hashes * hash_size);
    }
    std::string at(uint32_t i) const {
        const char* p = reinterpret_cast<const char*>(words_.data.data()) + i * max_word;
        size_t n = 0;
        while (n < max_word && p[n]) ++n;
        return std::string(p, n);
    }

    Reader reader_ = nullptr;
    Hash hash_ = nullptr;
    Id id_{};
    uint8_t languages_ = 0;
    std::array<Language, (top - 16) / 16> list_{};
    Alphabet alphabet_{};
    Sector language_, table_, words_;
};

} // namespace chat
