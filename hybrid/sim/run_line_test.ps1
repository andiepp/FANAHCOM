# FANAHCOM: test T3 of design/pmod-i2s2.md. A Forth program (line_test.txt) writes 16 pairs to line
# out through the hybrid link and reads them back from line in (in the testbench, the codec's SDIN
# is looped back to its SDOUT, as the cable does), in the hybrid testbench with the real analog
# machine (run_forth_hybrid.ps1). Prints PASS or the differences.
# Usage (from the FANAHCOM folder): .\hybrid\sim\run_line_test.ps1 [-Vivado <Vivado folder>\bin]
param([string]$Vivado)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$arguments = @{ InputFile = 'hybrid\sim\line_test.txt' }
if ($Vivado) { $arguments.Vivado = $Vivado }
$log = Join-Path $root 'hybrid\build\sim\line_test.log'
& (Join-Path $PSScriptRoot 'run_forth_hybrid.ps1') @arguments 2>&1 | ForEach-Object { "$_" } | Out-File -Encoding ascii $log
$text = (Get-Content $log) -join "`n"
$want = (1..16 | ForEach-Object { "$($_ * 4096) $(-1000 * $_)" }) -join ' '
$bad = 0
if ($text -notmatch 'w16 r16\s+([-0-9 ]+?)\s+ok') { 'r16: no answer'; $bad++ }
elseif (($Matches[1] -replace '\s+', ' ').Trim() -ne $want) { "r16: got '$($Matches[1].Trim())'"; "     want '$want'"; $bad++ }
if ($text -notmatch 'skip swap \. \.\s+(-?\d+)\s+(-?\d+)\s+ok') { 'fline!: no answer'; $bad++ }
elseif ("$($Matches[1]) $($Matches[2])" -ne '4194304 -2097152') { "fline!: got $($Matches[1]) $($Matches[2])"; $bad++ }
if ($text -notmatch 'fs f\. f\.\s+(\S+)\s+(\S+)\s+ok') { 'fline@: no answer'; $bad++ }
elseif ("$($Matches[1]) $($Matches[2])" -notmatch '^0\.5\d* -0\.25\d*$') { "fline@: got $($Matches[1]) $($Matches[2])"; $bad++ }
if ($text -notmatch 'running') { '.line: not running'; $bad++ }
Get-Content $log | Where-Object { $_ -match 'error|abort|TIMEOUT|\?' -and $_ -notmatch '^\s*\*\*' } | Select-Object -First 5
if ($bad) { "[line] FAIL (log: $log)"; exit 1 }
'[line] PASS'
