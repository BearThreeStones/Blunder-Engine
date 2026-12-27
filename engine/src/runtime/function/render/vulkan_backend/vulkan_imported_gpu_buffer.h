#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <vulkan/vulkan.h>

#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"

namespace Blunder::vulkan_backend {

/// Non-owning External buffer import for Frame graph.
class BLUNDER_CORE_API VulkanImportedGpuBuffer final : public IVulkanGpuBuffer {
 public:
  void bind(VkBuffer buffer, uint64_t size_bytes);

  VkBuffer vkBuffer() const override { return m_buffer; }
  void upload(const void*, uint64_t) override {}
  uint64_t size() const override { return m_size; }

 private:
  VkBuffer m_buffer{VK_NULL_HANDLE};
  uint64_t m_size{0};
};

}  // namespace Blunder::vulkan_backend
