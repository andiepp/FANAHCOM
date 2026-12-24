# Builds (and with -Drive uploads) the benchmark for the Raspberry Pi Pico 2 W (design/pico2w-results.md).
# Copies the engine, the simulator and the tables into bench/src, writes the kernel image, the Forth input and
# the PC's checksums, compiles with arduino-cli and the arduino-pico package (rp2040:rp2040).
# mcu/bench/bench_tables.h comes from mcu/tools/EngineVectors.
#
#   powershell -File mcu/bench/pico2w/build.ps1 -Cli <arduino-cli.exe> [-Gcc <gcc.exe>] [-Drive <X:>] [-Opt Optimize3]
#
# -Drive: the board's USB drive while it is in BOOTSEL mode.
param(
    [Parameter(Mandatory = $true)][string]$Cli,
    [string]$Gcc = "",
    [string]$Drive = "",
    [string]$Opt = "Optimize2",
    [int]$MHz = 150
)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$mcu = Split-Path (Split-Path $here -Parent) -Parent
$src = Join-Path $here "bench\src"
if (-not $Gcc) {
    $Gcc = (Get-Command gcc -ErrorAction SilentlyContinue).Source
    if (-not $Gcc) {
        $Gcc = Get-PSDrive -PSProvider FileSystem | ForEach-Object { Join-Path $_.Root 'Xilinx\Vivado\2023.2\tps\mingw\9.3.0\win64.o\nt\bin\gcc.exe' } |
            Where-Object { Test-Path $_ } | Select-Object -First 1
    }
    if (-not $Gcc) { throw "no gcc: give -Gcc <gcc.exe>" }
}
$env:PATH = (Split-Path $Gcc -Parent) + ";" + $env:PATH

$engine = Join-Path $mcu "engine"
Copy-Item -Force (Join-Path $engine "engine.h"), (Join-Path $engine "sine_table.h"), (Join-Path $mcu "forth\hf32sim.h"),
    (Join-Path $mcu "bench\bench_tables.h"), (Join-Path $here "check_script.h") $src
Copy-Item -Force (Join-Path $engine "engine.c") (Join-Path $src "engine_c.h")
Copy-Item -Force (Join-Path $mcu "forth\hf32sim.c") (Join-Path $src "hf32sim_c.h")
python (Join-Path $mcu "bench\teensy41\make_inputs.py") $src
if ($LASTEXITCODE -ne 0) { throw "make_inputs.py failed" }

$exe = Join-Path $mcu "build\pico2w_expect.exe"
& $Gcc -O2 -std=c99 -D__USE_MINGW_ANSI_STDIO=1 "-I$engine" "-I$(Join-Path $mcu 'bench')" -o $exe (Join-Path $engine "engine.c") (Join-Path $here "expect.c")
if ($LASTEXITCODE -ne 0) { throw "gcc failed" }
$expect = & $exe
if ($LASTEXITCODE -ne 0) { throw "pico2w_expect failed" }
[IO.File]::WriteAllLines((Join-Path $src "expect.h"), $expect)

$out = Join-Path $mcu "build\pico2w-$Opt-$MHz"
& $Cli compile --fqbn "rp2040:rp2040:rpipico2w:opt=$Opt,freq=$MHz" --output-dir $out (Join-Path $here "bench")
if ($LASTEXITCODE -ne 0) { throw "compile failed" }
if ($Drive) { Copy-Item (Join-Path $out "bench.ino.uf2") ($Drive.TrimEnd('\') + '\') }
