#pragma once

// The words and the places of the menu: c6_peripherals.cpp walks through them, screen_view.cpp draws them.
namespace menu {

constexpr int phrases = 6;
constexpr const char* phrase[phrases] = {"На связи, ОК", "Принял +", "Жду на точке", "Выдвигаюсь", "Нужна помощь!", "Проверка связи 433"};

// After the phrases the wheel goes on with these. `Target` is there only in a group.
enum Item { Write = phrases, PairNear, PairRadio, Find, Nick, Wifi, Pod, Sound, Lock, Phone, Range, Sos, Read, Target, Count };

constexpr char pin_wheel[] = "0123456789<";
constexpr int pin_wheel_count = 11;

// The letters of a text. Two more stops of the wheel follow them, "erase" and "send".
struct Keys {
    const char* const* letter;
    int letters, columns; // in a row on the screen
    constexpr int erase() const { return letters; }
    constexpr int send() const { return letters + 1; }
    constexpr int stops() const { return letters + 2; }
};
constexpr const char* text_letter[] = {
    " ", "А", "Б", "В", "Г", "Д", "Е",
    "Ё", "Ж", "З", "И", "Й", "К", "Л",
    "М", "Н", "О", "П", "Р", "С", "Т",
    "У", "Ф", "Х", "Ц", "Ч", "Ш", "Щ",
    "Ъ", "Ы", "Ь", "Э", "Ю", "Я", "0",
    "1", "2", "3", "4", "5", "6", "7",
    "8", "9", ".", ",", "!", "?", "-"
};
constexpr const char* nick_letter[] = {
    "1", "2", "3", "4", "5", "6",
    "7", "8", "9", "0", "A", "B",
    "C", "D", "E", "F", "G", "H",
    "I", "J", "K", "L", "M", "N",
    "O", "P", "Q", "R", "S", "T",
    "U", "V", "W", "X", "Y", "Z"
};
constexpr Keys text_keys{text_letter, 49, 7}, nick_keys{nick_letter, 36, 6};
static_assert(sizeof(text_letter) == 49 * sizeof(char*) && sizeof(nick_letter) == 36 * sizeof(char*));

} // namespace menu
