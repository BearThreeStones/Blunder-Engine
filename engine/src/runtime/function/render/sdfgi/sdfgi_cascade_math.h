#pragma once

#include "runtime/core/base/core_export.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <glm/glm.hpp>

#include "EASTL/array.h"
#include "EASTL/vector.h"

#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class MaterialAsset;
class SceneInstance;
struct EnvironmentComponent;
struct MeshRendererComponent;

/// Step 1 SDFGI mid-tier constants: 4 world-aligned camera-centered cascades,
/// each validated at 64^3 voxels storing (albedo.rgb, signed_distance).
inline constexpr uint32_t k_sdfgi_cascade_count = 4u;
inline constexpr uint32_t k_sdfgi_cascade_resolution = 64u;
inline constexpr uint32_t k_sdfgi_cascade_voxel_count =
    k_sdfgi_cascade_resolution * k_sdfgi_cascade_resolution *
    k_sdfgi_cascade_resolution;

/// Step 3 SDFGI sparse probe grid: 1 probe per 4x4x4 voxel block -> 16^3 probes
/// per cascade, world-aligned to that cascade's origin and cell size.
inline constexpr uint32_t k_sdfgi_probe_voxels_per_probe = 4u;
inline constexpr uint32_t k_sdfgi_probe_resolution =
    k_sdfgi_cascade_resolution / k_sdfgi_probe_voxels_per_probe;
inline constexpr uint32_t k_sdfgi_probe_count =
    k_sdfgi_probe_resolution * k_sdfgi_probe_resolution *
    k_sdfgi_probe_resolution;
inline constexpr float k_sdfgi_probe_bounce_attenuation = 0.5f;
inline constexpr float k_sdfgi_probe_history_blend = 0.9f;
inline constexpr float k_sdfgi_probe_current_blend = 0.1f;
inline constexpr float k_sdfgi_probe_min_history_weight = 1e-4f;
/// Probe volumes store omnidirectional diffuse irradiance E = PI * avg(L_i);
/// Lambertian outgoing diffuse radiance is albedo * E / PI.
inline constexpr float k_sdfgi_probe_lambert_pi = 3.14159265f;
/// Margin (in cascade voxels) added around each newly exposed scroll slab when
/// culling triangles, seeding JFA, and running JFA so surfaces just inside the
/// preserved overlap still produce exact boundary distances inside the slab.
inline constexpr int32_t k_sdfgi_scroll_slab_margin_cells = 8;
inline constexpr uint32_t k_sdfgi_max_scroll_slabs = 3u;
inline constexpr uint32_t k_sdfgi_probe_march_max_steps = 64u;
inline constexpr float k_sdfgi_probe_march_start_bias_cells = 0.25f;
inline constexpr float k_sdfgi_probe_march_hit_epsilon_cells = 0.25f;
inline constexpr float k_sdfgi_probe_march_min_step_cells = 0.25f;
inline constexpr float k_sdfgi_default_min_cell_size = 0.25f;
inline constexpr float k_sdfgi_min_allowed_cell_size = 0.05f;
inline constexpr float k_sdfgi_max_allowed_cell_size = 4.0f;

/// 19-bit triangle index packed alongside 13-bit quantized distance in atomic
/// voxelization: (q << 19) | (tri_idx & 0x7FFFF), reserving 0xFFFFFFFF empty.
inline constexpr uint32_t k_sdfgi_tri_index_bits = 19u;
inline constexpr uint32_t k_sdfgi_tri_index_mask =
    (1u << k_sdfgi_tri_index_bits) - 1u;
inline constexpr uint32_t k_sdfgi_max_triangles = k_sdfgi_tri_index_mask;
inline constexpr uint32_t k_sdfgi_empty_voxel = 0xFFFFFFFFu;

/// World-aligned, camera-centered geometry for a single SDFGI cascade level.
/// Axes strictly follow Blunder world space (+X right, +Y forward, +Z up) and
/// never rotate with the camera view or frustum.
struct SdfgiCascadeLevel {
  glm::vec3 origin{0.0f};
  glm::vec3 center{0.0f};
  float cell_size{k_sdfgi_default_min_cell_size};
  float extent{k_sdfgi_default_min_cell_size *
               static_cast<float>(k_sdfgi_cascade_resolution)};
  uint32_t resolution{k_sdfgi_cascade_resolution};
  uint32_t level_index{0};

