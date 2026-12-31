import * as fs from 'fs';
import * as path from 'path';
import { parseSceneAsset, type ParsedScene } from './sceneParser';

export type AssetCategory = 'scene' | 'mesh' | 'texture' | 'animation' | 'audio' | 'video' | 'other';

export interface IndexedEntityRef {
  name: string;
  sceneRelPath: string;
  sceneFsPath: string;
  line: number;
  col: number;
  active: boolean;
  parent?: string;
  hierarchyPath: string;
  mesh?: string;
  groups: string[];
  behaviours: Array<{ type: string; id?: number }>;
  components: string[];
}

export interface IndexedGroupRef {
  name: string;
  entityName: string;
  sceneRelPath: string;
  sceneFsPath: string;
  line: number;
  col: number;
}

export interface IndexedClipRef {
  name: string;
  guid: string;
  entityName: string;
  sceneRelPath: string;
  sceneFsPath: string;
  line: number;
  col: number;
}

export interface IndexedAnimStateRef {
  name: string;
  entityName: string;
  sceneRelPath: string;
  sceneFsPath: string;
  line: number;
  col: number;
}

export interface IndexedAsset {
  /** Canonical project-relative path with forward slashes (e.g. Assets/Textures/foo.png). */
  virtualPath: string;
  absPath: string;
  category: AssetCategory;
  guid?: string;
  sizeBytes: number;
}

export interface IndexedAudioClip {
  /** Lookup key relative to Audio root (e.g. sfx/world/LOOP-wind.ogg). */
  key: string;
  sourceFile: string;
  line: number;
  absPath?: string;
  fromManifest: boolean;
}

export interface IndexedGuidEntry {
  guid: string;
  virtualPath: string;
  absPath: string;
  registryFile: string;
  registryLine: number;
}

const VIDEO_EXTS = new Set(['.mp4', '.webm', '.ogv', '.mkv', '.mov']);
const IMAGE_EXTS = new Set(['.png', '.jpg', '.jpeg', '.webp', '.tga', '.ktx2', '.bmp']);
const AUDIO_EXTS = new Set(['.ogg', '.wav', '.mp3', '.flac']);

function toPosix(p: string): string {
  return p.replace(/\\/g, '/');
}

export function isIgnoredRelativePath(relPosix: string): boolean {
  const lower = relPosix.toLowerCase();
  return (
    lower === 'resources/source' ||
    lower.startsWith('resources/source/') ||
    lower === '.blunder/cache' ||
    lower.startsWith('.blunder/cache/') ||
    lower === '.blunder/cooked' ||
    lower.startsWith('.blunder/cooked/') ||
    lower === '.blunder/scripts_bin' ||
    lower.startsWith('.blunder/scripts_bin/')
  );
}

function classifyAsset(relPosix: string): AssetCategory {
  const lower = relPosix.toLowerCase();
  if (lower.endsWith('.scene.asset')) return 'scene';
  if (lower.endsWith('.mesh.yaml') || lower.endsWith('.gltf') || lower.endsWith('.glb') || lower.endsWith('.fbx')) {
    return 'mesh';
  }
  if (lower.endsWith('.animation.yaml') || lower.endsWith('.animtree.yaml')) {
    return 'animation';
  }
  if (lower.endsWith('.texture.yaml')) return 'texture';
  const ext = path.posix.extname(lower);
  if (VIDEO_EXTS.has(ext)) return 'video';
  if (IMAGE_EXTS.has(ext)) return 'texture';
  if (AUDIO_EXTS.has(ext)) return 'audio';
  return 'other';
}

function unquoteYamlScalar(raw: string): string {
  const trimmed = raw.trim();
  if (
    trimmed.length >= 2 &&
    ((trimmed.startsWith('"') && trimmed.endsWith('"')) ||
      (trimmed.startsWith("'") && trimmed.endsWith("'")))
  ) {
    return trimmed.slice(1, -1);
  }
  return trimmed;
}

