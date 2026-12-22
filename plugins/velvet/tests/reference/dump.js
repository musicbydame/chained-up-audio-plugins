// Runs the JS reference model on the write-up's test clip and prints "x y" per sample.
// Usage: jsc docs/figures/velvet-ref.js tests/reference/dump.js -- <config>
// Kept in sync with the configs in tests/test_suppressor.cpp.
const cliArgs = typeof arguments !== "undefined" ? arguments : [];
(function () {
  const Q = VelvetRef;
  const configs = {
    default: { depth: 8, sharpness: 5, selectivity: 6, attack: 5, release: 100, mode: "soft", focusLo: 200, focusHi: 18000 },
    hard: { depth: 14, sharpness: 8, selectivity: 3, attack: 2, release: 300, mode: "hard", focusLo: 100, focusHi: 12000 },
    gentle: { depth: 10, sharpness: 5, selectivity: 4, attack: 5, release: 100, mode: "soft", focusLo: 2500, focusHi: 7000, skirt: 0.42 },
    wide: { depth: 20, sharpness: 0, selectivity: 0, attack: 50, release: 10, mode: "soft", focusLo: 20, focusHi: 20000 },
  };
  const name = cliArgs[0] || "default";
  const clip = Q.makeTestClip();
  const res = Q.processClip(clip.x, clip.fs, configs[name]);
  const lines = new Array(clip.x.length);
  for (let i = 0; i < clip.x.length; i++) lines[i] = clip.x[i] + " " + res.y[i];
  print(lines.join("\n"));
})();
