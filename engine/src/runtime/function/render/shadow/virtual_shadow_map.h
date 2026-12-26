#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "runtime/core/math/coordinate_system.h"

namespace Blunder {

inline constexpr uint32_t k_vsm_page_texels = 128u;
inline constexpr uint32_t k_vsm_pages_per_axis = 128u;
inline constexpr uint32_t k_vsm_first_level = 6u;
inline constexpr uint32_t k_vsm_last_level = 10u;
inline constexpr uint32_t k_vsm_level_count =
    k_vsm_last_level - k_vsm_first_level + 1u;
inline constexpr uint32_t k_vsm_pages_per_level =
    k_vsm_pages_per_axis * k_vsm_pages_per_axis;
inline constexpr uint32_t k_vsm_virtual_pages =
    k_vsm_level_count * k_vsm_pages_per_level;
inline constexpr uint32_t k_vsm_physical_pages = 512u;
inline constexpr uint32_t k_vsm_unmarked_page = 0xFFFFFFFFu;
/// Keep unmarked physical pages sampleable for this many compact ticks so a
/// faster Play camera does not flash fully-lit holes. Frame-counted, not wall
/// time: at 3 FPS a delay of 2 held ~600 ms; at 14 FPS it held ~140 ms.
inline constexpr uint32_t k_vsm_reuse_delay_frames = 8u;
inline constexpr uint32_t k_max_point_shadow_maps = 8u;
inline constexpr uint32_t k_max_spot_shadow_maps = 8u;
inline constexpr uint32_t k_local_shadow_map_size = 512u;
inline constexpr float k_vsm_near_plane = 0.05f;
inline constexpr float k_vsm_far_plane = 2048.0f;
/// `shadowParams.x` (0.002) is a perspective cube/spot NDC bias. On this
/// linear 2048-deep map it is ~4 m, which lifted canopy shadows off the
/// trunks and left a lit gap. Five centimetres stays inside the raster slope
/// bias and still registers a branch.
inline constexpr float k_vsm_receiver_bias_world = 0.05f;
/// Look-at sits this far up-light of the camera. An eye on the camera clips
/// every caster between the sun and the lens, so those trees never reach the
/// page and the ground under them stays fully lit.
inline constexpr float k_vsm_light_eye_back = 256.0f;
inline constexpr float k_point_shadow_near = 0.05f;

/// axis_x.w packing shared with pbr / deferred lighting shaders.
inline constexpr float k_shadow_code_none = 0.0f;
inline constexpr float k_shadow_code_directional = 1.0f;
inline constexpr float k_shadow_code_point_base = 2.0f;
inline constexpr float k_shadow_code_spot_base = 10.0f;

struct ShadowSamplingUniform {
  glm::vec4 vsm_origin_levels{0.0f, 0.0f, 0.0f, 6.0f};
  glm::vec4 vsm_params{10.0f, 128.0f, 1.0f / 128.0f, 0.0f};
  glm::mat4 vsm_light_view{1.0f};
  glm::mat4 spot_view_projections[8]{};
};

inline float vsmClipmapRadius(uint32_t level) {
  return static_cast<float>(1u << (level + 1u));
}

inline uint32_t vsmVirtualPageIndex(uint32_t level, uint32_t page_x,
                                    uint32_t page_y) {
  const uint32_t local = level - k_vsm_first_level;
  return local * k_vsm_pages_per_level + page_y * k_vsm_pages_per_axis + page_x;
}

inline uint64_t vsmPageTableBytes() {
  return sizeof(uint32_t) * static_cast<uint64_t>(k_vsm_virtual_pages);
}

inline uint64_t vsmPhysicalPoolBytes() {
  return static_cast<uint64_t>(k_vsm_physical_pages) * k_vsm_page_texels *
         k_vsm_page_texels * 4ull;
}

/// Light view looking along `light_dir` (shine / emit, sun onto the scene),
/// with the eye `k_vsm_light_eye_back` up-light of `camera_pos`. Pass `-L`,
/// not shading L: lookAt is −Z forward so `glm::orthoZO` near/far contain
/// casters. The clipmap stays centered on the camera in light XY because the
/// offset is only along the shine axis.
inline glm::mat4 makeVsmLightView(const glm::vec3& light_dir,
                                  const glm::vec3& camera_pos) {
  glm::vec3 z = glm::length(light_dir) > 1e-4f ? glm::normalize(light_dir)
                                               : glm::vec3(0.45f, 0.7f, 0.55f);
  glm::vec3 up = kWorldUp;
  if (std::abs(glm::dot(z, up)) > 0.95f) {
    up = kWorldForward;
  }
  const glm::vec3 eye = camera_pos - z * k_vsm_light_eye_back;
  return glm::lookAt(eye, eye + z, up);
}

/// Compare depth for a receiver. Matches `sampleVsmPages`: pull the receiver
/// `k_vsm_receiver_bias_world` toward the light, then map with the page near/far.
inline float vsmReceiverCompareDepth(float light_view_z) {
  const float dist = -light_view_z - k_vsm_receiver_bias_world;
  const float z = (dist - k_vsm_near_plane) /
                  (k_vsm_far_plane - k_vsm_near_plane);
  return std::clamp(z, 0.0f, 1.0f);
}

/// Finest clipmap page, in light-space units. Snapping the eye to this grid
/// keeps a static page's world rectangle fixed while the camera stays inside it.
inline float vsmFinestPageSize() {
  return (2.0f * vsmClipmapRadius(k_vsm_first_level)) /
         static_cast<float>(k_vsm_pages_per_axis);
}

/// Stored VSM page depth for a lookAt / orthoZO light-space point.
inline float vsmLightSpaceClipDepth(float light_view_z) {
  const float z = (-light_view_z - k_vsm_near_plane) /
                  (k_vsm_far_plane - k_vsm_near_plane);
  return std::clamp(z, 0.0f, 1.0f);
}

inline glm::vec3 vsmWorldToLight(const glm::mat4& light_view,
                                 const glm::vec3& world) {
  const glm::vec4 p = light_view * glm::vec4(world, 1.0f);
  return glm::vec3(p);
}

/// `makeVsmLightView`, with the eye snapped to the finest page grid in the
/// absolute light frame (world origin, same axes). `out_snap_xy` is that
/// snapped light-space XY. A camera move smaller than half a page does not
/// change the view, so a cached page stays valid.
inline glm::mat4 makeVsmLightViewSnapped(const glm::vec3& light_dir,
                                         const glm::vec3& camera_pos,
                                         glm::vec2* out_snap_xy) {
  const glm::mat4 abs_view = makeVsmLightView(light_dir, glm::vec3(0.0f));
  const glm::vec3 cam_light = vsmWorldToLight(abs_view, camera_pos);
  const float page = vsmFinestPageSize();
  const float sx = std::nearbyint(cam_light.x / page) * page;
  const float sy = std::nearbyint(cam_light.y / page) * page;
  if (out_snap_xy != nullptr) {
    *out_snap_xy = glm::vec2(sx, sy);
  }
  const glm::vec3 snapped = glm::vec3(
      glm::inverse(abs_view) * glm::vec4(sx, sy, cam_light.z, 1.0f));
  return makeVsmLightView(light_dir, snapped);
}

/// Hold the previous snap until the camera walks this far (in finest pages)
/// from it. nearbyint flips at 0.5; 0.6 pages of hysteresis stops that edge
/// from oscillating while the follow camera creeps.
inline constexpr float k_vsm_snap_hold_pages = 0.6f;

/// True when `camera_pos` is still inside the hold radius of `snap_xy`.
/// `light_dir` must be the same shine vector passed to `makeVsmLightViewSnapped`.
inline bool vsmKeepSnap(const glm::vec2& snap_xy, const glm::vec3& light_dir,
                        const glm::vec3& camera_pos,
                        float hold_pages = k_vsm_snap_hold_pages) {
  const glm::mat4 abs_view = makeVsmLightView(light_dir, glm::vec3(0.0f));
  const glm::vec3 cam_light = vsmWorldToLight(abs_view, camera_pos);
  const float page = vsmFinestPageSize();
  const float dx = cam_light.x - snap_xy.x;
  const float dy = cam_light.y - snap_xy.y;
  const float hold = hold_pages * page;
  return (dx * dx + dy * dy) < (hold * hold);
}

/// Returns false when the light-space point is outside the clipmap level.
inline bool vsmLightToPage(const glm::vec3& light_pos, uint32_t level,
                           uint32_t& out_page_x, uint32_t& out_page_y,
                           glm::vec2& out_page_uv) {
  const float radius = vsmClipmapRadius(level);
  const float u = light_pos.x / (2.0f * radius) + 0.5f;
  const float v = light_pos.y / (2.0f * radius) + 0.5f;
  if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) {
    return false;
  }
  const float scaled_x = u * static_cast<float>(k_vsm_pages_per_axis);
  const float scaled_y = v * static_cast<float>(k_vsm_pages_per_axis);
  out_page_x = static_cast<uint32_t>(scaled_x);
  out_page_y = static_cast<uint32_t>(scaled_y);
  if (out_page_x >= k_vsm_pages_per_axis) {
    out_page_x = k_vsm_pages_per_axis - 1u;
  }
  if (out_page_y >= k_vsm_pages_per_axis) {
    out_page_y = k_vsm_pages_per_axis - 1u;
  }
  out_page_uv = glm::vec2(scaled_x - static_cast<float>(out_page_x),
                          scaled_y - static_cast<float>(out_page_y));
  return true;
}

