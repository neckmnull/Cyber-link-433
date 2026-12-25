"""Words, digits and signs of the screen on the back: python tools/make_rear_look.py FONT ICONS

FONT is Roboto Flex, ICONS the header with the icons of the main screen (icons[], shades[], i_name_size).
The panel has 64x128 points, black or white, so everything is drawn large and without grey.
"""
from pathlib import Path
import re
import sys

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[1] / "firmware/stm32/Core/Inc/pod_rear_look.h"
WORDS = {"none": "Пусто", "one": "Новое", "many": "Новых", "locked": "Замок", "relayed": "Помог", "broken": "Сбой",
         "alone": "Слушаю", "radio": "Рация", "sending": "В пути"}
SIGNS = {"chat": "chat_35", "lock": "lock_39", "hub": "hub_39", "off": "sensors_off_35"}


def font(path, size, weight, width):
    f = ImageFont.truetype(path, size)
    f.set_variation_by_axes([weight, width])
    return f


def draw(text, f):
    picture = Image.new("L", (200, 80))
    ImageDraw.Draw(picture).text((40, 20), text, 255, f)
    mono = picture.point(lambda v: 255 if v > 118 else 0)
    return mono.crop(mono.getbbox())


def fit(path, text, most):
    for size in range(16, 11, -1):
        picture = draw(text, font(path, size, 700, 88))
        if picture.width <= most:
            return picture
    raise SystemExit(f"{text} is too long")


def icon(header, name):
    names = re.search(r"enum Icon[^{]*\{([^}]*)\}", header).group(1).replace(" ", "").split(",")
    rows = re.findall(r"\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}", header[header.index("Mask icons[]"):header.index("shades[]")])
    shades = [int(x) for x in re.findall(r"\d+", header[header.index("shades[] = {") + 12:])]
    at, w, h = (int(x) for x in rows[names.index("i_" + name)][:3])
    picture = Image.new("L", (w, h))
    step = (w + 1) // 2
    for y in range(h):
        for x in range(w):
            two = shades[at + y * step + x // 2]
            picture.putpixel((x, y), 255 if (two & 15 if x & 1 else two >> 4) > 7 else 0)
    return picture.crop(picture.getbbox())


def main():
    path, header = sys.argv[1], Path(sys.argv[2]).read_text(encoding="utf-8")
    pictures = {f"rear_{k}": fit(path, v, 46 if k == "sending" else 59) for k, v in WORDS.items()}
    pictures |= {f"rear_{k}": icon(header, v) for k, v in SIGNS.items()}
    digits = [draw(c, font(path, 40, 750, 92)) for c in "0123456789"]
    pictures |= {f"rear_digit{k}": p for k, p in enumerate(digits)}
    out = ["#pragma once", "", "// Made by tools/make_rear_look.py from the font and the icons of the main screen. XBM: the lowest bit is the left one.",
           "#include <stdint.h>", "", "typedef struct {", "    uint8_t w, h;", "    const uint8_t* bits;", "} pod_picture_t;", ""]
    for name, p in pictures.items():
        data = []
        for y in range(p.height):
            for x in range(0, p.width, 8):
                data.append(sum(1 << k for k in range(8) if x + k < p.width and p.getpixel((x + k, y))))
        lines = [", ".join(str(v) for v in data[k:k + 24]) for k in range(0, len(data), 24)]
        out.append(f"static const uint8_t {name}_bits[] = {{" + ",\n    ".join(lines) + "};")
        if not name.startswith("rear_digit"):
            out.append(f"static const pod_picture_t {name} = {{{p.width}, {p.height}, {name}_bits}};")
    out.append("static const pod_picture_t rear_digits[] = {" + ", ".join(f"{{{p.width}, {p.height}, rear_digit{k}_bits}}" for k, p in enumerate(digits)) + "};")
    OUT.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    print({k: p.size for k, p in pictures.items()})


main()
