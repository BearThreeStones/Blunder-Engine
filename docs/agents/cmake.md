# CMake Conventions

## Primary Targets

| Target | Type | Defined in |
|--------|------|------------|
| `blunder_engine_core` | `SHARED` | `engine/src/runtime/CMakeLists.txt` |
| `blunder_runtime_pch` | `STATIC` | `engine/src/runtime/CMakeLists.txt` |
| `blunder_engine_c` | `SHARED` | `engine/src/runtime/CMakeLists.txt` |
| `engine_editor_core` | `STATIC` | `engine/src/editor/CMakeLists.txt` |
| `engine_editor` | Executable | `engine/src/editor/CMakeLists.txt` |
| `engine_player` | Executable | `engine/src/player/CMakeLists.txt` |
| `asset_compiler` | Executable | `engine/src/tools/CMakeLists.txt` |
| `se_world_flatten` | Executable | `engine/src/tools/CMakeLists.txt` |
| `slint_binding_gen` | Executable | `engine/src/tools/CMakeLists.txt` |

## Adding Source Files

```cmake
add_library(blunder_engine_core SHARED
    engine.cpp
    "platform/input/gameplay_input.cpp"
)
```

## Linking

- `PUBLIC`: Dependencies in public headers
- `PRIVATE`: Internal implementation only

```cmake
target_link_libraries(blunder_engine_core
    PUBLIC
        blunder_eastl_interface
        glm
        blunder_fixed_math
        Vulkan::Vulkan
        vma
        Slint::Slint
        SDL3::SDL3
        # Invariant: never call spdlog::* directly outside blunder_engine_core
        # (static spdlog keeps a per-DSO registry instance; use LogSystem).
        spdlog
    PRIVATE
        $<LINK_LIBRARY:WHOLE_ARCHIVE,EASTL>
        Recast
        Detour
        DetourCrowd
        DetourTileCache
        cgltf
        assimp
        stb
        slang::slang
        yaml-cpp
        meshoptimizer
)
```

## Adding a New System

1. Create header/source in `engine/src/runtime/function/<system>/`
2. Add `eastl::shared_ptr<YourSystem>` (or `eastl::unique_ptr<YourSystem>`) to `RuntimeGlobalContext`
3. Initialize in `startSystems()`, cleanup in `shutdownSystems()`
4. Add files to `engine/src/runtime/CMakeLists.txt`

## See also

- [structure.md](structure.md)
- [build.md](build.md)
- [design-docs/architecture.md](../design-docs/architecture.md)
- [golden-principles.md](../golden-principles.md)
