'use strict';
// RF lab math: LoRa time on air, SX1268 link budget, the curve of the battery.
(function (CL) {
  const FREQ_MHZ = 433.175;
  const BW_KHZ = 125;
  // E2EE envelope estimate on air: kind+src+id(4) + ratchet counter(4) + rolling tag(2) + AEAD tag(8).
  const E2EE_OVERHEAD = 18;
  // SX1268 datasheet sensitivity at BW 125 kHz (dBm).
  const SENS = { 7: -124, 8: -127, 9: -129.5, 10: -132, 11: -134.5, 12: -137 };

  // Semtech AN1200.13: explicit header, CRC on, CR 4/5, 8-symbol preamble.
  function toaMs(payloadBytes, sf) {
    const tSym = Math.pow(2, sf) / BW_KHZ; // ms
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
    return { sens, eirp, km, rx, margin: rx - sens };
  }

  // First Fresnel zone radius (m) at the midpoint of a hop of `km`.
  const fresnelM = (km) => 17.32 * Math.sqrt((km / 2) * (km / 2) / ((FREQ_MHZ / 1000) * km));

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

  CL.lab = { FREQ_MHZ, E2EE_OVERHEAD, toaMs, fsplDb, linkBudget, fresnelM, CELL, cellPct, cssVar, fitCanvas };
})(globalThis.CL = globalThis.CL || {});
