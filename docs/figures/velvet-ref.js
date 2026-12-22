// Velvet reference model (JavaScript).
// This is NOT the plugin. It is a direct, offline transcription of the algorithm in the
// write-up, used to generate every figure from real computation instead of hand-drawn curves.
// Runs in the browser (inlined into the write-up) and in Node (for sanity checks).

(function (root) {
  "use strict";

  // ---------- small utilities ----------
  function mulberry32(seed) {
    return function () {
      seed |= 0; seed = (seed + 0x6d2b79f5) | 0;
      let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
      t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
  }
  const dB = (p) => 10 * Math.log10(p + 1e-20);

  // In-place iterative radix-2 complex FFT. inverse=true computes the unscaled inverse.
  function makeFFT(N) {
    const levels = Math.log2(N) | 0;
    const rev = new Uint32Array(N);
    for (let i = 0; i < N; i++) {
      let r = 0;
      for (let b = 0; b < levels; b++) r |= ((i >>> b) & 1) << (levels - 1 - b);
      rev[i] = r;
    }
    const cos = new Float64Array(N / 2), sin = new Float64Array(N / 2);
    for (let i = 0; i < N / 2; i++) { cos[i] = Math.cos((2 * Math.PI * i) / N); sin[i] = Math.sin((2 * Math.PI * i) / N); }
    return function fft(re, im, inverse) {
      for (let i = 0; i < N; i++) {
        const j = rev[i];
        if (j > i) { let t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
      }
      const sgn = inverse ? 1 : -1;
      for (let size = 2; size <= N; size <<= 1) {
        const half = size >>> 1, step = N / size;
        for (let i = 0; i < N; i += size) {
          for (let j = 0, k = 0; j < half; j++, k += step) {
            const wr = cos[k], wi = sgn * sin[k];
            const a = i + j, b = a + half;
            const xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
            re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
          }
        }
      }
    };
  }

  // RBJ peaking EQ, applied in place.
  function peaking(x, fs, f0, gainDb, Q) {
    const A = Math.pow(10, gainDb / 40), w = (2 * Math.PI * f0) / fs, al = Math.sin(w) / (2 * Q);
    const a0 = 1 + al / A;
    const b0 = (1 + al * A) / a0, b1 = (-2 * Math.cos(w)) / a0, b2 = (1 - al * A) / a0;
    const a1 = (-2 * Math.cos(w)) / a0, a2 = (1 - al / A) / a0;
    let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (let i = 0; i < x.length; i++) {
      const y = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
      x2 = x1; x1 = x[i]; y2 = y1; y1 = y; x[i] = y;
    }
  }

  // ---------- the test clip ----------
  // 1.6 s, 48 kHz. A vocal-like harmonic tone with broad formants (should be left alone),
  // a fixed narrow resonance at 3.2 kHz (should be tamed), a whistle at ~6 kHz from
  // 0.45–1.05 s (should be caught and released), a snare-ish noise burst at 0.20 s and a
  // sibilant burst at 1.20 s (broadband: should mostly pass).
  function makeTestClip(fs = 48000, dur = 1.6) {
    const n = Math.round(fs * dur), x = new Float64Array(n), rnd = mulberry32(7);
    const f0b = 170, formants = [[550, 2.2], [1500, 1.6], [2600, 1.2]];
    const fg = (f) => 1 + formants.reduce((s, [fc, g]) => s + g * Math.exp(-0.5 * Math.pow(Math.log2(f / fc) / 0.3, 2)), 0);
    const H = Math.floor(12000 / f0b), amp = new Float64Array(H + 1), ph = new Float64Array(H + 1);
    for (let h = 1; h <= H; h++) amp[h] = 0.05 * Math.pow(h, -0.9) * fg(h * f0b);
    for (let i = 0; i < n; i++) {
      const t = i / fs, f0 = f0b * (1 + 0.012 * Math.sin(2 * Math.PI * 5.2 * t));
      const env = Math.min(1, t / 0.02, (dur - t) / 0.02);
      let s = 0;
      for (let h = 1; h <= H; h++) { ph[h] += (2 * Math.PI * h * f0) / fs; s += amp[h] * Math.sin(ph[h]); }
      s *= env;
      s += 0.0015 * (rnd() * 2 - 1); // noise floor
      if (t >= 0.2 && t < 0.5) s += 0.35 * (rnd() * 2 - 1) * Math.exp(-(t - 0.2) / 0.045); // snare-ish
      x[i] = s;
    }
    peaking(x, fs, 3200, 16, 18); // the fixed resonance (think: a ringy room mode / mic peak)
    // sibilant burst, band-limited ~5–10 kHz
    const sib = new Float64Array(n);
    for (let i = Math.round(1.2 * fs); i < Math.round(1.36 * fs); i++) {
      const t = i / fs; sib[i] = 0.05 * (rnd() * 2 - 1) * Math.min(1, (t - 1.2) / 0.01, (1.36 - t) / 0.02);
    }
    peaking(sib, fs, 7000, 12, 0.8);
    let wph = 0;
    for (let i = 0; i < n; i++) {
      const t = i / fs;
      x[i] += sib[i];
      if (t >= 0.45 && t < 1.05) {
        wph += (2 * Math.PI * 6000 * (1 + 0.003 * Math.sin(2 * Math.PI * 6 * t))) / fs;
        x[i] += 0.012 * Math.sin(wph) * Math.min(1, (t - 0.45) / 0.015, (1.05 - t) / 0.015);
      }
    }
    return { x, fs, dur };
  }

  // ---------- parameter mapping (identical to the write-up's table) ----------
  function mapParams(p) {
    return {
      depth: p.depth,                                   // dB, ceiling of reduction
      envOct: Math.pow(2, -p.sharpness / 3.3),          // envelope width in octaves (1.0 → ~0.12)
      maskOct: Math.pow(2, -p.sharpness / 3.3) / 3,     // gain-mask smoothing width in octaves
      theta: 2 + 0.8 * p.selectivity,                    // dB above envelope before anything happens
      knee: p.mode === "hard" ? 3 : 8,                  // dB, transfer-curve knee
      attack: p.attack / 1000, release: p.release / 1000,
      fLo: p.focusLo, fHi: p.focusHi,
      skirt: p.skirt != null ? p.skirt : 0.18,          // octaves of inward fade at each range edge
      envMinHz: 500,                                    // envelope never narrower than this (full width)
      detTau: 0.015,                                    // detection integration time, s
      clipMargin: 6,                                    // dB, robust-envelope clip margin
    };
  }

  // Window [lo, hi] for bin k: widthOct octaves wide (geometric), but never narrower than
  // ±minHalf bins. The floor matters at low frequencies, where an octave-proportional window
  // gets narrower than the spacing between harmonics and would mistake every harmonic for a
  // resonance.
  function win(k, K, r, minHalf) {
    let lo = Math.floor(k / r), hi = Math.ceil(k * r);
    if (k - lo < minHalf) lo = k - minHalf;
    if (hi - k < minHalf) hi = k + minHalf;
    return [Math.max(1, lo), Math.min(K, hi)];
  }

  // Log-frequency boxcar over bins 1..K using prefix sums. widthOct = full width in octaves.
  function logBox(src, out, K, widthOct, prefix, minHalf = 1) {
    prefix[0] = 0;
    for (let k = 0; k <= K; k++) prefix[k + 1] = prefix[k] + src[k];
    const r = Math.pow(2, widthOct / 2);
    for (let k = 1; k <= K; k++) {
      const [lo, hi] = win(k, K, r, minHalf);
      out[k] = (prefix[hi + 1] - prefix[lo]) / (hi - lo + 1);
    }
    out[0] = out[1];
  }

  // Log-frequency min filter (erosion). Widens each cut so the following boxcar turns it
  // into a smooth bell without diluting its depth.
  function logMin(src, out, K, widthOct, minHalf = 1) {
    const r = Math.pow(2, widthOct / 2);
    for (let k = 1; k <= K; k++) {
      const [lo, hi] = win(k, K, r, minHalf);
      let m = 0;
      for (let j = lo; j <= hi; j++) if (src[j] < m) m = src[j];
      out[k] = m;
    }
    out[0] = out[1];
  }

  // Focus weighting: exactly 0 at and outside [fLo, fHi] (fLo <= 0 / fHi >= 1e9 switch an edge
  // off), with a raised-cosine transition sk octaves wide running inward from each edge.
  function focusWeight(f, fLo, fHi, sk = 0.18) {
    if (f <= 0) return 0;
    if (fLo > 0 && f <= fLo) return 0;
    if (fHi < 1e9 && f >= fHi) return 0;
    let w = 1;
    if (fLo > 0) { const d = Math.log2(f / fLo); if (d < sk) w *= 0.5 - 0.5 * Math.cos((Math.PI * d) / sk); }
    if (fHi < 1e9) { const d = Math.log2(fHi / f); if (d < sk) w *= 0.5 - 0.5 * Math.cos((Math.PI * d) / sk); }
    return w;
  }

  // ---------- the processor ----------
  // Offline STFT processor. Returns output plus per-frame internals for the figures.
  function processClip(x, fs, params, opts = {}) {
    const N = opts.N || 2048, Hop = N / 4, K = N / 2, P = mapParams(params);
    const fft = makeFFT(N);
    const w = new Float64Array(N);
    for (let i = 0; i < N; i++) w[i] = Math.sqrt(0.5 - 0.5 * Math.cos((2 * Math.PI * i) / N)); // sqrt-Hann (periodic)
    const olaNorm = 1 / 2; // sum of Hann at 75% overlap = 2
    const total = x.length + 2 * N, xin = new Float64Array(total), y = new Float64Array(total);
    xin.set(x, N);
    const frames = Math.floor((total - N) / Hop) + 1;
    const re = new Float64Array(N), im = new Float64Array(N);
    const Ps = new Float64Array(K + 1), Pc = new Float64Array(K + 1), E1 = new Float64Array(K + 1), E = new Float64Array(K + 1);
    const Gt = new Float64Array(K + 1), Gm = new Float64Array(K + 1), Gs = new Float64Array(K + 1), G = new Float64Array(K + 1);
    const envHalf = Math.max(1, Math.round((P.envMinHz / 2) * N / fs));
    const pre = new Float64Array(K + 2), W = new Float64Array(K + 1);
    for (let k = 0; k <= K; k++) W[k] = focusWeight((k * fs) / N, P.fLo, P.fHi, P.skirt);
    const aDet = Math.exp(-Hop / (fs * P.detTau));
    const aAtt = Math.exp(-Hop / (fs * P.attack)), aRel = Math.exp(-Hop / (fs * P.release));
    const keep = opts.keep || {};
    const rec = { frames, Hop, N, fs, times: [], G: [], snap: null, trace: [] };
    const snapFrame = keep.snapTime != null ? Math.round((keep.snapTime * fs + N) / Hop) - 2 : -1;
    const traceBin = keep.traceHz ? Math.round((keep.traceHz * N) / fs) : -1;

    for (let f = 0; f < frames; f++) {
      const s0 = f * Hop;
      for (let i = 0; i < N; i++) { re[i] = xin[s0 + i] * w[i]; im[i] = 0; }
      fft(re, im, false);
      // 1. detection spectrum: power, integrated over ~15 ms
      for (let k = 0; k <= K; k++) {
        const p = re[k] * re[k] + im[k] * im[k];
        Ps[k] = f === 0 ? p : aDet * Ps[k] + (1 - aDet) * p;
      }
      // 2. robust log-frequency envelope (power domain), two passes with clipping
      logBox(Ps, E1, K, P.envOct, pre, envHalf);
      const cm = Math.pow(10, P.clipMargin / 10);
      for (let k = 0; k <= K; k++) Pc[k] = Math.min(Ps[k], E1[k] * cm);
      logBox(Pc, E, K, P.envOct, pre, envHalf);
      // 3. excess over envelope+threshold → target gain (dB, ≤ 0), weighted by focus
      for (let k = 0; k <= K; k++) {
        const ex = dB(Ps[k]) - dB(E[k]) - P.theta;
        Gt[k] = ex > 0 ? -P.depth * (1 - Math.exp(-ex / P.knee)) * W[k] : 0;
      }
      // 4. shape the mask across frequency: widen (min filter) then smooth (boxcar), so each
      //    cut is a bell rather than a one-bin notch, and keeps its depth
      logMin(Gt, Gm, K, P.maskOct, 2);
      logBox(Gm, Gs, K, P.maskOct, pre, 2);
      for (let k = 0; k <= K; k++) if (W[k] <= 0) Gs[k] = 0; // cuts never spill past the range edges
      // 5. per-bin attack/release in time
      for (let k = 0; k <= K; k++) {
        const a = Gs[k] < G[k] ? aAtt : aRel;
        G[k] = f === 0 ? Gs[k] : a * G[k] + (1 - a) * Gs[k];
      }
      // 6. apply real, zero-phase gains (mirror for negative frequencies), resynthesize
      for (let k = 0; k <= K; k++) {
        const g = Math.pow(10, G[k] / 20);
        re[k] *= g; im[k] *= g;
        if (k > 0 && k < K) { re[N - k] *= g; im[N - k] *= g; }
      }
      fft(re, im, true);
      for (let i = 0; i < N; i++) y[s0 + i] += (re[i] / N) * w[i] * olaNorm;

      const tc = (s0 + N / 2 - N) / fs; // frame centre, in clip time
      if (keep.G) { rec.times.push(tc); rec.G.push(Float32Array.from(G)); }
      if (f === snapFrame) {
        rec.snap = { t: tc, L: Array.from(Ps, dB), E: Array.from(E, dB), theta: P.theta, Gt: Array.from(Gt), G: Array.from(G), frame: f };
      }
      if (traceBin >= 0) rec.trace.push({ t: tc, target: Gs[traceBin], gain: G[traceBin] });
    }
    const out = y.subarray(N, N + x.length);
    return { y: Float64Array.from(out), rec };
  }

  // Analysis-only pass (same STFT + detection integration) to measure a signal's spectrum
  // at one frame — used to show the true output spectrum, not an estimate.
  function analyzeFrame(x, fs, t, N = 2048) {
    const Hop = N / 4, K = N / 2, fft = makeFFT(N), w = new Float64Array(N);
    for (let i = 0; i < N; i++) w[i] = Math.sqrt(0.5 - 0.5 * Math.cos((2 * Math.PI * i) / N));
    const total = x.length + 2 * N, xin = new Float64Array(total); xin.set(x, N);
    const target = Math.round((t * fs + N) / Hop) - 2, Ps = new Float64Array(K + 1);
    const re = new Float64Array(N), im = new Float64Array(N), aDet = Math.exp(-Hop / (fs * 0.015));
    for (let f = Math.max(0, target - 12); f <= target; f++) {
      for (let i = 0; i < N; i++) { re[i] = xin[f * Hop + i] * w[i]; im[i] = 0; }
      fft(re, im, false);
      for (let k = 0; k <= K; k++) { const p = re[k] * re[k] + im[k] * im[k]; Ps[k] = aDet * Ps[k] + (1 - aDet) * p; }
    }
    return Array.from(Ps, dB);
  }

  function transferCurve(depth, knee, theta, maxEx = 24) {
    const pts = [];
    for (let e = 0; e <= maxEx; e += 0.25) { const ex = e - theta; pts.push([e, ex > 0 ? -depth * (1 - Math.exp(-ex / knee)) : 0]); }
    return pts;
  }

  const api = { makeTestClip, processClip, analyzeFrame, mapParams, transferCurve, focusWeight, dB };
  if (typeof module !== "undefined" && module.exports) module.exports = api; else root.VelvetRef = api;
})(typeof self !== "undefined" ? self : this);