export class ProjectIndex {
  public readonly projectRoot: string;
  public readonly scenes = new Map<string, ParsedScene>();
  public readonly entitiesByName = new Map<string, IndexedEntityRef[]>();
  public readonly groupsByName = new Map<string, IndexedGroupRef[]>();
  public readonly clipsByName = new Map<string, IndexedClipRef[]>();
  public readonly animStatesByName = new Map<string, IndexedAnimStateRef[]>();
  public readonly assets = new Map<string, IndexedAsset>();
  public readonly audioClips = new Map<string, IndexedAudioClip>();
  public readonly guids = new Map<string, IndexedGuidEntry>();

  private readonly guidByLowerVirtualPath = new Map<string, string>();
  private readonly audioFileKeysByLowerRel = new Map<string, string>();
  private readonly manifestAudioKeys = new Set<string>();

  constructor(projectRoot: string) {
    this.projectRoot = path.resolve(projectRoot);
  }

  public clear(): void {
    this.scenes.clear();
    this.entitiesByName.clear();
    this.groupsByName.clear();
    this.clipsByName.clear();
    this.animStatesByName.clear();
    this.assets.clear();
    this.audioClips.clear();
    this.guids.clear();
    this.guidByLowerVirtualPath.clear();
    this.audioFileKeysByLowerRel.clear();
    this.manifestAudioKeys.clear();
  }

  public async buildFullIndex(): Promise<void> {
    this.clear();

    const registryPath = path.join(this.projectRoot, '.blunder', 'asset_registry.yaml');
    await this.loadAssetRegistry(registryPath);

    await this.walkContentDir(path.join(this.projectRoot, 'Assets'));
    await this.walkContentDir(path.join(this.projectRoot, 'Resources'));
    await this.walkAudioDir(path.join(this.projectRoot, 'Audio'));

    const worldAudioYaml = path.join(this.projectRoot, 'Assets', 'Audio', 'world_audio.yaml');
    await this.loadWorldAudioYaml(worldAudioYaml);

    this.rebuildSceneDerivedMaps();
  }

  public async upsertFile(absPath: string): Promise<boolean> {
    const resolved = path.resolve(absPath);
    const rel = toPosix(path.relative(this.projectRoot, resolved));
    if (!rel || rel.startsWith('..') || path.isAbsolute(rel) || isIgnoredRelativePath(rel)) {
      return false;
    }

    const lowerRel = rel.toLowerCase();
    if (lowerRel === '.blunder/asset_registry.yaml') {
      await this.loadAssetRegistry(resolved);
      this.applyGuidsToAssets();
      return true;
    }

    if (lowerRel === 'assets/audio/world_audio.yaml') {
      await this.loadWorldAudioYaml(resolved);
      return true;
    }

    let stat: fs.Stats;
    try {
      stat = await fs.promises.stat(resolved);
    } catch {
      return this.removeFile(resolved);
    }
    if (!stat.isFile()) {
      return false;
    }

    if (lowerRel.startsWith('audio/')) {
      this.indexAudioFile(resolved, rel);
      return true;
    }

    if (!lowerRel.startsWith('assets/') && !lowerRel.startsWith('resources/')) {
      return false;
    }

    this.indexAssetEntry(resolved, rel, stat.size);
    if (isAudioPath(lowerRel)) {
      this.indexAudioFile(resolved, rel);
    }

    if (lowerRel.endsWith('.scene.asset')) {
      await this.parseAndStoreScene(resolved, rel);
      this.rebuildSceneDerivedMaps();
    }
    return true;
  }

