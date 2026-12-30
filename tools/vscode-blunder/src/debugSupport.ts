import { execFile, spawn } from 'child_process';
import type { BlunderProject, EngineInstallation, RunningProcessInfo } from './types';

export function buildPlayerLaunchArgs(
  projectRoot: string,
  sceneAssetPath: string
): string[] {
  return [
    '--project-root',
    projectRoot,
    '--scene',
    sceneAssetPath.replace(/\\/g, '/'),
  ];
}

export function selectPlayScene(
  project: BlunderProject,
  configuredScene?: string
): string | undefined {
  const trimmed = configuredScene?.trim();
  if (trimmed) {
    return trimmed.replace(/\\/g, '/');
  }
  return project.scenes[0];
}

export function isBlunderProcessName(name: string): boolean {
  const lower = name.toLowerCase();
  return (
    lower === 'engine_editor' ||
    lower === 'engine_editor.exe' ||
    lower === 'engine_player' ||
    lower === 'engine_player.exe'
  );
}

/**
 * Parse PowerShell Get-CimInstance JSON output (Windows) into RunningProcessInfo[].
 */
export function parseWindowsProcessJson(raw: string): RunningProcessInfo[] {
  const trimmed = raw.trim();
  if (!trimmed) {
    return [];
  }
  try {
    const parsed = JSON.parse(trimmed) as unknown;
    const rows = Array.isArray(parsed) ? parsed : [parsed];
    const results: RunningProcessInfo[] = [];
    for (const row of rows) {
      if (!row || typeof row !== 'object') {
        continue;
      }
      const r = row as Record<string, unknown>;
      const pid = typeof r.ProcessId === 'number' ? r.ProcessId : Number(r.ProcessId);
      const name = typeof r.Name === 'string' ? r.Name : '';
      if (Number.isFinite(pid) && pid > 0 && name && isBlunderProcessName(name)) {
        results.push({
          pid,
          name,
          commandLine: typeof r.CommandLine === 'string' ? r.CommandLine : undefined,
        });
      }
    }
    return results.sort((a, b) => a.name.localeCompare(b.name) || a.pid - b.pid);
  } catch {
    return [];
  }
}

/**
 * Parse `ps -eo pid=,comm=,args=` output (Linux/macOS) into RunningProcessInfo[].
 */
export function parsePosixProcessList(raw: string): RunningProcessInfo[] {
  const results: RunningProcessInfo[] = [];
  for (const line of raw.split(/\r?\n/)) {
    const match = line.match(/^\s*(\d+)\s+(\S+)\s*(.*)$/);
    if (!match) {
      continue;
    }
    const pid = Number.parseInt(match[1], 10);
    const comm = match[2];
    const args = match[3]?.trim() || undefined;
    if (Number.isFinite(pid) && pid > 0 && isBlunderProcessName(comm)) {
      results.push({ pid, name: comm, commandLine: args });
    }
  }
  return results.sort((a, b) => a.name.localeCompare(b.name) || a.pid - b.pid);
}

export function listRunningBlunderProcesses(): Promise<RunningProcessInfo[]> {
  return new Promise((resolve) => {
    if (process.platform === 'win32') {
      const cmd =
        'Get-CimInstance Win32_Process | Where-Object { $_.Name -in @("engine_editor.exe","engine_player.exe") } | Select-Object ProcessId,Name,CommandLine | ConvertTo-Json -Compress';
      execFile(
        'powershell.exe',
        ['-NoProfile', '-Command', cmd],
        { maxBuffer: 4 * 1024 * 1024 },
        (err, stdout) => {
          resolve(err ? [] : parseWindowsProcessJson(String(stdout ?? '')));
        }
      );
      return;
    }
    execFile('ps', ['-eo', 'pid=,comm=,args='], { maxBuffer: 4 * 1024 * 1024 }, (err, stdout) => {
      resolve(err ? [] : parsePosixProcessList(String(stdout ?? '')));
    });
  });
}

export function launchPlayerProcess(
  project: BlunderProject,
  engine: EngineInstallation,
  sceneAssetPath: string
): number {
  if (!engine.playerExecutable) {
    throw new Error(`engine_player executable not found in ${engine.binDir}.`);
  }
  const args = buildPlayerLaunchArgs(project.root, sceneAssetPath);
  const child = spawn(engine.playerExecutable, args, {
    cwd: project.root,
    detached: true,
    stdio: 'ignore',
  });
  child.unref();
  if (!child.pid) {
    throw new Error('Failed to obtain PID for launched engine_player process.');
  }
  return child.pid;
}
