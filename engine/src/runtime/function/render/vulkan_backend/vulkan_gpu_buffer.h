#pragma once

#include "EASTL/unique_ptr.h"

#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"

namespace Blunder {

class VulkanBuffer;

namespace vulkan_backend {

class VulkanGpuBuffer final : public IVulkanGpuBuffer {
 public:
  void setBuffer(eastl::unique_ptr<VulkanBuffer> buffer);

  VulkanBuffer* nativeBuffer() const { return m_buffer.get(); }

  VkBuffer vkBuffer() const override;
  void upload(const void* data, uint64_t size) override;
  uint64_t size() const override;

 private:
  eastl::unique_ptr<VulkanBuffer> m_buffer;
};

}  // namespace vulkan_backend
}  // namespace Blunder
