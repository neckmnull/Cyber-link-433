'use strict';
// Cyber-Link 433 companion: two-radio encrypted messenger without internet.
// DOM is built only with createElement/createElementNS + textContent.
(function (CL) {
  const { codec, lab, pair } = CL;
  const MAP = CL.map;
  const NS = 'http://www.w3.org/2000/svg';
  const LIMIT = 160; // UTF-8 bytes per radio message part
  const BAT_HOURS = 0.46; // 1S2P 2x3000 mAh at ~130 mA average -> ~46 h at 100 %
  const WIDE = 860;
  const INSECURE_NOTE = 'Геопозиция и компас телефона недоступны: страница открыта с рации по обычному HTTP без https.';
  const canSecure = () => !!globalThis.isSecureContext;
  const canGeo = () => canSecure() && !!(navigator && navigator.geolocation);
  const canCompass = () => canSecure() && 'DeviceOrientationEvent' in globalThis;

  // ---------- DOM ----------
  function attrs(el, a, svg) {
    for (const k in a || {}) {
      const v = a[k];
      if (v === undefined || v === null || v === false) continue;
      if (k === 'class') svg ? el.setAttribute('class', v) : (el.className = v);
      else if (k === 'text') el.textContent = v;
      else if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
      else el.setAttribute(k, v === true ? '' : v);
    }
  }
  function kids(el, list) {
    for (const c of list.flat(9)) if (c !== null && c !== undefined && c !== false) el.append(c.nodeType ? c : document.createTextNode(String(c)));
    return el;
  }
  function h(tag, a, ...k) { const el = document.createElement(tag); attrs(el, a); return kids(el, k); }
  function s(tag, a, ...k) { const el = document.createElementNS(NS, tag); attrs(el, a, true); return kids(el, k); }
  const put = (el, ...k) => { el.replaceChildren(); return kids(el, k); };
  const txt = (el, v) => { v = String(v); if (el.textContent !== v) el.textContent = v; };
  const cls = (el, name, on) => el.classList.toggle(name, !!on);

  const IC = {
    radio: 'M8 3v5M6 8h12a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2v-9a2 2 0 0 1 2-2zM8 13h8M8 17h3',
    chat: 'M4 5h16v11H9l-5 4z',
    pin: 'M12 21s-7-6.2-7-11a7 7 0 0 1 14 0c0 4.8-7 11-7 11zM12 12.5a2.5 2.5 0 1 0 0-5 2.5 2.5 0 0 0 0 5z',
    sos: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM12 8a4 4 0 1 0 0 8 4 4 0 0 0 0-8zM5.6 5.6l3.6 3.6M14.8 14.8l3.6 3.6M18.4 5.6l-3.6 3.6M9.2 14.8l-3.6 3.6',
    check: 'M5 12.5l4.5 4.5L19 7.5',
    check2: 'M2 12.5l4.5 4.5L16 7.5M11 16l1 1 9.5-9.5',
    clock: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM12 7v5l3 2',
    alert: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM12 7.5v6M12 16.5v.01',
    x: 'M6 6l12 12M18 6L6 18',
    warn: 'M12 3l10 18H2zM12 10v5M12 18v.01',
    wifi: 'M2 9a15 15 0 0 1 20 0M5 12.5a10 10 0 0 1 14 0M8.5 16a5 5 0 0 1 7 0M12 19.5v.01',
    map: 'M3 6l6-3 6 3 6-3v15l-6 3-6-3-6 3zM9 3v15M15 6v15',
    lab: 'M3 3v18h18M7 15l4-5 3 3 5-7',
    shield: 'M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6zM9 12l2 2 4-4',
    chip: 'M7 7h10v10H7zM10 10h4v4h-4zM9 3v4M15 3v4M9 17v4M15 17v4M3 9h4M3 15h4M17 9h4M17 15h4',
    send: 'M4 12l16-8-6 16-3-7z',
    pen: 'M4 20l4-1 11-11-3-3L5 16zM14 6l3 3',
    lock: 'M6 11h12v10H6zM9 11V7a3 3 0 0 1 6 0v4',
    bat: 'M3 8h15v8H3zM20 11v2M7 10v4M11 10v4',
    retry: 'M4 12a8 8 0 0 1 14-5.3L20 9M20 4v5h-5M20 12a8 8 0 0 1-14 5.3L4 15M4 20v-5h5',
    plus: 'M12 5v14M5 12h14',
    minus: 'M5 12h14',
    upload: 'M12 16V4M7 9l5-5 5 5M4 20h16',
    download: 'M12 4v12M7 11l5 5 5-5M4 20h16',
    trash: 'M4 7h16M9 7V4h6v3M6 7l1 14h10l1-14',
    compass: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM15.5 8.5l-2 5-5 2 2-5z',
    audio: 'M4 9v6h4l5 4V5L8 9zM16 9a4 4 0 0 1 0 6M19 6a8 8 0 0 1 0 12',
    bell: 'M6 16v-5a6 6 0 0 1 12 0v5l2 2H4zM10 21h4',
    moon: 'M20 14A8 8 0 1 1 10 4a6 6 0 0 0 10 10z',
    menu: 'M4 6h16M4 12h16M4 18h16',
    back: 'M15 5l-7 7 7 7',
    next: 'M9 6l6 6-6 6',
    clip: 'M20 11.5l-8.2 8.2a5 5 0 0 1-7-7l8.5-8.5a3.3 3.3 0 0 1 4.7 4.7l-8.4 8.4a1.7 1.7 0 0 1-2.4-2.4l7.7-7.7',
    grid: 'M4 4h7v7H4zM13 4h7v7h-7zM4 13h7v7H4zM13 13h7v7h-7z',
    kbd: 'M3 6h18v12H3zM7 10h.01M11 10h.01M15 10h.01M7 14h10',
    timer: 'M12 9v4l2.5 1.5M9 2.5h6M12 5a8 8 0 1 0 0 16 8 8 0 0 0 0-16z',
    dots: 'M12 5v.01M12 12v.01M12 19v.01',
    search: 'M11 4a7 7 0 1 0 0 14 7 7 0 0 0 0-14zM20 20l-4-4',
    link: 'M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1',
  };
  const icon = (n) => s('svg', { class: 'i', viewBox: '0 0 24 24', 'aria-hidden': 'true' }, s('path', { d: IC[n] }));

  // ---------- prefs & client storage wipe ----------
  const store = {
    get: (k, d) => { try { return localStorage.getItem('cl.' + k) || d; } catch (_) { return d; } },
    set: (k, v) => { try { localStorage.setItem('cl.' + k, v); } catch (_) {} },
  };
  function clearSensitiveStorage() {
    try {
      for (const k of Object.keys(localStorage)) {
        if (k !== 'cl.mode' && k !== 'cl.theme') localStorage.removeItem(k);
      }
    } catch (_) {}
    try { sessionStorage.clear(); } catch (_) {}
    try {
      if (globalThis.indexedDB) {
        if (typeof indexedDB.databases === 'function') {
          indexedDB.databases().then((dbs) => (dbs || []).forEach((d) => d && d.name && indexedDB.deleteDatabase(d.name))).catch(() => {});
        }
        ['cl', 'cl433', 'cyberlink', 'stealthmesh'].forEach((n) => { try { indexedDB.deleteDatabase(n); } catch (_) {} });
      }
    } catch (_) {}
  }

  const THEMES = [['dark', 'Тёмная'], ['light', 'Светлая'], ['pnv', 'Ночная']];
  const P = { mode: store.get('mode', 'simple'), theme: { carbon: 'dark', alpine: 'light' }[store.get('theme')] || store.get('theme', 'dark') };
  if (!THEMES.some((t) => t[0] === P.theme)) P.theme = 'dark';
  const apps = [];
  function setPref(k, v) {
    P[k] = v;
    store.set(k, v);
    document.documentElement.dataset[k] = v;
    const meta = document.querySelector('meta[name=theme-color]');
    if (k === 'theme' && meta) meta.setAttribute('content', getComputedStyle(document.documentElement).getPropertyValue('--head').trim());
    apps.forEach((a) => a.repaint());
  }

  function toast(root, text) {
    root.querySelectorAll('.toast').forEach((t) => t.remove());
    const t = h('div', { class: 'toast', role: 'status', text });
    root.append(t);
    setTimeout(() => t.remove(), 3200);
  }
  function sheet(root, title, body, o) {
    o = o || {};
    const scrim = h('div', { class: 'scrim' });
    const close = () => { if (!box.isConnected) return; scrim.remove(); box.remove(); document.removeEventListener('keydown', esc); if (o.onClose) o.onClose(); };
    const esc = (e) => { if (e.key === 'Escape' && !o.sticky) close(); };
    const box = h('div', { class: 'sheet ' + (o.cls || ''), role: 'dialog', 'aria-modal': 'true', 'aria-label': title || 'Окно' },
      title ? h('div', { class: 'sh' }, h('h3', { text: title }), o.sticky ? null : h('button', { class: 'ib', 'aria-label': 'Закрыть', onclick: close }, icon('x'))) : null, body);
    if (!o.sticky) scrim.addEventListener('click', close);
    document.addEventListener('keydown', esc);
    root.append(scrim, box);
    const f = box.querySelector('input, textarea, .primary, button');
    if (f) f.focus();
    box.close = close;
    return close;
  }
  function seg(options, value, onPick, label) {
    const box = h('div', { class: 'seg', role: 'group', 'aria-label': label });
    const btns = options.map(([v, t]) => h('button', { type: 'button', onclick: () => { set(v); onPick(v); }, text: t }));
    function set(v) { btns.forEach((b, i) => b.setAttribute('aria-pressed', String(options[i][0] === v))); }
    kids(box, btns);
    set(value);
    box.set = set;
    return box;
  }
  function switchBtn(label, on, onToggle) {
    const b = h('button', { class: 'switch', role: 'switch', 'aria-checked': String(!!on), 'aria-label': label });
    b.addEventListener('click', (e) => { e.stopPropagation(); const v = b.getAttribute('aria-checked') !== 'true'; b.setAttribute('aria-checked', String(v)); onToggle(v); });
    b.set = (v) => b.setAttribute('aria-checked', String(!!v));
    return b;
  }
  function row(ic, title, sub, end, fn, k) {
    const subEl = h('small', { text: sub || '' });
    const el = h(fn ? 'button' : 'div', { class: 'row' + (k ? ' ' + k : ''), onclick: fn }, h('span', { class: 'ri' }, icon(ic)), h('span', { class: 'rt' }, h('b', { text: title }), subEl), end || (fn ? icon('next') : null));
    el.sub = (v) => txt(subEl, v);
    return el;
  }
  function kv(rows) {
    const el = h('div', { class: 'kv' });
    const vals = {};
    for (const [key, label] of rows) { vals[key] = h('b', { text: '—' }); kids(el, [h('span', { text: label }), vals[key]]); }
    el.set = (key, v) => txt(vals[key], v === null || v === undefined || v === '' ? '—' : v);
    return el;
  }
  function kpis(list) {
    const el = h('div', { class: 'kpis' });
    const vals = {};
    for (const [key, label] of list) { vals[key] = h('b', { text: '—' }); el.append(h('div', { class: 'kpi' }, h('span', { text: label }), vals[key])); }
    el.set = (key, v) => txt(vals[key], v);
    return el;
  }
  const empty = (ic, title, text, act) => h('div', { class: 'empty' }, h('span', { class: 'ei' }, icon(ic)), h('b', { text: title }), text ? h('p', { text }) : null, act || null);
  const fmt = (v, d, unit) => (v === null || v === undefined || !Number.isFinite(+v) ? '—' : (+v).toFixed(d || 0) + (unit ? ' ' + unit : ''));
  const sinceText = (ms) => { const sec = Math.max(0, Math.round(ms / 1000)); return sec < 60 ? sec + ' с назад' : Math.round(sec / 60) + ' мин назад'; };
  const distText = (m) => (m < 1000 ? Math.round(m / 10) * 10 + ' м' : (m / 1000).toFixed(m < 10000 ? 1 : 0) + ' км');
  const hhmm = (t) => new Date(t).toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' });
  const randomDigits = (n) => Array.from(crypto.getRandomValues(new Uint8Array(n)), (b) => b % 10).join('');
  const minus = (v) => String(v).replace('-', '−');

  // Firmware replies are technical; the ordinary mode never shows them raw.
  const minutes = () => Math.floor(Date.now() / 60000); // the radio has no clock
  const HUMAN = [
    [/Неверный PIN \((\d+)\/(\d+)\)/, (m) => 'Код не подошёл. Осталось попыток: ' + (m[2] - m[1])],
    [/лимит PIN/i, 'Слишком много попыток: рация стёрла ключи'],
    [/PIN.*4/i, 'Нужен код ровно из 4 цифр; код при принуждении должен отличаться от основного'],
    [/Ждём ACK/i, 'Рация ещё отправляет прошлое сообщение — это уйдёт следом'],
    [/спарьте|E2EE|защищённого канала/i, 'Рации ещё не связаны'],
    [/согласование дальности/i, 'Рации уже переключают дальность — подождите'],
    [/длина|недопустимый/i, 'Сообщение слишком длинное или содержит недопустимые символы'],
    [/разблокируйте/i, 'Сначала введите код-пароль'],
    [/не поддерживает/i, 'Эта рация пока так не умеет'],
    [/радиомодуль не отвечает/i, 'Радиоблок не отвечает'],
    [/Нет связи|не отвечает/i, 'Нет связи с рацией'],
  ];
  function human(t) {
    for (const [re, out] of HUMAN) { const m = re.exec(t || ''); if (m) return typeof out === 'function' ? out(m) : out; }
    return 'Не получилось. Попробуйте ещё раз';
  }

  const isSosMsg = (m) => m.st === 'sos' || m.st === 'sos_tx';
  const secretMsgs = (s0) => (s0 && s0.msgs ? s0.msgs.filter((m) => !isSosMsg(m)) : []);
  const chatMsgs = (s0, g) => secretMsgs(s0).filter((m) => !!m.g === !!g); // the group and the pair are two talks
  const rxSosMsgs = (s0) => (s0 && s0.msgs ? s0.msgs.filter((m) => m.st === 'sos') : []);

  // Message text conventions: "@TTL<s> " window-hide prefix, @GEO beacon, @SK sketch.
  function parseMsg(text) {
    let ttl = 0, t = text || '';
    const mt = /^@TTL(\d{1,4}) /.exec(t);
    if (mt) { ttl = +mt[1]; t = t.slice(mt[0].length); }
    return { ttl, text: t, geo: codec.geoDecode(t), sk: codec.sketchDecode(t), label: t.replace(/@GEO[A-Za-z0-9_-]{14}/, '').trim() };
  }
  function preview(text) {
    const p = parseMsg(text);
    return p.sk ? 'Рисунок' : p.geo ? 'Геопозиция' + (p.label ? ': ' + p.label : '') : p.ttl ? 'Скрываемое сообщение' : p.text;
  }
  function sketchSvg(strokes) {
    return s('svg', { viewBox: '0 0 256 256', class: 'sk', role: 'img', 'aria-label': 'Рисунок' },
      strokes.map((p) => s('polyline', { points: p.map((q) => q.join(',')).join(' ') })));
  }
  function deviceSvg() {
    return s('svg', { class: 'device', viewBox: '0 -24 200 264', role: 'img', 'aria-label': 'Отсек радиоблока снизу рации' },
      s('g', null,
        s('path', { d: 'M150 50V8' }),
        s('rect', { x: 40, y: 50, width: 120, height: 170, rx: 18 }),
        s('rect', { x: 58, y: 70, width: 84, height: 54, rx: 6 }),
        s('circle', { cx: 100, cy: 160, r: 18 }),
        s('path', { d: 'M100 148v6' }),
        s('rect', { x: 68, y: 38, width: 22, height: 12, rx: 3 }),
        s('path', { d: 'M79 38l-9-14' }),
        s('rect', { x: 56, y: 190, width: 88, height: 20, rx: 4, class: 'hl' }),
        s('path', { class: 'arrow', d: 'M100 238v-18M92 228l8-8 8 8' })));
  }
  function identicon(code) {
    const g = s('svg', { class: 'idc', viewBox: '0 0 6 6', role: 'img', 'aria-label': 'Узор ключа', 'shape-rendering': 'crispEdges' });
    for (let y = 0; y < 6; y++) {
      let x = pair.fnv('CL433-KEY|' + code + '|' + y);
      for (let c = 0; c < 6; c++, x >>>= 2) g.append(s('rect', { x: c, y, width: 1, height: 1, class: 'c' + (x & 3) }));
    }
    return g;
  }
  const initials = (n) => (n.replace(/[^\p{L}\d ]/gu, '').split(/\s+/).filter(Boolean).map((w) => w[0]).join('').slice(0, 2) || '#').toUpperCase();
  // As in a phone book: the name given here, else the nick that the friend has set.
  const nickOf = (s0) => (s0.friend && s0.friend.nick) || '';
  const nameOf = (s0) => store.get('name.' + (s0.peer_fp || ''), '') || nickOf(s0) || 'Собеседник';
  const numberText = (no) => (no ? String(no).padStart(4, '0') : '');
  const knowsNicks = (s0) => typeof s0.nick === 'string'; // an older radio does not
  const avatar = (s0, big) => h('span', { class: 'av t' + (s0.peer % 4) + (big ? ' big' : ''), 'aria-hidden': 'true', text: initials(nameOf(s0)) });

  // ---------- geolocation & compass (only in secure contexts, or simulator) ----------
  const sensors = { pos: null, posErr: null, heading: null, watching: false };
  function watchPos() {
    if (!canSecure()) { sensors.posErr = 'insecure'; return; }
    if (sensors.watching || !navigator.geolocation) { if (!navigator.geolocation) sensors.posErr = 'none'; return; }
    sensors.watching = true;
    navigator.geolocation.watchPosition(
      (p) => {
        const c = { lat: p.coords.latitude, lon: p.coords.longitude, acc: p.coords.accuracy };
        if (MAP.validLL(c)) { sensors.pos = c; sensors.posErr = null; }
      },
      (e) => { sensors.posErr = e.code === 1 ? 'denied' : 'unavailable'; },
      { enableHighAccuracy: true, maximumAge: 5000, timeout: 15000 });
  }
  function onOrient(e) {
    const hd = e.webkitCompassHeading !== undefined ? e.webkitCompassHeading : e.absolute && e.alpha !== null ? 360 - e.alpha : null;
    if (hd !== null && Number.isFinite(hd)) sensors.heading = hd;
  }
  async function enableCompass() {
    if (!canCompass()) return false;
    const D = globalThis.DeviceOrientationEvent;
    if (D && typeof D.requestPermission === 'function') {
      try { if ((await D.requestPermission()) !== 'granted') return false; } catch (_) { return false; }
    }
    addEventListener('deviceorientationabsolute', onOrient);
    addEventListener('deviceorientation', onOrient);
    return true;
  }
  const myPos = () => (MAP.validLL(sensors.pos) ? sensors.pos : null);
  function loadMarks() {
    try { return JSON.parse(store.get('marks', '[]')).filter(MAP.validLL); } catch (_) { return []; }
  }
  const marks = loadMarks();

  // ================= App instance =================
  function createApp(tp) {
    const st = {
      s: null, err: null, errCount: 0, zeroized: false, wipedGate: false, lastVault: '', lastSession: 0, hadE2ee: false,
      outbox: [], k: 0, draft: '', emcon: false, ttl: 0, seenAt: new Map(), prev: new Map(), retried: new Set(), win: [], sosWin: [], past: [], first: 0, keys: 0, gone: new Set(),
      tab: 'chats', chat: null, pane: null, kbd: false, q: '', folder: 'all', read: null, sas: '', pairing: null,
      sosTarget: null, swap: 0, trail: [], tracks: [], dead: null,
      hooks: new Set(), wipeHooks: new Set(),
    };
    const root = h('section', { class: 'app', 'aria-label': 'Чат рации' });
    let timer = 0, epoch = 0, wipes = 0;

    function wipe() {
      epoch++; wipes++;
      st.win = []; st.sosWin = []; st.past = []; st.first = 0; st.gone.clear();
      st.outbox.length = 0; st.draft = ''; st.seenAt.clear(); st.prev.clear(); st.retried.clear();
      st.read = st.readG = null; st.groupSig = undefined; st.sas = ''; st.pairing = null; st.sosTarget = null; st.swap = 0;
      st.trail.length = 0; st.tracks.length = 0;
      st.dead = null; st.chat = null; st.pane = null; st.tab = 'chats'; st.q = '';
      marks.length = 0;
      sensors.pos = null;
      if (st.s) { st.s.msgs = []; st.s.sas = ''; st.s.peer_fp = ''; if (st.s.group) st.s.group = null; if (st.s.invite) st.s.invite = ''; }
      clearSensitiveStorage();
      root.querySelectorAll('.sheet').forEach((el) => el.close && el.close());
      st.wipeHooks.forEach((fn) => fn());
    }

    const app = {
      root, st, repaint: paint, post, send, pump, wipe, refresh: () => refresh(),
      toast: (t) => toast(root, t), say: (t) => toast(root, P.mode === 'simple' ? human(t) : t), sheet: (t, b, o) => sheet(root, t, b, o),
      wide: () => root.clientWidth >= WIDE,
    };

    function enterGate(vault, zero) {
      wipe();
      st.zeroized = !!zero; st.wipedGate = !zero; st.err = null; st.errCount = 0;
      st.s = { name: (st.s && st.s.name) || '', node: (st.s && st.s.node) || 1, peer: (st.s && st.s.peer) || 2, vault, e2ee: false, msgs: [] };
      st.lastVault = vault; st.hadE2ee = false; st.lastSession = 0;
      paint();
    }

    async function post(path, params) {
      const r = await tp.post(path, params);
      epoch++; // a snapshot asked for before this answer may be older than the command
      if (path === '/api/zeroize' && (r.code === 202 || r.ok)) { enterGate('Zeroized', true); return r; }
      if (path === '/api/pin' && r.ok) wipe(); // it may have been the duress PIN
      if ((path === '/api/lock' && r.ok) || (r.code === 403 && path !== '/api/pin' && path !== '/api/provision')) { enterGate('Locked', false); return r; }
      setTimeout(refresh, 60);
      return r;
    }

    function send(text, o) {
      text = (text || '').replace(/[\x00-\x1f\x7f-\x9f]+/g, ' ').trim(); // the firmware refuses line breaks
      if (!text) return;
      const parts = codec.splitText(text, LIMIT);
      const items = parts.map((p) => ({ k: ++st.k, g: st.chat === 'g', text: (st.ttl && !(o && o.noTtl) ? '@TTL' + st.ttl + ' ' : '') + p, hold: st.emcon && !(o && o.urgent), t0: Date.now() }));
      if (o && o.urgent) st.outbox.unshift(...items); else st.outbox.push(...items);
      paint();
      pump();
    }
    let pumping = false;
    async function pump() {
      const s0 = st.s;
      if (pumping || !s0) return;
      const item = st.outbox.find((o) => !o.hold && !o.error && (o.g ? s0.group : s0.e2ee));
      if (!item || s0.msgs.some((m) => m.st === 'tx_wait')) return;
      pumping = true;
      const at = wipes;
      const r = await tp.post('/api/send', Object.assign({ msg: item.text }, item.g ? { group: 1 } : null));
      pumping = false;
      epoch++;
      if (at !== wipes) return; // that conversation is gone, and so is its queue
      if (r.code === 403) { enterGate('Locked', false); return; }
      if (r.ok) st.outbox = st.outbox.filter((o) => o !== item);
      else if (!/Ждём ACK/i.test(r.text)) { item.error = r.text; app.say(r.text); }
      refresh();
    }
    async function refresh() {
      clearTimeout(timer);
      const at = epoch;
      try {
        const next = await tp.state();
        if (at !== epoch) { // locked, erased or sent meanwhile: ask again
          clearTimeout(timer);
          timer = setTimeout(refresh, 60);
          return;
        }
        if (st.zeroized && next.vault !== 'Zeroized') st.zeroized = false;
        if (next.vault === 'Zeroized') {
          if (st.lastVault !== 'Zeroized') wipe();
          st.zeroized = true;
        } else if (next.vault !== 'Armed') {
          if (st.lastVault === 'Armed' || !st.wipedGate) { wipe(); st.wipedGate = true; }
        } else {
          st.wipedGate = false;
          // New keys for the same radio are no reason to forget the queue and the unfinished text.
          const other = st.s && (next.peer_fp !== st.s.peer_fp || (st.s.msgs.length && !next.msgs.length));
          if ((st.hadE2ee && !next.e2ee) || (st.lastSession && next.session && next.session !== st.lastSession && other)) wipe();
        }
        st.lastVault = next.vault;
        st.lastSession = next.session || 0;
        st.hadE2ee = !!next.e2ee;
        const gs = next.group ? next.group.name + '|' + next.group.me : '';
        if (st.groupSig && gs !== st.groupSig) st.outbox.forEach((o) => { if (o.g) o.error = 'Это уже другая группа'; }); // not for the new one
        st.groupSig = gs;
        tie(next);
        st.s = next; st.err = null; st.errCount = 0;
      } catch (e) {
        if (at !== epoch) return refresh();
        if (st.zeroized) {
          st.s = { vault: 'Zeroized', e2ee: false, msgs: [] };
          st.err = null;
        } else {
          st.err = e.message || 'Нет связи';
          st.errCount++;
          if (st.errCount === 1) st.lostAt = Date.now();
          if (st.errCount >= 3 && Date.now() - st.lostAt >= 120000 && st.s) { // a phone that went round the corner comes back
            wipe();
            st.s = null; st.lastVault = ''; st.hadE2ee = false; st.lastSession = 0;
          }
        }
      }
      clearTimeout(timer);
      timer = setTimeout(refresh, 1200);
      paint();
      pump();
    }
    // Numbers repeat between the two radios and start again after a reboot. The radio's list only grows
    // at the end and loses entries at the start, so a message is recognized by its place, not its number.
    // Open SOS signals are lost first, also from the middle: they are a list of their own.
    function tie(s0) {
      const what = (m) => [m.id, m.st.startsWith('tx') ? 'tx' : m.st, m.text].join();
      const lost = (win, msgs) => {
        let n = 0;
        while (!win.slice(n).every((w, i) => msgs[i] && what(w) === what(msgs[i]))) n++;
        msgs.forEach((m, i) => { m.key = win[n + i] ? win[n + i].key : ++st.keys; });
        return n;
      };
      const sos = s0.msgs.filter(isSosMsg), msgs = secretMsgs(s0), n = lost(st.win, msgs);
      lost(st.sosWin, sos);
      if (n < st.win.length) st.past.push(...st.win.slice(0, n));
      else { st.past = []; st.first = s0.older || 0; } // what came in between is on the card
      st.win = msgs; st.sosWin = sos;
    }
    app.older = async () => {
      const at = wipes, first = st.first, r = await app.post('/api/history', { before: first });
      if (at !== wipes || first !== st.first) return;
      if (!r.ok) { app.toast(r.text); return; }
      const page = JSON.parse(r.text);
      st.past.unshift(...page.msgs.map((m) => Object.assign(m, { key: -(++st.keys) })));
      st.first = page.first;
      paint();
    };
    function track(s0) {
      if (!s0.msgs) return;
      const now = Date.now();
      for (const m of s0.msgs) {
        if (!st.seenAt.has(m.key)) st.seenAt.set(m.key, now);
        const was = st.prev.get(m.key);
        if (was && was !== m.st && m.st === 'tx_ack') m.fresh = true;
        st.prev.set(m.key, m.st);
      }
      if (s0.waiting_sas && s0.sas) st.sas = s0.sas;
      const me = myPos();
      if (me && Number.isFinite(s0.rssi)) {
        const prev = st.trail[st.trail.length - 1];
        if (!prev || MAP.dist(prev, me) > 5 || now - prev.t > 10000) { st.trail.push({ lat: me.lat, lon: me.lon, rssi: s0.rssi, t: now }); if (st.trail.length > 500) st.trail.shift(); }
      }
    }
    // Known peer coordinates come strictly from authenticated 'rx' messages, never from open 'sos'.
    app.peerGeo = () => {
      if (!st.s || !st.s.msgs) return null;
      for (let i = st.s.msgs.length - 1; i >= 0; i--) {
        const m = st.s.msgs[i];
        const g = m.st === 'rx' && !m.old && codec.geoDecode(m.text);
        if (g) return Object.assign(g, { at: st.seenAt.get(m.key) || Date.now() });
      }
      return null;
    };
    app.resend = (m) => {
      st.retried.add(m.key);
      st.outbox.unshift({ k: ++st.k, g: !!m.g, text: m.text, hold: false, t0: Date.now() });
      paint();
      pump();
    };

    app.openChat = (id) => { st.chat = id; if (!app.wide()) st.pane = null; paint(); dlg.focus(); };
    app.closeChat = () => { st.chat = null; paint(); };
    app.panel = (key) => { st.pane = key; if (!app.wide() && (key === 'find' || key === 'radio')) st.tab = key; paint(); };
    app.tabTo = (t) => { st.tab = t; st.pane = t === 'chats' ? null : t; paint(); };
    app.paneBack = () => { st.pane = /^tool:/.test(st.pane) ? 'radio' : !app.wide() && st.tab !== 'chats' ? st.tab : null; paint(); };

    const list = chatList(app), dlg = dialog(app), pane = paneHost(app), tabs = tabBar(app), gate = gateView(app), keyW = keyWatch(app);
    kids(root, [list.el, dlg.el, pane.el, tabs.el, gate.el]);
    if (typeof ResizeObserver === 'function') new ResizeObserver(() => layout()).observe(root);

    function layout() {
      const w = app.wide(), s0 = st.s;
      cls(root, 'wide', w);
      if (s0 && !(st.chat === 'g' ? s0.group : s0.e2ee)) st.chat = null;
      else if (w && !st.chat && s0 && s0.e2ee) st.chat = s0.peer;
      if (P.mode === 'simple' && /^tool:/.test(st.pane || '')) st.pane = 'radio';
      const v = w ? 'wide' : st.pane ? 'pane' : st.chat ? 'dialog' : 'list';
      root.dataset.v = v;
      root.dataset.pane = st.pane ? (/^tool:/.test(st.pane) ? 'tool' : 'on') : '';
      cls(tabs.el, 'hidden', w || v === 'dialog' || st.pane === 'info');
      return v;
    }
    function paint() {
      const s0 = st.s;
      root.classList.toggle('pro', P.mode === 'pro');
      if (s0 && s0.vault === 'Armed') track(s0);
      st.hooks.forEach((f) => f());
      gate.update(s0);
      const v = layout();
      if (s0 && s0.vault === 'Armed' && st.read === null) st.read = st.readG = Math.max(0, ...secretMsgs(s0).filter((m) => m.st === 'rx').map((m) => m.key));
      list.update(s0);
      if (!s0 || s0.vault !== 'Armed') return;
      if (st.chat && (v === 'wide' || v === 'dialog') && !document.hidden) {
        const read = st.chat === 'g' ? 'readG' : 'read';
        for (const m of chatMsgs(s0, st.chat === 'g')) if (m.st === 'rx' && m.key > st[read]) st[read] = m.key;
      }
      keyW.update(s0);
      dlg.update(s0);
      if (st.pane) pane.update(s0);
      tabs.update(s0);
    }

    apps.push(app);
    refresh();
    return app;
  }

  // ================= SIMPLE views =================
  const PHRASES = ['Я в порядке', 'Где вы?', 'Жду на месте', 'Иду к вам', 'Нужна помощь'];
  const unread = (app, s0, g) => chatMsgs(s0, g).filter((m) => m.st === 'rx' && m.key > ((g ? app.st.readG : app.st.read) || 0)).length;
  const queued = (app, s0) => app.st.outbox.length + secretMsgs(s0).filter((m) => m.st === 'tx_wait').length;

  function linkStatus(s0) {
    const rx = s0.last_rx_s;
    if (rx === null || rx === undefined || !Number.isFinite(rx) || rx < 0) return ['', 'ещё не слышали'];
    if (rx < 120) return ['ok', 'на связи'];
    return ['warn', 'слышали ' + Math.max(2, Math.floor(rx / 60)) + ' мин назад'];
  }

  function rangeStateText(s0) {
    const rs = s0.range_state;
    if (rs === 'asking') return 'Договариваемся со второй рацией…';
    if (rs === 'checking') return 'Проверяем связь на новой дальности…';
    if (rs === 'failed') return 'Переключение не удалось — осталась прежняя дальность';
    return s0.range === 'far' ? 'Повышенная дальность (обе рации)' : 'Обычная дальность, быстрее доставка';
  }

  // How the last packet came and what this radio does for the others.
  function relayText(s0) {
    const way = !s0.last_rx_s && s0.last_rx_s !== 0 ? '' : s0.hops ? 'Последний пакет пришёл через ' + s0.hops + (s0.hops === 1 ? ' рацию. ' : ' рации. ') : 'Последний пакет пришёл напрямую. ';
    return way + (s0.relay ? 'Переслано чужих пакетов: ' + s0.relayed : 'Чужие пакеты не пересылаются');
  }

  function confirmSosNav(app, g) {
    let close;
    close = app.sheet('Непроверенный сигнал SOS', h('div', { class: 'stack' },
      h('p', { text: 'Этот сигнал пришёл открытым текстом без проверки ключа: его мог отправить кто угодно, в том числе как ложную приманку.' }),
      h('p', { class: 'dim', text: 'Позиция вашего собеседника из секретного чата не изменится.' }),
      h('div', { class: 'btns' },
        h('button', { class: 'flat', onclick: () => close() }, 'Отмена'),
        h('button', { class: 'danger', onclick: () => {
          close();
          app.st.sosTarget = { lat: g.lat, lon: g.lon, acc: g.acc, at: Date.now() };
          app.panel('find');
        } }, icon('compass'), 'Вести на сигнал SOS'))), { cls: 'modal' });
  }

  function openSosSignalsSheet(app) {
    const s0 = app.st.s;
    const list = s0 && s0.msgs ? s0.msgs.filter(isSosMsg).slice().reverse() : [];
    const cards = list.map((m) => {
      const p = parseMsg(m.text);
      const own = m.st === 'sos_tx';
      return h('div', { class: 'card' },
        h('b', { text: own ? 'Ваш открытый маяк SOS' : 'Принят открытый сигнал SOS (не проверен)' }),
        h('p', { text: p.label || p.text || 'SOS' }),
        p.geo ? h('p', { class: 'mono dim', text: p.geo.lat.toFixed(5) + ', ' + p.geo.lon.toFixed(5) }) : null,
        h('p', { class: 'dim', text: own ? 'Отправлено в открытый эфир · подтверждения доставки нет' : 'Отправитель не подтверждён ключом' }),
        !own && p.geo ? h('button', { class: 'flat', onclick: () => confirmSosNav(app, p.geo) }, icon('compass'), 'Направление на сигнал…') : null);
    });
    app.sheet('Открытые сигналы SOS', h('div', { class: 'stack' },
      h('p', { class: 'dim', text: 'Открытый канал читают все рации поблизости без спаривания. Такие сигналы отделены от секретного чата и никем не подтверждаются.' }),
      cards.length ? cards : empty('sos', 'Открытых сигналов пока нет', null)));
  }

  function chatList(app) {
    const st = app.st;
    const q = h('input', { class: 'search', type: 'search', placeholder: 'Поиск', 'aria-label': 'Поиск по чатам', autocomplete: 'off' });
    q.addEventListener('input', () => { st.q = q.value.trim().toLowerCase(); app.repaint(); });
    st.wipeHooks.add(() => { q.value = ''; });
    const folders = [['all', 'Все'], ['q', 'В очереди']];
    const fb = folders.map(([id, t]) => h('button', { role: 'tab', onclick: () => { st.folder = id; app.repaint(); } }, t, h('span', { class: 'cnt' })));
    const sosBarTxt = h('span');
    const sosBar = h('button', { class: 'bar crit hidden', onclick: () => stopSos(app) }, icon('sos'), sosBarTxt, h('em', { text: 'Выключить' }));
    const sosRowTitle = h('b', { text: 'Открытый сигнал SOS · не проверен' }), sosRowPv = h('span', { class: 'pv' }), sosRowCnt = h('span', { class: 'badge' });
    const sosBtn = h('button', { class: 'chat sos-row hidden', onclick: () => openSosSignalsSheet(app) },
      h('span', { class: 'av', 'aria-hidden': 'true' }, icon('sos')),
      h('span', { class: 'cm' }, h('span', { class: 'l1' }, sosRowTitle), h('span', { class: 'l2' }, sosRowPv, sosRowCnt)));
    const rows = h('div', { class: 'chats', role: 'list' });
    const mainSlot = h('div');
    const gr = groupRow(app), pe = peopleRow(app);
    kids(rows, [sosBtn, pe.el, mainSlot, gr.el]);
    const dot = h('i', { class: 'dot' }), rtx = h('span');
    const radio = h('button', { class: 'radio-row', onclick: () => app.panel('radio') }, icon('radio'), dot, rtx);
    const el = h('aside', { class: 'side', 'aria-label': 'Чаты' },
      h('header', { class: 'lh' }, h('button', { class: 'ib', 'aria-label': 'Меню рации', onclick: () => app.panel('radio') }, icon('menu')), q),
      h('div', { class: 'folders', role: 'tablist', 'aria-label': 'Папки' }, fb), sosBar, rows, radio);
    const r = { av: h('span'), name: h('b'), time: h('time'), tick: h('span', { class: 'tk' }), pv: h('span', { class: 'pv' }), badge: h('span', { class: 'badge' }) };
    r.el = h('button', { class: 'chat', role: 'listitem', onclick: () => app.openChat(st.s.peer) }, r.av, h('span', { class: 'cm' }, h('span', { class: 'l1' }, r.name, r.tick, r.time), h('span', { class: 'l2' }, r.pv, r.badge)));
    const pc = pairCard(app);
    let sig = '';
    return {
      el,
      update(s0) {
        fb.forEach((b, i) => b.setAttribute('aria-selected', String(st.folder === folders[i][0])));
        if (!s0) {
          cls(sosBar, 'hidden', true);
          cls(sosBtn, 'hidden', true);
          cls(gr.el, 'hidden', true);
          cls(pe.el, 'hidden', true);
          txt(rtx, st.err ? 'Нет связи с рацией' : 'Соединение…');
          dot.className = 'dot ' + (st.err ? 'bad' : 'warn');
          if (sig !== 'load') { sig = 'load'; put(mainSlot, [1, 2].map(() => h('div', { class: 'chat skel', 'aria-hidden': 'true' }, h('span', { class: 'av' }), h('span', { class: 'cm' }, h('i'), h('i'))))); }
          return;
        }
        cls(sosBar, 'hidden', !s0.sos);
        if (s0.sos) txt(sosBarTxt, 'Маяк SOS (открытый, без подтверждения) · отправлено: ' + (s0.sos_sent || 0));
        const rxSos = rxSosMsgs(s0);
        cls(sosBtn, 'hidden', !rxSos.length);
        if (rxSos.length) {
          const lastSos = rxSos[rxSos.length - 1], ps = parseMsg(lastSos.text);
          txt(sosRowPv, 'Не из секретного чата: ' + (ps.label || (ps.geo ? 'координаты ' + ps.geo.lat.toFixed(4) + ', ' + ps.geo.lon.toFixed(4) : ps.text)));
          txt(sosRowCnt, String(rxSos.length));
        }
        const qn = queued(app, s0), un = unread(app, s0), ug = unread(app, s0, true);
        txt(fb[0].lastChild, (s0.e2ee ? un : 0) + ug ? String((s0.e2ee ? un : 0) + ug) : '');
        gr.update(s0, ug);
        pe.update(s0);
        txt(fb[1].lastChild, qn ? String(qn) : '');
        const pct = s0.bat_present ? ' · ' + s0.bat_pct + '%' : '';
        txt(rtx, 'Рация ' + (s0.name || '') + pct + ' · 433.175 МГц' + (st.err ? ' · нет связи' : ''));
        dot.className = 'dot ' + (st.err ? 'bad' : 'ok');
        const sec = chatMsgs(s0);
        const all = sec.map((m) => ({ t: m.text, m })).concat(st.outbox.filter((o) => !o.g).map((o) => ({ t: o.text, o })));
        const last = all[all.length - 1];
        const name = nameOf(s0);
        let k;
        if (!s0.e2ee) k = 'pair';
        else if (st.folder === 'q' && !qn) k = 'q0';
        else if (st.q && !(name + ' ' + all.map((x) => preview(x.t)).join(' ')).toLowerCase().includes(st.q)) k = 'none';
        else k = 'chat';
        if (k !== sig) {
          sig = k;
          put(mainSlot, k === 'pair' ? pc.el
            : k === 'q0' ? empty('check2', 'Очередь пуста', 'Все сообщения отправлены.')
              : k === 'none' ? (askedNumber(st) ? null : empty('search', 'Ничего не найдено', null)) : r.el);
        }
        if (k === 'pair') { pc.update(s0); return; }
        if (k !== 'chat') return;
        put(r.av, avatar(s0));
        txt(r.name, name);
        cls(r.el, 'sel', app.wide() && st.chat === s0.peer);
        txt(r.time, last && !(last.m && last.m.old) ? hhmm(last.m ? app.st.seenAt.get(last.m.key) || Date.now() : last.o.t0) : '');
        txt(r.pv, last ? (last.m && last.m.st === 'rx' ? '' : 'Вы: ') + preview(last.t) : 'Секретный чат создан');
        const tk = last && (last.o ? 'clock' : last.m.st === 'tx_ack' ? 'check2' : last.m.st === 'tx_fail' ? 'alert' : last.m.st === 'tx_wait' ? 'check' : '');
        if (r.tk !== tk) { r.tk = tk; put(r.tick, tk ? icon(tk) : null); r.tick.className = 'tk ' + (tk === 'alert' ? 'bad' : ''); }
        txt(r.badge, un ? String(un) : '');
        cls(r.badge, 'hidden', !un);
      },
    };
  }

  // Looking for a radio by its number, and the one who has found us.
  async function find(app, no) {
    const r = await app.post('/api/find', { do: 'find', no });
    if (!r.ok) app.toast(r.text);
  }
  const askedNumber = (st) => (/^#?(\d{1,4})$/.exec(st.q) || [])[1]; // typed into the search
  function askNumber(app) {
    const no = prompt('Номер рации: четыре цифры вверху её экрана');
    if (no) find(app, no.trim());
  }
  function peopleRow(app) {
    const st = app.st;
    const act = async (what) => { const r = await app.post('/api/find', { do: what }); if (!r.ok || what === 'call') app.toast(r.text); };
    const box = h('div', { class: 'empty hidden', role: 'alert' });
    const go = row('search', '', 'По радио, рядом и через другие рации', null, () => { find(app, askedNumber(st)); });
    let sig = '';
    st.wipeHooks.add(() => { put(box); sig = ''; });
    const btn = (kind, label, fn) => h('button', { class: kind, onclick: fn }, label);
    return {
      el: h('div', null, box, go),
      update(s0) {
        cls(this.el, 'hidden', !knowsNicks(s0));
        const asked = askedNumber(st);
        cls(go, 'hidden', !asked);
        if (asked) txt(go.querySelector('b'), 'Найти рацию ' + numberText(asked));
        const c = s0.call, f = s0.find, k = JSON.stringify([c, f]);
        if (k === sig) return;
        sig = k;
        cls(box, 'hidden', !c && !f);
        const no = f && numberText(f.no);
        if (c) put(box, h('b', { text: c.nick + ' хочет связаться' }), h('p', { text: (c.no ? 'Рация ' + numberText(c.no) : 'Рация без номера') + '. Потом сверьте код из 6 цифр. Личный чат перейдёт к этой рации.' }),
          h('div', { class: 'chips' }, btn('primary', 'Принять', () => act('accept')), btn('flat', 'Отказаться', () => act('decline'))));
        else if (f && f.st === 'found') put(box, h('b', { text: f.nick }), h('p', { text: 'Рация ' + no + (f.hops ? ' · через ' + f.hops : ' · напрямую') + '. Назваться можно кем угодно, поэтому потом сверьте код. Личный чат перейдёт к этой рации.' }),
          h('div', { class: 'chips' }, btn('primary', 'Связать', () => act('call')), btn('flat', 'Закрыть', () => act('stop'))));
        else if (f && f.st === 'none') put(box, h('b', { text: 'Рация ' + no + ' не ответила' }), h('p', { text: 'Она далеко, выключена, закрыта кодом или у неё нет ника.' }),
          h('div', { class: 'chips' }, btn('primary', 'Ещё раз', () => find(app, f.no)), btn('flat', 'Закрыть', () => act('stop'))));
        else if (f) put(box, h('div', { class: 'loader' }), h('b', { text: 'Ищу рацию ' + no }), btn('flat', 'Отмена', () => act('stop')));
      },
    };
  }

  // The second line of the list: the group, an invitation to it, or the offer to create one.
  function groupRow(app) {
    const st = app.st;
    const name = h('b'), pv = h('span', { class: 'pv' }), badge = h('span', { class: 'badge' }), av = h('span');
    const chat = h('button', { class: 'chat', role: 'listitem', onclick: () => app.openChat('g') }, av, h('span', { class: 'cm' }, h('span', { class: 'l1' }, name), h('span', { class: 'l2' }, pv, badge)));
    const ask = h('b');
    const act = async (what) => { const r = await app.post('/api/group', { do: what }); app.toast(r.text); };
    const invite = h('div', { class: 'empty', role: 'alert' }, ask, h('div', { class: 'chips' },
      h('button', { class: 'primary', onclick: () => act('accept') }, 'Вступить'), h('button', { class: 'flat', onclick: () => act('decline') }, 'Отказаться')));
    const create = row('link', 'Создать группу', 'До 8 раций с общим ключом', null, () => groupForm(app, 'create'));
    st.wipeHooks.add(() => { txt(name, ''); txt(pv, ''); txt(ask, ''); txt(badge, ''); put(av); delete av.dataset.n; });
    return {
      el: h('div', null, invite, chat, create),
      update(s0, un) {
        cls(this.el, 'hidden', !('group' in s0)); // an older radio
        cls(invite, 'hidden', !s0.invite);
        txt(ask, 'Вас зовут в группу «' + (s0.invite || '') + '»');
        cls(create, 'hidden', !!s0.group || !!s0.invite || !s0.e2ee);
        cls(chat, 'hidden', !s0.group);
        if (!s0.group) return;
        const last = chatMsgs(s0, true).pop();
        if (av.dataset.n !== s0.group.name) { av.dataset.n = s0.group.name; put(av, groupAv(s0)); }
        txt(name, s0.group.name);
        txt(pv, last ? (last.who || 'Вы') + ': ' + preview(last.text) : 'Участников: ' + s0.group.members.length);
        cls(chat, 'sel', app.wide() && st.chat === 'g');
        txt(badge, un ? String(un) : '');
        cls(badge, 'hidden', !un);
      },
    };
  }
  const groupAv = (s0) => h('span', { class: 'av t3', 'aria-hidden': 'true', text: initials(s0.group.name) });
  function groupForm(app, what) {
    const field = (label) => h('input', { class: 'call', maxlength: 16, 'aria-label': label, placeholder: label });
    const name = field(what === 'create' ? 'Название группы' : 'Имя участника'), me = field('Ваше имя');
    me.value = app.st.s.nick || '';
    if (what === 'invite') name.value = nickOf(app.st.s);
    let close;
    const go = async () => {
      const r = await app.post('/api/group', { do: what, name: name.value.trim(), me: me.value.trim() });
      if (r.ok) close();
      app.toast(r.text);
    };
    close = app.sheet(what === 'create' ? 'Новая группа' : 'Пригласить в группу', h('div', { class: 'stack' },
      h('p', { class: 'dim', text: what === 'create' ? 'Создатель приглашает и исключает. Имена до 8 русских букв.' : 'В группу войдёт рация, с которой вы сейчас связаны. Она должна согласиться.' }),
      name, what === 'create' ? me : null, h('button', { class: 'primary', onclick: go }, what === 'create' ? 'Создать' : 'Пригласить')));
  }
  function groupSheet(app) {
    const g = app.st.s.group;
    if (!g) return;
    let close;
    const act = async (what, name, sure) => {
      if (!confirm(sure)) return;
      const r = await app.post('/api/group', { do: what, name });
      close();
      app.toast(r.text);
    };
    const leader = g.me === 0;
    close = app.sheet('Группа «' + g.name + '»', h('div', { class: 'stack' }, g.members.map((m) => row('link', m.n,
      [m.i === g.me ? 'это вы' : m.in === false ? 'ждём подтверждения' : Number.isFinite(m.s) ? 'слышали ' + sinceText(m.s * 1000) : 'ещё не слышали', m.i ? '' : 'создатель'].filter(Boolean).join(' · '),
      leader && m.i ? h('button', { class: 'flat', onclick: () => act('remove', String(m.i), 'Исключить: ' + m.n + '? У остальных сменится ключ.') }, 'Исключить') : h('span'))),
      leader ? h('button', { class: 'primary', onclick: () => { close(); groupForm(app, 'invite'); } }, 'Пригласить') : null,
      h('button', { class: 'flat', onclick: () => act('leave', '', leader ? 'Выйти? Без создателя никто не сможет приглашать и менять ключ.' : 'Выйти из группы?') }, 'Выйти из группы')));
  }

  // Not paired yet: reflects firmware `pair` field (1/2 = searching, 3 = waiting SAS, 4 = waiting peer confirm, 6 = MITM) + SOS without pairing.
  function pairCard(app) {
    const st = app.st;
    const el = h('div', { class: 'empty pair' });
    let sig = '', tm = 0;
    async function start(mode) {
      const r = await app.post('/api/pair', { mode: mode || 'prox' });
      if (!r.ok) { app.say(r.text); return; }
      st.pairing = 'search';
      clearTimeout(tm);
      tm = setTimeout(() => { if (st.pairing === 'search') { st.pairing = 'timeout'; app.repaint(); } }, 30000);
      app.repaint();
    }
    async function cancelPair() {
      st.pairing = null;
      clearTimeout(tm);
      await app.post('/api/sas', { ok: '0' });
      app.repaint();
    }
    return {
      el,
      update(s0) {
        const pr = s0.pair || 0;
        if (pr >= 3 && st.pairing === 'search') { st.pairing = null; clearTimeout(tm); }
        const sosState = s0.sos ? '1:' + (s0.sos_sent || 0) : '0';
        const k = [pr, !!s0.resuming, st.pairing, P.mode, sosState, knowsNicks(s0)].join('|');
        if (k === sig) return;
        sig = k;
        const sosAction = s0.sos
          ? h('button', { class: 'danger', onclick: () => stopSos(app) }, icon('sos'), 'Выключить маяк SOS (' + (s0.sos_sent || 0) + ')')
          : h('button', { class: 'flat', onclick: () => sosSheet(app) }, icon('sos'), 'Сигнал SOS без спаривания');
        let content;
        if (pr === 4) {
          content = [h('div', { class: 'loader' }), h('b', { text: 'Ждём вторую рацию' }),
            h('p', { text: 'Вы подтвердили совпадение кода. Нажмите «Совпадает» на второй рации.' }),
            h('button', { class: 'flat', onclick: cancelPair }, 'Отмена')];
        } else if (pr === 1 || pr === 2 || st.pairing === 'search') {
          content = [h('div', { class: 'loader' }), h('b', { text: 'Ждём вторую рацию…' }),
            h('p', { text: 'Нажмите «Связать» на второй рации или примите на ней запрос.' }),
            h('button', { class: 'flat', onclick: cancelPair }, 'Отмена')];
        } else if (pr === 3) {
          content = [h('b', { text: 'Сверьте код на обеих рациях' }),
            h('p', { text: 'Сравните узор и 6 цифр в открывшемся окне.' })];
        } else if (pr === 6) {
          content = [h('b', { text: 'Тревога: коды не совпали' }),
            h('p', { text: 'Обнаружена подмена ключа в эфире. Проверьте обе рации и начните заново.' }),
            h('button', { class: 'primary', onclick: () => start() }, icon('link'), 'Связать заново')];
        } else if (s0.resuming) {
          content = [h('div', { class: 'loader' }), h('b', { text: 'Восстанавливаем связь…' }),
            h('p', { text: 'Рация ищет уже знакомого собеседника в эфире.' }),
            h('button', { class: 'flat', onclick: () => start() }, 'Связать с новой рацией')];
        } else {
          content = [h('b', { text: st.pairing === 'timeout' ? 'Вторая рация не нашлась' : 'Новый секретный чат' }),
            h('p', { text: st.pairing === 'timeout' ? 'Проверьте, что вторая рация включена и лежит рядом, и попробуйте ещё раз.' : 'Положите вторую рацию рядом и нажмите «Связать» на обеих. Маяк SOS работает и без спаривания.' }),
            h('button', { class: 'primary', onclick: () => start() }, icon('link'), st.pairing === 'timeout' ? 'Попробовать ещё раз' : 'Связать рации'),
            knowsNicks(s0) ? h('button', { class: 'flat', onclick: () => askNumber(app) }, icon('search'), 'Найти рацию по номеру') : null,
            proPairExtras(app, start)];
        }
        put(el, h('span', { class: 'ei' }, icon('lock')), content, sosAction);
      },
    };
  }

  function humanStatus(app, s0) {
    if (app.st.err) return ['bad', 'нет связи с рацией'];
    if (!s0.e2ee) return ['warn', s0.pair === 4 ? 'ждём вторую рацию' : s0.resuming ? 'восстанавливаем связь…' : 'рации ещё не связаны'];
    if (s0.pod_ok === false || s0.mtu === 0) return ['bad', 'радиоблок не отвечает'];
    return linkStatus(s0);
  }

  function barOf(app, s0) {
    const st = app.st;
    if (s0.sos) return { k: 'crit', ic: 'sos', t: 'Маяк SOS (открытый, без подтверждения) · отправлено: ' + (s0.sos_sent || 0), a: 'Выключить', fn: () => stopSos(app) };
    if (s0.callsign) return { k: 'warn', ic: 'warn', t: 'Открытый текст: сообщения может прочитать любой', a: 'Выключить', fn: async () => { const r = await app.post('/api/radio', { callsign: '' }); app.toast(r.text); } };
    if (st.swap) {
      const left = 20 - Math.floor((Date.now() - st.swap) / 1000);
      return { k: 'warn', ic: 'bat', t: left > 0 ? 'Замена батареи: память держится ещё ' + left + ' сек' : 'Время вышло: если рация погасла, включите её и введите код', a: 'Готово', fn: () => { st.swap = 0; app.repaint(); } };
    }
    if (s0.pod_ok === false || s0.mtu === 0) return { k: 'warn', ic: 'warn', t: 'Радиоблок не вставлен в отсек снизу', a: 'Подсказка', fn: () => hint(app) };
    return null;
  }
  function hint(app) {
    let close;
    const body = h('div', { class: 'stack c' }, deviceSvg(),
      h('p', { text: 'Вставьте радиоблок в отсек снизу рации до щелчка. Сообщения подождут.' }),
      h('button', { class: 'primary', onclick: () => close() }, 'Понятно'));
    close = app.sheet('Где отсек радиоблока', body, { cls: 'modal' });
  }

  function dialog(app) {
    const st = app.st;
    const back = h('button', { class: 'ib back', 'aria-label': 'Назад к чатам', onclick: app.closeChat }, icon('back'));
    const av = h('span'), name = h('b'), stat = h('span', { class: 'stat' });
    const who = h('button', { class: 'who', onclick: () => (st.chat === 'g' ? groupSheet(app) : app.panel('info')) }, av, h('span', { class: 'wt' }, name, stat));
    const proBtn = h('button', { class: 'pill', 'aria-pressed': 'false', onclick: () => setPref('mode', P.mode === 'pro' ? 'simple' : 'pro') }, 'PRO');
    const head = h('header', { class: 'dh' }, back, who, proBtn,
      h('button', { class: 'ib', 'aria-label': 'Где свои', onclick: () => app.panel('find') }, icon('compass')),
      h('button', { class: 'ib', 'aria-label': 'Ключ шифрования', onclick: () => keyInfo(app) }, icon('lock')),
      h('button', { class: 'ib', 'aria-label': 'Профиль', onclick: () => app.panel('info') }, icon('dots')));
    const bar = h('button', { class: 'bar hidden' });
    let barFn = null;
    bar.addEventListener('click', () => barFn && barFn());
    const sosAlert = h('div', { class: 'sos-box hidden', role: 'region', 'aria-label': 'Открытые сигналы SOS вне секретного чата' });
    const msgs = h('div', { class: 'msgs' });
    const none = empty('lock', 'Сообщений пока нет', 'Сообщения шифруются на рации и идут по радио без интернета и вышек.');
    const more = h('button', { class: 'flat', onclick: () => app.older() }, 'Показать раньше');
    const feed = h('div', { class: 'feed', role: 'log', 'aria-live': 'polite' }, h('div', { class: 'day', text: 'Секретный чат · 433.175 МГц' }), more, none, msgs);
    const xray = proStrip(app);
    const kbd = h('div', { class: 'kbd hidden', role: 'group', 'aria-label': 'Быстрые фразы' }, PHRASES.map((t) => h('button', { onclick: () => app.send(t) }, t)));
    const ta = h('textarea', { rows: 1, placeholder: 'Сообщение', 'aria-label': 'Сообщение', enterkeyhint: 'send' });
    const parts = h('span', { class: 'parts' });
    const ttlB = h('button', { class: 'ib sm', 'aria-label': 'Скрываемые сообщения', onclick: () => ttlSheet(app) }, icon('timer'));
    const kbB = h('button', { class: 'ib sm', 'aria-label': 'Быстрые фразы', 'aria-expanded': 'false', onclick: () => { st.kbd = !st.kbd; app.repaint(); } });
    const grow = () => { ta.style.height = 'auto'; ta.style.height = Math.min(ta.scrollHeight, 132) + 'px'; };
    const upd = () => { const n = ta.value.trim() ? codec.splitText(ta.value, LIMIT).length : 0; txt(parts, n > 1 ? 'частей: ' + n : ''); };
    const go = () => { app.send(ta.value); ta.value = ''; st.draft = ''; grow(); upd(); ta.focus(); };
    ta.addEventListener('input', () => { st.draft = ta.value; grow(); upd(); });
    ta.addEventListener('keydown', (e) => { if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); go(); } });
    const comp = h('div', { class: 'comp' },
      h('button', { class: 'ib', 'aria-label': 'Вложение', onclick: () => attachSheet(app) }, icon('clip')),
      h('div', { class: 'fld' }, ta, parts, ttlB, kbB),
      h('button', { class: 'snd', 'aria-label': 'Отправить', onclick: go }, icon('send')));
    const voidEl = empty('chat', 'Выберите чат', 'Свяжите рации, чтобы начать защищённую переписку.');
    const el = h('main', { class: 'dlg' }, voidEl, head, bar, sosAlert, feed, xray.el, kbd, comp);
    const items = new Map();
    let barSig = '', sosSig = '', kbSig = null, hasChat = null;
    st.wipeHooks.add(() => { items.clear(); put(msgs); put(sosAlert); cls(sosAlert, 'hidden', true); sosSig = ''; ta.value = ''; upd(); });

    function bubble() {
      const body = h('div', { class: 'body' });
      const tag = h('span', { class: 'tag' });
      const ttl = h('span', { class: 'ttl' });
      const time = h('time'), tk = h('span', { class: 'tk' });
      const bb = h('div', { class: 'bb' }, body, h('span', { class: 'mt' }, tag, ttl, time, tk));
      const act = h('div', { class: 'act' });
      const r = { el: h('div', { class: 'msg' }, bb, act), body, tag, ttl, time, tk, act, sig: '', it: null };
      bb.addEventListener('click', () => { if (P.mode === 'pro' && r.it) passport(app, r.it); });
      return r;
    }
    function fill(r, text, rx) {
      const p = parseMsg(text);
      if (p.sk) { put(r.body, sketchSvg(p.sk)); r.el.classList.add('media'); }
      else if (p.geo) {
        const me = myPos();
        put(r.body, s('svg', { class: 'geo', viewBox: '0 0 240 120', role: 'img', 'aria-label': 'Точка на карте' },
          s('path', { class: 'gr', d: 'M0 30h240M0 60h240M0 90h240M40 0v120M80 0v120M120 0v120M160 0v120M200 0v120' }),
          s('path', { class: 'rd', d: 'M-10 104C60 84 90 98 140 64S220 22 250 28' }),
          s('path', { class: 'pn', d: 'M120 66s-15-12.5-15-23a15 15 0 0 1 30 0c0 10.5-15 23-15 23z' }), s('circle', { class: 'pc', cx: 120, cy: 43, r: 5 })),
        h('div', { class: 'gl' }, h('b', { text: rx ? 'Геопозиция собеседника' : 'Моя геопозиция' }),
          h('span', { text: (me && rx ? distText(MAP.dist(me, p.geo)) + ' от вас · ' : '') + p.geo.lat.toFixed(5) + ', ' + p.geo.lon.toFixed(5) })),
        p.label ? h('div', { text: p.label }) : null,
        rx ? h('button', { class: 'bl', onclick: (e) => { e.stopPropagation(); st.sosTarget = null; app.panel('find'); } }, icon('compass'), 'Вести по стрелке') : null);
        r.el.classList.add('media');
      } else put(r.body, p.text);
    }
    // Honest delivery states: 'Доставлено' strictly for 'tx_ack'; unknown states are never marked delivered.
    function statusOf(it, s0) {
      if (it.o) {
        if (it.o.error) return ['alert', 'Не отправлено: ' + human(it.o.error), 'bad'];
        return ['clock', it.o.hold ? 'Ждёт отправки пачкой' : 'В очереди', ''];
      }
      const m = it.m;
      if (m.st === 'rx') return [null, '', ''];
      if (m.g && m.st === 'tx_ack') return ['check2', 'Дошло всем', 'ok'];
      if (m.st === 'tx_part') return ['alert', 'Дошло не всем: ' + m.got + ' из ' + m.of, 'bad'];
      if (m.st === 'tx_ack') return ['check2', 'Доставлено', 'ok'];
      if (m.st === 'tx_fail') return ['alert', 'Не доставлено', 'bad'];
      if (m.st === 'tx_wait') return ['check', 'Отправляется', 'sending'];
      return ['clock', 'Статус не подтверждён', ''];
    }
    return {
      el,
      focus() { if (app.wide() || matchMedia('(pointer: fine)').matches) setTimeout(() => ta.focus(), 0); },
      update(s0) {
        const g = st.chat === 'g', has = !!(st.chat && (g ? s0.group : s0.e2ee));
        if (has !== hasChat) { hasChat = has; cls(el, 'void', !has); if (has) { ta.value = st.draft; grow(); upd(); } }
        if (!has) return;
        txt(name, g ? s0.group.name : nameOf(s0));
        const face = name.textContent + st.chat;
        if (av.dataset.n !== face) { av.dataset.n = face; put(av, g ? groupAv(s0) : avatar(s0)); }
        const [k, t] = g ? ['', 'участников: ' + s0.group.members.length] : P.mode === 'pro' ? proStatus(app, s0) : humanStatus(app, s0);
        stat.className = 'stat ' + k;
        txt(stat, t);
        proBtn.setAttribute('aria-pressed', String(P.mode === 'pro'));
        const b = barOf(app, s0);
        const bs = b ? b.k + b.t + b.a : '';
        if (bs !== barSig) { barSig = bs; cls(bar, 'hidden', !b); if (b) { bar.className = 'bar ' + b.k; put(bar, icon(b.ic), h('span', { text: b.t }), h('em', { text: b.a })); } }
        barFn = b && b.fn;

        const rxSos = rxSosMsgs(s0);
        const ss = rxSos.map((m) => m.id + ':' + m.text).join('|');
        if (ss !== sosSig) {
          sosSig = ss;
          cls(sosAlert, 'hidden', !rxSos.length);
          if (rxSos.length) {
            const lastSos = rxSos[rxSos.length - 1], ps = parseMsg(lastSos.text);
            put(sosAlert,
              h('b', null, icon('sos'), 'Открытый сигнал SOS · не проверен (' + rxSos.length + ')'),
              h('div', { text: (ps.label || ps.text) + (ps.geo ? ' [' + ps.geo.lat.toFixed(5) + ', ' + ps.geo.lon.toFixed(5) + ']' : '') }),
              h('div', { class: 'dim', text: 'Отдельно от секретного чата: открытый эфир без проверки ключа.' }),
              h('div', { class: 'chips' },
                h('button', { class: 'chip', onclick: () => openSosSignalsSheet(app) }, 'Все сигналы SOS'),
                ps.geo ? h('button', { class: 'chip', onclick: () => confirmSosNav(app, ps.geo) }, icon('compass'), 'Направление на сигнал…') : null));
          }
        }

        if (kbSig !== st.kbd) { kbSig = st.kbd; cls(kbd, 'hidden', !st.kbd); put(kbB, icon(st.kbd ? 'kbd' : 'grid')); kbB.setAttribute('aria-expanded', String(st.kbd)); }
        cls(ttlB, 'on', !!st.ttl);
        xray.update(s0, ta.value);

        const now = Date.now();
        cls(more, 'hidden', !st.first);
        const all = st.past.filter((m) => !!m.g === g).concat(chatMsgs(s0, g)).map((m) => ({ key: 'm' + m.key, m })).concat(st.outbox.filter((o) => !!o.g === g).map((o) => ({ key: 'o' + o.k, o })));
        const keep = [];
        for (const it of all) {
          const text = it.m ? it.m.text : it.o.text;
          const ttl = parseMsg(text).ttl;
          const born = it.m ? st.seenAt.get(it.m.key) || now : it.o.t0;
          if (ttl && now - born > ttl * 1000) st.gone.add(it.key); // for good, even if the clock is set back
          if (st.gone.has(it.key)) continue;
          let r = items.get(it.key);
          if (!r) { r = bubble(); items.set(it.key, r); fill(r, text, it.m && it.m.st === 'rx'); if (it.m && it.m.who) r.body.prepend(h('b', { class: 'wn', text: it.m.who })); txt(r.time, it.m && it.m.old ? 'раньше' : hhmm(born)); }
          r.it = it;
          keep.push(r);
          const [ic, label, k2] = statusOf(it, s0);
          const left = ttl ? Math.max(0, Math.ceil(ttl - (now - born) / 1000)) : 0;
          const tag = (it.m && it.m.g && it.m.st !== 'rx' ? it.m.got + ' из ' + it.m.of + ' ' : '') + (it.m && it.m.open ? 'открыто ' : '') + (P.mode === 'pro' ? proTag(it, s0) : '');
          const sig = ic + label + left + tag + (it.m && st.retried.has(it.m.key));
          if (sig === r.sig) continue;
          r.sig = sig;
          r.el.className = 'msg ' + (it.m && it.m.st === 'rx' ? 'in' : 'out') + (r.el.classList.contains('media') ? ' media' : '') + (it.m && it.m.fresh ? ' fresh' : '');
          r.tk.className = 'tk ' + k2;
          put(r.tk, ic ? icon(ic) : null);
          if (ic) r.tk.setAttribute('aria-label', label); else r.tk.removeAttribute('aria-label');
          r.tk.setAttribute('role', ic ? 'img' : 'presentation');
          txt(r.tag, tag);
          put(r.ttl, left ? [icon('timer'), Math.floor(left / 60) + ':' + String(left % 60).padStart(2, '0')] : null);
          put(r.act);
          if (it.m && it.m.st === 'tx_fail') {
            r.act.append(st.retried.has(it.m.key) ? h('span', { text: 'Отправлено ещё раз' })
              : h('button', { class: 'retry', onclick: () => app.resend(it.m) }, 'Отправить ещё раз', icon('retry')));
          }
          if (it.o && it.o.error) r.act.append(h('button', { class: 'retry', onclick: () => { delete it.o.error; app.pump(); app.repaint(); } }, 'Отправить ещё раз', icon('retry')));
        }
        for (const [key, r] of items) if (!keep.includes(r)) { r.el.remove(); items.delete(key); }
        cls(none, 'hidden', keep.length > 0);
        const cur = Array.from(msgs.children);
        if (cur.length !== keep.length || cur.some((c, i) => c !== keep[i].el)) {
          const left = feed.scrollHeight - feed.scrollTop, stick = left <= feed.clientHeight + 60;
          put(msgs, keep.map((r) => r.el));
          if (stick) feed.scrollTop = feed.scrollHeight;
          else if (keep[0] && cur[0] !== keep[0].el) feed.scrollTop = feed.scrollHeight - left;
        }
      },
    };
  }

  function attachSheet(app) {
    const st = app.st;
    let close;
    const item = (ic, t, sub, fn, k) => row(ic, t, sub, h('span'), () => { close(); fn(); }, k);
    close = app.sheet('Отправить', h('div', { class: 'menu' },
      canGeo() ? item('pin', 'Геопозиция', 'Ваша точка — у собеседника появится стрелка', () => sendGeo(app)) : null,
      item('pen', 'Рисунок или схема', 'Нарисуйте пальцем — дойдёт картинкой', () => sketchSheet(app)),
      item('timer', 'Исчезающее сообщение', st.ttl ? 'Скрывать в этом окне через ' + ttlName(st.ttl) : 'Скрывает только в этом окне, рация хранит', () => ttlSheet(app)),
      item('sos', 'Сигнал SOS', 'Открытый маяк всем рациям рядом, без подтверждения', () => sosSheet(app), 'crit')));
  }
  const TTLS = [[0, 'Выкл'], [60, '1 мин'], [900, '15 мин'], [3600, '1 час']];
  const ttlName = (v) => (TTLS.find((t) => t[0] === v) || TTLS[0])[1];
  function ttlSheet(app) {
    let close;
    close = app.sheet('Исчезающее сообщение', h('div', { class: 'stack' },
      h('p', { class: 'dim', text: 'Сообщения скрываются по таймеру только в этом окне браузера. Сама рация хранит их до выключения или удаления ключей, на карту памяти не пишет.' }),
      seg(TTLS, app.st.ttl, (v) => { app.st.ttl = v; app.repaint(); setTimeout(() => close(), 150); }, 'Время скрытия в окне')));
  }
  function sendGeo(app) {
    if (!canGeo()) { app.toast(INSECURE_NOTE); return; }
    const me = myPos(app.st);
    if (me) { app.send(codec.geoEncode(me.lat, me.lon, me.acc), { noTtl: true }); return; }
    watchPos();
    app.toast(sensors.posErr === 'denied' ? 'Доступ к геолокации отклонён в настройках браузера.' : 'Определяем координаты… попробуйте ещё раз через несколько секунд.');
  }
  function sketchSheet(app) {
    const cv = h('canvas', { class: 'cv-sketch', width: 256, height: 256, 'aria-label': 'Холст для рисунка' });
    const strokes = [];
    let cur = null;
    const ctx = cv.getContext('2d');
    const count = h('span');
    const at = (e) => { const r = cv.getBoundingClientRect(); return [Math.round(((e.clientX - r.left) * 256) / r.width), Math.round(((e.clientY - r.top) * 256) / r.height)]; };
    function redraw() {
      ctx.clearRect(0, 0, 256, 256);
      ctx.strokeStyle = lab.cssVar(cv, '--text'); ctx.lineWidth = 4; ctx.lineCap = 'round'; ctx.lineJoin = 'round';
      for (const p of strokes) { ctx.beginPath(); p.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y))); ctx.stroke(); }
      const enc = strokes.length ? codec.sketchEncode(strokes, 120) : '';
      txt(count, strokes.length && !enc ? 'Слишком сложно — упростите рисунок' : 'Заполнено ' + Math.round(((enc ? enc.length : 0) * 100) / 120) + '%');
    }
    cv.addEventListener('pointerdown', (e) => { cv.setPointerCapture(e.pointerId); cur = [at(e)]; strokes.push(cur); });
    cv.addEventListener('pointermove', (e) => { if (cur) { cur.push(at(e)); redraw(); } });
    cv.addEventListener('pointerup', () => { cur = null; redraw(); });
    let close;
    close = app.sheet('Рисунок', h('div', { class: 'stack c' }, cv, h('p', { class: 'dim' }, count),
      h('div', { class: 'btns' }, h('button', { class: 'flat', onclick: () => { strokes.length = 0; redraw(); } }, 'Очистить'),
        h('button', { class: 'primary', onclick: () => { const enc = codec.sketchEncode(strokes, 120); if (!enc) { app.toast('Нарисуйте что-нибудь попроще'); return; } app.send(enc, { noTtl: true }); close(); } }, icon('send'), 'Отправить'))));
    redraw();
  }
  function sosSheet(app) {
    if (canGeo()) watchPos();
    const s0 = app.st.s;
    let close;
    const explain = h('p', { class: 'dim', text: 'Маяк открытый: сигнал прочитает любая рация поблизости без спаривания, но никто не подтверждает приём. Рация сама повторяет маяк каждые 30 секунд, пока его не выключат.' });
    if (s0 && s0.sos) {
      close = app.sheet('Сигнал SOS', h('div', { class: 'stack' }, explain,
        h('b', { text: 'Маяк работает · отправлено сигналов: ' + (s0.sos_sent || 0) }),
        h('button', { class: 'danger', onclick: () => { close(); stopSos(app); } }, icon('sos'), 'Выключить маяк SOS')));
      return;
    }
    const note = h('input', { class: 'search', type: 'text', maxlength: 48, placeholder: 'Короткая заметка (необязательно)', 'aria-label': 'Текст маяка SOS', autocomplete: 'off' });
    const knob = h('button', { class: 'knob', 'aria-label': 'Проведите вправо, чтобы включить маяк SOS', 'aria-keyshortcuts': 'End' }, icon('sos'));
    const slide = h('div', { class: 'slide' }, h('span', { text: 'Проведите вправо — SOS' }), knob);
    let x0 = null, dx = 0;
    const maxX = () => Math.max(40, slide.clientWidth - knob.offsetWidth - 8);
    const fire = () => { const v = note.value; close(); startSos(app, v); };
    knob.addEventListener('pointerdown', (e) => { knob.setPointerCapture(e.pointerId); x0 = e.clientX; });
    knob.addEventListener('pointermove', (e) => { if (x0 === null) return; dx = Math.max(0, Math.min(maxX(), e.clientX - x0)); knob.style.transform = 'translateX(' + dx + 'px)'; });
    const release = () => { if (x0 === null) return; x0 = null; if (dx > maxX() * 0.85) fire(); dx = 0; knob.style.transform = ''; };
    knob.addEventListener('pointerup', release);
    knob.addEventListener('pointercancel', release);
    knob.addEventListener('keydown', (e) => { if (e.key === 'End') fire(); });
    close = app.sheet('Сигнал SOS', h('div', { class: 'stack' }, explain, note, slide));
  }
  async function startSos(app, note) {
    const me = myPos(app.st);
    const geo = me ? codec.geoEncode(me.lat, me.lon, me.acc) : '';
    let base = ((note || '').replace(/[\x00-\x1f\x7f]+/g, ' ').trim() || 'SOS! Нужна помощь');
    const maxBase = 96 - (geo ? geo.length + 1 : 0);
    while (base && codec.utf8Len(base) > maxBase) base = Array.from(base).slice(0, -1).join('');
    const msg = [base.trim(), geo].filter(Boolean).join(' ');
    const r = await app.post('/api/sos', { active: '1', msg });
    // Stays until closed: a missed toast would leave someone waiting for help.
    if (!r.ok) app.sheet('SOS НЕ ЗАПУЩЕН', h('p', { role: 'alert', text: (r.text || 'Нет ответа от рации') + '. Можно включить SOS на самой рации: два долгих нажатия OK.' }));
  }
  async function stopSos(app) {
    const r = await app.post('/api/sos', { active: '0' });
    if (!r.ok) app.say(r.text);
  }

  function keyWatch(app) {
    let close = null, sig = '';
    return {
      update(s0) {
        const k = s0.waiting_sas ? s0.sas : '';
        if (k === sig) return;
        sig = k;
        if (close) { close(); close = null; }
        if (!k) return;
        const waitEl = h('div', { class: 'row-c hidden' }, h('div', { class: 'loader sm' }), h('span', { text: 'Ждём вторую рацию…' }));
        const btns = h('div', { class: 'btns' },
          h('button', { class: 'flat', onclick: async () => { await app.post('/api/sas', { ok: '0' }); app.toast('Спаривание отменено'); } }, 'Отмена'),
          h('button', { class: 'primary', onclick: async () => { cls(btns, 'hidden', true); cls(waitEl, 'hidden', false); const r = await app.post('/api/sas', { ok: '1' }); if (!r.ok) { cls(btns, 'hidden', false); cls(waitEl, 'hidden', true); app.say(r.text); } } }, 'Совпадает'));
        close = app.sheet('', h('div', { class: 'stack c keyc' }, h('span', { class: 'ei' }, icon('lock')), h('h3', { text: 'Проверка ключа шифрования' }),
          identicon(k), h('div', { class: 'code', text: pair.sasPairs(k).join(' · ') }),
          h('p', { class: 'dim', text: 'Сравните узор и 6 цифр с экраном второй рации' }), proKeyLine(k), btns, waitEl), { cls: 'modal', sticky: true });
      },
    };
  }
  function keyInfo(app) {
    const st = app.st, s0 = st.s;
    const fp = s0 && s0.peer_fp;
    let close;
    close = app.sheet('', h('div', { class: 'stack c keyc' }, st.sas ? identicon(st.sas) : h('span', { class: 'ei' }, icon('lock')),
      st.sas ? h('div', { class: 'code', text: pair.sasPairs(st.sas).join(' · ') }) : null,
      fp ? h('div', { class: 'mono dim', text: 'Отпечаток собеседника: ' + fp }) : null,
      h('h3', { text: 'Ключ шифрования' }),
      h('p', { class: 'dim', text: s0 && s0.e2ee ? 'Переписка с ' + nameOf(s0) + ' зашифрована на самой рации.' : 'Рации ещё не связаны.' }),
      st.sas ? proKeyLine(st.sas) : null, h('button', { class: 'primary', onclick: () => close() }, 'Закрыть')), { cls: 'modal' });
  }

  // Passcode gate: strictly 4 digits everywhere. Duress PIN is honestly named and explained.
  // The radio has the app on its card: a phone needs no internet for it.
  const appFits = (s0) => !!(s0 && s0.app) && /Android/.test(navigator.userAgent || '');
  const appSize = (s0) => Math.max(1, Math.round(s0.app / 1048576)) + ' МБ';
  function getApp(app) {
    h('a', { href: '/app.apk', download: 'cyber-link.apk' }).click();
    app.toast('Скачиваем с рации. Потом откройте файл и разрешите установку.');
  }
  const appOffer = (app) => appFits(app.st.s) ? h('button', { class: 'flat', onclick: () => getApp(app) }, icon('download'), 'Скачать приложение · ' + appSize(app.st.s)) : null;

  function gateView(app) {
    const st = app.st;
    const el = h('div', { class: 'gate hidden', tabindex: '-1' });
    let sig = '', press = null;
    el.addEventListener('keydown', (e) => {
      if (!press) return;
      if (/^\d$/.test(e.key)) press(e.key); else if (e.key === 'Backspace') press('del'); else if (e.key === 'Enter') press('ok'); else return;
      e.preventDefault();
    });
    function pad(title, sub, onDone, extra, msg) {
      let val = '';
      const dots = h('div', { class: 'dots', 'aria-hidden': 'true' });
      const live = h('span', { class: 'sr', 'aria-live': 'polite' });
      const err = h('p', { class: 'err', role: 'alert', text: msg || '' });
      const draw = () => { put(dots, Array.from({ length: 4 }, (_, i) => h('i', { class: i < val.length ? 'on' : '' }))); txt(live, 'Введено цифр: ' + val.length); };
      press = async (k) => {
        if (k === 'del') val = val.slice(0, -1);
        else if (k === 'ok') {
          if (val.length !== 4) { txt(err, 'Нужно ровно 4 цифры'); return; }
          const v = val; val = ''; draw();
          const bad = await onDone(v);
          if (bad) { txt(err, bad); dots.classList.remove('shake'); void dots.offsetWidth; dots.classList.add('shake'); }
          return;
        } else if (val.length < 4 && /^\d$/.test(k)) val += k;
        txt(err, '');
        draw();
      };
      const keys = ['1', '2', '3', '4', '5', '6', '7', '8', '9', 'ok', '0', 'del'].map((k) =>
        h('button', { class: 'key' + (k.length > 1 ? ' fn ' + k : ''), 'aria-label': k === 'ok' ? 'Готово' : k === 'del' ? 'Стереть' : k, onclick: () => press(k) }, k === 'ok' ? icon('check') : k === 'del' ? icon('back') : k));
      draw();
      return h('div', { class: 'lock' }, h('span', { class: 'ei' }, icon('lock')), h('h2', { text: title }), sub ? h('p', { class: 'dim', text: sub }) : null, dots, live, err, h('div', { class: 'pad' }, keys), extra || null);
    }
    function provision(step, first, msg) {
      if (step === 1) put(el, pad('Придумайте PIN-код', 'Ровно 4 цифры: столько вводится кнопками рации при включении.', (v) => { provision(2, v); }, appOffer(app), msg));
      else if (step === 2) put(el, pad('Повторите PIN-код', null, (v) => { if (v !== first) provision(1, null, 'Коды не совпали — придумайте заново'); else provision(3, v); }));
      else {
        const finish = async (d) => {
          if (d === first) return 'PIN-код при принуждении должен отличаться от основного';
          let dd = d;
          while (!dd || dd === first) dd = randomDigits(4);
          const r = await app.post('/api/provision', { pin1: first, pin2: dd, min: minutes() });
          return r.ok ? '' : human(r.text);
        };
        put(el, pad('PIN-код при принуждении', 'Ровно 4 цифры, не как основной. Если заставят разблокировать рацию — его ввод уничтожает настоящие ключи и открывает правдоподобную витрину.', finish,
          h('button', { class: 'flat', onclick: async () => { const e = await finish(''); if (e) app.toast(e); } }, 'Сгенерировать случайно')));
      }
      el.focus();
    }
    return {
      el,
      update(s0) {
        const k = !s0 ? (st.err ? 'err' : '') : s0.vault === 'Armed' ? '' : s0.vault;
        cls(el, 'hidden', !k);
        if (k === sig) return;
        sig = k;
        press = null;
        if (k === 'Uninitialized') provision(1);
        else if (k === 'Locked') {
          put(el, pad('Введите PIN-код', '4 цифры для доступа к рации', async (v) => { const r = await app.post('/api/pin', { pin: v, min: minutes() }); return r.ok ? '' : human(r.text); }, appOffer(app)));
          el.focus();
        } else if (k === 'Zeroized') {
          put(el, h('div', { class: 'lock' }, h('span', { class: 'ei bad' }, icon('trash')), h('h2', { text: 'Рация очищена' }),
            h('p', { class: 'dim', text: 'Все секретные ключи уничтожены, локальные данные окна стёрты. Перезагрузите рацию или задайте новые коды.' })));
        } else if (k === 'err') {
          put(el, h('div', { class: 'lock' }, h('span', { class: 'ei bad' }, icon('wifi')), h('h2', { text: 'Нет связи с рацией' }),
            h('p', { class: 'dim', text: 'Включите на рации «Wi-Fi чат», подключите устройство к её сети и откройте 192.168.4.1.' }),
            h('button', { class: 'primary', onclick: () => { st.err = null; st.errCount = 0; sig = ''; app.repaint(); app.refresh(); } }, icon('retry'), 'Проверить снова')));
        }
      },
    };
  }

  function tabBar(app) {
    const badge = h('span', { class: 'badge hidden' });
    const tabs = [['chats', 'Чаты', 'chat'], ['find', 'Где свои', 'pin'], ['radio', 'Рация', 'radio']];
    const btns = tabs.map(([id, t, ic]) => h('button', { role: 'tab', onclick: () => app.tabTo(id) }, h('span', { class: 'ti' }, icon(ic), id === 'chats' ? badge : null), t));
    return {
      el: h('nav', { class: 'tabs', role: 'tablist' }, btns),
      update(s0) {
        btns.forEach((b, i) => b.setAttribute('aria-selected', String(app.st.tab === tabs[i][0])));
        const n = (s0.e2ee ? unread(app, s0) : 0) + unread(app, s0, true);
        txt(badge, String(n));
        cls(badge, 'hidden', !n);
      },
    };
  }

  function paneHost(app) {
    const st = app.st;
    const title = h('h2');
    const back = h('button', { class: 'ib', onclick: () => app.paneBack() });
    const body = h('div', { class: 'pb' });
    const el = h('aside', { class: 'pane' }, h('header', { class: 'ph' }, back, title), body);
    const views = {};
    let cur = '', bsig = '';
    return {
      el,
      update(s0) {
        const key = st.pane;
        const def = PANES[key.replace('tool:', '')];
        if (!def) return;
        if (!views[key]) views[key] = def.make(app);
        const v = views[key];
        if (cur !== key) { cur = key; put(body, v.el); body.scrollTop = 0; txt(title, def.title); if (v.shown) v.shown(); }
        const root = !app.wide() && (key === 'find' || key === 'radio');
        const b = root ? '' : app.wide() && !/^tool:/.test(key) ? 'x' : 'back';
        if (b !== bsig) { bsig = b; cls(back, 'hidden', !b); put(back, b ? icon(b) : null); back.setAttribute('aria-label', b === 'x' ? 'Закрыть' : 'Назад'); }
        v.update(s0);
      },
    };
  }

  function infoPane(app) {
    const st = app.st;
    const av = h('span'), name = h('input', { class: 'name', 'aria-label': 'Имя собеседника', maxlength: 32, autocomplete: 'off' }), stat = h('p', { class: 'stat' });
    name.addEventListener('change', () => { const s0 = st.s; const v = name.value.trim(); if (s0) store.set('name.' + (s0.peer_fp || ''), v === nickOf(s0) ? '' : v); nsig = ''; name.blur(); app.repaint(); });
    const who = h('p', { class: 'dim' });
    let nsig = '';
    st.wipeHooks.add(() => { name.value = ''; nsig = ''; });
    const where = row('compass', 'Где свои', '', null, () => app.panel('find'));
    const tel = proTelemetry(app);
    const el = h('div', { class: 'stack' }, h('div', { class: 'card hero' }, av, name, who, stat),
      h('div', { class: 'grp' }, where, row('lock', 'Ключ шифрования', 'Сверить узор и отпечаток', null, () => keyInfo(app)),
        canGeo() ? row('pin', 'Отправить мою геопозицию', 'Собеседник увидит стрелку на вас', null, () => sendGeo(app)) : null), tel.el);
    return {
      el,
      update(s0) {
        const n = nameOf(s0);
        if (nsig !== n + s0.peer) { nsig = n + s0.peer; put(av, avatar(s0, true)); if (document.activeElement !== name) name.value = n; }
        const [k, t] = humanStatus(app, s0);
        stat.className = 'stat ' + k;
        txt(stat, t);
        txt(who, [nickOf(s0) && nickOf(s0) !== n ? 'ник ' + nickOf(s0) : '', s0.friend && s0.friend.no ? 'рация ' + numberText(s0.friend.no) : ''].filter(Boolean).join(' · '));
        const me = myPos(), peer = app.peerGeo();
        where.sub(me && peer ? distText(MAP.dist(me, peer)) + ' от вас' : peer ? peer.lat.toFixed(5) + ', ' + peer.lon.toFixed(5) : 'Собеседник ещё не прислал точку');
        tel.update(s0);
      },
    };
  }

  function findPane(app) {
    const st = app.st;
    const sosBanner = h('div', { class: 'sos-box hidden' });
    const needle = s('g', { class: 'needle' }, s('path', { d: 'M120 34 L150 128 L120 112 L90 128 Z' }));
    const north = s('text', { x: 120, y: 26, 'text-anchor': 'middle', class: 'north' }, 'С');
    const rose = s('svg', { class: 'rose', viewBox: '0 0 240 240', role: 'img', 'aria-label': 'Стрелка направления' }, s('circle', { cx: 120, cy: 120, r: 108 }), north, needle);
    const dist = h('b', { class: 'dist' }), who = h('p', { class: 'dim' });
    const bars = h('span', { class: 'bars', 'aria-hidden': 'true' }, h('i'), h('i'), h('i'), h('i'));
    const sig = h('span');
    const compassBtn = h('button', { class: 'flat', onclick: async () => { const ok = await enableCompass(); app.toast(ok ? 'Компас включён — держите телефон ровно' : 'Компас недоступен: стрелка показывает направление от севера'); } }, icon('compass'), 'Включить компас');
    const box = h('div', { class: 'card arrowbox' }, rose, dist, who, h('div', { class: 'row-c' }, bars, sig), compassBtn);
    const slot = h('div');
    let beeper = null;
    const beep = switchBtn('Искать по силе сигнала', false, (v) => {
      if (v) { beeper = pair.vco(); if (!beeper) { app.toast('Звук недоступен в этом браузере'); beep.set(false); } } else if (beeper) { beeper.stop(); beeper = null; }
    });
    const cv = h('canvas', { class: 'cv-map', 'aria-label': 'Схема ориентиров без интернета' });
    const m = MAP.createMap(cv, { big: true });
    const addMark = (kind) => { const me = myPos(); if (!me) { app.toast(canGeo() ? 'Сначала нужна ваша точка' : INSECURE_NOTE); return; } marks.push({ kind, lat: me.lat, lon: me.lon }); store.set('marks', JSON.stringify(marks.slice(-50))); m.set({ marks }); };
    const markRow = h('div', { class: 'chips' }, Object.entries(MAP.MARKS).map(([k, t]) => h('button', { class: 'chip', onclick: () => addMark(k) }, t)));
    const el = h('div', { class: 'stack' }, sosBanner, slot, box,
      h('div', { class: 'grp' }, row('audio', 'Искать по силе сигнала', 'Чем чаще писк, тем сильнее принятый радиосигнал', beep)),
      h('div', { class: 'card tight' }, cv, markRow));
    let slotKey = '', centered = false;
    st.wipeHooks.add(() => { if (beeper) { beeper.stop(); beeper = null; beep.set(false); } centered = false; slotKey = ''; m.set({ me: null, peer: null, sos: null, trail: [], marks: [], tracks: [] }); });
    return {
      el,
      shown() { if (canGeo()) watchPos(); requestAnimationFrame(() => m.draw()); },
      update(s0) {
        const me = myPos(), peer = app.peerGeo(), sosT = st.sosTarget;
        const target = sosT || peer;
        cls(sosBanner, 'hidden', !sosT);
        if (sosT) {
          put(sosBanner, h('b', null, icon('warn'), 'Цель стрелки: открытый SOS (не проверен)'),
            h('div', { class: 'dim', text: sosT.lat.toFixed(5) + ', ' + sosT.lon.toFixed(5) + ' · позиция собеседника не изменена' }),
            h('button', { class: 'flat', onclick: () => { st.sosTarget = null; app.repaint(); } }, 'Сбросить цель SOS'));
        }
        m.set({ me, peer, sos: sosT, marks });
        if (!centered && (me || target)) { centered = true; m.center(target || me, 9000); }
        cls(markRow, 'hidden', !canGeo() && !me);
        const key = !me && !canSecure() ? 'insecure' : !me && !canGeo() ? 'nogeo' : !me && sensors.posErr === 'denied' ? 'perm' : !me ? 'wait' : !target ? 'nopeer' : 'ok';
        if (key !== slotKey) {
          slotKey = key;
          put(slot, key === 'insecure' ? empty('pin', 'Геолокация недоступна по HTTP', INSECURE_NOTE)
            : key === 'nogeo' ? empty('pin', 'Геолокация не поддерживается', 'Этот браузер не предоставляет координаты странице.')
              : key === 'perm' ? empty('lock', 'Доступ к геолокации закрыт', 'Доступ к местоположению отклонён в настройках браузера.')
                : key === 'wait' ? empty('pin', 'Определяем, где вы…', 'Выйдите на открытое место, если долго нет координат.')
                  : key === 'nopeer' ? empty('pin', 'Точка собеседника не получена', s0.e2ee ? 'Попросите собеседника прислать геопозицию.' : 'Сначала свяжите рации.', s0.e2ee ? h('button', { class: 'flat', onclick: () => app.send('Где вы? Пришлите точку') }, 'Попросить точку') : null) : null);
        }
        cls(box, 'hidden', key !== 'ok');
        cls(compassBtn, 'hidden', !canCompass() || sensors.heading !== null);
        const r = s0.rssi;
        const lvl = Number.isFinite(r) ? (r > -90 ? 4 : r > -105 ? 3 : r > -118 ? 2 : r > -128 ? 1 : 0) : -1;
        bars.childNodes.forEach((b, i) => cls(b, 'on', i < lvl));
        txt(sig, lvl < 0 ? 'Уровень сигнала ещё не измерен' : 'Последний приём: ' + ['нет', 'очень слабый', 'слабый', 'хороший', 'отличный'][lvl]);
        if (beeper) beeper.set(lvl < 0 ? 0 : lvl / 4 + (Number.isFinite(r) ? ((r + 135) / 65) * 0.2 : 0));
        if (key !== 'ok') return;
        const d = MAP.dist(me, target), brg = MAP.bearing(me, target), hd = canCompass() ? sensors.heading : null;
        const rel = hd === null ? brg : (brg - hd + 360) % 360;
        needle.style.transform = 'rotate(' + Math.round(rel) + 'deg)';
        cls(north, 'hidden', hd !== null);
        txt(dist, (sosT ? 'SOS (не проверен)' : nameOf(s0)) + ' — ' + distText(d));
        txt(who, (hd === null ? 'Север вверху · ' : rel < 20 || rel > 340 ? 'Прямо по стрелке · ' : 'Поворачивайте по стрелке · ') + 'точка ' + sinceText(Date.now() - target.at) + (me.sim ? ' · ваша точка со стенда' : ''));
      },
    };
  }

  function radioPane(app) {
    const st = app.st;
    const head = h('div', { class: 'card hero' }, h('span', { class: 'av big t0', 'aria-hidden': 'true' }, icon('radio')));
    const hname = h('b', { class: 'name' }), hsub = h('p', { class: 'stat' });
    kids(head, [hname, hsub]);
    const sosRow = row('sos', 'Сигнал SOS', '', null, () => sosSheet(app), 'crit');
    const rangeRow = row('radio', 'Дальность связи', '');
    const rangeSeg = seg([['near', 'Обычная'], ['far', 'Дальше']], 'near', async (v) => {
      const cur = (st.s && st.s.range) || 'near';
      const r = await app.post('/api/radio', { range: v });
      if (!r.ok) { rangeSeg.set(cur); app.say(r.text); }
    }, 'Дальность связи');
    const relay = switchBtn('Помогать соседям', true, async (v) => { const r = await app.post('/api/radio', { relay: v ? 'on' : 'off' }); if (!r.ok) { relay.set(!v); app.say(r.text); } });
    const relayRow = row('link', 'Помогать соседям', '', relay);
    const entry = (key, shown, label, max) => {
      const el = h('input', max ? { type: 'number', min: 1, max, inputmode: 'numeric', 'aria-label': label } : { class: 'call', maxlength: 10, 'aria-label': label });
      el.addEventListener('change', async () => { const r = await app.post('/api/radio', { [key]: el.value }); if (!r.ok) el.value = st.s[shown]; app.toast(r.text); });
      return el;
    };
    const hops = entry('hops', 'hop_limit', 'Раций по пути, от 1 до 15', 15);
    const hopsRow = row('radio', 'Раций по пути', 'От 1 до 15, на обеих рациях одинаково', hops);
    const days = entry('key_days', 'key_days', 'Новые ключи раз в столько дней, от 1 до 30', 30);
    const daysRow = row('lock', 'Срок ключей, дней', 'От 1 до 30', days);
    const appRow = row('download', 'Приложение для Android', '', null, () => getApp(app));
    const call = entry('callsign', 'callsign', 'Позывной');
    const nick = entry('nick', 'nick', 'Мой ник');
    nick.maxLength = 16;
    nick.addEventListener('input', () => { nick.value = nick.value.replace(/[^A-Za-z0-9]/g, ''); }); // the radio takes nothing else
    const nickRow = row('pen', 'Мой ник', '', nick);
    const findRow = row('search', 'Найти рацию по номеру', 'По радио, рядом и через другие рации', null, () => askNumber(app));
    const callRow = row('radio', 'Позывной', '1 Вт, но БЕЗ шифрования: прочитает любой. Пусто: обычный режим', call);
    const silent = switchBtn('Тихий режим', false, async (v) => { const r = await app.post('/api/stealth', { silent: v ? '1' : '0' }); if (!r.ok) { silent.set(!v); app.say(r.text); } });
    const pro = switchBtn('Инженерный режим', P.mode === 'pro', (v) => setPref('mode', v ? 'pro' : 'simple'));
    const theme = seg(THEMES, P.theme, (v) => setPref('theme', v), 'Тема');
    const tools = h('div');
    const tel = proTelemetry(app);
    const el = h('div', { class: 'stack' }, head,
      h('div', { class: 'grp' }, nickRow, findRow),
      h('div', { class: 'grp' },
        sosRow,
        rangeRow,
        h('div', { class: 'row seg-row' }, rangeSeg),
        relayRow,
        hopsRow, daysRow, callRow),
      h('div', { class: 'grp' },
        appRow,
        row('lock', 'Связать заново', 'Если сменили вторую рацию', null, async () => { const r = await app.post('/api/pair', { mode: 'prox' }); app.toast(r.ok ? 'Нажмите «Связать» на второй рации' : human(r.text)); }),
        row('shield', 'Заблокировать рацию', 'Стереть переписку из браузера и спросить PIN', null, async () => { const r = await app.post('/api/lock', {}); if (!r.ok) app.say(r.text); }),
        row('bat', 'Сменить батарейки', 'Покажем, сколько секунд держится память', null, () => { st.swap = Date.now(); if (!app.wide()) { st.tab = 'chats'; st.pane = null; } app.repaint(); })),
      h('div', { class: 'grp' },
        row('bell', 'Тихий режим', 'Без писка и лампочек, только вибрация', silent),
        row('moon', 'Тема', 'Ночная не слепит и не видна издалека', null),
        h('div', { class: 'row seg-row' }, theme),
        row('chip', 'Инженерный режим', 'Цифры радиоканала, расчёты, криптосейф', pro)),
      tools, tel.el);
    let tsig = '';
    return {
      el,
      update(s0) {
        txt(hname, 'Рация ' + (s0.name || '') + ' · 433.175 МГц');
        txt(hsub, s0.bat_present ? 'Батарея ' + s0.bat_pct + '% · хватит примерно на ' + Math.max(1, Math.round(s0.bat_pct * BAT_HOURS)) + ' ч' : 'Питание от провода');
        sosRow.sub(s0.sos ? 'Маяк включён · отправлено ' + (s0.sos_sent || 0) + ' (открытый, без подтверждения)' : 'Открытый маяк всем рациям рядом, работает без спаривания');
        rangeRow.sub(rangeStateText(s0));
        rangeSeg.set(s0.range || 'near');
        const busy = s0.range_state === 'asking' || s0.range_state === 'checking';
        rangeSeg.querySelectorAll('button').forEach((b) => { b.disabled = busy; });
        relayRow.hidden = hopsRow.hidden = typeof s0.relay !== 'boolean'; // an older radio module
        for (const el of [nickRow, findRow]) cls(el, 'hidden', !knowsNicks(s0));
        nickRow.sub(s0.no ? 'До 16 английских букв и цифр. Видят собеседник и те, кто ищет рацию ' + numberText(s0.no) + '. Пусто: вас не найти' : 'До 16 английских букв и цифр. Видит собеседник');
        daysRow.hidden = callRow.hidden = !s0.key_days; // an older radio
        cls(appRow, 'hidden', !appFits(s0));
        if (appFits(s0)) appRow.sub('С карты памяти рации, без интернета · ' + appSize(s0));
        for (const [el, v] of [[hops, s0.hop_limit], [days, s0.key_days], [call, s0.callsign], [nick, s0.nick || '']]) if (document.activeElement !== el) el.value = v;
        relay.set(s0.relay);
        relayRow.sub(relayText(s0));
        if (typeof s0.silent === 'boolean') silent.set(s0.silent);
        pro.set(P.mode === 'pro');
        theme.set(P.theme);
        if (tsig !== P.mode) { tsig = P.mode; put(tools, proTools(app)); }
        tel.update(s0);
      },
    };
  }

  // ================= PRO views =================
  const sfOf = (s0) => (s0.range === 'far' ? 9 : 7);

  function proStatus(app, s0) {
    if (app.st.err) return ['bad', 'offline · ' + app.st.err];
    if (!s0.e2ee) return ['warn', (s0.pair === 4 ? 'ждём вторую рацию (pair=4)' : 'no session') + ' · ' + s0.vault];
    const [lk, lt] = linkStatus(s0);
    const parts = [lt];
    if (Number.isFinite(s0.rssi)) parts.push(minus(fmt(s0.rssi, 0, 'dBm')));
    if (Number.isFinite(s0.snr)) parts.push('SNR ' + (s0.snr > 0 ? '+' : '') + minus(fmt(s0.snr, 1, 'dB')));
    parts.push('SF' + sfOf(s0) + ' (' + (s0.range || 'near') + (s0.range_state && s0.range_state !== 'ok' ? ':' + s0.range_state : '') + ')');
    parts.push('AES-256-CCM');
    return [lk, parts.join(' · ')];
  }
  function proTag(it, s0) {
    return 'SF' + sfOf(s0) + ' · ' + codec.utf8Len((it.m || it.o).text) + 'B';
  }
  function proKeyLine(sas) { return P.mode === 'pro' ? h('p', { class: 'mono dim', text: 'X25519 + HKDF-SHA256 · Zero-TOFU SAS ' + sas }) : null; }
  function proPairExtras(app, start) {
    return P.mode === 'pro' ? h('div', { class: 'btns' }, h('button', { class: 'flat', onclick: () => start('radio') }, '433.175 МГц (радио)'), h('span', { class: 'dim', text: '2.4 ГГц Tap = ESP-NOW ≥ −45 dBm' })) : null;
  }
  function passport(app, it) {
    const s0 = app.st.s, m = it.m, text = m ? m.text : it.o.text;
    const bytes = codec.utf8Len(text), sf = sfOf(s0);
    const stages = ['Draft', 'UTF-8', 'AES-256-CCM', 'UART 0xA5', '433.175 МГц', 'ACK'];
    const done = !m ? 1 : m.st === 'rx' || m.st === 'tx_ack' ? 6 : 5;
    const k = kv([['id', 'Кадр'], ['utf8', 'Текст до сжатия (UTF-8)'], ['toa', 'ToA без сжатия (SF' + sf + ', 125 кГц)'], ['ack', 'RSSI / SNR последнего кадра']]);
    k.set('id', m ? '#' + m.id + ' · ' + m.st : 'очередь outbox');
    k.set('utf8', bytes + ' Б + ' + lab.E2EE_OVERHEAD + ' Б AEAD');
    k.set('toa', Math.round(lab.toaMs(bytes + lab.E2EE_OVERHEAD, sf)) + ' мс');
    k.set('ack', Number.isFinite(s0.rssi) ? s0.rssi + ' dBm / ' + fmt(s0.snr, 1, 'dB') : '—');
    app.sheet('Паспорт радиопакета', h('div', { class: 'stack' },
      h('ol', { class: 'stages' }, stages.map((t, i) => h('li', { class: i < done ? (m && m.st === 'tx_fail' && i === done - 1 ? 'bad' : 'on') : '' }, t))),
      k, h('p', { class: 'dim', text: 'Рация сжимает текст перед шифрованием: русская буква занимает 1 байт, знакомое слово 2. Настоящее время в эфире меньше расчётного (Semtech AN1200.13).' })));
  }
  function proStrip(app) {
    const st = app.st;
    const info = h('span', { class: 'xi' });
    const rangeSeg = seg([['near', 'Near (SF7)'], ['far', 'Far (SF9)']], 'near', async (v) => {
      const cur = (st.s && st.s.range) || 'near';
      const r = await app.post('/api/radio', { range: v });
      if (!r.ok) { rangeSeg.set(cur); app.say(r.text); }
    }, 'Согласование дальности');
    const em = h('button', { class: 'chip', 'aria-pressed': 'false', onclick: () => { st.emcon = !st.emcon; if (!st.emcon) st.outbox.forEach((o) => { o.hold = false; }); app.repaint(); app.pump(); } }, 'EMCON');
    const el = h('div', { class: 'xray' }, info, rangeSeg, em);
    return {
      el,
      update(s0, draft) {
        if (P.mode !== 'pro') return;
        const bytes = codec.utf8Len(draft || ''), sf = sfOf(s0), rs = s0.range_state || 'ok';
        txt(info, 'UTF-8: ' + bytes + '/' + LIMIT + ' Б · ToA без сжатия: ~' + Math.round(lab.toaMs(bytes + lab.E2EE_OVERHEAD, sf)) + ' мс (SF' + sf + ') · range: ' + (s0.range || 'near') + ' [' + rs + '] · EMCON: ' + st.outbox.filter((o) => o.hold).length);
        rangeSeg.set(s0.range || 'near');
        const busy = rs === 'asking' || rs === 'checking';
        rangeSeg.querySelectorAll('button').forEach((b) => { b.disabled = busy; });
        em.setAttribute('aria-pressed', String(st.emcon));
      },
    };
  }
  function proTelemetry(app) {
    const k = kv([['node', 'Узел'], ['vault', 'Vault'], ['e2ee', 'E2EE'], ['rx', 'last_rx_s'], ['pod', 'Radio Pod'], ['mtu', 'MTU'], ['rng', 'Дальность'], ['sos', 'Маяк SOS'], ['rssi', 'RSSI'], ['snr', 'SNR'], ['bat', 'Батарея'], ['tamper', 'Кокон']]);
    const el = h('div', { class: 'card pro-only' }, h('h3', { text: 'Паспорт радиоканала' }), k);
    return {
      el,
      update(s0) {
        if (P.mode !== 'pro') return;
        k.set('node', (s0.name || '—') + ' · 433.175 МГц');
        k.set('vault', s0.vault);
        k.set('e2ee', s0.e2ee ? 'AES-256-CCM' + (s0.peer_fp ? ' · ' + s0.peer_fp : '') : 'нет (pair=' + (s0.pair || 0) + ')');
        k.set('rx', s0.last_rx_s === null || s0.last_rx_s === undefined ? 'null (ещё не слышали)' : s0.last_rx_s + ' с');
        k.set('pod', s0.pod);
        k.set('mtu', s0.mtu + ' Б');
        k.set('rng', (s0.range || 'near') + ' (SF' + sfOf(s0) + ') · ' + (s0.range_state || 'ok'));
        k.set('sos', s0.sos ? 'активен · отправлено ' + (s0.sos_sent || 0) : 'выкл');
        k.set('rssi', fmt(s0.rssi, 0, 'dBm'));
        k.set('snr', fmt(s0.snr, 1, 'dB'));
        k.set('bat', s0.bat_present ? s0.bat_pct + '% · ' + s0.bat_mv + ' мВ' : 'USB');
        k.set('tamper', s0.tamper);
      },
    };
  }
  function proTools(app) {
    if (P.mode !== 'pro') return null;
    return h('div', { class: 'grp' },
      row('lab', 'Радиолаборатория 433.175 МГц', 'Расчёт бюджета линии SX1268', null, () => app.panel('tool:lab')),
      row('shield', 'Криптосейф и ZEROIZE', 'Кокон, QR сверки, экстренное стирание ключей', null, () => app.panel('tool:safe')),
      row('map', 'Схема ориентиров, Френель и пеленг', 'UTM, расчёт FSPL 433.175 МГц, ручной пеленг', null, () => app.panel('tool:map')),
      row('chip', 'Аппаратный узел', 'Батарея 1S2P 18650, тест вибросигнала', null, () => app.panel('tool:hw')));
  }

  const PRO = {
    map(app) {
      const st = app.st;
      const cv = h('canvas', { class: 'cv-map', 'aria-label': 'Схема ориентиров Сириус — Красная Поляна (без рельефа)' });
      const read = h('div', { class: 'mono dim' });
      const m = MAP.createMap(cv, { onHover: (p) => showPos(p, 'курсор') });
      function showPos(p, what) { if (!MAP.validLL(p)) return; const u = MAP.utm(p.lat, p.lon); txt(read, what + ': ' + p.lat.toFixed(5) + '° N, ' + p.lon.toFixed(5) + '° E · UTM ' + u.zone + u.band + ' ' + u.e + ' ' + u.n); }
        const file = h('input', { type: 'file', accept: '.gpx,.geojson,.json', class: 'hidden', 'aria-label': 'Импорт трека' });
      file.addEventListener('change', async () => {
        const f = file.files[0];
        if (!f) return;
        try { st.tracks.push(MAP.parseTrack(await f.text(), f.name)); m.set({ tracks: st.tracks }); app.toast('Импортировано: ' + f.name); } catch (e) { app.toast(e.message); }
        file.value = '';
      });
      const tool = h('div', { class: 'chips' },
        h('button', { class: 'chip', 'aria-label': 'Приблизить', onclick: () => m.zoomBy(1.6) }, icon('plus')),
        h('button', { class: 'chip', 'aria-label': 'Отдалить', onclick: () => m.zoomBy(0.625) }, icon('minus')),
        canGeo() ? h('button', { class: 'chip', onclick: () => { const p = myPos(); if (p) m.center(p, 20000); else app.toast('Нет GPS'); } }, 'Я') : null,
        h('button', { class: 'chip', onclick: () => { const p = app.peerGeo(); if (p) m.center(p, 20000); else app.toast('Нет @GEO'); } }, 'Собеседник'),
        h('button', { class: 'chip', onclick: () => m.center({ lat: 43.54, lon: 40.08 }, 1400) }, 'Район'),
        h('button', { class: 'chip', onclick: () => file.click() }, icon('upload'), '.gpx'), file);
      const fk = kpis([['d', 'ДИСТАНЦИЯ'], ['r', 'R1 ФРЕНЕЛЯ'], ['c', '60% ЗАЗОР'], ['fs', 'FSPL']]);
      const el = h('div', { class: 'stack cols' },
        h('div', { class: 'card tight span' }, tool, cv, read),
        h('div', { class: 'card' }, h('h3', { text: 'Расчёт зоны Френеля · 433.175 МГц (модель)' }), fk, h('p', { class: 'dim', text: 'Карта выше — плоская схема ориентиров без модели рельефа.' })));
      let centered = false;
      st.wipeHooks.add(() => { centered = false; txt(read, ''); m.set({ me: null, peer: null, sos: null, trail: [], marks: [], tracks: [] }); });
      return {
        el,
        shown() { if (canGeo()) watchPos(); requestAnimationFrame(() => m.draw()); },
        update() {
          const me = myPos(), peer = app.peerGeo();
          m.set({ me, peer, sos: st.sosTarget, trail: st.trail, marks, tracks: st.tracks });
          if (!centered && (me || peer)) { centered = true; m.center(peer || me, 9000); }
          if (me) showPos(me, 'я');
          else if (!canSecure() && !read.textContent) txt(read, INSECURE_NOTE);
          const km = me && peer ? MAP.dist(me, peer) / 1000 : null;
          fk.set('d', km === null ? 'нужны 2 точки' : km.toFixed(2) + ' км');
          fk.set('r', km === null ? '—' : lab.fresnelM(km).toFixed(1) + ' м');
          fk.set('c', km === null ? '—' : (0.6 * lab.fresnelM(km)).toFixed(1) + ' м');
          fk.set('fs', km === null ? '—' : lab.fsplDb(km).toFixed(1) + ' дБ');
        },
      };
    },

    lab() {
      let sf = 7;
      const sfSeg = seg([[7, 'SF7 (near)'], [9, 'SF9 (far)']], sf, (v) => { sf = v; budgetUpd(); }, 'Spreading factor');
      const num = (v, min, max, step) => h('input', { type: 'number', value: v, min, max, step: step || 1, inputmode: 'decimal' });
      const bi = { txDbm: num(10, -9, 22), gtx: num(2.15, -5, 12, 0.05), grx: num(2.15, -5, 12, 0.05), loss: num(1, 0, 10, 0.5), fade: num(10, 0, 30), km: num(5, 0.1, 100, 0.1) };
      const bk = kpis([['sens', 'ЧУВСТВ.'], ['eirp', 'EIRP'], ['rx', 'RX НА ДИСТ.'], ['margin', 'ЗАПАС'], ['range', 'МАКС. ДАЛЬН.'], ['toa', 'TOA 32 Б']]);
      function budgetUpd() {
        const p = { sf };
        for (const key in bi) p[key] = +bi[key].value;
        const b = lab.linkBudget(p);
        bk.set('sens', b.sens + ' дБм'); bk.set('eirp', b.eirp.toFixed(1) + ' дБм'); bk.set('rx', b.rx.toFixed(1) + ' дБм');
        bk.set('margin', (b.margin >= 0 ? '+' : '') + b.margin.toFixed(1) + ' дБ'); bk.set('range', b.km >= 100 ? '>100 км' : b.km.toFixed(1) + ' км'); bk.set('toa', Math.round(lab.toaMs(32, sf)) + ' мс');
      }
      Object.values(bi).forEach((i) => i.addEventListener('input', budgetUpd));
      const f = (l, i) => h('label', { class: 'field' }, h('span', { text: l }), i);
      const el = h('div', { class: 'stack cols' },
        h('div', { class: 'card' }, h('h3', { text: 'Расчёт бюджета линии SX1268 · 433.175 МГц (модель)' }),
          h('div', { class: 'cols2' }, f('Tx, дБм', bi.txDbm), f('Дистанция, км', bi.km), f('Ант. Tx, дБи', bi.gtx), f('Ант. Rx, дБи', bi.grx), f('Потери, дБ', bi.loss), f('Запас на замирания, дБ', bi.fade)), sfSeg, bk));
      budgetUpd();
      return { el, update() {} };
    },

    safe(app) {
      const tStat = h('p', { class: 'mono dim' });
      const qrBox = h('div');
      const zl = h('span', { text: 'ZEROIZE — удерживайте 1.5 с' });
      const zb = h('button', { class: 'danger' }, icon('trash'), zl);
      let zt = 0, zraf = 0;
      const zstop = () => { cancelAnimationFrame(zraf); zt = 0; txt(zl, 'ZEROIZE — удерживайте 1.5 с'); };
      const zstart = () => {
        if (zt) return;
        zt = performance.now();
        const step = () => {
          const p = (performance.now() - zt) / 1500;
          if (p >= 1) { zstop(); app.post('/api/zeroize', { confirm: 'ZEROIZE' }).then((r) => { if (!r.ok) app.say(r.text); }); return; }
          txt(zl, 'ZEROIZE ' + String(Math.round(p * 100)).padStart(3, ' ') + '%');
          zraf = requestAnimationFrame(step);
        };
        zraf = requestAnimationFrame(step);
      };
      zb.addEventListener('pointerdown', zstart);
      ['pointerup', 'pointerleave', 'pointercancel'].forEach((e) => zb.addEventListener(e, zstop));
      zb.addEventListener('keydown', (e) => { if ((e.key === ' ' || e.key === 'Enter') && !e.repeat) { e.preventDefault(); zstart(); } });
      zb.addEventListener('keyup', zstop);
      const el = h('div', { class: 'stack cols' },
        h('div', { class: 'card' }, h('h3', { text: 'Статус физического кокона' }), tStat),
        h('div', { class: 'card' }, h('h3', { text: 'Спаривание и QR сверки SAS' }),
          h('div', { class: 'chips' },
            h('button', { class: 'chip', onclick: async () => app.say((await app.post('/api/pair', { mode: 'radio' })).text) }, '433.175 МГц'),
            h('button', { class: 'chip', onclick: async () => app.say((await app.post('/api/pair', { mode: 'prox' })).text) }, '2.4 ГГц Tap ≥ −45 дБм')),
          qrBox),
        h('div', { class: 'card' }, h('h3', { text: 'Блокировка и уничтожение ключей' }),
          h('button', { class: 'chip', onclick: async () => { const r = await app.post('/api/lock', {}); if (!r.ok) app.say(r.text); } }, icon('lock'), 'Заблокировать рацию сейчас'),
          zb,
          h('p', { class: 'dim', text: 'ZEROIZE уничтожает ключи на рации, очищает память и хранилище браузера и выключает Wi-Fi.' })));
      let qrSig = null;
      return {
        el,
        update(s0) {
          txt(tStat, 'Статус кокона: ' + (s0.tamper || '—'));
          const q = s0.waiting_sas ? 'CL433 SAS ' + s0.sas + ' ' + (s0.name || '') : '';
          if (q !== qrSig) {
            qrSig = q;
            if (!q) put(qrBox, h('p', { class: 'dim', text: 'QR-код появится во время сверки 6 цифр SAS.' }));
            else {
              const mtx = pair.qrEncode(q);
              const n = mtx.length;
              let d = '';
              mtx.forEach((rw, yy) => rw.forEach((on, x) => { if (on) d += 'M' + (x + 4) + ' ' + (yy + 4) + 'h1v1h-1z'; }));
              put(qrBox, s('svg', { class: 'qr', viewBox: '0 0 ' + (n + 8) + ' ' + (n + 8), role: 'img', 'aria-label': 'QR: ' + q, 'shape-rendering': 'crispEdges' }, s('path', { d })));
            }
          }
        },
      };
    },

    hw(app) {
      const curve = s('svg', { class: 'graph', viewBox: '0 0 320 150', role: 'img', 'aria-label': 'Типовая кривая разряда 1S2P 18650' });
      const X = (pct) => 30 + (100 - pct) * 2.8, Y = (mv) => 130 - ((Math.min(4200, Math.max(3000, mv)) - 3000) / 1200) * 116;
      const el = h('div', { class: 'stack cols' },
        h('div', { class: 'card' }, h('h3', { text: '1S2P 18650 · типовая кривая разряда (модель)' }), curve,
          h('button', { class: 'chip', onclick: () => { app.st.swap = Date.now(); app.repaint(); } }, icon('bat'), 'Таймер замены батареи (~20 с)')),
        h('div', { class: 'card' }, h('h3', { text: 'Проверка вибро и звука узла' }),
          h('button', { class: 'chip', onclick: async () => { if (navigator.vibrate) navigator.vibrate(pair.morsePattern('1027')); app.say((await app.post('/api/haptic_test', {})).text); } }, icon('bell'), 'Тест виброотклика рации')));
      let ssig = '';
      return {
        el,
        update(s0) {
          const sig2 = String(s0.bat_mv) + ':' + String(s0.bat_pct);
          if (sig2 !== ssig) {
            ssig = sig2;
            const pts = lab.CELL.map(([mv, pct]) => X(pct) + ',' + Y(mv)).join(' ');
            const cur = s0.bat_mv ? [s('circle', { cx: X(lab.cellPct(s0.bat_mv)), cy: Y(s0.bat_mv), r: 5, class: 'dotp' }), s('text', { x: X(lab.cellPct(s0.bat_mv)) + 8, y: Y(s0.bat_mv) - 8, class: 'sm' }, s0.bat_mv + ' мВ · ' + s0.bat_pct + '%')] : [];
            put(curve, s('path', { d: 'M30 14V130H310', class: 'axis' }),
              [3000, 3600, 4200].map((mv) => s('text', { x: 0, y: Y(mv) + 4, class: 'sm' }, String(mv))),
              s('text', { x: 170, y: 146, 'text-anchor': 'middle', class: 'sm' }, 'израсходовано →'),
              s('polyline', { points: pts, class: 'e on' }), cur);
          }
        },
      };
    },
  };

  const PANES = {
    info: { title: 'Профиль', make: infoPane },
    find: { title: 'Где свои', make: findPane },
    radio: { title: 'Рация', make: radioPane },
    lab: { title: 'Радиолаборатория 433.175 МГц', make: PRO.lab },
    safe: { title: 'Криптосейф и ZEROIZE', make: PRO.safe },
    map: { title: 'Схема ориентиров', make: PRO.map },
    hw: { title: 'Аппаратный узел', make: PRO.hw },
  };

  document.documentElement.dataset.mode = P.mode;
  document.documentElement.dataset.theme = P.theme;
  document.body.append(h('div', { id: 'stage' }, createApp(new CL.Radio()).root));
  if (canSecure() && 'serviceWorker' in navigator) navigator.serviceWorker.register('sw.js').catch(() => {});
  CL.apps = apps;
})(globalThis.CL = globalThis.CL || {});
