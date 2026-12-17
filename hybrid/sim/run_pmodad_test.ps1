# FANAHCOM: test T3 of design/pmod-ad1-da2.md. A Forth program (pmodad_test.txt) sets the PmodDA2's
# codes through the hybrid link and reads them back through the PmodAD1 (in the testbench, DA2 channel A
# is looped to AD1 input 0, B to 1), in the hybrid testbench with the real analog machine
# (run_forth_hybrid.ps1): ad@, da!, fda!, fad@, ad-volts, the FIFO, the header uses. Prints PASS or
# the differences.
# Usage (from the FANAHCOM folder): .\hybrid\sim\run_pmodad_test.ps1 [-Vivado <Vivado folder>\bin] [-CheckOnly]
# (-CheckOnly: only the checks, on the last run's log)
param([string]$Vivado, [switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$arguments = @{ InputFile = 'hybrid\sim\pmodad_test.txt' }
if ($Vivado) { $arguments.Vivado = $Vivado }
$log = Join-Path $root 'hybrid\build\sim\pmodad_test.log'
if (-not $CheckOnly) {
    & (Join-Path $PSScriptRoot 'run_forth_hybrid.ps1') @arguments 2>&1 | ForEach-Object { "$_" } | Out-File -Encoding ascii $log
}
$text = (Get-Content $log) -join "`n"
$bad = 0
function Want([string]$pattern, [string]$what) {
    if ($script:text -notmatch $pattern) { "${what}: not as expected"; $script:bad++ }
}
# the console echoes each line, then the answer; lines can have empty lines between them
Want '(?s)0 ad@ \. 1 ad@ \.\s+1234 3000\s+ok.{0,120}?0 ad@ \. 1 ad@ \.\s+3072 1024\s+ok' 'da! / fda! looped to ad@'
Want 'ad-volts f\.\s+0\.5\S*\s+0\.82\S*\s+ok' 'fad@ / ad-volts'
Want 'ad-close\s+3072 1024\s+ok' 'FIFO pair'
Want 'ad-errors \. \.\s+-1 0 0\s+ok' 'sample count, errors'
Want '(?s)ja-pg \.ad\s+A/D 1 MS/s stopped.{0,120}?D/A running' 'ja-pg'
Want '(?s)jb-pg \.ad\s+A/D 1 MS/s running.{0,120}?D/A stopped' 'ja-ad1 jb-pg'
Want '(?s)jb-da2 \.ad\s+A/D 1 MS/s running.{0,120}?D/A running' 'jb-da2'
Get-Content $log | Where-Object { $_ -match 'error|abort|TIMEOUT|\?' -and $_ -notmatch '^\s*\*\*' } | Select-Object -First 5
if ($bad) { "[pmodad] FAIL (log: $log)"; exit 1 }
'[pmodad] PASS'
