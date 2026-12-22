---
trigger: model_decision
description: Windows CMake/Ninja/sccache build defaults, safe parallel job cap, C3859/commit-space guardrails, and cross-worktree cache reuse for Blunder-Engine. Apply whenever configuring, building, or running tests on Windows.
---

# Windows Build Rules (Ninja + sccache)

1. **Default presets**: Use **`ninja-debug`** and **`ninja-release`** (binary dirs `build/ninja-debug`, `build/ninja-release`) for CLI and worktree builds. Keep **`vs2026-debug`** / **`vs2026-release`** for Visual Studio IDE / F5 / Merge CI.
2. **Environment bootstrap**: Run Ninja configure/build commands through `scripts/vs2026-env.ps1` (or inside Developer PowerShell for VS 2026) so `cl.exe`, `cmake.exe`, and `ninja.exe` are on `PATH`:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --preset ninja-debug
   powershell -NoProfile -ExecutionPolicy Bypass -File scripts/vs2026-env.ps1 -- cmake --build --preset ninja-debug --target <target>
   ```
3. **Parallel job count & C3859 guardrails**:
   - Default is **`-j 4`** (baked into `buildPresets[].jobs: 4`) with `CMAKE_JOB_POOLS=link_pool=2`.
   - Before compiling, check running `cmake` / `MSBuild` / `cl` processes and Windows free commit (`FreeVirtualMemory`).
   - Drop to **`-j 2`** if another worker is compiling or free commit `< 10 GB`.
   - Drop to **`-j 1`** if `C3859` / `C1060` / `C1076` appears or free commit `< 5 GB`.
   - Only raise to `-j 6` on an idle solo machine with `> 15 GB` free commit and active `sccache`.
4. **Never place caches on `C:`**: Cache discovery prefers explicit env overrides (`SCCACHE_DIR`, `BLUNDER_DEPS_CACHE_DIR`, `SCCACHE_BIN`, or `BLUNDER_WT_CACHE`), otherwise uses the first existing of `E:\wt\cache` and `D:\wt\cache`, and never defaults onto `C:`. Keep `SCCACHE_BASEDIRS_GIT_ROOT=true`; `scripts/vs2026-env.ps1` sets these defaults at process level only.
5. **MSVC flags under Ninja**: Never pass `/MP`, `/Zi`, or `/ZI`. Debug info must remain `/Z7` (`CMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded`). Do not re-enable PCH when `sccache` is active (`BLUNDER_DISABLE_PCH_WITH_SCCACHE=ON`).
6. **Tests & cache diagnostics**:
   - Run CTest via `ctest --test-dir build/ninja-debug/engine/src/tests --output-on-failure -R "<regex>"`.
   - Inspect compiler cache hits with `sccache --show-stats`.
