import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location(
    "measure_link", Path(__file__).resolve().parents[1] / "tools" / "measure_link.py")
link = importlib.util.module_from_spec(spec)
spec.loader.exec_module(link)


class FakePort:
    """Replays what the firmware prints; every read takes 100 ms."""

    def __init__(self, *chunks):
        self.chunks = [c.encode() for c in chunks]
        self.now = 0.0

    def clock(self):
        return self.now

    def write(self, data):
        self.sent = data

    def read(self, _size):
        self.now += 0.1
        return self.chunks.pop(0) if self.chunks else b""


class MeasureLinkTests(unittest.TestCase):
    def test_waits_for_the_verdict_on_its_own_message(self):
        port = FakePort("T0001\r\n(Передано в эфир #41)\r\n> ", "(#40 delivered E2EE)\r\n> (#4", "1 delivered E2EE)\r\n")
        self.assertEqual(link.send_one(port, "T0001", 5, port.clock), (41, "delivered", 300))
        self.assertEqual(port.sent, b"T0001\n")

    def test_failure_timeout_and_refusal(self):
        port = FakePort("(Передано в эфир #7)\r\n", "(#7 NOT delivered: no E2EE ACK)\r\n")
        self.assertEqual(link.send_one(port, "x", 5, port.clock)[:2], (7, "failed"))
        port = FakePort("(Передано в эфир #8)\r\n")
        self.assertEqual(link.send_one(port, "x", 1, port.clock), (8, "timeout", None))
        port = FakePort("(Нет E2EE сессии: сначала спарьте)\r\n")
        self.assertTrue(link.send_one(port, "x", 5, port.clock)[1].startswith("refused"))

    def test_summary_counts_lost_messages(self):
        rows = [{"result": "delivered", "rtt_ms": ms} for ms in range(1, 97)]
        rows += [{"result": "failed", "rtt_ms": 9999}] * 4
        self.assertEqual(link.summarize(rows),
                         {"sent": 100, "delivered": 96, "share": 0.96, "median_ms": 48.5, "p95_ms": 92})
        self.assertIsNone(link.summarize(rows[-1:])["p95_ms"])

    def test_airtime_matches_the_plan_review(self):
        # docs/PLAN_REVIEW_RU.md 2.2: 192 bytes take 307 ms on SF7 and 964 ms on SF9.
        self.assertAlmostEqual(link.airtime(192, 7), 0.307, places=2)
        self.assertAlmostEqual(link.airtime(192, 9), 0.964, places=2)


if __name__ == "__main__":
    unittest.main()
