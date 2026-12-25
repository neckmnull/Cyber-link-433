#pragma once

#include <cstdint>
#include <string>

namespace chat {

// The saved SF is the rendezvous after reboot. A different SF is a renewable lease:
// no finite exchange can prove that the last reply arrived. Never persist a unilateral change.
class RangeAgreement {
public:
    enum class State { Ok, Asking, Checking, Failed };
    explicit RangeAgreement(bool base_far = false) : base_(base_far), far_(base_far) {}

    bool far() const { return far_; }
    bool settled() const { return settled_; }

    // Called only for fresh authenticated traffic on the working SF. Acceptance
    // follows the first round trip, so a full check window later both have had time to revert.
    void authenticated(uint32_t now) {
        if (!engaged_ || busy() || far_ == base_) return;
        last_rx_ = now;
        if (now - accepted_at_ > check_ms) settled_ = true;
    }
    bool busy() const { return state_ == State::Asking || state_ == State::Checking; }
    State state() const { return state_; }
    const char* name() const {
        switch (state_) {
            case State::Asking: return "asking";
            case State::Checking: return "checking";
            case State::Failed: return "failed";
            default: return "ok";
        }
    }

    // send() encrypts this binary record as SecureData. A leading NUL makes older
    // receivers discard it as invalid chat, without displaying or acknowledging it.
    template<class Send>
    bool start(bool target, uint32_t id, uint32_t now, Send send) {
        if (busy() || target == far_) return false;
        if (!send(record('Q', target, id))) return false;
        save_previous();
        target_ = target;
        id_ = id;
        initiator_ = true;
        state_ = State::Asking;
        started_ = last_send_ = now;
        return true;
    }

    template<class Send>
    void receive(const std::string& msg, uint32_t now, Send send) {
        if (msg.size() != 9 || msg.compare(0, 3, "\0R1", 3) || (msg[4] != 7 && msg[4] != 9)) return;
        const bool target = msg[4] == 9;
        uint32_t id = 0;
        for (unsigned i = 0; i < 4; ++i) id |= uint32_t(uint8_t(msg[5+i])) << (8*i);
        const char op = msg[3];
        if (op == 'Q') {
            if (busy() || target == far_ || !send(record('A', target, id))) return;
            // The ordered pod sends this ACK at the old SF before applying CONFIG.
            save_previous();
            id_ = id;
            target_ = target;
            initiator_ = false;
            check(now);
            return;
        }
        if (target != target_ || id != id_) return;
        if (state_ == State::Asking && op == 'A') {
            check(now);
            return;
        }
        if (state_ == State::Asking) return;
        if (far_ != target_ || !engaged_) return;
        if (op == 'H' && !busy()) {
            send(record('B', far_, id_));
        } else if (!initiator_ && (op == 'P' || op == 'C')) {
            // P proves the outbound path. C proves the initiator heard our reply.
            send(record(op == 'P' ? 'R' : 'D', far_, id_));
            if (op == 'C') accept(now);
        } else if (initiator_ && op == 'R' && state_ == State::Checking) {
            heard_ = true;
            last_send_ = now;
            send(record('C', far_, id_));
        } else if (initiator_ && op == 'D' && heard_) {
            accept(now);
            last_send_ = now;
        }
    }

    template<class Send>
    void tick(uint32_t now, Send send) {
        if (busy() && now - started_ >= check_ms) {
            far_ = previous_;
            state_ = State::Failed;
            // A failed request back to the boot SF must resume the old lease.
            engaged_ = far_ != base_;
            if (engaged_) {
                id_ = previous_id_;
                initiator_ = previous_initiator_;
                target_ = far_;
                heard_ = true;
            }
        }
        if (!busy() && far_ != base_ && now - last_rx_ >= (settled_ ? 1800000U : 75000U)) {
            far_ = base_;
            state_ = State::Failed;
            engaged_ = settled_ = false;
        }
        if (!busy()) {
            // Stagger the two ends. Normal traffic suppresses probes in either direction.
            const uint32_t quiet = (settled_ ? 300000U : 20000U) + (initiator_ ? 0U : 2000U);
            if (!engaged_ || far_ == base_ || now - last_rx_ < quiet ||
                now - last_send_ < (settled_ ? 60000U : 20000U)) return;
            last_send_ = now;
            send(record('H', far_, id_));
            return;
        }
        if (!initiator_ || now - last_send_ < 1600U) return;
        last_send_ = now;
        send(record(state_ == State::Asking ? 'Q' : heard_ ? 'C' : 'P', target_, id_));
    }

private:
    static std::string record(char op, bool far, uint32_t id) {
        std::string s("\0R1", 3);
        s.push_back(op);
        s.push_back(far ? 9 : 7);
        for (unsigned i = 0; i < 4; ++i) s.push_back(static_cast<char>(id >> (8*i)));
        return s;
    }
    void save_previous() {
        previous_ = far_;
        previous_id_ = id_;
        previous_initiator_ = initiator_;
    }
    void check(uint32_t now) {
        far_ = target_;
        engaged_ = true;
        heard_ = false;
        state_ = State::Checking;
        started_ = last_send_ = now;
    }
    void accept(uint32_t now) {
        last_rx_ = now;
        if (state_ == State::Checking) {
            accepted_at_ = now;
            settled_ = false;
            state_ = State::Ok;
        }
    }

    static constexpr uint32_t check_ms = 16000;
    uint32_t accepted_at_ = 0;
    bool settled_ = false;
    State state_ = State::Ok;
    bool base_, far_;
    bool previous_initiator_ = false;
    uint32_t previous_id_ = 0;
    bool previous_ = false, target_ = false, initiator_ = false, engaged_ = false, heard_ = false;
    uint32_t id_ = 0, started_ = 0, last_send_ = 0, last_rx_ = 0;
};

} // namespace chat
