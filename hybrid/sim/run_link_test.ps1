# FANAHCOM: the hybrid link's tests. Generates the Forth program and the model's answers
# (hybrid/tools/LinkVectors), runs it in the hybrid testbench (run_forth_hybrid.ps1: the Forth
# system with the real analog machine) and compares every printed number with the model's.
#   -Test link   stage 2: raw engine writes and reads through the link (link_test.txt)
#   -Test names  stage 4: the machine's Forth words with the IDE's name table (names_test.txt)
# Usage (from the FANAHCOM folder): .\hybrid\sim\run_link_test.ps1 [-Test names] [-Vivado <Vivado folder>\bin]
param([ValidateSet('link', 'names')][string]$Test = 'link', [string]$Vivado)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$generator = @('run', '--project', (Join-Path $root 'hybrid\tools\LinkVectors'), '-c', 'Release')
if ($Test -eq 'names') { $generator += @('--', 'names') }
dotnet @generator
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$arguments = @{ InputFile = "hybrid\sim\$($Test)_test.txt" }
if ($Vivado) { $arguments.Vivado = $Vivado }
$log = Join-Path $root "hybrid\build\sim\$($Test)_test.log"
& (Join-Path $PSScriptRoot 'run_forth_hybrid.ps1') @arguments 2>&1 | ForEach-Object { "$_" } | Out-File -Encoding ascii $log

# the answers: "... .r <high> <low>  ok", "... .x <high> <low>  ok" (raw, exact) and "... f. <number>  ok"
# (a float: the model's value is "~<number>", within 1e-5 and a relative 1e-5)
$got = @(Get-Content $log | ForEach-Object {
    if ($_ -match '\.[rx]\s+([0-9A-Fa-f]+)\s+([0-9A-Fa-f]+)\s+ok') { "$($Matches[1]) $($Matches[2])".ToUpper() }
    elseif ($_ -match '\sf\.\s+(\S+)\s+ok') { "~$($Matches[1])" } })
$want = @(Get-Content (Join-Path $PSScriptRoot "$($Test)_expect.txt"))
$inv = [Globalization.CultureInfo]::InvariantCulture
$bad = 0
for ($i = 0; $i -lt [Math]::Max($got.Count, $want.Count); $i++) {
    $g = $got[$i]; $w = $want[$i]
    $same = $g -eq $w
    if (-not $same -and $g -like '~*' -and $w -like '~*') {
        $a = 0.0; $b = 0.0
        if ([double]::TryParse($g.Substring(1), [Globalization.NumberStyles]::Float, $inv, [ref]$a) -and
            [double]::TryParse($w.Substring(1), [Globalization.NumberStyles]::Float, $inv, [ref]$b)) {
            $same = [Math]::Abs($a - $b) -le 1e-5 + 1e-5 * [Math]::Abs($b)
        }
    }
    if (-not $same) { $bad++; "[$Test] check $($i + 1): got '$g', model '$w'" }
}
Get-Content $log | Where-Object { $_ -match 'error|abort|TIMEOUT|\?' -and $_ -notmatch '^\s*\*\*' } | Select-Object -First 5
if ($bad) { "[$Test] FAIL: $bad of $($want.Count) checks differ (log: $log)"; exit 1 }
"[$Test] PASS: $($want.Count) checks, the engine through the link = the model"