  public removeFile(absPath: string): boolean {
    const resolved = path.resolve(absPath);
    const rel = toPosix(path.relative(this.projectRoot, resolved));
    if (!rel || rel.startsWith('..')) {
      return false;
    }
    const lowerRel = rel.toLowerCase();
    let changed = false;

    if (lowerRel === '.blunder/asset_registry.yaml') {
      if (this.guids.size > 0) {
        this.guids.clear();
        this.guidByLowerVirtualPath.clear();
        this.applyGuidsToAssets();
        return true;
      }
      return false;
    }

    if (lowerRel === 'assets/audio/world_audio.yaml') {
      for (const key of this.manifestAudioKeys) {
        const entry = this.audioClips.get(key);
        if (entry?.fromManifest && !entry.absPath) {
          this.audioClips.delete(key);
          changed = true;
        } else if (entry) {
          entry.fromManifest = false;
        }
      }
      this.manifestAudioKeys.clear();
      return changed;
    }

    if (this.assets.delete(lowerRel)) {
      changed = true;
    }

    const audioKey = this.audioFileKeysByLowerRel.get(lowerRel);
    if (audioKey) {
      this.audioFileKeysByLowerRel.delete(lowerRel);
      const existing = this.audioClips.get(audioKey);
      if (existing && !existing.fromManifest) {
        this.audioClips.delete(audioKey);
      } else if (existing) {
        existing.absPath = undefined;
      }
      changed = true;
    }

    if (lowerRel.endsWith('.scene.asset')) {
      if (this.scenes.delete(rel)) {
        this.rebuildSceneDerivedMaps();
        changed = true;
      } else {
        for (const existingKey of Array.from(this.scenes.keys())) {
          if (existingKey.toLowerCase() === lowerRel) {
            this.scenes.delete(existingKey);
            this.rebuildSceneDerivedMaps();
            changed = true;
            break;
          }
        }
      }
    }

    return changed;
  }

  public resolveAsset(rawPath: string): IndexedAsset | undefined {
    const cleaned = normalizeLookupPath(rawPath);
    if (!cleaned) {
      return undefined;
    }
    const lower = cleaned.toLowerCase();
    const direct = this.assets.get(lower);
    if (direct) {
      return direct;
    }
    if (!lower.startsWith('assets/') && !lower.startsWith('resources/')) {
      const underResources = this.assets.get(`resources/${lower}`);
      if (underResources) {
        return underResources;
      }
      const underAssets = this.assets.get(`assets/${lower}`);
      if (underAssets) {
        return underAssets;
      }
    }
    return undefined;
  }

  public resolveAudio(rawKey: string): IndexedAudioClip | undefined {
    const cleaned = normalizeLookupPath(rawKey);
    if (!cleaned) {
      return undefined;
    }
    const lower = cleaned.toLowerCase();
    const direct = this.audioClips.get(lower);
    if (direct) {
      return direct;
    }
    for (const prefix of ['audio/', 'assets/audio/', 'resources/audio/']) {
      if (lower.startsWith(prefix)) {
        const stripped = lower.slice(prefix.length);
        const match = this.audioClips.get(stripped);
        if (match) {
          return match;
        }
      }
    }
    return undefined;
  }

  public getAssetsByCategory(categories: AssetCategory[]): IndexedAsset[] {
    const set = new Set(categories);
    const out: IndexedAsset[] = [];
    for (const asset of this.assets.values()) {
      if (set.has(asset.category)) {
        out.push(asset);
      }
    }
    out.sort((a, b) => a.virtualPath.localeCompare(b.virtualPath));
    return out;
  }

  private async walkContentDir(rootDir: string): Promise<void> {
    let entries: fs.Dirent[];
    try {
      entries = await fs.promises.readdir(rootDir, { withFileTypes: true });
    } catch {
      return;
    }

    for (const entry of entries) {
      const fullPath = path.join(rootDir, entry.name);
      const rel = toPosix(path.relative(this.projectRoot, fullPath));
      if (isIgnoredRelativePath(rel)) {
        continue;
      }
      if (entry.isDirectory()) {
        await this.walkContentDir(fullPath);
      } else if (entry.isFile()) {
        let size = 0;
        try {
          size = (await fs.promises.stat(fullPath)).size;
        } catch {
          continue;
        }
        this.indexAssetEntry(fullPath, rel, size);
        const lowerRel = rel.toLowerCase();
        if (isAudioPath(lowerRel)) {
          this.indexAudioFile(fullPath, rel);
        }
        if (lowerRel.endsWith('.scene.asset')) {
          await this.parseAndStoreScene(fullPath, rel);
        }
      }
    }
  }

  private async walkAudioDir(rootDir: string): Promise<void> {
    let entries: fs.Dirent[];
    try {
      entries = await fs.promises.readdir(rootDir, { withFileTypes: true });
    } catch {
      return;
    }

    for (const entry of entries) {
      const fullPath = path.join(rootDir, entry.name);
      const rel = toPosix(path.relative(this.projectRoot, fullPath));
      if (isIgnoredRelativePath(rel)) {
        continue;
      }
      if (entry.isDirectory()) {
        await this.walkAudioDir(fullPath);
      } else if (entry.isFile() && isAudioPath(rel.toLowerCase())) {
        this.indexAudioFile(fullPath, rel);
      }
    }
  }

