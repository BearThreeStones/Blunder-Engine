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
    [ExportCodeFixProvider(LanguageNames.CSharp, Name = nameof(AddParameterlessConstructorCodeFixProvider))]
    [Shared]
    public sealed class AddParameterlessConstructorCodeFixProvider : CodeFixProvider
    {
        private const string Title = "Add public parameterless constructor";

        public override ImmutableArray<string> FixableDiagnosticIds =>
            ImmutableArray.Create(DiagnosticIds.MissingParameterlessConstructor);

        public override FixAllProvider GetFixAllProvider() => WellKnownFixAllProviders.BatchFixer;

        public override async Task RegisterCodeFixesAsync(CodeFixContext context)
        {
            SyntaxNode? root = await context.Document.GetSyntaxRootAsync(context.CancellationToken).ConfigureAwait(false);
            if (root == null)
            {
                return;
            }

            Diagnostic diagnostic = context.Diagnostics.First();
            SyntaxNode? node = root.FindNode(diagnostic.Location.SourceSpan, getInnermostNodeForTie: true);
            ClassDeclarationSyntax? classDecl = node?.FirstAncestorOrSelf<ClassDeclarationSyntax>();
            if (classDecl == null)
            {
                return;
            }

            context.RegisterCodeFix(
                CodeAction.Create(
                    title: Title,
                    createChangedDocument: ct => AddConstructorAsync(context.Document, classDecl, ct),
                    equivalenceKey: Title),
                diagnostic);
        }

        private static async Task<Document> AddConstructorAsync(
            Document document,
            ClassDeclarationSyntax classDecl,
            CancellationToken ct)
        {
            SyntaxNode? root = await document.GetSyntaxRootAsync(ct).ConfigureAwait(false);
            if (root == null)
            {
                return document;
            }

            ConstructorDeclarationSyntax ctor = SyntaxFactory.ConstructorDeclaration(classDecl.Identifier.Text)
                .WithModifiers(SyntaxFactory.TokenList(SyntaxFactory.Token(SyntaxKind.PublicKeyword)))
                .WithBody(SyntaxFactory.Block());

            int insertIndex = 0;
            for (int i = 0; i < classDecl.Members.Count; i++)
            {
                if (classDecl.Members[i] is ConstructorDeclarationSyntax)
                {
                    insertIndex = i;
                    break;
                }
            }

            SyntaxTriviaList leadingTrivia;
            if (classDecl.Members.Count > 0)
            {
                SyntaxNode firstMember = classDecl.Members[insertIndex];
                leadingTrivia = firstMember.GetLeadingTrivia();
            }
            else
            {
                SyntaxTrivia indent = classDecl.GetLeadingTrivia().LastOrDefault(t => t.IsKind(SyntaxKind.WhitespaceTrivia));
                leadingTrivia = SyntaxFactory.TriviaList(
                    SyntaxFactory.Whitespace(indent.ToString() + "    "));
            }

            ctor = ctor
                .WithLeadingTrivia(leadingTrivia)
                .WithTrailingTrivia(SyntaxFactory.CarriageReturnLineFeed)
                .NormalizeWhitespace(indentation: "    ", eol: "\n");

            if (leadingTrivia.Count > 0)
            {
                ctor = ctor.WithLeadingTrivia(leadingTrivia).WithTrailingTrivia(SyntaxFactory.LineFeed);
            }

            SyntaxList<MemberDeclarationSyntax> updatedMembers = classDecl.Members.Insert(insertIndex, ctor);
            ClassDeclarationSyntax updatedClass = classDecl.WithMembers(updatedMembers);
            SyntaxNode newRoot = root.ReplaceNode(classDecl, updatedClass);
            return document.WithSyntaxRoot(newRoot);
        }
    }
}
