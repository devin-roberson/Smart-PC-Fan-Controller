param(
    [string]$Port = 'COM3'
)

$ErrorActionPreference = 'Stop'
$baudRate = 9600
$serial = [System.IO.Ports.SerialPort]::new($Port, $baudRate, 'None', 8, 'One')
$serial.ReadTimeout = 2500
try {
    $serial.Open()
    Write-Host "Fan controller on $Port at $baudRate baud. Press Ctrl+C to stop."
    while ($true) {
        try {
            $line = $serial.ReadLine().Trim()
        } catch [System.TimeoutException] {
            continue
        }
        if ($line.StartsWith('Temp: ')) {
            Write-Host ("{0:HH:mm:ss}  {1}" -f [DateTime]::Now, $line)
        }
    }
} finally {
    $serial.Dispose()
}
