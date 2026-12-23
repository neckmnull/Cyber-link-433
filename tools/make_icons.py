"""Cuts every icon of the project from docs/brand/cyber_link_icon.png (a rounded square on a black ground).

    python tools/make_icons.py
Needs Pillow and numpy. After that build the app again.
"""
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
BRAND, APP = ROOT / "docs/brand", ROOT / "cyber_link_app"
LEFT, TOP, SIDE, ROUND = 107, 107, 1040, 200  # the rounded square in the picture


def picture(name):
    return Image.open(BRAND / name).convert("RGB").crop((LEFT, TOP, LEFT + SIDE, TOP + SIDE))


def corners(size, radius, grow=0):
    big = Image.new("L", (size * 4, size * 4))
    ImageDraw.Draw(big).rounded_rectangle((grow * 4, grow * 4, (size - grow) * 4 - 1, (size - grow) * 4 - 1), radius * 4, 255)
    return big.resize((size, size), Image.LANCZOS)


def full(name, border=0):
    """The square without round corners; `border`: this much more of the same ground on every side."""
    image, size = picture(name), SIDE + 2 * border
    inside = np.asarray(corners(SIDE, ROUND, 6)) > 250
    y, x = np.mgrid[0:SIDE, 0:SIDE] / SIDE - .5
    edge = inside & (np.maximum(abs(x), abs(y)) > .41) & (y < .3)  # the ground only: no radio and no shadow
    terms = lambda u, v: np.stack([np.ones_like(u), u, v], -1)
    px = np.asarray(image, float)
    fit = np.linalg.lstsq(terms(x[edge], y[edge]), px[edge], rcond=None)[0]
    v, u = np.mgrid[0:size, 0:size]
    u, v = (np.clip((k - border) / SIDE - .5, -.5, .5) for k in (u, v))
    ground = Image.fromarray(np.clip(terms(u, v) @ fit, 0, 255).round().astype("uint8"))
    ground.paste(image, (border, border), corners(SIDE, ROUND, 8).filter(ImageFilter.GaussianBlur(5)))
    return ground


def rounded(name, size):
    image = full(name).convert("RGBA")
    image.putalpha(corners(SIDE, ROUND))
    return image.resize((size, size), Image.LANCZOS)


def save(image, *path):
    for p in path:
        image.save(p, optimize=True)


if __name__ == "__main__":
    main, square = "cyber_link_icon.png", full("cyber_link_icon.png")
    at = lambda size: square.resize((size, size), Image.LANCZOS)
    res = APP / "android/app/src/main/res"
    for folder, size in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
        save(rounded(main, size), res / f"mipmap-{folder}/ic_launcher.png")
    # Android shows the middle 72 of 108 parts and cuts its own shape out of it.
    save(full(main, SIDE // 4).resize((432, 432), Image.LANCZOS), res / "drawable/ic_launcher_foreground.png")
    for file in (APP / "ios/Runner/Assets.xcassets/AppIcon.appiconset").glob("Icon-App-*.png"):
        base, scale = file.stem.removeprefix("Icon-App-").split("@")
        save(at(round(float(base.split("x")[0]) * int(scale[0]))), file)
    save(at(1024), APP / "assets/brand/cyber_link_icon.png")
    save(rounded(main, 64), APP / "web/favicon.png")
    for size in (192, 512):
        save(rounded(main, size), APP / f"web/icons/Icon-{size}.png")
        save(at(size), APP / f"web/icons/Icon-maskable-{size}.png")
    save(rounded(main, 512), BRAND / "icon.png")
    save(rounded("cyber_link_icon_dark.png", 512), BRAND / "icon_dark.png")
    for tone in ("light", "dark"):  # for a dark and for a light page of the documents
        save(rounded(main, 240), ROOT / f"docs/pdf/assets/cyberlink_icon_{tone}.png")
    print("icons are ready")
