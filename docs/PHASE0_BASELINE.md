# Phase 0 — native ESP-IDF baseline

## Scope and status

The application has been ported to native **ESP-IDF v5.4.1**, without an Arduino
compatibility layer. This is a software migration, not a secure-protocol replacement
or closure of P0-01/G1. Firmware builds, remote CI and physical testing remain
unverified. See [PROJECT_STATUS.md](PROJECT_STATUS.md) and [ROADMAP.md](ROADMAP.md).

## Build contract

| Component | Baseline |
|---|---|
| Framework/build | ESP-IDF v5.4.1, CMake and `idf.py` |
| Compiler/tools | ESP32-C3 RISC-V tools selected by that IDF release |
| Target | `esp32c3`, provisional, 4 MB flash |
| Display | u8g2 C API, Git commit `12acfe1ee0369e3dc9783046710c6e741443f61c` |
| Native services | UART, GPIO, I2C master, LEDC, FreeRTOS, Wi-Fi AP, HTTP server, NVS, mbedTLS |
| Console | USB Serial/JTAG on GPIO18/19, not UART0 |

Install ESP-IDF v5.4.1 using Espressif's installation instructions, including its
ESP32-C3 tools, then activate the IDF export environment (on Windows use the IDF
PowerShell environment). Dependency resolution needs internet access. Do not disable
TLS verification. If Windows tools fail to handle a non-ASCII workspace path, use
an ASCII-only checkout/tool directory; native-IDF path handling is not yet verified.

Run from the repository root:

```sh
idf.py -B build/dev -DSTEALTHMESH_PROFILE=dev build
idf.py -B build/staging -DSTEALTHMESH_PROFILE=staging build
idf.py -B build/release -DSTEALTHMESH_PROFILE=release build
```

The isolated ESP32-C6 target is built separately:

```sh
idf.py -B build/c6 -DIDF_TARGET=esp32c6 -DSTEALTHMESH_PROFILE=dev build
```

Its dual STM32 UART transport is disabled in `sdkconfig.c6.defaults`. The candidate
mapping is UART0 TX/RX GPIO16/17 and UART1 TX/RX GPIO18/19, pending exact PCB and
schematic confirmation. The binary framing in `stm32_protocol.*` is provisional and
must not be treated as an agreed STM32 wire contract.

For a clean rebuild use `idf.py -B build/dev fullclean`, then the build command.
Keep profiles in separate directories: generated `sdkconfig` lives in each build
directory and defaults do not override existing generated settings. Root CMake and
the component manifest both require IDF 5.4.1. The manifest pins u8g2 by commit;
its upstream CMake supports `idf_component_register`. Commit the generated
`dependencies.lock` after successful dependency resolution; it is not ignored.

| Profile | Optimization / logs | Default behavior |
|---|---|---|
| dev | Debug / debug | Inert; explicit legacy opt-in allowed |
| staging | Size / info | Inert; explicit legacy opt-in allowed |
| release | Size / warn | Inert; legacy opt-in is a compile error |

No secrets are required by baseline builds. `app_main()` prints the profile and
`BASELINE_READY`, then returns without initializing application GPIO, NVS, radio or
Wi-Fi. A powered radio module may itself transmit; this is not electrical isolation.
The word `release` describes a build profile, **not production readiness**.

## Unsafe laboratory opt-in

Copy `firmware/config/secrets.example.h` beside itself as ignored `secrets.h`.
Replace both development-only credentials and set `STEALTHMESH_ENABLE_LEGACY` to 1.
Use a master secret of at least 16 bytes and a Wi-Fi password of 8–63 bytes;
`replace-with-*` templates and Wi-Fi password `12345678` fail closed at boot.
Set different device IDs on the two nodes and swap their peer IDs. IDs are labels,
not authenticated identities. Never publish provisioned firmware or its build logs.

Alternatively remove the template's `STEALTHMESH_ENABLE_LEGACY` define and enable
`CONFIG_STEALTHMESH_ENABLE_LEGACY` using `idf.py -B build/dev menuconfig`.
The explicit C++ define takes precedence over Kconfig. The release compile guard
applies to either opt-in mechanism. Use a separate build directory for lab builds.

Settings are stored in a version-1 NVS blob in namespace `link_idf`, key `settings`.
Old Arduino Preferences settings are **not automatically migrated**. Invalid blobs,
unsupported versions or NVS initialization failures stop startup without an erase.
Reprovisioning must be deliberate; do not erase a device merely to bypass an error.
NVS and embedded credentials are not encrypted by this baseline.

## Provisional hardware map

| Connection | ESP32-C3 GPIO |
|---|---|
| E32 TX (MCU TX → module RX) | 21 |
| E32 RX (MCU RX ← module TX) | 20 |
| E32 M0 / M1 / AUX | 3 / 4 / 7 |
| OLED SDA / SCL | 5 / 6 |
| Buzzer | 10 |
| Eco switch, active-low with pull-up | 1 |
| USB Serial/JTAG, reserved | 18 / 19 |

Confirm the actual board, E32 variant, voltage levels, power supply, antenna and
regional RF limits before connecting or transmitting. UART1 is 9600 8N1; GPIO20/21
overlap UART0, hence the USB console. OLED is SSD1306 128×64 at I2C address 0x3c.
E32 configuration preserves historical bytes `c0 00 00 1a 17 44` (or final byte
`47`), not a validated regional configuration. AUX waits are bounded; AUX ready
does not prove module configuration acceptance or RF delivery. Missing OLED is
logged and does not prevent other services from starting.

## Implementation map

