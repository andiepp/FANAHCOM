# The C engine against FANACOM's model on the PC (design/mcu-port.md, stages 1 and 2):
# writes the vectors with mcu/tools/EngineVectors, builds the C engine with Vivado's MinGW gcc and
# compares every frame; then the register machine (machine.c) against the vectors of
# analog/tools/RtlVectors --software, as BoardCheck replays them on the board.
#
#   powershell -File mcu/engine/test/run_tests.ps1 [-Gcc <gcc.exe>] [-NoVectors]
param(
    [string]$Gcc = "",
    [switch]$NoVectors
)
$ErrorActionPreference = "Stop"
$mcu = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$build = Join-Path $mcu "build"
New-Item -ItemType Directory -Force $build | Out-Null

if (-not $Gcc) {
    # gcc on the PATH, else the MinGW that comes with Vivado 2023.2 on any drive (as hybrid/sw/test)
    $Gcc = (Get-Command gcc -ErrorAction SilentlyContinue).Source
    if (-not $Gcc) {
        $Gcc = Get-PSDrive -PSProvider FileSystem | ForEach-Object { Join-Path $_.Root 'Xilinx\Vivado\2023.2\tps\mingw\9.3.0\win64.o\nt\bin\gcc.exe' } |
            Where-Object { Test-Path $_ } | Select-Object -First 1
    }
    if (-not $Gcc) { throw "no gcc: give -Gcc <gcc.exe>" }
}
$env:PATH = (Split-Path $Gcc -Parent) + ";" + $env:PATH

$root = Split-Path $mcu -Parent
if (-not $NoVectors) {
    & dotnet run -c Release --project (Join-Path $mcu "tools\EngineVectors")
    if ($LASTEXITCODE -ne 0) { throw "EngineVectors failed" }
    & dotnet run -c Release --project (Join-Path $root "analog\tools\RtlVectors") -- --software
    if ($LASTEXITCODE -ne 0) { throw "RtlVectors failed" }
}

$exe = Join-Path $build "vectors_test.exe"
$engine = Join-Path $mcu "engine"
& $Gcc -O2 -std=c99 -D__USE_MINGW_ANSI_STDIO=1 -Wall -Wextra -o $exe (Join-Path $engine "engine.c") (Join-Path $engine "test\vectors_test.c")
if ($LASTEXITCODE -ne 0) { throw "gcc failed" }
& $exe (Join-Path $build "vectors\vectors.lst")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$exe = Join-Path $build "machine_test.exe"
& $Gcc -O2 -std=c99 -D__USE_MINGW_ANSI_STDIO=1 -Wall -Wextra -o $exe (Join-Path $engine "engine.c") (Join-Path $engine "machine.c") (Join-Path $engine "test\machine_test.c")
if ($LASTEXITCODE -ne 0) { throw "gcc failed" }
# the list names the files from the repository root
Push-Location (Join-Path $root "analog")
try { & $exe "fpga\sim\vectors_software\vectors.lst" } finally { Pop-Location }
exit $LASTEXITCODE
