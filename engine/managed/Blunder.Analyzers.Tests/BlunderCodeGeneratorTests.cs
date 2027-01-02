using System.Collections.Immutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Xunit;

namespace Blunder.Analyzers.Tests;

public sealed class BlunderCodeGeneratorTests
{
    [Fact]
    public void NoAdditionalFiles_EmitsNothing()
    {
        Compilation comp = GeneratorTestHelper.CreateCompilation(new[] { "public class Dummy { }" });
        var (result, outputComp, diags) = GeneratorTestHelper.RunGenerator(comp, Array.Empty<AdditionalText>());

        Assert.Empty(result.GeneratedTrees);
        Assert.Empty(diags);
        Assert.Empty(outputComp.GetDiagnostics().Where(d => d.Severity >= DiagnosticSeverity.Warning));
    }

    [Fact]
    public void UnrelatedAndIgnoredAdditionalFiles_EmitsNothing()
    {
        var files = new AdditionalText[]
        {
            new InMemoryAdditionalText("/virtual/proj/README.md", "# Hello"),
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/main.scene.asset.bak-1", "{}"),
            new InMemoryAdditionalText("/virtual/proj/.blunder/cache/cached.scene.asset", "{\"entities\":[{\"name\":\"Ignored\"}]}"),
            new InMemoryAdditionalText("/virtual/proj/Resources/source/raw.scene.asset", "{\"entities\":[{\"name\":\"Ignored\"}]}"),
        };

        Compilation comp = GeneratorTestHelper.CreateCompilation(new[] { "public class Dummy { }" });
        var (result, _, diags) = GeneratorTestHelper.RunGenerator(comp, files);

        Assert.Empty(result.GeneratedTrees);
        Assert.Empty(diags);
    }

    [Fact]
    public void AssetRegistry_ClassifiesAssetsAndAudioAndGuids()
    {
        const string registryYaml = """
            assets:
              a68a551e-5c0a-45c1-a595-d82ea51a0bd7: assets/Scenes/root.scene.asset
              FF302DD3-7CCE-424E-B08E-A829FC7FCF16: 'assets/Meshes/Companion.mesh.yaml'
              11111111-2222-3333-4444-555555555555: "assets/Audio/sfx/bark.ogg"
              22222222-3333-4444-5555-666666666666: resources/audio/music/theme.wav
            other_section:
              33333333-4444-5555-6666-777777777777: assets/Meshes/Ignored.mesh.yaml
            """;

        var files = new AdditionalText[]
        {
            new InMemoryAdditionalText("/virtual/proj/.blunder/asset_registry.yaml", registryYaml),
        };

        Compilation comp = GeneratorTestHelper.CreateCompilation(new[]
        {
            """
            public static class Check
            {
                public const string ScenePath = BlunderGenerated.Assets.assets_Scenes_root_scene_asset;
                public const string MeshGuid = BlunderGenerated.Assets.Guids.assets_Meshes_Companion_mesh_yaml;
                public const string Bark = BlunderGenerated.Audio.sfx_bark_ogg;
                public const string Theme = BlunderGenerated.Audio.music_theme_wav;
            }
            """
        });

        var (result, outputComp, genDiags) = GeneratorTestHelper.RunGenerator(comp, files);
        Assert.Empty(genDiags);
        Assert.Equal(6, result.GeneratedTrees.Length);
        Assert.Empty(outputComp.GetDiagnostics().Where(d => d.Severity >= DiagnosticSeverity.Warning));

        string assetsCode = result.GeneratedTrees.Single(t => t.FilePath.EndsWith("BlunderGenerated.Assets.g.cs")).ToString();
        Assert.Contains("assets/Scenes/root.scene.asset", assetsCode);
        Assert.Contains("a68a551e-5c0a-45c1-a595-d82ea51a0bd7", assetsCode);
        Assert.Contains("ff302dd3-7cce-424e-b08e-a829fc7fcf16", assetsCode);
        Assert.DoesNotContain("Ignored.mesh.yaml", assetsCode);
        Assert.DoesNotContain("bark.ogg", assetsCode);

        string audioCode = result.GeneratedTrees.Single(t => t.FilePath.EndsWith("BlunderGenerated.Audio.g.cs")).ToString();
        Assert.Contains("\"sfx/bark.ogg\"", audioCode);
        Assert.Contains("\"music/theme.wav\"", audioCode);
    }

