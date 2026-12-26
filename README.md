# BloodCell — DNA Calc in Blood

**BloodCell** is a clean-sheet, MIT-licensed re-implementation of the **DNA Calc** Excel-compatible spreadsheet stack (`DnaCalc` + `CalcVBA` + `CalcForms`) written in [Blood](https://blood-lang.org) (`v0.0.23`). `CalcDb` is intentionally excluded (save for optional COM interop testing from CalcVBA).

## Goals & Principles

1. **Bit-exact Excel calculation core:** Pure-Blood `soft87` (AMD and Intel 80-bit IEEE-754 models), `crt_libm`, `crt_pow`, and `round15`, verified directly against Rust `DnaCalc` and `CalcFunc-Evidence`. Minor audited C shims are used only where Blood lacks inline assembly or OS ABI primitives (hardware x87 with `fnclex`, XLL variadic `Excel12`, native Win32/COM hooks).
2. **Honesty rules:** Every unimplemented Excel function or platform branch returns a typed `NotModeled` refusal — never a stubbed or faked answer.
3. **2026-12-25 Baseline Review hardened by construction:** Typed capabilities (`needs`/`fails`), zero `unsafe` outside local `ffi` packages, pre-materialization `u64` grid bounds, cycle-safe UI scenes, pure-Blood XML/ZIP/SVG/crypto, and trap-safe C ABI boundaries. See `docs/deviations/`.
4. **Native Blood GPU UI & scaling:** Everything above `calc_skin` targets Blood's `pkg/ui` (native GPU desktop + `ui.web` WASM) and `pkg/tui`, with SoA layout storage, Fenwick-tree `O(log N)` row/col prefix sums, sparse tile culling, and zero-allocation frame rendering.
5. **Blood-native CalcVBA:** Lossless VBA7 frontend, typed CFG OxIR with mandatory verification, 3-tier VM3 with explicit cooperative state-machine parking (no stackful coroutine UB), and a Blood-native x86-64 JIT compiler + `pkg/binfmt` AOT support.

## Workspace Layout

- `pkg/calc_value` — Cell values, Excel errors, UTF-16/UTF-8, dates (1900 Lotus bug & 1904), arrays
- `pkg/calc_soft87` — Bit-exact 80-bit software x87 (AMD + Intel) + optional C x87 shim
- `pkg/calc_func` — Worksheet function catalog, coercion, Excel regex, pure-Blood `FILTERXML`
- `pkg/calc_syntax` — Lossless Excel formula lexer, Pratt parser, AST, highlight, completion
- `pkg/calc_fml` — Formula evaluator, dynamic arrays, spills, `LET`/`LAMBDA`, F9 & step trace
- `pkg/calc_engine` — Sparse cell store, dependency DAG, parallel recalc, iterative mode, DataTable
- `pkg/calc_doc` — Pure-Blood XLSX/XLSM/XLSB/XLS/CSV + OOXML encryption + MS-CFB/OVBA
- `pkg/calc_security` — Uniform `MacroSecurity::{Off, Guarded, Unguarded}` + MOTW + macOS `com.apple.quarantine`
- `pkg/calc_host` — Workbook session, object model, tables, pivots, formatting, SVG/PDF/PNG export
- `pkg/calc_ffi` — Triple C-ABI libraries (`dnacalc_functions`, `dnacalc_formulas`, `dnacalc`)
- `pkg/calc_vba_*` — VBA7 frontend, OxIR, VM3 + cooperative parking, Blood-native JIT/AOT, COM/DAP
- `pkg/calc_forms` — Retained cycle-safe Scene, MS-OFORMS parser/rewriter, MSForms adapter
- `pkg/calc_addins` — XLL ABI/loader (`dlopen`/`dyld`/Win32), surrogate RPC, JS/Office.js bridge
- `pkg/calc_skin`, `pkg/calc_ui`, `pkg/calc_tui` — Skin-IR, native GPU UI, terminal UI
- `apps/dnacalc`, `apps/dna_calc_desktop`, `apps/dna_onecalc`, `apps/dna_calc_web`
- `c_shims/` — Minimal audited C shims (`x87_hw.c`, `xll_variadic.c`, platform helpers)
- `docs/` — Deviations, Rust sync worklist, Windows/Excel oracle runbook, report, presentation

## License

MIT — Copyright (c) 2026 DNA Kode, Inc.
