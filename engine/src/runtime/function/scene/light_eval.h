#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/light_component.h"

namespace Blunder {

class SceneInstance;

constexpr size_t k_max_evaluated_lights_per_mesh = 8;
constexpr size_t k_max_deferred_light_list = 32;

struct EvaluatedLight final {
  EntityId entity_id{k_invalid_entity_id};
  LightType type{LightType::directional};
  LightContribution contribution{LightContribution::illuminateAndShadows};
  Vec3 world_position{0.0f};
  Vec3 world_emit{0.0f, 0.0f, -1.0f};
  Vec3 world_axis_x{1.0f, 0.0f, 0.0f};
  Vec3 color_times_intensity{1.0f};
  float range{10.0f};
  float inner_cone_degrees{0.0f};
  float outer_cone_degrees{45.0f};
  float width{1.0f};
  float height{1.0f};
  float volumetric_fog_energy{1.0f};
  float shadow_blur{1.0f};
  float angular_distance{0.0f};
};

/// One place decides mesh unit scale. Overlays, fog, shadows and shading all
/// read it here; three private copies of this predicate is how metre-authored
/// ranges ended up compared against centimetre distances.
BLUNDER_CORE_API bool sceneIsCentimetreWorld(const SceneInstance& scene);
/// Overlay: mesh *vertex* AABB can be centimetre even when scene world bounds
/// were never set (or were Unique metres). Drawn Sponza is this, not Unique world.
BLUNDER_CORE_API bool sceneDrawnMeshIsCentimetre(const SceneInstance& scene);
BLUNDER_CORE_API float sceneWorldUnitsPerMetre(const SceneInstance& scene);

/// Punctual `range`, area extent and the `1/d^2` term are authored in metres but
/// shaded against world-space distances. Convert the lengths and let intensity
/// carry the square so `1/d_world^2 * intensity` still equals `1/d_metre^2`.
/// Directional light has neither range nor falloff, so it is left alone.
BLUNDER_CORE_API void scaleEvaluatedLightToWorldUnits(
    EvaluatedLight& light, float world_units_per_metre);

BLUNDER_CORE_API Vec3 lightWorldEmit(const Mat4& world);
BLUNDER_CORE_API Vec3 lightWorldAxisX(const Mat4& world);
BLUNDER_CORE_API Vec3 lightShadingL(LightType type, const Vec3& world_emit,
                                    const Vec3& world_position,
                                    const Vec3& surface_position);
BLUNDER_CORE_API float punctualRangeAttenuation(float distance, float range);

BLUNDER_CORE_API bool lightLinkingAffects(const LightComponent& light,
                                          EntityId mesh_id);
BLUNDER_CORE_API bool lightContributionIsNoOpThisSlice(
    const LightComponent& light);
BLUNDER_CORE_API bool lightIsEvaluationCandidate(const LightComponent& light,
                                                 EntityId mesh_id);

BLUNDER_CORE_API void fillEvaluatedLight(EntityId entity_id,
                                         const LightComponent& light,
                                         const Mat4& world,
                                         EvaluatedLight& out_light);

BLUNDER_CORE_API size_t gatherLightsForMesh(const SceneInstance& scene,
                                            EntityId mesh_id,
                                            EvaluatedLight* out_lights,
                                            size_t out_capacity);

/// Point and spot lights farther than `range` (plus 1 m) from `camera` are
/// dropped. Directional and area lights are not distance-culled. A null camera
/// keeps every candidate.
BLUNDER_CORE_API bool punctualLightReachesCamera(const Vec3& light_position,
                                                 float range_world,
                                                 const Vec3& camera_position);

BLUNDER_CORE_API size_t buildDeferredLightList(
    const SceneInstance& scene, EvaluatedLight* out_lights, size_t out_capacity,
    const Vec3* camera_position = nullptr);

/// Directional/area only, filtered before `out_capacity` (fullscreen deferred UBO).
BLUNDER_CORE_API size_t buildDeferredFullscreenLightList(
    const SceneInstance& scene, EvaluatedLight* out_lights,
    size_t out_capacity);

BLUNDER_CORE_API size_t evaluateLightsForReceiver(
    const SceneInstance& scene, EntityId mesh_id, const EvaluatedLight* list,
    size_t list_count, EvaluatedLight* out_lights, size_t out_capacity);

/// Batch equivalent of `gatherLightsForMesh()` + bit-masking against
/// `scene_lights[0..scene_light_count-1]` (up to 32 lights, capped at
/// `k_max_evaluated_lights_per_mesh` per receiver).
/// Runs O(receivers + lights) when no linked lights precede the cap.
BLUNDER_CORE_API void buildGatherLightMasks(
    const SceneInstance& scene, const EvaluatedLight* scene_lights,
    size_t scene_light_count, const EntityId* receiver_entities,
    size_t receiver_count, uint32_t* out_masks);

/// Batch equivalent of `evaluateLightsForReceiver()` + bit-masking against
/// `list[0..list_count-1]` (capped at `max_affecting` per receiver).
/// Writes `word_stride` uint32_t words at `out_masks + slot * word_stride`
/// for each receiver whose `receiver_slots[i] < max_slots`.
BLUNDER_CORE_API void buildEvaluatedLightMasks(
    const SceneInstance& scene, const EvaluatedLight* list, size_t list_count,
    size_t max_affecting, size_t word_stride,
    const EntityId* receiver_entities, const uint32_t* receiver_slots,
    size_t receiver_count, uint32_t* out_masks, size_t max_slots);

BLUNDER_CORE_API EntityId pickDirectionalShadowCaster(
    const SceneInstance& scene);

}  // namespace Blunder
