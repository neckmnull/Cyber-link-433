"""The documents must not promise what the code and the tests do not show."""
import re
import unittest
from pathlib import Path

from tools.test_regressions import BUGS

ROOT = Path(__file__).resolve().parents[1]
CURRENT = ["README.md", "SECURITY.md", "cyber_link_app/README.md", "firmware/stm32/README_RU.md", "docs/README.md",
           "docs/BUGS_RU.md", "docs/CHANGES_RU.md", "docs/RELEASE_STATUS_RU.md", "docs/PROJECT_STATUS.md",
           "docs/BUILD_RU.md", "docs/C6_CHAT_QUICKSTART_RU.md", "docs/MESH_RU.md", "docs/GROUPS_RU.md", "docs/NICKS_RU.md",
           "docs/PROJECT_ANALYSIS_RU.md", "docs/ESP32_C6_STM32_TRANSPORT.md", "docs/TECH_STACK_RU.md", "docs/GLOSSARY_RU.md"]

# A sentence of a document and the line of code that makes it true. Change them together.
CORE, CHAT = "firmware/src/security_core.h", "firmware/src/chat_app.cpp"
OPEN, QUICK = "docs/pdf/open_doc.py", "docs/C6_CHAT_QUICKSTART_RU.md"
MESH, POD = "docs/MESH_RU.md", "firmware/stm32/Core/Inc/pod_mesh.h"
CLAIMS = [
    (OPEN, "через пропуск до 1024 сообщений", CORE, "max_rx_gap = 1024;"),
    (OPEN, "Пять ошибок подряд стирают ключи", CORE, "max_pin_attempts = 5;"),
    (OPEN, "PBKDF2-HMAC-SHA-256, 20 000 повторов", CORE, "uint32_t pbkdf2_iters = 20000"),
    (OPEN, "окно на 64 сообщения", "firmware/src/security_core.cpp", "if (age >= 64U) return false;"),
    (OPEN, "до трёх попыток", "firmware/src/chat_protocol.h", "max_attempts = 3;"),
    (QUICK, "последние 32 записи", "firmware/src/radio_events.h", "if (history.size() >= 32) {"),
    (OPEN, "до 200 байт", "firmware/src/chat_protocol.h", "max_text = 200;"),
    (OPEN, "до 96 байт", "firmware/src/radio_events.h", "return msg.size() <= 96 &&"),
    (OPEN, "до 2048 байт", "firmware/src/device_web.cpp", "if (req->content_len > 2048) {"),
    (OPEN, "Каждые 30 секунд сигнал уходит дважды", "firmware/src/radio_events.h", "next = now + 30000;"),
    (OPEN, "через 5 секунд запрос отменяется", "firmware/src/c6_peripherals.cpp", "ctx.now_ms - sos_prompt_ms_ >= 5000"),
    (OPEN, "Через 15 минут без телефона", CHAT, "uint16_t idle_min = 15;"),
    (OPEN, "433,175 МГц", "firmware/stm32/Core/Inc/radio.h", "#define RADIO_FREQ_HZ 433175000UL"),
    (OPEN, "прошивка поднимается только в этом режиме", CHAT, "return open_air() ? full_dbm : usual_dbm;"),
    (OPEN, "20 дБм на микросхеме", "firmware/stm32/Core/Inc/radio.h", "#define RADIO_POWER_MAX_DBM 20"),
    (OPEN, "раз в 1&ndash;30 дней, обычно 7", CHAT, "uint8_t key_days = 7;"),
    (OPEN, "до 32 сохранённых записей", CHAT, "place = std::max(history.first(), end - std::min<uint32_t>(end, 32));"),
    (QUICK, "Чужие SOS и сообщения с таймером не сохраняются", "firmware/src/history.h", '!entry.beacon() && entry.text.compare(0, 4, "@TTL") != 0'),
    (QUICK, "Срок от 1 до 30 дней", CHAT, "if (days < 1 || days > 30) {"),
    (OPEN, "меньше 2 минут назад", "cyber_link_app/lib/shared/widgets/connection_indicator.dart", "< 120"),
    (OPEN, "413 слишком большой запрос", "firmware/src/device_web.cpp", "send_reply(req, 413,"),
    (QUICK, "русская буква занимает один байт", "firmware/src/word_book.h", "r.letters[i] = static_cast<uint16_t>(0x410 + i);"),
    (OPEN, "до 70 %", "tests/word_context_tests.cpp", "loss = rnd(70)"),
    (OPEN, "словари 60 языков", "tests/word_context_tests.cpp", "book.languages() == 60"),
    (QUICK, "FAT32 и exFAT", "CMakeLists.txt", "FF_FS_EXFAT"),
    (QUICK, "(69 МБ)", "tests/word_context_tests.cpp", "card.size() == 68936704"),
    ("docs/CHANGES_RU.md", "до 5120 самых частых слов", "firmware/src/word_book.h", "near_words = 5120"),
    (QUICK, "| 0,4–1,2 с | выбрать", "firmware/src/c6_peripherals.h", "ok_ms = 400, back_ms = 1200, hold_ms = 2500"),
    (QUICK, "не меньше 700 последних сообщений", "firmware/src/history.h", "per_file = 700"),
    (QUICK, "`Dictionary=60`", CHAT, "Dictionary=%d"),
    (QUICK, "dist/sd/WORDS.DIC", "firmware/src/card.cpp", '"/sd/WORDS.DIC"'),
    (QUICK, "поиск идёт 2 минуты", CHAT, "if (now - pair_active_ms >= 120000) {"),
    (QUICK, "до 40 см", CORE, "proximity_min_rssi_dbm = -45;"),
    (MESH, "до 10 раций, в настройках до 15", POD, "#define POD_MESH_LIMIT 10U"),
    (MESH, "в настройках до 15", POD, "#define POD_MESH_MOST 15U"),
    (MESH, "до 10 раций", CHAT, "(mesh & 15U) ? mesh & 15U : 10U"),
    (MESH, "на 2, 4, 8 раций дальше", POD, "<< (times > 4U ? 4U : times)"),
    (MESH, "в сети до 100", "tests/mesh_network_tests.cpp", "int devices = 100;"),
    (MESH, "повторяют до трёх раз, потом ищут обход", POD, "#define POD_MESH_TRIES 3U"),
    (MESH, "не больше 10 % эфира", POD, "#define POD_MESH_DUTY 10U"),
    (MESH, "больше 10 дБ", POD, "(sf >= 9U ? -2 : 3)"),
    (MESH, "от −9 до −5 дБм", "firmware/stm32/Core/Inc/radio.h", "#define RADIO_POWER_MIN_DBM (-9)"),
    (MESH, "13 байт вместо 8", POD, "#define POD_AIR_HEADER 11U"),
    (MESH, "доставлено не меньше 90 %", "tests/two_radios_tests.cpp", "CHECK(came * 100 >= sent * 90);"),
    (MESH, "лишних копий меньше пяти", "tests/two_radios_tests.cpp", "copies < 5"),
    (MESH, "доходит не меньше 95 %", "tests/two_radios_tests.cpp", "(apart_ms ? 95 : 65)"),
    (MESH, "доходит не меньше 65 %", "tests/two_radios_tests.cpp", "(apart_ms ? 95 : 65)"),
    (MESH, "раз в 5 минут", "tests/mesh_network_tests.cpp", "double pause_s = 300;"),
    (QUICK, "подождите 10 секунд", CHAT, "now - latch_armed_ms >= 10000"),
    ("docs/CHANGES_RU.md", "через 30 минут", "firmware/src/range_agreement.h", "settled_ ? 1800000U"),
    ("docs/GROUPS_RU.md", "до 8 раций", "firmware/src/group.h", "most = 8;"),
    ("docs/GROUPS_RU.md", "до 8 русских букв", "firmware/src/group.h", "name_size = 16;"),
    ("docs/GROUPS_RU.md", "потом раз в 10 минут", CHAT, "1500U << std::min(round, 9U), 600000U)"),
    ("docs/GROUPS_RU.md", "окно на 64 номера", "firmware/src/group.h", "if (age >= 64 ||"),
    ("docs/NICKS_RU.md", "До 16 английских букв и цифр", "firmware/src/people.h", "max_nick = 16;"),
    ("docs/NICKS_RU.md", "до пяти раз", "firmware/src/people.h", "if (tries_ == 5) {"),
    ("docs/NICKS_RU.md", "не покажется ей снова 10 минут", CHAT, "call_refused ? 600000U"),
    ("docs/CHANGES_RU.md", "бюджет 64 КБ", "tools/pack_companion_pwa.py", "64 * 1024"),
]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8").replace("\r\n", "\n")


