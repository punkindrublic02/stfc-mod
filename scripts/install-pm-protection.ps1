param(
    [string]$InstallDirectory = (Join-Path (Split-Path $PSScriptRoot -Parent) 'build/windows/x64/releasedbg')
)

$ErrorActionPreference = 'Stop'
$workspaceRoot = Split-Path $PSScriptRoot -Parent
$stagedDll = Join-Path $workspaceRoot 'build/windows/x64/pm-protection/version.dll'
$installRoot = (Resolve-Path -LiteralPath $InstallDirectory).Path
$destinationDll = Join-Path $installRoot 'version.dll'

if (-not (Test-Path -LiteralPath $stagedDll -PathType Leaf)) {
    throw 'The staged PM Protection DLL has not been built.'
}
if (-not (Test-Path -LiteralPath (Join-Path $installRoot 'prime.exe') -PathType Leaf)) {
    throw 'The installation directory does not contain prime.exe.'
}
if (Get-Process -Name prime -ErrorAction SilentlyContinue) {
    throw 'Close Star Trek Fleet Command before installing PM Protection. No files were changed.'
}

if (Test-Path -LiteralPath $destinationDll -PathType Leaf) {
    $backupPath = Join-Path $installRoot ('version.before-pm-protection.' + (Get-Date -Format 'yyyyMMdd-HHmmssfff') + '.dll')
    Copy-Item -LiteralPath $destinationDll -Destination $backupPath
    Write-Host "Previous DLL backed up to $backupPath"
}
Copy-Item -LiteralPath $stagedDll -Destination $destinationDll -Force
if ((Get-FileHash -LiteralPath $stagedDll).Hash -ne (Get-FileHash -LiteralPath $destinationDll).Hash) {
    throw 'DLL verification failed. Restore the backed-up DLL before starting the game.'
}
Write-Host 'PM Protection installed. Start the game, press Insert, and open PM Protection.'
