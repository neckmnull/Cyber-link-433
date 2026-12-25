"""Checks that run before the flashing tool erases a chip."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.modules.setdefault("serial", types.ModuleType("serial"))  # pyserial is needed only for a real port
import radio_number  # noqa: E402
import stm32_uart_flash as flash  # noqa: E402


def image(size=1024, stack=0x20005000, entry=0x08000101):
    return stack.to_bytes(4, "little") + entry.to_bytes(4, "little") + bytes(size - 8)


class WriteProblemTests(unittest.TestCase):
    def test_good_image(self):
        self.assertIsNone(flash.write_problem(0x410, image()))

    def test_refused_before_erasing(self):
        self.assertIn("chip id", flash.write_problem(0x413, image()))
        self.assertIn("does not fit", flash.write_problem(0x410, image(64 * 1024 + 4)))
        self.assertIn("does not fit", flash.write_problem(0x410, b""))
        self.assertIn("not a firmware", flash.write_problem(0x410, b"\xe9" + bytes(1023)))  # an ESP32 image


class NumberTests(unittest.TestCase):
    def test_no_number_is_given_twice(self):
        book = {}
        for chip in "abcab":
            book[radio_number.choose(book, chip)] = chip
        self.assertEqual(book, {1: "a", 2: "b", 3: "c"})
        self.assertEqual(radio_number.choose({1: "a", 7: "b"}, "c"), 8)  # a gap may be a radio from another list
        self.assertEqual(radio_number.choose(book, "d", asked=40), 40)
        self.assertEqual(radio_number.choose({}, "a", on_board=5), 5)  # the list was lost, the radio still knows
        self.assertEqual(radio_number.choose(book, "a", on_board=1, asked=9), 9)
        for wrong in (dict(asked=1), dict(on_board=2), dict(asked=10000), dict(asked=-1)):
            with self.assertRaises(ValueError):
                radio_number.choose(book, "d", **wrong)
        with self.assertRaises(ValueError):
            radio_number.choose({9999: "a"}, "b")

    def test_sector_and_list(self):
        self.assertEqual(radio_number.sector(17), b"CLNO\x11\x00\xee\xff")
        for number in (1, 17, 9999):
            self.assertEqual(radio_number.number_in(radio_number.sector(number)), number)
        for wrong in (b"\xff" * 8, bytes(8), b"", radio_number.sector(0), radio_number.sector(10000), b"CLNO\x11\x00\xee\xfe"):
            self.assertEqual(radio_number.number_in(wrong), 0)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "numbers.csv"
            self.assertEqual(radio_number.read_book(path), {})
            radio_number.write_book(path, {2: "b", 1: "a"})
            self.assertEqual(radio_number.read_book(path), {1: "a", 2: "b"})

    def test_the_place_in_the_flash(self):
        rows = [[x.strip() for x in line.split(",")] for line in (ROOT / "config/partitions_c6.csv").read_text().splitlines()]
        number = next(row for row in rows if row[0] == "number")
        self.assertEqual((number[2], int(number[3], 16)), ("0x40", radio_number.OFFSET))


@unittest.skipUnless(shutil.which("powershell") or shutil.which("pwsh"), "PowerShell not installed")
class FlashScriptTests(unittest.TestCase):
    def test_profile_does_not_choose_what_is_flashed(self):
        """-Profile release used to flash the lab firmware, where an opened case erases nothing."""
        shell = shutil.which("powershell") or shutil.which("pwsh")
        done = subprocess.run([shell, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                               str(ROOT / "tools/build_and_flash_device.ps1"), "-Action", "flash",
                               "-Profile", "release", "-IdfEnv", "missing"], capture_output=True, timeout=120)
        self.assertNotEqual(done.returncode, 0)
        self.assertIn(b"-Variant release", done.stdout + done.stderr)


if __name__ == "__main__":
    unittest.main()
