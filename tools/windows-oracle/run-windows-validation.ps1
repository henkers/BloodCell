# Turnkey 2-hour Windows / Excel / x87 / D3D12 Validation Script for BloodCell
# Conduct: drives only its own spawned Excel PID; never touches Trust Center or HKLM.
param(
    [ValidateSet("All", "Build", "Oracle", "VbaForms", "Security", "UiBench")]
    [string]$Phase = "All",
    [string]$DnaCalcRepo = "..\DnaCalc",
    [string]$OutDir = "artifacts\windows-validation"
)
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$Log = Join-Path $OutDir "summary.txt"
"BloodCell Windows Validation - $(Get-Date -Format o)" | Set-Content $Log

function Run-Step([string]$Name, [scriptblock]$Body) {
    Write-Host "=== $Name ===" -ForegroundColor Cyan
    "=== $Name ===" | Add-Content $Log
    try {
        & $Body 2>&1 | Tee-Object -FilePath $Log -Append
        "PASS: $Name" | Add-Content $Log
    } catch {
        "FAIL: $Name -> $_" | Add-Content $Log
        throw
    }
}

if ($Phase -in "All", "Build") {
    Run-Step "Build Windows Packages & C ABI" {
        .\deploy\windows\package.ps1 -OutDir $OutDir
        clang -O2 -Ipkg\calc_ffi\include pkg\calc_ffi\tests\c_abi_smoke.c "$OutDir\dnacalc.dll" -o "$OutDir\c_abi_smoke.exe"
        & "$OutDir\c_abi_smoke.exe"
    }
}

if ($Phase -in "All", "Oracle") {
    Run-Step "Oracle Ground Truth & Hardware x87 Probe" {
        blood build apps\verify_core\ --opt 3 -o "$OutDir\verify_core.exe"
        & "$OutDir\verify_core.exe" $DnaCalcRepo
        # Optional live Excel black-box check (own process only, never alters Trust Center)
        if (Get-Command New-Object -ErrorAction SilentlyContinue) {
            $prePids = @(Get-Process EXCEL -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
            $xl = $null
            try {
                $xl = New-Object -ComObject Excel.Application
                $xl.Visible = $false
                $xl.DisplayAlerts = $false
                $wb = $xl.Workbooks.Add()
                $ws = $wb.Worksheets.Item(1)
                $ws.Range("A1").Formula = "=SIN(1)"
                $ws.Range("A2").Formula = "=TAN(1.5707963267948966)"
                $xl.CalculateFull()
                "Excel SIN(1)=$($ws.Range('A1').Value2) TAN(pi/2)=$($ws.Range('A2').Value2)"
                $wb.Close($false)
            } finally {
                if ($xl) { $xl.Quit(); [System.Runtime.Interopservices.Marshal]::ReleaseComObject($xl) | Out-Null }
                $postPids = @(Get-Process EXCEL -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
                foreach ($excelPid in $postPids) {
                    if ($prePids -notcontains $excelPid) {
                        Stop-Process -Id $excelPid -Force -ErrorAction SilentlyContinue
                    }
                }
            }
        }
    }
}

if ($Phase -in "All", "VbaForms") {
    Run-Step "VBA Corpus & Windows x64 W^X JIT" {
        blood test pkg\calc_vba_syntax\
        blood test pkg\calc_vba_vm\
        blood test pkg\calc_vba_jit\
        blood test pkg\calc_forms\
        & "$OutDir\dnacalc.exe" vba "$DnaCalcRepo\crates\calc-vba\tests\corpus\inbook\dna-simple.xlsm"
    }
}

if ($Phase -in "All", "Security") {
    Run-Step "Security Guards (C-01/C-03/C-06/C-13/C-15/C-16)" {
        blood test pkg\calc_security\
        blood test pkg\calc_doc\
        blood test pkg\calc_addins\
        & "$OutDir\dnacalc.exe" serve-check
    }
}

if ($Phase -in "All", "UiBench") {
    Run-Step "Native Benchmarks & D3D12 Smoke" {
        & "$OutDir\dnacalc.exe" bench
        blood test pkg\calc_ui\
    }
}
Write-Host "Validation complete. Log: $Log" -ForegroundColor Green
