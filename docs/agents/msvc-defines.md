# Compiler Defines (MSVC)

- `NOMINMAX` - Disables Windows min/max macros
- `WIN32_LEAN_AND_MEAN` - Minimal Windows headers
- `_CRT_SECURE_NO_WARNINGS` - Suppress CRT warnings
- `/MP` - Multi-processor build (**Visual Studio generator only**, controlled via `CL_MPCount` / `BLUNDER_CL_MP_COUNT`; **disabled under Ninja**, where parallelism is controlled by `-j`)
- `/Z7` - Embedded debug info (`CMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded` for `Debug` and `RelWithDebInfo` across both `C` and `CXX`, avoiding `/Zi` PDB lock contention and enabling `sccache`)

## See also

- [build.md](build.md)
- [code-style.md](code-style.md)
- [cmake/compiler.cmake](../../cmake/compiler.cmake)
