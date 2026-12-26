# BloodCell Presentation — Speaker Notes

## Slide 1 — Title: BloodCell — DNA Calc Re-Implemented in Blood
- Code name **BloodCell**, product name **DNA Calc**, MIT license in `DnaCalc/BloodCell`.
- Clean-sheet re-implementation of `DnaCalc` + `CalcVBA` + `CalcForms` in Blood `v0.0.23` (`CalcDb` excluded).
- Incorporates baseline review `2026-12-25` hardening (`C-01`–`C-35`, `PR-4A`) and merged Mac PRs `#1`–`#5`.

## Slide 2 — Goals & Honest Scope Trade-Offs
- Priority 1: bit-exact Excel triple-library core (`calc_value`, `calc_soft87`, `calc_func`, `calc_syntax`, `calc_fml`, `calc_engine`, `calc_ffi`).
- Priority 2: full vertical stack coverage (doc codecs, host/OM, VBA VM3+JIT+AOT, Forms, Add-ins, Skin, native GPU UI, TUI, CLI, WASM32).
- Honest gaps: 244 core Excel functions (not Rust's full catalog); JS add-ins honestly deferred (`NotModeled`) due to `blood-browser` DOM/web coupling; hardware x87/Excel/D3D12/Metal deferred to the 2-hour Windows/Mac validation pack.

## Slide 3 — Architecture & Blood-Native Idioms
- Zero `unsafe` across calculation, doc, host, VBA VM3, Forms, Skin, and UI logic; isolated minimal C11 shims only where ABI demands (`x87_hw.c`, `dna_handles.c`, `jit_mem.c`, `xll_shim.c`).
- Capability annotations (`caps: []`) enforced by `blood pkg lock` across 15 verified dependencies.
- One shared MS-CFB + MS-OVBA codec reused across `.xls`, `.xlsm`/`.xlsb`, `CalcVBA`, and `CalcForms`.

## Slide 4 — Oracle Accuracy Results
- Highlight the measured `verify_core` numbers for `GROUND_TRUTH(AMD)`, `ARM_BATCH(ext80)`, `INTEL_BATCH(AMD)`, and `INTEL_BATCH(Intel)`.
- Emphasize honest denominator reporting on `intel-batch/questions.tsv` (558 total rows: 222 with `excel_on_amd` hex, 336 empty; all 558 with `dna_calc_on_intel` hex).
- Explain the 3 `GAMMA` >1-ULP rows (Lanczos approximation vs Excel's polynomial).

## Slide 5 — Security & Soundness by Construction
- Show how `C-01`–`C-35` are eliminated structurally rather than patched ad-hoc: uniform `MacroSecurity`, stateless FFI wire snapshots, explicit cooperative parking (`YieldHostCall`/`YieldFormShow`, eliminating `corosensei` UB), owned W^X `mmap`/`mprotect`/`munmap` JIT arena (eliminating `Box::leak`), `u64` grid limits, `spinCount` & `<xdr:row>` caps, C-13 `InPlace` refusal, C-06 `0o700`/constant-time token.

## Slide 6 — CalcVBA VM3 + Blood-Native JIT + `pkg/binfmt` AOT
- Clean VM3-only IR with `Option Explicit` binder and structural verifier.
- Pure-Blood x86-64 (+ ARM64 encoder) JIT with strict no-fallback parity contract.
- Real ELF64, Mach-O 64, and PE32+ AOT object emission validated directly by Blood's `pkg/binfmt`.
- Walk through the measured VM3 vs JIT speedup on `SumTo(50000)`.

## Slide 7 — Native GPU Grid Scaling (`pkg/calc_ui`)
- Fenwick tree (BIT) over 1,048,576 rows & 16,384 columns: O(log N) prefix sum, resize, and binary-lifting pixel->cell hit-test (~20 ops for 1M rows!).
- Pre-allocated SoA viewport cache verified at **0 heap allocations** across 20 scrolled frames via `std.perf.heap_allocs()`.
- Sparse `64x16` dirty tile tracking.

## Slide 8 — BloodCell vs Rust: Measured Comparison
- Walk through exact measured LOC (**21,444** total BloodCell lines across `pkg/` + `apps/` vs **1,963,834** combined `.rs` lines across `DnaCalc` 1,322,509 + `CalcVBA` 595,823 + `CalcForms` 45,502 — **91.6×** smaller, noting BloodCell's narrower 244-function scope, deferred JS runtime, and lighter test suite), compile times, binary sizes (raw & stripped), WASM32 raw & gzip-9 sizes, and runtime benchmarks.

## Slide 9 — macOS PRs #1–#5 & Two-Hour Windows/Excel Validation Plan
- All 5 merged Mac PRs incorporated cleanly (`Cmd`/`Option`, File menu, Finder `openURLs`, multi-window offset & Quit, `/tmp`/`/var` canonicalization, `com.apple.quarantine`, `Info.plist` `com.dnakode.dnacalc`, `package.sh`).
- Next step: run `tools/windows-oracle/run-windows-validation.ps1` on Windows/Excel and `run-mac-validation.sh` on Apple Silicon.

## Slide 10 — Lessons Learned: Blood `v0.0.23` Strengths & Friction Points
- Strengths: fast opt-3 compiles (9–19s), built-in `caps`/`ffi` audit, `std.perf.heap_allocs()`, rich stdlib (`pkg/ui`, `pkg/tui`, `pkg/binfmt`, `pkg/regex`, `pkg/xml`, `pkg/zip`), overflow-trapping arithmetic catching real BIFF12 & Fenwick bugs instantly.
- Friction: strict borrow/clone annotations, non-capturing closure restriction, no `if let`, `extern` cdylib symbol visibility requiring wrapper exports, `c_sources` confined inside package dirs.
