using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Globalization;
using System.Text;

namespace Blunder.Analyzers.Generators
{
    internal enum BlunderInputFileKind
    {
        None = 0,
        AssetRegistry = 1,
        SceneAsset = 2,
        WorldAudio = 3,
    }

    internal readonly struct AssetEntry : IEquatable<AssetEntry>
    {
        public AssetEntry(string guid, string virtualPath)
        {
            Guid = guid;
            VirtualPath = virtualPath;
        }

        public string Guid { get; }
        public string VirtualPath { get; }

        public bool Equals(AssetEntry other) =>
            string.Equals(Guid, other.Guid, StringComparison.Ordinal) &&
            string.Equals(VirtualPath, other.VirtualPath, StringComparison.Ordinal);

        public override bool Equals(object? obj) =>
            obj is AssetEntry other && Equals(other);

        public override int GetHashCode()
        {
            unchecked
            {
                return (StringComparer.Ordinal.GetHashCode(Guid) * 397) ^
                       StringComparer.Ordinal.GetHashCode(VirtualPath);
            }
        }
    }

    internal readonly struct ParsedBlunderFile : IEquatable<ParsedBlunderFile>
    {
        public ParsedBlunderFile(
            BlunderInputFileKind kind,
            EquatableArray<AssetEntry> assets,
            EquatableArray<string> audioKeys,
            EquatableArray<string> entities,
            EquatableArray<string> groups,
            EquatableArray<string> clips,
            EquatableArray<string> states)
        {
            Kind = kind;
            Assets = assets;
            AudioKeys = audioKeys;
            Entities = entities;
            Groups = groups;
            Clips = clips;
            States = states;
        }

        public BlunderInputFileKind Kind { get; }
        public EquatableArray<AssetEntry> Assets { get; }
        public EquatableArray<string> AudioKeys { get; }
        public EquatableArray<string> Entities { get; }
        public EquatableArray<string> Groups { get; }
        public EquatableArray<string> Clips { get; }
        public EquatableArray<string> States { get; }

        public bool Equals(ParsedBlunderFile other) =>
            Kind == other.Kind &&
            Assets.Equals(other.Assets) &&
            AudioKeys.Equals(other.AudioKeys) &&
            Entities.Equals(other.Entities) &&
            Groups.Equals(other.Groups) &&
            Clips.Equals(other.Clips) &&
            States.Equals(other.States);

        public override bool Equals(object? obj) =>
            obj is ParsedBlunderFile other && Equals(other);

        public override int GetHashCode()
        {
            unchecked
            {
                int hash = (int)Kind;
                hash = (hash * 397) ^ Assets.GetHashCode();
                hash = (hash * 397) ^ AudioKeys.GetHashCode();
                hash = (hash * 397) ^ Entities.GetHashCode();
                hash = (hash * 397) ^ Groups.GetHashCode();
                hash = (hash * 397) ^ Clips.GetHashCode();
                hash = (hash * 397) ^ States.GetHashCode();
                return hash;
            }
        }
    }

    internal static class BlunderProjectFileParsers
    {
        private static readonly string[] s_ignoredSubstrings =
        {
            "/.blunder/cache/",
            "/.blunder/cooked/",
            "/.blunder/scripts_bin/",
            "/resources/source/",
        };

        private static readonly string[] s_ignoredPrefixes =
        {
            ".blunder/cache/",
            ".blunder/cooked/",
            ".blunder/scripts_bin/",
            "resources/source/",
        };

        private static readonly string[] s_audioExtensions =
        {
            ".ogg",
            ".wav",
            ".mp3",
            ".flac",
        };

        private static readonly string[] s_audioRootPrefixes =
        {
            "assets/audio/",
            "resources/audio/",
            "audio/",
        };

        public static string NormalizePath(string path) =>
            path.Replace('\\', '/');

        public static bool IsIgnoredPath(string normalizedPath)
        {
            string lower = normalizedPath.ToLowerInvariant();
            for (int i = 0; i < s_ignoredPrefixes.Length; i++)
            {
                if (lower.StartsWith(s_ignoredPrefixes[i], StringComparison.Ordinal))
                {
                    return true;
                }
            }

            for (int i = 0; i < s_ignoredSubstrings.Length; i++)
            {
                if (lower.IndexOf(s_ignoredSubstrings[i], StringComparison.Ordinal) >= 0)
                {
                    return true;
                }
            }

            return false;
        }

