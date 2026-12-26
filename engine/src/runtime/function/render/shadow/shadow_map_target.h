#pragma once

#include <cstdint>

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "runtime/function/render/rhi/rhi_types.h"

namespace Blunder {

class VulkanAllocator;
class VulkanContext;

/// Depth-only shadow map render target (directional light).
class ShadowMapTarget final {
 public:
  static constexpr uint32_t k_shadow_map_size = 1024;

  ShadowMapTarget() = default;
  ~ShadowMapTarget() = default;

  void initialize(VulkanContext* context, VulkanAllocator* allocator);
  void shutdown();

  void beginRenderPass(VkCommandBuffer cmd, float depth_clear = 1.0f,
                       rhi::SubpassContents contents = rhi::SubpassContents::Inline,
                       bool frame_graph_managed = false);
  void endRenderPass(VkCommandBuffer cmd, bool frame_graph_managed = false);
  void cmdBarrierToShaderReadDepth(VkCommandBuffer cmd);

  VkRenderPass getRenderPass() const { return m_render_pass; }
  VkRenderPass getFgRenderPass() const { return m_fg_render_pass; }
  VkFramebuffer getFramebuffer() const { return m_framebuffer; }
  VkImage getDepthImage() const { return m_depth_image; }
  VkImageView getDepthImageView() const { return m_depth_image_view; }
  VkSampler getComparisonSampler() const { return m_comparison_sampler; }
  VkExtent2D getExtent() const {
    return {k_shadow_map_size, k_shadow_map_size};
  }
  VkImageLayout getCurrentLayout() const { return m_current_layout; }
  void setCurrentLayout(VkImageLayout layout) { m_current_layout = layout; }

 private:
  void createRenderPass();
  void createFgRenderPass();
  void createResources();
  void destroyResources();
  void transitionUndefinedToShaderRead();

  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  VkRenderPass m_render_pass{VK_NULL_HANDLE};
  VkRenderPass m_fg_render_pass{VK_NULL_HANDLE};
  VkImage m_depth_image{VK_NULL_HANDLE};
  VmaAllocation m_depth_allocation{VK_NULL_HANDLE};
  VkImageView m_depth_image_view{VK_NULL_HANDLE};
  VkSampler m_comparison_sampler{VK_NULL_HANDLE};
  VkFramebuffer m_framebuffer{VK_NULL_HANDLE};
  VkImageLayout m_current_layout{VK_IMAGE_LAYOUT_UNDEFINED};
};

}  // namespace Blunder