/// Virtual page covering `world` at `level`, if it is in range.
inline bool vsmWorldPageIndex(const glm::mat4& light_view,
                              const glm::vec3& world, uint32_t level,
                              uint32_t* out_index) {
  if (out_index == nullptr || level < k_vsm_first_level ||
      level > k_vsm_last_level) {
    return false;
  }
  uint32_t page_x = 0;
  uint32_t page_y = 0;
  glm::vec2 uv(0.0f);
  if (!vsmLightToPage(vsmWorldToLight(light_view, world), level, page_x, page_y,
                      uv)) {
    return false;
  }
  *out_index = vsmVirtualPageIndex(level, page_x, page_y);
  return true;
}

/// Marks the virtual page covering `world` at `level` if it is in range.
inline bool vsmMarkWorldPage(const glm::mat4& light_view,
                             const glm::vec3& world, uint32_t level,
                             uint32_t* page_flags) {
  uint32_t index = 0;
  if (page_flags == nullptr || !vsmWorldPageIndex(light_view, world, level, &index)) {
    return false;
  }
  page_flags[index] = 1u;
  return true;
}

/// Host mirror of `sampleVsmPages`. The finest mapped clipmap that contains
/// the receiver wins. A hole falls through to the next coarser page. Only a
/// miss at every level is the fully-lit sentinel.
inline uint32_t vsmSampleTableSlot(const glm::mat4& light_view,
                                   const glm::vec3& world,
                                   const uint32_t* page_table) {
  if (page_table == nullptr) {
    return k_vsm_unmarked_page;
  }
  const glm::vec3 light_pos = vsmWorldToLight(light_view, world);
  for (uint32_t level = k_vsm_first_level; level <= k_vsm_last_level; ++level) {
    uint32_t page_x = 0;
    uint32_t page_y = 0;
    glm::vec2 uv(0.0f);
    if (!vsmLightToPage(light_pos, level, page_x, page_y, uv)) {
      continue;
    }
    const uint32_t virt = vsmVirtualPageIndex(level, page_x, page_y);
    if (page_table[virt] == k_vsm_unmarked_page) {
      continue;
    }
    return page_table[virt];
  }
  return k_vsm_unmarked_page;
}

