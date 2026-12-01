# Chained Up Audio Hub — Architecture & Agent Handoff Specification

> **Purpose:** Self-contained technical specification and implementation brief for another agent to design, scaffold, and build **Chained Up Audio Hub** — a local-first macOS desktop plugin manager, selective installer, and per-plugin license activation suite (modeled functionally on UA Connect / Native Access, and visually on **`dame-master-hub`**).

---

## 1. Mission & Product Scope

**Chained Up Audio** (`chained-up-audio-plugins`) is a suite of JUCE 8 VST3/AU audio plugins for macOS. Users will be able to buy individual plugins, bundles, or the full suite — meaning not every user owns every plugin.

**Chained Up Audio Hub** is a **Tauri 2 (Rust + Web UI)** desktop application that:
1. **Manages per-plugin entitlements & activation** (Owned / Trial / Locked) using cryptographically signed offline license files (`.cualic`), tested locally with a built-in dev license issuer and architected to swap cleanly to a remote license server at public launch.
2. **Selectively installs, updates, and uninstalls** VST3 and AU bundles per plugin without requiring `sudo` or a macOS `LaunchDaemon`.
3. **Syncs suite-wide settings** (specifically the global hardware finish — Chrome / Frost / Lime — via `finish.txt`) and manages user presets.
4. **Provides local diagnostics & QA** (`auval` validation, AU component cache refresh, install-conflict detection, and optional local CMake builds).

**Current target:** Local macOS use first (not public yet), with zero architectural dead-ends when transitioning to public distribution (codesigning, notarization, remote HTTPS catalog, live checkout/licensing backend).

---

## 2. Visual Direction & Theme (`dame-master-hub` + Chained Up Assets)

> [!IMPORTANT]
> **First step for the implementing agent:** Locate and inspect the **`dame-master-hub`** repository/project on this machine before writing UI code. Adopt its clean layout architecture, navigation chrome, typography scale, spacing rhythm, card geometry, and interaction polish as the visual foundation for Chained Up Audio Hub.

### Combining `dame-master-hub` UI with Chained Up Suite Identity
- **Base UI aesthetic:** Clean, restrained, high-contrast desktop hub UI from `dame-master-hub`.
- **Brand assets already present in `chained-up-audio-plugins/assets/`:**
  - App icon: `assets/icons/hub.png`
  - Brand marks: `assets/dame-logo-white.svg`, `assets/dame-logo.svg`, `assets/dame-star.svg`, `assets/cu-monogram.png`, `assets/cu-seal.png`
  - Finish marks: `assets/finish/mark-chrome.png`, `assets/finish/mark-frost.png`, `assets/finish/mark-lime.png`
  - Plugin icons: `assets/icons/<plugin>.png`
  - Plugin UI previews: `docs/images/<plugin>.png`
  - Web fonts (already `.woff2`!):
    - `assets/fonts/BoldenDisplay.woff2` (display headings)
    - `assets/fonts/ApfelGrotezk-Regular.woff2` (UI / tabular readouts)
    - `assets/fonts/ApfelGrotezk-Mittel.woff2` (medium labels / captions)

### Hardware Finish Tokens (from `shared/ChainedUpTheme.cpp`)
Support the suite's 3 hardware finishes as CSS custom properties (`[data-finish="chrome" | "frost" | "lime"]`) and sync the active selection with `~/Library/Application Support/Chained Up Audio/finish.txt`:

