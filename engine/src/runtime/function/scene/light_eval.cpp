#include "runtime/function/scene/light_eval.h"

#include <cmath>
#include <cstring>

#include "EASTL/sort.h"
#include "EASTL/vector.h"

#include "runtime/core/math/geometry.h"
#include "runtime/function/scene/gltf_unit_scale.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/mesh_asset.h"

namespace Blunder {

namespace {

Vec3 safeNormalize(const Vec3& v, const Vec3& fallback) {
  const float len = glm::length(v);
  if (len <= 1e-6f) {
    return fallback;
  }
  return v / len;
}

bool lightIsFullscreenDeferredType(LightType type) {
  return type == LightType::directional || type == LightType::area;
}

}  // namespace

bool sceneIsCentimetreWorld(const SceneInstance& scene) {
  if (!scene.hasWorldBounds()) {
    return false;
  }
  const AABB& bounds = scene.getWorldBounds();
  return looksLikeCentimetreWorldBounds(bounds.min, bounds.max);
}

bool sceneDrawnMeshIsCentimetre(const SceneInstance& scene) {
  // Light gizmos ask once per light. Walking every mesh renderer each time
  // was ~500 ms/frame on a large test scene (143 lights x 11k meshes) in Debug.
  struct Cache {
    const SceneInstance* scene{nullptr};
    uint64_t generation{0};
    size_t entities{0};
    Vec3 bounds_min{};
    Vec3 bounds_max{};
    bool has_bounds{false};
    bool value{false};
    bool valid{false};
  };
  static Cache cache;
  const bool has_bounds = scene.hasWorldBounds();
  Vec3 bounds_min{};
  Vec3 bounds_max{};
  if (has_bounds) {
    const AABB& bounds = scene.getWorldBounds();
    bounds_min = bounds.min;
    bounds_max = bounds.max;
  }
  const size_t entities = scene.getEntityCount();
  const uint64_t generation = scene.sceneGeneration();
  if (cache.valid && cache.scene == &scene && cache.generation == generation &&
      cache.entities == entities && cache.has_bounds == has_bounds &&
      cache.bounds_min == bounds_min && cache.bounds_max == bounds_max) {
    return cache.value;
  }

  bool centimetre = false;
  if (has_bounds && looksLikeCentimetreWorldBounds(bounds_min, bounds_max)) {
    centimetre = true;
  } else {
    scene.forEachMeshRenderer(
        [&](EntityId, const MeshRendererComponent& renderer) {
          if (centimetre || !renderer.mesh) {
            return;
          }
          const AABB& local = renderer.mesh->getLocalBounds();
          if (looksLikeCentimetreWorldBounds(local.min, local.max)) {
            centimetre = true;
          }
        });
  }
  cache.scene = &scene;
  cache.generation = generation;
  cache.entities = entities;
  cache.bounds_min = bounds_min;
  cache.bounds_max = bounds_max;
  cache.has_bounds = has_bounds;
  cache.value = centimetre;
  cache.valid = true;
  return centimetre;
}

float sceneWorldUnitsPerMetre(const SceneInstance& scene) {
  return gltfWorldUnitsPerMetre(sceneIsCentimetreWorld(scene));
}

void scaleEvaluatedLightToWorldUnits(EvaluatedLight& light,
                                     float world_units_per_metre) {
  if (world_units_per_metre <= 0.0f ||
      std::fabs(world_units_per_metre - 1.0f) <= 1e-6f ||
      light.type == LightType::directional) {
    return;
  }
  const float s = world_units_per_metre;
  light.range *= s;
  if (light.type == LightType::area) {
    light.width *= s;
    light.height *= s;
  }
  light.color_times_intensity *= s * s;
}

Vec3 lightWorldEmit(const Mat4& world) {
  const Vec3 dir = Vec3(world * Vec4(0.0f, 0.0f, -1.0f, 0.0f));
  return safeNormalize(dir, Vec3(0.0f, 0.0f, -1.0f));
}

Vec3 lightWorldAxisX(const Mat4& world) {
  return safeNormalize(Vec3(world[0]), Vec3(1.0f, 0.0f, 0.0f));
}

Vec3 lightShadingL(LightType type, const Vec3& world_emit,
                   const Vec3& world_position, const Vec3& surface_position) {
  if (type == LightType::point) {
    return safeNormalize(world_position - surface_position, Vec3(0.0f, 0.0f, 1.0f));
  }
  return safeNormalize(-world_emit, Vec3(0.0f, 0.0f, 1.0f));
}

float punctualRangeAttenuation(float distance, float range) {
  if (range <= 1e-6f || distance >= range) {
    return 0.0f;
  }
  const float inv_sq = 1.0f / std::max(distance * distance, 1e-8f);
  const float t = 1.0f - distance / range;
  const float window = t * t;
  return inv_sq * window;
}

bool lightLinkingAffects(const LightComponent& light, EntityId mesh_id) {
  if (light.linking.empty()) {
    return true;
  }
  if (!isValid(mesh_id)) {
    return false;
  }
  for (EntityId linked : light.linking) {
    if (linked == mesh_id) {
      return true;
    }
  }
  return false;
}

bool lightContributionIsNoOpThisSlice(const LightComponent& light) {
  // Area shadows-only has no map this slice. Point/Spot/Directional
  // shadows-only still evaluate so they can occlude.
  if (light.contribution == LightContribution::shadowsOnly &&
      light.type == LightType::area) {
    return true;
  }
  return false;
}

bool lightIsEvaluationCandidate(const LightComponent& light, EntityId mesh_id) {
  if (!light.enabled || lightContributionIsNoOpThisSlice(light)) {
    return false;
  }
  return lightLinkingAffects(light, mesh_id);
}

void fillEvaluatedLight(EntityId entity_id, const LightComponent& light,
                        const Mat4& world, EvaluatedLight& out_light) {
  out_light.entity_id = entity_id;
  out_light.type = light.type;
  out_light.contribution = light.contribution;
  out_light.world_position = Vec3(world[3]);
  out_light.world_emit = lightWorldEmit(world);
  out_light.world_axis_x = lightWorldAxisX(world);
  out_light.color_times_intensity = light.color * light.intensity;
  if (light.negative) {
    out_light.color_times_intensity = -out_light.color_times_intensity;
  }
  out_light.range = light.range;
  out_light.inner_cone_degrees = light.inner_cone_degrees;
  out_light.outer_cone_degrees = light.outer_cone_degrees;
  out_light.width = light.width;
  out_light.height = light.height;
  out_light.volumetric_fog_energy = light.volumetric_fog_energy;
  out_light.shadow_blur = light.shadow_blur;
  out_light.angular_distance = light.angular_distance;
}

size_t gatherLightsForMesh(const SceneInstance& scene, EntityId mesh_id,
                           EvaluatedLight* out_lights, size_t out_capacity) {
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
    if (!lightIsEvaluationCandidate(light, mesh_id)) {
      return;
    }
    candidates.push_back(Candidate{id, &light});
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                return entitySlotIndex(a.id) < entitySlotIndex(b.id);
              });

  const size_t count =
      candidates.size() < out_capacity ? candidates.size() : out_capacity;
  const float world_per_metre = sceneWorldUnitsPerMetre(scene);
  for (size_t i = 0; i < count; ++i) {
    fillEvaluatedLight(candidates[i].id, *candidates[i].light,
                       scene.getWorldMatrix(candidates[i].id), out_lights[i]);
    scaleEvaluatedLightToWorldUnits(out_lights[i], world_per_metre);
  }
  return count;
}

