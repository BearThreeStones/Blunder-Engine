# Testing

First-party tests live under `engine/src/tests/` and are wired with CTest via `engine/src/tests/CMakeLists.txt`.

The Agent environment Completion gate only counts an observed Test run (`ctest` or invoking the test executable). `cmake --build … --target *_test` is a build, not a Test run. Prefer `ctest … --output-on-failure` so success is visible in the command output.

Failure promotion (`/promote`) additionally requires an observed failing Test run and then a passing Test run of the same test name, after that test's source under this directory was edited.

## Run

Default local Windows examples use **`ninja-debug`** (`build/ninja-debug`). `vs2026-debug` (`build/vs2026-debug`, passing `-C Debug`) also remains supported.

```powershell
cmake --build --preset ninja-debug --target classdb_test
.\build\ninja-debug\bin\Debug\classdb_test.exe

# Or, from the build tree:
ctest --test-dir build/ninja-debug/engine/src/tests -R "classdb|variant|object_db|ptrcall|engine_c_abi|dotnet_host|editor_history|scene_soft_delete|editor_commands|authorship_contract|host_observation|headless_host|machine_adapter|editor_launch|player_launch|scene_serializer|scene_index|scene_behaviour|play_" --output-on-failure
```

Tests that only pull ClassDB/Object (not SceneInstance/Vulkan) stay small and do not need `slang.dll`. Prefer `IEntityStore` fakes over linking `SceneInstance` in unit tests.

`scene_soft_delete_test` / `editor_commands_test` / `authorship_contract_test` / `host_observation_test` / `headless_host_test` / `machine_adapter_test` link `SceneInstance` and may need `slang.dll` + `slint_cpp.dll` on `PATH` (e.g. VulkanSDK Bin + `.cmake_deps/slint-build`).

`headless_host_test` covers `--headless` composition (no OS window, Authorship mounted only on Editor, Capture 16:9 without a window). It does **not** boot Vulkan. Real Headless boot (`engine_editor --headless` / `engine_player --headless`) needs the same GPU + `slang.dll` PATH as other render tests.

`editor_launch_test` / `machine_adapter_test` cover CLI/MCP launch parse and dispatch fail-closed codes (no Vulkan). GPU smoke:

```powershell
.\build\ninja-debug\bin\Debug\engine_editor.exe --project-root "<project>" --scene "assets/Scenes/root.scene.asset" diagnose --subject live
.\build\ninja-debug\bin\Debug\engine_editor.exe --mcp --project-root "<project>" --scene "assets/Scenes/root.scene.asset"
.\build\ninja-debug\bin\Debug\engine_editor.exe --mcp-attach
```

## .NET scripting host

Prerequisite: **.NET 10 SDK + runtime** installed (set `DOTNET_ROOT` if CMake cannot find the host pack / `nethost`).

| Target | Focus |
|--------|--------|
| `dotnet_host_test` | Approach A: CoreCLR ScriptHost + fixture game + managed `ProbeBehaviour.Tick` via LoadLibrary’d SHARED `blunder_engine_c` (registered module ABI) |
| `editor_dotnet_host_test` | Editor-style: process ObjectDB + `blunder_native_abi_fill_from_process` + managed Tick (links `blunder_engine_c_static`; no SHARED Object traffic) |
| `scene_serializer_test` | Scene JSON including entity `behaviours` (type / BehaviourId / optional property bag); legacy scenes without the key remain valid |
| `scene_behaviour_instantiate_test` | Load with behaviours: bind Object to EntityId, restore slots/ids, null peers when DotNetHost is not running |
| `scene_behaviour_mount_test` | Load + process ABI + DotNetHost + fixture type → AttachBehaviour / managed Tick (editor-style, like `editor_dotnet_host_test`) |
| `scene_behaviour_export_test` | Export Scene from live instance writes Behaviour list from bound Objects; tombstoned entities stay omitted |

