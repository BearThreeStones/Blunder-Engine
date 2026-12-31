import assert from 'node:assert/strict';
import { test } from 'node:test';
import type { BlunderProject, EngineInstallation } from '../src/types';
import {
  BLUNDER_ADDITIONAL_FILES_LABEL,
  LAUNCH_NAMES,
  mergeDirectoryBuildProps,
  mergeExtensionsJson,
  mergeLaunchJson,
  mergeTasksJson,
  TASK_LABELS,
  buildBlunderLaunchConfigs,
  buildBlunderTasks,
} from '../src/workspaceSync';

const sampleProject: BlunderProject = {
  root: '/tmp/sample-game',
  name: 'SampleGame',
  hasDotBlunder: true,
  scriptsDir: '/tmp/sample-game/Scripts',
  scriptsCsproj: '/tmp/sample-game/Scripts/SampleGame.csproj',
  scriptsTestsCsproj: '/tmp/sample-game/Scripts.Tests/SampleGame.Tests.csproj',
  rootNamespace: 'SampleGame',
  scenes: ['Assets/Scenes/Main.scene.asset'],
  detectionReasons: ['project.blunder'],
};

const sampleEngine: EngineInstallation = {
  engineRoot: '/tmp/blunder-engine',
  binDir: '/tmp/blunder-engine/build/ninja-debug/bin/Debug',
  editorExecutable: '/tmp/blunder-engine/build/ninja-debug/bin/Debug/engine_editor',
  playerExecutable: '/tmp/blunder-engine/build/ninja-debug/bin/Debug/engine_player',
  apiDll: '/tmp/blunder-engine/build/ninja-debug/bin/Debug/Blunder.Api.dll',
  source: 'settings',
  detail: 'test',
};