bool lightIsDeferredListCandidate(const LightComponent& light) {
  return light.enabled && !lightContributionIsNoOpThisSlice(light);
}

bool punctualLightReachesCamera(const Vec3& light_position, float range_world,
                                const Vec3& camera_position) {
  // Follow cameras sit 10-25m behind the actors; a spot light illuminates
  // surfaces in view even when its radius does not enclose the camera eye.
  // Froxel fill performs exact view-frustum culling, so keep a generous
  // visibility margin while still culling far-across-the-map lights.
  const float reach = std::max(range_world, 0.0f) + 45.0f;
  const Vec3 delta = light_position - camera_position;
  return glm::dot(delta, delta) <= reach * reach;
}

size_t buildDeferredLightList(const SceneInstance& scene,
                               EvaluatedLight* out_lights, size_t out_capacity,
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
    if (!lightIsDeferredListCandidate(light)) {
      return;
    }
    candidates.push_back(Candidate{id, &light});
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                return entitySlotIndex(a.id) < entitySlotIndex(b.id);
              });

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
        (evaluated.type == LightType::point ||
         evaluated.type == LightType::spot) &&
        !punctualLightReachesCamera(evaluated.world_position, evaluated.range,
                                    *camera_position)) {
      continue;
    }
    out_lights[kept] = evaluated;
    ++kept;
  }
  return kept;
}

