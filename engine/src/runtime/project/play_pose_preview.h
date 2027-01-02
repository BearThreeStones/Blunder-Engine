#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"
#include "EASTL/unordered_map.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/project/play_ipc.h"

namespace Blunder {

class SceneInstance;
class SceneSystem;

struct PlayPoseLocalTrs {
  float t[3]{0.f, 0.f, 0.f};
  float r[4]{0.f, 0.f, 0.f, 1.f};
  float s[3]{1.f, 1.f, 1.f};
};

using PlayPoseOverlayMap = eastl::unordered_map<eastl::string, PlayPoseLocalTrs>;

/// Named Play-entry entities only (omit unnamed runtime spawns).
BLUNDER_CORE_API void collectPlayPoses(const SceneInstance& scene, PlayIpcPosesRecord& out);
/// Play-IPC path: first snapshot sends cameras / CCTs / skinned meshes, then
/// only named entities whose local TRS changed. A large test scene is ~10k names; sending
/// all of them every frame was ~1.5 MB of JSON and ~200 ms outside the tick.
BLUNDER_CORE_API void collectChangedPlayPoses(const SceneInstance& scene, PlayIpcPosesRecord& out);
BLUNDER_CORE_API void collectPlayPosesFromActiveScene(const SceneSystem* scenes,
                                                      PlayIpcPosesRecord& out);

/// Viewport gather: overlay local TRS by entity name. Null/empty overlay uses
/// the instance world cache (Live). Does not write SceneInstance.
BLUNDER_CORE_API Mat4 worldMatrixWithPlayPoseOverlay(const SceneInstance& scene, EntityId id,
                                                     const PlayPoseOverlayMap* overlay);

/// Copy a named Play pose onto Query fields. Returns false when the name is
/// missing from the overlay (caller keeps Live authored TRS).
BLUNDER_CORE_API bool applyNamedPlayPose(const PlayPoseOverlayMap& overlay, const eastl::string& name,
                                         Vec3& position, Quat& rotation, Vec3& scale);

}  // namespace Blunder
