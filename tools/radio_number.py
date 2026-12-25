"""Gives every radio a number of its own at flashing: its address on air and its name on the screen.

    python tools/radio_number.py COM3 number.bin [17]
Writes the sector for the chip on this port to number.bin; build_and_flash_device.ps1 flashes it together with
the firmware. A chip keeps its number. The numbers given so far stay in radio_numbers.csv next to the project:
take this file along to every computer that flashes radios, two lists would give the same number twice.
"""
import csv
from pathlib import Path
import re
import subprocess
import sys
import tempfile

BOOK = Path(__file__).resolve().parents[1] / "radio_numbers.csv"
OFFSET = 0xF000  # the partition `number` in config/partitions_c6.csv; no erase of the radio touches it
MOST = 9999  # four digits on the screen; the addresses from 0x8000 are for boards without a number


def sector(number):
    return b"CLNO" + number.to_bytes(2, "little") + (number ^ 0xFFFF).to_bytes(2, "little")


def number_in(data):
    number = int.from_bytes(data[4:6], "little")
    return number if 1 <= number <= MOST and data[:8] == sector(number) else 0


def choose(book, chip, on_board=0, asked=0):
    """The number for this chip. `book`: {number: chip}."""
    number = asked or on_board or next((n for n, c in book.items() if c == chip), 0) or max(book, default=0) + 1
    if not 1 <= number <= MOST:
        raise ValueError(f"the number must be from 1 to {MOST}")
    if book.get(number, chip) != chip:
        raise ValueError(f"number {number} belongs to the radio {book[number]} already, choose another one with -Number")
    return number


def read_book(path):
    if not path.exists():
        return {}
    with path.open(encoding="utf-8-sig", newline="") as file:
        return {int(row["number"]): row["chip"] for row in csv.DictReader(file)}


def write_book(path, book):
    with path.open("w", encoding="utf-8", newline="") as file:
        csv.writer(file).writerows([("number", "chip"), *sorted(book.items())])


def read_chip(port):
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "sector.bin"
        done = subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32c6", "-p", port, "--after", "no_reset",
                               "read_flash", hex(OFFSET), "8", str(out)], stdout=subprocess.PIPE, text=True)
        chip = re.search(r"^(?:BASE )?MAC: +((?:[0-9a-f]{2}:){5}[0-9a-f]{2})\s*$", done.stdout, re.M)
        if done.returncode or not chip:
            raise SystemExit(f"{done.stdout}\nNo answer from the radio on {port}")
        return chip[1], number_in(out.read_bytes())


def main():
    port, out, asked = sys.argv[1], Path(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 0
    book = read_book(BOOK)
    chip, on_board = read_chip(port)
    try:
        number = choose(book, chip, on_board, asked)
    except ValueError as error:
        raise SystemExit(str(error))
    if not book:
        print(f"The list of numbers is empty. If radios were flashed on another computer, take {BOOK.name} from there.")
    write_book(BOOK, {**book, number: chip})
    out.write_bytes(sector(number))
    print(f"Radio {chip}: number {number:04d}")


if __name__ == "__main__":
    main()
