<img src="../assets/icons/velvet.png" width="64" height="64" alt="Velvet">

# Velvet

A multiband resonance suppressor (soothe-style dynamic resonance suppression): it only works
between a low and a high cut that can each be switched on or off. VST3 and AU, built with JUCE 8.
The design of the resonance section is in [design.html](design.html). The C++
core follows it exactly and is tested against its JavaScript reference model.

```
in ─► Resonance suppressor (STFT, N samples, low / high cut range) ─► mix/delta ─► out
```

## Build

Requirements: CMake ≥ 3.22, Ninja (or any generator), a C++17 compiler. JUCE 8.0.15 is
fetched automatically.

```sh
cmake -S . -B build/release -G Ninja
cmake --build build/release
```

On macOS this builds `Velvet.vst3` and `Velvet.component` and copies them to
`~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`
(turn this off with `-DCHAINEDUP_INSTALL_PLUGINS=OFF`). In Live 12: *Settings → Plug-Ins*,
enable *Use VST3 Plug-In Custom Folder* or the system folders, then *Rescan*.

For a universal macOS binary add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

Core only (no JUCE, fast): `cmake -S . -B build/core -DCHAINEDUP_BUILD_PLUGINS=OFF`, then run
`build/core/velvet_tests`.

## Tests

`velvet_tests` (and `velvet_tests_portable`, which uses the non-Accelerate FFT that Windows builds use):

| Test | Checks |
|---|---|
| `matches_js_reference_model` | The C++ output matches `docs/figures/velvet-ref.js` ([figures/velvet-ref.js](figures/velvet-ref.js)) (run with macOS `jsc`) on the write-up's test clip, for 4 parameter sets (one with the gentle 12 range skirt). The target is −90 dB; the result is ≈ −131 to −137 dB. |
| `null_test_…` | Depth 0 reconstructs the delayed input below −120 dB at 44.1/48/96/192 kHz × all qualities. |
| `block_size_determinism_bit_exact` | Random block sizes 1…4096 give bit-identical output in every stereo mode, with and without sidechain. |
| `range_edges_fade_inward_and_nothing_cuts_outside` | No cut at or outside a range edge; the fade runs inward by the 12 / 24 skirt. |
| `targeted_cut_…`, `leaves_noise_alone`, `depth_is_a_hard_ceiling`, `sidechain_drives_detection` | The §9 behaviour checks. |

`velvet_state_tests` runs the real processor: old (2.0.7) sessions load as they were saved, fresh
instances open with the V6 defaults, and A/B swaps the sound but not the sidechain routing.

The V6 VST3 passes headless [pluginval](https://github.com/Tracktion/pluginval)
at strictness 10. Use `auval` to check the installed AU.

Tools: `velvet-render in.wav out.wav [--depth 8 …]` renders offline with the core.
`VelvetSnapshot out.png` runs audio through the real processor and renders the editor to a PNG.

## Using it

**Display:** the input is grey, the output is the lit line below it, and the blue light between
them is what is being removed. The curve hanging from the top is the live cut, with its own dB scale
on the left. The marker names the strongest cut (frequency, note, dB); hover for any point. The
drawn gap is exaggerated 2.35x so small cuts read; the numbers are exact.

- **HOLD** (H) keeps a trace of the deepest recent cuts; **FREEZE** (F) stops the picture. Neither
  changes the sound. The keys only work while the editor has focus.
- Drag the **LOW** / **HIGH** range by its handles, the small graph or the numbers. Double-click resets.

**Resonance:** RESONANCE switches the suppressor on or off (BYPASS is separate). DEPTH is the most
any frequency can be cut; SHARP, SELECT, LINK, ATTACK, RELEASE, SOFT / HARD and L/R / M/S shape it.
SIDECHAIN detects on the sidechain input. New instances use Standard (2048 samples at 48 kHz).
Older sessions retain their saved FFT size, including Low (1024) and High (4096) at 48 kHz.
Quality stays out of the editor, and presets and A/B leave it unchanged.
The meter shows the deepest cut now, its recent peak and the DEPTH ceiling.

**Range:** LOW CUT and HIGH CUT switch each edge. Nothing at or outside an edge is cut; the effect
fades in over 0.18 octave inside it (24) or 0.42 octave (12). Switching an edge off opens the range.

**Knobs:** drag up or down, hold Shift for fine moves, scroll, or double-click to reset.

**Older sessions** (2.0.7 and before) keep every setting, including resonance off and the Mid or Side
stereo modes. The range edges used to fade out over half an octave *past* each cut, so sounds near a
cut change slightly in existing projects.

## Layout

```
plugins/velvet/core/    pure C++17, no JUCE: Suppressor, Params (uses shared/dsp/Fft, SpectralOps, AnalysisTap)
plugins/velvet/plugin/  JUCE processor, editor, spectrum display, presets
plugins/velvet/tests/   core tests + JS reference driver
plugins/velvet/tools/   velvet-render, velvet-snapshot
docs/                  design write-up and the JS reference model
```

Velvet by Chained Up Audio. This is an independent design, not affiliated with oeksound.
soothe is a trademark of oeksound.
