#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "EASTL/array.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/function/render/sdfgi/sdfgi_cascade_math.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"

namespace Blunder {

class OffscreenRenderTarget;
class SceneInstance;
class SlangCompiler;
class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;

/// Step 1–5 SDFGI mid-tier GPU pass:
///  - Allocates 4 world-aligned camera-centered 64^3 SDF+albedo 3D volumes
///    (`VK_FORMAT_R16G16B16A16_SFLOAT`: rgb = linear surface albedo,
///    a = signed distance in world units).
///  - Allocates 4 matching 64^3 surface-radiance 3D volumes
///    (`VK_FORMAT_R16G16B16A16_SFLOAT`: rgb = injected outgoing diffuse
///    radiance, a = surface coverage) readable by later probe steps.
///  - Allocates 4 matching 16^3 sparse probe irradiance 3D volumes (1 probe at
///    the center of each 4x4x4 voxel block, `VK_FORMAT_R16G16B16A16_SFLOAT`:
///    rgb = incoming diffuse irradiance, a = history weight) plus matching
///    16^3 history snapshots for temporal accumulation and one-bounce feedback.
///  - Voxelizes static opaque meshes only (excluding paper sheets & vegetation)
///    and runs 3D Jump Flooding (JFA+2) + exact point-to-triangle finalize.
///  - Injects sun direct light (with SDF sphere-march occlusion across
///    cascades) and procedural sky irradiance into surface voxels.
///  - Traces sparse 16^3 probes across cascades with procedural sky fallback,
///    one-bounce feedback, and per-cascade temporal accumulation.
///  - Step 5 cascade scrolling: when a cascade's snapped origin moves by an
///    integer number of cells strictly smaller than the cascade extent, shifts
///    SDF, radiance, and probe volumes together, preserves overlap data and
///    probe history weight, and invalidates/rebuilds only newly exposed slabs
///    (and unmapped probe cells when the voxel delta is not a multiple of 4).
///  - Renders a standalone slice debug view of any selected cascade level.
class BLUNDER_CORE_API SdfgiCascadePass final {
 public:
  SdfgiCascadePass();
  ~SdfgiCascadePass();

  void initialize(VulkanContext* context, VulkanAllocator* allocator,
                  SlangCompiler* compiler);
  void shutdown();

  /// Drop scene geometry cache and force all cascades to rebuild on next update.
  void invalidateScene();

  /// Destroy cached slice-debug framebuffers before offscreen target resize.
  void dropFramebuffers();

  /// Gather static opaque triangles from `scene` when its generation or mesh
  /// world transforms change. Skips upload if gathered triangles are unchanged.
  void syncSceneGeometry(const SceneInstance* scene);

  /// Upload explicit world-space triangles (used by unit/GPU tests).
  void setTrianglesForTesting(const eastl::vector<SdfgiTriangleGpu>& triangles);

  /// Update any dirty world-aligned 64^3 cascades around `camera_position`.
  /// Pass `frame_index` when recording inside a multi-frame-in-flight loop so
  /// triangle-ring slot reuse synchronizes against that frame's timeline slot.
  void recordCascadeUpdate(VkCommandBuffer cmd, const glm::vec3& camera_position,
                           float min_cell_size = k_sdfgi_default_min_cell_size,
                           uint32_t frame_index = ~uint32_t{0},
                           bool async_compute_queue = false);

  /// Step 2: inject sun direct light (with SDF-march occlusion) and procedural
  /// sky irradiance into surface voxels of all 4 cascades.
  void recordLightInjection(VkCommandBuffer cmd,
                            const SdfgiLightInjectInputs& inputs,
                            bool force = false,
                            bool async_compute_queue = false);

  /// Step 3: trace 16^3 sparse probes per cascade with cross-cascade SDF
  /// marching, procedural sky miss (sun disc excluded), one-bounce feedback,
  /// and temporal accumulation (reset when a cascade recenters).
  void recordProbeUpdate(VkCommandBuffer cmd,
                         const SdfgiLightInjectInputs& inputs,
                         bool async_compute_queue = false);

  /// Render the slice debug view of the selected cascade onto `offscreen`.
  void recordSliceDebug(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                        const glm::vec3& camera_position,
                        const SdfgiSliceDebugSettings& settings,
                        uint32_t frame_index,
                        bool frame_graph_managed = false);
  VkBuffer probeUniformBuffer(uint64_t* out_size = nullptr) const;

  /// Synchronous GPU readback of a 64^3 cascade volume (albedo.rgb, signed_dist)
  /// for automated GPU verification tests.
  bool readbackCascadeVolume(uint32_t cascade_index,
                             eastl::vector<glm::vec4>& out_voxels);