size_t buildDeferredFullscreenLightList(const SceneInstance& scene,
                                        EvaluatedLight* out_lights,
                                        size_t out_capacity) {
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
    if (!lightIsDeferredListCandidate(light)) {
      return;
    }
    if (!lightIsFullscreenDeferredType(light.type)) {
      return;
    }
    candidates.push_back(Candidate{id, &light});
  });
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                return entitySlotIndex(a.id) < entitySlotIndex(b.id);
              });

  const size_t count =
      candidates.size() < out_capacity ? candidates.size() : out_capacity;
  const float world_per_metre = sceneWorldUnitsPerMetre(scene);
  for (size_t i = 0; i < count; ++i) {
    fillEvaluatedLight(candidates[i].id, *candidates[i].light,
                       scene.getWorldMatrix(candidates[i].id), out_lights[i]);
    scaleEvaluatedLightToWorldUnits(out_lights[i], world_per_metre);
  }
  return count;
}

size_t evaluateLightsForReceiver(const SceneInstance& scene, EntityId mesh_id,
                                 const EvaluatedLight* list, size_t list_count,
                                 EvaluatedLight* out_lights,
                                 size_t out_capacity) {
  if (out_lights == nullptr || out_capacity == 0 || list == nullptr) {
    return 0;
  }

  size_t written = 0;
  for (size_t i = 0; i < list_count && written < out_capacity; ++i) {
    const LightComponent* light = scene.getLight(list[i].entity_id);
    if (light == nullptr) {
      continue;
    }
    if (!lightLinkingAffects(*light, mesh_id)) {
      continue;
    }
    out_lights[written] = list[i];
    ++written;
  }
  return written;
}