**Behaviour serialization:** Scene entities may declare an ordered `behaviours` array. Instantiation creates/binds an Object only when the list is non-empty, restores BehaviourIds, and advances next-id. Peers mount only when `DotNetHost` is running; offline load must succeed. Export reads type + id from bound Objects (property bag on export may be empty in this MVP). Requires the single-ObjectDB / NativeAbi contract from `unify-script-objectdb` (already on main).

**Single-ObjectDB contract:** Editor and managed ScriptHost/Api share one ObjectDB via a native-registered C-ABI function-pointer table (`RegisterNativeAbi`). The editor fills from process-linked symbols (`blunder_native_abi_fill_from_process`); Approach A tests fill from SHARED module exports (`blunder_native_abi_fill_from_module`). Do not link `blunder_engine_c_static` and LoadLibrary SHARED `blunder_engine_c` for Object traffic in the same process.

**Approach A note (`dotnet_host_test`):** Object create and lifecycle invoke go only through the ScriptHost-staged SHARED DLL (`LoadLibrary` of `bin/<Config>/blunder_engine_c.dll`). The test does not link the C-ABI import library. Do not call `ObjectDB` / `LifecycleDispatch` from that test exe against IDs meant for the SHARED image.

**Host start policy (ADR 0014 / play-mode-ui):** Product **Play Mode** runs `DotNetHost` inside the **Player** process (`engine_player`), not the editor. Edit Mode does **not** auto-start a host for authorship or for the Play toolbar.

| Mode | When DotNetHost starts |
|------|------------------------|
| Player (`EngineHostMode::Player`) | Always at `startSystems` (non-fatal if ScriptHost / game DLL missing) |
| Editor | Only if `BLUNDER_DOTNET_SCRIPTS=1` — **debug / test opt-in**, not product Play |

| Env | Effect |
|-----|--------|
| `BLUNDER_DOTNET_SCRIPTS=1` | Editor-only: start ScriptHost from `Blunder.ScriptHost.dll` beside the editor; if `.blunder/scripts_bin/*.dll` exists, also `loadGameAssembly` (non-fatal on failure). Do **not** set this while using editor Play (would start a second host alongside `engine_player`). |
| unset (default) | Editor leaves `m_dotnet_host` null; Play still works via Player |

`RuntimeGlobalContext` owns `DotNetHost`. Frame loop calls `ObjectDB::forEach` → `LifecycleDispatch::invokeReady` / `invokeTick` when the host is running (Player, or editor with the debug env).

### Play session unit tests

| Target | Focus |
|--------|--------|
| `play_pause_tick_gate_test` | Pause skips Behaviour Tick; Resume clears gate |
| `play_ipc_test` | localhost TCP pause / resume / stop / reload / patch / issue / poses; one socket |
| `play_session_controller_test` | Stopped / Starting / Playing / Paused; spawn lifecycle; `--headless` argv; windowed Play raises `engine_player`; wait-on-poll Play frame; Play Reload capture / no-spawn / Scripts-dirty-warn / no Console-clear; patch send; pose overlay ingest |
| `play_preflight_test` | Dirty-scene decisions + Scripts dirty build gate; Play entry Live GUID vs other open scene |
| `play_reload_scene_test` | Player Reload instantiate-then-swap; keep world on failure |
| `play_authorship_patch_test` | v1 snapshot TRS; unknown address; Transform undo/redo observer; Spawn/delete not v1 |
| `play_pose_preview_test` | Named poses only; overlay world matrix does not dirty History |

```powershell
cmake --build --preset ninja-debug --target editor_dotnet_host_test
.\build\ninja-debug\bin\Debug\editor_dotnet_host_test.exe

cmake --build --preset ninja-debug --target dotnet_host_test
.\build\ninja-debug\bin\Debug\dotnet_host_test.exe

# Play session / IPC / preflight (no CoreCLR required for most):
ctest --test-dir build/ninja-debug/engine/src/tests -R "play_(pause_tick_gate|ipc|session_controller|preflight)|host_observation|headless_host|machine_adapter|editor_launch|player_launch" --output-on-failure

# Debug-only editor host smoke (not product Play):
$env:BLUNDER_DOTNET_SCRIPTS = "1"
.\build\ninja-debug\bin\Debug\engine_editor.exe --project-root "E:/Blunder Projects/Test"
# Confirm log: [DotNetHost] ScriptHost running (+ loaded game assembly when scripts_bin present)
Remove-Item Env:BLUNDER_DOTNET_SCRIPTS
```