  /// Synchronous GPU readback of a 64^3 injected radiance volume
  /// (radiance.rgb, coverage) for automated GPU verification tests.
  bool readbackRadianceVolume(uint32_t cascade_index,
                              eastl::vector<glm::vec4>& out_voxels);

  /// Synchronous GPU readback of a 16^3 probe irradiance volume
  /// (irradiance.rgb, history_weight) for automated GPU verification tests.
  bool readbackProbeVolume(uint32_t cascade_index,
                           eastl::vector<glm::vec4>& out_probes);

  const SdfgiCascadeSet& cascadeSet() const { return m_cascade_set; }
  const SdfgiGatherStats& lastGatherStats() const { return m_gather_stats; }
  uint32_t uploadedTriangleCount() const { return m_triangle_count; }
  uint32_t triangleBufferCapacity() const { return m_triangle_capacity; }
  uint32_t triangleBufferRingSize() const { return k_frames; }
  uint32_t activeTriangleBufferSlot() const { return m_active_triangle_slot; }
  uint64_t triangleUploadCount() const { return m_triangle_upload_count; }
  uint64_t sceneGatherCount() const { return m_scene_gather_count; }
  uint32_t probeResolution() const { return k_sdfgi_probe_resolution; }
  uint64_t cascadeScrollCount(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_cascade_scroll_count[level] : 0u;
  }
  uint64_t cascadeFullRebuildCount(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_cascade_full_rebuild_count[level]
                                         : 0u;
  }
  uint32_t lastScrollJfaVoxels(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_last_scroll_jfa_voxels[level] : 0u;
  }
  uint32_t lastScrollJfaWorkgroups(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_last_scroll_jfa_workgroups[level]
                                         : 0u;
  }
  uint32_t lastScrollIntersectingTriangles(uint32_t level) const {
    return level < k_sdfgi_cascade_count
               ? m_last_scroll_intersecting_tris[level]
               : 0u;
  }
  uint64_t radianceScrollInjectCount(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_radiance_scroll_inject_count[level]
                                         : 0u;
  }
  uint64_t radianceFullInjectCount(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_radiance_full_inject_count[level]
                                         : 0u;
  }
  uint64_t probeScrollCount(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_probe_scroll_count[level] : 0u;
  }
  uint64_t probeFullResetCount(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_probe_full_reset_count[level] : 0u;
  }
  bool cascadeReady(uint32_t level) const {
    return level < k_sdfgi_cascade_count && m_cascade_initialized[level];
  }
  bool radianceReady(uint32_t level) const {
    return level < k_sdfgi_cascade_count && m_radiance_initialized[level];
  }
  bool probeReady(uint32_t level) const {
    return level < k_sdfgi_cascade_count && m_probe_initialized[level];
  }
  bool allProbesReady() const {
    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      if (!m_probe_initialized[c] ||
          m_probe_cascades[c].view == VK_NULL_HANDLE ||
          m_probe_cell_size[c] <= 0.0f) {
        return false;
      }
    }
    return true;
  }
  glm::vec4 probeOriginCell(uint32_t level) const {
    if (level >= k_sdfgi_cascade_count) {
      return glm::vec4(0.0f);
    }
    return glm::vec4(m_probe_origin[level], m_probe_cell_size[level]);
  }
  VkImage cascadeImage(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_cascades[level].image
                                         : VK_NULL_HANDLE;
  }
  VkImageView cascadeImageView(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_cascades[level].view
                                         : VK_NULL_HANDLE;
  }
  VkImage radianceImage(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_radiance_cascades[level].image
                                         : VK_NULL_HANDLE;
  }
  VkImageView radianceImageView(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_radiance_cascades[level].view
                                         : VK_NULL_HANDLE;
  }
  VkImage probeImage(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_probe_cascades[level].image
                                         : VK_NULL_HANDLE;
  }
  VkImageView probeImageView(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_probe_cascades[level].view
                                         : VK_NULL_HANDLE;
  }

 private:
  struct Volume3D {
    VkImage image{VK_NULL_HANDLE};
    VmaAllocation allocation{VK_NULL_HANDLE};
    VkImageView view{VK_NULL_HANDLE};
    VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
    uint32_t resolution{0};
  };

  struct PushData {
    glm::vec4 origin_cell{0.0f};
    glm::uvec4 grid_params{k_sdfgi_cascade_resolution, 0u, 1u, 0u};
    glm::ivec4 preserve_min{0, 0, 0, 0};
    glm::ivec4 preserve_max{0, 0, 0, 0};
    glm::ivec4 region_min{0, 0, 0, 0};
    glm::ivec4 region_max{static_cast<int32_t>(k_sdfgi_cascade_resolution),
                          static_cast<int32_t>(k_sdfgi_cascade_resolution),
                          static_cast<int32_t>(k_sdfgi_cascade_resolution), 0};
  };
  static_assert(sizeof(PushData) == 96, "PushData must match Slang 96 bytes");

