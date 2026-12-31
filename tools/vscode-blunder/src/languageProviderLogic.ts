import {
  getLiteralOrConstContextAtOffset,
  scanDocumentCallSites,
  type CallSiteContext,
} from './csharpPathContext';
import type { ProjectIndex } from './projectIndex';

export interface CompletionItemDto {
  label: string;
  kind: 'class' | 'file' | 'enumMember' | 'event' | 'value' | 'reference';
  detail: string;
  documentation?: string;
  filterText: string;
  sortText: string;
  replaceStartOffset: number;
  replaceEndOffset: number;
}

export interface HoverDto {
  markdown: string;
  startOffset: number;
  endOffset: number;
}

export interface DefinitionDto {
  fsPath: string;
  line: number;
  col: number;
}

export interface PathDiagnosticDto {
  code: 'BLND-PATH001' | 'BLND-PATH002' | 'BLND-PATH003' | 'BLND-PATH004';
  message: string;
  severity: 'warning' | 'information';
  startOffset: number;
  endOffset: number;
}

export interface PathDiagnosticsOptions {
  enabled: boolean;
  severity: 'warning' | 'information';
}

function formatBytes(bytes: number): string {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

export function computeCompletions(
  text: string,
  offset: number,
  index: ProjectIndex
): CompletionItemDto[] {
  const ctx = getLiteralOrConstContextAtOffset(text, offset);
  if (!ctx) {
    return [];
  }
  const { callSite, startOffset, endOffset } = ctx;
  const items: CompletionItemDto[] = [];

  switch (callSite.kind) {
    case 'entity': {
      for (const [name, refs] of index.entitiesByName) {
        const primary = refs[0];
        const scenes = Array.from(new Set(refs.map((r) => r.sceneRelPath))).join(', ');
        items.push({
          label: name,
          kind: 'class',
          detail: primary.hierarchyPath,
          documentation: `Scenes: ${scenes}${refs.length > 1 ? ` (${refs.length} occurrences)` : ''}`,
          filterText: name,
          sortText: `0_${name.toLowerCase()}`,
          replaceStartOffset: startOffset,
          replaceEndOffset: endOffset,
        });
      }
      break;
    }

    case 'group':
    case 'groupNoDiag': {
      for (const [name, refs] of index.groupsByName) {
        const entities = Array.from(new Set(refs.map((r) => r.entityName)));
        items.push({
          label: name,
          kind: 'enumMember',
          detail: `${entities.length} entity(ies)`,
          documentation: entities.slice(0, 6).join(', '),
          filterText: name,
          sortText: `0_${name.toLowerCase()}`,
          replaceStartOffset: startOffset,
          replaceEndOffset: endOffset,
        });
      }
      break;
    }

    case 'asset:video':
    case 'asset:image': {
      const preferred = callSite.kind === 'asset:video' ? 'video' : 'texture';
      const allAssets = Array.from(index.assets.values());
      for (const asset of allAssets) {
        const isPreferred = asset.category === preferred;
        items.push({
          label: asset.virtualPath,
          kind: 'file',
          detail: `${asset.category} (${formatBytes(asset.sizeBytes)})`,
          documentation: asset.guid ? `GUID: \`${asset.guid}\`` : undefined,
          filterText: asset.virtualPath,
          sortText: `${isPreferred ? '0' : '1'}_${asset.virtualPath.toLowerCase()}`,
          replaceStartOffset: startOffset,
          replaceEndOffset: endOffset,
        });
      }
      break;
    }

    case 'audio': {
      for (const clip of index.audioClips.values()) {
        items.push({
          label: clip.key,
          kind: 'event',
          detail: clip.fromManifest ? 'world_audio.yaml' : 'audio file',
          filterText: clip.key,
          sortText: `${clip.fromManifest ? '0' : '1'}_${clip.key.toLowerCase()}`,
          replaceStartOffset: startOffset,
          replaceEndOffset: endOffset,
        });
      }
      break;
    }

    case 'guid': {
      for (const entry of index.guids.values()) {
        items.push({
          label: entry.guid,
          kind: 'reference',
          detail: entry.virtualPath,
          filterText: `${entry.guid} ${entry.virtualPath}`,
          sortText: `0_${entry.virtualPath.toLowerCase()}`,
          replaceStartOffset: startOffset,
          replaceEndOffset: endOffset,
        });
      }
      break;
    }

    case 'clip': {
      for (const [name, refs] of index.clipsByName) {
        const entities = Array.from(new Set(refs.map((r) => r.entityName)));
        items.push({
          label: name,
          kind: 'value',
          detail: entities.slice(0, 3).join(', '),
          documentation: refs[0].guid ? `GUID: \`${refs[0].guid}\`` : undefined,
          filterText: name,
          sortText: `0_${name.toLowerCase()}`,
          replaceStartOffset: startOffset,
          replaceEndOffset: endOffset,
        });
      }
      break;
    }

    case 'animState': {
      for (const [name, refs] of index.animStatesByName) {
        const entities = Array.from(new Set(refs.map((r) => r.entityName)));
        items.push({
          label: name,
          kind: 'value',
          detail: entities.slice(0, 3).join(', '),
          filterText: name,
          sortText: `0_${name.toLowerCase()}`,
          replaceStartOffset: startOffset,
          replaceEndOffset: endOffset,
        });
      }
      break;
    }
  }

  items.sort((a, b) => a.sortText.localeCompare(b.sortText));
  return items;
}

export function computeHover(
  text: string,
  offset: number,
  index: ProjectIndex
): HoverDto | undefined {
  const ctx = getLiteralOrConstContextAtOffset(text, offset);
  if (!ctx) {
    return undefined;
  }
  const { callSite, value, startOffset, endOffset } = ctx;
  if (!value) {
    return undefined;
  }

  const markdown = buildHoverMarkdown(callSite, value, index);
  if (!markdown) {
    return undefined;
  }
  return { markdown, startOffset, endOffset };
}

function buildHoverMarkdown(
  callSite: CallSiteContext,
  value: string,
  index: ProjectIndex
): string | undefined {
  switch (callSite.kind) {
    case 'entity': {
      const refs = index.entitiesByName.get(value);
      if (!refs || refs.length === 0) {
        return `**Blunder Entity** \`${value}\` — *not found in indexed scenes*`;
      }
      const lines: string[] = [`**Blunder Entity**: \`${value}\``];
      for (const ref of refs.slice(0, 5)) {
        lines.push('', `- **Scene**: \`${ref.sceneRelPath}:${ref.line + 1}\``);
        lines.push(`- **Hierarchy**: \`${ref.hierarchyPath}\``);
        if (!ref.active) {
          lines.push(`- **Active**: \`false\``);
        }
        if (ref.groups.length > 0) {
          lines.push(`- **Groups**: ${ref.groups.map((g) => `\`${g}\``).join(', ')}`);
        }
        if (ref.behaviours.length > 0) {
          lines.push(`- **Behaviours**: ${ref.behaviours.map((b) => `\`${b.type}\``).join(', ')}`);
        }
        if (ref.components.length > 0) {
          lines.push(`- **Components**: ${ref.components.map((c) => `\`${c}\``).join(', ')}`);
        }
        if (ref.mesh) {
          lines.push(`- **Mesh**: \`${ref.mesh}\``);
        }
      }
      if (refs.length > 5) {
        lines.push('', `*...and ${refs.length - 5} more occurrence(s)*`);
      }
      return lines.join('\n');
    }

    case 'group':
    case 'groupNoDiag': {
      const refs = index.groupsByName.get(value);
      if (!refs || refs.length === 0) {
        return `**Blunder Group** \`${value}\` — *no scene entities indexed in this group*`;
      }
      const entityNames = Array.from(new Set(refs.map((r) => r.entityName)));
      const preview = entityNames.slice(0, 8).map((n) => `\`${n}\``).join(', ');
      const suffix = entityNames.length > 8 ? ` (+${entityNames.length - 8} more)` : '';
      return `**Blunder Group**: \`${value}\`\n\n- **Entities (${entityNames.length})**: ${preview}${suffix}`;
    }

    case 'asset:video':
    case 'asset:image': {
      const asset = index.resolveAsset(value);
      if (!asset) {
        return `**Blunder Asset** \`${value}\` — *file not found*`;
      }
      const lines = [
        `**Blunder Asset**: \`${asset.virtualPath}\``,
        '',
        `- **Category**: \`${asset.category}\``,
        `- **Size**: ${formatBytes(asset.sizeBytes)}`,
      ];
      if (asset.guid) {
        lines.push(`- **GUID**: \`${asset.guid}\``);
      }
      return lines.join('\n');
    }

    case 'audio': {
      const clip = index.resolveAudio(value);
      if (!clip) {
        return `**Blunder Audio Clip** \`${value}\` — *not found*`;
      }
      const lines = [`**Blunder Audio Clip**: \`${clip.key}\``];
      if (clip.fromManifest) {
        lines.push('', `- **Source**: \`Assets/Audio/world_audio.yaml:${clip.line + 1}\``);
      }
      if (clip.absPath) {
        lines.push(`- **File**: \`${clip.absPath.replace(/\\/g, '/')}\``);
      }
      return lines.join('\n');
    }

    case 'guid': {
      const entry = index.guids.get(value.toLowerCase());
      if (!entry) {
        return `**Blunder Asset GUID** \`${value}\` — *not found in asset_registry.yaml*`;
      }
      return `**Blunder Asset GUID**: \`${entry.guid}\`\n\n- **Asset**: \`${entry.virtualPath}\``;
    }

    case 'clip': {
      const refs = index.clipsByName.get(value);
      if (!refs || refs.length === 0) {
        return `**Blunder Animation Clip** \`${value}\` — *not found in indexed scenes*`;
      }
      const lines = [`**Blunder Animation Clip**: \`${value}\``];
      for (const ref of refs.slice(0, 5)) {
        lines.push(
          '',
          `- **Entity**: \`${ref.entityName}\` (\`${ref.sceneRelPath}:${ref.line + 1}\`)`
        );
        if (ref.guid) {
          const guidEntry = index.guids.get(ref.guid.toLowerCase());
          lines.push(`  - Target: \`${guidEntry ? guidEntry.virtualPath : ref.guid}\``);
        }
      }
      return lines.join('\n');
    }

    case 'animState': {
      const refs = index.animStatesByName.get(value);
      if (!refs || refs.length === 0) {
        return `**Blunder Animation State** \`${value}\` — *not found in indexed scenes*`;
      }
      const lines = [`**Blunder Animation State**: \`${value}\``];
      for (const ref of refs.slice(0, 5)) {
        lines.push(`- **Entity**: \`${ref.entityName}\` (\`${ref.sceneRelPath}:${ref.line + 1}\`)`);
      }
      return lines.join('\n');
    }
  }
}

