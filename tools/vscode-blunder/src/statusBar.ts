import * as path from 'path';
import * as vscode from 'vscode';
import type { EngineInstallation } from './types';

export class BlunderStatusBar implements vscode.Disposable {
  private readonly engineItem: vscode.StatusBarItem;
  private readonly reloadItem: vscode.StatusBarItem;

  constructor() {
    this.engineItem = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 100);
    this.engineItem.command = 'blunder.selectEngine';
    this.reloadItem = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 99);
    this.reloadItem.command = 'blunder.buildAndReload';
    this.reloadItem.text = '$(sync) Reload Scripts';
    this.reloadItem.tooltip = 'Blunder: Build & Reload Scripts';
  }

  public update(engine: EngineInstallation | undefined, connected: boolean): void {
    const connIcon = connected ? '$(plug)' : '$(debug-disconnect)';
    const connText = connected ? 'Live' : 'Offline';

    if (engine) {
      const shortBin = path.relative(engine.engineRoot, engine.binDir).replace(/\\/g, '/') || path.basename(engine.binDir);
      this.engineItem.text = `$(rocket) Blunder: ${shortBin} (${connText}) ${connIcon}`;
      this.engineItem.tooltip = [
        `Engine Root: ${engine.engineRoot}`,
        `Bin Dir: ${engine.binDir}`,
        `Source: ${engine.detail}`,
        `Editor MCP: ${connected ? 'Connected' : 'Not reachable'}`,
        'Click to select another engine build.',
      ].join('\n');
    } else {
      this.engineItem.text = `$(warning) Blunder: No Engine (${connText})`;
      this.engineItem.tooltip = 'Click to select a Blunder Engine build directory.';
    }

    this.engineItem.show();
    this.reloadItem.show();
  }

  public setReloading(reloading: boolean): void {
    if (reloading) {
      this.reloadItem.text = '$(loading~spin) Reloading...';
    } else {
      this.reloadItem.text = '$(sync) Reload Scripts';
    }
  }

  public dispose(): void {
    this.engineItem.dispose();
    this.reloadItem.dispose();
  }
}
