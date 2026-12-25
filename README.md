<img src="docs/brand/icon.png" width="112" alt="Cyber Link">

# Cyber Link

[![Firmware CI](https://github.com/neckmnull/Cyber-link-433/actions/workflows/firmware.yml/badge.svg)](https://github.com/neckmnull/Cyber-link-433/actions/workflows/firmware.yml)
![ESP-IDF 5.4.1](https://img.shields.io/badge/ESP--IDF-5.4.1-E7352C)
![ESP32-C6](https://img.shields.io/badge/target-ESP32--C6-0A7BBB)
![433 MHz LoRa](https://img.shields.io/badge/radio-433%20MHz%20LoRa-6E56CF)
![Status: prototype](https://img.shields.io/badge/status-prototype-orange)

Cyber Link (CL-433) is an **early autonomous peer-to-peer radio-link prototype** with
a small mesh: other radios carry its packets on. A node is a Waveshare ESP32-C6-LCD-1.47
board connected over UART to an EBYTE E22-400MBH-SC radio board (STM32 + SX1268,
410–493 MHz). Its former working name StealthMesh survives in
folder, macro and file names.

**Главный документ: [открытая документация, PDF](docs/Cyber-Link_open.pdf). [Что изменилось](docs/CHANGES_RU.md) ·
[найденные ошибки и их тесты](docs/BUGS_RU.md) · [сеть mesh](docs/MESH_RU.md) · [группа](docs/GROUPS_RU.md) · [корпус и сборка](hardware/case/README.md). Подробнее: [docs/README.md](docs/README.md) ·
[сборка и прошивка](docs/BUILD_RU.md) · [быстрый старт](docs/C6_CHAT_QUICKSTART_RU.md)**

> [!WARNING]
> This repository is research/prototype software. It is **not a secure messenger**, is
> not production-ready, and must not be used where confidentiality, integrity, safety,
> or reliable delivery matters.

```mermaid
flowchart LR
    pc1["PC console"] <-->|USB| c61["ESP32-C6"]
    c61 <-->|UART| r1["E22-400MBH-SC<br/>STM32 + SX1268"]
    r1 <-.->|"433 MHz LoRa"| r2["E22-400MBH-SC<br/>STM32 + SX1268"]
    r2 <-->|UART| c62["ESP32-C6"]
    c62 <-->|USB| pc2["PC console"]
```

## What exists today

| Area | State |
|---|---|
| Two-radio chat | end-to-end encrypted: X25519 pairing with a 6-digit code, AES-256-CCM with a new key per message, replay protection, encrypted confirmations with retries, encrypted keys and history on microSD (plus a 60-language word book), scheduled key rotation, licensed 1 W open callsign mode, a new session after a reboot without comparing the code again; open SOS beacon sent by the radio itself |
| Group | one group of up to 8 radios with a shared AES-256-CCM key, key rotation on join, leave, removal and schedule, and per-member delivery count ("2 of 3"): [docs/GROUPS_RU.md](docs/GROUPS_RU.md) |
| ESP32-C6 firmware | native ESP-IDF 5.4.1; screen, rotary encoder, PIN and duress PIN, tamper sensor, battery, microSD, Wi-Fi access for the phone |
| STM32 radio pod | own firmware in `firmware/stm32`: 433.175 MHz LoRa, forwards only valid frames, reports RSSI/SNR |
| Mesh | radio pods send on the packets of others, up to ten hops (1 to 15 by choice), without any keys; a pod with only power is a relay: [docs/MESH_RU.md](docs/MESH_RU.md) |
| Phone | Flutter app in `cyber_link_app`, and a web page served by the radio itself |
| Tests and CI | two complete radios run on a computer from the real firmware sources; every known bug can be put back to see its test fail; CI builds both variants of the firmware |

The encrypted firmware, mesh, group, microSD storage and 1 W callsign mode are covered by host tests and by a simulator of both boards but **have not been run on the
real boards yet** (casing strength is also calculated, not drop-tested); the
two-board test of 2026-11-15 used the older unencrypted version. Multiple groups, a second separate
1-to-1 peer chat, Bluetooth and OTA are not implemented. See [`docs/PROJECT_STATUS.md`](docs/PROJECT_STATUS.md) before making
security or capability claims, and [готовность к сдаче](docs/RELEASE_STATUS_RU.md).

## Quick start

Install **ESP-IDF v5.4.1** (the build stops on any other version), activate it, then from
the repository root:

```sh
idf.py -B build/dev build
idf.py -B build/dev -p COM3 flash monitor
```

The board prints `CHAT_READY`. Host tests need Python and a native g++/clang++ only:

```sh
python -m unittest discover -s tests -v
python tools/test_protocol.py
python tools/test_two_radios.py      # complete radios on host, 89 scenarios
python tools/test_regressions.py     # puts every known bug back, its test must fail
python tools/test_on_board.py        # the quick start on the calculated boards
python tools/check_secrets.py
```

The full guide — ESP-IDF install on Windows/Linux/macOS/Docker, flashing without ESP-IDF and common
errors — is in
[`docs/BUILD_RU.md`](docs/BUILD_RU.md).

The firmware is the same for every radio. `-DSTEALTHMESH_PROFILE=dev` (default) is for an open bench: the sensor of
the case only reports. `release` erases the keys when the case is opened; the name means a build variant, **not
production readiness**.

## Repository layout

```text
firmware/src/              Firmware of the radio, see docs/PROJECT_ANALYSIS_RU.md
firmware/stm32/            STM32 UART-to-LoRa bridge for the E22-400MBH-SC radio board
firmware/config/           Build variant and the pins of the board
config/                    dev / release sdkconfig defaults, flash layout
tests/                     Host tests; tests/sim/ holds the models of the chips, the wires and the air
tools/                     Test runners, limited secret guard, STM32 flashing through the ESP32-C6
cyber_link_app/            Phone app (Flutter)
frontend/companion/        Web page served by the radio
hardware/case/             Printed case: STL files and the assembly guide (Russian)
docs/                      Documentation, see docs/README.md
  PROJECT_STATUS.md        Audited source of truth for implemented capabilities
  BUILD_RU.md              Build, flash and test guide (Russian)
  design/                  Design proposals, not implementation
CONTRIBUTING.md            Team workflow and review rules
SECURITY.md                Vulnerability reporting and secret-handling policy
```

## Immediate priorities

1. Run the encrypted firmware on two boards and measure 100 messages (`tools/measure_link.py`).
2. Measure transmit power; adjust it to the local limit.
3. Independent review of the cryptography, then flash encryption and secure boot.

Proprietary, all rights reserved: copying or using the code without written permission is
not allowed. See [LICENSE](LICENSE).
