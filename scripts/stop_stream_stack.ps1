param(
    [int[]]$Ports = @(8088, 8083, 8084)
)

$ErrorActionPreference = "Stop"

foreach ($port in $Ports) {
    $listeners = Get-NetTCPConnection -LocalAddress 127.0.0.1 -LocalPort $port -ErrorAction SilentlyContinue
    foreach ($listener in $listeners) {
        $proc = Get-Process -Id $listener.OwningProcess -ErrorAction SilentlyContinue
        if ($proc -and $proc.ProcessName -eq "python") {
            Stop-Process -Id $proc.Id -Force
            Write-Host "Stopped python process $($proc.Id) on port $port"
        } elseif ($proc) {
            Write-Host "Port $port is owned by $($proc.ProcessName) ($($proc.Id)); leaving it alone." -ForegroundColor Yellow
        }
    }
}

$pythonCommands = Get-CimInstance Win32_Process -Filter "Name = 'python.exe'" |
    Where-Object {
        $_.CommandLine -match "mods\\db\\itunes\.py" -or
        $_.CommandLine -match "mods/db/itunes\.py"
    }

foreach ($process in $pythonCommands) {
    Stop-Process -Id $process.ProcessId -Force
    Write-Host "Stopped iTunes now-playing writer $($process.ProcessId)"
}
