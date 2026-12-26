#!/usr/bin/env bash
# Builds DNA Calc (BloodCell) for macOS Apple Silicon: "DNA Calc.app" + optional .dmg.
# Incorporates merged DnaCalc Mac PR #3 (`com.dnakode.dnacalc`, ad-hoc codesign, DNACALC_NO_DMG=1).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
cd "$root"
out=${1:-target/mac-packages}
mkdir -p "$out"
out=$(cd "$out" && pwd)
version=${BLOODCELL_VERSION:-0.1.0}

export MACOSX_DEPLOYMENT_TARGET=14.0
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
app="$stage/DNA Calc.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"

blood build apps/dna_calc_desktop/ --opt 3 -o "$app/Contents/MacOS/dna_calc_desktop"
strip -x "$app/Contents/MacOS/dna_calc_desktop" || true
sed "s/@VERSION@/$version/g" "$here/Info.plist" > "$app/Contents/Info.plist"
plutil -lint -s "$app/Contents/Info.plist"
cp LICENSE "$app/Contents/Resources/LICENSE.txt"

codesign --force --sign - "$app"
codesign --verify --strict "$app"
rm -rf "$out/DNA Calc.app"
cp -R "$app" "$out/DNA Calc.app"
echo "$out/DNA Calc.app"

if [ -z "${DNACALC_NO_DMG:-}" ]; then
  image="$out/DNA-Calc-BloodCell-$version-macos-arm64.dmg"
  folder="$stage/image"
  mkdir "$folder"
  cp -R "$app" "$folder/"
  ln -s /Applications "$folder/Applications"
  hdiutil create -quiet -volname "DNA Calc" -srcfolder "$folder" -format UDZO -ov "$image"
  (cd "$out" && shasum -a 256 "$(basename "$image")" | tee SHA256SUMS)
fi