| Token | Chrome (Liquid Mercury + UV) | Frost (Cryogenic Titanium + Sapphire) | Lime (Obsidian Gunmetal + Lime) |
|---|---|---|---|
| `--void` | `#070709` | `#04080e` | `#050605` |
| `--panel` | `#101014` | `#09121d` | `#0c0e0a` |
| `--panel-hi` | `#1b1b22` | `#122234` | `#161a12` |
| `--panel-2` | `#141419` | `#0c1826` | `#10130d` |
| `--well` | `#050507` | `#03070c` | `#050604` |
| `--edge` | `#2a2a34` | `#1b3044` | `#252b1d` |
| `--edge-hi` | `#4d4d5e` | `#396082` | `#485434` |
| `--ink` (bone) | `#eceae6` | `#eaf4ff` | `#eff4e6` |
| `--dim` (steel) | `#b6b5bd` | `#94b1cc` | `#9ba48b` |
| `--faint` | `#74747c` | `#57738b` | `#626b55` |
| `--accent` | `#a288e3` | `#a4daff` | `#b6ff00` |
| `--accent-lo` | `#5a189a` | `#1e6aa5` | `#4b7300` |
| `--on-accent` | `#0a0a0a` | `#04080e` | `#050605` |
| `--ok` | `#34d399` | `#34d399` | `#34d399` |
| `--warn` | `#f59e0b` | `#f59e0b` | `#f59e0b` |

> **Sync contract:** `shared/ChainedUpTheme.cpp` reads and writes `~/Library/Application Support/Chained Up Audio/finish.txt` containing `chrome`, `frost`, or `lime` (lowercase). Open plugins poll this file once per second (`FinishPicker::timerCallback`), so writing it from the Hub live-updates every open Chained Up plugin in Ableton/Logic.

---

## 3. Existing Codebase Inventory & macOS Paths

**Repository:** `/Users/emad/Projects/chained-up-audio-plugins`
**Build system:** CMake 3.22+, C++17, JUCE 8.0.15 (`FetchContent`), macOS deployment target 11.0.
**Manufacturer metadata:** `COMPANY_NAME = "Chained Up Audio"`, `PLUGIN_MANUFACTURER_CODE = Chup`.

### Current Plugins in `CMakeLists.txt`

| Product Name | Bundle ID | Plugin Code | AU Type (`auval`) | Category | Presets Linked? |
|---|---|---|---|---|---|
| `UMBRA` | `com.chainedupaudio.umbra` | `Umbr` | `aufx` (`kAudioUnitType_Effect`) | EQ / Resonance | Yes |
| `TRANZIT` | `com.chainedupaudio.tranzit` | `Tzit` | `aufx` (`kAudioUnitType_Effect`) | Dynamics / Ducker | No |
| `FUZION` | `com.chainedupaudio.fuzion` | `Fzon` | `aufx` (`kAudioUnitType_Effect`) | Dynamics / Glue | Yes |
| `ECLIPZE` | `com.chainedupaudio.eclipze` | `Eclz` | `aufx` (`kAudioUnitType_Effect`) | Analyzer / Ref | No |
| `QUAZAR` | `com.chainedupaudio.quazar` | `Qzar` | `aumf` (`kAudioUnitType_MusicEffect`) | Bass Enhancer | No |
| `IMPLOZION` | `com.chainedupaudio.implozion` | `Iplz` | `aumf` (`kAudioUnitType_MusicEffect`) | Reverb / Risers | Yes |
| `PRYZM` | `com.chainedupaudio.pryzm` | `Pryz` | `aufx` (`kAudioUnitType_Effect`) | Writing / Chords | Yes |
| `STARBURZT` | `com.chainedupaudio.starburzt` | `Sbzt` | `aufx` (`kAudioUnitType_Effect`) | Dynamics / Transient | Yes |

> [!NOTE]
> Check `CMakeLists.txt` at implementation time for any newly added plugins (e.g., `assets/icons/seizmic.png` and `docs/images/seizmic.png` already exist in the repo). The Hub must be **data-driven from `catalog.json`**, never hardcoded to 8 plugins.

