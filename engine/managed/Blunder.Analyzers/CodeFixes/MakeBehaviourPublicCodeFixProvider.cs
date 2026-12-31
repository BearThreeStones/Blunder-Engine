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
    [ExportCodeFixProvider(LanguageNames.CSharp, Name = nameof(MakeBehaviourPublicCodeFixProvider))]
    [Shared]
    public sealed class MakeBehaviourPublicCodeFixProvider : CodeFixProvider
    {
        private const string Title = "Make Behaviour class public";

        public override ImmutableArray<string> FixableDiagnosticIds =>
            ImmutableArray.Create(DiagnosticIds.BehaviourVisibilityOrGeneric);

        public override FixAllProvider GetFixAllProvider() => WellKnownFixAllProviders.BatchFixer;

        public override async Task RegisterCodeFixesAsync(CodeFixContext context)
        {
            Diagnostic diagnostic = context.Diagnostics.First();
            if (!diagnostic.Properties.TryGetValue(DiagnosticIds.CanFixPublicProperty, out string? canFix) ||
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
            ClassDeclarationSyntax? classDecl = node?.FirstAncestorOrSelf<ClassDeclarationSyntax>();
            if (classDecl == null || classDecl.TypeParameterList != null)
            {
                return;
            }

            context.RegisterCodeFix(
                CodeAction.Create(
                    title: Title,
                    createChangedDocument: ct => MakePublicAsync(context.Document, classDecl, ct),
                    equivalenceKey: Title),
                diagnostic);
        }

        private static async Task<Document> MakePublicAsync(
            Document document,
            ClassDeclarationSyntax classDecl,
            CancellationToken ct)
        {
            SyntaxNode? root = await document.GetSyntaxRootAsync(ct).ConfigureAwait(false);
            if (root == null)
            {
                return document;
            }

            List<SyntaxToken> kept = new List<SyntaxToken>();
            SyntaxTriviaList? capturedLeading = null;

            foreach (SyntaxToken modifier in classDecl.Modifiers)
            {
                if (modifier.IsKind(SyntaxKind.PrivateKeyword) ||
                    modifier.IsKind(SyntaxKind.ProtectedKeyword) ||
                    modifier.IsKind(SyntaxKind.InternalKeyword) ||
                    modifier.IsKind(SyntaxKind.PublicKeyword))
                {
                    if (capturedLeading == null)
                    {
                        capturedLeading = modifier.LeadingTrivia;
                    }
                    continue;
                }

                kept.Add(modifier);
            }

            ClassDeclarationSyntax updatedClass;
            if (capturedLeading != null)
            {
                SyntaxToken publicToken = SyntaxFactory.Token(SyntaxKind.PublicKeyword)
                    .WithLeadingTrivia(capturedLeading.Value)
                    .WithTrailingTrivia(SyntaxFactory.Space);
                kept.Insert(0, publicToken);
                updatedClass = classDecl.WithModifiers(SyntaxFactory.TokenList(kept));
            }
            else if (classDecl.Modifiers.Count > 0)
            {
                SyntaxToken first = classDecl.Modifiers[0];
                SyntaxToken publicToken = SyntaxFactory.Token(SyntaxKind.PublicKeyword)
                    .WithLeadingTrivia(first.LeadingTrivia)
                    .WithTrailingTrivia(SyntaxFactory.Space);
                kept[0] = kept[0].WithLeadingTrivia(SyntaxTriviaList.Empty);
                kept.Insert(0, publicToken);
                updatedClass = classDecl.WithModifiers(SyntaxFactory.TokenList(kept));
            }
            else
            {
                SyntaxToken keyword = classDecl.Keyword;
                SyntaxToken publicToken = SyntaxFactory.Token(SyntaxKind.PublicKeyword)
                    .WithLeadingTrivia(keyword.LeadingTrivia)
                    .WithTrailingTrivia(SyntaxFactory.Space);
                updatedClass = classDecl
                    .WithModifiers(SyntaxFactory.TokenList(publicToken))
                    .WithKeyword(keyword.WithLeadingTrivia(SyntaxTriviaList.Empty));
            }

            SyntaxNode newRoot = root.ReplaceNode(classDecl, updatedClass);
            return document.WithSyntaxRoot(newRoot);
        }
    }
}
