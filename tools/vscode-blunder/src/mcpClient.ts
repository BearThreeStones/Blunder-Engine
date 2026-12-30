import * as net from 'net';

export function defaultMcpPipePath(platform: NodeJS.Platform = process.platform): string {
  return platform === 'win32'
    ? '\\\\.\\pipe\\blunder-editor-mcp'
    : '/tmp/blunder-editor-mcp.sock';
}

export function encodeMcpMessage(payload: unknown): Buffer {
  const body = Buffer.from(JSON.stringify(payload), 'utf8');
  const header = Buffer.from(`Content-Length: ${body.length}\r\n\r\n`, 'ascii');
  return Buffer.concat([header, body]);
}

export interface DecodedMcpResult {
  messages: unknown[];
  remaining: Buffer;
}

/**
 * Decode LSP-style Content-Length framed JSON-RPC messages (plus a tolerant
 * fallback for newline-delimited JSON).
 */
export function decodeMcpMessages(buffer: Buffer): DecodedMcpResult {
  const messages: unknown[] = [];
  let offset = 0;

  while (offset < buffer.length) {
    const slice = buffer.subarray(offset);
    const headerEndCrlf = slice.indexOf('\r\n\r\n');
    const headerEndLf = slice.indexOf('\n\n');

    let headerEnd = -1;
    let sepLen = 0;
    if (headerEndCrlf >= 0 && (headerEndLf < 0 || headerEndCrlf < headerEndLf)) {
      headerEnd = headerEndCrlf;
      sepLen = 4;
    } else if (headerEndLf >= 0) {
      headerEnd = headerEndLf;
      sepLen = 2;
    }

    if (headerEnd >= 0) {
      const headerText = slice.subarray(0, headerEnd).toString('ascii');
      const lenMatch = headerText.match(/content-length\s*:\s*(\d+)/i);
      if (lenMatch) {
        const contentLength = Number.parseInt(lenMatch[1], 10);
        const bodyStart = headerEnd + sepLen;
        if (slice.length < bodyStart + contentLength) {
          break;
        }
        const bodyText = slice.subarray(bodyStart, bodyStart + contentLength).toString('utf8');
        messages.push(JSON.parse(bodyText));
        offset += bodyStart + contentLength;
        continue;
      }
    }

    // Fallback: newline-delimited JSON (when server sends bare JSON lines).
    const firstNonWs = slice.toString('utf8').search(/\S/);
    if (firstNonWs < 0) {
      offset = buffer.length;
      break;
    }
    if (slice.toString('utf8', firstNonWs, firstNonWs + 1) === '{') {
      const nlIdx = slice.indexOf('\n', firstNonWs);
      if (nlIdx < 0) {
        break;
      }
      const line = slice.subarray(firstNonWs, nlIdx).toString('utf8').trim();
      messages.push(JSON.parse(line));
      offset += nlIdx + 1;
      continue;
    }

    // Incomplete Content-Length header; wait for more bytes.
    break;
  }

  return {
    messages,
    remaining: offset > 0 ? buffer.subarray(offset) : buffer,
  };
}

export interface McpRequestOptions {
  pipePath?: string;
  timeoutMs?: number;
  retries?: number;
  retryDelayMs?: number;
}

export class McpConnectionError extends Error {
  public readonly code?: string;
  constructor(message: string, code?: string) {
    super(message);
    this.name = 'McpConnectionError';
    this.code = code;
  }
}

function isBusyError(err: NodeJS.ErrnoException): boolean {
  return err.code === 'EBUSY' || err.code === 'EAGAIN' || /PIPE_BUSY|busy/i.test(err.message);
}