### Standard macOS File System Paths
- **User VST3 (primary install target):** `~/Library/Audio/Plug-Ins/VST3/<PRODUCT_NAME>.vst3`
- **User AU (primary install target):** `~/Library/Audio/Plug-Ins/Components/<PRODUCT_NAME>.component`
- **System paths (read-only conflict check):** `/Library/Audio/Plug-Ins/VST3/` and `/Library/Audio/Plug-Ins/Components/`
- **User presets (`ChainedUpPreset` XML):** `~/Library/Audio/Presets/Chained Up Audio/<Plugin>/`
- **Shared suite config:** `~/Library/Application Support/Chained Up Audio/finish.txt`
- **License file (new):** `~/Library/Application Support/Chained Up Audio/license.cualic`

### Confirmed Local Machine Toolchain
- `rustc` / `cargo`: installed (`/Users/emad/.cargo/bin/`)
- `node` / `npm`: installed (`/opt/homebrew/bin/`)
- `cmake`: installed (`/opt/homebrew/bin/cmake`)
- `auval`: installed (`/usr/bin/auval`)
- Optional (not currently on PATH): `ninja`, `pluginval`, `pnpm`

---

## 4. Why No Root Daemon Is Needed

Commercial hubs (Native Access's `NTKDaemon`, UA Connect's `com.uaudio.bsd.helper`) require root `LaunchDaemon`s solely because they install into `/Library/Audio/Plug-Ins/` (system root).

Because Chained Up Audio installs to **user-level** `~/Library/Audio/Plug-Ins/`:
- Standard user permissions can atomically install, update, and remove `.vst3` and `.component` bundles.
- No `sudo` prompts, no `SMAppService` / `PrivilegedHelperTool` signing complexity, and no broken background daemons across macOS updates.
- DAWs (Ableton Live, Logic Pro, FL Studio, Reaper, Cubase) all scan `~/Library/Audio/Plug-Ins/` natively.
- If a duplicate/stale copy exists in `/Library/Audio/Plug-Ins/`, the Hub should simply detect and flag a **Conflict Warning** with instructions/button to inspect in Finder.

---

## 5. Per-Plugin Licensing & Entitlement Architecture

### Design Principles
1. **Offline-first inside the DAW:** Plugins must never make network calls or block the audio thread.
2. **Per-plugin granularity:** Entitlements are scoped per product ID (`umbra`, `tranzit`, etc.) so users can buy individual plugins, bundles, or an All-Access suite.
3. **Zero-rewrite path from Local Dev → Public Launch:** Both use the exact same signed `.cualic` format and verification code.

### Signed License File Format (`license.cualic`)
Stored at `~/Library/Application Support/Chained Up Audio/license.cualic`:

```json
{
  "schema_version": 1,
  "payload": {
    "license_id": "lic_01J...",
    "owner_email": "local@chainedupaudio.dev",
    "machine_id": "<sha256-of-macos-IOPlatformUUID-with-salt>",
    "issued_at": "2026-12-01T00:00:00Z",
    "entitlements": [
      { "product_id": "umbra", "tier": "owned", "expires_at": null },
      { "product_id": "pryzm", "tier": "trial", "expires_at": "2026-12-15T00:00:00Z" }
    ]
  },
  "signature": "<base64-encoded-64-byte-ed25519-signature-over-canonical-payload-bytes>"
}
```

### Verification Flow
1. **Machine Fingerprint:** Derive deterministically on macOS from `IOPlatformUUID` (`ioreg -rd1 -c IOPlatformExpertDevice`) hashed with SHA-256 and an app-specific salt. Never store raw hardware serials in plaintext.
2. **Hub (Rust):** Uses `ed25519-dalek` to verify `license.cualic` against the embedded 32-byte public key, compute per-plugin status (`owned`, `trial` + days left, `expired`, `locked`), and manage activations.
3. **Local Dev Mode (feature-flagged / dev build):**
   - Stores a local dev private key in the user's local dev config (never committed to git, never bundled in public release builds).
   - Provides a **License Simulator** panel in the Hub so the developer can toggle any subset of plugins (`Owned` / `14-Day Trial` / `Expired` / `Locked`), generate realistic serial keys (`CUA-XXXX-XXXX-XXXX`), and write valid signed `.cualic` files to test the full activation & DAW experience offline.
