#!/usr/bin/env bash
set -euo pipefail

# Update one plug-in for everyone, without a new Hub build or ZIP.
#
# Usage:
#   ./tools/publish-plugin.sh <plug-in id, e.g. recoil> [--build-only]

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
REPO="musicbydame/chained-up-audio-plugins"
ID="${1:-}"
if [[ -z "$ID" || ( -n "${2:-}" && "$2" != "--build-only" ) ]]; then sed -n '4,7p' "$0"; exit 1; fi

read -r TARGET AU_TARGET NAME < <(node -e '
  const p = require(process.argv[1]).plugins.find(p => p.id === process.argv[2]);
  if (!p) throw Error(`No plug-in called ${process.argv[2]} in the catalog`);
  console.log(p.cmakeTarget, p.auCmakeTarget ?? p.cmakeTarget, p.productName);
' "$ROOT_DIR/hub/catalog.json" "$ID")

OUT="$ROOT_DIR/dist/plugins"
rm -rf "$OUT"
mkdir -p "$OUT/stage"
# Only a missing release means a first publish. Any other failure must stop, or the new list would drop the other plug-ins.
if tags="$(gh api --paginate "repos/$REPO/releases" --jq '.[].tag_name')" && grep -qx plugins <<< "$tags"; then
  FIRST=0
  gh release download plugins -R "$REPO" -p plugins.json -D "$OUT"
elif [[ -n "$tags" ]]; then
  FIRST=1
  echo '{}' > "$OUT/plugins.json"
else
  echo "Error: Couldn't list the GitHub releases." >&2
  exit 1
fi

# One patch above both the Hub's copy and the last published one.
HUB_VERSION="$(cargo pkgid --locked --manifest-path "$ROOT_DIR/hub/src-tauri/Cargo.toml")"
VERSION="$(node -e '
  const [list, id, hub] = process.argv.slice(1);
  const parse = v => v.split(".").map(Number);
  const [a, b] = [parse(hub), parse(require(list)[id]?.version ?? "0.0.0")];
  const i = a.findIndex((n, i) => n !== b[i]);
  const top = i < 0 || a[i] > b[i] ? a : b;
  console.log([top[0], top[1], top[2] + 1].join("."));
' "$OUT/plugins.json" "$ID" "${HUB_VERSION##*@}")"

BUILD_DIR="$ROOT_DIR/build/plugin-update"
CMAKE_EXTRA=()
if [[ -d "$ROOT_DIR/build/juce-src-cache" ]]; then
  CMAKE_EXTRA+=("-DFETCHCONTENT_SOURCE_DIR_JUCE=$ROOT_DIR/build/juce-src-cache")
fi
echo "==> Building $NAME $VERSION..."
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCHAINEDUP_PLUGIN_VERSION="$VERSION" \
  -DCHAINEDUP_ENABLE_LICENSING=ON \
  -DCHAINEDUP_BUILD_TESTS=OFF \
  -DCHAINEDUP_INSTALL_PLUGINS=OFF \
  ${CMAKE_EXTRA[@]+"${CMAKE_EXTRA[@]}"}
cmake --build "$BUILD_DIR" -j"$(sysctl -n hw.ncpu)" --target "${TARGET}_VST3" "${AU_TARGET}_AU"

for b in "${TARGET}_artefacts/Release/VST3/$NAME.vst3" "${AU_TARGET}_artefacts/Release/AU/$NAME.component"; do
  bundle="$OUT/stage/$(basename "$b")"
  ditto "$BUILD_DIR/$b" "$bundle"
  built="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$bundle/Contents/Info.plist")"
  if [[ "$built" != "$VERSION" || ! -s "$bundle/Contents/MacOS/$NAME" ]]; then
    echo "Error: $bundle isn't a complete $VERSION build." >&2
    exit 1
  fi
  # JUCE writes moduleinfo.json after signing, breaking the VST3 seal; re-seal ad-hoc
  codesign --force --deep -s - "$bundle"
  codesign --verify --deep --strict "$bundle"
done

ARCHIVE="$OUT/$ID-$VERSION.tar.gz"
COPYFILE_DISABLE=1 tar -czf "$ARCHIVE" -C "$OUT/stage" "$NAME.vst3" "$NAME.component"
(cd "$ROOT_DIR/hub" && npx tauri signer sign -f "$HOME/.config/chained-up-hub-dev/updater.key" -p "" "$ARCHIVE" >/dev/null)
node -e '
  const [list, id, version, sig] = process.argv.slice(1);
  const fs = require("fs");
  const all = JSON.parse(fs.readFileSync(list, "utf8"));
  all[id] = { version, signature: fs.readFileSync(sig, "utf8").trim() };
  fs.writeFileSync(list, JSON.stringify(all, null, 2) + "\n");
' "$OUT/plugins.json" "$ID" "$VERSION" "$ARCHIVE.sig"

if [[ "${2:-}" == "--build-only" ]]; then echo "Built, not published: $ARCHIVE"; exit 0; fi

if [[ "$FIRST" -eq 1 ]]; then
  # never "latest": that is where Hubs look for their own update
  gh release create plugins -R "$REPO" --prerelease --latest=false --title "Plug-in updates" \
    --notes "The Hub downloads these by itself. To install the plug-ins, get the Hub from the latest release."
fi
gh release upload plugins -R "$REPO" "$ARCHIVE" --clobber
gh release upload plugins -R "$REPO" "$OUT/plugins.json" --clobber # last: this is what Hubs read
echo "Published $NAME $VERSION. Hubs offer it the next time they open."
