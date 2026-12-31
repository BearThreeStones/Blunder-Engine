import * as fs from 'fs';
import * as path from 'path';
import * as vscode from 'vscode';
import {
  launchPlayerProcess,
  listRunningBlunderProcesses,
  selectPlayScene,
} from './debugSupport';
import {
  discoverEngine,
  enumerateEngineBuilds,
  inspectBinDir,
} from './engineDiscovery';
import { PathDiagnosticsController, registerLanguageProviders } from './languageProviders';
import { pingMcp } from './mcpClient';
import { detectBlunderProject, findBlunderProjectInFolders } from './projectDetection';
import { reloadScripts } from './reloadService';
import { createBehaviourScriptFile, validateCSharpIdentifier } from './scriptTemplate';
import { BlunderStatusBar } from './statusBar';
import type { BlunderProject, EngineInstallation, SourceLocation } from './types';
import { WorkspaceIndexController } from './workspaceIndexController';
import { syncWorkspaceFiles, TASK_LABELS } from './workspaceSync';

const CSHARP_EXTENSION_IDS = ['ms-dotnettools.csharp', 'ms-dotnettools.csdevkit'];

function getConfig(): vscode.WorkspaceConfiguration {
  return vscode.workspace.getConfiguration('blunder');
}

function getMcpOptions(): { pipePath?: string } {
  const custom = getConfig().get<string>('mcpPipePath', '').trim();
  return custom ? { pipePath: custom } : {};
}

function applyDiagnostics(
  collection: vscode.DiagnosticCollection,
  locations: SourceLocation[]
): void {
  collection.clear();
  const grouped = new Map<string, vscode.Diagnostic[]>();
  for (const loc of locations) {
    const uri = vscode.Uri.file(loc.file).toString();
    const list = grouped.get(uri) ?? [];
    const line = Math.max(0, loc.line - 1);
    const col = Math.max(0, loc.column - 1);
    const range = new vscode.Range(line, col, line, col + 1);
    const severity =
      loc.severity === 'error'
        ? vscode.DiagnosticSeverity.Error
        : loc.severity === 'warning'
          ? vscode.DiagnosticSeverity.Warning
          : vscode.DiagnosticSeverity.Information;
    const diag = new vscode.Diagnostic(range, loc.message, severity);
    diag.source = 'blunder';
    if (loc.code) {
      diag.code = loc.code;
    }
    list.push(diag);
    grouped.set(uri, list);
  }
  for (const [uriStr, diags] of grouped) {
    collection.set(vscode.Uri.parse(uriStr), diags);
  }
}

async function promptForCSharpExtensionIfMissing(): Promise<void> {
  const installed = CSHARP_EXTENSION_IDS.some((id) => vscode.extensions.getExtension(id));
  if (installed) {
    return;
  }
  const choice = await vscode.window.showInformationMessage(
    'Blunder Engine recommends installing the C# extension (ms-dotnettools.csharp or ms-dotnettools.csdevkit) for IntelliSense and debugging.',
    'Install C# Extension',
    'Dismiss'
  );
  if (choice === 'Install C# Extension') {
    await vscode.commands.executeCommand(
      'workbench.extensions.installExtension',
      'ms-dotnettools.csharp'
    );
  }
}

async function runNamedTask(label: string): Promise<boolean> {
  const tasks = await vscode.tasks.fetchTasks();
  const target = tasks.find((t) => t.name === label);
  if (!target) {
    vscode.window.showWarningMessage(
      `Task "${label}" not found. Run "Blunder: Sync Workspace" first.`
    );
    return false;
  }
  await vscode.tasks.executeTask(target);
  return true;
}

