import * as fs from 'fs';
import * as path from 'path';
import type {
  BlunderProject,
  EngineBuildCandidate,
  EngineDiscoverySettings,
  EngineInstallation,
} from './types';

function exeName(base: string): string {
  return process.platform === 'win32' ? `${base}.exe` : base;
}

function isDir(p: string): boolean {
  try {
    return fs.existsSync(p) && fs.statSync(p).isDirectory();
  } catch {
    return false;
  }
}

function isFile(p: string): boolean {
  try {
    return fs.existsSync(p) && fs.statSync(p).isFile();
  } catch {
    return false;
  }
}

function listSubdirs(dir: string): string[] {
  try {
    if (!isDir(dir)) {
      return [];
    }
    return fs
      .readdirSync(dir, { withFileTypes: true })
      .filter((e) => e.isDirectory())
      .map((e) => path.join(dir, e.name));
  } catch {
    return [];
  }
}

export function normalizeTrailingSlash(dirPath: string): string {
  const normalized = dirPath.replace(/\\/g, '/');
  return normalized.endsWith('/') ? normalized : `${normalized}/`;
}

export function inferEngineRootFromBinDir(binDir: string): string {
  let current = path.resolve(binDir);
  for (let i = 0; i < 6; i++) {
    if (
      isDir(path.join(current, 'engine', 'managed', 'Blunder.Api')) ||
      isFile(path.join(current, 'CMakePresets.json'))
    ) {
      return current;
    }
    const parent = path.dirname(current);
    if (parent === current) {
      break;
    }
    current = parent;
  }
  return path.resolve(binDir);
}

export function resolveAnalyzerDll(binDir: string, engineRoot: string): string | undefined {
  const candidates = [
    path.join(binDir, 'Blunder.Analyzers.dll'),
    path.join(
      engineRoot,
      'engine',
      'managed',
      'Blunder.Analyzers',
      'bin',
      'Debug',
      'netstandard2.0',
      'Blunder.Analyzers.dll'
    ),
    path.join(
      engineRoot,
      'engine',
      'managed',
      'Blunder.Analyzers',
      'bin',
      'Release',
      'netstandard2.0',
      'Blunder.Analyzers.dll'
    ),
  ];
  for (const candidate of candidates) {
    if (isFile(candidate)) {
      return path.resolve(candidate);
    }
  }
  return undefined;
}

export function inspectBinDir(
  binDir: string,
  engineRoot?: string,
  labelOverride?: string
): EngineBuildCandidate | undefined {
  if (!isDir(binDir)) {
    return undefined;
  }
  const resolvedBin = path.resolve(binDir);
  const editorCandidate = path.join(resolvedBin, exeName('engine_editor'));
  const playerCandidate = path.join(resolvedBin, exeName('engine_player'));
  const apiCandidate = path.join(resolvedBin, 'Blunder.Api.dll');

  const hasEditor = isFile(editorCandidate);
  const hasPlayer = isFile(playerCandidate);
  const hasApiDll = isFile(apiCandidate);

  if (!hasEditor && !hasPlayer && !hasApiDll) {
    return undefined;
  }

  const root = engineRoot ? path.resolve(engineRoot) : inferEngineRootFromBinDir(resolvedBin);
  const analyzerDll = resolveAnalyzerDll(resolvedBin, root);
  const relLabel = path.relative(root, resolvedBin).replace(/\\/g, '/');
  const label =
    labelOverride ||
    (relLabel && !relLabel.startsWith('..') ? relLabel : resolvedBin.replace(/\\/g, '/'));

  return {
    label,
    engineRoot: root,
    binDir: resolvedBin,
    editorExecutable: hasEditor ? editorCandidate : undefined,
    playerExecutable: hasPlayer ? playerCandidate : undefined,
    apiDll: hasApiDll ? apiCandidate : undefined,
    analyzerDll,
    hasEditor,
    hasPlayer,
    hasApiDll,
  };
}

const KNOWN_BUILD_PRESETS = [
  'build/ninja-debug',
  'build/ninja-release',
  'build/vs2026-debug',
  'build/vs2026-release',
  'build',
];

const KNOWN_CONFIGS = ['Debug', 'RelWithDebInfo', 'Release', 'MinSizeRel'];

