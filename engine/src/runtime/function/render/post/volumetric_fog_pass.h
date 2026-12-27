#pragma once

#include <cstdint>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "EASTL/unique_ptr.h"

#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/volumetric_fog_math.h"

namespace Blunder {

class OffscreenRenderTarget;
class SlangCompiler;
class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;

struct VolumetricFogDisplayParams {
  VkImageView hdr_scene_view{VK_NULL_HANDLE};
  VkImageView world_lut_view{VK_NULL_HANDLE};
  VkSampler world_lut_sampler{VK_NULL_HANDLE};
  bool look_enabled{false};
  int tonemap_mode{1};
  float lut_strength{0.0f};
};

/// Viewport / Player volumetric fog: density / scatter / temporal / integrate /
/// composite on the presented color (`color * T + inscatter`). Same pass for
/// editor Deferred lighting and Player Forward. Hand-written layouts; 3D volumes
/// stay off the Bindless color table.
class VolumetricFogPass final {
 public:
  VolumetricFogPass() = default;
  ~VolumetricFogPass();

  void initialize(VulkanContext* context, VulkanAllocator* allocator,
                  SlangCompiler* compiler);
  void shutdown();

  void apply(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
             const ForwardFrameState& frame_state, const ActiveFog& fog,
             uint32_t frame_index,
             const VolumetricFogDisplayParams* display = nullptr);
  void recordApply(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                   VkImageView scene_view,
                   const ForwardFrameState& frame_state, const ActiveFog& fog,
                   uint32_t frame_index,
                   const VolumetricFogDisplayParams* display = nullptr,
                   uint64_t scene_view_id = 0);

  void ensureVolumesForExtent(uint32_t width, uint32_t height);
  VkImage integratedVolumeImage(uint32_t frame_index) const;
  VkImageView integratedVolumeView(uint32_t frame_index) const;
  VkImageLayout integratedVolumeLayout(uint32_t frame_index) const;
  void setIntegratedVolumeLayout(uint32_t frame_index, VkImageLayout layout);
  FroxelGridSize froxelGridExtent() const { return m_grid; }

  void recordComputeStage(VkCommandBuffer cmd, uint32_t width, uint32_t height,
                          const ForwardFrameState& frame_state,
                          const ActiveFog& fog, uint32_t frame_index,
                          const VolumetricFogDisplayParams* display = nullptr,
                          bool async_compute_queue = false);
  void recordCompositeStage(VkCommandBuffer cmd,
                            OffscreenRenderTarget* offscreen,
                            VkImageView scene_view,
                            const ForwardFrameState& frame_state,
                            const ActiveFog& fog, uint32_t frame_index,
                            const VolumetricFogDisplayParams* display = nullptr,
                            uint64_t scene_view_id = 0);
  void dropFramebuffers();

  /// Drop scatter history so a new scene does not reproject the previous volume.
  void invalidateHistory();

 private:
  struct Volume3D {
    VkImage image{VK_NULL_HANDLE};
    VmaAllocation allocation{VK_NULL_HANDLE};
    VkImageView view{VK_NULL_HANDLE};
    VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
  };

  void createPipelines();
  void destroyPipelines();
  void createDescriptorResources();
  void destroyDescriptorResources();
  void createCompositePass();
  void destroyCompositePass();
  void ensureVolumes(uint32_t width, uint32_t height);
  void destroyVolumes();
  void barrierVolume(VkCommandBuffer cmd, Volume3D& volume,
                     VkImageLayout new_layout, VkAccessFlags src_access,
                     VkAccessFlags dst_access, VkPipelineStageFlags src_stage,
                     VkPipelineStageFlags dst_stage);
  void writeDensityDescriptors(uint32_t slot);
  void writeScatterDescriptors(uint32_t slot, uint32_t history_index,
                               uint32_t current_index);
  void writeIntegrateDescriptors(uint32_t slot, uint32_t scatter_index);
  void writeCompositeDescriptors(uint32_t slot, OffscreenRenderTarget* offscreen,
                                 VkImageView scene_view,
                                 VkImageView lut_view, VkSampler lut_sampler);
  void uploadFogUniforms(uint32_t width, uint32_t height,
                         const ForwardFrameState& frame_state,
                         const ActiveFog& fog, uint32_t frame_index,
                         const VolumetricFogDisplayParams* display,
                         uint32_t slot, bool reuse_history);
  void dispatchComputeStages(VkCommandBuffer cmd, uint32_t slot,
                             bool skip_integrated_fragment_barrier);
  void recordCompositeInternal(VkCommandBuffer cmd,
                               OffscreenRenderTarget* offscreen,
                               VkImageView external_scene_view,
                               uint64_t external_scene_id,
                               uint32_t frame_index,
                               const VolumetricFogDisplayParams* display,
                               bool frame_graph_managed, uint32_t slot);
  void ensureSceneSnapshot(uint32_t slot);
  void copySceneSnapshot(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                         uint32_t slot);
  void dispatchCompute(VkCommandBuffer cmd, VkPipeline pipeline,
                       VkPipelineLayout layout, VkDescriptorSet set,
                       uint32_t groups_x, uint32_t groups_y, uint32_t groups_z);
  void invalidateSlotCaches();

