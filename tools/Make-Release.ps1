# FANAHCOM: makes the release archives in release/:
#   FANAHCOM-IDE-<version>-win-x64.zip  FANAHCOM.exe (self-contained, no .NET installation needed),
#                                       FANAHCOM-Manual.pdf (the user manual, F1),
#                                       python\fanahcom (the package), examples\, README.txt
#   FANAHCOM-Board-<version>.zip        BOOT.bin for the Arty Z7-20's QSPI flash, fsbl.elf,
#                                       program_flash.ps1, README.txt
#   FANAHCOM-Board-PYNQ-Z2-<version>.zip  the same for the TUL PYNQ-Z2 (design/pynq-z2.md)
#   FANAHCOM-Board-Teensy41-<version>.zip  fanahcom.hex for the PJRC Teensy 4.1 (design/mcu-port.md), README.txt
#   FANAHCOM-Board-Pico2W-<version>.zip    fanahcom.uf2 for the Raspberry Pi Pico 2 W (design/pico2w-results.md), README.txt,
#                                       THIRD-PARTY.txt
#   FANAHCOM-Manual-<version>.pdf
# Usage (from the FANAHCOM folder): .\tools\Make-Release.ps1
# Needs both boot images (hybrid/sw/build_boot.ps1, and with -Board pynq-z2), the Teensy's firmware
# (mcu/teensy41/build.ps1), the Pico 2 W's (mcu/pico2w/build.ps1) and the manual (tools/Build-Manual.py).
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$proj = Join-Path $root 'analog\ide\AnalogComputer.Ide\AnalogComputer.Ide.csproj'
$full = ([xml](Get-Content $proj)).Project.PropertyGroup.Version | Where-Object { $_ } | Select-Object -First 1
$version = $full -replace '\.0$', ''                    # 1.0.0 -> 1.0
$out = Join-Path $root 'release'
$manual = Join-Path $root 'docs\Manual.pdf'
$boot = Join-Path $root 'hybrid\build\boot'
$bootPynq = Join-Path $root 'hybrid\build\pynq-z2\boot'
$teensyHex = Join-Path $root 'mcu\build\teensy41-fanahcom\fanahcom.ino.hex'
$pico = Join-Path $root 'mcu\build\pico2w-fanahcom'
if ((Get-Content (Join-Path $root 'mcu\pico2w\fanahcom\fanahcom.h') -Raw) -notmatch 'FIRMWARE_VERSION "([\d.]+)"') { throw 'no FIRMWARE_VERSION in fanahcom.h' }
$picoFirmware = $Matches[1]
# the boot images' firmware number, for their README: from the firmware's source
$analogH = Get-Content (Join-Path $root 'hybrid\sw\src\analog.h') -Raw
if ($analogH -notmatch 'ANALOG_FIRMWARE_MAJOR\s+(\d+)') { throw 'no ANALOG_FIRMWARE_MAJOR in analog.h' }
$firmware = $Matches[1]
if ($analogH -notmatch 'ANALOG_FIRMWARE_MINOR\s+(\d+)') { throw 'no ANALOG_FIRMWARE_MINOR in analog.h' }
$firmware += '.' + $Matches[1]
foreach ($f in $manual, (Join-Path $boot 'BOOT.bin'), (Join-Path $boot 'fsbl.elf'),
               (Join-Path $bootPynq 'BOOT.bin'), (Join-Path $bootPynq 'fsbl.elf'), $teensyHex,
               (Join-Path $pico 'fanahcom.ino.uf2'), (Join-Path $pico 'THIRD-PARTY.txt')) {
    if (-not (Test-Path $f)) { throw "missing $f" }
}
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory $out | Out-Null

