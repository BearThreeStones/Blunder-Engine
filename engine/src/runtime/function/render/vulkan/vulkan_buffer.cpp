#include "runtime/function/render/vulkan/vulkan_buffer.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"

namespace Blunder {

VkVertexInputBindingDescription Vertex::getBindingDescription() {
  VkVertexInputBindingDescription binding_description{};
  binding_description.binding = 0;
  binding_description.stride = sizeof(Vertex);
  binding_description.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
  return binding_description;
}

eastl::array<VkVertexInputAttributeDescription, 5>
Vertex::getAttributeDescriptions() {
  eastl::array<VkVertexInputAttributeDescription, 5> attribute_descriptions{};

  attribute_descriptions[0].binding = 0;
  attribute_descriptions[0].location = 0;
  attribute_descriptions[0].format = VK_FORMAT_R32G32B32_SFLOAT;
  attribute_descriptions[0].offset =
      static_cast<uint32_t>(offsetof(Vertex, position));

  attribute_descriptions[1].binding = 0;
  attribute_descriptions[1].location = 1;
  attribute_descriptions[1].format = VK_FORMAT_R32G32B32_SFLOAT;
  attribute_descriptions[1].offset =
    static_cast<uint32_t>(offsetof(Vertex, normal));

  attribute_descriptions[2].binding = 0;
  attribute_descriptions[2].location = 2;
  attribute_descriptions[2].format = VK_FORMAT_R32G32_SFLOAT;
  attribute_descriptions[2].offset =
    static_cast<uint32_t>(offsetof(Vertex, uv));

  attribute_descriptions[3].binding = 0;
  attribute_descriptions[3].location = 3;
  attribute_descriptions[3].format = VK_FORMAT_R32G32B32A32_SFLOAT;
  attribute_descriptions[3].offset =
      static_cast<uint32_t>(offsetof(Vertex, tangent));

  attribute_descriptions[4].binding = 0;
  attribute_descriptions[4].location = 4;
  attribute_descriptions[4].format = VK_FORMAT_R32G32B32A32_SFLOAT;
  attribute_descriptions[4].offset =
      static_cast<uint32_t>(offsetof(Vertex, color));

  return attribute_descriptions;
}

VkVertexInputBindingDescription SkinnedVertex::getBindingDescription() {
  VkVertexInputBindingDescription binding_description{};
  binding_description.binding = 0;
  binding_description.stride = sizeof(SkinnedVertex);
  binding_description.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
  return binding_description;
}

eastl::array<VkVertexInputAttributeDescription, 7>
SkinnedVertex::getAttributeDescriptions() {
  eastl::array<VkVertexInputAttributeDescription, 7> attribute_descriptions{};

  attribute_descriptions[0].binding = 0;
  attribute_descriptions[0].location = 0;
  attribute_descriptions[0].format = VK_FORMAT_R32G32B32_SFLOAT;
  attribute_descriptions[0].offset =
      static_cast<uint32_t>(offsetof(SkinnedVertex, position));

  attribute_descriptions[1].binding = 0;
  attribute_descriptions[1].location = 1;
  attribute_descriptions[1].format = VK_FORMAT_R32G32B32_SFLOAT;
  attribute_descriptions[1].offset =
      static_cast<uint32_t>(offsetof(SkinnedVertex, normal));

  attribute_descriptions[2].binding = 0;
  attribute_descriptions[2].location = 2;
  attribute_descriptions[2].format = VK_FORMAT_R32G32_SFLOAT;
  attribute_descriptions[2].offset =
      static_cast<uint32_t>(offsetof(SkinnedVertex, uv));

  attribute_descriptions[3].binding = 0;
  attribute_descriptions[3].location = 3;
  attribute_descriptions[3].format = VK_FORMAT_R32G32B32A32_SFLOAT;
  attribute_descriptions[3].offset =
      static_cast<uint32_t>(offsetof(SkinnedVertex, tangent));

  attribute_descriptions[4].binding = 0;
  attribute_descriptions[4].location = 4;
  attribute_descriptions[4].format = VK_FORMAT_R32G32B32A32_SFLOAT;
  attribute_descriptions[4].offset =
      static_cast<uint32_t>(offsetof(SkinnedVertex, joint_indices));

  attribute_descriptions[5].binding = 0;
  attribute_descriptions[5].location = 5;
  attribute_descriptions[5].format = VK_FORMAT_R32G32B32A32_SFLOAT;
  attribute_descriptions[5].offset =
      static_cast<uint32_t>(offsetof(SkinnedVertex, weights));

  attribute_descriptions[6].binding = 0;
  attribute_descriptions[6].location = 6;
  attribute_descriptions[6].format = VK_FORMAT_R32G32B32A32_SFLOAT;
  attribute_descriptions[6].offset =
      static_cast<uint32_t>(offsetof(SkinnedVertex, color));

  return attribute_descriptions;
}

/// <summary>
/// 创建缓冲区
/// </summary>
/// <param name="allocator"></param>
/// <param name="size"></param>
/// <param name="usage"></param>
/// <param name="memory_usage"></param>
void VulkanBuffer::create(VulkanAllocator* allocator, VkDeviceSize size,
                          VkBufferUsageFlags usage,
                          VmaMemoryUsage memory_usage) {
  createConcurrent(allocator, size, usage, memory_usage,
                   VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED);
}

void VulkanBuffer::createConcurrent(VulkanAllocator* allocator,
                                    VkDeviceSize size,
                                    VkBufferUsageFlags usage,
                                    VmaMemoryUsage memory_usage,
                                    uint32_t queue_family_a,
                                    uint32_t queue_family_b) {
  ASSERT(allocator);
  ASSERT(size > 0);

  m_allocator = allocator;
  m_size = size;

  const uint32_t families[2] = {queue_family_a, queue_family_b};
  const bool concurrent = queue_family_a != VK_QUEUE_FAMILY_IGNORED &&
                          queue_family_b != VK_QUEUE_FAMILY_IGNORED &&
                          queue_family_a != queue_family_b;

  VkBufferCreateInfo buffer_info{};
  buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
  buffer_info.size = size;
  buffer_info.usage = usage;
  if (concurrent) {
    buffer_info.sharingMode = VK_SHARING_MODE_CONCURRENT;
    buffer_info.queueFamilyIndexCount = 2;
    buffer_info.pQueueFamilyIndices = families;
  } else {
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  }

  VmaAllocationCreateInfo allocation_info{};
  allocation_info.usage = memory_usage;

  const VkResult result =
      vmaCreateBuffer(m_allocator->getAllocator(), &buffer_info,
                      &allocation_info, &m_buffer, &m_allocation, nullptr);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[VulkanBuffer::createConcurrent] vmaCreateBuffer failed: {}",
              static_cast<int>(result));
  }
}

