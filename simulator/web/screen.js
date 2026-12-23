// The newer screen of MK4-A (Cyber-Link/field) working on the real firmware. The menu lives here; keys, codes,
// messages, speed and SOS belong to the firmware: this file reads them and sends the same commands a person would.
import { icons } from "./screen-icons.js";

const clamp = (n, max, min = 0) => Math.min(max, Math.max(min, n)), mod = (n, max) => (n % max + max) % max;
const safe = t => String(t).replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll(">", "&gt;");
const bytes = t => new TextEncoder().encode(t).length;
const svg = (name, size = 22, cls = "") => {
  if (name === "sos") return `<span aria-hidden="true" class="sosMark" style="font-size:${Math.round(size * 0.72)}px">sos</span>`;
  const radio = '<g transform="scale(21.33333)" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><rect x="5" y="8" width="14" height="13" rx="2"/><path d="M8 8V3M5 15H19M9 17.5v1M12 17.5v1M15 17.5v1"/><circle cx="15" cy="11.5" r="1.5" fill="currentColor" stroke="none"/></g>';
  return `<svg aria-hidden="true" width="${size}" height="${size}" class="${cls}" viewBox="0 0 512 512" fill="currentColor">${name === "device" ? radio : `<path transform="translate(0 512) scale(1 -1)" d="${icons[name]}"/>`}</svg>`;
};

const quick = ["Принял +", "Жду на точке", "Выдвигаюсь", "На связи, ОК", "Нужна помощь!", "Проверка связи 433"];
const grid = ["АБВГДЕЁ", "ЖЗИЙКЛМ", "НОПРСТУ", " ФХЦЧШЩ", "ЪЫЬЭЮЯ,", ".!?-012", "3456789"];
const erase = 7, dispatch = 8; // two more stops of the knob after the rows of letters
const at = { lock: 0, phone: 1, sound: 2, radio: 3, mesh: 4, pair: 5, sos: 6, custom: 7 }; // places in the menu
const marks = Array.from({ length: 25 }, (_, i) => `<i style="transform:rotate(${(i - 12) * 10}deg)" class="${i % 3 === 0 ? "major" : ""}"></i>`).join("");
const erasedBy = { PANIC_BUTTON: "Нажата кнопка PANIC", PIN_LOCKOUT: "Пять ошибок PIN", BATTERIES_EMPTY: "Сели обе батареи", CONSOLE_PANIC: "Команда с компьютера", WEB_ZEROIZE: "Команда с телефона" };
const settling = 25; // seconds that two radios may take to agree on another speed
const schemes = ["forest", "ember", "ice", "iris", "sand", "rose"];
const settings = [["palette", "Цвет", ["Лес", "Уголь", "Лёд", "Ирис", "Песок", "Роза"]], ["tune", "Меню", ["Круг", "Список"]], ["chat", "Чат", ["Диалог", "Крупно"]],
  ["edit", "Форма", ["Мягкая", "Строгая"]], ["dark_mode", "Фон", ["Тон", "Чёрный"]], ["reply", "Старт", ["Ответы", "История", "Набор"]]];

const count = (x, y) => `<span class="pager">${x} / ${y}</span>`;
const cap = (label, prefix = "OK") => `<div class="cap">${prefix ? `<strong>${prefix}</strong>` : ""}${label}</div>`;
const stamp = (name, bad = false) => `<div class="stamp ${bad ? "warn" : ""}">${svg(name, 35)}</div>`;
const panel = (title, sub = "", before = "", after = "", cls = "") => `<div class="panel ${cls}">${before}${title ? `<h2>${title}</h2>` : ""}${sub ? `<p>${sub}</p>` : ""}${after}</div>`;
const meter = (n, max) => `<div class="meter"><i style="width:${clamp(n / max * 100, 100)}%"></i></div>`;
const alertHead = label => `<div class="alertTitle"><b>SOS</b>${label}</div>`;
const bar = (entries, chosen = 0) => `<div class="actions">${entries.map(([ic, title], i) => `<div class="action ${i === chosen ? "on" : ""}">${i === chosen && entries.length === 3 ? "" : svg(ic, 22)}${i === chosen ? `<span>${title}</span>` : ""}</div>`).join("")}</div>`;
const list = (items, sel, extra = "") => `<div class="list ${extra}">${items.map(([ic, title, value], i) => `<div class="choice ${i === sel ? "on " : ""}${ic === "sos" ? "emergency " : ""}${title.length > 13 ? "long" : ""}">${ic ? svg(ic, 21) : ""}${title}${value ? `<span class="end">${value}</span>` : ""}</div>`).join("")}</div>`;
const age = s => s < 60 ? "сейчас" : s < 3600 ? Math.floor(s / 60) + " мин" : Math.floor(s / 3600) + " ч";
const metric = document.createElement("canvas").getContext("2d");

