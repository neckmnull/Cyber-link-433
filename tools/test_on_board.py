"""The acceptance list of the quick start, done on the board simulator the way two people would do it.

    python tools/test_on_board.py
Two radios with their calculated boards (see simulator/README_RU.md) are driven over HTTP: the knob, the
buttons and the power of each board, and two phones that talk to the web server of the firmware.
"""
import json
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

import simulator

BENCH = "http://127.0.0.1:8433"
TALK = ["Вы где сейчас?", "Вышли к реке, идём вдоль берега на север", "Понял, мы у моста, ждём вас у моста",
        "До моста примерно час, у нас один отстал", "Кто отстал, нужна помощь?",
        "Андрей отстал, подвернул ногу, помощь пока не нужна", "Понял, Андрей подвернул ногу. Аптечка есть?",
        "Аптечка есть, перевязали, идём медленно", "Хорошо, ждём вас у моста, поставили чай", "Вышли к мосту, Андрей в порядке"]


def request(url, body=None, headers=None):
    call = urllib.request.Request(url, body.encode() if body is not None else None, headers or {})
    try:
        with urllib.request.urlopen(call, timeout=20) as reply:
            return reply.status, reply.read().decode(), reply.headers.get("Set-Cookie")
    except urllib.error.HTTPError as error:
        return error.code, error.read().decode(), None


def bench(line):
    code, text, _ = request(BENCH + "/api/do", line)
    assert code == 200, f"{line}: {text}"


def state():
    return json.loads(request(BENCH + "/api/state?1")[1])


def radio(number):
    return state()["radios"][number - 1]


def wait(condition, seconds, what):
    """Waits for `seconds` of the simulated time."""
    end = state()["now"] + seconds
    while state()["now"] < end:
        value = condition()
        if value:
            return value
        time.sleep(0.05)
    shown = [r["lines"] for r in state()["radios"]]
    raise SystemExit(f"FAIL: {what}\n{json.dumps(shown, ensure_ascii=False, indent=1)}")


class Phone:
    def __init__(self, number):
        self.number, self.cookie = number, ""
        if not radio(number)["ap"]:
            bench(f"{number} console /wifi")
        self.url = wait(lambda: radio(number)["ap"] and radio(number)["phone"], 20, "Wi-Fi").rstrip("/")

    def post(self, path, **fields):
        code, text, cookie = request(self.url + path, urllib.parse.urlencode(fields),
                                     {"X-CyberLink": "1", "Cookie": self.cookie,
                                      "Content-Type": "application/x-www-form-urlencoded"})
        if cookie:
            self.cookie = cookie.split(";")[0]
        return code, text

    def state(self):
        return json.loads(request(self.url + "/api/state", headers={"Cookie": self.cookie})[1])

    def shows(self, text, status):
        return sum(m["text"] == text and m["st"] == status for m in self.state()["msgs"])

    def says(self, text, other, may_fail=False):
        before = other.shows(text, "rx")
        wait(lambda: self.post("/api/send", msg=text)[0] == 202, 40, f"«{text}» is not accepted")
        verdict = wait(lambda: next((m["st"] for m in reversed(self.state()["msgs"])
                                     if m["text"] == text and m["st"] != "tx_wait"), None), 60, "no verdict")
        if verdict == "tx_ack" or not may_fail:
            assert verdict == "tx_ack" and other.shows(text, "rx") == before + 1, f"«{text}»: {verdict}"
        return verdict == "tx_ack"


def on_air():
    return [line for line in state()["air"] if line[3] == 0xE1]


def main():
    try:
        state()
    except (urllib.error.URLError, ConnectionError):
        pass
    else:
        raise SystemExit("Симулятор уже открыт. Закройте его: проверке нужны свои рации")
    command, _ = simulator.compile_all("g++")
    server = subprocess.Popen(command, stdout=subprocess.DEVNULL)
    try:
        for _ in range(100):
            try:
                state()
                break
            except (urllib.error.URLError, ConnectionError):
                time.sleep(0.1)
        run()
    finally:
        server.terminate()


def step(text):
    print(f"  ok  {text}", flush=True)


