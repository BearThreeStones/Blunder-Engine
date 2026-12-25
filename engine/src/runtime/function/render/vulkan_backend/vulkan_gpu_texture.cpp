#include "runtime/function/render/vulkan_backend/vulkan_gpu_texture.h"

#include "runtime/function/render/vulkan/vulkan_texture.h"

namespace Blunder::vulkan_backend {

void VulkanGpuTexture::setTexture(eastl::unique_ptr<VulkanTexture> texture) {
  m_texture = eastl::move(texture);
}

VkImage VulkanGpuTexture::vkImage() const {
  return m_texture ? m_texture->getImage().getImage() : VK_NULL_HANDLE;
}

VkImageView VulkanGpuTexture::vkImageView() const {
  return m_texture ? m_texture->getImage().getImageView() : VK_NULL_HANDLE;
}

VkFormat VulkanGpuTexture::vkFormat() const {
  return m_texture ? m_texture->getImage().getFormat() : VK_FORMAT_UNDEFINED;
}

VkImageAspectFlags VulkanGpuTexture::aspectMask() const {
  return m_texture ? m_texture->getImage().getAspectMask()
                   : VK_IMAGE_ASPECT_COLOR_BIT;
}

}  // namespace Blunder::vulkan_backend
