"""Host tests for Phase 0 infrastructure; not radio or cryptographic tests."""
import re
import unittest
from pathlib import Path

from tools.check_secrets import violations

ROOT = Path(__file__).resolve().parents[1]


class BuildManifestTests(unittest.TestCase):
    def test_all_profiles_share_pinned_idf_baseline(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('set(IDF_TARGET "esp32c3"', cmake)
        self.assertIn('requires ESP-IDF v5.4.1', cmake)
        manifest = (ROOT / "firmware/src/idf_component.yml").read_text()
        self.assertIn('idf: "==5.4.1"', manifest)
        self.assertIn('version: 12acfe1ee0369e3dc9783046710c6e741443f61c', manifest)
        for profile in ("dev", "staging", "release"):
            config = (ROOT / f"config/sdkconfig.{profile}").read_text()
            self.assertNotIn("CONFIG_STEALTHMESH_ENABLE_LEGACY=y", config)
        defaults = (ROOT / "sdkconfig.defaults").read_text()
        self.assertIn("CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y", defaults)
        self.assertIn("# CONFIG_STEALTHMESH_ENABLE_LEGACY is not set", defaults)

    def test_c6_target_is_opt_in_and_transport_is_fail_closed(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('set(IDF_TARGET "esp32c3"', cmake)
        self.assertIn('IDF_TARGET STREQUAL "esp32c6"', cmake)
        c6_defaults = (ROOT / "sdkconfig.c6.defaults").read_text(encoding="utf-8")
        self.assertIn('CONFIG_IDF_TARGET="esp32c6"', c6_defaults)
        self.assertIn('# CONFIG_STEALTHMESH_C6_ENABLE_STM32_TRANSPORT is not set', c6_defaults)
        profile = (ROOT / "firmware/config/hardware_profile_c6.h").read_text(encoding="utf-8")
        self.assertIn("#define STEALTHMESH_C6_PINOUT_CONFIRMED 0", profile)
        main = (ROOT / "firmware/src/main.cpp").read_text(encoding="utf-8")
        self.assertIn("C6 STM32 transport requires verified board pinout", main)
        component = (ROOT / "firmware/src/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('"stm32_transport.cpp"', component)
        self.assertNotIn('"stm32_transport.cpp")\nendif()', component)
        kconfig = (ROOT / "firmware/src/Kconfig").read_text(encoding="utf-8")
        self.assertIn("config STEALTHMESH_C6_ENABLE_STM32_TRANSPORT", kconfig)

    def test_native_entry_and_complete_source_manifest(self):
        source = (ROOT / "firmware/src/main.cpp").read_text(encoding="utf-8")
        self.assertIn('extern "C" void app_main()', source)
        self.assertIn('#if STEALTHMESH_ENABLE_LEGACY', source)
        self.assertIn('BASELINE_READY', source)
        cmake = (ROOT / "firmware/src/CMakeLists.txt").read_text()
        sources = re.findall(r'"([^"\n]+\.cpp)"', cmake)
        self.assertGreaterEqual(len(sources), 6)
        for name in sources:
            self.assertTrue((ROOT / "firmware/src" / name).is_file(), name)
        for path in (ROOT / "firmware").rglob("*"):
            if path.suffix in (".h", ".cpp") and path.name != "secrets.h":
                text = path.read_text(encoding="utf-8")
                self.assertNotRegex(text, r'#include\s*[<"](?:Arduino|WiFi|WebServer|Preferences|Wire)\.h', str(path))
        self.assertFalse(list((ROOT / "firmware").rglob("*.ino")))

    def test_ci_builds_native_profiles(self):
        workflow = (ROOT / ".github/workflows/firmware.yml").read_text()
        self.assertIn('espressif/idf:v5.4.1', workflow)
        self.assertIn('profile: [dev, staging, release]', workflow)
        self.assertIn('idf.py', workflow)
        self.assertNotIn('platformio', workflow)
        self.assertIn('test_protocol.py', workflow)
        self.assertIn('-DIDF_TARGET=esp32c6', workflow)
        self.assertIn("grep -F 'Unsafe legacy radio and HTTP service are forbidden in release profile'", workflow)

    def test_documented_native_entry_paths_exist(self):
        for name in ('README.md', 'CONTRIBUTING.md', 'docs/PHASE0_BASELINE.md',
                     'docs/PROJECT_STATUS.md', 'docs/ROADMAP.md'):
            text = (ROOT / name).read_text(encoding='utf-8')
            self.assertNotIn('python -m platformio', text, name)
            self.assertNotIn('firmware/prototype/', text, name)
        baseline = (ROOT / 'docs/PHASE0_BASELINE.md').read_text(encoding='utf-8')
        self.assertIn('idf.py -B build/dev -DSTEALTHMESH_PROFILE=dev build', baseline)
        self.assertIn('firmware/config/secrets.example.h', baseline)

    def test_browser_uses_text_and_post_actions(self):
        web = (ROOT / "firmware/src/web.cpp").read_text()
        self.assertNotIn('innerHTML', web)
        self.assertIn('textContent', web)
        for path in ('send', 'hnd', 'save', 'test_sound'):
            self.assertIn(f'{{"/{path}", HTTP_POST, mutate,', web)
        self.assertIn('X-StealthMesh', web)
        self.assertIn('legacy::public_settings()', web)

    def test_hardware_pins_are_unique(self):
        pins = []
        for line in (ROOT / "firmware/config/hardware_profile.h").read_text().splitlines():
            if line.startswith("#define "):
                pins.append(int(line.split()[2]))
        self.assertEqual(len(pins), 9)
        self.assertEqual(len(pins), len(set(pins)))
        self.assertNotIn(18, pins)  # USB D-
        self.assertNotIn(19, pins)  # USB D+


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
        self.assertEqual(violations(Path("secrets.example.h"), b"replace-with-local-value"), [])
        self.assertEqual(violations(Path("notes.md"), b"No actual keys here"), [])


if __name__ == "__main__":
    unittest.main()