<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/dame-logo-white.svg">
  <img src="assets/dame-logo.svg" height="56" alt="DAME">
</picture>

# Chained Up Audio Plugins

Twelve AU and VST3 plug-ins for bass-heavy electronic music on macOS.

**[Download the Hub for Mac](https://github.com/musicbydame/chained-up-audio-plugins/releases/latest)** · [Release notes](https://github.com/musicbydame/chained-up-audio-plugins/releases)

The Hub requires Apple Silicon. The plug-ins run on Apple Silicon and Intel. The Mac download is unsigned and unnotarized.

1. Move the Hub to Applications. See `README-TESTERS.txt` in the ZIP for first launch.
2. Choose **Activate Key → Request Code**. Send the email, then activate with the same address and the code you receive.
3. Install the plug-ins you want. Rescan VST3 in Live or FL Studio, or restart Logic for AU.

The [Studio V6](docs/v6-components.md) screenshots below show development builds. For the public v2.0.6 release, see the [Studio V5 gallery](docs/mockups/studio-v5/screenshots/4k).

| Plug-in | What it does |
|---|---|
| [**UMBRA**](#umbra) | Multiband resonance suppressor |
| [**TRANZIT**](#tranzit) | Kick/bass ducker with a drawable curve |
| [**ECLIPZE**](#eclipze) | Reference A/B checker |
| [**QUAZAR**](#quazar) | Pitch-tracking bass enhancer |
| [**FUZION**](#fuzion) | Glues sub and mid bass together |
| [**IMPLOZION**](#implozion) | Builds a reverse-reverb swell into a hit |
| [**PRYZM**](#pryzm) | Chord progressions written under a vocal, lead or sample |
| [**STARBURZT**](#starburzt) | Softens or boosts attacks by frequency |
| [**SEIZMIC / SEIZMIC FX**](#seizmic) | House bassline generator + live DAW-synced MIDI FX with interactive grid editing |
| [**CHRONOZ**](#chronoz) | Fits a vocal to your project tempo |
| [**VAULTZ**](#vaultz) | Sample library organizer for Splice & iCloud Drive |

### Chained Up Audio Hub

Install and update individual plug-ins here. Choose Frost, Chrome or Lime in the Suite view to change the finish across open editors.

![Hub design mockup](docs/images/hub.png)

### UMBRA

Turn down harsh resonances as they appear. Use the low and high cuts to keep the processing inside the range you want.

![UMBRA](docs/images/umbra.png)

### TRANZIT

Put TRANZIT on the bass and route the kick to its sidechain. Draw the ducking curve and set how much of the low end moves. For zero lookahead, choose **Off** in Audio mode. Sync follows the song tempo without a sidechain.

![TRANZIT](docs/images/tranzit.png)

### ECLIPZE

Put it last on the master to switch between your mix and up to four reference tracks. Match levels to hear differences without the louder track winning by default.

![ECLIPZE](docs/images/eclipze.png)

### QUAZAR

Add a tuned sub or harmonics that follow the bass pitch. Feed it MIDI notes for direct control, or use Listen & Fit to get a starting point.

![QUAZAR](docs/images/quazar.png)

### FUZION

Use it on a bass group for linked compression. For separate layers, feed the sub to the main input and the mid bass to the sidechain. Use phase alignment and the cohesion meter to check how the layers move together.

![FUZION](docs/images/fuzion.png)

### IMPLOZION

**Drop a sample** to build a reverse-reverb swell without delaying the track. Preview it, trigger it with MIDI, or drag out a WAV. The MIDI note starts the swell, so place it before the hit. Keep the original sound file in place for session recall.

**Live Listen** adds several seconds of delay to build swells from incoming hits. Leave it off when working with dropped samples.

![IMPLOZION](docs/images/implozion.png)

### PRYZM

Drop a vocal, lead or MIDI clip to hear eight chord progressions against it. Swap individual chords, adjust density and rhythm, then drag a progression to a MIDI track.

![PRYZM](docs/images/pryzm.png)

### STARBURZT

Boost attacks for punch or turn them down to tame clicks. Set the low and high cuts to leave the rest of the spectrum alone.

![STARBURZT](docs/images/starburzt.png)

### SEIZMIC

Roll a house bassline or drop in MIDI and use **Vary**. Lock the notes you like, shape the groove, then drag out MIDI. On the grid, double-click to add a note, drag vertically to transpose, drag the right edge to resize, and right-click to delete.

![SEIZMIC](docs/images/seizmic.png)

Use **SEIZMIC FX** to drive your own synth from the project transport. In Live, route MIDI from its track. In Logic, insert it in the MIDI FX slot.

![SEIZMIC FX live MIDI editor](docs/images/seizmic-fx.png)

### CHRONOZ

Drop a vocal and choose the target tempo. Check the estimated downbeat against the click. Double-click to add warp markers, drag to adjust timing, or right-click to remove one. Drag the rendered WAV into Live with Warp off.

![CHRONOZ](docs/images/chronoz.png)

### VAULTZ

Insert VAULTZ as an audio effect on a spare track. Add Splice, iCloud Drive or local folders. Browse by pack, loop or one-shot, then narrow the sound with tags like **Punchy** or **Wide**. Audition in time and drag the sample onto a track.

VAULTZ uses names first and can estimate tags from local WAV or AIFF audio. Use Re-Tag to correct a guess. Cloud-only files can be indexed by name. Download them before auditioning or analyzing the sound.

![VAULTZ](docs/images/vaultz.png)

---

## Build

You need CMake 3.22 or newer, Ninja and a C++17 compiler. JUCE 8.0.15 is downloaded automatically.

```sh
cmake -S . -B build/release -G Ninja -DCHAINEDUP_INSTALL_PLUGINS=OFF
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

This leaves installed plug-ins alone. Set `CHAINEDUP_INSTALL_PLUGINS=ON` to copy locally built plug-ins to your user VST3 and Components folders. For packaging and licensing, see [Hub development](hub/README.md).

**Checks**
- Each plug-in has core tests: `build/release/<name>_tests` (or `ctest --test-dir build/release`).
- Each has a snapshot tool that renders its UI to a PNG: `build/release/<Name>Snapshot_artefacts/Release/<Name>Snapshot out.png`.
- `swift tools/au-screenshot.swift <type> <subtype> <out.png> [seconds] [preset]` loads an installed AU, plays a test loop through it and captures its editor window.
- `--fps 4` on a snapshot tool measures the frame rate the editor draws at on your fastest display.
- For host validation, use [pluginval](https://github.com/Tracktion/pluginval) at strictness 10 and `auval` for installed Audio Units.
- `build/release/pryzm-cli` prints the progressions PRYZM writes for a WAV; `build/release/seizmic-cli` prints ASCII piano rolls, groove audits, and WAV previews for SEIZMIC.

## Layout

```
plugins/      all plug-in sources (umbra, tranzit, eclipze, quazar, fuzion, implozion, pryzm, starburzt, seizmic, chronoz, vaultz; seizmic also builds SEIZMIC FX)
              each: core/ (DSP / music theory, no JUCE)  plugin/  tests/  tools/
shared/       theme, presets, state restore, licensing, shared DSP (dsp/), test harness (testing/)
hub/          Chained Up Audio Hub desktop app (Tauri + React)
assets/       brand artwork, fonts, and plug-in icons
tools/        repo-level brand asset generators
docs/         plug-in screenshots, Hub spec, and UMBRA design write-up (docs/umbra.md)
```

© Chained Up Audio
