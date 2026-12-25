"""Compiles and runs the C++ tests: the firmware's own sources with a native compiler, no ESP-IDF."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TRAP = ["-fsanitize=undefined", "-fsanitize-undefined-trap-on-error"]
CORE = "chat_protocol stm32_protocol security_core"

# tests/<name>_tests.cpp: the sources from firmware/src that it needs, extra options
TESTS = {
    "stm32_protocol": ("stm32_protocol", []),
    "chat_protocol": ("chat_protocol", []),
    "security_and_tamper": (CORE + " tamper_guard c6_peripherals", ["-fsanitize=shift", "-fsanitize-undefined-trap-on-error"]),
    "nvs_storage": ("security_core", []),
    "fuzz": (CORE + " radio_hal", ["-O1", *TRAP]),
    "word_context": (CORE, ["-O1", *TRAP]),
    "group": (CORE, ["-O1", *TRAP]),
    "people": ("stm32_protocol", ["-O1", *TRAP]),
    "range": ("", ["-O2"]),
    "stm32_pod": ("stm32_protocol radio_hal chat_protocol", []),
    "mesh_network": ("", ["-O2"]),
    "screen_view": ("screen_view qr_code c6_peripherals chat_protocol", ["-O2"]),
}


def build(name, folder, compiler="g++"):
    sources, options = TESTS[name]
    program = Path(folder) / f"{name}.exe"
    subprocess.run([compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror", *options,
                    "-I", str(ROOT / "firmware/src"), "-I", str(ROOT / "firmware/stm32/Core/Inc"),
                    *(str(ROOT / f"firmware/src/{source}.cpp") for source in sources.split()),
                    str(ROOT / f"tests/{name}_tests.cpp"), "-o", str(program)], check=True)
    return program


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("--fuzz", default="100000", help="random inputs per parser")
    args = parser.parse_args()
    if not shutil.which(args.compiler):
        parser.error("Native C++ compiler not found; install g++/clang++ or pass --compiler with its absolute path")
    # HAL entry points are not linked on the host. Check the wiring of the tested helpers.
    pod = (ROOT / "firmware/stm32/Core/Src/main.c").read_text(encoding="utf-8")
    assert pod.index("radio_ok = radio_init();") < pod.index("start_screen(&screen);")
    heard = pod.index("pod_mesh_receive(&mesh, incoming, incoming_length")
    assert heard < pod.index("if (size) {", heard) < pod.index("HAL_UART_Transmit(&huart1, frame, size, 200);", heard)
    with tempfile.TemporaryDirectory() as folder:
        words = str(Path(folder) / "WORDS.DIC")
        subprocess.run([sys.executable, "-B", str(ROOT / "tools/make_word_book.py"), words], check=True)
        for name in TESTS:
            options = {"fuzz": [args.fuzz], "word_context": [words]}.get(name, [])
            subprocess.run([str(build(name, folder, args.compiler)), *options], check=True)


if __name__ == "__main__":
    main()
