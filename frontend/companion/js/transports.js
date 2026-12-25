'use strict';
// The link to the radio: state() -> /api/state, post(path, form) -> {ok, code, text}.
(function (CL) {
  const FORM = { 'X-CyberLink': '1', 'Content-Type': 'application/x-www-form-urlencoded' };
  // The limit covers the body too: headers alone do not mean that the answer will arrive.
  function request(url, opts, ms, read) {
    const stop = new AbortController();
    const all = fetch(url, Object.assign({ signal: stop.signal }, opts)).then(async (r) => [r, r.ok || read === 'text' ? await r[read]() : null]);
    const late = new Promise((_, no) => setTimeout(() => no(new Error('Рация не отвечает')), ms));
    return Promise.race([all, late]).catch((e) => { stop.abort(); throw e; });
  }
  // Another firmware or a damaged answer must not stop the page or look like good news.
  function clean(s) {
    if (!s || typeof s !== 'object' || typeof s.vault !== 'string') throw new Error('Непонятный ответ рации');
    for (const k of ['sos', 'e2ee', 'waiting_sas', 'bat_present']) if (k in s) s[k] = s[k] === true;
    for (const k of ['friend', 'find', 'call']) if (!s[k] || typeof s[k].nick !== 'string' || !Number.isInteger(s[k].no)) delete s[k];
    s.msgs = (Array.isArray(s.msgs) ? s.msgs : []).filter((m) => m && Number.isInteger(m.id) && typeof m.st === 'string' && typeof m.text === 'string');
    return s;
  }

  class Radio {
    async state() {
      const [r, s] = await request('/api/state', { cache: 'no-store' }, 5000, 'json');
      if (!r.ok) throw new Error('Рация ответила ' + r.status);
      return clean(s);
    }
    async post(path, params) {
      try {
        const [r, text] = await request(path, { method: 'POST', headers: FORM, body: new URLSearchParams(params || {}) }, 6000, 'text');
        return { ok: r.ok, code: r.status, text };
      } catch (_) {
        return { ok: false, code: 0, text: 'Нет связи с рацией' };
      }
    }
  }

  CL.Radio = Radio;
})(globalThis.CL = globalThis.CL || {});