    [Fact]
    public void SceneAssetsAndWorldAudio_ExtractsAllSymbolsAndSurvivesMalformedJson()
    {
        const string scene1 = """
            {
              "guid": "aaa",
              "entities": [
                {
                  "name": "Hero",
                  "groups": ["Dog", "Actor"],
                  "animationPlayer": { "clips": { "Walk": "g1", "Bark": "g2" } },
                  "animationTree": { "states": { "Locomotion": {} } }
                },
                {
                  "name": "Companion",
                  "groups": ["Dog"]
                }
              ]
            }
            """;

        const string scene2 = """{ "entities": [ { "name": "Gate", "groups": ["Door"] } ] }""";
        const string malformedScene = """{ "entities": [ { "name": "Broken" """;

        const string worldAudio = """
            intro_clip: "music/intro.ogg"
            outro_clip: 'music/outro.ogg'
            music_layers:
              - "music/layer_1.ogg"
              - "music/layer_2.ogg"
            clips:
              - "sfx/step.wav"
              - "sfx/bark.ogg"
            """;

        var files = new AdditionalText[]
        {
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/main.scene.asset", scene1),
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/sub.scene.asset", scene2),
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/broken.scene.asset", malformedScene),
            new InMemoryAdditionalText("/virtual/proj/Assets/Audio/world_audio.yaml", worldAudio),
        };

        Compilation comp = GeneratorTestHelper.CreateCompilation(new[]
        {
            """
            public static class Check
            {
                public const string E = BlunderGenerated.Entities.Hero;
                public const string G = BlunderGenerated.Groups.Dog;
                public const string C = BlunderGenerated.Clips.Bark;
                public const string S = BlunderGenerated.States.Locomotion;
                public const string A = BlunderGenerated.Audio.music_intro_ogg;
            }
            """
        });

        var (result, outputComp, genDiags) = GeneratorTestHelper.RunGenerator(comp, files);
        Assert.Empty(genDiags);
        Assert.Empty(outputComp.GetDiagnostics().Where(d => d.Severity >= DiagnosticSeverity.Warning));

        string groupsCode = result.GeneratedTrees.Single(t => t.FilePath.EndsWith("BlunderGenerated.Groups.g.cs")).ToString();
        Assert.Contains("public const string Actor = \"Actor\";", groupsCode);
        Assert.Contains("public const string Dog = \"Dog\";", groupsCode);
        Assert.Contains("public const string Door = \"Door\";", groupsCode);

        string entitiesCode = result.GeneratedTrees.Single(t => t.FilePath.EndsWith("BlunderGenerated.Entities.g.cs")).ToString();
        Assert.Contains("Hero", entitiesCode);
        Assert.Contains("Companion", entitiesCode);
        Assert.Contains("Gate", entitiesCode);

        string audioCode = result.GeneratedTrees.Single(t => t.FilePath.EndsWith("BlunderGenerated.Audio.g.cs")).ToString();
        Assert.Contains("\"music/intro.ogg\"", audioCode);
        Assert.Contains("\"music/outro.ogg\"", audioCode);
        Assert.Contains("\"music/layer_1.ogg\"", audioCode);
        Assert.Contains("\"sfx/step.wav\"", audioCode);
    }

    [Fact]
    public void IdentifierSanitizationAndCollisions_AreDeterministicAcrossFileOrder()
    {
        const string sceneA = """
            {
              "entities": [
                {
                  "name": "a_b",
                  "groups": ["123", "class", "event", "Equals", "ReferenceEquals", "a-b", "a/b", "a_b", "a_b_2", "hello world"]
                }
              ]
            }
            """;

        const string sceneB = """
            {
              "entities": [
                {
                  "name": "a-b",
                  "groups": ["Zeta", "Alpha"]
                }
              ]
            }
            """;

        var order1 = new AdditionalText[]
        {
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/a.scene.asset", sceneA),
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/b.scene.asset", sceneB),
        };
        var order2 = new AdditionalText[]
        {
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/b.scene.asset", sceneB),
            new InMemoryAdditionalText("/virtual/proj/Assets/Scenes/a.scene.asset", sceneA),
        };

        var (r1, out1, d1) = GeneratorTestHelper.RunGenerator(GeneratorTestHelper.CreateCompilation(new[] { "class C {}" }), order1);
        var (r2, out2, d2) = GeneratorTestHelper.RunGenerator(GeneratorTestHelper.CreateCompilation(new[] { "class C {}" }), order2);

        Assert.Empty(d1);
        Assert.Empty(d2);
        Assert.Empty(out1.GetDiagnostics().Where(d => d.Severity >= DiagnosticSeverity.Warning));
        Assert.Empty(out2.GetDiagnostics().Where(d => d.Severity >= DiagnosticSeverity.Warning));

        Assert.Equal(r1.GeneratedTrees.Length, r2.GeneratedTrees.Length);
        for (int i = 0; i < r1.GeneratedTrees.Length; i++)
        {
            Assert.Equal(r1.GeneratedTrees[i].FilePath, r2.GeneratedTrees[i].FilePath);
            Assert.Equal(r1.GeneratedTrees[i].ToString(), r2.GeneratedTrees[i].ToString());
        }

        string groupsCode = r1.GeneratedTrees.Single(t => t.FilePath.EndsWith("BlunderGenerated.Groups.g.cs")).ToString();
        Assert.Contains("public const string _123 = \"123\";", groupsCode);
        Assert.Contains("public const string @class = \"class\";", groupsCode);
        Assert.Contains("public const string @event = \"event\";", groupsCode);
        Assert.Contains("public const string Equals_ = \"Equals\";", groupsCode);
        Assert.Contains("public const string ReferenceEquals_ = \"ReferenceEquals\";", groupsCode);
        // Exact safe identifiers claim their names before sanitized collisions.
        Assert.Contains("public const string a_b = \"a_b\";", groupsCode);
        Assert.Contains("public const string a_b_2 = \"a_b_2\";", groupsCode);
        Assert.Contains("public const string a_b_3 = \"a-b\";", groupsCode);
        Assert.Contains("public const string a_b_4 = \"a/b\";", groupsCode);
    }

