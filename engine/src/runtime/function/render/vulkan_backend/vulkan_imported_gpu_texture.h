#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <vulkan/vulkan.h>

#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"

namespace Blunder::vulkan_backend {

/// Non-owning External import for Frame graph. Does not create or free the
/// image. Viewport Scene uses this for offscreen color/depth and the shadow
/// map. Decision: docs/adr/0067-frame-graph-viewport-wire.md.
class BLUNDER_CORE_API VulkanImportedGpuTexture final : public IVulkanGpuTexture {
 public:
  void bind(VkImage image, VkImageAspectFlags aspect);
  void bind(VkImage image, VkImageView view, VkFormat format,
            VkImageAspectFlags aspect, uint32_t mip_levels = 1u,
            uint32_t array_layers = 1u);

  VkImage vkImage() const override { return m_image; }
  VkImageView vkImageView() const override { return m_view; }
  VkFormat vkFormat() const override { return m_format; }
  VkImageAspectFlags aspectMask() const override { return m_aspect; }
  uint32_t mipLevels() const override { return m_mip_levels; }
  uint32_t arrayLayers() const override { return m_array_layers; }

 private:
  VkImage m_image{VK_NULL_HANDLE};
  VkImageView m_view{VK_NULL_HANDLE};
  VkFormat m_format{VK_FORMAT_UNDEFINED};
  VkImageAspectFlags m_aspect{VK_IMAGE_ASPECT_COLOR_BIT};
  uint32_t m_mip_levels{1u};
  uint32_t m_array_layers{1u};
};

}  // namespace Blunder::vulkan_backend
