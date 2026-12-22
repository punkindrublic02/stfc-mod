param([switch]$NoBrowser)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$url = 'http://127.0.0.1:8788'
$running = $false
try {
    $state = Invoke-RestMethod "$url/api/state" -TimeoutSec 2
    if ($state.app -ne 'stfc-desktop-companion') { throw 'Port 8788 belongs to another application.' }
    $running = $true
} catch {
    if (Get-NetTCPConnection -State Listen -LocalPort 8788 -ErrorAction SilentlyContinue) {
        throw 'Port 8788 is occupied. The companion was not started.'
    }
}
if (-not $running) {
    $node = (Get-Command node -ErrorAction Stop).Source
    $build = Join-Path $root 'build'
    New-Item -ItemType Directory -Path $build -Force | Out-Null
    Start-Process -FilePath $node -ArgumentList 'server.mjs' -WorkingDirectory (Join-Path $root 'desktop') `
        -WindowStyle Hidden -RedirectStandardOutput (Join-Path $build 'desktop-server.log') `
        -RedirectStandardError (Join-Path $build 'desktop-server.err.log') | Out-Null
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        Start-Sleep -Milliseconds 250
        try {
            $state = Invoke-RestMethod "$url/api/state" -TimeoutSec 1
            if ($state.app -eq 'stfc-desktop-companion') { $running = $true; break }
        } catch { }
    }
    if (-not $running) { throw 'Desktop service did not start. Check build/desktop-server.err.log.' }
}
if (-not $NoBrowser) { Start-Process $url }
Write-Host "Desktop companion ready: $url"
