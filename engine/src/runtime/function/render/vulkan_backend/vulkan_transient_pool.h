#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <memory>
#include <vector>

#include <vk_mem_alloc.h>
#include <vulkan/vulkan.h>

#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"

namespace Blunder {
class VulkanAllocator;
class VulkanContext;
}  // namespace Blunder

namespace Blunder::vulkan_backend {

BLUNDER_CORE_API VkFormat toVkFormat(FrameGraphFormat format);
BLUNDER_CORE_API VkImageAspectFlags toVkImageBarrierAspect(FrameGraphFormat format);
BLUNDER_CORE_API VkImageAspectFlags toVkImageViewAspect(FrameGraphFormat format);
BLUNDER_CORE_API VkSampleCountFlagBits toVkSampleCount(uint32_t sample_count);
BLUNDER_CORE_API VkImageUsageFlags toVkImageUsage(uint32_t fg_usage_mask,
                                 FrameGraphFormat format,
                                 uint32_t extra_usage_flags = 0);
BLUNDER_CORE_API VkBufferUsageFlags toVkBufferUsage(uint32_t fg_usage_mask,
                                   uint32_t extra_usage_flags = 0);
BLUNDER_CORE_API bool buildVkImageCreateInfo(const FrameGraphResourceDesc& desc,
                            uint32_t fg_usage_mask,
                            VkImageCreateInfo& out_image_info,
                            VkImageViewType& out_view_type);
BLUNDER_CORE_API bool buildVkBufferCreateInfo(const FrameGraphResourceDesc& desc,
                             uint32_t fg_usage_mask,
                             VkBufferCreateInfo& out_buffer_info);

struct VulkanTransientImageAllocation {
  VkImage image{VK_NULL_HANDLE};
  VkImageView view{VK_NULL_HANDLE};
  VmaAllocation allocation{VK_NULL_HANDLE};
  VkFormat format{VK_FORMAT_UNDEFINED};
  VkImageAspectFlags barrier_aspect{VK_IMAGE_ASPECT_COLOR_BIT};
  uint32_t mip_levels{1};
  uint32_t array_layers{1};
  uint64_t allocation_id{0};
};

struct VulkanTransientBufferAllocation {
  VkBuffer buffer{VK_NULL_HANDLE};
  VmaAllocation allocation{VK_NULL_HANDLE};
  uint64_t size{0};
};

class BLUNDER_CORE_API IVulkanTransientBackend {
 public:
  virtual ~IVulkanTransientBackend() = default;

  virtual bool createImage(const FrameGraphResourceDesc& desc,
                           uint32_t fg_usage_mask,
                           VulkanTransientImageAllocation& out) = 0;
  virtual void destroyImage(const VulkanTransientImageAllocation& alloc) = 0;

  virtual bool createBuffer(const FrameGraphResourceDesc& desc,
                            uint32_t fg_usage_mask,
                            VulkanTransientBufferAllocation& out) = 0;
  virtual void destroyBuffer(const VulkanTransientBufferAllocation& alloc) = 0;
};

struct VulkanTransientPoolStats {
  uint32_t frames_in_flight{0};
  uint32_t total_active_slots{0};
  uint32_t total_cached_textures{0};
  uint32_t total_cached_buffers{0};
  uint32_t pending_retired_images{0};
  uint32_t pending_retired_buffers{0};
  uint64_t total_cache_hits{0};
  uint64_t total_cache_misses{0};
  uint64_t pool_generation{0};
};

class VulkanTransientPool;

class BLUNDER_CORE_API VulkanTransientTexture final : public IVulkanGpuTexture {
 public:
  VulkanTransientTexture(VulkanTransientPool* owner,
                         const VulkanTransientImageAllocation& alloc);
  ~VulkanTransientTexture() override;

