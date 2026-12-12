// Coordinates are in the 1160 × 740 editor design space. Keep the original
// controls and legends visible, replacing only the active plot.
type Pen = CanvasRenderingContext2D;
const ice = "#a6e2ff";
const blue = "#42baff";
const well = "#040507";
const { sin, exp, PI } = Math;

function trace(ctx: Pen, left: number, width: number, y: (u: number) => number,
               color: string, weight = 1.5, glow = 0) {
  ctx.beginPath();
  for (let i = 0; i <= width; i++) ctx.lineTo(left + i, y(i / width));
  ctx.lineWidth = weight;
  ctx.strokeStyle = color;
  ctx.shadowColor = blue;
  ctx.shadowBlur = glow;
  ctx.stroke();
  ctx.shadowBlur = 0;
}

function spectrum(ctx: Pen, t: number) {
  const left = 42, w = 1076, top = 98, bottom = 460;
  const x = (hz: number) => Math.round(Math.log10(hz / 20) * w / 3);
  ctx.fillStyle = well;
  ctx.fillRect(left, top, w, bottom - top);
  ctx.fillStyle = "#c6ddff0a";
  for (const f of [50, 100, 200, 300, 400, 500, 700, 1000, 2000, 3000, 5000, 10000]) {
    ctx.fillRect(left + x(f), top, 1, bottom - top);
  }
  for (let y = top; y < bottom; y += 60) ctx.fillRect(left, y, w, 1);

  const input = new Float32Array(w + 1), cuts = new Float32Array(w + 1);
  const peaks = [188, 385, 581, 780, 960, 1160, 1360, 1550, 1740, 2310, 3150, 5150];
  const widths = [34, 21, 16, 14, 11, 10, 9, 9, 10, 15, 33, 40];
  const heights = [209, 168, 180, 150, 118, 84, 66, 46, 26, 22, 68, 18];
  for (let i = 0; i <= w; i++) {
    const u = i / w;
    input[i] = bottom - 14 - (28 + 78 * u + 8 * sin(t * 2 + u * 32))
      / ((1 + exp((.24 - u) * 30)) * (1 + exp((u - .91) * 150)));
  }
  peaks.forEach((hz, j) => {
    const center = x(hz) + sin(t * 1.6 + j * 2) * 3;
    const width = widths[j];
    const pulse = .5 + .5 * sin(t * (2.6 + j * .17) + j);
    for (let i = Math.floor(center - 3 * width); i <= Math.min(w, center + 3 * width); i++) {
      const d = (i - center) / width;
      input[i] -= heights[j] * (.82 + .23 * pulse) * exp(-d * d);
      if (j > 0) cuts[i] += (j === 10 ? 24 : 10) * (.24 + pulse) * exp(-2 * d * d);
    }
  });
  // Fine harmonics between the broad peaks.
  for (let i = 0; i <= w; i++) {
    const envelope = exp(-(((i - 633) / 154) ** 2));
    input[i] += envelope * (5 * sin(i * .26 + t * 2) + 7 * sin(i * .123 - t));
  }
  const lo = x(200), hi = x(18000);
  trace(ctx, left, w, u => input[Math.round(u * w)], "#657284", 1.6);
  ctx.save();
  ctx.beginPath();
  ctx.rect(left + lo, top, hi - lo, bottom - top);
  ctx.clip();
  const output = (u: number) => {
    const i = Math.round(u * w);
    return input[i] + cuts[i];
  };
  const reduction = (u: number) => top + 2 + cuts[Math.round(u * w)] * .8;
  trace(ctx, left, w, output, "#389bde44", 6, 12);
  trace(ctx, left, w, output, ice, 2.4, 6);
  trace(ctx, left, w, reduction, blue, 1.8, 5);
  const marker = x(3150) + Math.round(3 * sin(1.6 * t + 20));
  const y = reduction(marker / w);
  ctx.fillStyle = ice;
  ctx.beginPath();
  ctx.arc(left + marker, y, 3, 0, 2 * PI);
  ctx.fill();
  ctx.fillStyle = "#0c1017";
  ctx.fillRect(left + marker - 73, y + 10, 146, 21);
  ctx.fillStyle = "#e8f1fa";
  ctx.font = "11px monospace";
  ctx.textAlign = "center";
  const khz = .02 * 10 ** (3 * marker / w);
  ctx.fillText(`${khz.toFixed(2)} kHz · -${(cuts[marker] / 6).toFixed(1)} dB`, left + marker, y + 24);
  ctx.restore();
  for (const i of [lo, hi]) {
    ctx.fillStyle = "#44baff88";
    ctx.fillRect(left + i, top, 1, bottom - top);
    ctx.beginPath();
    ctx.arc(left + i, bottom - 12, 5, 0, 2 * PI);
    ctx.fillStyle = well;
    ctx.fill();
    ctx.strokeStyle = blue;
    ctx.stroke();
  }
}

// Highlight the actual sample in the editor as the transport moves through it.
function playback(ctx: Pen, image: HTMLImageElement, t: number, seconds: number,
                  x: number, y: number, width: number, height: number) {
  const played = ((t / seconds) % 1) * width;
  if (!played) return;
  ctx.globalCompositeOperation = "lighter";
  ctx.globalAlpha = .55;
  ctx.drawImage(image, x * 2, y * 2, played * 2, height * 2, x, y, played, height);
  ctx.globalAlpha = 1;
  ctx.globalCompositeOperation = "source-over";
  ctx.fillStyle = ice;
  ctx.fillRect(x + played, y, 2, height);
}

