import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as net from 'node:net';
import * as os from 'node:os';
import * as path from 'node:path';
import { test } from 'node:test';
import {
  callMcpScriptsReload,
  decodeMcpMessages,
  encodeMcpMessage,
  pingMcp,
} from '../src/mcpClient';

function uniqueTestPipePath(): string {
  const id = `${process.pid}-${Date.now()}-${Math.floor(Math.random() * 1e6)}`;
  if (process.platform === 'win32') {
    return `\\\\.\\pipe\\blunder-test-mcp-${id}`;
  }
  return path.join(os.tmpdir(), `blunder-test-mcp-${id}.sock`);
}

test('encodeMcpMessage and decodeMcpMessages round-trip Content-Length framing and chunk splits', () => {
  const msg1 = { jsonrpc: '2.0', id: 1, method: 'ping' };
  const msg2 = { jsonrpc: '2.0', id: 2, result: { text: '你好世界' } };
  const combined = Buffer.concat([encodeMcpMessage(msg1), encodeMcpMessage(msg2)]);

  // Split mid-UTF-8 byte stream to ensure byte length (not char length) is respected.
  const firstHalf = decodeMcpMessages(combined.subarray(0, 12));
  assert.equal(firstHalf.messages.length, 0);

  const full = decodeMcpMessages(Buffer.concat([firstHalf.remaining, combined.subarray(12)]));
  assert.equal(full.messages.length, 2);
  assert.deepEqual(full.messages[0], msg1);
  assert.deepEqual(full.messages[1], msg2);
  assert.equal(full.remaining.length, 0);
});

test('pingMcp and callMcpScriptsReload connect on demand and close immediately', async () => {
  const pipePath = uniqueTestPipePath();
  let connectionCount = 0;
  let activeConnections = 0;
  const receivedRequests: Array<Record<string, unknown>> = [];

  const server = net.createServer((socket) => {
    connectionCount++;
    activeConnections++;
    let buf: Buffer = Buffer.alloc(0);
    socket.on('data', (chunk: Buffer) => {
      buf = Buffer.concat([buf, chunk]);
      const decoded = decodeMcpMessages(buf);
      buf = decoded.remaining;
      for (const raw of decoded.messages) {
        const req = raw as Record<string, unknown>;
        receivedRequests.push(req);
        if (req.method === 'ping') {
          socket.write(encodeMcpMessage({ jsonrpc: '2.0', id: req.id, result: {} }));
        } else if (req.method === 'tools/call') {
          const machineJson = JSON.stringify({
            ok: true,
            failure_code: '',
            exit_code: 0,
            issues: [],
            scripts_reload: {
              built: true,
              catalog_refreshed: true,
              target: 'in_process',
              runtime_reloaded: true,
              old_alc_unloaded: true,
              remounted_count: 2,
            },
          });
          socket.write(
            encodeMcpMessage({
              jsonrpc: '2.0',
              id: req.id,
              result: { content: [{ type: 'text', text: machineJson }], isError: false },
            })
          );
        }
      }
    });
    socket.on('close', () => {
      activeConnections--;
    });
  });

  await new Promise<void>((resolve) => server.listen(pipePath, resolve));
  try {
    const alive = await pingMcp({ pipePath, timeoutMs: 1500 });
    assert.equal(alive, true);

    const resp = await callMcpScriptsReload(
      { build: true, projectRoot: 'E:\\Games\\MyProj' },
      { pipePath, timeoutMs: 2000 }
    );
    assert.ok(resp.result);

    // Wait briefly for close event to propagate.
    await new Promise((r) => setTimeout(r, 50));
    assert.equal(connectionCount, 2);
    assert.equal(activeConnections, 0);

    const callReq = receivedRequests[1] as {
      params: { name: string; arguments: { build: boolean; project_root: string } };
    };
    assert.equal(callReq.params.name, 'scripts.reload');
    assert.equal(callReq.params.arguments.build, true);
    assert.equal(callReq.params.arguments.project_root, 'E:/Games/MyProj');
  } finally {
    await new Promise<void>((resolve) => server.close(() => resolve()));
    if (process.platform !== 'win32' && fs.existsSync(pipePath)) {
      fs.unlinkSync(pipePath);
    }
  }
});

test('pingMcp returns false when pipe is not listening', async () => {
  const missingPipe = uniqueTestPipePath();
  const alive = await pingMcp({ pipePath: missingPipe, timeoutMs: 500 });
  assert.equal(alive, false);
});
