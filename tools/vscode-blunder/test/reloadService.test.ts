import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  parseMachineResultFromStdout,
  parseSourceLocations,
  reloadScripts,
} from '../src/reloadService';
import type { BlunderProject, EngineInstallation } from '../src/types';

const project: BlunderProject = {
  root: '/tmp/game',
  name: 'Game',
  hasDotBlunder: true,
  scriptsDir: '/tmp/game/Scripts',
  scriptsCsproj: '/tmp/game/Scripts/Game.csproj',
  rootNamespace: 'Game',
  scenes: [],
  detectionReasons: ['project.blunder'],
};

const engine: EngineInstallation = {
  engineRoot: '/tmp/engine',
  binDir: '/tmp/engine/build/ninja-debug/bin/Debug',
  editorExecutable: '/tmp/engine/build/ninja-debug/bin/Debug/engine_editor',
  source: 'settings',
  detail: 'test',
};

test('parseSourceLocations extracts MSBuild error and warning locations', () => {
  const text = [
    'E:\\proj\\Scripts\\Player.cs(12,5): error CS1002: ; expected [E:\\proj\\Scripts\\Game.csproj]',
    '/tmp/game/Scripts/Enemy.cs(7,14): warning CS0219: unused variable',
  ].join('\n');
  const locs = parseSourceLocations(text);
  assert.equal(locs.length, 2);
  assert.deepEqual(locs[0], {
    file: 'E:\\proj\\Scripts\\Player.cs',
    line: 12,
    column: 5,
    severity: 'error',
    code: 'CS1002',
    message: '; expected',
  });
  assert.equal(locs[1].severity, 'warning');
  assert.equal(locs[1].code, 'CS0219');
});

test('reloadScripts handles MCP success with ALC-pinned warning', async () => {
  const res = await reloadScripts(
    project,
    engine,
    { build: true },
    {
      callMcp: async () => ({
        jsonrpc: '2.0',
        id: 1,
        result: {
          content: [
            {
              type: 'text',
              text: JSON.stringify({
                ok: true,
                failure_code: '',
                exit_code: 0,
                issues: [
                  {
                    code: 'scripts.alc_pinned',
                    severity: 'Warning',
                    explanation: 'Old AssemblyLoadContext is still pinned.',
                  },
                ],
                scripts_reload: {
                  built: true,
                  catalog_refreshed: true,
                  target: 'in_process',
                  runtime_reloaded: true,
                  old_alc_unloaded: false,
                  remounted_count: 3,
                },
              }),
            },
          ],
        },
      }),
    }
  );
  assert.equal(res.ok, true);
  assert.equal(res.transport, 'mcp');
  assert.equal(res.warnings.length, 1);
  assert.match(res.warnings[0], /scripts\.alc_pinned/);
});

test('reloadScripts falls back to CLI when MCP is unavailable and parses build failure', async () => {
  let cliCalledWith: string[] = [];
  const res = await reloadScripts(
    project,
    engine,
    { build: true },
    {
      callMcp: async () => {
        throw new Error('ENOENT pipe not found');
      },
      runCli: async (_exe, args) => {
        cliCalledWith = args;
        return {
          exitCode: 1,
          stdout:
            'log line\n' +
            JSON.stringify({
              ok: false,
              failure_code: 'scripts.build_failed',
              exit_code: 1,
              issues: [
                {
                  code: 'scripts.build_failed',
                  severity: 'Error',
                  explanation: '/tmp/game/Scripts/Hero.cs(9,3): error CS0103: Foo does not exist',
                },
              ],
            }),
          stderr: '',
        };
      },
    }
  );

  assert.deepEqual(cliCalledWith, ['--project-root', '/tmp/game', 'scripts.reload', '--build']);
  assert.equal(res.ok, false);
  assert.equal(res.transport, 'cli');
  assert.equal(res.failureCode, 'scripts.build_failed');
  assert.equal(res.diagnostics.length, 1);
  assert.equal(res.diagnostics[0].line, 9);
  assert.equal(res.diagnostics[0].code, 'CS0103');
});

test('parseMachineResultFromStdout picks trailing JSON result line', () => {
  const parsed = parseMachineResultFromStdout('hello\n{"ok":true,"exit_code":0}\n');
  assert.ok(parsed);
  assert.equal(parsed.ok, true);
});
