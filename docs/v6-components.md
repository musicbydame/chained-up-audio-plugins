# Studio V6 components (shared/ChainedUpV6.h)

The look of `design-system/prototype/umbra.html`, shared by every plug-in. UMBRA
(`plugins/umbra/plugin/PluginEditor.*`, `SpectrumDisplay.*`) is the reference; STARBURZT
(`plugins/starburzt/plugin/StarburztEditor.*`, `StarburztDisplay.*`) is the worked example of
fitting another plug-in to it. Read both before converting a plug-in.

## Frame (same in every plug-in)

All units are the HTML's CSS px at the 1160 x 740 design size. The editor scales the panel.

| Row    | Rect (x, y, w, h)   | What |
|--------|---------------------|------|
| header | 1, 1, 1158, 56      | `v6::Header` |
| stage  | 1, 57, 1158, 434    | the plug-in's own display |
| deck   | 1, 491, 1158, 210   | `v6::deckBg(g, { 314, 844 })`: columns 1-314 / 315-844 / 845-1159 |
| footer | 1, 701, 1158, 40    | `v6::Footer` |

Panel `paint`: `v6::chassis(g, bounds)`, then `v6::deckBg`, then anything the panel itself draws
(e.g. a `meterBar`). `paintOverChildren`: `v6::panelBorder(g, bounds)`.

Editor shell: copy STARBURZT's `StarburztEditor` (kMinW 960, `cua::lockAspect`, saved `uiWidth` /
`uiHeight`, panel fixed at 1160 x 740 and scaled with a transform, `LicenseOverlay` on top).

## Components

