<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/dame-logo-white.svg">
  <img src="assets/dame-logo.svg" height="56" alt="DAME">
</picture>

# Chained Up Audio Plugins

> **macOS release.** The Hub includes all twelve plug-ins in AU and VST3 formats for Apple Silicon and Intel. The Hub app requires Apple Silicon. The download is unsigned and has not been notarized. [Download Chained Up Audio Hub v2.0.6](https://github.com/musicbydame/chained-up-audio-plugins/releases/latest).

Twelve plug-ins by Chained Up Audio, made for bass-heavy electronic music: seven for mixing, three for writing (PRYZM, SEIZMIC and SEIZMIC FX), one vocal warper, and one sample library organizer.
VST3 and AU for macOS, built with JUCE 8. They share one dark theme with three hardware finishes (Chrome, Frost and Lime; Frost is the default. The finish is set only in the Hub’s Suite view, and open plug-ins cross-fade to it live), a preset browser, and the same resizing: drag to any size and the whole window scales, keeping its proportions.

| Plug-in | What it does |
|---|---|
| [**UMBRA**](#umbra) | Multiband resonance suppressor |
| [**TRANZIT**](#tranzit) | Kick/bass ducker with a drawable curve |
| [**ECLIPZE**](#eclipze) | Reference A/B checker |
| [**QUAZAR**](#quazar) | Pitch-tracking bass enhancer |
| [**FUZION**](#fuzion) | Glue compressor that makes a sub and a mid/top bass one sound |
| [**IMPLOZION**](#implozion) | Reverse-reverb risers that land exactly on the hit |
| [**PRYZM**](#pryzm) | Chord progressions written under a vocal, lead or sample |
| [**STARBURZT**](#starburzt) | Adaptive transient processor: cut or boost the attacks, per band |
| [**SEIZMIC / SEIZMIC FX**](#seizmic) | House bassline generator + live DAW-synced MIDI FX with interactive grid editing |
| [**CHRONOZ**](#chronoz) | Auto-vocal warper that locks any acapella dead-on the metronome |
| [**VAULTZ**](#vaultz) | Sample library organizer for Splice & iCloud Drive |

<p>
  <img src="docs/images/hub-icon.png" width="64" alt="Hub">
  <img src="assets/icons/umbra.png" width="64" alt="UMBRA">
  <img src="assets/icons/tranzit.png" width="64" alt="TRANZIT">
  <img src="assets/icons/eclipze.png" width="64" alt="ECLIPZE">
  <img src="assets/icons/quazar.png" width="64" alt="QUAZAR">
  <img src="assets/icons/fuzion.png" width="64" alt="FUZION">
  <img src="assets/icons/implozion.png" width="64" alt="IMPLOZION">
  <img src="assets/icons/pryzm.png" width="64" alt="PRYZM">
  <img src="assets/icons/starburzt.png" width="64" alt="STARBURZT">
  <img src="assets/icons/seizmic.png" width="64" alt="SEIZMIC">
  <img src="assets/icons/chronoz.png" width="64" alt="CHRONOZ">
  <img src="assets/icons/vaultz.png" width="64" alt="VAULTZ">
</p>

### Chained Up Audio Hub
A desktop app (`hub/`) that installs, updates and licenses the plug-ins, and sets the finish they all share.

**New in v2.0.6:** the Studio V5 Hub; UMBRA and STARBURZT trade their dynamic EQ / sensitivity curve for a multiband range (low and high cut, each with an on/off switch and a knob, also draggable in the display); the finish picker moved out of the plug-ins into the Hub, with live sync; and the editors draw with much less CPU (an adaptive 30/60 fps shared frame clock: while playing, UMBRA's UI thread dropped from about 18% to about 4.7% of a core and STARBURZT's from about 10% to about 4.3%). See the [v2.0.6 release notes](https://github.com/musicbydame/chained-up-audio-plugins/releases/tag/v2.0.6).

![Chained Up Audio Hub Studio V5 mockup](docs/images/hub.png)

*Studio V5 Hub design mockup.*

[Browse the 4K Studio V5 archive](docs/mockups/studio-v5/screenshots/4k) for the v2.0.6 editors and the Hub and finish-board mockups.

The plug-in screenshots below show the Studio V6 editors in Frost. See the [Studio V6 component guide](docs/v6-components.md) for the shared controls and preset behavior.

---

### UMBRA
Finds harsh resonances as they happen and turns them down, only inside the range you set with its low and high cut.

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
Reverse-reverb risers that end exactly on the hit. In live mode it delays the track a few seconds (Ableton compensates) so it can hear each hit early. It then builds that hit's riser and schedules it to the sample. In sample mode you drop a sample to get its riser. Preview it, play it from MIDI (the riser starts on the note, the hit lands at its end, no latency), or drag the WAV straight into Live.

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
An adaptive transient processor. It finds the attacks in each frequency band as they happen and cuts them to soften harsh or clicky hits, or boosts them for more punch. A low and a high cut make it multiband: only the transients between them are touched.

![STARBURZT](docs/images/starburzt.png)

### SEIZMIC
House bassline generator and live DAW-synced MIDI FX, using the Ableton / Yamaha octave standard (`C3 = MIDI 60`). Roll deterministic, seed-reproducible basslines across six distinct genre engines, sculpt them non-destructively in place, edit notes directly on the interactive 16th-note grid, and drag MIDI clips straight into your DAW or stream live MIDI into any bass synth with **SEIZMIC FX**.

- **Six distinct house engines:** Tech House, Latin Tech, Min Deep Tech, Minimal Bass, Funk / Disco, and UK Garage — each with its own rhythmic pocket, pitch pool, phrasing (`A-B`, `A-A-A-B`), and bass range rules.
- **Non-destructive shaping:** `DENSITY`, `LENGTH`, `SLIDE`, and `SWING` sculpt the current bassline without re-rolling placements. Domain-separated PRNG streams guarantee every seed (`1..999999`) is reproducible across sessions and machines.
- **Interactive in-grid note editing:** click any note to lock/keep across rolls, double-click an empty cell to add a scale-snapped note, drag vertically to transpose (`Shift` for chromatic), drag a note's right edge to resize gate length, `Alt/Option+Click` to toggle mono-legato slides, and right-click to delete/suppress a step — all integrated with full Undo/Redo.
- **FROM MIDI mode:** drop any `.mid` bassline onto the grid to detect key, scale, octave, and bar length, then morph it with `VARY`.
- **Two workflows in one:** **SEIZMIC** (VST3, AU) includes six built-in mono-legato preview bass voices + a 909-style house drum groove and drag-out 960 TPQ `.mid` export with its own export `OCTAVE`. **SEIZMIC FX** (Ableton-compatible VST3 + Logic Pro AU MIDI FX `aumi`) locks sample-accurately to your DAW transport, survives cycle-loop wraps with zero truncated or stuck notes, and passes manual MIDI through untouched.

![SEIZMIC](docs/images/seizmic.png)

![SEIZMIC FX live MIDI editor](docs/images/seizmic-fx.png)

### CHRONOZ
Auto-vocal warper that locks any acapella dead-on the metronome at any BPM. Drop any audio file (WAV, AIFF, FLAC, MP3, M4A) anywhere on the window: CHRONOZ detects vocal perceptual centers (P-centers — the voiced vowel nucleus where the ear hears the beat, not early sibilant consonants), finds the true source BPM and Bar 1.1.1 phase, and runs a Viterbi beat-synchronous warp path so even drifting or rubato vocals hit dead-on the click.

- **Three vocal-tuned engines:** **Vocal Pro** (8×-overlap rigid peak-phase-locked STFT with transient/consonant phase reset), **Solo** (pitch-period-aware WSOLA with zero frequency-domain phasiness on dry vocals), and **Complex** (wideband 4096-pt phase-locked STFT for stacked harmonies and reverb-heavy stems).
- **Interactive warp markers:** drag diamond pins on the bar/beat grid (`Alt` for free micro-timing), double-click to add pins, right-click to delete, and nudge phase by `±1/16` or `±1 BEAT`.
- **Built-in metronome & DAW sync:** audition immediately against an accented click or lock straight to Live's transport, then drag the bar-aligned 24-bit WAV onto an audio track with Warp OFF.
- **Optional Pitch / Formant Shift:** bypassed by default (pure time-warp only, key untouched), with an `ON` toggle, `±12 st` pitch & formant knobs, and cepstral `LOCK` formant preservation when you want to transpose.

![CHRONOZ](docs/images/chronoz.png)

### VAULTZ
Sample library organizer for **Splice**, **iCloud Drive** and any local folder. It sorts every one-shot and loop by author, pack, type and subtype, and never moves or changes your files.

- **Subtypes for every sample type**, loops included. A sample can have several, such as `Thin` and `Mono`:

  | Type | Some of its subtypes |
  |---|---|
  | Claps | Thin, Flat, Fat, Crisp, Layered |
  | Kicks | Punchy, Toppy, Smooth, Subby, Distorted |
  | Hats | Closed, Open, Pedal, Hi-Hats |
  | Percussion | Tambourines, Cowbells, Cymbals, Rim Shots, Shakers |
  | FX | Risers, Downers, Impacts, Sweeps |
  | Any type | Mono, Stereo, Wide |

- **Sorted by name, then by sound:** file and folder names come first. When they give no clue, VAULTZ listens to the WAV or AIFF file. Labels based on sound are estimates, and Re-Tag changes any of them.
- **iCloud samples stay in iCloud:** they are sorted by name without downloading. One with no clue in its name shows as `Not Downloaded` until you download it and scan again.
- **Audition and drag:** previews play in sync with your DAW, and any sample drags straight onto a track.
- **Organized export:** builds a tidy folder tree, down to the subtype, from hardlinks or copies.

![VAULTZ](docs/images/vaultz.png)

---

## Build

You need CMake 3.22 or newer, Ninja and a C++17 compiler. JUCE 8.0.15 is downloaded automatically.

```sh
cmake -S . -B build/release -G Ninja
cmake --build build/release
```

This builds all twelve plug-ins (including **SEIZMIC** and **SEIZMIC FX** for Ableton VST3 and Logic AU MIDI FX) and copies them to `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`. To skip the copy, add `-DCHAINEDUP_INSTALL_PLUGINS=OFF`. In Ableton Live, rescan your plug-ins afterwards.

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