test('mergeDirectoryBuildProps preserves user properties and updates Blunder block', () => {
  const existing = `<Project>
  <PropertyGroup Label="UserProps">
    <LangVersion>latest</LangVersion>
  </PropertyGroup>
  <ItemGroup>
    <PackageReference Include="SomeUserPkg" Version="1.0.0" />
  </ItemGroup>
  <PropertyGroup Label="BlunderVSCodeSync">
    <BlunderEngineDir Condition="'$(BlunderEngineDir)' == ''">/old/path/</BlunderEngineDir>
  </PropertyGroup>
  <ItemGroup Label="BlunderVSCodeSyncAnalyzers">
    <Analyzer Include="/old/analyzer.dll" />
  </ItemGroup>
  <ItemGroup>
    <AdditionalFiles Include="user_custom.json" />
  </ItemGroup>
</Project>
`;
  const updated = mergeDirectoryBuildProps(existing, 'E:\\engine\\bin\\Debug');
  assert.match(updated, /<LangVersion>latest<\/LangVersion>/);
  assert.match(updated, /<PackageReference Include="SomeUserPkg" Version="1\.0\.0" \/>/);
  assert.match(updated, /<AdditionalFiles Include="user_custom\.json" \/>/);
  assert.match(updated, /E:\/engine\/bin\/Debug\//);
  assert.match(updated, /\$\(BlunderEngineDir\)Blunder\.Analyzers\.dll/);
  assert.match(updated, /Exists\('\$\(BlunderAnalyzerDll\)'\)/);
  assert.match(updated, new RegExp(`Label="${BLUNDER_ADDITIONAL_FILES_LABEL}"`));
  assert.match(updated, /\$\(MSBuildThisFileDirectory\)\.blunder\/asset_registry\.yaml/);
  assert.match(updated, /Condition="Exists\('\$\(MSBuildThisFileDirectory\)\.blunder\/asset_registry\.yaml'\)"/);
  assert.match(updated, /\$\(MSBuildThisFileDirectory\)Assets\/Scenes\/\*\*\/\*\.scene\.asset/);
  assert.match(updated, /Condition="Exists\('\$\(MSBuildThisFileDirectory\)Assets\/Scenes'\)"/);
  assert.match(updated, /\$\(MSBuildThisFileDirectory\)Assets\/Audio\/world_audio\.yaml/);
  assert.match(updated, /Condition="Exists\('\$\(MSBuildThisFileDirectory\)Assets\/Audio\/world_audio\.yaml'\)"/);
  assert.doesNotMatch(updated, /\/old\/path\//);
  assert.doesNotMatch(updated, /\/old\/analyzer\.dll/);

  // Idempotency: merging twice produces identical output with one AdditionalFiles group.
  const updatedTwice = mergeDirectoryBuildProps(updated, 'E:\\engine\\bin\\Debug');
  assert.equal(updatedTwice, updated);
  assert.equal(
    updatedTwice.match(new RegExp(`Label="${BLUNDER_ADDITIONAL_FILES_LABEL}"`, 'g'))?.length,
    1
  );

  // Fresh file creation emits both analyzers and AdditionalFiles.
  const fresh = mergeDirectoryBuildProps(undefined, 'E:\\engine\\bin\\Debug');
  assert.match(fresh, /Label="BlunderVSCodeSyncAnalyzers"/);
  assert.match(fresh, new RegExp(`Label="${BLUNDER_ADDITIONAL_FILES_LABEL}"`));
  assert.match(fresh, /\$\(MSBuildThisFileDirectory\)\.blunder\/asset_registry\.yaml/);

  // Fallback analyzer path outside binDir
  const fallback = mergeDirectoryBuildProps(existing, 'E:\\engine\\bin\\Debug', {
    analyzerDll: 'E:\\engine\\engine\\managed\\Blunder.Analyzers\\bin\\Release\\netstandard2.0\\Blunder.Analyzers.dll',
  });
  assert.match(fallback, /E:\/engine\/engine\/managed\/Blunder\.Analyzers\/bin\/Release\/netstandard2\.0\/Blunder\.Analyzers\.dll/);

  // Disabling analyzers cleanly removes both managed ItemGroups while keeping user entries
  const disabled = mergeDirectoryBuildProps(updated, 'E:\\engine\\bin\\Debug', {
    analyzersEnabled: false,
  });
  assert.doesNotMatch(disabled, /BlunderVSCodeSyncAnalyzers/);
  assert.doesNotMatch(disabled, new RegExp(BLUNDER_ADDITIONAL_FILES_LABEL));
  assert.doesNotMatch(disabled, /<Analyzer /);
  assert.match(disabled, /<AdditionalFiles Include="user_custom\.json" \/>/);
  assert.match(disabled, /<PackageReference Include="SomeUserPkg" Version="1\.0\.0" \/>/);
  assert.match(disabled, /<LangVersion>latest<\/LangVersion>/);
});

test('mergeTasksJson parses JSONC and preserves unrelated user tasks', () => {
  const existing = `{
    // user comment
    "version": "2.0.0",
    "tasks": [
      { "label": "My Custom Lint", "type": "shell", "command": "echo hi", },
      { "label": "${TASK_LABELS.build}", "type": "process", "command": "old" }
    ]
  }`;
  const merged = JSON.parse(
    mergeTasksJson(existing, buildBlunderTasks(sampleProject, sampleEngine))
  ) as { tasks: Array<{ label: string; command: string }> };

  const labels = merged.tasks.map((t) => t.label);
  assert.ok(labels.includes('My Custom Lint'));
  assert.ok(labels.includes(TASK_LABELS.build));
  assert.ok(labels.includes(TASK_LABELS.test));
  assert.ok(labels.includes(TASK_LABELS.reloadCli));
  const buildTask = merged.tasks.find((t) => t.label === TASK_LABELS.build);
  assert.equal(buildTask?.command, 'dotnet');
});

test('mergeLaunchJson preserves user configs and adds both coreclr attach configs', () => {
  const existing = `{
    "version": "0.2.0",
    "configurations": [
      { "name": "User Config", "type": "node", "request": "launch" }
    ]
  }`;
  const merged = JSON.parse(mergeLaunchJson(existing, buildBlunderLaunchConfigs())) as {
    configurations: Array<{ name: string; type: string; preLaunchTask?: string }>;
  };
  assert.equal(merged.configurations.length, 3);
  assert.equal(merged.configurations[0].name, 'User Config');
  const launchCfg = merged.configurations.find((c) => c.name === LAUNCH_NAMES.launchAndAttach);
  assert.equal(launchCfg?.type, 'coreclr');
  assert.equal(launchCfg?.preLaunchTask, TASK_LABELS.build);
  assert.ok(merged.configurations.some((c) => c.name === LAUNCH_NAMES.attachRunning));
});

test('mergeExtensionsJson deduplicates and adds C# recommendations', () => {
  const existing = `{ "recommendations": ["esbenp.prettier-vscode", "ms-dotnettools.csharp"] }`;
  const merged = JSON.parse(mergeExtensionsJson(existing)) as { recommendations: string[] };
  assert.deepEqual(merged.recommendations, [
    'esbenp.prettier-vscode',
    'ms-dotnettools.csharp',
    'ms-dotnettools.csdevkit',
  ]);
});
