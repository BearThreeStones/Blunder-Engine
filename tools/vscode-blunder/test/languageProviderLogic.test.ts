import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { test } from 'node:test';
import {
  computeCompletions,
  computeDefinitions,
  computeHover,
  computePathDiagnostics,
} from '../src/languageProviderLogic';
import { ProjectIndex } from '../src/projectIndex';

function writeFile(root: string, rel: string, content: string): string {
  const abs = path.join(root, rel);
  fs.mkdirSync(path.dirname(abs), { recursive: true });
  fs.writeFileSync(abs, content, 'utf8');
  return abs;
}

async function createFixtureIndex(): Promise<{ root: string; index: ProjectIndex; scenePath: string; videoPath: string; audioYamlPath: string }> {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-lp-'));
  const scenePath = writeFile(
    root,
    'Assets/Scenes/Main.scene.asset',
    JSON.stringify(
      {
        type: 'Scene',
        entities: [
          { name: 'WorldRoot' },
          {
            name: 'Hero',
            parent: 'WorldRoot',
            groups: ['Player'],
            behaviours: [{ type: 'SampleGame.HeroBehaviour', id: 1 }],
            animationPlayer: {
              clips: { idle: '11111111-1111-1111-1111-111111111111' },
            },
            animationTree: {
              states: { Idle: {} },
            },
          },
        ],
      },
      null,
      2
    )
  );
  const videoPath = writeFile(root, 'Assets/Videos/intro.mp4', 'video-bytes');
  writeFile(root, 'Assets/Textures/prompt.png', 'png-bytes');
  const audioYamlPath = writeFile(root, 'Assets/Audio/world_audio.yaml', 'clips:\n  - "sfx/step.wav"\n');
  writeFile(
    root,
    '.blunder/asset_registry.yaml',
    'assets:\n  11111111-1111-1111-1111-111111111111: Assets/Animations/idle.animation.yaml\n'
  );
  writeFile(root, 'Assets/Animations/idle.animation.yaml', 'type: Animation\n');

  const index = new ProjectIndex(root);
  await index.buildFullIndex();
  return { root, index, scenePath, videoPath, audioYamlPath };
}

test('computeCompletions returns ranked items and exact replacement offsets', async () => {
  const { root, index } = await createFixtureIndex();
  try {
    const code = 'ObjectHandle.Find("He");';
    const items = computeCompletions(code, code.indexOf('He') + 1, index);
    assert.ok(items.some((i) => i.label === 'Hero'));
    const hero = items.find((i) => i.label === 'Hero')!;
    assert.equal(code.slice(hero.replaceStartOffset, hero.replaceEndOffset), 'He');
    assert.equal(hero.detail, 'WorldRoot / Hero');

    const videoCode = 'PlayShell.PlayVideo("Assets/");';
    const videoItems = computeCompletions(videoCode, videoCode.indexOf('Assets/') + 7, index);
    assert.equal(videoItems[0].label, 'Assets/Videos/intro.mp4');
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test('computeHover and computeDefinitions resolve entities, assets, groups, audio, and GUIDs', async () => {
  const { root, index, scenePath, videoPath, audioYamlPath } = await createFixtureIndex();
  try {
    const entityCode = 'ObjectHandle.Find("Hero");';
    const entityOffset = entityCode.indexOf('Hero') + 1;
    const entityHover = computeHover(entityCode, entityOffset, index);
    assert.ok(entityHover);
    assert.match(entityHover.markdown, /WorldRoot \/ Hero/);
    assert.match(entityHover.markdown, /SampleGame\.HeroBehaviour/);

    const entityDefs = computeDefinitions(entityCode, entityOffset, index);
    assert.equal(entityDefs.length, 1);
    assert.equal(path.resolve(entityDefs[0].fsPath), path.resolve(scenePath));
    assert.ok(entityDefs[0].line > 0);

    const videoCode = 'PlayShell.PlayVideo("Assets/Videos/intro.mp4");';
    const videoDefs = computeDefinitions(videoCode, videoCode.indexOf('intro') + 1, index);
    assert.equal(videoDefs.length, 1);
    assert.equal(path.resolve(videoDefs[0].fsPath), path.resolve(videoPath));

    const audioCode = 'PlayShell.PlayClip("sfx/step.wav", 0, default, false, false);';
    const audioDefs = computeDefinitions(audioCode, audioCode.indexOf('step') + 1, index);
    assert.equal(audioDefs.length, 1);
    assert.equal(path.resolve(audioDefs[0].fsPath), path.resolve(audioYamlPath));
    assert.equal(audioDefs[0].line, 1);

    const guidCode = 'tree.AssetGuid = "11111111-1111-1111-1111-111111111111";';
    const guidHover = computeHover(guidCode, guidCode.indexOf('1111') + 2, index);
    assert.ok(guidHover);
    assert.match(guidHover.markdown, /idle\.animation\.yaml/);
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});

test('computePathDiagnostics emits BLND-PATH001..004 and honors enabled/severity/empty guards', async () => {
  const { root, index } = await createFixtureIndex();
  try {
    const code = `
PlayShell.PlayVideo("Assets/Videos/missing.mp4");
PlayShell.SetWorldPrompt(0, true, "", default);
PlayHud.SetImage("icon", "");
ObjectHandle.Find("MissingEntity");
ObjectHandle.FindObjectsInGroup("MissingGroup");
PlayShell.PlayClip("sfx/missing.ogg", 0, default, false, false);
ObjectHandle.Find("Hero");
PlayShell.PlayVideo("Assets/Videos/intro.mp4");
`;

    const diags = computePathDiagnostics(code, index, { enabled: true, severity: 'warning' });
    assert.deepEqual(
      diags.map((d) => `${d.code}:${d.severity}`),
      [
        'BLND-PATH001:warning',
        'BLND-PATH002:warning',
        'BLND-PATH003:information',
        'BLND-PATH004:warning',
      ]
    );

    // Disabled returns empty
    assert.deepEqual(
      computePathDiagnostics(code, index, { enabled: false, severity: 'warning' }),
      []
    );

    // Severity override applies to BLND-PATH001/002/004
    const infoDiags = computePathDiagnostics(code, index, { enabled: true, severity: 'information' });
    assert.ok(infoDiags.every((d) => d.severity === 'information'));

    // Zero-scene guard skips entity & group diagnostics
    const emptyRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-empty-'));
    try {
      const emptyIndex = new ProjectIndex(emptyRoot);
      await emptyIndex.buildFullIndex();
      const emptySceneDiags = computePathDiagnostics(
        'ObjectHandle.Find("Hero"); ObjectHandle.FindObjectsInGroup("Player");',
        emptyIndex,
        { enabled: true, severity: 'warning' }
      );
      assert.equal(emptySceneDiags.length, 0);
    } finally {
      fs.rmSync(emptyRoot, { recursive: true, force: true });
    }
  } finally {
    fs.rmSync(root, { recursive: true, force: true });
  }
});
