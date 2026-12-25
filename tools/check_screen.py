"""Compiles and runs tests/screen_view_tests.cpp and stitches all views into build/screens.png."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

from PIL import Image, ImageDraw

from test_protocol import build

ROOT = Path(__file__).resolve().parents[1]


def rgb565_to_image(path):
    raw, out = path.read_bytes(), bytearray()
    for i in range(0, len(raw), 2):
        c = raw[i] | (raw[i + 1] << 8)
        out += bytes(((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31))
    return Image.frombytes("RGB", (172, 320), bytes(out))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("--out", default=str(ROOT / "build/screens.png"))
    parser.add_argument("--views", help="also save every view here, three times larger, for the documents")
    args = parser.parse_args()
    if not shutil.which(args.compiler):
        parser.error("Native C++ compiler not found")

    out_png = Path(args.out)
    out_png.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        views_dir = tmp_dir / "views"
        views_dir.mkdir()
        subprocess.run([str(build("screen_view", tmp, args.compiler)), str(views_dir)], check=True)

        files = sorted(views_dir.glob("*.rgb"))
        if args.views:
            views = Path(args.views)
            views.mkdir(parents=True, exist_ok=True)
            wanted = {p.stem for p in views.glob("*.png")}  # an empty folder gets all of them
            for path in files:
                if not wanted or path.stem in wanted:
                    rgb565_to_image(path).resize((516, 960), Image.LANCZOS).quantize(64).save(views / f"{path.stem}.png", optimize=True)
        cols = 5
        rows = -(-len(files) // cols)
        cell_w, cell_h = 184, 344
        sheet = Image.new("RGB", (cols * cell_w + 8, rows * cell_h + 8), (28, 30, 30))
        draw = ImageDraw.Draw(sheet)
        for idx, path in enumerate(files):
            x = 4 + (idx % cols) * cell_w
            y = 4 + (idx // cols) * cell_h
            sheet.paste(rgb565_to_image(path), (x + 6, y + 4))
            draw.text((x + 8, y + 328), path.stem, fill=(210, 215, 210))
        sheet.save(out_png)
        print(f"Saved {len(files)} views to {out_png}")


if __name__ == "__main__":
    main()
