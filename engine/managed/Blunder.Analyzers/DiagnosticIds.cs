using Microsoft.CodeAnalysis;

namespace Blunder.Analyzers
{
    public static class DiagnosticIds
    {
        public const string MissingParameterlessConstructor = "BLND0001";
        public const string BehaviourVisibilityOrGeneric = "BLND0002";
        public const string InvalidLifecycleMethod = "BLND0003";
        public const string InvalidClipNameTarget = "BLND0004";
        public const string MessageSendTooManyArgs = "BLND0005";
        public const string ConstructorHostAccess = "BLND0006";
        public const string PotentialAlcPin = "BLND0007";
        public const string StaticMutableCollectionLeak = "BLND0008";

        public const string CanFixPublicProperty = "CanFixPublic";
        public const string CanFixOverrideProperty = "CanFixOverride";

        public const string CategoryLifecycle = "Blunder.Lifecycle";
        public const string CategorySerialization = "Blunder.Serialization";
        public const string CategoryApi = "Blunder.Api";
        public const string CategoryHotReload = "Blunder.HotReload";

        public static readonly DiagnosticDescriptor MissingParameterlessConstructorRule = new DiagnosticDescriptor(
            MissingParameterlessConstructor,
            "Concrete Behaviour requires a public parameterless constructor",
            "Concrete Behaviour '{0}' must declare a public parameterless constructor so ScriptHost can instantiate it",
            CategoryLifecycle,
            DiagnosticSeverity.Error,
            isEnabledByDefault: true,
            description: "ScriptHost instantiates concrete Blunder.Behaviour subclasses via Activator.CreateInstance(type) and ObjectHandle.AddBehaviour<T>() requires 'where T : Behaviour, new()'.");

        public static readonly DiagnosticDescriptor BehaviourVisibilityOrGenericRule = new DiagnosticDescriptor(
            BehaviourVisibilityOrGeneric,
            "Concrete Behaviour must be public and non-generic",
            "Concrete Behaviour '{0}' must be public and non-generic so ScriptHost and ScriptsCatalog can load it: {1}",
            CategoryLifecycle,
            DiagnosticSeverity.Error,
            isEnabledByDefault: true,
            description: "ScriptHost instantiates concrete Behaviours with public Activator.CreateInstance(type) and ScriptsCatalog scans concrete non-generic types.");

        public static readonly DiagnosticDescriptor InvalidLifecycleMethodRule = new DiagnosticDescriptor(
            InvalidLifecycleMethod,
            "Behaviour lifecycle method will not be invoked by ScriptHost",
            "Method '{0}' on Behaviour '{1}' will not be invoked by ScriptHost: {2}",
            CategoryLifecycle,
            DiagnosticSeverity.Warning,
            isEnabledByDefault: true,
            description: "ScriptHost dispatches Ready(), Tick(float), OnMessage(MessageId, ReadOnlySpan<MessageArg>), and OnDestroy() virtually via Blunder.Behaviour.");

        public static readonly DiagnosticDescriptor InvalidClipNameTargetRule = new DiagnosticDescriptor(
            InvalidClipNameTarget,
            "Invalid target for [BehaviourClipName] attribute",
            "Member '{0}' cannot use [BehaviourClipName]: {1}",
            CategorySerialization,
            DiagnosticSeverity.Warning,
            isEnabledByDefault: true,
            description: "[BehaviourClipName] applies only to public mutable instance string fields or public read/write string properties on a Blunder.Behaviour subclass.");

        public static readonly DiagnosticDescriptor MessageSendTooManyArgsRule = new DiagnosticDescriptor(
            MessageSendTooManyArgs,
            "Message.Send supports at most 4 arguments",
            "Message.Send supports at most 4 arguments, but {0} were provided",
            CategoryApi,
            DiagnosticSeverity.Error,
            isEnabledByDefault: true,
            description: "Blunder.Message.Send throws ArgumentException at runtime when more than 4 MessageArg arguments are passed.");

        public static readonly DiagnosticDescriptor ConstructorHostAccessRule = new DiagnosticDescriptor(
            ConstructorHostAccess,
            "Do not access Object or BehaviourId in a Behaviour constructor",
            "Do not access '{0}' inside a Behaviour constructor; it is unassigned until after construction completes. Move this logic to Ready().",
            CategoryLifecycle,
            DiagnosticSeverity.Warning,
            isEnabledByDefault: true,
            description: "Blunder.Behaviour.Object is null and BehaviourId is 0 while the constructor runs; ScriptHost attaches them afterward before calling Ready().");

        public static readonly DiagnosticDescriptor PotentialAlcPinRule = new DiagnosticDescriptor(
            PotentialAlcPin,
            "Potential collectible AssemblyLoadContext pin on hot reload",
            "'{0}' can create a strong root across the collectible AssemblyLoadContext and prevent hot reload unloading",
            CategoryHotReload,
            DiagnosticSeverity.Warning,
            isEnabledByDefault: true,
            description: "Subscribing to process-global CLR static events without unsubscribing or calling GCHandle.Alloc can prevent GameAssemblyLoadContext.Unload() from reclaiming the previous game assembly.");

        public static readonly DiagnosticDescriptor StaticMutableCollectionLeakRule = new DiagnosticDescriptor(
            StaticMutableCollectionLeak,
            "Static mutable collection field may leak across hot reload or scene unload",
            "Static mutable collection '{0}' on '{1}' can retain stale state or Behaviour references across hot reload or scene unload",
            CategoryHotReload,
            DiagnosticSeverity.Warning,
            isEnabledByDefault: true,
            description: "Avoid static or static readonly mutable collections on concrete Behaviour subclasses or holding Behaviour references. Prefer instance fields, Immutable/Frozen collections, or clear explicitly in OnDestroy()/Reset.");
    }
}
