import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { test } from 'node:test';
import { ProjectIndex } from '../src/projectIndex';

function writeFile(root: string, rel: string, content: string): string {
  const abs = path.join(root, rel);
  fs.mkdirSync(path.dirname(abs), { recursive: true });
  fs.writeFileSync(abs, content, 'utf8');
  return abs;
}

test('ProjectIndex builds full index, excludes ignored dirs, and resolves virtual paths case-insensitively', async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-idx-'));
  try {
    writeFile(
      tmp,
      '.blunder/asset_registry.yaml',
      `assets:\n  11111111-1111-1111-1111-111111111111: assets/Textures/HUD/icon.png\n`
    );
    writeFile(
      tmp,
      'Assets/Scenes/Main.scene.asset',
      JSON.stringify(
        {
          type: 'Scene',
          entities: [
            {
              name: 'Hero',
              groups: ['Player'],
              animationPlayer: { clips: { idle: '11111111-1111-1111-1111-111111111111' } },
              animationTree: { states: { Idle: {} } },
            },
          ],
        },
        null,
        2
      )
    );
    writeFile(tmp, 'Assets/Textures/HUD/icon.png', 'png');
    writeFile(tmp, 'Assets/Videos/intro.mp4', 'mp4');
    writeFile(
      tmp,
      'Assets/Audio/world_audio.yaml',
      `intro_clip: "music/intro.ogg"\nclips:\n  - "sfx/step.wav"\n`
    );
    writeFile(tmp, 'Resources/Models/hero.gltf', '{}');
    writeFile(tmp, 'Resources/Source/raw.blend', 'ignored');
    writeFile(tmp, 'Audio/sfx/jump.ogg', 'ogg');
    writeFile(tmp, 'Audio/music/intro.ogg', 'ogg');

    const index = new ProjectIndex(tmp);
    await index.buildFullIndex();

    assert.equal(index.scenes.size, 1);
    assert.ok(index.entitiesByName.has('Hero'));
    assert.ok(index.groupsByName.has('Player'));
    assert.ok(index.clipsByName.has('idle'));
    assert.ok(index.animStatesByName.has('Idle'));

    // Case-insensitive virtual prefix resolution
    const icon = index.resolveAsset('assets/textures/hud/icon.png');
    assert.ok(icon);
    assert.equal(icon.virtualPath, 'Assets/Textures/HUD/icon.png');
    assert.equal(icon.guid, '11111111-1111-1111-1111-111111111111');

    // Unprefixed fallback to Resources/
    const model = index.resolveAsset('Models/hero.gltf');
    assert.ok(model);
    assert.equal(model.virtualPath, 'Resources/Models/hero.gltf');

    // Ignored Resources/Source/
    assert.equal(index.resolveAsset('Resources/Source/raw.blend'), undefined);

    // Audio resolution (file & manifest)
    assert.ok(index.resolveAudio('sfx/jump.ogg'));
    const step = index.resolveAudio('sfx/step.wav');
    assert.ok(step);
    assert.equal(step.fromManifest, true);
    assert.equal(step.line, 2);

    const intro = index.resolveAudio('music/intro.ogg');
    assert.ok(intro);
    assert.equal(intro.fromManifest, true);
    assert.ok(intro.absPath);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('ProjectIndex supports incremental upsertFile and removeFile updates', async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-idx-inc-'));
  try {
    const index = new ProjectIndex(tmp);
    await index.buildFullIndex();
    assert.equal(index.scenes.size, 0);

    const scenePath = writeFile(
      tmp,
      'Assets/Scenes/Level1.scene.asset',
      JSON.stringify({ entities: [{ name: 'Door', groups: ['Interactable'] }] }, null, 2)
    );
    assert.equal(await index.upsertFile(scenePath), true);
    assert.equal(index.scenes.size, 1);
    assert.ok(index.entitiesByName.has('Door'));
    assert.ok(index.groupsByName.has('Interactable'));

    const texPath = writeFile(tmp, 'Assets/Textures/ui.png', 'png');
    assert.equal(await index.upsertFile(texPath), true);
    assert.ok(index.resolveAsset('Assets/Textures/ui.png'));

    // Update scene to rename Door -> Gate
    writeFile(
      tmp,
      'Assets/Scenes/Level1.scene.asset',
      JSON.stringify({ entities: [{ name: 'Gate', groups: ['Portal'] }] }, null, 2)
    );
    assert.equal(await index.upsertFile(scenePath), true);
    assert.equal(index.entitiesByName.has('Door'), false);
    assert.ok(index.entitiesByName.has('Gate'));

    // Remove scene and texture
    fs.unlinkSync(scenePath);
    assert.equal(index.removeFile(scenePath), true);
    assert.equal(index.scenes.size, 0);
    assert.equal(index.entitiesByName.size, 0);

    fs.unlinkSync(texPath);
    assert.equal(index.removeFile(texPath), true);
    assert.equal(index.resolveAsset('Assets/Textures/ui.png'), undefined);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
