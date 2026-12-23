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

// The whole talk on the microSD card, one sector per entry: a power cut leaves an entry either old or new.
// The first sector holds the present keys of the talk. Every sector carries its own key, wrapped by the key of the vault. The radio takes a new one with every PIN and every
// lock, so a locked radio goes on writing but cannot read what was there before.
// shortcut: a new entry also updates the directory of the card, reserve the place ahead if power cuts damage cards.
class History {
public:
    // Strangers can send any number of open SOS signals, and a text with a timer must not outlive it.
    static bool wanted(const ChatEntry& entry) { return !entry.beacon() && entry.text.compare(0, 4, "@TTL") != 0; }

    // Every set of keys has a file of its own, so a card from another radio loses nothing. The salt is not secret.
    void belongs_to(const std::array<uint8_t, 16>& salt) {
        std::snprintf(name_, sizeof(name_), "%02X%02X%02X%02X.LOG", salt[0], salt[1], salt[2], salt[3]);
    }

    bool ready() const { return ready_; }
    uint32_t count() const { return count_; }

    bool open() {
        uint32_t size = 0;
        if (!name_[0] || !card::history_open(name_, size)) return false;
        count_ = size < sizeof(Record) ? 0 : size / sizeof(Record) - 1;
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

    // The first time it gets a place at the end, later it is written over the old one.
    bool write(ChatEntry& entry) {
        const uint32_t place = entry.place == ChatEntry::nowhere ? count_ : entry.place;
        if (place >= max_entries) return false;
        Plain plain{};
        plain[0] = static_cast<uint8_t>(entry.id);
        plain[1] = static_cast<uint8_t>(entry.id >> 8);
        plain[2] = static_cast<uint8_t>(std::find(std::begin(states), std::end(states), entry.status) - std::begin(states));
        if (entry.open) plain[2] |= 0x80U;
        plain[3] = static_cast<uint8_t>(std::min(entry.text.size(), max_text));
        std::memcpy(plain.data() + 4, entry.text.data(), plain[3]);
        if (!put(place + 1, plain)) return false;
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
        if (!get(master, place + 1, plain, good)) return false;
        const uint8_t state = plain[2] & 0x7FU;
        if (good && state < std::size(states) && plain[3] <= max_text) {
            entry.id = static_cast<uint16_t>(plain[0] | plain[1] << 8);
            entry.status = state == 0 ? "unknown" : states[state]; // the radio stopped before the answer
            entry.text.assign(reinterpret_cast<const char*>(plain.data() + 4), plain[3]);
            entry.open = (plain[2] & 0x80U) != 0;
            entry.place = place;
            entry.saved = entry.old = true;
        }
        security::secure_zero(plain.data(), plain.size());
        return true;
    }

    template <class Keys>
    bool write_keys(const Keys& keys) {
        static_assert(sizeof(Keys) <= sizeof(Record::body));
        Plain plain{};
        std::memcpy(plain.data(), &keys, sizeof(Keys));
        return put(0, plain);
    }
    template <class Keys>
    static bool read_keys(const security::Key32& master, Keys& keys) {
        Plain plain{};
        bool good = false;
        if (!get(master, 0, plain, good) || !good) return false;
        std::memcpy(&keys, plain.data(), sizeof(Keys));
        security::secure_zero(plain.data(), plain.size());
        return true;
    }

private:
    struct Record {
        security::Nonce13 key_nonce;
        security::Key32 key;
        uint8_t key_tag[16];
        security::Nonce13 nonce;
        uint8_t tag[16];
        std::array<uint8_t, 512 - 13 - 32 - 16 - 13 - 16> body;
    };
    static_assert(sizeof(Record) == 512 && max_text + 4 <= sizeof(Record::body) && max_text < 256);

    using Plain = std::array<uint8_t, sizeof(Record::body)>;

    bool put(uint32_t sector, Plain& plain) {
        security::fill_random(record_.nonce.data(), record_.nonce.size());
        const auto label = sector_label(sector);
        const bool ok = security::aes256_ccm_encrypt(key_, record_.nonce, label.data(), label.size(), plain.data(), plain.size(),
                                                     record_.body.data(), record_.tag, sizeof(record_.tag)) &&
                        card::history_write(sector * sizeof(Record), reinterpret_cast<const uint8_t*>(&record_), sizeof(Record));
        security::secure_zero(plain.data(), plain.size());
        return ok;
    }

    static bool get(const security::Key32& master, uint32_t sector, Plain& plain, bool& good) {
        Record record;
        if (!card::history_read(sector * sizeof(Record), reinterpret_cast<uint8_t*>(&record), sizeof(Record))) return false;
        security::Key32 key{};
        const auto label = sector_label(sector);
        good = security::aes256_ccm_decrypt(master, record.key_nonce, key_label, sizeof(key_label), record.key.data(), key.size(),
                                            record.key_tag, sizeof(record.key_tag), key.data()) &&
               security::aes256_ccm_decrypt(key, record.nonce, label.data(), label.size(), record.body.data(), plain.size(),
                                            record.tag, sizeof(record.tag), plain.data());
        security::secure_zero(key.data(), key.size());
        return true;
    }

    static constexpr uint32_t max_entries = 0x7FFFFFFF / 512 - 1;
    static constexpr const char* states[] = {"tx_wait", "tx_ack", "tx_fail", "rx", "unknown"};
    static constexpr uint8_t key_label[] = {'S', 'M', 'H', 'K'};
    static std::array<uint8_t, 8> sector_label(uint32_t sector) {
        return {'S', 'M', 'H', 'E', static_cast<uint8_t>(sector), static_cast<uint8_t>(sector >> 8),
                static_cast<uint8_t>(sector >> 16), static_cast<uint8_t>(sector >> 24)};
    }

    char name_[13] = {}; // 8.3
    bool ready_ = false;
    uint32_t count_ = 0;
    security::Key32 key_{};
    Record record_{}; // begins with the wrapped key_
};

} // namespace chat
