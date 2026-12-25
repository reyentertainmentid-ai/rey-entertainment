/* ---- Jembatan ke plugin (C++ / JUCE). Pengganti mesin Web Audio ---- */
/* kurva saturasi untuk tampilan (sama dengan mesin) */
const TUBE_K = 1.4, TUBE_B = .16, RNG = [1, 3, 1, 1, 1], SENS = [-6, 0, 6]; /* SENS: Sensitivity SOFT / NORMAL / HIGH = tambahan dB pada input saturasi */ /* RNG: jangkauan input kurva per gaya (TUBE memakai +-3 agar jenuh mulus) */
const CURVES = [x => Math.tanh(2 * x) / Math.tanh(2), x => (Math.tanh(TUBE_K * (x + TUBE_B)) - Math.tanh(TUBE_K * TUBE_B)) / (TUBE_K * (1 - Math.pow(Math.tanh(TUBE_K * TUBE_B), 2))), x => 1.5 * x - .5 * x * x * x, x => Math.atan(3 * x) / Math.atan(3), x => { const a = Math.abs(x) * 1.4; return Math.sign(x) * (a < .7 ? a : .7 + (1 - Math.exp(-(a - .7) * 8)) * .3); }];
const ctx = {sampleRate: 48000, currentTime: 0};
let playing = true, buf = true, base = 'REY Master Suite', dragSeek = false;
const msg = t => { const e = $('#st'); if (e) e.textContent = t; };
const TYPES = ['peaking', 'lowshelf', 'highshelf', 'highpass', 'lowpass', 'notch'];
const JB = window.__JUCE__ && window.__JUCE__.backend;
const send = (k, v) => { try { if (JB) JB.emitEvent('setParam', {k, v}); } catch (e) {} };
const RVP = [{p: 3, a: .08}, {p: 2.5, a: .005}, {p: 3.5, a: .01}, {p: 3, a: .03}];
const fmtT = s => { s = Math.max(0, Math.floor(s)); return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0'); };
const meter = {pk: 0, rms: 0, g: {}, io: {}, spec: new Float32Array(1024).fill(-120), sr: 48000};
const NOGRAPH = new Float32Array(1024);
/* Respons biquad sesuai spesifikasi Web Audio (supaya kurva EQ sama dengan versi web) */
function coef(t, f, g, q, sr) {
  const w = 2 * Math.PI * f / sr, c = Math.cos(w), s = Math.sin(w), A = Math.pow(10, g / 40); let b0, b1, b2, a0, a1, a2;
  if (t === 'peaking') { const al = s / (2 * q); b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; }
  else if (t === 'lowshelf' || t === 'highshelf') { const al = s / 2 * Math.SQRT2, k = 2 * Math.sqrt(A) * al;
    if (t === 'lowshelf') { b0 = A * ((A + 1) - (A - 1) * c + k); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - k); a0 = (A + 1) + (A - 1) * c + k; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - k; }
    else { b0 = A * ((A + 1) + (A - 1) * c + k); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - k); a0 = (A + 1) - (A - 1) * c + k; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - k; } }
  else if (t === 'notch') { const al = s / (2 * q); b0 = 1; b1 = -2 * c; b2 = 1; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; }
  else { const al = s / (2 * Math.pow(10, q / 20)); a0 = 1 + al; a1 = -2 * c; a2 = 1 - al;
    if (t === 'highpass') { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; } else { b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; } }
  return [b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0]; }
function bmag(b, fr, out, mul) { const sr = meter.sr, [b0, b1, b2, a1, a2] = coef(b.t, b.f, b.g, b.q, sr);
  for (let i = 0; i < fr.length; i++) { const w = 2 * Math.PI * fr[i] / sr, c1 = Math.cos(w), s1 = Math.sin(w), c2 = Math.cos(2 * w), s2 = Math.sin(2 * w);
    const nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2), dr = 1 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
    const m = Math.sqrt((nr * nr + ni * ni) / (dr * dr + di * di)); out[i] = mul ? out[i] * m : m; } }
