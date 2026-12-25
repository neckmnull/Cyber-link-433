"""Lets people open the bench from outside: a small web server for them, reached in two ways. A Cloudflare tunnel leads
to it from anywhere, but a new address needs minutes to work; the Wi-Fi around the laptop leads to it at once.

The bench itself answers only this computer. A guest gets the files of the page and a few addresses of its API, and
only with the key from the QR code. The key and the address are new at every start and die with it.
"""
import atexit
import functools
import gzip
import hmac
import http.client
import ipaddress
import json
import os
import re
import secrets
import shutil
import subprocess
import threading
import time
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

WEB = Path(__file__).resolve().parent / "web"
TOOL = Path(__file__).resolve().parents[1] / "build" / "tools" / "cloudflared.exe"
TYPES = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8", ".woff": "font/woff"}
READ, WRITE = {"/api/state", "/api/board", "/api/check"}, {"/api/do", "/api/take"}
CLOSED = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Cyber-Link 433</title>" \
         "<body style='font:18px/1.5 system-ui;margin:3em 1.5em;background:#111215;color:#f2efe9'>Отсканируйте QR-код с экрана ноутбука."


@functools.lru_cache(maxsize=64)
def packed(path, _changed):
    return gzip.compress(path.read_bytes(), 6)


def ask_bench(port, method, path, body=None, headers=None):
    bench = http.client.HTTPConnection("127.0.0.1", port, timeout=20)
    try:
        bench.request(method, path, body, headers or {})
        reply = bench.getresponse()
        return reply.status, reply.read()
    finally:
        bench.close()


class Guest(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    timeout = 30
    key, port, secure = "", 0, True

    def log_message(self, *_):
        pass  # the first address holds the key

    def reply(self, status, body, kind="application/json; charset=utf-8", cache="no-store", ready=False, **headers):
        if not ready and len(body) > 1000 and "gzip" in self.headers.get("Accept-Encoding", ""):
            body, ready = gzip.compress(body, 1), True
        self.send_response(status)
        for name, value in {"Content-Type": kind, "Content-Length": len(body), "Cache-Control": cache, "X-Content-Type-Options": "nosniff",
                            "Referrer-Policy": "no-referrer", **({"Content-Encoding": "gzip"} if ready else {}), **headers}.items():
            self.send_header(name, str(value))
        self.end_headers()
        self.wfile.write(body)

    def invited(self):
        shown = re.search(r"(?:^|;\s*)stand=([\w-]+)", self.headers.get("Cookie", ""))
        return bool(shown) and hmac.compare_digest(shown[1], self.key)

    def forward(self, method, path, body=None):
        page = re.sub(r"\W", "", self.headers.get("X-Page", ""))[:32]
        try:
            self.reply(*ask_bench(self.port, method, path, body, {"X-Guest": "1", "X-Page": page}))
        except OSError:
            self.reply(503, b"{}")

    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        given = urllib.parse.parse_qs(url.query).get("k", [""])[0]
        if given and hmac.compare_digest(given.encode(), self.key.encode()):
            return self.reply(303, b"", Location="/", **{"Set-Cookie": f"stand={self.key}; Path=/; HttpOnly; SameSite=Lax{'; Secure' * self.secure}"})
        if not self.invited():
            return self.reply(403, CLOSED.encode(), TYPES[".html"])
        if url.path in READ:
            return self.forward("GET", self.path)
        wanted = "index.html" if url.path == "/" else url.path[1:]
        path = next((p for p in WEB.rglob("*") if p.is_file() and p.relative_to(WEB).as_posix() == wanted), None)
        if not path:
            return self.reply(404, b"{}")
        kind, cache = TYPES.get(path.suffix, "application/octet-stream"), "private, max-age=300"
        if path.suffix != ".woff" and "gzip" in self.headers.get("Accept-Encoding", ""):
            return self.reply(200, packed(path, path.stat().st_mtime), kind, cache, ready=True)
        self.reply(200, path.read_bytes(), kind, cache)

    def do_POST(self):
        size = self.headers.get("Content-Length", "")
        if not size.isdigit() or int(size) > 2000:
            self.close_connection = True
            return self.reply(413, b"{}")
        body = self.rfile.read(int(size))
        same = urllib.parse.urlsplit(self.headers.get("Origin", "")).netloc == self.headers.get("Host")
        if not self.invited() or not same or self.path not in WRITE:
            return self.reply(403, b"{}")
        self.forward("POST", self.path, body)


def serve(port, address="127.0.0.1", key=""):
    """Starts the server for guests of the bench at `port`; returns it, its key and its own port."""
    key = key or secrets.token_urlsafe(12)
    server = ThreadingHTTPServer((address, 0), type("Door", (Guest,), {"key": key, "port": port, "secure": address == "127.0.0.1"}))
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, key, server.server_address[1]


links, links_lock = {"far": "", "near": "", "net": ""}, threading.Lock()


def tell(port, **news):
    """Gives the page of the bench the ways in, a line for each: the internet, the Wi-Fi, its name."""
    with links_lock:
        links.update(news)
        for _ in range(120):  # the bench may still be starting
            try:
                return ask_bench(port, "POST", "/api/link", "\n".join(links.values()).encode())
            except OSError:
                time.sleep(0.5)


def shown_by(*command):
    return subprocess.run(command, capture_output=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)).stdout


