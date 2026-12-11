#!/usr/bin/env bash
set -euo pipefail

# Package an unsigned macOS pre-release of Chained Up Audio Hub.app with all
# 12 universal (arm64 + x86_64) plug-in products embedded inside the app bundle.
# Plug-ins are never distributed separately — testers activate what they own
# and install directly from Chained Up Audio Hub.
#
# Usage:
#   ./tools/package-prerelease.sh [--skip-build] [--no-licensing] [--arch "arm64;x86_64"] [--version 3.0.0]

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SKIP_BUILD=0
ENABLE_LICENSING="ON"
OSX_ARCH="arm64;x86_64"
VERSION="3.0.0"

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
  Chronoz_All
  Vaultz_All
)

if [[ "$SKIP_BUILD" -eq 0 ]]; then
  echo "==> Building universal Release plug-ins ($OSX_ARCH, licensing=$ENABLE_LICENSING)..."
  CMAKE_EXTRA=(-DCHAINEDUP_ENABLE_LICENSING="$ENABLE_LICENSING")
  if [[ -d "$ROOT_DIR/build/juce-src-cache" ]]; then
    CMAKE_EXTRA+=("-DFETCHCONTENT_SOURCE_DIR_JUCE=$ROOT_DIR/build/juce-src-cache")
  fi
  cmake -S "$ROOT_DIR" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$OSX_ARCH" \
    -DCHAINEDUP_BUILD_TESTS=OFF \
    -DCHAINEDUP_INSTALL_PLUGINS=OFF \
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

HUB_VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$HUB_APP/Contents/Info.plist")"
if [[ "$HUB_VERSION" != "$VERSION" ]]; then
  echo "Error: Built Hub version $HUB_VERSION does not match package version $VERSION." >&2
  exit 1
fi

echo "==> Staging self-contained $PKG_NAME..."
rm -rf "$STAGE_DIR" "$ZIP_PATH"
mkdir -p "$STAGE_DIR"

STAGED_APP="$STAGE_DIR/Chained Up Audio Hub.app"
EMBEDDED_BUNDLES_DIR="$STAGED_APP/Contents/Resources/bundles"

ditto "$HUB_APP" "$STAGED_APP"
# code-issuing tools are Dame's alone; testers never get them
rm -f "$STAGED_APP/Contents/MacOS/mint_lifetime" "$STAGED_APP/Contents/MacOS/issue_friend_key"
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
  "$BUILD_DIR/Chronoz_artefacts/Release/VST3/CHRONOZ.vst3"
  "$BUILD_DIR/Vaultz_artefacts/Release/VST3/VAULTZ.vst3"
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
  "$BUILD_DIR/Chronoz_artefacts/Release/AU/CHRONOZ.component"
  "$BUILD_DIR/Vaultz_artefacts/Release/AU/VAULTZ.component"
)

for b in "${VST3_BUNDLES[@]}" "${AU_BUNDLES[@]}"; do
  if [[ ! -d "$b" ]]; then
    echo "Error: Missing built bundle: $b" >&2
    exit 1
  fi
  name="$(basename "$b")"
  # an interrupted build leaves a bundle shell with no binary; never ship that
  if [[ ! -s "$b/Contents/MacOS/${name%.*}" ]]; then
    echo "Error: Bundle has no binary: $b" >&2
    exit 1
  fi
  bundle_version="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$b/Contents/Info.plist")"
  if [[ "$bundle_version" != "$VERSION" ]]; then
    echo "Error: $name version $bundle_version does not match package version $VERSION." >&2
    exit 1
  fi
  ditto "$b" "$EMBEDDED_BUNDLES_DIR/$name"
  # JUCE writes moduleinfo.json after signing, breaking the VST3 seal; re-seal ad-hoc
  codesign --force --deep -s - "$EMBEDDED_BUNDLES_DIR/$name"
  codesign --verify --deep --strict "$EMBEDDED_BUNDLES_DIR/$name"
done

# Seal the Hub after copying in the plug-ins and removing developer tools.
codesign --force -s - "$STAGED_APP"
codesign --verify --deep --strict "$STAGED_APP"

cat > "$STAGE_DIR/README-TESTERS.txt" << EOF
Chained Up Audio Hub v${VERSION} for macOS: PRE-RELEASE TEST BUILD
====================================================================

PLEASE READ FIRST
-----------------
Download this build from the official Chained Up Audio GitHub release.

The app is not signed or notarized by Apple yet. macOS will warn that it
"cannot verify the developer". That is expected for a test build: step 2
below lets it open.

WHAT'S INSIDE
-------------
Chained Up Audio Hub, with all 12 plug-ins built in (VST3 + AU, Apple
Silicon and Intel). Nothing is installed until you choose it in the Hub.
Works in Ableton Live, FL Studio (VST3) and Logic Pro (AU).
The Hub app itself needs an Apple Silicon Mac (M1 or later).

INSTALL
-------
1. Drag "Chained Up Audio Hub.app" into your Applications folder.
2. Open Terminal and run this once, so macOS lets the unsigned app open:

     xattr -dr com.apple.quarantine "/Applications/Chained Up Audio Hub.app"

3. Open Chained Up Audio Hub.

GET YOUR FREE LIFETIME LICENSE
------------------------------
4. In the Hub, click "Activate Key" (top right), then the "Request Code"
   tab. Type your email and click "Request Lifetime Code". Your mail app
   opens with the request ready: just send it.
   No mail app (you use Gmail in a browser)? Click "Copy Request" and
   email it yourself to musicbydame.us@gmail.com.
5. Dame replies with a code that starts with CUAP-. It only works with the
   email you typed, so use that same email to activate.
6. Click "Activate Key" again, stay on the "Activate" tab, and enter your
   email and the code. Every plug-in unlocks.

INSTALL THE PLUG-INS
--------------------
7. Click Install on the plug-ins you want.
8. Rescan plug-ins: Ableton (Settings > Plug-Ins > Rescan), FL Studio
   (Options > Manage plugins > Find installed plugins), or restart Logic.
EOF

mkdir -p "$STAGE_DIR/Studio V5 4K"
cp "$ROOT_DIR"/docs/mockups/studio-v5/screenshots/4k/*.png "$STAGE_DIR/Studio V5 4K/"

echo "==> Creating archive $ZIP_PATH..."
ditto -c -k --sequesterRsrc --keepParent "$STAGE_DIR" "$ZIP_PATH"

echo ""
echo "Packaged unsigned pre-release (Hub app only, all plug-ins embedded):"
echo "  App: $STAGED_APP"
echo "  Zip: $ZIP_PATH"
ls -lh "$ZIP_PATH"
