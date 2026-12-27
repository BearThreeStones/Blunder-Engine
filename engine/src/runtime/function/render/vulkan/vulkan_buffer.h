#pragma once

#include "runtime/core/base/core_export.h"

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include <glm/glm.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "EASTL/array.h"

namespace Blunder {

class VulkanAllocator;

struct BLUNDER_CORE_API Vertex {
  glm::vec3 position;
  glm::vec3 normal;
  glm::vec2 uv;
  glm::vec4 tangent{1.0f, 0.0f, 0.0f, 1.0f};
  glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};

  static VkVertexInputBindingDescription getBindingDescription();
  static eastl::array<VkVertexInputAttributeDescription, 5>
  getAttributeDescriptions();
};

struct BLUNDER_CORE_API SkinnedVertex {
  glm::vec3 position;
  glm::vec3 normal;
  glm::vec2 uv;
  glm::vec4 tangent{1.0f, 0.0f, 0.0f, 1.0f};
  /// Packed as float so the vertex fetch matches SFLOAT. Shader rounds back
  /// to int; integer vertex slots can read as 0 (identity / T-pose).
  glm::vec4 joint_indices{0.0f, 0.0f, 0.0f, 0.0f};
  glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
  glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};

  static VkVertexInputBindingDescription getBindingDescription();
  static eastl::array<VkVertexInputAttributeDescription, 7>
  getAttributeDescriptions();
};

struct VulkanBufferUploadRange {
  VkDeviceSize offset{0};
  const void* data{nullptr};
  VkDeviceSize size{0};
};

class BLUNDER_CORE_API VulkanBuffer final {
 public:
  VulkanBuffer() = default;
  ~VulkanBuffer() = default;

  void create(VulkanAllocator* allocator, VkDeviceSize size,
              VkBufferUsageFlags usage, VmaMemoryUsage memory_usage);
  void createConcurrent(VulkanAllocator* allocator, VkDeviceSize size,
                        VkBufferUsageFlags usage, VmaMemoryUsage memory_usage,
                        uint32_t queue_family_a, uint32_t queue_family_b);
  void destroy();
  void upload(const void* data, VkDeviceSize size);
  /// Upload into a sub-range (e.g. dynamic UBO slot). Offset+size must fit.
  void uploadAt(VkDeviceSize offset, const void* data, VkDeviceSize size);
  /// Upload multiple disjoint/arbitrary sub-ranges in a single map/unmap pass.
  void uploadRanges(const VulkanBufferUploadRange* ranges, size_t count);
  bool download(void* dst, VkDeviceSize size);

  void* mapPersistent();
  void unmapPersistent();
  void flushRange(VkDeviceSize offset, VkDeviceSize size) const;
  void* mappedPtr() const { return m_mapped; }

  VkBuffer getBuffer() const { return m_buffer; }
  VmaAllocation getAllocation() const { return m_allocation; }
  VkDeviceSize getSize() const { return m_size; }

 private:
  VulkanAllocator* m_allocator{nullptr};
  VkBuffer m_buffer{VK_NULL_HANDLE};
  VmaAllocation m_allocation{VK_NULL_HANDLE};
  void* m_mapped{nullptr};
  VkDeviceSize m_size{0};
};

}  // namespace Blunder