/// Keep single-page 2x2 PCF taps (offset +/- 1 texel) strictly inside the
/// physical page's outermost texel centers [0.5 * texel, 1.0 - 0.5 * texel].
/// Border-white is fully lit.
inline glm::vec2 vsmInsetPageUv(glm::vec2 page_uv, float texel) {
  const float lo = 1.55f * texel;
  const float hi = 1.0f - lo;
  page_uv.x = std::clamp(page_uv.x, lo, hi);
  page_uv.y = std::clamp(page_uv.y, lo, hi);
  return page_uv;
}

/// Clamp a single hardware-filtered VSM comparison tap strictly inside the
/// outermost texel centers [0.5 * texel, 1.0 - 0.5 * texel] with a 0.05-texel
/// rounding guard so CLAMP_TO_BORDER white has identically 0.0 weight.
inline glm::vec2 vsmSafeSingleTapUv(glm::vec2 page_uv, float texel) {
  const float lo = 0.55f * texel;
  const float hi = 1.0f - lo;
  page_uv.x = std::clamp(page_uv.x, lo, hi);
  page_uv.y = std::clamp(page_uv.y, lo, hi);
  return page_uv;
}

struct VsmCrossPageTap {
  uint32_t physical_slot{k_vsm_unmarked_page};
  glm::vec2 page_uv{0.0f};
  bool crossed_page{false};
  bool used_fallback{false};
};

/// Host mirror of cross-page tap resolution inside `sampleVsmPages`.
/// Resolves `scaled + offset_texels * texel` into an adjacent mapped page
/// when crossing a boundary, or clamps into the current physical page if the
/// neighbor is out of bounds or unmapped.
inline VsmCrossPageTap vsmCrossPageTap(glm::vec2 scaled,
                                       glm::vec2 offset_texels,
                                       uint32_t level,
                                       uint32_t page_x,
                                       uint32_t page_y,
                                       uint32_t physical_slot,
                                       const uint32_t* page_table,
                                       float texel) {
  VsmCrossPageTap out{};
  out.physical_slot = physical_slot;
  const glm::vec2 tap_scaled = scaled + offset_texels * texel;
  const int32_t tap_x = static_cast<int32_t>(std::floor(tap_scaled.x));
  const int32_t tap_y = static_cast<int32_t>(std::floor(tap_scaled.y));
  if (tap_x == static_cast<int32_t>(page_x) &&
      tap_y == static_cast<int32_t>(page_y)) {
    const float lx = tap_scaled.x - static_cast<float>(page_x);
    const float ly = tap_scaled.y - static_cast<float>(page_y);
    out.page_uv = vsmSafeSingleTapUv(glm::vec2(lx, 1.0f - ly), texel);
    return out;
  }
  if (page_table != nullptr && tap_x >= 0 && tap_y >= 0 &&
      tap_x < static_cast<int32_t>(k_vsm_pages_per_axis) &&
      tap_y < static_cast<int32_t>(k_vsm_pages_per_axis)) {
    const uint32_t virt = vsmVirtualPageIndex(
        level, static_cast<uint32_t>(tap_x), static_cast<uint32_t>(tap_y));
    const uint32_t neighbor_slot = page_table[virt];
    if (neighbor_slot != k_vsm_unmarked_page) {
      out.physical_slot = neighbor_slot;
      out.crossed_page = true;
      const float lx = tap_scaled.x - std::floor(tap_scaled.x);
      const float ly = tap_scaled.y - std::floor(tap_scaled.y);
      out.page_uv = vsmSafeSingleTapUv(glm::vec2(lx, 1.0f - ly), texel);
      return out;
    }
  }
  out.used_fallback = true;
  const float lx =
      std::clamp(tap_scaled.x - static_cast<float>(page_x), 0.0f, 1.0f);
  const float ly =
      std::clamp(tap_scaled.y - static_cast<float>(page_y), 0.0f, 1.0f);
  out.page_uv = vsmSafeSingleTapUv(glm::vec2(lx, 1.0f - ly), texel);
  return out;
}

struct VsmCompactResult {
  uint32_t assigned{0};
  uint32_t overflow{0};
};

