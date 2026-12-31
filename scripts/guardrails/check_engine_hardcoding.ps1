<#
.SYNOPSIS
Guardrail 1: block new game-specific hardcoding under engine/.

.DESCRIPTION
Windows PowerShell 5.1+ equivalent of check_engine_hardcoding.py.

Checks tracked files under engine/ (and optionally untracked non-ignored files
via -IncludeUntracked) for case-insensitive occurrences of DogWalkAudioStats,
DogWalk, Pinda, Chocomel, InteractableId, snow_patch, path_snowman,
Bark / Interact, snowGroundBounce, world_look_enabled, and januaryMs in both
file paths and text contents.

Pre-existing origin/main debt lives in a frozen, ratchet-only baseline JSON.
Any NEW occurrence must be covered by a separate, time-boxed allowlist YAML
entry with non-empty `approved-by` and valid unexpired `until: YYYY-MM-DD`.
Allowlist validation always runs, even if no new occurrence is present.
#>

param(
    [string]$RepoRoot,
    [string]$Baseline,
    [string]$Allowlist,
    [switch]$IncludeUntracked,
    [string]$Today
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

Add-Type -AssemblyName System.Web.Extensions

$Terms = @(
    "dogwalkaudiostats",
    "dogwalk",
    "pinda",
    "chocomel",
    "interactableid",
    "snow_patch",
    "path_snowman",
    "bark / interact",
    "snowgroundbounce",
    "world_look_enabled",
    "januaryms"
)
# Order longer/more-specific terms before prefixes (e.g. DogWalkAudioStats before dogwalk).
$TermPattern = "(" + (($Terms | ForEach-Object { [System.Text.RegularExpressions.Regex]::Escape($_) }) -join "|") + ")"
$TermRegex = New-Object System.Text.RegularExpressions.Regex($TermPattern, [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
$DateRegex = New-Object System.Text.RegularExpressions.Regex('^\d{4}-\d{2}-\d{2}$')
$WhitespaceRegex = New-Object System.Text.RegularExpressions.Regex('\s+')
$ValidKinds = @("content", "path", "both")
$AllowedKeys = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::Ordinal)
foreach ($keyName in @("path", "kind", "pattern", "approved-by", "until", "reason")) {
    [void]$AllowedKeys.Add($keyName)
}
$Utf8Replace = New-Object System.Text.UTF8Encoding($false, $false)

function ConvertTo-NormalizedRelPath {
    param([string]$PathStr)
    if ($null -eq $PathStr) {
        return ""
    }
    $p = $PathStr.Replace("\", "/")
    while ($p.StartsWith("./", [System.StringComparison]::Ordinal)) {
        $p = $p.Substring(2)
    }
    return $p
}

function ConvertTo-NormalizedLine {
    param([string]$Line)
    return $WhitespaceRegex.Replace($Line.Trim(), " ")
}

function Resolve-CallerPath {
    param([string]$PathStr)
    return $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($PathStr)
}

function Read-Utf8TextBom {
    param([string]$ResolvedPath)
    $reader = New-Object System.IO.StreamReader($ResolvedPath, $Utf8Replace, $true)
    try {
        return $reader.ReadToEnd()
    } finally {
        $reader.Dispose()
    }
}

function Split-TextLines {
    param([string]$Text)
    $lines = New-Object 'System.Collections.Generic.List[string]'
    $reader = New-Object System.IO.StringReader($Text)
    try {
        while (($line = $reader.ReadLine()) -ne $null) {
            $lines.Add($line)
        }
    } finally {
        $reader.Dispose()
    }
    return ,$lines
}

function Quote-ProcessArg {
    param([string]$Arg)
    if ($null -eq $Arg -or $Arg.Length -eq 0) {
        return '""'
    }
    if ($Arg -notmatch '[\s"]') {
        return $Arg
    }
    $escaped = $Arg -replace '(\\*)"', '$1$1\"'
    $escaped = $escaped -replace '(\\+)$', '$1$1'
    return '"' + $escaped + '"'
}

function Test-BinaryFile {
    param([string]$FullPath)
    $buf = New-Object byte[] 8192
    $fs = [System.IO.File]::OpenRead($FullPath)
    try {
        $read = $fs.Read($buf, 0, $buf.Length)
    } finally {
        $fs.Dispose()
    }
    for ($i = 0; $i -lt $read; $i++) {
        if ($buf[$i] -eq 0) {
            return $true
        }
    }
    return $false
}

function ConvertFrom-FnmatchPattern {
    param([string]$Pattern)
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append('^')
    $i = 0
    $n = $Pattern.Length
    while ($i -lt $n) {
        $c = $Pattern[$i]
        $i++
        if ($c -ceq '*') {
            [void]$sb.Append('.*')
        } elseif ($c -ceq '?') {
            [void]$sb.Append('.')
        } elseif ($c -ceq '[') {
            $j = $i
            if ($j -lt $n -and $Pattern[$j] -ceq '!') {
                $j++
            }
            if ($j -lt $n -and $Pattern[$j] -ceq ']') {
                $j++
            }
            while ($j -lt $n -and $Pattern[$j] -cne ']') {
                $j++
            }
            if ($j -ge $n) {
                [void]$sb.Append('\[')
            } else {
                $stuff = $Pattern.Substring($i, $j - $i).Replace('\', '\\')
                if ($stuff.StartsWith('!', [System.StringComparison]::Ordinal)) {
                    $stuff = '^' + $stuff.Substring(1)
                } elseif ($stuff.StartsWith('^', [System.StringComparison]::Ordinal)) {
                    $stuff = '\' + $stuff
                }
                [void]$sb.Append('[').Append($stuff).Append(']')
                $i = $j + 1
            }
        } else {
            [void]$sb.Append([System.Text.RegularExpressions.Regex]::Escape([string]$c))
        }
    }
    [void]$sb.Append('$')
    return New-Object System.Text.RegularExpressions.Regex($sb.ToString(), [System.Text.RegularExpressions.RegexOptions]::Singleline)
}

function Strip-InlineComment {
    param([string]$Value)
    $inSingle = $false
    $inDouble = $false
    $escaped = $false
    for ($idx = 0; $idx -lt $Value.Length; $idx++) {
        $ch = $Value[$idx]
        if ($escaped) {
            $escaped = $false
            continue
        }
        if ($ch -ceq '\' -and $inDouble) {
            $escaped = $true
            continue
        }
        if ($ch -ceq "'" -and -not $inDouble) {
            $inSingle = -not $inSingle
        } elseif ($ch -ceq '"' -and -not $inSingle) {
            $inDouble = -not $inDouble
        } elseif ($ch -ceq '#' -and -not $inSingle -and -not $inDouble) {
            if ($idx -eq 0 -or [char]::IsWhiteSpace($Value[$idx - 1])) {
                return $Value.Substring(0, $idx).TrimEnd()
            }
        }
    }
    return $Value.TrimEnd()
}

function Unquote-YamlScalar {
    param([string]$RawVal)
    $val = (Strip-InlineComment -Value $RawVal).Trim()
    if ($val.Length -ge 2 -and $val[0] -ceq $val[$val.Length - 1] -and ($val[0] -ceq "'" -or $val[0] -ceq '"')) {
        $quote = $val[0]
        $inner = $val.Substring(1, $val.Length - 2)
        if ($quote -ceq '"') {
            $inner = $inner.Replace('\"', '"').Replace('\\', '\')
        } else {
            $inner = $inner.Replace("''", "'")
        }
        return $inner.Trim()
    }
    return $val
}

function Parse-KvLine {
    param(
        [string]$Text,
        [int]$LineNo
    )
    $colonIdx = $Text.IndexOf(':')
    if ($colonIdx -lt 0) {
        throw "line ${LineNo}: expected 'key: value', got '$Text'"
    }
    $key = $Text.Substring(0, $colonIdx).Trim()
    $rawVal = $Text.Substring($colonIdx + 1)
    if ([string]::IsNullOrEmpty($key)) {
        throw "line ${LineNo}: empty key in '$Text'"
    }
    $val = Unquote-YamlScalar -RawVal $rawVal
    return [PSCustomObject]@{ Key = $key; Value = $val }
}

function Try-ParseIsoDate {
    param(
        [string]$DateStr,
        [ref]$OutDate
    )
    if (-not $DateRegex.IsMatch($DateStr)) {
        return $false
    }
    $parsed = [DateTime]::MinValue
    $ok = [DateTime]::TryParseExact(
        $DateStr,
        "yyyy-MM-dd",
        [System.Globalization.CultureInfo]::InvariantCulture,
        [System.Globalization.DateTimeStyles]::None,
        [ref]$parsed
    )
    if ($ok) {
        $OutDate.Value = $parsed.Date
    }
    return $ok
}

function Read-Allowlist {
    param(
        [string]$AllowlistPath,
        [DateTime]$TodayDate
    )

    $errors = New-Object 'System.Collections.Generic.List[string]'
    $entries = New-Object 'System.Collections.Generic.List[object]'

    if (-not [System.IO.File]::Exists($AllowlistPath)) {
        $errors.Add("allowlist file not found: $AllowlistPath")
        return [PSCustomObject]@{ Entries = $entries; Errors = $errors }
    }

    $text = Read-Utf8TextBom -ResolvedPath $AllowlistPath
    $lines = Split-TextLines -Text $text
    $rawEntries = New-Object 'System.Collections.Generic.List[object]'
    $current = $null
    $currentStart = 0
    $sawHeader = $false

    for ($i = 0; $i -lt $lines.Count; $i++) {
        $lineNo = $i + 1
        $rawLine = $lines[$i]
        $strippedNoComment = (Strip-InlineComment -Value $rawLine).Trim()
        if ([string]::IsNullOrEmpty($strippedNoComment)) {
            continue
        }

        $indent = $rawLine.Length - $rawLine.TrimStart([char[]]@(' ')).Length
        if ($indent -gt 0 -and $rawLine.Substring(0, $indent).Contains("`t")) {
            $errors.Add("${AllowlistPath}:${lineNo}: tabs are not allowed for indentation")
            continue
        }

        if ($indent -eq 0 -and $strippedNoComment -ceq "exemptions: []") {
            if ($sawHeader -or $rawEntries.Count -gt 0) {
                $errors.Add("${AllowlistPath}:${lineNo}: duplicate 'exemptions' key")
            }
            $sawHeader = $true
            continue
        }

        if ($indent -eq 0 -and $strippedNoComment -ceq "exemptions:") {
            if ($sawHeader -or $rawEntries.Count -gt 0) {
                $errors.Add("${AllowlistPath}:${lineNo}: duplicate 'exemptions' key")
            }
            $sawHeader = $true
            continue
        }

        if ($strippedNoComment.StartsWith("- ", [System.StringComparison]::Ordinal) -or $strippedNoComment -ceq "-") {
            if ($null -ne $current) {
                $rawEntries.Add([PSCustomObject]@{ StartLine = $currentStart; Data = $current })
            }
            $current = New-Object 'System.Collections.Generic.Dictionary[string, string]' ([System.StringComparer]::Ordinal)
            $currentStart = $lineNo
            $rest = $strippedNoComment.Substring(1).Trim()
            if (-not [string]::IsNullOrEmpty($rest)) {
                try {
                    $kv = Parse-KvLine -Text $rest -LineNo $lineNo
                    if ($current.ContainsKey($kv.Key)) {
                        $errors.Add("${AllowlistPath}:${lineNo}: duplicate key '$($kv.Key)'")
                    }
                    $current[$kv.Key] = $kv.Value
                } catch {
                    $errors.Add("${AllowlistPath}: $($_.Exception.Message)")
                }
            }
            continue
        }

        if ($null -eq $current) {
            $errors.Add("${AllowlistPath}:${lineNo}: unexpected line outside exemptions list: '$strippedNoComment'")
            continue
        }

        try {
            $kv = Parse-KvLine -Text $strippedNoComment -LineNo $lineNo
            if ($current.ContainsKey($kv.Key)) {
                $errors.Add("${AllowlistPath}:${lineNo}: duplicate key '$($kv.Key)'")
            }
            $current[$kv.Key] = $kv.Value
        } catch {
            $errors.Add("${AllowlistPath}: $($_.Exception.Message)")
        }
    }

    if ($null -ne $current) {
        $rawEntries.Add([PSCustomObject]@{ StartLine = $currentStart; Data = $current })
    }

    if (-not $sawHeader -and $rawEntries.Count -eq 0 -and $errors.Count -eq 0) {
        $errors.Add("${AllowlistPath}: missing 'exemptions:' top-level key")
    }

    for ($idx = 0; $idx -lt $rawEntries.Count; $idx++) {
        $entryIndex = $idx + 1
        $startLine = $rawEntries[$idx].StartLine
        $data = $rawEntries[$idx].Data
        $entryErrors = New-Object 'System.Collections.Generic.List[string]'

        $unknownKeys = New-Object 'System.Collections.Generic.List[string]'
        foreach ($k in $data.Keys) {
            if (-not $AllowedKeys.Contains($k)) {
                $unknownKeys.Add($k)
            }
        }
        if ($unknownKeys.Count -gt 0) {
            $unknownKeys.Sort([System.StringComparer]::Ordinal)
            $entryErrors.Add("unknown key(s): $($unknownKeys -join ', ')")
        }

        $pathRaw = if ($data.ContainsKey("path")) { $data["path"] } else { "" }
        $pathVal = ConvertTo-NormalizedRelPath -PathStr $pathRaw.Trim()
        if ([string]::IsNullOrEmpty($pathVal)) {
            $entryErrors.Add("missing or empty 'path'")
        }

        $kindRaw = if ($data.ContainsKey("kind")) { $data["kind"] } else { "content" }
        $kind = $kindRaw.Trim().ToLowerInvariant()
        if ($ValidKinds -notcontains $kind) {
            $entryErrors.Add("invalid 'kind' '$kind' (expected one of $($ValidKinds -join ', '))")
        }

        $approvedBy = if ($data.ContainsKey("approved-by")) { $data["approved-by"].Trim() } else { "" }
        if ([string]::IsNullOrEmpty($approvedBy)) {
            $entryErrors.Add("missing or empty 'approved-by'")
        }

        $untilRaw = if ($data.ContainsKey("until")) { $data["until"].Trim() } else { "" }
        $untilDate = [DateTime]::MinValue
        $hasValidUntil = $false
        if ([string]::IsNullOrEmpty($untilRaw)) {
            $entryErrors.Add("missing or empty 'until' (expected YYYY-MM-DD)")
        } elseif (-not $DateRegex.IsMatch($untilRaw)) {
            $entryErrors.Add("invalid 'until' date '$untilRaw' (expected YYYY-MM-DD)")
        } elseif (-not (Try-ParseIsoDate -DateStr $untilRaw -OutDate ([ref]$untilDate))) {
            $entryErrors.Add("invalid calendar date in 'until': '$untilRaw'")
        } else {
            if ($untilDate -lt $TodayDate) {
                $entryErrors.Add("expired exemption: until=$untilRaw < today=$($TodayDate.ToString('yyyy-MM-dd'))")
            } else {
                $hasValidUntil = $true
            }
        }

        $hasPatternKey = $data.ContainsKey("pattern")
        $patternRaw = if ($hasPatternKey) { $data["pattern"] } else { $null }
        $patternVal = $null
        $compiledPattern = $null
        if ($kind -ceq "content" -or $kind -ceq "both") {
            if (-not $hasPatternKey -or [string]::IsNullOrWhiteSpace($patternRaw)) {
                $entryErrors.Add("missing or empty 'pattern' (required when kind='$kind')")
            } else {
                $patternVal = $patternRaw.Trim()
                if ($patternVal -cne "*") {
                    try {
                        $compiledPattern = New-Object System.Text.RegularExpressions.Regex($patternVal, [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
                    } catch {
                        $entryErrors.Add("invalid regex in 'pattern' '$patternVal': $($_.Exception.Message)")
                    }
                }
            }
        } elseif ($hasPatternKey -and -not [string]::IsNullOrWhiteSpace($patternRaw)) {
            $patternVal = $patternRaw.Trim()
        }

        $reason = if ($data.ContainsKey("reason")) { $data["reason"].Trim() } else { "" }

        if ($entryErrors.Count -gt 0) {
            $pathLabel = if ([string]::IsNullOrEmpty($pathVal)) { "<missing>" } else { $pathVal }
            $errors.Add("${AllowlistPath}:${startLine} (entry #${entryIndex}, path=${pathLabel}): $($entryErrors -join '; ')")
            continue
        }

        if ($hasValidUntil) {
            $globRegex = ConvertFrom-FnmatchPattern -Pattern $pathVal
            $entries.Add([PSCustomObject]@{
                Index           = $entryIndex
                Path            = $pathVal
                GlobRegex       = $globRegex
                Kind            = $kind
                Pattern         = $patternVal
                CompiledPattern = $compiledPattern
                ApprovedBy      = $approvedBy
                Until           = $untilDate
                Reason          = $reason
            })
        }
    }

    return [PSCustomObject]@{ Entries = $entries; Errors = $errors }
}

function Test-EntryMatchesPath {
    param(
        [object]$Entry,
        [string]$RelPath
    )
    if ([string]::Equals($RelPath, $Entry.Path, [System.StringComparison]::Ordinal)) {
        return $true
    }
    return $Entry.GlobRegex.IsMatch($RelPath)
}

function Test-PathAllowed {
    param(
        [object]$Entries,
        [string]$RelPath
    )
    foreach ($entry in $Entries) {
        if (($entry.Kind -ceq "path" -or $entry.Kind -ceq "both") -and (Test-EntryMatchesPath -Entry $entry -RelPath $RelPath)) {
            return $true
        }
    }
    return $false
}

function Test-ContentAllowed {
    param(
        [object]$Entries,
        [string]$RelPath,
        [string]$NormLine
    )
    foreach ($entry in $Entries) {
        if ($entry.Kind -cne "content" -and $entry.Kind -cne "both") {
            continue
        }
        if (-not (Test-EntryMatchesPath -Entry $entry -RelPath $RelPath)) {
            continue
        }
        if ($entry.Pattern -ceq "*") {
            return $true
        }
        if ($null -ne $entry.CompiledPattern -and $entry.CompiledPattern.IsMatch($NormLine)) {
            return $true
        }
    }
    return $false
}

function Get-EngineFiles {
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
    $gitArgs.Add("--")
    $gitArgs.Add("engine")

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

    $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::Ordinal)
    $start = 0
    for ($i = 0; $i -lt $bytes.Length; $i++) {
        if ($bytes[$i] -eq 0) {
            if ($i -gt $start) {
                $entry = $Utf8Replace.GetString($bytes, $start, $i - $start)
                [void]$seen.Add((ConvertTo-NormalizedRelPath -PathStr $entry))
            }
            $start = $i + 1
        }
    }
    if ($bytes.Length -gt $start) {
        $entry = $Utf8Replace.GetString($bytes, $start, $bytes.Length - $start)
        [void]$seen.Add((ConvertTo-NormalizedRelPath -PathStr $entry))
    }

    $sorted = New-Object 'System.Collections.Generic.List[string]'
    foreach ($p in $seen) {
        $sorted.Add($p)
    }
    $sorted.Sort([System.StringComparer]::Ordinal)
    return ,$sorted
}

function Invoke-EngineScan {
    param(
        [string]$ResolvedRepoRoot,
        [bool]$IncludeUntrackedFiles
    )

    $files = Get-EngineFiles -ResolvedRepoRoot $ResolvedRepoRoot -IncludeUntrackedFiles $IncludeUntrackedFiles
    $pathMatches = New-Object 'System.Collections.Generic.List[string]'
    $contentCounts = New-Object 'System.Collections.Generic.Dictionary[string, object]' ([System.StringComparer]::Ordinal)
    $lineNumbers = New-Object 'System.Collections.Generic.Dictionary[string, object]' ([System.StringComparer]::Ordinal)

    foreach ($relPath in $files) {
        $fullPath = [System.IO.Path]::Combine($ResolvedRepoRoot, $relPath.Replace("/", [System.IO.Path]::DirectorySeparatorChar))
        if (-not [System.IO.File]::Exists($fullPath)) {
            continue
        }
        $attrs = [System.IO.File]::GetAttributes($fullPath)
        if (($attrs -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            continue
        }

        if ($TermRegex.IsMatch($relPath)) {
            $pathMatches.Add($relPath)
        }

        if (Test-BinaryFile -FullPath $fullPath) {
            continue
        }

        $raw = [System.IO.File]::ReadAllBytes($fullPath)
        $text = $Utf8Replace.GetString($raw)
        $lines = Split-TextLines -Text $text
        $counts = New-Object 'System.Collections.Generic.Dictionary[string, int]' ([System.StringComparer]::Ordinal)
        $linesByNorm = New-Object 'System.Collections.Generic.Dictionary[string, object]' ([System.StringComparer]::Ordinal)

        for ($i = 0; $i -lt $lines.Count; $i++) {
            $line = $lines[$i]
            if ($TermRegex.IsMatch($line)) {
                $norm = ConvertTo-NormalizedLine -Line $line
                if ($counts.ContainsKey($norm)) {
                    $counts[$norm] = $counts[$norm] + 1
                } else {
                    $counts[$norm] = 1
                }
                if (-not $linesByNorm.ContainsKey($norm)) {
                    $linesByNorm[$norm] = New-Object 'System.Collections.Generic.List[int]'
                }
                $linesByNorm[$norm].Add($i + 1)
            }
        }

        if ($counts.Count -gt 0) {
            $contentCounts[$relPath] = $counts
            $lineNumbers[$relPath] = $linesByNorm
        }
    }

    $pathMatches.Sort([System.StringComparer]::Ordinal)
    return [PSCustomObject]@{
        PathMatches   = $pathMatches
        ContentCounts = $contentCounts
        LineNumbers   = $lineNumbers
    }
}

function Read-BaselineFile {
    param([string]$BaselinePath)

    if (-not [System.IO.File]::Exists($BaselinePath)) {
        throw "baseline file not found: $BaselinePath"
    }

    $text = Read-Utf8TextBom -ResolvedPath $BaselinePath
    $serializer = New-Object System.Web.Script.Serialization.JavaScriptSerializer
    $serializer.MaxJsonLength = [int]::MaxValue
    $serializer.RecursionLimit = 100
    $data = $serializer.DeserializeObject($text)

    if ($null -eq $data -or -not ($data -is [System.Collections.Generic.IDictionary[string, object]])) {
        throw "baseline JSON root must be an object"
    }

    $schemaOk = $false
    if ($data.ContainsKey("schema_version")) {
        $sv = $data["schema_version"]
        if (($sv -is [int] -or $sv -is [long]) -and ([long]$sv -eq 1)) {
            $schemaOk = $true
        }
    }
    if (-not $schemaOk) {
        $svDisplay = if ($data.ContainsKey("schema_version")) { [string]$data["schema_version"] } else { "<missing>" }
        throw "unsupported baseline schema_version: $svDisplay"
    }

    $pathSet = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::Ordinal)
    if ($data.ContainsKey("path_matches") -and $null -ne $data["path_matches"]) {
        foreach ($item in @($data["path_matches"])) {
            [void]$pathSet.Add((ConvertTo-NormalizedRelPath -PathStr ([string]$item)))
        }
    }

    $contentMap = New-Object 'System.Collections.Generic.Dictionary[string, object]' ([System.StringComparer]::Ordinal)
    if ($data.ContainsKey("content_matches") -and $null -ne $data["content_matches"]) {
        $rawContent = $data["content_matches"]
        if ($rawContent -is [System.Collections.Generic.IDictionary[string, object]]) {
            foreach ($fileEntry in $rawContent.GetEnumerator()) {
                $normRel = ConvertTo-NormalizedRelPath -PathStr $fileEntry.Key
                $lineMap = New-Object 'System.Collections.Generic.Dictionary[string, int]' ([System.StringComparer]::Ordinal)
                if ($fileEntry.Value -is [System.Collections.Generic.IDictionary[string, object]]) {
                    foreach ($lineEntry in $fileEntry.Value.GetEnumerator()) {
                        $lineMap[$lineEntry.Key] = [System.Convert]::ToInt32($lineEntry.Value, [System.Globalization.CultureInfo]::InvariantCulture)
                    }
                }
                $contentMap[$normRel] = $lineMap
            }
        }
    }

    return [PSCustomObject]@{
        PathMatches    = $pathSet
        ContentMatches = $contentMap
    }
}

function Get-MatchedTerms {
    param([string]$Text)
    $seenLower = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::Ordinal)
    $seen = New-Object 'System.Collections.Generic.List[string]'
    foreach ($m in $TermRegex.Matches($Text)) {
        $tok = $m.Value
        $low = $tok.ToLowerInvariant()
        if ($seenLower.Add($low)) {
            $seen.Add($tok)
        }
    }
    return ($seen -join ", ")
}

$defaultRepoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if ([string]::IsNullOrEmpty($RepoRoot)) {
    $RepoRoot = $defaultRepoRoot
}
$resolvedRepoRoot = [System.IO.Path]::GetFullPath((Resolve-CallerPath -PathStr $RepoRoot))

if ([string]::IsNullOrEmpty($Baseline)) {
    $resolvedBaseline = [System.IO.Path]::Combine($resolvedRepoRoot, "scripts", "guardrails", "engine_game_hardcoding_baseline.json")
} else {
    $resolvedBaseline = Resolve-CallerPath -PathStr $Baseline
}

if ([string]::IsNullOrEmpty($Allowlist)) {
    $resolvedAllowlist = [System.IO.Path]::Combine($resolvedRepoRoot, "scripts", "guardrails", "engine_game_hardcoding_allowlist.yaml")
} else {
    $resolvedAllowlist = Resolve-CallerPath -PathStr $Allowlist
}

$todayDate = [DateTime]::UtcNow.Date
if ($PSBoundParameters.ContainsKey("Today") -and -not [string]::IsNullOrEmpty($Today)) {
    if (-not $DateRegex.IsMatch($Today)) {
        [Console]::Error.WriteLine("[hardcoding-guard] ERROR: invalid --today value '$Today' (expected YYYY-MM-DD)")
        exit 1
    }
    if (-not (Try-ParseIsoDate -DateStr $Today -OutDate ([ref]$todayDate))) {
        [Console]::Error.WriteLine("[hardcoding-guard] ERROR: invalid calendar date in --today '$Today'")
        exit 1
    }
}

try {
    $baselineData = Read-BaselineFile -BaselinePath $resolvedBaseline
} catch {
    [Console]::Error.WriteLine("[hardcoding-guard] ERROR: failed to load baseline: $($_.Exception.Message)")
    exit 1
}

# Always validate allowlist strictly, even when there are no new occurrences.
$allowlistResult = Read-Allowlist -AllowlistPath $resolvedAllowlist -TodayDate $todayDate
$allowlistEntries = $allowlistResult.Entries
$allowlistErrors = $allowlistResult.Errors

try {
    $scanResult = Invoke-EngineScan -ResolvedRepoRoot $resolvedRepoRoot -IncludeUntrackedFiles ([bool]$IncludeUntracked)
} catch {
    [Console]::Error.WriteLine("[hardcoding-guard] ERROR: scan failed: $($_.Exception.Message)")
    exit 1
}

$pathMatches = $scanResult.PathMatches
$contentCounts = $scanResult.ContentCounts
$lineNumbers = $scanResult.LineNumbers
$basePaths = $baselineData.PathMatches
$baseContent = $baselineData.ContentMatches

$pathViolations = New-Object 'System.Collections.Generic.List[string]'
foreach ($relPath in $pathMatches) {
    if ($basePaths.Contains($relPath)) {
        continue
    }
    if (Test-PathAllowed -Entries $allowlistEntries -RelPath $relPath) {
        continue
    }
    $terms = Get-MatchedTerms -Text $relPath
    $pathViolations.Add("PATH $relPath (matched: $terms)")
}

$contentViolations = New-Object 'System.Collections.Generic.List[string]'
$sortedContentFiles = New-Object 'System.Collections.Generic.List[string]'
foreach ($k in $contentCounts.Keys) {
    $sortedContentFiles.Add($k)
}
$sortedContentFiles.Sort([System.StringComparer]::Ordinal)

foreach ($relPath in $sortedContentFiles) {
    $counts = $contentCounts[$relPath]
    $baseLines = if ($baseContent.ContainsKey($relPath)) { $baseContent[$relPath] } else { $null }
    $fileLineNums = $lineNumbers[$relPath]

    $sortedNorms = New-Object 'System.Collections.Generic.List[string]'
    foreach ($normKey in $counts.Keys) {
        $sortedNorms.Add($normKey)
    }
    $sortedNorms.Sort([System.StringComparer]::Ordinal)

    foreach ($norm in $sortedNorms) {
        $obs = $counts[$norm]
        $allowed = 0
        if ($null -ne $baseLines -and $baseLines.ContainsKey($norm)) {
            $allowed = $baseLines[$norm]
        }
        if ($obs -le $allowed) {
            continue
        }
        $excess = $obs - $allowed
        if (Test-ContentAllowed -Entries $allowlistEntries -RelPath $relPath -NormLine $norm) {
            continue
        }
        $lnList = $fileLineNums[$norm]
        $lineHint = if ($lnList.Count -gt 0) { ":$($lnList[0])" } else { "" }
        $snippet = if ($norm.Length -le 140) { $norm } else { $norm.Substring(0, 137) + "..." }
        $terms = Get-MatchedTerms -Text $norm
        $contentViolations.Add("CONTENT ${relPath}${lineHint} (matched: $terms, count=$obs, baseline=$allowed, excess=$excess): $snippet")
    }
}

if ($allowlistErrors.Count -gt 0 -or $pathViolations.Count -gt 0 -or $contentViolations.Count -gt 0) {
    [Console]::Error.WriteLine("[hardcoding-guard] FAILED")
    if ($allowlistErrors.Count -gt 0) {
        [Console]::Error.WriteLine("")
        [Console]::Error.WriteLine("Allowlist validation errors ($($allowlistErrors.Count)):")
        foreach ($err in $allowlistErrors) {
            [Console]::Error.WriteLine("  - $err")
        }
    }
    if ($pathViolations.Count -gt 0) {
        [Console]::Error.WriteLine("")
        [Console]::Error.WriteLine("New game-specific path violations ($($pathViolations.Count)):")
        foreach ($v in $pathViolations) {
            [Console]::Error.WriteLine("  - $v")
        }
    }
    if ($contentViolations.Count -gt 0) {
        [Console]::Error.WriteLine("")
        [Console]::Error.WriteLine("New game-specific content violations ($($contentViolations.Count)):")
        foreach ($v in $contentViolations) {
            [Console]::Error.WriteLine("  - $v")
        }
    }
    [Console]::Error.WriteLine("")
    [Console]::Error.WriteLine("Fix: remove the game-specific reference from engine/, or add a time-boxed entry with 'approved-by' and 'until: YYYY-MM-DD' to $resolvedAllowlist.")
    exit 1
}

$totalLines = 0
foreach ($relPath in $contentCounts.Keys) {
    foreach ($val in $contentCounts[$relPath].Values) {
        $totalLines += $val
    }
}
$allFilesSet = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::Ordinal)
foreach ($p in $pathMatches) {
    [void]$allFilesSet.Add($p)
}
foreach ($p in $contentCounts.Keys) {
    [void]$allFilesSet.Add($p)
}

[Console]::Out.WriteLine("[hardcoding-guard] OK (today=$($todayDate.ToString('yyyy-MM-dd')), allowlist_entries=$($allowlistEntries.Count), baselined_or_allowed_files=$($allFilesSet.Count), path_matches=$($pathMatches.Count), content_lines=$totalLines)")
exit 0
