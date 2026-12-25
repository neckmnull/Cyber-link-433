'use strict';
// Pairing media: SAS shapes/digits, a pure QR encoder (byte mode, ECC L, v1-5), WebAudio FSK + VCO.
(function (CL) {
  function fnv(str) {
    let h = 0x811c9dc5;
    for (const c of str) { h ^= c.codePointAt(0); h = Math.imul(h, 0x01000193) >>> 0; }
    return h;
  }
  const SHAPES = ['circle', 'triangle', 'diamond', 'square'];
  const TONES = ['--shape-1', '--shape-2', '--shape-3', '--shape-4', '--shape-5', '--shape-6'];

  // Deterministic from the SAS that both radios derived: same session -> same figures on both screens.
  function sasFigures(sas) {
    let h = fnv('CL433-SAS|' + sas);
    const pool = SHAPES.slice();
    const tones = TONES.slice();
    const out = [];
    while (pool.length) {
      const s = pool.splice(h % pool.length, 1)[0];
      h = Math.floor(h / 4) ^ fnv(s + h);
      const t = tones.splice(h % tones.length, 1)[0];
      h = Math.floor(h / 6) + 7;
      out.push({ shape: s, tone: t });
    }
    return out;
  }
  const sasPairs = (sas) => (sas || '').replace(/\D/g, '').padEnd(6, '0').slice(0, 6).match(/../g);

  // ---- QR (ISO/IEC 18004), byte mode, ECC level L, versions 1-5 (single RS block) ----
  const QR_EC = [0, 7, 10, 15, 20, 26];
  const QR_TOTAL = [0, 26, 44, 70, 100, 134];
  function gfMul(x, y) {
    let z = 0;
    for (let i = 7; i >= 0; i--) { z = (z << 1) ^ ((z >>> 7) * 0x11d); z ^= ((y >>> i) & 1) * x; }
    return z;
  }
  function rsDivisor(deg) {
    const r = new Array(deg).fill(0);
    r[deg - 1] = 1;
    let root = 1;
    for (let i = 0; i < deg; i++) {
      for (let j = 0; j < deg; j++) { r[j] = gfMul(r[j], root); if (j + 1 < deg) r[j] ^= r[j + 1]; }
      root = gfMul(root, 2);
    }
    return r;
  }
  function rsRemainder(data, div) {
    const r = div.map(() => 0);
    for (const b of data) {
      const f = b ^ r.shift();
      r.push(0);
      div.forEach((c, i) => { r[i] ^= gfMul(c, f); });
    }
    return r;
  }
  function qrEncode(text) {
    const bytes = Array.from(new TextEncoder().encode(text));
    let ver = 1;
    while (ver <= 5 && 4 + 8 + bytes.length * 8 > (QR_TOTAL[ver] - QR_EC[ver]) * 8) ver++;
    if (ver > 5) return null;
    const dataLen = QR_TOTAL[ver] - QR_EC[ver];
    const bits = [];
    const put = (v, n) => { for (let i = n - 1; i >= 0; i--) bits.push((v >>> i) & 1); };
    put(4, 4); put(bytes.length, 8); bytes.forEach((b) => put(b, 8));
    put(0, Math.min(4, dataLen * 8 - bits.length));
    while (bits.length % 8) bits.push(0);
    const data = [];
    for (let i = 0; i < bits.length; i += 8) data.push(parseInt(bits.slice(i, i + 8).join(''), 2));
    for (let p = 0; data.length < dataLen; p++) data.push(p % 2 ? 0x11 : 0xec);
    const code = data.concat(rsRemainder(data, rsDivisor(QR_EC[ver])));

    const size = ver * 4 + 17;
    const m = Array.from({ length: size }, () => new Array(size).fill(false));
    const fn = Array.from({ length: size }, () => new Array(size).fill(false));
    const set = (x, y, v) => { m[y][x] = v; fn[y][x] = true; };
    for (let i = 0; i < size; i++) { set(6, i, i % 2 === 0); set(i, 6, i % 2 === 0); }
    for (const [cx, cy] of [[3, 3], [size - 4, 3], [3, size - 4]]) {
      for (let dy = -4; dy <= 4; dy++) for (let dx = -4; dx <= 4; dx++) {
        const x = cx + dx, y = cy + dy, d = Math.max(Math.abs(dx), Math.abs(dy));
        if (x >= 0 && y >= 0 && x < size && y < size) set(x, y, d !== 2 && d !== 4);
      }
    }
    if (ver > 1) {
      const a = size - 7;
      for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) set(a + dx, a + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1);
    }
    // Format: ECC L (01) + mask 0, BCH(15,5) with 0x537, XOR 0x5412.
    const fd = (1 << 3) | 0;
    let rem = fd;
    for (let i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >>> 9) * 0x537);
    const fmt = ((fd << 10) | rem) ^ 0x5412;
    const fb = (i) => ((fmt >>> i) & 1) === 1;
    for (let i = 0; i <= 5; i++) set(8, i, fb(i));
    set(8, 7, fb(6)); set(8, 8, fb(7)); set(7, 8, fb(8));
    for (let i = 9; i < 15; i++) set(14 - i, 8, fb(i));
    for (let i = 0; i < 8; i++) set(size - 1 - i, 8, fb(i));
    for (let i = 8; i < 15; i++) set(8, size - 15 + i, fb(i));
    set(8, size - 8, true);
    // Zig-zag codeword placement, then mask 0 ((x + y) % 2 == 0).
    // shortcut: fixed mask 0 (always valid, not penalty-optimal); add penalty scoring if scanners struggle.
    let k = 0;
    for (let right = size - 1; right >= 1; right -= 2) {
      if (right === 6) right = 5;
      for (let v = 0; v < size; v++) {
        for (let j = 0; j < 2; j++) {
          const x = right - j;
          const y = ((right + 1) & 2) === 0 ? size - 1 - v : v;
          if (!fn[y][x] && k < code.length * 8) { m[y][x] = ((code[k >>> 3] >>> (7 - (k & 7))) & 1) === 1; k++; }
        }
      }
    }
    for (let y = 0; y < size; y++) for (let x = 0; x < size; x++) if (!fn[y][x] && (x + y) % 2 === 0) m[y][x] = !m[y][x];
    return m;
  }

  // ---- WebAudio ----
  let ac = null;
  const audio = () => {
    const A = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!A) return null;
    if (!ac) ac = new A();
    if (ac.state === 'suspended') ac.resume();
    return ac;
  };

  // Continuous VCO for fox-hunt / signal beeper; set(level 0..1) changes pitch and beep rate.
  function vco() {
    const a = audio();
    if (!a) return null;
    const osc = a.createOscillator(), g = a.createGain();
    osc.type = 'triangle';
    osc.connect(g); g.connect(a.destination);
    g.gain.value = 0;
    osc.start();
    let level = 0, on = true;
    const beat = () => {
      if (!on) return;
      const now = a.currentTime;
      osc.frequency.setValueAtTime(380 + level * 1400, now);
      g.gain.setValueAtTime(0.18, now);
      g.gain.setValueAtTime(0, now + 0.06);
      setTimeout(beat, 900 - level * 780);
    };
    beat();
    return { set(v) { level = Math.max(0, Math.min(1, v)); }, stop() { on = false; g.gain.value = 0; osc.stop(); } };
  }

  // Morse for vibro test; returns navigator.vibrate pattern (dot 120 ms).
  const MORSE = { 0: '-----', 1: '.----', 2: '..---', 3: '...--', 4: '....-', 5: '.....', 6: '-....', 7: '--...', 8: '---..', 9: '----.' };
  function morsePattern(digits) {
    const p = [];
    for (const d of String(digits)) {
      for (const s of MORSE[d] || '') p.push(s === '.' ? 120 : 360, 120);
      p[p.length - 1] = 360;
    }
    return p;
  }

  CL.pair = { fnv, sasFigures, sasPairs, qrEncode, vco, morsePattern };
})(globalThis.CL = globalThis.CL || {});