4. **Shared C++ Plugin Verifier (`shared/ChainedUpLicense.h` — Phase 2/4):**
   - Embeds only the 32-byte Ed25519 public key + a tiny single-file Ed25519 verifier (e.g. `monocypher` — single `.c`/`.h`, zero dependencies).
   - Controlled by CMake option `CHAINEDUP_ENABLE_LICENSING` (default `OFF` during local DSP dev; `ON` when testing licensing or cutting release builds).
   - Checked on processor/editor construction (never inside `processBlock`), cached in an atomic `LicenseState`.
   - When `Locked` or `Expired`: displays a clean overlay in the plugin editor with an **"Activate in Chained Up Hub"** button that invokes custom URL scheme `chainedup://activate?plugin=<id>`.
5. **Public Launch Seam:** Replace the local dev issuer with a thin HTTPS endpoint (e.g., Cloudflare Worker / Supabase Edge Function wired to Stripe, LemonSqueezy, or Gumroad — or a managed service like Keygen / Moonbase) that validates the purchase/seat count and returns the exact same Ed25519-signed `license.cualic`.

---

## 6. Tauri 2 + Rust Backend Specification

### Recommended Location
`chained-up-audio-plugins/hub/` (so it sits alongside `CMakeLists.txt`, `assets/`, `docs/images/`, and `shared/`, with a single `catalog.json` as source of truth).

### Directory Structure
```text
hub/
├── catalog.json                  # Product metadata, versions, AU/VST3 codes, local/remote source paths
├── package.json                  # Frontend dependencies (React + TypeScript + Vite)
├── index.html
├── src/                          # Web UI (styled after dame-master-hub + Chained Up finishes)
│   ├── styles/
│   │   ├── tokens.css            # Chrome / Frost / Lime finish tokens + fonts
│   │   └── base.css              # Clean layout primitives modeled on dame-master-hub
│   ├── lib/
│   │   ├── tauri.ts              # Typed wrappers around invoke()
│   │   └── types.ts              # Shared TS interfaces matching Rust serde structs
│   ├── components/
│   │   ├── Sidebar.tsx
│   │   ├── FinishSwitcher.tsx
│   │   ├── PluginCard.tsx
│   │   ├── LicenseModal.tsx
│   │   └── DiagnosticsDrawer.tsx
│   └── views/
│       ├── PluginsView.tsx       # Primary catalog + install/update/uninstall + entitlement badges
│       ├── LicensesView.tsx      # Key activation, machine ID, entitlements, local dev simulator
│       ├── SuiteView.tsx         # Finish sync, preset browser/backup, folder shortcuts
│       └── DiagnosticsView.tsx   # auval runner, AU cache flush, conflict scanner, build hooks
└── src-tauri/
    ├── Cargo.toml                # tauri 2, serde, serde_json, plist, ed25519-dalek, sha2, dirs, fs_extra
    ├── tauri.conf.json           # Window config, custom protocol `chainedup://`, app icon
    └── src/
        ├── main.rs
        ├── lib.rs                # Tauri builder + command registration
        ├── catalog.rs            # Load catalog.json (local file now; HTTPS fetch trait later)
        ├── scanner.rs            # Scan VST3/AU folders, parse Info.plist, detect /Library conflicts
        ├── installer.rs          # Atomic copy/remove, xattr quarantine strip, AudioComponentRegistrar reset
        ├── license.rs            # Machine ID, Ed25519 verify, .cualic read/write, dev simulator
        ├── theme.rs              # Read/write finish.txt
        ├── presets.rs            # Count/list/export/open user presets per plugin
        └── diagnostics.rs        # Run auval, flush AU cache, optional cmake build runner
```

### Core Tauri IPC Commands (`#[tauri::command]`)

