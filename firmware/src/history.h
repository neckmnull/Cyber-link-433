#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include "card.h"
#include "chat_protocol.h"
#include "radio_events.h"
#include "security_core.h"

namespace chat {

// The talk on the microSD card or in the flash, one sector per entry: a power cut leaves an entry either old or new.
// The first sector of a file holds the keys of the talk at that time. Every sector carries its own key, wrapped by the key of the vault. The radio takes a new one with every PIN and every
// lock, so a locked radio goes on writing but cannot read what was there before.
// shortcut: a new entry also updates the directory of the card, reserve the place ahead if power cuts damage cards.
class History {
public:
#ifndef HISTORY_PER_FILE
    static constexpr uint32_t per_file = 700; // two such files fit in the flash with room to spare
#else
    static constexpr uint32_t per_file = HISTORY_PER_FILE;
#endif
    // Strangers can send any number of open SOS signals, and a text with a timer must not outlive it.
    static bool wanted(const ChatEntry& entry) { return !entry.beacon() && entry.text.compare(0, 4, "@TTL") != 0; }

    // Every set of keys has a file of its own, so a card from another radio loses nothing. The salt is not secret.
    void belongs_to(const std::array<uint8_t, 16>& salt) {
        std::snprintf(name_, sizeof(name_), "%02X%02X%02X%02X", salt[0], salt[1], salt[2], salt[3]);
    }

    bool ready() const { return ready_; }
    // Entries are numbered through all files, from first() to count() - 1; what was before is gone.
    uint32_t first() const { return first_; }
    uint32_t count() const { return count_; }
    uint32_t file() const { return file_; }

    bool open() {
        uint32_t oldest = 0, size = 0;
        if (!name_[0] || !card::history_files(name_, oldest, file_) || !card::history_open(name_, file_, size)) return false;
        first_ = oldest * per_file;
        count_ = file_ * per_file + (size < sizeof(Record) ? 0 : std::min<uint32_t>(size / sizeof(Record) - 1, per_file));
        return true;
    }

    // After open(): entries from now on are written under a new key.
    void renew(const security::Key32& master) {
        security::fill_random(key_.data(), key_.size());
        security::fill_random(record_.key_nonce.data(), record_.key_nonce.size());
        ready_ = security::aes256_ccm_encrypt(master, record_.key_nonce, key_label, sizeof(key_label), key_.data(), key_.size(),
                                              record_.key.data(), record_.key_tag, sizeof(record_.key_tag));
    }

    void close() {
        ready_ = false;
        security::secure_zero(key_.data(), key_.size());
    }

    void remove() {
        close();
        if (name_[0]) card::history_remove(name_);
    }

    // After renew(): what the flash has kept while the card was away goes behind the entries of the card.
    // shortcut: a power cut in the middle shows some of it twice, remember the place if that ever matters.
    bool take_spare(const security::Key32& master) {
        uint32_t oldest = 0, newest = 0;
        if (!card::spare_files(oldest, newest)) return true;
        Record record;
        const auto load = [&](uint32_t file, uint32_t sector) {
            return card::spare_read(file, sector * sizeof(Record), reinterpret_cast<uint8_t*>(&record), sizeof(Record));
        };
        for (uint32_t file = oldest; file <= newest; ++file) {
            for (uint32_t sector = 1; sector <= per_file && load(file, sector); ++sector) {
                Plain plain{};
                ChatEntry entry;
                unpack(plain, open_record(master, record, sector, plain), entry);
                if (!entry.text.empty() && !write(entry)) return false;
            }
        }
        // Its keys of the talk are newer than those on the card.
        if (load(newest, 0) || (newest > oldest && load(newest - 1, 0)))
            if (!card::history_write(file_, 0, reinterpret_cast<const uint8_t*>(&record), sizeof(Record))) return false;
        card::spare_remove();
        return true;
    }

    // The first time it gets a place at the end, later it is written over the old one.
    bool write(ChatEntry& entry) {
        const uint32_t place = entry.place == ChatEntry::nowhere ? count_ : entry.place;
        if (place < first_) return entry.saved = true; // its file is gone already
        if (place == count_ && place / per_file != file_ && !next_file()) return false;
        Plain plain{};
        plain[0] = static_cast<uint8_t>(entry.id);
        plain[1] = static_cast<uint8_t>(entry.id >> 8);
        plain[2] = static_cast<uint8_t>(std::find(std::begin(states), std::end(states), entry.status) - std::begin(states));
        if (entry.open) plain[2] |= 0x80U;
        plain[3] = static_cast<uint8_t>(std::min(entry.text.size(), max_text));
        std::memcpy(plain.data() + 4, entry.text.data(), plain[3]);
        if (entry.group) {
            uint8_t* more = plain.data() + 4 + max_text;
            more[0] = 1;
            more[1] = entry.got;
            more[2] = entry.of;
            more[3] = static_cast<uint8_t>(std::min(entry.who.size(), max_name));
            std::memcpy(more + 4, entry.who.data(), more[3]);
        }
        if (!put(place / per_file, place % per_file + 1, plain)) return false;
        if (place == count_) ++count_;
        entry.place = place;
        entry.saved = true;
        return true;
    }

