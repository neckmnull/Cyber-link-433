# Project status

Every claim below names its evidence; "host test" means the real
firmware source compiled and run on a computer, not on the board; "two radios" means the scenarios of
`tools/test_two_radios.py`, where the whole firmware of both radios and both pods runs together.
Bugs found so far and the tests that catch them: [BUGS_RU.md](BUGS_RU.md).

## Classification

cyber-link 433 is an **encrypted two-radio messenger prototype**. Other radios can send its packets on, up to
ten times, or fifteen by choice; there are no groups and no third correspondent. Documentation under `docs/design/` describes proposals, not implementation.

## Capability matrix

| Area | Status | Evidence and limits |
|---|---|---|
| Two-radio chat over 433 MHz | Implemented; **new firmware not yet run on boards** | The unencrypted version worked on two boards on 2026-11-15. The encrypted one is covered by host tests and builds for both boards |
| Pairing | Implemented | X25519, commit-then-reveal, 6-digit code on both sides. Host test: completes with 30 % random loss, a late second radio and narrow packets |
| Message encryption | Implemented | AES-256-CCM, one key per message (HKDF chain), 64-message replay window. Host tests: tampering, replay, reordering, gaps of 1 to 1024 messages, 100,000 damaged packets |
| Text compression | Implemented | One byte per Cyrillic letter, two bytes for a word both radios already have; a doubtful word is asked for again. Host tests: 83,000 texts at up to 70 % loss, no wrong word |
| Delivery receipts | Implemented | Encrypted ACK bound to the message ID, 3 attempts; a lost ACK is repeated, at most 3 times |
| Key storage | Partial | PIN-wrapped key in NVS (PBKDF2, 20 000 rounds). No flash encryption or secure boot: with the flash dumped, a 4-digit PIN can be brute-forced offline |
| Session keys | RAM only | After a reboot and the PIN the two radios agree on new keys by themselves, authenticated by the keys of the first pairing. Keys are never reused. Two radios: `reboot_without_new_pairing` |
| PIN | Implemented | Checked also on an open radio; 5 wrong codes erase the keys; lock from the menu, console and API |
| Duress PIN | Implemented | Works on a locked and on an open radio; opens a decoy conversation. Host tests |
| Phone access | Implemented | WPA2 access point off by default, session cookie after the PIN, CSRF header, one client. Plain HTTP inside that Wi-Fi |
| Tamper sensor | Implemented; **not yet checked on an assembled board**, see O1 in [BUGS_RU.md](BUGS_RU.md) | `dev` builds only report it, `release` builds erase the keys |
| STM32 radio pod | Implemented | Forwards only complete frames with a valid CRC; reports RSSI/SNR. Host tests |
| Web page served by the radio | Implemented | `frontend/companion`, packed into the firmware |
| SOS beacon | Implemented | Sent by the radio itself every 30 s at both speeds, open and unauthenticated. Two radios: `sos_*` |
| Range | Implemented | Both radios move between SF7 and SF9 by agreement and return if the check fails. After a reboot in the far mode they meet again within 31 minutes. Two radios: `range_*` |
| Phone app (Flutter) | Implemented | 84 tests; checked in an Android 17 emulator in demo mode, not with a radio. iOS not built |
| Automatic bench | Not implemented | `/api/bench` answers 501 |
| Mesh | Implemented; **not yet run on boards** | The radio pods learn from every packet which neighbour leads to its sender and pass packets on hop by hop with confirmations, up to ten pods on the way (1 to 15 by choice); an unknown destination is searched for in growing rings. They hold no keys. A model with the real pod code covers 100 radios. Two radios: `mesh_*`; see [MESH_RU.md](MESH_RU.md) |
| Factory reset without power | Implemented; **not yet run on boards** | When the 18650 and the CR2032 are both empty, or after a start with an empty CR2032, the flash is erased. Two radios: `all_batteries_empty` |
| Groups, OTA | Not implemented | Planned after the defence, see `DEVELOPMENT_PLAN_RU.md` section 7 |
| Delivery measurement | Tool ready, **no measurement yet** | `tools/measure_link.py` |
| CI | Host tests, C3 profiles, both C6 chat builds | The STM32 build needs EBYTE code that is not published, so it is local only |

## Known risks

- No independent cryptographic review.
- Packet length, timing and the sender slot (1 or 2) are visible on air. LoRa transmissions are
  easy to detect.
- Private PEM keys and a browser profile were committed in the past. They stay in the Git history:
  treat them as compromised.
- Transmit power is taken from the EBYTE table and was not measured.
- The frozen ESP32-C3 path keeps unsafe legacy cryptography. It is off by default and rejected in
  `release` builds.

## Definition of a security claim

Security features may move from “planned” to “implemented” only when implementation,
tests, threat-model coverage, and review evidence are all linked in the same pull
request. UI text must not claim a stronger state than the backend provides.