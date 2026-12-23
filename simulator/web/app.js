// The window of the bench: reads the state eight times a second and sends short commands.
import { glyphs } from "./lcd-font.js";
import { createPlan } from "./plan.js";
import { story } from "./story.js";
import qrcode from "./vendor/qrcode.js";
import { Screen, loadSkin, show } from "./screen.js";

const $ = id => document.getElementById(id);
// Every text reaches the page as text, never as markup.
function make(tag, props = {}, ...children) {
  const node = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) k.startsWith("on") ? node.addEventListener(k.slice(2), v) : k in node ? node[k] = v : node.setAttribute(k, v);
  node.append(...children);
  return node;
}
const put = (node, text) => { if (node.textContent !== text) node.textContent = text; };
const press = (node, on) => node.setAttribute("aria-pressed", on);
const icon = path => {
  const node = document.createElementNS("http://www.w3.org/2000/svg", "svg"), line = document.createElementNS("http://www.w3.org/2000/svg", "path");
  node.setAttribute("viewBox", "0 0 16 16");
  node.setAttribute("aria-hidden", "true");
  line.setAttribute("d", path);
  node.append(line);
  return node;
};
const wait = ms => new Promise(done => setTimeout(done, ms));

let board, state = null, stage = null, plan = null, shown = 1, view = "place", tab = "story", picked = null, report = null, level = 0;
let paint = "volt", under = false, flat = false, shorting = false, firstHole = null, opened = 0, step = -1;
const angle = [0, 0, 0], held = {}, lids = [false, false, false], closing = [];
let modern = true; // the newer screen or the one that the firmware draws itself
try { modern = localStorage.getItem("cyber-link-modern") !== "0"; } catch { /* the newer one */ }

const page = Math.random().toString(36).slice(2) + Date.now().toString(36); // the bench listens to one page at a time
const post = (path, body = "") => fetch(path, { method: "POST", body, headers: { "X-Page": page } });
async function act(command) {
  if (state?.steers === false) return;
  const reply = await post("/api/do", command);
  put($("problem"), reply.ok || reply.status === 409 ? "" : (await reply.json()).error || "Команда не выполнена");
}
const mine = command => act(shown + " " + command);
const radio = () => state.radios[shown - 1];

const comma = (x, digits) => x.toFixed(digits).replace(".", ",");
const whole = x => String(Math.round(x)).replace("-", "−");
const volts = v => v == null ? "нет контакта" : comma(v, Math.abs(v) < 10 ? 2 : 1) + " В";
const amps = x => { const a = Math.abs(x); return a >= 0.1 ? comma(a, 2) + " А" : a >= 1e-3 ? comma(a * 1e3, 1) + " мА" : a >= 1e-6 ? comma(a * 1e6, 1) + " мкА" : "0"; };
const metres = d => d < 1 ? Math.round(d * 100) + " см" : d < 1000 ? Math.round(d) + " м" : comma(d / 1000, d < 10000 ? 1 : 0) + " км";
const holeName = h => "ABCDEFGHIJKLMNOPQRSTUVWX"[Math.floor(h / 18)] + String(h % 18 + 1).padStart(2, "0");
const ranges = [[-0.3, "#b48cff", "ниже нуля"], [0.3, "#66788c", "земля"], [1.5, "#3fc1b0", "до 1,5 В"], [2.9, "#f4d35e", "до 2,9 В"], [3.7, "#f08a3c", "3,3 В"], [5.6, "#ff4a22", "5 В"], [1e9, "#ff4fd8", "выше 5,6 В"]];
const colour = v => v == null ? "#5a4a26" : ranges.find(r => v < r[0])[1];
const netOf = {};

// ---------------------------------------------------------------- screens: pixel for pixel as display.cpp draws them
const tints = ["#ebebeb", "#8c96a0", "#50c8ff", "#5adc6e", "#ff5a50", "#ffc83c"];
function drawScreen(pen, r) {
  pen.setTransform(2, 0, 0, 2, 0, 0);
  pen.fillStyle = "#000";
  pen.fillRect(0, 0, 172, 320);
  if (!r.light) return;
  const letter = (c, x, y) => {
    const dots = glyphs[c.codePointAt(0)];
    if (dots) for (let row = 0; row < 13; row++) {
      const bits = parseInt(dots.substr(row * 2, 2), 16);
      for (let k = 0; k < 6; k++) if (bits & (32 >> k)) pen.fillRect(x + k, y + row, 1, 1);
    }
  };
  const line = (text, y, tint) => {
    pen.fillStyle = tints[tint] ?? tints[0];
    const narrow = [...text].length * 6 > 172; // long prompts have narrow spaces
    let x = 0;
    for (const c of text) {
      letter(c, x, y);
      x += c === " " && narrow ? 3 : 6;
    }
  };
  if (r.qr) {
    pen.fillStyle = tints[0];
    pen.fillRect(4, 40, 164, 164);
    pen.fillStyle = "#000";
    [...r.code].forEach((dark, k) => { if (dark === "1") pen.fillRect(4 + (k % 33 + 4) * 4, 40 + (Math.floor(k / 33) + 4) * 4, 4, 4); });
    line("Наведите камеру телефона", 8, 2);
    line("Сеть: " + r.ssid, 214, 0);
    line(r.pass, 227, 0);
    return;
  }
  r.lines.forEach((text, k) => line(text, k * 13, r.tints[k]));
  pen.fillStyle = tints[1];
  pen.fillRect(0, 53, 172, 1);
  r.rows.forEach((text, k) => line(text, 56 + k * 13, r.rowtints[k]));
}

function key(n, name, down) {
  if (down === !!held[n + name]) return;
  held[n + name] = down;
  // The firmware ignores presses shorter than 35 ms.
  if (name === "panic") lid(n, true);
  if (down) act(`${n} ${name} 1`);
  else setTimeout(() => act(`${n} ${name} 0`), 90);
}
function turn(n, clicks) {
  angle[n] -= clicks * Math.PI / 10;
  act(`${n} turn ${clicks}`);
}

// PANIC lies under a cover: the first press opens it, the second one reaches the button.
function lid(n, open) {
  lids[n] = open;
  clearTimeout(closing[n]);
  if (open) closing[n] = setTimeout(() => lid(n, false), 7000);
  const b = units?.[n - 1].panic;
  if (b) put(b, open ? "Стереть" : "PANIC"), b.classList.toggle("open", open);
}
let units = null;
units = [1, 2].map(n => {
  const screen = make("canvas", { width: 344, height: 640, role: "img", ariaLabel: "Экран рации " + n }), face = make("div", { className: "skin face", role: "img", ariaLabel: "Экран рации " + n });
  const hold = (inside, name, props = {}) => {
    const b = make("button", props, inside);
    const start = () => name === "panic" && !lids[n] ? lid(n, true) : key(n, name, true);
    b.addEventListener("pointerdown", e => { b.setPointerCapture(e.pointerId); start(); });
    for (const e of ["pointerup", "pointercancel", "blur"]) b.addEventListener(e, () => key(n, name, false));
    b.addEventListener("keydown", e => { if (e.key === " " || e.key === "Enter") { e.preventDefault(); if (!e.repeat) start(); } });
    b.addEventListener("keyup", () => key(n, name, false));
    return b;
  };
  const power = make("span", { className: "power num" });
  const phone = make("a", { target: "_blank", rel: "noopener", textContent: "Чат с телефона" });
  const card = make("section", { className: "radio" },
    make("header", {}, make("h2", {}, make("button", { textContent: "Рация " + n, onclick: () => choose(n) })), power), screen, face,
    make("div", { className: "keys" },
      make("button", { ariaLabel: "Повернуть ручку влево", onclick: () => turn(n, -1) }, icon("M11 2v12L3.5 8z")), hold("OK", "knob", { title: "Нажать ручку" }),
      make("button", { ariaLabel: "Повернуть ручку вправо", onclick: () => turn(n, 1) }, icon("M5 2v12l7.5-6z")),
      hold("Меню", "pair", { title: "Кнопка PAIR (BOOT): меню или назад" }), make("button", { textContent: "Сброс", onclick: () => act(n + " reset") }), hold("PANIC", "panic", { className: "panic", title: "Сначала откроется крышка, второе нажатие сотрёт ключи" })),
    phone);
  let wheel = 0;
  card.querySelector(".keys").addEventListener("wheel", e => {
    e.preventDefault();
    wheel += e.deltaY;
    if (Math.abs(wheel) >= 60) turn(n, Math.sign(wheel)), wheel = 0;
  }, { passive: false });
  $("radios").append(card);
  return { card, power, phone, screen, face, panic: card.querySelector(".panic"), back: card.querySelectorAll(".keys button")[3], pen: screen.getContext("2d"), look: new Screen(n, act) };
});
function choose(n) {
  shown = n;
  picked = firstHole = null;
  stage?.pick(null);
  panel();
}

