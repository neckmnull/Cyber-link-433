"""Companion v2: memory budget, deterministic packing, CSP/DOM safety, HTTP routes, DecoyMode, contract + UI."""
import json
import re
import shutil
import subprocess
import unittest
from pathlib import Path

from tools import pack_companion_pwa as pack

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "frontend/companion"
CSP = ("default-src 'none'; style-src 'self'; script-src 'self'; img-src 'self' data: blob:; "
       "connect-src 'self'; worker-src 'self'; manifest-src 'self'; form-action 'self'; "
       "frame-ancestors 'none'; base-uri 'none'")
API = ["/api/state", "/api/sos", "/api/send", "/api/pair", "/api/sas", "/api/pin", "/api/provision",
       "/api/radio", "/api/stealth", "/api/bench", "/api/haptic_test", "/api/history", "/api/lock", "/api/wifi", "/api/zeroize"]
SIMPLE_BANNED = ["SF7", "SF9", "SF11", "LoRa", "RSSI", "SNR", "dBm", "дБм", "MTU", "UART", "CRC-16", "AEAD",
                 "X25519", "HKDF", "Ratchet", "Zero-TOFU", "SAS", "EMCON", "Payload", "UTF-8", "TTL", "NVS", "ADC"]


class PackBudgetTests(unittest.TestCase):
    def test_bundle_is_clean_within_budget_and_header_is_current(self):
        assets, errors = pack.build()
        self.assertEqual(errors, [])
        header, total = pack.render_header(assets)
        self.assertLessEqual(total, 56 * 1024)
        self.assertEqual((ROOT / "firmware/src/device_web_assets.h").read_text(encoding="utf-8"), header,
                         "run python tools/pack_companion_pwa.py")
        uris = [a[0] for a in assets]
        for uri in ("/", "/app.css", "/style.css", "/app.js", "/manifest.webmanifest", "/sw.js"):
            self.assertIn(uri, uris)
        web = (ROOT / "firmware/src/device_web.cpp").read_text(encoding="utf-8")
        route_count = max(len(API), len(re.findall(r'\{"/api/[a-z_]+",\s*HTTP_', web)))
        self.assertLessEqual(len(uris) + route_count, 28)

    def test_header_is_deterministic_across_gzip_os_byte_and_crlf_or_lf(self):
        def lf_reader(p):
            return Path(p).read_bytes().replace(b"\r\n", b"\n").replace(b"\r", b"\n")

        def crlf_reader(p):
            return lf_reader(p).replace(b"\n", b"\r\n")

        assets_lf, err_lf = pack.build(raw_reader=lf_reader)
        assets_crlf, err_crlf = pack.build(raw_reader=crlf_reader)
        self.assertEqual(err_lf, [])
        self.assertEqual(err_crlf, [])
        self.assertEqual(assets_lf, assets_crlf)
        header_lf, _ = pack.render_header(assets_lf)
        header_crlf, _ = pack.render_header(assets_crlf)
        self.assertEqual(header_lf, header_crlf)
        for _, _, raw in assets_lf:
            blob = pack.gz(raw)
            self.assertEqual(blob[4:8], b"\x00\x00\x00\x00")
            self.assertEqual(blob[9], 0xFF)

    def test_scanner_rejects_unsafe_sources(self):
        bad = {
            "a.js": "el.innerHTML = x",
            "b.js": "el.insertAdjacentHTML('beforeend', x)",
            "c.css": "button{transition: all 1s}",
            "d.js": "fetch('https://cdn.example.com/x.js')",
            "e.html": "<script>alert(1)</script>",
            "f.html": '<button onclick="x()">',
            "g.js": "const icon = '\U0001F4E1'",
        }
        for name, text in bad.items():
            self.assertTrue(pack.violations(name, text), name)
        self.assertEqual(pack.violations("ok.js", "document.createElementNS('http://www.w3.org/2000/svg', 'svg')"), [])

    def test_no_secrets_or_arduino_in_new_sources(self):
        for path in list(APP.rglob("*")) + [ROOT / "tools/pack_companion_pwa.py"]:
            if path.is_file():
                text = path.read_text(encoding="utf-8")
                self.assertNotIn("PRIVATE KEY", text, path)
                self.assertNotRegex(text, r"#include\s*[<\"](Arduino|WiFi)\.h", path)


class DeviceWebTests(unittest.TestCase):
    def test_server_limits_routes_and_headers(self):
        web = (ROOT / "firmware/src/device_web.cpp").read_text(encoding="utf-8")
        self.assertIn("cfg.stack_size = 10240;", web)
        self.assertIn("cfg.max_uri_handlers = 28;", web)
        self.assertIn('#include "device_web_assets.h"', web)
        self.assertIn('httpd_resp_set_hdr(req, "Content-Encoding", "gzip")', web)
        self.assertEqual(re.sub(r'"\s*"', "", web).count(CSP), 1)
        self.assertIn('"X-CyberLink"', web)
        self.assertIn("req->content_len > 2048", web)
        for route in API:
            method = "HTTP_GET" if route == "/api/state" else "HTTP_POST"
            self.assertIn(f'{{"{route}", {method},', web)
        self.assertNotIn("innerHTML", web)

    def test_new_callbacks_fail_safe_when_missing(self):
        header = (ROOT / "firmware/src/device_web.h").read_text(encoding="utf-8")
        web = (ROOT / "firmware/src/device_web.cpp").read_text(encoding="utf-8")
        self.assertIn("(*on_sos)", header)
        self.assertIn("(*on_range)", header)
        self.assertRegex(web, r"if \([^\n]*!cb\.on_range\b[^\n]*return not_supported\(req\);")
        self.assertIn("(*on_wifi)", header)
        self.assertIn("(*on_wifi_off)", header)
        self.assertIn("if (!cb.on_wifi || !cb.on_wifi_off) return not_supported(req);", web)
        for cb in ("on_stealth", "on_bench", "on_haptic_test", "on_lock", "on_zeroize"):
            self.assertIn(f"(*{cb})", header)
            self.assertIn(f"if (!cb.{cb}) return not_supported(req);", web)
        self.assertIn('field(f, "confirm") != "ZEROIZE"', web)

    def test_decoy_mode_is_not_observable_from_web_or_console(self):
        chat = (ROOT / "firmware/src/chat_app.cpp").read_text(encoding="utf-8")
        self.assertIn('case security::VaultState::DecoyMode: return "Armed";', chat)
        self.assertNotIn('"DecoyMode"', chat)
        self.assertNotIn('"decoy"', chat)
        unlock = chat[chat.index("bool do_unlock_locked"):chat.index("bool begin_pairing_locked")]
        self.assertIn("Хранилище открыто (ARMED)", re.findall(r'reply_out = "([^"]+)";', unlock))
        self.assertNotIn('reply_out = "Готов";', chat)


