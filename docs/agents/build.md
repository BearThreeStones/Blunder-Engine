# Build Commands

Default fast Windows CLI / worktree builds use **Ninja + sccache** (`ninja-debug`, `ninja-release`). Visual Studio IDE / F5 / Merge CI continue to use `vs2026-debug` / `vs2026-release`.

## Ninja (default fast CLI & worktrees)

Run from a **Developer PowerShell for VS 2026**, or wrap any command with `scripts/vs2026-env.ps1` from plain PowerShell:

```powershell
# Configure (CMake 4.x + Ninja bundled with VS 2026)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --preset ninja-debug
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --preset ninja-release

# Build Debug / Release (preset default: -j 4, link_pool=2)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-release

# Build specific targets
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug --target engine_editor
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug --target engine_player

# After changing engine/3rdparty/slint (fork branch), rebuild Slint before the editor:
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug --target slint_cpp
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug --target engine_editor

# Run editor (binaries still stage into bin/<Config>/)
./build/ninja-debug/bin/Debug/engine_editor.exe

# Debug builds open E:/Blunder Projects/Test by default (BLUNDER_DEFAULT_PROJECT_ROOT).
# Override:
# cmake --preset ninja-debug -DBLUNDER_DEFAULT_PROJECT_ROOT="E:/Blunder Projects/Other"
# Or at launch: engine_editor.exe --project-root "E:/Blunder Projects/Other"
# Default scene under that Project is assets/Scenes/pick_test.scene.asset; override:
# set BLUNDER_STARTUP_SCENE=assets/Scenes/root.scene.asset
```

## Visual Studio IDE / F5 (`vs2026-debug` / `vs2026-release`)

Visual Studio presets remain fully supported for IDE debugging (`.sln`, F5), and Merge CI continues to use `vs2026-debug`:

```bash
# Configure (use Developer PowerShell for VS 2026 for bundled CMake 4.x)
cmake --preset vs2026-debug
cmake --preset vs2026-release

# Build Debug / Release
cmake --build build/vs2026-debug --config Debug
cmake --build build/vs2026-release --config Release

# Or use build presets
cmake --build --preset vs2026-debug
cmake --build --preset vs2026-release

# Open in Visual Studio
start build/vs2026-debug/BlunderEngine.sln
```

Switching between `vs2026-*` and `ninja-*` in the same worktree is safe: `CMakeLists.txt` detects `CMAKE_GENERATOR` mismatches in `.cmake_deps/*-subbuild/CMakeCache.txt` and refreshes stale subbuild/build dirs while keeping downloaded sources.

## Compiler Cache (`sccache`) & Worktree Reuse

Under Ninja, `cmake/compiler.cmake` auto-detects `sccache` (`BLUNDER_USE_SCCACHE=AUTO` | `ON` | `OFF`), wires `CMAKE_C_COMPILER_LAUNCHER` / `CMAKE_CXX_COMPILER_LAUNCHER`, sets `CMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded` (`/Z7`) for Debug & RelWithDebInfo, and disables PCH (`BLUNDER_DISABLE_PCH_WITH_SCCACHE=ON`) so MSVC translation units are cacheable across worktrees and PCH virtual-memory reservations (root cause of `C3859`) are eliminated.

- **Never place caches on `C:`.** Use a non-`C:` shared cache root. Discovery prefers explicit env overrides (`SCCACHE_DIR`, `BLUNDER_DEPS_CACHE_DIR`, `SCCACHE_BIN`, or a single `BLUNDER_WT_CACHE` root), otherwise uses the first existing of `E:\wt\cache` and `D:\wt\cache`, and never defaults onto `C:`. In `cmake/compiler.cmake`, if `SCCACHE_DIR` is unset it falls back to the first existing of `E:/wt/cache/sccache` and `D:/wt/cache/sccache`; if still unset or resolving onto `C:`, `AUTO` disables `sccache` and `ON` fails configuration. Disabling `sccache` (via `BLUNDER_USE_SCCACHE=OFF` or unusable config) clears any cached launcher and `CMAKE_DISABLE_PRECOMPILE_HEADERS` entries that the project set.
- `scripts/vs2026-env.ps1` prepends `SCCACHE_BIN` (if set) and `<cacheRoot>\bin` (if present) to `PATH`, sets `SCCACHE_BASEDIRS` to the current worktree root (parent of `scripts/`) and `SCCACHE_BASEDIRS_GIT_ROOT=true`, and applies `SCCACHE_DIR`, `SCCACHE_CACHE_SIZE` (`20G`), and `BLUNDER_DEPS_CACHE_DIR` whenever a non-`C:` cache root (including `E:\wt\cache` and `D:\wt\cache`) is resolved — all at **process level only** when those variables are unset.
- `ninja-base` sets `SCCACHE_BASEDIRS_GIT_ROOT=true` and `SCCACHE_BASEDIRS=${sourceDir}` for `cmake --preset`, but `cmake --build --preset` does not reliably retain `CMakePresets.json` environment entries. Always run both configure and build commands through `scripts/vs2026-env.ps1` so different Git worktrees reliably share cache keys with `SCCACHE_BASEDIRS` set to the current worktree.
- Debug `.pdb` files for executables are still produced by `link.exe /DEBUG` from `/Z7` `.obj` files.
- Check cache hit stats with:
  ```powershell
  sccache --show-stats
  ```