// ---------------------------------------------------------------- sound
let speaker = null, heardUntil = 0;
$("mute").onclick = () => {
  if (speaker) speaker.close(), speaker = null;
  else speaker = new AudioContext();
  press($("mute"), !!speaker);
};
function play(sound) {
  if (!speaker) return;
  heardUntil = Math.max(heardUntil, speaker.currentTime + 0.05);
  for (const [hz, ms] of sound) {
    if (hz) {
      const tone = new OscillatorNode(speaker, { type: "square", frequency: hz }), volume = new GainNode(speaker, { gain: 0.05 });
      tone.connect(volume).connect(speaker.destination);
      tone.start(heardUntil);
      tone.stop(heardUntil + ms / 1000);
      heardUntil += ms / 1000;
    } else if (heardUntil < speaker.currentTime + 0.2) {
      heardUntil += Math.min(ms, 100) / 1000;
    }
  }
}

// ---------------------------------------------------------------- views and the strip below them
const views = { place: "Местность", radio: "Рация", board: "Плата" };
let refreshStrip = () => {};
function choice(options, current, pick, label) {
  const box = make("div", { className: "switch", role: "group", ariaLabel: label });
  const draw = now => box.replaceChildren(...Object.entries(options).map(([k, name]) => make("button", { textContent: name, "aria-pressed": String(now) === k, onclick: () => { pick(k); draw(k); } })));
  draw(current);
  box.draw = draw;
  return box;
}
const viewSwitch = choice(views, view, v => look(v), "Что показать");
$("views").append(...viewSwitch.childNodes);
function look(next) {
  view = next;
  [...$("views").children].forEach((b, k) => press(b, Object.keys(views)[k] === view));
  stage?.look(view);
  showPlan();
  strip();
}
[...$("views").children].forEach((b, k) => { b.onclick = () => look(Object.keys(views)[k]); });
function showPlan() {
  const on = view === "board" && (flat || !stage);
  $("plan").toggleAttribute("hidden", !on);
  $("stage").style.visibility = on ? "hidden" : "visible";
}

const fact = name => {
  const value = make("dd"), title = make("dt", { textContent: name }), box = make("div", {}, title, value);
  return { box, name(text) { put(title, text); }, set(text, kind = "") { put(value, text); if (box.className !== kind) box.className = kind; } };
};
const facts = (...list) => make("dl", { className: "facts" }, ...list.map(f => f.box));
const slider = (name, props, send, text) => {
  const bar = make("input", { type: "range", ...props }), out = make("output");
  bar.oninput = () => send(+bar.value);
  return { box: make("label", {}, name, bar, out), set(at, value) { if (document.activeElement !== bar) bar.value = at; put(out, value ?? text(at)); } };
};

function strip() {
  const box = $("strip");
  if (view === "place") {
    const place = choice({ 0: "Горы", 1: "Поле", 2: "Лес", 3: "Город" }, state?.place ?? 1, k => act("0 place " + k), "Местность");
    const far = slider("Расстояние", { min: -1, max: 5, step: 0.02 }, x => act("0 distance " + 10 ** x));
    const tall = slider("Высота раций", { min: 0, max: 1.6, step: 0.02 }, x => act("0 height " + Math.max(1.5, 10 ** x)));
    const noise = slider("Помехи", { min: 0, max: 40, step: 1 }, x => act("0 noise " + x));
    const between = slider("Плат посередине", { min: 0, max: 15, step: 1 }, x => act("0 stations " + x), x => String(x));
    const loss = fact("Затухание"), rssi = fact("Сигнал"), margin = fact("Запас"), last = fact("Последний пакет"), power = fact("Мощность");
    const fall = make("canvas", { id: "fall", role: "img", ariaLabel: "Спектр принятого пакета" }), legend = make("div", { className: "legend" });
    box.replaceChildren(make("div", { className: "line" }, place, far.box, between.box, tall.box, noise.box), make("div", { className: "line" }, facts(loss, rssi, margin, power, last)), fall, legend);
    let was = state?.place;
    refreshStrip = () => {
      drawFall(fall, legend);
      if (was !== state.place) place.draw(was = state.place);
      far.set(Math.log10(state.distance), metres(state.distance));
      tall.set(Math.log10(state.height), comma(state.height, 1) + " м");
      noise.set(state.noise, "+" + state.noise + " дБ");
      between.set(state.stations.length);
      // With pods in the middle the numbers are about two neighbours.
      const near = state.stations.length > 0, room = near ? state.paceMargin : state.margin;
      loss.name(near ? "Между соседями" : "Затухание");
      loss.set(near ? metres(state.pace) : Math.round(state.path) + " дБ");
      rssi.set(whole(near ? state.paceLevel : state.level) + " дБм");
      margin.set((room > 0 ? "+" : "−") + Math.abs(Math.round(room)) + " дБ", room > 6 ? "" : room > 0 ? "weak" : "bad");
      const p = lastPacket(), own = state.air.findLast(x => x[2] && x[3] !== GOT);
      power.set(own ? milliwatts(own[11]) + " мВт" : "…");
      last.set(p ? `${kinds[p[3]] ?? "пакет"}, ${p[4]} байт` + (p[2] ? "" : ", 2,4 ГГц") + (p[7] ? ", потерян" : "") : "ещё не было", p?.[7] ? "bad" : "");
    };
  } else if (view === "radio") {
    const parts = choice({ 0: "Собрана", 1: "Разобрана" }, opened, k => { opened = +k; stage?.open(opened); }, "Корпус");
    const v5 = fact("Шина 5 В"), v33 = fact("Шина 3,3 В"), use = fact("Ток от MT3608"), cell = fact("Батарея"), hours = fact("Хватит на"), heat = fact("Плата C6");
    box.replaceChildren(make("div", { className: "line" }, parts, make("span", { className: "note", textContent: "Ручку можно крутить колесом и нажимать прямо на модели. Крышка PANIC открывается щелчком, под ней кнопка." })), make("div", { className: "line" }, facts(v5, v33, use, cell, hours, heat)));
    const c6 = board.parts.findIndex(p => p.id === "J_C6");
    refreshStrip = () => {
      const r = radio(), hot = state.parts[c6][6];
      v5.set(volts(r.v5), r.v5 < 4.3 ? "bad" : "");
      v33.set(volts(r.v33), r.v33 < 3.1 ? "bad" : "");
      use.set(amps(r.amp));
      cell.set(`${Math.round(Math.max(0, r.charge) * 100)} %, ${volts(r.battery)}`, r.charge < 0.1 ? "weak" : "");
      hours.set(!r.pack ? "блок снят" : r.hours > 0 ? `${Math.round(r.hours)} ч` : "…");
      heat.set(Math.round(hot) + " °C", hot > 85 ? "bad" : "");
    };
  } else {
    const mode = choice({ volt: "Напряжение", amp: "Ток", heat: "Нагрев" }, paint, k => { paint = k; stage?.paint(k); legend(); }, "Что показать на плате");
    const side = choice({ 0: "Детали", 1: "Пайка" }, +under, k => { under = k === "1"; stage?.side(under); plan.turn(under); }, "Сторона платы");
    const drawing = choice({ 0: "3D", 1: "Чертёж" }, +flat, k => { flat = k === "1"; showPlan(); }, "Вид");
    const short = make("button", { textContent: "Замкнуть отверстия", "aria-pressed": shorting, onclick: () => { shorting = !shorting; firstHole = null; press(short, shorting); hint(); } });
    const note = make("div", { className: "legend" }), scope = make("canvas", { id: "scope", role: "img", ariaLabel: "Осциллограмма" }), names = make("div", { className: "legend" });
    const legend = () => note.replaceChildren(...(paint === "volt" ? ranges.map(([, c, name]) => make("span", {}, dot(c), name)) :
      [paint === "amp" ? "Точки бегут по направлению тока, чем он больше, тем быстрее и краснее. Плата просвечивает." : "Синие детали холодные, оранжевые от 60 °C, красные от 100 °C."]));
    const hint = () => shorting ? note.replaceChildren(firstHole === null ? "Выберите первое отверстие." : `Первое отверстие ${holeName(firstHole)}, выберите второе.`) : legend();
    strip.hint = hint;
    box.replaceChildren(make("div", { className: "line" }, mode, side, ...(stage ? [drawing] : []), short, make("button", { textContent: "Починить плату", onclick: () => mine("repair") })), make("div", { className: "line" }, note), scope, names);
    legend();
    refreshStrip = () => drawScope(scope, names);
  }
  if (state) refreshStrip();
  stage?.resize();
}
const dot = c => { const i = make("i"); i.style.background = c; return i; };

