'use strict';
// Three transports with one contract: state() -> firmware /api/state JSON, post(path, form) -> {ok, code, text}.
(function (CL) {
  const FORM = { 'X-CyberLink': '1', 'Content-Type': 'application/x-www-form-urlencoded' };
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const withTimeout = (p, ms, msg) => Promise.race([p, sleep(ms).then(() => { throw new Error(msg); })]);
  // The limit covers the body too: headers alone do not mean that the answer will arrive.
  function request(url, opts, ms, read) {
    const stop = new AbortController();
    const all = fetch(url, Object.assign({ signal: stop.signal }, opts)).then(async (r) => [r, r.ok || read === 'text' ? await r[read]() : null]);
    return withTimeout(all, ms, 'Рация не отвечает').catch((e) => { stop.abort(); throw e; });
  }
  // Another firmware or a damaged answer must not stop the page or look like good news.
  function clean(s) {
    if (!s || typeof s !== 'object' || typeof s.vault !== 'string') throw new Error('Непонятный ответ рации');
    for (const k of ['sos', 'e2ee', 'waiting_sas', 'bat_present']) if (k in s) s[k] = s[k] === true;
    s.msgs = (Array.isArray(s.msgs) ? s.msgs : []).filter((m) => m && Number.isInteger(m.id) && typeof m.st === 'string' && typeof m.text === 'string');
    return s;
  }

  class HttpApTransport {
    constructor(base) { this.kind = 'http'; this.label = 'Wi-Fi рации'; this.base = base || ''; }
    async state() {
      const [r, s] = await request(this.base + '/api/state', { cache: 'no-store' }, 5000, 'json');
      if (!r.ok) throw new Error('Рация ответила ' + r.status);
      return clean(s);
    }
    async post(path, params) {
      try {
        const [r, text] = await request(this.base + path, { method: 'POST', headers: FORM, body: new URLSearchParams(params || {}) }, 6000, 'text');
        return { ok: r.ok, code: r.status, text };
      } catch (_) {
        return { ok: false, code: 0, text: 'Нет связи с рацией' };
      }
    }
    close() {}
  }

  // USB-C console bridge (only available in secure browser contexts with Web Serial).
  class WebSerialTransport {
    constructor() { this.kind = 'serial'; this.label = 'USB-C'; this.port = null; this.buf = ''; this.wait = null; this.chain = Promise.resolve(); }
    static unavailable() {
      if (!globalThis.isSecureContext) return 'Подключение по USB-C недоступно на обычной HTTP-странице рации.';
      if (!navigator.serial) return 'Этот браузер не поддерживает Web Serial.';
      return null;
    }
    async connect() {
      this.port = await navigator.serial.requestPort();
      await this.port.open({ baudRate: 115200 });
      this.writer = this.port.writable.getWriter();
      this.reader = this.port.readable.pipeThrough(new TextDecoderStream()).getReader();
      (async () => {
        for (;;) {
          const { value, done } = await this.reader.read();
          if (done) break;
          this.buf += value;
          let i;
          while ((i = this.buf.indexOf('\n')) >= 0) {
            const line = this.buf.slice(0, i).trim();
            this.buf = this.buf.slice(i + 1);
            if (line.startsWith('@re ') && this.wait) { this.wait(line.slice(4)); this.wait = null; }
          }
        }
      })();
    }
    call(line) {
      const run = async () => {
        const got = new Promise((r) => { this.wait = r; });
        await this.writer.write(new TextEncoder().encode(line + '\n'));
        return withTimeout(got, 3000, 'Прошивка не отвечает на команду @api по USB');
      };
      const p = this.chain.then(run, run);
      this.chain = p.catch(() => {});
      return p;
    }
    async state() {
      const t = await this.call('@api GET /api/state');
      return JSON.parse(t.replace(/^\d+\s*/, ''));
    }
    async post(path, params) {
      try {
        const t = await this.call('@api POST ' + path + ' ' + new URLSearchParams(params || {}));
        const code = parseInt(t, 10) || 0;
        return { ok: code >= 200 && code < 300, code, text: t.replace(/^\d+\s*/, '') };
      } catch (e) {
        return { ok: false, code: 0, text: e.message };
      }
    }
    close() { try { this.reader.cancel(); this.writer.releaseLock(); this.port.close(); } catch (_) {} }
  }

  // ---------------- Two-node air simulator (?sim=1) ----------------
  const ACK_TIMEOUT_MS = 4000;
  const MAX_ATTEMPTS = 3;
  const MAX_TEXT = 200;
  const MAX_SOS_TEXT = 96;
  const SOS_PERIOD_MS = 30000;
  const HOME = { lat: 43.40862, lon: 39.95504 };
  const DECOY = ['Мы у озера, всё спокойно', 'Понял, догоню через час', 'Возьми воды и фонарик'];

  function mulberry32(a) {
    return () => { a |= 0; a = (a + 0x6d2b79f5) | 0; let t = Math.imul(a ^ (a >>> 15), 1 | a); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  }
  const hex = (n, w) => n.toString(16).toUpperCase().padStart(w, '0');
  const distM = (a, b) => {
    const R = 6371000, r = Math.PI / 180;
    const x = (b.lon - a.lon) * r * Math.cos(((a.lat + b.lat) / 2) * r), y = (b.lat - a.lat) * r;
    return Math.hypot(x, y) * R;
  };

  class SimAir {
    constructor(seed) {
      this.rand = mulberry32(seed || 433175);
      this.t = 0;
      this.far = false;
      this.rangeTok = 0;
      this.sosPulse = 0;
      this.events = [];
      this.nodes = { 1: this.newNode(1, 2), 2: this.newNode(2, 1) };
      this.nodes[2].gps = { lat: HOME.lat + 0.0031, lon: HOME.lon + 0.0024, acc: 6 };
      this.timer = null;
    }
    newNode(id, peer) {
      return {
        id, peer, vault: 'Uninitialized', pin: '', duress: '', shredded: false, decoy: false, fails: 0,
        e2ee: false, session: false, sessionNo: 0, pairing: null, waitSas: false, sasOk: false, sas: '',
        msgs: [], nextId: 1, pending: null, seen: new Set(), seenSos: new Set(),
        ant: true, pod: true, range: 'near', rangeState: 'ok', rangeTok: 0, sf: 7,
        sos: false, sosSent: 0, sosText: 'SOS', sosNextAt: 0, lastRxAt: null,
        silent: false, relay: true, hopLimit: 10, bat_mv: 3990,
        ratchet: { epoch: 0, tx: 0, rx: 0, win: 0n }, frames: [], rssi: null, snr: null, bench: null, seq: 1,
        gps: { lat: HOME.lat, lon: HOME.lon, acc: 5 },
      };
    }
    start() {
      if (this.timer || typeof setInterval !== 'function') return;
      let last = Date.now();
      this.timer = setInterval(() => { const n = Date.now(); for (let dt = Math.min(n - last, 60000); dt > 0; dt -= 50) this.tick(Math.min(50, dt)); last = n; }, 50);
    }
    at(ms, fn) { this.events.push({ at: this.t + ms, fn }); }
    tick(dt) {
      this.t += dt;
      for (;;) {
        this.events.sort((a, b) => a.at - b.at);
        if (!this.events.length || this.events[0].at > this.t) break;
        this.events.shift().fn();
      }
      for (const n of Object.values(this.nodes)) {
        n.bat_mv = Math.max(3300, n.bat_mv - dt / 20000);
        if (n.pairing && this.t > n.pairing.until) { n.pairing = null; n.seq++; }
        if (n.sos && this.t >= n.sosNextAt) this.emitSos(n);
        this.benchStep(n);
      }
      const g = this.nodes[2].gps;
      if (!this.far) { g.lat += (this.rand() - 0.5) * 0.00002; g.lon += (this.rand() - 0.5) * 0.00002; }
    }
    // Behind mountain: -126.5 dBm / -9.5 dB fails on SF7 (near, -124/-7.5) and passes on SF9 (far, -129.5/-12.5).
    link(src, sf) {
      sf = sf || src.sf;
      const rssi = (this.far ? -126.5 : -74) + (this.rand() - 0.5) * 3;
      const snr = (this.far ? -9.5 : 8) + (this.rand() - 0.5) * 2;
      const margin = rssi - CL.lab.SENS[sf];
      const ok = margin >= 0 && snr >= CL.lab.SNR_MIN[sf] && (margin > 6 || this.rand() > 0.05);
      return { ok, rssi: Math.round(rssi), snr: Math.round(snr * 10) / 10 };
    }
    frame(n, bytes, kind) {
      let s = 'A5 ' + hex(bytes, 2) + ' ' + hex(kind || 0xe1, 2);
      for (let i = 0; i < 5; i++) s += ' ' + hex((this.rand() * 256) | 0, 2);
      n.frames.push(hex(Math.floor(this.t / 1000) % 10000, 4) + 's  ' + s + ' … (' + bytes + ' B)');
      if (n.frames.length > 14) n.frames.shift();
    }
    // One LoRa frame src -> peer; cb(dst, sample) only if decoded on matching SF (unless anySf for bench).
    tx(src, bytes, cb, sf, anySf, kind) {
      sf = sf || src.sf;
      const toa = CL.lab.toaMs(bytes, sf);
      this.frame(src, bytes, kind);
      const dst = this.nodes[src.peer];
      this.at(toa, () => {
        if (!src.ant || !src.pod || !dst.ant || !dst.pod) return;
        if (!anySf && dst.sf !== sf) return;
        const s = this.link(src, sf);
        if (!s.ok) return;
        dst.rssi = s.rssi; dst.snr = s.snr;
        cb(dst, s);
      });
      return toa;
    }
    pushMsg(n, m) {
      n.msgs.push(m);
      if (n.msgs.length > 32) n.msgs.shift();
      n.seq++;
    }
    // Open SOS beacon (0xE7): sent every 30 s on SF7 and SF9 in turn, no pairing, no ACK, never updates last_rx_s.
    emitSos(n) {
      n.sosNextAt = this.t + SOS_PERIOD_MS;
      if (!n.pod) return;
      n.sosSent++;
      const text = n.sosText;
      this.pushMsg(n, { id: n.nextId++, st: 'sos_tx', text });
      if (n.decoy || !n.ant) return;
      const pulse = ++this.sosPulse;
      const bytes = CL.codec.utf8Len(text) + 6;
      const deliver = (dst, s) => {
        if (dst.vault === 'Zeroized' || dst.seenSos.has(pulse)) return;
        dst.seenSos.add(pulse);
        this.pushMsg(dst, { id: dst.nextId++, st: 'sos', text, rssi: s.rssi, snr: s.snr });
      };
      const toa7 = this.tx(n, bytes, deliver, 7, false, 0xe7);
      this.at(toa7 + 40, () => { if (n.pod && n.ant) this.tx(n, bytes, deliver, 9, false, 0xe7); });
    }
    attempt(n, m) {
      if (!n.ant || !n.pod) { m.q = 'ant'; return; }
      delete m.q;
      const bytes = CL.codec.utf8Len(m.text) + CL.lab.E2EE_OVERHEAD;
      m.sentAt = this.t;
      n.ratchet.tx++;
      m.toa = Math.round(this.tx(n, bytes, (dst) => {
        if (!dst.e2ee || dst.decoy || dst.vault !== 'Armed') return;
        dst.lastRxAt = this.t;
        const key = n.id + ':' + m.id;
        if (!dst.seen.has(key)) {
          dst.seen.add(key);
          this.pushMsg(dst, { id: dst.nextId++, st: 'rx', text: m.text, rssi: dst.rssi, snr: dst.snr });
          dst.ratchet.rx++;
          dst.ratchet.win = ((dst.ratchet.win << 1n) | 1n) & 0xffffffffffffffffn;
          if (dst.ratchet.rx % 16 === 0) dst.ratchet.epoch++;
        }
        this.tx(dst, 4 + CL.lab.E2EE_OVERHEAD, (back, s) => {
          if (!back.e2ee || back.decoy) return;
          back.lastRxAt = this.t;
          if (back.pending !== m || m.st !== 'tx_wait') return;
          m.st = 'tx_ack'; m.rtt = Math.round(this.t - m.sentAt); m.rssi = s.rssi; m.snr = s.snr;
          back.pending = null; back.seq++;
        }, dst.sf, false, 0xe2);
      }, n.sf, false, 0xe1));
      const att = m.att;
      this.at(ACK_TIMEOUT_MS, () => {
        if (n.pending !== m || m.st !== 'tx_wait' || m.att !== att || m.q) return;
        if (m.att >= MAX_ATTEMPTS) { m.st = 'tx_fail'; n.pending = null; n.seq++; return; }
        m.att++;
        this.attempt(n, m);
      });
      n.seq++;
    }
    agreeRange(n, want) {
      const wantSf = want === 'far' ? 9 : 7;
      if (n.decoy) {
        n.rangeState = 'asking';
        this.at(250, () => { if (!n.decoy) return; n.range = want; n.sf = wantSf; n.rangeState = 'checking'; n.seq++; });
        this.at(600, () => { if (!n.decoy) return; n.rangeState = 'ok'; n.lastRxAt = this.t; n.seq++; });
        return;
      }
      const prevRange = n.range, prevSf = n.sf, tok = ++this.rangeTok;
      n.rangeTok = tok; n.rangeState = 'asking';
      this.tx(n, 8 + CL.lab.E2EE_OVERHEAD, (dst) => {
        if (!dst.e2ee || dst.decoy || dst.vault !== 'Armed') return;
        dst.lastRxAt = this.t;
        const peerPrevRange = dst.range, peerPrevSf = dst.sf;
        dst.rangeTok = tok;
        const ackToa = this.tx(dst, 6 + CL.lab.E2EE_OVERHEAD, (back) => {
          if (back.rangeTok !== tok || back.rangeState !== 'asking') return;
          back.lastRxAt = this.t;
          back.range = want; back.sf = wantSf; back.rangeState = 'checking'; back.seq++;
          this.at(120, () => {
            if (back.rangeTok !== tok || back.rangeState !== 'checking') return;
            this.tx(back, 6 + CL.lab.E2EE_OVERHEAD, (d2) => {
              if (d2.rangeTok !== tok) return;
              d2.lastRxAt = this.t; d2.rangeState = 'ok'; d2.seq++;
              this.tx(d2, 6 + CL.lab.E2EE_OVERHEAD, (b2) => {
                if (b2.rangeTok !== tok) return;
                b2.lastRxAt = this.t; b2.rangeState = 'ok'; b2.seq++;
              }, wantSf);
            }, wantSf);
          });
          this.at(2400, () => {
            if (back.rangeTok === tok && back.rangeState === 'checking') {
              back.range = prevRange; back.sf = prevSf; back.rangeState = 'failed'; back.seq++;
            }
          });
        }, prevSf);
        this.at(ackToa + 20, () => {
          if (dst.rangeTok !== tok) return;
          dst.range = want; dst.sf = wantSf; dst.rangeState = 'checking'; dst.seq++;
          this.at(2500, () => {
            if (dst.rangeTok === tok && dst.rangeState === 'checking') {
              dst.range = peerPrevRange; dst.sf = peerPrevSf; dst.rangeState = 'failed'; dst.seq++;
            }
          });
        });
      }, prevSf);
      this.at(2200, () => {
        if (n.rangeTok === tok && n.rangeState === 'asking') {
          n.range = prevRange; n.sf = prevSf; n.rangeState = 'failed'; n.seq++;
        }
      });
    }
    benchStep(n) {
      const b = n.bench;
      if (!b || !b.running || b.inflight) return;
      if (b.rows.length >= b.total) { b.running = false; b.elapsed = this.t - b.start; return; }
      const seq = b.rows.length + 1;
      const sent = this.t;
      const toa = CL.lab.toaMs(b.bytes, b.sf);
      b.inflight = true;
      let done = false;
      this.tx(n, b.bytes, (dst) => {
        this.tx(dst, 8, (_, s) => {
          if (done) return;
          done = true; b.inflight = false;
          b.rows.push([seq, 1, Math.round(this.t - sent), s.rssi, s.snr, toa]);
          b.elapsed = this.t - b.start;
        }, b.sf, true);
      }, b.sf, true);
      this.at(2 * toa + 600, () => {
        if (done) return;
        done = true; b.inflight = false;
        b.rows.push([seq, 0, NaN, NaN, NaN, toa]);
        b.elapsed = this.t - b.start;
      });
    }
    setAnt(id, on) {
      const n = this.nodes[id];
      n.ant = on; n.seq++;
      if (on && n.pending && n.pending.q) this.attempt(n, n.pending);
    }
    setFar(far) {
      this.far = far;
      this.nodes[2].gps = far ? { lat: 43.6431, lon: 40.2775, acc: 9 } : { lat: HOME.lat + 0.0031, lon: HOME.lon + 0.0024, acc: 6 };
      for (const n of Object.values(this.nodes)) n.seq++;
    }
    reboot(id) {
      const n = this.nodes[id];
      Object.assign(n, { msgs: [], pending: null, pairing: null, waitSas: false, sasOk: false, decoy: false, e2ee: false, sos: false, sosSent: 0, lastRxAt: null, rangeState: 'ok' });
      n.seq++;
      if (n.vault === 'Armed') n.vault = 'Locked';
      else if (n.vault === 'Zeroized') n.vault = 'Uninitialized';
    }
    fakeLink(n, text) {
      const toa = Math.round(CL.lab.toaMs(CL.codec.utf8Len(text) + CL.lab.E2EE_OVERHEAD, n.sf));
      return { toa, rtt: Math.round(2 * toa + 180 + this.rand() * 120), rssi: Math.round(-74 + (this.rand() - 0.5) * 6), snr: Math.round((8 + (this.rand() - 0.5) * 3) * 10) / 10 };
    }
    zeroize(n) {
      Object.assign(n, { vault: 'Zeroized', e2ee: false, session: false, sessionNo: 0, decoy: false, shredded: true, msgs: [], pending: null, waitSas: false, sasOk: false, pairing: null, sos: false, sosSent: 0, lastRxAt: null, rangeState: 'ok' });
      n.ratchet = { epoch: 0, tx: 0, rx: 0, win: 0n };
    }
    handle(id, path, p) {
      const n = this.nodes[id];
      const peer = this.nodes[n.peer];
      const R = (code, text) => { n.seq++; return { ok: code >= 200 && code < 300, code, text }; };
      const open = n.vault === 'Armed';
      const armed = open && !n.decoy;
      switch (path) {
        case '/api/provision': {
          if (n.vault !== 'Uninitialized' && n.vault !== 'Zeroized') return R(400, 'Ключи уже созданы: сначала удалите их');
          if (!/^\d{4}$/.test(p.pin1 || '') || !/^\d{4}$/.test(p.pin2 || '')) return R(400, 'PIN: ровно 4 цифры');
          if (p.pin1 === p.pin2) return R(400, 'PIN >= 4 цифр и не равны');
          Object.assign(n, { vault: 'Armed', pin: p.pin1, duress: p.pin2, shredded: false, fails: 0 });
          return R(200, 'Хранилище создано и кокон взведён');
        }
        case '/api/pin': {
          if (n.vault !== 'Locked') return R(403, 'Неверный PIN');
          if (/^\d{4}$/.test(p.pin || '') && p.pin === n.duress && n.duress) {
            Object.assign(n, { vault: 'Armed', decoy: true, shredded: true, fails: 0, session: false, sessionNo: 1, lastRxAt: this.t - 25000 });
            n.msgs = DECOY.map((text, i) => Object.assign({ id: n.nextId++, st: i % 2 ? 'tx_ack' : 'rx', text }, this.fakeLink(n, text)));
            return R(200, 'Хранилище открыто (ARMED)');
          }
          if (/^\d{4}$/.test(p.pin || '') && p.pin === n.pin && !n.shredded) {
            Object.assign(n, { vault: 'Armed', fails: 0, e2ee: n.session });
            return R(200, 'Хранилище открыто (ARMED)');
          }
          n.fails++;
          if (n.fails >= 5) { this.zeroize(n); return R(403, 'Превышен лимит PIN: ключи стёрты'); }
          return R(403, 'Неверный PIN (' + n.fails + '/5)');
        }
        case '/api/lock': {
          if (!open) return R(409, 'Блокировать нечего: ключи не созданы');
          Object.assign(n, { vault: 'Locked', e2ee: false, decoy: false, waitSas: false, sasOk: false, pairing: null });
          return R(200, 'Рация заблокирована');
        }
        case '/api/pair': {
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          if (!armed) return R(200, 'Спаривание 2.4 ГГц запущено');
          const mode = p.mode === 'radio' ? 'radio' : 'prox';
          n.pairing = { mode, until: this.t + 30000 };
          n.e2ee = false; n.waitSas = false; n.sasOk = false; n.lastRxAt = null;
          const reach = mode === 'prox' ? !this.far : this.link(n).ok && n.ant && peer.ant && n.sf === peer.sf;
          if (peer.pairing && peer.pairing.mode === mode && reach) {
            const sas = String(Math.floor(this.rand() * 1e6)).padStart(6, '0');
            for (const x of [n, peer]) Object.assign(x, { waitSas: true, sas, pairing: null, sasOk: false });
          }
          return R(200, mode === 'prox' ? 'Спаривание 2.4 ГГц запущено' : 'Спаривание 433 МГц запущено');
        }
        case '/api/sas': {
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          if (p.ok !== '1') {
            if (!n.waitSas && !n.sasOk && !n.pairing) return R(409, 'Нет активной сверки SAS');
            for (const x of [n, peer]) Object.assign(x, { waitSas: false, sasOk: false, pairing: null, sas: '' });
            return R(200, 'Спаривание отменено');
          }
          if (!n.waitSas) return R(409, 'Нет активной сверки SAS');
          n.waitSas = false;
          n.sasOk = true;
          if (peer.sasOk) {
            for (const x of [n, peer]) {
              Object.assign(x, { waitSas: false, sasOk: false, e2ee: true, session: true, sessionNo: (x.sessionNo || 0) + 1, lastRxAt: null });
              x.ratchet = { epoch: 1, tx: 0, rx: 0, win: 0n };
              x.seen = new Set();
              x.seq++;
            }
          }
          return R(200, 'SAS подтверждён');
        }
        case '/api/send': {
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          const text = p.msg || '';
          if (n.decoy) {
            this.pushMsg(n, Object.assign({ id: n.nextId++, st: 'tx_ack', text, att: 1 }, this.fakeLink(n, text)));
            return R(202, 'Отправлено');
          }
          if (!n.e2ee) return R(409, 'Нет E2EE сессии: сначала спарьте');
          if (n.pending) return R(409, 'Ждём ACK на прошлое сообщение');
          const len = CL.codec.utf8Len(text);
          if (!len || len > MAX_TEXT || /[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]/.test(text)) return R(409, 'Недопустимый UTF-8 или длина');
          const m = { id: n.nextId++, st: 'tx_wait', text, att: 1 };
          this.pushMsg(n, m);
          n.pending = m;
          this.attempt(n, m);
          return R(202, 'Передано в эфир #' + m.id);
        }
        case '/api/sos': {
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          if (p.active === '0') {
            n.sos = false;
            return R(200, 'Маяк SOS выключен');
          }
          if (p.active !== '1') return R(400, 'Нужно active=1 или active=0');
          const msg = p.msg === undefined ? '' : String(p.msg);
          if (CL.codec.utf8Len(msg) > MAX_SOS_TEXT || /[\x00-\x1f\x7f]/.test(msg)) return R(400, 'SOS: до 96 байт UTF-8 без управляющих знаков');
          if (!n.pod) return R(409, 'Радиомодуль не отвечает');
          if (n.sos) return R(409, 'Маяк уже включён');
          n.sos = true; n.sosSent = 0; n.sosText = msg.trim() || 'SOS';
          this.emitSos(n);
          return R(200, 'Открытый маяк SOS включён');
        }
        case '/api/radio': {
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          if (Object.keys(p).length === 1 && (p.relay === 'on' || p.relay === 'off')) {
            n.relay = p.relay === 'on'; n.seq++;
            return R(200, n.relay ? 'Рация пересылает чужие сообщения' : 'Рация не пересылает чужие сообщения');
          }
          if (Object.keys(p).length === 1 && p.hops !== undefined) {
            if (!(+p.hops >= 1 && +p.hops <= 15)) return R(409, 'Раций по пути: от 1 до 15');
            n.hopLimit = +p.hops; n.seq++;
            return R(200, 'Раций по пути: до ' + n.hopLimit);
          }
          if (Object.keys(p).some((k) => k !== 'range') || (p.range !== 'near' && p.range !== 'far')) return R(501, 'Прошивка этого узла не поддерживает действие');
          if (!n.pod) return R(409, 'Радиомодуль не отвечает');
          if (!n.e2ee && !n.decoy) return R(409, 'Нет защищённого канала со второй рацией');
          if (n.rangeState === 'asking' || n.rangeState === 'checking') return R(409, 'Согласование дальности уже идёт');
          if (p.range === n.range) { n.rangeState = 'ok'; return R(200, 'Дальность уже выбрана'); }
          this.agreeRange(n, p.range);
          return R(200, 'Запрос на переключение дальности отправлен');
        }
        case '/api/stealth':
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          n.silent = p.silent === '1';
          return R(200, n.silent ? 'Тихий режим включён' : 'Звук и вибро включены');
        case '/api/bench': {
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          if (!n.pod) return R(409, 'Radio Pod не отвечает');
          if (n.bench && n.bench.running) return R(409, 'Стенд уже идёт');
          const clamp = (v, lo, hi, d) => { const x = parseInt(v, 10); return Number.isFinite(x) ? Math.min(hi, Math.max(lo, x)) : d; };
          n.bench = { running: true, total: clamp(p.count, 1, 1000, 100), bytes: clamp(p.bytes, 1, 200, 32), sf: clamp(p.sf, 7, 12, 9), rows: [], start: this.t, elapsed: 0 };
          return R(202, 'Стенд запущен');
        }
        case '/api/haptic_test':
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          return R(200, 'Тестовый сигнал вибро/зуммера подан');
        case '/api/zeroize':
          if (!open) return R(403, 'Сначала разблокируйте PIN');
          if (p.confirm !== 'ZEROIZE') return R(400, 'Нужно confirm=ZEROIZE');
          this.zeroize(n);
          return R(202, 'Ключи уничтожаются, Wi-Fi будет выключен');
        default:
          return R(404, 'Нет такого маршрута');
      }
    }
    // Same key set in every vault state: DecoyMode must not be detectable from JSON shape or values.
    state(id) {
      const n = this.nodes[id];
      const open = n.vault === 'Armed';
      const e2ee = open && (n.e2ee || n.decoy);
      const pair = !open ? 0 : n.waitSas ? 3 : n.sasOk && !e2ee ? 4 : n.pairing ? 1 : e2ee ? 5 : 0;
      const r = n.ratchet;
      const tag = hex(((r.epoch * 2654435761) ^ (r.tx * 40503) ^ (n.id << 8)) & 0xffff, 4);
      const peer = this.nodes[n.peer];
      const d = distM(n.gps, peer.gps);
      const pct = Math.round(CL.lab.cellPct(n.bat_mv));
      const b = open ? n.bench : null;
      const lastRx = !open ? null : n.decoy ? Math.max(0, Math.floor((this.t - (n.lastRxAt || 0)) / 1000))
        : e2ee && n.lastRxAt !== null ? Math.max(0, Math.floor((this.t - n.lastRxAt) / 1000)) : null;
      const res = {
        seq: n.seq, node: n.id, peer: n.peer,
        vault: n.decoy ? 'Armed' : n.vault,
        e2ee,
        session: open ? (n.decoy ? 1 : n.sessionNo) : 0,
        pair,
        waiting_sas: open && n.waitSas, sas: open && n.waitSas ? n.sas : '',
        range: n.range, relay: n.relay, relayed: 0, hops: 0, hop_limit: n.hopLimit,
        pod: n.pod ? 'E22-400MBH-SC' : 'нет ответа', mtu: n.pod ? 200 : 0,
        tamper: 'Кокон в норме',
        bat_present: true, bat_pct: pct, bat_mv: Math.round(n.bat_mv), bat_chg: false, bat_low: pct < 15, bat_badge: pct + '%',
        msgs: open ? n.msgs.map((m) => ({ id: m.id, st: m.st, text: m.text, att: m.att || 0, toa: m.toa || 0, rtt: m.rtt || 0, rssi: m.rssi || 0, snr: m.snr || 0, q: m.q || '' })) : [],
        ant: n.ant, pod_ok: n.pod, sf: n.sf, silent: n.silent,
        rssi: n.rssi, snr: n.snr,
        gps: { lat: +n.gps.lat.toFixed(5), lon: +n.gps.lon.toFixed(5), acc: n.gps.acc },
        ratchet: { epoch: r.epoch, tx: r.tx, rx: r.rx, win: r.win.toString(16).padStart(16, '0'), tag },
        frames: open ? n.frames.slice() : [],
        bench: b ? { running: b.running, total: b.total, bytes: b.bytes, sf: b.sf, rows: b.rows.slice(), elapsed: b.elapsed } : null,
        ftm_m: !this.far && d < 50 ? Math.round(d) : null,
      };
      if (open) Object.assign(res, { sos: n.sos, sos_sent: n.sosSent, last_rx_s: lastRx, range_state: n.rangeState });
      return res;
    }
  }

  class DualNodeSimTransport {
    constructor(air, id) { this.kind = 'sim'; this.air = air; this.id = id; this.label = 'Симулятор · рация #' + id; air.start(); }
    async state() { return this.air.state(this.id); }
    async post(path, params) { await sleep(40); return this.air.handle(this.id, path, params || {}); }
    close() {}
  }

  CL.transports = { HttpApTransport, WebSerialTransport, DualNodeSimTransport, SimAir, distM };
})(globalThis.CL = globalThis.CL || {});
