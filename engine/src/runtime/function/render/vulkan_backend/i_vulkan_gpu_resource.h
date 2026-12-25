#pragma once

#include <cstdint>

#include <vulkan/vulkan.h>

#include "runtime/function/render/rhi/i_gpu_buffer.h"
#include "runtime/function/render/rhi/i_gpu_texture.h"

namespace Blunder::vulkan_backend {

class IVulkanGpuTexture : public rhi::IGpuTexture {
 public:
  virtual VkImage vkImage() const = 0;
  virtual VkImageView vkImageView() const = 0;
  virtual VkFormat vkFormat() const = 0;
  virtual VkImageAspectFlags aspectMask() const = 0;
  virtual uint32_t mipLevels() const { return 1u; }
  virtual uint32_t arrayLayers() const { return 1u; }
  virtual uint64_t allocationId() const { return 0u; }
};

class IVulkanGpuBuffer : public rhi::IGpuBuffer {
 public:
  virtual VkBuffer vkBuffer() const = 0;
};

}  // namespace Blunder::vulkan_backend