// What the receiver hears: every slanted line is one chirp of the last packet, its start is the number it carries.
let fallen = "";
const GOT = 0xEC, milliwatts = dbm => comma(10 ** (dbm / 10), 0);
const lastPacket = () => state.air.findLast(p => p[3] !== GOT) ?? state.air.at(-1);
const whose = place => place > 2 ? "плата " + (place - 2) : "рация " + place, of = place => place > 2 ? "платы " + (place - 2) : "рации " + place;
function drawFall(canvas, legend) {
  const p = state.air.at(-1), W = Math.round(canvas.clientWidth * devicePixelRatio), H = Math.round(canvas.clientHeight * devicePixelRatio), mark = [p, W, H].join();
  if (!W || mark === fallen && canvas.dataset.done) return;
  fallen = mark;
  canvas.dataset.done = 1;
  canvas.width = W;
  canvas.height = H;
  const pen = canvas.getContext("2d");
  pen.fillStyle = "#0c0d10";
  pen.fillRect(0, 0, W, H);
  if (!p) return void legend.replaceChildren("Здесь появится спектр первого пакета.");
  if (!p[2]) return void legend.replaceChildren(`Обмен ключами на 2,4 ГГц: рация ${p[1]} передала ${p[4]} байт, уровень ${whole(p[5])} дБм. ${p[7] ? "Нужно не слабее −45 дБм, то есть до полуметра." : "Рации рядом, пакет принят."}`);
  const [, from, sf, kind, size, , snr, lost, fade, to] = p, sent = state.chirps, heard = state.heard, top = 2 ** sf, all = 12.25 + sent.length, wide = W / all;
  const noise = pen.createImageData(W, H), clear = Math.max(0, Math.min(1, (snr + 14) / 22)), floor = 26 + 70 * (1 - clear);
  for (let k = 0; k < noise.data.length; k += 4) {
    const v = -Math.log(1 - Math.random()) * floor * 0.42; // power of noise has an exponential distribution
    noise.data.set([12 + v * 0.75, 13 + v * 0.62, 16 + v * 0.55, 255], k);
  }
  pen.putImageData(noise, 0, 0);
  const chirp = (at, start, down, color, part = 1) => { // frequency climbs, falls over the edge of the channel and goes on
    pen.strokeStyle = color;
    pen.globalAlpha = 0.25 + 0.75 * clear;
    pen.lineWidth = Math.max(1.2, H / 46);
    const y = f => down ? f * H : H - f * H, turn = Math.min(part, 1 - start);
    pen.beginPath();
    pen.moveTo(at * wide, y(start));
    pen.lineTo((at + turn) * wide, y(start + turn));
    if (part > turn) pen.moveTo((at + turn) * wide, y(0)), pen.lineTo((at + part) * wide, y(part - turn));
    pen.stroke();
  };
  for (let k = 0; k < 8; k++) chirp(k, 0, false, "#8d8a84");
  chirp(8, 8 / top, false, "#8d8a84");
  chirp(9, 16 / top, false, "#8d8a84");
  for (const [at, part] of [[10, 1], [11, 1], [12, 0.25]]) chirp(at, 0, true, "#8d8a84", part);
  const ink = { 0xE1: "#ff6a47", 0xE2: "#f2efe9", 0xE3: "#f0a93a", 0xE7: "#ff3b1a", 0xEC: "#7fa7b8" }[kind] ?? "#c8c2b6";
  let wrong = 0;
  sent.forEach((s, k) => {
    const bad = heard[k] !== s;
    wrong += bad;
    if (bad) pen.globalAlpha = 0.5, pen.fillStyle = "#df3b1a", pen.fillRect((12.25 + k) * wide, 0, Math.max(1, wide), H);
    chirp(12.25 + k, s / top, false, ink);
  });
  pen.globalAlpha = 1;
  legend.replaceChildren(`Приёмник ${to ? of(to) : "соседа"}, передаёт ${whose(from)}: ${kinds[kind] ?? "пакет"}, ${size} байт, ${Math.round(airtime(size, sf))} мс.`,
    ` Сигнал ${snr >= 12 ? "больше чем на 12" : "на " + whole(Math.abs(snr))} дБ ${snr < 0 ? "слабее" : "сильнее"} шума, отражения дали ${fade > 0 ? "+" : ""}${whole(fade)} дБ.`,
    wrong ? ` Ошибок в чирпах: ${wrong} из ${sent.length}, ${lost ? "пакет отброшен" : "код их исправил"}.` : ` Все ${sent.length} чирпов прочитаны верно${lost ? ", но пакет потерян случайно" : ""}.`);
}
const airtime = (size, sf) => (20.25 + 5 * Math.ceil(Math.max(0, 8 * size - 4 * sf + 44) / (4 * sf))) * 2 ** sf / 125;

