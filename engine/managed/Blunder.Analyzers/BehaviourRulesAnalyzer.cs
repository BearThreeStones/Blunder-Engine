using System;
using System.Collections.Immutable;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Operations;

namespace Blunder.Analyzers
{
    // Single-DLL analyzer+code-fix layout: BehaviourRulesAnalyzer only uses
    // Microsoft.CodeAnalysis(.CSharp), never Workspaces; IDEs load the CodeFixProviders.
#pragma warning disable RS1038
    [DiagnosticAnalyzer(LanguageNames.CSharp)]
    public sealed class BehaviourRulesAnalyzer : DiagnosticAnalyzer
#pragma warning restore RS1038
    {
        private static readonly ImmutableArray<DiagnosticDescriptor> s_supportedDiagnostics = ImmutableArray.Create(
            DiagnosticIds.MissingParameterlessConstructorRule,
            DiagnosticIds.BehaviourVisibilityOrGenericRule,
            DiagnosticIds.InvalidLifecycleMethodRule,
            DiagnosticIds.InvalidClipNameTargetRule,
            DiagnosticIds.MessageSendTooManyArgsRule,
            DiagnosticIds.ConstructorHostAccessRule,
            DiagnosticIds.PotentialAlcPinRule,
            DiagnosticIds.StaticMutableCollectionLeakRule);

        public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics => s_supportedDiagnostics;

        public override void Initialize(AnalysisContext context)
        {
            context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
            context.EnableConcurrentExecution();
            context.RegisterCompilationStartAction(OnCompilationStart);
        }

        private static void OnCompilationStart(CompilationStartAnalysisContext context)
        {
            Compilation compilation = context.Compilation;
            INamedTypeSymbol? behaviourType = compilation.GetTypeByMetadataName("Blunder.Behaviour");
            if (behaviourType == null)
            {
                return;
            }

            INamedTypeSymbol? clipNameAttrType = compilation.GetTypeByMetadataName("Blunder.BehaviourClipNameAttribute");
            INamedTypeSymbol? messageType = compilation.GetTypeByMetadataName("Blunder.Message");
            INamedTypeSymbol? messageIdType = compilation.GetTypeByMetadataName("Blunder.MessageId");
            INamedTypeSymbol? messageArgType = compilation.GetTypeByMetadataName("Blunder.MessageArg");
            INamedTypeSymbol? readOnlySpanType = compilation.GetTypeByMetadataName("System.ReadOnlySpan`1");
            INamedTypeSymbol? gcHandleType = compilation.GetTypeByMetadataName("System.Runtime.InteropServices.GCHandle");

            IPropertySymbol? objectProperty = GetProperty(behaviourType, "Object");
            IPropertySymbol? behaviourIdProperty = GetProperty(behaviourType, "BehaviourId");

            string? assemblyName = compilation.AssemblyName;
            bool skipHotReloadChecks =
                string.Equals(assemblyName, "Blunder.Api", StringComparison.OrdinalIgnoreCase) ||
                string.Equals(assemblyName, "Blunder.ScriptHost", StringComparison.OrdinalIgnoreCase);

            // BLND0001 & BLND0002
            context.RegisterSymbolAction(
                ctx => AnalyzeNamedType(ctx, behaviourType),
                SymbolKind.NamedType);

            // BLND0003
            context.RegisterSymbolAction(
                ctx => AnalyzeMethod(ctx, behaviourType, messageIdType, messageArgType, readOnlySpanType),
                SymbolKind.Method);

            // BLND0004
            if (clipNameAttrType != null)
            {
                context.RegisterSymbolAction(
                    ctx => AnalyzeField(ctx, behaviourType, clipNameAttrType),
                    SymbolKind.Field);
                context.RegisterSymbolAction(
                    ctx => AnalyzeProperty(ctx, behaviourType, clipNameAttrType),
                    SymbolKind.Property);
            }

            // BLND0005 & BLND0007 (GCHandle.Alloc)
            if (messageType != null || (!skipHotReloadChecks && gcHandleType != null))
            {
                context.RegisterSyntaxNodeAction(
                    ctx => AnalyzeInvocation(ctx, messageType, skipHotReloadChecks ? null : gcHandleType),
                    SyntaxKind.InvocationExpression);
            }

            // BLND0006
            if (objectProperty != null || behaviourIdProperty != null)
            {
                context.RegisterOperationBlockStartAction(
                    ctx => OnOperationBlockStart(ctx, behaviourType, objectProperty, behaviourIdProperty));
            }

            // BLND0007 (global static event +=) & BLND0008 (static mutable collections)
            if (!skipHotReloadChecks)
            {
                context.RegisterSyntaxNodeAction(
                    AnalyzeAddAssignment,
                    SyntaxKind.AddAssignmentExpression);
                context.RegisterSymbolAction(
                    ctx => AnalyzeStaticMutableCollectionField(ctx, behaviourType),
                    SymbolKind.Field);
                context.RegisterSymbolAction(
                    ctx => AnalyzeStaticMutableCollectionProperty(ctx, behaviourType),
                    SymbolKind.Property);
            }
        }

        private static IPropertySymbol? GetProperty(INamedTypeSymbol type, string name)
        {
            foreach (ISymbol member in type.GetMembers(name))
            {
                if (member is IPropertySymbol property)
                {
                    return property;
                }
            }

            return null;
        }

        private static void AnalyzeNamedType(SymbolAnalysisContext context, INamedTypeSymbol behaviourType)
        {
            INamedTypeSymbol type = (INamedTypeSymbol)context.Symbol;
            if (type.TypeKind != TypeKind.Class || type.IsAbstract)
            {
                return;
            }

            if (!BehaviourTypeHelper.DerivesFromBehaviour(type, behaviourType))
            {
                return;
            }

            Location location = type.Locations.Length > 0 ? type.Locations[0] : Location.None;

            // BLND0001: public parameterless constructor
            bool hasPublicParameterlessCtor = false;
            foreach (IMethodSymbol ctor in type.InstanceConstructors)
            {
                if (ctor.DeclaredAccessibility == Accessibility.Public && ctor.Parameters.Length == 0)
                {
                    hasPublicParameterlessCtor = true;
                    break;
                }
            }

            if (!hasPublicParameterlessCtor)
            {
                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.MissingParameterlessConstructorRule,
                    location,
                    type.Name));
            }