/// Compact from a stamped virtual-page list. Unmarks the previous physical
/// slots instead of scanning all `k_vsm_virtual_pages` flags.
inline VsmCompactResult vsmCompactMarkedPages(const uint32_t* marked_virt,
                                              uint32_t marked_count,
                                              uint32_t* page_table,
                                              uint32_t* physical_to_virtual,
                                              uint32_t physical_capacity) {
  VsmCompactResult result{};
  if (page_table == nullptr) {
    return result;
  }
  if (physical_to_virtual != nullptr) {
    for (uint32_t i = 0; i < physical_capacity; ++i) {
      const uint32_t virt = physical_to_virtual[i];
      if (virt < k_vsm_virtual_pages) {
        page_table[virt] = k_vsm_unmarked_page;
      }
      physical_to_virtual[i] = k_vsm_unmarked_page;
    }
  }
  if (marked_virt == nullptr || marked_count == 0) {
    return result;
  }
  struct MarkedPage {
    uint32_t virt;
    uint32_t level;
    uint32_t dist2;
  };
  std::vector<MarkedPage> marked;
  marked.reserve(marked_count);
  const int32_t center = static_cast<int32_t>(k_vsm_pages_per_axis / 2u);
  for (uint32_t n = 0; n < marked_count; ++n) {
    const uint32_t i = marked_virt[n];
    if (i >= k_vsm_virtual_pages) {
      continue;
    }
    const uint32_t local = i % k_vsm_pages_per_level;
    const int32_t page_x = static_cast<int32_t>(local % k_vsm_pages_per_axis);
    const int32_t page_y = static_cast<int32_t>(local / k_vsm_pages_per_axis);
    const int32_t dx = page_x - center;
    const int32_t dy = page_y - center;
    marked.push_back(MarkedPage{i, i / k_vsm_pages_per_level,
                                static_cast<uint32_t>(dx * dx + dy * dy)});
  }
  std::sort(marked.begin(), marked.end(),
            [](const MarkedPage& a, const MarkedPage& b) {
              if (a.level != b.level) {
                return a.level < b.level;
              }
              if (a.dist2 != b.dist2) {
                return a.dist2 < b.dist2;
              }
              return a.virt < b.virt;
            });
  for (const MarkedPage& page : marked) {
    if (page_table[page.virt] != k_vsm_unmarked_page) {
      continue;
    }
    if (result.assigned >= physical_capacity) {
      ++result.overflow;
      continue;
    }
    page_table[page.virt] = result.assigned;
    if (physical_to_virtual != nullptr) {
      physical_to_virtual[result.assigned] = page.virt;
    }
    ++result.assigned;
  }
  return result;
}

/// CPU compact used by tests and as the host-side mirror of the GPU compact.
/// Overflow drops coarsest pages first, then pages farthest from clipmap center
/// (camera). Index order alone kept the −XY corner and missed the courtyard.
inline VsmCompactResult vsmCompactPages(const uint32_t* page_flags,
                                        uint32_t* page_table,
                                        uint32_t* physical_to_virtual,
                                        uint32_t physical_capacity) {
  VsmCompactResult result{};
  if (page_flags == nullptr || page_table == nullptr) {
    return result;
  }
  for (uint32_t i = 0; i < k_vsm_virtual_pages; ++i) {
    page_table[i] = k_vsm_unmarked_page;
  }
  if (physical_to_virtual != nullptr) {
    for (uint32_t i = 0; i < physical_capacity; ++i) {
      physical_to_virtual[i] = k_vsm_unmarked_page;
    }
  }
  struct MarkedPage {
    uint32_t virt;
    uint32_t level;
    uint32_t dist2;
  };
  std::vector<MarkedPage> marked;
  marked.reserve(512);
  const int32_t center = static_cast<int32_t>(k_vsm_pages_per_axis / 2u);
  for (uint32_t i = 0; i < k_vsm_virtual_pages; ++i) {
    if (page_flags[i] == 0u) {
      continue;
    }
    const uint32_t local = i % k_vsm_pages_per_level;
    const int32_t page_x = static_cast<int32_t>(local % k_vsm_pages_per_axis);
    const int32_t page_y = static_cast<int32_t>(local / k_vsm_pages_per_axis);
    const int32_t dx = page_x - center;
    const int32_t dy = page_y - center;
    marked.push_back(MarkedPage{i, i / k_vsm_pages_per_level,
                                static_cast<uint32_t>(dx * dx + dy * dy)});
  }
  std::sort(marked.begin(), marked.end(),
            [](const MarkedPage& a, const MarkedPage& b) {
              if (a.level != b.level) {
                return a.level < b.level;
              }
              if (a.dist2 != b.dist2) {
                return a.dist2 < b.dist2;
              }
              return a.virt < b.virt;
            });
  for (const MarkedPage& page : marked) {
    if (result.assigned >= physical_capacity) {
      ++result.overflow;
      continue;
    }
    page_table[page.virt] = result.assigned;
    if (physical_to_virtual != nullptr) {
      physical_to_virtual[result.assigned] = page.virt;
    }
    ++result.assigned;
  }
  return result;
}

