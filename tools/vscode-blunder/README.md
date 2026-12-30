# Blunder Engine VS Code Extension

VS Code support for Blunder Engine C# gameplay scripting projects.

## Features

- **Automatic Project Detection**: Detects `project.blunder`, `project.yaml`, `.blunder/`, and `Scripts/*.csproj` referencing `Blunder.Api`.
- **Engine Discovery & Status Bar Switcher**: Priority order:
  1. `blunder.engineRoot` / `blunder.buildDir` settings
  2. `Blunder.Api` `<HintPath>` / `<ProjectReference>` / `<BlunderEngineDir>` in `Scripts/*.csproj`
  3. `BLUNDER_ENGINE_ROOT` environment variable
- **Non-Destructive Workspace Sync**: Safely updates `Directory.Build.props`, `.vscode/tasks.json`, `.vscode/launch.json`, and `.vscode/extensions.json` without overwriting unrelated user entries.
- **One-Click Build & Test**: Runs `dotnet build` (matching engine staging into `.blunder/scripts_bin`) and `dotnet test` for `Scripts.Tests/*.csproj`.
- **Debugging**:
  - **Blunder: Launch Player & Attach** (builds scripts, launches `engine_player`, attaches `coreclr`)
  - **Blunder: Attach to Running Editor/Player**
- **C# Script Scaffolding**: `Blunder: New C# Behaviour Script` generates a valid `Behaviour` subclass matching `Blunder.Api` conventions.
- **Live Hot Reload**: Connects on demand to the Blunder Editor MCP pipe (`\\.\pipe\blunder-editor-mcp` on Windows, `/tmp/blunder-editor-mcp.sock` on Linux/macOS) with `Content-Length` framing and closes immediately after each RPC so other clients remain unblocked. Falls back to `engine_editor --project-root <project> scripts.reload --build` when the live pipe is unreachable.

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
code --install-extension blunder-vscode-0.1.0.vsix
```

## Settings

| Setting | Default | Description |
| --- | --- | --- |
| `blunder.engineRoot` | `""` | Blunder Engine repository root override. |
| `blunder.buildDir` | `""` | Build directory relative to `engineRoot` (e.g. `build/ninja-debug`) or absolute `bin/<Config>` path. |
| `blunder.autoReloadOnSave` | `false` | Build and reload scripts automatically when saving `.cs` files under `Scripts/`. |
| `blunder.playScene` | `""` | Relative scene path (e.g. `Assets/Scenes/Main.scene.asset`) for Launch Player & Attach. |
| `blunder.mcpPipePath` | `""` | Custom MCP named pipe / Unix socket path override. |
