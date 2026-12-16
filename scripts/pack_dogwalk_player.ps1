param(
    [string]$EngineRoot = "E:\Dev\Blunder-Engine",
    [string]$ProjectRoot = "E:\Blunder Projects\DogWalk",
    [string]$BuildRoot = "E:\Dev\Blunder-Engine\build\vs2026-debug",
    [string]$Config = "Debug",
    [string]$OutDir = "E:\Dev\Blunder-Engine\dist\DogWalkPlayer",
    [switch]$SkipCook
)

$ErrorActionPreference = "Stop"
$bin = Join-Path $BuildRoot "bin\$Config"
$player = Join-Path $bin "engine_player.exe"
if (-not (Test-Path $player)) {
    throw "engine_player.exe not found at $player"
}

if (-not $SkipCook) {
    $compilerCandidates = @(
        (Join-Path $bin "asset_compiler.exe"),
        (Join-Path $BuildRoot "engine\src\tools\$Config\asset_compiler.exe"),
        (Join-Path $BuildRoot "engine\src\tools\asset_compiler.exe")
    )
    $compiler = $compilerCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $compiler) {
        throw "asset_compiler.exe not found"
    }

    Write-Host "Cook $ProjectRoot"
    & $compiler --project-root $ProjectRoot --force
    if ($LASTEXITCODE -ne 0) {
        throw "asset_compiler failed: $LASTEXITCODE"
    }
}

$scriptsCsproj = Get-ChildItem -Path (Join-Path $ProjectRoot "Scripts") -Filter "*.csproj" | Select-Object -First 1
$scriptsOut = Join-Path $ProjectRoot ".blunder\scripts_bin"
New-Item -ItemType Directory -Force -Path $scriptsOut | Out-Null
$engineDir = $bin
if (-not $engineDir.EndsWith("\") -and -not $engineDir.EndsWith("/")) {
    $engineDir = $engineDir + "\"
}
Write-Host "Publish scripts $($scriptsCsproj.FullName)"
dotnet build $scriptsCsproj.FullName -c $Config -o $scriptsOut "-p:BlunderEngineDir=$engineDir"
if ($LASTEXITCODE -ne 0) {
    throw "dotnet scripts publish failed: $LASTEXITCODE"
}

if (Test-Path $OutDir) {
    Remove-Item -Recurse -Force $OutDir
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "project") | Out-Null

$runtimeNames = @(
    "engine_player.exe",
    "blunder_engine_c.dll",
    "slint_cpp.dll",
    "slang.dll",
    "slang-glslang.dll",
    "nethost.dll",
    "Blunder.Api.dll",
    "Blunder.ScriptHost.dll"
)
foreach ($name in $runtimeNames) {
    $src = Join-Path $bin $name
    if (-not (Test-Path $src)) {
        throw "runtime file missing: $src"
    }
    Copy-Item -Force $src $OutDir
}

$robocopy = Join-Path $env:SystemRoot "System32\robocopy.exe"
& $robocopy $ProjectRoot (Join-Path $OutDir "project") /E /XD .git obj /NFL /NDL /NJH /NJS /nc /ns /np | Out-Null
if ($LASTEXITCODE -ge 8) {
    throw "robocopy project failed: $LASTEXITCODE"
}

$godotAudio = "E:\Godot Projects\dogwalk-repo\pro\game\assets"
$packedAudio = Join-Path $OutDir "project\Audio"
if (Test-Path $godotAudio) {
    New-Item -ItemType Directory -Force -Path $packedAudio | Out-Null
    foreach ($bucket in @("music", "sfx")) {
        $src = Join-Path $godotAudio $bucket
        if (Test-Path $src) {
            & $robocopy $src (Join-Path $packedAudio $bucket) /E /NFL /NDL /NJH /NJS /nc /ns /np | Out-Null
            if ($LASTEXITCODE -ge 8) {
                throw "robocopy audio $bucket failed: $LASTEXITCODE"
            }
        }
    }
}

@"
{
  "projectRoot": "project",
  "scene": "assets/Scenes/se-world.scene.asset"
}
"@ | Set-Content -Encoding ascii (Join-Path $OutDir "player.json")

@"
@echo off
cd /d "%~dp0"
start "" "%~dp0engine_player.exe"
"@ | Set-Content -Encoding ascii (Join-Path $OutDir "DogWalk.bat")

Copy-Item -Force (Join-Path $EngineRoot "scripts\install_dogwalk_player.ps1") (Join-Path $OutDir "Install-DogWalk.ps1")

$zip = Join-Path (Split-Path $OutDir -Parent) "DogWalkPlayer.zip"
if (Test-Path $zip) {
    Remove-Item -Force $zip
}
Compress-Archive -Path (Join-Path $OutDir "*") -DestinationPath $zip -Force

$nsi = Join-Path $EngineRoot "scripts\dogwalk_player.nsi"
$installerDir = Split-Path $OutDir -Parent
$installer = Join-Path $installerDir "DogWalkPlayer-setup.exe"
$makensis = Get-Command makensis -ErrorAction SilentlyContinue
if ($makensis) {
    & makensis /DOUTDIR="$OutDir" /DINSTALLER="$installer" $nsi
} else {
    Write-Host "makensis not found; folder installer is Install-DogWalk.ps1"
}

Write-Host "Packed $OutDir"
Write-Host "Zip $zip"
if (Test-Path $installer) {
    Write-Host "Installer $installer"
}
