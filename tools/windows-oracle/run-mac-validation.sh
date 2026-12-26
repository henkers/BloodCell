#!/usr/bin/env bash
# Turnkey macOS Apple Silicon (14+) validation script for BloodCell (Mac PRs #1-#5).
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
out=${1:-artifacts/mac-validation}
mkdir -p "$out"

echo "=== 1. Build DNA Calc.app (ad-hoc codesign) ==="
DNACALC_NO_DMG=1 ./deploy/mac/package.sh "$out"
codesign --verify --strict "$out/DNA Calc.app"
plutil -lint "$out/DNA Calc.app/Contents/Info.plist"

echo "=== 2. Core, Security (com.apple.quarantine & /tmp canonicalization), Skin & UI Tests ==="
blood test pkg/calc_security/
blood test pkg/calc_skin/
blood test pkg/calc_ui/
blood test pkg/calc_vba_jit/

echo "=== 3. Native CLI Benchmarks ==="
blood build apps/dnacalc/ --opt 3 -o "$out/dnacalc"
"$out/dnacalc" bench
"$out/dnacalc" serve-check
echo "macOS validation complete -> $out"
