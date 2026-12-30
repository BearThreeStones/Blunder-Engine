import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { test } from 'node:test';
import {
  csprojReferencesBlunderApi,
  detectBlunderProject,
  extractProjectNameFromYaml,
  extractRootNamespaceFromCsproj,
} from '../src/projectDetection';

function makeTempDir(prefix: string): string {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}

test('detectBlunderProject returns undefined for empty folder', () => {
  const dir = makeTempDir('blunder-proj-empty-');
  try {
    assert.equal(detectBlunderProject(dir), undefined);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('detectBlunderProject detects project.blunder, Scripts, Scripts.Tests, and scenes', () => {
  const dir = makeTempDir('blunder-proj-full-');
  try {
    fs.writeFileSync(path.join(dir, 'project.blunder'), 'name: "SampleGame"\n', 'utf8');
    fs.mkdirSync(path.join(dir, '.blunder'), { recursive: true });
    fs.mkdirSync(path.join(dir, 'Scripts'), { recursive: true });
    fs.writeFileSync(
      path.join(dir, 'Scripts', 'SampleGame.csproj'),
      `<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net10.0</TargetFramework>
    <RootNamespace>Sample.Gameplay</RootNamespace>
  </PropertyGroup>
  <ItemGroup>
    <Reference Include="Blunder.Api">
      <HintPath>$(BlunderEngineDir)Blunder.Api.dll</HintPath>
    </Reference>
  </ItemGroup>
</Project>`,
      'utf8'
    );
    fs.mkdirSync(path.join(dir, 'Scripts.Tests'), { recursive: true });
    fs.writeFileSync(path.join(dir, 'Scripts.Tests', 'SampleGame.Tests.csproj'), '<Project />', 'utf8');
    fs.mkdirSync(path.join(dir, 'Assets', 'Scenes', 'Levels'), { recursive: true });
    fs.writeFileSync(path.join(dir, 'Assets', 'Scenes', 'Main.scene.asset'), '{}', 'utf8');
    fs.writeFileSync(path.join(dir, 'Assets', 'Scenes', 'Levels', 'Arena.scene.asset'), '{}', 'utf8');

    const proj = detectBlunderProject(dir);
    assert.ok(proj);
    assert.equal(proj.name, 'SampleGame');
    assert.equal(proj.rootNamespace, 'Sample.Gameplay');
    assert.equal(proj.hasDotBlunder, true);
    assert.ok(proj.scriptsCsproj?.endsWith('SampleGame.csproj'));
    assert.ok(proj.scriptsTestsCsproj?.endsWith('SampleGame.Tests.csproj'));
    assert.deepEqual(proj.scenes, [
      'Assets/Scenes/Levels/Arena.scene.asset',
      'Assets/Scenes/Main.scene.asset',
    ]);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('detectBlunderProject supports project.yaml fallback and Scripts/*.csproj alone', () => {
  const dir = makeTempDir('blunder-proj-yaml-');
  try {
    fs.writeFileSync(path.join(dir, 'project.yaml'), 'name: FallbackProj\n', 'utf8');
    const proj = detectBlunderProject(dir);
    assert.ok(proj);
    assert.equal(proj.name, 'FallbackProj');
    assert.equal(proj.rootNamespace, 'FallbackProj');
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }

  assert.equal(extractProjectNameFromYaml('name: "My App" # comment\n'), 'My App');
  assert.equal(
    extractRootNamespaceFromCsproj('<RootNamespace>Alpha.Beta</RootNamespace>'),
    'Alpha.Beta'
  );
  assert.equal(csprojReferencesBlunderApi('<ProjectReference Include="../Blunder.Api.csproj"/>'), true);
  assert.equal(csprojReferencesBlunderApi('<PackageReference Include="Newtonsoft.Json"/>'), false);
});