    // False: the card does not answer. A damaged entry has an empty text.
    static bool read(const security::Key32& master, uint32_t place, ChatEntry& entry) {
        entry = {};
        Plain plain{};
        bool good = false;
        if (!get(master, place / per_file, place % per_file + 1, plain, good)) return false;
        unpack(plain, good, entry);
        if (good) entry.place = place;
        return true;
    }

    template <class Keys>
    bool write_keys(const Keys& keys) {
        static_assert(sizeof(Keys) <= sizeof(Record::body));
        Plain plain{};
        std::memcpy(plain.data(), &keys, sizeof(Keys));
        return put(file_, 0, plain);
    }
    template <class Keys>
    bool read_keys(const security::Key32& master, Keys& keys) const {
        Plain plain{};
        bool good = false;
        get(master, file_, 0, plain, good);
        if (!good && file_ * per_file > first_) get(master, file_ - 1, 0, plain, good); // the power went right after a new file
        if (!good) return false;
        std::memcpy(&keys, plain.data(), sizeof(Keys));
        security::secure_zero(plain.data(), plain.size());
        return true;
    }

private:
    static constexpr size_t max_name = 16;
    struct Record {
        security::Nonce13 key_nonce;
        security::Key32 key;
        uint8_t key_tag[16];
        security::Nonce13 nonce;
        uint8_t tag[16];
        std::array<uint8_t, 512 - 13 - 32 - 16 - 13 - 16> body;
    };
    static_assert(sizeof(Record) == 512 && max_text + 8 + max_name <= sizeof(Record::body) && max_text < 256);

    using Plain = std::array<uint8_t, sizeof(Record::body)>;

    static void unpack(Plain& plain, bool good, ChatEntry& entry) {
        const uint8_t state = plain[2] & 0x7FU;
        if (good && state < std::size(states) && plain[3] <= max_text) {
            entry.id = static_cast<uint16_t>(plain[0] | plain[1] << 8);
            entry.status = state == 0 ? "unknown" : states[state]; // the radio stopped before the answer
            entry.text.assign(reinterpret_cast<const char*>(plain.data() + 4), plain[3]);
            entry.open = (plain[2] & 0x80U) != 0;
            const uint8_t* more = plain.data() + 4 + max_text;
            entry.group = more[0] == 1;
            if (entry.group && more[3] <= max_name) {
                entry.got = more[1];
                entry.of = more[2];
                entry.who.assign(reinterpret_cast<const char*>(more + 4), more[3]);
            }
            entry.saved = entry.old = true;
        }
        security::secure_zero(plain.data(), plain.size());
    }

    bool next_file() {
        uint32_t size = 0, oldest = 0, newest = 0;
        if (file_ >= 999 || !card::history_open(name_, file_ + 1, size)) return false;
        ++file_;
        // The flash has given up the oldest one.
        if (!card::history_files(name_, oldest, newest) || !card::history_open(name_, file_, size)) return false;
        first_ = oldest * per_file;
        return true;
    }

    bool put(uint32_t file, uint32_t sector, Plain& plain) {
        security::fill_random(record_.nonce.data(), record_.nonce.size());
        const auto label = sector_label(sector);
        const bool ok = security::aes256_ccm_encrypt(key_, record_.nonce, label.data(), label.size(), plain.data(), plain.size(),
                                                     record_.body.data(), record_.tag, sizeof(record_.tag)) &&
                        card::history_write(file, sector * sizeof(Record), reinterpret_cast<const uint8_t*>(&record_), sizeof(Record));
        security::secure_zero(plain.data(), plain.size());
        return ok;
    }

    static bool get(const security::Key32& master, uint32_t file, uint32_t sector, Plain& plain, bool& good) {
        Record record;
        if (!card::history_read(file, sector * sizeof(Record), reinterpret_cast<uint8_t*>(&record), sizeof(Record))) return false;
        good = open_record(master, record, sector, plain);
        return true;
    }

    static bool open_record(const security::Key32& master, const Record& record, uint32_t sector, Plain& plain) {
        security::Key32 key{};
        const auto label = sector_label(sector);
        const bool good = security::aes256_ccm_decrypt(master, record.key_nonce, key_label, sizeof(key_label), record.key.data(), key.size(),
                                            record.key_tag, sizeof(record.key_tag), key.data()) &&
               security::aes256_ccm_decrypt(key, record.nonce, label.data(), label.size(), record.body.data(), plain.size(),
                                            record.tag, sizeof(record.tag), plain.data());
        security::secure_zero(key.data(), key.size());
        return good;
    }

    static constexpr const char* states[] = {"tx_wait", "tx_ack", "tx_fail", "rx", "unknown", "tx_part"};
    static constexpr uint8_t key_label[] = {'S', 'M', 'H', 'K'};
    static std::array<uint8_t, 8> sector_label(uint32_t sector) {
        return {'S', 'M', 'H', 'E', static_cast<uint8_t>(sector), static_cast<uint8_t>(sector >> 8),
                static_cast<uint8_t>(sector >> 16), static_cast<uint8_t>(sector >> 24)};
    }

    char name_[9] = {}; // the files have numbers behind it
    bool ready_ = false;
    uint32_t first_ = 0, count_ = 0, file_ = 0;
    security::Key32 key_{};
    Record record_{}; // begins with the wrapped key_
};

} // namespace chat
