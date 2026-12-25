"""The parts of the build fit together, and no keys get into the repository."""
import re
import unittest
from pathlib import Path

from tools.check_secrets import violations

ROOT = Path(__file__).resolve().parents[1]


class BuildTests(unittest.TestCase):
    def test_every_source_is_built(self):
        cmake = (ROOT / "firmware/src/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertEqual(sorted(re.findall(r'"([^"\n]+\.cpp)"', cmake)), sorted(p.name for p in (ROOT / "firmware/src").glob("*.cpp")))

    def test_the_version_of_esp_idf_is_the_same_everywhere(self):
        self.assertIn("requires ESP-IDF v5.4.1", (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertIn('idf: "==5.4.1"', (ROOT / "firmware/src/idf_component.yml").read_text())
        self.assertIn("espressif/idf:v5.4.1", (ROOT / ".github/workflows/firmware.yml").read_text())

    def test_no_pin_is_used_twice(self):
        pins = re.findall(r"#define RED_\w+_GPIO (\d+)", (ROOT / "firmware/config/hardware_profile_c6.h").read_text(encoding="utf-8"))
        self.assertEqual(len(pins), len(set(pins)))
        self.assertFalse({"12", "13"} & set(pins))  # USB


class SecretGuardTests(unittest.TestCase):
    def test_local_secrets_are_rejected(self):
        self.assertTrue(violations(Path("firmware/secrets.h"), b""))
        for suffix in ("pem", "key", "p12", "pfx"):
            self.assertTrue(violations(Path("identity." + suffix), b""))

    def test_private_keys_are_rejected_without_echoing_content(self):
        for kind in ("", "RSA ", "EC ", "OPENSSH ", "ENCRYPTED "):
            marker = ("-----BEGIN " + kind + "PRIVATE KEY-----").encode()
            self.assertEqual(violations(Path("notes.txt"), marker), ["private key marker found"])

    def test_template_and_public_text_are_allowed(self):
        self.assertEqual(violations(Path("settings.h"), b"replace-with-local-value"), [])
        self.assertEqual(violations(Path("notes.md"), b"No actual keys here"), [])


if __name__ == "__main__":
    unittest.main()
