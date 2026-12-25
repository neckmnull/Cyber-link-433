# Project status

Every claim below names its evidence; "host test" means the real
firmware source compiled and run on a computer, not on the board; "two radios" means the scenarios of
`tools/test_two_radios.py`, where the whole firmware of both radios and both pods runs together.
Bugs found so far and the tests that catch them: [BUGS_RU.md](BUGS_RU.md).

## Classification

Cyber Link (CL-433) is an **encrypted radio messenger prototype**: a paired two-radio chat plus one group of
up to 8 radios, over a multi-hop mesh (up to 10 hops by default, 1 to 15 in settings). Encryption, mesh, groups,
microSD storage and 1 W mode are verified on a computer and have not been run on physical boards yet.
Documentation under `docs/design/` describes proposals, not implementation.

## Capability matrix

| Area | Status | Evidence and limits |
|---|---|---|
| Two-radio chat over 433 MHz | Implemented; **new firmware not yet run on boards** | The unencrypted version worked on two boards on 2026-11-15. The encrypted one is covered by host tests and builds for both boards |
| Pairing | Implemented | X25519, commit-then-reveal, 6-digit code on both sides. Host test: completes with 30 % random loss, a late second radio and narrow packets |
| Message encryption | Implemented | AES-256-CCM, one key per message (HKDF chain), 64-message replay window. Host tests: tampering, replay, reordering, gaps of 1 to 1024 messages, 100,000 damaged packets |
| Text compression and word book | Implemented; **card reading not yet checked on boards** | One byte per Cyrillic letter, two bytes for a word both radios already have; optional 60-language `WORDS.DIC` on microSD encodes up to 5120 frequent words per language in two bytes from the first message. Host tests: 85,000 texts across 60 languages at up to 70 % loss, no wrong word |
| Delivery confirmations | Implemented | Encrypted confirmation bound to the message ID, 3 attempts; a lost confirmation is repeated, at most 3 times |
| Key storage | Partial | One firmware for all radios; identity drawn on the radio when the PIN is set. PIN-wrapped identity, peer and group keys in NVS (PBKDF2, 20 000 rounds); optional `-EncryptStorage` flag exists in flash scripts (off by default because first boot permanently modifies chip eFuses). Without it and secure boot, a flash + microSD dump lets a 4-digit PIN be brute-forced offline |
| Session keys and history | microSD, else the flash of the radio; **neither yet checked on boards** | Encrypted ratchet keys and chat history survive a reboot (used packet counters are tracked in NVS against an old copy, last 32 entries in RAM, older pages via `/api/history`). The card keeps everything; without it the partition `talk` keeps at least the last 700 messages, and a card inserted later takes them over. If the keys cannot be read, the radios derive new ones over the air (`reboot_without_new_pairing`). Keys also rotate every 1–30 days (default 7). Two radios: `keys_survive_a_restart`, `talk_on_the_card`, `talk_without_a_card`, `keys_change_in_time` |
| Callsign mode (1 W) | Implemented; **not yet checked or measured on boards** | Open, signed, unencrypted amateur-radio mode up to 20 dBm on chip (~1 W on antenna per EBYTE table); relaying others' encrypted packets is disabled. Two radios: `callsign_mode` |
| Control without a phone | Implemented; **not yet run on boards** | Encoder and one key, or the button BOOT alone. Two radios: `one_button`, `reading_on_the_radio` |
| App from the radio | Implemented; **not yet run on boards** | `CYBERLNK.APK` on the card is offered to an Android phone; the firmware holds its size and SHA-256. Two radios: `app_from_the_radio` |
| PIN | Implemented | Checked also on an open radio; 5 wrong codes erase the keys; lock from the menu, console and API |
| Duress PIN | Implemented | Works on a locked and on an open radio; opens a decoy conversation. Host tests |
| Phone access | Implemented | WPA2 access point off by default, session cookie after the PIN, CSRF header, one client. Plain HTTP inside that Wi-Fi |
| Tamper sensor | Implemented; **not yet checked on an assembled board**, see O1 in [BUGS_RU.md](BUGS_RU.md) | `dev` builds only report it, `release` builds erase the keys |
| STM32 radio pod | Implemented | Forwards only complete frames with a valid CRC; reports RSSI/SNR. Host tests |
| Web page served by the radio | Implemented | `frontend/companion`, packed into the firmware |
| SOS beacon | Implemented | Sent by the radio itself every 30 s at both speeds, open and unauthenticated. Two radios: `sos_*` |
| Range | Implemented | Both radios move between SF7 and SF9 by agreement and return if the check fails. After a reboot in the far mode they meet again within 31 minutes. Two radios: `range_*` |
| Phone app (Flutter) | Implemented | 166 tests in `cyber_link_app/test`, group screens included; checked on computer/emulator in demo mode, not with a physical radio. iOS not built |
| Mesh | Implemented; **not yet run on boards** | The radio pods learn from every packet which neighbour leads to its sender and pass packets on hop by hop with confirmations, up to ten pods on the way (1 to 15 by choice); an unknown destination is searched for in growing rings. They hold no keys. A model with the real pod code covers 100 radios. Two radios: `mesh_*`; see [MESH_RU.md](MESH_RU.md) |
| Factory reset without power | Implemented; **not yet run on boards** | When the 18650 and the CR2032 are both empty, or after a start with an empty CR2032, the flash is erased. Two radios: `all_batteries_empty` |
| Groups | Implemented; **not yet run on boards** | One group of up to 8 radios with a shared AES-256-CCM key, invitation after 6-digit SAS pairing, key rotation on join/leave/removal/schedule, and per-member delivery count ("2 of 3"). Implemented in firmware, pod mesh, radio menu/console, web page and app. Two radios: `group_*`; C++: `group_tests`; see [GROUPS_RU.md](GROUPS_RU.md) |
| Nicks and search by number | Implemented; **not yet run on boards** | The friend gets the nick encrypted; a radio with a nick answers whoever looks for its number, openly, also through other radios, and both still compare the six digits. Two radios: `nick_of_the_friend`, `find_*`, `people_*`; C++: `people_tests`; see [NICKS_RU.md](NICKS_RU.md) |
| Multiple groups, multiple 1-to-1 peers, Bluetooth, OTA | Not implemented | Planned after the defence, see `DEVELOPMENT_PLAN_RU.md` section 7 |
| Delivery measurement | Tool ready, **no measurement yet** | `tools/measure_link.py` |
| CI | Host tests, `dev` and `release` firmware | The STM32 build needs EBYTE code that is not published, so it is local only |

## Known risks

- No independent cryptographic review.
- Packet length, timing and the sender slot (1 or 2) are visible on air. LoRa transmissions are
  easy to detect.
- Private PEM keys and a browser profile were committed in the past. They stay in the Git history:
  treat them as compromised.
- Transmit power is taken from the EBYTE table and was not measured; MK4-A casing strength is only calculated.

## Definition of a security claim

Security features may move from “planned” to “implemented” only when implementation,
tests, threat-model coverage, and review evidence are all linked in the same pull
request. UI text must not claim a stronger state than the backend provides.