### Manual Player CLI

Stage `engine_player` beside ScriptHost (CMake POST_BUILD). From a Project with a saved scene asset:

```powershell
cmake --build --preset ninja-debug --target engine_player
.\build\ninja-debug\bin\Debug\engine_player.exe `
  --project-root "E:/Blunder Projects/Test" `
  --scene "assets/Scenes/pick_test.scene.asset"
# Optional IPC (editor PlaySessionController passes this):
#   --play-ipc 127.0.0.1:<port>
# Smoke exit after N frames: $env:BLUNDER_PLAYER_MAX_FRAMES = "30"
```

Expect log: `[DotNetHost] ScriptHost running` (and game assembly load when `.blunder/scripts_bin` has a project DLL). Closing the window exits the process.

### Deterministic input replay (`engine_player`)

`engine_player` supports deterministic `blunder.input_replay.v1` script playback via CLI flags or environment variables:

| CLI flag | Env var | Notes |
|----------|---------|-------|
| `--replay-script <path>` | `BLUNDER_REPLAY_SCRIPT` | Path to the replay JSON script |
| `--replay-out <dir>` | `BLUNDER_REPLAY_OUT` | Required when a replay script is specified |
| `--replay-fixed-dt <seconds>` | — | Optional override in `(0, 1]` |
| `--replay-capture-source auto\|offscreen\|window` | — | Default: `auto` |
| `--resolution <W>x<H>` | `BLUNDER_PLAYER_RESOLUTION` | Optional viewport/window size override |
| `--save-dir <dir>` | `BLUNDER_SAVE_DIR` | Optional save directory override |
| `--headless` | — | Optional windowless replay run |

```powershell
.\build\ninja-debug\bin\Debug\engine_player.exe `
  --project-root "E:/Blunder Projects/Test" `
  --scene "assets/Scenes/pick_test.scene.asset" `
  --replay-script "<path/to/replay.json>" `
  --replay-out "<path/to/out>" `
  --replay-fixed-dt 0.0166667 `
  --replay-capture-source offscreen
```

Outputs written under `--replay-out`:
- `frames/*.png` (`frames/<id>.png`) — RGBA PNG captures emitted for each scheduled `capture` event.
- `telemetry.ndjson` — newline-delimited JSON emitted on `capture`, `checkpoint`, periodic `sample`, and `end` events (UI screen/cover/paused state, input snapshot, resolved camera, and entity positions/distances).
- `manifest.json` — `blunder.input_replay.v1` run metadata (resolution, timing mode, `fixed_dt`, `capture_source`, and `captures[]` index including `ignore_rects`).

Unit tests (current example `blunder.input_replay.v1` JSON scripts live in `engine/src/tests/input_replay_test.cpp`):

```powershell
cmake --build --preset ninja-debug --target input_replay_test player_launch_test
ctest --test-dir build/ninja-debug/engine/src/tests -R "^(input_replay_test|player_launch_test)$" --output-on-failure
```

## Manual checklist (Play Mode UI)

Use a Project with `Scripts/` scaffold; leave `BLUNDER_DOTNET_SCRIPTS` **unset**. Build `engine_editor` + `engine_player`.

