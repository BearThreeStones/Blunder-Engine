; Unshipped analyzer releases
; https://github.com/dotnet/roslyn-analyzers/blob/main/src/Microsoft.CodeAnalysis.Analyzers/ReleaseTrackingAnalyzers.Help.md

### New Rules

Rule ID | Category | Severity | Notes
--------|----------|----------|-------
BLND0001 | Blunder.Lifecycle | Error | Concrete Behaviour requires a public parameterless constructor
BLND0002 | Blunder.Lifecycle | Error | Concrete Behaviour must be public and non-generic
BLND0003 | Blunder.Lifecycle | Warning | Behaviour lifecycle method will not be invoked by ScriptHost
BLND0004 | Blunder.Serialization | Warning | Invalid target for [BehaviourClipName] attribute
BLND0005 | Blunder.Api | Error | Message.Send supports at most 4 arguments
BLND0006 | Blunder.Lifecycle | Warning | Do not access Object or BehaviourId in a Behaviour constructor
BLND0007 | Blunder.HotReload | Warning | Potential collectible AssemblyLoadContext pin on hot reload
BLND0008 | Blunder.HotReload | Warning | Static mutable collection field may leak across hot reload or scene unload
