# Chained Up Audio Hub

Desktop plugin manager, selective installer, and offline Ed25519 license hub for the **Chained Up Audio** suite on macOS — built with **Tauri 2** (Rust + React/TypeScript).

## Current Suite Version (`v2.0.7`)

All plugins in the suite are tracked at **`v2.0.7`** across both `hub/catalog.json` and the per-plugin `CHAINEDUP_VERSION_*` variables in `../CMakeLists.txt`:

| Product | Bundle ID | AU Type / SubType | Role | License Product ID |
|---|---|---|---|---|
| **UMBRA** | `com.chainedupaudio.umbra` | `aufx` / `Umbr` | Mixing — EQ / Resonance | `umbra` |
| **TRANZIT** | `com.chainedupaudio.tranzit` | `aufx` / `Tzit` | Mixing — Dynamics / Ducker | `tranzit` |
| **FUZION** | `com.chainedupaudio.fuzion` | `aufx` / `Fzon` | Mixing — Dynamics / Glue | `fuzion` |
| **ECLIPZE** | `com.chainedupaudio.eclipze` | `aufx` / `Eclz` | Mixing — Analyzer / Reference | `eclipze` |
| **QUAZAR** | `com.chainedupaudio.quazar` | `aumf` / `Qzar` | Mixing — Bass Enhancer | `quazar` |
| **IMPLOZION** | `com.chainedupaudio.implozion` | `aumf` / `Iplz` | Mixing — Reverb / Risers | `implozion` |
| **PRYZM** | `com.chainedupaudio.pryzm` | `aufx` / `Pryz` | Writing — Chords | `pryzm` |
| **STARBURZT** | `com.chainedupaudio.starburzt` | `aufx` / `Sbzt` | Mixing — Dynamics / Transient | `starburzt` |
| **SEIZMIC** | `com.chainedupaudio.seizmic` | `aumu` / `Szmc` | Writing — Instrument / Bassline | `seizmic` |
| **SEIZMIC FX** | `com.chainedupaudio.seizmic.fx.au` | `aumi` / `Szmm` | Writing — MIDI FX Companion | `seizmic` (shared) |
| **CHRONOZ** | `com.chainedupaudio.chronoz` | `aufx` / `Crnz` | Time / Vocal Warper | `chronoz` |
| **VAULTZ** | `com.chainedupaudio.vaultz` | `aufx` / `Vltz` | Library / Sample Organizer | `vaultz` |

## Features

- **Plugins View (`⌘1`)**: Automatically scans `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`, reads `Contents/Info.plist` versions, displays entitlement & install status, lets you selectively install/update/uninstall `VST3` and `AU` bundles, and previews each plugin UI.
- **Licenses View (`⌘2`)**:
  - Binds offline Ed25519-signed licenses (`license.cualic`) to a SHA-256 salted fingerprint of the Mac's `IOPlatformUUID`.
  - Supports serial key redemption (`CUA-ALL-...`, `CUA-MIX-...`, `CUA-WRITE-...`, `CUA-<PLUGIN>-...`), 14-day trials, and `chainedup://activate?plugin=<id>` deep links.
  - Includes a **Local Dev License Simulator** (feature-flagged via Cargo `local-dev`) to test partial-suite ownership, trials, expired states, and tamper detection offline. The dev signing key is stored outside the repo at `~/.config/chained-up-hub-dev/dev.key`.
- **Suite & Presets View (`⌘3`)**:
  - Live **Hardware Finish** switcher (**Chrome**, **Frost** (default), **Lime**), the only place the finish is set, synced via `~/Library/Application Support/Chained Up Audio/finish.txt` — every open Chained Up plugin in Ableton/Logic updates within 1 second.
  - Per-plugin user preset counts, Finder shortcuts, and one-click `.zip` preset backups.
- **Diagnostics View (`⌘4`)**:
  - Runs `/usr/bin/auval -v <auType> <auSubType> Chup` with live pass/fail reports and full log output.
  - Detects duplicate bundles in system-level `/Library/Audio/Plug-Ins/`.
  - Flushes macOS's Audio Unit cache (`killall -9 AudioComponentRegistrar`).
  - Optional local `cmake --build` hook when the repo build folder exists.

## macOS Paths (No Root Daemon Required)

- **VST3 Plug-Ins:** `~/Library/Audio/Plug-Ins/VST3/`
- **Audio Units (AU):** `~/Library/Audio/Plug-Ins/Components/`
- **User Presets:** `~/Library/Audio/Presets/Chained Up Audio/<PLUGIN>/`
- **Hardware Finish Sync:** `~/Library/Application Support/Chained Up Audio/finish.txt`
- **Signed License File:** `~/Library/Application Support/Chained Up Audio/license.cualic`

## Development & Building

### Prerequisites
- macOS 11+
- Node.js & npm
- Rust (`cargo` / `rustc`)

### Run in Development Mode
```sh
cd hub
npm install
npm run tauri dev
```

### Build the macOS `.app` Bundle
```sh
cd hub
npm run tauri build
```
The built macOS app bundle is output to:
```text
hub/src-tauri/target/release/bundle/macos/Chained Up Audio Hub.app
```

### Run Rust Tests
```sh
cargo test --manifest-path hub/src-tauri/Cargo.toml
```

## Issuing Friend Lifetime Codes (Email-Bound)

When a friend opens the Hub and requests a lifetime license with their email, run on your Mac (where `~/.config/chained-up-hub-dev/dev.key` lives — never committed to git):

```sh
cargo run --manifest-path hub/src-tauri/Cargo.toml --bin issue_friend_key -- friend@example.com
```

Reply to their email with the generated `CUA2-...` code. It is cryptographically signed with Ed25519 and bound exclusively to `friend@example.com` — entering any other email fails verification.

### Automatic reply drafts

Requests from the Hub go to `musicbydame.us@gmail.com` with the subject "Chained Up Audio Lifetime License Request". `tools/license_mailer.py` runs every 10 minutes (launchd agent `com.chainedupaudio.license-mailer`), finds new requests, mints each code with `issue_friend_key`, and saves a reply **as a Gmail draft** in the same thread. It never sends: review the draft and press Send. It uses the workspace-mcp Gmail login for that account (re-authorise it there if the log shows `invalid_grant`). Log: `~/.local/state/chained-up-license-mailer/mailer.log`.

## Opt-In C++ Plugin Licensing (`CHAINEDUP_ENABLE_LICENSING`)

C++ plugin license verification lives in `../shared/ChainedUpLicense.h` (wired into all 12 plugins) and is **`OFF` by default** so normal local DSP iteration is unaffected.

To build with offline `.cualic` enforcement enabled:
```sh
cmake -S . -B build/release -DCHAINEDUP_ENABLE_LICENSING=ON
cmake --build build/release --target Umbra
```
With licensing on, each plug-in verifies the licence's Ed25519 signature against the embedded public key (Monocypher, fetched and hash-pinned by CMake), so a hand-written `license.cualic` does not unlock anything. Only email lifetime licences (schema v2) are accepted; v1 trial files only unlock inside the Hub. `licence-check` (built with licensing on) prints what a plug-in decides on this Mac and self-tests the check: `licence-check friend@example.com CUA2-...`.

When locked or expired, the plugin displays an activation overlay with an **"Activate in Chained Up Hub"** button (`chainedup://activate?plugin=umbra`) and automatically unlocks within 2 seconds once activated in the Hub.