  VkImage vkImage() const override { return m_alloc.image; }
  VkImageView vkImageView() const override { return m_alloc.view; }
  VkFormat vkFormat() const override { return m_alloc.format; }
  VkImageAspectFlags aspectMask() const override {
    return m_alloc.barrier_aspect;
  }
  uint32_t mipLevels() const override { return m_alloc.mip_levels; }
  uint32_t arrayLayers() const override { return m_alloc.array_layers; }
  uint64_t allocationId() const override { return m_alloc.allocation_id; }

 private:
  VulkanTransientPool* m_owner{nullptr};
  VulkanTransientImageAllocation m_alloc{};
};

class BLUNDER_CORE_API VulkanTransientBuffer final : public IVulkanGpuBuffer {
 public:
  VulkanTransientBuffer(VulkanTransientPool* owner,
                        const VulkanTransientBufferAllocation& alloc);
  ~VulkanTransientBuffer() override;

  VkBuffer vkBuffer() const override { return m_alloc.buffer; }
  void upload(const void*, uint64_t) override {}
  uint64_t size() const override { return m_alloc.size; }

 private:
  VulkanTransientPool* m_owner{nullptr};
  VulkanTransientBufferAllocation m_alloc{};
};

class BLUNDER_CORE_API VulkanTransientPool final {
 public:
  VulkanTransientPool() = default;
  ~VulkanTransientPool();
  VulkanTransientPool(const VulkanTransientPool&) = delete;
  VulkanTransientPool& operator=(const VulkanTransientPool&) = delete;

  void initialize(VulkanContext* context, VulkanAllocator* allocator,
                  uint32_t max_frames_in_flight = 2,
                  uint32_t idle_trim_frames = 8);

  void initializeWithBackend(std::unique_ptr<IVulkanTransientBackend> backend,
                             uint32_t max_frames_in_flight = 2,
                             uint32_t idle_trim_frames = 8);

  void shutdown();

  void beginFrame(uint32_t frame_slot, uint64_t completed_timeline_value,
                  uint64_t completed_compute_timeline_value = 0);
  FrameGraphTransientPool& poolForFrame(uint32_t frame_slot);
  FrameGraphAllocateResult allocateGraph(FrameGraph& graph,
                                         uint32_t frame_slot);
  void notifySubmitted(uint64_t submitted_timeline_value,
                       uint64_t submitted_compute_timeline_value = 0);
  void onResize(bool wait_idle_done = false);
  void collectGarbage(uint64_t completed_timeline_value,
                      uint64_t completed_compute_timeline_value = 0);
  void flushRetired(bool immediate);

  uint64_t poolGeneration() const { return m_pool_generation; }
  VulkanTransientPoolStats stats() const;

 private:
  friend class VulkanTransientTexture;
  friend class VulkanTransientBuffer;

  struct RetiredImage {
    VulkanTransientImageAllocation alloc{};
    uint64_t retire_timeline{0};
    uint64_t retire_compute_timeline{0};
  };
  struct RetiredBuffer {
    VulkanTransientBufferAllocation alloc{};
    uint64_t retire_timeline{0};
    uint64_t retire_compute_timeline{0};
  };

  void enqueueRetireImage(const VulkanTransientImageAllocation& alloc);
  void enqueueRetireBuffer(const VulkanTransientBufferAllocation& alloc);
  void bindPoolCallbacks(FrameGraphTransientPool& pool);

  std::unique_ptr<IVulkanTransientBackend> m_backend;
  std::vector<std::unique_ptr<FrameGraphTransientPool>> m_frame_pools;
  std::vector<RetiredImage> m_retired_images;
  std::vector<RetiredBuffer> m_retired_buffers;
  uint32_t m_idle_trim_frames{8};
  uint64_t m_last_submitted_timeline{0};
  uint64_t m_last_submitted_compute_timeline{0};
  uint64_t m_last_completed_timeline{0};
  uint64_t m_last_completed_compute_timeline{0};
  uint64_t m_next_allocation_id{1};
  uint64_t m_pool_generation{0};
};

}  // namespace Blunder::vulkan_backend
