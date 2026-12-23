"""Compile AND run the actual firmware codec with a native host C++ compiler."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("--fuzz", default="100000", help="random inputs per parser")
    args = parser.parse_args()
    if not shutil.which(args.compiler):
        parser.error('Native C++ compiler not found; install g++/clang++ or pass --compiler with its absolute path')
    # ESP-IDF and HAL entry points are not linked on the host. Check the wiring of the tested helpers.
    pod = (ROOT / "firmware/stm32/Core/Src/main.c").read_text(encoding="utf-8")
    assert pod.index("radio_ok = radio_init();") < pod.index("start_screen(&screen);")
    heard = pod.index("pod_mesh_receive(&mesh, incoming, incoming_length")
    assert heard < pod.index("if (size) {", heard) < pod.index("HAL_UART_Transmit(&huart1, frame, size, 200);", heard)
    web = (ROOT / "firmware/src/device_web.cpp").read_text(encoding="utf-8")
    assert '{"/api/sos", HTTP_POST, handle_sos,' in web
    sos = web[web.index("esp_err_t handle_sos("):web.index("esp_err_t handle_pair(")]
    assert sos.index("read_owner_form(") < sos.index("Beacon::valid(") < sos.index("cb.on_sos")
    with tempfile.TemporaryDirectory() as directory:
        executable = Path(directory) / "protocol-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"),
                        str(ROOT / "firmware/src/protocol.cpp"),
                        str(ROOT / "tests/protocol_tests.cpp"), "-o", str(executable)], check=True)
        subprocess.run([str(executable)], check=True)

        stm32_executable = Path(directory) / "stm32-protocol-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"),
                        str(ROOT / "firmware/src/stm32_protocol.cpp"),
                        str(ROOT / "tests/stm32_protocol_tests.cpp"), "-o",
                        str(stm32_executable)], check=True)
        subprocess.run([str(stm32_executable)], check=True)

        chat_executable = Path(directory) / "chat-protocol-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"),
                        str(ROOT / "firmware/src/stm32_protocol.cpp"),
                        str(ROOT / "firmware/src/chat_protocol.cpp"),
                        str(ROOT / "tests/chat_protocol_tests.cpp"), "-o",
                        str(chat_executable)], check=True)
        subprocess.run([str(chat_executable)], check=True)

        sec_executable = Path(directory) / "security-tamper-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"),
                        "-fsanitize=shift", "-fsanitize-undefined-trap-on-error",
                        str(ROOT / "firmware/src/stm32_protocol.cpp"),
                        str(ROOT / "firmware/src/chat_protocol.cpp"),
                        str(ROOT / "firmware/src/security_core.cpp"),
                        str(ROOT / "firmware/src/tamper_guard.cpp"),
                        str(ROOT / "firmware/src/c6_peripherals.cpp"),
                        str(ROOT / "tests/security_and_tamper_tests.cpp"), "-o",
                        str(sec_executable)], check=True)
        subprocess.run([str(sec_executable)], check=True)

        # Compile the board handlers themselves. Only the ESP-IDF bindings are stubbed.
        app = (ROOT / "firmware/src/chat_app.cpp").read_text(encoding="utf-8")
        handlers = []
        for name in ("vault_state_name", "pair_state_locked", "push_web_msg_locked", "mark_web_msg_status_locked",
                     "do_resume_locked", "tick_resume_locked", "do_unlock_locked", "begin_pairing_locked",
                     "next_ack_timeout_ms", "transmit_text_locked", "do_send_text_locked", "send_range_record",
                     "do_set_range_locked", "append_entry_json", "older_entries_locked", "build_web_state_json"):
            start = app.index("\n", app.index(" " + name + "("))  # end of the signature
            handlers.append(app[app.rindex("\n", 0, start):app.index("\n}", start) + 2])
        handlers.extend(["void tick_handlers(uint32_t now) {",
                         app[app.index("        const auto pair_state ="):app.index("        // Ask the pod")],
                         app[app.index("        if (pending.timed_out"):app.index("        const uint32_t errors =")],
                         "}"])
        (Path(directory) / "app_handlers.inc").write_text("\n".join(handlers), encoding="utf-8")
        offline = Path(directory) / "offline-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"), "-I", directory,
                        *(str(ROOT / "firmware/src" / (src + ".cpp")) for src in
                          ("stm32_protocol", "chat_protocol", "security_core", "radio_hal", "c6_peripherals")),
                        str(ROOT / "tests/offline_flow_tests.cpp"), "-o", str(offline)], check=True)
        subprocess.run([str(offline)], check=True)

        storage_executable = Path(directory) / "nvs-storage-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"),
                        str(ROOT / "firmware/src/security_core.cpp"),
                        str(ROOT / "tests/nvs_storage_tests.cpp"), "-o", str(storage_executable)], check=True)
        subprocess.run([str(storage_executable)], check=True)

        fuzz_executable = Path(directory) / "fuzz-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"), "-I", str(ROOT / "firmware/stm32/Core/Inc"),
                        "-fsanitize=undefined", "-fsanitize-undefined-trap-on-error",
                        *(str(ROOT / "firmware/src" / (src + ".cpp")) for src in
                          ("stm32_protocol", "chat_protocol", "security_core", "radio_hal")),
                        str(ROOT / "tests/fuzz_tests.cpp"), "-o", str(fuzz_executable)], check=True)
        subprocess.run([str(fuzz_executable), args.fuzz], check=True)

        words_executable = Path(directory) / "word-context-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                        "-fsanitize=undefined", "-fsanitize-undefined-trap-on-error",
                        "-I", str(ROOT / "firmware/src"),
                        *(str(ROOT / "firmware/src" / (src + ".cpp")) for src in ("chat_protocol", "stm32_protocol", "security_core")),
                        str(ROOT / "tests/word_context_tests.cpp"), "-o", str(words_executable)], check=True)
        subprocess.run([sys.executable, "-B", str(ROOT / "tools/make_word_book.py"), str(Path(directory) / "WORDS.DIC")], check=True)
        subprocess.run([str(words_executable), str(Path(directory) / "WORDS.DIC")], check=True)

        range_executable = Path(directory) / "range-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"),
                        str(ROOT / "tests/range_tests.cpp"), "-o", str(range_executable)], check=True)
        subprocess.run([str(range_executable)], check=True)

        pod_executable = Path(directory) / "stm32-pod-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/src"),
                        "-I", str(ROOT / "firmware/stm32/Core/Inc"),
                        str(ROOT / "firmware/src/stm32_protocol.cpp"),
                        str(ROOT / "firmware/src/radio_hal.cpp"),
                        str(ROOT / "firmware/src/chat_protocol.cpp"),
                        str(ROOT / "tests/stm32_pod_tests.cpp"), "-o",
                        str(pod_executable)], check=True)
        subprocess.run([str(pod_executable)], check=True)


        network = Path(directory) / "mesh-network-tests.exe"
        subprocess.run([args.compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "firmware/stm32/Core/Inc"),
                        str(ROOT / "tests/mesh_network_tests.cpp"), "-o", str(network)], check=True)
        subprocess.run([str(network)], check=True)


if __name__ == "__main__":
    main()