const engine = {
  bins: 1024,
  on(id, v) { const m = M[id]; if (v === undefined) return m.on; m.on = v; send('m_' + id, v ? 1 : 0); },
  param(id, k, v) { const m = M[id]; if (v === undefined) return m.v[k]; m.v[k] = v; send(id + '_' + k, v); },
  band(i, o) { if (o) { Object.assign(EQ[i], o); if ('f' in o) send('eq_f' + i, o.f); if ('g' in o) send('eq_g' + i, o.g); if ('q' in o) send('eq_q' + i, o.q); if ('on' in o) send('eq_o' + i, o.on ? 1 : 0); if ('t' in o) send('eq_t' + i, TYPES.indexOf(o.t)); } return EQ[i]; },
  response(fr, mg, ph, out) { out.fill(1); if (M.eq.on) EQ.forEach(b => { if (b.on) bmag(b, fr, out, true); }); },
  bandResponse(i, fr, mg, ph) { bmag(EQ[i], fr, mg, false); ph.fill(0); },
  responseOf(id, fr, mg, ph, out) { out.fill(1); if (id === 'air' && M.air.on) { const v = M.air.v; bmag({t: 'peaking', f: 4500, g: v.pres * .4, q: .7}, fr, out, true); bmag({t: 'highshelf', f: 10000, g: v.air * .5, q: 1}, fr, out, true); } },
  reduction(id) { return meter.g[id] || 0; },
  io(id) { return meter.io[id] || {i: 0, o: 0}; },
  nrLevels() { return meter.nl || []; }, bandGR() { return meter.bgr || [0, 0, 0, 0]; }, scope() { return [NOGRAPH, NOGRAPH]; },
  spectrum(a) { a.set(meter.spec.length === a.length ? meter.spec : meter.spec.subarray(0, a.length)); return meter.sr / 2; },
  levels() { return {pk: meter.pk, rms: meter.rms}; }
};
/* Dari C++: status parameter (otomasi host / preset) dan data meter */
function applyState(s) {
  let modsChanged = false;
  for (const k in s) { const v = s[k]; let r;
    if ((r = /^m_(\w+)$/.exec(k))) { if (M[r[1]] && M[r[1]].on !== !!v) { M[r[1]].on = !!v; modsChanged = true; } }
    else if ((r = /^eq_([fgqot])(\d)$/.exec(k))) { const b = EQ[+r[2]]; if (r[1] === 'o') b.on = !!v; else if (r[1] === 't') b.t = TYPES[v | 0] || 'peaking'; else b[r[1]] = v; }
    else if ((r = /^([a-z]+)_(\w+)$/.exec(k)) && M[r[1]]) M[r[1]].v[r[2]] = v; }
  document.querySelectorAll('.kn').forEach(d => d.refresh && d.refresh()); if (modsChanged) { refreshSide(); show(cur); } }
function applyMeter(m) {
  meter.pk = m.pk; meter.rms = m.rms; meter.sr = m.sr || 48000; ctx.sampleRate = meter.sr;
  if (m.lb) m.lb.forEach(e => lkBlock(e)); if (m.tp > lk.tp) lk.tp = m.tp; meter.nl = m.nl || []; meter.g.gate = m.gg; meter.g.deess = m.dg; meter.bgr = m.bg || [0, 0, 0, 0]; meter.g.comp = m.cg; meter.g.lim = m.lg; meter.io.comp = {i: m.ci, o: m.co}; meter.io.lim = {i: m.li, o: m.lo};
  if (m.spec) for (let i = 0; i < m.spec.length && i < 1024; i++) meter.spec[i] = m.spec[i]; }
/* MIDI dari host (controller REY): hanya K2-K6 (CC21-25) dan buka modul (CC109-120), diolah oleh kode MIDI web yang sama */
function applyMidi(list) { if (!window.__midi) return; list.forEach(d => { const a = d[1]; if ((d[0] & 0xF0) === 0xB0 && ((a >= 21 && a <= 25) || a === 105 || (a >= 109 && a <= 120))) { try { window.__midi.onMsg({data: d}); } catch (e) {} } }); }
if (JB) { JB.addEventListener('midi', applyMidi); JB.addEventListener('state', applyState); JB.addEventListener('meter', applyMeter); JB.emitEvent('ready', {}); }
else { /* tanpa plugin (buka di browser): data meter contoh supaya tampilan bisa dilihat */
  setInterval(() => { const t = performance.now() / 1000; applyMeter({pk: .5 + .2 * Math.sin(t), rms: .12, sr: 48000, cg: -3 - 2 * Math.sin(t * 2), lg: -1, ci: .5, co: .35, li: .35, lo: .3,
    spec: Array.from({length: 1024}, (_, i) => -30 - 40 * Math.log10(1 + i / 8) + 5 * Math.sin(i / 7 + t))}); }, 50); }