  struct SdfgiInjectUniformData {
    glm::vec4 cascade_origin_cell[k_sdfgi_cascade_count]{};
    glm::vec4 sun_dir_enabled{0.0f};
    glm::vec4 sun_color{0.0f};
    glm::vec4 sky_top_energy{0.0f};
    glm::vec4 sky_horizon_curve{0.0f};
    glm::vec4 sky_sun{0.0f};
    glm::vec4 march_params{0.0f};
  };
  static_assert(sizeof(SdfgiInjectUniformData) == 160,
                "SdfgiInjectUniformData must match Slang 160 bytes");

  struct SdfgiProbeUniformData {
    glm::vec4 cascade_origin_cell[k_sdfgi_cascade_count]{};
    glm::vec4 history_valid{0.0f};
    glm::vec4 sun_dir_enabled{0.0f};
    glm::vec4 sky_top_energy{0.0f};
    glm::vec4 sky_horizon_curve{0.0f};
    glm::vec4 sky_sun{0.0f};
    glm::vec4 trace_params{0.0f};
    glm::vec4 blend_params{0.0f};
  };
  static_assert(sizeof(SdfgiProbeUniformData) == 176,
                "SdfgiProbeUniformData must match Slang 176 bytes");

  struct SliceDebugUniformData {
    glm::vec4 cascade_origin_cell{0.0f};
    glm::vec4 slice_params{0.0f};
    glm::vec4 viewport_and_range{1.0f};
    glm::vec4 camera_pos_pad{0.0f};
  };
  static_assert(sizeof(SliceDebugUniformData) == 64,
                "SliceDebugUniformData must match Slang 64 bytes");

  static constexpr uint32_t k_frames = VulkanSync::k_max_frames_in_flight;

  struct TriangleBufferSlot {
    eastl::unique_ptr<VulkanBuffer> buffer;
    bool recorded_since_upload{false};
    eastl::array<bool, k_frames> used_in_frame_slot{};
    bool used_without_frame_index{false};
    uint64_t recorded_after_timeline{0};
  };

  void createVolume3D(Volume3D& volume, uint32_t resolution,
                      const char* debug_label, bool concurrent = false);
  void destroyVolume3D(Volume3D& volume);
  void createVolumes();
  void destroyVolumes();
  void createScratchBuffers();
  void destroyScratchBuffers();
  void createSliceRenderPass();
  void destroySliceRenderPass();
  void createDescriptorResources();
  void destroyDescriptorResources();
  void createPipelines();
  void destroyPipelines();
  void uploadTriangleBuffer(const eastl::vector<SdfgiTriangleGpu>& triangles);
  void waitForTriangleSlot(uint32_t slot);
  void updateTriangleDescriptors();
  bool readbackVolume3D(Volume3D& vol, eastl::vector<glm::vec4>& out_voxels);

  void barrierComputeToCompute(VkCommandBuffer cmd) const;
  void barrierVolume(VkCommandBuffer cmd, Volume3D& volume,
                     VkImageLayout new_layout, VkAccessFlags src_access,
                     VkAccessFlags dst_access, VkPipelineStageFlags src_stage,
                     VkPipelineStageFlags dst_stage);
  void shiftVolume3D(VkCommandBuffer cmd, Volume3D& volume,
                     const glm::ivec3& src_offset, const glm::ivec3& dst_offset,
                     const glm::ivec3& copy_extent,
                     const glm::vec4& clear_color,
                     bool async_compute_queue = false);

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  SlangCompiler* m_compiler{nullptr};

