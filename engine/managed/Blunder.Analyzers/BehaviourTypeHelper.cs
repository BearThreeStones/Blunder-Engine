using System;
using Microsoft.CodeAnalysis;

namespace Blunder.Analyzers
{
    internal static class BehaviourTypeHelper
    {
        public static bool DerivesFromBehaviour(ITypeSymbol? type, INamedTypeSymbol behaviourType)
        {
            if (type == null || SymbolEqualityComparer.Default.Equals(type, behaviourType))
            {
                return false;
            }

            INamedTypeSymbol? current = type.BaseType;
            while (current != null)
            {
                if (SymbolEqualityComparer.Default.Equals(current, behaviourType))
                {
                    return true;
                }

                current = current.BaseType;
            }

            return false;
        }

        public static bool IsEffectivelyPublic(INamedTypeSymbol type)
        {
            INamedTypeSymbol? current = type;
            while (current != null)
            {
                if (current.DeclaredAccessibility != Accessibility.Public)
                {
                    return false;
                }

                current = current.ContainingType;
            }

            return true;
        }

        public static bool HasContainingTypeNonPublic(INamedTypeSymbol type)
        {
            INamedTypeSymbol? current = type.ContainingType;
            while (current != null)
            {
                if (current.DeclaredAccessibility != Accessibility.Public)
                {
                    return true;
                }

                current = current.ContainingType;
            }

            return false;
        }

        public static bool HasGenericInHierarchy(INamedTypeSymbol type)
        {
            INamedTypeSymbol? current = type;
            while (current != null)
            {
                if (current.TypeParameters.Length > 0)
                {
                    return true;
                }

                current = current.ContainingType;
            }

            return false;
        }

        public static bool HasAttribute(ISymbol symbol, INamedTypeSymbol attributeType)
        {
            foreach (AttributeData attr in symbol.GetAttributes())
            {
                if (SymbolEqualityComparer.Default.Equals(attr.AttributeClass, attributeType))
                {
                    return true;
                }
            }

            return false;
        }

        public static bool IsExpectedLifecycleSignature(
            IMethodSymbol method,
            INamedTypeSymbol? messageIdType,
            INamedTypeSymbol? messageArgType,
            INamedTypeSymbol? readOnlySpanType,
            out string expectedSignature)
        {
            switch (method.Name)
            {
                case "Ready":
                    expectedSignature = "public override void Ready()";
                    return method.ReturnsVoid && method.Parameters.Length == 0;

                case "Tick":
                    expectedSignature = "public override void Tick(float deltaTime)";
                    return method.ReturnsVoid &&
                           method.Parameters.Length == 1 &&
                           method.Parameters[0].RefKind == RefKind.None &&
                           method.Parameters[0].Type.SpecialType == SpecialType.System_Single;

                case "OnMessage":
                    expectedSignature = "public override void OnMessage(MessageId id, ReadOnlySpan<MessageArg> args)";
                    if (!method.ReturnsVoid || method.Parameters.Length != 2)
                    {
                        return false;
                    }

                    IParameterSymbol p0 = method.Parameters[0];
                    IParameterSymbol p1 = method.Parameters[1];
                    if (p0.RefKind != RefKind.None || p1.RefKind != RefKind.None)
                    {
                        return false;
                    }

                    if (messageIdType == null || messageArgType == null || readOnlySpanType == null)
                    {
                        return false;
                    }

                    if (!SymbolEqualityComparer.Default.Equals(p0.Type, messageIdType))
                    {
                        return false;
                    }

                    if (p1.Type is INamedTypeSymbol namedP1 &&
                        namedP1.IsGenericType &&
                        SymbolEqualityComparer.Default.Equals(namedP1.OriginalDefinition, readOnlySpanType) &&
                        namedP1.TypeArguments.Length == 1 &&
                        SymbolEqualityComparer.Default.Equals(namedP1.TypeArguments[0], messageArgType))
                    {
                        return true;
                    }

                    return false;

                default:
                    expectedSignature = string.Empty;
                    return false;
            }
        }

        public static bool IsGlobalStaticEvent(IEventSymbol eventSymbol, out string displayName)
        {
            displayName = string.Empty;
            if (eventSymbol.ContainingType == null)
            {
                return false;
            }

            string typeName = eventSymbol.ContainingType.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
            string eventName = eventSymbol.Name;

            bool match =
                (!eventSymbol.IsStatic &&
                 string.Equals(typeName, "global::System.AppDomain", StringComparison.Ordinal) &&
                 (eventName == "ProcessExit" ||
                  eventName == "UnhandledException" ||
                  eventName == "FirstChanceException" ||
                  eventName == "AssemblyLoad" ||
                  eventName == "AssemblyResolve" ||
                  eventName == "DomainUnload")) ||
                (eventSymbol.IsStatic &&
                 string.Equals(typeName, "global::System.Console", StringComparison.Ordinal) &&
                 eventName == "CancelKeyPress") ||
                (eventSymbol.IsStatic &&
                 string.Equals(typeName, "global::System.Threading.Tasks.TaskScheduler", StringComparison.Ordinal) &&
                 eventName == "UnobservedTaskException");

            if (match)
            {
                displayName = eventSymbol.ContainingType.Name + "." + eventName;
                return true;
            }

            return false;
        }
    }
}