def run():
    bench("0 speed 20")
    wait(lambda: all(r["on"] and "POD" in r["lines"][1] for r in state()["radios"]), 30, "the boards do not start")
    step("обе рации включились от своих плат, радиоплаты найдены")
    bench("0 pair")
    wait(lambda: all("E2EE" in r["lines"][2] or "Сессия E2EE активна" in r["rows"] for r in state()["radios"]), 90, "pairing")
    step("сопряжение по 433 МГц с одинаковым кодом")

    phones = [Phone(1), Phone(2)]
    for phone in phones:
        assert phone.state()["vault"] == "Locked" and phone.post("/api/pin", pin="0000")[0] == 403
        assert phone.post("/api/pin", pin="1234")[0] == 200 and phone.state()["vault"] == "Armed"
    step("телефон без PIN видит закрытую рацию, неверный PIN отклонён, верный принят")
    a, b = phones
    for i, line in enumerate(TALK):
        (a if i % 2 else b).says(line, b if i % 2 else a)
    step(f"{len(TALK)} сообщений дошли слово в слово")
    a.says(TALK[5], b)
    size, plain = on_air()[-1][4], 26 + len(TALK[5].encode())
    assert size * 3 < plain * 2, f"{size} of {plain}"
    step(f"повторное сообщение заняло в эфире {size} байт вместо {plain}")

    bench("0 loss 30")
    done = sum((a if i % 2 else b).says(f"{line} {i}", b if i % 2 else a, may_fail=True) for i, line in enumerate(TALK))
    bench("0 loss 0")
    step(f"при потере 30 % пакетов дошло {done} из {len(TALK)}, остальные честно помечены")

    bench("2 pack 0")
    bench("2 usb 0")
    wait(lambda: not radio(2)["on"], 60, "the radio does not switch off")
    wait(lambda: a.post("/api/send", msg="Ты где?")[0] == 202, 40, "send")
    wait(lambda: a.shows("Ты где?", "tx_fail"), 60, "a silent radio must give «Не доставлено»")
    step("вторая рация без питания: «Не доставлено»")
    for command in ("1 card 1", "2 card 1", "1 reset", "2 pack 1"):
        bench(command)
    for n in (1, 2):
        wait(lambda: radio(n)["on"] and "PIN" in radio(n)["lines"][3], 60, "the radio does not start again")
        assert any("Словарь: языков 4" in row for row in radio(n)["rows"]), radio(n)["rows"]
        bench(f"{n} console /pin 1234")
    wait(lambda: all("E2EE" in radio(n)["lines"][2] for n in (1, 2)), 120, "the link does not come back")
    a, b = Phone(1), Phone(2)
    for phone in (a, b):
        phone.post("/api/pin", pin="1234")
    a.says("Снова на связи", b)
    step("после отключения питания связь вернулась без сравнения кода")
    first = "Дорога закрыта, объезжайте через деревню"
    a.says(first, b)
    size, plain = on_air()[-1][4], 26 + len(first.encode())
    assert size * 3 < plain * 2, f"{size} of {plain}"
    step(f"с картами microSD новое сообщение заняло {size} байт вместо {plain}")

    wait(lambda: a.post("/api/radio", range="far")[0] == 200, 40, "range request")
    wait(lambda: radio(1)["sf"] == radio(2)["sf"] == 9, 60, "both radios must move to SF9")
    a.says("Дальний режим", b)
    wait(lambda: b.post("/api/radio", range="near")[0] == 200, 60, "range request")
    wait(lambda: radio(1)["sf"] == radio(2)["sf"] == 7, 60, "both radios must return to SF7")
    step("обе рации вместе перешли на SF9 и обратно")

    assert b.post("/api/sos", active=1, msg="Нужна помощь")[0] == 200
    wait(lambda: "SOS без проверки!" in radio(1)["lines"][2] or a.shows("Нужна помощь", "sos"), 60, "SOS is not heard")
    b.post("/api/sos", active=0)
    step("SOS принят второй рацией")

    a.post("/api/lock")
    wait(lambda: not any("Снова на связи" in row for row in radio(1)["rows"]), 10, "the chat stays on the screen")
    assert a.state()["msgs"] == [] and a.post("/api/send", msg="x")[0] == 403
    step("блокировка убрала переписку с экрана и телефона")
    assert any("Снова на связи" in row for row in radio(2)["rows"])
    bench("2 panic 1")
    wait(lambda: "ZEROIZE" in radio(2)["lines"][2], 20, "PANIC")
    bench("2 panic 0")
    screen = " ".join(radio(2)["lines"] + radio(2)["rows"])
    assert "Снова на связи" not in screen and radio(2)["light"]
    step("PANIC стёр ключи и переписку с экрана")
    print("Quick start on the calculated boards: PASS")


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    main()