- **Shared read-only deps cache (`BLUNDER_DEPS_CACHE_DIR`)**: Optional env/CMake var (e.g. `E:\wt\cache\deps` or `D:\wt\cache\deps`). Do **not** share `FETCHCONTENT_BASE_DIR` directly across concurrent worktrees. When `BLUNDER_DEPS_CACHE_DIR` is set, CMake reuses:
  - `skia-binaries-cache/skia-binaries-*.tar.gz` (`cmake/ensure_skia_binaries.cmake`, atomic temp-then-rename download)
  - `slang_sdk-<version>/` (`cmake/slang.cmake`)
  - `yaml-cpp-0.8.0/` (`cmake/yaml_cpp.cmake`, read-only `SOURCE_DIR`)
  - `meshoptimizer-v0.24/` (`cmake/meshoptimizer.cmake`, read-only `SOURCE_DIR`)

## Play Mode (`engine_player`)

Product Play Mode is a **separate Player process** (ADR 0014), not an in-editor DotNetHost. The editor’s Play toolbar spawns sibling `engine_player` with `--project-root`, `--scene`, and `--play-ipc`. Edit Mode does not auto-start CoreCLR; `BLUNDER_DOTNET_SCRIPTS=1` is debug/test only (see [testing.md](testing.md)).

```powershell
# Build Player (POST_BUILD stages ScriptHost / Api / nethost beside the exe)
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug --target engine_player

# Manual run (no editor):
.\build\ninja-debug\bin\Debug\engine_player.exe `
  --project-root "<ProjectRoot>" `
  --scene "assets/Scenes/<entry>.scene.asset"

# From the editor: open a Project, use Play / Pause / Stop (requires engine_player
# next to the editor in bin/<Config>/; building engine_editor also builds the player).
```

Play session automated coverage: `play_ipc_test`, `play_session_controller_test`, `play_preflight_test`, `play_pause_tick_gate_test` (see [testing.md](testing.md)).

## CPU requirements (Windows)

MSVC engine targets (e.g. `blunder_engine_core`) are built with `/arch:AVX2` so GLM can use AVX2 matrix/vector intrinsics. The editor requires an **x64 CPU with AVX2** (roughly Intel Haswell 2013+ or AMD Excavator 2015+). Pre-AVX2 hardware will not run Windows editor binaries from this configuration.

Linux GCC builds use `GLM_FORCE_INTRINSICS` without the MSVC `/arch:AVX2` flag; SIMD level follows the compiler's default x86_64 ISA.

## MSVC memory (C3859 / C1076)

**Do not trust “page file 20GB” alone.** What matters for `cl.exe` is Windows **commit free** (`FreeVirtualMemory`). A 32 GB machine can show plenty of free **physical** RAM while free **commit** is low — that is enough to trip `C3859`.

Check free RAM and free commit before raising parallelism:

```powershell
Get-CimInstance Win32_OperatingSystem | Select-Object `
  @{N='FreeRAM_GB';E={[math]::Round($_.FreePhysicalMemory/1MB,2)}}, `
  @{N='FreeCommit_GB';E={[math]::Round($_.FreeVirtualMemory/1MB,2)}}
```

- **Ninja step-down ladder** (no reconfigure needed):
  - Default: **`-j 4`** (with `link_pool=2` capping concurrent `link.exe` spikes).
  - If another worker is compiling (`cmake`/`MSBuild`/`cl`) or `FreeCommit_GB < 10`: pass **`-j 2`**.
  - If `C3859` / `C1060` / `C1076` appears or `FreeCommit_GB < 5`: pass **`-j 1`**.
  - Solo-machine opt-in when `sccache` is active (PCH off), no other worker is building, and `FreeCommit_GB > 15`: **`-j 6`**.
  - Per-shell override: `$env:CMAKE_BUILD_PARALLEL_LEVEL = "2"`.
- **Visual Studio generator**: bare `/MP` / `/MP2` becomes `<MultiProcessorCompilation>true` **without a worker cap** (all cores). Blunder sets `CL_MPCount` via `CMAKE_VS_GLOBALS` instead (`BLUNDER_CL_MP_COUNT`, default `1`).

```powershell
# Ninja fallback
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug -j 2 --target engine_editor
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug -j 1 --target engine_editor

# Visual Studio fallback: single-worker compile + single MSBuild node
cmake --preset vs2026-debug -DBLUNDER_CL_MP_COUNT=1
cmake --build build/vs2026-debug --config Debug --target engine_editor -- /m:1 /p:CL_MPCount=1
```

In Task Manager → Performance → Memory, check **Committed** (已提交) near the limit — not only “In use” / page-file size. Close other heavy apps (extra Cursor windows, second VS) if Committed stays high.

## See also

- [CMakePresets.json](../../CMakePresets.json)
- [scripts/vs2026-env.ps1](../../scripts/vs2026-env.ps1)
- [cursor-cloud.md](cursor-cloud.md) — Linux / cloud agent build
- [slint-fork.md](slint-fork.md) — rebuild `slint_cpp` after submodule changes
- [testing.md](testing.md)