        public static BlunderInputFileKind ClassifyInputFile(string rawPath)
        {
            if (string.IsNullOrEmpty(rawPath))
            {
                return BlunderInputFileKind.None;
            }

            string normalized = NormalizePath(rawPath);
            if (IsIgnoredPath(normalized))
            {
                return BlunderInputFileKind.None;
            }

            string lower = normalized.ToLowerInvariant();
            if (lower.EndsWith("/.blunder/asset_registry.yaml", StringComparison.Ordinal) ||
                string.Equals(lower, ".blunder/asset_registry.yaml", StringComparison.Ordinal) ||
                lower.EndsWith("/asset_registry.yaml", StringComparison.Ordinal) ||
                string.Equals(lower, "asset_registry.yaml", StringComparison.Ordinal))
            {
                return BlunderInputFileKind.AssetRegistry;
            }

            if (lower.EndsWith("/world_audio.yaml", StringComparison.Ordinal) ||
                string.Equals(lower, "world_audio.yaml", StringComparison.Ordinal))
            {
                return BlunderInputFileKind.WorldAudio;
            }

            if (lower.EndsWith(".scene.asset", StringComparison.Ordinal))
            {
                return BlunderInputFileKind.SceneAsset;
            }

            return BlunderInputFileKind.None;
        }

        public static ParsedBlunderFile ParseAssetRegistryYaml(string text)
        {
            List<AssetEntry> assets = new List<AssetEntry>();
            HashSet<string> audioKeys = new HashSet<string>(StringComparer.Ordinal);

            bool inAssets = false;
            int pos = 0;
            int len = text.Length;
            while (pos < len)
            {
                string line = ReadNextLine(text, ref pos);
                string trimmed = line.Trim();
                if (trimmed.Length == 0 || trimmed[0] == '#')
                {
                    continue;
                }

                if (StartsWithKey(line, "assets"))
                {
                    inAssets = true;
                    continue;
                }

                if (inAssets && !char.IsWhiteSpace(line[0]))
                {
                    inAssets = false;
                    continue;
                }

                if (!inAssets)
                {
                    continue;
                }

                if (!TryParseIndentedGuidMapping(line, out string guid, out string rawPath))
                {
                    continue;
                }

                string virtualPath = NormalizePath(UnquoteYamlScalar(rawPath));
                if (virtualPath.Length == 0)
                {
                    continue;
                }

                if (IsAudioPath(virtualPath))
                {
                    audioKeys.Add(StripAudioPrefix(virtualPath));
                }
                else
                {
                    assets.Add(new AssetEntry(guid.ToLowerInvariant(), virtualPath));
                }
            }

            assets.Sort((a, b) => StringComparer.Ordinal.Compare(a.VirtualPath, b.VirtualPath));
            List<string> sortedAudio = new List<string>(audioKeys);
            sortedAudio.Sort(StringComparer.Ordinal);

            return new ParsedBlunderFile(
                BlunderInputFileKind.AssetRegistry,
                new EquatableArray<AssetEntry>(assets.ToImmutableArray()),
                new EquatableArray<string>(sortedAudio.ToImmutableArray()),
                EquatableArray<string>.Empty,
                EquatableArray<string>.Empty,
                EquatableArray<string>.Empty,
                EquatableArray<string>.Empty);
        }

