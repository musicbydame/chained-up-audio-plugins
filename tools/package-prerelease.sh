#!/usr/bin/env bash
set -euo pipefail

# Package an unsigned macOS pre-release of Chained Up Audio Hub.app with all
# 10 universal (arm64 + x86_64) plug-in products embedded inside the app bundle.
# Plug-ins are never distributed separately — testers activate what they own
# and install directly from Chained Up Audio Hub.
#
# Usage:
#   ./tools/package-prerelease.sh [--skip-build] [--no-licensing] [--arch "arm64;x86_64"] [--version 2.0.0]

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SKIP_BUILD=0
ENABLE_LICENSING="ON"
OSX_ARCH="arm64;x86_64"
VERSION="2.0.0"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --skip-build)   SKIP_BUILD=1; shift ;;
    --no-licensing) ENABLE_LICENSING="OFF"; shift ;;
    --licensing)    ENABLE_LICENSING="ON"; shift ;;
    --arch)         OSX_ARCH="$2"; shift 2 ;;
    --version)      VERSION="$2"; shift 2 ;;
    -h|--help)
      sed -n '3,11p' "$0"
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      exit 1
      ;;
  esac
done

BUILD_DIR="$ROOT_DIR/build/release"
HUB_APP="$ROOT_DIR/hub/src-tauri/target/release/bundle/macos/Chained Up Audio Hub.app"
PKG_NAME="ChainedUpAudioHub-v${VERSION}-macOS-unsigned"
STAGE_DIR="$ROOT_DIR/dist/$PKG_NAME"
ZIP_PATH="$ROOT_DIR/dist/${PKG_NAME}.zip"

PLUGIN_TARGETS=(
  Umbra_All
  Tranzit_All
  Fuzion_All
  Eclipze_All
  Quazar_All
  Implozion_All
  Pryzm_All
  Starburzt_All
  Seizmic_All
  SeizmicFxVst3_All
  SeizmicFxAu_All
)

if [[ "$SKIP_BUILD" -eq 0 ]]; then
  echo "==> Building universal Release plug-ins ($OSX_ARCH, licensing=$ENABLE_LICENSING)..."
  CMAKE_EXTRA=()
  if [[ -d "$ROOT_DIR/build/juce-src-cache" ]]; then
    CMAKE_EXTRA+=("-DFETCHCONTENT_SOURCE_DIR_JUCE=$ROOT_DIR/build/juce-src-cache")
  fi
  cmake -S "$ROOT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$OSX_ARCH" \
    -DCHAINEDUP_BUILD_TESTS=OFF \
    -DCHAINEDUP_INSTALL_PLUGINS=OFF \
    -DCHAINEDUP_ENABLE_LICENSING="$ENABLE_LICENSING" \
    "${CMAKE_EXTRA[@]}"
  cmake --build "$BUILD_DIR" -j"$(sysctl -n hw.ncpu)" --target "${PLUGIN_TARGETS[@]}"

  echo "==> Building Chained Up Audio Hub.app (release, no local-dev)..."
  (cd "$ROOT_DIR/hub" && npx tauri build -- --no-default-features)
fi

if [[ ! -d "$HUB_APP" ]]; then
  echo "Error: Hub app not found at: $HUB_APP" >&2
  echo "Run without --skip-build or build Hub first: (cd hub && npx tauri build -- --no-default-features)" >&2
  exit 1
fi

echo "==> Staging self-contained $PKG_NAME..."
rm -rf "$STAGE_DIR" "$ZIP_PATH"
mkdir -p "$STAGE_DIR"

STAGED_APP="$STAGE_DIR/Chained Up Audio Hub.app"
EMBEDDED_BUNDLES_DIR="$STAGED_APP/Contents/Resources/bundles"

ditto "$HUB_APP" "$STAGED_APP"
mkdir -p "$EMBEDDED_BUNDLES_DIR"

