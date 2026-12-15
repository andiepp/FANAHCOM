# FANAHCOM: makes the release archives in release/:
#   FANAHCOM-IDE-<version>-win-x64.zip  FANAHCOM.exe (self-contained, no .NET installation needed),
#                                       Manual.pdf (the IDE's manual, F1), FANAHCOM-Manual.pdf,
#                                       python\fanahcom (the package), examples\, README.txt
#   FANAHCOM-Board-<version>.zip        BOOT.bin for the Arty Z7-20's QSPI flash, fsbl.elf,
#                                       program_flash.ps1, README.txt
#   FANAHCOM-Manual-<version>.pdf
# Usage (from the FANAHCOM folder): .\tools\Make-Release.ps1
# Needs the boot image (hybrid/sw/build_boot.ps1) and the manuals (tools/Build-Manual.py,
# analog/tools/Build-Manual.py).
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$proj = Join-Path $root 'analog\ide\AnalogComputer.Ide\AnalogComputer.Ide.csproj'
$full = ([xml](Get-Content $proj)).Project.PropertyGroup.Version | Where-Object { $_ } | Select-Object -First 1
$version = $full -replace '\.0$', ''                    # 1.0.0 -> 1.0
$out = Join-Path $root 'release'
$manual = Join-Path $root 'docs\Manual.pdf'
$ideManual = Join-Path $root 'analog\docs\Manual.pdf'
$boot = Join-Path $root 'hybrid\build\boot'
foreach ($f in $manual, $ideManual, (Join-Path $boot 'BOOT.bin'), (Join-Path $boot 'fsbl.elf')) {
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
Copy-Item $ideManual (Join-Path $ide 'Manual.pdf')
Copy-Item $manual (Join-Path $ide 'FANAHCOM-Manual.pdf')
$ex = New-Item -ItemType Directory (Join-Path $ide 'examples')
Get-ChildItem (Join-Path $root 'examples') -File | Where-Object { $_.Extension -in '.acpatch', '.fs', '.py' } |
    Copy-Item -Destination $ex
@"
FANAHCOM $version, the FPGA hybrid computer: the IDE for Windows 10/11 (64 bit)

Start FANAHCOM.exe; it needs no installation. F1 opens the IDE's manual (Manual.pdf),
FANAHCOM-Manual.pdf is FANAHCOM's own manual. The board needs FANAHCOM in its flash
(FANAHCOM-Board-$version.zip).

python\fanahcom  the Python package; the IDE's Python window uses it from here. For scripts
                 outside the IDE: put this python folder on PYTHONPATH (needs numpy).
examples         the three examples: patches (.acpatch), Forth programs (.fs), Python (.py)

https://github.com/andiepp/FANAHCOM - Dr. Andreas Eppinger - MIT licence
"@ | Set-Content -Encoding utf8 (Join-Path $ide 'README.txt')
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $ide 'LICENSE.txt')
Compress-Archive -Path (Join-Path $ide '*') -DestinationPath (Join-Path $out "FANAHCOM-IDE-$version-win-x64.zip")

# the board
$board = New-Item -ItemType Directory (Join-Path $out 'board')
Copy-Item (Join-Path $boot 'BOOT.bin'), (Join-Path $boot 'fsbl.elf'), (Join-Path $root 'hybrid\sw\program_flash.ps1') $board
$hash = (Get-FileHash (Join-Path $boot 'BOOT.bin') -Algorithm SHA256).Hash
@"
FANAHCOM $version for the Digilent Arty Z7-20: firmware 2.1

BOOT.bin holds the FPGA design (the analog machine, two HF32 Forth cores, the hybrid link)
and the ARM program. Line in and line out need a Digilent Pmod I2S2 on header JA (jumper JP1 in
SLV). To write it into the board's QSPI flash:

1. Jumper JP4 on JTAG, the PROG/UART USB port connected, the board switched on.
2. PowerShell in this folder: .\program_flash.ps1
   (needs AMD Vitis 2023.2; -Vitis <Vitis folder>\bin if it is not found). About 2-3 minutes.
3. Jumper JP4 on QSPI, switch the board off and on: LD0 lights, FANAHCOM runs.

The saved Forth sources and the startup patch in the flash are kept.

BOOT.bin SHA-256: $hash
https://github.com/andiepp/FANAHCOM - Dr. Andreas Eppinger - MIT licence
"@ | Set-Content -Encoding utf8 (Join-Path $board 'README.txt')
Compress-Archive -Path (Join-Path $board '*') -DestinationPath (Join-Path $out "FANAHCOM-Board-$version.zip")

Copy-Item $manual (Join-Path $out "FANAHCOM-Manual-$version.pdf")
Get-ChildItem $out -File | Format-Table Name, Length
