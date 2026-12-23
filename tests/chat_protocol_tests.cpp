#include "chat_protocol.h"
#include "text_wrap.h"

#include <cassert>
#include <iostream>

using chat::Core;
using chat::Event;
using chat::SendResult;
using chat::Step;

namespace {

// Encodes and decodes a frame the way it travels over UART and radio.
stm32::Frame over_wire(const stm32::Frame& frame) {
    std::vector<uint8_t> bytes;
    assert(stm32::encode(frame, bytes));
    stm32::FrameReader reader;
    reader.push(bytes.data(), bytes.size());
    stm32::Frame output;
    assert(reader.next(output));
    return output;
}

} // namespace

int main() {
    assert(chat::valid_text("Привет"));
    assert(chat::valid_text(std::string(chat::max_text, 'a')));
    assert(!chat::valid_text(""));
    assert(!chat::valid_text(std::string(chat::max_text + 1, 'a')));
    assert(!chat::valid_text("a\nb"));
    assert(!chat::valid_text(std::string("a\x7f", 2)));
    // Truncated Cyrillic UTF-8 byte (leading 0xD0 without continuation) must be rejected.
    assert(!chat::valid_text(std::string("\xD0", 1)));
    assert(!chat::valid_text(std::string("ok\xD0", 3)));
    std::string cyr = "Привет";
    assert(chat::pop_utf8_codepoint(cyr));
    assert(cyr == "Приве" && chat::valid_text(cyr));

    Core a(1, 2, 100);
    Core b(2, 1, 500);

    // A sends, B receives and acknowledges, A sees the delivery.
    Step step;
    assert(a.send("hello", 0, step) == SendResult::Queued);
    assert(step.transmit.size() == 1 && step.events.size() == 1);
    assert(step.events[0].type == Event::Type::Sent && step.events[0].id == 100);
    const stm32::Frame message = over_wire(step.transmit[0]);
    assert(a.busy());
    assert(a.send("second", 1, step) == SendResult::Busy);

    Step at_b;
    b.on_frame(message, at_b);
    assert(at_b.events.size() == 1 && at_b.events[0].type == Event::Type::Received);
    assert(at_b.events[0].text == "hello" && at_b.events[0].id == 100);
    assert(at_b.transmit.size() == 1);
    const stm32::Frame ack = over_wire(at_b.transmit[0]);

    // A retransmitted copy is acknowledged again but not shown twice.
    Step duplicate;
    b.on_frame(message, duplicate);
    assert(duplicate.transmit.size() == 1 && duplicate.events.empty());

    Step at_a;
    a.on_frame(ack, at_a);
    assert(at_a.events.size() == 1 && at_a.events[0].type == Event::Type::Delivered);
    assert(!a.busy());

    // A late duplicate ACK changes nothing.
    Step late;
    a.on_frame(ack, late);
    assert(late.events.empty());

    // Own frames and frames from unknown nodes are ignored.
    Step own;
    a.on_frame(message, own);
    assert(own.transmit.empty() && own.events.empty());

    // No ACK: two retries, then a failure.
    Step lost;
    assert(a.send("lost", 1000, lost) == SendResult::Queued);
    Step retry;
    a.tick(1000 + chat::retry_interval_ms - 1, retry);
    assert(retry.transmit.empty());
    a.tick(1000 + chat::retry_interval_ms, retry);
    a.tick(1000 + 2 * chat::retry_interval_ms, retry);
    assert(retry.transmit.size() == 2 && retry.events.empty());
    a.tick(1000 + 3 * chat::retry_interval_ms, retry);
    assert(retry.events.size() == 1 && retry.events[0].type == Event::Type::Failed);
    assert(!a.busy());

    // Message ids keep counting and wrap around without breaking the timer.
    Core wrap(1, 2, 0xFFFF);
    Step w;
    assert(wrap.send("x", 0xFFFFFFF0u, w) == SendResult::Queued);
    wrap.tick(0xFFFFFFF0u + chat::retry_interval_ms, w);
    assert(w.transmit.size() == 2);

    // Invalid text is rejected before anything is sent.
    Step bad;
    assert(b.send("", 0, bad) == SendResult::Invalid);
    assert(bad.transmit.empty());

    // Truncated payloads are dropped.
    stm32::Frame broken{2, static_cast<uint8_t>(stm32::Type::Data), {1, 0}};
    Step nothing;
    a.on_frame(broken, nothing);
    assert(nothing.transmit.empty() && nothing.events.empty());

    // Screen lines are cut by characters, never inside a UTF-8 sequence.
    assert((wrap_utf8("abcde", 2) == std::vector<std::string>{"ab", "cd", "e"}));
    assert((wrap_utf8("abcd", 2) == std::vector<std::string>{"ab", "cd"}));
    assert((wrap_utf8("привет", 4) == std::vector<std::string>{"прив", "ет"}));
    assert((wrap_utf8("", 4) == std::vector<std::string>{""}));

    std::cout << "Chat send, ACK, duplicate suppression and retries: PASS\n";
}
