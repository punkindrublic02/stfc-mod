param([switch]$ReplayRecent)
$ErrorActionPreference = 'Stop'
$workspaceRoot = Split-Path $PSScriptRoot -Parent
$runtimeRoot = Join-Path $workspaceRoot 'build/windows/x64/releasedbg'
$stagedDll = Join-Path $workspaceRoot 'build/windows/x64/journal-protobuf/version.dll'
$destination = Join-Path $runtimeRoot 'version.dll'
if (Get-Process -Name prime -ErrorAction SilentlyContinue) {
    throw 'Close Star Trek Fleet Command before installing. No files were changed.'
}
if (-not (Test-Path -LiteralPath $stagedDll -PathType Leaf)) { throw 'Staged journal-sync DLL is missing.' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmssfff'
if (Test-Path -LiteralPath $destination -PathType Leaf) {
    Copy-Item -LiteralPath $destination -Destination (Join-Path $runtimeRoot "version.before-journal-sync.$stamp.dll")
}
Copy-Item -LiteralPath $stagedDll -Destination $destination -Force
if ((Get-FileHash -LiteralPath $stagedDll).Hash -ne (Get-FileHash -LiteralPath $destination).Hash) {
    throw 'Installed DLL verification failed.'
}
if ($ReplayRecent) {
    $cache = Join-Path $runtimeRoot 'patch_battlelogs_sent.json'
    if (Test-Path -LiteralPath $cache -PathType Leaf) {
        Move-Item -LiteralPath $cache -Destination (Join-Path $runtimeRoot "patch_battlelogs_sent.before-journal-sync.$stamp.json")
    }
    Write-Host 'Recent-battle cache archived. Opening battle history will requeue recent IDs, including previously uploaded battles.'
}
Write-Host 'Journal sync update installed and verified. Restart the game.'
