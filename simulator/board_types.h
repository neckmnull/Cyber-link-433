#pragma once

#include <array>
#include <string>
#include <utility>
#include <vector>

enum class Kind { Header, Resistor, Capacitor, Supercap, Fuse, D1n4148, D1n5819, D1n5822, Bc337, Cell, Cd4013 };

struct PinData {
    std::string hole, net, name;
};

struct PartData {
    std::string id;
    char stage; // assembly stage of the guide: A, B, C, D
    Kind kind;
    std::string label;
    double value;               // ohm, farad or volt
    std::array<double, 4> body; // column 0..17, row 1..24 of two corners
    bool round;
    std::vector<PinData> pins;
};
