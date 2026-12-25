#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_texture.h"

namespace Blunder::vulkan_backend {

void VulkanImportedGpuTexture::bind(VkImage image, VkImageAspectFlags aspect) {
  m_image = image;
  m_view = VK_NULL_HANDLE;
  m_format = VK_FORMAT_UNDEFINED;
  m_aspect = aspect;
  m_mip_levels = 1u;
  m_array_layers = 1u;
}

void VulkanImportedGpuTexture::bind(VkImage image, VkImageView view,
                                    VkFormat format, VkImageAspectFlags aspect,
                                    uint32_t mip_levels,
                                    uint32_t array_layers) {
  m_image = image;
  m_view = view;
  m_format = format;
  m_aspect = aspect;
  m_mip_levels = mip_levels > 0u ? mip_levels : 1u;
  m_array_layers = array_layers > 0u ? array_layers : 1u;
}

}  // namespace Blunder::vulkan_backend
