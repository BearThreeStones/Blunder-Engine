import * as fs from 'fs';
import * as path from 'path';
import { normalizeTrailingSlash } from './engineDiscovery';
import type { BlunderProject, EngineInstallation } from './types';

export const BLUNDER_PROPS_LABEL = 'BlunderVSCodeSync';
export const BLUNDER_ANALYZERS_LABEL = 'BlunderVSCodeSyncAnalyzers';
export const BLUNDER_ADDITIONAL_FILES_LABEL = 'BlunderVSCodeSyncAdditionalFiles';
export const RECOMMENDED_CSHARP_EXTENSIONS = [
  'ms-dotnettools.csharp',
  'ms-dotnettools.csdevkit',
];

export const TASK_LABELS = {
  build: 'Blunder: Build Scripts',
  test: 'Blunder: Test Scripts',
  reloadCli: 'Blunder: Reload Scripts (CLI)',
} as const;

export const LAUNCH_NAMES = {
  launchAndAttach: 'Blunder: Launch Player & Attach',
  attachRunning: 'Blunder: Attach to Running Editor/Player',
} as const;

/**
 * Strip single-line comments, block comments, and trailing commas so JSONC
 * files (.vscode/tasks.json, launch.json, extensions.json) parse safely.
 */
export function parseJsonc<T>(raw: string): T {
  let out = '';
  let inString = false;
  let escaped = false;
  let i = 0;
  while (i < raw.length) {
    const ch = raw[i];
    const next = i + 1 < raw.length ? raw[i + 1] : '';
    if (inString) {
      out += ch;
      if (escaped) {
        escaped = false;
      } else if (ch === '\\') {
        escaped = true;
      } else if (ch === '"') {
        inString = false;
      }
      i++;
      continue;
    }
    if (ch === '"') {
      inString = true;
      out += ch;
      i++;
      continue;
    }
    if (ch === '/' && next === '/') {
      while (i < raw.length && raw[i] !== '\n') {
        i++;
      }
      continue;
    }
    if (ch === '/' && next === '*') {
      i += 2;
      while (i + 1 < raw.length && !(raw[i] === '*' && raw[i + 1] === '/')) {
        i++;
      }
      i += 2;
      continue;
    }
    out += ch;
    i++;
  }
  const withoutTrailingCommas = out.replace(/,\s*([}\]])/g, '$1');
  return JSON.parse(withoutTrailingCommas) as T;
}

