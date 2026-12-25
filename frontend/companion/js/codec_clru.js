'use strict';
// CL-RU: 1-byte Cyrillic wire codec + compact @GEO / @SK (sketch) text beacons.
// ASCII 0x00-0x7F as-is; 0x80-0xCA table below; 0xFF + one UTF-8 code point = escape.
(function (CL) {
  const TABLE = 'АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШЩЪЫЬЭЮЯабвгдежзийклмнопрстуфхцчшщъыьэюяЁё«»—–…№°±·';
  const BASE = 0x80;
  const ESC = 0xff;
  const idx = new Map();
  for (let i = 0; i < TABLE.length; i++) idx.set(TABLE[i], BASE + i);
  const te = new TextEncoder();
  const td = new TextDecoder();

  function encode(str) {
    const out = [];
    for (const ch of str) {
      const c = ch.codePointAt(0);
      if (c < 0x80) out.push(c);
      else if (idx.has(ch)) out.push(idx.get(ch));
      else { out.push(ESC); for (const b of te.encode(ch)) out.push(b); }
    }
    return Uint8Array.from(out);
  }

  function decode(bytes) {
    let s = '';
    for (let i = 0; i < bytes.length; i++) {
      const b = bytes[i];
      if (b < 0x80) s += String.fromCharCode(b);
      else if (b === ESC) {
        const lead = bytes[i + 1];
        const n = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : 2;
        s += td.decode(bytes.subarray(i + 1, i + 1 + n));
        i += n;
      } else if (b - BASE < TABLE.length) s += TABLE[b - BASE];
      else throw new Error('CL-RU: reserved byte 0x' + b.toString(16));
    }
    return s;
  }

  const utf8Len = (str) => te.encode(str).length;

  // Split text into parts that each fit `limit` UTF-8 bytes including the "(k/n) " prefix.
  function splitText(text, limit) {
    text = text.trim();
    if (utf8Len(text) <= limit) return [text];
    // A family or a flag is several characters that belong together.
    const whole = globalThis.Intl && Intl.Segmenter ? Array.from(new Intl.Segmenter('ru').segment(text), (x) => x.segment) : Array.from(text);
    const chars = whole.flatMap((g) => (utf8Len(g) > limit / 2 ? Array.from(g) : g));
    let n = Math.ceil(utf8Len(text) / (limit - 8));
    for (;;) {
      const parts = [];
      let cur = '';
      const room = () => limit - utf8Len('(' + (parts.length + 1) + '/' + n + ') ');
      for (const ch of chars) {
        if (utf8Len(cur + ch) > room()) {
          const sp = cur.lastIndexOf(' ');
          const cut = sp > cur.length * 0.6 ? sp : cur.length;
          parts.push(cur.slice(0, cut).trim());
          cur = cur.slice(cut).replace(/^ /, '');
        }
        cur += ch;
      }
      if (cur.trim()) parts.push(cur.trim());
      if (parts.length <= n) return parts.map((p, i) => '(' + (i + 1) + '/' + parts.length + ') ' + p);
      n = parts.length;
    }
  }

  const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';
  function b64(bytes) {
    let s = '';
    for (let i = 0; i < bytes.length; i += 3) {
      const v = (bytes[i] << 16) | ((bytes[i + 1] || 0) << 8) | (bytes[i + 2] || 0);
      const n = Math.min(4, Math.ceil(((bytes.length - i) * 8) / 6));
      for (let k = 0; k < n; k++) s += B64[(v >> (18 - 6 * k)) & 63];
    }
    return s;
  }
  function unb64(s) {
    const out = [];
    for (let i = 0; i < s.length; i += 4) {
      let v = 0;
      const n = Math.min(4, s.length - i);
      for (let k = 0; k < 4; k++) v = (v << 6) | (k < n ? B64.indexOf(s[i + k]) : 0);
      out.push(...[(v >> 16) & 255, (v >> 8) & 255, v & 255].slice(0, Math.floor((n * 6) / 8)));
    }
    return Uint8Array.from(out);
  }

  // @GEO: tag + base64url(int32 lat*1e5, int32 lon*1e5, uint16 acc m) = 18 bytes on air.
  function validCoord(lat, lon) {
    return typeof lat === 'number' && typeof lon === 'number' && Number.isFinite(lat) && Number.isFinite(lon) && Math.abs(lat) <= 90 && Math.abs(lon) <= 180;
  }
  function geoEncode(lat, lon, acc) {
    if (!validCoord(lat, lon)) return '';
    const dv = new DataView(new ArrayBuffer(10));
    dv.setInt32(0, Math.round(lat * 1e5));
    dv.setInt32(4, Math.round(lon * 1e5));
    dv.setUint16(8, Math.min(65535, Math.max(0, Math.round(acc || 0))));
    return '@GEO' + b64(new Uint8Array(dv.buffer));
  }
  function geoDecode(text) {
    const m = /@GEO([A-Za-z0-9_-]{14})/.exec(text);
    if (!m) return null;
    const bytes = unb64(m[1]);
    if (bytes.length < 10) return null;
    const dv = new DataView(bytes.buffer);
    const lat = dv.getInt32(0) / 1e5, lon = dv.getInt32(4) / 1e5, acc = dv.getUint16(8);
    return validCoord(lat, lon) ? { lat, lon, acc } : null;
  }

  // Ramer-Douglas-Peucker on [x,y] points.
  function rdp(pts, eps) {
    if (pts.length < 3) return pts.slice();
    const [ax, ay] = pts[0];
    const [bx, by] = pts[pts.length - 1];
    const len = Math.hypot(bx - ax, by - ay) || 1;
    let best = -1, bi = 0;
    for (let i = 1; i < pts.length - 1; i++) {
      const d = Math.abs((bx - ax) * (ay - pts[i][1]) - (ax - pts[i][0]) * (by - ay)) / len;
      if (d > best) { best = d; bi = i; }
    }
    if (best <= eps) return [pts[0], pts[pts.length - 1]];
    return rdp(pts.slice(0, bi + 1), eps).slice(0, -1).concat(rdp(pts.slice(bi), eps));
  }

  // @SK: strokes on a 256x256 canvas, 6-bit coords (4 px grid), '.' between strokes; <= max bytes.
  function sketchEncode(strokes, max) {
    max = max || 120;
    for (let eps = 1; eps < 200; eps *= 1.4) {
      const body = strokes
        .map((s) => rdp(s, eps).map(([x, y]) => B64[Math.max(0, Math.min(63, x >> 2))] + B64[Math.max(0, Math.min(63, y >> 2))]).join(''))
        .filter((s) => s.length >= 4)
        .join('.');
      if (!body) return null;
      if (body.length + 3 <= max) return '@SK' + body;
    }
    return null;
  }
  function sketchDecode(text) {
    if (!/^@SK[A-Za-z0-9_.-]+$/.test(text)) return null;
    return text.slice(3).split('.').map((s) => {
      const pts = [];
      for (let i = 0; i + 1 < s.length; i += 2) pts.push([B64.indexOf(s[i]) * 4 + 2, B64.indexOf(s[i + 1]) * 4 + 2]);
      return pts;
    });
  }

  CL.codec = { encode, decode, utf8Len, splitText, geoEncode, geoDecode, rdp, sketchEncode, sketchDecode, TABLE };
})(globalThis.CL = globalThis.CL || {});
