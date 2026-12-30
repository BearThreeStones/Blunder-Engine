import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { test } from 'node:test';
import {
  createBehaviourScriptFile,
  generateBehaviourScriptSource,
  validateCSharpIdentifier,
} from '../src/scriptTemplate';

test('validateCSharpIdentifier accepts valid names and rejects invalid ones', () => {
  assert.equal(validateCSharpIdentifier('PlayerController'), undefined);
  assert.equal(validateCSharpIdentifier('_Helper2'), undefined);
  assert.ok(validateCSharpIdentifier(''));
  assert.ok(validateCSharpIdentifier('1BadStart'));
  assert.ok(validateCSharpIdentifier('bad-name'));
  assert.ok(validateCSharpIdentifier('class'));
});

test('generateBehaviourScriptSource matches Blunder.Api Behaviour conventions', () => {
  const src = generateBehaviourScriptSource('Spinner', 'Demo.Scripts');
  assert.match(src, /^using Blunder;/m);
  assert.match(src, /^namespace Demo\.Scripts;/m);
  assert.match(src, /public sealed class Spinner : Behaviour/);
  assert.match(src, /public override void Ready\(\)/);
  assert.match(src, /public override void Tick\(float deltaTime\)/);
});

test('createBehaviourScriptFile creates file and refuses overwrite', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'blunder-tpl-'));
  try {
    const created = createBehaviourScriptFile(dir, 'DoorMover', 'Sample');
    assert.equal(path.basename(created.filePath), 'DoorMover.cs');
    assert.equal(fs.readFileSync(created.filePath, 'utf8'), created.content);
    assert.throws(() => createBehaviourScriptFile(dir, 'DoorMover', 'Sample'));
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
