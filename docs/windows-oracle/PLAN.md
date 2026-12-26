# Post-Port Windows, Excel & macOS Validation Plan (2-Hour Follow-Up Budget)

Because this initial BloodCell pass ran on headless Linux (without Windows, Excel, hardware x87 verification on Intel, GPU/Vulkan/D3D12, or macOS/Metal), this plan sequences the turnkey **2-hour post-port oracle & platform pass**.

## Time Allocation (Windows / Excel — 120 Minutes)

| Block | Minutes | Script / Step | What It Validates |
|---|---|---|---|
| **1. Build & ABI** | 20 min | `run-windows-validation.ps1 -Phase Build` | Build `dnacalc.exe`, `dna_onecalc.exe`, `dna_calc_desktop.exe`, `dnacalc.dll` (Blood `v0.0.23` + MSVC/LLVM), run `c_abi_smoke.exe` against `dnacalc.dll` |
| **2. Core & x87 Oracle** | 30 min | `-Phase Oracle` | Run `verify_core` vs `GROUND_TRUTH`, `ARM_BATCH`, `INTEL_BATCH` (Intel + AMD modes), plus live Excel COM comparison via own-process-only Excel instance (`calc_x87_hw` `fnclex` + `fptan` C2) |
| **3. CalcVBA & Forms** | 25 min | `-Phase VbaForms` | Run `dna-simple.xlsm`, `oxvba-controlflow.xlsm`, `oxvba-error-handling.xlsm`, `planner.xlsm`; verify W^X `VirtualAlloc`/`VirtualProtect` JIT execution on Windows x64 + `VirtualFree` leak check |
| **4. Security & XLL** | 20 min | `-Phase Security` | Verify `Zone.Identifier` (`ZoneId=3`) blocks macros (C-01/C-02), C-13 `InPlace` XLL refusal, C-15 `spinCount`, C-16 `<xdr:row>`, and `xloper12` C shim layout |
| **5. D3D12 UI & Bench** | 25 min | `-Phase UiBench` | Launch `dna_calc_desktop.exe` on D3D12/DirectWrite, verify 1M-row scroll latency & 0-alloc steady-state frames, collect Windows `dnacalc.exe bench` numbers vs Rust release |

## Clean-Room & Oracle Conduct Rules

- Drive **only** Excel processes spawned by the script (record PID; never kill pre-existing user Excel).
- **Never** modify Trust Center, macro security, or `HKLM` registry keys.
- Run Excel automation on a private desktop with UIA dialog dismissal and zero focus stealing.

## macOS Validation (`tools/windows-oracle/run-mac-validation.sh`)

Run on Apple Silicon macOS 14+:
1. `DNACALC_NO_DMG=1 deploy/mac/package.sh` -> builds `DNA Calc.app`, validates `Info.plist` (`com.dnakode.dnacalc`), verifies ad-hoc `codesign --verify --strict`.
2. Smoke-tests `Cmd+N`, `Cmd+Q`, Option character input (no key tips), Finder `open` on `.xlsx`, `com.apple.quarantine` MOTW blocking, and ARM64 AOT object emission via `pkg/binfmt`.