export class Screen {
  constructor(n, send) {
    Object.assign(this, { n, send, view: "wait", sel: 0, pick: 1, pin: "", first: "", digit: 1, text: "", row: 2, col: -1, page: 0, at: 0, until: 0, prev: "chat", prevSel: 0, anim: "", vault: "", distress: "", agreed: "", asked: 0, far: null, relay: null, hops: 10, rssi: null, wifi: -99 });
    this.prefs = settings.map(() => 0);
    try {
      const old = JSON.parse(localStorage.getItem("cyber-link-screen-" + n));
      this.prefs = this.prefs.map((v, i) => settings[i][2][old?.[i]] === undefined ? v : old[i]);
    } catch { /* a private window: the look starts from the first colours */ }
  }
  go(view, sel = 0) { this.view = view; this.sel = sel; }
  home() { this.pick = this.notes.length ? [1, 0, 2][this.prefs[5]] : 1; this.go("chat"); }
  say(command) { this.send(`${this.n} console ${command}`); }

  // ---- what the firmware knows; called for every state of the bench
  update(r, now, rssi) {
    this.now = now;
    this.r = r;
    this.rssi = rssi;
    this.notes = r.notes.map(([id, mine, state, seconds, tries, text, hops]) => ({ id, mine, state, seconds, tries: clamp(tries, 3, 1), text, hops }));
    this.battery = /(\d+)%/.exec(r.lines[0])?.[1] ?? null;
    this.pod = !/не отвечает/.test(r.lines[1]);
    this.busy = this.notes.at(-1)?.mine && this.notes.at(-1).state === 0;
    this.fails = +(/Неверный PIN \((\d)/.exec(r.lines[2])?.[1] ?? 0);
    const before = this.view;
    if (r.vault !== this.vault || this.view === "wait") {
      this.vault = r.vault;
      this.pin = this.first = "";
      this.digit = 1;
      if (r.vault === "open") this.home();
      else this.go({ new: "newpin", locked: "lock", erased: "erased" }[r.vault]);
    }
    if (r.vault === "open") {
      if (r.sas && this.view !== "code" && this.view !== "agree") this.go("code"), this.agreed = "";
      if (!r.sas && (this.view === "code" || this.view === "agree")) this.go(r.paired ? "paired" : "rejected"), this.until = now + 4;
      if (this.view === "search" && now > this.asked + 3 && /не ответила|отменено/.test(r.lines[2])) this.go(/не ответила/.test(r.lines[2]) ? "noanswer" : "rejected");
      if (/ПОДМЕНА/.test(r.lines[2]) && ["search", "code", "agree", "rejected"].includes(this.view)) this.go("mitm");
      if (this.view === "paired" && (now > this.until || this.notes.length !== this.known)) this.home();
    }
    this.known = this.notes.length;
    if (r.distress && !this.distress) this.prev = this.view, this.prevSel = this.sel, this.go("incoming");
    this.distress = r.distress;
    if (this.view === "confirm" && now > this.until) this.go(this.prev, this.prevSel);
    if (r.beacon && this.view !== "beacon" && this.view !== "incoming" && now > this.asked + 8) this.go("beacon");
    if (!r.beacon && this.view === "beacon" && now > this.asked + 8) r.vault === "open" ? this.home() : this.go("lock");
    if (this.far !== null) {
      const done = (r.sf === 9) === this.far, refused = now > this.asked + settling || (now > this.asked + 1 && /Нужны свободный канал[^>]*>?\s*$/.test(r.console));
      if (done || refused) this.far = null, this.view === "switching" && (done ? this.go("menu", at.radio) : this.go("rangefail"));
    }
    if (this.relay !== null && (r.relay === this.relay || now > this.asked + 6)) this.relay = null;
    if (before !== this.view) this.anim = "arrive";
  }

  // ---- the knob and the buttons, already felt by the board
  event([what, step]) {
    const before = this.view;
    this.typing = false;
    if (what === "turn") for (let k = 0; k < Math.abs(step); k++) this.turn(Math.sign(step));
    else ({ ok: this.ok, hold: this.hold, back: this.back, backhold: this.back })[what].call(this);
    this.anim = before !== this.view ? "arrive" : what === "turn" ? "move" : "";
    this.step = what === "turn" ? step * 360 / 8 : 0;
  }
  turn(d) {
    const last = this.notes.length - 1;
    switch (this.view) {
      case "chat": if (this.pod && !this.busy && this.r.paired) this.pick = clamp(this.pick + d, 2, last >= 0 ? 0 : 1); break;
      case "code": case "pair": this.sel = clamp(this.sel + d, 1); break;
      case "quick": this.sel = clamp(this.sel + d, quick.length - 1); break;
      case "menu": this.sel = mod(this.sel + d, 8); break;
      case "mesh": this.sel = clamp(this.sel + d, 1); break;
      case "hops": this.hops = clamp(this.hops + d, 15, 1); break;
      case "radio": this.sel = mod(this.sel + d, 2); break;
      case "custom": this.sel = mod(this.sel + d, settings.length); break;
      case "setting": this.prefs[this.setting] = mod(this.prefs[this.setting] + d, settings[this.setting][2].length); break;
      case "lock": case "newpin": this.digit = mod(this.digit + d, 10); break;
      case "read": {
        const pages = k => paginate(this.notes[k].text).length, p = this.page + d;
        if (p < 0 && this.at) this.at--, this.page = pages(this.at) - 1;
        else if (p >= pages(this.at) && this.at < last) this.at++, this.page = 0;
        else this.page = clamp(p, pages(this.at) - 1);
        break;
      }
      case "compose": if (this.col < 0) this.row = mod(this.row + d, 9); else this.col = mod(this.col + d, 7); this.full = false; break;
      case "confirm": this.go(this.prev, this.prevSel); break;
    }
  }
  write(text) {
    if (this.busy || !text.trim() || !this.pod) return;
    this.say(text.trim());
    this.text = "";
    this.pick = 1;
    this.go("chat");
  }
  shorten() { this.text = [...this.text].slice(0, -1).join(""); this.full = false; }
  // The keyboard of the computer: letters and digits go straight in, true if they were of use.
  type(c) {
    if (!this.r?.light) return false;
    if (/^\d$/.test(c) && (this.view === "lock" || this.view === "newpin")) { this.digit = +c; this.ok(); this.anim = "move"; return true; }
    if (this.vault !== "open" || !this.r.paired || !this.pod) return false;
    if (["chat", "quick", "read", "menu"].includes(this.view)) Object.assign(this, { text: "", row: 2, col: -1, full: false }), this.go("compose"), this.anim = "arrive";
    if (this.view !== "compose" || (!this.text && c === " ")) return this.view === "compose";
    if (bytes(this.text + c) > 160) this.full = true;
    else this.text += c;
    this.col = -1;
    return this.typing = true;
  }
  rub() { // Backspace
    if (this.view === "compose" && this.text) return this.col = -1, this.shorten(), this.typing = true;
    return false;
  }
  enter() { // Enter right after typing sends the text
    if (this.view !== "compose" || !this.typing || !this.text.trim()) return false;
    this.write(this.text); // while the last message is on its way the text stays in the editor
    return true;
  }
  // What the PAIR button does now, for the label under the screen.
  backName() {
    if (this.view === "chat") return "Меню";
    if (this.view === "compose") return this.col >= 0 ? "Отмена" : this.text ? "Стереть" : "Назад";
    if (this.view === "lock" || this.view === "newpin") return "Стереть";
    return this.view === "code" ? "Отказ" : "Назад";
  }
  digits(done) {
    this.pin += this.digit;
    if (this.pin.length < 4) return;
    const pin = this.pin;
    this.pin = "";
    this.digit = 1;
    done(pin);
  }
  ok() {
    const last = this.notes.at(-1);
    switch (this.view) {
      case "chat":
        if (this.busy) return;
        if (!this.pod) return this.say("/hotswap");
        if (!this.r.paired) return this.go("pair");
        if (this.pick === 0) return this.at = Math.max(0, this.notes.length - (last.text.length > 26 ? 1 : 2)), this.page = 0, this.go("read");
        if (this.pick === 2) return Object.assign(this, { col: -1, row: 2, text: "", full: false }), this.go("compose");
        if (last?.state === 2) return this.write(last.text);
        if (last?.text.length > 46) return this.at = this.notes.length - 1, this.page = 0, this.go("read");
        return this.go("quick");
      case "read": {
        const m = this.notes[this.at];
        if (this.page + 1 < paginate(m.text).length) this.page++;
        else if (m.state === 2) this.write(m.text);
        else this.go("quick");
        break;
      }
      case "quick": this.write(quick[this.sel]); break;
      case "compose": {
        if (this.row === erase) { this.shorten(); break; }
        if (this.row === dispatch) { this.write(this.text); break; }
        if (this.col < 0) { this.col = 0; break; }
        const c = grid[this.row][this.col], draft = this.text + (!this.text || /[.!?] $/.test(this.text) ? c : c.toLowerCase());
        if (bytes(draft) > 160) { this.full = true; break; }
        Object.assign(this, { text: draft, col: -1, row: 2, full: false });
        break;
      }
      case "menu":
        // The chat says what is missing: the radio module or the pair.
        if (!this.pod && [at.radio, at.mesh, at.pair].includes(this.sel) || this.sel === at.radio && !this.r.paired) return this.home();
        [() => this.say("/lock"), () => this.go("phone"), () => this.say("/silent"), () => this.go("radio", +(this.r.sf === 9)), () => this.go("mesh"), () => this.go("pair"), () => this.ask(), () => this.go("custom")][this.sel]();
        break;
      case "radio": !!this.sel === (this.r.sf === 9) ? this.go("menu", at.radio) : this.range(!!this.sel); break;
      case "rangefail": this.range(this.r.sf !== 9); break;
      case "mesh":
        if (this.sel) this.hops = this.r.limit || 10, this.go("hops");
        else this.relay = !(this.relay ?? this.r.relay), this.asked = this.now, this.say("/mesh " + (this.relay ? "on" : "off"));
        break;
      case "hops": this.say("/mesh " + this.hops); this.go("mesh", 1); break;
      case "custom": this.setting = this.sel; this.old = this.prefs[this.sel]; this.go("setting"); break;
      case "setting": this.keep(true); break;
      case "pair": this.asked = this.now; this.say(this.sel ? "/pair radio" : "/pair prox"); this.go("search", this.sel); break;
      case "code": if (this.sel) this.say("/sas"), this.go("agree"); else this.send(this.n + " refuse"); break;
      case "search": if (!this.sel) this.byRadio(); break;
      case "rejected": case "noanswer": case "mitm": this.go("pair"); break;
      case "paired": this.home(); break;
      case "lock": this.digits(pin => this.say("/pin " + pin)); break;
      case "newpin":
        this.same = false;
        this.digits(pin => {
          if (!this.first) this.first = pin;
          else if (pin === this.first) this.same = true;
          else this.say(`/provision ${this.first} ${pin}`), this.first = "", this.same = false;
        });
        break;
      case "erased": this.first = this.pin = ""; this.go("newpin"); break;
      case "confirm": this.go(this.prev, this.prevSel); break;
      case "incoming": this.send(this.n + " heard"); this.go(this.prev, this.prevSel); break;
      case "phone": this.wifi = this.r.ap ? -99 : this.now; this.say("/wifi"); break;
      case "nosos": this.go(this.prev, this.prevSel); break;
    }
  }
  range(far) { this.far = far; this.asked = this.now; this.say("/range " + (far ? "far" : "near")); this.go("switching"); }
  back() {
    switch (this.view) {
      case "chat": if (!this.busy) this.go("menu", this.r.paired ? at.radio : at.pair); break;
      case "compose": this.full = false; if (this.col >= 0) this.col = -1; else if (this.text) this.shorten(); else this.home(); break;
      case "lock": this.pin = this.pin.slice(0, -1); break;
      case "newpin": if (this.pin) this.pin = this.pin.slice(0, -1); else this.first = ""; this.same = false; break;
      case "search": this.go("menu", at.pair); break; // the firmware gives up by itself after two minutes
      case "code": this.send(this.n + " refuse"); break;
      case "radio": case "rangefail": case "switching": this.go("menu", at.radio); break; // the radios finish the agreement by themselves
      case "mesh": this.go("menu", at.mesh); break;
      case "hops": this.go("mesh", 1); break;
      case "custom": this.go("menu", at.custom); break;
      case "setting": this.keep(false); break;
      case "pair": case "noanswer": case "mitm": this.go("menu", at.pair); break;
      case "phone": this.go("menu", at.phone); break;
      case "confirm": case "nosos": this.go(this.prev, this.prevSel); break;
      case "incoming": this.ok(); break;
      case "menu": case "quick": case "read": case "paired": case "rejected": this.home(); break;
    }
  }
  byRadio() { this.sel = 1; this.asked = this.now; this.say("/pair radio"); }
  hold() {
    if (this.view === "compose") return this.write(this.text);
    if (this.view === "confirm" || this.view === "beacon") {
      this.asked = this.now;
      this.send(this.n + " sos");
      return this.view === "confirm" ? this.go("beacon") : this.vault === "open" ? this.home() : this.go("lock");
    }
    if (["chat", "lock", "newpin", "menu", "quick", "read"].includes(this.view)) this.ask(); // needs neither a PIN nor a pair
  }
  ask() { this.prev = this.view; this.prevSel = this.sel; this.until = this.now + 5; this.go(this.pod ? "confirm" : "nosos"); }
  keep(save) {
    if (!save) this.prefs[this.setting] = this.old;
    try { localStorage.setItem("cyber-link-screen-" + this.n, JSON.stringify(this.prefs)); } catch { /* not remembered */ }
    this.go("custom", this.setting);
  }

  // ---- drawing, 172x320
  head(icon, title, right = "") { return `<div class="top">${svg(icon, 23)}${title}${right}</div>`; }
  // The level belongs to the last packet that this radio has read, the bars only make it easier to see.
  telemetry() {
    const b = this.battery === null ? null : clamp(+this.battery, 100), lost = !this.pod || this.notes.at(-1)?.state === 2, known = !lost && this.rssi !== null;
    const bars = known ? 1 + [-105, -95, -80].filter(t => this.rssi >= t).length : 0;
    const signal = bars ? `<i class="signal">${[1, 2, 3, 4].map(i => `<i style="height:${2 + 3 * i}px" class="${i <= bars ? "lit" : ""}"></i>`).join("")}</i>` : svg("sensors_off", 17);
    return `<div class="telemetry"><span class="${lost ? "bad" : ""}">${signal}${known ? String(Math.round(this.rssi)).replace("-", "−") : "—"} dBm</span><span class="${b !== null && b <= 15 ? "bad" : ""}">${b === null ? "—" : b + "%"}<i class="cell"><i style="width:${b ?? 0}%"></i></i></span></div>`;
  }
  status(m) {
    if (!m.mine) return svg("south_west", 17) + age(m.seconds) + (m.hops ? " · через " + m.hops : "");
    return [svg("sync", 17, "whirl") + `Передача ${m.tries}/3`, svg("done_all", 19) + (m.hops ? "Дошло через " + m.hops : "Доставлено"), svg("error_outline", 18) + "Нет ответа"][m.state];
  }
  bubble(m, compact) { return `<div class="bubble ${m.mine ? "mine " : ""}${compact ? "compact " : ""}${m.state === 2 ? "fail" : ""}"><h2>${safe(m.text)}</h2><div class="status">${this.status(m)}</div></div>`; }
  peer() { return "Рация " + (3 - this.n); }
  html() {
    const { r, sel } = this;
    if (!r?.light) return "";
    return `<div class="lcd ${this.anim}" data-view="${this.view}">${this.telemetry()}${this.body(r, sel)}</div>`;
  }
  body(r, sel) {
    switch (this.view) {
      case "chat": {
        const m = this.notes.at(-1), top = this.head("device", this.peer());
        if (!this.pod) return top + panel("Нет радио", "Проверьте крепление модуля.", stamp("sensors_off", true)) + bar([["refresh", "Проверить"]]);
        if (!r.paired) return /Восстанавливаю/.test(r.lines[2]) ? top + panel("Возвращаю связь", "Рации сами создают новые ключи.", stamp("sync")) + cap("Подождите", "")
          : top + panel("Нет пары", "Обменяйтесь ключами со второй рацией.", stamp("link_off")) + bar([["link", "Создать пару"]]);
        if (!m) return top + panel("Пока пусто", "Выберите фразу или наберите текст.", stamp("chat")) + bar([["reply", "Фразы"], ["edit", "Набрать"]], this.pick - 1);
        const old = this.notes.at(-2), pairOf = !this.prefs[2] && old && old.text.length < 26 && m.text.length < 27;
        const feed = `<div class="feed">${pairOf ? this.bubble(old, true) : ""}${this.bubble(m, false)}</div>`;
        if (this.busy) return top + feed + cap("Ждём ответ", "");
        return top + feed + bar([["history", "История"], m.state === 2 ? ["refresh", "Повтор"] : m.text.length > 46 ? ["mail_outline", "Читать"] : ["reply", "Ответить"], ["edit", "Набрать"]], this.pick);
      }
      case "read": {
        const m = this.notes[Math.min(this.at, this.notes.length - 1)], pages = paginate(m.text), p = clamp(this.page, pages.length - 1);
        return this.head("history", "История", count(this.at + 1, this.notes.length)) + `<div class="read"><div class="line">${svg(m.mine ? "north_east" : "south_west", 19)}${m.mine ? "Вы" : this.peer()}${pages.length > 1 ? count(p + 1, pages.length) : ""}</div><div class="pageText">${safe(pages[p])}</div><div class="status">${m.mine ? this.status(m) : age(m.seconds)}</div></div>` +
          cap(p < pages.length - 1 ? "Дальше" : m.state === 2 ? "Повторить" : "Ответить");
      }
      case "quick": return this.head("reply", "Ответ", count(sel + 1, quick.length)) + list(quick.map(t => [null, t]), sel) + cap("Отправить");
      case "compose": {
        const how = bytes(this.text);
        return this.head("edit", "Текст", `<span class="pager ${how >= 159 ? "invalid" : ""}">${how}/160</span>`) + `<div class="editBox"><div class="draft">${safe(this.text)}</div></div><div class="kb">` +
          grid.map((line, i) => `<div class="keys ${this.row === i ? "chosen " + (this.col < 0 ? "sel" : "") : ""}">${[...line].map((c, j) => `<span class="${this.row === i && this.col === j ? "sel" : ""}">${c === " " ? svg("space_bar", 17) : c}</span>`).join("")}</div>`).join("") +
          `<div class="keys acts ${this.text ? "" : "idle"}"><span class="${this.row === erase ? "sel" : ""}">${svg("backspace", 14)}Стереть</span><span class="${this.row === dispatch ? "sel" : ""}">${svg("send", 13)}Отправить</span></div></div>` +
          cap(this.busy ? "Прошлое ещё в пути" : this.full ? "Лимит 160 байт" : this.row === erase ? "Стереть букву" : this.row === dispatch ? "Отправить" : this.col < 0 ? "Выбрать ряд" : "Ввести букву", this.full || this.busy ? "" : "OK");
      }
      case "menu": {
        const far = this.far ?? r.sf === 9, items = [["lock", "Закрыть"], ["phone_android", "Телефон"], [r.silent ? "volume_off" : "volume_up", "Звук", r.silent ? "Выкл" : "Вкл"], ["cell_tower", "Радио", far ? "Дальн." : "Обычн."], ["hub", "Сеть", this.relay ?? r.relay ? "Вкл" : "Выкл"], ["link", "Новая пара"], ["sos", "Маяк"], ["palette", "Стиль"]];
        const top = this.head("tune", "Меню", count(sel + 1, items.length));
        if (this.prefs[1]) return top + list(items, sel, "dense") + cap("Выбрать");
        const nodes = items.map(([icon], i) => {
          const a = (i - sel) * 2 * Math.PI / items.length;
          return `<i class="sat ${i === sel ? "active" : ""}" style="left:${(80 + 61 * Math.sin(a)).toFixed(1)}px;top:${(80 - 61 * Math.cos(a)).toFixed(1)}px">${svg(icon, 22)}</i>`;
        }).join("");
        const notes = ["Блокировка", r.ap ? "Wi-Fi включён" : "Wi-Fi выключен", r.silent ? "Выключен" : "Включён", this.far !== null ? "Договариваюсь" : far ? "Дальний" : "Обычный", this.relay ?? r.relay ? `До ${r.limit} раций` : "Не помогаю", "Обмен ключами", "Открытый эфир", "Настроить"];
        return top + `<div class="rotary"><div class="orbit">${nodes}<b>${svg(items[sel][0], 39)}</b></div><strong>${items[sel][1]}</strong><small>${notes[sel]}</small></div>` + cap("Выбрать");
      }
      case "radio": {
        return this.head("cell_tower", "Радио") + `<div class="rotary"><div class="tuner ${sel ? "longRange" : ""}">${marks}<b><i></i>${svg("cell_tower", 44)}</b></div><strong>${sel ? "Дальний" : "Обычный"}</strong><small>${sel ? "Больше дальность" : "Быстрее передача"}</small><div class="stops"><span class="${sel ? "" : "lit"}"></span><span class="${sel ? "lit" : ""}"></span></div></div>` + cap(!!sel === (r.sf === 9) ? "Готово" : "Применить");
      }
      case "switching": return this.head("cell_tower", "Радио") + panel("Ждём рацию " + (3 - this.n), "Она тоже должна сменить режим.", stamp("sync"), meter(this.now - this.asked, settling)) + cap("Назад", "PAIR");
      case "rangefail": return this.head("cell_tower", "Радио") + panel("Режим прежний", `Рация ${3 - this.n} не ответила. Она далеко или занята.`, stamp("sync_problem", true)) + bar([["refresh", "Ещё раз"]]);
      case "mesh": {
        const on = this.relay ?? r.relay;
        return this.head("hub", "Сеть") + panel("Через соседей", on ? "Вы передаёте чужие сообщения." : "Чужие сообщения вы не передаёте.", stamp("hub")) + list([["groups", "Помогать", on ? "Вкл" : "Выкл"], ["route", "Предел", String(r.limit || "—")]], sel, "sas split");
      }
      case "hops": return this.head("route", "Предел") + `<div class="rotary"><div class="tuner limit">${marks}<b><i style="transform:rotate(${(this.hops - 1) * 240 / 14 - 120}deg)"></i><span>${this.hops}</span></b></div><strong>По пути</strong><small>Одинаково на обеих</small></div>` + cap("Сохранить");
      case "custom": return this.head("palette", "Стиль") + list(settings.map(([ic, t, all], i) => [ic, t, all[this.prefs[i]]]), sel, "styleList") + cap("Изменить");
      case "setting": {
        const i = this.setting, [ic, title, all] = settings[i], now = this.prefs[i];
        const look = i === 0 ? `<div class="swatch">${schemes.map((_, j) => `<i style="background:var(--c${j})">${j === now ? svg("check", 21) : ""}</i>`).join("")}</div>` : i === 1 ? stamp(now ? "format_list_bulleted" : "tune") : i === 5 ? stamp(["reply", "history", "edit"][now])
          : `<div class="feed">${this.prefs[2] ? "" : this.bubble({ text: "Вы уже там?", mine: true, state: 1 }, true)}${this.bubble({ text: "Да, ждём у моста.", seconds: 90 }, false)}</div>`;
        return this.head(ic, title) + `<div class="sample">${look}</div><div class="picker">${svg("chevron_left")}${all[now]}${svg("chevron_right")}</div>` + cap("Сохранить");
      }
      case "phone": {
        if (!r.ap && this.now > this.wifi + 5) return this.head("wifi_off", "Телефон") + panel("Wi-Fi выключен", "Включите, чтобы подключить телефон.", stamp("phone_android")) + bar([["wifi", "Включить"]]);
        if (!r.ap || !r.code) return this.head("wifi", "Телефон") + panel("Включаю Wi-Fi", "Сеть появится через секунду.", stamp("wifi")) + cap("Назад", "PAIR");
        const cells = [...r.code].map((dark, k) => dark === "1" ? `M${k % 33} ${Math.floor(k / 33)}h1v1h-1z` : "").join("");
        return this.head("wifi", "Телефон") + `<div class="panel wifi"><div class="qr"><svg viewBox="0 0 33 33" shape-rendering="crispEdges"><path fill="#000" d="${cells}"/></svg></div><p>${safe(r.ssid)}<br>${safe(r.pass)}</p></div>` + cap("Выключить");
      }
      case "lock": case "newpin": {
        // A new code has to be remembered, so its digits stay readable.
        const fresh = this.view === "newpin", slots = `<div class="pins">${[0, 1, 2, 3].map(i => `<i class="${i < this.pin.length ? fresh ? "shown" : "full" : i === this.pin.length ? "next" : ""}">${fresh ? this.pin[i] ?? "" : ""}</i>`).join("")}</div>`;
        const dial = `<div class="dial">${[-2, -1, 0, 1, 2].map(i => i ? `<span>${mod(this.digit + i, 10)}</span>` : `<b>${this.digit}</b>`).join("")}</div>`;
        const warn = /Замените CR2032|Зарядите АКБ/.exec(r.lines[2])?.[0];
        const note = fresh ? this.same ? '<p class="invalid">Нужен другой,<br>не как первый</p>' : this.first ? "<p>Введёте его,<br>и ключи сотрутся</p>" : r.why === "BATTERIES_EMPTY" && !this.pin ? "<p>Батареи сели,<br>рация как новая</p>" : "<p>Им вы открываете<br>рацию</p>"
          : warn && !this.fails ? `<p class="invalid">${warn}</p>` : this.fails ? `<p class="invalid">Ошибка · ещё ${5 - this.fails} из 5<br>Затем сброс</p>` : r.unread ? "<p>Новое сообщение</p>" : "<p>4 цифры</p>";
        return (fresh ? this.head("pin", "Новый PIN", count(this.first ? 2 : 1, 2)) : this.head("lock", "Замок")) + `<div class="panel"><h2>${fresh ? this.first ? "Второй PIN" : "Первый PIN" : "Введите PIN"}</h2>${slots}${dial}${note}</div>` + cap("Ввести цифру");
      }
      case "erased": return this.head("lock", "Сброс") + panel("Ключи стёрты", (erasedBy[r.why] ?? "Корпус вскрыт") + ". Начните заново.", stamp("key", true)) + bar([["pin", "Создать PIN"]]);
      case "pair": return this.head("link", "Пара") + panel("Вторая рация", "Выберите такой же режим на ней.", stamp("device")) + list([["sensors", "Рядом"], ["cell_tower", "По радио"]], sel, "sas");
      case "search": {
        const top = this.head("key", "Ключи"), late = this.now - this.asked > (sel ? 20 : 8);
        if (sel) return top + (late ? panel("Не слышу рацию", "Включите «По радио» и на второй рации.", stamp("sensors_off", true)) : panel("Обмен ключами", "Жду ответ второй рации по 433 МГц.", stamp("cell_tower"))) + cap("Отмена", "PAIR");
        return top + (late ? panel("Не слышу рацию", "Начните обмен на обеих рациях, до полуметра.", stamp("sensors_off", true)) + cap("Обмен по радио") : panel("Обмен ключами", "Держите рации рядом, до полуметра.", stamp("sensors")) + cap("Отмена", "PAIR"));
      }
      case "code": case "agree": {
        const [a, b] = r.sas.split("-");
        const top = this.head("key", "Сверка") + `<div class="panel"><div class="digits"><span>${a}</span><span>${b}</span></div><p>${this.view === "code" ? "Коды совпали?" : "Ждём вторую рацию"}</p></div>`;
        return this.view === "code" ? top + list([["close", "Нет"], ["done", "Да"]], sel, "sas") : top + cap("Код подтверждён", "");
      }
      case "paired": return this.head("link", "Пара") + panel("Пара создана", this.peer(), stamp("check")) + bar([["chat", "К чату"]]);
      case "noanswer": return this.head("link_off", "Пара") + panel("Нет ответа", "Начните обмен ключами на обеих рациях.", stamp("sensors_off", true)) + bar([["refresh", "Повторить"]]);
      case "mitm": return this.head("gpp_maybe", "Пара") + panel("Подмена ключа", "Кто-то вмешался. Повторите рядом, а не по радио.", stamp("report_problem", true)) + bar([["refresh", "Повторить"]]);
      case "nosos": return alertHead("Не запущен") + panel("Нет радио", "Проверьте модуль и повторите.", stamp("sensors_off", true)) + cap("Назад");
      case "rejected": return this.head("link_off", "Пара") + panel("Пара не создана", "Повторите обмен ключами на обеих рациях.", stamp("close", true)) + bar([["refresh", "Повторить"]]);
      case "confirm": { const left = Math.max(0, this.until - this.now); return alertHead("Включить маяк?") + panel("Открытый эфир", "Сигнал доступен всем рядом.", "", meter(left, 5) + `<p>Отмена через ${Math.ceil(left)} с</p>`, "sos") + cap("Удержите OK ещё раз", ""); }
      case "beacon": return alertHead("Маяк включён") + panel("", "Повтор каждые 30 секунд", stamp("sensors", true), `<p>Передач · ${Math.ceil(r.beacons / 2)}</p>`, "sos") + cap("Стоп", "Держать OK");
      case "incoming": return alertHead("Входящий") + panel("Отправитель не проверен", safe(r.distress.slice(0, 40)), stamp("gpp_maybe", true)) + bar([["done", "Понятно"]]);
      default: return panel("Cyber Link", "Включаюсь", stamp("device"));
    }
  }
  skin(node) {
    Object.assign(node.dataset, { theme: schemes[this.prefs[0]], cut: this.prefs[3], black: this.prefs[4], big: this.prefs[2] });
    node.style.setProperty("--step", (this.step ?? 0) + "deg");
  }
}

// Page breaks are measured with the typeface of the screen, nothing is cut off.
const pageCache = new Map();
function paginate(text) {
  if (pageCache.has(text)) return pageCache.get(text);
  metric.font = "550 21px RF";
  const lines = [], pages = [];
  let l = "";
  for (const token of text.split(/(\s+)/)) {
    if (!token) continue;
    if (l && metric.measureText(l + token).width > 139) lines.push(l.trimEnd()), l = "";
    if (!l && !token.trim()) continue;
    for (const c of token) {
      if (metric.measureText(l + c).width > 139) lines.push(l), l = "";
      l += c;
    }
  }
  if (l || !lines.length) lines.push(l);
  for (let i = 0; i < lines.length; i += 6) pages.push(lines.slice(i, i + 6).join("\n"));
  pageCache.set(text, pages);
  return pages;
}

// Makes the last message as large as it fits: whole words first, then the height.
function fit(el, big) {
  const feed = el.querySelector(".feed");
  if (!feed) return;
  const hero = feed.lastElementChild.querySelector("h2"), full = big ? 31 : 26;
  metric.font = "630 26px RF";
  const longest = Math.max(...hero.textContent.split(/\s+/).map(w => metric.measureText(w).width));
  hero.style.fontSize = clamp(Math.floor(full * 132 / longest), full, 18) + "px";
  const range = document.createRange(); // a word that is broken in two gets smaller letters
  for (const title of feed.querySelectorAll("h2")) {
    const split = () => [...title.textContent.matchAll(/\S+/g)].some(m => {
      range.setStart(title.firstChild, m.index);
      range.setEnd(title.firstChild, m.index + m[0].length);
      return range.getClientRects().length > 1;
    });
    for (let size = parseInt(getComputedStyle(title).fontSize); size > 17 && split(); size--) title.style.fontSize = size - 1 + "px";
  }
  if (feed.scrollHeight > feed.clientHeight && feed.childElementCount > 1) feed.firstElementChild.remove();
  for (let i = parseInt(hero.style.fontSize) - 1; i >= 18 && feed.scrollHeight > feed.clientHeight; i--) hero.style.fontSize = i + "px";
  for (let t = hero.textContent; t.length && feed.scrollHeight > feed.clientHeight;) t = t.slice(0, -1), hero.textContent = t.trimEnd() + "…";
}

// Every screen is laid out once off the page, then shown in the panel and drawn into the texture of the 3D model.
let sheet = "";
export async function loadSkin() {
  const [css, font] = await Promise.all([fetch("screen.css").then(r => r.text()), fetch("fonts/RobotoFlex-Screen.woff").then(r => r.arrayBuffer())]);
  let raw = "";
  for (const b of new Uint8Array(font)) raw += String.fromCharCode(b);
  sheet = `@font-face{font-family:RF;src:url(data:font/woff;base64,${btoa(raw)}) format("woff");font-weight:100 1000;font-stretch:25% 151%}` + css.replace(/animation:[^;}]*/g, "animation:none");
  await Promise.all(["500 17px RF", "630 26px RF"].map(f => document.fonts.load(f, "Привет 123")));
  pageCache.clear();
}
const bench = document.createElement("div");
bench.className = "skin offstage";
export function show(screen, face, canvas) {
  if (!bench.isConnected) document.body.append(bench);
  const html = screen.html(), look = screen.prefs.join() + html;
  if (face.dataset.look === look) return;
  face.dataset.look = look;
  screen.skin(bench);
  screen.skin(face);
  bench.innerHTML = html;
  const el = bench.firstElementChild;
  if (el) fit(el, screen.prefs[2]);
  face.innerHTML = bench.innerHTML;
  const pen = canvas.getContext("2d"), turn = canvas.turn = (canvas.turn ?? 0) + 1;
  if (!el) {
    pen.fillStyle = "#000";
    pen.fillRect(0, 0, canvas.width, canvas.height);
    return;
  }
  el.className = "lcd";
  const attributes = Object.entries(bench.dataset).map(([k, v]) => `data-${k}="${v}"`).join(" ");
  const text = `<svg xmlns="http://www.w3.org/2000/svg" width="344" height="640" viewBox="0 0 172 320"><foreignObject width="172" height="320"><div xmlns="http://www.w3.org/1999/xhtml" class="skin" ${attributes}><style>${sheet}</style>${new XMLSerializer().serializeToString(el)}</div></foreignObject></svg>`;
  const image = new Image();
  image.src = "data:image/svg+xml;charset=utf-8," + encodeURIComponent(text);
  const paint = () => { if (canvas.turn === turn) pen.drawImage(image, 0, 0, canvas.width, canvas.height); };
  image.decode().then(() => { paint(); setTimeout(paint, 180); }).catch(e => console.error("screen picture", e)); // the second time its font is surely ready
}