            // BLND0002: effectively public and non-generic
            bool isPublic = BehaviourTypeHelper.IsEffectivelyPublic(type);
            bool hasGeneric = BehaviourTypeHelper.HasGenericInHierarchy(type);
            if (!isPublic || hasGeneric)
            {
                string reason;
                if (!isPublic && hasGeneric)
                {
                    reason = "type is not publicly accessible and declares generic type parameters";
                }
                else if (!isPublic)
                {
                    reason = "type is not publicly accessible";
                }
                else
                {
                    reason = "type declares generic type parameters";
                }

                bool canFixPublic =
                    !isPublic &&
                    !hasGeneric &&
                    !BehaviourTypeHelper.HasContainingTypeNonPublic(type);

                ImmutableDictionary<string, string?> properties = canFixPublic
                    ? ImmutableDictionary<string, string?>.Empty.Add(DiagnosticIds.CanFixPublicProperty, "true")
                    : ImmutableDictionary<string, string?>.Empty;

                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.BehaviourVisibilityOrGenericRule,
                    location,
                    properties,
                    type.Name,
                    reason));
            }
        }

        private static void AnalyzeMethod(
            SymbolAnalysisContext context,
            INamedTypeSymbol behaviourType,
            INamedTypeSymbol? messageIdType,
            INamedTypeSymbol? messageArgType,
            INamedTypeSymbol? readOnlySpanType)
        {
            IMethodSymbol method = (IMethodSymbol)context.Symbol;
            if (method.MethodKind != MethodKind.Ordinary ||
                method.IsStatic ||
                method.IsOverride ||
                method.ExplicitInterfaceImplementations.Length > 0)
            {
                return;
            }

            string name = method.Name;
            if (name != "Ready" && name != "Tick" && name != "OnMessage" && name != "OnDestroy")
            {
                return;
            }

            INamedTypeSymbol? containingType = method.ContainingType;
            if (!BehaviourTypeHelper.DerivesFromBehaviour(containingType, behaviourType))
            {
                return;
            }

            Location location = method.Locations.Length > 0 ? method.Locations[0] : Location.None;
            bool signatureMatches = BehaviourTypeHelper.IsExpectedLifecycleSignature(
                method,
                messageIdType,
                messageArgType,
                readOnlySpanType,
                out string expectedSignature);

            if (signatureMatches)
            {
                ImmutableDictionary<string, string?> properties =
                    ImmutableDictionary<string, string?>.Empty.Add(DiagnosticIds.CanFixOverrideProperty, "true");

                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.InvalidLifecycleMethodRule,
                    location,
                    properties,
                    name,
                    containingType!.Name,
                    "method must be declared as '" + expectedSignature + "'"));
            }
            else
            {
                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.InvalidLifecycleMethodRule,
                    location,
                    name,
                    containingType!.Name,
                    "signature does not match '" + expectedSignature + "'"));
            }
        }

        private static void AnalyzeField(
            SymbolAnalysisContext context,
            INamedTypeSymbol behaviourType,
            INamedTypeSymbol clipNameAttrType)
        {
            IFieldSymbol field = (IFieldSymbol)context.Symbol;
            if (!BehaviourTypeHelper.HasAttribute(field, clipNameAttrType))
            {
                return;
            }

            string? reason = null;
            if (!BehaviourTypeHelper.DerivesFromBehaviour(field.ContainingType, behaviourType))
            {
                reason = "containing type does not derive from Blunder.Behaviour";
            }
            else if (field.Type.SpecialType != SpecialType.System_String)
            {
                reason = "member type must be string";
            }
            else if (field.IsStatic)
            {
                reason = "member must be an instance field";
            }
            else if (field.IsConst || field.IsReadOnly)
            {
                reason = "field must be mutable (not const or readonly)";
            }
            else if (field.DeclaredAccessibility != Accessibility.Public)
            {
                reason = "field must be public";
            }

            if (reason != null)
            {
                Location location = field.Locations.Length > 0 ? field.Locations[0] : Location.None;
                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.InvalidClipNameTargetRule,
                    location,
                    field.Name,
                    reason));
            }
        }

        private static void AnalyzeProperty(
            SymbolAnalysisContext context,
            INamedTypeSymbol behaviourType,
            INamedTypeSymbol clipNameAttrType)
        {
            IPropertySymbol property = (IPropertySymbol)context.Symbol;
            if (!BehaviourTypeHelper.HasAttribute(property, clipNameAttrType))
            {
                return;
            }

            string? reason = null;
            if (!BehaviourTypeHelper.DerivesFromBehaviour(property.ContainingType, behaviourType))
            {
                reason = "containing type does not derive from Blunder.Behaviour";
            }
            else if (property.Type.SpecialType != SpecialType.System_String)
            {
                reason = "member type must be string";
            }
            else if (property.IsStatic)
            {
                reason = "member must be an instance property";
            }
            else if (property.IsIndexer)
            {
                reason = "indexers are not supported";
            }
            else if (property.DeclaredAccessibility != Accessibility.Public ||
                     property.GetMethod == null ||
                     property.GetMethod.DeclaredAccessibility != Accessibility.Public ||
                     property.SetMethod == null ||
                     property.SetMethod.DeclaredAccessibility != Accessibility.Public)
            {
                reason = "property must have both a public getter and a public setter";
            }

            if (reason != null)
            {
                Location location = property.Locations.Length > 0 ? property.Locations[0] : Location.None;
                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.InvalidClipNameTargetRule,
                    location,
                    property.Name,
                    reason));
            }
        }

        private static void AnalyzeInvocation(
            SyntaxNodeAnalysisContext context,
            INamedTypeSymbol? messageType,
            INamedTypeSymbol? gcHandleType)
        {
            InvocationExpressionSyntax invocation = (InvocationExpressionSyntax)context.Node;
            CancellationToken ct = context.CancellationToken;
            SymbolInfo symbolInfo = context.SemanticModel.GetSymbolInfo(invocation, ct);
            if (symbolInfo.Symbol is not IMethodSymbol method)
            {
                return;
            }

            // BLND0005: Message.Send arg count
            if (messageType != null &&
                method.Name == "Send" &&
                SymbolEqualityComparer.Default.Equals(method.ContainingType, messageType) &&
                method.Parameters.Length == 3 &&
                method.Parameters[2].IsParams)
            {
                int? argCount = TryGetMessageSendArgCount(invocation, context.SemanticModel, ct);
                if (argCount.HasValue && argCount.Value > 4)
                {
                    context.ReportDiagnostic(Diagnostic.Create(
                        DiagnosticIds.MessageSendTooManyArgsRule,
                        invocation.GetLocation(),
                        argCount.Value));
                }
            }

            // BLND0007: GCHandle.Alloc
            if (gcHandleType != null &&
                method.Name == "Alloc" &&
                SymbolEqualityComparer.Default.Equals(method.ContainingType, gcHandleType))
            {
                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.PotentialAlcPinRule,
                    invocation.GetLocation(),
                    "GCHandle.Alloc"));
            }
        }

        private static int? TryGetMessageSendArgCount(
            InvocationExpressionSyntax invocation,
            SemanticModel semanticModel,
            CancellationToken ct)
        {
            SeparatedSyntaxList<ArgumentSyntax> args = invocation.ArgumentList.Arguments;
            if (args.Count > 6)
            {
                return args.Count - 2;
            }

            if (args.Count == 3)
            {
                ExpressionSyntax expr = UnwrapExpression(args[2].Expression);
                if (expr is ArrayCreationExpressionSyntax arrayCreation)
                {
                    if (arrayCreation.Initializer != null)
                    {
                        return arrayCreation.Initializer.Expressions.Count;
                    }

                    if (arrayCreation.Type.RankSpecifiers.Count > 0 &&
                        arrayCreation.Type.RankSpecifiers[0].Sizes.Count == 1)
                    {
                        Optional<object?> sizeVal = semanticModel.GetConstantValue(
                            arrayCreation.Type.RankSpecifiers[0].Sizes[0], ct);
                        if (sizeVal.HasValue && sizeVal.Value is int sizeInt)
                        {
                            return sizeInt;
                        }
                    }
                }
                else if (expr is ImplicitArrayCreationExpressionSyntax implicitArray)
                {
                    return implicitArray.Initializer.Expressions.Count;
                }
                else if (expr is CollectionExpressionSyntax collectionExpr)
                {
                    int nonSpreadCount = 0;
                    bool hasSpread = false;
                    foreach (CollectionElementSyntax element in collectionExpr.Elements)
                    {
                        if (element is SpreadElementSyntax)
                        {
                            hasSpread = true;
                        }
                        else
                        {
                            nonSpreadCount++;
                        }
                    }

                    if (!hasSpread || nonSpreadCount > 4)
                    {
                        return nonSpreadCount;
                    }
                }
            }

            return null;
        }

        private static ExpressionSyntax UnwrapExpression(ExpressionSyntax expr)
        {
            while (true)
            {
                if (expr is ParenthesizedExpressionSyntax paren)
                {
                    expr = paren.Expression;
                }
                else if (expr is CastExpressionSyntax cast)
                {
                    expr = cast.Expression;
                }
                else
                {
                    return expr;
                }
            }
        }

        private static void OnOperationBlockStart(
            OperationBlockStartAnalysisContext context,
            INamedTypeSymbol behaviourType,
            IPropertySymbol? objectProperty,
            IPropertySymbol? behaviourIdProperty)
        {
            if (context.OwningSymbol is not IMethodSymbol method ||
                method.MethodKind != MethodKind.Constructor ||
                method.IsStatic)
            {
                return;
            }

            if (!BehaviourTypeHelper.DerivesFromBehaviour(method.ContainingType, behaviourType))
            {
                return;
            }

            context.RegisterOperationAction(
                opCtx =>
                {
                    IPropertyReferenceOperation propRef = (IPropertyReferenceOperation)opCtx.Operation;
                    bool isObject = objectProperty != null &&
                                    SymbolEqualityComparer.Default.Equals(propRef.Property, objectProperty);
                    bool isBehaviourId = behaviourIdProperty != null &&
                                         SymbolEqualityComparer.Default.Equals(propRef.Property, behaviourIdProperty);
                    if (!isObject && !isBehaviourId)
                    {
                        return;
                    }

                    if (propRef.Instance is not IInstanceReferenceOperation instanceRef ||
                        instanceRef.ReferenceKind != InstanceReferenceKind.ContainingTypeInstance)
                    {
                        return;
                    }

                    if (IsInsideNestedFunction(propRef))
                    {
                        return;
                    }

                    opCtx.ReportDiagnostic(Diagnostic.Create(
                        DiagnosticIds.ConstructorHostAccessRule,
                        propRef.Syntax.GetLocation(),
                        propRef.Property.Name));
                },
                OperationKind.PropertyReference);
        }

        private static bool IsInsideNestedFunction(IOperation operation)
        {
            IOperation? current = operation.Parent;
            while (current != null)
            {
                if (current is IAnonymousFunctionOperation || current is ILocalFunctionOperation)
                {
                    return true;
                }

                current = current.Parent;
            }

            return false;
        }

        private static void AnalyzeAddAssignment(SyntaxNodeAnalysisContext context)
        {
            AssignmentExpressionSyntax assignment = (AssignmentExpressionSyntax)context.Node;
            SymbolInfo leftInfo = context.SemanticModel.GetSymbolInfo(assignment.Left, context.CancellationToken);
            if (leftInfo.Symbol is not IEventSymbol eventSymbol)
            {
                return;
            }

            if (BehaviourTypeHelper.IsGlobalStaticEvent(eventSymbol, out string displayName))
            {
                context.ReportDiagnostic(Diagnostic.Create(
                    DiagnosticIds.PotentialAlcPinRule,
                    assignment.GetLocation(),
                    displayName));
            }
        }

        private static void AnalyzeStaticMutableCollectionField(
            SymbolAnalysisContext context,
            INamedTypeSymbol behaviourType)
        {
            IFieldSymbol field = (IFieldSymbol)context.Symbol;
            if (!field.IsStatic || field.IsConst || field.IsImplicitlyDeclared)
            {
                return;
            }

            ReportIfMutableStaticCollection(context, field.Type, field.ContainingType, field.Name, field.Locations, behaviourType);
        }

        private static void AnalyzeStaticMutableCollectionProperty(
            SymbolAnalysisContext context,
            INamedTypeSymbol behaviourType)
        {
            IPropertySymbol property = (IPropertySymbol)context.Symbol;
            if (!property.IsStatic || property.IsIndexer || property.ContainingType == null)
            {
                return;
            }

            // Only flag auto-properties (properties backed by a compiler-generated field).
            bool hasBackingField = false;
            foreach (ISymbol member in property.ContainingType.GetMembers())
            {
                if (member is IFieldSymbol field &&
                    field.IsImplicitlyDeclared &&
                    SymbolEqualityComparer.Default.Equals(field.AssociatedSymbol, property))
                {
                    hasBackingField = true;
                    break;
                }
            }

            if (!hasBackingField)
            {
                return;
            }

            ReportIfMutableStaticCollection(context, property.Type, property.ContainingType, property.Name, property.Locations, behaviourType);
        }

        private static void ReportIfMutableStaticCollection(
            SymbolAnalysisContext context,
            ITypeSymbol type,
            INamedTypeSymbol? containingType,
            string memberName,
            ImmutableArray<Location> locations,
            INamedTypeSymbol behaviourType)
        {
            if (containingType == null || !BehaviourTypeHelper.IsMutableCollectionType(type))
            {
                return;
            }

            bool isConcreteBehaviour =
                containingType.TypeKind == TypeKind.Class &&
                !containingType.IsAbstract &&
                BehaviourTypeHelper.DerivesFromBehaviour(containingType, behaviourType);

            bool referencesBehaviour =
                BehaviourTypeHelper.TypeReferencesBehaviour(type, behaviourType);

            if (!isConcreteBehaviour && !referencesBehaviour)
            {
                return;
            }

            Location location = locations.Length > 0 ? locations[0] : Location.None;
            context.ReportDiagnostic(Diagnostic.Create(
                DiagnosticIds.StaticMutableCollectionLeakRule,
                location,
                memberName,
                containingType.Name));
        }
    }
}