  eastl::array<Volume3D, k_sdfgi_cascade_count> m_cascades{};
  eastl::array<Volume3D, k_sdfgi_cascade_count> m_radiance_cascades{};
  eastl::array<Volume3D, k_sdfgi_cascade_count> m_probe_cascades{};
  eastl::array<Volume3D, k_sdfgi_cascade_count> m_probe_history{};
  Volume3D m_scroll_scratch{};
  eastl::array<bool, k_sdfgi_cascade_count> m_cascade_initialized{};
  eastl::array<bool, k_sdfgi_cascade_count> m_radiance_initialized{};
  eastl::array<bool, k_sdfgi_cascade_count> m_probe_initialized{};
  eastl::array<glm::vec3, k_sdfgi_cascade_count> m_probe_origin{};
  eastl::array<float, k_sdfgi_cascade_count> m_probe_cell_size{};
  eastl::array<bool, k_sdfgi_cascade_count> m_cascade_dirty{true, true, true,
                                                            true};
  eastl::array<bool, k_sdfgi_cascade_count> m_radiance_needs_update{
      true, true, true, true};
  eastl::array<bool, k_sdfgi_cascade_count> m_radiance_preserve_valid{};
  eastl::array<glm::ivec3, k_sdfgi_cascade_count> m_radiance_valid_min{};
  eastl::array<glm::ivec3, k_sdfgi_cascade_count> m_radiance_valid_max{};
  eastl::array<uint64_t, k_sdfgi_cascade_count> m_cascade_scroll_count{};
  eastl::array<uint64_t, k_sdfgi_cascade_count> m_cascade_full_rebuild_count{};
  eastl::array<uint32_t, k_sdfgi_cascade_count> m_last_scroll_jfa_voxels{};
  eastl::array<uint32_t, k_sdfgi_cascade_count> m_last_scroll_jfa_workgroups{};
  eastl::array<uint32_t, k_sdfgi_cascade_count>
      m_last_scroll_intersecting_tris{};
  eastl::array<uint64_t, k_sdfgi_cascade_count>
      m_radiance_scroll_inject_count{};
  eastl::array<uint64_t, k_sdfgi_cascade_count> m_radiance_full_inject_count{};
  eastl::array<uint64_t, k_sdfgi_cascade_count> m_probe_scroll_count{};
  eastl::array<uint64_t, k_sdfgi_cascade_count> m_probe_full_reset_count{};
  bool m_radiance_dirty{true};
  SdfgiLightInjectInputs m_last_inject_inputs{};
  SdfgiCascadeSet m_cascade_set{};
  SdfgiGatherStats m_gather_stats{};

  eastl::array<TriangleBufferSlot, k_frames> m_triangle_slots{};
  uint32_t m_active_triangle_slot{0};
  uint32_t m_triangle_capacity{0};
  uint32_t m_triangle_count{0};
  uint64_t m_triangle_upload_count{0};
  uint64_t m_scene_gather_count{0};
  eastl::vector<SdfgiTriangleGpu> m_cached_triangles;

  eastl::unique_ptr<VulkanBuffer> m_jfa_buf_a;
  eastl::unique_ptr<VulkanBuffer> m_jfa_buf_b;
  eastl::unique_ptr<VulkanBuffer> m_inject_ubo;
  eastl::unique_ptr<VulkanBuffer> m_probe_ubo;
  eastl::array<eastl::unique_ptr<VulkanBuffer>, k_frames> m_slice_ubo{};

  const SceneInstance* m_synced_scene{nullptr};
  uint64_t m_synced_scene_generation{~uint64_t{0}};
  uint64_t m_synced_mesh_world_generation{~uint64_t{0}};
  bool m_geometry_synced{false};

  VkSampler m_linear_sampler{VK_NULL_HANDLE};

  VkDescriptorSetLayout m_clear_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_voxelize_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_jfa_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_finalize_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_inject_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_probe_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_slice_debug_layout{VK_NULL_HANDLE};

  VkPipelineLayout m_clear_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_voxelize_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_jfa_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_finalize_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_inject_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_probe_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_slice_debug_pipeline_layout{VK_NULL_HANDLE};

  VkPipeline m_clear_pipeline{VK_NULL_HANDLE};
  VkPipeline m_voxelize_pipeline{VK_NULL_HANDLE};
  VkPipeline m_jfa_pipeline{VK_NULL_HANDLE};
  VkPipeline m_finalize_pipeline{VK_NULL_HANDLE};
  VkPipeline m_inject_pipeline{VK_NULL_HANDLE};
  VkPipeline m_probe_pipeline{VK_NULL_HANDLE};
  VkPipeline m_slice_debug_pipeline{VK_NULL_HANDLE};

  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  VkDescriptorSet m_clear_set{VK_NULL_HANDLE};
  eastl::array<VkDescriptorSet, k_frames> m_voxelize_set{};
  eastl::array<VkDescriptorSet, k_frames> m_jfa_set_ab{};
  eastl::array<VkDescriptorSet, k_frames> m_jfa_set_ba{};
  VkDescriptorSet m_finalize_set[k_frames][k_sdfgi_cascade_count]{};
  eastl::array<VkDescriptorSet, k_sdfgi_cascade_count> m_inject_set{};
  eastl::array<VkDescriptorSet, k_sdfgi_cascade_count> m_probe_set{};
  VkDescriptorSet m_slice_debug_set[k_frames][k_sdfgi_cascade_count]{};

  VkRenderPass m_slice_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_fg_slice_render_pass{VK_NULL_HANDLE};
  VkFramebuffer m_slice_framebuffer[k_frames]{};
  VkImageView m_slice_color_view[k_frames]{};
  uint32_t m_slice_fb_width[k_frames]{};
  uint32_t m_slice_fb_height[k_frames]{};
};

}  // namespace Blunder
