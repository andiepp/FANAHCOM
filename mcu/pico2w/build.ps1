# Builds (and with -Drive uploads) FANAHCOM's firmware for the Raspberry Pi Pico 2 W (design/pico2w-results.md).
# Copies the engine, the register machine and the link splitter into fanahcom/src, compiles with arduino-cli
# and the arduino-pico package (rp2040:rp2040), 150 MHz, -O2, then checks that nothing core 1 runs is in flash.
#
#   powershell -File mcu/pico2w/build.ps1 -Cli <arduino-cli.exe> [-Drive <X:>]
#
# -Drive: the board's USB drive while it is in BOOTSEL mode.
param(
    [Parameter(Mandatory = $true)][string]$Cli,
    [string]$Drive = "",
    [string]$Fqbn = "rp2040:rp2040:rpipico2w:opt=Optimize2,freq=150"
)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$mcu = Split-Path $here -Parent
$root = Split-Path $mcu -Parent
$src = Join-Path $here "fanahcom\src"
$engine = Join-Path $mcu "engine"

Copy-Item -Force (Join-Path $engine "engine.h"), (Join-Path $engine "sine_table.h"), (Join-Path $engine "machine.h"),
    (Join-Path $root "hybrid\sw\src\link.c"), (Join-Path $root "hybrid\sw\src\link.h") $src
Copy-Item -Force (Join-Path $engine "engine.c") (Join-Path $src "engine_c.h")       # arduino-cli takes .h along, not .inc
Copy-Item -Force (Join-Path $engine "machine.c") (Join-Path $src "machine_c.h")

$out = Join-Path $mcu "build\pico2w-fanahcom"
$ErrorActionPreference = "Continue"                                                 # arduino-cli reports on stderr
& $Cli compile --fqbn $Fqbn --output-dir $out (Join-Path $here "fanahcom")
if ($LASTEXITCODE -ne 0) { throw "compile failed" }

# core 1's code and tables: at 0x20000000 and above (RAM), never at 0x10000000 (flash)
$nm = Get-ChildItem (Join-Path $env:LOCALAPPDATA "Arduino15\packages\rp2040\tools\pqt-gcc\*\bin\arm-none-eabi-nm.exe") | Select-Object -Last 1
$symbols = & $nm.FullName (Join-Path $out "fanahcom.ino.elf")
foreach ($name in 'ac_frame', 'ac_mul_shr34', 'ac_sine', 'm_frame', 'm_write', 'm_read', '_ZL6framesv', 'ram_memset') {
    $found = @($symbols | Where-Object { $_ -match "^[0-9a-f]{8} \w $name(\.|`$)" })
    if (-not $found) { "note: $name has no symbol of its own (inlined)"; continue }
    if ($found | Where-Object { $_ -notmatch '^20' }) { throw "$name is in flash: core 1 must stay out of it ($found)" }
}
if ($Drive) { Copy-Item (Join-Path $out "fanahcom.ino.uf2") ($Drive.TrimEnd('\') + '\') }
