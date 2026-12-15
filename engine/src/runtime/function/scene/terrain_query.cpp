#include "runtime/function/scene/terrain_query.h"

#include "runtime/function/global/global_context.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

TerrainKind probeTerrain(SceneInstance& scene, const Vec3& position) {
  PhysicsManager* physics = g_runtime_global_context.m_physics_manager.get();
  if (physics == nullptr) {
    return TerrainKind::None;
  }
  PhysicsSceneHit hit{};
  const Vec3 origin = position + Vec3(0.0f, 0.0f, kTerrainRayLift);
  const Vec3 down(0.0f, 0.0f, -1.0f);
  // Prefer Godot Layer 5 (mask 16) so solid geometry never occludes terrain areas.
  if (physics->raycast(scene, origin, down, kTerrainRayLength, kTerrainAreaLayerMask,
                       true, hit) &&
      hit.hit && hit.is_area) {
    return terrainKindFromGroups(hit.groups);
  }
  if (!physics->raycast(scene, origin, down, kTerrainRayLength, 0xFFFFFFFFu, true, hit) ||
      !hit.hit || !hit.is_area) {
    return TerrainKind::None;
  }
  return terrainKindFromGroups(hit.groups);
}

}  // namespace Blunder