        public static ParsedBlunderFile ParseWorldAudioYaml(string text)
        {
            HashSet<string> audioKeys = new HashSet<string>(StringComparer.Ordinal);
            bool inListSection = false;
            int pos = 0;
            int len = text.Length;

            while (pos < len)
            {
                string line = ReadNextLine(text, ref pos);
                string trimmed = line.Trim();
                if (trimmed.Length == 0 || trimmed[0] == '#')
                {
                    continue;
                }

                if (TryParseTopLevelScalar(line, "intro_clip", out string introVal))
                {
                    inListSection = false;
                    AddNormalizedAudioKey(audioKeys, introVal);
                    continue;
                }

                if (TryParseTopLevelScalar(line, "outro_clip", out string outroVal))
                {
                    inListSection = false;
                    AddNormalizedAudioKey(audioKeys, outroVal);
                    continue;
                }

                if (StartsWithKey(line, "music_layers") || StartsWithKey(line, "clips"))
                {
                    inListSection = true;
                    continue;
                }

                if (!char.IsWhiteSpace(line[0]))
                {
                    inListSection = false;
                    continue;
                }

                if (inListSection && TryParseYamlListItem(trimmed, out string itemVal))
                {
                    AddNormalizedAudioKey(audioKeys, itemVal);
                }
            }

            List<string> sortedAudio = new List<string>(audioKeys);
            sortedAudio.Sort(StringComparer.Ordinal);

            return new ParsedBlunderFile(
                BlunderInputFileKind.WorldAudio,
                EquatableArray<AssetEntry>.Empty,
                new EquatableArray<string>(sortedAudio.ToImmutableArray()),
                EquatableArray<string>.Empty,
                EquatableArray<string>.Empty,
                EquatableArray<string>.Empty,
                EquatableArray<string>.Empty);
        }

        public static ParsedBlunderFile ParseSceneAssetJson(string text)
        {
            HashSet<string> entities = new HashSet<string>(StringComparer.Ordinal);
            HashSet<string> groups = new HashSet<string>(StringComparer.Ordinal);
            HashSet<string> clips = new HashSet<string>(StringComparer.Ordinal);
            HashSet<string> states = new HashSet<string>(StringComparer.Ordinal);

            if (!string.IsNullOrEmpty(text))
            {
                int start = text[0] == '\uFEFF' ? 1 : 0;
                SceneJsonScanner scanner = new SceneJsonScanner(text, start);
                scanner.ParseRoot(entities, groups, clips, states);
            }

            return new ParsedBlunderFile(
                BlunderInputFileKind.SceneAsset,
                EquatableArray<AssetEntry>.Empty,
                EquatableArray<string>.Empty,
                ToSortedEquatable(entities),
                ToSortedEquatable(groups),
                ToSortedEquatable(clips),
                ToSortedEquatable(states));
        }

        private static EquatableArray<string> ToSortedEquatable(HashSet<string> set)
        {
            if (set.Count == 0)
            {
                return EquatableArray<string>.Empty;
            }

            List<string> list = new List<string>(set);
            list.Sort(StringComparer.Ordinal);
            return new EquatableArray<string>(list.ToImmutableArray());
        }

        private static void AddNormalizedAudioKey(HashSet<string> audioKeys, string rawVal)
        {
            string normalized = NormalizePath(UnquoteYamlScalar(rawVal)).TrimStart('/');
            if (normalized.Length > 0)
            {
                audioKeys.Add(normalized);
            }
        }

        private static bool IsAudioPath(string virtualPath)
        {
            string lower = virtualPath.ToLowerInvariant();
            for (int i = 0; i < s_audioExtensions.Length; i++)
            {
                if (lower.EndsWith(s_audioExtensions[i], StringComparison.Ordinal))
                {
                    return true;
                }
            }

            return false;
        }

        private static string StripAudioPrefix(string virtualPath)
        {
            string trimmed = virtualPath.TrimStart('/');
            string lower = trimmed.ToLowerInvariant();
            for (int i = 0; i < s_audioRootPrefixes.Length; i++)
            {
                string prefix = s_audioRootPrefixes[i];
                if (lower.StartsWith(prefix, StringComparison.Ordinal))
                {
                    return trimmed.Substring(prefix.Length);
                }
            }

            return trimmed;
        }

        private static string ReadNextLine(string text, ref int pos)
        {
            int start = pos;
            int len = text.Length;
            while (pos < len)
            {
                char ch = text[pos];
                if (ch == '\r' || ch == '\n')
                {
                    int end = pos;
                    pos++;
                    if (ch == '\r' && pos < len && text[pos] == '\n')
                    {
                        pos++;
                    }

                    return text.Substring(start, end - start);
                }

                pos++;
            }

            return text.Substring(start, len - start);
        }