    [Fact]
    public void ReferencedAssemblyWithGeneratedTypes_SkipsEmissionAndAvoidsCS0433()
    {
        var files = new AdditionalText[]
        {
            new InMemoryAdditionalText(
                "/virtual/proj/Assets/Scenes/main.scene.asset",
                """{ "entities": [ { "name": "Hero", "groups": ["Player"] } ] }"""),
        };

        // Compile primary game assembly.
        Compilation gameComp = GeneratorTestHelper.CreateCompilation(new[] { "public class GameScript {}" }, "GameScripts");
        var (_, gameOut, _) = GeneratorTestHelper.RunGenerator(gameComp, files);
        MetadataReference gameRef = GeneratorTestHelper.EmitToMetadataReference(gameOut);

        // Compile test assembly referencing GameScripts with the SAME AdditionalFiles.
        Compilation testComp = GeneratorTestHelper.CreateCompilation(
            new[]
            {
                """
                public static class GameTests
                {
                    public const string Group = BlunderGenerated.Groups.Player;
                }
                """
            },
            "GameScripts.Tests",
            new[] { gameRef });

        var (testResult, testOut, testGenDiags) = GeneratorTestHelper.RunGenerator(testComp, files);
        Assert.Empty(testGenDiags);
        Assert.Empty(testResult.GeneratedTrees);
        Assert.Empty(testOut.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error));
    }

    [Fact]
    public void EditingCSharpSource_ReusesCachedAdditionalFileParse()
    {
        var files = new AdditionalText[]
        {
            new InMemoryAdditionalText(
                "/virtual/proj/Assets/Scenes/main.scene.asset",
                """{ "entities": [ { "name": "Hero", "groups": ["Player"] } ] }"""),
        };

        var generator = new Blunder.Analyzers.Generators.BlunderCodeGenerator();
        var options = new GeneratorDriverOptions(
            IncrementalGeneratorOutputKind.None,
            trackIncrementalGeneratorSteps: true);

        GeneratorDriver driver = CSharpGeneratorDriver.Create(
            generators: new[] { generator.AsSourceGenerator() },
            additionalTexts: files,
            driverOptions: options);

        Compilation comp1 = GeneratorTestHelper.CreateCompilation(new[] { "public class A { }" });
        driver = driver.RunGenerators(comp1);

        Compilation comp2 = comp1.ReplaceSyntaxTree(
            comp1.SyntaxTrees.First(),
            CSharpSyntaxTree.ParseText("public class A { public int X => 1; }", new CSharpParseOptions(LanguageVersion.Latest), path: "Source0.cs"));
        driver = driver.RunGenerators(comp2);

        GeneratorRunResult run2 = driver.GetRunResult().Results.Single();
        Assert.NotEmpty(run2.TrackedSteps);
        bool sawCached = run2.TrackedSteps
            .SelectMany(kv => kv.Value)
            .SelectMany(step => step.Outputs)
            .Any(o => o.Reason == IncrementalStepRunReason.Cached);
        Assert.True(sawCached, "Expected cached incremental step when only C# source changed.");
    }
}