class DocumentTests(unittest.TestCase):
    def test_claims_have_their_line_of_code(self):
        for document, sentence, source, line in CLAIMS:
            with self.subTest(sentence):
                self.assertIn(sentence, re.sub(r"\s+", " ", read(document)))
                self.assertIn(line, read(source))

    def test_every_bug_is_described_and_can_be_put_back(self):
        listed = re.findall(r"^\| ([RWFT]\d+) \|", read("docs/BUGS_RU.md"), re.M)
        self.assertEqual(sorted(listed), sorted(b.id for b in BUGS))
        for bug in BUGS:
            with self.subTest(bug.id):
                self.assertEqual(read(bug.file).count(bug.good), 1, bug.file)

    def test_named_tests_exist(self):
        scenarios = set(re.findall(r'\{"(\w+)", \1\}', read("tests/two_radios_tests.cpp")))
        tests = "\n".join(p.read_text(encoding="utf-8") for folder in ("tests", "cyber_link_app/test")
                          for p in (ROOT / folder).rglob("*") if p.suffix in (".cpp", ".py", ".dart"))
        for name in ("docs/BUGS_RU.md", "docs/CHANGES_RU.md"):
            for row in read(name).splitlines():
                for group in re.findall(r"рации ((?:`[\w*]+`(?:, )?)+)", row):
                    for scenario in re.findall(r"`([\w*]+)`", group):
                        found = [s for s in scenarios if re.fullmatch(scenario.replace("*", r"\w+"), s)]
                        self.assertTrue(found or scenario == "имя", f"{name}: {scenario}")
                for test in re.findall(r"`(test_\w+|[a-z]+[A-Z]\w+)`", row.rpartition("|")[0]):
                    if not test.endswith("_tests") and row.startswith("| W"):
                        self.assertIn(test, tests, name)
        for name in ("docs/CHANGES_RU.md", "docs/RELEASE_STATUS_RU.md", OPEN):
            self.assertIn(f"{len(scenarios)} сценари", read(name), name)
        for name, tested in (("docs/GROUPS_RU.md", "group_"), ("docs/NICKS_RU.md", "find_"), ("docs/NICKS_RU.md", "people_")):
            for scenario in (s for s in scenarios if s.startswith(tested)):
                self.assertIn(f"`{scenario}`", read(name), name)

    def test_links_lead_to_files(self):
        for name in CURRENT:
            for link in re.findall(r"\]\(([^)#\s]+)[^)]*\)", read(name)):
                if "://" not in link:
                    self.assertTrue(((ROOT / name).parent / link).exists(), f"{name}: {link}")


if __name__ == "__main__":
    unittest.main()