function delay(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function sendOnce(
  pipePath: string,
  payload: unknown,
  timeoutMs: number
): Promise<Record<string, unknown>> {
  return new Promise((resolve, reject) => {
    let settled = false;
    let buffer: Buffer = Buffer.alloc(0);

    const finish = (err?: Error, value?: Record<string, unknown>): void => {
      if (settled) {
        return;
      }
      settled = true;
      clearTimeout(timer);
      socket.removeAllListeners();
      socket.destroy();
      if (err) {
        reject(err);
      } else {
        resolve(value as Record<string, unknown>);
      }
    };

    const socket = net.createConnection(pipePath);

    const timer = setTimeout(() => {
      finish(new McpConnectionError(`MCP request timed out after ${timeoutMs}ms`, 'ETIMEDOUT'));
    }, timeoutMs);

    socket.on('connect', () => {
      try {
        socket.write(encodeMcpMessage(payload));
      } catch (err) {
        finish(err instanceof Error ? err : new Error(String(err)));
      }
    });

    socket.on('data', (chunk: Buffer) => {
      try {
        buffer = Buffer.concat([buffer, chunk]);
        const decoded = decodeMcpMessages(buffer);
        buffer = decoded.remaining;
        if (decoded.messages.length > 0) {
          const msg = decoded.messages[0];
          if (msg && typeof msg === 'object') {
            finish(undefined, msg as Record<string, unknown>);
          } else {
            finish(new McpConnectionError('MCP returned a non-object JSON-RPC message'));
          }
        }
      } catch (err) {
        finish(err instanceof Error ? err : new Error(String(err)));
      }
    });

    socket.on('error', (err: NodeJS.ErrnoException) => {
      finish(new McpConnectionError(err.message, err.code));
    });

    socket.on('end', () => {
      if (!settled) {
        finish(new McpConnectionError('MCP pipe closed before sending a response', 'EOF'));
      }
    });
  });
}

let nextRpcId = 1;

/**
 * Connect on demand, send one JSON-RPC request with Content-Length framing,
 * read one response, and close immediately so the single-instance pipe stays
 * available to other attached clients.
 */
export async function sendMcpRequest(
  method: string,
  params?: Record<string, unknown>,
  options: McpRequestOptions = {}
): Promise<Record<string, unknown>> {
  const pipePath = options.pipePath?.trim() || defaultMcpPipePath();
  const timeoutMs = options.timeoutMs ?? 5000;
  const retries = options.retries ?? 3;
  const retryDelayMs = options.retryDelayMs ?? 120;

  const id = nextRpcId++;
  const payload: Record<string, unknown> = {
    jsonrpc: '2.0',
    id,
    method,
  };
  if (params !== undefined) {
    payload.params = params;
  }

  let lastErr: unknown;
  for (let attempt = 0; attempt <= retries; attempt++) {
    try {
      return await sendOnce(pipePath, payload, timeoutMs);
    } catch (err) {
      lastErr = err;
      const busy = err instanceof McpConnectionError && isBusyError(err as NodeJS.ErrnoException);
      if (!busy || attempt === retries) {
        break;
      }
      await delay(retryDelayMs);
    }
  }

  throw lastErr instanceof Error ? lastErr : new Error(String(lastErr));
}

export async function pingMcp(options: McpRequestOptions = {}): Promise<boolean> {
  try {
    const response = await sendMcpRequest('ping', undefined, {
      ...options,
      timeoutMs: options.timeoutMs ?? 800,
      retries: options.retries ?? 0,
    });
    return !response.error;
  } catch {
    return false;
  }
}

export function normalizePipePath(value: string): string {
  return value.replace(/\\/g, '/');
}

export async function callMcpScriptsReload(
  args: {
    build: boolean;
    projectRoot?: string;
    dllPath?: string;
  },
  options: McpRequestOptions = {}
): Promise<Record<string, unknown>> {
  const toolArgs: Record<string, unknown> = {
    build: args.build,
  };
  if (args.projectRoot) {
    toolArgs.project_root = args.projectRoot.replace(/\\/g, '/');
  }
  if (args.dllPath) {
    toolArgs.dll_path = args.dllPath.replace(/\\/g, '/');
  }
  return sendMcpRequest(
    'tools/call',
    {
      name: 'scripts.reload',
      arguments: toolArgs,
    },
    {
      ...options,
      timeoutMs: options.timeoutMs ?? 60000,
    }
  );
}