        private static string UnquoteYamlScalar(string raw)
        {
            string trimmed = raw.Trim();
            if (trimmed.Length >= 2)
            {
                char first = trimmed[0];
                char last = trimmed[trimmed.Length - 1];
                if ((first == '"' && last == '"') || (first == '\'' && last == '\''))
                {
                    return trimmed.Substring(1, trimmed.Length - 2);
                }
            }

            return trimmed;
        }

        private static bool StartsWithKey(string line, string key)
        {
            if (!line.StartsWith(key, StringComparison.Ordinal))
            {
                return false;
            }

            int i = key.Length;
            while (i < line.Length && (line[i] == ' ' || line[i] == '\t'))
            {
                i++;
            }

            return i < line.Length && line[i] == ':';
        }

        private static bool TryParseTopLevelScalar(string line, string key, out string value)
        {
            value = string.Empty;
            if (!line.StartsWith(key, StringComparison.Ordinal))
            {
                return false;
            }

            int i = key.Length;
            while (i < line.Length && (line[i] == ' ' || line[i] == '\t'))
            {
                i++;
            }

            if (i >= line.Length || line[i] != ':')
            {
                return false;
            }

            value = line.Substring(i + 1).Trim();
            return value.Length > 0;
        }

        private static bool TryParseYamlListItem(string trimmedLine, out string value)
        {
            value = string.Empty;
            if (trimmedLine.Length < 2 || trimmedLine[0] != '-')
            {
                return false;
            }

            if (trimmedLine[1] != ' ' && trimmedLine[1] != '\t')
            {
                return false;
            }

            value = trimmedLine.Substring(1).Trim();
            return value.Length > 0;
        }

        private static bool TryParseIndentedGuidMapping(string line, out string guid, out string value)
        {
            guid = string.Empty;
            value = string.Empty;

            if (line.Length == 0 || !char.IsWhiteSpace(line[0]))
            {
                return false;
            }

            int i = 0;
            while (i < line.Length && char.IsWhiteSpace(line[i]))
            {
                i++;
            }

            int guidStart = i;
            while (i < line.Length && IsGuidChar(line[i]))
            {
                i++;
            }

            int guidLen = i - guidStart;
            if (guidLen < 8)
            {
                return false;
            }

            while (i < line.Length && (line[i] == ' ' || line[i] == '\t'))
            {
                i++;
            }

            if (i >= line.Length || line[i] != ':')
            {
                return false;
            }

            guid = line.Substring(guidStart, guidLen);
            value = line.Substring(i + 1).Trim();
            return value.Length > 0;
        }

        private static bool IsGuidChar(char ch) =>
            (ch >= '0' && ch <= '9') ||
            (ch >= 'a' && ch <= 'f') ||
            (ch >= 'A' && ch <= 'F') ||
            ch == '-';

        /// <summary>
        /// Single-pass streaming JSON scanner mirroring tools/vscode-blunder/src/sceneParser.ts.
        /// Resilient to malformed inputs and never allocates DOM trees.
        /// </summary>
        private sealed class SceneJsonScanner
        {
            private readonly string _text;
            private readonly int _len;
            private int _pos;

            public SceneJsonScanner(string text, int start)
            {
                _text = text;
                _len = text.Length;
                _pos = start;
            }

            public void ParseRoot(
                HashSet<string> entities,
                HashSet<string> groups,
                HashSet<string> clips,
                HashSet<string> states)
            {
                if (!ExpectChar('{'))
                {
                    return;
                }

                SkipWhitespace();
                if (Peek() == '}')
                {
                    return;
                }

                while (_pos < _len)
                {
                    string? key = ReadString();
                    if (key == null || !ExpectChar(':'))
                    {
                        return;
                    }

                    if (key == "entities")
                    {
                        ParseEntitiesArray(entities, groups, clips, states);
                    }
                    else
                    {
                        if (!SkipValue())
                        {
                            return;
                        }
                    }

                    SkipWhitespace();
                    if (Peek() == ',')
                    {
                        _pos++;
                    }
                    else
                    {
                        break;
                    }
                }
            }