const inks = ["#f2efe9", "#ff6a47", "#f0a93a", "#3fc1b0", "#b48cff"];
function drawScope(canvas, names) {
  const r = radio(), ratio = devicePixelRatio, W = canvas.width = canvas.clientWidth * ratio, H = canvas.height = canvas.clientHeight * ratio, pen = canvas.getContext("2d");
  pen.lineWidth = ratio;
  pen.strokeStyle = "#2a2e37";
  pen.fillStyle = "#a39e95";
  pen.font = `${11 * ratio}px "JetBrains Mono", monospace`;
  for (let s = 0; s <= 6; s++) {
    pen.beginPath();
    pen.moveTo(W * s / 6, 0);
    pen.lineTo(W * s / 6, H);
    pen.stroke();
  }
  // Volts share one scale, the current of the battery has its own.
  const top = Math.max(6, ...r.scope.slice(1).flat()), most = Math.max(0.2, ...(r.scope[0] ?? []));
  const y = (v, scale) => H - 6 * ratio - Math.max(0, v) / scale * (H - 14 * ratio);
  for (const v of [0, 3.3, 5]) pen.fillText(comma(v, 1) + " В", 5 * ratio, y(v, top) - 3 * ratio);
  r.scope.forEach((line, k) => {
    pen.strokeStyle = inks[k];
    pen.lineWidth = 1.6 * ratio;
    pen.beginPath();
    line.forEach((v, n) => pen.lineTo(W * (600 - line.length + n) / 600, y(v, k ? top : most)));
    pen.stroke();
  });
  const text = [`ток батареи ${amps(r.scope[0]?.at(-1) ?? 0)}`, ...r.probes.map((h, k) => `${holeName(h)} ${netOf[h] ?? ""} ${volts(r.scope[k + 1]?.at(-1))}`)];
  if (names.dataset.text !== text.join()) names.dataset.text = text.join(), names.replaceChildren(...text.map((t, k) => make("span", {}, dot(inks[k]), t)), "последние 6 секунд");
}

// ---------------------------------------------------------------- side panel
const tabs = { story: "Показ", around: "Условия", part: "Деталь", check: "Проверка", log: "Журнал" };
let refresh = () => {};
function panel() {
  $("tabs").replaceChildren(...Object.entries(tabs).map(([k, name]) => make("button", { textContent: name, "aria-pressed": tab === k, onclick: () => { tab = k; panel(); } })));
  refresh = () => {};
  $("panel").replaceChildren(...{ story: storyPanel, around: aroundPanel, part: partPanel, check: checkPanel, log: logPanel }[tab]());
  $("panel").scrollTop = 0;
  if (state) refresh();
}
const row = (name, ...what) => make("label", { className: "row" }, make("span", { textContent: name }), make("span", {}, ...what));

// ---- the show: every step sets its own conditions, so any of them can be started first
let runs = 0;
class Gone extends Error {} // the show has moved on, the old step must not touch anything
const bench = {
  act, wait, look, lid, metres, comma, whole,
  get state() { return state; },
  open(on) { opened = +on; stage?.open(opened); if (view === "radio") strip(); },
  board(mode, below = false) { paint = mode; under = below; stage?.paint(mode); stage?.side(below); plan.turn(below); strip(); },
  shown: choose,
  say(text) { put($("story").querySelector("p"), text); },
  async until(condition, seconds = 60) {
    const run = runs;
    for (let k = 0; k < seconds * 10; k++) {
      if (run !== runs) throw new Gone();
      if (state && condition(state)) return true;
      await wait(100);
    }
    return false;
  },
  async linked(pair = true) { // two radios that already talk, whatever happened before
    for (const n of [1, 2]) for (const command of ["pack 1", "switch 1", "antenna 1", "panic 0", "release 0"]) if (needs(n, command)) await this.act(`${n} ${command}`);
    await this.until(s => !s.pairing, 40);
    if (await this.until(s => s.radios.every(r => r.on), 20) && pair && !await this.pairedAlready()) {
      await this.act("0 speed 15");
      await this.act("0 pair");
      await this.wait(400);
      await this.until(s => !s.pairing, 40);
      await this.act("0 speed 1");
    }
  },
  async pairedAlready() {
    await this.act("0 pair"); // ends at once if both already share a channel
    await this.wait(1300);
    return !state.pairing;
  }
};
const needs = (n, command) => { const [k, v] = command.split(" "), r = state.radios[n - 1]; return k in r ? +r[k] !== +v : true; };
// The bench for one run of one step: every call checks that the step is still the current one.
const during = run => new Proxy(bench, {
  get(target, name, self) {
    const value = target[name];
    return typeof value !== "function" ? value : (...rest) => {
      if (run !== runs) throw new Gone();
      return value.apply(self, rest);
    };
  }
});
let leave = null;
async function goTo(k) {
  const run = ++runs, before = leave;
  leave = null;
  step = k;
  const box = $("story"), scene = story[k];
  box.toggleAttribute("hidden", !scene);
  document.body.classList.toggle("showing", !!scene);
  stage?.resize();
  if (tab === "story") panel();
  if (!scene) return void await before?.();
  box.replaceChildren(make("h2", { textContent: scene.title }), make("p", { textContent: scene.text }), make("div", { className: "bar" },
    make("button", { textContent: "Назад", disabled: k === 0, onclick: () => goTo(k - 1) }),
    make("button", { className: "main", textContent: k + 1 < story.length ? "Дальше" : "Закончить", onclick: () => goTo(k + 1 < story.length ? k + 1 : -1) }),
    make("span", { className: "num note", textContent: `${k + 1} из ${story.length}` }), ...(k + 1 < story.length ? [make("button", { className: "quiet", textContent: "Выйти", title: "Клавиша Esc", onclick: () => goTo(-1) })] : [])));
  await before?.(); // what the last step has broken is put back
  if (run !== runs) return;
  await act("0 speed 1");
  for (const n of [1, 2]) if (state.radios[n - 1].on && !state.radios[n - 1].light) await act(n + " turn 1"); // lights the screen
  try {
    leave = scene.leave ? () => scene.leave(bench) : null;
    await scene.play(during(run));
  } catch (e) {
    if (e instanceof Gone) return;
    console.error(e);
    put($("problem"), "Шаг показа не выполнен: " + e.message);
  }
}
function storyPanel() {
  return [make("h2", { textContent: "Показ по шагам" }), make("p", { className: "note", textContent: "Каждый шаг сам выставляет условия. Листайте стрелками на клавиатуре, клавиша F2 прячет панели." }),
    make("div", { className: "bar" }, make("button", { className: "main", textContent: step < 0 ? "Начать показ" : "Сначала", onclick: () => goTo(0) }), ...(step < 0 ? [] : [make("button", { textContent: "Закончить", onclick: () => goTo(-1) })])),
    ...story.map((s, k) => make("button", { className: "scene", "aria-current": k === step ? "step" : "false", onclick: () => goTo(k) }, make("i", { textContent: k + 1 }), make("b", { textContent: s.title }), make("span", { textContent: s.about })))];
}