export function enumerateEngineBuilds(engineRoot: string): EngineBuildCandidate[] {
  if (!engineRoot || !isDir(engineRoot)) {
    return [];
  }
  const resolvedRoot = path.resolve(engineRoot);
  const seen = new Set<string>();
  const results: EngineBuildCandidate[] = [];

  const pushCandidate = (candidateDir: string): void => {
    const candidate = inspectBinDir(candidateDir, resolvedRoot);
    if (!candidate) {
      return;
    }
    const key = candidate.binDir.toLowerCase();
    if (seen.has(key)) {
      return;
    }
    seen.add(key);
    results.push(candidate);
  };

  // Direct bin dir if user pointed directly at bin/<Config>.
  pushCandidate(resolvedRoot);
  pushCandidate(path.join(resolvedRoot, 'bin'));

  // Standard presets and configs.
  for (const preset of KNOWN_BUILD_PRESETS) {
    const presetDir = path.join(resolvedRoot, preset);
    pushCandidate(presetDir);
    const binDir = path.join(presetDir, 'bin');
    pushCandidate(binDir);
    for (const cfg of KNOWN_CONFIGS) {
      pushCandidate(path.join(binDir, cfg));
    }
  }

  // Any extra build/<preset>/bin/<cfg> directories.
  for (const sub of listSubdirs(path.join(resolvedRoot, 'build'))) {
    const binDir = path.join(sub, 'bin');
    pushCandidate(binDir);
    for (const cfgDir of listSubdirs(binDir)) {
      pushCandidate(cfgDir);
    }
  }

  // Prefer builds that have both Blunder.Api.dll and engine_editor, then ninja-debug.
  results.sort((a, b) => {
    const score = (c: EngineBuildCandidate): number => {
      let s = 0;
      if (c.hasEditor) s += 4;
      if (c.hasPlayer) s += 2;
      if (c.hasApiDll) s += 4;
      const lower = c.binDir.toLowerCase();
      if (lower.includes('ninja-debug')) s += 2;
      if (lower.includes('debug')) s += 1;
      return s;
    };
    const diff = score(b) - score(a);
    return diff !== 0 ? diff : a.label.localeCompare(b.label);
  });

  return results;
}

function resolveHintPathCandidate(
  csprojDir: string,
  rawValue: string
): { engineRoot?: string; binDir?: string } | undefined {
  const expanded = rawValue
    .trim()
    .replace(/\$\(BlunderEngineDir\)/gi, '')
    .replace(/\\/g, '/');
  if (!expanded || expanded.includes('$(')) {
    return undefined;
  }

  const resolved = path.isAbsolute(expanded)
    ? path.resolve(expanded)
    : path.resolve(csprojDir, expanded);

  if (resolved.toLowerCase().endsWith('.dll')) {
    const binDir = path.dirname(resolved);
    if (isDir(binDir)) {
      return { engineRoot: inferEngineRootFromBinDir(binDir), binDir };
    }
    return undefined;
  }

  if (resolved.toLowerCase().endsWith('blunder.api.csproj')) {
    const root = inferEngineRootFromBinDir(path.dirname(resolved));
    return { engineRoot: root };
  }

  if (isDir(resolved)) {
    return { engineRoot: inferEngineRootFromBinDir(resolved), binDir: resolved };
  }
  return undefined;
}