```rust
// Catalog & State
get_suite_state() -> Result<SuiteState, String>
// Returns: plugins (catalog + installed VST3/AU versions + conflict flags + preset counts + license status),
//          active_finish, machine_id, license_summary, dev_mode_enabled

// Installation & Updates
install_plugin(plugin_id: String, formats: Vec<PluginFormat>, source: InstallSource) -> Result<InstallResult, String>
uninstall_plugin(plugin_id: String, formats: Vec<PluginFormat>) -> Result<(), String>
refresh_au_cache() -> Result<(), String> // runs `killall AudioComponentRegistrar` (ignores exit code if not running)

// Licensing
activate_license_key(key: String) -> Result<LicenseSummary, String>
deactivate_machine() -> Result<(), String>
dev_set_entitlements(entitlements: Vec<DevEntitlement>) -> Result<LicenseSummary, String> // gated to local dev mode

// Suite & Presets
set_finish(finish: Finish) -> Result<(), String> // writes ~/Library/Application Support/Chained Up Audio/finish.txt
reveal_in_finder(target: FinderTarget) -> Result<(), String> // plugin bundle, presets folder, app support folder
export_presets_zip(plugin_id: Option<String>, dest_path: String) -> Result<String, String>

// Diagnostics & Local Build
run_auval(plugin_id: String) -> Result<AuvalReport, String> // runs `auval -v <auType> <auSubType> Chup`
build_plugin_local(plugin_id: Option<String>) -> Result<BuildReport, String> // optional cmake --build hook
```

### Key macOS Implementation Details (Rust)
- **Version reading:** Parse `<bundle>/Contents/Info.plist` using the `plist` crate (`CFBundleShortVersionString` and `CFBundleVersion`). For VST3, optionally read `<bundle>/Contents/Resources/moduleinfo.json`.
- **Atomic installation:** Stage copied `.vst3` / `.component` into a temp folder in the same parent directory, remove the old bundle, then rename into place so a failed copy never leaves a half-written plugin.
- **Quarantine stripping:** After installing a downloaded or copied bundle, run `xattr -dr com.apple.quarantine <bundle_path>` (ignore if attribute absent).
- **AU cache refresh:** After any `.component` install/update/uninstall, run `killall AudioComponentRegistrar` so macOS re-indexes the new Audio Unit immediately without requiring a reboot.
- **Deep link registration:** Configure Tauri's `deep-link` plugin for `chainedup://` so `chainedup://activate?plugin=umbra` focuses the Hub and opens the activation modal pre-filled for that plugin.

---

## 7. Frontend UI & User Flows

### Layout (Modeled on `dame-master-hub`)
- **Left sidebar** (fixed, clean, minimal):
  - DAME / Chained Up Audio brand header (`dame-logo-white.svg` + wordmark)
  - Primary nav: **Plugins**, **Licenses**, **Suite & Presets**, **Diagnostics**
  - Footer: **Finish Switcher** (`Chrome` / `Frost` / `Lime` swatches) + subtle `Local Dev` mode badge
- **Main content area:** Generous whitespace, crisp hairline borders (`--edge`), tabular numerals (`font-variant-numeric: tabular-nums`), zero clutter.

### Plugin Card States
Each plugin in **PluginsView** clearly communicates both **entitlement** and **install state**:
1. **`Not Owned`** — Muted card with preview/description, **"Start Trial"** / **"Activate Key"** actions (no install button unless trial is active, or optional "Install Demo").
2. **`Trial (X days left)`** — Amber badge (`--warn`), Install/Update enabled + **"Activate License"** CTA.
3. **`Activated · Not Installed`** — Accent badge, format toggles (`VST3`, `AU`), **"Install"** button.
4. **`Installed · Up to Date`** — Green status dot (`--ok`), installed format pills + version, overflow menu (`Validate AU`, `Presets Folder`, `Reinstall`, `Uninstall`).
5. **`Update Available`** — Highlights `v0.1.0 → v0.2.0`, primary **"Update"** button.
6. **`Conflict Detected`** — Warning badge if a copy also exists in `/Library/Audio/Plug-Ins/`.

---

