param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = "",
    [string]$BuildRoot = "",
    [string]$Config = "Debug",
    [string]$OutDir = "",
    [string]$GodotAssetsRoot = "",
    [switch]$SkipCook,
    [switch]$SkipZip
)

$ErrorActionPreference = "Stop"

$totalSw = [System.Diagnostics.Stopwatch]::StartNew()
$totalExit = 1

function Invoke-TimedStep([string]$StepName, [scriptblock]$Body) {
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $rc = 1
    try {
        $global:LASTEXITCODE = 0
        & $Body | Out-Host
        $rc = if ($LASTEXITCODE -ne 0) { $LASTEXITCODE } elseif (-not $?) { 1 } else { 0 }
    } finally {
        $sw.Stop()
        Write-Host ("[timing] step={0} exit={1} elapsed_s={2:F2}" -f $StepName, $rc, $sw.Elapsed.TotalSeconds)
    }
    return $rc
}

try {

if ([string]::IsNullOrWhiteSpace($EngineRoot)) {
    $EngineRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
}
if ([string]::IsNullOrWhiteSpace($BuildRoot)) {
    $preset = if ($Config -ieq "Release") { "vs2026-release" } else { "vs2026-debug" }
    $BuildRoot = Join-Path $EngineRoot "build\$preset"
}
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $projectCandidates = @(
        (Join-Path (Split-Path $EngineRoot -Parent) "Blunder-Project\DogWalk"),
        "D:\Dev\Blunder-Project\DogWalk",
        "E:\Blunder Projects\DogWalk"
    )
    $ProjectRoot = $projectCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $ProjectRoot) {
        throw "DogWalk project root not found; pass -ProjectRoot explicitly."
    }
}
if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $EngineRoot "dist\DogWalkPlayer"
}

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
        throw "asset_compiler.exe not found under $BuildRoot (pass -SkipCook if content is already cooked)"
    }

    Write-Host "Cook $ProjectRoot"
    $cookRc = Invoke-TimedStep "cook" { & $compiler --project-root $ProjectRoot --force }
    if ($cookRc -ne 0) {
        $totalExit = $cookRc
        throw "asset_compiler failed: $cookRc"
    }
}

$scriptsCsproj = Get-ChildItem -Path (Join-Path $ProjectRoot "Scripts") -Filter "*.csproj" | Select-Object -First 1
if (-not $scriptsCsproj) {
    throw "No .csproj found under $(Join-Path $ProjectRoot 'Scripts')"
}
$scriptsOut = Join-Path $ProjectRoot ".blunder\scripts_bin"
New-Item -ItemType Directory -Force -Path $scriptsOut | Out-Null
$engineDir = $bin
if (-not $engineDir.EndsWith("\") -and -not $engineDir.EndsWith("/")) {
    $engineDir = $engineDir + "\"
}
Write-Host "Publish scripts $($scriptsCsproj.FullName)"
$dotnetRc = Invoke-TimedStep "dotnet_build" { dotnet build $scriptsCsproj.FullName -c $Config -o $scriptsOut "-p:BlunderEngineDir=$engineDir" }
if ($dotnetRc -ne 0) {
    $totalExit = $dotnetRc
    throw "dotnet scripts publish failed: $dotnetRc"
}

if (Test-Path $OutDir) {
    Remove-Item -Recurse -Force $OutDir
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "project") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "engine\shaders") | Out-Null

$runtimeNames = @(
    "engine_player.exe",
    "blunder_engine_core.dll",
    "blunder_engine_c.dll",
    "slint_cpp.dll",
    "slang.dll",
    "slang-glslang.dll",
    "nethost.dll",
    "SDL3.dll",
    "Blunder.Api.dll",
    "Blunder.ScriptHost.dll",
    "Blunder.ScriptHost.runtimeconfig.json"
)
foreach ($name in $runtimeNames) {
    $src = Join-Path $bin $name
    if (-not (Test-Path $src)) {
        throw "Required runtime file missing: $src"
    }
    Copy-Item -Force $src $OutDir
}

$optionalPatterns = @(
    "Blunder.ScriptHost.deps.json",
    "Recast*.dll",
    "Detour*.dll"
)
foreach ($pattern in $optionalPatterns) {
    Get-ChildItem -Path $bin -Filter $pattern -File -ErrorAction SilentlyContinue | ForEach-Object {
        Copy-Item -Force $_.FullName $OutDir
    }
}

# Stage engine Slang shaders so clean-machine engine_player.exe resolves
# engine/shaders/*.slang relative to its executable directory.
$shaderSrc = Join-Path $EngineRoot "engine\shaders"
if (-not (Test-Path (Join-Path $shaderSrc "deferred_lighting.slang"))) {
    throw "Engine shaders missing at $shaderSrc"
}
Copy-Item -Force (Join-Path $shaderSrc "*.slang") (Join-Path $OutDir "engine\shaders")

