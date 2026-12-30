import * as fs from 'fs';
import * as path from 'path';
import type { BlunderProject } from './types';

function readTextIfExists(filePath: string): string | undefined {
  try {
    if (fs.existsSync(filePath) && fs.statSync(filePath).isFile()) {
      return fs.readFileSync(filePath, 'utf8');
    }
  } catch {
    return undefined;
  }
  return undefined;
}

function listDirSafe(dirPath: string): fs.Dirent[] {
  try {
    if (!fs.existsSync(dirPath)) {
      return [];
    }
    return fs.readdirSync(dirPath, { withFileTypes: true });
  } catch {
    return [];
  }
}

export function extractProjectNameFromYaml(content: string): string | undefined {
  const match = content.match(/^\s*name\s*:\s*["']?([^"'\r\n#]+?)["']?\s*(?:#.*)?$/m);
  return match ? match[1].trim() : undefined;
}

export function csprojReferencesBlunderApi(content: string): boolean {
  return (
    /Include\s*=\s*["']Blunder\.Api["']/i.test(content) ||
    /Blunder\.Api\.csproj/i.test(content) ||
    /Blunder\.Api\.dll/i.test(content)
  );
}

export function extractRootNamespaceFromCsproj(content: string): string | undefined {
  const match = content.match(/<RootNamespace>\s*([^<\s]+)\s*<\/RootNamespace>/i);
  return match ? match[1].trim() : undefined;
}

export function sanitizeNamespace(name: string): string {
  const cleaned = name
    .split(/[^A-Za-z0-9_]+/)
    .filter((part) => part.length > 0)
    .map((part) => (/^[0-9]/.test(part) ? `_${part}` : part));
  return cleaned.length > 0 ? cleaned.join('.') : 'GameScripts';
}

function findCsprojFiles(dirPath: string): string[] {
  return listDirSafe(dirPath)
    .filter((entry) => entry.isFile() && entry.name.toLowerCase().endsWith('.csproj'))
    .map((entry) => path.join(dirPath, entry.name))
    .sort((a, b) => a.localeCompare(b));
}

function findSceneAssets(projectRoot: string): string[] {
  const scenes: string[] = [];
  const rootDir = path.join(projectRoot, 'Assets', 'Scenes');
  const walk = (dir: string): void => {
    for (const entry of listDirSafe(dir)) {
      const fullPath = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        walk(fullPath);
      } else if (entry.isFile() && entry.name.toLowerCase().endsWith('.scene.asset')) {
        scenes.push(path.relative(projectRoot, fullPath).replace(/\\/g, '/'));
      }
    }
  };
  walk(rootDir);
  return scenes.sort((a, b) => a.localeCompare(b));
}

export function detectBlunderProject(workspaceRoot: string): BlunderProject | undefined {
  if (!workspaceRoot || !fs.existsSync(workspaceRoot)) {
    return undefined;
  }

  const reasons: string[] = [];
  let projectFile: string | undefined;
  let yamlContent: string | undefined;

  for (const candidate of ['project.blunder', 'project.yaml']) {
    const full = path.join(workspaceRoot, candidate);
    const text = readTextIfExists(full);
    if (text !== undefined) {
      projectFile = full;
      yamlContent = text;
      reasons.push(candidate);
      break;
    }
  }

  const hasDotBlunder = fs.existsSync(path.join(workspaceRoot, '.blunder'));
  if (hasDotBlunder) {
    reasons.push('.blunder');
  }

  const scriptsDirCandidate = path.join(workspaceRoot, 'Scripts');
  const scriptsDirExists =
    fs.existsSync(scriptsDirCandidate) && fs.statSync(scriptsDirCandidate).isDirectory();
  let scriptsCsproj: string | undefined;
  let scriptsCsprojText: string | undefined;

  if (scriptsDirExists) {
    const csprojFiles = findCsprojFiles(scriptsDirCandidate);
    for (const csproj of csprojFiles) {
      const text = readTextIfExists(csproj);
      if (text && csprojReferencesBlunderApi(text)) {
        scriptsCsproj = csproj;
        scriptsCsprojText = text;
        reasons.push(`Scripts/${path.basename(csproj)} references Blunder.Api`);
        break;
      }
    }
    if (!scriptsCsproj && csprojFiles.length > 0 && (projectFile || hasDotBlunder)) {
      scriptsCsproj = csprojFiles[0];
      scriptsCsprojText = readTextIfExists(scriptsCsproj);
    }
  }

  if (reasons.length === 0) {
    return undefined;
  }

  const testsDir = path.join(workspaceRoot, 'Scripts.Tests');
  let scriptsTestsCsproj: string | undefined;
  if (fs.existsSync(testsDir) && fs.statSync(testsDir).isDirectory()) {
    const testCsprojs = findCsprojFiles(testsDir);
    if (testCsprojs.length > 0) {
      scriptsTestsCsproj = testCsprojs[0];
    }
  }

  const nameFromYaml = yamlContent ? extractProjectNameFromYaml(yamlContent) : undefined;
  const fallbackName = scriptsCsproj
    ? path.basename(scriptsCsproj, '.csproj')
    : path.basename(workspaceRoot);
  const name = nameFromYaml || fallbackName;

  const nsFromCsproj = scriptsCsprojText
    ? extractRootNamespaceFromCsproj(scriptsCsprojText)
    : undefined;
  const rootNamespace =
    nsFromCsproj ||
    (scriptsCsproj ? sanitizeNamespace(path.basename(scriptsCsproj, '.csproj')) : sanitizeNamespace(name));

  return {
    root: path.resolve(workspaceRoot),
    name,
    projectFile,
    hasDotBlunder,
    scriptsDir: scriptsDirExists ? scriptsDirCandidate : undefined,
    scriptsCsproj,
    scriptsTestsCsproj,
    rootNamespace,
    scenes: findSceneAssets(workspaceRoot),
    detectionReasons: reasons,
  };
}

export function findBlunderProjectInFolders(folders: string[]): BlunderProject | undefined {
  for (const folder of folders) {
    const detected = detectBlunderProject(folder);
    if (detected) {
      return detected;
    }
  }
  return undefined;
}
