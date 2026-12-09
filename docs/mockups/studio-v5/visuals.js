/* Chained Up Audio — Studio-Grade Mastering Waveform & Spectrogram Engine (v5)
   - Real pixel-dense continuous filled audio waveforms (1 vertex/px, multi-octave
     deterministic audio micro-peaks + smooth inner RMS core — ZERO scanlines,
     ZERO bumpy caterpillar blobs, ZERO thick cartoon outlines).
   - UMBRA & STARBURZT: true DOWNWARD resonance/transient suppression animation:
     top frosted curtain drops down from 0 dB AND presses the live spectrum peaks
     DOWNWARD with one unbroken, continuous optical trace (zero broken white lines).
   - 100% unified obsidian OLED visual grammar across all 10 plugins. */

(function () {
  'use strict';

  const PALETTES = {
    chrome: {
      well: '#030305',
      grid: 'rgba(255, 255, 255, 0.028)',
      gridMaj: 'rgba(255, 255, 255, 0.062)',
      ink: '#f1f0ec',
      inkRgb: [241, 240, 236],
      steel: '#a4a4b4',
      dim: '#666676',
      acc: '#a88cf2',
      accRgb: [168, 140, 242],
      accHi: '#e2d7ff',
      accHiRgb: [226, 215, 255],
      accLo: '#48289c',
      accLoRgb: [72, 40, 156],
      alt: '#eb72b0',
      altRgb: [235, 114, 176],
      ref: '#e3c482',
      refRgb: [227, 196, 130],
      ok: '#34d399',
      cyan: '#60a5fa',
      green: '#4ade80'
    },
    frost: {
      well: '#020408',
      grid: 'rgba(210, 235, 255, 0.030)',
      gridMaj: 'rgba(210, 235, 255, 0.068)',
      ink: '#eef5fc',
      inkRgb: [238, 245, 252],
      steel: '#94aec8',
      dim: '#5a748e',
      acc: '#84ccfc',
      accRgb: [132, 204, 252],
      accHi: '#def2ff',
      accHiRgb: [222, 242, 255],
      accLo: '#1858a4',
      accLoRgb: [24, 88, 164],
      alt: '#f086bc',
      altRgb: [240, 134, 188],
      ref: '#ebd090',
      refRgb: [235, 208, 144],
      ok: '#34d399',
      cyan: '#7dd3fc',
      green: '#4ade80'
    },
    lime: {
      well: '#030403',
      grid: 'rgba(225, 248, 196, 0.028)',
      gridMaj: 'rgba(225, 248, 196, 0.060)',
      ink: '#f0f4e9',
      inkRgb: [240, 244, 233],
      steel: '#9aa68c',
      dim: '#606b54',
      acc: '#aef230',
      accRgb: [174, 242, 48],
      accHi: '#e4ffa8',
      accHiRgb: [228, 255, 168],
      accLo: '#3e6e0c',
      accLoRgb: [62, 110, 12],
      alt: '#ed6aa4',
      altRgb: [237, 106, 164],
      ref: '#92a4f8',
      refRgb: [146, 164, 248],
      ok: '#34d399',
      cyan: '#60a5fa',
      green: '#4ade80'
    }
  };

  function rgba(rgb, a) {
    return `rgba(${rgb[0]},${rgb[1]},${rgb[2]},${a})`;
  }

  // Deterministic high-frequency audio sample hash (0..1) for realistic DAW peak envelopes
  function hash1(n) {
    const x = Math.sin(n * 127.1 + 311.7) * 43758.5453123;
    return x - Math.floor(x);
  }
  function audioNoise(x, seed = 1) {
    const i = Math.floor(x);
    const f = x - i;
    const u = f * f * (3 - 2 * f);
    const a = hash1(i + seed * 97.3);
    const b = hash1(i + 1 + seed * 97.3);
    return a + (b - a) * u;
  }
  // Multi-octave realistic audio peak texture (dense, organic, NEVER a smooth sine worm)
  function audioPeakTexture(px, seed = 1) {
    return 0.44
      + 0.30 * audioNoise(px * 0.42, seed)
      + 0.16 * audioNoise(px * 1.15, seed + 11)
      + 0.10 * audioNoise(px * 2.40, seed + 29);
  }

  // Smooth Catmull-Rom cubic Bezier spline (for frequency curves & transfer curves ONLY)
  function traceSmooth(ctx, pts, moveToFirst = true) {
    const n = pts.length;
    if (n < 2) return;
    if (moveToFirst) ctx.moveTo(pts[0].x, pts[0].y);
    else ctx.lineTo(pts[0].x, pts[0].y);
    const k = 1 / 6;
    for (let i = 0; i < n - 1; i++) {
      const p0 = pts[Math.max(0, i - 1)];
      const p1 = pts[i];
      const p2 = pts[i + 1];
      const p3 = pts[Math.min(n - 1, i + 2)];
      ctx.bezierCurveTo(
        p1.x + (p2.x - p0.x) * k, p1.y + (p2.y - p0.y) * k,
        p2.x - (p3.x - p1.x) * k, p2.y - (p3.y - p1.y) * k,
        p2.x, p2.y
      );
    }
  }

  function strokeCrisp(ctx, drawPathFn, color, width = 1.15) {
    ctx.save();
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    ctx.beginPath();
    drawPathFn();
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.stroke();
    ctx.restore();
  }

  // REAL STUDIO DAW WAVEFORM POLYGON (1 vertex per CSS pixel — Ableton 12 / ShaperBox 3 / Pro-L 2)
  // Renders ONE continuous anti-aliased peak polygon + smooth inner RMS core (zero scanlines, zero blobs!)
  function drawStudioWaveform(ctx, x0, x1, midY, maxHalfH, envFn, rgb, opts = {}) {
    const {
      peakAlpha = 0.42,
      rmsAlpha = 0.44,
      coreRgb = rgb,
      seed = 1,
      stepPx = 1.0,
      rmsRatio = 0.52,
      edgeAlpha = 0.0
    } = opts;

    const width = Math.max(2, x1 - x0);
    const steps = Math.max(4, Math.floor(width / stepPx));
    const topY = new Float32Array(steps + 1);
    const botY = new Float32Array(steps + 1);
    const rTop = new Float32Array(steps + 1);
    const rBot = new Float32Array(steps + 1);
    const xs = new Float32Array(steps + 1);

    for (let i = 0; i <= steps; i++) {
      const u = i / steps;
      const x = x0 + u * width;
      xs[i] = x;
      const res = envFn(u, i);
      const amp = typeof res === 'number' ? res : res.peak;
      const rms = typeof res === 'number' ? res * rmsRatio : res.rms;
      const asym = 0.90 + 0.20 * audioNoise(i * 0.55, seed + 53);
      const texHi = audioPeakTexture(i, seed);
      const texLo = audioPeakTexture(i + 0.5, seed + 7);

      const hHi = Math.max(0.4, amp * texHi * asym * maxHalfH);
      const hLo = Math.max(0.4, amp * texLo * (2 - asym) * maxHalfH);
      topY[i] = midY - hHi;
      botY[i] = midY + hLo;

      const rH = Math.max(0.3, rms * (0.86 + 0.14 * audioNoise(i * 0.18, seed + 3)) * maxHalfH);
      rTop[i] = midY - rH;
      rBot[i] = midY + rH;
    }

    ctx.save();
    // 1. Continuous anti-aliased Peak Polygon (solid studio DAW fill, zero vertical bar gaps)
    ctx.beginPath();
    ctx.moveTo(xs[0], topY[0]);
    for (let i = 1; i <= steps; i++) ctx.lineTo(xs[i], topY[i]);
    for (let i = steps; i >= 0; i--) ctx.lineTo(xs[i], botY[i]);
    ctx.closePath();

    const gPeak = ctx.createLinearGradient(0, midY - maxHalfH, 0, midY + maxHalfH);
    gPeak.addColorStop(0.0, rgba(rgb, peakAlpha * 1.25));
    gPeak.addColorStop(0.5, rgba(rgb, peakAlpha * 0.55));
    gPeak.addColorStop(1.0, rgba(rgb, peakAlpha * 1.25));
    ctx.fillStyle = gPeak;
    ctx.fill();

    if (edgeAlpha > 0) {
      ctx.strokeStyle = rgba(coreRgb, edgeAlpha);
      ctx.lineWidth = 0.85;
      ctx.stroke();
    }

    // 2. Smooth Inner RMS Energy Core (STARBURZT velvet-to-luminous core)
    if (rmsAlpha > 0) {
      ctx.beginPath();
      ctx.moveTo(xs[0], rTop[0]);
      for (let i = 1; i <= steps; i++) ctx.lineTo(xs[i], rTop[i]);
      for (let i = steps; i >= 0; i--) ctx.lineTo(xs[i], rBot[i]);
      ctx.closePath();

      const gRms = ctx.createLinearGradient(0, midY - maxHalfH * rmsRatio, 0, midY + maxHalfH * rmsRatio);
      gRms.addColorStop(0.0, rgba(coreRgb, rmsAlpha * 0.65));
      gRms.addColorStop(0.5, rgba(coreRgb, rmsAlpha * 1.15));
      gRms.addColorStop(1.0, rgba(coreRgb, rmsAlpha * 0.65));
      ctx.fillStyle = gRms;
      ctx.fill();
    }
    ctx.restore();
  }

  const LOG_MIN = Math.log10(20);
  const LOG_MAX = Math.log10(20000);
  function freqToX(hz, left, width) {
    const u = (Math.log10(Math.max(20, Math.min(20000, hz))) - LOG_MIN) / (LOG_MAX - LOG_MIN);
    return left + u * width;
  }
  function uToFreq(u) {
    return Math.pow(10, LOG_MIN + u * (LOG_MAX - LOG_MIN));
  }

  function logBump(hz, center, octWidth, amp) {
    const oct = Math.log2(hz / center);
    return amp * Math.exp(-0.5 * (oct / octWidth) * (oct / octWidth));
  }

  function acousticTexture(u, hz, t) {
    const hi = 0.25 + 0.75 * Math.min(1, Math.max(0, (Math.log10(hz) - 2.0) / 2.2));
    return (
      Math.sin(u * 56 + t * 1.15) * 0.85 +
      Math.sin(u * 114 - t * 0.85 + 1.1) * 0.50 +
      Math.cos(u * 192 + t * 1.45 + 0.4) * 0.26
    ) * hi;
  }

  function smoothERB(src, baseRadius = 1.25) {
    const n = src.length;
    const out = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const u = i / (n - 1);
      const rad = baseRadius * (0.72 + 0.68 * u);
      const r = Math.ceil(rad * 2.4);
      let sum = 0, wSum = 0;
      for (let k = -r; k <= r; k++) {
        const j = Math.max(0, Math.min(n - 1, i + k));
        const w = Math.exp(-0.5 * (k / rad) * (k / rad));
        sum += src[j] * w;
        wSum += w;
      }
      out[i] = sum / wSum;
    }
    return out;
  }

  function drawFreqGrid(ctx, box, pal, options = {}) {
    const {
      freqs = [30, 50, 100, 200, 500, 1000, 2000, 5000, 10000],
      dbLines = [-12, -6, 0, 6, 12],
      dbMin = -16,
      dbMax = 16,
      rightLabels = true,
      leftLabels = null,
      zeroLine = true
    } = options;

    ctx.save();
    for (const d of [10, 100, 1000, 10000]) {
      for (let m = 1; m < 10; m++) {
        const f = d * m;
        if (f < 21 || f > 19800) continue;
        const x = Math.round(freqToX(f, box.l, box.w)) + 0.5;
        const isMajor = freqs.includes(f);
        if (isMajor || m === 2 || m === 5) {
          ctx.strokeStyle = isMajor ? pal.gridMaj : pal.grid;
          ctx.lineWidth = 1;
          ctx.beginPath();
          ctx.moveTo(x, box.t); ctx.lineTo(x, box.b);
          ctx.stroke();
        }
        const tickH = isMajor ? 4.5 : 2.0;
        ctx.fillStyle = isMajor ? 'rgba(255,255,255,0.22)' : 'rgba(255,255,255,0.08)';
        ctx.fillRect(x - 0.5, box.b - tickH, 1, tickH);
      }
    }

    for (const db of dbLines) {
      const norm = (db - dbMin) / (dbMax - dbMin);
      const y = Math.round(box.b - norm * box.h) + 0.5;
      ctx.strokeStyle = (zeroLine && db === 0) ? 'rgba(255,255,255,0.12)' : pal.grid;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(box.l, y); ctx.lineTo(box.r, y);
      ctx.stroke();

      if (rightLabels) {
        ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
        ctx.fillStyle = db === 0 ? pal.steel : pal.dim;
        ctx.textAlign = 'left';
        ctx.textBaseline = 'middle';
        ctx.fillText(db > 0 ? `+${db}` : `${db}`, box.r + 7, y);
      }
    }

    if (leftLabels) {
      ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
      ctx.textAlign = 'right';
      ctx.textBaseline = 'middle';
      for (const item of leftLabels) {
        ctx.fillStyle = item.color || pal.dim;
        ctx.fillText(item.text, box.l - 7, item.y);
      }
    }

    ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (const f of freqs) {
      const x = freqToX(f, box.l, box.w);
      ctx.fillText(f >= 1000 ? `${f / 1000}k` : `${f}`, x, box.b + 7);
    }
    ctx.restore();
  }

  // Subtle compact top-down GR telemetry curtain (confined cleanly above the EQ/sensitivity zone
  // so it never crosses curves or competes with the main live frequency spectrum)
  function drawFrostedCurtain(ctx, box, pts, zeroY, maxDropPx, pal) {
    ctx.save();
    ctx.beginPath();
    ctx.moveTo(box.l, zeroY);
    traceSmooth(ctx, pts, false);
    ctx.lineTo(box.r, zeroY);
    ctx.closePath();

    const grad = ctx.createLinearGradient(0, zeroY, 0, zeroY + maxDropPx);
    grad.addColorStop(0.00, rgba(pal.accLoRgb, 0.04));
    grad.addColorStop(0.50, rgba(pal.accRgb, 0.16));
    grad.addColorStop(1.00, rgba(pal.accHiRgb, 0.34));
    ctx.fillStyle = grad;
    ctx.fill();
    ctx.restore();

    strokeCrisp(ctx, () => traceSmooth(ctx, pts, true), rgba(pal.accHiRgb, 0.56), 1.0);
  }

  // Calm studio-silver background spectrum
  function drawSilverSpectrum(ctx, box, pts, pal, fillTopAlpha = 0.13, strokeAlpha = 0.42) {
    ctx.save();
    ctx.beginPath();
    traceSmooth(ctx, pts, true);
    ctx.lineTo(box.r, box.b);
    ctx.lineTo(box.l, box.b);
    ctx.closePath();
    const g = ctx.createLinearGradient(0, box.t + box.h * 0.22, 0, box.b);
    g.addColorStop(0, rgba(pal.inkRgb, fillTopAlpha));
    g.addColorStop(0.65, rgba(pal.inkRgb, fillTopAlpha * 0.30));
    g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = g;
    ctx.fill();
    strokeCrisp(ctx, () => traceSmooth(ctx, pts, true), rgba(pal.inkRgb, strokeAlpha), 1.05);
    ctx.restore();
  }

  // BIDIRECTIONAL LIVE SPECTRUM SHAPING (shared by UMBRA & STARBURZT):
  // Reflects resonance/transient suppression (downward) OR boost (upward) directly inside
  // the main frequency spectrum with a rich luminous accent glow between inputPts and outputPts.
  function drawDownwardSuppressionOnSpectrum(ctx, box, inputPts, outputPts, pal) {
    const N = inputPts.length;
    ctx.save();

    // 1. Calm studio-silver incoming reference spectrum
    drawSilverSpectrum(ctx, box, inputPts, pal, 0.11, 0.38);

    // 2. Clip to the exact shaped delta region (works for both cut/downward & boost/upward!)
    ctx.save();
    ctx.beginPath();
    traceSmooth(ctx, inputPts, true);
    for (let i = N - 1; i >= 0; i--) ctx.lineTo(outputPts[i].x, outputPts[i].y);
    ctx.closePath();
    ctx.clip();

    const xStart = Math.floor(box.l);
    const xEnd = Math.ceil(box.r);
    for (let px = xStart; px < xEnd; px++) {
      const fIdx = ((px - box.l) / box.w) * (N - 1);
      const i0 = Math.max(0, Math.min(N - 2, Math.floor(fIdx)));
      const frac = Math.max(0, Math.min(1, fIdx - i0));
      const yIn = inputPts[i0].y + (inputPts[i0 + 1].y - inputPts[i0].y) * frac;
      const yOut = outputPts[i0].y + (outputPts[i0 + 1].y - outputPts[i0].y) * frac;
      const delta = yOut - yIn; // > 0 means cut/suppression (downward); < 0 means boost (upward)
      const mag = Math.abs(delta);
      if (mag < 0.7) continue;
      const strength = Math.min(1, 0.32 + (mag / 34) * 0.68);
      // Gradient radiates from soft at the original input edge to luminous bright at the live output contour
      const g = ctx.createLinearGradient(0, yIn, 0, yOut);
      g.addColorStop(0.00, rgba(pal.accLoRgb, 0.20 * strength));
      g.addColorStop(0.45, rgba(pal.accRgb, 0.56 * strength));
      g.addColorStop(0.84, rgba(pal.accRgb, 0.82 * strength));
      g.addColorStop(1.00, rgba(pal.accHiRgb, 0.96 * strength));
      ctx.fillStyle = g;
      const top = Math.min(yIn, yOut);
      ctx.fillRect(px, top - 1, 1, mag + 2);
    }
    ctx.restore();

    // 3. Soft luminous halo + crisp continuous output spectrum contour
    strokeCrisp(ctx, () => traceSmooth(ctx, outputPts, true), rgba(pal.accRgb, 0.28), 3.6);
    strokeCrisp(ctx, () => traceSmooth(ctx, outputPts, true), rgba(pal.accHiRgb, 0.95), 1.4);
    ctx.restore();
  }

  // =========================================================================
  // 1. UMBRA — Downward Resonance Suppression + 8-Band Dynamic EQ
  // =========================================================================
  const umbraState = {
    n: 300,
    inSpec: null,
    outSpec: null,
    suppCur: null,
    depth: 0.84,
    nodes: [
      { id: 1, hz: 58, db: 0, type: 'hp', color: '#a288e3', active: true },
      { id: 2, hz: 225, db: 2.0, type: 'bell', color: '#60a5fa', active: false },
      { id: 4, hz: 1580, db: -1.8, dyn: -3.6, type: 'dyn', color: '#4ade80', active: false },
      { id: 7, hz: 6900, db: 2.4, type: 'shelf', color: '#f062a8', active: false }
    ]
  };

  function eqCurveDb(hz) {
    let db = -10 * Math.log10(1 + Math.pow(58 / hz, 4.4));
    db += logBump(hz, 225, 0.72, 2.0);
    db += logBump(hz, 1580, 0.40, -4.4);
    db += (1 / (1 + Math.exp(-3.4 * Math.log2(hz / 4800)))) * 2.5;
    return db;
  }

  function renderUmbra(ctx, W, H, t, dt, pal, opts = {}) {
    const N = umbraState.n;
    const depthScale = opts.depth !== undefined ? opts.depth : umbraState.depth;
    if (!umbraState.inSpec) {
      umbraState.inSpec = new Float32Array(N);
      umbraState.outSpec = new Float32Array(N);
      umbraState.suppCur = new Float32Array(N);
    }

    const box = { l: 42, r: W - 36, t: 44, b: H - 28 };
    box.w = box.r - box.l;
    box.h = box.b - box.t;

    const rawIn = new Float32Array(N);
    const rawSupp = new Float32Array(N);
    const pulse = 0.5 + 0.5 * Math.sin(t * 2.0);
    const swell = 0.5 + 0.5 * Math.sin(t * 1.15 + 0.8);
    const shimmer = 0.5 + 0.5 * Math.cos(t * 2.7);

    for (let i = 0; i < N; i++) {
      const u = i / (N - 1);
      const hz = uToFreq(u);
      const body = -34
        + logBump(hz, 58, 0.52, 16 + 3.0 * pulse)
        + logBump(hz, 155, 0.46, 15 + 2.2 * Math.sin(t * 1.6))
        + logBump(hz, 390, 0.52, 13.5 + 2.0 * swell)
        + logBump(hz, 1080, 0.58, 12.6 + 1.8 * pulse)
        + logBump(hz, 2750, 0.58, 11.4 + 2.0 * shimmer)
        + logBump(hz, 6400, 0.62, 7.6 + 1.6 * pulse)
        + acousticTexture(u, hz, t);

      const fLow = logBump(hz, 260 + 8 * Math.sin(t * 0.6), 0.16, 2.4 + 0.8 * swell);
      const fMid1 = logBump(hz, 590 + 14 * Math.cos(t * 0.8), 0.12, 4.6 + 1.4 * pulse);
      const fMid2 = logBump(hz, 1140 + 22 * Math.sin(t * 1.0), 0.085, 6.4 + 2.0 * swell);
      const fCluster = logBump(hz, 2150 + 35 * Math.cos(t * 0.9), 0.15, 5.2 + 1.6 * pulse)
        + logBump(hz, 3180 + 28 * Math.sin(t * 1.3), 0.062, 9.8 + 2.8 * shimmer)
        + logBump(hz, 4350 + 30 * Math.cos(t * 1.1), 0.055, 6.2 + 2.2 * pulse);
      const fAir = logBump(hz, 6850 + 55 * Math.sin(t * 1.2), 0.095, 7.8 + 2.4 * (0.5 + 0.5 * Math.cos(t * 2.3)))
        + logBump(hz, 10200, 0.14, 3.6 + 1.2 * shimmer);

      const resEnergy = fLow + fMid1 + fMid2 + fCluster + fAir;
      // Smooth incoming spectrum with ZERO upward spikes; suppression notches dip cleanly DOWNWARD
      rawIn[i] = body;
      rawSupp[i] = Math.min(14.5, (resEnergy * 0.92 + Math.max(0, acousticTexture(u, hz, t) * 0.40)) * depthScale);
    }

    const smIn = smoothERB(rawIn, 1.30);
    const smSupp = smoothERB(rawSupp, 1.18);

    const atk = opts.snap ? 1.0 : 1 - Math.exp(-dt / 0.030);
    const rel = opts.snap ? 1.0 : 1 - Math.exp(-dt / 0.22);
    const sAtk = opts.snap ? 1.0 : 1 - Math.exp(-dt / 0.038);
    const sRel = opts.snap ? 1.0 : 1 - Math.exp(-dt / 0.25);

    let maxCut = 0, maxCutIdx = 0;
    for (let i = 0; i < N; i++) {
      umbraState.inSpec[i] += (smIn[i] - umbraState.inSpec[i]) * (smIn[i] > umbraState.inSpec[i] ? atk : rel);
      umbraState.suppCur[i] += (smSupp[i] - umbraState.suppCur[i]) * (smSupp[i] > umbraState.suppCur[i] ? sAtk : sRel);
      if (umbraState.suppCur[i] > maxCut) {
        maxCut = umbraState.suppCur[i];
        maxCutIdx = i;
      }
      // Output reflects live resonance suppression prominently right on the main spectrum
      umbraState.outSpec[i] = umbraState.inSpec[i] - umbraState.suppCur[i] * 1.48;
    }

    const cutNum = document.getElementById('umbra-max-cut');
    const cutBar = document.getElementById('umbra-max-cut-bar');
    if (cutNum && cutBar) {
      cutNum.textContent = `-${maxCut.toFixed(1)} dB`;
      cutBar.style.width = `${Math.min(100, (maxCut / 14) * 100)}%`;
    }

    ctx.clearRect(0, 0, W, H);
    const grZeroY = box.t;
    // Confine top GR telemetry strip to top 18% of aperture so it NEVER crosses the EQ curve or nodes
    const grScalePxPerDb = (box.h * 0.18) / 14;
    drawFreqGrid(ctx, box, pal, {
      dbLines: [-12, -6, 0, 6, 12],
      dbMin: -16,
      dbMax: 16,
      leftLabels: [
        { text: 'GR', y: grZeroY + 4, color: pal.accHi },
        { text: '-6', y: grZeroY + 6 * grScalePxPerDb },
        { text: '-12', y: grZeroY + 12 * grScalePxPerDb }
      ]
    });

    const specY = (db) => box.b - Math.max(0, Math.min(1, (db + 46) / 56)) * box.h;
    const eqY = (db) => box.b - ((db + 16) / 32) * box.h;

    const inPts = [], outPts = [], suppPts = [];
    for (let i = 0; i < N; i++) {
      const x = box.l + (i / (N - 1)) * box.w;
      inPts.push({ x, y: specY(umbraState.inSpec[i]) });
      outPts.push({ x, y: specY(umbraState.outSpec[i]) });
      suppPts.push({ x, y: grZeroY + umbraState.suppCur[i] * grScalePxPerDb });
    }

    ctx.save();
    ctx.beginPath();
    ctx.rect(box.l, box.t, box.w, box.h);
    ctx.clip();

    // 1. Live Spectrum with DOWNWARD suppression carving cleanly into the output curve
    drawDownwardSuppressionOnSpectrum(ctx, box, inPts, outPts, pal);

    // 2. Top Frosted-White Suppression Curtain dropping down from 0 dB
    drawFrostedCurtain(ctx, box, suppPts, grZeroY, 14 * grScalePxPerDb, pal);

    // 3. Clean Dynamic EQ Transfer Curve
    const eqPts = [];
    for (let i = 0; i < N; i++) {
      const hz = uToFreq(i / (N - 1));
      eqPts.push({ x: box.l + (i / (N - 1)) * box.w, y: eqY(eqCurveDb(hz)) });
    }
    ctx.beginPath();
    traceSmooth(ctx, eqPts, true);
    ctx.lineTo(box.r, eqY(0));
    ctx.lineTo(box.l, eqY(0));
    ctx.closePath();
    ctx.fillStyle = rgba(pal.accRgb, 0.055);
    ctx.fill();
    strokeCrisp(ctx, () => traceSmooth(ctx, eqPts, true), rgba(pal.accHiRgb, 0.88), 1.35);

    // 4. Solid Range Calipers
    const rangeL = freqToX(200, box.l, box.w);
    const rangeR = freqToX(16000, box.l, box.w);
    ctx.strokeStyle = rgba(pal.inkRgb, 0.11);
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(rangeL, box.t); ctx.lineTo(rangeL, box.b);
    ctx.moveTo(rangeR, box.t); ctx.lineTo(rangeR, box.b);
    ctx.stroke();
    for (const rx of [rangeL, rangeR]) {
      ctx.beginPath();
      ctx.arc(rx, box.b - 12, 3.6, 0, Math.PI * 2);
      ctx.fillStyle = pal.well;
      ctx.fill();
      ctx.strokeStyle = rgba(pal.inkRgb, 0.55);
      ctx.lineWidth = 1.25;
      ctx.stroke();
    }

    // 5. Peak Resonance Liquid-Glass Micro-Tag
    if (maxCut > 3.5) {
      const peakX = box.l + (maxCutIdx / (N - 1)) * box.w;
      const peakY = grZeroY + maxCut * grScalePxPerDb;
      const peakHz = uToFreq(maxCutIdx / (N - 1));
      const tag = `${(peakHz / 1000).toFixed(2)} kHz · -${maxCut.toFixed(1)} dB`;

      ctx.beginPath();
      ctx.arc(peakX, peakY, 2.8, 0, Math.PI * 2);
      ctx.fillStyle = pal.ink;
      ctx.fill();

      ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
      const tw = ctx.measureText(tag).width + 14;
      const tx = Math.min(box.r - tw - 6, Math.max(box.l + 6, peakX + 10));
      const ty = Math.max(box.t + 6, peakY - 9);

      ctx.fillStyle = 'rgba(12, 12, 18, 0.80)';
      ctx.strokeStyle = 'rgba(255, 255, 255, 0.22)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.roundRect(tx, ty, tw, 18, 5);
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = pal.ink;
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      ctx.fillText(tag, tx + 7, ty + 9.5);
    }

    // 6. Minimal EQ Nodes
    for (const node of umbraState.nodes) {
      const nx = freqToX(node.hz, box.l, box.w);
      const ny = eqY(node.db);

      if (node.dyn) {
        const liveDyn = node.dyn * (0.8 + 0.2 * Math.sin(t * 2.5));
        const liveY = eqY(node.db + liveDyn);
        ctx.save();
        ctx.strokeStyle = node.color;
        ctx.globalAlpha = 0.65;
        ctx.lineWidth = 1.4;
        ctx.beginPath();
        ctx.moveTo(nx, ny); ctx.lineTo(nx, liveY);
        ctx.stroke();
        ctx.globalAlpha = 1;
        ctx.beginPath();
        ctx.arc(nx, liveY, 3.2, 0, Math.PI * 2);
        ctx.fillStyle = node.color;
        ctx.fill();
        ctx.restore();
      }

      if (node.active) {
        ctx.beginPath();
        ctx.arc(nx, ny, 13, 0, Math.PI * 2);
        ctx.fillStyle = rgba(pal.accRgb, 0.14);
        ctx.fill();
        ctx.strokeStyle = rgba(pal.accRgb, 0.42);
        ctx.lineWidth = 1;
        ctx.stroke();
      }

      ctx.beginPath();
      ctx.arc(nx, ny, 8.2, 0, Math.PI * 2);
      ctx.fillStyle = node.active ? pal.acc : 'rgba(10, 10, 15, 0.90)';
      ctx.fill();
      ctx.strokeStyle = node.active ? pal.ink : node.color;
      ctx.lineWidth = 1.35;
      ctx.stroke();

      ctx.font = '600 9px "Helvetica Neue", Helvetica, sans-serif';
      ctx.fillStyle = node.active ? '#070709' : node.color;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(String(node.id), nx, ny + 0.5);
    }
    ctx.restore();
  }

  // =========================================================================
  // 2. TRANZIT — Real Studio-Grade Pixel-Dense Waveform + Ducking Curve
  // =========================================================================
  function duckCurve(u) {
    if (u < 0.20) return 0.02;
    if (u > 0.64) return 1.0;
    const x = (u - 0.20) / (0.64 - 0.20);
    return x * x * (3 - 2 * x);
  }

  function renderTranzit(ctx, W, H, t, dt, pal) {
    const box = { l: 26, r: W - 44, t: 44, b: H - 30 };
    box.w = box.r - box.l;
    box.h = box.b - box.t;
    const midY = box.t + box.h * 0.52;

    ctx.clearRect(0, 0, W, H);
    ctx.save();
    for (let i = 0; i <= 16; i++) {
      const x = Math.round(box.l + (i / 16) * box.w) + 0.5;
      ctx.strokeStyle = i % 4 === 0 ? pal.gridMaj : pal.grid;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(x, box.t); ctx.lineTo(x, box.b);
      ctx.stroke();
    }
    for (const [label, norm] of [['0 dB', 0], ['-6.0', 0.5], ['-12.0', 1]]) {
      const y = Math.round(box.t + norm * box.h) + 0.5;
      ctx.strokeStyle = norm === 0.5 ? 'rgba(255,255,255,0.09)' : pal.grid;
      ctx.beginPath();
      ctx.moveTo(box.l, y); ctx.lineTo(box.r, y);
      ctx.stroke();
      ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
      ctx.fillStyle = norm === 0 ? pal.steel : pal.dim;
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      ctx.fillText(label, box.r + 7, y);
    }

    ['0', '1/4', '1/2', '3/4'].forEach((b, idx) => {
      ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
      ctx.fillStyle = pal.dim;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'top';
      ctx.fillText(b, box.l + (idx / 4) * box.w, box.b + 8);
    });
    ctx.textAlign = 'right';
    ctx.fillText('1/4 note · 484 ms', box.r, box.b + 8);

    const groove = 0.94 + 0.06 * Math.sin(t * 2.0);
    const maxH = box.h * 0.44;

    ctx.beginPath();
    ctx.rect(box.l, box.t, box.w, box.h);
    ctx.clip();

    // 1. Real Studio Kick Transient Waveform (warm gold, dense authentic decay)
    drawStudioWaveform(ctx, box.l, box.l + box.w * 0.46, midY, maxH, (u) => {
      const env = (u < 0.014 ? u / 0.014 : Math.exp(-(u - 0.014) * 5.2)) * groove;
      return { peak: env * 0.98, rms: env * 0.56 };
    }, pal.refRgb, { peakAlpha: 0.34, rmsAlpha: 0.30, seed: 3 });

    // 2. Pre-Duck Bass Ghost (subtle silver studio waveform showing untouched level)
    drawStudioWaveform(ctx, box.l, box.r, midY, maxH, (u) => {
      const base = (0.58 + 0.22 * Math.sin(u * Math.PI * 2.1 - 0.5) + 0.08 * Math.cos(u * Math.PI * 4.0)) * groove;
      return { peak: base * 0.78, rms: base * 0.42 };
    }, pal.inkRgb, { peakAlpha: 0.11, rmsAlpha: 0.06, seed: 7 });

    // 3. Sculpted Post-Duck Bass Waveform (STARBURZT velvet theme-accent glow)
    drawStudioWaveform(ctx, box.l, box.r, midY, maxH, (u) => {
      const base = (0.58 + 0.22 * Math.sin(u * Math.PI * 2.1 - 0.5) + 0.08 * Math.cos(u * Math.PI * 4.0)) * groove;
      const g = 0.09 + 0.91 * duckCurve(u);
      return { peak: base * 0.78 * g, rms: base * 0.44 * g };
    }, pal.accRgb, { peakAlpha: 0.58, rmsAlpha: 0.52, coreRgb: pal.accHiRgb, seed: 7 });

    // 4. Playhead Cursor
    const playU = (t * 0.55) % 1;
    const playX = box.l + playU * box.w;
    const trailG = ctx.createLinearGradient(playX - 30, 0, playX, 0);
    trailG.addColorStop(0, 'rgba(0,0,0,0)');
    trailG.addColorStop(1, rgba(pal.inkRgb, 0.07));
    ctx.fillStyle = trailG;
    ctx.fillRect(playX - 30, box.t, 30, box.h);

    ctx.strokeStyle = rgba(pal.inkRgb, 0.55);
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(playX, box.t); ctx.lineTo(playX, box.b);
    ctx.stroke();

    // 5. Crisp Ducking Curve (theme-reactive velvet edge)
    const curvePts = [];
    for (let i = 0; i <= 140; i++) {
      const u = i / 140;
      curvePts.push({ x: box.l + u * box.w, y: box.b - duckCurve(u) * box.h });
    }
    strokeCrisp(ctx, () => traceSmooth(ctx, curvePts, true), pal.accHi, 1.6);

    const playY = box.b - duckCurve(playU) * box.h;
    ctx.beginPath();
    ctx.arc(playX, playY, 3.6, 0, Math.PI * 2);
    ctx.fillStyle = pal.accHi;
    ctx.fill();

    ctx.restore();
    ctx.save();
    for (const cu of [0, 0.20, 0.42, 0.64, 1.0]) {
      const cx = box.l + cu * box.w;
      const cy = box.b - duckCurve(cu) * box.h;
      ctx.beginPath();
      ctx.arc(cx, cy, 5.2, 0, Math.PI * 2);
      ctx.fillStyle = pal.well;
      ctx.fill();
      ctx.strokeStyle = pal.ink;
      ctx.lineWidth = 1.5;
      ctx.stroke();
    }
    for (const tu of [0.31, 0.53]) {
      const tx = box.l + tu * box.w;
      const ty = box.b - duckCurve(tu) * box.h;
      ctx.beginPath();
      ctx.arc(tx, ty, 3.0, 0, Math.PI * 2);
      ctx.fillStyle = pal.acc;
      ctx.fill();
    }
    ctx.restore();
  }

  // =========================================================================
  // 3. QUAZAR — Unmistakable Enhanced Bass Sub + Harmonics Analyzer
  // =========================================================================
  function renderQuazar(ctx, W, H, t, dt, pal) {
    const box = { l: 22, r: W - 40, t: 44, b: H - 28 };
    box.w = box.r - box.l;
    box.h = box.b - box.t;
    ctx.clearRect(0, 0, W, H);

    drawFreqGrid(ctx, box, pal, {
      freqs: [30, 50, 100, 200, 500, 1000, 2000, 5000, 10000],
      dbLines: [-84, -72, -60, -48, -36, -24, -12],
      dbMin: -92,
      dbMax: -4,
      zeroLine: false
    });

    const N = 320;
    const f0 = 55.0;
    const fSub = 27.5;
    const breath = 0.5 + 0.5 * Math.sin(t * 1.8);

    const rawIn = new Float32Array(N);
    const rawEnh = new Float32Array(N);

    for (let i = 0; i < N; i++) {
      const u = i / (N - 1);
      const hz = uToFreq(u);
      let inDb = -88 + acousticTexture(u, hz, t) * 0.4;
      const harmonicAmps = [58, 52, 46, 41, 36, 32, 28, 24, 20, 17];
      for (let h = 1; h <= harmonicAmps.length; h++) {
        const w = Math.max(0.04, 0.11 / Math.pow(h, 0.45));
        inDb += logBump(hz, f0 * h, w, harmonicAmps[h - 1] * (0.96 + 0.04 * Math.sin(t * 1.9 + h)));
      }
      inDb += logBump(hz, 920, 0.48, 20) + logBump(hz, 2100, 0.42, 10);

      const subBoost = logBump(hz, fSub, 0.24, 76 + 3.5 * breath);
      const rootBoost = logBump(hz, f0, 0.22, 16 + 2.0 * breath);
      const harmBoost = logBump(hz, f0 * 2, 0.18, 12) + logBump(hz, f0 * 3, 0.20, 8.5);
      const enhDb = Math.max(inDb + rootBoost + harmBoost, -90 + subBoost + logBump(hz, 40, 0.35, 36));

      rawIn[i] = inDb;
      rawEnh[i] = Math.min(-7, enhDb);
    }

    const smIn = smoothERB(rawIn, 1.0);
    const smEnh = smoothERB(rawEnh, 1.15);
    const yOf = (db) => box.b - Math.max(0, Math.min(1, (db + 92) / 88)) * box.h;

    const inPts = [], enhPts = [];
    for (let i = 0; i < N; i++) {
      const x = box.l + (i / (N - 1)) * box.w;
      inPts.push({ x, y: yOf(smIn[i]) });
      enhPts.push({ x, y: yOf(smEnh[i]) });
    }

    ctx.save();
    ctx.beginPath();
    ctx.rect(box.l, box.t, box.w, box.h);
    ctx.clip();

    drawSilverSpectrum(ctx, box, inPts, pal, 0.12, 0.36);

    ctx.beginPath();
    traceSmooth(ctx, enhPts, true);
    for (let i = N - 1; i >= 0; i--) ctx.lineTo(inPts[i].x, inPts[i].y);
    ctx.closePath();
    const enhGrad = ctx.createLinearGradient(0, box.t + 16, 0, box.b);
    enhGrad.addColorStop(0.00, rgba(pal.accHiRgb, 0.85));
    enhGrad.addColorStop(0.32, rgba(pal.accRgb, 0.62));
    enhGrad.addColorStop(0.75, rgba(pal.accLoRgb, 0.30));
    enhGrad.addColorStop(1.00, rgba(pal.accLoRgb, 0.05));
    ctx.fillStyle = enhGrad;
    ctx.fill();

    strokeCrisp(ctx, () => traceSmooth(ctx, enhPts, true), pal.accHi, 1.35);

    const xSub = freqToX(fSub, box.l, box.w);
    const xNote = freqToX(f0, box.l, box.w);

    for (const h of [2, 3, 4]) {
      const hx = freqToX(f0 * h, box.l, box.w);
      ctx.strokeStyle = 'rgba(255,255,255,0.06)';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(hx, box.t + 26); ctx.lineTo(hx, box.b);
      ctx.stroke();
      ctx.font = '500 8.5px "Helvetica Neue", Helvetica, sans-serif';
      ctx.fillStyle = pal.dim;
      ctx.textAlign = 'center';
      ctx.fillText(`${h}f`, hx, box.t + 20);
    }

    ctx.strokeStyle = rgba(pal.accHiRgb, 0.45);
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(xSub, box.t + 20); ctx.lineTo(xSub, box.b);
    ctx.stroke();

    ctx.strokeStyle = 'rgba(255, 255, 255, 0.30)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(xNote, box.t + 20); ctx.lineTo(xNote, box.b);
    ctx.stroke();

    const idxSub = Math.round(((Math.log10(fSub) - LOG_MIN) / (LOG_MAX - LOG_MIN)) * (N - 1));
    const idxNote = Math.round(((Math.log10(f0) - LOG_MIN) / (LOG_MAX - LOG_MIN)) * (N - 1));
    const subPeakY = yOf(smEnh[Math.max(0, Math.min(N - 1, idxSub))]);
    const notePeakY = yOf(smEnh[Math.max(0, Math.min(N - 1, idxNote))]);

    ctx.beginPath();
    ctx.arc(xSub, subPeakY, 7.5, 0, Math.PI * 2);
    ctx.strokeStyle = rgba(pal.inkRgb, 0.42);
    ctx.lineWidth = 1;
    ctx.stroke();
    ctx.beginPath();
    ctx.arc(xSub, subPeakY, 3, 0, Math.PI * 2);
    ctx.fillStyle = pal.ink;
    ctx.fill();

    ctx.beginPath();
    ctx.arc(xNote, notePeakY, 3, 0, Math.PI * 2);
    ctx.fillStyle = pal.ink;
    ctx.fill();

    const boostTag = '+12.4 dB SUB';
    ctx.font = '600 9.5px "Helvetica Neue", Helvetica, sans-serif';
    const bw = ctx.measureText(boostTag).width + 14;
    const tagY = Math.max(box.t + 26, subPeakY + 12);
    ctx.fillStyle = 'rgba(12, 12, 18, 0.80)';
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.22)';
    ctx.beginPath();
    ctx.roundRect(xSub + 12, tagY, bw, 18, 5);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = pal.ink;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    ctx.fillText(boostTag, xSub + 19, tagY + 9.5);

    ctx.font = '600 9px "Helvetica Neue", Helvetica, sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = pal.accHi;
    ctx.fillText('SUB', xSub, box.t + 12);
    ctx.fillStyle = pal.ink;
    ctx.fillText('A1', xNote, box.t + 12);
    ctx.restore();
  }

  // =========================================================================
  // 4. STARBURZT — Downward Transient Suppression + Studio Activity Waveform
  // =========================================================================
  function renderStarburzt(ctx, W, H, t, dt, pal, opts = {}) {
    const topBox = { l: 42, r: W - 36, t: 42, b: H - 108 };
    topBox.w = topBox.r - topBox.l;
    topBox.h = topBox.b - topBox.t;

    const actBox = { l: 42, r: W - 36, t: H - 78, b: H - 14 };
    actBox.w = actBox.r - actBox.l;
    actBox.h = actBox.b - actBox.t;

    ctx.clearRect(0, 0, W, H);

    const topDropMax = topBox.h * 0.19;
    drawFreqGrid(ctx, topBox, pal, {
      dbLines: [-12, -6, 0, 6, 12],
      dbMin: -15,
      dbMax: 15,
      leftLabels: [
        { text: 'GR', y: topBox.t + 4, color: pal.accHi },
        { text: '-6', y: topBox.t + topDropMax * 0.50 },
        { text: '-12', y: topBox.t + topDropMax * 1.00 }
      ]
    });

    const N = 280;
    const pulse = 0.5 + 0.5 * Math.sin(t * 2.6);
    const hit = Math.pow(0.5 + 0.5 * Math.sin(t * 3.4), 3);

    const sensPts = [], preSpecPts = [], postSpecPts = [], cutPts = [];
    const yEq = (db) => topBox.b - ((db + 15) / 30) * topBox.h;

    const rawPre = new Float32Array(N);
    const rawCut = new Float32Array(N);

    for (let i = 0; i < N; i++) {
      const u = i / (N - 1);
      const hz = uToFreq(u);
      const hiWeight = 1 / (1 + Math.exp(-3.2 * Math.log2(hz / 1150)));
      const cutAmt = hiWeight * (4.4 + 3.6 * hit)
        + logBump(hz, 1380, 0.20, 3.8 * hit)
        + logBump(hz, 3900, 0.16, 5.2 * pulse)
        + logBump(hz, 8600, 0.22, 4.4 * hit);

      rawCut[i] = cutAmt;
      rawPre[i] = -5
        + logBump(hz, 68, 0.44, 15.5 + 2.8 * pulse)
        + logBump(hz, 195, 0.34, 10.5 + 2.2 * hit)
        + logBump(hz, 480, 0.36, 8.2 + 1.6 * pulse)
        + logBump(hz, 1450, 0.44, 6.2 + 2.2 * hit)
        + logBump(hz, 4200, 0.48, 5.8 + 2.8 * hit)
        + logBump(hz, 9800, 0.46, 5.2 + 2.4 * pulse)
        + acousticTexture(u, hz, t) * 0.85;
    }

    const smPre = smoothERB(rawPre, 1.25);
    const smCut = smoothERB(rawCut, 1.20);

    for (let i = 0; i < N; i++) {
      const u = i / (N - 1);
      const hz = uToFreq(u);
      const x = topBox.l + u * topBox.w;
      let sDb = -10 * Math.log10(1 + Math.pow(90 / hz, 3.2));
      sDb += logBump(hz, 1200, 0.45, 2.4);
      sDb += (1 / (1 + Math.exp(-3.0 * Math.log2(hz / 5400)))) * 5.2;

      sensPts.push({ x, y: yEq(sDb) });
      preSpecPts.push({ x, y: yEq(smPre[i]) });
      // Transient shaping reflected clearly on the main frequency spectrum (cut downward or boost upward)
      const isBoost = opts && opts.mode === 'boost';
      postSpecPts.push({ x, y: yEq(isBoost ? smPre[i] + smCut[i] * 0.85 : smPre[i] - smCut[i] * 0.92) });
      // Subtle top GR strip confined to top 19% — never crosses band nodes or sensitivity curve
      cutPts.push({ x, y: topBox.t + Math.min(1, smCut[i] / 14) * topDropMax });
    }

    ctx.save();
    ctx.beginPath();
    ctx.rect(topBox.l, topBox.t, topBox.w, topBox.h);
    ctx.clip();

    // 1. Live Spectrum with glowing transient shaping delta (downward cut or upward boost)
    drawDownwardSuppressionOnSpectrum(ctx, topBox, preSpecPts, postSpecPts, pal);

    // 2. Subtle Compact Top GR Strip (stays cleanly clear of nodes & curve)
    drawFrostedCurtain(ctx, topBox, cutPts, topBox.t, topDropMax, pal);

    // 3. Sensitivity Curve + Nodes
    strokeCrisp(ctx, () => traceSmooth(ctx, sensPts, true), rgba(pal.accHiRgb, 0.90), 1.4);

    const nodes = [
      { id: 'L', hz: 75, db: 0, col: pal.acc },
      { id: '1', hz: 165, db: -4.2, col: '#60a5fa' },
      { id: '2', hz: 1200, db: 2.4, col: '#2dd4bf', active: true },
      { id: '3', hz: 6800, db: 4.9, col: '#4ade80' },
      { id: 'H', hz: 18500, db: 0, col: pal.ref }
    ];
    for (const nd of nodes) {
      const nx = freqToX(nd.hz, topBox.l, topBox.w);
      const ny = yEq(nd.db);
      if (nd.active) {
        ctx.beginPath();
        ctx.arc(nx, ny, 13, 0, Math.PI * 2);
        ctx.fillStyle = 'rgba(45, 212, 191, 0.15)';
        ctx.fill();
        ctx.strokeStyle = 'rgba(45, 212, 191, 0.45)';
        ctx.lineWidth = 1;
        ctx.stroke();
      }
      ctx.beginPath();
      ctx.arc(nx, ny, 8.2, 0, Math.PI * 2);
      ctx.fillStyle = nd.active ? nd.col : 'rgba(8, 8, 12, 0.9)';
      ctx.fill();
      ctx.strokeStyle = nd.col;
      ctx.lineWidth = 1.35;
      ctx.stroke();

      ctx.font = '600 9px "Helvetica Neue", Helvetica, sans-serif';
      ctx.fillStyle = nd.active ? '#060a0a' : nd.col;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(nd.id, nx, ny + 0.5);
    }
    ctx.restore();

    // ---- Real Studio Pixel-Dense Transient Activity Waveform ----
    ctx.save();
    ctx.fillStyle = 'rgba(4, 4, 6, 0.86)';
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.08)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.roundRect(actBox.l, actBox.t, actBox.w, actBox.h, 6);
    ctx.fill();
    ctx.stroke();

    ctx.beginPath();
    ctx.roundRect(actBox.l + 1, actBox.t + 1, actBox.w - 2, actBox.h - 2, 5);
    ctx.clip();

    const midY = actBox.t + actBox.h * 0.5;
    ctx.strokeStyle = 'rgba(255,255,255,0.05)';
    ctx.beginPath();
    ctx.moveTo(actBox.l, midY); ctx.lineTo(actBox.r, midY);
    ctx.stroke();

    const scroll = t * 0.22;
    drawStudioWaveform(ctx, actBox.l, actBox.r, midY, actBox.h * 0.44, (u) => {
      const hitIdx = Math.floor(u * 8 + scroll * 8);
      const phase = (u * 8 + scroll * 8) % 1;
      const sustain = Math.exp(-phase * 5.2) * (0.68 + 0.32 * Math.sin(hitIdx * 1.9));
      return { peak: sustain, rms: sustain * 0.48 };
    }, pal.inkRgb, { peakAlpha: 0.22, rmsAlpha: 0.14, seed: 13 });

    drawStudioWaveform(ctx, actBox.l, actBox.r, midY, actBox.h * 0.46, (u) => {
      const hitIdx = Math.floor(u * 8 + scroll * 8);
      const phase = (u * 8 + scroll * 8) % 1;
      const attack = Math.exp(-phase * 24.0) * (0.85 + 0.15 * Math.cos(hitIdx * 2.7));
      return { peak: attack, rms: attack * 0.60 };
    }, pal.accHiRgb, { peakAlpha: 0.72, rmsAlpha: 0.55, coreRgb: pal.inkRgb, seed: 19 });

    ctx.font = '500 9px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('TRANSIENT ACTIVITY', actBox.l + 10, actBox.t + 13);
    ctx.textAlign = 'right';
    ctx.fillText('NOW', actBox.r - 10, actBox.t + 13);
    ctx.restore();
  }

  // =========================================================================
  // 5. FUZION — Studio Dual-Layer Bass Scope + Crossover + GR Curtain
  // =========================================================================
  function renderFuzion(ctx, W, H, t, dt, pal) {
    ctx.clearRect(0, 0, W, H);
    const padL = 18, padR = 34;

    const scopeBox = { l: padL, r: W - padR, t: 38, b: Math.round(H * 0.43) };
    scopeBox.w = scopeBox.r - scopeBox.l;
    scopeBox.h = scopeBox.b - scopeBox.t;

    const specBox = { l: padL, r: W - padR, t: scopeBox.b + 26, b: Math.round(H * 0.77) };
    specBox.w = specBox.r - specBox.l;
    specBox.h = specBox.b - specBox.t;

    const grBox = { l: padL, r: W - padR, t: specBox.b + 28, b: H - 14 };
    grBox.w = grBox.r - grBox.l;
    grBox.h = grBox.b - grBox.t;

    // ---- Panel A: Real Studio Dual-Layer Bass Oscilloscope ----
    ctx.save();
    const midY = scopeBox.t + scopeBox.h * 0.52;
    for (let i = 0; i <= 12; i++) {
      const gx = Math.round(scopeBox.l + (i / 12) * scopeBox.w) + 0.5;
      ctx.strokeStyle = i % 3 === 0 ? pal.gridMaj : pal.grid;
      ctx.beginPath();
      ctx.moveTo(gx, scopeBox.t); ctx.lineTo(gx, scopeBox.b);
      ctx.stroke();
    }
    for (const frac of [0.14, 0.33, 0.52, 0.71, 0.90]) {
      const y = Math.round(scopeBox.t + scopeBox.h * frac) + 0.5;
      ctx.strokeStyle = frac === 0.52 ? 'rgba(255,255,255,0.12)' : pal.grid;
      ctx.beginPath();
      ctx.moveTo(scopeBox.l, y); ctx.lineTo(scopeBox.r, y);
      ctx.stroke();
    }

    // 1. Dense Pixel-Resolution Top-Bass Audio Waveform Body behind the Sub Wave
    drawStudioWaveform(ctx, scopeBox.l, scopeBox.r, midY, scopeBox.h * 0.43, (u) => {
      const macro = 0.44 + 0.50 * Math.pow(Math.sin(u * Math.PI * 3.0 - t * 0.9), 2) * (0.55 + 0.45 * Math.sin(u * Math.PI));
      return { peak: macro * 0.92, rms: macro * 0.46 };
    }, pal.accRgb, { peakAlpha: 0.24, rmsAlpha: 0.16, seed: 23 });

    // 2. High-Resolution Multi-Harmonic Top-Bass Oscilloscope Signal
    const SN = 420;
    const subWave = [], topWave = [];
    for (let i = 0; i < SN; i++) {
      const u = i / (SN - 1);
      const x = scopeBox.l + u * scopeBox.w;
      const macro = 0.44 + 0.50 * Math.pow(Math.sin(u * Math.PI * 3.0 - t * 0.9), 2) * (0.55 + 0.45 * Math.sin(u * Math.PI));
      const subVal = Math.sin(u * Math.PI * 14 - t * 4.2) * macro * (scopeBox.h * 0.39);
      const topVal = (
        0.50 * Math.sin(u * Math.PI * 28 - t * 8.4) +
        0.28 * Math.sin(u * Math.PI * 42 - t * 12.6 + 0.45) +
        0.20 * Math.sin(u * Math.PI * 70 - t * 16.8 + 1.1) +
        0.14 * Math.cos(u * Math.PI * 112 - t * 21.0)
      ) * macro * (scopeBox.h * 0.34);

      subWave.push({ x, y: midY - subVal });
      topWave.push({ x, y: midY - topVal });
    }

    strokeCrisp(ctx, () => traceSmooth(ctx, topWave, true), rgba(pal.inkRgb, 0.46), 0.95);

    // 3. Phase-Locked Sub Fundamental Wave with STARBURZT velvet theme-accent fill
    ctx.beginPath();
    ctx.moveTo(scopeBox.l, midY);
    traceSmooth(ctx, subWave, false);
    ctx.lineTo(scopeBox.r, midY);
    ctx.closePath();
    const subG = ctx.createLinearGradient(0, scopeBox.t, 0, scopeBox.b);
    subG.addColorStop(0.0, rgba(pal.accHiRgb, 0.52));
    subG.addColorStop(0.5, rgba(pal.accRgb, 0.26));
    subG.addColorStop(1.0, rgba(pal.accHiRgb, 0.52));
    ctx.fillStyle = subG;
    ctx.fill();
    strokeCrisp(ctx, () => traceSmooth(ctx, subWave, true), pal.accHi, 1.45);
    ctx.restore();

    // ---- Panel B: Crossover + Harmonic Bridge ----
    ctx.save();
    ctx.font = '500 9px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('CROSSOVER + HARMONIC BRIDGE', specBox.l, specBox.t - 8);

    drawFreqGrid(ctx, specBox, pal, {
      freqs: [50, 100, 200, 500, 1000, 2000, 5000, 10000],
      dbLines: [-72, -48, -24],
      dbMin: -86,
      dbMax: -8,
      zeroLine: false
    });

    const FN = 260;
    const subSpec = [], topSpec = [];
    const ySpec = (db) => specBox.b - Math.max(0, Math.min(1, (db + 86) / 78)) * specBox.h;
    const breath = 0.5 + 0.5 * Math.sin(t * 1.8);

    for (let i = 0; i < FN; i++) {
      const u = i / (FN - 1);
      const hz = uToFreq(u);
      const x = specBox.l + u * specBox.w;
      const xoCut = 1 / (1 + Math.pow(hz / 110, 3.6));
      const xoHi = 1 - xoCut;
      const tex = acousticTexture(u, hz, t) * 0.9;

      const sDb = -82 + xoCut * (64 + 3.5 * breath) + logBump(hz, 52, 0.35, 9) + tex * xoCut * 0.4;
      const tDb = -82 + xoHi * (48 * Math.exp(-Math.max(0, Math.log2(hz / 260)) * 0.36) + 12) + logBump(hz, 235, 0.42, 8 + 2.5 * breath) + tex * xoHi;
      subSpec.push({ x, y: ySpec(sDb) });
      topSpec.push({ x, y: ySpec(tDb) });
    }

    ctx.beginPath();
    ctx.rect(specBox.l, specBox.t, specBox.w, specBox.h);
    ctx.clip();

    drawSilverSpectrum(ctx, specBox, topSpec, pal, 0.13, 0.46);

    ctx.beginPath();
    traceSmooth(ctx, subSpec, true);
    ctx.lineTo(specBox.r, specBox.b);
    ctx.lineTo(specBox.l, specBox.b);
    ctx.closePath();
    const sGrad = ctx.createLinearGradient(0, specBox.t, 0, specBox.b);
    sGrad.addColorStop(0.00, rgba(pal.accHiRgb, 0.72));
    sGrad.addColorStop(0.40, rgba(pal.accRgb, 0.44));
    sGrad.addColorStop(0.85, rgba(pal.accLoRgb, 0.14));
    sGrad.addColorStop(1.00, 'rgba(0,0,0,0)');
    ctx.fillStyle = sGrad;
    ctx.fill();
    strokeCrisp(ctx, () => traceSmooth(ctx, subSpec, true), pal.accHi, 1.35);

    const xoX = freqToX(110, specBox.l, specBox.w);
    ctx.strokeStyle = 'rgba(255,255,255,0.28)';
    ctx.beginPath();
    ctx.moveTo(xoX, specBox.t); ctx.lineTo(xoX, specBox.b);
    ctx.stroke();

    ctx.fillStyle = 'rgba(10,10,16,0.84)';
    ctx.strokeStyle = 'rgba(255,255,255,0.20)';
    ctx.beginPath();
    ctx.roundRect(xoX + 6, specBox.t + 6, 58, 18, 5);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = pal.ink;
    ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillText('XO 110 Hz', xoX + 12, specBox.t + 18);
    ctx.restore();

    // ---- Panel C: Smooth Frosted Gain-Reduction Curtain ----
    ctx.save();
    ctx.font = '500 9px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('GAIN REDUCTION', grBox.l, grBox.t - 6);

    ctx.fillStyle = 'rgba(4,4,6,0.82)';
    ctx.strokeStyle = 'rgba(255,255,255,0.07)';
    ctx.beginPath();
    ctx.roundRect(grBox.l, grBox.t, grBox.w, grBox.h, 6);
    ctx.fill();
    ctx.stroke();

    ctx.beginPath();
    ctx.roundRect(grBox.l + 1, grBox.t + 1, grBox.w - 2, grBox.h - 2, 5);
    ctx.clip();

    for (const frac of [0.33, 0.66]) {
      const gy = Math.round(grBox.t + grBox.h * frac) + 0.5;
      ctx.strokeStyle = pal.grid;
      ctx.beginPath();
      ctx.moveTo(grBox.l, gy); ctx.lineTo(grBox.r, gy);
      ctx.stroke();
    }

    const GN = 220;
    const grSub = [], grGlue = [];
    for (let i = 0; i < GN; i++) {
      const u = i / (GN - 1);
      const x = grBox.l + u * grBox.w;
      const p = (u * 5 + t * 0.45) % 1;
      const duck = Math.pow(Math.sin(Math.min(1, p * 1.8) * Math.PI), 1.55);
      grSub.push({ x, y: grBox.t + duck * 0.74 * grBox.h });
      grGlue.push({ x, y: grBox.t + (0.18 + 0.14 * duck) * grBox.h });
    }

    drawFrostedCurtain(ctx, grBox, grSub, grBox.t, grBox.h * 0.85, pal);
    strokeCrisp(ctx, () => traceSmooth(ctx, grGlue, true), rgba(pal.inkRgb, 0.45), 1.0);
    ctx.restore();
  }

  // =========================================================================
  // 6. ECLIPZE — Real Studio Mastering Track Overview Waveform
  // =========================================================================
  function renderEclipze(ctx, W, H, t, dt, pal) {
    ctx.clearRect(0, 0, W, H);
    const padL = 20, padR = 36;

    const waveBox = { l: padL, r: W - padR, t: 52, b: Math.round(H * 0.29) };
    waveBox.w = waveBox.r - waveBox.l;
    waveBox.h = waveBox.b - waveBox.t;

    const specBox = { l: padL, r: W - padR, t: waveBox.b + 34, b: Math.round(H * 0.74) };
    specBox.w = specBox.r - specBox.l;
    specBox.h = specBox.b - specBox.t;

    const lufsBox = { l: padL, r: W - padR, t: specBox.b + 34, b: H - 22 };
    lufsBox.w = lufsBox.r - lufsBox.l;
    lufsBox.h = lufsBox.b - lufsBox.t;

    ctx.save();
    ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('REFERENCE 1 · CLUB MASTER (REFERENCE)', waveBox.l + 150, 25);
    ctx.textAlign = 'right';
    ctx.fillStyle = pal.steel;
    ctx.fillText('2:30 · -5.5 LUFS as mastered', waveBox.r, 25);

    const midY = waveBox.t + waveBox.h * 0.5;
    const playU = (0.27 + t * 0.02) % 1;
    const playX = waveBox.l + playU * waveBox.w;

    const trackEnv = (u) => {
      // Authentic club track arrangement: intro -> drop 1 -> breakdown -> drop 2 -> outro
      let sec = 0.94;
      if (u < 0.09) sec = 0.48 + 0.12 * (u / 0.09);
      else if (u > 0.42 && u < 0.54) sec = 0.54 + 0.22 * ((u - 0.42) / 0.12);
      else if (u > 0.90) sec = 0.94 * (1 - (u - 0.90) / 0.13);
      return { peak: sec, rms: sec * 0.68 };
    };

    // Unplayed region (calm warm-gold studio waveform)
    ctx.save();
    ctx.beginPath();
    ctx.rect(playX, waveBox.t, waveBox.r - playX, waveBox.h);
    ctx.clip();
    drawStudioWaveform(ctx, waveBox.l, waveBox.r, midY, waveBox.h * 0.47, trackEnv, pal.refRgb, {
      peakAlpha: 0.24, rmsAlpha: 0.18, seed: 31
    });
    ctx.restore();

    // Played region (bright warm-gold studio waveform)
    ctx.save();
    ctx.beginPath();
    ctx.rect(waveBox.l, waveBox.t, playX - waveBox.l, waveBox.h);
    ctx.clip();
    drawStudioWaveform(ctx, waveBox.l, waveBox.r, midY, waveBox.h * 0.47, trackEnv, pal.refRgb, {
      peakAlpha: 0.62, rmsAlpha: 0.48, coreRgb: pal.inkRgb, seed: 31
    });
    ctx.restore();

    ctx.strokeStyle = 'rgba(255,255,255,0.08)';
    ctx.beginPath();
    ctx.moveTo(waveBox.l, midY); ctx.lineTo(waveBox.r, midY);
    ctx.stroke();

    ctx.strokeStyle = pal.ink;
    ctx.lineWidth = 1.3;
    ctx.beginPath();
    ctx.moveTo(playX, waveBox.t - 2); ctx.lineTo(playX, waveBox.b + 2);
    ctx.stroke();

    ctx.font = '500 9px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'center';
    for (const [lbl, fu] of [['0:30', 0.20], ['1:00', 0.40], ['1:30', 0.60], ['2:00', 0.80]]) {
      ctx.fillText(lbl, waveBox.l + fu * waveBox.w, waveBox.b + 10);
    }
    ctx.restore();

    // Panel B: Mix vs Reference Spectrum
    ctx.save();
    ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('SPECTRUM · MIX VS REFERENCE', specBox.l, specBox.t - 10);
    ctx.textAlign = 'right';
    ctx.fillStyle = pal.steel;
    ctx.fillText('DELTA   SUB -3.2 dB · MID -1.4 dB · AIR -2.1 dB', specBox.r, specBox.t - 10);

    drawFreqGrid(ctx, specBox, pal, {
      freqs: [50, 100, 200, 500, 1000, 2000, 5000, 10000],
      dbLines: [-72, -48, -24],
      dbMin: -86,
      dbMax: -6,
      zeroLine: false
    });

    const N = 280;
    const rawMix = new Float32Array(N);
    const rawRef = new Float32Array(N);
    const breath = 0.5 + 0.5 * Math.sin(t * 1.9);

    for (let i = 0; i < N; i++) {
      const u = i / (N - 1);
      const hz = uToFreq(u);
      const slope = -Math.max(0, Math.log2(hz / 65)) * 3.8;
      const base = -18 + slope
        + logBump(hz, 56, 0.42, 11 + 2.5 * breath)
        + logBump(hz, 220, 0.48, 4.5)
        + logBump(hz, 2400, 0.65, 5.2 + 1.4 * breath)
        + logBump(hz, 9500, 0.55, 3.8)
        + acousticTexture(u, hz, t) * 0.95;

      rawRef[i] = base;
      rawMix[i] = base - 3.6 - logBump(hz, 56, 0.45, 2.4) - logBump(hz, 8500, 0.6, 2.6) + Math.sin(u * 22 + t) * 0.8;
    }

    const smRef = smoothERB(rawRef, 1.2);
    const smMix = smoothERB(rawMix, 1.2);
    const yS = (db) => specBox.b - Math.max(0, Math.min(1, (db + 86) / 80)) * specBox.h;

    const refPts = [], mixPts = [];
    for (let i = 0; i < N; i++) {
      const x = specBox.l + (i / (N - 1)) * specBox.w;
      refPts.push({ x, y: yS(smRef[i]) });
      mixPts.push({ x, y: yS(smMix[i]) });
    }

    ctx.beginPath();
    ctx.rect(specBox.l, specBox.t, specBox.w, specBox.h);
    ctx.clip();

    // Mix spectrum with STARBURZT velvet theme-accent gradient
    ctx.beginPath();
    traceSmooth(ctx, mixPts, true);
    ctx.lineTo(specBox.r, specBox.b);
    ctx.lineTo(specBox.l, specBox.b);
    ctx.closePath();
    const mixG = ctx.createLinearGradient(0, specBox.t + 12, 0, specBox.b);
    mixG.addColorStop(0.00, rgba(pal.accHiRgb, 0.56));
    mixG.addColorStop(0.42, rgba(pal.accRgb, 0.30));
    mixG.addColorStop(1.00, rgba(pal.accLoRgb, 0.04));
    ctx.fillStyle = mixG;
    ctx.fill();

    ctx.beginPath();
    traceSmooth(ctx, refPts, true);
    for (let i = N - 1; i >= 0; i--) ctx.lineTo(mixPts[i].x, mixPts[i].y);
    ctx.closePath();
    ctx.fillStyle = rgba(pal.refRgb, 0.18);
    ctx.fill();

    strokeCrisp(ctx, () => traceSmooth(ctx, refPts, true), pal.ref, 1.25);
    strokeCrisp(ctx, () => traceSmooth(ctx, mixPts, true), pal.accHi, 1.35);
    ctx.restore();

    // Panel C: 30s LUFS
    ctx.save();
    ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('SHORT-TERM LOUDNESS (LAST 30 S · LUFS)', lufsBox.l, lufsBox.t - 8);

    ctx.fillStyle = 'rgba(4,4,6,0.78)';
    ctx.strokeStyle = 'rgba(255,255,255,0.07)';
    ctx.beginPath();
    ctx.roundRect(lufsBox.l, lufsBox.t, lufsBox.w, lufsBox.h, 6);
    ctx.fill();
    ctx.stroke();

    for (const [lbl, frac] of [['-6', 0.16], ['-18', 0.54], ['-30', 0.88]]) {
      const ly = Math.round(lufsBox.t + lufsBox.h * frac) + 0.5;
      ctx.strokeStyle = pal.grid;
      ctx.beginPath();
      ctx.moveTo(lufsBox.l, ly); ctx.lineTo(lufsBox.r, ly);
      ctx.stroke();
      ctx.fillStyle = pal.dim;
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      ctx.fillText(lbl, lufsBox.r + 7, ly);
    }

    const LN = 160;
    const refL = [], mixL = [];
    for (let i = 0; i < LN; i++) {
      const u = i / (LN - 1);
      const x = lufsBox.l + u * lufsBox.w;
      refL.push({ x, y: lufsBox.t + lufsBox.h * (0.20 + 0.04 * Math.sin(u * 14 + t * 0.6)) });
      mixL.push({ x, y: lufsBox.t + lufsBox.h * (0.56 + 0.06 * Math.cos(u * 12 - t * 0.7)) });
    }
    strokeCrisp(ctx, () => traceSmooth(ctx, refL, true), pal.ref, 1.35);
    strokeCrisp(ctx, () => traceSmooth(ctx, mixL, true), pal.ink, 1.35);
    ctx.restore();
  }

  // =========================================================================
  // 7. IMPLOZION — Real Studio Pixel-Dense Reverse-Reverb Riser + Hit Waveform
  // =========================================================================
  function renderImplozion(ctx, W, H, t, dt, pal) {
    ctx.clearRect(0, 0, W, H);
    const padL = 18, padR = 20;

    const waveBox = { l: padL, r: W - padR, t: 42, b: Math.round(H * 0.50) };
    waveBox.w = waveBox.r - waveBox.l;
    waveBox.h = waveBox.b - waveBox.t;

    const specBox = { l: padL, r: W - padR - 14, t: waveBox.b + 34, b: H - 22 };
    specBox.w = specBox.r - specBox.l;
    specBox.h = specBox.b - specBox.t;

    ctx.save();
    const midY = waveBox.t + waveBox.h * 0.52;
    const hitU = 0.76;
    const hitX = waveBox.l + hitU * waveBox.w;

    for (let i = 0; i <= 8; i++) {
      const x = Math.round(waveBox.l + (i / 8) * waveBox.w) + 0.5;
      ctx.strokeStyle = pal.grid;
      ctx.beginPath();
      ctx.moveTo(x, waveBox.t); ctx.lineTo(x, waveBox.b);
      ctx.stroke();
    }
    ctx.strokeStyle = 'rgba(255,255,255,0.07)';
    ctx.beginPath();
    ctx.moveTo(waveBox.l, midY); ctx.lineTo(waveBox.r, midY);
    ctx.stroke();

    // 1. Real Studio Reverse-Reverb Swell Polygon (STARBURZT velvet theme-accent glow)
    drawStudioWaveform(ctx, waveBox.l, hitX, midY, waveBox.h * 0.46, (p) => {
      const env = Math.pow(p, 2.25) * 0.90;
      return { peak: env, rms: env * 0.52 };
    }, pal.accRgb, { peakAlpha: 0.62, rmsAlpha: 0.52, coreRgb: pal.accHiRgb, seed: 41 });

    // 2. Real Studio Impact Hit Polygon (hitX .. right)
    drawStudioWaveform(ctx, hitX, waveBox.r, midY, waveBox.h * 0.47, (p) => {
      const env = Math.exp(-p * 6.2) * 0.98;
      return { peak: env, rms: env * 0.56 };
    }, pal.refRgb, { peakAlpha: 0.62, rmsAlpha: 0.46, coreRgb: pal.inkRgb, seed: 47 });

    ctx.strokeStyle = 'rgba(255,255,255,0.82)';
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    ctx.moveTo(hitX, waveBox.t); ctx.lineTo(hitX, waveBox.b);
    ctx.stroke();

    ctx.font = '600 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.ref;
    ctx.textAlign = 'left';
    ctx.fillText('HIT', hitX + 6, waveBox.t + 11);

    const playU = (t * 0.36) % 1;
    const playX = waveBox.l + playU * waveBox.w;
    ctx.strokeStyle = pal.ink;
    ctx.lineWidth = 1.15;
    ctx.beginPath();
    ctx.moveTo(playX, waveBox.t); ctx.lineTo(playX, waveBox.b);
    ctx.stroke();

    ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('1/2 · 0.86 s riser', waveBox.l, waveBox.b + 12);
    ctx.textAlign = 'right';
    ctx.fillText('Hall · decay 3.00 s', waveBox.r, waveBox.b + 12);
    ctx.restore();

    // Panel B: Riser Spectrum
    ctx.save();
    ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.dim;
    ctx.textAlign = 'left';
    ctx.fillText('RISER SPECTRUM · HALL', specBox.l, specBox.t - 8);

    drawFreqGrid(ctx, specBox, pal, {
      freqs: [50, 100, 200, 500, 1000, 2000, 5000, 10000],
      dbLines: [-60, -36, -12],
      dbMin: -78,
      dbMax: -4,
      rightLabels: false,
      zeroLine: false
    });

    const N = 260;
    const rawS = new Float32Array(N);
    const breath = 0.5 + 0.5 * Math.sin(t * 1.8);
    for (let i = 0; i < N; i++) {
      const u = i / (N - 1);
      const hz = uToFreq(u);
      const lc = -10 * Math.log10(1 + Math.pow(150 / hz, 4.2));
      rawS[i] = -32 + lc
        + logBump(hz, 185, 0.25, 16 + 2.5 * breath)
        + logBump(hz, 1400, 0.65, 5.5)
        + logBump(hz, 5800, 0.72, 6.2 + 2.0 * breath)
        + acousticTexture(u, hz, t) * 1.0;
    }
    const smS = smoothERB(rawS, 1.15);
    const yS = (db) => specBox.b - Math.max(0, Math.min(1, (db + 78) / 74)) * specBox.h;
    const pts = [];
    for (let i = 0; i < N; i++) pts.push({ x: specBox.l + (i / (N - 1)) * specBox.w, y: yS(smS[i]) });

    ctx.beginPath();
    ctx.rect(specBox.l, specBox.t, specBox.w, specBox.h);
    ctx.clip();

    // Riser spectrum with STARBURZT velvet theme-accent gradient
    ctx.beginPath();
    traceSmooth(ctx, pts, true);
    ctx.lineTo(specBox.r, specBox.b);
    ctx.lineTo(specBox.l, specBox.b);
    ctx.closePath();
    const risG = ctx.createLinearGradient(0, specBox.t + 8, 0, specBox.b);
    risG.addColorStop(0.00, rgba(pal.accHiRgb, 0.66));
    risG.addColorStop(0.45, rgba(pal.accRgb, 0.36));
    risG.addColorStop(1.00, rgba(pal.accLoRgb, 0.04));
    ctx.fillStyle = risG;
    ctx.fill();
    strokeCrisp(ctx, () => traceSmooth(ctx, pts, true), pal.accHi, 1.35);

    const lcX = freqToX(150, specBox.l, specBox.w);
    ctx.strokeStyle = 'rgba(255,255,255,0.28)';
    ctx.beginPath();
    ctx.moveTo(lcX, specBox.t); ctx.lineTo(lcX, specBox.b);
    ctx.stroke();
    ctx.font = '500 9px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.steel;
    ctx.fillText('LC 150 Hz', lcX + 6, specBox.b - 8);
    ctx.restore();
  }

  // =========================================================================
  // 8. CHRONOZ — Real Studio Pixel-Dense Vocal Waveform + Diamond Warp Pins
  // =========================================================================
  function renderChronoz(ctx, W, H, t, dt, pal) {
    ctx.clearRect(0, 0, W, H);
    const box = { l: 18, r: W - 18, t: 54, b: H - 22 };
    box.w = box.r - box.l;
    box.h = box.b - box.t;
    const midY = box.t + box.h * 0.52;

    ctx.save();
    const totalBeats = 18;
    for (let b = 0; b <= totalBeats; b++) {
      const x = Math.round(box.l + (b / totalBeats) * box.w) + 0.5;
      const isBar = b % 4 === 0;
      ctx.strokeStyle = isBar ? 'rgba(255,255,255,0.14)' : pal.grid;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(x, box.t); ctx.lineTo(x, box.b);
      ctx.stroke();

      if (isBar) {
        ctx.font = '600 9.5px "Helvetica Neue", Helvetica, sans-serif';
        ctx.fillStyle = b === 0 ? pal.ref : pal.steel;
        ctx.textAlign = 'left';
        ctx.fillText(`${b / 4 + 1}`, x + 5, box.t - 8);
      }

      if (b < totalBeats) {
        const py = box.t - 11;
        ctx.beginPath();
        ctx.moveTo(x, py - 3.6);
        ctx.lineTo(x + 3.6, py);
        ctx.lineTo(x, py + 3.6);
        ctx.lineTo(x - 3.6, py);
        ctx.closePath();
        ctx.fillStyle = b === 0 ? pal.ref : (isBar ? pal.ink : rgba(pal.accRgb, 0.55));
        ctx.fill();
      }
    }

    ctx.strokeStyle = 'rgba(255,255,255,0.07)';
    ctx.beginPath();
    ctx.moveTo(box.l, midY); ctx.lineTo(box.r, midY);
    ctx.stroke();

    const syllables = [0.2, 0.85, 1.9, 2.5, 3.1, 3.7, 4.4, 5.2, 5.9, 6.7, 7.6, 8.4, 9.1, 10.2, 10.9, 11.7, 12.6, 13.4, 14.3];
    drawStudioWaveform(ctx, box.l, box.r, midY, box.h * 0.42, (u) => {
      const beat = u * totalBeats;
      let env = 0;
      for (const sb of syllables) {
        const d = beat - sb;
        if (d >= -0.10 && d < 0.82) {
          const attack = d < 0 ? Math.exp(d * 24) : Math.exp(-d * 3.8);
          env = Math.max(env, attack * (0.72 + 0.28 * Math.sin(sb * 2.3)));
        }
      }
      return { peak: env, rms: env * 0.50 };
    }, pal.accRgb, { peakAlpha: 0.62, rmsAlpha: 0.50, coreRgb: pal.accHiRgb, seed: 59 });

    for (const sb of syllables) {
      const sx = box.l + (sb / totalBeats) * box.w;
      ctx.strokeStyle = rgba(pal.altRgb, 0.26);
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(sx, box.b - 18); ctx.lineTo(sx, box.b);
      ctx.stroke();
      ctx.beginPath();
      ctx.arc(sx, box.b - 5, 2.3, 0, Math.PI * 2);
      ctx.fillStyle = pal.alt;
      ctx.fill();
    }

    const playU = (t * 0.16) % 1;
    const playX = box.l + playU * box.w;
    ctx.strokeStyle = pal.ink;
    ctx.lineWidth = 1.25;
    ctx.beginPath();
    ctx.moveTo(playX, box.t); ctx.lineTo(playX, box.b);
    ctx.stroke();
    ctx.restore();
  }

  // =========================================================================
  // 9. PRYZM — Interactive 4-Bar Chord Progression Piano Roll
  // =========================================================================
  function renderPryzm(ctx, W, H, t, dt, pal) {
    ctx.clearRect(0, 0, W, H);
    const box = { l: 12, r: W - 12, t: 36, b: H - 20 };
    box.w = box.r - box.l;
    box.h = box.b - box.t;

    const chords = [
      { name: 'Am', notes: [0, 3, 7, 10, 14] },
      { name: 'Dm', notes: [2, 5, 9, 12, 16] },
      { name: 'G',  notes: [1, 5, 7, 11, 14] },
      { name: 'Am', notes: [0, 4, 7, 10, 15] },
      { name: 'Dm', notes: [2, 5, 9, 12, 16] },
      { name: 'G',  notes: [1, 5, 7, 11, 14] },
      { name: 'Am', notes: [0, 3, 7, 12, 15] },
      { name: 'Dm', notes: [2, 5, 9, 12, 17] }
    ];

    ctx.save();
    const rows = 20;
    const rowH = box.h / rows;
    for (let r = 0; r <= rows; r++) {
      const y = Math.round(box.t + r * rowH) + 0.5;
      ctx.strokeStyle = pal.grid;
      ctx.beginPath();
      ctx.moveTo(box.l, y); ctx.lineTo(box.r, y);
      ctx.stroke();
    }

    const colW = box.w / chords.length;
    chords.forEach((ch, idx) => {
      const x = box.l + idx * colW;
      ctx.fillStyle = idx % 2 === 0 ? rgba(pal.inkRgb, 0.06) : rgba(pal.inkRgb, 0.025);
      ctx.fillRect(x + 1, 6, colW - 2, 26);

      ctx.font = '600 15px "Helvetica Neue", Helvetica, sans-serif';
      ctx.fillStyle = pal.ink;
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      ctx.fillText(ch.name, x + 8, 19);

      ctx.strokeStyle = idx % 2 === 0 ? pal.gridMaj : pal.grid;
      ctx.beginPath();
      ctx.moveTo(Math.round(x) + 0.5, 6); ctx.lineTo(Math.round(x) + 0.5, box.b);
      ctx.stroke();

      ch.notes.forEach((n, ni) => {
        const ny = box.b - (n + 2) * rowH;
        const isMelody = ni === ch.notes.length - 1;
        ctx.fillStyle = isMelody ? pal.ink : rgba(pal.accHiRgb, 0.68);
        ctx.beginPath();
        ctx.roundRect(x + 4, ny + 1, colW - 8, Math.max(4, rowH - 3), 2);
        ctx.fill();
      });

      if (idx % 2 === 0) {
        ctx.font = '500 9px "Helvetica Neue", Helvetica, sans-serif';
        ctx.fillStyle = pal.dim;
        ctx.fillText(`${idx / 2 + 1}`, x + 4, box.b + 10);
      }
    });

    const playU = (0.31 + t * 0.14) % 1;
    const playX = box.l + playU * box.w;
    ctx.strokeStyle = pal.ink;
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(playX, 6); ctx.lineTo(playX, box.b);
    ctx.stroke();
    ctx.restore();
  }

  // =========================================================================
  // 10. SEIZMIC — Interactive 2-Bar House Bassline Grid
  // =========================================================================
  function renderSeizmic(ctx, W, H, t, dt, pal) {
    ctx.clearRect(0, 0, W, H);
    const box = { l: 40, r: W - 14, t: 28, b: H - 24 };
    box.w = box.r - box.l;
    box.h = box.b - box.t;

    const steps = 32;
    const rows = 25;
    const stepW = box.w / steps;
    const rowH = box.h / rows;

    ctx.save();
    const labels = { 0: 'F2', 7: 'C3', 12: 'F3', 19: 'C4', 24: 'F4' };
    for (let r = 0; r < rows; r++) {
      const y = box.b - (r + 1) * rowH;
      if (labels[r]) {
        ctx.fillStyle = rgba(pal.inkRgb, 0.04);
        ctx.fillRect(box.l, y, box.w, rowH);
        ctx.font = '500 9.5px "Helvetica Neue", Helvetica, sans-serif';
        ctx.fillStyle = pal.steel;
        ctx.textAlign = 'right';
        ctx.textBaseline = 'middle';
        ctx.fillText(labels[r], box.l - 8, y + rowH * 0.5);
      }
      ctx.strokeStyle = pal.grid;
      ctx.beginPath();
      ctx.moveTo(box.l, Math.round(y) + 0.5); ctx.lineTo(box.r, Math.round(y) + 0.5);
      ctx.stroke();
    }

    for (let s = 0; s <= steps; s++) {
      const x = Math.round(box.l + s * stepW) + 0.5;
      const isBar = s % 16 === 0;
      const isBeat = s % 4 === 0;
      ctx.strokeStyle = isBar ? 'rgba(255,255,255,0.16)' : (isBeat ? pal.gridMaj : pal.grid);
      ctx.beginPath();
      ctx.moveTo(x, box.t); ctx.lineTo(x, box.b);
      ctx.stroke();

      if (isBeat && s < steps) {
        ctx.fillStyle = 'rgba(255,255,255,0.24)';
        ctx.fillRect(x + 2, box.b + 7, 10, 2.5);
      }
    }

    ctx.font = '500 10px "Helvetica Neue", Helvetica, sans-serif';
    ctx.fillStyle = pal.steel;
    ctx.textAlign = 'left';
    ctx.fillText('Bar 1', box.l + 4, 15);
    ctx.fillText('Bar 2', box.l + box.w * 0.5 + 4, 15);
    ctx.textAlign = 'right';
    ctx.fillStyle = pal.dim;
    ctx.fillText('17 notes · 126 BPM', box.r, 15);

    const notes = [
      [1, 0, 1, ''], [2, 0, 1, ''], [3, 0, 1, ''],
      [6, 2, 1.5, 'G2'], [9, 0, 1, ''], [10, 7, 1.4, 'C3'],
      [13, 2, 1, ''], [14, 8, 1, ''], [15, 7, 1.2, ''],
      [17, 0, 1, ''], [18, 0, 1, ''],
      [19, 0, 3, 'F2', true], [22, 2, 3, 'G2', true], [25, 0, 1.4, 'F2'],
      [29, 0, 1, ''], [30, 7, 1, ''], [31, 19, 1, '']
    ];

    notes.forEach((n, idx) => {
      const [st, pitch, len, lbl, slide] = n;
      const nx = box.l + st * stepW + 1.5;
      const ny = box.b - (pitch + 1) * rowH + 1.5;
      const nw = len * stepW - 3;
      const nh = rowH - 3;

      if (slide && idx + 1 < notes.length) {
        const next = notes[idx + 1];
        const x1 = nx + nw;
        const y1 = ny + nh * 0.5;
        const x2 = box.l + next[0] * stepW + 1.5;
        const y2 = box.b - (next[1] + 1) * rowH + rowH * 0.5;
        ctx.strokeStyle = pal.alt;
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(x1, y1); ctx.lineTo(x2, y2);
        ctx.stroke();
      }

      ctx.fillStyle = pal.acc;
      ctx.beginPath();
      ctx.roundRect(nx, ny, nw, nh, 3);
      ctx.fill();
      ctx.strokeStyle = 'rgba(255,255,255,0.38)';
      ctx.lineWidth = 0.8;
      ctx.stroke();

      if (lbl) {
        ctx.font = '600 8.5px "Helvetica Neue", Helvetica, sans-serif';
        ctx.fillStyle = '#070709';
        ctx.textAlign = 'left';
        ctx.textBaseline = 'middle';
        ctx.fillText(lbl, nx + 4, ny + nh * 0.5 + 0.5);
      }
    });

    const playU = (0.17 + t * 0.24) % 1;
    const playX = box.l + playU * box.w;
    ctx.strokeStyle = pal.ink;
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(playX, box.t); ctx.lineTo(playX, box.b);
    ctx.stroke();
    ctx.restore();
  }

  // =========================================================================
  // 11. VAULTZ — Sample Audition Studio Waveform Preview
  // =========================================================================
  function renderVaultz(ctx, W, H, t, dt, pal) {
    ctx.clearRect(0, 0, W, H);
    const box = { l: 10, r: W - 10, t: 10, b: H - 10 };
    box.w = box.r - box.l;
    box.h = box.b - box.t;
    const midY = box.t + box.h * 0.5;

    ctx.save();
    // Subtle beat grid (4 beats)
    for (let i = 1; i < 8; i++) {
      const gx = Math.round(box.l + (box.w * i) / 8) + 0.5;
      ctx.strokeStyle = i % 2 === 0 ? pal.gridMaj : pal.grid;
      ctx.beginPath();
      ctx.moveTo(gx, box.t); ctx.lineTo(gx, box.b);
      ctx.stroke();
    }
    ctx.strokeStyle = 'rgba(255,255,255,0.08)';
    ctx.beginPath();
    ctx.moveTo(box.l, Math.round(midY) + 0.5);
    ctx.lineTo(box.r, Math.round(midY) + 0.5);
    ctx.stroke();

    // Studio rhythmic bass-loop sample envelope
    const env = (u) => {
      const beat = (u * 4) % 1;
      const kick = Math.exp(-beat * 8.5) * 0.92;
      const off = Math.exp(-Math.pow((beat - 0.52) / 0.22, 2)) * 0.62;
      const tail = 0.22 + 0.14 * Math.sin(u * Math.PI * 6);
      const peak = Math.min(0.95, Math.max(kick, off, tail));
      return { peak, rms: peak * 0.56 };
    };

    drawStudioWaveform(ctx, box.l, box.r, midY, box.h * 0.44, env, pal.accRgb, {
      peakAlpha: 0.46,
      rmsAlpha: 0.52,
      coreRgb: pal.accHiRgb,
      seed: 42
    });

    const playU = (0.34 + t * 0.18) % 1;
    const playX = box.l + playU * box.w;
    ctx.strokeStyle = pal.ink;
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(playX, box.t); ctx.lineTo(playX, box.b);
    ctx.stroke();
    ctx.restore();
  }

  window.CuaVisuals = {
    PALETTES,
    renderUmbra,
    renderTranzit,
    renderQuazar,
    renderStarburzt,
    renderFuzion,
    renderEclipze,
    renderImplozion,
    renderChronoz,
    renderPryzm,
    renderSeizmic,
    renderVaultz
  };
})();
