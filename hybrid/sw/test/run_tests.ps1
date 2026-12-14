# FANAHCOM: builds and runs the PC tests of the ARM program's parts without board headers (link.c).
# Usage (from the FANAHCOM folder): .\hybrid\sw\test\run_tests.ps1 [-Gcc <gcc.exe>]
# Without -Gcc: gcc on the PATH, else the MinGW that comes with Vivado 2023.2 on any drive.
param([string]$Gcc)
$ErrorActionPreference = 'Stop'
if (-not $Gcc) {
    $Gcc = (Get-Command gcc -ErrorAction SilentlyContinue).Source
    if (-not $Gcc) {
        $Gcc = Get-PSDrive -PSProvider FileSystem | ForEach-Object { Join-Path $_.Root 'Xilinx\Vivado\2023.2\tps\mingw\9.3.0\win64.o\nt\bin\gcc.exe' } |
            Where-Object { Test-Path $_ } | Select-Object -First 1
    }
    if (-not $Gcc) { throw 'no gcc: give -Gcc <gcc.exe>' }
}
$src = Join-Path $PSScriptRoot '..\src' | Resolve-Path
$out = Join-Path $PSScriptRoot '..\..\build\sw_test'
New-Item -ItemType Directory -Force $out | Out-Null
$exe = Join-Path $out 'test_link.exe'
$env:PATH = (Split-Path $Gcc -Parent) + ';' + $env:PATH
& $Gcc -std=c99 -O2 -Wall -Wextra -Werror -I $src (Join-Path $PSScriptRoot 'test_link.c') (Join-Path $src 'link.c') -o $exe
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $exe
exit $LASTEXITCODE