void VulkanBuffer::destroy() {
  if (m_mapped != nullptr) {
    unmapPersistent();
  }
  if (m_allocator && m_buffer != VK_NULL_HANDLE &&
      m_allocation != VK_NULL_HANDLE) {
    vmaDestroyBuffer(m_allocator->getAllocator(), m_buffer, m_allocation);
  }

  m_buffer = VK_NULL_HANDLE;
  m_allocation = VK_NULL_HANDLE;
  m_mapped = nullptr;
  m_allocator = nullptr;
  m_size = 0;
}

void* VulkanBuffer::mapPersistent() {
  if (m_mapped != nullptr) {
    return m_mapped;
  }
  ASSERT(m_allocator);
  ASSERT(m_allocation != VK_NULL_HANDLE);
  void* mapped = nullptr;
  const VkResult res =
      vmaMapMemory(m_allocator->getAllocator(), m_allocation, &mapped);
  if (res != VK_SUCCESS) {
    LOG_FATAL("[VulkanBuffer::mapPersistent] vmaMapMemory failed: {}",
              static_cast<int>(res));
  }
  m_mapped = mapped;
  return m_mapped;
}

void VulkanBuffer::unmapPersistent() {
  if (m_mapped == nullptr) {
    return;
  }
  if (m_allocator != nullptr && m_allocation != VK_NULL_HANDLE) {
    vmaUnmapMemory(m_allocator->getAllocator(), m_allocation);
  }
  m_mapped = nullptr;
}

void VulkanBuffer::flushRange(VkDeviceSize offset, VkDeviceSize size) const {
  if (size == 0 || m_allocator == nullptr || m_allocation == VK_NULL_HANDLE) {
    return;
  }
  vmaFlushAllocation(m_allocator->getAllocator(), m_allocation, offset, size);
}

void VulkanBuffer::upload(const void* data, VkDeviceSize size) {
  uploadAt(0, data, size);
}