  glm::vec3 maxCorner() const { return origin + glm::vec3(extent); }
  float halfExtent() const { return extent * 0.5f; }
};

struct SdfgiCascadeSet {
  eastl::array<SdfgiCascadeLevel, k_sdfgi_cascade_count> levels{};
  float min_cell_size{k_sdfgi_default_min_cell_size};
};

/// World-space static opaque triangle uploaded to the SDFGI voxelizer SSBO.
/// Matches `SdfgiTriangleGpu` in `engine/shaders/sdfgi_cascade_common.slang`.
struct SdfgiTriangleGpu {
  glm::vec4 v0_albedo_r{0.0f};
  glm::vec4 v1_albedo_g{0.0f};
  glm::vec4 v2_albedo_b{0.0f};
  glm::vec4 normal_pad{0.0f, 0.0f, 1.0f, 0.0f};
};

static_assert(sizeof(SdfgiTriangleGpu) == 64,
              "SdfgiTriangleGpu must match std430 4xfloat4 stride");

enum class SdfgiSliceAxis : uint32_t {
  x = 0,  // YZ slice at fixed world X
  y = 1,  // XZ slice at fixed world Y
  z = 2,  // XY horizontal slice at fixed world Z (Z-up default)
};

enum class SdfgiSliceVisualMode : uint32_t {
  sdf = 0,       // Signed distance field with contour isolines
  split = 1,     // Left half: signed distance field; right half: voxel albedo
  albedo = 2,    // Voxel linear albedo slice (encoded to display sRGB)
  radiance = 3,  // Step 2 injected surface-voxel radiance slice
};

/// Step 2 light-injection inputs (sun direct light + procedural sky + SDF
/// sphere-march occlusion parameters).
struct SdfgiLightInjectInputs {
  bool sun_enabled{false};
  glm::vec3 sun_direction{-0.502215f, -0.479927f, 0.71934f};
  glm::vec3 sun_color{0.0f};

  bool sky_enabled{false};
  glm::vec3 sky_top{0.4042f, 0.502957f, 0.86f};
  glm::vec3 sky_horizon{0.605372f, 0.847798f, 1.0f};
  float sky_curve{0.166435f};
  float sky_energy{5.0f};
  float sun_angle_max{5.91f};
  float sun_curve{0.344609f};
  float background_energy{0.5f};

  uint32_t sun_march_max_steps{64u};
  float sun_march_start_bias_cells{1.5f};
  float sun_march_hit_epsilon_cells{0.25f};
  float sun_march_min_step_cells{0.25f};

  bool operator==(const SdfgiLightInjectInputs& other) const {
    auto near_f = [](float a, float b) { return std::fabs(a - b) <= 1e-5f; };
    auto near_v3 = [&](const glm::vec3& a, const glm::vec3& b) {
      return near_f(a.x, b.x) && near_f(a.y, b.y) && near_f(a.z, b.z);
    };
    return sun_enabled == other.sun_enabled &&
           near_v3(sun_direction, other.sun_direction) &&
           near_v3(sun_color, other.sun_color) &&
           sky_enabled == other.sky_enabled &&
           near_v3(sky_top, other.sky_top) &&
           near_v3(sky_horizon, other.sky_horizon) &&
           near_f(sky_curve, other.sky_curve) &&
           near_f(sky_energy, other.sky_energy) &&
           near_f(sun_angle_max, other.sun_angle_max) &&
           near_f(sun_curve, other.sun_curve) &&
           near_f(background_energy, other.background_energy) &&
           sun_march_max_steps == other.sun_march_max_steps &&
           near_f(sun_march_start_bias_cells,
                  other.sun_march_start_bias_cells) &&
           near_f(sun_march_hit_epsilon_cells,
                  other.sun_march_hit_epsilon_cells) &&
           near_f(sun_march_min_step_cells, other.sun_march_min_step_cells);
  }
  bool operator!=(const SdfgiLightInjectInputs& other) const {
    return !(*this == other);
  }
};

struct SdfgiSliceDebugSettings {
  bool enabled{false};
  uint32_t cascade_index{0};
  SdfgiSliceAxis axis{SdfgiSliceAxis::z};
  float slice_position{0.5f};
  SdfgiSliceVisualMode mode{SdfgiSliceVisualMode::sdf};

