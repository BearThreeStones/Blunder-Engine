#pragma once

#include "EASTL/unique_ptr.h"

#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"

namespace Blunder {

class VulkanTexture;

namespace vulkan_backend {

class VulkanGpuTexture final : public IVulkanGpuTexture {
 public:
  void setTexture(eastl::unique_ptr<VulkanTexture> texture);

  VulkanTexture* nativeTexture() const { return m_texture.get(); }

  VkImage vkImage() const override;
  VkImageView vkImageView() const override;
  VkFormat vkFormat() const override;
  VkImageAspectFlags aspectMask() const override;

 private:
  eastl::unique_ptr<VulkanTexture> m_texture;
};

}  // namespace vulkan_backend
}  // namespace Blunder
