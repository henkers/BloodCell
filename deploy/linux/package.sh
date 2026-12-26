#!/usr/bin/env bash
# Packages DNA Calc (BloodCell) binaries and shared C ABI library for Linux x86-64/ARM64.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
out=${1:-target/linux-packages}
mkdir -p "$out"
blood build apps/dnacalc/ --opt 3 -o "$out/dnacalc"
blood build apps/dna_onecalc/ --opt 3 -o "$out/dna_onecalc"
blood build apps/dna_calc_desktop/ --opt 3 -o "$out/dna_calc_desktop"
blood build pkg/calc_ffi/ --emit cdylib --opt 3 -o "$out/libdnacalc.so"
cp pkg/calc_ffi/include/*.h "$out/"
cp LICENSE "$out/LICENSE.txt"
echo "Packaged Linux artifacts -> $out"
