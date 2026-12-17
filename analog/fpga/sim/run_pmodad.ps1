# FANAHCOM: test T1 of design/pmod-ad1-da2.md, the PmodAD1/DA2 block against models of their chips.
#   .\analog\fpga\sim\run_pmodad.ps1 [-Td <ns>] [-Vivado <Vivado 2023.2 folder>]
# -Td is the A/D's delay after SCK's falling edge in the model (default 40 ns).
param([double]$Td = 40, [string]$Vivado)
$ErrorActionPreference = 'Stop'
$sim = $PSScriptRoot
$rtl = Resolve-Path "$sim\..\rtl"
if (-not $Vivado) { $Vivado = $env:XILINX_VIVADO }
if (-not $Vivado) {
    $Vivado = Get-PSDrive -PSProvider FileSystem | ForEach-Object { Join-Path $_.Root 'Xilinx\Vivado\2023.2' } |
        Where-Object { Test-Path (Join-Path $_ 'bin\xsim.bat') } | Select-Object -First 1
}
if (-not $Vivado) { throw 'Vivado not found: give -Vivado <installation folder> or set XILINX_VIVADO' }
$work = "$sim\build\pmodad"
New-Item -ItemType Directory -Force $work | Out-Null
Push-Location $work
try {
    $tdv = $Td.ToString([Globalization.CultureInfo]::InvariantCulture)
    # the launcher breaks "-d TD=40" at the "=": the delay goes in through a file read first
    Set-Content -Encoding ascii td.svh "``define TD $tdv"
    & "$Vivado\bin\xvlog.bat" -sv "td.svh" "$rtl\fanahcom_pmodad.v" "$sim\tb_pmodad.sv" -nolog
    if ($LASTEXITCODE) { throw 'xvlog failed' }
    & "$Vivado\bin\xelab.bat" tb_pmodad -s tb_pmodad -O3 -nolog -debug off
    if ($LASTEXITCODE) { throw 'xelab failed' }
    & "$Vivado\bin\xsim.bat" tb_pmodad -R -nolog
}
finally { Pop-Location }