  static constexpr uint32_t k_fog_frames = 2;

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  SlangCompiler* m_compiler{nullptr};

  uint32_t m_view_width{0};
  uint32_t m_view_height{0};
  FroxelGridSize m_grid{};

  Volume3D m_density[k_fog_frames]{};
  Volume3D m_scatter[2]{};
  Volume3D m_integrated[k_fog_frames]{};

  VkImage m_scene_snapshot_image[k_fog_frames]{};
  VmaAllocation m_scene_snapshot_allocation[k_fog_frames]{};
  VkImageView m_scene_snapshot_view[k_fog_frames]{};
  VkImageLayout m_scene_snapshot_layout[k_fog_frames]{};

  VkSampler m_linear_sampler{VK_NULL_HANDLE};
  VkSampler m_depth_sampler{VK_NULL_HANDLE};

  VkDescriptorSetLayout m_density_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_scatter_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_integrate_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_composite_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_density_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_scatter_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_integrate_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_composite_pipeline_layout{VK_NULL_HANDLE};
  VkPipeline m_density_pipeline{VK_NULL_HANDLE};
  VkPipeline m_scatter_pipeline{VK_NULL_HANDLE};
  VkPipeline m_integrate_pipeline{VK_NULL_HANDLE};
  VkPipeline m_composite_pipeline{VK_NULL_HANDLE};
  VkPipeline m_composite_inv45_pipeline{VK_NULL_HANDLE};

  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  VkDescriptorSet m_density_set[k_fog_frames]{};
  VkDescriptorSet m_scatter_set[k_fog_frames]{};
  VkDescriptorSet m_integrate_set[k_fog_frames]{};
  VkDescriptorSet m_composite_set[k_fog_frames]{};

  VkRenderPass m_composite_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_fg_composite_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_fg_hdr_composite_render_pass{VK_NULL_HANDLE};
  VkFramebuffer m_composite_framebuffer[k_fog_frames]{};
  VkImageView m_composite_color_view[k_fog_frames]{};
  VkImageView m_composite_depth_view[k_fog_frames]{};
  VkImageView m_composite_scene_view[k_fog_frames]{};
  uint64_t m_composite_scene_id[k_fog_frames]{};
  VkImageView m_composite_lut_view[k_fog_frames]{};
  VkSampler m_composite_lut_sampler[k_fog_frames]{};
  VkImage m_fallback_lut_image{VK_NULL_HANDLE};
  VmaAllocation m_fallback_lut_allocation{VK_NULL_HANDLE};
  VkImageView m_fallback_lut_view{VK_NULL_HANDLE};
  bool m_density_desc_valid[k_fog_frames]{};
  bool m_composite_desc_valid[k_fog_frames]{};
  uint32_t m_scatter_desc_history[k_fog_frames]{~0u, ~0u};
  uint32_t m_scatter_desc_current[k_fog_frames]{~0u, ~0u};
  uint32_t m_integrate_desc_scatter[k_fog_frames]{~0u, ~0u};

  eastl::unique_ptr<VulkanBuffer> m_uniform_buffer[k_fog_frames];

  glm::mat4 m_prev_view_proj{1.0f};
  glm::vec3 m_prev_view_forward{0.0f, 0.0f, -1.0f};
  bool m_history_valid{false};
  uint32_t m_history_index{0};
  bool m_present_scale_is_inv45{false};
};

}  // namespace Blunder
