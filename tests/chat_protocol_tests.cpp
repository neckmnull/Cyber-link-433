#include "chat_protocol.h"

#include <cassert>
#include <iostream>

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

    std::cout << "Rules for texts: PASS\n";
}
