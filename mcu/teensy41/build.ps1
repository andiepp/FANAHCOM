# Builds (and with -Port uploads) FANAHCOM's Teensy 4.1 firmware (design/mcu-port.md, stages 2 to 4).
# Copies the engine, the register machine, the link splitter and the HF32 simulator into fanahcom/src,
# compiles the Forth kernel (forth/tools/hf32.py, the Arty's image, kept in the program flash), then the
# firmware with arduino-cli and PJRC's Teensy platform (teensy:avr), 600 MHz, -O2, USB serial.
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
    (Join-Path $root "hybrid\sw\src\link.c"), (Join-Path $root "hybrid\sw\src\link.h"),
    (Join-Path $mcu "forth\hf32sim.c"), (Join-Path $mcu "forth\hf32sim.h") $src

# the kernel image, as the Arty's ARM loads it; PROGMEM keeps its 36 KB out of RAM
$forth = Join-Path $mcu "build\teensy41-forth"
New-Item -ItemType Directory -Force $forth | Out-Null
& python (Join-Path $root "forth\tools\hf32.py") build (Join-Path $root "forth\forth\kernel.fs") -o (Join-Path $forth "forth")
if ($LASTEXITCODE -ne 0) { throw "kernel build failed" }
$image = (Get-Content -Raw (Join-Path $forth "forth_image.h")) -replace 'static const unsigned int forth_image', 'PROGMEM static const unsigned int forth_image'
[IO.File]::WriteAllText((Join-Path $src "forth_image.h"), $image)

$out = Join-Path $mcu "build\teensy41-fanahcom"
# arduino-cli reports on stderr ("Opening Teensy Loader..."): its exit code decides, not the stream
$ErrorActionPreference = "Continue"
& $Cli compile --fqbn $Fqbn --output-dir $out (Join-Path $here "fanahcom")
if ($LASTEXITCODE -ne 0) { throw "compile failed" }
if ($Port) {
    & $Cli upload --fqbn $Fqbn -p $Port --input-dir $out (Join-Path $here "fanahcom")
    if ($LASTEXITCODE -ne 0) { throw "upload failed" }
}
