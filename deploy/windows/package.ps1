# Packages DNA Calc (BloodCell) for Windows x64 (requires Blood v0.0.23 + MSVC/LLVM toolchain).
param([string]$OutDir = "target\windows-packages")
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
blood build apps/dnacalc/ --opt 3 -o "$OutDir\dnacalc.exe"
blood build apps/dna_onecalc/ --opt 3 -o "$OutDir\dna_onecalc.exe"
blood build apps/dna_calc_desktop/ --opt 3 -o "$OutDir\dna_calc_desktop.exe"
blood build pkg/calc_ffi/ --emit cdylib --opt 3 -o "$OutDir\dnacalc.dll"
Copy-Item pkg/calc_ffi/include\*.h $OutDir\
Copy-Item LICENSE "$OutDir\LICENSE.txt"
Write-Host "Packaged Windows artifacts -> $OutDir"
