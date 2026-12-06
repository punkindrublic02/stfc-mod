param(
    [switch]$WithTruthApi,
    [switch]$WithMcp,
    [switch]$NoNowPlaying,
    [string]$DbPath,
    [int]$OverlayPort = 8088
)

$ErrorActionPreference = "Stop"

$Repo = Resolve-Path (Join-Path $PSScriptRoot "..")
$Python = "python"
$NowPlayingPath = Join-Path $Repo "mods\db\now_playing.txt"
$LatestBattlePath = Join-Path $Repo "mods\db\latest_battle.txt"

if ([string]::IsNullOrWhiteSpace($DbPath)) {
    if (-not [string]::IsNullOrWhiteSpace($env:STFC_DB_PATH)) {
        $DbPath = $env:STFC_DB_PATH
    } else {
        $DbPath = "C:\Database\combatlogs.db"
    }
}

function Start-StackProcess {
    param(
        [string]$Title,
        [string]$Command,
        [string]$WorkingDirectory
    )

    Start-Process powershell -WorkingDirectory $WorkingDirectory -ArgumentList @(
        "-NoExit",
        "-ExecutionPolicy", "Bypass",
        "-Command",
        "& { `$Host.UI.RawUI.WindowTitle = '$Title'; $Command }"
    )
}

function Test-PortFree {
    param([int]$Port)
    -not (Get-NetTCPConnection -LocalAddress 127.0.0.1 -LocalPort $Port -ErrorAction SilentlyContinue)
}

Write-Host "STFC stream stack" -ForegroundColor Cyan
Write-Host "Repo: $Repo"
Write-Host "DB:   $DbPath"
Write-Host "Overlay port: $OverlayPort"

if (-not (Test-Path $DbPath)) {
    Write-Host "Warning: DB not found at $DbPath" -ForegroundColor Yellow
}

if (Test-PortFree $OverlayPort) {
    Start-StackProcess `
        -Title "STFC OBS Overlay :$OverlayPort" `
        -WorkingDirectory $Repo `
        -Command "`$env:STFC_DB_PATH=`"$DbPath`"; `$env:STFC_NOW_PLAYING_PATH=`"$NowPlayingPath`"; `$env:STFC_LATEST_BATTLE_PATH=`"$LatestBattlePath`"; $Python -m uvicorn --app-dir `"$Repo`" mods.db.browseroverlay:app --host 127.0.0.1 --port $OverlayPort --log-level warning"
    Write-Host "Started OBS browser overlay on http://127.0.0.1:$OverlayPort/overlay"
} else {
    Write-Host "Overlay port $OverlayPort is already in use; leaving it alone." -ForegroundColor Yellow
}

if (-not $NoNowPlaying) {
    Start-StackProcess `
        -Title "STFC iTunes Now Playing" `
        -WorkingDirectory $Repo `
        -Command "$Python mods\db\itunes.py --out `"$NowPlayingPath`""
    Write-Host "Started iTunes now-playing writer."
}

if ($WithTruthApi) {
    if (Test-PortFree 8083) {
        Start-StackProcess `
            -Title "STFC Truth API :8083" `
            -WorkingDirectory $Repo `
            -Command "`$env:STFC_DB_PATH=`"$DbPath`"; $Python mods\db\hybrid_server.py"
        Write-Host "Started truth API on http://127.0.0.1:8083/status"
    } else {
        Write-Host "Truth API port 8083 is already in use; leaving it alone." -ForegroundColor Yellow
    }
}

if ($WithMcp) {
    if (Test-PortFree 8084) {
        $ToolsDir = Join-Path $Repo "mods\db\stfc_tools"
        Start-StackProcess `
            -Title "STFC MCP Tools :8084" `
            -WorkingDirectory $ToolsDir `
            -Command "`$env:STFC_DB_PATH=`"$DbPath`"; $Python app.py"
        Write-Host "Started MCP tools on http://127.0.0.1:8084"
    } else {
        Write-Host "MCP port 8084 is already in use; leaving it alone." -ForegroundColor Yellow
    }
}

Write-Host ""
Write-Host "OBS browser source: http://127.0.0.1:$OverlayPort/overlay"
Write-Host "Overlay health:     http://127.0.0.1:$OverlayPort/health"
Write-Host "OBS text file source: $NowPlayingPath"