inline glm::mat4 vsmPageViewProjection(const glm::mat4& light_view,
                                       uint32_t level, uint32_t page_x,
                                       uint32_t page_y) {
  const float radius = vsmClipmapRadius(level);
  const float page_size = (2.0f * radius) / static_cast<float>(k_vsm_pages_per_axis);
  const float left = -radius + static_cast<float>(page_x) * page_size;
  const float right = left + page_size;
  const float bottom = -radius + static_cast<float>(page_y) * page_size;
  const float top = bottom + page_size;
  // Vulkan's NDC y=-1 is the top of the attachment. Swap the ortho Y range so
  // light-space bottom is the bottom of the page. Negating only proj[1][1]
  // mirrors an off-center page through Y=0 and clips it, which drew blank
  // pages and shadow blobs that did not sit on the trunks. The sampler flips
  // page UV.y to match this.
  glm::mat4 proj = glm::orthoZO(left, right, top, bottom, k_vsm_near_plane,
                                k_vsm_far_plane);
  return proj * light_view;
}

/// Absolute light-space page. Stable across a snap jump when the world
/// rectangle does not move, so a cached physical page can be reused.
struct VsmPageKey {
  int32_t abs_x{0};
  int32_t abs_y{0};
  uint32_t level{0};
};

inline VsmPageKey vsmAbsolutePageKey(const glm::vec2& snap_xy, uint32_t level,
                                    uint32_t page_x, uint32_t page_y) {
  const double page = (2.0 * static_cast<double>(vsmClipmapRadius(level))) /
                      static_cast<double>(k_vsm_pages_per_axis);
  const double radius = static_cast<double>(vsmClipmapRadius(level));
  const double left = -radius + static_cast<double>(page_x) * page;
  const double bottom = -radius + static_cast<double>(page_y) * page;
  VsmPageKey key{};
  key.abs_x = static_cast<int32_t>(
      std::floor((static_cast<double>(snap_xy.x) + left) / page));
  key.abs_y = static_cast<int32_t>(
      std::floor((static_cast<double>(snap_xy.y) + bottom) / page));
  key.level = level;
  return key;
}

struct VsmMarkedPageKey {
  uint32_t virt{0};
  int32_t abs_x{0};
  int32_t abs_y{0};
  uint32_t level{0};
};

struct VsmCacheSlot {
  uint32_t virt{k_vsm_unmarked_page};
  int32_t abs_x{0};
  int32_t abs_y{0};
  uint32_t level{0};
  uint32_t occupied{0};
  uint32_t used_frame{0};
  uint8_t dirty{0};
};

struct VsmCacheResult {
  uint32_t assigned{0};
  uint32_t overflow{0};
  uint32_t redraw_count{0};
  bool table_changed{false};
};

inline uint32_t vsmHashPageKey(int32_t abs_x, int32_t abs_y, uint32_t level) {
  uint32_t h = static_cast<uint32_t>(abs_x) * 0x9e3779b1u;
  h ^= static_cast<uint32_t>(abs_y) * 0x85ebca77u;
  h ^= level * 0xc2b2ae3du;
  h ^= h >> 16u;
  h *= 0x7feb352du;
  h ^= h >> 15u;
  return h;
}

/// Test whether an orthographic shadow page frustum overlaps a world AABB.
/// Returns true for non-ortho projections.
inline bool vsmOrthoPageOverlapsAabb(const glm::mat4& view_proj,
                                     const glm::vec3& world_min,
                                     const glm::vec3& world_max) {
  const bool is_ortho =
      std::fabs(view_proj[3][3] - 1.0f) < 1e-4f &&
      std::fabs(view_proj[0][3]) < 1e-4f &&
      std::fabs(view_proj[1][3]) < 1e-4f &&
      std::fabs(view_proj[2][3]) < 1e-4f;
  if (!is_ortho) {
    return true;
  }
  float min_x = std::numeric_limits<float>::max();
  float max_x = -std::numeric_limits<float>::max();
  float min_y = std::numeric_limits<float>::max();
  float max_y = -std::numeric_limits<float>::max();
  for (int i = 0; i < 8; ++i) {
    const glm::vec3 corner((i & 1) ? world_max.x : world_min.x,
                           (i & 2) ? world_max.y : world_min.y,
                           (i & 4) ? world_max.z : world_min.z);
    const glm::vec4 clip = view_proj * glm::vec4(corner, 1.0f);
    min_x = std::min(min_x, clip.x);
    max_x = std::max(max_x, clip.x);
    min_y = std::min(min_y, clip.y);
    max_y = std::max(max_y, clip.y);
  }
  return max_x >= -1.0f && min_x <= 1.0f && max_y >= -1.0f && min_y <= 1.0f;
}