## 8. Small Supporting Changes in `chained-up-audio-plugins`

1. **Per-plugin versions in `CMakeLists.txt`:** Currently all plugins inherit `project(Umbra VERSION 0.1.0)`. Add explicit `VERSION` parameters to each `juce_add_plugin(...)` call (or load them from a shared CMake map / `catalog.json`) so `Info.plist` reflects independent plugin releases.
2. **`hub/catalog.json`:** Single source of truth for all plugins (including any newly added ones like `SEIZMIC`), mapping `id`, `productName`, `bundleId`, `auType`, `auSubType`, `manufacturer`, `version`, `category`, `tagline`, `iconPath`, `previewPath`, and `buildArtifactSubpath`.
3. **Optional `shared/ChainedUpLicense.h` (Phase 4):** Gated by `-DCHAINEDUP_ENABLE_LICENSING=OFF` by default so normal local DSP iteration is never slowed down.

---

## 9. Phased Execution Plan

| Phase | Deliverable | Verification Gate |
|---|---|---|
| **Phase 1: Foundation & UI** | Inspect `dame-master-hub` UI; scaffold Tauri 2 app in `hub/`; implement `catalog.json`, `scanner.rs`, `theme.rs`, and the 4-view Web UI with Chrome/Frost/Lime finish switching. | `cargo tauri dev` launches cleanly; all installed Chained Up VST3/AU plugins & versions appear accurately; switching finish updates `finish.txt` and live-updates an open plugin. |
| **Phase 2: Installer & Diagnostics** | Implement `installer.rs` (selective VST3/AU install, update, uninstall, atomic staging, `AudioComponentRegistrar` refresh) and `diagnostics.rs` (`auval` runner, `/Library` conflict check, Finder reveal). | Installing/uninstalling a single plugin updates `~/Library/Audio/Plug-Ins/` cleanly; `auval` pass/fail output renders in UI; Ableton/Logic detects newly installed plugins. |
| **Phase 3: Ed25519 Licensing & Dev Simulator** | Implement `license.rs` (machine ID, Ed25519 verification, `.cualic` read/write, serial redemption) + Local Dev Simulator UI + `chainedup://` deep link handler. | Can mint and activate a partial-suite license (e.g., 3 owned, 1 trial, rest locked); tampering with `license.cualic` fails signature check; UI reflects all states accurately. |
| **Phase 4: C++ Plugin Verifier (Opt-In)** | Add `shared/ChainedUpLicense.h` (Ed25519 verify against `license.cualic`) behind `-DCHAINEDUP_ENABLE_LICENSING=ON` and wire into one pilot plugin (`UMBRA`) first, then roll out to the rest. | Building `UMBRA` with licensing ON unlocks when `umbra` is in `license.cualic`, locks when removed/tampered, passes `auval`, and opens Hub via `chainedup://activate?plugin=umbra`. |
| **Phase 5: Public Release Readiness (Later)** | Swap local catalog/installer source for HTTPS + SHA-256 downloads; move Ed25519 private key to checkout/licensing backend; configure Apple Developer ID codesigning + notarization for Hub and plugins. | End-to-end download → verify → install → activate on a clean macOS machine with Gatekeeper enabled. |

---

## 10. Guardrails for the Implementing Agent

- **Inspect `dame-master-hub` first** to match its UI cleanliness, spacing, and visual hierarchy before building screens.
- **Keep `catalog.json` dynamic** — verify all plugins currently in `CMakeLists.txt` (including `seizmic` if present) rather than hardcoding a fixed list.
- **Never commit private signing keys** — any local dev Ed25519 private key must live outside the repo (e.g. `~/.config/chained-up-hub-dev/dev.key`) and be gitignored.
- **Never run heavy work or network I/O on the audio thread** in `ChainedUpLicense.h`.
- **Keep `CHAINEDUP_ENABLE_LICENSING` `OFF` by default** in `CMakeLists.txt` until the user explicitly opts in.
