'use strict';
// RF lab math (LoRa ToA, SX1268 link budget, bench statistics, LPD band) + small canvas charts.
(function (CL) {
  const FREQ_MHZ = 433.175;
  const BW_KHZ = 125;
  // E2EE envelope estimate on air: kind+src+id(4) + ratchet counter(4) + rolling tag(2) + AEAD tag(8).
  const E2EE_OVERHEAD = 18;
  // SX1268 datasheet sensitivity at BW 125 kHz (dBm) and demodulator SNR floor (dB).
  const SENS = { 7: -124, 8: -127, 9: -129.5, 10: -132, 11: -134.5, 12: -137 };
  const SNR_MIN = { 7: -7.5, 8: -10, 9: -12.5, 10: -15, 11: -17.5, 12: -20 };

  // Semtech AN1200.13: explicit header, CRC on, CR 4/5, 8-symbol preamble.
  function toaMs(payloadBytes, sf, bwKhz) {
    bwKhz = bwKhz || BW_KHZ;
    const tSym = Math.pow(2, sf) / bwKhz; // ms
    const de = tSym > 16 ? 1 : 0;
    const n = Math.ceil((8 * payloadBytes - 4 * sf + 28 + 16) / (4 * (sf - 2 * de)));
    const symbols = 8 + Math.max(n * 5, 0);
    return (8 + 4.25) * tSym + symbols * tSym;
  }

  const fsplDb = (km) => 20 * Math.log10(Math.max(km, 0.001)) + 20 * Math.log10(FREQ_MHZ) + 32.44;

  function linkBudget(p) {
    const sens = SENS[p.sf];
    const eirp = p.txDbm + p.gtx - p.loss;
    const allowed = eirp + p.grx - sens - p.fade;
    const km = Math.pow(10, (allowed - 20 * Math.log10(FREQ_MHZ) - 32.44) / 20);
    const rx = eirp + p.grx - fsplDb(p.km);
    return { sens, eirp, km, rx, margin: rx - sens, snrMin: SNR_MIN[p.sf] };
  }

  // First Fresnel zone radius (m) at the midpoint of a hop of `km`.
  const fresnelM = (km) => 17.32 * Math.sqrt((km / 2) * (km / 2) / ((FREQ_MHZ / 1000) * km));

  function quantile(sorted, q) {
    if (!sorted.length) return 0;
    const i = (sorted.length - 1) * q;
    const lo = Math.floor(i);
    return sorted[lo] + (sorted[Math.ceil(i)] - sorted[lo]) * (i - lo);
  }

  // rows: [seq, ok(0/1), rttMs, rssi, snr, toaMs]
  function benchStats(rows, elapsedMs) {
    const ok = rows.filter((r) => r[1]);
    const rtt = ok.map((r) => r[2]).sort((a, b) => a - b);
    const air = rows.reduce((s, r) => s + r[5], 0);
    return {
      sent: rows.length,
      ok: ok.length,
      pdr: rows.length ? (100 * ok.length) / rows.length : 0,
      median: quantile(rtt, 0.5),
      p95: quantile(rtt, 0.95),
      duty: elapsedMs ? (100 * air) / elapsedMs : 0,
    };
  }

  function benchCsv(rows, meta) {
    const head = '# Cyber-Link 433 bench; ' + meta + '\nseq,delivered,rtt_ms,rssi_dbm,snr_db,toa_ms\n';
    return head + rows.map((r) => r.map((v) => (typeof v === 'number' ? Math.round(v * 10) / 10 : v)).join(',')).join('\n') + '\n';
  }

  // 1S2P 18650 open-circuit curve: [mV, %]. Typical NMC cell at 0.2C.
  const CELL = [[4200, 100], [4100, 92], [4000, 82], [3900, 70], [3800, 56], [3700, 40], [3600, 24], [3500, 13], [3400, 7], [3300, 3], [3000, 0]];
  function cellPct(mv) {
    if (mv >= CELL[0][0]) return 100;
    for (let i = 1; i < CELL.length; i++) {
      if (mv >= CELL[i][0]) {
        const [m0, p0] = CELL[i - 1], [m1, p1] = CELL[i];
        return p1 + ((mv - m1) * (p0 - p1)) / (m0 - m1);
      }
    }
    return 0;
  }

  const cssVar = (el, name) => getComputedStyle(el).getPropertyValue(name).trim();

  function fitCanvas(cv) {
    const r = cv.getBoundingClientRect();
    const dpr = Math.min(2, globalThis.devicePixelRatio || 1);
    const w = Math.max(1, Math.round(r.width * dpr)), h = Math.max(1, Math.round(r.height * dpr));
    if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; }
    const ctx = cv.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { ctx, w: r.width, h: r.height };
  }

  // series: [{values:[...], color:'--var', label}], y range auto unless opts.min/max.
  function lineChart(cv, series, opts) {
    opts = opts || {};
    const { ctx, w, h } = fitCanvas(cv);
    ctx.clearRect(0, 0, w, h);
    const all = series.flatMap((s) => s.values).filter((v) => Number.isFinite(v));
    const min = opts.min !== undefined ? opts.min : Math.min(...all, 0);
    const max = opts.max !== undefined ? opts.max : Math.max(...all, 1);
    const n = Math.max(opts.n || 0, ...series.map((s) => s.values.length), 2);
    ctx.strokeStyle = cssVar(cv, '--seam');
    ctx.fillStyle = cssVar(cv, '--text-2');
    ctx.lineWidth = 1;
    ctx.font = '11px ui-monospace, monospace';
    for (let g = 0; g <= 4; g++) {
      const y = 6 + ((h - 18) * g) / 4;
      ctx.beginPath(); ctx.moveTo(34, y); ctx.lineTo(w, y); ctx.stroke();
      ctx.fillText(String(Math.round(max - ((max - min) * g) / 4)), 0, y + 4);
    }
    for (const s of series) {
      ctx.strokeStyle = cssVar(cv, s.color);
      ctx.lineWidth = 1.75;
      ctx.lineJoin = 'round';
      ctx.beginPath();
      let first = true;
      s.values.forEach((v, i) => {
        if (!Number.isFinite(v)) { first = true; return; }
        const x = 34 + ((w - 36) * i) / (n - 1);
        const y = 6 + (h - 18) * (1 - (v - min) / (max - min || 1));
        if (first) { ctx.moveTo(x, y); first = false; } else ctx.lineTo(x, y);
      });
      ctx.stroke();
    }
  }

  CL.lab = { FREQ_MHZ, BW_KHZ, E2EE_OVERHEAD, SENS, SNR_MIN, toaMs, fsplDb, linkBudget, fresnelM, quantile, benchStats, benchCsv, CELL, cellPct, cssVar, fitCanvas, lineChart };
})(globalThis.CL = globalThis.CL || {});
