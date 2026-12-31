using System.Collections.Immutable;
using System.Text;
using Blunder.Analyzers.Generators;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Text;

namespace Blunder.Analyzers.Tests;

internal sealed class InMemoryAdditionalText : AdditionalText
{
    private readonly SourceText _text;

    public InMemoryAdditionalText(string path, string content)
    {
        Path = path;
        _text = SourceText.From(content, Encoding.UTF8);
    }

    public override string Path { get; }

    public override SourceText? GetText(CancellationToken cancellationToken = default) => _text;
}

internal static class GeneratorTestHelper
{
    private static readonly Lazy<ImmutableArray<MetadataReference>> s_references = new(CreateReferences);

    private static ImmutableArray<MetadataReference> CreateReferences()
    {
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var refs = new List<MetadataReference>();

        string? tpa = AppContext.GetData("TRUSTED_PLATFORM_ASSEMBLIES") as string;
        if (!string.IsNullOrEmpty(tpa))
        {
            foreach (string path in tpa.Split(Path.PathSeparator))
            {
                if (string.IsNullOrWhiteSpace(path) || !File.Exists(path))
                {
                    continue;
                }

                string fileName = Path.GetFileName(path);
                if (seen.Add(fileName))
                {
                    refs.Add(MetadataReference.CreateFromFile(path));
                }
            }
        }

        return refs.ToImmutableArray();
    }

    public static CSharpCompilation CreateCompilation(
        string[] sources,
        string assemblyName = "TestGame",
        IEnumerable<MetadataReference>? extraReferences = null)
    {
        SyntaxTree[] trees = sources
            .Select((s, i) => CSharpSyntaxTree.ParseText(
                s,
                new CSharpParseOptions(LanguageVersion.Latest),
                path: $"Source{i}.cs"))
            .ToArray();

        IEnumerable<MetadataReference> refs = extraReferences == null
            ? s_references.Value
            : s_references.Value.Concat(extraReferences);

        return CSharpCompilation.Create(
            assemblyName,
            trees,
            refs,
            new CSharpCompilationOptions(
                OutputKind.DynamicallyLinkedLibrary,
                nullableContextOptions: NullableContextOptions.Enable));
    }

    public static (GeneratorDriverRunResult RunResult, Compilation OutputCompilation, ImmutableArray<Diagnostic> Diagnostics) RunGenerator(
        Compilation inputCompilation,
        IEnumerable<AdditionalText> additionalTexts,
        bool trackIncrementalSteps = false)
    {
        var generator = new BlunderCodeGenerator();
        var options = new GeneratorDriverOptions(
            disabledOutputs: IncrementalGeneratorOutputKind.None,
            trackIncrementalGeneratorSteps: trackIncrementalSteps);
        GeneratorDriver driver = CSharpGeneratorDriver.Create(
            generators: new[] { generator.AsSourceGenerator() },
            additionalTexts: additionalTexts,
            driverOptions: options);

        driver = driver.RunGeneratorsAndUpdateCompilation(
            inputCompilation,
            out Compilation outputCompilation,
            out ImmutableArray<Diagnostic> diagnostics);

        return (driver.GetRunResult(), outputCompilation, diagnostics);
    }

    public static MetadataReference EmitToMetadataReference(Compilation compilation)
    {
        using var stream = new MemoryStream();
        var emitResult = compilation.Emit(stream);
        if (!emitResult.Success)
        {
            string errors = string.Join("\n", emitResult.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error));
            throw new InvalidOperationException("Failed to emit test assembly:\n" + errors);
        }

        stream.Position = 0;
        return MetadataReference.CreateFromImage(stream.ToArray());
    }
}
