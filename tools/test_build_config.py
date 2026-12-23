"""Compile config guards with a C++ compiler. No SDK/hardware needed."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="g++")
    args = parser.parse_args()
    if not shutil.which(args.compiler):
        parser.error('C++ compiler not found; install one or pass --compiler with its absolute path')
    header = (ROOT / "firmware/config/build_config.h").read_text(encoding="utf-8")
    cases = [
        ("default", "", None),
        ("staging", "#define STEALTHMESH_PROFILE_STAGING 1\n", None),
        ("release", "#define STEALTHMESH_PROFILE_RELEASE 1\n", None),
        ("missing_credentials", "#define STEALTHMESH_ENABLE_LEGACY 1\n",
         "Legacy mode requires a local development master secret"),
        ("invalid_switch", "#define STEALTHMESH_ENABLE_LEGACY 2\n",
         "STEALTHMESH_ENABLE_LEGACY must be 0 or 1"),
    ]
    # Synthetic compile-only values, not provisioned device credentials.
    credentials = ('#define STEALTHMESH_ENABLE_LEGACY 1\n'
                   '#define CYBER_LINK_433_MASTER_PASS "unit-test-only"\n'
                   '#define STEALTHMESH_WIFI_PASS "unit-test-only"\n')
    cases.extend([
        ("legacy_dev", credentials, None),
        ("legacy_staging", "#define STEALTHMESH_PROFILE_STAGING 1\n" + credentials, None),
        ("legacy_release_rejected", "#define STEALTHMESH_PROFILE_RELEASE 1\n" + credentials,
         "Unsafe legacy radio and HTTP service are forbidden in release profile"),
        ("missing_wifi", credentials.replace('#define STEALTHMESH_WIFI_PASS "unit-test-only"\n', ''),
         "Legacy mode requires a local development Wi-Fi password"),
        ("old_secret_alias", credentials.replace("CYBER_LINK_433_MASTER_PASS", "STEALTHMESH_MASTER_PASS"), None),
    ])
    template = (ROOT / "firmware/config/secrets.example.h").read_text(encoding="utf-8")
    cases.extend([
        ("local_template_inert", "", None),
        ("local_legacy_dev", "", None),
        ("local_legacy_release_rejected", "#define STEALTHMESH_PROFILE_RELEASE 1\n",
         "Unsafe legacy radio and HTTP service are forbidden in release profile"),
    ])
    cases.extend([
        ("kconfig_legacy", credentials.replace('#define STEALTHMESH_ENABLE_LEGACY 1',
                                               '#define CONFIG_STEALTHMESH_ENABLE_LEGACY 1'), None),
        ("kconfig_release_rejected", '#define STEALTHMESH_PROFILE_RELEASE 1\n' +
         credentials.replace('#define STEALTHMESH_ENABLE_LEGACY 1', '#define CONFIG_STEALTHMESH_ENABLE_LEGACY 1'),
         "Unsafe legacy radio and HTTP service are forbidden in release profile"),
    ])
    failures = 0
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        # Isolate from any developer's local secrets.h.
        (folder / "build_config.h").write_text(header, encoding="utf-8")
        for name, defines, expected in cases:
            local_secret = folder / "secrets.h"
            if name.startswith("local_"):
                local_secret.write_text(template if name == "local_template_inert" else credentials,
                                        encoding="utf-8")
            elif local_secret.exists():
                local_secret.unlink()
            source = folder / "test.cpp"
            enabled = name in ("legacy_dev", "legacy_staging", "old_secret_alias",
                               "local_legacy_dev", "kconfig_legacy")
            assertion = (f'static_assert(STEALTHMESH_ENABLE_LEGACY == {int(enabled)}, '
                         '"unexpected legacy state");\n') if expected is None else ""
            source.write_text(defines + '#include "build_config.h"\n' + assertion,
                              encoding="utf-8")
            result = subprocess.run([args.compiler, "-std=c++11", "-fsyntax-only", str(source)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            diagnostic = result.stderr.decode(errors="replace")
            passed = (result.returncode == 0 if expected is None else
                      result.returncode != 0 and expected in diagnostic)
            print(f"{name}: {'PASS' if passed else 'FAIL'}")
            if not passed:
                print(diagnostic)
                failures += 1
    return bool(failures)


if __name__ == "__main__":
    raise SystemExit(main())