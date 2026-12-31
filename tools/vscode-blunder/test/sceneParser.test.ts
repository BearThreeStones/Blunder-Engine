import assert from 'node:assert/strict';
import { test } from 'node:test';
import { parseSceneAsset } from '../src/sceneParser';

test('parseSceneAsset extracts hierarchy, line/col locations, groups, behaviours, clips, and states', () => {
  const sceneJson = `{
  "type": "Scene",
  "guid": "11111111-2222-3333-4444-555555555555",
  "entities": [
    {
      "name": "WorldRoot",
      "active": true
    },
    {
      "name": "ZoneA",
      "parent": "WorldRoot",
      "groups": ["Zone", "Snow"],
      "collider": {
        "type": "trimesh",
        "triangles": [1, 2, 3, 4, 5, 6]
      },
      "behaviours": [
        { "type": "SampleGame.ZoneController", "id": 7 }
      ]
    },
    {
      "name": "Hero",
      "parent": "ZoneA",
      "mesh": "resources/Models/Hero/Hero.gltf",
      "groups": ["Player"],
      "animationPlayer": {
        "clips": {
          "idle": "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee",
          "run": "ffffffff-0000-1111-2222-333333333333"
        }
      },
      "animationTree": {
        "active": true,
        "states": {
          "Idle": { "loop": true },
          "Move": { "loop": true }
        }
      },
      "characterController": { "radius": 0.35 }
    }
  ]
}`;

  const parsed = parseSceneAsset('/tmp/main.scene.asset', sceneJson);
  assert.equal(parsed.parseError, undefined);
  assert.equal(parsed.guid, '11111111-2222-3333-4444-555555555555');
  assert.equal(parsed.entities.length, 3);

  const zone = parsed.entities[1];
  assert.equal(zone.name, 'ZoneA');
  assert.equal(zone.hierarchyPath, 'WorldRoot / ZoneA');
  assert.equal(zone.nameLine, 9);
  assert.deepEqual(
    zone.groups.map((g) => g.value),
    ['Zone', 'Snow']
  );
  assert.equal(zone.groups[0].line, 11);
  assert.equal(zone.behaviours.length, 1);
  assert.equal(zone.behaviours[0].type, 'SampleGame.ZoneController');
  assert.equal(zone.behaviours[0].id, 7);
  assert.ok(zone.components.includes('collider'));

  const hero = parsed.entities[2];
  assert.equal(hero.hierarchyPath, 'WorldRoot / ZoneA / Hero');
  assert.deepEqual(
    hero.clips.map((c) => c.name),
    ['idle', 'run']
  );
  assert.deepEqual(
    hero.animStates.map((s) => s.value),
    ['Idle', 'Move']
  );
  assert.ok(hero.components.includes('animationPlayer'));
  assert.ok(hero.components.includes('animationTree'));
  assert.ok(hero.components.includes('characterController'));
});

test('parseSceneAsset guards against parent cycles and handles escaped quotes and CRLF', () => {
  const sceneJson = [
    '{',
    '  "type": "Scene",',
    '  "entities": [',
    '    { "name": "Node\\"A", "parent": "NodeB" },',
    '    { "name": "NodeB", "parent": "Node\\"A" }',
    '  ]',
    '}',
  ].join('\r\n');

  const parsed = parseSceneAsset('/tmp/cycle.scene.asset', sceneJson);
  assert.equal(parsed.parseError, undefined);
  assert.equal(parsed.entities.length, 2);
  assert.equal(parsed.entities[0].name, 'Node"A');
  assert.equal(parsed.entities[0].nameLine, 3);
  assert.equal(parsed.entities[1].nameLine, 4);
  assert.ok(parsed.entities[0].hierarchyPath.includes('NodeB'));
});

test('parseSceneAsset handles malformed JSON gracefully', () => {
  const parsed = parseSceneAsset('/tmp/bad.scene.asset', '{ "entities": [ { "name": ');
  assert.ok(parsed.parseError);
});

test('parseSceneAsset fast-skips large embedded collider arrays accurately', () => {
  const nums = Array.from({ length: 10000 }, (_, i) => i).join(',');
  const sceneJson = `{\n  "entities": [\n    { "name": "Terrain", "collider": { "triangles": [${nums}] }, "groups": ["Ground"] },\n    { "name": "AfterTerrain" }\n  ]\n}`;
  const parsed = parseSceneAsset('/tmp/large.scene.asset', sceneJson);
  assert.equal(parsed.parseError, undefined);
  assert.equal(parsed.entities.length, 2);
  assert.equal(parsed.entities[0].groups[0].value, 'Ground');
  assert.equal(parsed.entities[1].name, 'AfterTerrain');
  assert.equal(parsed.entities[1].nameLine, 3);
});
