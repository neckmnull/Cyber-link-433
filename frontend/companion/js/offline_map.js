'use strict';
// Offline schematic topo map Сириус — Адлер — Красная Поляна — Аибга on Canvas 2D (no tiles, no network).
(function (CL) {
  const COAST = [[43.62, 39.78], [43.585, 39.8], [43.55, 39.825], [43.52, 39.855], [43.49, 39.875], [43.46, 39.893], [43.437, 39.908], [43.425, 39.92], [43.412, 39.935], [43.402, 39.95], [43.392, 39.965], [43.386, 39.985], [43.383, 40.003], [43.37, 40.03], [43.35, 40.07], [43.33, 40.1]];
  const SEA = COAST.concat([[43.3, 40.1], [43.3, 39.7], [43.62, 39.7]]);
  const RIVER = [[43.4185, 39.932], [43.435, 39.955], [43.46, 39.975], [43.49, 39.99], [43.52, 40.02], [43.555, 40.06], [43.585, 40.09], [43.615, 40.12], [43.645, 40.155], [43.672, 40.19], [43.678, 40.215], [43.682, 40.26], [43.675, 40.3], [43.66, 40.34]];
  const ROAD = [[43.428, 39.923], [43.44, 39.95], [43.47, 39.985], [43.5, 40.005], [43.528, 40.03], [43.56, 40.07], [43.59, 40.1], [43.62, 40.128], [43.65, 40.165], [43.6797, 40.2058], [43.687, 40.262], [43.672, 40.297]];
  const PLACES = [
    ['Сириус', 43.4045, 39.956, 2], ['Адлер', 43.428, 39.923, 2], ['Аэропорт', 43.4499, 39.9566, 1], ['Хоста', 43.517, 39.866, 1],
    ['Казачий Брод', 43.528, 40.03, 1], ['Красная Поляна', 43.6797, 40.2058, 2], ['Эсто-Садок', 43.687, 40.262, 1], ['Роза Хутор', 43.672, 40.297, 1],
  ];
  const PEAKS = [['Аибга', 2462, 43.633, 40.285], ['Ачишхо', 2391, 43.718, 40.115], ['Ахун', 663, 43.548, 39.845]];
  const MARKS = { camp: 'Лагерь', water: 'Вода', danger: 'Опасность' };
  const R = Math.PI / 180;
  const validLL = (p) => !!p && typeof p.lat === 'number' && typeof p.lon === 'number' && Number.isFinite(p.lat) && Number.isFinite(p.lon) && Math.abs(p.lat) <= 90 && Math.abs(p.lon) <= 180;

  function scaleBar(lat, ppd) {
    const c = Math.max(0.01, Math.abs(Math.cos((Number.isFinite(lat) ? lat : 0) * R)));
    const p = Number.isFinite(ppd) && ppd > 0 ? ppd : 1400;
    const m100 = p / (111320 * c);
    let meters = 100;
    while (Number.isFinite(m100) && m100 > 0 && meters * m100 < 60 && meters < 1e7) meters *= meters < 1000 ? 2.5 : 2;
    meters = Math.round(meters / 100) * 100 || 100;
    return { meters, px: meters * m100 };
  }

  function dist(a, b) {
    const dLat = (b.lat - a.lat) * R, dLon = (b.lon - a.lon) * R;
    const h = Math.sin(dLat / 2) ** 2 + Math.cos(a.lat * R) * Math.cos(b.lat * R) * Math.sin(dLon / 2) ** 2;
    return 2 * 6371000 * Math.asin(Math.sqrt(h));
  }
  function bearing(a, b) {
    const y = Math.sin((b.lon - a.lon) * R) * Math.cos(b.lat * R);
    const x = Math.cos(a.lat * R) * Math.sin(b.lat * R) - Math.sin(a.lat * R) * Math.cos(b.lat * R) * Math.cos((b.lon - a.lon) * R);
    return (Math.atan2(y, x) / R + 360) % 360;
  }

  // WGS84 -> UTM (Snyder, USGS PP 1395).
  function utm(lat, lon) {
    const zone = Math.floor((lon + 180) / 6) + 1;
    const a = 6378137, f = 1 / 298.257223563, k0 = 0.9996, e2 = f * (2 - f), ep2 = e2 / (1 - e2);
    const phi = lat * R, lam0 = ((zone - 1) * 6 - 180 + 3) * R;
    const N = a / Math.sqrt(1 - e2 * Math.sin(phi) ** 2), T = Math.tan(phi) ** 2, C = ep2 * Math.cos(phi) ** 2, A = Math.cos(phi) * (lon * R - lam0);
    const M = a * ((1 - e2 / 4 - (3 * e2 * e2) / 64 - (5 * e2 ** 3) / 256) * phi - ((3 * e2) / 8 + (3 * e2 * e2) / 32 + (45 * e2 ** 3) / 1024) * Math.sin(2 * phi) + ((15 * e2 * e2) / 256 + (45 * e2 ** 3) / 1024) * Math.sin(4 * phi) - ((35 * e2 ** 3) / 3072) * Math.sin(6 * phi));
    const e = k0 * N * (A + ((1 - T + C) * A ** 3) / 6 + ((5 - 18 * T + T * T + 72 * C - 58 * ep2) * A ** 5) / 120) + 500000;
    const n = k0 * (M + N * Math.tan(phi) * ((A * A) / 2 + ((5 - T + 9 * C + 4 * C * C) * A ** 4) / 24 + ((61 - 58 * T + T * T + 600 * C - 330 * ep2) * A ** 6) / 720));
    return { zone, band: 'CDEFGHJKLMNPQRSTUVWXX'[Math.floor((lat + 80) / 8)], e: Math.round(e), n: Math.round(n) };
  }

  function parseTrack(text, name) {
    const out = { name, lines: [], points: [] };
    if (/^\s*[{[]/.test(text)) {
      const g = JSON.parse(text);
      const feats = g.type === 'FeatureCollection' ? g.features : [g.type === 'Feature' ? g : { geometry: g }];
      for (const f of feats) {
        const geo = f.geometry || {}, label = (f.properties && (f.properties.name || f.properties.title)) || '';
        const ll = (c) => ({ lat: +c[1], lon: +c[0] });
        if (geo.type === 'Point') { const p = ll(geo.coordinates); if (validLL(p)) out.points.push(Object.assign(p, { name: label })); }
        if (geo.type === 'LineString') { const l = geo.coordinates.map(ll).filter(validLL); if (l.length) out.lines.push(l); }
        if (geo.type === 'MultiLineString' || geo.type === 'Polygon') geo.coordinates.forEach((c) => { const l = c.map(ll).filter(validLL); if (l.length) out.lines.push(l); });
      }
    } else {
      const doc = new DOMParser().parseFromString(text, 'application/xml');
      if (doc.querySelector('parsererror')) throw new Error('Файл не похож на GPX');
      const pt = (e) => ({ lat: +e.getAttribute('lat'), lon: +e.getAttribute('lon') });
      doc.querySelectorAll('trkseg, rte').forEach((seg) => { const l = Array.from(seg.querySelectorAll('trkpt, rtept')).map(pt).filter(validLL); if (l.length) out.lines.push(l); });
      doc.querySelectorAll('wpt').forEach((w) => { const p = pt(w); if (!validLL(p)) return; const n = w.querySelector('name'); out.points.push(Object.assign(p, { name: n ? n.textContent : '' })); });
    }
    if (!out.lines.length && !out.points.length) throw new Error('В файле нет треков и точек');
    return out;
  }

  function createMap(cv, opts) {
    opts = opts || {};
    const view = { lat: 43.54, lon: 40.08, ppd: 1400 }; // pixels per degree of longitude
    let data = { me: null, peer: null, sos: null, trail: [], tracks: [], marks: [] };
    const css = (n) => CL.lab.cssVar(cv, n);
    let W = 0, H = 0;
    function clampView() {
      view.lat = Number.isFinite(view.lat) ? Math.max(-85, Math.min(85, view.lat)) : 43.54;
      view.lon = Number.isFinite(view.lon) ? Math.max(-180, Math.min(180, view.lon)) : 40.08;
      view.ppd = Number.isFinite(view.ppd) && view.ppd > 0 ? Math.max(300, Math.min(400000, view.ppd)) : 1400;
    }
    const kx = () => view.ppd, ky = () => view.ppd / Math.max(0.08, Math.cos(view.lat * R));
    const xy = (lat, lon) => [W / 2 + (lon - view.lon) * kx(), H / 2 - (lat - view.lat) * ky()];
    const ll = (x, y) => ({ lat: view.lat - (y - H / 2) / ky(), lon: view.lon + (x - W / 2) / kx() });

    function path(ctx, pts) {
      ctx.beginPath();
      pts.forEach((p, i) => { const [x, y] = Array.isArray(p) ? xy(p[0], p[1]) : xy(p.lat, p.lon); if (i) ctx.lineTo(x, y); else ctx.moveTo(x, y); });
    }
    function label(ctx, text, x, y, size, color, weight) {
      ctx.font = (weight || 600) + ' ' + size + 'px system-ui, sans-serif';
      ctx.lineWidth = 3;
      ctx.strokeStyle = css('--map-land');
      ctx.strokeText(text, x, y);
      ctx.fillStyle = color;
      ctx.fillText(text, x, y);
    }
    function draw() {
      clampView();
      const f = CL.lab.fitCanvas(cv);
      const ctx = f.ctx; W = f.w; H = f.h;
      const big = opts.big ? 1.35 : 1;
      ctx.fillStyle = css('--map-land');
      ctx.fillRect(0, 0, W, H);
      ctx.fillStyle = css('--map-sea');
      path(ctx, SEA); ctx.closePath(); ctx.fill();
      ctx.strokeStyle = css('--map-river'); ctx.lineWidth = 2.5; path(ctx, RIVER); ctx.stroke();
      ctx.strokeStyle = css('--map-road'); ctx.lineWidth = 1.75; ctx.setLineDash([6, 4]); path(ctx, ROAD); ctx.stroke(); ctx.setLineDash([]);
      // WGS84 graticule every 0.05°
      ctx.strokeStyle = css('--seam'); ctx.lineWidth = 1; ctx.fillStyle = css('--text-2'); ctx.font = '10px ui-monospace, monospace';
      const tl = ll(0, 0), br = ll(W, H);
      for (let lo = Math.ceil(tl.lon / 0.05) * 0.05, g = 0; lo < br.lon && g < 200; lo += 0.05, g++) { const [x] = xy(0, lo); ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, H); ctx.stroke(); ctx.fillText(lo.toFixed(2) + '°E', x + 3, H - 4); }
      for (let la = Math.ceil(br.lat / 0.05) * 0.05, g = 0; la < tl.lat && g < 200; la += 0.05, g++) { const [, y] = xy(la, 0); ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(W, y); ctx.stroke(); ctx.fillText(la.toFixed(2) + '°N', 3, y - 3); }
      for (const [name, hgt, plat, plon] of PEAKS) {
        const [x, y] = xy(plat, plon);
        ctx.fillStyle = css('--text'); ctx.beginPath(); ctx.moveTo(x, y - 6); ctx.lineTo(x + 5, y + 3); ctx.lineTo(x - 5, y + 3); ctx.closePath(); ctx.fill();
        label(ctx, name + ' ' + hgt + ' м', x + 8, y + 4, 11 * big, css('--text-2'));
      }
      for (const [name, plat, plon, rank] of PLACES) {
        const [x, y] = xy(plat, plon);
        ctx.fillStyle = css('--text'); ctx.fillRect(x - 3, y - 3, 6, 6);
        label(ctx, name, x + 7, y + 4, (rank > 1 ? 14 : 11) * big, css('--text'), rank > 1 ? 700 : 600);
      }
      for (const t of data.tracks) {
        ctx.strokeStyle = css('--accent'); ctx.lineWidth = 2;
        t.lines.forEach((l) => { path(ctx, l); ctx.stroke(); });
        t.points.forEach((p) => { if (!validLL(p)) return; const [x, y] = xy(p.lat, p.lon); ctx.fillStyle = css('--accent'); ctx.fillRect(x - 3, y - 3, 6, 6); if (p.name) label(ctx, p.name, x + 6, y + 4, 11 * big, css('--accent')); });
      }
      // RSSI heat trail: colour by link quality
      for (const p of data.trail) {
        if (!validLL(p)) continue;
        const [x, y] = xy(p.lat, p.lon);
        ctx.fillStyle = css(p.rssi > -95 ? '--ok' : p.rssi > -120 ? '--warn' : '--bad');
        ctx.globalAlpha = 0.75; ctx.beginPath(); ctx.arc(x, y, 4, 0, 7); ctx.fill(); ctx.globalAlpha = 1;
      }
      for (const m of data.marks) {
        if (!validLL(m)) continue;
        const [x, y] = xy(m.lat, m.lon);
        ctx.strokeStyle = css(m.kind === 'danger' ? '--bad' : m.kind === 'water' ? '--radio' : '--ok'); ctx.lineWidth = 2.5;
        ctx.beginPath(); ctx.moveTo(x, y); ctx.lineTo(x, y - 18); ctx.stroke(); ctx.strokeRect(x, y - 18, 10, 7);
        label(ctx, MARKS[m.kind], x + 13, y - 10, 13 * big, css('--text'), 700);
      }
      const dot = (p, color, text) => {
        if (!validLL(p)) return;
        const [x, y] = xy(p.lat, p.lon);
        ctx.strokeStyle = color; ctx.lineWidth = 2.5; ctx.beginPath(); ctx.arc(x, y, 9, 0, 7); ctx.stroke();
        ctx.fillStyle = color; ctx.beginPath(); ctx.arc(x, y, 4, 0, 7); ctx.fill();
        label(ctx, text, x + 13, y + 5, 14 * big, color, 700);
      };
      if (validLL(data.me) && validLL(data.peer)) {
        const a = xy(data.me.lat, data.me.lon), b = xy(data.peer.lat, data.peer.lon);
        ctx.strokeStyle = css('--radio'); ctx.setLineDash([3, 5]); ctx.lineWidth = 1.75;
        ctx.beginPath(); ctx.moveTo(a[0], a[1]); ctx.lineTo(b[0], b[1]); ctx.stroke(); ctx.setLineDash([]);
      }
      dot(data.sos, css('--bad'), 'SOS (не проверен)');
      dot(data.peer, css('--radio'), opts.peerLabel || 'Собеседник');
      dot(data.me, css('--accent'), 'Я');
      // scale bar
      const { meters, px } = scaleBar(view.lat, view.ppd);
      ctx.strokeStyle = css('--text'); ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(W - px - 12, H - 22); ctx.lineTo(W - 12, H - 22); ctx.stroke();
      label(ctx, meters >= 1000 ? meters / 1000 + ' км' : meters + ' м', W - px - 12, H - 28, 11, css('--text'));
      label(ctx, 'Схема ориентиров (без рельефа)', 8, 14, 10, css('--text-2'));
    }

    // pan / zoom: one pointer drags, two pointers pinch, wheel zooms
    const pts = new Map();
    let pinch = 0;
    cv.addEventListener('pointerdown', (e) => { cv.setPointerCapture(e.pointerId); pts.set(e.pointerId, [e.clientX, e.clientY]); });
    cv.addEventListener('pointermove', (e) => {
      if (!pts.has(e.pointerId)) { if (opts.onHover) { const r = cv.getBoundingClientRect(); opts.onHover(ll(e.clientX - r.left, e.clientY - r.top)); } return; }
      const prev = pts.get(e.pointerId);
      pts.set(e.pointerId, [e.clientX, e.clientY]);
      if (pts.size === 1) {
        view.lon -= (e.clientX - prev[0]) / kx();
        view.lat += (e.clientY - prev[1]) / ky();
      } else if (pts.size === 2) {
        const [a, b] = Array.from(pts.values());
        const d = Math.hypot(a[0] - b[0], a[1] - b[1]);
        if (pinch) zoomBy(d / pinch);
        pinch = d;
      }
      draw();
    });
    const up = (e) => { pts.delete(e.pointerId); pinch = 0; };
    cv.addEventListener('pointerup', up);
    cv.addEventListener('pointercancel', up);
    cv.addEventListener('wheel', (e) => { e.preventDefault(); zoomBy(e.deltaY < 0 ? 1.25 : 0.8); draw(); }, { passive: false });

    function zoomBy(k) { view.ppd = Math.max(300, Math.min(400000, view.ppd * k)); }
    return {
      draw,
      set(d) {
        const next = Object.assign({}, data, d);
        next.me = validLL(next.me) ? next.me : null;
        next.peer = validLL(next.peer) ? next.peer : null;
        next.sos = validLL(next.sos) ? next.sos : null;
        data = next;
        draw();
      },
      center(p, ppd) { if (validLL(p)) { view.lat = p.lat; view.lon = p.lon; } if (Number.isFinite(ppd) && ppd > 0) view.ppd = ppd; clampView(); draw(); },
      zoomBy(k) { zoomBy(k); draw(); },
      view,
    };
  }

  CL.map = { createMap, parseTrack, utm, dist, bearing, scaleBar, validLL, MARKS, PLACES };
})(globalThis.CL = globalThis.CL || {});