  private indexAssetEntry(absPath: string, relPosix: string, sizeBytes: number): void {
    const lowerRel = relPosix.toLowerCase();
    const guid = this.guidByLowerVirtualPath.get(lowerRel);
    this.assets.set(lowerRel, {
      virtualPath: relPosix,
      absPath,
      category: classifyAsset(relPosix),
      guid,
      sizeBytes,
    });
  }

  private indexAudioFile(absPath: string, relPosix: string): void {
    const lowerRel = relPosix.toLowerCase();
    let relKey = relPosix;
    if (lowerRel.startsWith('assets/audio/')) {
      relKey = relPosix.slice('assets/audio/'.length);
    } else if (lowerRel.startsWith('resources/audio/')) {
      relKey = relPosix.slice('resources/audio/'.length);
    } else if (lowerRel.startsWith('audio/')) {
      relKey = relPosix.slice('audio/'.length);
    }
    const lowerKey = relKey.toLowerCase();
    this.audioFileKeysByLowerRel.set(lowerRel, lowerKey);
    const existing = this.audioClips.get(lowerKey);
    if (existing) {
      existing.absPath = absPath;
      if (!existing.fromManifest) {
        existing.sourceFile = absPath;
        existing.line = 0;
      }
    } else {
      this.audioClips.set(lowerKey, {
        key: relKey,
        sourceFile: absPath,
        line: 0,
        absPath,
        fromManifest: false,
      });
    }
  }

  private async parseAndStoreScene(absPath: string, relPosix: string): Promise<void> {
    let text: string;
    try {
      text = await fs.promises.readFile(absPath, 'utf8');
    } catch {
      return;
    }
    const parsed = parseSceneAsset(absPath, text);
    this.scenes.set(relPosix, parsed);
  }

  private rebuildSceneDerivedMaps(): void {
    this.entitiesByName.clear();
    this.groupsByName.clear();
    this.clipsByName.clear();
    this.animStatesByName.clear();

    for (const [sceneRelPath, scene] of this.scenes) {
      for (const entity of scene.entities) {
        const entityRef: IndexedEntityRef = {
          name: entity.name,
          sceneRelPath,
          sceneFsPath: scene.filePath,
          line: entity.nameLine,
          col: entity.nameCol,
          active: entity.active,
          parent: entity.parent,
          hierarchyPath: entity.hierarchyPath,
          mesh: entity.mesh,
          groups: entity.groups.map((g) => g.value),
          behaviours: entity.behaviours.map((b) => ({ type: b.type, id: b.id })),
          components: entity.components,
        };
        pushToMapList(this.entitiesByName, entity.name, entityRef);

        for (const group of entity.groups) {
          pushToMapList(this.groupsByName, group.value, {
            name: group.value,
            entityName: entity.name,
            sceneRelPath,
            sceneFsPath: scene.filePath,
            line: group.line,
            col: group.col,
          });
        }

        for (const clip of entity.clips) {
          pushToMapList(this.clipsByName, clip.name, {
            name: clip.name,
            guid: clip.guid,
            entityName: entity.name,
            sceneRelPath,
            sceneFsPath: scene.filePath,
            line: clip.line,
            col: clip.col,
          });
        }

        for (const state of entity.animStates) {
          pushToMapList(this.animStatesByName, state.value, {
            name: state.value,
            entityName: entity.name,
            sceneRelPath,
            sceneFsPath: scene.filePath,
            line: state.line,
            col: state.col,
          });
        }
      }
    }
  }