| Module | Responsibility |
|---|---|
| `main.cpp`, `build_config.h` | Native entry point and safe/release guards |
| `hardware.cpp` | Native UART/GPIO/I2C/LEDC, display and bounded sound duration |
| `protocol.cpp` | Frame bounds/checksum, IDs, escaping, URL/form parsing |
| `legacy_crypto.cpp` | Historical DH and AES-CBC encoding, mbedTLS calls |
| `legacy.cpp` | Peer/session state, radio configuration, NVS, Wi-Fi, ACK and eco loop |
| `web.cpp` | HTTP routes and small lab UI, not the standalone frontend mockup |

Eco mode stops Wi-Fi and sleeps the display; radio reception continues. The internal
entropy source is enabled after Wi-Fi stops and disabled before Wi-Fi restarts.
ADC/RF interactions and repeated transitions still need hardware validation.

## Legacy wire and HTTP contracts

Radio frames are newline-delimited ASCII:

```text
H1|sender|target|base64_payload|xx
H2|sender|target|base64_payload|xx
M|sender|target|base64_payload|xx
K|sender|target|xx
```

`xx` is the lowercase two-digit XOR of bytes before the final separator, **not a
MAC**. IDs contain 1–32 ASCII letters/digits/underscores/hyphens. Parsed frames are
bounded to 1024 bytes excluding newline; messages to 512 bytes, not characters.
Invalid types, field counts, IDs, controls and checksums are rejected. Reception
checks peer and target labels but these labels remain forgeable.

Compatibility retains prime 2147483647, generator 16807, the small private-value
range, SHA-256 of the master password and SHA-256 of the **little-endian uint64**
shared secret. Payloads are base64(16-byte IV || AES-256-CBC ciphertext), with PKCS#7
padding. H1/H2 use the master key; M uses the derived session key. Padding/base64
checks are not authentication. MITM, replay and forged ACKs remain possible.

| Method / route | Contract |
|---|---|
| GET `/` | Lab chat page |
| GET `/app.js` | Same-origin UI script |
| GET `/upd` | JSON: `id`, `peer`, `session`, `radio_ready`, four-entry `log` |
| GET `/wifi` | Escaped settings form, never returns the saved password |
| POST `/send` | `to`, `msg`; 202 means UART accepted, delivery unknown |
| POST `/hnd` | `to`; 202 means unauthenticated key exchange requested |
| POST `/save` | `s`, `p`, `pw`, `fr`, `dr`, optional `mt=1`; saved settings restart after 5 s |
| POST `/test_sound` | Test currently saved sound settings |

Mutations require `X-StealthMesh: lab` and URL-encoded forms (4096-byte maximum,
at most eight unique fields). Empty `p` preserves the current password. `pw` is
68 or 71, `fr` is 100–10000 Hz, `dr` is 10–2000 ms, and SSID is 1–32 bytes.
Malformed requests return 400/413/415, a missing action header 403, absent session
409, and unavailable service/radio 503. Rendering uses `textContent` and escaping.
No CORS opt-in is served. The custom header blocks ordinary cross-origin browser
forms, **not arbitrary network clients**. There is no application authentication,
TLS or rate limiting. Keep this service on an isolated laboratory network.

An ACK is reported as **unverified**, never `Delivered`. Session state is not proof
of peer identity. There are no message IDs, persistent queue, reliable retries,
replay window or mesh routing.

## Checks and evidence

```sh
python -m unittest discover -s tests -v
python tools/test_build_config.py --compiler g++
python tools/test_protocol.py --compiler g++
python tools/check_secrets.py
git diff --check
```

Configuration tests compile without linking, so a RISC-V compiler is acceptable.
Protocol tests compile **and execute** actual `protocol.cpp`, requiring a native
host g++/clang++, not the ESP cross-compiler. Infrastructure tests inspect manifests,
guards, pin assignments and source patterns; they do not prove SDK API compatibility.
The limited secret scanner checks filenames/private-key markers in tracked files;
it cannot prove key rotation, clean history or absence of arbitrary credentials.

Local evidence on 2026-09-21: 9 Python infrastructure tests, 15 configuration cases
and native protocol tests passed with Clang 22.1.8; secret guard and
`git diff --check` exited 0. This
environment has no active ESP-IDF/CMake or Docker. All firmware profile builds
remain unverified. Current native evidence is in ignored
`scratch/native-windows-results.json`; earlier files in that directory are historical.

CI specifies IDF 5.4.1 builds for all three profiles and synthetic legacy compilation.
Release rejection must contain the intended guard diagnostic, not merely fail for
an unrelated build error. CI does not publish credential-bearing artifacts. A
checked-in workflow is not evidence of a successful remote run.

## Pending physical checks / exit gate

1. Confirm hardware/power/pinout, then build without legacy opt-in.
2. Explicitly flash with `idf.py -B build/dev -p PORT flash monitor` (replace PORT).
3. Expect `profile=dev | hardware=unverified` and `BASELINE_READY`; verify no
   application AP or radio initialization, including after a cold boot.
4. Separately provision two isolated lab nodes, check E32 configuration/RF, H1/H2,
   bidirectional messages, AUX-busy/timeout behavior and unverified ACK reporting.
5. Check OLED, sound, HTTP malformed inputs and rendering, NVS persistence/restart,
   invalid NVS fail-closed behavior and repeated eco transitions.
6. Record commit, profile, board markings, wiring, radio variant, regional settings,
   logs and pass/fail. Never infer physical success from a compiler log.

Phase 0 remains open until a clean build, remote CI and on-device run are evidenced.
Historical credentials still require owner-coordinated rotation/history cleanup;
the legacy protocol requires replacement and independent security review.