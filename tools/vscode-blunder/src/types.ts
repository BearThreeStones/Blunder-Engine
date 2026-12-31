export interface BlunderProject {
  root: string;
  name: string;
  projectFile?: string;
  hasDotBlunder: boolean;
  scriptsDir?: string;
  scriptsCsproj?: string;
  scriptsTestsCsproj?: string;
  rootNamespace: string;
  scenes: string[];
  detectionReasons: string[];
}

export type EngineDiscoverySource =
  | 'settings'
  | 'csproj'
  | 'env'
  | 'manual';

export interface EngineBuildCandidate {
  label: string;
  engineRoot: string;
  binDir: string;
  editorExecutable?: string;
  playerExecutable?: string;
  apiDll?: string;
  analyzerDll?: string;
  hasEditor: boolean;
  hasPlayer: boolean;
  hasApiDll: boolean;
}

export interface EngineInstallation {
  engineRoot: string;
  binDir: string;
  editorExecutable?: string;
  playerExecutable?: string;
  apiDll?: string;
  analyzerDll?: string;
  source: EngineDiscoverySource;
  detail: string;
}

export interface EngineDiscoverySettings {
  engineRoot?: string;
  buildDir?: string;
  env?: NodeJS.ProcessEnv;
}

export interface ReloadIssue {
  code: string;
  severity: 'Log' | 'Warning' | 'Error' | string;
  address?: string;
  explanation?: string;
}

export interface ScriptsReloadPayload {
  built?: boolean;
  catalog_refreshed?: boolean;
  dll_path?: string;
  target?: 'in_process' | 'play_ipc' | 'catalog_only' | string;
  runtime_reloaded?: boolean;
  old_alc_unloaded?: boolean;
  remounted_count?: number;
  skipped_count?: number;
  skipped_types?: string[];
}

export interface MachineResultJson {
  ok: boolean;
  failure_code?: string;
  exit_code?: number;
  issues?: ReloadIssue[];
  names?: string[];
  scripts_reload?: ScriptsReloadPayload;
  width?: number;
  height?: number;
}

export interface SourceLocation {
  file: string;
  line: number;
  column: number;
  severity: 'error' | 'warning' | 'info';
  code?: string;
  message: string;
}

export interface ReloadResult {
  ok: boolean;
  transport: 'mcp' | 'cli' | 'none';
  failureCode?: string;
  message: string;
  machineResult?: MachineResultJson;
  diagnostics: SourceLocation[];
  warnings: string[];
}

export interface RunningProcessInfo {
  pid: number;
  name: string;
  commandLine?: string;
}
