"""Puts the Android app where the radio finds it: python tools/pack_app.py app-arm64-v8a-release.apk

Copies it to dist/sd/CYBERLNK.APK, for the microSD card, and writes its size and hash into firmware/src/app_file.h.
Build the firmware afterwards: the radio gives out only this very file, somebody may have changed the card.
"""
from hashlib import sha256
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
BLOCK = 8192


def chain(data):
    """As device_web.cpp counts it: every block together with the hash of all before it."""
    value = bytes(32)
    for at in range(0, len(data), BLOCK):
        value = sha256(value + data[at:at + BLOCK]).digest()
    return value


def main():
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"PK":
        raise SystemExit("this is not an APK")
    out = ROOT / "dist/sd/CYBERLNK.APK"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    header = ROOT / "firmware/src/app_file.h"
    lines = header.read_text(encoding="utf-8").splitlines()
    numbers = ", ".join(str(b) for b in chain(data))
    lines = [f"#define APP_FILE_SIZE {len(data)}U" if line.startswith("#define APP_FILE_SIZE") else
             f"#define APP_FILE_HASH {{{numbers}}}" if line.startswith("#define APP_FILE_HASH") else line for line in lines]
    header.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"{out}: {len(data)} bytes")


if __name__ == "__main__":
    main()
