# Portable installer: copy the player folder to LocalAppData and make a desktop shortcut.
param(
    [string]$Source = $PSScriptRoot,
    [string]$Destination = (Join-Path $env:LOCALAPPDATA "Blunder\DogWalkPlayer")
)

$ErrorActionPreference = "Stop"
if (-not (Test-Path (Join-Path $Source "engine_player.exe"))) {
    throw "engine_player.exe missing in $Source"
}

New-Item -ItemType Directory -Force -Path $Destination | Out-Null
$robocopy = Join-Path $env:SystemRoot "System32\robocopy.exe"
& $robocopy $Source $Destination /E /NFL /NDL /NJH /NJS /nc /ns /np | Out-Null
if ($LASTEXITCODE -ge 8) {
    throw "install copy failed: $LASTEXITCODE"
}

$desktop = [Environment]::GetFolderPath("Desktop")
$shortcutPath = Join-Path $desktop "DogWalk.lnk"
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = Join-Path $Destination "engine_player.exe"
$shortcut.WorkingDirectory = $Destination
$shortcut.WindowStyle = 1
$shortcut.Description = "DogWalk"
$shortcut.Save()
Write-Host "Installed to $Destination"
Write-Host "Shortcut $shortcutPath"
Write-Host "Double-click the shortcut: Slint menu first, then the world."
