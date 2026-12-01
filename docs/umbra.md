<img src="../assets/icons/umbra.png" width="64" height="64" alt="UMBRA">

# UMBRA

A resonance suppressor (soothe-style dynamic resonance suppression) combined with an
8-band parametric EQ whose bands can run dynamically. VST3 and AU, built with JUCE 8.
The design of the resonance section is in [design.html](design.html). The C++
core follows it exactly and is tested against its JavaScript reference model.

```
in ─► Dynamic EQ (8 bands, IIR, zero latency) ─► Resonance suppressor (STFT, N samples) ─► mix/delta ─► out
```

## Build

Requirements: CMake ≥ 3.22, Ninja (or any generator), a C++17 compiler. JUCE 8.0.15 is
fetched automatically.

```sh
cmake -S . -B build/release -G Ninja
cmake --build build/release
```

On macOS this builds `UMBRA.vst3` and `UMBRA.component` and copies them to
`~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`
(turn this off with `-DCHAINEDUP_INSTALL_PLUGINS=OFF`). In Live 12: *Settings → Plug-Ins*,
enable *Use VST3 Plug-In Custom Folder* or the system folders, then *Rescan*.

For a universal macOS binary add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

Core only (no JUCE, fast): `cmake -S . -B build/core -DCHAINEDUP_BUILD_PLUGINS=OFF`, then run
`build/core/umbra_tests`.

## Tests

`umbra_tests` (and `umbra_tests_portable`, which uses the non-Accelerate FFT that Windows builds use):

| Test | Checks |
|---|---|
| `matches_js_reference_model` | The C++ output matches `docs/figures/umbra-ref.js` ([figures/umbra-ref.js](figures/umbra-ref.js)) (run with macOS `jsc`) on the write-up's test clip, for 3 parameter sets. M0's target is −90 dB; the result is ≈ −132 to −136 dB. |
| `null_test_…` | Depth 0 reconstructs the delayed input below −120 dB at 44.1/48/96/192 kHz × all qualities. |
| `block_size_determinism_bit_exact` | Random block sizes 1…4096 give bit-identical output in every stereo mode, with and without sidechain. |
| `targeted_cut_…`, `leaves_noise_alone`, `depth_is_a_hard_ceiling`, `sidechain_drives_detection` | The §9 behaviour checks. |
| `eq_*` | The EQ display curve equals the measured audio response to within 0.05 dB. Dynamic bands follow level. Disabled bands are bit-transparent. |

The plug-in passes [pluginval](https://github.com/Tracktion/pluginval) at strictness 10
(VST3 and AU, including Steinberg's VST3 validator and auval).

Tools: `umbra-render in.wav out.wav [--depth 8 …]` renders offline with the core.
`UmbraSnapshot out.png` runs audio through the real processor and renders the editor to a PNG.

## Using it

**Display:** the input spectrum is grey and the output spectrum is a thin light line. The live
resonance cut hangs from the top in orange, and the EQ curve is white. The blue handles set
the focus range.

| Gesture | Action |
|---|---|
| Drag a node | Frequency / gain |
| Mouse wheel over a node | Q |
| Double-click empty space | Add a band there |
| Double-click a node | Turn the band off |
| Right-click a node | Type, dynamic on/off |
| Drag a blue handle | Focus low / high |

**Resonance:** Depth, Sharpness, Selectivity, Attack, Release, Mode (Soft/Hard), Mix, Output,
Stereo (L/R, M/S, Mid, Side), Link, Sidechain, Delta (hear only what's removed), and Quality
(1024/2048/4096-sample FFT at 48 kHz). Quality changes the latency, so it isn't automatable.

**EQ bands (8):** Bell, Low/High Shelf, Low/High Cut (12/24/48 dB/oct) and Notch. On a bell
or shelf, **Dynamic** makes the gain follow the level in the band's own range. Above
**Threshold** the gain moves toward gain + **Range**. It starts at 2:1 and never goes past
Range. A negative Range cuts and a positive one boosts. Detection reads the EQ input, and both
channels are linked.

## Layout

```
plugins/umbra/core/    pure C++17, no JUCE: Suppressor, DynamicEq, Params (uses shared/dsp/Fft, SpectralOps, AnalysisTap)
plugins/umbra/plugin/  JUCE processor, editor, spectrum display, presets
plugins/umbra/tests/   core tests + JS reference driver
plugins/umbra/tools/   umbra-render, umbra-snapshot
docs/                  design write-up and the JS reference model
```

UMBRA by Chained Up Audio. This is an independent design, not affiliated with oeksound.
soothe is a trademark of oeksound.
