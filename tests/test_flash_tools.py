"""Checks that run before the flashing tool erases a chip."""
from pathlib import Path
import shutil
import subprocess
import sys
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.modules.setdefault("serial", types.ModuleType("serial"))  # pyserial is needed only for a real port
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


@unittest.skipUnless(shutil.which("powershell") or shutil.which("pwsh"), "PowerShell not installed")
class FlashScriptTests(unittest.TestCase):
    def test_profile_does_not_choose_what_is_flashed(self):
        """-Profile release used to flash the lab firmware, where an opened case erases nothing."""
        shell = shutil.which("powershell") or shutil.which("pwsh")
        done = subprocess.run([shell, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                               str(ROOT / "tools/build_and_flash_device.ps1"), "-Action", "flash-node1",
                               "-Profile", "release", "-IdfEnv", "missing"], capture_output=True, timeout=120)
        self.assertNotEqual(done.returncode, 0)
        self.assertIn(b"-Variant release", done.stdout + done.stderr)


if __name__ == "__main__":
    unittest.main()
