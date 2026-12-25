#pragma once

#include <algorithm>
#include <atomic>
#include <deque>
#include "chat_protocol.h"
#include "radio_hal.h"
#include "security_core.h"

namespace chat {

struct ChatEntry {
    uint16_t id;
    std::string text;
    std::string status;
    static constexpr uint32_t nowhere = 0xFFFFFFFF;
    uint32_t place = nowhere; // its number on the microSD card
    bool saved = false;       // the card has this status too
    bool old = false;         // from before the radio was switched on
    bool open = false;        // went on air without encryption, in the callsign mode
    bool group = false;
    uint8_t got = 0, of = 0;  // how many members have confirmed our text
    std::string who = {};     // the member that has sent it, "" for our own
    uint32_t at_ms = 0;       // local time when sent or received
    uint8_t hops = 0;         // relay count reported by the pod
    uint8_t pages = 0;        // on the screen of the radio, 0: not counted yet
    bool beacon() const { return status == "sos" || status == "sos_tx"; }
};

inline void append_message(std::deque<ChatEntry>& history, ChatEntry entry) {
    if (history.size() >= 32) {
        auto it = std::find_if(history.begin(), history.end(), [](const auto& row) { return row.beacon(); });
        if (it != history.end()) history.erase(it);
        else if (entry.beacon()) return;
        else history.pop_front();
    }
    history.push_back(std::move(entry));
}

// The ESP-NOW completion callback runs on the Wi-Fi task without the application mutex.
class PendingSends {
public:
    template<class Queue>
    void submit(Queue queue) {
        ++pending_;
        if (!queue()) complete();
    }
    void complete() { --pending_; }
    bool busy() const { return pending_ != 0; }
private:
    std::atomic<unsigned> pending_{0};
};

// Out-of-range behaviour after duress. Only public session metadata survives.
struct OfflinePeer {
    bool enabled = false;
    bool had_channel = false;
    bool saved_peer = false;
    bool resuming = false;
    security::PairState pair = security::PairState::Idle;

    void enter(bool active, bool saved, security::PairState previous) {
        enabled = true;
        had_channel = active;
        saved_peer = saved || active;
        pair = previous == security::PairState::Established ? previous : security::PairState::Idle;
    }
    void begin_pair() {
        resuming = false;
        pair = security::PairState::WaitCommit;
    }
    bool show_channel(bool active) const { return enabled ? had_channel : active; }
    bool show_resume(bool running, bool active) const {
        return !show_channel(active) && (enabled ? resuming : running);
    }
};

struct PendingMessage {
    bool active = false;
    uint32_t sent_ms = 0, timeout_ms = 0;
    int attempts = 0;

    void start(uint32_t now, uint32_t timeout) {
        active = true;
        sent_ms = now;
        timeout_ms = timeout;
        attempts = 1;
    }
    template<class Timeout, class Retry>
    bool timed_out(uint32_t now, Timeout timeout, Retry retry) {
        if (!active || now - sent_ms < timeout_ms) return false;
        if (attempts >= max_attempts) {
            active = false;
            return true;
        }
        ++attempts;
        sent_ms = now;
        timeout_ms = timeout();
        retry();
        return false;
    }
};

struct LinkActivity {
    int64_t last_ms = -1;
    std::string seconds(int64_t now) const {
        return last_ms < 0 ? "null" : std::to_string((now - last_ms) / 1000);
    }
    bool decrypt(security::RatchetChannel& channel, const radio_hal::OpaquePacket& p,
                 uint16_t& mid, std::string& text, int64_t now) {
        const bool ok = (p.kind == radio_hal::EnvelopeKind::SecureData && channel.decrypt_message(p.bytes, mid, text)) ||
                        (p.kind == radio_hal::EnvelopeKind::SecureAck && channel.decrypt_ack(p.bytes, mid));
        if (ok) last_ms = now;
        return ok;
    }
};

struct Beacon {
    bool active = false;
    bool awaiting = false;
    uint32_t sent = 0;
    uint32_t next = 0;
    std::string message;
    struct {
        std::string text;
        uint32_t at = 0;
    } heard[4];

    static bool valid(const std::string& msg) { return msg.size() <= 96 && valid_utf8(msg, true); }
    void set(bool on, const std::string& msg, uint32_t now) {
        active = on;
        awaiting = false;
        message = on && msg.empty() ? "SOS" : msg;
        if (on) {
            sent = 0;
            next = now;
        }
    }
    // One call comes at two speeds and by several ways; another text is another radio in need.
    bool receive(const std::string& msg, uint32_t now) {
        if (msg.empty() || !valid(msg)) return false;
        auto* place = static_cast<decltype(&heard[0])>(nullptr);
        for (auto& h : heard) {
            const bool over = h.text.empty() || now - h.at >= 15000;
            if (!over && h.text == msg) return false;
            if (over) place = &h;
        }
        if (!place) return false;
        *place = {msg, now};
        return true;
    }
    bool transmitted() {
        if (!active || !awaiting) return false;
        awaiting = false;
        ++sent;
        return true;
    }
    // A single UART batch keeps other packets out of the temporary SFs.
    std::vector<uint8_t> batch(const radio_hal::Adapter& hal, uint8_t self, bool far, uint32_t now) {
        if (!active || static_cast<int32_t>(now - next) < 0) return {};
        next = now + 30000;
        const auto& caps = hal.caps();
        std::vector<uint8_t> wire, out;
        if (!hal.encode_tx({radio_hal::EnvelopeKind::Sos, self, {message.begin(), message.end()}}, wire)) return {};
        for (int sf : {7, 9}) {
            auto config = hal.build_pod_config(caps.freq_hz, caps.power_dbm, sf);
            if (config.empty()) return {};
            out.insert(out.end(), config.begin(), config.end());
            out.insert(out.end(), wire.begin(), wire.end());
        }
        auto restore = hal.build_pod_config(caps.freq_hz, caps.power_dbm, far ? 9 : 7);
        out.insert(out.end(), restore.begin(), restore.end());
        return out;
    }
};

} // namespace chat
