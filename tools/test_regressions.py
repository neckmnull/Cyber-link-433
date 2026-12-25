"""Puts every bug we have found back into a copy of the code and checks that a test notices it.

    python tools/test_regressions.py               all bugs (about 5 minutes)
    python tools/test_regressions.py R12 W3        chosen bugs
    python tools/test_regressions.py --flutter     also the bugs of the app, needs Flutter
The numbers are the ones in docs/BUGS_RU.md. A bug whose line has changed is reported as an error: then
this list has to be updated together with the code.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[1]
SRC, POD, WEB, APP = "firmware/src/", "firmware/stm32/Core/", "frontend/companion/js/", "cyber_link_app/lib/"
PARTS = ("firmware", "tests", "tools", "frontend", "config", ".github", "CMakeLists.txt", "sdkconfig.defaults",
         "README.md", "SECURITY.md", "CONTRIBUTING.md", "docs")
WEB_TESTS = "python tests.test_companion_app.JsBehaviourTests"


class Bug(NamedTuple):
    id: str
    file: str
    good: str  # a line of the present code
    bad: str  # the same place with the bug
    suite: str  # which test must fail


BUGS = [
    # ---- a day with the radio
    Bug("R33", POD + "Inc/pod_mesh.h", "const unsigned i = (m->given_at + 4U - k) % 4U;", "const unsigned i = 4U - k;", "host"),
    Bug("R34", SRC + "chat_app.cpp", "if ((++texts_lost >= 2 || keys_restored) && !resume->running())",
        "if (keys_restored && !resume->running())", "radios other_radio_without_keys"),
    Bug("R35", SRC + "screen_view.cpp", "const string bot3 = dash < s.sas_code.size() ? s.sas_code.substr(dash + 1) : \"\";",
        "const string bot3 = s.sas_code.substr(3, 3);", "host"),
    Bug("R36", SRC + "chat_app.cpp", "if (!history.take_spare(master)) card_failed_locked();", "", "radios card_away_and_back"),
    Bug("R37", SRC + "chat_app.cpp", "if (card::history_to_flash() && history.open()) {", "if (false) {",
        "radios card_that_only_reads"),
    Bug("R38", SRC + "chat_app.cpp", "        add_text_locked(std::move(entry));\n        flush_card_locked();\n",
        "        add_text_locked(std::move(entry));\n", "radios group_power_cut"),
    Bug("R39", SRC + "chat_app.cpp", "if (ok) ui->sent();", "if (ui->sent(); ok) {}", "radios buttons_of_every_day"),
    Bug("R40", SRC + "chat_app.cpp", "pressed_in_dark = !screen_on;", "pressed_in_dark = false;", "radios buttons_of_every_day"),
    Bug("W12", WEB + "app.js", "if (st.errCount >= 3 && Date.now() - st.lostAt >= 120000 && st.s) {", "if (st.errCount >= 3 && st.s) {",
        WEB_TESTS),
    # ---- link
    Bug("R1", SRC + "security_core.cpp",
        "if (state_ == PairState::WaitCommit || state_ == PairState::WaitReveal) out = fragment_message(1, self_commit_body_);",
        "", "radios pairing_by_radio"),
    Bug("R2", SRC + "chat_app.cpp", "} else if (st == security::PairState::Established && !pair_done) {",
        "} else if (st == security::PairState::Established) {", "radios strangers_on_air"),
    Bug("R3", SRC + "security_core.h", "constexpr uint32_t max_rx_gap = 1024;", "constexpr uint32_t max_rx_gap = 8;",
        "radios long_silence"),
    Bug("R4", SRC + "chat_app.cpp", "if (fresh || acks->repeated(packet.bytes, mid)) {", "if (fresh) {",
        "radios lost_receipt"),
    Bug("R5", SRC + "chat_app.cpp", "radio->read_raw(raw_buf, sizeof(raw_buf), 20);",
        "radio->read_raw(raw_buf, sizeof(raw_buf), 4);", "radios last_heard"),
    Bug("R6", SRC + "security_core.cpp", "if (state_ != PairState::Established) state_ = PairState::MitmDetected;",
        "state_ = PairState::MitmDetected;", "host"),
    Bug("R7", POD + "Inc/pod_oled.h", "screen_ok = HAL_I2C_IsDeviceReady(&hi2c2, 0x78, 1, 25) == HAL_OK;",
        "screen_ok = true;", "host"),
    # ---- range and SOS
    Bug("R8", SRC + "range_agreement.h", "        target_ = target;\n        id_ = id;\n        initiator_ = true;",
        "        far_ = target_ = target;\n        id_ = id;\n        initiator_ = true;", "radios range_is_agreed"),
    Bug("R9", SRC + "range_agreement.h", "(settled_ ? 1800000U : 75000U)", "75000U", "radios half_an_hour_out_of_range"),
    Bug("R10", SRC + "radio_events.h", "for (int sf : {7, 9}) {", "for (int sf : {7}) {", "radios sos_without_pairing"),
    Bug("R11", SRC + "c6_peripherals.cpp", "if (ctx.sos || confirm_sos_) {", "if (true) {", "radios sos_from_the_knob"),
    # ---- owner
    Bug("R12", SRC + "chat_app.cpp", "    security::fill_random(rnd, sizeof(rnd)); // the first call",
        "    // the first call", "radios wrong_codes"),
    Bug("R13", SRC + "chat_app.cpp", "const bool opened = vault->last_pin_ok();",
        "const bool opened = st == security::VaultState::Armed || st == security::VaultState::DecoyMode;",
        "radios wrong_codes"),
    Bug("R14", SRC + "chat_app.cpp", "    if (vault->state() != security::VaultState::Uninitialized &&\n"
        "        vault->state() != security::VaultState::Zeroized) {", "    if (false) {", "radios wrong_codes"),
    Bug("R15", SRC + "security_core.cpp", "        ++blob_.failed_attempts;\n        if (persist) persist();",
        "        ++blob_.failed_attempts;\n        (void)persist;", "host"),
    Bug("R16", SRC + "chat_app.cpp", "return pin.size() == 4 && ", "return pin.size() >= 4 && ", "radios codes_are_four_digits"),
    Bug("R17", SRC + "chat_app.cpp", "const bool visible = open && authorized;", "const bool visible = true;",
        "radios lock_hides_the_chat"),
    Bug("R18", SRC + "chat_app.cpp", "    if (st == security::VaultState::Locked) {\n        s.vault", "    if (false) {\n        s.vault",
        "radios lock_hides_the_chat"),
    Bug("R19", SRC + "chat_app.cpp", "    if (st == security::VaultState::Zeroized) {\n        s.vault", "    if (false) {\n        s.vault",
        "radios erase_leaves_nothing"),
    Bug("R20", SRC + "chat_app.cpp", "    vault->lock();\n    offline.resuming = false;",
        "    vault->lock();\n    device_web::stop_server();\n    offline.resuming = false;", "radios lock_hides_the_chat"),
    Bug("R21", SRC + "chat_app.cpp", "static_cast<unsigned>(pair_state_locked()),\n                offline.show_channel(channel->active()) ? 1 : 0,",
        "static_cast<unsigned>(pairing->state()),\n                channel->active() ? 1 : 0,", "radios duress"),
    Bug("R22", SRC + "security_core.cpp", "        secure_zero(pin_key.data(), pin_key.size());\n        if (is_duress) {\n            last_pin_ok_ = true;",
        "        secure_zero(pin_key.data(), pin_key.size());\n        if (true) {\n            last_pin_ok_ = true;", "radios duress"),
    # ---- sensor, screen, sound
    Bug("R23", SRC + "tamper_guard.cpp", "if (repeats_ < 3 ||", "if (repeats_ < 1 ||", "radios sensor_in_release"),
    Bug("R24", SRC + "tamper_guard.cpp", "if (io1_mv < 300) return ColdStatus::ColdBatteryRemoved;",
        "if (io1_mv < 300) return ColdStatus::WeakCell;", "radios sensor_in_release"),
    Bug("R25", SRC + "tamper_guard.cpp", "        if (warning_) return LiveEvent::None;\n", "", "radios sensor_in_release"),
    Bug("R26", SRC + "chat_app.cpp", "if (screen_on && now_ms() - last_activity_ms > screen_off_after_ms) {",
        "if (screen_on && now - last_activity_ms > screen_off_after_ms) {", "radios screen_wakes_and_stays"),
    Bug("R27", SRC + "c6_peripherals.cpp", "    if (!started_) {\n        started_ = true;\n        step_start_ms_ = now_ms;\n    }",
        "    if (!started_) {\n        started_ = true;\n        step_start_ms_ = now_ms - 90;\n    }", "radios buttons_make_sounds"),
    Bug("R28", SRC + "chat_app.cpp", "} else if (ev != lab_event && now - lab_shown_ms >= 10000) {", "} else {",
        "radios bench_without_sensor"),
    Bug("R30", SRC + "chat_app.cpp", "std::min(current - phone_seen, current - wifi_on_at_ms)",
        "(current - (static_cast<int32_t>(phone_seen - wifi_on_at_ms) > 0 ? phone_seen : wifi_on_at_ms))",
        "radios clock_overflow"),
    Bug("R31", SRC + "screen_view.cpp", "if (s.vault == Vault::Zeroized) draw_erased();", "if (false) draw_erased();",
        "radios sensor_in_release"),
    Bug("R32", SRC + "menu.h", '"Ё", "Ж", "З"', '"Е", "Ж", "З"', "host"),
    # ---- web page of the radio
    Bug("W1", WEB + "app.js", "if (at !== epoch) { // locked, erased or sent meanwhile: ask again", "if (false) {", WEB_TESTS),
    Bug("W2", WEB + "app.js", "      if (at !== wipes) return; // that conversation is gone, and so is its queue\n"
        "      if (r.code === 403) { enterGate('Locked', false); return; }\n"
        "      if (r.ok) st.outbox = st.outbox.filter((o) => o !== item);",
        "      if (r.ok) st.outbox.splice(st.outbox.indexOf(item), 1);", WEB_TESTS),
    Bug("W3", WEB + "app.js", "msgs.forEach((m, i) => { m.key = win[n + i] ? win[n + i].key : ++st.keys; });", "msgs.forEach((m) => { m.key = m.id; });",
        WEB_TESTS),
    Bug("W4", WEB + "transports.js", "s[k] = s[k] === true;", "s[k] = s[k];", WEB_TESTS),
    Bug("W5", WEB + "transports.js", ".filter((m) => m && Number.isInteger(m.id) && typeof m.st === 'string' && typeof m.text === 'string');",
        ";", WEB_TESTS),
    Bug("W6", WEB + "transports.js", "return Promise.race([all, late])", "return all", WEB_TESTS),
    Bug("W7", WEB + "app.js", "if (ttl && now - born > ttl * 1000) st.gone.add(it.key); // for good, even if the clock is set back",
        "if (ttl && now - born > ttl * 1000) continue;", WEB_TESTS),
    Bug("W8", WEB + "app.js", ".replace(/[\\x00-\\x1f\\x7f-\\x9f]+/g, ' ').trim(); // the firmware refuses line breaks", ".trim();",
        WEB_TESTS),
    Bug("W9", WEB + "codec_clru.js", "return validCoord(lat, lon) ? { lat, lon, acc } : null;", "return { lat, lon, acc };",
        WEB_TESTS),
    Bug("W10", WEB + "app.js", "sos = s0.msgs.filter(isSosMsg), msgs = secretMsgs(s0),", "sos = [], msgs = s0.msgs,", WEB_TESTS),
    Bug("W11", WEB + "app.js", "if (!r.ok) el.value = st.s[shown]; app.toast(r.text); });",
        "if (!r.ok) el.value = st.s[shown]; app.say(r.text); });", WEB_TESTS),
    # ---- tools
    Bug("T1", "tools/pack_companion_pwa.py", 'packed[9] = 0xFF  # "unknown OS"', 'packed[9] = 0x0A  # "unknown OS"',
        "python tests.test_companion_app.PackBudgetTests"),
    Bug("T2", "tools/stm32_uart_flash.py", "if chip != CHIP_ID:", "if False:", "python tests.test_flash_tools"),
    Bug("T3", "tools/build_and_flash_device.ps1", 'if ($Action -eq "flash" -and $PSBoundParameters.ContainsKey("Profile")) {',
        "if ($false) {", "python tests.test_flash_tools"),
    # ---- the phone app
    Bug("F1", APP + "core/backend/radio_backend.dart", "      _closeSession(); // now, not after the next poll: the link may be gone\n",
        "", "flutter"),
    Bug("F2", APP + "core/backend/radio_backend.dart", "if (reply.code == 403) return _lostAccess();", "", "flutter"),
    Bug("F3", APP + "core/backend/radio_backend.dart", "    _node = _node?.withoutSecrets();\n    _wipe();", "    _wipe();", "flutter"),
    Bug("F4", APP + "core/backend/radio_backend.dart", "_peerKey != next.peerKey) _dropQueue();", "_peerKey != next.peerKey) {}",
        "flutter"),
    Bug("F5", APP + "core/backend/radio_backend.dart", "        _confirmedAt = null; // cancelled, timed out or started again",
        "", "flutter"),
    Bug("F6", APP + "core/backend/radio_backend.dart", "        _confirmedAt = null; // the radio may finish another exchange unseen\n",
        "", "flutter"),
    Bug("F7", APP + "shared/models/node_state.dart", "      sos: switch (source['sos']) {\n        final bool value => value,\n        _ => null,",
        "      sos: switch (source['sos']) {\n        final bool value => value,\n        _ => false,", "flutter"),
    Bug("F8", APP + "app/state/app_controller.dart", "if (radio.epoch != epoch) return", "if (false) return", "flutter"),
    Bug("F9", APP + "core/backend/radio_backend.dart", "      if (_removeExpired()) notifyListeners();\n", "", "flutter"),
    Bug("F10", APP + "core/backend/radio_backend.dart", "r'[\\x00-\\x1F\\x7F-\\x9F]+'", "r'[\\x00-\\x09\\x7F]+'", "flutter"),
    Bug("F11", APP + "core/backend/radio_backend.dart", "        if (!item.beacon) item,", "        item,", "flutter"),
]


def run(tree, suite):
    """Runs one suite in `tree`; returns (passed, output)."""
    kind, _, name = suite.partition(" ")
    command = {
        "radios": [sys.executable, "-B", "tools/test_two_radios.py", *name.split()],
        "host": [sys.executable, "-B", "tools/test_protocol.py", "--fuzz", "2000"],
        "python": [sys.executable, "-B", "-m", "unittest", name],
        "flutter": [shutil.which("flutter") or "flutter", "test", "--no-pub", "test/unit/session_safety_test.dart"],
    }[kind]
    done = subprocess.run(command, cwd=tree / "cyber_link_app" if kind == "flutter" else tree, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=900)
    return done.returncode == 0, done.stdout.decode("utf-8", "replace")


def copy_tree(target, with_app):
    for part in PARTS:
        source = ROOT / part
        if source.is_dir():
            shutil.copytree(source, target / part, ignore=shutil.ignore_patterns("__pycache__", "*.pdf", "*.pptx", "fonts", "assets"))
        elif source.exists():
            shutil.copy2(source, target / part)
    if with_app:
        shutil.copytree(ROOT / "cyber_link_app", target / "cyber_link_app",
                        ignore=shutil.ignore_patterns("build", ".gradle", "flutter_build", "ios", "macos", "windows", "linux"))


def check(bug, folder):
    path = folder / bug.file
    text = path.read_bytes().decode("utf-8")
    good, bad = (part.replace("\n", "\r\n") if "\r\n" in text else part for part in (bug.good, bug.bad))
    if text.count(good) != 1:
        return f"{bug.id}: ERROR, the line is found {text.count(good)} times in {bug.file}"
    path.write_bytes(text.replace(good, bad).encode("utf-8"))
    try:
        passed, output = run(folder, bug.suite)
    finally:
        path.write_bytes(text.encode("utf-8"))
    if any(sign in output for sign in ("does not compile", "Compilation failed", ": error:", ": Error:", "No tests ran")):
        return f"{bug.id}: ERROR, the changed code does not build\n{output[-1500:]}"
    if passed:
        return f"{bug.id}: NOT NOTICED by {bug.suite}"
    reason = next((line for line in output.splitlines() if "FAIL" in line or "[E]" in line or "Assertion" in line), "failed")
    return f"{bug.id}: noticed, {bug.suite}: {reason.strip()[:150]}"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--flutter", action="store_true", help="also put back the bugs of the phone app")
    parser.add_argument("bugs", nargs="*")
    args = parser.parse_args()
    unknown = set(args.bugs) - {b.id for b in BUGS}
    if unknown:
        parser.error(f"unknown: {', '.join(sorted(unknown))}")
    chosen = [b for b in BUGS if (b.id in args.bugs if args.bugs else args.flutter or b.suite != "flutter")]
    workers = max(1, min(4, (os.cpu_count() or 2) // 4))
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as directory:
        folders = [Path(directory) / str(i) for i in range(workers)]
        for folder in folders:
            copy_tree(folder, any(b.suite == "flutter" for b in chosen))
        # The untouched copy has to pass, or a failure below would prove nothing.
        suites = {b.suite for b in chosen}
        together = " ".join(sorted(s.partition(" ")[2] for s in suites if s.startswith("radios")))
        for suite in sorted(s for s in suites if not s.startswith("radios")) + (["radios " + together] if together else []):
            passed, output = run(folders[0], suite)
            if not passed:
                raise SystemExit(f"{suite} fails on the present code:\n{output[-3000:]}")
        results = []

        def lane(number):
            for bug in chosen[number::workers]:
                results.append(check(bug, folders[number]))
                print(results[-1], flush=True)

        with ThreadPoolExecutor(workers) as pool:
            list(pool.map(lane, range(workers)))
    missed = [r for r in results if ": noticed" not in r]
    print(f"{len(results) - len(missed)} of {len(results)} bugs are noticed when they come back")
    return bool(missed)


if __name__ == "__main__":
    sys.exit(main())
