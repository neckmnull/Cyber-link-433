// The board as a flat drawing: exact work with single holes, and the fallback without WebGL.
const step = 25, columns = 18;
function svg(tag, attrs, parent) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [k, v] of Object.entries(attrs)) node.setAttribute(k, v);
  parent?.append(node);
  return node;
}

export function createPlan(view, board, { colour, volts, amps, holeName, netOf, pick }) {
  let under = false, marks = {};
  const where = h => [(h % columns) * step, (under ? 23 - Math.floor(h / columns) : Math.floor(h / columns)) * step];
  const paints = ["#3d4a52", "#c9a877", "#d9a441", "#22324a", "#e0b84c", "#a6533f", "#4c4c4c", "#3a3a3a", "#2b2b2b", "#a9b0b5", "#1f1f1f"];

  function draw() {
    view.replaceChildren();
    svg("rect", { x: -25, y: -17, width: 463, height: 605, rx: 8, fill: "#1c6a4c" }, view);
    for (let r = 0; r < 24; r++) svg("text", { x: -18, y: (under ? 23 - r : r) * step + 3, "text-anchor": "middle", fill: "#fffb" }, view).textContent = "ABCDEFGHIJKLMNOPQRSTUVWX"[r];
    for (let c = 0; c < columns; c++) svg("text", { x: c * step, y: -7, "text-anchor": "middle", fill: "#fffb" }, view).textContent = c + 1;
    const names = [];
    const copper = () => board.copper.map(([a, b, wire], k) => {
      const [x1, y1] = where(a), [x2, y2] = where(b), bend = wire ? 14 : 0;
      const line = svg("path", { class: "copper", d: `M${x1} ${y1}Q${(x1 + x2) / 2 + bend} ${(y1 + y2) / 2 - bend} ${x2} ${y2}`, stroke: wire ? "#f2efe9" : "#b9bec4", "stroke-width": wire ? 2.4 : 7, opacity: under ? 1 : 0.3 }, view);
      line.onclick = () => pick({ copper: k });
      return { line, title: svg("title", {}, line) };
    });
    const parts = () => board.parts.map((p, k) => {
      let [c0, r0, c1, r1] = p.body;
      r0 -= 1;
      r1 -= 1;
      if (under) [r0, r1] = [23 - r1, 23 - r0];
      const x = c0 * step - 10, y = r0 * step - 10, w = (c1 - c0) * step + 20, h = (r1 - r0) * step + 20, fill = paints[p.kind];
      const body = p.round ? svg("ellipse", { class: "body", cx: x + w / 2, cy: y + h / 2, rx: w / 2, ry: h / 2, fill }, view) : svg("rect", { class: "body", x, y, width: w, height: h, rx: 4, fill }, view);
      body.style.fillOpacity = under ? 0.12 : 0.85;
      if (!under) {
        const tall = h > w * 1.2;
        names.push([p.label.replace(/ \(.*/, "").slice(0, Math.max(4, Math.floor(Math.max(w, h) / 5))), `translate(${x + w / 2} ${y + h / 2 + (tall ? 0 : 3)})${tall ? " rotate(-90) translate(0 3)" : ""}`]);
      }
      body.onclick = () => pick({ part: k });
      return { body, title: svg("title", {}, body) };
    });
    marks = under ? { parts: parts(), copper: copper() } : { copper: copper(), parts: parts() };
    marks.shorts = svg("g", {}, view);
    marks.holes = Array.from({ length: 432 }, (_, h) => {
      const [cx, cy] = where(h), dot = svg("circle", { class: "hole", cx, cy, r: 4.6 }, view);
      dot.onclick = () => pick({ hole: h });
      return { dot, title: svg("title", {}, dot) };
    });
    for (const [text, transform] of names) svg("text", { class: "name", "text-anchor": "middle", fill: "#fff", transform }, view).textContent = text;
  }

  function update(state, picked, firstHole, shorting) {
    const hot = new Set(state.radios.flatMap(r => r.alarms.map(a => a[0])));
    const covered = h => board.parts.some((p, k) => {
      const c = h % columns, r = Math.floor(h / columns) + 1, [c0, r0, c1, r1] = p.body;
      return state.parts[k][0] && (p.round ? Math.hypot(c - (c0 + c1) / 2, r - (r0 + r1) / 2) < (c1 - c0) / 2 : c >= c0 && c <= c1 && r >= r0 && r <= r1);
    });
    marks.holes.forEach(({ dot, title }, h) => {
      const v = state.holes[h];
      dot.setAttribute("fill", v == null ? "#0c1c15" : colour(v));
      dot.style.stroke = firstHole === h ? "#fff" : "";
      dot.classList.toggle("covered", !under && !shorting && v == null && covered(h));
      title.textContent = `${holeName(h)} ${netOf[h] ?? ""} ${volts(v)}`;
    });
    marks.parts.forEach(({ body, title }, k) => {
      const [present, reversed, , amp, , , , burnt] = state.parts[k];
      body.classList.toggle("gone", !present);
      body.classList.toggle("hot", burnt || hot.has(board.parts[k].id));
      body.classList.toggle("picked", picked?.part === k);
      title.textContent = `${board.parts[k].label}${reversed ? " (наоборот)" : ""}: ${!present ? "снята" : burnt ? "сгорела" : amps(amp)}`;
    });
    marks.copper.forEach(({ line, title }, k) => {
      const amp = state.copper[k], [a, b, wire] = board.copper[k];
      line.classList.toggle("cut", amp === null);
      line.classList.toggle("picked", picked?.copper === k);
      title.textContent = `${wire ? "Провод" : "Дорожка"} ${holeName(a)}–${holeName(b)}: ${amp === null ? "разрыв" : amps(amp)}`;
    });
    marks.shorts.replaceChildren();
    for (const [a, b] of state.shorts) {
      const [x1, y1] = where(a), [x2, y2] = where(b);
      const line = svg("line", { x1, y1, x2, y2, stroke: "#ff5a36", "stroke-width": 8, "stroke-linecap": "round", class: "copper" }, marks.shorts);
      svg("title", {}, line).textContent = "Замыкание. Нажмите, чтобы убрать";
      line.onclick = () => pick({ bridge: [a, b] });
    }
  }
  draw();
  return { update, turn(value) { if (under !== value) under = value, draw(); } };
}