function escapeXml(value: string): string {
  return value
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

export interface DirectoryBuildPropsOptions {
  analyzerDll?: string;
  analyzersEnabled?: boolean;
}

export function mergeDirectoryBuildProps(
  existingContent: string | undefined,
  binDir: string,
  options: DirectoryBuildPropsOptions = {}
): string {
  const normalizedBinDir = normalizeTrailingSlash(binDir);
  const dirValue = escapeXml(normalizedBinDir);

  let analyzerPropValue = '$(BlunderEngineDir)Blunder.Analyzers.dll';
  if (options.analyzerDll) {
    const normalizedAnalyzer = options.analyzerDll.replace(/\\/g, '/');
    const stagedPath = `${normalizedBinDir}Blunder.Analyzers.dll`;
    if (normalizedAnalyzer.toLowerCase() !== stagedPath.toLowerCase()) {
      analyzerPropValue = escapeXml(normalizedAnalyzer);
    }
  }

  const analyzersEnabled = options.analyzersEnabled !== false;
  const propsLines = [
    `  <PropertyGroup Label="${BLUNDER_PROPS_LABEL}">`,
    `    <BlunderEngineDir Condition="'$(BlunderEngineDir)' == ''">${dirValue}</BlunderEngineDir>`,
  ];
  if (analyzersEnabled) {
    propsLines.push(
      `    <BlunderAnalyzerDll Condition="'$(BlunderAnalyzerDll)' == ''">${analyzerPropValue}</BlunderAnalyzerDll>`
    );
  }
  propsLines.push(`  </PropertyGroup>`);
  const propsBlock = propsLines.join('\n');

  const analyzerItemBlock = [
    `  <ItemGroup Label="${BLUNDER_ANALYZERS_LABEL}">`,
    `    <Analyzer Include="$(BlunderAnalyzerDll)" Condition="'$(BlunderAnalyzerDll)' != '' and Exists('$(BlunderAnalyzerDll)')" />`,
    `  </ItemGroup>`,
  ].join('\n');

  const additionalFilesItemBlock = [
    `  <ItemGroup Label="${BLUNDER_ADDITIONAL_FILES_LABEL}">`,
    `    <AdditionalFiles Include="$(MSBuildThisFileDirectory).blunder/asset_registry.yaml" Condition="Exists('$(MSBuildThisFileDirectory).blunder/asset_registry.yaml')" />`,
    `    <AdditionalFiles Include="$(MSBuildThisFileDirectory)Assets/Scenes/**/*.scene.asset" Condition="Exists('$(MSBuildThisFileDirectory)Assets/Scenes')" />`,
    `    <AdditionalFiles Include="$(MSBuildThisFileDirectory)Assets/Audio/world_audio.yaml" Condition="Exists('$(MSBuildThisFileDirectory)Assets/Audio/world_audio.yaml')" />`,
    `  </ItemGroup>`,
  ].join('\n');

  if (!existingContent || existingContent.trim().length === 0) {
    const parts = analyzersEnabled
      ? [propsBlock, analyzerItemBlock, additionalFilesItemBlock]
      : [propsBlock];
    return `<Project>\n${parts.join('\n')}\n</Project>\n`;
  }

  const propsRegex = new RegExp(
    `[ \\t]*<PropertyGroup\\s+Label=["']${BLUNDER_PROPS_LABEL}["'][^>]*>[\\s\\S]*?<\\/PropertyGroup>`,
    'i'
  );
  const analyzersRegex = new RegExp(
    `\\r?\\n?[ \\t]*<ItemGroup\\s+Label=["']${BLUNDER_ANALYZERS_LABEL}["'][^>]*>[\\s\\S]*?<\\/ItemGroup>`,
    'i'
  );
  const additionalFilesRegex = new RegExp(
    `\\r?\\n?[ \\t]*<ItemGroup\\s+Label=["']${BLUNDER_ADDITIONAL_FILES_LABEL}["'][^>]*>[\\s\\S]*?<\\/ItemGroup>`,
    'i'
  );

  let result = existingContent;
  if (propsRegex.test(result)) {
    result = result.replace(propsRegex, propsBlock);
  } else {
    const closingIdx = result.lastIndexOf('</Project>');
    if (closingIdx >= 0) {
      const before = result.slice(0, closingIdx).replace(/\s*$/, '');
      const after = result.slice(closingIdx);
      result = `${before}\n${propsBlock}\n${after}`;
    } else {
      result = `${result.trimEnd()}\n<Project>\n${propsBlock}\n</Project>\n`;
    }
  }

  // Always strip the previous managed ItemGroups cleanly before re-inserting.
  result = result.replace(analyzersRegex, '');
  result = result.replace(additionalFilesRegex, '');

  if (analyzersEnabled) {
    const closingIdx = result.lastIndexOf('</Project>');
    if (closingIdx >= 0) {
      const before = result.slice(0, closingIdx).replace(/\s*$/, '');
      const after = result.slice(closingIdx);
      result = `${before}\n${analyzerItemBlock}\n${additionalFilesItemBlock}\n${after}`;
    } else {
      result = `${result.trimEnd()}\n${analyzerItemBlock}\n${additionalFilesItemBlock}\n`;
    }
  }

  return result;
}

interface TasksJson {
  version: string;
  tasks: Array<Record<string, unknown>>;
  [key: string]: unknown;
}

export function buildBlunderTasks(
  project: BlunderProject,
  engine: EngineInstallation
): Array<Record<string, unknown>> {
  const engineDir = normalizeTrailingSlash(engine.binDir);
  const scriptsCsproj = project.scriptsCsproj
    ? path.relative(project.root, project.scriptsCsproj).replace(/\\/g, '/')
    : 'Scripts';
  const outDir = '.blunder/scripts_bin';

  const tasks: Array<Record<string, unknown>> = [
    {
      label: TASK_LABELS.build,
      type: 'process',
      command: 'dotnet',
      args: [
        'build',
        scriptsCsproj,
        '-c',
        'Debug',
        `-p:BlunderEngineDir=${engineDir}`,
        '-o',
        outDir,
        '--no-incremental',
        '--nologo',
      ],
      group: { kind: 'build', isDefault: true },
      problemMatcher: '$msCompile',
      presentation: { reveal: 'silent', panel: 'shared' },
    },
  ];

  if (project.scriptsTestsCsproj) {
    const testCsproj = path
      .relative(project.root, project.scriptsTestsCsproj)
      .replace(/\\/g, '/');
    tasks.push({
      label: TASK_LABELS.test,
      type: 'process',
      command: 'dotnet',
      args: ['test', testCsproj, '-c', 'Debug', `-p:BlunderEngineDir=${engineDir}`, '--nologo'],
      group: { kind: 'test', isDefault: true },
      problemMatcher: '$msCompile',
      presentation: { reveal: 'always', panel: 'shared' },
    });
  }

  if (engine.editorExecutable) {
    tasks.push({
      label: TASK_LABELS.reloadCli,
      type: 'process',
      command: engine.editorExecutable.replace(/\\/g, '/'),
      args: [
        '--project-root',
        project.root.replace(/\\/g, '/'),
        'scripts.reload',
        '--build',
      ],
      problemMatcher: [],
      presentation: { reveal: 'always', panel: 'shared' },
    });
  }

  return tasks;
}

export function mergeTasksJson(
  existingContent: string | undefined,
  blunderTasks: Array<Record<string, unknown>>
): string {
  const managedLabels = new Set<string>(Object.values(TASK_LABELS));
  let doc: TasksJson = { version: '2.0.0', tasks: [] };
  if (existingContent && existingContent.trim().length > 0) {
    const parsed = parseJsonc<Partial<TasksJson>>(existingContent);
    doc = {
      ...parsed,
      version: typeof parsed.version === 'string' ? parsed.version : '2.0.0',
      tasks: Array.isArray(parsed.tasks) ? parsed.tasks : [],
    };
  }

  const preserved = doc.tasks.filter((task) => {
    const label = typeof task.label === 'string' ? task.label : '';
    return !managedLabels.has(label);
  });

  doc.tasks = [...preserved, ...blunderTasks];
  return `${JSON.stringify(doc, null, 2)}\n`;
}

interface LaunchJson {
  version: string;
  configurations: Array<Record<string, unknown>>;
  [key: string]: unknown;
}

export function buildBlunderLaunchConfigs(): Array<Record<string, unknown>> {
  return [
    {
      name: LAUNCH_NAMES.launchAndAttach,
      type: 'coreclr',
      request: 'attach',
      preLaunchTask: TASK_LABELS.build,
      processId: '${command:blunder.launchPlayerAndGetPid}',
      justMyCode: false,
    },
    {
      name: LAUNCH_NAMES.attachRunning,
      type: 'coreclr',
      request: 'attach',
      processId: '${command:blunder.pickEngineProcess}',
      justMyCode: false,
    },
  ];
}

export function mergeLaunchJson(
  existingContent: string | undefined,
  blunderConfigs: Array<Record<string, unknown>>
): string {
  const managedNames = new Set<string>(Object.values(LAUNCH_NAMES));
  let doc: LaunchJson = { version: '0.2.0', configurations: [] };
  if (existingContent && existingContent.trim().length > 0) {
    const parsed = parseJsonc<Partial<LaunchJson>>(existingContent);
    doc = {
      ...parsed,
      version: typeof parsed.version === 'string' ? parsed.version : '0.2.0',
      configurations: Array.isArray(parsed.configurations) ? parsed.configurations : [],
    };
  }

  const preserved = doc.configurations.filter((cfg) => {
    const name = typeof cfg.name === 'string' ? cfg.name : '';
    return !managedNames.has(name);
  });

  doc.configurations = [...preserved, ...blunderConfigs];
  return `${JSON.stringify(doc, null, 2)}\n`;
}

interface ExtensionsJson {
  recommendations: string[];
  [key: string]: unknown;
}

export function mergeExtensionsJson(existingContent: string | undefined): string {
  let doc: ExtensionsJson = { recommendations: [] };
  if (existingContent && existingContent.trim().length > 0) {
    const parsed = parseJsonc<Partial<ExtensionsJson>>(existingContent);
    doc = {
      ...parsed,
      recommendations: Array.isArray(parsed.recommendations)
        ? parsed.recommendations.filter((x): x is string => typeof x === 'string')
        : [],
    };
  }
  const seen = new Set(doc.recommendations.map((x) => x.toLowerCase()));
  for (const extId of RECOMMENDED_CSHARP_EXTENSIONS) {
    if (!seen.has(extId.toLowerCase())) {
      doc.recommendations.push(extId);
      seen.add(extId.toLowerCase());
    }
  }
  return `${JSON.stringify(doc, null, 2)}\n`;
}

function readOptional(filePath: string): string | undefined {
  return fs.existsSync(filePath) ? fs.readFileSync(filePath, 'utf8') : undefined;
}

export interface SyncWorkspaceOptions {
  analyzersEnabled?: boolean;
}

export interface SyncWorkspaceResult {
  updatedFiles: string[];
}

export function syncWorkspaceFiles(
  project: BlunderProject,
  engine: EngineInstallation,
  options: SyncWorkspaceOptions = {}
): SyncWorkspaceResult {
  const updatedFiles: string[] = [];
  const vscodeDir = path.join(project.root, '.vscode');
  fs.mkdirSync(vscodeDir, { recursive: true });

  const writeIfChanged = (filePath: string, content: string): void => {
    const prev = readOptional(filePath);
    if (prev !== content) {
      fs.writeFileSync(filePath, content, 'utf8');
      updatedFiles.push(filePath);
    }
  };

  const propsPath = path.join(project.root, 'Directory.Build.props');
  writeIfChanged(
    propsPath,
    mergeDirectoryBuildProps(readOptional(propsPath), engine.binDir, {
      analyzerDll: engine.analyzerDll,
      analyzersEnabled: options.analyzersEnabled,
    })
  );

  const tasksPath = path.join(vscodeDir, 'tasks.json');
  writeIfChanged(
    tasksPath,
    mergeTasksJson(readOptional(tasksPath), buildBlunderTasks(project, engine))
  );

  const launchPath = path.join(vscodeDir, 'launch.json');
  writeIfChanged(
    launchPath,
    mergeLaunchJson(readOptional(launchPath), buildBlunderLaunchConfigs())
  );

  const extensionsPath = path.join(vscodeDir, 'extensions.json');
  writeIfChanged(extensionsPath, mergeExtensionsJson(readOptional(extensionsPath)));

  return { updatedFiles };
}
