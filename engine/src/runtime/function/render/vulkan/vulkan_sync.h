#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <vulkan/vulkan.h>

#include "EASTL/array.h"
#include "EASTL/vector.h"

#include "runtime/function/render/rhi/rhi_types.h"

namespace Blunder {

class VulkanContext;

class BLUNDER_CORE_API VulkanSync final {
 public:
  static constexpr uint32_t k_max_frames_in_flight = rhi::k_max_frames_in_flight;

  VulkanSync() = default;
  ~VulkanSync() = default;

  void initialize(VulkanContext* context, uint32_t swapchain_image_count);
  void shutdown();
  void recreateRenderFinishedSemaphores(uint32_t swapchain_image_count);

  bool isTimelineAllocated() const { return m_timeline != VK_NULL_HANDLE; }
  VkSemaphore timelineSemaphore() const { return m_timeline; }
  bool hasComputeTimeline() const {
    return m_compute_timeline != VK_NULL_HANDLE;
  }
  VkSemaphore computeTimelineSemaphore() const { return m_compute_timeline; }

  struct TimelineWait {
    VkSemaphore semaphore{VK_NULL_HANDLE};
    uint64_t value{0};
    VkPipelineStageFlags dst_stage{VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
  };

  uint64_t issueValue();
  uint64_t issueComputeValue();
  uint64_t lastIssuedValue() const { return m_next_timeline_value; }
  uint64_t lastIssuedComputeValue() const {
    return m_next_compute_timeline_value;
  }
  uint64_t queueSubmit(VkQueue queue, const VkSubmitInfo& base_info);
  uint64_t queueSubmitTimeline(VkQueue queue, bool is_compute_queue,
                               const VkCommandBuffer* command_buffers,
                               uint32_t command_buffer_count,
                               const TimelineWait* waits, uint32_t wait_count,
                               bool signal_timeline = true);

  void setSlotValue(uint32_t slot, uint64_t value);
  void setComputeSlotValue(uint32_t slot, uint64_t value);
  uint64_t slotValue(uint32_t slot) const;
  uint64_t computeSlotValue(uint32_t slot) const;
  uint64_t completedValue() const;
  uint64_t completedComputeValue() const;
  bool slotReached(uint32_t slot) const;
  bool valueReached(uint64_t value) const;
  VkResult waitValue(uint64_t value, uint64_t timeout_ns) const;
  VkResult waitComputeValue(uint64_t value, uint64_t timeout_ns) const;
  VkResult waitSlot(uint32_t slot, uint64_t timeout_ns) const;

  VkSemaphore getImageAvailableSemaphore(uint32_t frame_index) const {
    return m_image_available_semaphores[frame_index];
  }

  VkSemaphore getRenderFinishedSemaphore(uint32_t image_index) const {
    return m_render_finished_semaphores[image_index];
  }

  VkFence getImageInFlightFence(uint32_t image_index) const;
  void setImageInFlightFence(uint32_t image_index, VkFence fence);

 private:
  VulkanContext* m_context{nullptr};
  VkSemaphore m_timeline{VK_NULL_HANDLE};
  VkSemaphore m_compute_timeline{VK_NULL_HANDLE};
  uint64_t m_next_timeline_value{0};
  uint64_t m_next_compute_timeline_value{0};
  eastl::array<uint64_t, k_max_frames_in_flight> m_slot_values{0, 0};
  eastl::array<uint64_t, k_max_frames_in_flight> m_compute_slot_values{0, 0};
  eastl::array<VkSemaphore, k_max_frames_in_flight>
      m_image_available_semaphores{VK_NULL_HANDLE, VK_NULL_HANDLE};
  eastl::vector<VkSemaphore> m_render_finished_semaphores;
  eastl::vector<VkFence> m_images_in_flight;
};

}  // namespace Blunder
