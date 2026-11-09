#include "runtime/function/render/clustered/froxel_grid.h"

#include "EASTL/sort.h"
#include "EASTL/vector.h"

#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

size_t buildClusteredPointSpotList(const SceneInstance& scene,
                                   EvaluatedLight* out_lights,
                                   size_t out_capacity,
                                   const Vec3* camera_position) {
  if (out_lights == nullptr || out_capacity == 0) {
    return 0;
  }

  struct Candidate {
    EntityId id;
    const LightComponent* light;
  };
  eastl::vector<Candidate> candidates;
  scene.forEachLight([&](EntityId id, const LightComponent& light) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!light.enabled || lightContributionIsNoOpThisSlice(light)) {
      return;
    }
    if (light.type != LightType::point && light.type != LightType::spot) {
      return;
    }
    candidates.push_back(Candidate{id, &light});
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) { return a.id < b.id; });

  const float world_per_metre = sceneWorldUnitsPerMetre(scene);
  size_t kept = 0;
  for (const Candidate& candidate : candidates) {
    if (kept >= out_capacity) {
      break;
    }
    EvaluatedLight evaluated{};
    fillEvaluatedLight(candidate.id, *candidate.light,
                       scene.getWorldMatrix(candidate.id), evaluated);
    scaleEvaluatedLightToWorldUnits(evaluated, world_per_metre);
    if (camera_position != nullptr &&
        !punctualLightReachesCamera(evaluated.world_position, evaluated.range,
                                    *camera_position)) {
      continue;
    }
    out_lights[kept] = evaluated;
    ++kept;
  }
  return kept;
}

}  // namespace Blunder
