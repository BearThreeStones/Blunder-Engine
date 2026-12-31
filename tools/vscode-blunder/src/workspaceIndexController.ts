import * as path from 'path';
import * as vscode from 'vscode';
import { isIgnoredRelativePath, ProjectIndex } from './projectIndex';

const WATCH_PATTERNS = [
  'Assets/**/*',
  'Resources/**/*',
  'Audio/**/*',
  '.blunder/asset_registry.yaml',
];

const DEBOUNCE_MS = 250;

export class WorkspaceIndexController implements vscode.Disposable {
  public readonly index: ProjectIndex;
  private readonly watchers: vscode.FileSystemWatcher[] = [];
  private readonly pendingUpserts = new Set<string>();
  private readonly pendingDeletes = new Set<string>();
  private readonly onDidUpdateEmitter = new vscode.EventEmitter<void>();
  private timer: NodeJS.Timeout | undefined;
  private readyPromise: Promise<void> | undefined;
  private disposed = false;

  public readonly onDidUpdate: vscode.Event<void> = this.onDidUpdateEmitter.event;

  constructor(
    public readonly projectRoot: string,
    private readonly output: vscode.OutputChannel
  ) {
    this.index = new ProjectIndex(projectRoot);
    this.startWatchers();
  }

  public ensureIndexed(): Promise<void> {
    if (!this.readyPromise) {
      this.readyPromise = this.reindex();
    }
    return this.readyPromise;
  }

  public async reindex(): Promise<void> {
    const start = Date.now();
    await this.index.buildFullIndex();
    const elapsed = Date.now() - start;
    this.output.appendLine(
      `[index] Indexed ${this.index.scenes.size} scene(s), ${this.index.entitiesByName.size} unique entity name(s), ${this.index.assets.size} asset(s), ${this.index.audioClips.size} audio clip(s), ${this.index.guids.size} GUID(s) in ${elapsed} ms.`
    );
    if (!this.disposed) {
      this.onDidUpdateEmitter.fire();
    }
  }

  private startWatchers(): void {
    for (const glob of WATCH_PATTERNS) {
      const pattern = new vscode.RelativePattern(this.projectRoot, glob);
      const watcher = vscode.workspace.createFileSystemWatcher(pattern);
      watcher.onDidCreate((uri) => this.scheduleUpsert(uri.fsPath));
      watcher.onDidChange((uri) => this.scheduleUpsert(uri.fsPath));
      watcher.onDidDelete((uri) => this.scheduleDelete(uri.fsPath));
      this.watchers.push(watcher);
    }
  }

  private shouldIgnore(fsPath: string): boolean {
    const rel = path.relative(this.projectRoot, fsPath).replace(/\\/g, '/');
    return !rel || rel.startsWith('..') || isIgnoredRelativePath(rel);
  }

  private scheduleUpsert(fsPath: string): void {
    if (this.shouldIgnore(fsPath)) {
      return;
    }
    this.pendingDeletes.delete(fsPath);
    this.pendingUpserts.add(fsPath);
    this.scheduleFlush();
  }

  private scheduleDelete(fsPath: string): void {
    if (this.shouldIgnore(fsPath)) {
      return;
    }
    this.pendingUpserts.delete(fsPath);
    this.pendingDeletes.add(fsPath);
    this.scheduleFlush();
  }

  private scheduleFlush(): void {
    if (this.timer) {
      clearTimeout(this.timer);
    }
    this.timer = setTimeout(() => {
      this.timer = undefined;
      void this.flushPending();
    }, DEBOUNCE_MS);
  }

  private async flushPending(): Promise<void> {
    if (this.disposed) {
      return;
    }
    const upserts = Array.from(this.pendingUpserts);
    const deletes = Array.from(this.pendingDeletes);
    this.pendingUpserts.clear();
    this.pendingDeletes.clear();

    let changed = false;
    for (const fsPath of deletes) {
      if (this.index.removeFile(fsPath)) {
        changed = true;
      }
    }
    for (const fsPath of upserts) {
      if (await this.index.upsertFile(fsPath)) {
        changed = true;
      }
    }
    if (changed && !this.disposed) {
      this.onDidUpdateEmitter.fire();
    }
  }

  public dispose(): void {
    this.disposed = true;
    if (this.timer) {
      clearTimeout(this.timer);
      this.timer = undefined;
    }
    for (const watcher of this.watchers) {
      watcher.dispose();
    }
    this.watchers.length = 0;
    this.onDidUpdateEmitter.dispose();
  }
}