export function computeDefinitions(
  text: string,
  offset: number,
  index: ProjectIndex
): DefinitionDto[] {
  const ctx = getLiteralOrConstContextAtOffset(text, offset);
  if (!ctx || !ctx.value) {
    return [];
  }
  const { callSite, value } = ctx;

  switch (callSite.kind) {
    case 'entity': {
      const refs = index.entitiesByName.get(value) ?? [];
      return refs.map((r) => ({ fsPath: r.sceneFsPath, line: r.line, col: r.col }));
    }
    case 'group':
    case 'groupNoDiag': {
      const refs = index.groupsByName.get(value) ?? [];
      return refs.map((r) => ({ fsPath: r.sceneFsPath, line: r.line, col: r.col }));
    }
    case 'asset:video':
    case 'asset:image': {
      const asset = index.resolveAsset(value);
      return asset ? [{ fsPath: asset.absPath, line: 0, col: 0 }] : [];
    }
    case 'audio': {
      const clip = index.resolveAudio(value);
      if (!clip) {
        return [];
      }
      const results: DefinitionDto[] = [];
      if (clip.absPath) {
        results.push({ fsPath: clip.absPath, line: 0, col: 0 });
      }
      if (clip.fromManifest) {
        results.push({ fsPath: clip.sourceFile, line: clip.line, col: 0 });
      }
      return results;
    }
    case 'guid': {
      const entry = index.guids.get(value.toLowerCase());
      if (!entry) {
        return [];
      }
      return [{ fsPath: entry.absPath, line: 0, col: 0 }];
    }
    case 'clip': {
      const refs = index.clipsByName.get(value) ?? [];
      return refs.map((r) => ({ fsPath: r.sceneFsPath, line: r.line, col: r.col }));
    }
    case 'animState': {
      const refs = index.animStatesByName.get(value) ?? [];
      return refs.map((r) => ({ fsPath: r.sceneFsPath, line: r.line, col: r.col }));
    }
  }
}