1. **Play → Pause → Resume → Stop** — toolbar Play spawns Player and raises that game view; editor fly camera stays; Pause enabled after IPC `ready`; Pause skips Tick (orbit/render ok); Resume clears; Stop ends session → Stopped.
2. **Close Player window** — process exits; editor returns to Stopped (no hung Starting/Playing).
3. **Dirty scene prompt** — dirty active scene → Play shows Save and Play / Play Last Saved / Cancel; Cancel stays Stopped; Save and Play / Last Saved proceeds to spawn.
4. **Scripts dirty build** — touch a `.cs` under `Scripts/` → Play runs `dotnet build` into `.blunder/scripts_bin`; build fail → stay Stopped with error; success → spawn Player with updated DLL.
5. **Debug host (optional)** — with `BLUNDER_DOTNET_SCRIPTS=1`, editor starts in-process ScriptHost for `editor_dotnet_host_test`-style smoke; Approach A remains `dotnet_host_test`. Not required for product Play.

## Reflection kernel coverage

| Target | Focus |
|--------|--------|
| `classdb_test` | ClassDB register/lookup |
| `variant_test` | Variant kinds |
| `object_db_test` | ObjectId, Scene Tree, Script Peer, lazy Entity via fake store |
| `ptrcall_lifecycle_test` | PtrCall, Variant properties, lifecycle hooks |
| `engine_c_abi_test` | C-ABI smoke (no .NET), including Ready hook registration |

Kernel handoff: Object Behaviour lists and the .NET host MVP are covered by ADR 0011; Reflection kernel closure remains ADR 0005.

## Editor History coverage

| Target | Focus |
|--------|--------|
| `editor_history_test` | DocumentHistory stack, dirty baseline, selection restore |
| `scene_soft_delete_test` | Soft-delete EntityId stability; export omits tombstones |
| `editor_commands_test` | Transform / spawn / soft-delete command undo/redo |
| `authorship_contract_test` | Authorship Query / Op / Diagnose v1 (names, transform Command, Play Issues) |
| `host_observation_test` | Capture 16:9 Scene still (no camera, cache, live vs on-disk pose); Play step dt |
| `headless_host_test` | `--headless` composition (no window/shell); Capture 16:9 without a window |
| `placement_preview_test` | Ground placement, Content Browser drag cursor, Placement Preview visibility |
| `spawn_mesh_primitives_test` | Viewport spawn expands every glTF primitive (not `loadMesh` first-primitive only) |

## Merge CI

Merge CI is the GitHub Actions gate at pull request and `main` push. It is not Completion evidence and not Failure promotion. It has two jobs, and both run on every pull request and `main` push. Both run these Test runs (exact CTest names):

- `classdb_test`
- `variant_test`
- `object_db_test`
- `ptrcall_lifecycle_test`

**Windows** job (check name **`Windows`**) runs on the self-hosted runner labeled `self-hosted`, `Windows`, and `X64`. It configures with the `vs2026-debug` preset from [build.md](build.md) (`-DBLUNDER_CL_MP_COUNT=1`), builds only the ClassDB allowlist targets, then runs:

```powershell
ctest --test-dir build/vs2026-debug/engine/src/tests -C Debug --output-on-failure --no-tests=error `
  -R "^(classdb_test|variant_test|object_db_test|ptrcall_lifecycle_test)$"
```

**Linux** job (check name **`Linux`**) runs on GitHub-hosted `ubuntu-latest`. It uses the GCC / Ninja configure and build from [cursor-cloud.md](cursor-cloud.md), then runs:

```bash
ctest --test-dir build --output-on-failure --no-tests=error \
  -R "^(classdb_test|variant_test|object_db_test|ptrcall_lifecycle_test)$"
```

Do not use the long local `-R` list above in Merge CI. Do not add `dotnet_host`. Workflow: `.github/workflows/merge-ci.yml`. Expanding the allowlist means changing that regex and this section together.

Branch protection on `main` requires the status check **`Linux`**, which is the Linux job's display name. The workflow cannot set that by itself.

## See also

- [cmake.md](cmake.md)
- [build.md](build.md)
- [golden-principles.md](../golden-principles.md)
- [common-tasks.md](common-tasks.md)
- [cursor-cloud.md](cursor-cloud.md)
- `tools/reflection_export/README.md`
