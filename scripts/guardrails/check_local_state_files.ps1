<#
.SYNOPSIS
Guardrail 2: block tracked local-state, crash-dump, log, and scratch files.

.DESCRIPTION
Windows PowerShell 5.1+ equivalent of check_local_state_files.py.

Forbidden rules (case-insensitive, POSIX-normalized paths):
  1. Basename starts with debug-, play-, hs_err_pid, or replay_pid
  2. Root directory starts with debug- or play-
  3. Basename ends with .log
  4. Path is .blunder/asset_registry.yaml or .blunder/editor_session_restore.yaml
     (at repo root or any project subdirectory)

Ancestor directory names like openspec/specs/play-mode/spec.md and
openspec/specs/debug-api/spec.md are explicitly allowed.
#>

param(
    [string]$RepoRoot,
    [switch]$IncludeUntracked,
    [string]$PathsFile
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$ForbiddenBasenamePrefixes = @("debug-", "play-", "hs_err_pid", "replay_pid")
$ForbiddenRootDirPrefixes = @("debug-", "play-")
$ForbiddenBlunderFiles = @(
    ".blunder/asset_registry.yaml",
    ".blunder/editor_session_restore.yaml"
)

function ConvertTo-NormalizedRelPath {
    param([string]$PathStr)
    if ($null -eq $PathStr) {
        return ""
    }
    $p = $PathStr.Trim().Replace("\", "/")
    while ($p.StartsWith("./", [System.StringComparison]::Ordinal)) {
        $p = $p.Substring(2)
    }
    return $p
}

function Resolve-CallerPath {
    param([string]$PathStr)
    return $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($PathStr)
}

function Quote-ProcessArg {
    param([string]$Arg)
    if ($null -eq $Arg) {
        return '""'
    }
    if ($Arg.Length -eq 0) {
        return '""'
    }
    if ($Arg -notmatch '[\s"]') {
        return $Arg
    }
    $escaped = $Arg -replace '(\\*)"', '$1$1\"'
    $escaped = $escaped -replace '(\\+)$', '$1$1'
    return '"' + $escaped + '"'
}

function Get-PosixParts {
    param([string]$Rel)
    $parts = New-Object 'System.Collections.Generic.List[string]'
    if ($Rel.StartsWith("/", [System.StringComparison]::Ordinal)) {
        $parts.Add("/")
    }
    foreach ($segment in $Rel.Split([char[]]@('/'), [System.StringSplitOptions]::RemoveEmptyEntries)) {
        $parts.Add($segment)
    }
    return ,$parts
}

function Test-ForbiddenPath {
    param([string]$RawPath)
    $rel = ConvertTo-NormalizedRelPath -PathStr $RawPath
    if ([string]::IsNullOrEmpty($rel)) {
        return $null
    }
    $parts = Get-PosixParts -Rel $rel
    if ($parts.Count -eq 0) {
        return $null
    }

    $lastPart = $parts[$parts.Count - 1]
    if ($lastPart -ceq "/") {
        $name = ""
    } else {
        $name = $lastPart
    }

    $nameLower = $name.ToLowerInvariant()
    $relLower = $rel.ToLowerInvariant()

    foreach ($prefix in $ForbiddenBasenamePrefixes) {
        if ($nameLower.StartsWith($prefix, [System.StringComparison]::Ordinal)) {
            return "forbidden filename prefix '$prefix*'"
        }
    }

    if ($parts.Count -gt 1) {
        $rootLower = $parts[0].ToLowerInvariant()
        foreach ($prefix in $ForbiddenRootDirPrefixes) {
            if ($rootLower.StartsWith($prefix, [System.StringComparison]::Ordinal)) {
                return "forbidden root scratch directory '$prefix*/'"
            }
        }
    }

    if ($nameLower.EndsWith(".log", [System.StringComparison]::Ordinal)) {
        return "forbidden log file '*.log'"
    }

    foreach ($suffix in $ForbiddenBlunderFiles) {
        if ($relLower -ceq $suffix -or $relLower.EndsWith("/" + $suffix, [System.StringComparison]::Ordinal)) {
            return "forbidden local state file '$suffix'"
        }
    }

    return $null
}

function Get-RepoFiles {
    param(
        [string]$ResolvedRepoRoot,
        [bool]$IncludeUntrackedFiles
    )

    $gitArgs = New-Object 'System.Collections.Generic.List[string]'
    $gitArgs.Add("-C")
    $gitArgs.Add($ResolvedRepoRoot)
    $gitArgs.Add("ls-files")
    $gitArgs.Add("-z")
    if ($IncludeUntrackedFiles) {
        $gitArgs.Add("-co")
        $gitArgs.Add("--exclude-standard")
    }

    $quotedArgs = @($gitArgs | ForEach-Object { Quote-ProcessArg $_ }) -join " "

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = "git"
    $psi.Arguments = $quotedArgs
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $psi.StandardErrorEncoding = [System.Text.Encoding]::UTF8

    $proc = New-Object System.Diagnostics.Process
    $proc.StartInfo = $psi
    [void]$proc.Start()

    $stderrTask = $proc.StandardError.ReadToEndAsync()
    $ms = New-Object System.IO.MemoryStream
    try {
        $proc.StandardOutput.BaseStream.CopyTo($ms)
        $proc.WaitForExit()
        $stderr = $stderrTask.Result
        $exitCode = $proc.ExitCode
        if ($exitCode -ne 0) {
            throw "git ls-files failed (exit $exitCode): $($stderr.Trim())"
        }
        $bytes = $ms.ToArray()
    } finally {
        $ms.Dispose()
        $proc.Dispose()
    }

    $utf8 = [System.Text.Encoding]::UTF8
    $result = New-Object 'System.Collections.Generic.List[string]'
    $start = 0
    for ($i = 0; $i -lt $bytes.Length; $i++) {
        if ($bytes[$i] -eq 0) {
            if ($i -gt $start) {
                $entry = $utf8.GetString($bytes, $start, $i - $start)
                $result.Add((ConvertTo-NormalizedRelPath -PathStr $entry))
            }
            $start = $i + 1
        }
    }
    if ($bytes.Length -gt $start) {
        $entry = $utf8.GetString($bytes, $start, $bytes.Length - $start)
        $result.Add((ConvertTo-NormalizedRelPath -PathStr $entry))
    }

    return ,$result
}

function Read-PathsFile {
    param([string]$ResolvedPathsFile)
    $result = New-Object 'System.Collections.Generic.List[string]'
    $reader = New-Object System.IO.StreamReader($ResolvedPathsFile, [System.Text.Encoding]::UTF8, $true)
    try {
        while (($line = $reader.ReadLine()) -ne $null) {
            $s = $line.Trim()
            if ([string]::IsNullOrEmpty($s) -or $s.StartsWith("#", [System.StringComparison]::Ordinal)) {
                continue
            }
            $result.Add((ConvertTo-NormalizedRelPath -PathStr $s))
        }
    } finally {
        $reader.Dispose()
    }
    return ,$result
}

$defaultRepoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if ([string]::IsNullOrEmpty($RepoRoot)) {
    $RepoRoot = $defaultRepoRoot
}

$paths = $null
try {
    if (-not [string]::IsNullOrEmpty($PathsFile)) {
        $resolvedPathsFile = Resolve-CallerPath -PathStr $PathsFile
        $paths = Read-PathsFile -ResolvedPathsFile $resolvedPathsFile
    } else {
        $resolvedRepoRoot = [System.IO.Path]::GetFullPath((Resolve-CallerPath -PathStr $RepoRoot))
        $paths = Get-RepoFiles -ResolvedRepoRoot $resolvedRepoRoot -IncludeUntrackedFiles ([bool]$IncludeUntracked)
    }
} catch {
    [Console]::Error.WriteLine("[local-state-guard] ERROR: $($_.Exception.Message)")
    exit 1
}

$violations = New-Object 'System.Collections.Generic.List[object]'
foreach ($rel in $paths) {
    $reason = Test-ForbiddenPath -RawPath $rel
    if ($null -ne $reason) {
        $violations.Add([PSCustomObject]@{ Path = $rel; Reason = $reason })
    }
}

if ($violations.Count -gt 0) {
    [Console]::Error.WriteLine("[local-state-guard] FAILED ($($violations.Count) forbidden file(s)):")
    foreach ($v in $violations) {
        [Console]::Error.WriteLine("  - $($v.Path): $($v.Reason)")
    }
    [Console]::Error.WriteLine("")
    [Console]::Error.WriteLine("Fix: remove from git tracking (e.g. git rm --cached <path>) and ensure it is ignored.")
    exit 1
}

[Console]::Out.WriteLine("[local-state-guard] OK (checked $($paths.Count) path(s))")
exit 0
