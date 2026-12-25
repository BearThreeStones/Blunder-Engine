# Bootstraps a Visual Studio 2026 x64 + Ninja + sccache process environment and runs a command.
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --preset ninja-debug
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug --target engine_editor
#
# Only process-level environment variables are modified (never User/Machine env or PATH).

$ErrorActionPreference = "Stop"

[string[]]$CommandArgs = $args
if ($CommandArgs -and $CommandArgs.Count -gt 0 -and $CommandArgs[0] -eq "--") {
    if ($CommandArgs.Count -gt 1) {
        $CommandArgs = $CommandArgs[1..($CommandArgs.Count - 1)]
    } else {
        $CommandArgs = @()
    }
}

if (-not $CommandArgs -or $CommandArgs.Count -eq 0) {
    Write-Error "Usage: scripts/vs2026-env.ps1 -- <command> [args...]"
    exit 2
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Write-Error "vswhere.exe not found at: $vswhere"
    exit 1
}

$vsPath = (& $vswhere -latest -version "[18.0,19.0)" -products * -property installationPath | Select-Object -First 1)
if ([string]::IsNullOrWhiteSpace($vsPath)) {
    Write-Error "Visual Studio 2026 (18.x) installation not found via vswhere.exe."
    exit 1
}

$vsDevCmd = Join-Path $vsPath "Common7\Tools\VsDevCmd.bat"
if (-not (Test-Path $vsDevCmd)) {
    Write-Error "VsDevCmd.bat not found at: $vsDevCmd"
    exit 1
}

# Import VsDevCmd x64 environment into the current process only.
$envDump = & cmd.exe /c "`"$vsDevCmd`" -no_logo -arch=amd64 -host_arch=amd64 >nul && set"
if ($LASTEXITCODE -ne 0) {
    Write-Error "VsDevCmd.bat failed with exit code $LASTEXITCODE."
    exit $LASTEXITCODE
}

foreach ($line in $envDump) {
    $eqIndex = $line.IndexOf('=')
    if ($eqIndex -le 0) {
        continue
    }
    $name = $line.Substring(0, $eqIndex)
    $value = $line.Substring($eqIndex + 1)
    [Environment]::SetEnvironmentVariable($name, $value, "Process")
}

# Default sccache worktree base directory (process-level only).
# cmake --build --preset does not reliably retain CMakePresets.json environment entries.
$repoRoot = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($env:SCCACHE_BASEDIRS)) {
    $env:SCCACHE_BASEDIRS = $repoRoot
}
if ([string]::IsNullOrWhiteSpace($env:SCCACHE_BASEDIRS_GIT_ROOT)) {
    $env:SCCACHE_BASEDIRS_GIT_ROOT = "true"
}

# Resolve shared non-C: cache root (process-level only).
# Precedence: explicit env overrides (SCCACHE_DIR / BLUNDER_DEPS_CACHE_DIR / SCCACHE_BIN /
# BLUNDER_WT_CACHE), then the first existing of E:\wt\cache and D:\wt\cache. Never defaults to C:.
$cacheRoot = $null
$explicitCacheRoot = $false
if (-not [string]::IsNullOrWhiteSpace($env:BLUNDER_WT_CACHE)) {
    $cacheRoot = $env:BLUNDER_WT_CACHE
    $explicitCacheRoot = $true
} else {
    foreach ($candidate in @("E:\wt\cache", "D:\wt\cache")) {
        if (Test-Path $candidate) {
            $cacheRoot = $candidate
            break
        }
    }
}

if (-not [string]::IsNullOrWhiteSpace($env:SCCACHE_BIN)) {
    $sccacheBinDir = if (Test-Path -Path $env:SCCACHE_BIN -PathType Leaf) {
        Split-Path -Parent $env:SCCACHE_BIN
    } else {
        $env:SCCACHE_BIN
    }
    if (-not [string]::IsNullOrWhiteSpace($sccacheBinDir) -and (Test-Path $sccacheBinDir)) {
        $pathEntries = $env:PATH -split ';'
        if ($pathEntries -notcontains $sccacheBinDir) {
            $env:PATH = "$sccacheBinDir;$env:PATH"
        }
    }
}

if (-not [string]::IsNullOrWhiteSpace($cacheRoot)) {
    $cacheBin = Join-Path $cacheRoot "bin"
    if (Test-Path $cacheBin) {
        $pathEntries = $env:PATH -split ';'
        if ($pathEntries -notcontains $cacheBin) {
            $env:PATH = "$cacheBin;$env:PATH"
        }
    }

    if (($explicitCacheRoot -or (Test-Path $cacheRoot)) -and ($cacheRoot -notmatch '^[Cc]:')) {
        if ([string]::IsNullOrWhiteSpace($env:SCCACHE_DIR)) {
            $env:SCCACHE_DIR = Join-Path $cacheRoot "sccache"
        }
        if ([string]::IsNullOrWhiteSpace($env:SCCACHE_CACHE_SIZE)) {
            $env:SCCACHE_CACHE_SIZE = "20G"
        }
        if ([string]::IsNullOrWhiteSpace($env:BLUNDER_DEPS_CACHE_DIR)) {
            $env:BLUNDER_DEPS_CACHE_DIR = Join-Path $cacheRoot "deps"
        }
    }
}

$exe = $CommandArgs[0]
$rest = @()
if ($CommandArgs.Count -gt 1) {
    $rest = $CommandArgs[1..($CommandArgs.Count - 1)]
}

$rc = 1
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$cmdLabel = ($CommandArgs -join ' ')
try {
    $global:LASTEXITCODE = 0
    & $exe @rest
    $rc = if ($LASTEXITCODE -ne 0) { $LASTEXITCODE } elseif (-not $?) { 1 } else { 0 }
} finally {
    $sw.Stop()
    Write-Host ("[timing] step={0} exit={1} elapsed_s={2:F2}" -f $cmdLabel, $rc, $sw.Elapsed.TotalSeconds)
}
exit $rc