  bool operator==(const SdfgiSliceDebugSettings& other) const {
    return enabled == other.enabled && cascade_index == other.cascade_index &&
           axis == other.axis &&
           std::fabs(slice_position - other.slice_position) <= 1e-5f &&
           mode == other.mode;
  }
  bool operator!=(const SdfgiSliceDebugSettings& other) const {
    return !(*this == other);
  }
};

enum class SdfgiMeshExclusionReason : uint8_t {
  Included = 0,
  Inactive,
  MissingMesh,
  Skinned,
  DynamicEntity,
  NonOpaqueAlpha,
  WaterSurfaceFilm,
  PaperSheet,
  Vegetation,
};

struct SdfgiGatherStats {
  uint32_t total_renderers{0};
  uint32_t included_meshes{0};
  uint32_t included_triangles{0};
  uint32_t excluded_inactive{0};
  uint32_t excluded_missing_mesh{0};
  uint32_t excluded_skinned{0};
  uint32_t excluded_dynamic{0};
  uint32_t excluded_non_opaque{0};
  uint32_t excluded_water_film{0};
  uint32_t excluded_paper_sheet{0};
  uint32_t excluded_vegetation{0};
  bool truncated_to_cap{false};
};

inline float clampSdfgiMinCellSize(float min_cell_size) {
  if (!std::isfinite(min_cell_size) || min_cell_size <= 0.0f) {
    return k_sdfgi_default_min_cell_size;
  }
  return std::clamp(min_cell_size, k_sdfgi_min_allowed_cell_size,
                    k_sdfgi_max_allowed_cell_size);
}

inline uint32_t clampSdfgiCascadeIndex(uint32_t index) {
  return index < k_sdfgi_cascade_count ? index : (k_sdfgi_cascade_count - 1u);
}

inline float clampSdfgiSlicePosition(float pos) {
  if (!std::isfinite(pos)) {
    return 0.5f;
  }
  return std::clamp(pos, 0.0f, 1.0f);
}

/// Computes world-aligned cascade level `level_index` centered around
/// `camera_position`, snapped to multiples of the level's voxel `cell_size`.
/// Near levels are denser (`cell_size = min_cell_size * 2^level_index`).
inline SdfgiCascadeLevel computeSdfgiCascadeLevel(
    const glm::vec3& camera_position, float min_cell_size,
    uint32_t level_index) {
  const uint32_t clamped_level = clampSdfgiCascadeIndex(level_index);
  const float base_cell = clampSdfgiMinCellSize(min_cell_size);
  const float cell_size = base_cell * static_cast<float>(1u << clamped_level);
  const float extent =
      cell_size * static_cast<float>(k_sdfgi_cascade_resolution);

  const glm::vec3 snapped_center =
      glm::floor(camera_position / cell_size + glm::vec3(0.5f)) * cell_size;

  SdfgiCascadeLevel level{};
  level.cell_size = cell_size;
  level.extent = extent;
  level.center = snapped_center;
  level.origin = snapped_center - glm::vec3(extent * 0.5f);
  level.resolution = k_sdfgi_cascade_resolution;
  level.level_index = clamped_level;
  return level;
}

inline SdfgiCascadeSet computeSdfgiCascades(
    const glm::vec3& camera_position,
    float min_cell_size = k_sdfgi_default_min_cell_size) {
  SdfgiCascadeSet set{};
  set.min_cell_size = clampSdfgiMinCellSize(min_cell_size);
  for (uint32_t i = 0; i < k_sdfgi_cascade_count; ++i) {
    set.levels[i] =
        computeSdfgiCascadeLevel(camera_position, set.min_cell_size, i);
  }
  return set;
}

inline glm::vec3 sdfgiVoxelWorldCenter(const SdfgiCascadeLevel& level,
                                       uint32_t x, uint32_t y, uint32_t z) {
  return level.origin +
         (glm::vec3(static_cast<float>(x), static_cast<float>(y),
                    static_cast<float>(z)) +
          glm::vec3(0.5f)) *
             level.cell_size;
}

inline float sdfgiProbeCellSize(const SdfgiCascadeLevel& level) {
  return level.cell_size * static_cast<float>(k_sdfgi_probe_voxels_per_probe);
}

