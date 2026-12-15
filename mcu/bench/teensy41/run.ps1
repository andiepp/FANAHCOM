# Runs the uploaded benchmark: sends 'b' on the Teensy's USB serial port and records its lines until DONE
# into mcu/build/bench-teensy41.txt.
#
#   powershell -File mcu/bench/teensy41/run.ps1 -Port <COMn> [-TimeoutSeconds 300]
param(
    [Parameter(Mandatory = $true)][string]$Port,
    [int]$TimeoutSeconds = 300
)
$ErrorActionPreference = "Stop"
$mcu = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$file = Join-Path $mcu "build\bench-teensy41.txt"
$sp = New-Object System.IO.Ports.SerialPort $Port, 115200
$sp.ReadTimeout = 1000
$sp.DtrEnable = $true
$sp.Open()
try {
    Start-Sleep -Milliseconds 500
    $sp.DiscardInBuffer()
    $sp.Write("b")
    $lines = New-Object System.Collections.Generic.List[string]
    $end = (Get-Date).AddSeconds($TimeoutSeconds)
    while ((Get-Date) -lt $end) {
        try { $l = $sp.ReadLine().TrimEnd("`r") } catch [System.TimeoutException] { continue }
        $lines.Add($l)
        $l
        if ($l -eq "DONE") { break }
    }
    [IO.File]::WriteAllLines($file, $lines)
    "-> $file"
} finally {
    $sp.Close()
}
