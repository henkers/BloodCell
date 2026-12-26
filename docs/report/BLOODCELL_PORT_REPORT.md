# BloodCell Port & Comparison Report

**Clean-sheet re-implementation of DNA Calc in [Blood](https://blood-lang.org) `v0.0.23` vs. Rust (`DnaCalc` + `CalcVBA` + `CalcForms`)**

| Field | Value |
|---|---|
| Product name | **DNA Calc** |
| Port code name | **BloodCell** |
| Repository | `DnaCalc/BloodCell` (public, MIT license) |
| Compiler / Toolchain | Blood `v0.0.23` (15 locked packages from `anomalyco/blood` commit `f3fc22cb`) |
| Excluded scope | `CalcDb` (per owner directive; optional COM test target only) |
| Review authority | `DnaCalc/docs/reviews/2026-12-25-baseline-review/pass4-executive-synthesis.md` (`C-01`–`C-35`, `PR-4A`/`4B`/`5A`) |
| macOS authority | Merged Mac PRs `#1`–`#5` in `DnaCalc/DnaCalc` `origin/master` (`250d7156`) |
| Rust build baseline measured | Local `DnaCalc` `HEAD` `e5a0efa2` (59 commits behind `origin/master` `250d7156`) |
| Host environment | Headless Linux x86-64 (no Windows, Excel, GPU/Vulkan/D3D12, or macOS/Metal) |

---

## 1. Executive Summary

BloodCell re-implements the full vertical stack of the DNA Calc ecosystem — bit-exact x87 calculation core, formula language and DAG engine, Layer 1+2+3 C ABI, WASM32 bundles, macro security, OOXML/BIFF/CFB/OVBA document codecs, multi-workbook host and Excel Object Model, `CalcVBA` (parser, VM3, Blood-native x86-64/ARM64 JIT, and `pkg/binfmt` AOT emission), `CalcForms`, add-ins (XLL C shim + surrogate RPC), Skin-IR, native GPU UI (`pkg/ui` with Fenwick tree and zero-alloc SoA viewport), TUI, CLI, Level-0 Formula Explorer (`dna_onecalc`), desktop app, web WASM app, and Mac/Linux/Windows packaging — in **21,444 total lines** across **27 packages/apps** and **126 source files**.

Key measured outcomes:
- **Exactness first:** **252 / 252 exact** on `x87_excel_ground_truth.tsv` (AMD), **224 / 224 exact** on `arm-batch/questions.tsv` (`ext80`), and **203 exact / 1 1-ULP / 3 >1-ULP / 10 `NotModeled` / 5 non-numeric** across the **222** populated `excel_on_amd` rows of `intel-batch/questions.tsv` (`558` total rows).
- **Footprint:** **91.6× fewer source lines** than the combined Rust `.rs` repos (`1,963,834` lines excl. `CalcDb`), **74.1× smaller stripped CLI binary** (`1.75 MB` vs `130.0 MB`), and **9.6× smaller stripped C ABI `.so`** (`1.81 MB` unified L1+L2+L3 vs `17.35 MB` combined Rust L1+L2).
- **Speed:** **3.3× faster cold CLI `recalc features.xlsx`** (median `10 ms` vs `33 ms`), **55.94× CalcVBA JIT speedup** over VM3 on `SumTo(50000)` (`0.360 ms` vs `20.13 ms`), **129.4 ns/hit** on a **1,048,576-row Fenwick axis**, and **0 heap allocations** across 20 steady-state viewport scroll frames.
- **Verification:** **50 / 50 Blood tests passed** (`0` failed, `46.09 s` wall), full **L1+L2+L3 C ABI smoke suite passed** (`clang -O2 -Wall`), and **all 4 apps + both WASM32 bundles** compile cleanly at `--opt 3` in `9–20 s` each.

Every comparison below states the scope and fairness caveats explicitly (244 core functions vs Rust's 532-function sweep table, deferred JS add-in runtime, lighter test suite, and pending Windows/Excel/macOS validation).

---

## 2. Architecture & Package Inventory

BloodCell keeps calculation, document codecs, host/OM, VBA VM3, Forms, Skin, and UI in capability-annotated Blood (`caps: []` for pure libraries), isolating unsafe ABI contact into **4 minimal C11 shims** (`x87_hw.c`, `dna_handles.c`, `jit_mem.c`, `xll_shim.c`). A single MS-CFB + MS-OVBA codec (`pkg/calc_doc`) is shared across `.xls` (BIFF8), `.xlsm`/`.xlsb` `vbaProject.bin`, `calc_vba_syntax`, and `calc_forms`. `apps/dna_onecalc` enforces DNA Calc's Level-0 dependency ceiling with **no dependency on `calc_engine` or `calc_host`**.

| Layer | Package / App | Lines | Role |
|---|---|---:|---|
| Core | `pkg/calc_value` | 950 | `CellValue`, 14 `ExcelError` codes, `GridArea` (`u64` cell counts, C-20), 1900/1904 dates |
| Core | `pkg/calc_soft87` | 2,011 | Pure-Blood 80-bit x87 emulator (`ext80`, `FPREM1`, `excel_sin/cos/tan/acoth`, AMD & Intel) |
| Core | `pkg/calc_x87_hw` | 337 | Isolated C shim (`fnclex` before `fldcw` + `fptan` C2 guard, PR-4A) |
| Core | `pkg/calc_syntax` | 1,022 | Formula lexer & depth-bounded parser (`MAX_FUNCTION_NESTING = 64` incl. chained `InvokeExpr`) |
| Core | `pkg/calc_func` | 3,398 | **244 Excel worksheet functions** (`pkg/regex` PCRE2, XXE-safe `pkg/xml`, x87-exact `SUMPRODUCT`) |
| Core | `pkg/calc_fml` | 1,550 | Sparse evaluator (`LET`/`LAMBDA`/`MAP`/`REDUCE`/`SCAN`/lazy `IF`), Explorer APIs, C-18 guard |
| Core | `pkg/calc_engine` | 747 | Kahn wave DAG recalc, dynamic spills (`#SPILL!`, `A1#`), PR-4A `cell_converged`, `par_map` |
| Core ABI | `pkg/calc_ffi` | 2,538 | Unified **Layer 1 + Layer 2 + Layer 3** C ABI (`dnacalc{,_functions,_formulas}.h`) + `dna_handles.c` |
| Core WASM | `pkg/calc_wasm` | 33 | Core WASM32 cdylib (`caps: []`) |
| Docs/Host | `pkg/calc_security` | 279 | Uniform `MacroSecurity` (C-01/C-02), `Zone.Identifier` + `com.apple.quarantine`, URL allowlist |
| Docs/Host | `pkg/calc_doc` | 1,956 | XLSX/XLSM, XLSB (BIFF12), XLS (BIFF8), RFC 4180 CSV/TSV + shared MS-CFB & MS-OVBA codec |
| Docs/Host | `pkg/calc_host` | 1,109 | `HostSession`, provenance/`why`, undo/redo, Excel Object Model arena, SVG 1.1 & PDF 1.4 export |
| VBA/Forms | `pkg/calc_vba_syntax` | 1,040 | Depth-bounded VBA lexer/parser + `vbaProject.bin` extractor |
| VBA/Forms | `pkg/calc_vba_ir` | 565 | `Option Explicit` binder, VM3 bytecode IR, structural `verify_proc` |
| VBA/Forms | `pkg/calc_vba_vm` | 987 | `Variant`, stdlib + `pkg/regex`, sandboxed `VbaHal`, cooperative parking (eliminates C-27 fiber UB) |
| VBA/Forms | `pkg/calc_vba_jit` | 743 | Blood-native x86-64 (+ ARM64 encoder) JIT, W^X `mmap`/`mprotect`/`munmap` (C-35), `pkg/binfmt` AOT |
| VBA/Forms | `pkg/calc_vba_com` | 200 | Lock-free `IDispatch` (C-28), DAP/LSP framing with `0o700`/constant-time bearer token (C-06) |
| VBA/Forms | `pkg/calc_forms` | 364 | Cycle/depth-safe `FormScene`, 32-bit PNG IHDR bounds, OFORMS codec, safe VBA event codegen |
| Ext/UI | `pkg/calc_addins` | 315 | Variadic `Excel12`/`XLOPER12` C shim + `dlopen`/`dyld`/Win32 loader, C-13 refusal, C-03 RPC, JS seam |
| Ext/UI | `pkg/calc_skin` | 246 | Skin-IR contract, 7 views, Formula Microscope IR, Mac PR `#2` shortcuts/menus/offsets |
| Ext/UI | `pkg/calc_ui` | 465 | Native GPU UI (`pkg/ui`), 1,048,576-row Fenwick axis, 0-alloc SoA viewport, `64x16` dirty tiles |
| Ext/UI | `pkg/calc_tui` | 59 | Whole-cell integer TUI (`pkg/tui`) with ANSI escape sanitization |
| Apps | `apps/dnacalc` | 191 | CLI (`eval`, `inspect`, `recalc`, `export`, `vba`, `bench`, `mcp`, `serve-check`) |
| Apps | `apps/verify_core` | 211 | Excel bit-exactness oracle harness (accepts optional `DnaCalc` repo path argument) |
| Apps | `apps/dna_calc_web` | 64 | Full WASM32 workbook + skin-IR bundle |
| Apps | `apps/dna_onecalc` | 34 | Level-0 Formula Explorer (no `calc_engine`/`calc_host` dep) |
| Apps | `apps/dna_calc_desktop` | 30 | Native GPU desktop entry (`ui.run`) |
| **Total** | **27 packages/apps (126 files)** | **21,444** | **`18,477` prod `.blood` + `957` `*_tests.blood` + `2,010` `.c`/`.h`** |

**Locked external dependencies (`package.lock`, 15 packages at `anomalyco/blood` `v0.0.23`):** `abi`, `ansi`, `binfmt`, `fuzzy`, `regex`, `terminal`, `tui`, `ui`, `ui.authority`, `ui.doc`, `ui.handoff`, `ui.render_plan`, `ui.tokens`, `xml`, `zip`.

**On-disk footprint:** `pkg/` = `1.2M`, `apps/` = `72K`, `.git/` = `1.6M`.

---

## 3. BloodCell vs. Rust: Measured Comparison

### 3.1 Codebase Size (Lines of Code)

All line counts were measured with `find ... -print0 | xargs -0 cat | wc -l` (avoiding `xargs wc -l | tail -n 1` batch-splitting truncation).

| Codebase | Scope | Lines | Ratio vs. BloodCell |
|---|---|---:|---:|
| **BloodCell** (`pkg/` + `apps/`) | 27 packages/apps, 126 files (`.blood` + `.c` + `.h`) | **21,444** | **1.0×** |
| — production `.blood` | excl. `*_tests.blood` and C/H shims | 18,477 | — |
| — test `.blood` | `*_tests.blood` | 957 | — |
| — C/H shims & smoke test | `x87_hw.c`, `dna_handles.c`, `jit_mem.c`, `xll_shim.c`, headers, `c_abi_smoke.c` | 2,010 | — |
| Rust `DnaCalc` | `crates` 912,099 · `apps` 235,555 · `tools` 156,064 · `platform` 17,993 · `deploy` 429 · `docs` 369 | 1,322,509 | **61.7×** |
| — `DnaCalc` excl. `*/tests/*` | `crates`+`apps`+`platform`+`tools` (inline `#[cfg(test)]` still included) | 960,597 | 44.8× |
| Rust `CalcVBA` | `crates` 579,201 · `tools` 16,622 | 595,823 | 27.8× |
| Rust `CalcForms` | `crates` 43,898 · `experiments` 865 · `docs` 739 | 45,502 | 2.1× |
| **Combined Rust (excl. `CalcDb`)** | `DnaCalc` + `CalcVBA` + `CalcForms` (`.rs` only) | **1,963,834** | **91.6×** |

*Fairness note:* The 91.6× reduction reflects a clean-sheet port without historical layers, **and** real scope differences: BloodCell ships 244 core Excel functions (vs. 532 entries in `DnaCalc/crates/calc-func/function-sweep.tsv`), a 50-test suite (vs. Rust's exhaustive corpus and browser test harnesses), no WebView2/Leptos UI layer, and a deferred JavaScript add-in runtime.

### 3.2 Native Binary & WASM32 Sizes (`--opt 3` / `--release`, Linux x86-64)

Rust binaries were measured on local `DnaCalc` `HEAD` (`e5a0efa2`, 59 commits behind `origin/master` `250d7156`). Stripped Rust measurements were taken on temporary copies in `/tmp` without modifying `target/release/`.

| Artifact | BloodCell Raw | BloodCell Stripped | Rust Raw | Rust Stripped | Ratio (Stripped) |
|---|---:|---:|---:|---:|---:|
| CLI `dnacalc` | 1,754,424 B (1.75 MB) | **1,754,416 B (1.75 MB)** | 155,438,640 B (155.4 MB) | **130,044,608 B (130.0 MB)** | **74.1× smaller** |
| C ABI shared lib(s) | 1,809,720 B (1.81 MB) *(L1+L2+L3)* | **1,809,720 B (1.81 MB)** | 22,126,216 B (22.13 MB) *(L1+L2)* | **17,353,168 B (17.35 MB)** | **9.6× smaller** *(incl. L3)* |
| — Rust L1 `libdnacalc_functions.so` | — | — | 7,992,416 B (7.99 MB) | 6,477,512 B (6.48 MB) | — |
| — Rust L2 `libdnacalc_formulas.so` | — | — | 14,133,800 B (14.13 MB) | 10,875,656 B (10.88 MB) | — |
| `dna_onecalc` (Level-0) | 1,060,224 B (1.06 MB) | 1,060,224 B (1.06 MB) | not built *(Leptos WASM crate)* | — | — |
| `dna_calc_desktop` | 1,044,952 B (1.04 MB) | 1,044,944 B (1.04 MB) | — | — | — |
| `verify_core` | 1,085,288 B (1.09 MB) | — | — | — | — |
| `bloodcell_core.wasm` | 955,111 B (955 KB) | **350,040 B (350 KB) gzip-9** | — | — | — |
| `dna_calc_web.wasm` | 1,095,223 B (1.10 MB) | **382,107 B (382 KB) gzip-9** | — | — | — |

### 3.3 Build & Test Times (`--opt 3`, Blood `v0.0.23`)

| Target | Wall Time | Result |
|---|---:|---|
| `pkg/calc_ffi` (`--emit cdylib --opt 3`) | **9.19 s** (9,193 ms) | `ok: libcalc_ffi_opt3.so` |
| `apps/dnacalc` (`--opt 3`) | **13.14 s** (13,136 ms) | `ok: dnacalc-blood` |
| `apps/dna_calc_desktop` (`--opt 3`) | **18.22 s** (18,222 ms) | `ok: dna_calc_desktop-blood` |
| `apps/dna_onecalc` (`--opt 3`) | **18.99 s** (18,986 ms) | `ok: dna_onecalc-blood` |
| `apps/dna_calc_web` (`wasm32 --opt 3`) | **19.85 s** (19,845 ms) | `ok: dna_calc_web.wasm` |
| Full 20-package `blood test` sweep | **46.09 s** (46,085 ms) | `picked=50 executed=20 passed=50 failed=0 skipped=0 refused=0 cached=30` |
| C ABI smoke test (`c_abi_smoke`, `clang -O2 -Wall`) | — | `dna_functions count: 244`, `ALL L1+L2+L3 PASSED` |

*(For reference, a parallel `CARGO_BUILD_JOBS=2` release build of Rust `dnacalc` + L1/L2 `.so` + `dna-onecalc` was still compiling `dna-onecalc` after >6 minutes and was canceled once the three native artifacts were already built and measured.)*

### 3.4 Runtime Benchmarks

| Benchmark | BloodCell | Rust (`dnacalc` `e5a0efa2`) | Notes |
|---|---:|---:|---|
| Cold CLI `recalc features.xlsx` (3 runs, 20 formulas / 3 sheets) | **10 / 10 / 7 ms** (median **10 ms**) | **33 / 46 / 23 ms** (median **33 ms**) | **3.3× faster**; Rust also loads fuller OOXML styles/metadata |
| Cold CLI `eval "=SUM(1,2,3,4,5)"` | **5 ms** | — | Process startup + parse + eval + stdout |
| Cold CLI `inspect features.xlsx` | **8 ms** | — | 3 sheets, 45 cells, 1 merged range |
| `verify_core` (all 3 Excel oracle sets) | **10 ms** | — | 252 ground truth + 224 ARM + 444 Intel evals + parsing |
| `dag_10k_cells` (2,000-row chain + 4 fan-out cols) | build **51.40 ms**, recalc **15.02 ms** | — | `E2000 = 4005.0` |
| CalcVBA `SumTo(50000)` VM3 | **20.13 ms** (`ans=1250025000`) | — | Pure-Blood cooperative VM3 |
| CalcVBA `SumTo(50000)` Blood-native x86-64 JIT | **0.360 ms** (`ans=1250025000`) | — | **55.94× speedup** (averaged over 1,000 calls, W^X arena) |
| `fenwick_1m_100k_hits` (1,048,576-row BIT) | **12.94 ms** (**129.4 ns/hit**) | — | 100,000 binary-lifting pixel→row lookups |
| Steady-state SoA viewport scroll (20 frames) | **0 heap allocations** | — | Verified via `std.perf.heap_allocs()` |

### 3.5 CLI & Smoke Verification Checks
- `dnacalc eval "=SUM(1,2,3,4,5)"` → `CellValue.Number { v: 15.0 }` (`=6*7` → `CellValue.Number { v: 42.0 }`)
- `dnacalc inspect features.xlsx` → `format=xlsx sheets=3 has_vba=false encrypted=false` (`Data`: 32 cells / 1 merged; `Other Sheet`: 1 cell; `Tbl`: 12 cells)
- `dnacalc serve-check` → `bind=127.0.0.1-only dir_0700=true url_allowlist=true xll_inplace_blocked=true`
- `dnacalc vba dna-simple.xlsm` → 3 modules extracted & parsed (`ThisWorkbook` 305 B, `Sheet1` 299 B, `DnaSimple` 6,837 B)
- `dna_onecalc` → `=IF(10>5, 6*7, 1/0)` → `42.0` (`steps: 8 tokens: 17 completions(=XLO): 1`)

---

## 4. Excel Bit-Exactness Oracle Results

Run via `apps/verify_core` (`--opt 3`, accepting the `DnaCalc` repo path as CLI arg 0):

| Oracle Dataset | Mode | Denominator | Exact (0 ULP) | 1 ULP | >1 ULP | `NotModeled` | Non-numeric (`err`) |
|---|---|---:|---:|---:|---:|---:|---:|
| `x87_excel_ground_truth.tsv` (`EXP`, `LN`) | AMD | 252 | **252 (100%)** | 0 | 0 | 0 | 0 |
| `arm-batch/questions.tsv` | `ext80` (AMD) | 224 | **224 (100%)** | 0 | 0 | 0 | 0 |
| `intel-batch/questions.tsv` vs `excel_on_amd` | AMD | **222*** | **203** | 1 | 3 | 10 | 5 |
| `intel-batch/questions.tsv` vs `dna_calc_on_intel` | Intel | **222*** | **182** | 22 | 3 | — | — |

*\*Honest denominator:* `tools/intel-batch/questions.tsv` contains **558 data rows**: **222** have a populated `excel_on_amd` hex value (`TAN` 91, `COS` 34, `LN` 28, `ATAN` 23, `ACOTH` 16, `SIN` 5, `EXP` 4, `GAMMA` 3, `BETA.DIST` 3, etc.) and **336** have an empty `excel_on_amd` column; all **558** rows have `dna_calc_on_intel` populated. In AMD mode, `203 + 1 + 3 + 10 + 5 = 222` accounts for every populated row.

**Known >1-ULP misses (all 3 are `GAMMA`):**
- `id=89 fn=GAMMA`: got `0x5e4cb7e926a18386`, exp `0x5e4cb7e926a18565` (`479` ULP)
- `id=90 fn=GAMMA`: got `0xb5539a4b007d048a`, exp `0xb5539a4b007d0460` (`42` ULP)
- `id=91 fn=GAMMA`: got `0x215bd4606164e111`, exp `0x215bd4606164e00f` (`258` ULP)

Cause: BloodCell uses a Lanczos approximation rather than Excel's polynomial approximation for `GAMMA`.

---

## 5. Review Hardening, Mac PRs & Deviations

Full tables live in:
- [`docs/deviations/REVIEW_AND_MAC_DEVIATIONS.md`](../deviations/REVIEW_AND_MAC_DEVIATIONS.md) — maps all `C-01`–`C-35` baseline review findings, `PR-4A`/`4B`/`5A` fixes, and merged Mac PRs `#1`–`#5` (`70a61a8d`, `3d0c8611`, `b3dd94bc`, `5dca69e1`, `d20900c9`).
- [`docs/RUST_SYNC_WORKLIST.md`](../RUST_SYNC_WORKLIST.md) — prioritized P0/P1/P2 follow-up list for `DnaCalc`, `CalcVBA`, and `CalcForms` (no pushes were made to the Rust repos, per owner directive).

Highlights eliminated structurally rather than patched ad-hoc:
- **Zero `corosensei` fiber UB (C-27):** explicit cooperative parking (`YieldHostCall` / `YieldFormShow`).
- **Zero JIT page leak (C-35):** owned W^X arena (`mmap` RW → `memcpy` → `mprotect` RX → `munmap` on `free()`).
- **Zero FFI struct-cast / unwinding UB (C-08/C-09/C-10):** tagged wire snapshots, `Option<Ptr<u8>>` NULL checks, `owner_thread` check (`DNA_WRONG_THREAD`), `u64` cell-count bounds.
- **No WebView2 origin surface (C-04):** native GPU UI (`pkg/ui`) above `calc_skin`.
- **Uniform macro security (C-01/C-02/C-07) & C-13 `InPlace` XLL refusal & C-06 `0o700`/constant-time debug token.**
- **macOS PRs `#1`–`#5`:** `dlopen`/`RTLD_LOCAL`, `/tmp`/`/var` canonical paths, `com.apple.quarantine`, `Cmd`/`Option` shortcuts, File menu, multi-window offsets & `QuitAll`, `deploy/mac/Info.plist` (`com.dnakode.dnacalc`, macOS 14.0+, UTIs) and `deploy/mac/package.sh` (ad-hoc `codesign`, `DNACALC_NO_DMG=1`).

---

## 6. Honest Gaps & Remaining Work

1. **Function catalog breadth:** 244 core Excel functions implemented vs. 532 entries in `DnaCalc/crates/calc-func/function-sweep.tsv`. Unported functions return typed `NotModeled` rather than silent errors.
2. **3 `GAMMA` >1-ULP rows** (42–479 ULP) plus **5 non-numeric `err` rows** and **10 `NotModeled` rows** in `intel-batch`'s 222 populated rows.
3. **JS / Office.js add-ins deferred:** `context-dot-dev/blood-browser`'s `pkg/engine/js/` is coupled to `web.*`/`dom.*`/`css.*`/`html.*`/`net.*`/`unorm.*` across ~20 files; `pkg/calc_addins/js_addin.blood` provides an honest `NotModeled` seam with URL allowlisting.
4. **Hardware / OS validation pending:** No Windows, Excel, Intel hardware x87, D3D12/Vulkan/Metal GPU, or macOS 14+ host was available during this Linux pass. The turnkey 2-hour follow-up plan and scripts are ready in [`docs/windows-oracle/PLAN.md`](../windows-oracle/PLAN.md), [`tools/windows-oracle/run-windows-validation.ps1`](../../tools/windows-oracle/run-windows-validation.ps1), and [`tools/windows-oracle/run-mac-validation.sh`](../../tools/windows-oracle/run-mac-validation.sh).
5. **Windows RTD & live `dnacalc serve` HTTP loop:** C-14 RTD async callback lifecycle is stubbed safely in `xll_shim.c` and scheduled for Windows verification; `serve-check` enforces the security boundary policies without spawning unbounded threads.
6. **Rust build comparison note:** Rust `dnacalc` and L1/L2 `.so` artifacts were measured at local `HEAD` `e5a0efa2` (59 commits behind `origin/master` `250d7156`).

---

## 7. Blood `v0.0.23` Experience Report

**Strengths:**
- Fast `--opt 3` compilation (`9.2–19.8 s` per binary/WASM bundle) with tiny static/cdylib outputs (`1.04–1.81 MB`).
- Built-in capability & FFI auditing (`caps`, `allow_ffi`, `allow_callbacks`, `ffi: Ffi { symbols }`) enforced by `blood pkg lock`.
- Strong batteries included in the toolchain (`pkg/ui`, `pkg/tui`, `pkg/binfmt`, `pkg/regex`, `pkg/xml`, `pkg/zip`, `std.perf.heap_allocs()`).
- Overflow-trapping default integer arithmetic immediately caught real edge-case bugs during testing (`xlsb.blood` BIFF12 `u32` overflow before `+1`, and Fenwick lowbit `0u64 - i`).

**Friction Points Encountered:**
- Explicit borrow/clone annotations required across struct/map access.
- Stored/local closures cannot capture variables — free helper functions had to be extracted in `calc_vba_jit` and `calc_addins`.
- No `if let` syntax (uses `if expr is .Pat` or `match`); `??` accepts only `Option` (requiring `.ok() ??` on `Result`).
- Packages exporting `@export(...)` symbols (even on WASM32) must list them explicitly in `ffi: Ffi { symbols: [...] }`, and `c_sources` paths cannot escape a package directory (`allow_ffi: true` required on local entry apps linking C-shim deps).
- Tooling notes: `xargs wc -l | tail -n 1` splits silently past argument limits; BloodCell's build times and line counts were audited cleanly with `xargs -0 cat | wc -l`.

---

## 8. Milestone Commit History (`DnaCalc/BloodCell` `main`)

| Commit | Summary |
|---|---|
| `88dbd66` | Bootstrap repository, MIT `LICENSE`, `.gitignore`, `workspace.blood` |
| `d9d0054` | Milestone 1: triple-library core, L1/L2 C ABI, WASM, security, doc codecs |
| `414b40f` | Milestone 2: `calc_host` and complete Layer 1+2+3 C ABI (`dnacalc.h`) |
| `3e918bd` | Milestone 3: `CalcVBA` VM3 + Blood-native JIT + AOT, `CalcForms`, `calc_addins`, `calc_skin` |
| `30d6bb3` | Milestone 4: `calc_ui` (Fenwick+SoA), `calc_tui`, CLI/OneCalc/desktop/web apps, Mac/Linux/Win packaging |
| *(Milestone 5)* | `verify_core` CLI path + Windows PID safety, this report, HTML presentation, deviations, Rust sync worklist, validation pack |