def nearby():
    """The address of this laptop in the Wi-Fi around it. A VPN has no gateway in a private network and is passed over."""
    if os.name != "nt":
        return ""  # shortcut: only for Windows, read `ip route` when somebody runs the bench elsewhere
    routes = shown_by("route", "print", "-4").decode("ascii", "ignore")
    if re.search(r"\s192\.168\.137\.1\s", routes):
        return "192.168.137.1"  # the laptop itself is the access point
    ways = re.findall(r"^\s*0\.0\.0\.0\s+0\.0\.0\.0\s+([\d.]+)\s+([\d.]+)\s+(\d+)", routes, re.M)
    ways = [(int(cost), own) for gate, own, cost in ways if all(ipaddress.ip_address(a).is_private for a in (gate, own))]
    return min(ways)[1] if ways else ""


def follow_wifi(port):
    """Keeps a server in the Wi-Fi of the moment, also when the laptop moves to another one."""
    server, here, key = None, "", secrets.token_urlsafe(12)
    while True:
        now = nearby()
        if now != here:
            if server:
                server.shutdown()
                server.server_close()
            server, here = None, now
            try:
                server, _, door = serve(port, now, key) if now else (None, "", 0)
            except OSError:
                here = ""  # the address is not ready yet
            name = re.search(rb"^\s+SSID\s+: (.+?)\r?$", shown_by("netsh", "wlan", "show", "interfaces"), re.M) if server else None
            net = "раздаёт этот ноутбук" if now == "192.168.137.1" else name[1].decode("oem" if os.name == "nt" else "utf-8", "replace") if name else ""
            tell(port, near=f"http://{now}:{door}/?k={key}" if server else "", net=net)
            print(f"Ссылка в сети Wi-Fi {net}: http://{now}:{door}/?k={key}" if server else "Сети Wi-Fi для гостей нет.", flush=True)
        time.sleep(10)


def known(host):
    """Has the new name reached the DNS? Asked over HTTPS: a refusal must not stay in the cache of this computer."""
    try:
        with urllib.request.urlopen(f"https://dns.google/resolve?name={host}&type=A", timeout=10) as reply:
            return json.load(reply)["Status"] == 0
    except (OSError, ValueError, KeyError):
        return False


def invite(port):
    """Opens the bench to guests; its page shows a QR code for every way that works."""
    threading.Thread(target=follow_wifi, args=(port,), daemon=True).start()
    tool = str(TOOL) if TOOL.exists() else shutil.which("cloudflared")
    if not tool:
        return print(f"Из интернета гости не войдут: нет программы cloudflared. Положите её в {TOOL}", flush=True)
    _, key, door = serve(port)
    tunnel = subprocess.Popen([tool, "tunnel", "--no-autoupdate", "--url", f"http://127.0.0.1:{door}"],
                              stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, encoding="utf-8", errors="replace")
    atexit.register(tunnel.terminate)

    def open_door(address):
        tell(port, far="wait")
        print("Открываю доступ гостям. Cloudflare включает новый адрес за время от минуты до десяти.", flush=True)
        while tunnel.poll() is None and not known(address[8:]):
            time.sleep(5)
        if tunnel.poll() is None:
            print(f"Ссылка для гостей: {address}/?k={key}", flush=True)
            tell(port, far=f"{address}/?k={key}")

    def follow():
        address, last = "", ""
        for line in tunnel.stderr:
            found = re.search(r"https://(?!api\.)[a-z0-9-]+\.trycloudflare\.com", line)
            address = found[0] if found else address
            last = line.strip() if " ERR " in line else last
            if "Registered tunnel connection" in line and address:
                threading.Thread(target=open_door, args=(address,), daemon=True).start()
                address = ""  # told once, the tunnel reconnects by itself
        print(f"Туннель для гостей закрыт. {last}", flush=True)
        tell(port, far="")

    threading.Thread(target=follow, daemon=True).start()
