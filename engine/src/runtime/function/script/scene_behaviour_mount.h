#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/base/core_export.h"
#include "runtime/core/object/behaviour_id.h"
#include "runtime/core/object/object_id.h"

#include <cstdint>
#include <filesystem>

namespace Blunder {

class DotNetHost;
class Scene;
class SceneInstance;

struct SceneBehaviourPropertySnapshot {
  ObjectId object_id{k_invalid_object_id};
  BehaviourId behaviour_id{k_invalid_behaviour_id};
  eastl::string entity_name;
  eastl::string type_name;
  eastl::string captured_json;
};

struct SceneBehaviourRemountReport {
  uint32_t remounted_count{0};
  uint32_t skipped_count{0};
  eastl::vector<eastl::string> skipped_types;
};

struct SceneScriptsReloadReport {
  bool ok{false};
  bool old_alc_unloaded{true};
  uint32_t remounted_count{0};
  uint32_t skipped_count{0};
  eastl::vector<eastl::string> skipped_types;
  eastl::string error;
};

/// When `host` is running with a game assembly loaded, AttachBehaviour for each
/// null-peer Behaviour slot on bound Objects (list order). When `scene` is
/// non-null, apply each declaration's property bag after attach (bool / number /
/// string fields that exist on the managed type; unknown keys skipped).
BLUNDER_CORE_API void mountSceneBehaviours(SceneInstance& instance,
                                           DotNetHost& host,
                                           const Scene* scene);

/// Captures runtime property bags (JSON) for every mounted Behaviour peer in
/// `instance` before unloading the current game ALC.
BLUNDER_CORE_API eastl::vector<SceneBehaviourPropertySnapshot>
captureSceneBehaviourSnapshots(SceneInstance& instance, DotNetHost& host);

/// Rebinds existing Behaviour slots in `instance` after a reload, preserving
/// exact BehaviourIds and slot order. Removed/unmountable types are logged,
/// skipped gracefully, and recorded in the returned report. Applies fallback
/// declaration/object bags first, then overlays runtime snapshot JSON.
BLUNDER_CORE_API SceneBehaviourRemountReport remountSceneBehaviours(
    SceneInstance& instance, DotNetHost& host, const Scene* scene,
    const eastl::vector<SceneBehaviourPropertySnapshot>& snapshots);

/// End-to-end in-process hot reload: fail-fast validate `game_dll`, capture
/// snapshots from `instance` (if non-null), unload old ALC + load `game_dll`
/// into a fresh collectible ALC, and remount behaviours with preserved values.
BLUNDER_CORE_API SceneScriptsReloadReport reloadRuntimeScriptsInProcess(
    DotNetHost& host, SceneInstance* instance, const Scene* scene,
    const std::filesystem::path& game_dll);

}  // namespace Blunder