function aroundPanel() {
  const updates = [];
  const check = (name, key) => {
    const box = make("input", { type: "checkbox", onchange: () => mine(`${key} ${+box.checked}`) });
    updates.push(() => { box.checked = radio()[key]; });
    return row(name, box);
  };
  const slide = (name, key, min, max, by, unit) => {
    const bar = make("input", { type: "range", min, max, step: by, oninput: () => mine(`${key} ${bar.value}`) }), text = make("output");
    updates.push(() => { if (document.activeElement !== bar) bar.value = radio()[key]; put(text, comma(radio()[key], by < 1 ? 2 : 0) + " " + unit); });
    return row(name, bar, text);
  };
  const list = (name, key, options) => {
    const box = make("select", { onchange: () => mine(`${key} ${box.value}`) }, ...options.map(([v, t]) => make("option", { value: v, textContent: t })));
    if (key !== "stages") updates.push(() => { if (document.activeElement !== box) box.value = radio()[key]; });
    return row(name, box);
  };
  const loss = make("input", { type: "range", min: 0, max: 100, oninput: () => act("0 loss " + loss.value) }), lost = make("output");
  updates.push(() => { if (document.activeElement !== loss) loss.value = state.loss; put(lost, state.loss + " %"); });
  refresh = () => updates.forEach(f => f());
  const which = make("select", { onchange: () => { modern = which.value === "1"; try { localStorage.setItem("cyber-link-modern", which.value); } catch { /* not remembered */ } panel(); } }, make("option", { value: 1, textContent: "новый" }), make("option", { value: 0, textContent: "как в прошивке" }));
  which.value = +modern;
  return [make("h2", { textContent: "Экран раций" }), row("Интерфейс", which), make("p", { className: "note", textContent: modern ? "Новый интерфейс пока живёт в стенде, в прошивке его ещё нет. Ключи, шифрование и передачу выполняет прошивка, меню и рисунок делает эта страница." : "Точная копия того, что прошивка выводит на экран сейчас." }),
    make("h2", { textContent: "Питание рации " + shown }), check("Блок 18650 подключён", "pack"), check("USB-C в плате C6", "usb"), slide("Батарея", "battery", 2.4, 4.2, 0.05, "В"),
    slide("Выход MT3608", "boost", 3, 15, 0.05, "В"),
    make("h2", { textContent: "Окружение" }), slide("Температура", "celsius", -40, 85, 1, "°C"), row("Случайные потери", loss, lost), check("Антенна прикручена", "antenna"), check("Тумблер радиоплаты", "switch"),
    ...meshRows(updates),
    make("h2", { textContent: "Датчик корпуса" }), list("Состояние", "loop", [[0, "перемычка LAB"], [1, "кокон 0,01 мм"], [2, "обрыв"]]), slide("Кокон", "cocoon", 200, 6000, 100, "Ом"),
    list("Порог CD4013", "threshold", [[0.3, "низкий, 30 %"], [0.5, "обычный, 50 %"], [0.7, "высокий, 70 %"]]),
    make("h2", { textContent: "Сборка и прошивка" }), list("Спаяны этапы", "stages", [["ABCD", "все"], ["A", "только А"], ["AB", "А и Б"], ["ABC", "А, Б и В"]]),
    check("Боевая прошивка", "release"), check("microSD со словарём", "card"), check("Детали могут сгореть", "fragile"),
    make("p", { className: "note", textContent: "Карту рация ищет при включении: вставьте её и нажмите «Сброс»." })];
}

// Pods that only have power send packets on by themselves; the limit belongs to both radios.
function meshRows(updates) {
  const limit = make("input", { type: "range", min: 1, max: 15, onchange: () => act("0 hops " + limit.value) }), most = make("output"), pods = make("div", { className: "pods" }), note = make("p", { className: "note" });
  let shape = -1;
  limit.oninput = () => put(most, limit.value);
  updates.push(() => {
    const all = state.stations;
    if (document.activeElement !== limit) limit.value = radio().limit, put(most, String(radio().limit));
    if (shape !== all.length) shape = all.length, pods.replaceChildren(...all.map((_, k) => make("button", { onclick: () => act("0 station " + k) })));
    all.forEach(([on, helped], k) => { const b = pods.children[k]; put(b, on ? `${k + 1}: ${helped}` : `${k + 1}: выкл.`); press(b, on); b.title = on ? `Плата ${k + 1} переслала пакетов: ${helped}. Нажмите, чтобы выключить` : "Нажмите, чтобы включить"; });
    put(note, all.length ? "На кнопке номер платы и сколько пакетов она переслала. Нажмите, чтобы выключить её: рации найдут другой путь или честно ответят «Нет ответа»." : "Поставьте между рациями платы EBYTE ползунком «Плат посередине» под сценой. У них есть только питание: ключей нет, пакеты они пересылают зашифрованными.");
  });
  return [make("h2", { textContent: "Сеть через другие рации" }), row("Предел раций по пути", limit, most), pods, note];
}

function partPanel() {
  const list = make("select", { ariaLabel: "Деталь", onchange: () => pick(list.value ? { part: board.parts.findIndex(p => p.id === list.value) } : null) },
    make("option", { value: "", textContent: "Выберите деталь" }), ...board.parts.map(p => make("option", { value: p.id, textContent: p.label })));
  list.style.width = "100%";
  list.value = board.parts[picked?.part]?.id ?? "";
  if (picked?.copper !== undefined) {
    const k = picked.copper, [a, b, wire] = board.copper[k], now = make("p"), button = make("button", { onclick: () => mine("copper " + k) });
    refresh = () => {
      const amp = state.copper[k];
      put(now, `${wire ? "Провод МГТФ" : "Дорожка"} ${holeName(a)}–${holeName(b)}, цепь ${netOf[a] ?? netOf[b] ?? "без имени"}. ${amp === null ? "Разрыв." : `Ток ${amps(amp)}, напряжение ${volts(state.holes[a])}.`}`);
      put(button, amp === null ? "Восстановить" : "Разорвать");
    };
    return [list, make("div", { className: "bar" }), now, make("div", { className: "bar" }, button, scopeButton(a))];
  }
  if (picked?.part === undefined) {
    return [list, make("p", { className: "note", textContent: "Откройте вид «Плата» и нажмите на деталь, дорожку или провод. Деталь можно снять, перевернуть, отпаять по одной ножке, а провод разорвать." })];
  }
  const k = picked.part, p = board.parts[k], now = make("p", { className: "num" });
  const away = make("button", { onclick: () => mine("remove " + p.id) }), flip = make("button", { onclick: () => mine("reverse " + p.id) });
  const unit = { 1: "Ом", 2: "Ф", 3: "Ф", 4: "Ом", 9: "В" }[p.kind], value = make("input", { type: "number", step: "any", onchange: () => mine(`value ${p.id} ${value.value}`) });
  value.value = state.parts[k][2];
  value.style.width = "130px";
  const rows = p.pins.map(([hole, net, name], n) => {
    const volt = make("td", { className: "num" }), solder = make("button", { onclick: () => mine(`pin ${p.id} ${n}`) });
    return { hole, n, volt, solder, line: make("tr", {}, make("td", { className: "num", textContent: holeName(hole) }), make("td", { textContent: name }), volt, make("td", {}, solder)) };
  });
  refresh = () => {
    const [present, reversed, , amp, watt, soldered, hot, burnt] = state.parts[k];
    put(now, !present ? "Снята с платы" : burnt ? "Сгорела, замените деталь" : `${amps(amp)} · ${watt >= 0.001 ? comma(watt * 1000, 0) + " мВт" : "0 мВт"} · ${Math.round(hot)} °C`);
    put(away, present ? "Снять" : "Поставить");
    put(flip, reversed ? "Поставить правильно" : "Перевернуть");
    for (const r of rows) put(r.volt, volts(state.holes[r.hole])), put(r.solder, soldered[r.n] ? "Отпаять" : "Припаять");
  };
  return [list, make("div", { className: "bar" }), make("h2", { textContent: p.label }), now, make("div", { className: "bar" }, away, flip, scopeButton(p.pins[0][0])), ...(unit ? [row("Номинал, " + unit, value)] : []),
    make("table", {}, make("thead", {}, make("tr", {}, ...["Отв.", "Вывод", "Напряжение", ""].map(t => make("th", { textContent: t })))), make("tbody", {}, ...rows.map(r => r.line)))];
}
const scopeButton = hole => make("button", { textContent: "На осциллограф", title: `Следить за ${holeName(hole)}`, onclick: () => { mine("probe " + hole); if (view !== "board") look("board"); } });

