#!/bin/bash
# Builds a separately named personal preview from the two verified architecture install prefixes.
set -euo pipefail
if (($# != 3)); then
  echo "usage: $0 <arm64-prefix> <x86_64-prefix> <output-directory>" >&2
  exit 1
fi
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ARM="$(cd "$1" && pwd)"
INTEL="$(cd "$2" && pwd)"
mkdir -p "$3"
OUT="$(cd "$3" && pwd)"
APP="$OUT/STFC Personal Mod Preview.app"
for name in "STFC Personal Mod Preview.app" stfc-personal-macos-preview-universal.zip \
  stfc-personal-macos-preview-universal.dmg stfc-personal-browser-companion.zip SHA256SUMS.txt; do
  [[ ! -e "$OUT/$name" ]] || { echo "Refusing to overwrite $OUT/$name" >&2; exit 1; }
done
bash "$ROOT/scripts/assemble-mac-app.sh" "$APP" "$ARM" "$INTEL"
PLIST="$APP/Contents/Info.plist"
/usr/libexec/PlistBuddy -c 'Set :CFBundleName STFC Personal Mod Preview' "$PLIST"
/usr/libexec/PlistBuddy -c 'Set :CFBundleDisplayName STFC Personal Mod Preview' "$PLIST"
/usr/libexec/PlistBuddy -c 'Set :CFBundleIdentifier us.punkndrublic.stfcmod.preview' "$PLIST"
mkdir -p "$APP/Contents/Resources/Notices"
ditto "$ARM/notices" "$APP/Contents/Resources/Notices"
ditto "$INTEL/notices" "$APP/Contents/Resources/Notices"
codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"
for binary in MacOS/macOSLauncher stfc-community-mod-loader libstfc-community-mod.dylib; do
  archs="$(lipo -archs "$APP/Contents/$binary")"
  echo "$binary: $archs"
  [[ " $archs " == *" arm64 "* && " $archs " == *" x86_64 "* ]]
done
ditto -c -k --sequesterRsrc --keepParent "$APP" "$OUT/stfc-personal-macos-preview-universal.zip"
bash "$ROOT/scripts/create-mac-dmg.sh" "$APP" "$OUT/stfc-personal-macos-preview-universal.dmg"

TEMP="$(mktemp -d)"
trap 'rm -rf "$TEMP"' EXIT
mkdir -p "$TEMP/desktop" "$TEMP/assets" "$TEMP/scripts"
for name in server.mjs app.js readiness.mjs index.html style.css package.json; do
  cp "$ROOT/desktop/$name" "$TEMP/desktop/$name"
done
cp "$ROOT/assets/stfc-mod-logo.png" "$TEMP/assets/"
cp "$ROOT/scripts/start-desktop-companion.sh" "$TEMP/scripts/"
cp "$ROOT/docs/personal-macos.md" "$TEMP/README.md"
cp "$ROOT/LICENSE" "$TEMP/LICENSE.txt"
ditto -c -k "$TEMP" "$OUT/stfc-personal-browser-companion.zip"
cp "$ROOT/docs/personal-macos.md" "$OUT/README.md"
cp "$ROOT/docs/configuration/example_personal_macos.toml" "$OUT/community_patch_settings.example.toml"
git -C "$ROOT" rev-parse HEAD > "$OUT/SOURCE-COMMIT.txt"
(
  cd "$OUT"
  shasum -a 256 stfc-personal-macos-preview-universal.zip stfc-personal-macos-preview-universal.dmg \
    stfc-personal-browser-companion.zip README.md community_patch_settings.example.toml SOURCE-COMMIT.txt \
    > SHA256SUMS.txt
)
