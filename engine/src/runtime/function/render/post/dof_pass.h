#pragma once

#include <cstdint>

#include <glm/ext/matrix_float4x4.hpp>
#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "EASTL/unique_ptr.h"

namespace Blunder {

class OffscreenRenderTarget;
class SlangCompiler;
class VulkanAllocator;
class VulkanBuffer;
class VulkanContext;
struct ForwardFrameState;

/// Post-process Depth-of-Field pass operating on final lit scene color + depth.
class DofPass final {
 public:
  DofPass() = default;
  ~DofPass();

  void initialize(VulkanContext* context, VulkanAllocator* allocator,
                  SlangCompiler* compiler);
  void shutdown();
  void resize(uint32_t width, uint32_t height);

  void apply(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
             const ForwardFrameState& frame_state, uint32_t frame_index);

 private:
  void createRenderPass();
  void destroyRenderPass();
  void createPipeline();
  void destroyPipeline();
  void createDescriptorResources();
  void destroyDescriptorResources();
  void createSnapshotResources();
  void destroySnapshotResources();
  void writeDescriptors(uint32_t slot, OffscreenRenderTarget* offscreen);
  void copySceneSnapshot(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                         uint32_t slot);

  static constexpr uint32_t k_slots = 2;

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  SlangCompiler* m_compiler{nullptr};

  uint32_t m_width{0};
  uint32_t m_height{0};

  VkRenderPass m_render_pass{VK_NULL_HANDLE};
  VkFramebuffer m_framebuffer[k_slots]{};
  VkImageView m_framebuffer_color_view[k_slots]{};

  VkImage m_snapshot_image[k_slots]{};
  VmaAllocation m_snapshot_allocation[k_slots]{};
  VkImageView m_snapshot_view[k_slots]{};
  VkImageLayout m_snapshot_layout[k_slots]{
      VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_UNDEFINED};

  VkSampler m_linear_sampler{VK_NULL_HANDLE};
  VkSampler m_depth_sampler{VK_NULL_HANDLE};

  VkDescriptorSetLayout m_descriptor_layout{VK_NULL_HANDLE};
  VkPipelineLayout m_pipeline_layout{VK_NULL_HANDLE};
  VkPipeline m_pipeline{VK_NULL_HANDLE};

  VkDescriptorPool m_descriptor_pool{VK_NULL_HANDLE};
  VkDescriptorSet m_descriptor_set[k_slots]{};
  bool m_desc_valid[k_slots]{false, false};
  VkImageView m_desc_depth_view[k_slots]{};

  eastl::unique_ptr<VulkanBuffer> m_uniform_buffer[k_slots];
};

}  // namespace Blunder
