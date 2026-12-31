import * as path from 'path';
import * as vscode from 'vscode';
import {
  computeCompletions,
  computeDefinitions,
  computeHover,
  computePathDiagnostics,
} from './languageProviderLogic';
import type { WorkspaceIndexController } from './workspaceIndexController';

const CSHARP_SELECTOR: vscode.DocumentSelector = { language: 'csharp', scheme: 'file' };
const DIAG_DEBOUNCE_MS = 300;

function toVscodeCompletionKind(kind: string): vscode.CompletionItemKind {
  switch (kind) {
    case 'class':
      return vscode.CompletionItemKind.Class;
    case 'file':
      return vscode.CompletionItemKind.File;
    case 'enumMember':
      return vscode.CompletionItemKind.EnumMember;
    case 'event':
      return vscode.CompletionItemKind.Event;
    case 'reference':
      return vscode.CompletionItemKind.Reference;
    default:
      return vscode.CompletionItemKind.Value;
  }
}

export class PathDiagnosticsController implements vscode.Disposable {
  private readonly collection = vscode.languages.createDiagnosticCollection('blunder-paths');
  private readonly timers = new Map<string, NodeJS.Timeout>();
  private readonly disposables: vscode.Disposable[] = [];

  constructor(private readonly getController: () => WorkspaceIndexController | undefined) {
    this.disposables.push(
      this.collection,
      vscode.workspace.onDidOpenTextDocument((doc) => this.diagnoseNow(doc)),
      vscode.workspace.onDidChangeTextDocument((e) => this.scheduleDiagnose(e.document)),
      vscode.workspace.onDidSaveTextDocument((doc) => this.diagnoseNow(doc)),
      vscode.workspace.onDidCloseTextDocument((doc) => {
        const key = doc.uri.toString();
        const t = this.timers.get(key);
        if (t) {
          clearTimeout(t);
          this.timers.delete(key);
        }
        this.collection.delete(doc.uri);
      }),
      vscode.workspace.onDidChangeConfiguration((e) => {
        if (
          e.affectsConfiguration('blunder.pathDiagnostics.enabled') ||
          e.affectsConfiguration('blunder.pathDiagnostics.severity')
        ) {
          this.diagnoseAllOpen();
        }
      })
    );
  }

  public diagnoseAllOpen(): void {
    const controller = this.getController();
    if (!controller) {
      this.collection.clear();
      return;
    }
    for (const doc of vscode.workspace.textDocuments) {
      this.diagnoseNow(doc);
    }
  }

  private isScriptDocument(doc: vscode.TextDocument, projectRoot: string): boolean {
    if (doc.languageId !== 'csharp' || doc.uri.scheme !== 'file') {
      return false;
    }
    const scriptsDir = path.join(projectRoot, 'Scripts');
    const rel = path.relative(scriptsDir, doc.uri.fsPath);
    return !rel.startsWith('..') && !path.isAbsolute(rel);
  }

  private scheduleDiagnose(doc: vscode.TextDocument): void {
    const key = doc.uri.toString();
    const prev = this.timers.get(key);
    if (prev) {
      clearTimeout(prev);
    }
    this.timers.set(
      key,
      setTimeout(() => {
        this.timers.delete(key);
        this.diagnoseNow(doc);
      }, DIAG_DEBOUNCE_MS)
    );
  }

  private diagnoseNow(doc: vscode.TextDocument): void {
    const controller = this.getController();
    if (!controller || !this.isScriptDocument(doc, controller.projectRoot)) {
      return;
    }

    const cfg = vscode.workspace.getConfiguration('blunder');
    const enabled = cfg.get<boolean>('pathDiagnostics.enabled', true);
    const severityCfg = cfg.get<string>('pathDiagnostics.severity', 'warning');
    const severity: 'warning' | 'information' =
      severityCfg === 'information' ? 'information' : 'warning';

    if (!enabled) {
      this.collection.delete(doc.uri);
      return;
    }

    const dtos = computePathDiagnostics(doc.getText(), controller.index, {
      enabled,
      severity,
    });
    const diags = dtos.map((d) => {
      const range = new vscode.Range(
        doc.positionAt(d.startOffset),
        doc.positionAt(d.endOffset)
      );
      const sev =
        d.severity === 'information'
          ? vscode.DiagnosticSeverity.Information
          : vscode.DiagnosticSeverity.Warning;
      const diag = new vscode.Diagnostic(range, d.message, sev);
      diag.source = 'blunder-paths';
      diag.code = d.code;
      return diag;
    });
    this.collection.set(doc.uri, diags);
  }

  public dispose(): void {
    for (const timer of this.timers.values()) {
      clearTimeout(timer);
    }
    this.timers.clear();
    for (const d of this.disposables) {
      d.dispose();
    }
  }
}

export function registerLanguageProviders(
  context: vscode.ExtensionContext,
  getController: () => WorkspaceIndexController | undefined
): void {
  const completionProvider: vscode.CompletionItemProvider = {
    async provideCompletionItems(doc, position) {
      const controller = getController();
      if (!controller) {
        return undefined;
      }
      await controller.ensureIndexed();
      const items = computeCompletions(
        doc.getText(),
        doc.offsetAt(position),
        controller.index
      );
      if (items.length === 0) {
        return undefined;
      }
      return items.map((dto) => {
        const item = new vscode.CompletionItem(dto.label, toVscodeCompletionKind(dto.kind));
        item.detail = dto.detail;
        if (dto.documentation) {
          item.documentation = new vscode.MarkdownString(dto.documentation);
        }
        item.filterText = dto.filterText;
        item.sortText = dto.sortText;
        item.range = new vscode.Range(
          doc.positionAt(dto.replaceStartOffset),
          doc.positionAt(dto.replaceEndOffset)
        );
        return item;
      });
    },
  };

  const hoverProvider: vscode.HoverProvider = {
    async provideHover(doc, position) {
      const controller = getController();
      if (!controller) {
        return undefined;
      }
      await controller.ensureIndexed();
      const hover = computeHover(doc.getText(), doc.offsetAt(position), controller.index);
      if (!hover) {
        return undefined;
      }
      const range = new vscode.Range(
        doc.positionAt(hover.startOffset),
        doc.positionAt(hover.endOffset)
      );
      return new vscode.Hover(new vscode.MarkdownString(hover.markdown), range);
    },
  };

  const definitionProvider: vscode.DefinitionProvider = {
    async provideDefinition(doc, position) {
      const controller = getController();
      if (!controller) {
        return undefined;
      }
      await controller.ensureIndexed();
      const defs = computeDefinitions(doc.getText(), doc.offsetAt(position), controller.index);
      if (defs.length === 0) {
        return undefined;
      }
      return defs.map(
        (d) => new vscode.Location(vscode.Uri.file(d.fsPath), new vscode.Position(d.line, d.col))
      );
    },
  };

  context.subscriptions.push(
    vscode.languages.registerCompletionItemProvider(CSHARP_SELECTOR, completionProvider, '"', '/', '.'),
    vscode.languages.registerHoverProvider(CSHARP_SELECTOR, hoverProvider),
    vscode.languages.registerDefinitionProvider(CSHARP_SELECTOR, definitionProvider)
  );
}
