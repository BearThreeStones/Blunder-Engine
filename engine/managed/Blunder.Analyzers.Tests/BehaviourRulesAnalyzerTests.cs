using Blunder.Analyzers.CodeFixes;
using Microsoft.CodeAnalysis;
using Xunit;

namespace Blunder.Analyzers.Tests;

public sealed class BehaviourRulesAnalyzerTests
{
    private static readonly BehaviourRulesAnalyzer s_analyzer = new();

    // -----------------------------------------------------------------------
    // BLND0001: Concrete Behaviour requires a public parameterless constructor
    // -----------------------------------------------------------------------

    [Fact]
    public async Task BLND0001_ParameterizedOnlyCtor_ReportsError()
    {
        const string code = """
            using Blunder;
            public class HeroBehaviour : Behaviour
            {
                public HeroBehaviour(int speed) { }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        var diag = Assert.Single(diags, d => d.Id == DiagnosticIds.MissingParameterlessConstructor);
        Assert.Equal(DiagnosticSeverity.Error, diag.Severity);
    }

    [Fact]
    public async Task BLND0001_PrivateDefaultCtor_ReportsError()
    {
        const string code = """
            using Blunder;
            public class HeroBehaviour : Behaviour
            {
                private HeroBehaviour() { }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.Single(diags, d => d.Id == DiagnosticIds.MissingParameterlessConstructor);
    }

    [Fact]
    public async Task BLND0001_ImplicitOrExplicitPublicCtorOrAbstract_NoDiagnostic()
    {
        const string code = """
            using Blunder;
            public class ImplicitBehaviour : Behaviour { }

            public class ExplicitBehaviour : Behaviour
            {
                public ExplicitBehaviour() { }
                public ExplicitBehaviour(int speed) { }
            }

            public abstract class BaseActorBehaviour : Behaviour
            {
                protected BaseActorBehaviour(int id) { }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.DoesNotContain(diags, d => d.Id == DiagnosticIds.MissingParameterlessConstructor);
    }

    [Fact]
    public async Task BLND0001_CodeFix_AddsPublicParameterlessConstructor()
    {
        const string code = """
            using Blunder;
            public class PlayerBehaviour : Behaviour
            {
                public PlayerBehaviour(int hp) { }
            }
            """;

        string updated = await AnalyzerTestHelper.ApplyCodeFixAsync(
            code,
            s_analyzer,
            new AddParameterlessConstructorCodeFixProvider(),
            DiagnosticIds.MissingParameterlessConstructor);

        Assert.Contains("public PlayerBehaviour()", updated);
    }

    // -----------------------------------------------------------------------
    // BLND0002: Concrete Behaviour must be public and non-generic
    // -----------------------------------------------------------------------

    [Theory]
    [InlineData("internal class EnemyBehaviour : Behaviour { }")]
    [InlineData("class DefaultInternalBehaviour : Behaviour { }")]
    [InlineData("public class GenericBehaviour<T> : Behaviour { }")]
    public async Task BLND0002_NonPublicOrGenericConcrete_ReportsError(string declaration)
    {
        string code = "using Blunder;\n" + declaration;
        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        var diag = Assert.Single(diags, d => d.Id == DiagnosticIds.BehaviourVisibilityOrGeneric);
        Assert.Equal(DiagnosticSeverity.Error, diag.Severity);
    }

    [Fact]
    public async Task BLND0002_NestedPrivateBehaviour_ReportsErrorAndNoFix()
    {
        const string code = """
            using Blunder;
            public class Outer
            {
                private class InnerBehaviour : Behaviour { }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.Single(diags, d => d.Id == DiagnosticIds.BehaviourVisibilityOrGeneric);
    }

    [Fact]
    public async Task BLND0002_NestedInInternalOuter_ReportsErrorWithoutFix()
    {
        const string code = """
            using Blunder;
            internal class Outer
            {
                public class InnerBehaviour : Behaviour { }
            }
            """;

        int fixCount = await AnalyzerTestHelper.GetCodeFixCountAsync(
            code,
            s_analyzer,
            new MakeBehaviourPublicCodeFixProvider(),
            DiagnosticIds.BehaviourVisibilityOrGeneric);
        Assert.Equal(0, fixCount);
    }

    [Fact]
    public async Task BLND0002_PublicAndAbstractGeneric_NoDiagnostic()
    {
        const string code = """
            using Blunder;
            public class HeroBehaviour : Behaviour { }
            public sealed class SealedHeroBehaviour : Behaviour { }
            internal abstract class InternalBaseBehaviour : Behaviour { }
            public abstract class TypedBaseBehaviour<T> : Behaviour { }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.DoesNotContain(diags, d => d.Id == DiagnosticIds.BehaviourVisibilityOrGeneric);
    }

    [Theory]
    [InlineData("internal class EnemyBehaviour : Behaviour { }", "public class EnemyBehaviour : Behaviour { }")]
    [InlineData("class DefaultInternalBehaviour : Behaviour { }", "public class DefaultInternalBehaviour : Behaviour { }")]
    public async Task BLND0002_CodeFix_MakesClassPublic(string declaration, string expected)
    {
        string code = "using Blunder;\n" + declaration;
        string updated = await AnalyzerTestHelper.ApplyCodeFixAsync(
            code,
            s_analyzer,
            new MakeBehaviourPublicCodeFixProvider(),
            DiagnosticIds.BehaviourVisibilityOrGeneric);

        Assert.Contains(expected, updated);
    }

    // -----------------------------------------------------------------------
    // BLND0003: Behaviour lifecycle method will not be invoked by ScriptHost
    // -----------------------------------------------------------------------

    [Theory]
    [InlineData("void Ready() { }")]
    [InlineData("public void Tick(float dt) { }")]
    [InlineData("public new void Tick(float dt) { }")]
    [InlineData("public void Tick(double dt) { }")]
    [InlineData("public void Tick() { }")]
    [InlineData("public void OnMessage(MessageId id) { }")]
    [InlineData("public async void Ready() { }")]
    public async Task BLND0003_NonOverrideOrWrongSignature_ReportsWarning(string methodCode)
    {
        string code = $$"""
            using System;
            using System.Threading.Tasks;
            using Blunder;
            public class PlayerBehaviour : Behaviour
            {
                {{methodCode}}
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        var diag = Assert.Single(diags, d => d.Id == DiagnosticIds.InvalidLifecycleMethod);
        Assert.Equal(DiagnosticSeverity.Warning, diag.Severity);
    }

    [Fact]
    public async Task BLND0003_ValidOverridesAndStaticHelper_NoDiagnostic()
    {
        const string code = """
            using System;
            using Blunder;
            public class PlayerBehaviour : Behaviour
            {
                public override void Ready() { }
                public override void Tick(float deltaTime) { }
                public override void OnMessage(MessageId id, ReadOnlySpan<MessageArg> args) { }
                private static void Ready(int helper) { }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.DoesNotContain(diags, d => d.Id == DiagnosticIds.InvalidLifecycleMethod);
    }

    [Fact]
    public async Task BLND0003_CodeFix_FixesMissingOverrideOnReady()
    {
        const string code = """
            using Blunder;
            public class PlayerBehaviour : Behaviour
            {
                void Ready() { }
            }
            """;

        string updated = await AnalyzerTestHelper.ApplyCodeFixAsync(
            code,
            s_analyzer,
            new FixLifecycleOverrideCodeFixProvider(),
            DiagnosticIds.InvalidLifecycleMethod);

        Assert.Contains("public override void Ready()", updated);
    }

    [Fact]
    public async Task BLND0003_CodeFix_ReplacesNewWithPublicOverrideOnTick()
    {
        const string code = """
            using Blunder;
            public class PlayerBehaviour : Behaviour
            {
                public new void Tick(float dt) { }
            }
            """;

        string updated = await AnalyzerTestHelper.ApplyCodeFixAsync(
            code,
            s_analyzer,
            new FixLifecycleOverrideCodeFixProvider(),
            DiagnosticIds.InvalidLifecycleMethod);

        Assert.Contains("public override void Tick(float dt)", updated);
        Assert.DoesNotContain(" new ", updated);
    }

    [Fact]
    public async Task BLND0003_CodeFix_NotOfferedForWrongSignature()
    {
        const string code = """
            using Blunder;
            public class PlayerBehaviour : Behaviour
            {
                public void Tick(double dt) { }
            }
            """;

        int fixCount = await AnalyzerTestHelper.GetCodeFixCountAsync(
            code,
            s_analyzer,
            new FixLifecycleOverrideCodeFixProvider(),
            DiagnosticIds.InvalidLifecycleMethod);
        Assert.Equal(0, fixCount);
    }

    // -----------------------------------------------------------------------
    // BLND0004: Invalid target for [BehaviourClipName]
    // -----------------------------------------------------------------------

    [Theory]
    [InlineData("public int Speed;")]
    [InlineData("public readonly string IdleClip = \"idle\";")]
    [InlineData("private string WalkClip = \"walk\";")]
    [InlineData("public static string StaticClip = \"idle\";")]
    [InlineData("public string ReadOnlyProp { get; } = \"idle\";")]
    [InlineData("public string PrivateSetProp { get; private set; } = \"idle\";")]
    public async Task BLND0004_InvalidMemberOnBehaviour_ReportsWarning(string memberDecl)
    {
        string code = $$"""
            using Blunder;
            public class ActorBehaviour : Behaviour
            {
                [BehaviourClipName]
                {{memberDecl}}
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        var diag = Assert.Single(diags, d => d.Id == DiagnosticIds.InvalidClipNameTarget);
        Assert.Equal(DiagnosticSeverity.Warning, diag.Severity);
    }

    [Fact]
    public async Task BLND0004_OnNonBehaviourClass_ReportsWarning()
    {
        const string code = """
            using Blunder;
            public class PlainHelper
            {
                [BehaviourClipName]
                public string Clip = "idle";
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.Single(diags, d => d.Id == DiagnosticIds.InvalidClipNameTarget);
    }

    [Fact]
    public async Task BLND0004_ValidStringFieldsAndProperties_NoDiagnostic()
    {
        const string code = """
            using Blunder;
            public abstract class BaseActorBehaviour : Behaviour
            {
                [BehaviourClipName]
                public string IdleClip = "idle";
            }

            public class HeroBehaviour : BaseActorBehaviour
            {
                [BehaviourClipName]
                public string? OptionalClip;

                [BehaviourClipName]
                public string RunClip { get; set; } = "run";
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.DoesNotContain(diags, d => d.Id == DiagnosticIds.InvalidClipNameTarget);
    }

    // -----------------------------------------------------------------------
    // BLND0005: Message.Send supports at most 4 arguments
    // -----------------------------------------------------------------------

    [Theory]
    [InlineData("Message.Send(1, id, a, a, a, a, a);")]
    [InlineData("Message.Send(1, id, new MessageArg[5]);")]
    [InlineData("Message.Send(1, id, new[] { a, a, a, a, a });")]
    [InlineData("Message.Send(1, id, [a, a, a, a, a]);")]
    public async Task BLND0005_MoreThanFourArgs_ReportsError(string callExpr)
    {
        string code = $$"""
            using Blunder;
            public class SenderBehaviour : Behaviour
            {
                void Fire(MessageId id, MessageArg a)
                {
                    {{callExpr}}
                }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        var diag = Assert.Single(diags, d => d.Id == DiagnosticIds.MessageSendTooManyArgs);
        Assert.Equal(DiagnosticSeverity.Error, diag.Severity);
    }

    [Fact]
    public async Task BLND0005_ZeroToFourOrDynamicArray_NoDiagnostic()
    {
        const string code = """
            using Blunder;
            public class SenderBehaviour : Behaviour
            {
                void Fire(MessageId id, MessageArg a, MessageArg[] dynamicArgs)
                {
                    Message.Send(1, id);
                    Message.Send(1, id, a, a, a, a);
                    Message.Send(1, id, dynamicArgs);
                }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.DoesNotContain(diags, d => d.Id == DiagnosticIds.MessageSendTooManyArgs);
    }

    // -----------------------------------------------------------------------
    // BLND0006: Do not access Object or BehaviourId in a Behaviour constructor
    // -----------------------------------------------------------------------

    [Fact]
    public async Task BLND0006_AccessingObjectOrBehaviourIdInCtor_ReportsWarning()
    {
        const string code = """
            using Blunder;
            public class HeroBehaviour : Behaviour
            {
                public HeroBehaviour()
                {
                    _ = Object.Name;
                    _ = this.Object.Position;
                    _ = BehaviourId;
                }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        var matches = diags.Where(d => d.Id == DiagnosticIds.ConstructorHostAccess).ToArray();
        Assert.Equal(3, matches.Length);
        Assert.All(matches, d => Assert.Equal(DiagnosticSeverity.Warning, d.Severity));
    }

    [Fact]
    public async Task BLND0006_InLifecycleOrOnOtherInstance_NoDiagnostic()
    {
        const string code = """
            using Blunder;
            public class HeroBehaviour : Behaviour
            {
                public HeroBehaviour() { }

                public HeroBehaviour(HeroBehaviour other)
                {
                    _ = other.Object.Name;
                }

                public override void Ready()
                {
                    _ = Object.Name;
                    _ = BehaviourId;
                }

                public override void Tick(float deltaTime)
                {
                    _ = Object.Position;
                }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.DoesNotContain(diags, d => d.Id == DiagnosticIds.ConstructorHostAccess);
    }

    // -----------------------------------------------------------------------
    // BLND0007: Potential collectible AssemblyLoadContext pin on hot reload
    // -----------------------------------------------------------------------

    [Theory]
    [InlineData("AppDomain.CurrentDomain.ProcessExit += OnExit;")]
    [InlineData("Console.CancelKeyPress += OnCancel;")]
    [InlineData("TaskScheduler.UnobservedTaskException += OnUnobserved;")]
    [InlineData("_ = GCHandle.Alloc(this);")]
    public async Task BLND0007_GlobalEventSubscribeOrGcHandle_ReportsWarning(string statement)
    {
        string code = $$"""
            using System;
            using System.Runtime.InteropServices;
            using System.Threading.Tasks;
            using Blunder;
            public class HookBehaviour : Behaviour
            {
                public override void Ready()
                {
                    {{statement}}
                }

                static void OnExit(object? sender, EventArgs e) { }
                static void OnCancel(object? sender, ConsoleCancelEventArgs e) { }
                static void OnUnobserved(object? sender, UnobservedTaskExceptionEventArgs e) { }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        var diag = Assert.Single(diags, d => d.Id == DiagnosticIds.PotentialAlcPin);
        Assert.Equal(DiagnosticSeverity.Warning, diag.Severity);
    }

    [Fact]
    public async Task BLND0007_UnsubscribeAndBlunderHooksAndStaticHandle_NoDiagnostic()
    {
        const string code = """
            using System;
            using Blunder;
            public class SafeBehaviour : Behaviour
            {
                static ObjectHandle? s_cached;

                public override void Ready()
                {
                    AppDomain.CurrentDomain.ProcessExit -= OnExit;
                    GameplayHost.SetReadyHook(() => { });
                    PlayShell.SetHook(_ => { });
                    Persist.Register(() => "", _ => { });
                    s_cached = Object;
                }

                static void OnExit(object? sender, EventArgs e) { }
            }
            """;

        var diags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer);
        Assert.DoesNotContain(diags, d => d.Id == DiagnosticIds.PotentialAlcPin);
    }

    [Fact]
    public async Task BLND0007_SkippedInBlunderApiAndScriptHostAssemblies()
    {
        const string code = """
            using System;
            using System.Runtime.InteropServices;
            using Blunder;
            public class InternalApiHelper : Behaviour
            {
                public override void Ready()
                {
                    _ = GCHandle.Alloc(this);
                    AppDomain.CurrentDomain.ProcessExit += OnExit;
                }

                static void OnExit(object? sender, EventArgs e) { }
            }
            """;

        var apiDiags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer, assemblyName: "Blunder.Api");
        Assert.DoesNotContain(apiDiags, d => d.Id == DiagnosticIds.PotentialAlcPin);

        var hostDiags = await AnalyzerTestHelper.GetDiagnosticsAsync(code, s_analyzer, assemblyName: "Blunder.ScriptHost");
        Assert.DoesNotContain(hostDiags, d => d.Id == DiagnosticIds.PotentialAlcPin);
    }
}
