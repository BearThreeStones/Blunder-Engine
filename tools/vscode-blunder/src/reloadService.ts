import { execFile } from 'child_process';
import * as path from 'path';
import { callMcpScriptsReload, type McpRequestOptions } from './mcpClient';
import type {
  BlunderProject,
  EngineInstallation,
  MachineResultJson,
  ReloadResult,
  SourceLocation,
} from './types';

export interface CliExecResult {
  exitCode: number;
  stdout: string;
  stderr: string;
}

export interface ReloadDependencies {
  callMcp?: (
    args: { build: boolean; projectRoot?: string; dllPath?: string },
    options?: McpRequestOptions
  ) => Promise<Record<string, unknown>>;
  runCli?: (executable: string, args: string[], cwd: string) => Promise<CliExecResult>;
}

/**
 * Parse MSBuild / C# compiler diagnostic lines like:
 *   E:\proj\Scripts\Player.cs(12,5): error CS1002: ; expected [E:\proj\Scripts\Game.csproj]
 *   /tmp/proj/Scripts/Player.cs(4,1): warning CS0168: unused var
 */
export function parseSourceLocations(text: string, baseDir?: string): SourceLocation[] {
  const results: SourceLocation[] = [];
  const regex =
    /^\s*(.+?)\((\d+)(?:,(\d+))?\)\s*:\s*(error|warning|info)\s+([A-Z]+\d+)\s*:\s*(.+?)(?:\s+\[[^\]]+\])?\s*$/gim;

  let match: RegExpExecArray | null;
  while ((match = regex.exec(text)) !== null) {
    const rawFile = match[1].trim();
    const resolvedFile =
      baseDir && !path.isAbsolute(rawFile) ? path.resolve(baseDir, rawFile) : rawFile;
    const severityLower = match[4].toLowerCase();
    const severity: SourceLocation['severity'] =
      severityLower === 'error'
        ? 'error'
        : severityLower === 'warning'
          ? 'warning'
          : 'info';
    results.push({
      file: resolvedFile,
      line: Math.max(1, Number.parseInt(match[2], 10)),
      column: match[3] ? Math.max(1, Number.parseInt(match[3], 10)) : 1,
      severity,
      code: match[5],
      message: match[6].trim(),
    });
  }
  return results;
}

export function extractMachineResultFromMcpResponse(
  response: Record<string, unknown>
): MachineResultJson | undefined {
  if (response.error && typeof response.error === 'object') {
    const errObj = response.error as Record<string, unknown>;
    return {
      ok: false,
      failure_code: 'mcp.rpc_error',
      issues: [
        {
          code: 'mcp.rpc_error',
          severity: 'Error',
          explanation: typeof errObj.message === 'string' ? errObj.message : 'MCP RPC error',
        },
      ],
    };
  }

  const result = response.result;
  if (!result || typeof result !== 'object') {
    return undefined;
  }
  const content = (result as Record<string, unknown>).content;
  if (!Array.isArray(content) || content.length === 0) {
    return undefined;
  }
  const first = content[0];
  if (!first || typeof first !== 'object') {
    return undefined;
  }
  const text = (first as Record<string, unknown>).text;
  if (typeof text !== 'string') {
    return undefined;
  }
  try {
    return JSON.parse(text) as MachineResultJson;
  } catch {
    return undefined;
  }
}

export function parseMachineResultFromStdout(stdout: string): MachineResultJson | undefined {
  const lines = stdout
    .split(/\r?\n/)
    .map((l) => l.trim())
    .filter((l) => l.length > 0);
  for (let i = lines.length - 1; i >= 0; i--) {
    const line = lines[i];
    if (!line.startsWith('{')) {
      continue;
    }
    try {
      const parsed = JSON.parse(line) as MachineResultJson;
      if (typeof parsed.ok === 'boolean') {
        return parsed;
      }
    } catch {
      continue;
    }
  }
  return undefined;
}

function defaultRunCli(executable: string, args: string[], cwd: string): Promise<CliExecResult> {
  return new Promise((resolve) => {
    execFile(
      executable,
      args,
      { cwd, maxBuffer: 8 * 1024 * 1024 },
      (err, stdout, stderr) => {
        const exitCode =
          err && typeof (err as { code?: unknown }).code === 'number'
            ? ((err as { code: number }).code)
            : err
              ? 1
              : 0;
        resolve({
          exitCode,
          stdout: String(stdout ?? ''),
          stderr: String(stderr ?? ''),
        });
      }
    );
  });
}

