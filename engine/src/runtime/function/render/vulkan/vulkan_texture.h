#pragma once

#include "runtime/core/base/core_export.h"

#include <vulkan/vulkan.h>

#include "EASTL/string.h"

#include "runtime/function/render/vulkan/vulkan_image.h"

namespace Blunder {

class Texture2DAsset;
class VulkanAllocator;
class VulkanContext;

BLUNDER_CORE_API eastl::string gpuTextureCacheKey(const Texture2DAsset& asset);

class BLUNDER_CORE_API VulkanTexture final {
 public:
  VulkanTexture() = default;
  ~VulkanTexture() { destroy(); }
  VulkanTexture(const VulkanTexture&) = delete;
  VulkanTexture& operator=(const VulkanTexture&) = delete;

  void createFromTexture2DAsset(VulkanContext* context,
                                VulkanAllocator* allocator,
                                const Texture2DAsset& asset);
  void createEmpty(VulkanContext* context, VulkanAllocator* allocator,
                   uint32_t width, uint32_t height,
                   VkFormat format = VK_FORMAT_R8G8B8A8_UNORM);
  void destroy();

  VulkanImage& image() { return m_image; }
  const VulkanImage& getImage() const { return m_image; }
  VkImageView getImageView() const { return m_image.getImageView(); }
  VkSampler getSampler() const { return m_image.getSampler(); }
  VkExtent2D getExtent() const { return m_image.getExtent(); }
  VkFormat getFormat() const { return m_image.getFormat(); }
  VkImageLayout getCurrentLayout() const { return m_image.getCurrentLayout(); }

 private:
  VulkanContext* m_context{nullptr};
  VulkanAllocator* m_allocator{nullptr};
  VulkanImage m_image;
};

}  // namespace Blunder