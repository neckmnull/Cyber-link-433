"""Two radios with their boards in the browser: real firmware, solved circuit, simulated air.

    python tools/simulator.py            opens the window and lets guests in: their QR code is on the page
    python tools/simulator.py --no-guests    only for this computer
    python tools/simulator.py --check    prints what every assembly mistake would do
    python tools/simulator.py --test     tests of the simulator itself
See simulator/README_RU.md.
"""
import argparse
import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import sys
import threading
import webbrowser

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_two_radios import ROOT, SUFFIX, build  # noqa: E402
sys.path.insert(1, str(ROOT / "simulator"))
import guests  # noqa: E402

HOME = ROOT / "simulator"
OUT = ROOT / "build" / "simulator"


def sources():
    for folder in ("simulator", "tests/sim", "firmware"):
        yield from (p for p in (ROOT / folder).rglob("*") if p.suffix in (".h", ".cpp", ".c"))


def compile_all(compiler):
    """Returns the command that starts the simulator; builds it if any source is newer."""
    program, tests = OUT / "simulator.exe", OUT / "tests.exe"
    command = [str(program), *(str(OUT / f"{name}{SUFFIX}") for name in ("esp-lab", "esp-release", "pod")), str(HOME / "web/index.html")]
    if tests.exists() and tests.stat().st_mtime > max(p.stat().st_mtime for p in sources()):
        return command, tests
    print("Собираю прошивку и симулятор, около минуты...", flush=True)
    fresh = OUT.with_name("simulator-new")  # a build that fails half-way leaves the old one working
    shutil.rmtree(fresh, ignore_errors=True)
    fresh.mkdir(parents=True)
    build(fresh, compiler)
    common = [compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", *(f"-I{p}" for p in (HOME, ROOT / "tests", ROOT / "tests/sim", ROOT / "firmware/src"))]
    firmware = [str(fresh / f"{name}.o") for name in ("c6_peripherals", "tamper_guard", "chat_protocol", "stm32_protocol", "qr_code")]
    system = ["-lws2_32"] if os.name == "nt" else ["-pthread", "-ldl"]
    for source, target in (("main.cpp", program), ("tests.cpp", tests)):
        subprocess.run([*common, str(HOME / source), *firmware, "-o", str(fresh / target.name), *system], check=True)
    OUT.mkdir(parents=True, exist_ok=True)
    for made in sorted((p for p in fresh.iterdir() if p.is_file()), key=lambda p: p.name != program.name):  # a running simulator stops this at once
        os.replace(made, OUT / made.name)
    shutil.rmtree(fresh, ignore_errors=True)
    return command, tests


def running(port):
    try:
        return guests.ask_bench(port, "GET", "/api/state?1")[0] == 200
    except OSError:
        return False


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--test", action="store_true")
    parser.add_argument("--no-browser", action="store_true")
    parser.add_argument("--no-guests", action="store_true")
    parser.add_argument("--port", type=int, default=8433)
    args = parser.parse_args()
    if not shutil.which(args.compiler):
        parser.error("нужен компилятор C++: установите g++ или clang++ либо укажите --compiler")
    window = f"http://127.0.0.1:{args.port}/"
    if not args.test and not args.check and running(args.port):
        print(f"Стенд уже запущен: {window}", flush=True)
        return args.no_browser or webbrowser.open(window)
    command, tests = compile_all(args.compiler)
    for copy in OUT.glob(f"*{SUFFIX}.*"):  # left by a stopped simulator
        try:
            copy.unlink()
        except OSError:
            pass  # another one is running
    if args.test:
        raise SystemExit(subprocess.run([str(tests)]).returncode or subprocess.run([*command, "--test"]).returncode)
    if args.check:
        raise SystemExit(subprocess.run([*command, "--check"]).returncode)
    if not args.no_browser:
        threading.Timer(1.5, webbrowser.open, [window]).start()
    if os.name == "nt":
        ctypes.windll.kernel32.SetConsoleTitleW("Стенд Cyber-Link работает, не закрывайте это окно")
    if not args.no_guests:
        guests.invite(args.port)
    print(f"Окно: {window}   Остановить: Ctrl+C", flush=True)
    try:
        raise SystemExit(subprocess.run([*command, str(args.port)]).returncode)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
