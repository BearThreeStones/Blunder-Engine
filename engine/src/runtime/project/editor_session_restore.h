#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"
#include "EASTL/string_view.h"

#include "runtime/function/ui/docking/dock_layout_snapshot.h"

#include <filesystem>

namespace Blunder {

class AssetRegistry;
class DockManager;
class FileSystem;

inline constexpr const char* k_editor_session_restore_relative =
    ".blunder/editor_session_restore.yaml";

inline constexpr int k_editor_session_restore_version = 1;

struct EditorSessionRestoreRecord {
  int version{k_editor_session_restore_version};
  eastl::string last_live_guid;
  bool has_dock{false};
  DockLayoutSnapshot dock;
};

/// Windowed Editor Session Live open order (no adapters): `--scene`, then a
/// GUID that still resolves, then env startup, then `project_startup_scene`
/// (from `project.blunder` `startup_scene` when that file exists), then the
/// compiled default (or empty scene if none exists).
BLUNDER_CORE_API eastl::string resolveWindowedLiveScenePath(
    eastl::string_view cli_scene, eastl::string_view remembered_guid,
    eastl::string_view guid_resolved_path, eastl::string_view env_startup,
    eastl::string_view compiled_default,
    eastl::string_view project_startup_scene = {});

/// Returns `project.blunder`'s configured `startup_scene` when that file exists
/// in the Project; otherwise logs a warning (if configured but missing) and
/// returns empty.
BLUNDER_CORE_API eastl::string projectStartupScenePathIfExists(
    const FileSystem& file_system);

BLUNDER_CORE_API bool loadEditorSessionRestore(const std::filesystem::path& path,
                              EditorSessionRestoreRecord& out);
BLUNDER_CORE_API bool saveEditorSessionRestore(const std::filesystem::path& path,
                              const EditorSessionRestoreRecord& record);

BLUNDER_CORE_API std::filesystem::path editorSessionRestorePath(const FileSystem& file_system);

BLUNDER_CORE_API bool loadProjectEditorSessionRestore(const FileSystem& file_system,
                                     EditorSessionRestoreRecord& out);

/// Merges GUID and/or dock into the on-disk record (last-write wins).
BLUNDER_CORE_API bool persistEditorSessionRestore(FileSystem& file_system,
                                 const eastl::string* last_live_guid,
                                 const DockLayoutSnapshot* dock);

BLUNDER_CORE_API bool editorSessionRestoreEnabled();

BLUNDER_CORE_API void rememberEditorSessionLiveScenePath(const eastl::string& virtual_path);
BLUNDER_CORE_API void persistEditorSessionDockLayout(DockManager& dock_manager);

BLUNDER_CORE_API eastl::string resolveGuidToScenePath(const AssetRegistry* registry,
                                     eastl::string_view guid);

}  // namespace Blunder