$robocopy = Join-Path $env:SystemRoot "System32\robocopy.exe"
& $robocopy $ProjectRoot (Join-Path $OutDir "project") /E /XD .git obj bin Scripts.Tests /NFL /NDL /NJH /NJS /nc /ns /np | Out-Null
if ($LASTEXITCODE -ge 8) {
    throw "robocopy project failed: $LASTEXITCODE"
}

if ([string]::IsNullOrWhiteSpace($GodotAssetsRoot)) {
    $audioCandidates = @(
        "D:\Dev\dogwalk-repo\pro\game\assets",
        "E:\Godot Projects\dogwalk-repo\pro\game\assets"
    )
    $GodotAssetsRoot = $audioCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
}
$packedAudio = Join-Path $OutDir "project\Audio"
$alreadyHasAudio = (Test-Path (Join-Path $packedAudio "music")) -and (Test-Path (Join-Path $packedAudio "sfx"))
if (-not $alreadyHasAudio -and $GodotAssetsRoot -and (Test-Path $GodotAssetsRoot)) {
    New-Item -ItemType Directory -Force -Path $packedAudio | Out-Null
    foreach ($bucket in @("music", "sfx")) {
        $src = Join-Path $GodotAssetsRoot $bucket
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

@"
@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-DogWalk.ps1"
if errorlevel 1 pause
"@ | Set-Content -Encoding ascii (Join-Path $OutDir "Install-DogWalk.bat")

Copy-Item -Force (Join-Path $EngineRoot "scripts\install_dogwalk_player.ps1") (Join-Path $OutDir "Install-DogWalk.ps1")
if (Test-Path (Join-Path $EngineRoot "scripts\uninstall_dogwalk_player.ps1")) {
    Copy-Item -Force (Join-Path $EngineRoot "scripts\uninstall_dogwalk_player.ps1") (Join-Path $OutDir "Uninstall-DogWalk.ps1")
}

# Verify staged clean-machine manifest before archiving.
$requiredStaged = @(
    "engine_player.exe",
    "blunder_engine_core.dll",
    "blunder_engine_c.dll",
    "SDL3.dll",
    "slint_cpp.dll",
    "slang.dll",
    "nethost.dll",
    "Blunder.Api.dll",
    "Blunder.ScriptHost.dll",
    "Blunder.ScriptHost.runtimeconfig.json",
    "engine\shaders\deferred_lighting.slang",
    "player.json",
    "DogWalk.bat",
    "Install-DogWalk.bat",
    "Install-DogWalk.ps1"
)
foreach ($rel in $requiredStaged) {
    $full = Join-Path $OutDir $rel
    if (-not (Test-Path $full)) {
        throw "Staged package verification failed; missing $rel"
    }
}

$installerDir = Split-Path $OutDir -Parent
$zip = Join-Path $installerDir "DogWalkPlayer.zip"
if (-not $SkipZip) {
    if (Test-Path $zip) {
        Remove-Item -Force $zip
    }
    Compress-Archive -Path (Join-Path $OutDir "*") -DestinationPath $zip -Force
}

$installer = Join-Path $installerDir "DogWalkPlayer-setup.exe"
$iss = Join-Path $EngineRoot "scripts\dogwalk_player.iss"
$nsi = Join-Path $EngineRoot "scripts\dogwalk_player.nsi"
$isccCandidates = @(
    (Get-Command iscc -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue),
    "C:\Tools\InnoSetup6\ISCC.exe",
    (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"),
    "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
    "C:\Program Files\Inno Setup 6\ISCC.exe"
)
$iscc = $isccCandidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
$makensis = Get-Command makensis -ErrorAction SilentlyContinue

if ($iscc -and (Test-Path $iss)) {
    & $iscc "/DSourceDir=$OutDir" "/DOutputDir=$installerDir" $iss
    if ($LASTEXITCODE -ne 0) {
        throw "Inno Setup compiler failed: $LASTEXITCODE"
    }
} elseif ($makensis -and (Test-Path $nsi)) {
    & $makensis.Source "/DOUTDIR=$OutDir" "/DINSTALLER=$installer" $nsi
    if ($LASTEXITCODE -ne 0) {
        throw "NSIS makensis failed: $LASTEXITCODE"
    }
} else {
    Write-Host "Neither Inno Setup (ISCC.exe) nor NSIS (makensis) found; portable installer is Install-DogWalk.bat / Install-DogWalk.ps1 inside DogWalkPlayer.zip"
}

Write-Host "Packed $OutDir"
if (Test-Path $zip) {
    Write-Host "Zip $zip"
}
if (Test-Path $installer) {
    Write-Host "Installer $installer"
}
$totalExit = 0
$global:LASTEXITCODE = 0
} finally {
    $totalSw.Stop()
    Write-Host ("[timing] step=pack_dogwalk_player_total exit={0} elapsed_s={1:F2}" -f $totalExit, $totalSw.Elapsed.TotalSeconds)
}
exit $totalExit
