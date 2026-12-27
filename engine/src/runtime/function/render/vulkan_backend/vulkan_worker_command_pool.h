#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <vulkan/vulkan.h>

#include "EASTL/vector.h"

namespace Blunder {

class VulkanContext;

namespace vulkan_backend {

class BLUNDER_CORE_API VulkanWorkerCommandPool final {
 public:
  VulkanWorkerCommandPool() = default;
  ~VulkanWorkerCommandPool();
  VulkanWorkerCommandPool(const VulkanWorkerCommandPool&) = delete;
  VulkanWorkerCommandPool& operator=(const VulkanWorkerCommandPool&) = delete;

  void initialize(VulkanContext* context, uint32_t frames_in_flight,
                  uint32_t worker_slot_count);
  void shutdown();

  /// Resets all worker pools (Graphics and Compute) for `frame_slot`.
  /// Caller MUST guarantee the GPU has completed all submissions from
  /// `frame_slot` and no worker is currently recording into `frame_slot`.
  void resetFrame(uint32_t frame_slot);

  /// Lock-free acquisition of a primary command buffer for
  /// `(frame_slot, worker_slot, is_compute)`. Thread-safe across distinct
  /// `worker_slot` values with ZERO mutexes.
  VkCommandBuffer acquirePrimary(uint32_t frame_slot, uint32_t worker_slot,
                                 bool is_compute);

  bool isInitialized() const { return m_context != nullptr && !m_frames.empty(); }
  uint32_t frameCount() const { return static_cast<uint32_t>(m_frames.size()); }
  uint32_t workerSlotCount() const { return m_worker_slot_count; }
  bool hasDedicatedComputePools() const { return m_has_dedicated_compute; }

 private:
  struct alignas(64) WorkerPool {
    VkCommandPool pool{VK_NULL_HANDLE};
    eastl::vector<VkCommandBuffer> primary_cmds;
    uint32_t cursor{0};
  };

  struct FrameBank {
    eastl::vector<WorkerPool> graphics_workers;
    eastl::vector<WorkerPool> compute_workers;
  };

  VulkanContext* m_context{nullptr};
  uint32_t m_worker_slot_count{0};
  bool m_has_dedicated_compute{false};
  eastl::vector<FrameBank> m_frames;
};

}  // namespace vulkan_backend
}  // namespace Blunder
