# Portable per-user installer: copies the DogWalk Player bundle to
# %LOCALAPPDATA%\Blunder\DogWalkPlayer and creates Desktop + Start Menu shortcuts.
param(
    [string]$Source = $PSScriptRoot,
    [string]$Destination = (Join-Path $env:LOCALAPPDATA "Blunder\DogWalkPlayer")
)

$ErrorActionPreference = "Stop"

$required = @(
    "engine_player.exe",
    "blunder_engine_core.dll",
    "blunder_engine_c.dll",
    "player.json",
    "engine\shaders\deferred_lighting.slang"
)
foreach ($rel in $required) {
    if (-not (Test-Path (Join-Path $Source $rel))) {
        throw "Required package file missing in ${Source}: $rel"
    }
}

New-Item -ItemType Directory -Force -Path $Destination | Out-Null
$robocopy = Join-Path $env:SystemRoot "System32\robocopy.exe"
& $robocopy $Source $Destination /E /NFL /NDL /NJH /NJS /nc /ns /np | Out-Null
if ($LASTEXITCODE -ge 8) {
    throw "Install copy failed with robocopy code $LASTEXITCODE"
}

$shell = New-Object -ComObject WScript.Shell
$exePath = Join-Path $Destination "engine_player.exe"

$desktop = [Environment]::GetFolderPath("Desktop")
$desktopShortcut = Join-Path $desktop "DogWalk.lnk"
$sc = $shell.CreateShortcut($desktopShortcut)
$sc.TargetPath = $exePath
$sc.WorkingDirectory = $Destination
$sc.WindowStyle = 1
$sc.Description = "Dog Walk (Blunder Player)"
$sc.Save()

$programsDir = [Environment]::GetFolderPath("Programs")
$startMenuShortcut = Join-Path $programsDir "DogWalk.lnk"
$sc2 = $shell.CreateShortcut($startMenuShortcut)
$sc2.TargetPath = $exePath
$sc2.WorkingDirectory = $Destination
$sc2.WindowStyle = 1
$sc2.Description = "Dog Walk (Blunder Player)"
$sc2.Save()

Write-Host "Installed Dog Walk to: $Destination"
Write-Host "Desktop shortcut:      $desktopShortcut"
Write-Host "Start Menu shortcut:   $startMenuShortcut"
Write-Host "Double-click DogWalk.lnk to launch: Slint start menu -> New Game -> forest world."
$global:LASTEXITCODE = 0
exit 0
