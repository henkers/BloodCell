# Rust Sync Worklist (External Follow-Ups for `DnaCalc`, `CalcVBA`, `CalcForms`)

Per owner guidance, **BloodCell** is not a full Rust review remediation session — no commits were pushed to `DnaCalc`, `CalcVBA`, or `CalcForms` `master`. Instead, this prioritized worklist records every behavioral improvement and security fix implemented directly in BloodCell that should be synced back to the Rust repositories.

## P0 — Security & Memory-Safety Sync Items

| # | Target Repo | Crates / Files | Fix to Sync (from Review 2026-12-25) | BloodCell Reference |
|---|---|---|---|---|
| 1 | `DnaCalc` | `calc-host-vba`, `calc-host`, `calc-object-model`, `dna-onecalc-desktop` | **C-01 / C-02:** Enforce `MacroSecurity` + MOTW uniformly across `.xlsm/.xlsb/.xltm/.xlam/.xls/.xla/.xlt`; remove `Factory::read` ungated fallback | `pkg/calc_security/policy.blood` |
| 2 | `DnaCalc` | `dna-onecalc-desktop/src/surrogate.rs` | **C-03:** Restrict surrogate RPC variants per outer call; forbid `StoreMacroLevel` and unscoped path traversal | `pkg/calc_addins/surrogate.blood` |
| 3 | `DnaCalc` | `calc-platform-desktop/src/webview.rs` | **C-04:** Enforce `NavigationStarting`, `NewWindowRequested`, `args.Source()` same-origin checks, and URL allowlist (`https`/`http`/`mailto`) | `pkg/calc_security/policy.blood` |
| 4 | `DnaCalc` | `dnacalc/src/serve.rs` | **C-05:** Replace unbounded 256 MiB thread-per-connection with bounded pool/semaphore and WebSocket frame limits | `apps/dnacalc/main.blood` (`serve-check`) |
| 5 | `CalcVBA` | `calcvba-debug-wire`, `calcvba-debug-agent` | **C-06:** Use `0o700` per-user runtime dir, `O_EXCL|O_NOFOLLOW`, OS CSPRNG bearer token, and constant-time compare | `pkg/calc_vba_com/dap_lsp.blood` |
| 6 | `CalcVBA` | `calcvba-hal/.../fso.rs` | **C-07:** Canonicalize destination paths against traversal and reject symlinks in recursive operations | `pkg/calc_vba_vm/hal.blood` |
| 7 | `DnaCalc` | `calc-ffi-functions`, `calc-ffi-formulas`, `calc-hosting-ffi` | **C-08 / C-09 / C-10:** Replace 88-byte `&Table` cast over 16-byte `dna_table` with true `#[repr(C)]`, add NULL checks, `catch_unwind`, and thread-owner enforcement | `pkg/calc_ffi/c/dna_handles.c` |
| 8 | `DnaCalc` | `calc-xll-host`, `calc-xll-values` | **C-13 / C-14:** Reject `InPlace(n)` on non-in-place string types; wrap `post_macro12` and RTD `collect` in `catch_unwind` | `pkg/calc_addins/xll.blood` |
| 9 | `CalcVBA` | `calcvba-jit`, `calcvba-engine` | **C-27 / C-35:** Eliminate `corosensei` `force_reset()` UAF & `Box::leak` on compiled JIT pages; use owned W^X arena (`munmap`/`VirtualFree` on drop) | `pkg/calc_vba_vm/vm.blood`, `pkg/calc_vba_jit/c/jit_mem.c` |
| 10 | `CalcVBA` | `calcvba-com` | **C-28:** Release `MutexGuard` before all foreign COM calls; add re-entrancy depth bound | `pkg/calc_vba_com/dispatch.blood` |

## P1 — Engine, Document & Formula Parity Sync Items

| # | Target Repo | Crates / Files | Fix to Sync | BloodCell Reference |
|---|---|---|---|---|
| 11 | `DnaCalc` | `calc-fml`, `calc-engine`, `calc-func` | **C-18 / C-19 / C-20:** Check `GENERATED_CELL_LIMIT` in `u64` *before* materializing `=A:XFD`, `DataTable`, `ArrayFormula`, `MAP`/`REDUCE`/`SCAN` | `pkg/calc_fml`, `pkg/calc_engine` |
| 12 | `DnaCalc` | `calc-engine` (`iterative.rs`) | **PR-4A:** Reject `NaN`/`Inf`/error values in `change_between` convergence check | `pkg/calc_engine/engine.blood` (`cell_converged`) |
| 13 | `DnaCalc` | `calc-func` (`x87.rs`) | **PR-4A:** Emit `fnclex` before `fldcw` and handle `fptan` `C2=1` reduction guard | `pkg/calc_x87_hw/c/x87_hw.c` |
| 14 | `DnaCalc` | `calc-doc` (`encryption`, `drawing`, `xlsb`) | **PR-4B:** Cap Agile Encryption `spinCount <= 1_000_000`, bound `<xdr:row>`/`<xdr:col>` to Excel grid, validate BIFF12 `u32` before `+1` | `pkg/calc_doc/{xlsx,xlsb,cfb}.blood` |
| 15 | `DnaCalc` | `calc-syntax` (`parser.rs`) | **PR-4A:** Count chained postfix `InvokeExpr` (`LAMBDA(x,x)(1)...`) toward `MAX_FUNCTION_NESTING = 64` | `pkg/calc_syntax/parser.blood` |
| 16 | `CalcForms` | `calcforms-pal` | **PR-5A:** Cycle/depth-check `FormScene` (`MAX_FORM_DEPTH = 64`), 32-bit PNG IHDR cap, sanitize generated VBA event identifiers | `pkg/calc_forms/{scene,codegen}.blood` |

## P2 — Performance Ideas Worth Backporting from BloodCell

- **Fenwick tree (BIT) row/col axis** (`pkg/calc_ui/grid_perf.blood`) for O(log N) prefix sum, resize, and binary-lifting pixel->cell hit-test across 1,048,576 x 16,384 cells.
- **Pre-allocated SoA viewport cache** guaranteeing 0 heap allocations on steady-state scrolling frames.
- **Single shared MS-CFB + MS-OVBA codec** reused by `.xls`, `.xlsm`/`.xlsb` `vbaProject.bin`, `CalcVBA`, and `CalcForms`.