/// Project a world AABB (padded by `margin_world` in light XY for PCF safety)
/// across all clipmap levels and invoke `on_resident_virt(virt)` for every
/// overlapping resident virtual page index without imposing a truncation cap.
template <typename Callback>
inline void vsmForEachAabbPage(const glm::mat4& light_view,
                               const glm::vec3& world_min,
                               const glm::vec3& world_max,
                               const uint32_t* page_table,
                               size_t page_table_size,
                               float margin_world,
                               Callback&& on_resident_virt) {
  if (page_table == nullptr) {
    return;
  }
  float min_lx = std::numeric_limits<float>::max();
  float max_lx = -std::numeric_limits<float>::max();
  float min_ly = std::numeric_limits<float>::max();
  float max_ly = -std::numeric_limits<float>::max();
  for (int i = 0; i < 8; ++i) {
    const glm::vec3 corner((i & 1) ? world_max.x : world_min.x,
                           (i & 2) ? world_max.y : world_min.y,
                           (i & 4) ? world_max.z : world_min.z);
    const glm::vec3 lp = vsmWorldToLight(light_view, corner);
    min_lx = std::min(min_lx, lp.x);
    max_lx = std::max(max_lx, lp.x);
    min_ly = std::min(min_ly, lp.y);
    max_ly = std::max(max_ly, lp.y);
  }
  min_lx -= margin_world;
  max_lx += margin_world;
  min_ly -= margin_world;
  max_ly += margin_world;

  for (uint32_t level = k_vsm_first_level; level <= k_vsm_last_level; ++level) {
    const float radius = vsmClipmapRadius(level);
    if (max_lx < -radius || min_lx > radius || max_ly < -radius ||
        min_ly > radius) {
      continue;
    }
    const float inv_page =
        static_cast<float>(k_vsm_pages_per_axis) / (2.0f * radius);
    const int32_t axis_max = static_cast<int32_t>(k_vsm_pages_per_axis) - 1;
    const int32_t min_px = std::clamp(
        static_cast<int32_t>(std::floor((min_lx + radius) * inv_page)), 0,
        axis_max);
    const int32_t max_px = std::clamp(
        static_cast<int32_t>(std::floor((max_lx + radius) * inv_page)), 0,
        axis_max);
    const int32_t min_py = std::clamp(
        static_cast<int32_t>(std::floor((min_ly + radius) * inv_page)), 0,
        axis_max);
    const int32_t max_py = std::clamp(
        static_cast<int32_t>(std::floor((max_ly + radius) * inv_page)), 0,
        axis_max);

    for (int32_t py = min_py; py <= max_py; ++py) {
      for (int32_t px = min_px; px <= max_px; ++px) {
        const uint32_t virt = vsmVirtualPageIndex(
            level, static_cast<uint32_t>(px), static_cast<uint32_t>(py));
        if (virt < page_table_size &&
            page_table[virt] != k_vsm_unmarked_page) {
          on_resident_virt(virt);
        }
      }
    }
  }
}

/// Project a world AABB (padded by `margin_world` in light XY for PCF safety)
/// across all clipmap levels and return up to `max_out` overlapping resident
/// virtual page indices (use `vsmForEachAabbPage` to avoid truncation).
inline uint32_t vsmCollectAabbPages(const glm::mat4& light_view,
                                    const glm::vec3& world_min,
                                    const glm::vec3& world_max,
                                    const uint32_t* page_table,
                                    size_t page_table_size,
                                    float margin_world,
                                    uint32_t* out_virts,
                                    uint32_t max_out) {
  if (page_table == nullptr || out_virts == nullptr || max_out == 0u) {
    return 0u;
  }
  uint32_t count = 0u;
  vsmForEachAabbPage(light_view, world_min, world_max, page_table,
                     page_table_size, margin_world, [&](uint32_t virt) {
                       if (count < max_out) {
                         out_virts[count++] = virt;
                       }
                     });
  return count;
}

inline bool vsmPageKeyEqual(const VsmCacheSlot& slot, const VsmMarkedPageKey& key) {
  return slot.occupied != 0u && slot.abs_x == key.abs_x && slot.abs_y == key.abs_y &&
         slot.level == key.level;
}