export function activate(context: vscode.ExtensionContext): void {
  const output = vscode.window.createOutputChannel('Blunder Engine');
  const diagnostics = vscode.languages.createDiagnosticCollection('blunder');
  const statusBar = new BlunderStatusBar();
  context.subscriptions.push(output, diagnostics, statusBar);

  let activeProject: BlunderProject | undefined;
  let activeEngine: EngineInstallation | undefined;
  let manualEngineOverride: EngineInstallation | undefined;
  let indexController: WorkspaceIndexController | undefined;
  let indexUpdateSub: vscode.Disposable | undefined;
  let mcpConnected = false;
  let reloadInFlight = false;

  const pathDiagnostics = new PathDiagnosticsController(() => indexController);
  context.subscriptions.push(pathDiagnostics);
  registerLanguageProviders(context, () => indexController);

  const ensureIndexController = (project: BlunderProject | undefined): WorkspaceIndexController | undefined => {
    if (!project) {
      indexUpdateSub?.dispose();
      indexUpdateSub = undefined;
      indexController?.dispose();
      indexController = undefined;
      pathDiagnostics.diagnoseAllOpen();
      return undefined;
    }
    if (
      indexController &&
      path.resolve(indexController.projectRoot) === path.resolve(project.root)
    ) {
      return indexController;
    }
    indexUpdateSub?.dispose();
    indexController?.dispose();
    indexController = new WorkspaceIndexController(project.root, output);
    indexUpdateSub = indexController.onDidUpdate(() => {
      pathDiagnostics.diagnoseAllOpen();
    });
    void indexController.ensureIndexed();
    return indexController;
  };

  const syncWithAnalyzerHint = (project: BlunderProject, engine: EngineInstallation) => {
    const analyzersEnabled = getConfig().get<boolean>('analyzers.enabled', true);
    const res = syncWorkspaceFiles(project, engine, { analyzersEnabled });
    if (analyzersEnabled && !engine.analyzerDll) {
      const analyzerCsproj = path.join(
        engine.engineRoot,
        'engine',
        'managed',
        'Blunder.Analyzers',
        'Blunder.Analyzers.csproj'
      );
      if (fs.existsSync(analyzerCsproj)) {
        output.appendLine(
          `[analyzer] Blunder.Analyzers.dll not found beside ${engine.binDir}. Build it with: dotnet build "${analyzerCsproj}" -c Release`
        );
      }
    }
    return res;
  };

  const resolveProject = (): BlunderProject | undefined => {
    const folders = (vscode.workspace.workspaceFolders ?? []).map((f) => f.uri.fsPath);
    activeProject = findBlunderProjectInFolders(folders);
    return activeProject;
  };

  const resolveEngine = (): EngineInstallation | undefined => {
    if (manualEngineOverride) {
      activeEngine = manualEngineOverride;
      return activeEngine;
    }
    const cfg = getConfig();
    activeEngine = discoverEngine(activeProject, {
      engineRoot: cfg.get<string>('engineRoot', ''),
      buildDir: cfg.get<string>('buildDir', ''),
    });
    return activeEngine;
  };

  const refreshConnectionStatus = async (): Promise<boolean> => {
    mcpConnected = await pingMcp(getMcpOptions());
    statusBar.update(activeEngine, mcpConnected);
    return mcpConnected;
  };

  const ensureEngineSelected = async (): Promise<EngineInstallation | undefined> => {
    const found = resolveEngine();
    if (found) {
      return found;
    }
    await vscode.commands.executeCommand('blunder.selectEngine');
    return resolveEngine();
  };

  const runBuildAndReload = async (source: string): Promise<void> => {
    const project = resolveProject();
    if (!project) {
      vscode.window.showErrorMessage('No Blunder project detected in the current workspace.');
      return;
    }
    if (reloadInFlight) {
      output.appendLine(`[reload] Skipping overlapping reload triggered by ${source}.`);
      return;
    }
    reloadInFlight = true;
    statusBar.setReloading(true);
    try {
      const engine = resolveEngine();
      output.appendLine(`[reload] Triggered by ${source} (project=${project.name})`);
      const result = await reloadScripts(project, engine, {
        build: true,
        mcpOptions: getMcpOptions(),
      });
      mcpConnected = result.transport === 'mcp';
      statusBar.update(activeEngine, mcpConnected);
      applyDiagnostics(diagnostics, result.diagnostics);

      for (const warn of result.warnings) {
        output.appendLine(`[warning] ${warn}`);
      }
      for (const loc of result.diagnostics) {
        output.appendLine(`${loc.file}:${loc.line}:${loc.column} ${loc.severity} ${loc.code ?? ''}: ${loc.message}`);
      }
      output.appendLine(`[reload] ${result.message}`);

      if (result.ok) {
        if (result.warnings.length > 0) {
          vscode.window.showWarningMessage(result.message);
        } else {
          vscode.window.setStatusBarMessage(result.message, 4000);
        }
      } else {
        output.show(true);
        vscode.window.showErrorMessage(result.message);
      }
    } finally {
      reloadInFlight = false;
      statusBar.setReloading(false);
    }
  };

  // Initial detection
  resolveProject();
  if (activeProject) {
    resolveEngine();
    ensureIndexController(activeProject);
    output.appendLine(
      `[detect] Found Blunder project "${activeProject.name}" (${activeProject.detectionReasons.join(', ')})`
    );
    if (activeEngine) {
      output.appendLine(`[engine] ${activeEngine.binDir} (via ${activeEngine.detail})`);
    }
    statusBar.update(activeEngine, false);
    void refreshConnectionStatus();
    void promptForCSharpExtensionIfMissing();
  }

  // Commands
  context.subscriptions.push(
    {
      dispose: () => {
        indexUpdateSub?.dispose();
        indexController?.dispose();
      },
    },
    vscode.commands.registerCommand('blunder.reindexProject', async () => {
      const project = resolveProject();
      const ctrl = ensureIndexController(project);
      if (!ctrl) {
        vscode.window.showErrorMessage('No Blunder project detected in the current workspace.');
        return;
      }
      await ctrl.reindex();
      vscode.window.setStatusBarMessage(
        `Blunder index updated (${ctrl.index.scenes.size} scenes, ${ctrl.index.assets.size} assets).`,
        4000
      );
    }),
    vscode.commands.registerCommand('blunder.syncWorkspace', async () => {
      const project = resolveProject();
      if (!project) {
        vscode.window.showErrorMessage('No Blunder project detected in the current workspace.');
        return;
      }
      const engine = await ensureEngineSelected();
      if (!engine) {
        vscode.window.showErrorMessage('Unable to locate a Blunder Engine build directory.');
        return;
      }
      const res = syncWithAnalyzerHint(project, engine);
      const count = res.updatedFiles.length;
      const summary =
        count > 0
          ? `Blunder workspace synced (${count} file(s) updated).`
          : 'Blunder workspace is already up to date.';
      output.appendLine(`[sync] ${summary}`);
      for (const f of res.updatedFiles) {
        output.appendLine(`  - ${f}`);
      }
      vscode.window.showInformationMessage(summary);
      statusBar.update(engine, mcpConnected);
    }),

    vscode.commands.registerCommand('blunder.selectEngine', async () => {
      const project = resolveProject();
      const cfg = getConfig();
      const current = resolveEngine();
      const items: Array<vscode.QuickPickItem & { install?: EngineInstallation; browse?: boolean }> = [];

      if (current) {
        for (const build of enumerateEngineBuilds(current.engineRoot)) {
          items.push({
            label: build.label,
            description: `${build.hasEditor ? 'editor' : ''}${build.hasApiDll ? ' api' : ''}`.trim(),
            detail: build.binDir,
            install: {
              engineRoot: build.engineRoot,
              binDir: build.binDir,
              editorExecutable: build.editorExecutable,
              playerExecutable: build.playerExecutable,
              apiDll: build.apiDll,
              source: 'manual',
              detail: 'selected via status bar',
            },
          });
        }
      }

      const envRoot = process.env.BLUNDER_ENGINE_ROOT;
      if (envRoot && (!current || path.resolve(envRoot) !== path.resolve(current.engineRoot))) {
        for (const build of enumerateEngineBuilds(envRoot)) {
          items.push({
            label: `$(globe) ${build.label}`,
            description: 'BLUNDER_ENGINE_ROOT',
            detail: build.binDir,
            install: {
              engineRoot: build.engineRoot,
              binDir: build.binDir,
              editorExecutable: build.editorExecutable,
              playerExecutable: build.playerExecutable,
              apiDll: build.apiDll,
              source: 'env',
              detail: 'BLUNDER_ENGINE_ROOT',
            },
          });
        }
      }

      items.push({
        label: '$(folder-opened) Browse for Engine Root or bin Directory...',
        browse: true,
      });

      const picked = await vscode.window.showQuickPick(items, {
        placeHolder: 'Select Blunder Engine build to use for this workspace',
      });
      if (!picked) {
        return;
      }

      let selected = picked.install;
      if (picked.browse) {
        const uris = await vscode.window.showOpenDialog({
          canSelectFolders: true,
          canSelectFiles: false,
          canSelectMany: false,
          openLabel: 'Select Blunder Engine Folder',
        });
        if (!uris || uris.length === 0) {
          return;
        }
        const chosenDir = uris[0].fsPath;
        const direct = inspectBinDir(chosenDir);
        if (direct) {
          selected = {
            engineRoot: direct.engineRoot,
            binDir: direct.binDir,
            editorExecutable: direct.editorExecutable,
            playerExecutable: direct.playerExecutable,
            apiDll: direct.apiDll,
            source: 'settings',
            detail: 'blunder.buildDir',
          };
        } else {
          const builds = enumerateEngineBuilds(chosenDir);
          if (builds.length === 0) {
            vscode.window.showWarningMessage(
              `No Blunder build artifacts (engine_editor / Blunder.Api.dll) found under ${chosenDir}.`
            );
            return;
          }
          selected = {
            engineRoot: builds[0].engineRoot,
            binDir: builds[0].binDir,
            editorExecutable: builds[0].editorExecutable,
            playerExecutable: builds[0].playerExecutable,
            apiDll: builds[0].apiDll,
            source: 'settings',
            detail: 'blunder.engineRoot',
          };
        }
      }

      if (!selected) {
        return;
      }
      manualEngineOverride = selected;
      activeEngine = selected;
      await cfg.update('engineRoot', selected.engineRoot, vscode.ConfigurationTarget.Workspace);
      const relBin = path.relative(selected.engineRoot, selected.binDir).replace(/\\/g, '/');
      await cfg.update(
        'buildDir',
        relBin && !relBin.startsWith('..') ? relBin : selected.binDir,
        vscode.ConfigurationTarget.Workspace
      );
      if (project) {
        syncWithAnalyzerHint(project, selected);
      }
      await refreshConnectionStatus();
      vscode.window.showInformationMessage(`Active Blunder build set to: ${selected.binDir}`);
    }),

    vscode.commands.registerCommand('blunder.buildScripts', async () => {
      const project = resolveProject();
      const engine = await ensureEngineSelected();
      if (project && engine) {
        syncWithAnalyzerHint(project, engine);
      }
      await runNamedTask(TASK_LABELS.build);
    }),

    vscode.commands.registerCommand('blunder.testScripts', async () => {
      const project = resolveProject();
      if (!project?.scriptsTestsCsproj) {
        vscode.window.showWarningMessage('No Scripts.Tests/*.csproj found in this project.');
        return;
      }
      const engine = await ensureEngineSelected();
      if (engine) {
        syncWithAnalyzerHint(project, engine);
      }
      await runNamedTask(TASK_LABELS.test);
    }),

    vscode.commands.registerCommand('blunder.buildAndReload', async () => {
      await runBuildAndReload('command');
    }),

    vscode.commands.registerCommand('blunder.newBehaviourScript', async () => {
      const project = resolveProject();
      if (!project) {
        vscode.window.showErrorMessage('No Blunder project detected in the current workspace.');
        return;
      }
      const scriptsDir = project.scriptsDir ?? path.join(project.root, 'Scripts');
      const name = await vscode.window.showInputBox({
        prompt: 'Enter C# Behaviour class name (without .cs)',
        placeHolder: 'PlayerController',
        validateInput: (val) => validateCSharpIdentifier(val),
      });
      if (!name) {
        return;
      }
      try {
        const created = createBehaviourScriptFile(scriptsDir, name, project.rootNamespace);
        const doc = await vscode.workspace.openTextDocument(created.filePath);
        await vscode.window.showTextDocument(doc);
      } catch (err) {
        vscode.window.showErrorMessage(err instanceof Error ? err.message : String(err));
      }
    }),

    vscode.commands.registerCommand('blunder.launchPlayerAndGetPid', async () => {
      const project = resolveProject();
      if (!project) {
        vscode.window.showErrorMessage('No Blunder project detected.');
        return undefined;
      }
      const engine = await ensureEngineSelected();
      if (!engine?.playerExecutable) {
        vscode.window.showErrorMessage('engine_player executable not found in the active build.');
        return undefined;
      }
      const configuredScene = getConfig().get<string>('playScene', '');
      let scenePath = selectPlayScene(project, configuredScene);
      if (!scenePath) {
        vscode.window.showErrorMessage(
          'No scene asset found under Assets/Scenes/. Configure blunder.playScene.'
        );
        return undefined;
      }
      if (!configuredScene && project.scenes.length > 1) {
        const picked = await vscode.window.showQuickPick(project.scenes, {
          placeHolder: 'Select scene to launch in engine_player',
        });
        if (!picked) {
          return undefined;
        }
        scenePath = picked;
      }
      try {
        const pid = launchPlayerProcess(project, engine, scenePath);
        output.appendLine(`[debug] Launched engine_player (pid=${pid}, scene=${scenePath})`);
        return String(pid);
      } catch (err) {
        vscode.window.showErrorMessage(err instanceof Error ? err.message : String(err));
        return undefined;
      }
    }),

    vscode.commands.registerCommand('blunder.pickEngineProcess', async () => {
      const processes = await listRunningBlunderProcesses();
      if (processes.length === 0) {
        vscode.window.showWarningMessage(
          'No running engine_editor or engine_player processes found.'
        );
        return undefined;
      }
      if (processes.length === 1) {
        return String(processes[0].pid);
      }
      const picked = await vscode.window.showQuickPick(
        processes.map((p) => ({
          label: `${p.name} (PID ${p.pid})`,
          detail: p.commandLine,
          pid: p.pid,
        })),
        { placeHolder: 'Select Blunder Editor or Player process to attach' }
      );
      return picked ? String(picked.pid) : undefined;
    })
  );

  // Auto-reload on save (disabled by default)
  context.subscriptions.push(
    vscode.workspace.onDidSaveTextDocument((doc) => {
      if (!getConfig().get<boolean>('autoReloadOnSave', false)) {
        return;
      }
      const project = activeProject ?? resolveProject();
      if (!project) {
        return;
      }
      const fsPath = doc.uri.fsPath;
      if (!fsPath.toLowerCase().endsWith('.cs')) {
        return;
      }
      const scriptsDir = project.scriptsDir ?? path.join(project.root, 'Scripts');
      const rel = path.relative(scriptsDir, fsPath);
      if (rel.startsWith('..') || path.isAbsolute(rel)) {
        return;
      }
      void runBuildAndReload(`save:${path.basename(fsPath)}`);
    })
  );

  // Re-evaluate engine settings when configuration or workspace folders change
  context.subscriptions.push(
    vscode.workspace.onDidChangeConfiguration((e) => {
      if (
        e.affectsConfiguration('blunder.engineRoot') ||
        e.affectsConfiguration('blunder.buildDir') ||
        e.affectsConfiguration('blunder.mcpPipePath')
      ) {
        manualEngineOverride = undefined;
        resolveEngine();
        void refreshConnectionStatus();
      }
    }),
    vscode.workspace.onDidChangeWorkspaceFolders(() => {
      const detected = resolveProject();
      ensureIndexController(detected);
      if (detected) {
        resolveEngine();
        void refreshConnectionStatus();
      }
    })
  );

  // Expose lightweight probe for tests if needed.
  void detectBlunderProject;
}

export function deactivate(): void {
  // All disposables are cleaned up via ExtensionContext.subscriptions.
}