VST3_BUNDLES=(
  "$BUILD_DIR/Umbra_artefacts/Release/VST3/UMBRA.vst3"
  "$BUILD_DIR/Tranzit_artefacts/Release/VST3/TRANZIT.vst3"
  "$BUILD_DIR/Fuzion_artefacts/Release/VST3/FUZION.vst3"
  "$BUILD_DIR/Eclipze_artefacts/Release/VST3/ECLIPZE.vst3"
  "$BUILD_DIR/Quazar_artefacts/Release/VST3/QUAZAR.vst3"
  "$BUILD_DIR/Implozion_artefacts/Release/VST3/IMPLOZION.vst3"
  "$BUILD_DIR/Pryzm_artefacts/Release/VST3/PRYZM.vst3"
  "$BUILD_DIR/Starburzt_artefacts/Release/VST3/STARBURZT.vst3"
  "$BUILD_DIR/Seizmic_artefacts/Release/VST3/SEIZMIC.vst3"
  "$BUILD_DIR/SeizmicFxVst3_artefacts/Release/VST3/SEIZMIC FX.vst3"
)

AU_BUNDLES=(
  "$BUILD_DIR/Umbra_artefacts/Release/AU/UMBRA.component"
  "$BUILD_DIR/Tranzit_artefacts/Release/AU/TRANZIT.component"
  "$BUILD_DIR/Fuzion_artefacts/Release/AU/FUZION.component"
  "$BUILD_DIR/Eclipze_artefacts/Release/AU/ECLIPZE.component"
  "$BUILD_DIR/Quazar_artefacts/Release/AU/QUAZAR.component"
  "$BUILD_DIR/Implozion_artefacts/Release/AU/IMPLOZION.component"
  "$BUILD_DIR/Pryzm_artefacts/Release/AU/PRYZM.component"
  "$BUILD_DIR/Starburzt_artefacts/Release/AU/STARBURZT.component"
  "$BUILD_DIR/Seizmic_artefacts/Release/AU/SEIZMIC.component"
  "$BUILD_DIR/SeizmicFxAu_artefacts/Release/AU/SEIZMIC FX.component"
)

for b in "${VST3_BUNDLES[@]}" "${AU_BUNDLES[@]}"; do
  if [[ ! -d "$b" ]]; then
    echo "Error: Missing built bundle: $b" >&2
    exit 1
  fi
  ditto "$b" "$EMBEDDED_BUNDLES_DIR/$(basename "$b")"
done

cat > "$STAGE_DIR/README-TESTERS.txt" << EOF
Chained Up Audio Hub — v${VERSION} (Unsigned Pre-Release for macOS)
===================================================================

All 10 Chained Up Audio plug-ins (VST3 + AU, Universal Apple Silicon + Intel)
are built into Chained Up Audio Hub.app — there are no separate plug-in downloads.

HOW TO INSTALL & ACTIVATE
-------------------------
1. Drag "Chained Up Audio Hub.app" into your Applications folder.
2. Because this pre-release is unsigned and not notarized yet, clear macOS's
   quarantine flag once in Terminal:

     xattr -dr com.apple.quarantine "/Applications/Chained Up Audio Hub.app"

3. Open "Chained Up Audio Hub.app".
4. Activate the plug-ins you own (enter your email + friend/license code, or
   start a 14-day trial), then click Install on any activated plug-in to
   install its VST3 and/or AU bundle.
5. Rescan plug-ins in Ableton Live (Settings -> Plug-Ins -> Rescan) or
   restart Logic Pro.
EOF

echo "==> Creating archive $ZIP_PATH..."
ditto -c -k --sequesterRsrc --keepParent "$STAGE_DIR" "$ZIP_PATH"

echo ""
echo "Packaged unsigned pre-release (Hub app only, all plug-ins embedded):"
echo "  App: $STAGED_APP"
echo "  Zip: $ZIP_PATH"
ls -lh "$ZIP_PATH"