/// Keep physical pages whose absolute key is still marked. Newly assigned
/// pages, and every kept page when `invalidate_content` is set, are listed in
/// `redraw_phys`. `drop_cache` forgets keys (light axes changed).
/// `reuse_delay` keeps an unmarked slot occupied for that many frames so the
/// other in-flight FIF can still sample it. Delayed virt entries are restored
/// only when that index is still free — a snap reuses clipmap cells, and
/// writing the old physical over the new mapping made `sampleVsmPages` read
/// empty/stale depth (fully lit). Last clipmap level is assigned first so a
/// fine stamp hole still has a coarse page. 0 is the old immediate-evict path.
inline VsmCacheResult vsmRetainCachedPages(const VsmMarkedPageKey* marked,
                                           uint32_t marked_count,
                                           uint32_t* page_table,
                                           VsmCacheSlot* slots,
                                           uint32_t physical_capacity,
                                           uint32_t* physical_to_virtual,
                                           uint32_t* redraw_phys,
                                           uint32_t redraw_capacity,
                                           bool drop_cache,
                                           bool invalidate_content,
                                           uint32_t frame = 0,
                                           uint32_t reuse_delay = 0) {
  VsmCacheResult result{};
  if (page_table == nullptr || slots == nullptr || physical_capacity == 0u) {
    return result;
  }
  std::array<uint32_t, k_vsm_physical_pages> old_virt_stack{};
  std::array<uint8_t, k_vsm_physical_pages> was_mapped_stack{};
  std::vector<uint32_t> old_virt_heap;
  std::vector<uint8_t> was_mapped_heap;
  uint32_t* old_virt = nullptr;
  uint8_t* was_mapped = nullptr;
  if (physical_capacity <= k_vsm_physical_pages) {
    old_virt = old_virt_stack.data();
    was_mapped = was_mapped_stack.data();
  } else {
    old_virt_heap.assign(physical_capacity, k_vsm_unmarked_page);
    was_mapped_heap.assign(physical_capacity, 0u);
    old_virt = old_virt_heap.data();
    was_mapped = was_mapped_heap.data();
  }
  for (uint32_t i = 0; i < physical_capacity; ++i) {
    const uint32_t prev_v =
        slots[i].occupied != 0u ? slots[i].virt : k_vsm_unmarked_page;
    old_virt[i] = prev_v;
    was_mapped[i] =
        (prev_v < k_vsm_virtual_pages && page_table[prev_v] == i) ? 1u : 0u;
    if (slots[i].occupied != 0u && slots[i].virt < k_vsm_virtual_pages) {
      page_table[slots[i].virt] = k_vsm_unmarked_page;
    }
    if (physical_to_virtual != nullptr) {
      physical_to_virtual[i] = k_vsm_unmarked_page;
    }
    if (drop_cache) {
      slots[i].occupied = 0u;
      slots[i].virt = k_vsm_unmarked_page;
      slots[i].dirty = 0u;
    }
  }
  struct Item {
    VsmMarkedPageKey key;
    uint32_t level_local;
    uint32_t dist2;
  };
  std::vector<Item> items;
  if (marked != nullptr && marked_count > 0u) {
    items.reserve(marked_count);
  }
  const int32_t center = static_cast<int32_t>(k_vsm_pages_per_axis / 2u);
  for (uint32_t n = 0; n < marked_count; ++n) {
    if (marked == nullptr) {
      break;
    }
    const VsmMarkedPageKey& key = marked[n];
    if (key.virt >= k_vsm_virtual_pages) {
      continue;
    }
    const uint32_t local = key.virt % k_vsm_pages_per_level;
    const int32_t page_x = static_cast<int32_t>(local % k_vsm_pages_per_axis);
    const int32_t page_y = static_cast<int32_t>(local / k_vsm_pages_per_axis);
    const int32_t dx = page_x - center;
    const int32_t dy = page_y - center;
    items.push_back(Item{key, key.virt / k_vsm_pages_per_level,
                         static_cast<uint32_t>(dx * dx + dy * dy)});
  }
  std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
    const bool a_fallback = a.key.level == k_vsm_last_level;
    const bool b_fallback = b.key.level == k_vsm_last_level;
    if (a_fallback != b_fallback) {
      return a_fallback;
    }
    if (a.level_local != b.level_local) {
      return a.level_local < b.level_local;
    }
    if (a.dist2 != b.dist2) {
      return a.dist2 < b.dist2;
    }
    return a.key.virt < b.key.virt;
  });
  const uint32_t resident = std::min(static_cast<uint32_t>(items.size()),
                                     physical_capacity);
  result.assigned = resident;
  result.overflow = static_cast<uint32_t>(items.size()) - resident;

  // Fixed-size stack open-addressed hash table for O(N) lookup when
  // physical_capacity fits k_vsm_physical_pages (512 -> 1024 buckets).
  constexpr uint32_t k_stack_buckets = k_vsm_physical_pages * 2u;
  constexpr uint32_t k_stack_mask = k_stack_buckets - 1u;
  std::array<uint8_t, k_vsm_physical_pages> reserved_stack{};
  std::array<int32_t, k_vsm_physical_pages> hit_stack{};
  std::vector<uint8_t> reserved_heap;
  std::vector<int32_t> hit_heap;
  uint8_t* reserved = nullptr;
  int32_t* hit = nullptr;
  if (physical_capacity <= k_vsm_physical_pages) {
    reserved = reserved_stack.data();
    hit = hit_stack.data();
    std::fill_n(hit, resident, -1);
  } else {
    reserved_heap.assign(physical_capacity, 0u);
    hit_heap.assign(resident, -1);
    reserved = reserved_heap.data();
    hit = hit_heap.data();
  }

  if (!drop_cache && physical_capacity <= k_vsm_physical_pages) {
    std::array<int32_t, k_stack_buckets> bucket_slot;
    bucket_slot.fill(-1);
    for (uint32_t s = 0; s < physical_capacity; ++s) {
      if (slots[s].occupied == 0u) {
        continue;
      }
      uint32_t b =
          vsmHashPageKey(slots[s].abs_x, slots[s].abs_y, slots[s].level) &
          k_stack_mask;
      while (bucket_slot[b] >= 0) {
        b = (b + 1u) & k_stack_mask;
      }
      bucket_slot[b] = static_cast<int32_t>(s);
    }
    for (uint32_t r = 0; r < resident; ++r) {
      const VsmMarkedPageKey& key = items[r].key;
      uint32_t b =
          vsmHashPageKey(key.abs_x, key.abs_y, key.level) & k_stack_mask;
      while (bucket_slot[b] >= 0) {
        const uint32_t s = static_cast<uint32_t>(bucket_slot[b]);
        if (reserved[s] == 0u && vsmPageKeyEqual(slots[s], key)) {
          hit[r] = static_cast<int32_t>(s);
          reserved[s] = 1u;
          break;
        }
        b = (b + 1u) & k_stack_mask;
      }
    }
  } else if (!drop_cache) {
    for (uint32_t r = 0; r < resident; ++r) {
      for (uint32_t s = 0; s < physical_capacity; ++s) {
        if (reserved[s] != 0u || !vsmPageKeyEqual(slots[s], items[r].key)) {
          continue;
        }
        hit[r] = static_cast<int32_t>(s);
        reserved[s] = 1u;
        break;
      }
    }
  }
  uint32_t free_cursor = 0u;
  for (uint32_t r = 0; r < resident; ++r) {
    uint32_t phys = 0;
    bool redraw = false;
    if (hit[r] >= 0) {
      phys = static_cast<uint32_t>(hit[r]);
      redraw = invalidate_content;
    } else {
      bool found = false;
      for (; free_cursor < physical_capacity; ++free_cursor) {
        if (reserved[free_cursor] != 0u) {
          continue;
        }
        if (!drop_cache && reuse_delay > 0u && slots[free_cursor].occupied != 0u &&
            slots[free_cursor].dirty == 0u &&
            (frame - slots[free_cursor].used_frame) < reuse_delay) {
          continue;
        }
        phys = free_cursor++;
        reserved[phys] = 1u;
        found = true;
        break;
      }
      if (!found) {
        if (result.assigned > 0u) {
          --result.assigned;
        }
        ++result.overflow;
        continue;
      }
      redraw = true;
    }
    VsmCacheSlot& slot = slots[phys];
    slot.virt = items[r].key.virt;
    slot.abs_x = items[r].key.abs_x;
    slot.abs_y = items[r].key.abs_y;
    slot.level = items[r].key.level;
    slot.occupied = 1u;
    slot.used_frame = frame;
    if (redraw) {
      slot.dirty = 1u;
    }
    if (old_virt[phys] != slot.virt || was_mapped[phys] == 0u) {
      result.table_changed = true;
    }
    page_table[slot.virt] = phys;
    if (physical_to_virtual != nullptr) {
      physical_to_virtual[phys] = slot.virt;
    }
    if (redraw && redraw_phys != nullptr && result.redraw_count < redraw_capacity) {
      redraw_phys[result.redraw_count++] = phys;
    }
  }
  for (uint32_t s = 0; s < physical_capacity; ++s) {
    if (reserved[s] != 0u) {
      continue;
    }
    // Never retain an unmarked dirty slot in reuse_delay: it has no valid
    // rendered depth and could be restored onto an unrelated virtual cell.
    if (!drop_cache && reuse_delay > 0u && slots[s].occupied != 0u &&
        slots[s].dirty == 0u &&
        (frame - slots[s].used_frame) < reuse_delay) {
      bool now_mapped = false;
      if (slots[s].virt < k_vsm_virtual_pages &&
          page_table[slots[s].virt] == k_vsm_unmarked_page) {
        page_table[slots[s].virt] = s;
        now_mapped = true;
        if (physical_to_virtual != nullptr) {
          physical_to_virtual[s] = slots[s].virt;
        }
      }
      if (now_mapped != (was_mapped[s] != 0u)) {
        result.table_changed = true;
      }
      continue;
    }
    if (was_mapped[s] != 0u) {
      result.table_changed = true;
    }
    slots[s].occupied = 0u;
    slots[s].virt = k_vsm_unmarked_page;
    slots[s].dirty = 0u;
    if (physical_to_virtual != nullptr) {
      physical_to_virtual[s] = k_vsm_unmarked_page;
    }
  }
  return result;
}

