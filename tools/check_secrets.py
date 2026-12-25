"""Small baseline guard, not a replacement for GitHub secret scanning/history audit."""
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PRIVATE_KEY = re.compile(rb"-----BEGIN (?:RSA |EC |OPENSSH |DSA |ENCRYPTED )?PRIVATE KEY-----")
SECRET_SUFFIXES = {".pem", ".key", ".p12", ".pfx"}


def violations(path, content):
    result = []
    if path.name == "secrets.h" or path.suffix.lower() in SECRET_SUFFIXES:
        result.append("local secret/key file is tracked")
    if PRIVATE_KEY.search(content):
        result.append("private key marker found")
    return result


def main():
    try:
        names = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT, stderr=subprocess.DEVNULL).decode("utf-8").split("\0")
    except (OSError, subprocess.CalledProcessError):  # an unpacked archive: every file in it is checked, but not what was built here
        names = [path.relative_to(ROOT).as_posix() for path in ROOT.rglob("*") if path.relative_to(ROOT).parts[0] != "build"]
    errors = []
    for name in filter(None, names):
        path = ROOT / name
        if path.is_file():
            errors.extend(f"{name}: {error}" for error in violations(path, path.read_bytes()))
    for error in errors:
        print(error)  # Never print matching secret values.
    print(f"Tracked-file secret guard: {len(errors)} violation(s)")
    return bool(errors)


if __name__ == "__main__":
    raise SystemExit(main())