# the IDE: one self-contained exe (WPF cannot be trimmed), compressed; the Python package beside it
$ide = Join-Path $out 'ide'
dotnet publish $proj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true `
    -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true -p:DebugType=none -o $ide | Out-Host
if ($LASTEXITCODE) { throw 'publish failed' }
if (-not (Test-Path (Join-Path $ide 'python\fanahcom\__init__.py'))) { throw 'the Python package is not beside the exe' }
if (-not (Test-Path (Join-Path $ide 'FANAHCOM-Manual.pdf'))) { Copy-Item $manual (Join-Path $ide 'FANAHCOM-Manual.pdf') }   # the build copies it
$ex = New-Item -ItemType Directory (Join-Path $ide 'examples')
Get-ChildItem (Join-Path $root 'examples') -File | Where-Object { $_.Extension -in '.acpatch', '.fs', '.py' } |
    Copy-Item -Destination $ex
@"
FANAHCOM $version, the FPGA hybrid computer: the IDE for Windows 10/11 (64 bit)

Start FANAHCOM.exe; it needs no installation. F1 opens the manual (FANAHCOM-Manual.pdf),
in the IDE and in its Forth window. The board needs FANAHCOM in its flash
(FANAHCOM-Board-$version.zip for the Arty Z7-20, FANAHCOM-Board-PYNQ-Z2-$version.zip for the
PYNQ-Z2, FANAHCOM-Board-Teensy41-$version.zip for the Teensy 4.1, FANAHCOM-Board-Pico2W-$version.zip
for the Raspberry Pi Pico 2 W).

python\fanahcom  the Python package; the IDE's Python window uses it from here. For scripts
                 outside the IDE: put this python folder on PYTHONPATH (needs numpy).
examples         the examples: patches (.acpatch), Forth programs (.fs), Python (.py)

https://github.com/andiepp/FANAHCOM - Dr. Andreas Eppinger - MIT licence
"@ | Set-Content -Encoding utf8 (Join-Path $ide 'README.txt')
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $ide 'LICENSE.txt')
Compress-Archive -Path (Join-Path $ide '*') -DestinationPath (Join-Path $out "FANAHCOM-IDE-$version-win-x64.zip")

# the boards: one archive each, the boot image with the script that writes it
function New-BoardArchive([string]$From, [string]$Folder, [string]$Zip, [string]$Readme) {
    $dir = New-Item -ItemType Directory (Join-Path $out $Folder)
    Copy-Item (Join-Path $From 'BOOT.bin'), (Join-Path $From 'fsbl.elf'), (Join-Path $root 'hybrid\sw\program_flash.ps1') $dir
    $hash = (Get-FileHash (Join-Path $From 'BOOT.bin') -Algorithm SHA256).Hash
    ($Readme + @"


BOOT.bin SHA-256: $hash
https://github.com/andiepp/FANAHCOM - Dr. Andreas Eppinger - MIT licence
"@) | Set-Content -Encoding utf8 (Join-Path $dir 'README.txt')
    Compress-Archive -Path (Join-Path $dir '*') -DestinationPath (Join-Path $out $Zip)
}

New-BoardArchive $boot 'board' "FANAHCOM-Board-$version.zip" @"
FANAHCOM $version for the Digilent Arty Z7-20: firmware $firmware

BOOT.bin holds the FPGA design (the analog machine, two HF32 Forth cores, the hybrid link)
and the ARM program.

Analog inputs and outputs down to DC: a Digilent PmodAD1 in the lower row of JA and a PmodDA2 in
the lower row of JB. Line in and line out: a Pmod I2S2 on JA instead (its jumper JP1 in SLV). After
every power-up run ja-line in the Forth window BEFORE plugging the I2S2 in, and never run it with
the PmodAD1 on JA (user manual, section 10.6).

To write BOOT.bin into the board's QSPI flash, with nothing plugged into JA and JB:

1. Jumper JP4 on JTAG, the PROG/UART USB port connected, the board switched on.
2. PowerShell in this folder: .\program_flash.ps1
   (needs AMD Vitis 2023.2; -Vitis <Vitis folder>\bin if it is not found). About 2-3 minutes.
3. Jumper JP4 on QSPI, switch the board off and on: LD0 lights, FANAHCOM runs.

The saved Forth sources and the startup patch in the flash are kept.
"@

New-BoardArchive $bootPynq 'board-pynq-z2' "FANAHCOM-Board-PYNQ-Z2-$version.zip" @"
FANAHCOM $version for the TUL PYNQ-Z2: firmware $firmware

BOOT.bin holds the FPGA design (the analog machine, two HF32 Forth cores, the hybrid link)
and the ARM program, built for the PYNQ-Z2.

Analog inputs and outputs down to DC: a Digilent PmodAD1 in the lower row of JA and a PmodDA2 in
the lower row of JB. Line in and line out: a Pmod I2S2 on JA instead (its jumper JP1 in SLV). After
every power-up run ja-line in the Forth window BEFORE plugging the I2S2 in, and never run it with
the PmodAD1 on JA (user manual, section 10.6).

With a module on JA leave the Raspberry Pi header free, it shares JA's pins. The PYNQ-Z2 has no PWM
audio output, no analog inputs A6..A11 and no pins 26, 27 (user manual, section 2.3).

To write BOOT.bin into the board's QSPI flash, with nothing plugged into JA and JB:

1. Jumper JP1 on JTAG, the PROG/UART USB port connected, the board switched on. A Linux on the
   microSD card should be shut down before the board is switched off.
2. PowerShell in this folder: .\program_flash.ps1 -Board pynq-z2
   (needs AMD Vitis 2023.2; -Vitis <Vitis folder>\bin if it is not found). About 2-3 minutes.
3. Jumper JP1 on QSPI, switch the board off and on: LD0 lights, FANAHCOM runs.
   With JP1 on SD the board starts from the microSD card instead, which FANAHCOM leaves alone.

The saved Forth sources and the startup patch in the flash are kept.
"@

# the Teensy 4.1: its firmware for the Teensy Loader
$dir = New-Item -ItemType Directory (Join-Path $out 'board-teensy41')
Copy-Item $teensyHex (Join-Path $dir 'fanahcom.hex')
$hash = (Get-FileHash (Join-Path $dir 'fanahcom.hex') -Algorithm SHA256).Hash
@"
FANAHCOM $version for the PJRC Teensy 4.1: firmware 3.1

fanahcom.hex holds the analog machine in software, one HF32 Forth core and the USB link
(user manual, section 11.2). To write it into the Teensy:

1. Start the Teensy Loader (free from PJRC, also part of Teensyduino).
2. File -> Open HEX File: fanahcom.hex.
3. Connect the Teensy by USB and press the white button on the board: the loader writes the
   firmware and restarts the Teensy, which then runs FANAHCOM.

A saved Forth source and a stored startup patch stay in the flash. All pins are 3.3 V; none is
5 V tolerant.

fanahcom.hex SHA-256: $hash
https://github.com/andiepp/FANAHCOM - Dr. Andreas Eppinger - MIT licence
"@ | Set-Content -Encoding utf8 (Join-Path $dir 'README.txt')
Compress-Archive -Path (Join-Path $dir '*') -DestinationPath (Join-Path $out "FANAHCOM-Board-Teensy41-$version.zip")

# the Pico 2 W: its firmware, copied onto the board as onto a USB stick
$dir = New-Item -ItemType Directory (Join-Path $out 'board-pico2w')
Copy-Item (Join-Path $pico 'fanahcom.ino.uf2') (Join-Path $dir 'fanahcom.uf2')
Copy-Item (Join-Path $pico 'THIRD-PARTY.txt') $dir
$hash = (Get-FileHash (Join-Path $dir 'fanahcom.uf2') -Algorithm SHA256).Hash
@"
FANAHCOM $version for the Raspberry Pi Pico 2 W: firmware $picoFirmware

fanahcom.uf2 holds the analog machine in software, one HF32 Forth core, the USB link and the
WiFi link (user manual, sections 2.6 and 11.3). To load it:

1. Unplug the Pico.
2. Hold its button BOOTSEL down, plug the USB cable in, let the button go: a drive named RP2350
   appears.
3. Copy fanahcom.uf2 onto that drive. The board restarts and runs FANAHCOM.

In the IDE: Machine -> Board on its serial port. For WiFi: Machine -> Pico 2 W by WiFi ...

A stored WiFi network, startup patch and Forth source stay in the flash. No pin may get more than
3.3 V or a negative voltage; the scope outputs need a filter of 1 kOhm and 100 nF each.
THIRD-PARTY.txt has the licences of the libraries in the firmware.

fanahcom.uf2 SHA-256: $hash
https://github.com/andiepp/FANAHCOM - Dr. Andreas Eppinger - MIT licence
"@ | Set-Content -Encoding utf8 (Join-Path $dir 'README.txt')
Compress-Archive -Path (Join-Path $dir '*') -DestinationPath (Join-Path $out "FANAHCOM-Board-Pico2W-$version.zip")

Copy-Item $manual (Join-Path $out "FANAHCOM-Manual-$version.pdf")
Get-ChildItem $out -File | Format-Table Name, Length
