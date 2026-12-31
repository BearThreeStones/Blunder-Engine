using System;
using System.Collections.Generic;
using System.Text;
using Microsoft.CodeAnalysis.CSharp;

namespace Blunder.Analyzers.Generators
{
    internal readonly struct GeneratedConstant : IComparable<GeneratedConstant>
    {
        public GeneratedConstant(string identifier, string rawValue, string? secondaryValue = null)
        {
            Identifier = identifier;
            RawValue = rawValue;
            SecondaryValue = secondaryValue;
        }

        public string Identifier { get; }
        public string RawValue { get; }
        public string? SecondaryValue { get; }

        public int CompareTo(GeneratedConstant other) =>
            StringComparer.Ordinal.Compare(Identifier, other.Identifier);
    }

    internal static class IdentifierSanitizer
    {
        private static readonly HashSet<string> s_objectStaticMembers = new HashSet<string>(StringComparer.Ordinal)
        {
            "Equals",
            "ReferenceEquals",
            "GetHashCode",
            "GetType",
            "ToString",
        };

        public static bool IsExactSafeIdentifier(string raw)
        {
            if (string.IsNullOrEmpty(raw))
            {
                return false;
            }

            if (!IsAsciiIdentStart(raw[0]))
            {
                return false;
            }

            for (int i = 1; i < raw.Length; i++)
            {
                if (!IsAsciiIdentPart(raw[i]))
                {
                    return false;
                }
            }

            if (IsCSharpKeyword(raw) || s_objectStaticMembers.Contains(raw))
            {
                return false;
            }

            return true;
        }

        public static string Sanitize(string raw)
        {
            if (string.IsNullOrEmpty(raw))
            {
                return "_";
            }

            StringBuilder sb = new StringBuilder(raw.Length + 2);
            bool lastWasUnderscore = false;
            for (int i = 0; i < raw.Length; i++)
            {
                char ch = raw[i];
                if (IsAsciiIdentPart(ch))
                {
                    sb.Append(ch);
                    lastWasUnderscore = (ch == '_');
                }
                else
                {
                    if (!lastWasUnderscore)
                    {
                        sb.Append('_');
                        lastWasUnderscore = true;
                    }
                }
            }

            string id = sb.ToString();
            bool hadLeadingUnderscore = raw[0] == '_';
            if (!hadLeadingUnderscore)
            {
                id = id.TrimStart('_');
            }

            id = id.TrimEnd('_');
            if (id.Length == 0)
            {
                return "_";
            }

            if (id[0] >= '0' && id[0] <= '9')
            {
                id = "_" + id;
            }

            if (s_objectStaticMembers.Contains(id))
            {
                id += "_";
            }

            return id;
        }

        public static string FormatMemberName(string identifier)
        {
            if (IsCSharpKeyword(identifier))
            {
                return "@" + identifier;
            }

            return identifier;
        }

        public static List<GeneratedConstant> ResolveUniqueIdentifiers(
            IEnumerable<string> rawValues,
            IReadOnlyDictionary<string, string>? secondaryByRaw = null)
        {
            HashSet<string> uniqueRaw = new HashSet<string>(StringComparer.Ordinal);
            foreach (string raw in rawValues)
            {
                if (!string.IsNullOrEmpty(raw))
                {
                    uniqueRaw.Add(raw);
                }
            }

            List<string> sortedRaw = new List<string>(uniqueRaw);
            sortedRaw.Sort(StringComparer.Ordinal);

            HashSet<string> usedNames = new HashSet<string>(StringComparer.Ordinal);
            Dictionary<string, string> assigned = new Dictionary<string, string>(sortedRaw.Count, StringComparer.Ordinal);

            // Pass 1: exact safe identifiers claim their own name first.
            for (int i = 0; i < sortedRaw.Count; i++)
            {
                string raw = sortedRaw[i];
                if (IsExactSafeIdentifier(raw) && usedNames.Add(raw))
                {
                    assigned[raw] = raw;
                }
            }

            // Pass 2: sanitized and colliding names receive deterministic _2, _3, ... suffixes.
            for (int i = 0; i < sortedRaw.Count; i++)
            {
                string raw = sortedRaw[i];
                if (assigned.ContainsKey(raw))
                {
                    continue;
                }

                string baseId = Sanitize(raw);
                if (usedNames.Add(baseId))
                {
                    assigned[raw] = baseId;
                    continue;
                }

                int suffix = 2;
                while (true)
                {
                    string candidate = baseId + "_" + suffix.ToString(System.Globalization.CultureInfo.InvariantCulture);
                    if (usedNames.Add(candidate))
                    {
                        assigned[raw] = candidate;
                        break;
                    }

                    suffix++;
                }
            }

            List<GeneratedConstant> result = new List<GeneratedConstant>(sortedRaw.Count);
            for (int i = 0; i < sortedRaw.Count; i++)
            {
                string raw = sortedRaw[i];
                string? secondary = null;
                if (secondaryByRaw != null)
                {
                    secondaryByRaw.TryGetValue(raw, out secondary);
                }

                result.Add(new GeneratedConstant(assigned[raw], raw, secondary));
            }

            result.Sort();
            return result;
        }

        public static string EscapeCSharpString(string raw)
        {
            StringBuilder sb = new StringBuilder(raw.Length + 4);
            for (int i = 0; i < raw.Length; i++)
            {
                char ch = raw[i];
                switch (ch)
                {
                    case '\\':
                        sb.Append("\\\\");
                        break;
                    case '"':
                        sb.Append("\\\"");
                        break;
                    case '\r':
                        sb.Append("\\r");
                        break;
                    case '\n':
                        sb.Append("\\n");
                        break;
                    case '\t':
                        sb.Append("\\t");
                        break;
                    case '\0':
                        sb.Append("\\0");
                        break;
                    default:
                        if (ch < 0x20)
                        {
                            sb.Append("\\u");
                            sb.Append(((int)ch).ToString("x4", System.Globalization.CultureInfo.InvariantCulture));
                        }
                        else
                        {
                            sb.Append(ch);
                        }
                        break;
                }
            }

            return sb.ToString();
        }

        private static bool IsAsciiIdentStart(char ch) =>
            (ch >= 'A' && ch <= 'Z') ||
            (ch >= 'a' && ch <= 'z') ||
            ch == '_';

        private static bool IsAsciiIdentPart(char ch) =>
            IsAsciiIdentStart(ch) || (ch >= '0' && ch <= '9');

        private static bool IsCSharpKeyword(string id) =>
            SyntaxFacts.GetKeywordKind(id) != SyntaxKind.None ||
            SyntaxFacts.GetContextualKeywordKind(id) != SyntaxKind.None;
    }
}