const levels = ["портит детали", "стирает ключи", "отключает защиту", "что-то не работает", "незаметно"];
function checkPanel() {
  if (!report) {
    askReport();
    return [make("p", { textContent: "Проверяю каждую ошибку монтажа…" })];
  }
  const list = make("select", { ariaLabel: "Последствие", onchange: () => { level = +list.value; panel(); } }, ...levels.map((name, k) => make("option", { value: k, textContent: `${name}: ${report.faults.filter(f => f[0] === k).length}` })));
  list.value = level;
  return [make("h2", { textContent: "Даже без ошибок монтажа" }), make("ul", { className: "plain" }, ...report.healthy.map(t => make("li", { textContent: t }))),
    make("h2", { textContent: `${report.faults.length} ошибки монтажа` }), row("Последствие", list),
    ...report.faults.filter(f => f[0] === level).map(([, what, effect, command]) => make("div", { className: "fault" }, make("div", { textContent: what }), make("div", { className: "note", textContent: effect }),
      make("button", { textContent: "Повторить", title: "Починить плату и сделать эту ошибку", onclick: async () => { look("board"); await mine("repair"); await mine(command); } })))];
}
async function askReport() {
  const reply = await (await fetch("/api/check")).json();
  if (reply.running) return void setTimeout(askReport, 500);
  report = reply;
  if (tab === "check") panel();
}

const kinds = { 0xE1: "сообщение", 0xE2: "подтверждение", 0xE3: "обмен ключами", 0xE7: "SOS", 0xEC: "«получил»" };
function logPanel() {
  const air = make("tbody"), text = make("pre", { id: "console", tabIndex: 0 }), line = make("input", { type: "text", placeholder: "Текст или /status", ariaLabel: "Команда для рации" });
  line.style.width = "100%";
  let seen = "", packets = "";
  refresh = () => {
    const last = state.air.slice(-14).reverse(), short = place => place > 2 ? "П" + (place - 2) : place ? "Р" + place : "всем";
    if (packets !== String(last[0])) {
      packets = String(last[0]);
      air.replaceChildren(...last.map(([at, from, sf, kind, size, rssi, , lost, , to]) => make("tr", { className: lost ? "lost" : "" },
        ...[comma(at, 1), `${short(from)} → ${short(to)}`, `${kinds[kind] ?? "0x" + kind.toString(16)}${sf === 7 ? "" : sf ? ", SF" + sf : ", 2,4 ГГц"}`, size, lost ? "потерян" : whole(rssi)].map((t, k) => make("td", { className: k === 2 ? "num what" : "num", textContent: t })))));
    }
    const now = radio().console;
    if (now === seen) return;
    const end = text.scrollHeight - text.scrollTop - text.clientHeight < 40;
    text.textContent = seen = now;
    if (end) text.scrollTop = text.scrollHeight;
  };
  return [make("h2", { textContent: "Эфир 433 МГц" }), make("table", {}, make("thead", {}, make("tr", {}, ...["Сек.", "Кто кому", "Пакет", "Байт", "дБм"].map(t => make("th", { textContent: t })))), air),
    make("h2", { textContent: "Консоль рации " + shown }), text, make("form", { onsubmit: e => { e.preventDefault(); if (line.value.trim()) mine("console " + line.value); line.value = ""; } }, line),
    make("p", { className: "note", textContent: "Р — рация, П — плата посередине. USB-консоль прошивки: /status, /pin 1234, /pair radio, /sas, /wifi, /range far, /mesh 10, /lock." })];
}

// ---------------------------------------------------------------- pointing at things
function pick(what) {
  if (what?.key === "07" && view === "radio") return lid(what.radio, !lids[what.radio]);
  if (what?.station) return void act("0 station " + (what.station - 1));
  if (what?.radio) {
    if (what.radio !== shown) choose(what.radio);
    else if (view === "place") look("radio");
    return;
  }
  if (what?.bridge) return void mine(`short ${what.bridge.join(" ")}`);
  if (what?.hole !== undefined) {
    if (shorting) {
      if (firstHole === null) firstHole = what.hole;
      else {
        if (firstHole !== what.hole) mine(`short ${Math.min(firstHole, what.hole)} ${Math.max(firstHole, what.hole)}`);
        firstHole = null;
        shorting = false;
        strip();
      }
      return void strip.hint?.();
    }
    const part = board.parts.findIndex(p => p.pins.some(x => x[0] === what.hole));
    if (part < 0) return;
    what = { part };
  }
  picked = what;
  stage?.pick(what);
  tab = "part";
  panel();
}
const bodies = [["C6_PCB", "Плата ESP32-C6"], ["C6_IPS", "Стекло экрана ESP32-C6"], ["C6_Shield", "ESP32-C6: чип под экраном, microSD, USB-C"],
  ["E22_DevBoard", "Радиоплата EBYTE с STM32"], ["E22_400M30S", "Радиомодуль E22-400M30S"], ["E22_OLED", "Экран OLED радиоплаты"], ["E22_SMA", "Разъём антенны SMA"], ["E22_433", "Антенна 433 МГц"],
  ["BH18650", "Держатель 18650"], ["Cells", "Аккумулятор 18650"], ["Cell_Terminals", "Контакты аккумуляторов"],
  ["TP4056", "Зарядка TP4056 и преобразователь MT3608"], ["MT3608_Inductor", "Дроссель MT3608, подстройка и тумблер MTS-102"], ["Power_USBC", "USB-C зарядки и рычаг тумблера"],
  ["Stainless", "Стальной стержень M3"], ["EC11", "Энкодер EC11, на нём ручка"], ["PANIC_Tactile", "Микрокнопка PANIC"], ["PANIC_Hinge", "Ось крышки PANIC"], ["Latch10", "Ось защёлки"], ["Core_Cross", "Соединительный штифт корпуса"],
  ["Top_MTS202", "Тумблер MTS-202"], ["Piezo", "Зуммер"], ["Coin_Vibro", "Вибромотор"], ["Front_IPS", "Защитное стекло экрана"], ["Rear_OLED", "Защитное стекло радиоблока"]];
function describe(hit) {
  if (hit.station) { const [on, helped] = state.stations[hit.station - 1] ?? []; return `Плата ${hit.station}: ${on ? `переслала пакетов: ${helped}. Нажмите, чтобы выключить` : "выключена, нажмите, чтобы включить"}`; }
  if (hit.hole !== undefined) return `${holeName(hit.hole)} ${netOf[hit.hole] ?? ""} ${volts(state.holes[hit.hole])}`;
  if (hit.part !== undefined) { const [, reversed, , amp, , , hot, burnt] = state.parts[hit.part]; return `${board.parts[hit.part].label}${reversed ? ", наоборот" : ""}: ${burnt ? "сгорела" : `${amps(amp)}, ${Math.round(hot)} °C`}`; }
  if (hit.copper !== undefined) { const [a, b, wire] = board.copper[hit.copper], amp = state.copper[hit.copper]; return `${wire ? "Провод" : "Дорожка"} ${holeName(a)}–${holeName(b)}: ${amp === null ? "разрыв" : amps(amp)}`; }
  if (hit.bridge) return "Замыкание. Нажмите, чтобы убрать";
  if (hit.board) return "Плата 50 × 70 мм";
  const body = bodies.find(([name]) => hit.body?.startsWith(name));
  return body ? body[1] : { "01": "Корпус", "02": "Вкладыш с датчиком вскрытия", "03": "Задняя стенка, к ней крепятся блоки", "04": "Радиоблок", "05": "Крышка радиоблока", "06": "Ручка: нажать или крутить колесом", "07": lids[hit.radio] ? "Крышка PANIC, закрыть" : "Крышка PANIC, открыть", "7B": "Кнопка PANIC: стирает ключи", "08": "Блок питания", "09": "Крышка батарей", 10: "Защёлка блока питания", 12: "Экран рации", 20: "Уплотнение корпуса" }[hit.key] ?? `Рация ${hit.radio}`;
}
function hover(hit, x, y) {
  const tip = $("tip");
  tip.toggleAttribute("hidden", !hit);
  if (!hit) return;
  put(tip, describe(hit));
  tip.style.left = Math.min(x + 14, innerWidth - tip.offsetWidth - 8) + "px";
  tip.style.top = Math.min(y + 18, innerHeight - tip.offsetHeight - 8) + "px";
}

