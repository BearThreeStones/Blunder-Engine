using System.Collections.Immutable;
using System.IO;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CodeActions;
using Microsoft.CodeAnalysis.CodeFixes;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Text;
using Xunit;

namespace Blunder.Analyzers.Tests;

internal static class AnalyzerTestHelper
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

        string apiLocation = typeof(Blunder.Behaviour).Assembly.Location;
        if (seen.Add(Path.GetFileName(apiLocation)))
        {
            refs.Add(MetadataReference.CreateFromFile(apiLocation));
        }

        return refs.ToImmutableArray();
    }

    public static async Task<ImmutableArray<Diagnostic>> GetDiagnosticsAsync(
        string source,
        DiagnosticAnalyzer analyzer,
        string assemblyName = "TestGameScripts",
        bool allowCompilerErrors = false)
    {
        Compilation compilation = CreateCompilation(source, assemblyName);
        if (!allowCompilerErrors)
        {
            ImmutableArray<Diagnostic> compilerErrors = compilation.GetDiagnostics()
                .Where(d => d.Severity == DiagnosticSeverity.Error)
                .ToImmutableArray();
            Assert.True(
                compilerErrors.IsEmpty,
                "Unexpected compiler error(s):\n" + string.Join("\n", compilerErrors.Select(d => d.ToString())));
        }

        CompilationWithAnalyzers withAnalyzers = compilation.WithAnalyzers(ImmutableArray.Create(analyzer));
        ImmutableArray<Diagnostic> diagnostics = await withAnalyzers.GetAnalyzerDiagnosticsAsync().ConfigureAwait(false);
        return diagnostics
            .OrderBy(d => d.Location.SourceSpan.Start)
            .ThenBy(d => d.Id, StringComparer.Ordinal)
            .ToImmutableArray();
    }

    public static async Task<int> GetCodeFixCountAsync(
        string source,
        DiagnosticAnalyzer analyzer,
        CodeFixProvider fixProvider,
        string diagnosticId)
    {
        var (document, diagnostic) = await PrepareCodeFixTargetAsync(source, analyzer, diagnosticId).ConfigureAwait(false);
        var actions = new List<CodeAction>();
        var context = new CodeFixContext(
            document,
            diagnostic,
            (action, _) => actions.Add(action),
            CancellationToken.None);
        await fixProvider.RegisterCodeFixesAsync(context).ConfigureAwait(false);
        return actions.Count;
    }

    public static async Task<string> ApplyCodeFixAsync(
        string source,
        DiagnosticAnalyzer analyzer,
        CodeFixProvider fixProvider,
        string diagnosticId)
    {
        var (document, diagnostic) = await PrepareCodeFixTargetAsync(source, analyzer, diagnosticId).ConfigureAwait(false);
        var actions = new List<CodeAction>();
        var context = new CodeFixContext(
            document,
            diagnostic,
            (action, _) => actions.Add(action),
            CancellationToken.None);
        await fixProvider.RegisterCodeFixesAsync(context).ConfigureAwait(false);
        Assert.NotEmpty(actions);

        ImmutableArray<CodeActionOperation> operations =
            await actions[0].GetOperationsAsync(CancellationToken.None).ConfigureAwait(false);
        ApplyChangesOperation applyOp = Assert.Single(operations.OfType<ApplyChangesOperation>());
        Document? updatedDocument = applyOp.ChangedSolution.GetDocument(document.Id);
        Assert.NotNull(updatedDocument);

        SourceText updatedText = await updatedDocument.GetTextAsync().ConfigureAwait(false);
        string result = updatedText.ToString();

        ImmutableArray<Diagnostic> remaining = await GetDiagnosticsAsync(result, analyzer).ConfigureAwait(false);
        Assert.DoesNotContain(remaining, d => d.Id == diagnosticId);
        return result;
    }

    private static async Task<(Document Document, Diagnostic Diagnostic)> PrepareCodeFixTargetAsync(
        string source,
        DiagnosticAnalyzer analyzer,
        string diagnosticId)
    {
        using var workspace = new AdhocWorkspace();
        ProjectId projectId = ProjectId.CreateNewId();
        DocumentId documentId = DocumentId.CreateNewId(projectId);

        Solution solution = workspace.CurrentSolution
            .AddProject(projectId, "TestGameScripts", "TestGameScripts", LanguageNames.CSharp)
            .WithProjectCompilationOptions(
                projectId,
                new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, nullableContextOptions: NullableContextOptions.Enable))
            .WithProjectParseOptions(
                projectId,
                new CSharpParseOptions(LanguageVersion.Latest))
            .AddMetadataReferences(projectId, s_references.Value)
            .AddDocument(documentId, "TestBehaviour.cs", SourceText.From(source));

        Project project = solution.GetProject(projectId)!;
        Compilation compilation = (await project.GetCompilationAsync().ConfigureAwait(false))!;
        CompilationWithAnalyzers withAnalyzers = compilation.WithAnalyzers(ImmutableArray.Create(analyzer));
        ImmutableArray<Diagnostic> diagnostics = await withAnalyzers.GetAnalyzerDiagnosticsAsync().ConfigureAwait(false);
        Diagnostic diagnostic = Assert.Single(diagnostics, d => d.Id == diagnosticId);
        Document document = solution.GetDocument(documentId)!;
        return (document, diagnostic);
    }

    private static Compilation CreateCompilation(string source, string assemblyName)
    {
        SyntaxTree tree = CSharpSyntaxTree.ParseText(
            source,
            new CSharpParseOptions(LanguageVersion.Latest));

        return CSharpCompilation.Create(
            assemblyName,
            new[] { tree },
            s_references.Value,
            new CSharpCompilationOptions(
                OutputKind.DynamicallyLinkedLibrary,
                nullableContextOptions: NullableContextOptions.Enable));
    }
}