class SimpleModeCopyTests(unittest.TestCase):
    def test_simple_views_use_no_technical_terms(self):
        js = (APP / "js/app.js").read_text(encoding="utf-8")
        region = js[js.index("// ================= SIMPLE views"):js.index("// ================= PRO views")]
        human = js[js.index("const HUMAN = ["):js.index("function human(")]
        for literal in re.findall(r"'((?:[^'\\]|\\.)*)'", region + human):
            if literal.startswith(("--", "M", "/api/")) or re.fullmatch(r"[\w.-]*", literal):
                continue
            for word in SIMPLE_BANNED:
                self.assertNotRegex(literal, r"(?<![\w-])" + re.escape(word) + r"(?![\w])", literal)

    def test_removed_invented_features_and_old_frequency(self):
        combined = "\n".join(p.read_text(encoding="utf-8") for p in (APP / "js").glob("*.js"))
        self.assertNotIn("433.125", combined)
        self.assertIn("433.175", combined)
        self.assertNotIn("Отправить мощнее", combined)
        self.assertNotIn("в зоне связи", combined)
        self.assertNotRegex(combined, r"[Зз]начок замка")
        self.assertNotRegex(combined, r"\bprofile\b")


@unittest.skipUnless(shutil.which("node"), "node.js not installed")
class JsBehaviourTests(unittest.TestCase):
    SCRIPT = r"""
const fs = require('fs'), vm = require('vm'), path = require('path');
const dir = process.argv[1];
for (const f of ['codec_clru.js', 'rf_lab.js', 'transports.js', 'offline_map.js', 'pairing_media.js'])
  vm.runInThisContext(fs.readFileSync(path.join(dir, f), 'utf8'), { filename: f });
const { codec, lab, map, transports: T, pair } = globalThis.CL;
const out = {};

out.freq433175 = lab.FREQ_MHZ === 433.175;
const s = 'Привет, Ёжик! №5 «ок» \u{1F600} test';
out.roundtrip = codec.decode(codec.encode(s)) === s;
out.cyrOneByte = codec.encode('АБВабвЁё').length === 8;
{
  let x = 433175; // the same strings on every run
  const rnd = (n) => { x = Math.imul(x ^ (x >>> 15), 2246822519) + 0x9e3779b9 | 0; return (x >>> 0) % n; };
  const sets = ['абвгдеёжзийклмнопрстуфхцчшщъыьэюяАБВГДЕЁЖЗИЙ', ' .,!?-:0123456789', 'abcXYZ@#%|\\"', '\u{1F600}\u{1F6A8}€№«»—'].map((s) => Array.from(s));
  let bad = 0;
  for (let i = 0; i < 20000; i++) {
    let s = '';
    for (let n = rnd(80); n; n--) { const set = sets[rnd(8) < 5 ? 0 : rnd(4)]; s += set[rnd(set.length)]; }
    if (codec.decode(codec.encode(s)) !== s) bad++;
    if (i % 20 === 0 && !codec.splitText(s.repeat(4), 160).every((p) => codec.utf8Len(p) <= 160)) bad++;
  }
  out.randomTextRoundtrip = bad === 0;
}
const long = 'Сообщение номер один, очень длинное. '.repeat(12);
const parts = codec.splitText(long, 160);
out.partsFit = parts.every((p) => codec.utf8Len(p) <= 160) && parts.length > 1 && parts[0].startsWith('(1/');
out.partsLossless = parts.map((p) => p.replace(/^\(\d+\/\d+\) /, '')).join(' ').replace(/\s+/g, ' ').trim() === long.replace(/\s+/g, ' ').trim();

// Valid & impossible @GEO coordinates + offline_map scale loop safety
const g = codec.geoEncode(43.40862, 39.95504, 12);
const gd = codec.geoDecode('Я тут ' + g);
out.geo = codec.utf8Len(g) === 18 && gd.lat === 43.40862 && gd.lon === 39.95504 && gd.acc === 12;
function craftRawGeo(lat, lon, acc) {
  const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';
  const dv = new DataView(new ArrayBuffer(10));
  dv.setInt32(0, Math.round(lat * 1e5));
  dv.setInt32(4, Math.round(lon * 1e5));
  dv.setUint16(8, acc || 0);
  const bytes = new Uint8Array(dv.buffer);
  let enc = '';
  for (let i = 0; i < bytes.length; i += 3) {
    const v = (bytes[i] << 16) | ((bytes[i + 1] || 0) << 8) | (bytes[i + 2] || 0);
    const n = Math.min(4, Math.ceil(((bytes.length - i) * 8) / 6));
    for (let k = 0; k < n; k++) enc += B64[(v >> (18 - 6 * k)) & 63];
  }
  return '@GEO' + enc;
}
out.geoRejectsImpossible = [
  craftRawGeo(120, 39.95, 5),
  craftRawGeo(-90.001, 39.95, 5),
  craftRawGeo(43.4, 180.01, 5),
  craftRawGeo(43.4, -190, 5),
].every((pkt) => codec.geoDecode(pkt) === null) && codec.geoEncode(120, 40, 5) === '';

globalThis.getComputedStyle = () => ({ getPropertyValue: () => '#888' });
const noopCtx = new Proxy({}, { get: (_, k) => (k === 'measureText' ? () => ({ width: 10 }) : () => {}) });
const mockCv = { width: 300, height: 200, getBoundingClientRect: () => ({ width: 300, height: 200, left: 0, top: 0 }), getContext: () => noopCtx, addEventListener: () => {} };
const mInst = map.createMap(mockCv);
for (const bad of [[120, 9000], [90, 1400], [-90, 1400], [NaN, 1400], [Infinity, 1400], [43.5, 0], [43.5, -50], [43.5, NaN]]) {
  const sb = map.scaleBar(bad[0], bad[1]);
  mInst.view.lat = bad[0]; mInst.view.ppd = bad[1]; mInst.draw();
  if (!Number.isFinite(sb.meters) || sb.meters <= 0 || !Number.isFinite(sb.px) || sb.px <= 0) out.mapScaleEnds = false;
}
if (out.mapScaleEnds === undefined) out.mapScaleEnds = true;

const stroke = Array.from({ length: 200 }, (_, i) => [i, Math.round(128 + 100 * Math.sin(i / 15))]);
const sk = codec.sketchEncode([stroke], 120);
out.sketch = !!sk && sk.length <= 120 && codec.sketchDecode(sk).length === 1;
out.qr = pair.qrEncode('CL433 SAS 123456').length === 21;
out.figures = JSON.stringify(pair.sasFigures('123456')) === JSON.stringify(pair.sasFigures('123456'));

// Simulator contract: 4-digit PIN, unpaired SOS, pair states, last_rx_s, range agreement, decoy, zeroize
const air = new T.SimAir(7);
const run = (ms) => { for (let t = 0; t < ms; t += 50) air.tick(50); };
const H = (id, p, f) => air.handle(id, p, f || {});
out.pinMustBe4Digits = H(1, '/api/provision', { pin1: '12345', pin2: '9999' }).code === 400
  && H(1, '/api/provision', { pin1: '123', pin2: '9999' }).code === 400;
H(1, '/api/provision', { pin1: '1234', pin2: '9999' });
H(2, '/api/provision', { pin1: '4321', pin2: '8888' });

// Unpaired open SOS beacon
out.sosBadMsgRejected = H(1, '/api/sos', { active: '1', msg: 'a'.repeat(97) }).code === 400
  && H(1, '/api/sos', { active: '1', msg: 'bad\nmsg' }).code === 400;
out.sosStartsUnpaired = H(1, '/api/sos', { active: '1', msg: 'SOS ' + g }).code === 200
  && air.state(1).sos === true && air.state(1).sos_sent === 1 && !air.state(1).e2ee;
run(1500);
out.sosReceivedOpenWithoutUpdatingLastRx = air.state(2).msgs.some((m) => m.st === 'sos' && m.text.includes('@GEO'))
  && air.state(2).last_rx_s === null && air.state(1).msgs.some((m) => m.st === 'sos_tx');
run(30500);
out.sosAutoRepeats30s = air.state(1).sos_sent === 2;
H(1, '/api/lock', {});
out.lockKeepsSosBeaconOnAir = air.nodes[1].sos === true && air.state(1).vault === 'Locked';
H(1, '/api/pin', { pin: '1234' });
out.sosStops = H(1, '/api/sos', { active: '0' }).code === 200 && air.state(1).sos === false;

// Pairing `pair` state progression (1 -> 3 -> 4 after own confirm -> 5)
H(1, '/api/pair', { mode: 'prox' });
out.pairSearching = air.state(1).pair === 1;
H(2, '/api/pair', { mode: 'prox' });
const sas = air.state(1).sas;
out.sasSame = sas.length === 6 && sas === air.state(2).sas && air.state(1).pair === 3;
H(1, '/api/sas', { ok: '1' });
out.pairWaitPeerConfirm = air.state(1).pair === 4 && !air.state(1).waiting_sas && !air.state(1).e2ee;
H(2, '/api/sas', { ok: '1' });
out.paired = air.state(1).e2ee && air.state(2).e2ee && air.state(1).pair === 5 && air.state(1).last_rx_s === null;

const lastSecret = (id) => air.state(id).msgs.filter((m) => m.st !== 'sos' && m.st !== 'sos_tx').slice(-1)[0];
H(1, '/api/send', { msg: 'Я в порядке' }); run(3000);
out.ack = lastSecret(1).st === 'tx_ack' && lastSecret(2).text === 'Я в порядке' && lastSecret(1).rtt > 0;
out.lastRxUpdated = air.state(1).last_rx_s !== null && air.state(1).last_rx_s < 120 && air.state(2).last_rx_s < 120;
H(1, '/api/send', { msg: 'a' });
out.busyRejected = H(1, '/api/send', { msg: 'b' }).code === 409; run(3000);
air.setAnt(1, false); H(1, '/api/send', { msg: 'ждёт рычажка' }); run(20000);
out.heldByMts = lastSecret(1).st === 'tx_wait' && lastSecret(1).q === 'ant' && lastSecret(2).text !== 'ждёт рычажка';
air.setAnt(1, true); run(3000);
out.releasedByMts = lastSecret(1).st === 'tx_ack' && lastSecret(2).text === 'ждёт рычажка';

// Profile 501; two-radio range agreement & rollback on link check failure
out.profileIs501 = H(1, '/api/radio', { profile: 'rescue' }).code === 501 && air.state(1).sf === 7;
air.setFar(true); H(1, '/api/send', { msg: 'за горой' }); run(14000);
out.failsBehindMountain = lastSecret(1).st === 'tx_fail' && lastSecret(1).att === 3;
air.setFar(false);
const rAsk = H(1, '/api/radio', { range: 'far' });
out.rangeStartsAsking = rAsk.code === 200 && air.state(1).range_state === 'asking';
run(2500);
out.rangeAgreedFar = air.state(1).range === 'far' && air.state(2).range === 'far'
  && air.state(1).sf === 9 && air.state(2).sf === 9
  && air.state(1).range_state === 'ok' && air.state(2).range_state === 'ok';
air.setFar(true); H(1, '/api/send', { msg: 'за горой' }); run(9000);
out.farRangeDelivers = lastSecret(1).st === 'tx_ack';
// Switching back to 'near' while behind mountain fails link check on SF7 and rolls both back to 'far'
H(1, '/api/radio', { range: 'near' }); run(6000);
out.rangeRollbackOnFailedCheck = air.state(1).range === 'far' && air.state(2).range === 'far'
  && air.state(1).sf === 9 && air.state(2).sf === 9 && air.state(1).range_state === 'failed';
air.setFar(false); H(1, '/api/radio', { range: 'near' }); run(2500);
out.rangeBackToNear = air.state(1).range === 'near' && air.state(2).range === 'near' && air.state(1).range_state === 'ok';

H(1, '/api/bench', { count: 20, bytes: 32, sf: 7 }); run(30000);
const b = air.state(1).bench;
out.bench = !b.running && b.rows.length === 20 && b.rows.filter((r) => r[1]).length >= 16;

const armedKeys = Object.keys(air.state(2)).sort().join();
air.reboot(1);
out.locked = air.state(1).vault === 'Locked';
out.duressReply = H(1, '/api/pin', { pin: '9999' }).text === 'Хранилище открыто (ARMED)';
const peerBefore = air.state(2).msgs.length;
H(1, '/api/send', { msg: 'всё хорошо' }); run(4000);
const d = air.state(1), raw = JSON.stringify(d);
out.decoyMasked = d.vault === 'Armed' && d.e2ee === true && !/decoy/i.test(raw) && Object.keys(d).sort().join() === armedKeys;
out.decoyLooksDelivered = d.msgs.slice(-1)[0].st === 'tx_ack';
out.decoyNotOnAir = air.state(2).msgs.length === peerBefore;
air.reboot(1);
out.realPinGoneAfterDuress = H(1, '/api/pin', { pin: '1234' }).code === 403;
out.zeroizeRejectedLocked = H(1, '/api/zeroize', { confirm: 'ZEROIZE' }).code === 403;
H(1, '/api/pin', { pin: '9999' });
H(1, '/api/zeroize', { confirm: 'ZEROIZE' });
out.zeroizeWipesVault = air.state(1).vault === 'Zeroized';
process.stdout.write(JSON.stringify(out));
"""

    DOM_SCRIPT = r"""
const fs = require('fs'), vm = require('vm'), path = require('path'), crypto = require('crypto');
const dir = process.argv[1];

// Minimal real DOM tree to execute app.js end-to-end under plain HTTP (isSecureContext = false)
function makeDom(secure) {
  let swRegistered = false;
  const ls = new Map(), ss = new Map(), deletedDbs = [];
  const storage = (m) => new Proxy({}, {
    get(_, k) {
      if (k === 'getItem') return (key) => (m.has(key) ? m.get(key) : null);
      if (k === 'setItem') return (key, val) => m.set(String(key), String(val));
      if (k === 'removeItem') return (key) => m.delete(key);
      if (k === 'clear') return () => m.clear();
      return m.get(k);
    },
    ownKeys() { return Array.from(m.keys()); },
    getOwnPropertyDescriptor(_, k) { return m.has(k) ? { enumerable: true, configurable: true, value: m.get(k) } : undefined; },
  });

  class NodeEl {
    constructor(tag) {
      this.nodeType = 1; this.tagName = String(tag).toUpperCase();
      this.children = []; this.parentNode = null; this.attrs = {}; this.dataset = {};
      this.style = {}; this._cls = new Set(); this._ls = {}; this._text = '';
      this.value = ''; this.disabled = false; this.clientWidth = 1024; this.clientHeight = 768;
      this.scrollTop = 0; this.scrollHeight = 400; this.offsetWidth = 52;
      const self = this;
      this.classList = {
        add(...ns) { ns.forEach((n) => n && self._cls.add(n)); },
        remove(...ns) { ns.forEach((n) => self._cls.delete(n)); },
        toggle(n, on) { const v = on === undefined ? !self._cls.has(n) : !!on; if (v) self._cls.add(n); else self._cls.delete(n); return v; },
        contains(n) { return self._cls.has(n); },
      };
    }
    get className() { return Array.from(this._cls).join(' '); }
    set className(v) { this._cls = new Set(String(v || '').split(/\s+/).filter(Boolean)); }
    get childNodes() { return this.children; }
    get lastChild() { return this.children[this.children.length - 1] || null; }
    get isConnected() { let p = this; while (p) { if (p === doc.body || p === doc.documentElement) return true; p = p.parentNode; } return false; }
    get textContent() { return this.children.length ? this.children.map((c) => c.textContent).join('') : this._text; }
    set textContent(v) { this.children.forEach((c) => { c.parentNode = null; }); this.children = []; this._text = String(v ?? ''); }
    setAttribute(k, v) { if (k === 'class') this.className = v; else this.attrs[k] = String(v); }
    getAttribute(k) { return k === 'class' ? this.className : this.attrs[k] ?? null; }
    removeAttribute(k) { delete this.attrs[k]; }
    append(...items) {
      for (const it of items) {
        if (it === null || it === undefined) continue;
        const n = typeof it === 'object' && it.nodeType ? it : makeText(String(it));
        if (n.parentNode) n.remove();
        n.parentNode = this;
        this.children.push(n);
      }
    }
    replaceChildren(...items) { this.children.forEach((c) => { c.parentNode = null; }); this.children = []; this._text = ''; this.append(...items); }
    remove() { if (!this.parentNode) return; const i = this.parentNode.children.indexOf(this); if (i >= 0) this.parentNode.children.splice(i, 1); this.parentNode = null; }
    addEventListener(ev, fn) { (this._ls[ev] = this._ls[ev] || []).push(fn); }
    removeEventListener(ev, fn) { this._ls[ev] = (this._ls[ev] || []).filter((f) => f !== fn); }
    click() { if (this.disabled) return; (this._ls.click || []).slice().forEach((fn) => fn({ stopPropagation() {}, preventDefault() {} })); }
    focus() {}
    setPointerCapture() {}
    getBoundingClientRect() { return { width: 300, height: 200, left: 0, top: 0 }; }
    getContext() { return new Proxy({}, { get: () => () => {} }); }
    matches(sel) {
      if (sel.startsWith('.')) return this._cls.has(sel.slice(1));
      return sel.split(',').some((p) => p.trim().toUpperCase() === this.tagName || (p.trim().startsWith('.') && this._cls.has(p.trim().slice(1))));
    }
    querySelectorAll(sel) {
      const res = [];
      const parts = sel.split(',').map((p) => p.trim());
      const walk = (n) => {
        for (const c of n.children || []) {
          if (c.nodeType === 1) {
            if (parts.some((p) => (p.startsWith('.') ? c._cls.has(p.slice(1)) : p === 'meta[name=theme-color]' ? c.tagName === 'META' : c.tagName === p.toUpperCase()))) res.push(c);
            walk(c);
          }
        }
      };
      walk(this);
      return res;
    }
    querySelector(sel) { return this.querySelectorAll(sel)[0] || null; }
  }
  const makeText = (t) => ({ nodeType: 3, textContent: t, parentNode: null, remove() { if (this.parentNode) { const i = this.parentNode.children.indexOf(this); if (i >= 0) this.parentNode.children.splice(i, 1); this.parentNode = null; } } });
  const doc = {
    documentElement: new NodeEl('html'),
    body: new NodeEl('body'),
    hidden: false,
    activeElement: null,
    createElement: (t) => new NodeEl(t),
    createElementNS: (_, t) => new NodeEl(t),
    createTextNode: (t) => makeText(t),
    addEventListener: () => {},
    removeEventListener: () => {},
    querySelector: () => new NodeEl('meta'),
  };

  let curState = {
    node: 1, peer: 2, vault: 'Armed', e2ee: false, session: 0, pair: 0,
    waiting_sas: false, sas: '', sos: true, sos_sent: 7, last_rx_s: null,
    range: 'near', range_state: 'ok', pod: 'E22', mtu: 200, pod_ok: true,
    tamper: 'ArmedOk', bat_present: true, bat_pct: 85, bat_mv: 4010, msgs: [],
  };
  let failFetch = false;
  const posts = [];

  let sosRefusal = '';
  const timers = [];
  const gate = { hold: null, hangBody: false, sendReply: null };
  const ctx = vm.createContext({
    console, URL, URLSearchParams, AbortController, TextEncoder, TextDecoder, Uint8Array, ArrayBuffer, DataView, BigInt, Math, Date, Number, String, Object, Array, Map, Set, Promise, RegExp, JSON, Error,
    crypto: crypto.webcrypto,
    isSecureContext: secure,
    innerWidth: 1100,
    devicePixelRatio: 1,
    location: { search: '', href: 'http://192.168.4.1/' },
    document: doc,
    localStorage: storage(ls),
    sessionStorage: storage(ss),
    indexedDB: {
      databases: () => Promise.resolve([{ name: 'cl_old_cache' }]),
      deleteDatabase: (name) => { deletedDbs.push(name); },
    },
    navigator: {
      geolocation: { watchPosition: () => { throw new Error('geolocation must not be called on plain HTTP'); } },
      serial: { requestPort: () => {} },
      serviceWorker: { register: () => { swRegistered = true; return Promise.resolve(); } },
    },
    DeviceOrientationEvent: function () {},
    getComputedStyle: () => ({ getPropertyValue: () => '#445566' }),
    matchMedia: () => ({ matches: false }),
    requestAnimationFrame: (fn) => { fn(); return 1; },
    cancelAnimationFrame: () => {},
    performance: { now: () => 1000 },
    addEventListener: () => {},
    setTimeout: (fn, ms) => { timers.push([fn, ms]); return timers.length; },
    clearTimeout: (id) => { if (timers[id - 1]) timers[id - 1] = null; },
    setInterval: () => 1,
    clearInterval: () => {},
    fetch: async (url, opts) => {
      if (failFetch) throw new Error('Wi-Fi off');
      if (url.startsWith('/api/state')) {
        const body = JSON.stringify(curState); // the answer is written now and may arrive much later
        if (gate.hold) await gate.hold;
        return { ok: true, status: 200, json: () => (gate.hangBody ? new Promise(() => {}) : Promise.resolve(JSON.parse(body))) };
      }
      const body = Object.fromEntries(new URLSearchParams(String(opts.body || '')));
      posts.push({ url, body });
      if (url === '/api/send' && gate.sendReply) return gate.sendReply;
      if (url === '/api/zeroize') return { ok: true, status: 202, text: async () => 'Ключи уничтожаются' };
      if (url === '/api/history') return { ok: true, status: 200, text: async () => JSON.stringify(gate.history(+body.before)) };
      if (url === '/api/lock') return { ok: true, status: 200, text: async () => 'Заблокировано' };
      if (url === '/api/sos') {
        if (sosRefusal) return { ok: false, status: 409, text: async () => sosRefusal };
        curState.sos = body.active === '1';
        if (curState.sos) curState.sos_sent = (curState.sos_sent || 0) + 1;
        return { ok: true, status: 200, text: async () => 'OK' };
      }
      return { ok: true, status: 200, text: async () => 'OK' };
    },
  });
  ctx.globalThis = ctx;
  for (const f of ['codec_clru.js', 'rf_lab.js', 'transports.js', 'offline_map.js', 'pairing_media.js', 'app.js'])
    vm.runInContext(fs.readFileSync(path.join(dir, f), 'utf8'), ctx, { filename: f });
  return { ctx, doc, ls, deletedDbs, posts, gate, timers, getSw: () => swRegistered, setState: (s) => { curState = Object.assign({}, curState, s); }, setFail: (v) => { failFetch = v; }, refuseSos: (t) => { sosRefusal = t; } };
}

(async () => {
  const out = {};
  const env = makeDom(false);
  const tick = () => new Promise((r) => setImmediate(r));
  await tick(); await tick();
  const app = env.ctx.CL.apps[0];
  const codec = env.ctx.CL.codec;
  const visibleButtons = (root) => {
    const res = [];
    const walk = (n) => {
      if (!n || n.nodeType !== 1 || (n._cls && n._cls.has('hidden'))) return;
      if (n.tagName === 'BUTTON') res.push(n);
      (n.children || []).forEach(walk);
    };
    walk(root);
    return res;
  };
  const visibleText = (n) => {
    if (!n) return '';
    if (n.nodeType === 3) return n.textContent;
    if (n._cls && n._cls.has('hidden')) return '';
    return (n.children && n.children.length ? n.children.map(visibleText).join(' ') : n._text || '');
  };

  // 1. Non-secure HTTP hides SW, Bluetooth, Web Serial, Geo, Compass & shows honest HTTP sentence
  out.noSwOnPlainHttp = env.getSw() === false;
  app.panel('radio');
  visibleButtons(app.root).find((b) => b.textContent.includes('Подключение')).click();
  const sheetText1 = visibleText(app.root.querySelector('.sheet'));
  out.noBtOrSerialOnHttp = !sheetText1.includes('Bluetooth') && !sheetText1.includes('USB-C');
  app.root.querySelector('.sheet').close();
  app.panel('find');
  const findText = visibleText(app.root);
  out.honestHttpGeoNote = findText.includes('HTTP') && !findText.includes('Включить компас') && !findText.includes('замка');
  app.paneBack();

  // 2. Active SOS state restored on reload (sos: true, sos_sent: 7) even without pairing, stops with active=0
  const unpairedText = visibleText(app.root);
  out.sosRestoredAfterReloadUnpaired = unpairedText.includes('7') && unpairedText.includes('без подтверждения');
  visibleButtons(app.root).find((b) => b.textContent.includes('Выключить')).click();
  await tick(); await tick();
  out.sosStoppedViaApi = env.posts.some((p) => p.url === '/api/sos' && p.body.active === '0');

  // A refused SOS stays on the screen with the radio's own reason until it is closed
  env.setState({ sos: false, sos_sent: 0 });
  await app.refresh();
  env.refuseSos('Для SOS нужен исправный обновлённый радиомодуль');
  visibleButtons(app.root).find((b) => b.textContent.includes('Сигнал SOS без спаривания')).click();
  app.root.querySelector('.knob')._ls.keydown.forEach((fn) => fn({ key: 'End' }));
  await tick(); await tick();
  const refused = app.root.querySelector('.sheet');
  out.refusedSosIsLoud = visibleText(refused).includes('SOS НЕ ЗАПУЩЕН') && visibleText(refused).includes('радиомодуль');
  refused && refused.close();
  env.refuseSos('');

  // 3. After own 'Совпадает' (pair: 4, waiting_sas: false, e2ee: false), shows 'Ждём вторую рацию', not pair again
  env.setState({ sos: false, sos_sent: 0, pair: 4, waiting_sas: false, e2ee: false });
  await app.refresh();
  const pair4Text = visibleText(app.root);
  out.pair4WaitsSecondRadio = pair4Text.includes('Ждём вторую рацию') && !pair4Text.includes('Подружить рации');

  // 4. Link status from last_rx_s (never 'в зоне связи' without data, even when rssi is strong)
  const peerGeoTag = codec.geoEncode(43.405, 39.955, 8);
  const strangerSosTag = codec.geoEncode(43.68, 40.25, 15);
  env.setState({
    e2ee: true, session: 1, pair: 5, rssi: -68, last_rx_s: null,
    msgs: [
      { id: 1, st: 'rx', text: 'Своя точка ' + peerGeoTag },
      { id: 2, st: 'tx_fail', text: 'Не ушло' },
      { id: 3, st: 'sos', text: 'Чужой маяк ' + strangerSosTag },
    ],
  });
  await app.refresh();
  out.lastRxNullHonest = visibleText(app.root.querySelector('.dh')).includes('ещё не слышали');
  env.setState({ last_rx_s: 45 });
  await app.refresh();
  out.lastRxUnder120 = visibleText(app.root.querySelector('.dh')).includes('на связи');
  env.setState({ last_rx_s: 195 });
  await app.refresh();
  out.lastRxMinutes = visibleText(app.root.querySelector('.dh')).includes('слышали 3 мин назад');

  // 5. Failed message has plain 'Отправить ещё раз' without /api/radio
  const retryBtn = visibleButtons(app.root).find((b) => b.textContent.includes('Отправить ещё раз'));
  out.plainRetryBtn = !!retryBtn && !visibleText(app.root).includes('Отправить мощнее');
  env.posts.length = 0;
  retryBtn.click();
  await tick(); await tick();
  out.retryNeverCallsRadio = env.posts.some((p) => p.url === '/api/send') && !env.posts.some((p) => p.url === '/api/radio');

  // 6. Received st:'sos' separated from secret chat, peerGeo untouched, explicit warning before arrow nav
  const secretFeedText = visibleText(app.root.querySelector('.msgs'));
  out.sosSeparatedFromSecretChat = !secretFeedText.includes('Чужой маяк') && visibleText(app.root.querySelector('.sos-box')).includes('Чужой маяк');
  out.peerGeoUntouchedBySos = Math.abs(app.peerGeo().lat - 43.405) < 1e-4;
  visibleButtons(app.root.querySelector('.sos-box')).find((b) => b.textContent.includes('Направление на сигнал')).click();
  out.sosNavRequiresWarningConfirm = app.st.sosTarget === null && visibleText(app.root.querySelector('.sheet')).includes('Непроверенный сигнал SOS');
  visibleButtons(app.root.querySelector('.sheet')).find((b) => b.textContent.includes('Вести на сигнал SOS')).click();
  out.sosNavConfirmedKeepsPeerGeo = app.st.sosTarget !== null && Math.abs(app.st.sosTarget.lat - 43.68) < 1e-4 && Math.abs(app.peerGeo().lat - 43.405) < 1e-4;

  // 7. Disappearing messages sheet says honestly hidden only in this window while radio keeps them
  visibleButtons(app.root).find((b) => b.getAttribute('aria-label') === 'Скрываемые сообщения').click();
  const ttlText = visibleText(app.root.querySelector('.sheet'));
  out.ttlHonestCopy = ttlText.includes('только в этом окне') && ttlText.includes('рация');
  app.root.querySelector('.sheet').close();

  // 8. Wipe on zeroize (202), lock, and lost session
  env.ls.set('cl.name.1.2', 'СекретноеИмя');
  env.ls.set('cl.marks', '[{"kind":"camp","lat":43.4,"lon":39.9}]');
  await app.post('/api/zeroize', { confirm: 'ZEROIZE' });
  await tick();
  env.setFail(true); // Wi-Fi turns off right after 202
  await app.refresh();
  out.zeroize202WipesAndShowsZeroized = !env.ls.has('cl.name.1.2') && !env.ls.has('cl.marks')
    && env.deletedDbs.includes('cl_old_cache') && app.st.outbox.length === 0
    && visibleText(app.root.querySelector('.gate')).includes('Рация очищена');

  // Lock & session loss wipe too
  env.setFail(false);
  env.setState({ vault: 'Armed', e2ee: true, session: 2, msgs: [{ id: 9, st: 'rx', text: 'Секрет' }] });
  await app.refresh();
  env.ls.set('cl.name.1.2', 'Позывной');
  env.ls.set('cl.marks', '[{"kind":"water","lat":43.5,"lon":40.0}]');
  env.setState({ vault: 'Locked', e2ee: false, session: 0, msgs: [] }); // session lost / radio locked
  await app.refresh();
  out.sessionLossWipesAndShowsPinGate = !env.ls.has('cl.name.1.2') && !env.ls.has('cl.marks')
    && visibleText(app.root.querySelector('.gate')).includes('Введите PIN-код');

  // 9. Provisioning names second PIN 'PIN-код при принуждении' and says it destroys keys
  env.setState({ vault: 'Uninitialized', e2ee: false, session: 0, msgs: [] });
  await app.refresh();
  const clickKey = (d) => visibleButtons(app.root.querySelector('.gate')).find((b) => b.getAttribute('aria-label') === d).click();
  for (const seq of [['1', '2', '3', '4', 'Готово'], ['1', '2', '3', '4', 'Готово']]) seq.forEach(clickKey);
  const duressScreen = visibleText(app.root.querySelector('.gate'));
  out.duressPinNamedAndExplained = duressScreen.includes('PIN-код при принуждении') && duressScreen.includes('уничтожает');


  // 10. A late, damaged or unfinished answer: every case runs on a fresh page
  const ARMED = { sos: false, sos_sent: 0, e2ee: true, session: 1, pair: 5, last_rx_s: 5 };
  const open = async (msgs, extra) => {
    const e = makeDom(false);
    e.setState(Object.assign({}, ARMED, extra, { msgs }));
    await tick(); await tick();
    const a = e.ctx.CL.apps[0];
    await a.refresh();
    a.openChat(2);
    return [e, a];
  };
  const rows = (a) => a.root.querySelectorAll('.msg').map((m) => [m.textContent, m.querySelector('.tk').getAttribute('aria-label')]);
  const rx = (id, text) => ({ id, st: 'rx', text });
  const unreadOf = (a) => a.root.querySelectorAll('.badge').map((b) => [b, b.parentNode.parentNode.parentNode])
    .find(([, row]) => row._cls.has('chat') && !row._cls.has('sos-row'))[0].textContent;
  {
    const [e, a] = await open([rx(1, 'private')]);
    let release;
    e.gate.hold = new Promise((r) => { release = r; });
    const slow = a.refresh();
    await tick();
    await a.post('/api/lock', {});
    release(); e.gate.hold = null;
    await slow;
    out.lateAnswerDoesNotUnlock = a.st.s.vault === 'Locked' && !visibleText(a.root).includes('private');
    a.st.err = null;
  }
  {
    const [e, a] = await open([]);
    let answer;
    e.gate.sendReply = new Promise((r) => { answer = r; });
    a.send('first');
    await a.post('/api/lock', {});
    await a.refresh();
    a.st.emcon = true;
    a.send('unrelated');
    answer({ ok: true, status: 202, text: async () => '' });
    await tick(); await tick(); await tick();
    out.lateSendKeepsNewQueue = JSON.stringify(a.st.outbox.map((o) => o.text)) === '["unrelated"]';
  }
  {
    const [, a] = await open([{ id: 7, st: 'tx_fail', text: 'FAILED' }, { id: 7, st: 'tx_ack', text: 'OTHER' }, rx(7, 'THEIRS')]);
    const r = rows(a);
    out.sameNumberIsNotSameMessage = r.length === 3 && r[0][0].includes('FAILED') && r[0][1] !== 'Доставлено' && r[1][1] === 'Доставлено';
  }
  {
    const [e, a] = await open([rx(65535, 'old')]);
    e.doc.hidden = true; // nobody looks at the open chat
    e.setState({ msgs: [rx(65535, 'old'), rx(0, 'new'), rx(1, 'newer')] });
    await a.refresh();
    out.unreadSurvivesNumberOverflow = unreadOf(a) === '2';
    const first = e.ctx.CL.apps[0].st.win[1].key;
    e.setState({ msgs: [rx(0, 'new'), rx(1, 'newer'), rx(2, 'last')] }); // the oldest entry left the list
    await a.refresh();
    out.scrolledListKeepsMessages = a.st.win[0].key === first && unreadOf(a) === '3';
  }
  {
    // Entry number i of the talk: the radio has the last 32 of n, the card has all.
    const entry = (i) => ({ id: i + 1, st: 'rx', text: 'c' + i + '.' });
    const range = (from, to) => Array.from({ length: to - from }, (_, i) => entry(from + i));
    const talk = (n) => ({ msgs: range(Math.max(0, n - 32), n), older: Math.max(0, n - 32) });
    const texts = (a) => rows(a).map((r) => /c\d+\./.exec(r[0])[0]).join('');
    const all = (n) => range(0, n).map((m) => m.text).join('');
    const more = (a) => a.root.querySelectorAll('button').find((b) => b.textContent === 'Показать раньше');
    const [e, a] = await open(talk(80).msgs.map((m) => Object.assign({ old: true }, m)), { older: 48 });
    e.gate.history = (before) => { const first = Math.max(0, before - 32); return { first, msgs: range(first, before).map((m) => Object.assign({ old: true }, m)) }; };
    const noTime = rows(a).length === 32 && rows(a).every((r) => r[0].includes('раньше'));
    e.setState(talk(82)); // two entries leave the radio, two come
    await a.refresh();
    const slid = texts(a) === range(48, 82).map((m) => m.text).join('');
    more(a).click(); await tick(); await tick(); await tick();
    const middle = rows(a).length === 66;
    more(a).click(); await tick(); await tick(); await tick();
    out.earlierPagesInOrder = noTime && slid && middle && texts(a) === all(82) && more(a)._cls.has('hidden');
    e.setState(talk(200)); // the phone was away
    await a.refresh();
    const jumped = rows(a).length === 32;
    for (let k = 0; k < 6; k++) { more(a).click(); await tick(); await tick(); await tick(); }
    out.missedEntriesAreFound = jumped && texts(a) === all(200);
  }
  {
    const sos = (id) => ({ id, st: 'sos', text: 'help' + id });
    const [e, a] = await open([rx(1, 'one'), sos(2), rx(3, 'two'), sos(4), rx(5, 'three')]);
    const key = a.st.win[0].key;
    e.setState({ msgs: [rx(1, 'one'), rx(3, 'two'), sos(4), rx(5, 'three'), rx(6, 'four')] }); // the radio drops signals first
    await a.refresh();
    out.droppedSosRepeatsNothing = rows(a).length === 4 && a.st.win[0].key === key;
  }
  {
    const [e, a] = await open([Object.assign({ open: true }, rx(1, 'plain')), rx(2, 'closed')], { key_days: 7, callsign: 'R1ABC', hop_limit: 10, relay: false });
    const bar = a.root.querySelectorAll('.dlg .bar').concat(a.root.querySelectorAll('.bar')).find((b) => b.textContent.includes('Открытый'));
    const shown = !bar._cls.has('hidden') && bar.textContent.includes('Открытый текст');
    const marked = rows(a)[0][0].includes('открыто') && !rows(a)[1][0].includes('открыто');
    bar.click(); await tick();
    out.openTextIsAlwaysVisible = shown && marked && e.posts.some((p) => p.url === '/api/radio' && p.body.callsign === '');
    e.setState({ callsign: '' });
    await a.refresh();
    out.openTextBarGoesAway = bar._cls.has('hidden');
    a.panel('radio');
    const days = a.root.querySelectorAll('input').find((x) => (x.getAttribute('aria-label') || '').startsWith('Новые ключи'));
    days.value = '30';
    days._ls.change.forEach((f) => f()); await tick();
    out.keyDaysAreSent = e.posts.some((p) => p.url === '/api/radio' && p.body.key_days === '30' && Object.keys(p.body).length === 1);
    out.settingSaysItsAnswer = visibleText(a.root).includes('OK') && !visibleText(a.root).includes('Не получилось');
  }
  {
    const [e, a] = await open([], { sos: 'false', e2ee: true });
    out.onlyTrueMeansSos = !visibleText(a.root).includes('Маяк SOS (');
    e.setState({ msgs: [null, 5, { id: 'x', st: 'rx', text: 't' }, { id: 3, st: 'later', text: 'unknown status' }, rx(4, 'fine')] });
    await a.refresh();
    const r = rows(a);
    out.damagedListIsSkipped = r.length === 2 && r[0][1] !== 'Доставлено' && r[1][0].includes('fine') && a.st.err === null;
    e.setState({ msgs: 'nonsense' });
    await a.refresh();
    out.pollingGoesOn = e.timers.filter((t) => t && t[1] === 1200).length === 1;
  }
  {
    const [e, a] = await open([]);
    e.gate.hangBody = true;
    const p = a.refresh();
    await tick();
    e.timers.filter((t) => t && t[1] === 5000).forEach((t) => t[0]());
    await p;
    out.unfinishedAnswerTimesOut = a.st.err === 'Рация не отвечает';
  }
  {
    const [e, a] = await open([rx(2, '@TTL1 secret')]);
    const RealDate = e.ctx.Date, start = Date.now();
    let shift = 2000;
    e.ctx.Date = class extends RealDate { constructor(...x) { super(...(x.length ? x : [start + shift])); } static now() { return start + shift; } };
    a.repaint();
    const hidden = rows(a).length === 0;
    shift = -60000;
    a.repaint();
    out.hiddenStaysHidden = hidden && rows(a).length === 0;
  }
  {
    const [e, a] = await open([]);
    a.send('one\ntwo\u0085three');
    await tick();
    out.lineBreaksAreReplaced = e.posts.some((p) => p.url === '/api/send' && p.body.msg === 'one two three');
  }

  process.stdout.write(JSON.stringify(out));
})();
"""

    def test_codec_qr_map_and_two_node_simulator(self):
        res = subprocess.run(["node", "-e", self.SCRIPT, str(APP / "js")], capture_output=True, text=True,
                             encoding="utf-8", timeout=120)
        self.assertEqual(res.returncode, 0, res.stderr)
        out = json.loads(res.stdout)
        self.assertEqual([k for k, v in out.items() if v is not True], [], out)

    def test_dom_ui_behaviours_in_node(self):
        res = subprocess.run(["node", "-e", self.DOM_SCRIPT, str(APP / "js")], capture_output=True, text=True,
                             encoding="utf-8", timeout=60)
        self.assertEqual(res.returncode, 0, res.stderr)
        out = json.loads(res.stdout)
        self.assertEqual([k for k, v in out.items() if v is not True], [], out)


if __name__ == "__main__":
    unittest.main()
