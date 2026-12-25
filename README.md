<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/dame-logo-white.svg">
  <img src="assets/dame-logo.svg" height="56" alt="DAME">
</picture>

# Chained Up Audio Plugins

Seven AU and VST3 plug-ins for bass-heavy electronic music on macOS.

**[Download the Hub for Mac](https://github.com/musicbydame/chained-up-audio-plugins/releases/latest)** · [Release notes](https://github.com/musicbydame/chained-up-audio-plugins/releases)

The Hub requires Apple Silicon. The plug-ins run on Apple Silicon and Intel. The Mac download is unsigned and unnotarized.

1. Move the Hub to Applications. See `README-TESTERS.txt` in the ZIP for first launch.
2. Choose **Activate Key → Request Code**. Send the email, then activate with the same address and the code you receive.
3. Install the plug-ins you want. Rescan VST3 in Live or FL Studio, or restart Logic for AU.

The Hub screenshot shows v4.1.0. Hosts list the plug-ins in lowercase (velvet, recoil, ...). Projects saved with earlier versions still load.

| Plug-in | What it does |
|---|---|
| [**Velvet**](#velvet) | Multiband resonance suppressor |
| [**Recoil**](#recoil) | Kick/bass ducker with phase alignment |
| [**Weld**](#weld) | Glues sub and mid bass together |
| [**Inhale**](#inhale) | Builds a reverse-reverb swell into a hit |
| [**Bite**](#bite) | Softens or boosts attacks by frequency |
| [**Cadence**](#cadence) | Fits a vocal to your project tempo |
| [**Stash**](#stash) | Sample library organizer for Splice & iCloud Drive |

### Chained Up Audio Hub

Install and update individual plug-ins here. Select a card to preview the plug-in in the shared Frost interface.

![Chained Up Audio Hub](docs/images/hub.png)

### Velvet

Turn down harsh resonances as they appear. Use the low and high cuts to keep the processing inside the range you want.

![Velvet](docs/images/velvet.png)

### Recoil

Put Recoil on the bass and route the kick to its sidechain. Draw the ducking curve and set how much of the low end moves. For zero lookahead, choose **Off** in Audio mode. Sync follows the song tempo without a sidechain.

The phase bar shows how the kick and bass meet before (PRE) and after (POST) the duck, and lights up pink when they cancel. Every graph view marks where that happens. Drag the bass wave, use **FLIP** and **PHASE**, or click **AUTO** to jump to the best angle and hold it.

![Recoil](docs/images/recoil.png)

### Weld

Use it on a bass group for linked compression. For separate layers, feed the sub to the main input and the mid bass to the sidechain. Use phase alignment and the cohesion meter to check how the layers move together.

![Weld](docs/images/weld.png)

### Inhale

**Drop a sample** to build a reverse-reverb swell without delaying the track. Press **Play Swell** or the space bar to hear it (space controls the DAW again when Inhale's window isn't in front), trigger it with MIDI, or drag out a WAV. The MIDI note starts the swell, so place it before the hit. Keep the original sound file in place for session recall.

**Live Listen** adds several seconds of delay to build swells from incoming hits. Leave it off when working with dropped samples.

![Inhale](docs/images/inhale.png)

### Bite

Boost attacks for punch or turn them down to tame clicks. Set the low and high cuts to leave the rest of the spectrum alone.

![Bite](docs/images/bite.png)

### Cadence

Drop a vocal and choose the target tempo. Check the estimated downbeat against the click. Double-click to add warp markers, drag to adjust timing, or right-click to remove one. Drag the rendered WAV into Live with Warp off.

![Cadence](docs/images/cadence.png)

### Stash

Insert Stash as an audio effect on a spare track. Add Splice, iCloud Drive or local folders. Browse by pack, loop or one-shot, then narrow the sound with tags like **Punchy** or **Wide**. Audition in time and drag the sample onto a track.

Stash uses names first and can estimate tags from local WAV or AIFF audio. Use Re-Tag to correct a guess. Cloud-only files can be indexed by name. Download them before auditioning or analyzing the sound.

![Stash](docs/images/stash.png)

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

## Layout

```
plugins/      all plug-in sources (velvet, recoil, weld, inhale, bite, cadence, stash)
              each: core/ (DSP / music theory, no JUCE)  plugin/  tests/  tools/
shared/       theme, presets, state restore, licensing, shared DSP (dsp/), test harness (testing/)
hub/          Chained Up Audio Hub desktop app (Tauri + React)
assets/       brand artwork, fonts, and plug-in icons
tools/        repo-level brand asset generators
docs/         plug-in screenshots, Hub spec, and Velvet design write-up (docs/velvet.md)
```

© Chained Up Audio
