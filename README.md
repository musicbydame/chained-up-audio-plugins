<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/dame-logo-white.svg">
  <img src="assets/dame-logo.svg" height="56" alt="DAME">
</picture>

# Chained Up Audio Plugins

Eight plug-ins by Chained Up Audio, made for bass-heavy electronic music: seven for mixing and one for writing.
VST3 and AU for macOS, built with JUCE 8. They share one dark theme with three hardware finishes (Chrome, Frost and Lime: pick one with the swatches at the top of any plug-in's sidebar and every plug-in follows), a preset browser, and the same resizing: drag to any size and the whole window scales, keeping its proportions.

| Plug-in | What it does |
|---|---|
| [**UMBRA**](#umbra) | Resonance suppressor + 8-band dynamic EQ |
| [**TRANZIT**](#tranzit) | Kick/bass ducker with a drawable curve |
| [**ECLIPZE**](#eclipze) | Reference A/B checker |
| [**QUAZAR**](#quazar) | Pitch-tracking bass enhancer |
| [**FUZION**](#fuzion) | Glue compressor that makes a sub and a mid/top bass one sound |
| [**IMPLOZION**](#implozion) | Reverse-reverb risers that land exactly on the hit |
| [**PRYZM**](#pryzm) | Chord progressions written under a vocal, lead or sample |
| [**STARBURZT**](#starburzt) | Adaptive transient processor: cut or boost the attacks, per band |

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

### PRYZM
Writes chord progressions under a vocal, a lead or a sample. Drop a file (WAV, AIFF, FLAC, MP3 or a MIDI clip), or capture the track in time with Live. PRYZM hears the notes (it measures the recording's tuning first, so a slightly flat vocal still reads right) and the key. It then fits its own settings to the material (tempo, mode, how busy the melody is, its range) unless you've picked a preset, and writes eight different progressions, all shown at once as cards. Drag any card straight onto a MIDI track in Live, or pick one to hear it and click any chord to swap it for another that fits.

- **Never a wrong note:** a note the melody holds is never a semitone (or a minor 9th) from a chord tone. Chords that would clash are ruled out, not just scored down. Notes are spelled for the key (B♭ in F major, never A♯).
- **Density:** from simple (triads, a chord a bar) to dense (7ths, 9ths, 11ths and 13ths, more voices, faster changes and passing chords).
- **Colour:** from strictly in key to chords borrowed from the parallel modes, secondary dominants, tritone substitutions and chromatic mediants.
- **Six flavours:** Deep (minor 9ths, 11ths, sus), Soul, Cinematic, Dark, Dreamy and Pop Art.
- **No stock loops:** I-V-vi-IV, i-VI-III-VII and their rotations are avoided unless the melody really asks for them. Phrases repeat where the melody repeats, like a song.
- **Voicing:** smooth voice leading from chord to chord, set by the auto fit or a preset.
- **Rhythm:** hold, off-beat stabs, 1/8 pulse, 3-3-2 or arpeggio, for both the preview and the MIDI.
- **Preview:** a pad, keys or pluck plays along with Live's transport, or press play to hear the chords with the material.

![PRYZM](docs/images/pryzm.png)

### STARBURZT
An adaptive transient processor. It finds the attacks in each frequency band as they happen and cuts them to soften harsh or clicky hits, or boosts them for more punch, with a sensitivity curve that sets how strongly each part of the spectrum reacts.

![STARBURZT](docs/images/starburzt.png)

---

## Build

You need CMake 3.22 or newer, Ninja and a C++17 compiler. JUCE 8.0.15 is downloaded automatically.

```sh
cmake -S . -B build/release -G Ninja
cmake --build build/release
```

This builds all eight plug-ins and copies them to `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`. To skip the copy, add `-DUMBRA_INSTALL_PLUGIN=OFF`. In Ableton Live, rescan your plug-ins afterwards.

**Checks**
- Each plug-in has core tests: `build/release/<name>_tests`.
- Each has a snapshot tool that renders its UI to a PNG: `build/release/<Name>Snapshot_artefacts/Release/<Name>Snapshot out.png`.
- `--fps 4` on a snapshot tool measures the frame rate the editor draws at on your fastest display.
- All eight AUs pass `auval`. UMBRA, TRANZIT, ECLIPZE, QUAZAR, FUZION and IMPLOZION pass [pluginval](https://github.com/Tracktion/pluginval) at strictness 10; PRYZM (VST3 only so far) and STARBURZT still need a full pluginval run.
- `build/release/pryzm-cli` prints the progressions PRYZM writes for a WAV (or for built-in melodies).

## Layout

```
shared/       theme, presets, state restore, frame-rate cap (used by every plug-in)
core/ plugin/ UMBRA            (details: docs/umbra.md)
tranzit/  eclipze/  quazar/  fuzion/  implozion/  pryzm/  starburzt/   each: core/ (DSP / music theory, no JUCE)  plugin/  tests/  tools/
```

© Chained Up Audio