            private void ParseEntitiesArray(
                HashSet<string> entities,
                HashSet<string> groups,
                HashSet<string> clips,
                HashSet<string> states)
            {
                if (!ExpectChar('['))
                {
                    SkipValue();
                    return;
                }

                SkipWhitespace();
                if (Peek() == ']')
                {
                    _pos++;
                    return;
                }

                while (_pos < _len)
                {
                    SkipWhitespace();
                    if (Peek() == '{')
                    {
                        if (!ParseEntity(entities, groups, clips, states))
                        {
                            return;
                        }
                    }
                    else if (!SkipValue())
                    {
                        return;
                    }

                    SkipWhitespace();
                    if (Peek() == ',')
                    {
                        _pos++;
                    }
                    else
                    {
                        break;
                    }
                }

                ExpectChar(']');
            }

            private bool ParseEntity(
                HashSet<string> entities,
                HashSet<string> groups,
                HashSet<string> clips,
                HashSet<string> states)
            {
                if (!ExpectChar('{'))
                {
                    return SkipValue();
                }

                SkipWhitespace();
                if (Peek() == '}')
                {
                    _pos++;
                    return true;
                }

                while (_pos < _len)
                {
                    string? key = ReadString();
                    if (key == null || !ExpectChar(':'))
                    {
                        return false;
                    }

                    if (key == "name")
                    {
                        SkipWhitespace();
                        if (Peek() == '"')
                        {
                            string? name = ReadString();
                            if (!string.IsNullOrEmpty(name))
                            {
                                entities.Add(name!);
                            }
                        }
                        else if (!SkipValue())
                        {
                            return false;
                        }
                    }
                    else if (key == "groups")
                    {
                        ParseStringArray(groups);
                    }
                    else if (key == "animationPlayer")
                    {
                        ParseNestedObjectKeys("clips", clips);
                    }
                    else if (key == "animationTree")
                    {
                        ParseNestedObjectKeys("states", states);
                    }
                    else
                    {
                        if (!SkipValue())
                        {
                            return false;
                        }
                    }

                    SkipWhitespace();
                    if (Peek() == ',')
                    {
                        _pos++;
                    }
                    else
                    {
                        break;
                    }
                }

                return ExpectChar('}');
            }

            private void ParseStringArray(HashSet<string> target)
            {
                if (!ExpectChar('['))
                {
                    SkipValue();
                    return;
                }

                SkipWhitespace();
                if (Peek() == ']')
                {
                    _pos++;
                    return;
                }

                while (_pos < _len)
                {
                    SkipWhitespace();
                    if (Peek() == '"')
                    {
                        string? value = ReadString();
                        if (!string.IsNullOrEmpty(value))
                        {
                            target.Add(value!);
                        }
                    }
                    else if (!SkipValue())
                    {
                        return;
                    }

                    SkipWhitespace();
                    if (Peek() == ',')
                    {
                        _pos++;
                    }
                    else
                    {
                        break;
                    }
                }

                ExpectChar(']');
            }

            private void ParseNestedObjectKeys(string childObjectKey, HashSet<string> target)
            {
                if (!ExpectChar('{'))
                {
                    SkipValue();
                    return;
                }

                SkipWhitespace();
                if (Peek() == '}')
                {
                    _pos++;
                    return;
                }

                while (_pos < _len)
                {
                    string? key = ReadString();
                    if (key == null || !ExpectChar(':'))
                    {
                        return;
                    }

                    if (key == childObjectKey)
                    {
                        SkipWhitespace();
                        if (Peek() == '{')
                        {
                            ExpectChar('{');
                            SkipWhitespace();
                            if (Peek() != '}')
                            {
                                while (_pos < _len)
                                {
                                    string? entryKey = ReadString();
                                    if (entryKey == null || !ExpectChar(':'))
                                    {
                                        return;
                                    }

                                    if (entryKey.Length > 0)
                                    {
                                        target.Add(entryKey);
                                    }

                                    if (!SkipValue())
                                    {
                                        return;
                                    }

                                    SkipWhitespace();
                                    if (Peek() == ',')
                                    {
                                        _pos++;
                                    }
                                    else
                                    {
                                        break;
                                    }
                                }
                            }

                            ExpectChar('}');
                        }
                        else if (!SkipValue())
                        {
                            return;
                        }
                    }
                    else if (!SkipValue())
                    {
                        return;
                    }

                    SkipWhitespace();
                    if (Peek() == ',')
                    {
                        _pos++;
                    }
                    else
                    {
                        break;
                    }
                }

                ExpectChar('}');
            }

