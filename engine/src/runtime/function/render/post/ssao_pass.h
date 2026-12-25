#pragma once

#include <cstdint>

#include <glm/ext/matrix_float4x4.hpp>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "EASTL/unique_ptr.h"

#include "runtime/function/render/blinn_phong_editor_settings.h"

namespace Blunder {

class OffscreenRenderTarget;
class SlangCompiler;
class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;
class VulkanTexture;

/// Screen-space ambient occlusion post-process (depth reconstruction + composite).
class SsaOPass final {
 public:
  SsaOPass() = default;
  ~SsaOPass();

  void initialize(VulkanContext* context, VulkanAllocator* allocator,
                  SlangCompiler* compiler);
  void shutdown();
  void resize(uint32_t width, uint32_t height);
  void dropFramebuffers();

  void recordGenerate(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                      VkImageView ao_view,
                      const BlinnPhongEditorSettings& settings,
                      const glm::mat4& projection, float near_clip,
                      float far_clip, uint32_t secondary_frame,
                      uint64_t ao_id = 0);
  void recordComposite(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                       VkImageView snapshot_view, VkImageView ao_view,
                       uint32_t frame_index, uint64_t snapshot_id = 0,
                       uint64_t ao_id = 0);

 private:
  void createNoiseTexture();
  void createRenderPasses();
  void destroyRenderPasses();
  void createPipelines();
  void destroyPipelines();
  void createDescriptorResources();
  void destroyDescriptorResources();
  void writeGenerateDescriptors(uint32_t slot, OffscreenRenderTarget* offscreen);
  void writeApplyDescriptorsForViews(uint32_t slot, VkImageView snapshot_view,
                                     uint64_t snapshot_id, VkImageView ao_view,
                                     uint64_t ao_id);
  void uploadUniforms(uint32_t slot, const BlinnPhongEditorSettings& settings,
                      const glm::mat4& projection, float near_clip,
                      float far_clip, uint32_t width, uint32_t height);

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  SlangCompiler* m_compiler{nullptr};

  uint32_t m_width{0};
  uint32_t m_height{0};

  VkRenderPass m_ao_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_composite_render_pass{VK_NULL_HANDLE};
  // One target / descriptor / UBO slot per frame in flight.
  static constexpr uint32_t k_composite_slots = 2;
  VkFramebuffer m_fg_ao_framebuffer[k_composite_slots]{};
  VkImageView m_fg_ao_view[k_composite_slots]{};
  uint64_t m_fg_ao_id[k_composite_slots]{};
  VkFramebuffer m_composite_framebuffer[k_composite_slots]{};
  VkImageView m_composite_color_view[k_composite_slots]{};

  VkSampler m_depth_sampler{VK_NULL_HANDLE};
  VkSampler m_linear_sampler{VK_NULL_HANDLE};
  eastl::unique_ptr<VulkanTexture> m_noise_texture;

  VkDescriptorSetLayout m_generate_descriptor_layout{VK_NULL_HANDLE};
  VkDescriptorSetLayout m_apply_descriptor_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_generate_pipeline_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_apply_pipeline_layout{VK_NULL_HANDLE};
  VkPipeline m_generate_pipeline{VK_NULL_HANDLE};
  VkPipeline m_apply_pipeline{VK_NULL_HANDLE};

  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  VkDescriptorSet m_generate_descriptor_set[k_composite_slots]{};
  VkDescriptorSet m_apply_descriptor_set[k_composite_slots]{};
  bool m_generate_desc_valid[k_composite_slots]{};
  VkImageView m_generate_desc_depth_view[k_composite_slots]{};
  bool m_apply_desc_valid[k_composite_slots]{};
  VkImageView m_apply_desc_snapshot_view[k_composite_slots]{};
  uint64_t m_apply_desc_snapshot_id[k_composite_slots]{};
  VkImageView m_apply_desc_ao_view[k_composite_slots]{};
  uint64_t m_apply_desc_ao_id[k_composite_slots]{};

  eastl::unique_ptr<VulkanBuffer> m_uniform_buffer[k_composite_slots];
};

}  // namespace Blunder
