# Portable uninstaller for DogWalk Player. Preserves saves in
# %LOCALAPPDATA%\Blunder\DogWalk unless -RemoveSaves is specified.
param(
    [string]$Destination = (Join-Path $env:LOCALAPPDATA "Blunder\DogWalkPlayer"),
    [switch]$RemoveSaves
)

$ErrorActionPreference = "Stop"

$shortcuts = @(
    (Join-Path ([Environment]::GetFolderPath("Desktop")) "DogWalk.lnk"),
    (Join-Path ([Environment]::GetFolderPath("Programs")) "DogWalk.lnk")
)
foreach ($sc in $shortcuts) {
    if (Test-Path $sc) {
        Remove-Item -Force $sc
        Write-Host "Removed shortcut: $sc"
    }
}

if (Test-Path $Destination) {
    Remove-Item -Recurse -Force $Destination
    Write-Host "Removed install directory: $Destination"
}

if ($RemoveSaves) {
    $saves = Join-Path $env:LOCALAPPDATA "Blunder\DogWalk"
    if (Test-Path $saves) {
        Remove-Item -Recurse -Force $saves
        Write-Host "Removed saves directory: $saves"
    }
}

Write-Host "Dog Walk uninstalled."