  private async loadAssetRegistry(absPath: string): Promise<void> {
    this.guids.clear();
    this.guidByLowerVirtualPath.clear();
    let text: string;
    try {
      text = await fs.promises.readFile(absPath, 'utf8');
    } catch {
      return;
    }

    const lines = text.split(/\r?\n/);
    let inAssets = false;
    for (let i = 0; i < lines.length; i++) {
      const line = lines[i];
      const trimmed = line.trim();
      if (!trimmed || trimmed.startsWith('#')) {
        continue;
      }
      if (/^assets\s*:/.test(line)) {
        inAssets = true;
        continue;
      }
      if (inAssets && !/^\s/.test(line)) {
        inAssets = false;
        continue;
      }
      if (!inAssets) {
        continue;
      }
      const match = line.match(/^\s+([0-9a-fA-F-]{8,})\s*:\s*(.+?)\s*$/);
      if (!match) {
        continue;
      }
      const guid = match[1].toLowerCase();
      const virtualPath = toPosix(unquoteYamlScalar(match[2]));
      const resolvedAbs = path.resolve(this.projectRoot, virtualPath);
      this.guids.set(guid, {
        guid,
        virtualPath,
        absPath: resolvedAbs,
        registryFile: absPath,
        registryLine: i,
      });
      this.guidByLowerVirtualPath.set(virtualPath.toLowerCase(), guid);
    }
  }

  private applyGuidsToAssets(): void {
    for (const [lowerRel, asset] of this.assets) {
      asset.guid = this.guidByLowerVirtualPath.get(lowerRel);
    }
  }

  private async loadWorldAudioYaml(absPath: string): Promise<void> {
    for (const key of this.manifestAudioKeys) {
      const entry = this.audioClips.get(key);
      if (entry && !entry.absPath) {
        this.audioClips.delete(key);
      } else if (entry) {
        entry.fromManifest = false;
      }
    }
    this.manifestAudioKeys.clear();

    let text: string;
    try {
      text = await fs.promises.readFile(absPath, 'utf8');
    } catch {
      return;
    }

    const lines = text.split(/\r?\n/);
    let inListSection = false;
    for (let i = 0; i < lines.length; i++) {
      const line = lines[i];
      const trimmed = line.trim();
      if (!trimmed || trimmed.startsWith('#')) {
        continue;
      }

      const scalarMatch = line.match(/^(?:intro_clip|outro_clip)\s*:\s*(.+?)\s*$/);
      if (scalarMatch) {
        inListSection = false;
        this.registerManifestAudioKey(unquoteYamlScalar(scalarMatch[1]), absPath, i);
        continue;
      }

      if (/^(?:music_layers|clips)\s*:/.test(line)) {
        inListSection = true;
        continue;
      }

      if (!/^\s/.test(line)) {
        inListSection = false;
        continue;
      }

      if (inListSection) {
        const itemMatch = line.match(/^\s*-\s+(.+?)\s*$/);
        if (itemMatch) {
          this.registerManifestAudioKey(unquoteYamlScalar(itemMatch[1]), absPath, i);
        }
      }
    }
  }

  private registerManifestAudioKey(rawKey: string, sourceFile: string, line: number): void {
    const normalized = normalizeLookupPath(rawKey);
    if (!normalized) {
      return;
    }
    const lowerKey = normalized.toLowerCase();
    this.manifestAudioKeys.add(lowerKey);
    const existing = this.audioClips.get(lowerKey);
    if (existing) {
      existing.fromManifest = true;
      existing.sourceFile = sourceFile;
      existing.line = line;
    } else {
      const candidatePaths = [
        path.join(this.projectRoot, 'Audio', normalized),
        path.join(this.projectRoot, 'Assets', 'Audio', normalized),
        path.join(this.projectRoot, 'Resources', 'Audio', normalized),
      ];
      let foundAbs: string | undefined;
      for (const candidate of candidatePaths) {
        if (fs.existsSync(candidate)) {
          foundAbs = candidate;
          break;
        }
      }
      this.audioClips.set(lowerKey, {
        key: normalized,
        sourceFile,
        line,
        absPath: foundAbs,
        fromManifest: true,
      });
    }
  }
}

function normalizeLookupPath(raw: string): string {
  return raw.trim().replace(/\\/g, '/').replace(/^\/+/, '');
}

function isAudioPath(lowerRel: string): boolean {
  return AUDIO_EXTS.has(path.posix.extname(lowerRel));
}

function pushToMapList<T>(map: Map<string, T[]>, key: string, item: T): void {
  let list = map.get(key);
  if (!list) {
    list = [];
    map.set(key, list);
  }
  list.push(item);
}
