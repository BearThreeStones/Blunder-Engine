#include "runtime/function/scene/play_camera_resolve.h"

namespace Blunder {
namespace {
EntityId g_debug_camera_override = k_invalid_entity_id;
}  // namespace

void setDebugCameraOverrideEntityId(EntityId id) {
  g_debug_camera_override = id;
}

EntityId getDebugCameraOverrideEntityId() {
  return g_debug_camera_override;
}

}  // namespace Blunder
