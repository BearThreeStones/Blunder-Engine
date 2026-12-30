import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  buildPlayerLaunchArgs,
  parsePosixProcessList,
  parseWindowsProcessJson,
  selectPlayScene,
} from '../src/debugSupport';
import type { BlunderProject } from '../src/types';

test('buildPlayerLaunchArgs emits required --project-root and --scene flags', () => {
  const args = buildPlayerLaunchArgs('E:\\Games\\Demo', 'Assets\\Scenes\\Main.scene.asset');
  assert.deepEqual(args, [
    '--project-root',
    'E:\\Games\\Demo',
    '--scene',
    'Assets/Scenes/Main.scene.asset',
  ]);
});

test('selectPlayScene prefers configured scene over auto-detected first scene', () => {
  const project: BlunderProject = {
    root: '/tmp/game',
    name: 'Game',
    hasDotBlunder: true,
    rootNamespace: 'Game',
    scenes: ['Assets/Scenes/First.scene.asset', 'Assets/Scenes/Second.scene.asset'],
    detectionReasons: ['project.blunder'],
  };
  assert.equal(selectPlayScene(project, ''), 'Assets/Scenes/First.scene.asset');
  assert.equal(
    selectPlayScene(project, 'Assets\\Scenes\\Custom.scene.asset'),
    'Assets/Scenes/Custom.scene.asset'
  );
});

test('parseWindowsProcessJson parses single object and array outputs', () => {
  const single = JSON.stringify({
    ProcessId: 4201,
    Name: 'engine_editor.exe',
    CommandLine: 'engine_editor.exe --project-root E:/game',
  });
  const parsedSingle = parseWindowsProcessJson(single);
  assert.equal(parsedSingle.length, 1);
  assert.equal(parsedSingle[0].pid, 4201);
  assert.equal(parsedSingle[0].name, 'engine_editor.exe');

  const multi = JSON.stringify([
    { ProcessId: 100, Name: 'engine_player.exe' },
    { ProcessId: 200, Name: 'notepad.exe' },
    { ProcessId: 300, Name: 'engine_editor.exe' },
  ]);
  const parsedMulti = parseWindowsProcessJson(multi);
  assert.equal(parsedMulti.length, 2);
  assert.equal(parsedMulti[0].name, 'engine_editor.exe');
  assert.equal(parsedMulti[1].name, 'engine_player.exe');
});

test('parsePosixProcessList filters for engine_editor and engine_player', () => {
  const raw = [
    '  123 bash /bin/bash',
    ' 4567 engine_editor /opt/blunder/engine_editor --project-root /tmp/g',
    ' 8901 engine_player /opt/blunder/engine_player --scene Assets/Scenes/A.scene.asset',
  ].join('\n');
  const parsed = parsePosixProcessList(raw);
  assert.equal(parsed.length, 2);
  assert.equal(parsed[0].pid, 4567);
  assert.equal(parsed[1].pid, 8901);
});
