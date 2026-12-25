#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_buffer.h"

namespace Blunder::vulkan_backend {

void VulkanImportedGpuBuffer::bind(VkBuffer buffer, uint64_t size_bytes) {
  m_buffer = buffer;
  m_size = size_bytes;
}

}  // namespace Blunder::vulkan_backend