export function computePathDiagnostics(
  text: string,
  index: ProjectIndex,
  options: PathDiagnosticsOptions
): PathDiagnosticDto[] {
  if (!options.enabled) {
    return [];
  }

  const callSites = scanDocumentCallSites(text);
  const diagnostics: PathDiagnosticDto[] = [];

  for (const hit of callSites) {
    const { callSite, value, startOffset, endOffset } = hit;
    if (callSite.confidence !== 'high' || !callSite.diagnosticCode) {
      continue;
    }
    if (callSite.allowEmpty && value.trim().length === 0) {
      continue;
    }

    switch (callSite.diagnosticCode) {
      case 'BLND-PATH001': {
        if (!index.resolveAsset(value)) {
          diagnostics.push({
            code: 'BLND-PATH001',
            message: `Blunder asset path not found: "${value}"`,
            severity: options.severity,
            startOffset,
            endOffset,
          });
        }
        break;
      }

      case 'BLND-PATH002': {
        if (index.scenes.size === 0) {
          break;
        }
        if (!index.entitiesByName.has(value)) {
          diagnostics.push({
            code: 'BLND-PATH002',
            message: `Blunder entity "${value}" was not found in any indexed .scene.asset`,
            severity: options.severity,
            startOffset,
            endOffset,
          });
        }
        break;
      }

      case 'BLND-PATH003': {
        if (index.scenes.size === 0) {
          break;
        }
        if (!index.groupsByName.has(value)) {
          diagnostics.push({
            code: 'BLND-PATH003',
            message: `Blunder group "${value}" was not found in any indexed .scene.asset (may be added at runtime)`,
            severity: 'information',
            startOffset,
            endOffset,
          });
        }
        break;
      }

      case 'BLND-PATH004': {
        if (!index.resolveAudio(value)) {
          diagnostics.push({
            code: 'BLND-PATH004',
            message: `Blunder audio clip "${value}" was not found under Audio/ or Assets/Audio/world_audio.yaml`,
            severity: options.severity,
            startOffset,
            endOffset,
          });
        }
        break;
      }
    }
  }

  return diagnostics;
}