inline glm::vec3 sdfgiProbeWorldCenter(const SdfgiCascadeLevel& level,
                                       uint32_t x, uint32_t y, uint32_t z) {
  return level.origin +
         (glm::vec3(static_cast<float>(x), static_cast<float>(y),
                    static_cast<float>(z)) +
          glm::vec3(0.5f)) *
             sdfgiProbeCellSize(level);
}

inline glm::vec3 sdfgiWorldToUvw(const SdfgiCascadeLevel& level,
                                 const glm::vec3& world_pos) {
  return (world_pos - level.origin) / std::max(level.extent, 1e-6f);
}

inline glm::vec3 sdfgiUvwToWorld(const SdfgiCascadeLevel& level,
                                 const glm::vec3& uvw) {
  return level.origin + uvw * level.extent;
}

inline bool sdfgiPointInsideCascade(const SdfgiCascadeLevel& level,
                                    const glm::vec3& world_pos) {
  const glm::vec3 uvw = sdfgiWorldToUvw(level, world_pos);
  return uvw.x >= 0.0f && uvw.x <= 1.0f && uvw.y >= 0.0f && uvw.y <= 1.0f &&
         uvw.z >= 0.0f && uvw.z <= 1.0f;
}

/// Returns the finest (lowest-index) cascade level containing `world_pos`,
/// or -1 if the point lies outside all cascades.
inline int sdfgiSelectCascadeForPoint(const SdfgiCascadeSet& set,
                                      const glm::vec3& world_pos) {
  for (uint32_t i = 0; i < k_sdfgi_cascade_count; ++i) {
    if (sdfgiPointInsideCascade(set.levels[i], world_pos)) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

/// Mathematical floor division by 4 (rounds toward -infinity for negative deltas).
inline int32_t sdfgiFloorDiv4(int32_t v) {
  return (v >= 0) ? (v / 4) : -((-v + 3) / 4);
}

/// Axis-aligned half-open voxel box `[min_coord, max_coord)` inside a cascade.
struct SdfgiVoxelBox {
  glm::ivec3 min_coord{0};
  glm::ivec3 max_coord{0};

  bool empty() const {
    return min_coord.x >= max_coord.x || min_coord.y >= max_coord.y ||
           min_coord.z >= max_coord.z;
  }
  glm::ivec3 extent() const {
    return empty() ? glm::ivec3(0) : (max_coord - min_coord);
  }
  uint32_t voxelCount() const {
    if (empty()) {
      return 0u;
    }
    const glm::ivec3 e = max_coord - min_coord;
    return static_cast<uint32_t>(e.x) * static_cast<uint32_t>(e.y) *
           static_cast<uint32_t>(e.z);
  }
};

/// One disjoint newly exposed scroll slab plus its margin-expanded seeding/JFA
/// region clamped to `[0, k_sdfgi_cascade_resolution)`.
struct SdfgiScrollSlab {
  SdfgiVoxelBox exposed{};
  SdfgiVoxelBox jfa{};
};

/// Step 5 cascade scroll plan for moving a cascade from `prev` to `next`.
struct SdfgiCascadeScrollPlan {
  bool can_scroll{false};
  bool full_rebuild{false};
  bool probes_can_scroll{false};
  glm::ivec3 voxel_delta{0};
  glm::ivec3 probe_delta{0};
  glm::ivec3 voxel_valid_min{0};
  glm::ivec3 voxel_valid_max{0};
  glm::ivec3 voxel_src_offset{0};
  glm::ivec3 voxel_dst_offset{0};
  glm::ivec3 voxel_copy_extent{0};
  glm::ivec3 probe_valid_min{0};
  glm::ivec3 probe_valid_max{0};
  glm::ivec3 probe_src_offset{0};
  glm::ivec3 probe_dst_offset{0};
  glm::ivec3 probe_copy_extent{0};
  uint32_t slab_count{0};
  eastl::array<SdfgiScrollSlab, k_sdfgi_max_scroll_slabs> slabs{};
};

/// Computes whether a cascade origin transition from `prev` to `next` can be
/// handled by scrolling (integer cell delta strictly smaller than the cascade
/// extent on every axis) or requires a full rebuild & probe history reset.
///
/// SDF and radiance scroll by the exact `voxel_delta`. Probes (16^3, one per
/// 4^3 voxel block) scroll by `floor(voxel_delta / 4)` when `voxel_delta` is a
/// multiple of 4 on all axes so overlap probes map onto the exact same 4^3
/// world block; otherwise unmapped probe cells are invalidated and rebuilt.
inline SdfgiCascadeScrollPlan computeSdfgiCascadeScrollPlan(
    const SdfgiCascadeLevel& prev, const SdfgiCascadeLevel& next,
    bool initialized, bool dirty) {
  SdfgiCascadeScrollPlan plan{};
  if (!initialized || dirty ||
      std::fabs(next.cell_size - prev.cell_size) > 1e-5f ||
      next.cell_size <= 1e-6f) {
    plan.full_rebuild = true;
    return plan;
  }

  const glm::vec3 delta_f = (next.origin - prev.origin) / next.cell_size;
  if (!std::isfinite(delta_f.x) || !std::isfinite(delta_f.y) ||
      !std::isfinite(delta_f.z)) {
    plan.full_rebuild = true;
    return plan;
  }

  const int32_t res = static_cast<int32_t>(k_sdfgi_cascade_resolution);
  const float res_limit = static_cast<float>(res) - 1e-3f;
  if (std::fabs(delta_f.x) >= res_limit || std::fabs(delta_f.y) >= res_limit ||
      std::fabs(delta_f.z) >= res_limit) {
    plan.full_rebuild = true;
    return plan;
  }

  const glm::ivec3 delta_i(static_cast<int32_t>(std::round(delta_f.x)),
                           static_cast<int32_t>(std::round(delta_f.y)),
                           static_cast<int32_t>(std::round(delta_f.z)));
  if (std::fabs(delta_f.x - static_cast<float>(delta_i.x)) > 1e-3f ||
      std::fabs(delta_f.y - static_cast<float>(delta_i.y)) > 1e-3f ||
      std::fabs(delta_f.z - static_cast<float>(delta_i.z)) > 1e-3f) {
    plan.full_rebuild = true;
    return plan;
  }

  if (delta_i.x == 0 && delta_i.y == 0 && delta_i.z == 0) {
    return plan;
  }

  if (std::abs(delta_i.x) >= res || std::abs(delta_i.y) >= res ||
      std::abs(delta_i.z) >= res) {
    plan.full_rebuild = true;
    return plan;
  }

  plan.can_scroll = true;
  plan.voxel_delta = delta_i;
  for (int a = 0; a < 3; ++a) {
    const int32_t d = delta_i[a];
    if (d >= 0) {
      plan.voxel_src_offset[a] = d;
      plan.voxel_dst_offset[a] = 0;
      plan.voxel_copy_extent[a] = res - d;
    } else {
      plan.voxel_src_offset[a] = 0;
      plan.voxel_dst_offset[a] = -d;
      plan.voxel_copy_extent[a] = res + d;
    }
    plan.voxel_valid_min[a] = plan.voxel_dst_offset[a];
    plan.voxel_valid_max[a] =
        plan.voxel_dst_offset[a] + plan.voxel_copy_extent[a];
  }

  // Partition [0, res)^3 \ [voxel_valid_min, voxel_valid_max) into at most 3
  // disjoint newly exposed slabs and expand each slab's seeding/JFA box by
  // k_sdfgi_scroll_slab_margin_cells so surfaces inside the overlap produce
  // exact boundary distances across the slab seam.
  auto add_slab = [&](const glm::ivec3& smin, const glm::ivec3& smax) {
    SdfgiVoxelBox exposed{smin, smax};
    if (exposed.empty() || plan.slab_count >= k_sdfgi_max_scroll_slabs) {
      return;
    }
    SdfgiScrollSlab slab{};
    slab.exposed = exposed;
    const glm::ivec3 pad(k_sdfgi_scroll_slab_margin_cells);
    slab.jfa.min_coord = glm::max(smin - pad, glm::ivec3(0));
    slab.jfa.max_coord = glm::min(smax + pad, glm::ivec3(res));
    plan.slabs[plan.slab_count++] = slab;
  };
  if (delta_i.x > 0) {
    add_slab(glm::ivec3(plan.voxel_valid_max.x, 0, 0),
             glm::ivec3(res, res, res));
  } else if (delta_i.x < 0) {
    add_slab(glm::ivec3(0, 0, 0),
             glm::ivec3(plan.voxel_valid_min.x, res, res));
  }
  if (delta_i.y > 0) {
    add_slab(glm::ivec3(plan.voxel_valid_min.x, plan.voxel_valid_max.y, 0),
             glm::ivec3(plan.voxel_valid_max.x, res, res));
  } else if (delta_i.y < 0) {
    add_slab(glm::ivec3(plan.voxel_valid_min.x, 0, 0),
             glm::ivec3(plan.voxel_valid_max.x, plan.voxel_valid_min.y, res));
  }
  if (delta_i.z > 0) {
    add_slab(glm::ivec3(plan.voxel_valid_min.x, plan.voxel_valid_min.y,
                        plan.voxel_valid_max.z),
             glm::ivec3(plan.voxel_valid_max.x, plan.voxel_valid_max.y, res));
  } else if (delta_i.z < 0) {
    add_slab(glm::ivec3(plan.voxel_valid_min.x, plan.voxel_valid_min.y, 0),
             glm::ivec3(plan.voxel_valid_max.x, plan.voxel_valid_max.y,
                        plan.voxel_valid_min.z));
  }

  plan.probe_delta = glm::ivec3(sdfgiFloorDiv4(delta_i.x),
                                sdfgiFloorDiv4(delta_i.y),
                                sdfgiFloorDiv4(delta_i.z));
  const bool mult4 =
      (delta_i.x % static_cast<int32_t>(k_sdfgi_probe_voxels_per_probe) == 0) &&
      (delta_i.y % static_cast<int32_t>(k_sdfgi_probe_voxels_per_probe) == 0) &&
      (delta_i.z % static_cast<int32_t>(k_sdfgi_probe_voxels_per_probe) == 0);
  const int32_t pres = static_cast<int32_t>(k_sdfgi_probe_resolution);
  if (mult4 && std::abs(plan.probe_delta.x) < pres &&
      std::abs(plan.probe_delta.y) < pres &&
      std::abs(plan.probe_delta.z) < pres) {
    plan.probes_can_scroll = true;
    for (int a = 0; a < 3; ++a) {
      const int32_t pd = plan.probe_delta[a];
      if (pd >= 0) {
        plan.probe_src_offset[a] = pd;
        plan.probe_dst_offset[a] = 0;
        plan.probe_copy_extent[a] = pres - pd;
      } else {
        plan.probe_src_offset[a] = 0;
        plan.probe_dst_offset[a] = -pd;
        plan.probe_copy_extent[a] = pres + pd;
      }
      plan.probe_valid_min[a] = plan.probe_dst_offset[a];
      plan.probe_valid_max[a] =
          plan.probe_dst_offset[a] + plan.probe_copy_extent[a];
    }
  }

  return plan;
}

/// CPU reference twin of Step 4 `sampleSdfgiProbeIrradiance` in
/// `engine/shaders/deferred_lighting.slang`: picks the finest containing
/// cascade (falling back to the coarsest cascade's edge clamp when outside
/// all cascades), trilinearly interpolates the 8 surrounding 16^3 probes,
/// ignores probes with history weight <= `k_sdfgi_probe_min_history_weight`,
/// and renormalizes the remaining weights.
inline glm::vec3 sdfgiSampleProbesTrilinearCpu(
    const SdfgiCascadeSet& set,
    const glm::vec4* const probe_volumes[k_sdfgi_cascade_count],
    const glm::vec3& world_pos) {
  int level_idx = sdfgiSelectCascadeForPoint(set, world_pos);
  if (level_idx < 0) {
    level_idx = static_cast<int>(k_sdfgi_cascade_count - 1u);
  }
  const SdfgiCascadeLevel& level = set.levels[static_cast<uint32_t>(level_idx)];
  const glm::vec4* probes = probe_volumes[static_cast<uint32_t>(level_idx)];
  if (probes == nullptr || level.cell_size <= 1e-6f) {
    return glm::vec3(0.0f);
  }

  const float probe_cell = sdfgiProbeCellSize(level);
  const float max_idx = static_cast<float>(k_sdfgi_probe_resolution - 1u);
  const glm::vec3 probe_space =
      (world_pos - level.origin) / std::max(probe_cell, 1e-6f) - glm::vec3(0.5f);
  const glm::vec3 p = glm::clamp(probe_space, glm::vec3(0.0f), glm::vec3(max_idx));
  const glm::ivec3 p0(static_cast<int>(std::floor(p.x)),
                      static_cast<int>(std::floor(p.y)),
                      static_cast<int>(std::floor(p.z)));
  const glm::ivec3 p1(
      std::min(p0.x + 1, static_cast<int>(k_sdfgi_probe_resolution) - 1),
      std::min(p0.y + 1, static_cast<int>(k_sdfgi_probe_resolution) - 1),
      std::min(p0.z + 1, static_cast<int>(k_sdfgi_probe_resolution) - 1));
  const glm::vec3 f = p - glm::vec3(static_cast<float>(p0.x),
                                    static_cast<float>(p0.y),
                                    static_cast<float>(p0.z));

  glm::vec3 irr_sum(0.0f);
  float weight_sum = 0.0f;
  for (int dz = 0; dz < 2; ++dz) {
    const int cz = dz == 0 ? p0.z : p1.z;
    const float wz = dz == 0 ? (1.0f - f.z) : f.z;
    for (int dy = 0; dy < 2; ++dy) {
      const int cy = dy == 0 ? p0.y : p1.y;
      const float wy = dy == 0 ? (1.0f - f.y) : f.y;
      for (int dx = 0; dx < 2; ++dx) {
        const int cx = dx == 0 ? p0.x : p1.x;
        const float wx = dx == 0 ? (1.0f - f.x) : f.x;
        const float w = wx * wy * wz;
        const size_t idx =
            static_cast<size_t>(cx) +
            static_cast<size_t>(cy) * k_sdfgi_probe_resolution +
            static_cast<size_t>(cz) * k_sdfgi_probe_resolution *
                k_sdfgi_probe_resolution;
        const glm::vec4 sample = probes[idx];
        if (sample.a > k_sdfgi_probe_min_history_weight) {
          irr_sum += glm::max(glm::vec3(sample.r, sample.g, sample.b),
                              glm::vec3(0.0f)) *
                     w;
          weight_sum += w;
        }
      }
    }
  }
  return weight_sum > 1e-5f ? (irr_sum / weight_sum) : glm::vec3(0.0f);
}

/// CPU reference twin of Step 4 `lookFlags.z >= 1.5` deferred diffuse indirect
/// contribution in `engine/shaders/deferred_lighting.slang`:
///   albedo * (sampleSdfgiProbeIrradiance(worldPos) / PI)
inline glm::vec3 sdfgiEvaluateDeferredProbeDiffuseCpu(
    const SdfgiCascadeSet& set,
    const glm::vec4* const probe_volumes[k_sdfgi_cascade_count],
    const glm::vec3& world_pos, const glm::vec3& albedo) {
  const glm::vec3 irradiance =
      sdfgiSampleProbesTrilinearCpu(set, probe_volumes, world_pos);
  return albedo * (irradiance / k_sdfgi_probe_lambert_pi);
}

/// Maps 2D slice UV in [0, 1]^2 and normalized slice depth in [0, 1] to 3D
/// cascade UVW in [0, 1]^3 for the chosen slice axis.
inline glm::vec3 sdfgiSliceUvToUvw(SdfgiSliceAxis axis, float slice_position,
                                   const glm::vec2& uv) {
  const float s = clampSdfgiSlicePosition(slice_position);
  switch (axis) {
    case SdfgiSliceAxis::x:
      return glm::vec3(s, uv.x, 1.0f - uv.y);
    case SdfgiSliceAxis::y:
      return glm::vec3(uv.x, s, 1.0f - uv.y);
    case SdfgiSliceAxis::z:
    default:
      return glm::vec3(uv.x, 1.0f - uv.y, s);
  }
}

/// Exact closest point on triangle (a, b, c) to query point `p`
/// (Christer Ericson, Real-Time Collision Detection). Mirrored in Slang.
inline glm::vec3 sdfgiClosestPointOnTriangle(const glm::vec3& p,
                                             const glm::vec3& a,
                                             const glm::vec3& b,
                                             const glm::vec3& c) {
  const glm::vec3 ab = b - a;
  const glm::vec3 ac = c - a;
  const glm::vec3 ap = p - a;
  const float d1 = glm::dot(ab, ap);
  const float d2 = glm::dot(ac, ap);
  if (d1 <= 0.0f && d2 <= 0.0f) {
    return a;
  }

  const glm::vec3 bp = p - b;
  const float d3 = glm::dot(ab, bp);
  const float d4 = glm::dot(ac, bp);
  if (d3 >= 0.0f && d4 <= d3) {
    return b;
  }

  const float vc = d1 * d4 - d3 * d2;
  if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
    const float v = d1 / std::max(d1 - d3, 1e-12f);
    return a + v * ab;
  }

  const glm::vec3 cp = p - c;
  const float d5 = glm::dot(ab, cp);
  const float d6 = glm::dot(ac, cp);
  if (d6 >= 0.0f && d5 <= d6) {
    return c;
  }

  const float vb = d5 * d2 - d1 * d6;
  if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
    const float w = d2 / std::max(d2 - d6, 1e-12f);
    return a + w * ac;
  }

  const float va = d3 * d6 - d5 * d4;
  if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
    const float denom = (d4 - d3) + (d5 - d6);
    const float w = (d4 - d3) / std::max(denom, 1e-12f);
    return b + w * (c - b);
  }

  const float denom = 1.0f / std::max(va + vb + vc, 1e-12f);
  const float v = vb * denom;
  const float w = vc * denom;
  return a + ab * v + ac * w;
}