            private void SkipWhitespace()
            {
                while (_pos < _len)
                {
                    char ch = _text[_pos];
                    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r')
                    {
                        _pos++;
                    }
                    else
                    {
                        break;
                    }
                }
            }

            private char Peek() => _pos < _len ? _text[_pos] : '\0';

            private bool ExpectChar(char expected)
            {
                SkipWhitespace();
                if (Peek() != expected)
                {
                    return false;
                }

                _pos++;
                return true;
            }

            private string? ReadString()
            {
                SkipWhitespace();
                if (Peek() != '"')
                {
                    return null;
                }

                _pos++;
                int fastStart = _pos;
                while (_pos < _len)
                {
                    char ch = _text[_pos];
                    if (ch == '"')
                    {
                        string result = _text.Substring(fastStart, _pos - fastStart);
                        _pos++;
                        return result;
                    }

                    if (ch == '\\')
                    {
                        break;
                    }

                    _pos++;
                }

                if (_pos >= _len)
                {
                    return null;
                }

                StringBuilder sb = new StringBuilder();
                if (_pos > fastStart)
                {
                    sb.Append(_text, fastStart, _pos - fastStart);
                }

                while (_pos < _len)
                {
                    char ch = _text[_pos++];
                    if (ch == '"')
                    {
                        return sb.ToString();
                    }

                    if (ch == '\\')
                    {
                        if (_pos >= _len)
                        {
                            return null;
                        }

                        char esc = _text[_pos++];
                        switch (esc)
                        {
                            case '"':
                                sb.Append('"');
                                break;
                            case '\\':
                                sb.Append('\\');
                                break;
                            case '/':
                                sb.Append('/');
                                break;
                            case 'b':
                                sb.Append('\b');
                                break;
                            case 'f':
                                sb.Append('\f');
                                break;
                            case 'n':
                                sb.Append('\n');
                                break;
                            case 'r':
                                sb.Append('\r');
                                break;
                            case 't':
                                sb.Append('\t');
                                break;
                            case 'u':
                                if (_pos + 4 <= _len &&
                                    ushort.TryParse(
                                        _text.Substring(_pos, 4),
                                        NumberStyles.HexNumber,
                                        CultureInfo.InvariantCulture,
                                        out ushort code))
                                {
                                    sb.Append((char)code);
                                    _pos += 4;
                                }
                                break;
                            default:
                                sb.Append(esc);
                                break;
                        }
                    }
                    else
                    {
                        sb.Append(ch);
                    }
                }

                return null;
            }

            private bool SkipStringFast()
            {
                if (Peek() != '"')
                {
                    return false;
                }

                _pos++;
                while (_pos < _len)
                {
                    char ch = _text[_pos++];
                    if (ch == '"')
                    {
                        return true;
                    }

                    if (ch == '\\' && _pos < _len)
                    {
                        _pos++;
                    }
                }

                return false;
            }

            private bool SkipValue()
            {
                SkipWhitespace();
                char ch = Peek();
                if (ch == '\0')
                {
                    return false;
                }

                if (ch == '"')
                {
                    return SkipStringFast();
                }

                if (ch == '{' || ch == '[')
                {
                    int depth = 0;
                    while (_pos < _len)
                    {
                        char cur = _text[_pos];
                        if (cur == '"')
                        {
                            if (!SkipStringFast())
                            {
                                return false;
                            }

                            continue;
                        }

                        if (cur == '{' || cur == '[')
                        {
                            depth++;
                        }
                        else if (cur == '}' || cur == ']')
                        {
                            depth--;
                            if (depth == 0)
                            {
                                _pos++;
                                return true;
                            }
                        }

                        _pos++;
                    }

                    return false;
                }

                int start = _pos;
                while (_pos < _len)
                {
                    char cur = _text[_pos];
                    if (cur == ',' || cur == '}' || cur == ']' ||
                        cur == ' ' || cur == '\t' || cur == '\n' || cur == '\r')
                    {
                        break;
                    }

                    _pos++;
                }

                return _pos > start;
            }
        }
    }
}
