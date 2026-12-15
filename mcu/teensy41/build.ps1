# Builds (and with -Port uploads) FANAHCOM's Teensy 4.1 firmware (design/mcu-port.md, stage 2).
# Copies the engine, the register machine and the link splitter into fanahcom/src, compiles with
# arduino-cli and PJRC's Teensy platform (teensy:avr), 600 MHz, -O2, USB serial.
#
#   powershell -File mcu/teensy41/build.ps1 -Cli <arduino-cli wrapper.ps1> [-Port <port>]
param(
    [Parameter(Mandatory = $true)][string]$Cli,
    [string]$Port = "",
    [string]$Fqbn = "teensy:avr:teensy41:speed=600,opt=o2std,usb=serial"
)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$mcu = Split-Path $here -Parent
$root = Split-Path $mcu -Parent
$src = Join-Path $here "fanahcom\src"
New-Item -ItemType Directory -Force $src | Out-Null

Copy-Item -Force (Join-Path $mcu "engine\engine.c"), (Join-Path $mcu "engine\engine.h"), (Join-Path $mcu "engine\sine_table.h"),
    (Join-Path $mcu "engine\machine.c"), (Join-Path $mcu "engine\machine.h"),
    (Join-Path $root "hybrid\sw\src\link.c"), (Join-Path $root "hybrid\sw\src\link.h") $src

$out = Join-Path $mcu "build\teensy41-fanahcom"
# arduino-cli reports on stderr ("Opening Teensy Loader..."): its exit code decides, not the stream
$ErrorActionPreference = "Continue"
& $Cli compile --fqbn $Fqbn --output-dir $out (Join-Path $here "fanahcom")
if ($LASTEXITCODE -ne 0) { throw "compile failed" }
if ($Port) {
    & $Cli upload --fqbn $Fqbn -p $Port --input-dir $out (Join-Path $here "fanahcom")
    if ($LASTEXITCODE -ne 0) { throw "upload failed" }
}