| Class | Use |
|-------|-----|
| `Header(svg, bytes, presets, apvts, undo)` | Logo + name, preset box, A/B, save, undo/redo. Required in every plug-in, including those that had no presets or undo. Put the plug-in's own header controls in `header.right` (left to right; give each its size first: `setSize(naturalWidth(), 28)`). Use the outlined logo and wordmark shared with the Hub in `hub/public/assets/brand`, e.g. `CuaV6Data::velvet_svg, CuaV6Data::velvet_svgSize`. |
| `Footer` | `footer.left` = buttons (BYPASS, DELTA...), `footer.right` = bars and `Leds`. Sizes first: buttons `naturalWidth() x 24`, bars `naturalWidth() x 15`, LEDs 70 x 9. |
| `Seg(labels, Style)` | Segmented switch. `attach(apvts, id, undo)` for a choice/bool parameter (index = value). Deck size: `{ 11.5f, 10, 30 }` and `setFixedWidth(140)`; header: default style, height 28. Or drive it with `current` / `pick` / `lit` callbacks. |
| `Button(label, Style)` | `.btn`. Toggle with status dot (deck): `{ 11, 9, 26, 6, true }`. Footer: `{ 10.5f, 10, 24 }`. Header: default style. `attach` to a bool parameter or use `isOn` / `onClick`. |
| `Knob(label, size, hero)` | Hero (the plug-in's main knob): `76, true`, bounds 76 x 116. Normal: `64`, bounds 64 x 103. `valueText` overrides the parameter text, `setLabel` renames (e.g. MID/LEFT). Drag 200 px (Shift 700), wheel 2 % (Shift 0.4 %), double-click resets, clicking the number types a value (bars and range readouts too). |
| `FooterBar(label, bipolar)` | MIX (uni), OUT/TRIM (bipolar, `valueText` "+1.5 dB"). |
| `Leds(OutputLevel&)` | Call `leds.step(dt)` from the panel's frame tick. |
| `LatencyLabel` | Header, 50 x 14, `set(text)` every tick. |
| `PassbandGraph(apvts, RangeIds, undo)` + `RangeReadout(..., high, undo)` | Only for plug-ins with low/high range edges. Set `weight` to the engine's own weighting and `active`. |
| `meterBar(g, box, label, value, fill, hold, ceiling, scale)` | A 273 x 46 meter in the left deck column (UMBRA GR at 21, 639). Only where the plug-in already had a meter. |

Fixed deck positions taken from the HTML (use them when the column has the same kind of content):
hero knob (21, 511); two segs at (119, 534) and (119, 574), 140 x 30; meter (21, 639, 273, 46);
middle knob row y 546.5 (557.5 with a 26 px toggle row at y 520 above it); right column toggles at
(865, 519.5), graph (865, 557.5, 274, 76), readouts (865 / 1002, 645.5, 137 x 31).

## Stage (each plug-in's own display, drawn the V6 way)

- Use `col::well` with a 1 px `col::line` bottom border. Cache static parts at device scale.
  Draw the legend at (18, 13) and use `stageLine`, `stageScale` and `stageFreqGrid`.
  Axis labels use 10.5 px mono in `col::axis` or `col::ink2`.
- `stagePlot(y, height)` gives every 20 Hz–20 kHz spectrum the same x range (48–1116).
  Keep the vertical scale, analysis resolution, gain and range controls specific to the effect.
- For live spectra use `spec::SpectrumEase` with elapsed seconds (25 ms rise, 140 ms fall).
  Apply `spec::smoothDisplay` only to the display data. Draw contours and activity with
  `litSpectrum`, then add effect-specific overlays. Use `smoothLines` for curves,
  `strokeGlowCurve` for activity and `pill` for readouts.
- Use `spec::SpectroImage` for scrolling history or `spec::heatLut()` for precomputed rows.
  Both use `spec::heatOpacity`. Colours in the table are already premultiplied.
- Use `WaveTrace`, `timeGridLine` and `playhead` from `ChainedUpWaveform.h`.
  Input is dim silver, output is bright silver, and active signals use cryo.
  Keep sample positions, time divisions, RMS, and editing handles in each editor.
- Use `VBlank60` for motion. Target 60 fps during playback or fast movement and 30 for
  slow movement. Use `RedrawGate` or compare visible positions before repainting.
  A settled display should stop drawing even if the host keeps sending silent buffers.

## Presets, A/B and undo in plug-ins that had none (TRANZIT, VAULTZ)

The spec puts the preset box, A/B, save and undo/redo in every header. This is the one processor
change allowed, and it must not change sound, parameters or defaults:

- Add `juce::UndoManager undo;` **before** `apvts` and pass `&undo` to the APVTS constructor.
- Add `std::unique_ptr<cua::PresetManager> presets;` after `apvts`, created last in the constructor
  with one factory preset, `{ "Init", "Basics", {} }` (all defaults), its folder name and extension,
  and the excluded IDs: bypass, anything that only listens or monitors, anything not automatable.
  Store it in the session like STARBURZT does (`storeInto` on a copy, `restoreFromState`).
  Call `undo.clearUndoHistory()` after restoring a session.
- Sound state that is not a parameter (TRANZIT's drawn curve): set `presets->getExtra` /
  `setExtra`, so A/B and saved presets carry it.
- Old sessions without preset properties must load exactly as before (name shows "Init").

## Hover motion

Shared buttons, segmented switches and preset controls use the Hub’s 120 ms ease-out timing.
Call `v6::animateMenuItems(menu)` before `showMenuAsync` for plain popup rows. Use `v6::MenuBox`
for combo boxes. JUCE handles clicks, keyboard navigation, ticks and disabled items.

`v6::HoverFade` runs on the message thread only while a highlight changes. It repaints its owner
and stops when settled. Hidden controls and macOS Reduce Motion skip the fade. Keep parameter
changes immediate and independent of the animation.

## Rules

- **UI only.** No change to sound, parameters, IDs, defaults or presets.
- **Lose nothing.** List every control before; after, check each is reachable, attached to the
  same parameter, with the same range, units, default and tooltip (copy tooltips over).
- Undo: attach with `&proc.undo` except parameters that are not automatable / not in presets
  (window, quality, resolution): `nullptr`.
- No UMBRA-only controls (LOW/STD/HIGH, SIDECHAIN, GR meter, 12/24, passband, HOLD/FREEZE)
  unless the plug-in really has that feature.
- Text never below the HTML's sizes; if controls don't fit, adapt the deck.
- Frost only. Don't delete finish code; `Cua::generation()` changes must not crash.
- V6 colours from `v6::col`; no `Cua::` / `Palette::` colours in V6 code. Never build
  `const Colour` statics from `juce::Colours::*` in headers (static-init order).
- `setBufferedToImage(true)` is already on the controls; macOS merges dirty rects, so anything
  painted directly by the panel is repainted whenever a display animates. Keep panel painting cheap.
- Snapshot tool: keep `--width`, add what you need; render at `--width 1160`.