/// CPU reference twin of the GPU finalize pass: returns (albedo.rgb, signed_dist).
BLUNDER_CORE_API glm::vec4 sdfgiEvaluateVoxelCpu(const glm::vec3& world_pos,
                                const SdfgiTriangleGpu* triangles,
                                size_t triangle_count, float max_distance,
                                float tie_epsilon = 1e-4f);

/// Reads initial slice debug configuration from environment variables:
///   BLUNDER_SDFGI_SLICE_DEBUG=1
///   BLUNDER_SDFGI_SLICE_CASCADE=0|1|2|3
///   BLUNDER_SDFGI_SLICE_AXIS=x|y|z
///   BLUNDER_SDFGI_SLICE_POS=0.0..1.0
///   BLUNDER_SDFGI_SLICE_MODE=sdf|split|albedo|radiance
BLUNDER_CORE_API SdfgiSliceDebugSettings sdfgiSliceDebugSettingsFromEnv();

/// Builds Step 2 light-injection inputs from the active scene's primary
/// directional sun light and WorldEnvironment procedural sky settings (falling
/// back to editor directional light when `scene == nullptr`).
BLUNDER_CORE_API SdfgiLightInjectInputs buildSdfgiLightInjectInputs(
    const SceneInstance* scene, const EnvironmentComponent* world_env,
    bool environment_enabled, const glm::vec3* fallback_sun_dir = nullptr,
    const glm::vec3* fallback_sun_color = nullptr);

