"""What a guest of the simulator may and may not do, asked over HTTP the way a stranger would do it."""
import http.client
import http.server
import sys
import threading
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "simulator"))
import guests  # noqa: E402


class Bench(http.server.BaseHTTPRequestHandler):
    """Stands for the simulator and remembers what has reached it."""
    seen = []

    def answer(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        self.seen.append((self.command, self.path, body, self.headers.get("X-Guest"), self.headers.get("X-Page")))
        self.send_response(200)
        self.send_header("Content-Length", "2")
        self.end_headers()
        self.wfile.write(b"{}")

    do_GET = do_POST = answer

    def log_message(self, *_):
        pass


class GuestsTest(unittest.TestCase):
    def setUp(self):
        Bench.seen.clear()
        self.bench = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Bench)
        threading.Thread(target=self.bench.serve_forever, daemon=True).start()
        self.port = self.bench.server_address[1]
        self.server, self.key, self.door = guests.serve(self.port)
        self.addCleanup(self.bench.server_close)
        self.addCleanup(self.bench.shutdown)
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def ask(self, method, path, body=None, key=None, **headers):
        door = http.client.HTTPConnection("127.0.0.1", self.door, timeout=10)
        cookie = {"Cookie": f"stand={self.key if key is None else key}"}
        door.request(method, path, body, {**cookie, **{k.replace("_", "-"): v for k, v in headers.items()}})
        reply = door.getresponse()
        reply.read()
        door.close()
        return reply

    def test_only_the_key_opens_the_door(self):
        for key in ("", "wrong", self.key[:-1]):
            self.assertEqual(self.ask("GET", "/", key=key).status, 403)
            self.assertEqual(self.ask("GET", "/api/state?1", key=key).status, 403)
            self.assertEqual(self.ask("GET", f"/?k={key or 'x'}", key="").status, 403)
        welcome = self.ask("GET", f"/?k={self.key}", key="")
        self.assertEqual((welcome.status, welcome.getheader("Location")), (303, "/"))
        self.assertIn("HttpOnly", welcome.getheader("Set-Cookie"))
        self.assertEqual(self.ask("GET", "/").status, 200)
        self.assertEqual(Bench.seen, [])

    def test_the_bench_always_knows_a_guest(self):
        self.ask("GET", "/api/state?1&screens", X_Page="abc;1", X_Guest="0")
        self.assertEqual(Bench.seen, [("GET", "/api/state?1&screens", "", "1", "abc1")])

    def test_commands_only_from_our_own_page(self):
        own = f"http://127.0.0.1:{self.door}"
        self.assertEqual(self.ask("POST", "/api/do", "1 panic 1", X_Page="a", Origin=own).status, 200)
        self.assertEqual(len(Bench.seen), 1)
        for path, origin in (("/api/do", "http://evil.example"), ("/api/link", own), ("/api/guests", own)):
            self.assertEqual(self.ask("POST", path, "1", X_Page="a", Origin=origin).status, 403)
        self.assertEqual(self.ask("POST", "/api/do", "1 panic 1", X_Page="a").status, 403)
        self.assertEqual(self.ask("POST", "/api/do", "x" * 5000, X_Page="a", Origin=own).status, 413)
        self.assertEqual(len(Bench.seen), 1)

    def test_only_files_of_the_page(self):
        for path in ("/../main.cpp", "/%2e%2e/main.cpp", "/..%5cmain.cpp", "/vendor/../../guests.py", "//etc/passwd", "/api/link"):
            self.assertEqual(self.ask("GET", path).status, 404, path)
        self.assertEqual(self.ask("GET", "/app.js").status, 200)

    def test_the_link_follows_the_laptop_to_another_wifi(self):
        places, told = iter(["127.0.0.1", "127.0.0.1", "", "127.0.0.2"]), []

        def pause(_):
            if len(told) == 3:
                raise SystemExit  # ends only the thread

        with mock.patch.object(guests, "nearby", lambda: next(places)), mock.patch.object(guests, "shown_by", lambda *_: b"    SSID   : Camp\r\n"), \
                mock.patch.object(guests, "tell", lambda _port, **news: told.append(news)), mock.patch.object(guests.time, "sleep", pause), mock.patch("builtins.print"):
            follower = threading.Thread(target=guests.follow_wifi, args=(self.port,), daemon=True)
            follower.start()
            follower.join(10)
        self.assertEqual([news["net"] for news in told], ["Camp", "", "Camp"])
        self.assertTrue(told[0]["near"].startswith("http://127.0.0.1:") and told[1]["near"] == "" and told[2]["near"].startswith("http://127.0.0.2:"))


if __name__ == "__main__":
    unittest.main()
