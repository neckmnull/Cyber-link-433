<img src="docs/brand/icon.png" width="112" alt="Cyber Link">

# Cyber Link

[![Firmware CI](https://github.com/neckmnull/StealthMesh/actions/workflows/firmware.yml/badge.svg)](https://github.com/neckmnull/StealthMesh/actions/workflows/firmware.yml)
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
[найденные ошибки и их тесты](docs/BUGS_RU.md). Подробнее: [docs/README.md](docs/README.md) ·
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
| Two-radio chat | end-to-end encrypted: X25519 pairing with a 6-digit code, AES-256-CCM with a new key per message, replay protection, encrypted receipts with retries, a new session after a reboot without comparing the code again; open SOS beacon sent by the radio itself |
| ESP32-C6 firmware | native ESP-IDF 5.4.1; screen, rotary encoder, PIN and duress PIN, tamper sensor, battery, Wi-Fi access for the phone |
| STM32 radio pod | own firmware in `firmware/stm32`: 433.175 MHz LoRa, forwards only valid frames, reports RSSI/SNR |
| Mesh | radio pods send on the packets of others, up to ten hops (1 to 15 by choice), without any keys; a pod with only power is a relay: [docs/MESH_RU.md](docs/MESH_RU.md) |
| Phone | Flutter app in `cyber_link_app`, and a web page served by the radio itself |
| Tests and CI | two complete radios run on a computer from the real firmware sources; every known bug can be put back to see its test fail; CI builds the C3 profiles and both C6 chat images |

The encrypted firmware is covered by host tests and by a simulator of both boards but **has not been run on the
real boards yet**; the
two-board test of 2026-11-15 used the older unencrypted version. Groups, a third correspondent
and OTA are not implemented. See [`docs/PROJECT_STATUS.md`](docs/PROJECT_STATUS.md) before making
security or capability claims, and [готовность к сдаче](docs/RELEASE_STATUS_RU.md).

## Quick start

Install **ESP-IDF v5.4.1** (the build stops on any other version), activate it, then from
the repository root:

```sh
idf.py -B build/c6 -DIDF_TARGET=esp32c6 -DSTEALTHMESH_PROFILE=dev build
idf.py -B build/c6 -p COM3 flash monitor
```

The board prints `C6_READY`. Host tests need Python and a native g++/clang++ only:

```sh
python -m unittest discover -s tests -v
python tools/test_build_config.py
python tools/test_protocol.py
python tools/test_two_radios.py      # two complete radios, 35 scenarios
python tools/test_regressions.py     # puts every known bug back, its test must fail
python tools/test_on_board.py        # the quick start on the calculated boards
python tools/check_secrets.py
```

The full guide — ESP-IDF install on Windows/Linux/macOS/Docker, chat builds for two
nodes, flashing without ESP-IDF and common errors — is in
[`docs/BUILD_RU.md`](docs/BUILD_RU.md).

| Build | Build directory | Boot marker |
|---|---|---|
| ESP32-C6, safe default | `build/c6` | `C6_READY` |
| ESP32-C6, chat node 1 / 2 | `build/node1`, `build/node2` | `CHAT_READY` |
| ESP32-C3, `dev` / `staging` / `release` | `build/dev` … | `BASELINE_READY` |

The C6 transport is disabled by default and fails closed until
`STEALTHMESH_C6_PINOUT_CONFIRMED` is set after checking the board. The `release` profile
rejects the unsafe legacy opt-in. `release` names a build profile, **not production
readiness**.

## Repository layout

```text
firmware/src/              ESP-IDF application: entry point, chat, display, UART transport, legacy C3 path
firmware/stm32/            STM32 UART-to-LoRa bridge for the E22-400MBH-SC radio board
firmware/config/           Build guards, board profiles and local secrets template
config/                    dev / staging / release sdkconfig defaults
tests/                     Host tests; tests/sim/ holds the models of the chips, the wires and the air
tools/                     Test runners, limited secret guard, STM32 flashing through the ESP32-C6
cyber_link_app/            Phone app (Flutter)
frontend/companion/        Web page served by the radio
frontend/mockups/          Standalone UI concept; not connected to a real backend
docs/                      Documentation, see docs/README.md
  PROJECT_STATUS.md        Audited source of truth for implemented capabilities
  BUILD_RU.md              Build, flash and test guide (Russian)
  design/                  Aspirational/legacy design proposals
CONTRIBUTING.md            Team workflow and review rules
SECURITY.md                Vulnerability reporting and secret-handling policy
```

## Immediate priorities

1. Run the encrypted firmware on two boards and measure 100 messages (`tools/measure_link.py`).
2. Measure transmit power; adjust it to the local limit.
3. Rotate the exposed PEM keys and remove them and the browser profile from the Git history.
4. Independent review of the cryptography, then flash encryption and secure boot.

Proprietary, all rights reserved: copying or using the code without written permission is
not allowed. See [LICENSE](LICENSE).