/// Path/name heuristic using existing engine conventions (large-scene foliage
/// libraries, bushes, shrubs, grass, leaves).
BLUNDER_CORE_API bool pathLooksLikeSdfgiVegetation(const char* path_or_name);

/// Material/path check using existing engine paper-card flags & glTF helpers.
BLUNDER_CORE_API bool materialLooksLikeSdfgiPaperSheet(const MaterialAsset* material,
                                      const char* mesh_path);

/// Classifies whether a scene MeshRendererComponent should be voxelized into
/// the SDFGI cascade (static opaque meshes only; excludes paper sheets,
/// vegetation, water films, transparent/alpha-mask, skinned, and dynamic rigs).
BLUNDER_CORE_API SdfgiMeshExclusionReason classifyMeshForSdfgi(
    const SceneInstance& scene, EntityId entity_id,
    const MeshRendererComponent& renderer);

/// Gathers world-space triangles + linear albedo from static opaque meshes in
/// `scene`. Oversized triangles (longest edge > `max_edge_length`) are
/// midpoint-subdivided so GPU voxelization loops stay bounded and uniform.
BLUNDER_CORE_API void gatherSdfgiStaticOpaqueTriangles(
    const SceneInstance& scene,
    eastl::vector<SdfgiTriangleGpu>& out_triangles,
    SdfgiGatherStats* out_stats = nullptr, float max_edge_length = 4.0f);

BLUNDER_CORE_API const char* sdfgiExclusionReasonName(SdfgiMeshExclusionReason reason);
BLUNDER_CORE_API const char* sdfgiSliceAxisName(SdfgiSliceAxis axis);
BLUNDER_CORE_API const char* sdfgiSliceModeName(SdfgiSliceVisualMode mode);

}  // namespace Blunder
