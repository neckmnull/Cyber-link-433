"""Two complete radios on this computer: the real ESP32 application, web server and pod firmware.

    python tools/test_two_radios.py                 all scenarios
    python tools/test_two_radios.py duress          chosen scenarios
Only the chips, the wires, the screen and the air are simulated, see tests/sim/.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

import make_word_book

ROOT = Path(__file__).resolve().parents[1]
ESP_HEADERS = ("esp_err.h esp_event.h esp_netif.h esp_now.h esp_system.h esp_timer.h esp_wifi.h esp_http_server.h nvs.h "
               "nvs_flash.h sdkconfig.h freertos/FreeRTOS.h freertos/semphr.h freertos/task.h").split()
POD_HEADERS = ("main.h gpio.h i2c.h spi.h tim.h u8g2_hal.h usb_device.h sx126x.h sx126x_hal.h").split()
MODULES = "stm32_protocol chat_protocol security_core radio_hal tamper_guard c6_peripherals qr_code".split()
SUFFIX = ".dll" if shutil.which("cmd.exe") else ".so"


def build(out, compiler="g++", root=ROOT):
    """Builds the two firmware images of `root` and the test program; returns the command to run."""
    sim, src = ROOT / "tests/sim", root / "firmware/src"
    for folder, names, target in (("esp", ESP_HEADERS, "esp_idf.h"), ("pod", POD_HEADERS, "pod_hal.h")):
        for name in names:
            (out / folder / name).parent.mkdir(parents=True, exist_ok=True)
            (out / folder / name).write_text(f'#include "{target}"\n', encoding="utf-8")
    common = [compiler, "-O1", "-g0"]
    position = [] if SUFFIX == ".dll" else ["-fPIC", "-fvisibility=hidden", "-pthread"]
    jobs, objects = [], []
    for name in MODULES:
        objects.append(str(out / f"{name}.o"))
        jobs.append([*common, "-std=c++17", *position, "-include", str(sim / "sim_random.h"), "-I", str(src),
                     "-c", str(src / f"{name}.cpp"), "-o", objects[-1]])
    images = {"lab": ["-DCONFIG_STEALTHMESH_TAMPER_LAB_MODE=1"], "release": ["-DSTEALTHMESH_PROFILE_RELEASE=1"]}
    for kind, flags in images.items():
        jobs.append([*common, "-std=c++17", *position, "-DESP_PLATFORM=1", "-DCONFIG_STEALTHMESH_C6_ENABLE_STM32_TRANSPORT=1",
                     *flags, "-I", str(out / "esp"), "-I", str(sim), "-I", str(src), "-I", str(root / "firmware/config"),
                     "-c", str(sim / "esp_image.cpp"), "-o", str(out / f"esp-{kind}.o")])
    pod = str(out / f"pod{SUFFIX}")
    jobs.append([*common, "-x", "c", "-std=gnu11", "-Wall", "-fexceptions", *position, "-shared", "-I", str(out / "pod"),
                 "-I", str(sim), "-I", str(root / "firmware/stm32"), "-I", str(root / "firmware/stm32/Core/Inc"),
                 str(sim / "pod_image.c"), "-o", pod])
    program = str(out / "two-radios-tests.exe")
    jobs.append([*common, "-std=c++17", "-Wall", "-Wextra", "-Werror", *([] if SUFFIX == ".dll" else ["-pthread"]),
                 "-I", str(ROOT / "firmware/src"), str(ROOT / "tests/two_radios_tests.cpp"), "-o", program, *([] if SUFFIX == ".dll" else ["-ldl"])])
    running = [subprocess.Popen(job) for job in jobs]
    if any([process.wait() for process in running]):
        raise SystemExit("the simulator does not compile")
    (out / "WORDS.DIC").write_bytes(make_word_book.make(["ru", "en", "kk", "zh_cn"])[0])
    libraries = []
    for kind in images:
        libraries.append(str(out / f"esp-{kind}{SUFFIX}"))
        subprocess.run([*common, "-shared", *position, str(out / f"esp-{kind}.o"), *objects, "-o", libraries[-1]],
                       check=True)
    return [program, *libraries, pod]


def run(command, scenarios=()):
    """Runs every scenario in a process of its own; returns {name: output} of the failed ones."""
    names = subprocess.run([*command, "--list"], check=True, capture_output=True, text=True).stdout.split()
    unknown = set(scenarios) - set(names)
    if unknown:
        raise SystemExit(f"unknown scenarios: {', '.join(sorted(unknown))}")

    def one(name):
        try:
            done = subprocess.run([*command, name], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=900)
            return name, done.returncode, done.stdout.decode("utf-8", "replace")
        except subprocess.TimeoutExpired:
            return name, 1, f"FAIL [{name}] hangs\n"

    failed = {}
    with ThreadPoolExecutor(max(2, (os.cpu_count() or 2) // 2)) as pool:
        for name, code, text in pool.map(one, scenarios or names):
            print(text, end="" if text.endswith("\n") else "\n", flush=True)
            if code:
                failed[name] = text
    return failed


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("scenarios", nargs="*")
    args = parser.parse_args()
    if not shutil.which(args.compiler):
        parser.error("Native C++ compiler not found; install g++/clang++ or pass --compiler with its absolute path")
    with tempfile.TemporaryDirectory() as directory:
        failed = run(build(Path(directory), args.compiler), args.scenarios)
    if failed:
        raise SystemExit(f"FAILED: {', '.join(failed)}")
    print("Two complete radios: PASS")


if __name__ == "__main__":
    main()