// The Hub snapshot uses Recoil's Tight preset at 124 BPM. The editor plot is
// inset by (1, 57), with the gain curve eight pixels inside the plot.
function recoilHead(ctx: Pen, t: number) {
  const phase = (t * 124 / 60) % 1;
  const bend = (u: number, tension: number) => Math.expm1(tension * u) / Math.expm1(tension);
  const cut = phase < .2 ? 1
    : phase < .42 ? 1 - .5 * bend((phase - .2) / .22, 2.8)
    : phase < .62 ? .5 - .5 * bend((phase - .42) / .2, -2.8)
    : 0;
  const x = 49 + phase * 1068;
  const y = 109 + cut * 344;
  const trail = ctx.createLinearGradient(x - 90, 0, x, 0);
  trail.addColorStop(0, "#42baff00");
  trail.addColorStop(1, "#42baff23");
  ctx.fillStyle = trail;
  ctx.fillRect(Math.max(49, x - 90), 101, Math.min(x - 49, 90), 360);
  ctx.fillStyle = "#75cdffb0";
  ctx.fillRect(x - .8, 101, 1.6, 360);
  ctx.beginPath();
  ctx.arc(x, y, 4, 0, 2 * PI);
  ctx.shadowBlur = 10;
  ctx.shadowColor = blue;
  ctx.fillStyle = "#fff";
  ctx.fill();
  ctx.shadowBlur = 0;
}

function draw(ctx: Pen, image: HTMLImageElement, id: string, t: number) {
  ctx.clearRect(0, 0, 1160, 740);
  switch (id) {
    case "umbra":
      spectrum(ctx, t);
      break;
    case "fuzion": {
      ctx.fillStyle = well;
      ctx.fillRect(20, 98, 963, 136);
      const bass = (u: number) => 166 + 39 * sin(38 * PI * u - t * 7);
      trace(ctx, 20, 963, bass, "#367cac");
      trace(ctx, 20, 963, u => bass(u) + 13 * sin(174 * PI * u - t * 32), ice, 1.6, 4);
      playback(ctx, image, t, 3.87, 20, 427, 1118, 55);
      break;
    }
    case "tranzit":
      recoilHead(ctx, t);
      break;
    case "starburzt": {
      // Scroll the attack history towards the left, keeping NOW at the right.
      const shift = (t / 4 % 1) * 910;
      ctx.drawImage(image, (206 + shift) * 2, 804, (910 - shift) * 2, 96, 206, 402, 910 - shift, 48);
      if (shift) ctx.drawImage(image, 412, 804, shift * 2, 96, 1116 - shift, 402, shift, 48);
      break;
    }
    case "implozion":
      // Erase the baked-in cursor by sampling its adjacent pixels.
      playback(ctx, image, t, 1.12, 16, 88, 1128, 172);
      ctx.drawImage(image, 1256, 176, 10, 344, 634, 88, 6, 172);
      break;
    case "chronoz":
      playback(ctx, image, t, 5 * 4 * 60 / 128, 19, 113, 1120, 314);
      break;
    case "vaultz":
      playback(ctx, image, t, 4 * 60 / 126, 342, 552, 476, 88);
      ctx.drawImage(image, 1018, 1104, 10, 176, 515, 552, 6, 88);
      break;
  }
}

export function animateEditor(canvas: HTMLCanvasElement, image: HTMLImageElement, id: string) {
  const ctx = canvas.getContext("2d");
  if (!ctx) return;
  canvas.width = 1160;
  canvas.height = 740;
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  let visible = false;
  let frame = 0;
  let last = 0;
  let elapsed = 0;
  let sleepAt = 0;
  const stage = canvas.parentElement!;
  const interval = 1000 / 60;

  function tick(now: number) {
    frame = 0;
    if (now >= sleepAt) return;
    if (!last || now - last >= interval - 1) {
      if (last) elapsed += Math.min(.08, (now - last) / 1000);
      draw(ctx!, image, id, elapsed);
      last = now;
    }
    frame = requestAnimationFrame(tick);
  }

  function stop() {
    cancelAnimationFrame(frame);
    frame = last = 0;
  }

  function wake() {
    if (!visible || document.hidden || !document.hasFocus() || reduced.matches || !image.naturalWidth) return;
    sleepAt = performance.now() + 6000;
    if (!frame) {
      last = 0;
      frame = requestAnimationFrame(tick);
    }
  }

  function sync() {
    stop();
    if (reduced.matches) ctx!.clearRect(0, 0, 1160, 740);
    else wake();
  }

  const observer = new IntersectionObserver(([entry]) => {
    visible = entry.isIntersecting;
    sync();
  });
  observer.observe(canvas);
  const listeners = new AbortController();
  const options = { signal: listeners.signal };
  image.addEventListener("load", sync, options);
  reduced.addEventListener("change", sync, options);
  document.addEventListener("visibilitychange", sync, options);
  window.addEventListener("blur", stop, options);
  window.addEventListener("focus", wake, options);
  window.addEventListener("keydown", wake, options);
  stage.addEventListener("pointermove", wake, options);
  stage.addEventListener("pointerdown", wake, options);
  return () => {
    observer.disconnect();
    listeners.abort();
    stop();
    ctx.clearRect(0, 0, 1160, 740);
  };
}
