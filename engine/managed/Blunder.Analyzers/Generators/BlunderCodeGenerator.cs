using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Text;

namespace Blunder.Analyzers.Generators
{
    // Single-DLL analyzer+generator+code-fix layout: BlunderCodeGenerator only uses
    // Microsoft.CodeAnalysis(.CSharp), never Workspaces.
#pragma warning disable RS1038
    [Generator(LanguageNames.CSharp)]
    public sealed class BlunderCodeGenerator : IIncrementalGenerator
#pragma warning restore RS1038
    {
        public void Initialize(IncrementalGeneratorInitializationContext context)
        {
            IncrementalValueProvider<bool> hasReferencedGeneratedTypes =
                context.CompilationProvider.Select((compilation, _) =>
                    compilation.GetTypesByMetadataName("BlunderGenerated.Groups").Length > 0);

            IncrementalValuesProvider<ParsedBlunderFile> parsedFiles =
                context.AdditionalTextsProvider
                    .Where(static text =>
                        BlunderProjectFileParsers.ClassifyInputFile(text.Path) != BlunderInputFileKind.None)
                    .Select(static (text, ct) => ParseAdditionalFile(text, ct));

            IncrementalValueProvider<ImmutableArray<ParsedBlunderFile>> collected =
                parsedFiles.Collect();

            context.RegisterSourceOutput(
                collected.Combine(hasReferencedGeneratedTypes),
                static (spc, tuple) => EmitSources(spc, tuple.Left, tuple.Right));
        }

        private static ParsedBlunderFile ParseAdditionalFile(
            AdditionalText additionalText,
            CancellationToken cancellationToken)
        {
            BlunderInputFileKind kind = BlunderProjectFileParsers.ClassifyInputFile(additionalText.Path);
            SourceText? sourceText = additionalText.GetText(cancellationToken);
            string content = sourceText != null ? sourceText.ToString() : string.Empty;

            switch (kind)
            {
                case BlunderInputFileKind.AssetRegistry:
                    return BlunderProjectFileParsers.ParseAssetRegistryYaml(content);

                case BlunderInputFileKind.WorldAudio:
                    return BlunderProjectFileParsers.ParseWorldAudioYaml(content);

                case BlunderInputFileKind.SceneAsset:
                    return BlunderProjectFileParsers.ParseSceneAssetJson(content);

                default:
                    return new ParsedBlunderFile(
                        BlunderInputFileKind.None,
                        EquatableArray<AssetEntry>.Empty,
                        EquatableArray<string>.Empty,
                        EquatableArray<string>.Empty,
                        EquatableArray<string>.Empty,
                        EquatableArray<string>.Empty,
                        EquatableArray<string>.Empty);
            }
        }

        private static void EmitSources(
            SourceProductionContext context,
            ImmutableArray<ParsedBlunderFile> files,
            bool hasReferencedGeneratedTypes)
        {
            if (hasReferencedGeneratedTypes || files.IsDefaultOrEmpty)
            {
                return;
            }

            Dictionary<string, string> guidByVirtualPath =
                new Dictionary<string, string>(StringComparer.Ordinal);
            HashSet<string> audioKeys = new HashSet<string>(StringComparer.Ordinal);
            HashSet<string> entities = new HashSet<string>(StringComparer.Ordinal);
            HashSet<string> groups = new HashSet<string>(StringComparer.Ordinal);
            HashSet<string> clips = new HashSet<string>(StringComparer.Ordinal);
            HashSet<string> states = new HashSet<string>(StringComparer.Ordinal);

            bool sawAnyMatchedFile = false;
            for (int i = 0; i < files.Length; i++)
            {
                ParsedBlunderFile file = files[i];
                if (file.Kind == BlunderInputFileKind.None)
                {
                    continue;
                }

                sawAnyMatchedFile = true;

                foreach (AssetEntry asset in file.Assets.Items)
                {
                    if (!guidByVirtualPath.TryGetValue(asset.VirtualPath, out string? existingGuid) ||
                        StringComparer.Ordinal.Compare(asset.Guid, existingGuid) < 0)
                    {
                        guidByVirtualPath[asset.VirtualPath] = asset.Guid;
                    }
                }

                AddAll(audioKeys, file.AudioKeys.Items);
                AddAll(entities, file.Entities.Items);
                AddAll(groups, file.Groups.Items);
                AddAll(clips, file.Clips.Items);
                AddAll(states, file.States.Items);
            }

            if (!sawAnyMatchedFile)
            {
                return;
            }

            EmitSimpleClass(context, "BlunderGenerated.Groups.g.cs", "Groups", groups);
            EmitSimpleClass(context, "BlunderGenerated.Clips.g.cs", "Clips", clips);
            EmitSimpleClass(context, "BlunderGenerated.States.g.cs", "States", states);
            EmitAssetsClass(context, guidByVirtualPath);
            EmitSimpleClass(context, "BlunderGenerated.Audio.g.cs", "Audio", audioKeys);
            EmitSimpleClass(context, "BlunderGenerated.Entities.g.cs", "Entities", entities);
        }

        private static void AddAll(HashSet<string> target, ImmutableArray<string> items)
        {
            for (int i = 0; i < items.Length; i++)
            {
                target.Add(items[i]);
            }
        }

        private static void EmitSimpleClass(
            SourceProductionContext context,
            string hintName,
            string className,
            HashSet<string> rawValues)
        {
            List<GeneratedConstant> constants = IdentifierSanitizer.ResolveUniqueIdentifiers(rawValues);
            StringBuilder sb = new StringBuilder(256 + (constants.Count * 64));
            sb.AppendLine("// <auto-generated/>");
            sb.AppendLine("#nullable enable");
            sb.AppendLine();
            sb.AppendLine("namespace BlunderGenerated");
            sb.AppendLine("{");
            sb.Append("    public static class ");
            sb.AppendLine(className);
            sb.AppendLine("    {");

            for (int i = 0; i < constants.Count; i++)
            {
                GeneratedConstant c = constants[i];
                sb.Append("        public const string ");
                sb.Append(IdentifierSanitizer.FormatMemberName(c.Identifier));
                sb.Append(" = \"");
                sb.Append(IdentifierSanitizer.EscapeCSharpString(c.RawValue));
                sb.AppendLine("\";");
            }

            sb.AppendLine("    }");
            sb.AppendLine("}");

            context.AddSource(hintName, SourceText.From(sb.ToString(), Encoding.UTF8));
        }

        private static void EmitAssetsClass(
            SourceProductionContext context,
            Dictionary<string, string> guidByVirtualPath)
        {
            List<GeneratedConstant> constants =
                IdentifierSanitizer.ResolveUniqueIdentifiers(guidByVirtualPath.Keys, guidByVirtualPath);

            StringBuilder sb = new StringBuilder(512 + (constants.Count * 128));
            sb.AppendLine("// <auto-generated/>");
            sb.AppendLine("#nullable enable");
            sb.AppendLine();
            sb.AppendLine("namespace BlunderGenerated");
            sb.AppendLine("{");
            sb.AppendLine("    public static class Assets");
            sb.AppendLine("    {");

            for (int i = 0; i < constants.Count; i++)
            {
                GeneratedConstant c = constants[i];
                sb.Append("        public const string ");
                sb.Append(IdentifierSanitizer.FormatMemberName(c.Identifier));
                sb.Append(" = \"");
                sb.Append(IdentifierSanitizer.EscapeCSharpString(c.RawValue));
                sb.AppendLine("\";");
            }

            if (constants.Count > 0)
            {
                sb.AppendLine();
            }

            sb.AppendLine("        public static class Guids");
            sb.AppendLine("        {");

            for (int i = 0; i < constants.Count; i++)
            {
                GeneratedConstant c = constants[i];
                sb.Append("            public const string ");
                sb.Append(IdentifierSanitizer.FormatMemberName(c.Identifier));
                sb.Append(" = \"");
                sb.Append(IdentifierSanitizer.EscapeCSharpString(c.SecondaryValue ?? string.Empty));
                sb.AppendLine("\";");
            }

            sb.AppendLine("        }");
            sb.AppendLine("    }");
            sb.AppendLine("}");

            context.AddSource("BlunderGenerated.Assets.g.cs", SourceText.From(sb.ToString(), Encoding.UTF8));
        }
    }
}