// ---------------------------------------------------------------- everything that changes by itself
function draw() {
  put($("clock"), `${Math.floor(state.now / 60)}:${String(Math.floor(state.now % 60)).padStart(2, "0")}`);
  const speed = $("speed");
  if (document.activeElement !== speed) speed.value = [60, 15, 5, 1, 0].find(x => x <= state.speed);
  const rich = modern && state.steers; // a page that only watches cannot know the menu of the other one
  guests();
  state.radios.forEach((r, k) => {
    const u = units[k];
    if (r.modern !== modern) act(`${k + 1} modern ${+modern}`);
    u.card.classList.toggle("modern", rich);
    if (rich) {
      u.look.update(r, state.now, state.air.findLast(p => p[9] === k + 1 && !p[7])?.[5] ?? null);
      r.events.forEach(e => u.look.event(e));
      show(u.look, u.face, u.screen);
      put(u.back, u.look.backName());
    } else {
      put(u.back, "BOOT");
      delete u.face.dataset.look;
      u.screen.turn = 0;
      drawScreen(u.pen, r);
    }
    play(r.sound);
    u.card.classList.toggle("shown", shown === k + 1);
    put(u.power, r.crash ? "сбой" : !r.on ? "выключена" : `${Math.round(Math.max(0, r.charge) * 100)} % · SF${r.sf}`);
    u.phone.href = r.phone;
    u.phone.title = r.ap ? "Откроется страница самой прошивки" : "Сначала включите Wi-Fi в меню рации";
  });
  const texts = radio().alarms.map(([id, text]) => { const p = board.parts.find(x => x.id === id && x.kind); return p ? `${p.label}: ${text}` : text[0].toUpperCase() + text.slice(1); });
  if (radio().crash) texts.unshift("Прошивка остановилась: " + radio().crash);
  if (texts.join() !== $("alarms").dataset.texts) {
    $("alarms").dataset.texts = texts.join();
    $("alarms").replaceChildren(...texts.slice(0, 5).map(t => make("li", { textContent: t })));
  }
  stage?.update(state, shown);
  if (stage && view === "place") {
    const n = state.stations.length, plates = n % 10 === 1 && n !== 11 ? "плата" : n % 10 > 1 && n % 10 < 5 && (n < 10 || n > 20) ? "платы" : "плат";
    stage.text("link", n ? `${metres(state.distance)} · ${n} ${plates} через ${metres(state.pace)}` : `${metres(state.distance)} · ${whole(state.level)} дБм`);
    stage.text("near", `SF7 до ${metres(state.reach[0])}, расчёт`);
    stage.text("far", `SF9 до ${metres(state.reach[1])}, расчёт`);
  }
  advise();
  if (!$("plan").hasAttribute("hidden")) plan.update(state, picked, firstHole, shorting);
  refreshStrip();
  refresh();
}
// ---------------------------------------------------------------- guests
let invited = "";
function guests() {
  if (document.body.classList.contains("watching") === state.steers) {
    document.body.classList.toggle("watching", !state.steers);
    if (!state.steers && step >= 0) leave = null, goTo(-1);
    stage?.resize();
  }
  const box = $("invite");
  ways = state.link.split("\n"); // the internet, this Wi-Fi, its name
  $("guests").toggleAttribute("hidden", !ways[0] && !ways[1]);
  const early = $("guests").disabled = !isLink(ways[0]) && !isLink(ways[1]);
  put($("guests"), early ? "Открываю доступ…" : "QR-код" + (state.watching ? ` · ${state.watching}` : ""));
  box.querySelector("input").checked = state.guestsSteer;
  if (state.link === invited) return;
  invited = state.link;
  if (!isLink(ways[0]) && !isLink(ways[1])) return box.close();
  drawInvite();
  let known = "";
  const key = ways[1] || ways[0]; // the internet joins later, it is no reason to open the window again
  try { known = sessionStorage.getItem("cyber-link-invited"); sessionStorage.setItem("cyber-link-invited", key); } catch { /* shown again after a reload */ }
  if (known !== key && step < 0 && !box.open) box.showModal();
}
let ways = [], way = 1; // 0 the internet, 1 the Wi-Fi around the laptop
const isLink = text => /^https?:/.test(text ?? "");
function drawInvite() {
  const box = $("invite"), [near, far] = box.querySelectorAll(".switch button");
  if (!isLink(ways[way])) way = 1 - way;
  near.disabled = !isLink(ways[1]);
  far.disabled = !isLink(ways[0]);
  put(far, ways[0] === "wait" ? "Интернет: открываю…" : "Через интернет");
  press(near, way === 1);
  press(far, way === 0);
  const qr = qrcode(0, "M");
  qr.addData(ways[way]);
  qr.make();
  const n = qr.getModuleCount(), dots = Array.from({ length: n * n }, (_, k) => qr.isDark(Math.floor(k / n), k % n) ? `M${k % n + 4} ${Math.floor(k / n) + 4}h1v1h-1z` : "").join("");
  box.querySelector(".qr").innerHTML = `<svg viewBox="0 0 ${n + 8} ${n + 8}" role="img" aria-label="QR-код со ссылкой" shape-rendering="crispEdges"><path d="${dots}"/></svg>`;
  put(box.querySelector(".note"), way ? `Телефон должен быть в той же сети Wi-Fi${ways[2] ? ": " + ways[2] : ""}.` : "Работает из любой сети, в том числе через мобильный интернет.");
  put(box.querySelector(".num"), ways[way]);
}
$("guests").onclick = () => $("invite").showModal();
$("invite").onclick = e => { if (e.target === $("invite")) $("invite").close(); };
$("invite").querySelector("input").onchange = e => post("/api/guests", e.target.checked ? "1" : "0");
$("invite").querySelectorAll(".switch button").forEach((b, k) => { b.onclick = () => { way = 1 - k; drawInvite(); }; });
$("invite").querySelectorAll(".bar button").forEach((b, k) => { b.onclick = async () => k ? $("invite").close() : (await navigator.clipboard.writeText(ways[way]), put(b, "Скопировано"), setTimeout(put, 1500, b, "Скопировать ссылку")); });

