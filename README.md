<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/dame-logo-white.svg">
  <img src="assets/dame-logo.svg" height="56" alt="DAME">
</picture>

# Chained Up Audio Plugins

Six mixing plug-ins by Chained Up Audio, made for bass-heavy electronic music.
VST3 and AU for macOS, built with JUCE 8. They share one dark theme with three hardware finishes (Chrome, Frost and Lime: pick one with the swatches at the top of any plug-in's sidebar and every plug-in follows), a preset browser, and the same resizing: drag to any size and the whole window scales, keeping its proportions.

| Plug-in | What it does |
|---|---|
| [**UMBRA**](#umbra) | Resonance suppressor + 8-band dynamic EQ |
| [**TRANZIT**](#tranzit) | Kick/bass ducker with a drawable curve |
| [**ECLIPZE**](#eclipze) | Reference A/B checker |
| [**QUAZAR**](#quazar) | Pitch-tracking bass enhancer |
| [**FUZION**](#fuzion) | Glue compressor that makes a sub and a mid/top bass one sound |
| [**IMPLOZION**](#implozion) | Reverse-reverb risers that land exactly on the hit |

---

### UMBRA
Finds harsh resonances as they happen and turns them down, with an 8-band EQ whose bands can run dynamically.

![UMBRA](docs/images/umbra.png)

### TRANZIT
Ducks the bass under the kick, but only below a frequency you choose. It triggers from the kick on the sidechain or in time with the song. Draw your own ducking curve over the real waveforms, or switch to the spectrum view to see the bass in and out, the kick and the cut by frequency, with a spectrogram behind.

![TRANZIT](docs/images/tranzit.png)

### ECLIPZE
Put it last on the master. It plays up to four reference tracks in time with your song, so you can switch between your mix and a reference instantly. Level matching is optional, and an approximate "de-master" mode takes some of the reference's mastering back out.

![ECLIPZE](docs/images/eclipze.png)

### QUAZAR
Follows the pitch of your bass (or your MIDI notes) and adds a sub, a root boost, a tuned resonance and harmonics. The sub and harmonics lock to the phase of the bass's own fundamental, so they reinforce the note instead of cancelling it, and the sub's level follows the bass over exactly one period of the note, so long notes stay clean. Saturation, compression and tone controls follow. *Listen & fit* suggests settings for the bass it hears.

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

### IMPLOZION
Reverse-reverb risers that end exactly on the hit. In live mode it delays the track a few seconds (Ableton compensates) so it can hear each hit early. It then builds that hit's riser and schedules it to the sample. In sample mode you drop a sample to get its riser. Preview it, play it from MIDI so it lands on the note, or drag the WAV straight into Live.

- **Seven spaces:** hall, plate, cathedral, room, dark, shimmer, air. Each is a smooth, dense reverb tail with no metallic ringing.
- **Tempo-synced lengths**, from a 1/16 note to 2 bars.
- **Shaping:** tension holds the swell back, a filter sweep opens it up, and a gap leaves a breath before the hit.
- **Consistent level:** every riser lands just under its hit.
- **Tremolo:** smooth, gate or ramp, from 1/4 to 1/32 (with triplets). It's locked so a pulse lands on the hit, and *accelerate* speeds it up into the hit like a snare roll.
- **Creative FX:** chorus, flanger, telephone, lo-fi, underwater, pitch rise (the riser glides up into the hit) and ping-pong.

![IMPLOZION](docs/images/implozion.png)

---

## Build

You need CMake 3.22 or newer, Ninja and a C++17 compiler. JUCE 8.0.15 is downloaded automatically.

```sh
cmake -S . -B build/release -G Ninja
cmake --build build/release
```

This builds all six plug-ins and copies them to `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`. To skip the copy, add `-DUMBRA_INSTALL_PLUGIN=OFF`. In Ableton Live, rescan your plug-ins afterwards.

**Checks**
- Each plug-in has core tests: `build/release/<name>_tests`.
- Each has a snapshot tool that renders its UI to a PNG: `build/release/<Name>Snapshot_artefacts/Release/<Name>Snapshot out.png`.
- `--fps 4` on a snapshot tool measures the frame rate the editor draws at on your fastest display.
- All six pass [pluginval](https://github.com/Tracktion/pluginval) at strictness 10.

## Layout

```
shared/       theme, presets, state restore, frame-rate cap (used by every plug-in)
core/ plugin/ UMBRA            (details: docs/umbra.md)
tranzit/  eclipze/  quazar/  fuzion/  implozion/   each: core/ (DSP, no JUCE)  plugin/  tests/  tools/
```

© Chained Up Audio
