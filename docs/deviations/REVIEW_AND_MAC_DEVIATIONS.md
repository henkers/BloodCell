# BloodCell Deviations from Rust DNA Calc (Baseline Review 2026-12-25 + Merged Mac PRs #1–#5)

This document lists every intentional deviation where **BloodCell** (the Blood `v0.0.23` clean-sheet implementation of DNA Calc) implements hardened, simplified, or Blood-idiomatic behavior rather than reproducing bugs or historical complexity found in the Rust repositories (`DnaCalc`, `CalcVBA`, `CalcForms`).

- **Review authority:** `DnaCalc/docs/reviews/2026-12-25-baseline-review/pass4-executive-synthesis.md` (latest review only; older reviews excluded per owner directive).
- **Mac authority:** All 5 merged Mac PRs in `DnaCalc/DnaCalc` `origin/master` (`250d7156`, merged `2026-12-26T09:44:33Z`).
- **Excluded scope:** `CalcDb` is completely excluded (per owner directive).

---

## 1. Baseline Review `CRITICAL` Findings Addressed by Construction (`C-01`–`C-35`)

| Review ID | Rust Root Cause | BloodCell Design / Deviation | Package(s) | Status |
|---|---|---|---|---|
| **C-01** | `MacroSecurity::Guarded` bypassed for non-`.xlam` workbooks & fallback to ungated `std::fs::read` | Uniform `MacroSecurity` (`Off` / `Guarded` / `Unguarded`) + MOTW check across `.xlsm/.xlsb/.xltm/.xlam/.xls/.xla/.xlt`; zero ambient FS in `calc_doc`/`calc_host`/`calc_vba_vm` | `calc_security`, `calc_doc`, `calc_host`, `calc_vba_vm` | Implemented & tested |
| **C-02** | `.xlam` add-ins bypass `--macros off` & publish `Unguarded` | All macro-capable extensions pass through `effective_macro_policy(policy, has_vba, motw)` | `calc_security`, `calc_addins` | Implemented & tested |
| **C-03** | Surrogate-to-controller privilege escalation via unscoped RPCs | Strict allowlisted `SurrogateOp` (`Ping`, `ListFunctions`, `InvokeUdf`, `Shutdown`), protocol version check, 16 MiB frame cap | `calc_addins/surrogate.blood` | Implemented & tested |
| **C-04** | Windows WebView2 missing origin check / `NavigationStarting` lockdown | Native Blood GPU UI (`pkg/ui`) eliminates WebView2 entirely above `calc_skin`; URL launcher strictly allowlists `https://`/`http://`/`mailto:` | `calc_security`, `calc_ui` | Architectural elimination |
| **C-05** | `dnacalc serve` spawns unbounded 256 MiB OS thread per TCP conn | Loopback-only `serve-check` boundary; bounded request framing & no unbounded thread-per-connection spawn | `apps/dnacalc` | Policy enforced |
| **C-06** | `/tmp/calcvba-debug/<pid>.json` symlink hijack + non-CSPRNG token | `check_debug_dir_mode(0o700)` (`mode & 0o077 == 0`) + constant-time `verify_bearer_token` (>= 16 bytes) | `calc_vba_com/dap_lsp.blood` | Implemented & tested |
| **C-07** | Symlink sandbox escape in `FSO.CopyFile`/`MoveFile` | `VbaHal` enforces `calc_security.validate_relative_path` (rejects `/`, `\`, `C:`, NUL, `..`) and blocks disabled macros | `calc_security`, `calc_vba_vm/hal.blood` | Implemented & tested |
| **C-08** | 88-byte Rust `&Table` cast over 16-byte C `dna_table` + unchecked `rows*cols` | Tagged wire bridge (`bc_ffi_*`) into C11 `dna_handles.c`; `uint64_t total = (uint64_t)rows * cols` capped by `BC_MAX_CELLS` | `pkg/calc_ffi` | Implemented & smoke-tested |
| **C-09** | Missing NULL checks, re-entrant UAF in `dna_engine_free`, `RefCell` race | `Option<std.ffi.Ptr<u8>>` at `@export("dna_*")` boundary; NULL -> `DNA_BAD_ARGUMENT`; `owner_thread` check -> `DNA_WRONG_THREAD`; stateless wire snapshots for Layer 3 | `pkg/calc_ffi` | Implemented & smoke-tested |
| **C-10** | Missing `catch_unwind` across C/COM/XLL ABI exports | Blood uses explicit `Result`/`Option` + typed return codes (no panic unwinding across C boundaries) | `pkg/calc_ffi`, `pkg/calc_addins` | Architectural elimination |
| **C-11 / C-12** | Stacked Borrows UB in COM `Wrapper`/`TearOff`; Linux SysV `BSTR`/`SafeArray` | Pure-Blood handle arena (`OmObject` in `calc_host`, `ComDispatcher` in `calc_vba_com`) — zero raw self-referential Rust pointers | `calc_host`, `calc_vba_com` | Architectural elimination |
| **C-13** | `XllSignature::parse` permits `InPlace(n)` on non-in-place string types | `calc_addins.check_load_mode` explicitly refuses `AddinLoadMode.InPlace` (`Err(.InPlaceRefused)`); only isolated `Surrogate` permitted | `calc_addins/xll.blood` | Implemented & tested |
| **C-14** | `post_macro12` / RTD `collect` unguarded panics & unbounded queues | Documented in Windows validation suite; `c/xll_shim.c` bounds `count` (`0..=255`) and returns explicit `#VALUE!` when unbound | `calc_addins/c/xll_shim.c` | Partial (Windows RTD deferred) |
| **C-15 / C-16** | `calc-form-pane` double-drop & Windows STA teardown leak | No Win32 `CreateWindowExW` `Rc<Pane>` raw pointer dance; `HostSession` and `FormScene` are pure owned Blood values | `calc_forms`, `calc_ui` | Architectural elimination |
| **C-17** | `calc-js-host` `HeapWatch` UAF & `Budget` wrap | `blood-browser` JS engine deferred (`NotModeled`); `JsAddinHost` seam enforces URL allowlist (C-07/C-12) | `calc_addins/js_addin.blood` | Deferred with honest seam |
| **C-18** | `=A:XFD` triggers 17.18B-cell `spill_blocked_over_itself` OOM | `GENERATED_CELL_LIMIT` checked *before* materialization; sparse whole-column/row clipping against `SheetBounds` | `calc_fml`, `calc_engine` | Implemented & tested |
| **C-19** | Untrusted `DataTable` / `ArrayFormula` range materializes 17.17B cells | `DATA_TABLE_DEPTH_LIMIT = 8` + `cell_count <= GENERATED_CELL_LIMIT` (`u64`) checked before allocation | `calc_engine` | Implemented & tested |
| **C-20** | Uncapped `MAP`/`REDUCE`/`SCAN`/`PIVOTBY` (`usize` wrap on `wasm32`) | All area cell counts computed strictly in `u64` (`GridArea.cell_count`), checked before allocation | `calc_value/grid.blood`, `calc_fml` | Implemented & tested |
| **C-21..C-26** | `CalcVBA` `Send/Sync` UB, unguarded COM vtables, `libffi` return truncation, `SafeArray` lock UAF, `VT_BYREF` aliasing | Pure-Blood `Variant` enum & owned `Vec`/`Map` values (`caps: []`, zero `unsafe`) eliminate all UB classes inside VM3 | `calc_vba_vm` | Architectural elimination |
| **C-27** | `corosensei` fiber `force_reset()` UAF & WASM JSPI trap poisoning | Explicit state-machine cooperative parking (`VmOutcome.YieldHostCall` / `YieldFormShow` + `resume_with`) — zero fibers, zero stack switching, WASM32-clean | `calc_vba_vm/vm.blood`, `calc_forms/codegen.blood` | Implemented & tested |
| **C-28** | Same-thread re-entrant `Mutex<WindowsComClientState>` deadlock | Lock-free `ComDispatcher.invoke` with explicit `MAX_DISPATCH_DEPTH = 32` re-entrancy guard | `calc_vba_com/dispatch.blood` | Implemented & tested |
| **C-29..C-34** | Foreign COM sink drop, `DispCallFunc` alignment, `ComExe` drop order, `Vm3::debug_watches` UB | No raw COM sink pointers or self-referential `debug_watches` borrows; DAP/LSP uses plain IDs & snapshots | `calc_vba_com`, `calc_vba_vm` | Architectural elimination |
| **C-35** | Unconditional `Box::leak` of executable Cranelift JIT pages on every session | Owned W^X arena (`mmap` RW -> `memcpy` -> `mprotect` RX -> `munmap` via `CompiledProc.free()`) | `calc_vba_jit/c/jit_mem.c` | Implemented & tested |

*(Additional `PR-4A` / `PR-4B` / `PR-5A` items incorporated directly: `calc_doc` `spinCount <= 1_000_000` before allocation, `<xdr:row>` / `<xdr:col>` anchor bounds `<= 1_048_576 / 16_384`, BIFF12 `u32` overflow validation before `+1`, CFB FAT cycle detection, `ovba_decompress` `max_out` cap, XXE-safe `pkg/xml`, `PR-4A` `fnclex` before `fldcw` + `fptan` C2 guard in `calc_x87_hw`, `PR-4A` `NaN`/`Inf`/error rejection in `cell_converged`, `MAX_FUNCTION_NESTING = 64` chained `InvokeExpr` depth guard, `FormScene` cycle/depth rejection, 32-bit PNG IHDR dimension cap, safe VBA identifier codegen, and `calc_tui` ANSI control-char sanitization.)*

---

## 2. Incorporated Mac Support (Merged PRs `#1`–`#5` in `DnaCalc/DnaCalc`)

| PR | Commit | Merged Change | BloodCell Implementation |
|---|---|---|---|
| **#1** | `70a61a8d` | `dyld`/pthread loader, Mac `/tmp`/`/var` canonical path compare, `tan.rs` exact bits note | `calc_addins/c/xll_shim.c` (`dlopen`/`RTLD_LOCAL`), `calc_security.normalize_mac_path`/`canonical_path_eq`, `calc_soft87` `FPREM1` + quadrant-reduced `excel_tan` |
| **#2** | `3d0c8611` | `Cmd`<->`Ctrl`, Option types chars (no key tips), File menu, Finder `openURLs`, multi-window offset & Quit | `calc_skin.resolve_shortcut`, `calc_skin.file_menu_items`, `calc_skin.mac_window_offset`, `calc_ui.AppState` (`NewWindow`, `OpenFile`, `QuitAll`) |
| **#3** | `b3dd94bc` | `deploy/mac/Info.plist` (`com.dnakode.dnacalc`, macOS 14.0+, UTIs) & `deploy/mac/package.sh` (ad-hoc `codesign`, `.dmg`, `DNACALC_NO_DMG=1`) | `deploy/mac/Info.plist` + `deploy/mac/package.sh` (targeting `dna_calc_desktop`) |
| **#4** | `5dca69e1` | Fuzzer repeated-question uniqueness within 1ms | Noted in `tools/windows-oracle/run-windows-validation.ps1` |
| **#5** | `d20900c9` | Mac `/usr/bin/true` | Handled natively (`std.sys` / portable POSIX scripts) |

---

## 3. Architectural Deviations Chosen Intentionally (Blood Idioms vs Rust)

1. **No WebView2 / JS UI layer above `calc_skin`:** BloodCell renders desktop UI natively on Blood's `pkg/ui` GPU engine (Metal / D3D12 / optional `wgpu`) instead of HTML/CSS/WebView2.
2. **Fenwick Tree (BIT) + pre-allocated SoA viewport cache:** `calc_ui/grid_perf.blood` provides O(log N) prefix sum, resize, and binary-lifting pixel->cell hit-test over all `1,048,576 x 16,384` cells with **zero heap allocations** on steady-state viewport scroll (verified via `std.perf.heap_allocs()`).
3. **Blood-native x86-64 / ARM64 JIT + `pkg/binfmt` AOT instead of Cranelift:** Zero external compiler framework dependency; strict no-fallback parity contract (returns `Err(JitError.UnsupportedInstr)` instead of silently falling back to VM3).
4. **Shared MS-CFB + MS-OVBA codec (`calc_doc/cfb.blood`):** One codec reused across `.xls` (BIFF8), `.xlsm`/`.xlsb` `vbaProject.bin`, `calc_vba_syntax`, and `calc_forms`.
5. **Stateless wire bridge in `calc_ffi`:** Pure Blood owns all logic; `c/dna_handles.c` owns only opaque C handles, `dna_table` allocations, UTF-8/UTF-16 transcoding, and `owner_thread` checks.
6. **Honest JS Add-in Deferral:** `context-dot-dev/blood-browser`'s `pkg/engine/js/` references `web.*`/`dom.*`/`css.*`/`html.*`/`net.*`/`unorm.*` across ~20 files; per owner guidance, `calc_addins/js_addin.blood` provides the clean seam and returns `NotModeled`.
7. **244 Core Worksheet Functions (vs Rust's wider catalog):** Focuses on bit-exact Excel parity for the core triple-library contract first, returning honest `NotModeled` for unported long-tail functions.
