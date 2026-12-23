"""Pack frontend/companion into firmware/src/device_web_assets.h (gzip -9), fail-closed.

Checks before writing: no innerHTML-class sinks, no inline script/handlers/style attributes,
no external URLs/CDN/fonts, no emoji icons, no `transition: all`, gzip total <= 56 KiB.
Usage: python tools/pack_companion_pwa.py [--check]   (--check: verify the header is current)
"""
import argparse
import gzip
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "frontend" / "companion"
OUT = ROOT / "firmware" / "src" / "device_web_assets.h"
BUDGET = 56 * 1024
SVG_NS = "http://www.w3.org/2000/svg"

BANNED_CODE = [
    (re.compile(r"\.(innerHTML|outerHTML)\b"), "innerHTML/outerHTML"),
    (re.compile(r"insertAdjacentHTML"), "insertAdjacentHTML"),
    (re.compile(r"document\.write"), "document.write"),
    (re.compile(r"\beval\s*\("), "eval"),
    (re.compile(r"new\s+Function\s*\("), "new Function"),
    (re.compile(r"setAttribute\(\s*['\"]style['\"]"), "style attribute (CSP)"),
    (re.compile(r"@import|@font-face|url\(\s*['\"]?https?:", re.I), "external CSS resource"),
    (re.compile(r"transition\s*:\s*all|transition-property\s*:\s*all|will-change\s*:\s*all"), "transition/will-change: all"),
    (re.compile(r"backdrop-filter"), "backdrop-filter"),
    (re.compile("[\U0001F300-\U0001FAFF☀-⛿✀-➿️]"), "emoji"),
]
BANNED_HTML = [
    (re.compile(r"<script(?![^>]*\bsrc=)[^>]*>", re.I), "inline <script>"),
    (re.compile(r"\son[a-z]+\s*=", re.I), "inline event handler"),
    (re.compile(r"\sstyle\s*=", re.I), "inline style attribute"),
]
URL = re.compile(r"https?://[^\s'\"<>)]+")


def violations(name, text):
    found = [f"{name}: {why}" for rx, why in BANNED_CODE if rx.search(text)]
    if name.endswith(".html"):
        found += [f"{name}: {why}" for rx, why in BANNED_HTML if rx.search(text)]
    for url in URL.findall(text):
        if not url.startswith(SVG_NS):
            found.append(f"{name}: external URL {url}")
    return found


def minify_css(css):
    css = re.sub(r"/\*.*?\*/", "", css, flags=re.S)
    css = re.sub(r"\s+", " ", css)
    return re.sub(r"\s*([{};,>])\s*", r"\1", css).strip()


def minify_js(js):
    # Conservative: drop full-line // comments, indentation and blank lines; strings stay intact.
    lines = (line.strip() for line in js.splitlines())
    return "\n".join(line for line in lines if line and not line.startswith("//"))


def read_lf(path, raw_reader=Path.read_bytes):
    return raw_reader(path).decode("utf-8").replace("\r\n", "\n").replace("\r", "\n")


def build(raw_reader=Path.read_bytes):
    """Return (assets, errors); assets = [(uri, mime, raw_bytes)] with shared bytes for aliases."""
    html = read_lf(SRC / "index.html", raw_reader)
    scripts = re.findall(r'<script src="([^"]+)" defer></script>', html)
    errors = violations("index.html", html)
    sources = {"css/app.css": read_lf(SRC / "css" / "app.css", raw_reader),
               "manifest.webmanifest": read_lf(SRC / "manifest.webmanifest", raw_reader),
               "sw.js": read_lf(SRC / "sw.js", raw_reader)}
    for rel in scripts:
        sources[rel] = read_lf(SRC / rel, raw_reader)
    for rel, text in sources.items():
        errors += violations(rel, text)
    if "js/app.js" not in scripts:
        errors.append("index.html: js/app.js is not loaded")
    bundle = "\n".join(minify_js(sources[rel]) for rel in scripts) + "\n"
    page = re.sub(r'\s*<script src="[^"]+" defer></script>', "", html)
    page = page.replace('href="css/app.css"', 'href="app.css"').replace("</head>", '<script src="app.js" defer></script>\n</head>')
    page = re.sub(r">\s+<", "><", page).strip() + "\n"
    css = minify_css(sources["css/app.css"]).encode("utf-8")
    manifest = (json.dumps(json.loads(sources["manifest.webmanifest"]), ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
    assets = [
        ("/", "text/html; charset=utf-8", page.encode("utf-8")),
        ("/app.css", "text/css; charset=utf-8", css),
        ("/style.css", "text/css; charset=utf-8", css),  # legacy path alias, same bytes
        ("/app.js", "application/javascript; charset=utf-8", bundle.encode("utf-8")),
        ("/manifest.webmanifest", "application/manifest+json", manifest),
        ("/sw.js", "application/javascript; charset=utf-8", minify_js(sources["sw.js"]).encode("utf-8")),
    ]
    return assets, errors


def gz(data):
    packed = bytearray(gzip.compress(data, compresslevel=9, mtime=0))
    packed[9] = 0xFF  # "unknown OS": zlib writes its own, so Windows and Linux would differ
    return bytes(packed)


def render_header(assets):
    names, blobs, total = {}, [], 0
    for uri, _, raw in assets:
        if raw in names:
            continue
        name = "k_" + (re.sub(r"\W", "_", uri.strip("/")) or "index_html")
        names[raw] = name
        data = gz(raw)
        total += len(data)
        rows = ",\n".join("    " + ",".join(f"0x{b:02x}" for b in data[i:i + 24]) for i in range(0, len(data), 24))
        blobs.append(f"// {uri}: {len(raw)} B raw -> {len(data)} B gzip\nstatic const uint8_t {name}[] = {{\n{rows}\n}};\n")
    table = ",\n".join(f'    {{"{uri}", "{mime}", {names[raw]}, sizeof({names[raw]})}}' for uri, mime, raw in assets)
    text = ("// Generated by tools/pack_companion_pwa.py from frontend/companion/. Do not edit by hand.\n"
            "#pragma once\n\n#include <cstddef>\n#include <cstdint>\n\nnamespace device_web_assets {\n\n"
            "struct Asset {\n    const char* uri;\n    const char* mime;\n    const uint8_t* gz;\n    size_t gz_len;\n};\n\n"
            + "\n".join(blobs)
            + f"\nstatic const Asset kAssets[] = {{\n{table},\n}};\n"
            "constexpr size_t kAssetCount = sizeof(kAssets) / sizeof(kAssets[0]);\n"
            f"constexpr size_t kGzipTotal = {total};\n\n}} // namespace device_web_assets\n")
    return text, total


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="fail if the committed header is stale")
    args = ap.parse_args(argv)
    assets, errors = build()
    header, total = render_header(assets)
    if total > BUDGET:
        errors.append(f"gzip total {total} B exceeds budget {BUDGET} B")
    for e in errors:
        print("ERROR", e)
    if errors:
        return 1
    for uri, _, raw in assets:
        print(f"{uri:24} {len(raw):7d} B raw {len(gz(raw)):6d} B gzip")
    print(f"gzip total {total} B / budget {BUDGET} B ({100 * total / BUDGET:.1f}%)")
    if args.check:
        current = OUT.read_text(encoding="utf-8") if OUT.exists() else ""
        if current != header:
            print("ERROR device_web_assets.h is stale: run python tools/pack_companion_pwa.py")
            return 1
        print("device_web_assets.h is up to date")
        return 0
    OUT.write_text(header, encoding="utf-8", newline="\n")
    print(f"wrote {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