/// Partition dirty physical slots into pages to redraw this frame versus fine
/// static pages deferred to keep frame spikes bounded.
/// - Only slots actively mapped in `page_table[slots[s].virt] == s` are
///   eligible so unreferenced `reuse_delay` slots cannot clobber live entries.
/// - When `allow_budget` is false (e.g. frame 0), every dirty slot is queued.
/// - Level `k_vsm_last_level` fallback pages always bypass the budget so
///   receivers never fall through to unmapped holes.
/// - Deferred fine pages are temporarily unmapped in `page_table` until
///   rendered so receivers sample the resident coarse fallback instead of
///   stale/cleared depth. Returns true if any `page_table` entry was unmapped.
inline bool vsmSelectBudgetedStaticRedraws(VsmCacheSlot* slots,
                                           uint32_t physical_capacity,
                                           uint32_t* page_table,
                                           size_t page_table_size,
                                           bool allow_budget,
                                           uint32_t max_fine_static_redraws,
                                           std::vector<uint32_t>& out_redraw) {
  out_redraw.clear();
  if (slots == nullptr || physical_capacity == 0u || page_table == nullptr) {
    return false;
  }
  auto is_live_dirty = [&](uint32_t s) -> bool {
    return slots[s].occupied != 0u && slots[s].dirty != 0u &&
           slots[s].virt < page_table_size &&
           page_table[slots[s].virt] == s;
  };
  bool unmapped_any = false;
  uint32_t fine_drawn = 0u;
  // Pass 1: coarse fallback pages always draw immediately.
  for (uint32_t s = 0; s < physical_capacity; ++s) {
    if (!is_live_dirty(s)) {
      continue;
    }
    if (slots[s].level == k_vsm_last_level) {
      out_redraw.push_back(s);
    }
  }
  // Pass 2: fine pages up to budget; defer the rest and keep them unmapped.
  for (uint32_t s = 0; s < physical_capacity; ++s) {
    if (!is_live_dirty(s) || slots[s].level == k_vsm_last_level) {
      continue;
    }
    if (!allow_budget || fine_drawn < max_fine_static_redraws) {
      out_redraw.push_back(s);
      ++fine_drawn;
    } else {
      page_table[slots[s].virt] = k_vsm_unmarked_page;
      unmapped_any = true;
    }
  }
  return unmapped_any;
}

}  // namespace Blunder
