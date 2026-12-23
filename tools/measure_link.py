"""Measure message delivery between two paired radios over the USB console of the first one.

Sends numbered messages and waits for the firmware's own verdict on each: "(#N delivered E2EE)"
or "(#N NOT delivered...)". The time is taken by one clock, on the sender, so the two radios need
no synchronized clocks. Writes a raw CSV log and a Markdown report to docs/experiments/.

Pair the radios first, then:  python tools/measure_link.py COM3 --count 100 --distance "10 m, indoors"
"""
import argparse
import csv
import datetime
import math
import re
import statistics
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SENT = re.compile(r"#(\d+)\)")
VERDICT = re.compile(r"\(#(\d+) (delivered|NOT delivered)")
TARGET = 0.95  # D-8 in docs/DEVELOPMENT_PLAN_RU.md


def airtime(payload_bytes, sf=7, bw=125000, cr=1, preamble=8):
    """LoRa time on air in seconds (Semtech AN1200.13), explicit header and CRC on."""
    symbol = 2 ** sf / bw
    low_rate = 1 if symbol > 0.016 else 0
    blocks = math.ceil((8 * payload_bytes - 4 * sf + 28 + 16) / (4 * (sf - 2 * low_rate)))
    return (preamble + 4.25 + 8 + max(blocks * (cr + 4), 0)) * symbol


def percentile(values, share):
    ordered = sorted(values)
    return ordered[max(0, math.ceil(share * len(ordered)) - 1)]


def summarize(rows):
    times = [r["rtt_ms"] for r in rows if r["result"] == "delivered"]
    return {
        "sent": len(rows),
        "delivered": len(times),
        "share": len(times) / len(rows) if rows else 0.0,
        "median_ms": statistics.median(times) if times else None,
        "p95_ms": percentile(times, 0.95) if times else None,
    }


def send_one(port, text, timeout, clock=time.monotonic):
    """Returns (radio message number, result, milliseconds)."""
    start = clock()
    port.write((text + "\n").encode())
    number, buffer = None, ""
    while clock() - start < timeout:
        buffer += port.read(256).decode("utf-8", "replace")
        *lines, buffer = buffer.split("\n")
        for line in lines:
            verdict = VERDICT.search(line)
            if verdict and number == int(verdict[1]):
                result = "delivered" if verdict[2] == "delivered" else "failed"
                return number, result, round((clock() - start) * 1000)
            if "Передано в эфир" in line and SENT.search(line):
                number = int(SENT.search(line)[1])
            elif any(refusal in line for refusal in ("Нет E2EE", "Ждём ACK", "разблокируйте", "MTU")):
                return None, "refused: " + line.strip(" >()\r"), None
    return number, "timeout", None


def report(stats, args, duty, raw_name):
    verdict = "выполнен" if stats["share"] >= TARGET else "НЕ выполнен"
    ms = lambda v: "нет данных" if v is None else f"{v:.0f} мс"
    return f"""# Замер доставки, {datetime.date.today():%d.%m.%Y}

| Показатель | Значение |
|---|---|
| Отправлено | {stats['sent']} |
| Доставлено (подтверждено второй рацией) | {stats['delivered']} ({stats['share']:.1%}) |
| Порог D-8: не меньше {TARGET:.0%} | {verdict} |
| Время до подтверждения, медиана | {ms(stats['median_ms'])} |
| Время до подтверждения, p95 | {ms(stats['p95_ms'])} |
| Текст сообщения | {args.bytes} байт |
| Расстояние и место | {args.distance} |
| Занятость эфира этой рацией (расчёт, без повторов) | {duty:.1%} |

Время меряется по часам отправителя: от команды в консоли до подтверждения, повторы входят.
Сырой журнал: [{raw_name}]({raw_name}).
"""


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("port")
    parser.add_argument("--count", type=int, default=100)
    parser.add_argument("--bytes", type=int, default=32, help="text length, 8..200")
    parser.add_argument("--pause", type=float, default=2.0, help="seconds between messages")
    parser.add_argument("--timeout", type=float, default=60.0)
    parser.add_argument("--distance", default="не указано")
    args = parser.parse_args(argv)
    if not 8 <= args.bytes <= 200 or args.count < 1:
        parser.error("--bytes 8..200, --count >= 1")
    import serial  # pyserial, part of the ESP-IDF environment

    rows, started = [], time.monotonic()
    with serial.Serial(args.port, 115200, timeout=0.05) as port:
        port.reset_input_buffer()
        for i in range(1, args.count + 1):
            number, result, rtt = send_one(port, f"T{i:04d} ".ljust(args.bytes, "x"), args.timeout)
            print(f"{i}/{args.count}  {result}  {rtt if rtt is not None else '-'} ms")
            if result.startswith("refused"):
                print("Stopped: pair and unlock the radios first.", file=sys.stderr)
                return 1
            rows.append({"n": i, "radio_id": number, "result": result, "rtt_ms": rtt,
                         "time": datetime.datetime.now().isoformat(timespec="milliseconds")})
            time.sleep(args.pause)
    # 17 B encryption, 1 B kind, 8 B serial frame that the pod sends as is.
    duty = args.count * airtime(args.bytes + 26) / (time.monotonic() - started)
    folder = ROOT / "docs" / "experiments"
    folder.mkdir(parents=True, exist_ok=True)
    name = f"{datetime.datetime.now():%Y-%m-%d-%H%M}-link"
    with open(folder / f"{name}.csv", "w", newline="", encoding="utf-8") as file:
        writer = csv.DictWriter(file, rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    text = report(summarize(rows), args, duty, f"{name}.csv")
    (folder / f"{name}.md").write_text(text, encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
