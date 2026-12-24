# Builds (and with -Drive uploads) FANAHCOM's firmware for the Raspberry Pi Pico 2 W (design/pico2w-results.md).
# Copies the engine, the register machine, the link splitter and the HF32 simulator into fanahcom/src, compiles the
# Forth kernel (forth/tools/hf32.py, the Arty's image, kept in the flash), then the firmware with arduino-cli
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
Copy-Item -Force (Join-Path $mcu "forth\hf32sim.h") $src
Copy-Item -Force (Join-Path $mcu "forth\hf32sim.c") (Join-Path $src "hf32sim_c.h")

$forth = Join-Path $mcu "build\pico2w-forth"                                        # the kernel image, as the Arty's ARM loads it
New-Item -ItemType Directory -Force $forth | Out-Null
& python (Join-Path $root "forth\tools\hf32.py") build (Join-Path $root "forth\forth\kernel.fs") -o (Join-Path $forth "forth")
if ($LASTEXITCODE -ne 0) { throw "kernel build failed" }
Copy-Item -Force (Join-Path $forth "forth_image.h") $src

$out = Join-Path $mcu "build\pico2w-fanahcom"
$ErrorActionPreference = "Continue"                                                 # arduino-cli reports on stderr
& $Cli compile --fqbn $Fqbn --output-dir $out (Join-Path $here "fanahcom")
if ($LASTEXITCODE -ne 0) { throw "compile failed" }

# Core 1 must stay out of the flash (0x10000000 on): its sine table, and every function its loop reaches. The compiler
# may turn a plain loop into a call of memset or memcpy, so the calls are followed, not a list of names.
$bin = (Get-ChildItem (Join-Path $env:LOCALAPPDATA "Arduino15\packages\rp2040\tools\pqt-gcc\*\bin") | Select-Object -Last 1).FullName
$elf = Join-Path $out "fanahcom.ino.elf"
$sine = @(& (Join-Path $bin "arm-none-eabi-nm.exe") $elf | Where-Object { $_ -match ' ac_sine(\.|$)' })
if (-not $sine -or ($sine | Where-Object { $_ -notmatch '^20' })) { throw "the sine table is not in RAM ($sine)" }
$calls = @{}; $address = @{}; $name = $null
foreach ($line in & (Join-Path $bin "arm-none-eabi-objdump.exe") -d --no-show-raw-insn $elf) {
    if ($line -match '^([0-9a-f]{8}) <(.+)>:$') {
        $name = $Matches[2]; $address[$name] = $Matches[1]; $calls[$name] = New-Object System.Collections.Generic.List[string]
    } elseif ($name -and $line -match '\sb[a-z.]*\s.*?([0-9a-f]{8}) <([^>+]+)>') {
        $calls[$name].Add($Matches[2])                                              # a call, or a jump to another function
    } elseif ($name -and $line -match '\.word\s+0x(1[0-9a-f]{7})\b') {
        $calls[$name].Add("flash address 0x$($Matches[1])")                         # a table, or a veneer's target
    }
}
if (-not $address['_ZL6framesv']) { throw "core 1's loop (frames) is not in the symbol list" }
$seen = @{}; $todo = New-Object System.Collections.Generic.Stack[string]; $todo.Push('_ZL6framesv')
while ($todo.Count) {
    $f = $todo.Pop()
    if ($seen[$f]) { continue }
    $seen[$f] = $true
    if (-not $address[$f] -or $address[$f] -notmatch '^20') { throw "core 1 reaches $f in the flash" }
    foreach ($to in $calls[$f]) {
        if ($to -like 'flash address*') { throw "core 1: $f uses $to" }
        $todo.Push($to)
    }
}
"core 1 reaches $($seen.Count) functions, all in RAM: $(($seen.Keys | Sort-Object) -join ', ')"
if ($Drive) { Copy-Item (Join-Path $out "fanahcom.ino.uf2") ($Drive.TrimEnd('\') + '\') }
