# BloodCell — DNA Calc in Blood

Clean-sheet, MIT-licensed re-implementation of the **DNA Calc** Excel-compatible spreadsheet ecosystem (`DnaCalc` + `CalcVBA` + `CalcForms`) written in **[Blood](https://blood-lang.org) `v0.0.23`**.

- **Product name:** DNA Calc
- **Port code name:** BloodCell
- **Excluded scope:** `CalcDb` (per owner directive)
- **Design baselines:** `DnaCalc` merged Mac PRs `#1`–`#5` (`250d7156`) and latest baseline review (`2026-12-25-baseline-review`, `C-01`–`C-35` & `PR-4A`).

## Package Map

### Core Calculation & C/WASM ABI (Milestone 1–2)
| Package | Role |
|---|---|
| `pkg/calc_value` | `CellValue`, 14 `ExcelError` codes, `GridArea` (`u64` cell counts, C-20), 1900/1904 dates, case folding |
| `pkg/calc_soft87` | Pure-Blood 80-bit x87 emulator (`ext80`, `FPREM1`, `excel_sin`, `excel_cos`, `excel_tan`, `excel_acoth`, AMD & Intel models) |
| `pkg/calc_x87_hw` | Isolated hardware x87 C shim (`fnclex` before `fldcw` + `fptan` C2 guard, PR-4A) |
| `pkg/calc_syntax` | Lexer & depth-bounded parser (`MAX_FUNCTION_NESTING = 64` including chained `InvokeExpr`) |
| `pkg/calc_func` | **244 Excel worksheet functions** (`pkg/regex` PCRE2, XXE-safe `pkg/xml`, x87-exact `SUMPRODUCT`) |
| `pkg/calc_fml` | Sparse formula evaluator (`LET`/`LAMBDA`/`MAP`/`REDUCE`/`SCAN`/`BYROW`/`BYCOL`/`MAKEARRAY`), Formula Explorer APIs |
| `pkg/calc_engine` | Incremental Kahn wave DAG recalc, dynamic spills (`#SPILL!`, `A1#`), PR-4A convergence, `std.tasks.par_map` parallel waves |
| `pkg/calc_security` | Uniform `MacroSecurity` (C-01/C-02), Windows `Zone.Identifier` + macOS `com.apple.quarantine`, URL allowlist, `LoadBudgets` (C-15/C-16) |
| `pkg/calc_doc` | Bounded XLSX/XLSM, XLSB (BIFF12), XLS (BIFF8), RFC 4180 CSV/TSV + **single shared MS-CFB & MS-OVBA codec** |
| `pkg/calc_host` | Multi-workbook `HostSession`, provenance (`Entered`/`Calculated`/`FromFile`/`OutOfDate`/`Unsupported`), undo/redo, Excel Object Model, SVG 1.1 & PDF 1.4 exporters |
| `pkg/calc_ffi` | Complete **Layer 1 (`dnacalc_functions.h`), Layer 2 (`dnacalc_formulas.h`), and Layer 3 (`dnacalc.h`)** C ABI |
| `pkg/calc_wasm` | Core WASM32 cdylib (`caps: []`) |

### CalcVBA, CalcForms, Add-ins & Skin (Milestone 3)
| Package | Role |
|---|---|
| `pkg/calc_vba_syntax` | Depth-bounded VBA lexer/parser + `vbaProject.bin` extractor (reuses `calc_doc` CFB/OVBA) |
| `pkg/calc_vba_ir` | `Option Explicit` binder, typed VM3 bytecode IR, structural verifier |
| `pkg/calc_vba_vm` | `Variant`, stdlib + `pkg/regex`, sandboxed `VbaHal`, explicit cooperative parking (eliminates `corosensei` UB, C-27) |
| `pkg/calc_vba_jit` | Blood-native x86-64 (+ ARM64 encoder) JIT over owned W^X arena (`mmap`/`mprotect`/`munmap`, C-35) + `pkg/binfmt`-verified ELF64/Mach-O 64/PE32+ AOT |
| `pkg/calc_vba_com` | Lock-free `IDispatch` bridge (C-28) + DAP/LSP framing with `0o700`/bearer-token checks (C-06) |
| `pkg/calc_forms` | Cycle/depth-safe `FormScene`, 32-bit PNG IHDR bounds, MS-OFORMS codec, safe VBA event codegen |
| `pkg/calc_addins` | Variadic `Excel12`/`XLOPER12` C shim + `dlopen`/`dyld`/Win32 loader, C-13 `InPlace` refusal, C-03 surrogate RPC, honest `JsAddinHost` seam |
| `pkg/calc_skin` | Skin-IR contract, 7 views, Formula Microscope IR, Mac PR `#2` `Cmd`/`Option`/File-menu/multi-window offsets |

### UI, TUI, Apps & Deployment (Milestone 4)
| Package / App | Role |
|---|---|
| `pkg/calc_ui` | Native Blood GPU UI (`pkg/ui`) with **1,048,576-row Fenwick tree** (`O(log N)` prefix/resize/hit-test), pre-allocated SoA viewport (`std.perf.heap_allocs() == 0`), sparse `64x16` dirty tiles |
| `pkg/calc_tui` | Whole-cell integer TUI (`pkg/tui`) with ANSI escape sanitization |
| `apps/dnacalc` | CLI (`eval`, `recalc`, `inspect`, `export`, `vba`, `bench`, `mcp`, `serve-check`) |
| `apps/dna_calc_desktop` | Native GPU desktop app (`ui.run`) |
| `apps/dna_onecalc` | Level-0 Formula Explorer (strictly no `calc_engine` or `calc_host` dep) |
| `apps/dna_calc_web` | Full WASM32 workbook + skin-IR bundle |
| `apps/verify_core` | Excel bit-exactness oracle harness (`GROUND_TRUTH`, `ARM_BATCH`, `INTEL_BATCH`) |
| `deploy/{mac,linux,windows}/` | Packaging scripts including macOS PR `#3` `Info.plist` (`com.dnakode.dnacalc`, ad-hoc `codesign`, `.dmg`) |

## Quickstart

Some tests and `verify_core` read sample workbooks and Excel reference results from a
[DnaCalc](https://github.com/DnaCalc/DnaCalc) checkout. Point `DNACALC_DIR` at it:

```bash
git clone --depth 1 https://github.com/DnaCalc/DnaCalc.git ../DnaCalc
export DNACALC_DIR="$PWD/../DnaCalc"
```

```bash
export PATH="$HOME/.local/blood:$PATH"
blood pkg lock
blood test pkg/calc_value/ pkg/calc_soft87/ pkg/calc_func/ pkg/calc_fml/ pkg/calc_engine/
blood test pkg/calc_doc/ pkg/calc_host/ pkg/calc_vba_vm/ pkg/calc_vba_jit/ pkg/calc_ui/ pkg/calc_tui/
blood build apps/dnacalc/ --opt 3 -o /tmp/dnacalc
/tmp/dnacalc bench
```

## Documentation
- [Review & Mac Deviations](docs/deviations/REVIEW_AND_MAC_DEVIATIONS.md)
- [Rust Sync Worklist](docs/RUST_SYNC_WORKLIST.md)
- [Windows / Excel / macOS Validation Plan](docs/windows-oracle/PLAN.md)
- [Port & Comparison Report](docs/report/BLOODCELL_PORT_REPORT.md)
- [Presentation Deck](docs/presentation/index.html)
