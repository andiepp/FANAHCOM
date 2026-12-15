# Builds (and with -Port uploads) the stage 1 benchmark for the Teensy 4.1 (design/mcu-port.md, 11.1).
# Copies the engine, the simulator and the tables into bench/src, writes the kernel image and the Forth
# input, compiles with arduino-cli and PJRC's Teensy platform (teensy:avr), 600 MHz, -O2.
#
#   powershell -File mcu/bench/teensy41/build.ps1 -Cli <arduino-cli wrapper.ps1> [-Port <port>]
param(
    [Parameter(Mandatory = $true)][string]$Cli,
    [string]$Port = "",
    [string]$Fqbn = "teensy:avr:teensy41:speed=600,opt=o2std,usb=serial"
)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$mcu = Split-Path (Split-Path $here -Parent) -Parent
$src = Join-Path $here "bench\src"
New-Item -ItemType Directory -Force $src | Out-Null

Copy-Item -Force (Join-Path $mcu "engine\engine.c"), (Join-Path $mcu "engine\engine.h"), (Join-Path $mcu "engine\sine_table.h"),
    (Join-Path $mcu "forth\hf32sim.c"), (Join-Path $mcu "forth\hf32sim.h"), (Join-Path $mcu "bench\bench_tables.h") $src
python (Join-Path $here "make_inputs.py")
if ($LASTEXITCODE -ne 0) { throw "make_inputs.py failed" }

$out = Join-Path $mcu "build\teensy41"
& $Cli compile --fqbn $Fqbn --output-dir $out (Join-Path $here "bench")
if ($LASTEXITCODE -ne 0) { throw "compile failed" }
if ($Port) {
    & $Cli upload --fqbn $Fqbn -p $Port --input-dir $out (Join-Path $here "bench")
    if ($LASTEXITCODE -ne 0) { throw "upload failed" }
}
