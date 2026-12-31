using System.Collections.Generic;
using System.Collections.Immutable;
using System.Composition;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CodeActions;
using Microsoft.CodeAnalysis.CodeFixes;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace Blunder.Analyzers.CodeFixes
{
    [ExportCodeFixProvider(LanguageNames.CSharp, Name = nameof(FixLifecycleOverrideCodeFixProvider))]
    [Shared]
    public sealed class FixLifecycleOverrideCodeFixProvider : CodeFixProvider
    {
        private const string Title = "Change lifecycle method to 'public override'";

        public override ImmutableArray<string> FixableDiagnosticIds =>
            ImmutableArray.Create(DiagnosticIds.InvalidLifecycleMethod);

        public override FixAllProvider GetFixAllProvider() => WellKnownFixAllProviders.BatchFixer;

        public override async Task RegisterCodeFixesAsync(CodeFixContext context)
        {
            Diagnostic diagnostic = context.Diagnostics.First();
            if (!diagnostic.Properties.TryGetValue(DiagnosticIds.CanFixOverrideProperty, out string? canFix) ||
                canFix != "true")
            {
                return;
            }

            SyntaxNode? root = await context.Document.GetSyntaxRootAsync(context.CancellationToken).ConfigureAwait(false);
            if (root == null)
            {
                return;
            }

            SyntaxNode? node = root.FindNode(diagnostic.Location.SourceSpan, getInnermostNodeForTie: true);
            MethodDeclarationSyntax? methodDecl = node?.FirstAncestorOrSelf<MethodDeclarationSyntax>();
            if (methodDecl == null)
            {
                return;
            }

            context.RegisterCodeFix(
                CodeAction.Create(
                    title: Title,
                    createChangedDocument: ct => FixModifiersAsync(context.Document, methodDecl, ct),
                    equivalenceKey: Title),
                diagnostic);
        }

        private static async Task<Document> FixModifiersAsync(
            Document document,
            MethodDeclarationSyntax methodDecl,
            CancellationToken ct)
        {
            SyntaxNode? root = await document.GetSyntaxRootAsync(ct).ConfigureAwait(false);
            if (root == null)
            {
                return document;
            }

            SyntaxTriviaList leadingTrivia = methodDecl.Modifiers.Count > 0
                ? methodDecl.Modifiers[0].LeadingTrivia
                : methodDecl.ReturnType.GetLeadingTrivia();

            List<SyntaxToken> newModifiers = new List<SyntaxToken>
            {
                SyntaxFactory.Token(SyntaxKind.PublicKeyword)
                    .WithLeadingTrivia(leadingTrivia)
                    .WithTrailingTrivia(SyntaxFactory.Space),
                SyntaxFactory.Token(SyntaxKind.OverrideKeyword)
                    .WithTrailingTrivia(SyntaxFactory.Space),
            };

            foreach (SyntaxToken modifier in methodDecl.Modifiers)
            {
                if (modifier.IsKind(SyntaxKind.PrivateKeyword) ||
                    modifier.IsKind(SyntaxKind.ProtectedKeyword) ||
                    modifier.IsKind(SyntaxKind.InternalKeyword) ||
                    modifier.IsKind(SyntaxKind.PublicKeyword) ||
                    modifier.IsKind(SyntaxKind.NewKeyword) ||
                    modifier.IsKind(SyntaxKind.VirtualKeyword) ||
                    modifier.IsKind(SyntaxKind.OverrideKeyword))
                {
                    continue;
                }

                newModifiers.Add(modifier.WithLeadingTrivia(SyntaxTriviaList.Empty));
            }

            MethodDeclarationSyntax updatedMethod = methodDecl.WithModifiers(SyntaxFactory.TokenList(newModifiers));
            if (methodDecl.Modifiers.Count == 0)
            {
                updatedMethod = updatedMethod.WithReturnType(
                    methodDecl.ReturnType.WithLeadingTrivia(SyntaxTriviaList.Empty));
            }

            SyntaxNode newRoot = root.ReplaceNode(methodDecl, updatedMethod);
            return document.WithSyntaxRoot(newRoot);
        }
    }
}