export function inferEngineFromCsproj(
  csprojPath: string
): { engineRoot: string; binDir?: string; detail: string } | undefined {
  if (!csprojPath || !isFile(csprojPath)) {
    return undefined;
  }
  let content: string;
  try {
    content = fs.readFileSync(csprojPath, 'utf8');
  } catch {
    return undefined;
  }
  const csprojDir = path.dirname(csprojPath);

  // 1) Explicit <BlunderEngineDir> property value in .csproj
  const dirMatch = content.match(/<BlunderEngineDir[^>]*>([^<]+)<\/BlunderEngineDir>/i);
  if (dirMatch) {
    const candidate = resolveHintPathCandidate(csprojDir, dirMatch[1]);
    if (candidate?.engineRoot) {
      return {
        engineRoot: candidate.engineRoot,
        binDir: candidate.binDir,
        detail: `<BlunderEngineDir> in ${path.basename(csprojPath)}`,
      };
    }
  }

  // 2) <Reference Include="Blunder.Api"><HintPath>...</HintPath></Reference>
  const hintMatch = content.match(
    /<Reference[^>]*Include\s*=\s*["']Blunder\.Api["'][^>]*>[\s\S]*?<HintPath>\s*([^<]+?)\s*<\/HintPath>/i
  );
  if (hintMatch) {
    const candidate = resolveHintPathCandidate(csprojDir, hintMatch[1]);
    if (candidate?.engineRoot) {
      return {
        engineRoot: candidate.engineRoot,
        binDir: candidate.binDir,
        detail: `Blunder.Api HintPath in ${path.basename(csprojPath)}`,
      };
    }
  }

  // 3) <ProjectReference Include="...Blunder.Api.csproj" />
  const projRefMatch = content.match(
    /<ProjectReference[^>]*Include\s*=\s*["']([^"']*Blunder\.Api\.csproj)["']/i
  );
  if (projRefMatch) {
    const candidate = resolveHintPathCandidate(csprojDir, projRefMatch[1]);
    if (candidate?.engineRoot) {
      return {
        engineRoot: candidate.engineRoot,
        binDir: candidate.binDir,
        detail: `Blunder.Api ProjectReference in ${path.basename(csprojPath)}`,
      };
    }
  }

  return undefined;
}

function candidateToInstallation(
  candidate: EngineBuildCandidate,
  source: EngineInstallation['source'],
  detail: string
): EngineInstallation {
  return {
    engineRoot: candidate.engineRoot,
    binDir: candidate.binDir,
    editorExecutable: candidate.editorExecutable,
    playerExecutable: candidate.playerExecutable,
    apiDll: candidate.apiDll,
    analyzerDll: candidate.analyzerDll,
    source,
    detail,
  };
}

function resolveFromSettings(
  settings: EngineDiscoverySettings
): EngineInstallation | undefined {
  const engineRoot = settings.engineRoot?.trim();
  const buildDir = settings.buildDir?.trim();
  if (!engineRoot && !buildDir) {
    return undefined;
  }

  if (buildDir) {
    const candidatePath =
      path.isAbsolute(buildDir) || !engineRoot
        ? path.resolve(buildDir)
        : path.resolve(engineRoot, buildDir);
    const direct = inspectBinDir(candidatePath, engineRoot || undefined);
    if (direct) {
      return candidateToInstallation(direct, 'settings', 'blunder.buildDir');
    }
    const builds = enumerateEngineBuilds(candidatePath);
    if (builds.length > 0) {
      return candidateToInstallation(builds[0], 'settings', 'blunder.buildDir');
    }
  }

  if (engineRoot && isDir(engineRoot)) {
    const builds = enumerateEngineBuilds(engineRoot);
    if (builds.length > 0) {
      return candidateToInstallation(builds[0], 'settings', 'blunder.engineRoot');
    }
    return {
      engineRoot: path.resolve(engineRoot),
      binDir: path.resolve(engineRoot),
      source: 'settings',
      detail: 'blunder.engineRoot (no built bin dir found yet)',
    };
  }

  return undefined;
}

export function discoverEngine(
  project: BlunderProject | undefined,
  settings: EngineDiscoverySettings = {}
): EngineInstallation | undefined {
  // Priority 1: explicit VS Code settings (blunder.engineRoot / blunder.buildDir)
  const fromSettings = resolveFromSettings(settings);
  if (fromSettings) {
    return fromSettings;
  }

  // Priority 2: .csproj Blunder.Api HintPath / ProjectReference / BlunderEngineDir
  if (project?.scriptsCsproj) {
    const fromCsproj = inferEngineFromCsproj(project.scriptsCsproj);
    if (fromCsproj) {
      if (fromCsproj.binDir) {
        const direct = inspectBinDir(fromCsproj.binDir, fromCsproj.engineRoot);
        if (direct) {
          return candidateToInstallation(direct, 'csproj', fromCsproj.detail);
        }
      }
      const builds = enumerateEngineBuilds(fromCsproj.engineRoot);
      if (builds.length > 0) {
        return candidateToInstallation(builds[0], 'csproj', fromCsproj.detail);
      }
      return {
        engineRoot: fromCsproj.engineRoot,
        binDir: fromCsproj.binDir || fromCsproj.engineRoot,
        source: 'csproj',
        detail: fromCsproj.detail,
      };
    }
  }

  // Priority 3: BLUNDER_ENGINE_ROOT environment variable
  const env = settings.env ?? process.env;
  const envRoot = env.BLUNDER_ENGINE_ROOT?.trim();
  if (envRoot && isDir(envRoot)) {
    const builds = enumerateEngineBuilds(envRoot);
    if (builds.length > 0) {
      return candidateToInstallation(builds[0], 'env', 'BLUNDER_ENGINE_ROOT');
    }
    return {
      engineRoot: path.resolve(envRoot),
      binDir: path.resolve(envRoot),
      source: 'env',
      detail: 'BLUNDER_ENGINE_ROOT (no built bin dir found yet)',
    };
  }

  return undefined;
}