namespace {

struct BatchLightEntry {
  EntityId id{k_invalid_entity_id};
  const LightComponent* light{nullptr};
  uint32_t word_index{0};
  uint32_t bit_mask{0};
  bool linked{false};
};

// Collects unique EntityIds referenced by linked lights in `prefix` (sorted)
// so we only run per-receiver prefix scans for entities that actually differ
// from the unlinked base mask.
void collectLinkedEntities(const eastl::vector<BatchLightEntry>& prefix,
                           eastl::vector<EntityId>& out_entities) {
  out_entities.clear();
  for (const BatchLightEntry& entry : prefix) {
    if (!entry.linked || entry.light == nullptr) {
      continue;
    }
    for (EntityId id : entry.light->linking) {
      if (isValid(id)) {
        out_entities.push_back(id);
      }
    }
  }
  if (out_entities.empty()) {
    return;
  }
  eastl::sort(out_entities.begin(), out_entities.end());
  size_t write = 1;
  for (size_t i = 1; i < out_entities.size(); ++i) {
    if (out_entities[i] != out_entities[write - 1]) {
      out_entities[write++] = out_entities[i];
    }
  }
  out_entities.resize(write);
}

bool containsSortedEntity(const eastl::vector<EntityId>& sorted, EntityId id) {
  size_t lo = 0;
  size_t hi = sorted.size();
  while (lo < hi) {
    const size_t mid = lo + (hi - lo) / 2;
    if (sorted[mid] < id) {
      lo = mid + 1;
    } else if (sorted[mid] > id) {
      hi = mid;
    } else {
      return true;
    }
  }
  return false;
}

void computeEntryMask(const eastl::vector<BatchLightEntry>& entries,
                      size_t max_affecting, EntityId mesh_id,
                      uint32_t* out_words, size_t word_stride) {
  std::memset(out_words, 0, sizeof(uint32_t) * word_stride);
  size_t affecting = 0;
  for (const BatchLightEntry& entry : entries) {
    if (affecting >= max_affecting) {
      break;
    }
    if (entry.linked && !lightLinkingAffects(*entry.light, mesh_id)) {
      continue;
    }
    if (entry.bit_mask != 0u && entry.word_index < word_stride) {
      out_words[entry.word_index] |= entry.bit_mask;
    }
    ++affecting;
  }
}

}  // namespace

void buildGatherLightMasks(const SceneInstance& scene,
                           const EvaluatedLight* scene_lights,
                           size_t scene_light_count,
                           const EntityId* receiver_entities,
                           size_t receiver_count, uint32_t* out_masks) {
  if (out_masks == nullptr || receiver_count == 0) {
    return;
  }
  if (scene_lights == nullptr || scene_light_count == 0 ||
      receiver_entities == nullptr) {
    std::memset(out_masks, 0, sizeof(uint32_t) * receiver_count);
    return;
  }

  eastl::vector<BatchLightEntry> entries;
  scene.forEachLight([&](EntityId id, const LightComponent& light) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!light.enabled || lightContributionIsNoOpThisSlice(light)) {
      return;
    }
    BatchLightEntry entry{};
    entry.id = id;
    entry.light = &light;
    entry.linked = !light.linking.empty();
    for (size_t k = 0; k < scene_light_count && k < 32u; ++k) {
      if (scene_lights[k].entity_id == id) {
        entry.bit_mask = 1u << static_cast<uint32_t>(k);
        break;
      }
    }
    entries.push_back(entry);
  });
  eastl::sort(entries.begin(), entries.end(),
              [](const BatchLightEntry& a, const BatchLightEntry& b) {
                return entitySlotIndex(a.id) < entitySlotIndex(b.id);
              });

  // Compute the unlinked base mask and record how many entries could ever
  // participate before reaching k_max_evaluated_lights_per_mesh unlinked lights.
  uint32_t base_mask = 0u;
  size_t unlinked_seen = 0;
  bool any_linked_before_cap = false;
  size_t prefix_count = 0;
  for (const BatchLightEntry& entry : entries) {
    if (unlinked_seen >= k_max_evaluated_lights_per_mesh) {
      break;
    }
    ++prefix_count;
    if (entry.linked) {
      any_linked_before_cap = true;
    } else {
      base_mask |= entry.bit_mask;
      ++unlinked_seen;
    }
  }

  for (size_t i = 0; i < receiver_count; ++i) {
    out_masks[i] = base_mask;
  }
  if (!any_linked_before_cap) {
    return;
  }

  entries.resize(prefix_count);
  eastl::vector<EntityId> linked_entities;
  collectLinkedEntities(entries, linked_entities);
  if (linked_entities.empty()) {
    return;
  }
  for (size_t i = 0; i < receiver_count; ++i) {
    const EntityId mesh_id = receiver_entities[i];
    if (!containsSortedEntity(linked_entities, mesh_id)) {
      continue;
    }
    uint32_t mask = 0u;
    computeEntryMask(entries, k_max_evaluated_lights_per_mesh, mesh_id, &mask,
                     1u);
    out_masks[i] = mask;
  }
}

