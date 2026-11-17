<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/dame-logo-white.svg">
  <img src="assets/dame-logo.svg" height="56" alt="DAME">
</picture>

# Chained Up Audio Plugins

Five mixing plug-ins by Chained Up Audio, made for bass-heavy electronic music.
VST3 and AU for macOS, built with JUCE 8. They share one light theme, preset browser and set of resizing rules.

| Plug-in | What it does |
|---|---|
| [**UMBRA**](#umbra) | Resonance suppressor + 8-band dynamic EQ |
| [**TRANZIT**](#tranzit) | Kick/bass ducker with a drawable curve |
| [**ECLIPZE**](#eclipze) | Reference A/B checker |
| [**QUAZAR**](#quazar) | Pitch-tracking bass enhancer |
| [**FUZION**](#fuzion) | Glue compressor that makes a sub and a mid/top bass one sound |

---

### UMBRA
Finds harsh resonances as they happen and turns them down, with an 8-band EQ whose bands can run dynamically.

![UMBRA](docs/images/umbra.png)

### TRANZIT
Ducks the bass under the kick, but only below a frequency you choose. It triggers from the kick on the sidechain or in time with the song. Draw your own ducking curve over the real waveforms.

![TRANZIT](docs/images/tranzit.png)

### ECLIPZE
Put it last on the master. It plays up to four reference tracks in time with your song, so you can switch between your mix and a reference instantly. Level matching is optional, and an approximate "de-master" mode takes some of the reference's mastering back out.

![ECLIPZE](docs/images/eclipze.png)

### QUAZAR
Follows the pitch of your bass (or your MIDI notes) and adds a sub, a root boost, a tuned resonance and harmonics. Saturation, compression and tone controls follow. *Listen & fit* suggests settings for the bass it hears.

![QUAZAR](docs/images/quazar.png)

### FUZION
Glues a sub and a mid/top bass into one sound. It has two modes: put it on the bass group, or take the two layers separately (sub on the input, top on the sidechain). Features:

- linked compression, so both layers move as one
- the sub follows the top's rhythm
- phase alignment of the two layers (layers mode)
- harmonics that bridge the gap between the layers
- a glue compressor
- a cohesion meter that shows how closely the two layers move together

![FUZION](docs/images/fuzion.png)

---

## Build

You need CMake 3.22 or newer, Ninja and a C++17 compiler. JUCE 8.0.15 is downloaded automatically.

```sh
cmake -S . -B build/release -G Ninja
cmake --build build/release
```

This builds all five plug-ins and copies them to `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`. To skip the copy, add `-DUMBRA_INSTALL_PLUGIN=OFF`. In Ableton Live, rescan your plug-ins afterwards.

**Checks**
- Each plug-in has core tests: `build/release/<name>_tests`.
- Each has a snapshot tool that renders its UI to a PNG: `build/release/<Name>Snapshot_artefacts/Release/<Name>Snapshot out.png`.
- `--fps 4` on a snapshot tool measures the frame rate the editor draws at on your fastest display.
- All five pass [pluginval](https://github.com/Tracktion/pluginval) at strictness 10.

## Layout

```
shared/       theme, presets, state restore, frame-rate cap (used by every plug-in)
core/ plugin/ UMBRA            (details: docs/umbra.md)
tranzit/  eclipze/  quazar/  fuzion/   each: core/ (DSP, no JUCE)  plugin/  tests/  tools/
```

© Chained Up Audio
