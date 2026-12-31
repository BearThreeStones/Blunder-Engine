# Blunder Engine VS Code Extension

VS Code support for Blunder Engine C# gameplay scripting projects.

## Features

- **Automatic Project Detection**: Detects `project.blunder`, `project.yaml`, `.blunder/`, and `Scripts/*.csproj` referencing `Blunder.Api`.
- **Engine Discovery & Status Bar Switcher**: Priority order:
  1. `blunder.engineRoot` / `blunder.buildDir` settings
  2. `Blunder.Api` `<HintPath>` / `<ProjectReference>` / `<BlunderEngineDir>` in `Scripts/*.csproj`
  3. `BLUNDER_ENGINE_ROOT` environment variable
- **Non-Destructive Workspace Sync**: Safely updates `Directory.Build.props`, `.vscode/tasks.json`, `.vscode/launch.json`, and `.vscode/extensions.json` without overwriting unrelated user entries.
- **Roslyn C# Analyzers & Code Fixes (`Blunder.Analyzers`)**: Automatically wired via `Directory.Build.props` (`<Analyzer Include="$(BlunderAnalyzerDll)" Condition="... and Exists(...)" />`) when syncing the workspace.
- **Asset & Scene Node-Path IntelliSense**: Incremental debounced indexer watching `Assets/`, `Resources/`, `Audio/`, and `.blunder/asset_registry.yaml`, powering Completion, Hover, Go to Definition, and configurable path diagnostics in C# string literals.
- **One-Click Build & Test**: Runs `dotnet build` (matching engine staging into `.blunder/scripts_bin`) and `dotnet test` for `Scripts.Tests/*.csproj`.
- **Debugging**:
  - **Blunder: Launch Player & Attach** (builds scripts, launches `engine_player`, attaches `coreclr`)
  - **Blunder: Attach to Running Editor/Player**
- **C# Script Scaffolding**: `Blunder: New C# Behaviour Script` generates a valid `Behaviour` subclass matching `Blunder.Api` conventions.
- **Live Hot Reload**: Connects on demand to the Blunder Editor MCP pipe (`\\.\pipe\blunder-editor-mcp` on Windows, `/tmp/blunder-editor-mcp.sock` on Linux/macOS) with `Content-Length` framing and closes immediately after each RPC so other clients remain unblocked. Falls back to `engine_editor --project-root <project> scripts.reload --build` when the live pipe is unreachable.

## Roslyn Analyzer Rules (`BLND0001`–`BLND0007`)

| Rule ID | Severity | Summary | Code Fix |
| --- | --- | --- | --- |
| `BLND0001` | Error | Concrete `Behaviour` requires a public parameterless constructor | Add public parameterless constructor |
| `BLND0002` | Error | Concrete `Behaviour` must be public and non-generic | Make Behaviour class public (non-generic) |
| `BLND0003` | Warning | Lifecycle method (`Ready`, `Tick`, `OnMessage`) will not be invoked by ScriptHost | Change to `public override` (when signature matches) |
| `BLND0004` | Warning | Invalid target for `[BehaviourClipName]` attribute | — |
| `BLND0005` | Error | `Message.Send` supports at most 4 arguments | — |
| `BLND0006` | Warning | Do not access `Object` or `BehaviourId` in a `Behaviour` constructor | — |
| `BLND0007` | Warning | Potential collectible `AssemblyLoadContext` pin on hot reload (`AppDomain`/`Console`/`TaskScheduler` global event `+=`, `GCHandle.Alloc`) | — |

## Asset & Scene Node-Path IntelliSense

Supported `Blunder.Api` call sites inside C# files (`{ language: 'csharp', scheme: 'file' }`):

| Kind | APIs | Diagnostic |
| --- | --- | --- |
| Entity | `ObjectHandle.Find`, `WorldContent.ShowLabel(string, ...)`, `Label3D.Show(string, ...)` | `BLND-PATH002` |
| Group | `ObjectHandle.FindObjectsInGroup`, `ObjectHandle.FindFirstInGroup`, `Physics.FindObjectsInGroup`, `IsInGroup`/`AddGroup`/`RemoveGroup` | `BLND-PATH003` (info) |
| Video Asset | `PlayShell.PlayVideo` | `BLND-PATH001` |
| Image Asset | `PlayShell.SetWorldPrompt`, `PlayHud.SetImage` | `BLND-PATH001` (skips `""`) |
| Audio Clip | `PlayShell.PlayClip` | `BLND-PATH004` |
| Animation Clip | `Play`, `SetSlot`, `RequestOneShot`, `FireSameName`, `[BehaviourClipName]` initializer | — |
| Animation State | `Travel`, `Start` | — |
| Asset GUID | `*.AssetGuid = "..."` | — |

Run **Blunder: Reindex Assets & Scenes** (`blunder.reindexProject`) anytime to force a full refresh of the index.

## C# Language Support

Install either `ms-dotnettools.csharp` or `ms-dotnettools.csdevkit` for IntelliSense and `.NET` debugging. The extension intentionally does not declare a hard `extensionDependencies` entry so offline `.vsix` installs continue to succeed.

## Development & Packaging

```bash
npm install
npm run compile
npm test
npm run package
```

Install the generated `.vsix` via **Extensions → ... → Install from VSIX...** or:

```bash
code --install-extension blunder-vscode-0.2.0.vsix
```

## Settings

| Setting | Default | Description |
| --- | --- | --- |
| `blunder.engineRoot` | `""` | Blunder Engine repository root override. |
| `blunder.buildDir` | `""` | Build directory relative to `engineRoot` (e.g. `build/ninja-debug`) or absolute `bin/<Config>` path. |
| `blunder.autoReloadOnSave` | `false` | Build and reload scripts automatically when saving `.cs` files under `Scripts/`. |
| `blunder.playScene` | `""` | Relative scene path (e.g. `Assets/Scenes/Main.scene.asset`) for Launch Player & Attach. |
| `blunder.mcpPipePath` | `""` | Custom MCP named pipe / Unix socket path override. |
| `blunder.analyzers.enabled` | `true` | Wire `Blunder.Analyzers.dll` in `Directory.Build.props` during workspace sync. |
| `blunder.pathDiagnostics.enabled` | `true` | Validate Blunder asset paths, audio keys, and scene entity/group names in C# string literals. |
| `blunder.pathDiagnostics.severity` | `"warning"` | Severity (`"warning"` or `"information"`) for unresolved path diagnostics. |