void buildEvaluatedLightMasks(const SceneInstance& scene,
                              const EvaluatedLight* list, size_t list_count,
                              size_t max_affecting, size_t word_stride,
                              const EntityId* receiver_entities,
                              const uint32_t* receiver_slots,
                              size_t receiver_count, uint32_t* out_masks,
                              size_t max_slots) {
  if (out_masks == nullptr || list == nullptr || list_count == 0 ||
      word_stride == 0 || max_affecting == 0 || receiver_entities == nullptr ||
      receiver_slots == nullptr || receiver_count == 0 || max_slots == 0) {
    return;
  }

  eastl::vector<BatchLightEntry> entries;
  entries.reserve(list_count);
  eastl::vector<uint32_t> base_words;
  base_words.assign(word_stride, 0u);
  size_t unlinked_seen = 0;
  bool any_linked_before_cap = false;

  for (size_t k = 0; k < list_count; ++k) {
    if (unlinked_seen >= max_affecting) {
      break;
    }
    const LightComponent* light = scene.getLight(list[k].entity_id);
    if (light == nullptr) {
      continue;
    }
    BatchLightEntry entry{};
    entry.id = list[k].entity_id;
    entry.light = light;
    entry.linked = !light->linking.empty();
    const size_t word_idx = k >> 5;
    if (word_idx < word_stride) {
      entry.word_index = static_cast<uint32_t>(word_idx);
      entry.bit_mask = 1u << (static_cast<uint32_t>(k) & 31u);
    }
    if (entry.linked) {
      any_linked_before_cap = true;
    } else {
      if (entry.bit_mask != 0u && word_idx < word_stride) {
        base_words[word_idx] |= entry.bit_mask;
      }
      ++unlinked_seen;
    }
    entries.push_back(entry);
  }

  const size_t row_bytes = sizeof(uint32_t) * word_stride;
  for (size_t i = 0; i < receiver_count; ++i) {
    const uint32_t slot = receiver_slots[i];
    if (slot < max_slots) {
      std::memcpy(out_masks + static_cast<size_t>(slot) * word_stride,
                  base_words.data(), row_bytes);
    }
  }
  if (!any_linked_before_cap) {
    return;
  }

  eastl::vector<EntityId> linked_entities;
  collectLinkedEntities(entries, linked_entities);
  if (linked_entities.empty()) {
    return;
  }
  eastl::vector<uint32_t> scratch;
  scratch.resize(word_stride);
  for (size_t i = 0; i < receiver_count; ++i) {
    const uint32_t slot = receiver_slots[i];
    if (slot >= max_slots) {
      continue;
    }
    const EntityId mesh_id = receiver_entities[i];
    if (!containsSortedEntity(linked_entities, mesh_id)) {
      continue;
    }
    computeEntryMask(entries, max_affecting, mesh_id, scratch.data(),
                     word_stride);
    std::memcpy(out_masks + static_cast<size_t>(slot) * word_stride,
                scratch.data(), row_bytes);
  }
}

EntityId pickDirectionalShadowCaster(const SceneInstance& scene) {
  struct Candidate {
    EntityId id;
  };
  eastl::vector<Candidate> candidates;
  EntityId named_sun = k_invalid_entity_id;
  scene.forEachLight([&](EntityId id, const LightComponent& light) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!light.enabled || light.type != LightType::directional) {
      return;
    }
    if (!lightContributionIncludesShadows(light.contribution)) {
      return;
    }
    candidates.push_back(Candidate{id});
    const Entity* entity = scene.getEntity(id);
    if (entity != nullptr && entity->getName() == "Sun") {
      named_sun = id;
    }
  });
  if (isValid(named_sun)) {
    return named_sun;
  }
  eastl::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                return entitySlotIndex(a.id) < entitySlotIndex(b.id);
              });
  if (candidates.empty()) {
    return k_invalid_entity_id;
  }
  return candidates[0].id;
}

}  // namespace Blunder