function formatMachineResult(
  machine: MachineResultJson,
  transport: 'mcp' | 'cli',
  projectRoot: string
): ReloadResult {
  const warnings: string[] = [];
  const diagnostics: SourceLocation[] = [];

  for (const issue of machine.issues ?? []) {
    const text = issue.explanation || issue.code;
    const parsed = parseSourceLocations(text, projectRoot);
    diagnostics.push(...parsed);
    if (issue.severity === 'Warning' || issue.code === 'scripts.alc_pinned' || issue.code === 'scripts.type_missing') {
      warnings.push(`${issue.code}: ${text}`);
    }
  }

  if (machine.ok) {
    const sr = machine.scripts_reload;
    const target = sr?.target ?? 'unknown';
    const remounted = sr?.remounted_count ?? 0;
    const warningSuffix = warnings.length > 0 ? ` (${warnings.length} warning(s))` : '';
    return {
      ok: true,
      transport,
      message: `Scripts reloaded via ${transport.toUpperCase()} (${target}, remounted ${remounted})${warningSuffix}.`,
      machineResult: machine,
      diagnostics,
      warnings,
    };
  }

  const firstError = (machine.issues ?? []).find((i) => i.severity === 'Error') ?? machine.issues?.[0];
  const detail = firstError?.explanation || machine.failure_code || 'Reload failed';
  return {
    ok: false,
    transport,
    failureCode: machine.failure_code,
    message: `Reload failed (${machine.failure_code || 'unknown'}): ${detail}`,
    machineResult: machine,
    diagnostics,
    warnings,
  };
}

export async function reloadScripts(
  project: BlunderProject,
  engine: EngineInstallation | undefined,
  options: {
    build?: boolean;
    dllPath?: string;
    mcpOptions?: McpRequestOptions;
  } = {},
  deps: ReloadDependencies = {}
): Promise<ReloadResult> {
  const build = options.build ?? true;
  const callMcp = deps.callMcp ?? callMcpScriptsReload;
  const runCli = deps.runCli ?? defaultRunCli;

  // 1) Try live MCP pipe first (connect-on-demand, close immediately).
  let mcpFailureReason = '';
  try {
    const response = await callMcp(
      {
        build,
        projectRoot: project.root,
        dllPath: options.dllPath,
      },
      options.mcpOptions
    );
    const machine = extractMachineResultFromMcpResponse(response);
    if (machine) {
      return formatMachineResult(machine, 'mcp', project.root);
    }
    mcpFailureReason = 'Malformed MCP scripts.reload response';
  } catch (err) {
    mcpFailureReason = err instanceof Error ? err.message : String(err);
  }

  // 2) Fall back to CLI: engine_editor --project-root <project> scripts.reload [--build|--no-build]
  if (!engine?.editorExecutable) {
    return {
      ok: false,
      transport: 'none',
      failureCode: 'scripts.editor_unavailable',
      message: `Live editor MCP unavailable (${mcpFailureReason}) and no engine_editor executable found for CLI fallback.`,
      diagnostics: [],
      warnings: [],
    };
  }

  const cliArgs = [
    '--project-root',
    project.root,
    'scripts.reload',
    build ? '--build' : '--no-build',
  ];
  if (options.dllPath) {
    cliArgs.push('--dll', options.dllPath);
  }

  const cliRes = await runCli(engine.editorExecutable, cliArgs, project.root);
  const parsed = parseMachineResultFromStdout(cliRes.stdout);
  if (parsed) {
    return formatMachineResult(parsed, 'cli', project.root);
  }

  const combined = `${cliRes.stdout}\n${cliRes.stderr}`;
  return {
    ok: false,
    transport: 'cli',
    failureCode: 'scripts.cli_failed',
    message: `CLI reload exited with code ${cliRes.exitCode}: ${combined.trim() || mcpFailureReason}`,
    diagnostics: parseSourceLocations(combined, project.root),
    warnings: [],
  };
}
