import assert from 'node:assert/strict';
import { test } from 'node:test';
import type { BlunderProject, EngineInstallation } from '../src/types';
import {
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
  <PropertyGroup Label="BlunderVSCodeSync">
    <BlunderEngineDir Condition="'$(BlunderEngineDir)' == ''">/old/path/</BlunderEngineDir>
  </PropertyGroup>
</Project>
`;
  const updated = mergeDirectoryBuildProps(existing, 'E:\\engine\\bin\\Debug');
  assert.match(updated, /<LangVersion>latest<\/LangVersion>/);
  assert.match(updated, /E:\/engine\/bin\/Debug\//);
  assert.doesNotMatch(updated, /\/old\/path\//);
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