void VulkanBuffer::uploadAt(VkDeviceSize offset, const void* data,
                            VkDeviceSize size) {
  ASSERT(m_allocator);
  ASSERT(m_buffer != VK_NULL_HANDLE);
  ASSERT(m_allocation != VK_NULL_HANDLE);
  ASSERT(data);
  ASSERT(size > 0);
  ASSERT(offset + size <= m_size);

  if (m_mapped != nullptr) {
    std::memcpy(static_cast<uint8_t*>(m_mapped) + static_cast<size_t>(offset),
                data, static_cast<size_t>(size));
    vmaFlushAllocation(m_allocator->getAllocator(), m_allocation, offset, size);
    return;
  }

  void* mapped_data = nullptr;
  const VkResult map_result =
      vmaMapMemory(m_allocator->getAllocator(), m_allocation, &mapped_data);
  if (map_result != VK_SUCCESS) {
    LOG_FATAL("[VulkanBuffer::uploadAt] vmaMapMemory failed: {}",
              static_cast<int>(map_result));
  }

  std::memcpy(static_cast<uint8_t*>(mapped_data) + static_cast<size_t>(offset),
              data, static_cast<size_t>(size));
  vmaFlushAllocation(m_allocator->getAllocator(), m_allocation, offset, size);
  vmaUnmapMemory(m_allocator->getAllocator(), m_allocation);
}

void VulkanBuffer::uploadRanges(const VulkanBufferUploadRange* ranges,
                                size_t count) {
  if (ranges == nullptr || count == 0) {
    return;
  }
  ASSERT(m_allocator);
  ASSERT(m_buffer != VK_NULL_HANDLE);
  ASSERT(m_allocation != VK_NULL_HANDLE);

  if (m_mapped != nullptr) {
    uint8_t* dst_base = static_cast<uint8_t*>(m_mapped);
    for (size_t i = 0; i < count; ++i) {
      const VulkanBufferUploadRange& range = ranges[i];
      if (range.size == 0) {
        continue;
      }
      ASSERT(range.data != nullptr);
      ASSERT(range.offset <= m_size && range.size <= m_size - range.offset);
      std::memcpy(dst_base + static_cast<size_t>(range.offset), range.data,
                  static_cast<size_t>(range.size));
      vmaFlushAllocation(m_allocator->getAllocator(), m_allocation,
                         range.offset, range.size);
    }
    return;
  }

  void* mapped_data = nullptr;
  const VkResult map_result =
      vmaMapMemory(m_allocator->getAllocator(), m_allocation, &mapped_data);
  if (map_result != VK_SUCCESS) {
    LOG_FATAL("[VulkanBuffer::uploadRanges] vmaMapMemory failed: {}",
              static_cast<int>(map_result));
  }

  uint8_t* dst_base = static_cast<uint8_t*>(mapped_data);
  for (size_t i = 0; i < count; ++i) {
    const VulkanBufferUploadRange& range = ranges[i];
    if (range.size == 0) {
      continue;
    }
    ASSERT(range.data != nullptr);
    ASSERT(range.offset <= m_size && range.size <= m_size - range.offset);
    std::memcpy(dst_base + static_cast<size_t>(range.offset), range.data,
                static_cast<size_t>(range.size));
    vmaFlushAllocation(m_allocator->getAllocator(), m_allocation, range.offset,
                       range.size);
  }
  vmaUnmapMemory(m_allocator->getAllocator(), m_allocation);
}

bool VulkanBuffer::download(void* dst, VkDeviceSize nbytes) {
  if (dst == nullptr || m_allocator == nullptr ||
      m_buffer == VK_NULL_HANDLE || m_allocation == VK_NULL_HANDLE ||
      nbytes == 0 || nbytes > m_size) {
    return false;
  }

  void* mapped_data = nullptr;
  const VkResult map_result =
      vmaMapMemory(m_allocator->getAllocator(), m_allocation, &mapped_data);
  if (map_result != VK_SUCCESS || mapped_data == nullptr) {
    return false;
  }
  vmaInvalidateAllocation(m_allocator->getAllocator(), m_allocation, 0, nbytes);
  std::memcpy(dst, mapped_data, static_cast<size_t>(nbytes));
  vmaUnmapMemory(m_allocator->getAllocator(), m_allocation);
  return true;
}

}  // namespace Blunder
