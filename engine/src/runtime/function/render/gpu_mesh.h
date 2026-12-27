#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>
#include <cstdint>

#include <vulkan/vulkan.h>

#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/function/render/gpu_driven/gpu_driven_types.h"

namespace Blunder {

class MeshAsset;
class VulkanAllocator;
class VulkanBuffer;

/// GPU-resident indexed mesh (shared vertex/index buffers).
class BLUNDER_CORE_API GpuMesh final {
 public:
  static eastl::unique_ptr<GpuMesh> create(VulkanAllocator* allocator,
                                           const MeshAsset& mesh_asset);

  static eastl::unique_ptr<GpuMesh> createFromGeometry(
      VulkanAllocator* allocator, const void* vertex_bytes,
      VkDeviceSize vertex_byte_size, const uint32_t* indices,
      size_t index_count);

  /// Headless test seam: creates a stub GpuMesh with no Vulkan allocation so
  /// draw-list submission and pose-patching execute without a GPU device.
  static eastl::unique_ptr<GpuMesh> createNullBackendStub(
      uint32_t index_count = 3u, bool with_meshlets = true);

  ~GpuMesh();

  void destroy();

  VulkanBuffer* getVertexBuffer() const { return m_vertex_buffer.get(); }
  VulkanBuffer* getIndexBuffer() const { return m_index_buffer.get(); }
  uint32_t getIndexCount() const { return m_index_count; }

  bool hasMeshlets() const { return !m_meshlet_records.empty(); }
  const eastl::vector<GpuMeshletGpuRecord>& getMeshletRecords() const {
    return m_meshlet_records;
  }
  VulkanBuffer* getMeshletIndexBuffer() const {
    return m_meshlet_index_buffer.get();
  }
  VulkanBuffer* getMeshletVertexBuffer() const {
    return m_meshlet_vertex_buffer.get();
  }
  VulkanBuffer* getMeshletTriangleBuffer() const {
    return m_meshlet_triangle_buffer.get();
  }

  /// Re-upload vertex bytes when size matches the existing GPU buffer.
  bool uploadVertices(const void* vertex_bytes, size_t vertex_byte_size);

 private:
  GpuMesh();

  static eastl::unique_ptr<GpuMesh> createInternal(
      VulkanAllocator* allocator, const void* vertex_bytes,
      VkDeviceSize vertex_byte_size, const uint32_t* indices, size_t index_count);

  void uploadMeshlets(VulkanAllocator* allocator, const MeshAsset& mesh_asset);

  eastl::unique_ptr<VulkanBuffer> m_vertex_buffer;
  eastl::unique_ptr<VulkanBuffer> m_index_buffer;
  eastl::unique_ptr<VulkanBuffer> m_meshlet_index_buffer;
  eastl::unique_ptr<VulkanBuffer> m_meshlet_vertex_buffer;
  eastl::unique_ptr<VulkanBuffer> m_meshlet_triangle_buffer;
  eastl::vector<GpuMeshletGpuRecord> m_meshlet_records;
  uint32_t m_index_count{0};
};

}  // namespace Blunder
