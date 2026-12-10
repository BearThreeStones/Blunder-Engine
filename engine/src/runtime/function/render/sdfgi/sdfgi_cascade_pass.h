#pragma once

#include <cstdint>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "EASTL/array.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/function/render/sdfgi/sdfgi_cascade_math.h"

namespace Blunder {

class OffscreenRenderTarget;
class SceneInstance;
class SlangCompiler;
class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;

/// Step 1 SDFGI mid-tier GPU pass:
///  - Allocates 4 world-aligned camera-centered 64^3 3D volumes
///    (`VK_FORMAT_R16G16B16A16_SFLOAT`: rgb = linear surface albedo,
///    a = signed distance in world units).
///  - Voxelizes static opaque meshes only (excluding paper sheets & vegetation)
///    and runs 3D Jump Flooding (JFA+2) + exact point-to-triangle finalize.
///  - Renders a standalone slice debug view of any selected cascade level.
///
/// Step 1 deliberately does NOT hook into `deferred_lighting.slang`, does NOT
/// alter `computeSdfgiIndirect` or `lookFlags.z`, and does NOT perform light
/// injection, probe updates, or toroidal cascade scrolling.
class SdfgiCascadePass final {
 public:
  SdfgiCascadePass() = default;
  ~SdfgiCascadePass();

  void initialize(VulkanContext* context, VulkanAllocator* allocator,
                  SlangCompiler* compiler);
  void shutdown();

  /// Drop scene geometry cache and force all cascades to rebuild on next update.
  void invalidateScene();

  /// Destroy cached slice-debug framebuffers before offscreen target resize.
  void dropFramebuffers();

  /// Gather static opaque triangles from `scene` when its generation changes.
  void syncSceneGeometry(const SceneInstance* scene);

  /// Upload explicit world-space triangles (used by unit/GPU tests).
  void setTrianglesForTesting(const eastl::vector<SdfgiTriangleGpu>& triangles);

  /// Update any dirty world-aligned 64^3 cascades around `camera_position`.
  void recordCascadeUpdate(VkCommandBuffer cmd, const glm::vec3& camera_position,
                           float min_cell_size = k_sdfgi_default_min_cell_size);

  /// Render the slice debug view of the selected cascade onto `offscreen`.
  void recordSliceDebug(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                        const glm::vec3& camera_position,
                        const SdfgiSliceDebugSettings& settings,
                        uint32_t frame_index);

  /// Synchronous GPU readback of a 64^3 cascade volume (albedo.rgb, signed_dist)
  /// for automated GPU verification tests.
  bool readbackCascadeVolume(uint32_t cascade_index,
                             eastl::vector<glm::vec4>& out_voxels);

  const SdfgiCascadeSet& cascadeSet() const { return m_cascade_set; }
  const SdfgiGatherStats& lastGatherStats() const { return m_gather_stats; }
  uint32_t uploadedTriangleCount() const { return m_triangle_count; }
  bool cascadeReady(uint32_t level) const {
    return level < k_sdfgi_cascade_count && m_cascade_initialized[level];
  }
  VkImage cascadeImage(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_cascades[level].image
                                         : VK_NULL_HANDLE;
  }
  VkImageView cascadeImageView(uint32_t level) const {
    return level < k_sdfgi_cascade_count ? m_cascades[level].view
                                         : VK_NULL_HANDLE;
  }

 private:
  struct Volume3D {
    VkImage image{VK_NULL_HANDLE};
    VmaAllocation allocation{VK_NULL_HANDLE};
    VkImageView view{VK_NULL_HANDLE};
    VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
  };

  struct PushData {
    glm::vec4 origin_cell{0.0f};
    glm::uvec4 grid_params{k_sdfgi_cascade_resolution, 0u, 1u, 0u};
  };
  static_assert(sizeof(PushData) == 32, "PushData must match Slang 32 bytes");

  struct SliceDebugUniformData {
    glm::vec4 cascade_origin_cell{0.0f};
    glm::vec4 slice_params{0.0f};
    glm::vec4 viewport_and_range{1.0f};
    glm::vec4 camera_pos_pad{0.0f};
  };
  static_assert(sizeof(SliceDebugUniformData) == 64,
                "SliceDebugUniformData must match Slang 64 bytes");

  static constexpr uint32_t k_frames = 2u;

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
  void updateTriangleDescriptors();

  void barrierComputeToCompute(VkCommandBuffer cmd) const;
  void barrierVolume(VkCommandBuffer cmd, Volume3D& volume,
                     VkImageLayout new_layout, VkAccessFlags src_access,
                     VkAccessFlags dst_access, VkPipelineStageFlags src_stage,
                     VkPipelineStageFlags dst_stage);

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  SlangCompiler* m_compiler{nullptr};

  eastl::array<Volume3D, k_sdfgi_cascade_count> m_cascades{};
  eastl::array<bool, k_sdfgi_cascade_count> m_cascade_initialized{};
  eastl::array<bool, k_sdfgi_cascade_count> m_cascade_dirty{true, true, true,
                                                            true};
  SdfgiCascadeSet m_cascade_set{};
  SdfgiGatherStats m_gather_stats{};

  eastl::unique_ptr<VulkanBuffer> m_triangle_buffer;
  uint32_t m_triangle_capacity{0};
  uint32_t m_triangle_count{0};

  eastl::unique_ptr<VulkanBuffer> m_jfa_buf_a;
  eastl::unique_ptr<VulkanBuffer> m_jfa_buf_b;
  eastl::array<eastl::unique_ptr<VulkanBuffer>, k_frames> m_slice_ubo{};

  const SceneInstance* m_synced_scene{nullptr};
  uint64_t m_synced_scene_generation{~uint64_t{0}};
  bool m_geometry_synced{false};

  VkSampler m_linear_sampler{VK_NULL_HANDLE};

  VkDescriptorSetLayout m_clear_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_voxelize_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_jfa_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_finalize_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_slice_debug_layout{VK_NULL_HANDLE};

  VkPipelineLayout m_clear_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_voxelize_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_jfa_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_finalize_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_slice_debug_pipeline_layout{VK_NULL_HANDLE};

  VkPipeline m_clear_pipeline{VK_NULL_HANDLE};
  VkPipeline m_voxelize_pipeline{VK_NULL_HANDLE};
  VkPipeline m_jfa_pipeline{VK_NULL_HANDLE};
  VkPipeline m_finalize_pipeline{VK_NULL_HANDLE};
  VkPipeline m_slice_debug_pipeline{VK_NULL_HANDLE};

  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  VkDescriptorSet m_clear_set{VK_NULL_HANDLE};
  VkDescriptorSet m_voxelize_set{VK_NULL_HANDLE};
  VkDescriptorSet m_jfa_set_ab{VK_NULL_HANDLE};
  VkDescriptorSet m_jfa_set_ba{VK_NULL_HANDLE};
  eastl::array<VkDescriptorSet, k_sdfgi_cascade_count> m_finalize_set{};
  VkDescriptorSet m_slice_debug_set[k_frames][k_sdfgi_cascade_count]{};

  VkRenderPass m_slice_render_pass{VK_NULL_HANDLE};
  VkFramebuffer m_slice_framebuffer[k_frames]{};
  VkImageView m_slice_color_view[k_frames]{};
  uint32_t m_slice_fb_width[k_frames]{};
  uint32_t m_slice_fb_height[k_frames]{};
};

}  // namespace Blunder
