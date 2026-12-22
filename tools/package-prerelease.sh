#!/usr/bin/env bash
set -euo pipefail

# Package an unsigned macOS pre-release of Chained Up Audio Hub.app with all
# the catalog's universal (arm64 + x86_64) plug-in products embedded inside the app bundle.
# Only needed when the Hub itself changes: tools/publish-plugin.sh updates a single plug-in.
#
# Usage:
#   ./tools/package-prerelease.sh [--skip-build] [--no-licensing] [--arch "arm64;x86_64"] [--version X.Y.Z]

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SKIP_BUILD=0
ENABLE_LICENSING="ON"
OSX_ARCH="arm64;x86_64"
VERSION=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --skip-build)   SKIP_BUILD=1; shift ;;
    --no-licensing) ENABLE_LICENSING="OFF"; shift ;;
    --licensing)    ENABLE_LICENSING="ON"; shift ;;
    --arch)         OSX_ARCH="$2"; shift 2 ;;
    --version)      VERSION="$2"; shift 2 ;;
    -h|--help)
      sed -n '3,10p' "$0"
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      exit 1
      ;;
  esac
done

if [[ -z "$VERSION" ]]; then
  pkg="$(cargo pkgid --locked --manifest-path "$ROOT_DIR/hub/src-tauri/Cargo.toml")"
  VERSION="${pkg##*@}"
fi

# Hubs only offer newer versions, so this one must be above every plug-in update already out.
PLUGIN_FEED="https://github.com/musicbydame/chained-up-audio-plugins/releases/download/plugins/plugins.json"
feed="$(curl -sSL -w '\n%{http_code}' "$PLUGIN_FEED")"
case "${feed##*$'\n'}" in
  404) ;;
  200) node -e '
    const key = v => v.split(".").reduce((n, p) => n * 1000 + +p, 0);
    const [version, feed] = process.argv.slice(1);
    for (const [id, p] of Object.entries(JSON.parse(feed)))
      if (key(p.version) >= key(version)) throw Error(`${id} ${p.version} is already out: raise the Hub version above it`);
    ' "$VERSION" "${feed%$'\n'*}" ;;
  *) echo "Error: Couldn't read the published plug-in versions." >&2; exit 1 ;;
esac

BUILD_DIR="$ROOT_DIR/build/release"
HUB_APP="$ROOT_DIR/hub/src-tauri/target/release/bundle/macos/Chained Up Audio Hub.app"
PKG_NAME="ChainedUpAudioHub-v${VERSION}-macOS-unsigned"
STAGE_DIR="$ROOT_DIR/dist/$PKG_NAME"
ZIP_PATH="$ROOT_DIR/dist/${PKG_NAME}.zip"

# Each catalog entry ships both formats; auCmakeTarget builds the AU separately.
products="$(node -e '
  const { plugins } = require(process.argv[1]);
  if (!plugins.length || new Set(plugins.map(p => p.productName)).size !== plugins.length)
    throw Error("Empty catalog or duplicate product name");
  for (const { cmakeTarget, auCmakeTarget = cmakeTarget, productName } of plugins)
    console.log(cmakeTarget, auCmakeTarget, productName);
' "$ROOT_DIR/hub/catalog.json")"
PLUGIN_COUNT="$(wc -l <<< "$products" | tr -d " ")"
PLUGIN_TARGETS=()
BUNDLES=()
while read -r target au name; do
  PLUGIN_TARGETS+=("${target}_All")
  if [[ "$au" != "$target" ]]; then PLUGIN_TARGETS+=("${au}_All"); fi
  BUNDLES+=("$BUILD_DIR/${target}_artefacts/Release/VST3/$name.vst3"
            "$BUILD_DIR/${au}_artefacts/Release/AU/$name.component")
done <<< "$products"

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

for b in "${BUNDLES[@]}"; do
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
Chained Up Audio Hub, with all ${PLUGIN_COUNT} plug-ins built in (VST3 + AU, Apple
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

# The Hub updates itself from latest.json and this archive, both attached to the GitHub release.
UPDATE_NAME="ChainedUpAudioHub-aarch64.app.tar.gz"
UPDATE_PATH="$ROOT_DIR/dist/$UPDATE_NAME"
UPDATER_KEY="$HOME/.config/chained-up-hub-dev/updater.key"
echo "==> Creating signed update $UPDATE_PATH..."
COPYFILE_DISABLE=1 tar -czf "$UPDATE_PATH" -C "$STAGE_DIR" "Chained Up Audio Hub.app"
(cd "$ROOT_DIR/hub" && npx tauri signer sign -f "$UPDATER_KEY" -p "" "$UPDATE_PATH" >/dev/null)
node -e '
  const [version, name, sig, out] = process.argv.slice(1);
  const fs = require("fs");
  const url = `https://github.com/musicbydame/chained-up-audio-plugins/releases/download/v${version}/${name}`;
  const signature = fs.readFileSync(sig, "utf8").trim();
  fs.writeFileSync(out, JSON.stringify({ version, platforms: { "darwin-aarch64": { signature, url } } }, null, 2) + "\n");
' "$VERSION" "$UPDATE_NAME" "$UPDATE_PATH.sig" "$ROOT_DIR/dist/latest.json"

echo "==> Creating archive $ZIP_PATH..."
ditto -c -k --sequesterRsrc --keepParent "$STAGE_DIR" "$ZIP_PATH"

echo ""
echo "Packaged unsigned pre-release (Hub app only, all plug-ins embedded):"
echo "  App: $STAGED_APP"
echo "  Zip: $ZIP_PATH"
echo "Publish (all three files, or Hubs can't update):"
echo "  gh release create v$VERSION '$ZIP_PATH' '$UPDATE_PATH' '$ROOT_DIR/dist/latest.json' --latest"
ls -lh "$ZIP_PATH"