// Two radios that wait for each other in vain: says why and offers the way out.
let advice = "";
function advise() {
  if (!state.steers) {
    const text = "Стендом управляет другое окно, вы смотрите." + state.maySteer;
    if (advice === text) return;
    advice = text;
    $("hint").removeAttribute("hidden");
    return $("hint").replaceChildren(make("span", { textContent: "Стендом управляет другое окно, вы смотрите." }), ...(state.maySteer ? [make("button", { className: "main", textContent: "Взять управление", onclick: () => post("/api/take") })] : []));
  }
  const waiting = modern ? units.filter(u => u.look.view === "search") : [], near = waiting.filter(u => !u.look.sel);
  const far = near.length && state.distance > 0.56, deaf = !far && waiting.some(u => u.look.sel) && (state.stations.length ? state.paceMargin : state.margin) < 0;
  const next = far ? `Режим «Рядом» работает до полуметра, а между рациями ${metres(state.distance)}.` : deaf ? `По радио рации не слышат друг друга: не хватает ${Math.round(-(state.stations.length ? state.paceMargin : state.margin))} дБ.` : waiting.length === 1 ? `Рация ${waiting[0].look.n} ждёт. Начните обмен ключами и на рации ${3 - waiting[0].look.n}.` : "";
  if (next === advice) return;
  advice = next;
  $("hint").toggleAttribute("hidden", !next);
  const other = waiting.length === 1 ? units[2 - waiting[0].look.n] : null;
  $("hint").replaceChildren(make("span", { textContent: next }), ...(far ? [make("button", { className: "main", textContent: "Поднести рации", onclick: () => act("0 distance 0.15") }),
    ...(state.margin > 0 ? [make("button", { textContent: "Обмен по радио", onclick: () => near.forEach(u => u.look.byRadio()) })] : [])]
    : deaf ? [make("button", { className: "main", textContent: "Сблизить рации", onclick: () => act("0 distance " + state.reach[0] / 3) })]
      : other?.look.vault === "open" ? [make("button", { className: "main", textContent: "Начать на рации " + other.look.n, onclick: () => { const mode = waiting[0].look.sel; other.look.go("pair", mode); other.look.ok(); } })] : []));
}
async function loop() {
  try {
    state = await (await fetch(`/api/state?${shown}&screens`, { headers: { "X-Page": page } })).json();
    if ($("problem").dataset.lost) put($("problem"), ""), $("problem").dataset.lost = "";
    draw();
    for (const n of [1, 2]) if (state.radios[n - 1].light || !state.radios[n - 1].on) for (const c of unlit[n].splice(0)) units[n - 1].look.type(c);
  } catch (e) {
    put($("problem"), "Симулятор не отвечает: запустите tools/simulator.py");
    $("problem").dataset.lost = "1";
    console.error(e);
  }
  setTimeout(loop, 110);
}

$("speed").onchange = e => act("0 speed " + e.target.value);
const clean = () => { press($("clean"), document.body.classList.toggle("clean")); stage?.resize(); };
$("clean").onclick = clean;
// The keyboard works the selected radio. Arrows, Enter and Backspace turn the knob and press the buttons of the board,
// letters and digits go straight to the screen. During the show the arrows turn its pages.
let byMouse = false;
const pressed = {}, unlit = { 1: [], 2: [] }; // unlit: letters typed before the screen has lit up
addEventListener("pointerdown", () => { byMouse = true; }, true);
for (const what of ["click", "change", "pointerup"]) addEventListener(what, () => { // a click must not leave the keys with a button or a slider
  if (byMouse && /^(BUTTON|SELECT)$/.test(document.activeElement?.tagName) || byMouse && /range|checkbox/.test(document.activeElement?.type)) document.activeElement.blur();
});
addEventListener("keydown", e => {
  if ($("invite").open) return;
  if (e.key !== "Tab" && !/INPUT|SELECT|TEXTAREA/.test(e.target.tagName)) byMouse = false;
  if (e.altKey && (e.code === "Digit1" || e.code === "Digit2")) return e.preventDefault(), choose(+e.code.at(-1));
  if (e.key === "F2") return e.preventDefault(), clean();
  if (/INPUT|SELECT|TEXTAREA/.test(e.target.tagName) || e.ctrlKey || e.altKey || e.metaKey) return;
  const n = shown, look = units[n - 1].look, onButton = /^(BUTTON|A)$/.test(e.target.tagName) || e.target.id === "console";
  if (step >= 0) {
    if (["ArrowRight", "PageDown"].includes(e.key)) return void goTo(step + 1 < story.length ? step + 1 : -1);
    if (["ArrowLeft", "PageUp"].includes(e.key)) return void (step > 0 && goTo(step - 1));
    if (e.key === "Escape") return void goTo(-1);
  }
  const way = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 }[e.key];
  if (way && e.target.id !== "console") return e.preventDefault(), turn(n, way);
  if (e.key === "Enter" || (e.key === " " && look.view !== "compose")) {
    if (onButton) return;
    e.preventDefault();
    if (e.repeat || pressed.knob) return;
    if (modern && look.enter()) return void act(n + " wake");
    pressed.knob = n;
    return key(n, "knob", true);
  }
  if (e.key === "Backspace" || e.key === "Escape") {
    e.preventDefault();
    if (modern && e.key === "Backspace" && look.rub()) return void act(n + " wake");
    if (e.repeat || pressed.pair) return;
    pressed.pair = n;
    return key(n, "pair", true);
  }
  if (!modern || [...e.key].length !== 1 || (onButton && e.key === " ")) return;
  if (!state.radios[n - 1].light) return e.preventDefault(), unlit[n].push(e.key), void act(n + " wake");
  if (look.type(e.key)) e.preventDefault(), act(n + " wake");
});
addEventListener("keyup", e => {
  const name = { Enter: "knob", " ": "knob", Backspace: "pair", Escape: "pair" }[e.key];
  if (name && pressed[name]) key(pressed[name], name, false), pressed[name] = 0;
});
addEventListener("blur", () => { for (const name of ["knob", "pair"]) if (pressed[name]) key(pressed[name], name, false), pressed[name] = 0; });

(async () => {
  board = await (await fetch("/api/board")).json();
  state = await (await fetch("/api/state?1", { headers: { "X-Page": page } })).json();
  for (const p of board.parts) for (const [hole, net] of p.pins) netOf[hole] = net;
  plan = createPlan($("plan"), board, { colour, volts, amps, holeName, netOf, pick });
  panel();
  await Promise.all([document.fonts.load("600 16px 'JetBrains Mono'"), loadSkin()]);
  try {
    const { createStage } = await import("./scene.js");
    stage = await createStage($("stage"), $("tags"), board, state.parts.map(p => p[2]), units.map(u => u.screen), {
      colour, key, turn, pick, hover, angle: n => angle[n], held: (n, name) => !!held[n + name], lid: n => lids[n],
      free() { // what the panels leave uncovered, pixels from each edge
        const box = id => { const b = $(id).getBoundingClientRect(); return b.width ? b : null; }, side = box("side"), low = box("strip"), wide = innerWidth > 1000 && innerHeight > 640, top = document.body.classList.contains("showing") ? 262 : 60;
        return wide ? view === "place" && box("radios").height < innerHeight / 2 ? { left: 0, right: side ? innerWidth - side.left : 0, top, bottom: innerHeight - box("radios").top }
          : { left: box("radios").right, right: side ? innerWidth - side.left : 0, top: view === "place" ? Math.min(top, innerHeight * 0.3) : 60, bottom: low ? innerHeight - low.top : 0 } : { left: 0, right: 0, top: 0, bottom: 0 };
      }
    });
  } catch (e) { // no WebGL: the drawing of the board and all controls still work
    console.error(e);
    put($("problem"), "3D недоступно в этом браузере, плата показана чертежом");
  }
  look("place");
  loop();
})();
