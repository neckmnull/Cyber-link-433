#include "protocol.h"
#include <cassert>
#include <iostream>
#include <map>

std::string packet(const std::string& body) { return body + '|' + protocol::checksum(body); }
int main() {
    using namespace protocol;
    assert(valid_id("Device_A-1"));
    for (const auto& id : {"", "a|b", "a b", "<script>", "a\nb"}) assert(!valid_id(id));
    assert(valid_id(std::string(32, 'a')));
    assert(!valid_id(std::string(33, 'a')));
    assert(checksum("ABC") == "40");
    Frame frame;
    for (const auto& type : {"H1", "H2", "M"}) {
        assert(parse(packet(std::string(type) + "|A|B|YWJj"), frame));
        assert(frame.sender == "A" && frame.target == "B" && frame.payload == "YWJj");
    }
    assert(parse(packet("K|A|B"), frame) && frame.payload.empty());
    for (const auto& body : {"", "M", "M|A", "M|A|B", "M|A|B|", "M|A|B|x|y",
                             "K|A|B|x", "H3|A|B|x", "M||B|x", "M|A|bad id|x", "M|A|B|a\nb"})
        assert(!parse(packet(body), frame));
    assert(!parse("M|A|B|YWJj|zz", frame));
    assert(!parse(packet(std::string("M|A|B|x\0y", 9)), frame));
    assert(parse(packet("M|A|B|" + std::string(max_frame - 9, 'A')), frame));
    assert(!parse(packet("M|A|B|" + std::string(max_frame - 8, 'A')), frame));
    assert(html_escape("<>&\"'") == "&lt;&gt;&amp;&quot;&#39;");
    assert(json_escape("\"\\\n\t\r") == "\\\"\\\\\\u000a\\u0009\\u000d");
    std::string decoded;
    assert(url_decode("a+b%2B%26%3D", decoded) && decoded == "a b+&=");
    assert(url_decode("%D0%90", decoded) && decoded == "\xd0\x90");
    for (const auto& value : {"%", "%0", "%zz", "%00", "abc%0q"}) assert(!url_decode(value, decoded));
    std::map<std::string, std::string> fields;
    assert(parse_form("to=Device_B&msg=a%26b%3Dc+%2B", fields));
    assert(fields.size() == 2 && fields["msg"] == "a&b=c +");
    assert(parse_form("p=", fields) && fields["p"].empty());
    assert(parse_form("", fields) && fields.empty());
    for (const auto& body : {"a=1&a=2", "a=1&%61=2", "a", "=x", "a=1&", "a=%00", "a=1&&b=2"}) {
        assert(!parse_form(body, fields));
        assert(fields.empty());
    }
    assert(!parse_form(std::string(4097, 'a'), fields));
    assert(!parse_form("a=1&b=2&c=3&d=4&e=5&f=6&g=7&h=8&i=9", fields));
    std::cout << "Protocol bounds, frames, escaping and forms: PASS\n";
}