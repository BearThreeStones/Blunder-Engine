import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { test } from 'node:test';
import { discoverEngine, enumerateEngineBuilds } from '../src/engineDiscovery';
import type { BlunderProject } from '../src/types';

function makeFakeEngine(root: string, relBin = 'build/ninja-debug/bin/Debug'): string {
  fs.mkdirSync(path.join(root, 'engine', 'managed', 'Blunder.Api'), { recursive: true });
  const binDir = path.join(root, relBin);
  fs.mkdirSync(binDir, { recursive: true });
  const exeSuffix = process.platform === 'win32' ? '.exe' : '';
  fs.writeFileSync(path.join(binDir, `engine_editor${exeSuffix}`), '', 'utf8');
  fs.writeFileSync(path.join(binDir, `engine_player${exeSuffix}`), '', 'utf8');
  fs.writeFileSync(path.join(binDir, 'Blunder.Api.dll'), '', 'utf8');
  return binDir;
}

test('discoverEngine respects priority: settings > csproj > env', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-disc-'));
  try {
    const engineSettings = path.join(tmp, 'engine-settings');
    const engineCsproj = path.join(tmp, 'engine-csproj');
    const engineEnv = path.join(tmp, 'engine-env');

    const binSettings = makeFakeEngine(engineSettings);
    const binCsproj = makeFakeEngine(engineCsproj);
    const binEnv = makeFakeEngine(engineEnv);

    const projDir = path.join(tmp, 'game');
    fs.mkdirSync(path.join(projDir, 'Scripts'), { recursive: true });
    const csprojPath = path.join(projDir, 'Scripts', 'Game.csproj');
    fs.writeFileSync(
      csprojPath,
      `<Project>
  <ItemGroup>
    <Reference Include="Blunder.Api">
      <HintPath>${path.join(binCsproj, 'Blunder.Api.dll').replace(/\\/g, '/')}</HintPath>
    </Reference>
  </ItemGroup>
</Project>`,
      'utf8'
    );

    const project: BlunderProject = {
      root: projDir,
      name: 'Game',
      hasDotBlunder: false,
      scriptsDir: path.join(projDir, 'Scripts'),
      scriptsCsproj: csprojPath,
      rootNamespace: 'Game',
      scenes: [],
      detectionReasons: ['test'],
    };

    // Priority 1: settings
    const r1 = discoverEngine(project, {
      engineRoot: engineSettings,
      buildDir: 'build/ninja-debug/bin/Debug',
      env: { BLUNDER_ENGINE_ROOT: engineEnv },
    });
    assert.ok(r1);
    assert.equal(r1.source, 'settings');
    assert.equal(path.resolve(r1.binDir), path.resolve(binSettings));

    // Priority 2: csproj HintPath
    const r2 = discoverEngine(project, {
      env: { BLUNDER_ENGINE_ROOT: engineEnv },
    });
    assert.ok(r2);
    assert.equal(r2.source, 'csproj');
    assert.equal(path.resolve(r2.binDir), path.resolve(binCsproj));

    // Priority 3: env var
    const projectNoCsproj: BlunderProject = { ...project, scriptsCsproj: undefined };
    const r3 = discoverEngine(projectNoCsproj, {
      env: { BLUNDER_ENGINE_ROOT: engineEnv },
    });
    assert.ok(r3);
    assert.equal(r3.source, 'env');
    assert.equal(path.resolve(r3.binDir), path.resolve(binEnv));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('enumerateEngineBuilds finds multiple build configurations and prefers ninja-debug', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-enum-'));
  try {
    makeFakeEngine(tmp, 'build/ninja-release/bin/Release');
    const debugBin = makeFakeEngine(tmp, 'build/ninja-debug/bin/Debug');
    const stagedAnalyzer = path.join(debugBin, 'Blunder.Analyzers.dll');
    fs.writeFileSync(stagedAnalyzer, '', 'utf8');

    const builds = enumerateEngineBuilds(tmp);
    assert.equal(builds.length, 2);
    assert.equal(path.resolve(builds[0].binDir), path.resolve(debugBin));
    assert.equal(builds[0].hasEditor, true);
    assert.equal(builds[0].hasPlayer, true);
    assert.equal(builds[0].hasApiDll, true);
    assert.equal(path.resolve(builds[0].analyzerDll!), path.resolve(stagedAnalyzer));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('inspectBinDir falls back to engine-tree Blunder.Analyzers.dll when not staged beside binDir', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-analyzer-fb-'));
  try {
    const debugBin = makeFakeEngine(tmp, 'build/ninja-debug/bin/Debug');
    const fallbackDll = path.join(
      tmp,
      'engine',
      'managed',
      'Blunder.Analyzers',
      'bin',
      'Release',
      'netstandard2.0',
      'Blunder.Analyzers.dll'
    );
    fs.mkdirSync(path.dirname(fallbackDll), { recursive: true });
    fs.writeFileSync(fallbackDll, '', 'utf8');

    const builds = enumerateEngineBuilds(tmp);
    assert.equal(builds.length, 1);
    assert.equal(path.resolve(builds[0].binDir), path.resolve(debugBin));
    assert.equal(path.resolve(builds[0].analyzerDll!), path.resolve(fallbackDll));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
