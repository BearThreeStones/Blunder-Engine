#include "runtime/function/render/vulkan_backend/vulkan_worker_command_pool.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/vulkan/vulkan_context.h"

namespace Blunder::vulkan_backend {

VulkanWorkerCommandPool::~VulkanWorkerCommandPool() { shutdown(); }

void VulkanWorkerCommandPool::initialize(VulkanContext* context,
                                         uint32_t frames_in_flight,
                                         uint32_t worker_slot_count) {
  shutdown();
  if (context == nullptr || context->getDevice() == VK_NULL_HANDLE ||
      frames_in_flight == 0u || worker_slot_count == 0u) {
    return;
  }

  m_context = context;
  m_worker_slot_count = worker_slot_count;
  m_has_dedicated_compute = context->hasDedicatedComputeQueue();
  m_frames.resize(frames_in_flight);

  VkDevice device = m_context->getDevice();
  const uint32_t gfx_family = m_context->getGraphicsQueueFamily();
  const uint32_t comp_family = m_context->getComputeQueueFamily();

  VkCommandPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
  pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;

  for (FrameBank& bank : m_frames) {
    bank.graphics_workers.resize(m_worker_slot_count);
    pool_info.queueFamilyIndex = gfx_family;
    for (WorkerPool& wp : bank.graphics_workers) {
      const VkResult res =
          vkCreateCommandPool(device, &pool_info, nullptr, &wp.pool);
      if (res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanWorkerCommandPool::initialize] create graphics pool "
            "failed: {}",
            static_cast<int>(res));
      }
    }

    if (m_has_dedicated_compute) {
      bank.compute_workers.resize(m_worker_slot_count);
      pool_info.queueFamilyIndex = comp_family;
      for (WorkerPool& wp : bank.compute_workers) {
        const VkResult res =
            vkCreateCommandPool(device, &pool_info, nullptr, &wp.pool);
        if (res != VK_SUCCESS) {
          LOG_FATAL(
              "[VulkanWorkerCommandPool::initialize] create compute pool "
              "failed: {}",
              static_cast<int>(res));
        }
      }
    }
  }
}

void VulkanWorkerCommandPool::shutdown() {
  if (m_context != nullptr && m_context->getDevice() != VK_NULL_HANDLE) {
    VkDevice device = m_context->getDevice();
    for (FrameBank& bank : m_frames) {
      for (WorkerPool& wp : bank.graphics_workers) {
        if (wp.pool != VK_NULL_HANDLE) {
          vkDestroyCommandPool(device, wp.pool, nullptr);
          wp.pool = VK_NULL_HANDLE;
        }
        wp.primary_cmds.clear();
        wp.cursor = 0;
      }
      for (WorkerPool& wp : bank.compute_workers) {
        if (wp.pool != VK_NULL_HANDLE) {
          vkDestroyCommandPool(device, wp.pool, nullptr);
          wp.pool = VK_NULL_HANDLE;
        }
        wp.primary_cmds.clear();
        wp.cursor = 0;
      }
    }
  }
  m_frames.clear();
  m_worker_slot_count = 0;
  m_has_dedicated_compute = false;
  m_context = nullptr;
}

void VulkanWorkerCommandPool::resetFrame(uint32_t frame_slot) {
  if (m_context == nullptr || m_context->getDevice() == VK_NULL_HANDLE ||
      frame_slot >= m_frames.size()) {
    return;
  }

  VkDevice device = m_context->getDevice();
  FrameBank& bank = m_frames[frame_slot];
  for (WorkerPool& wp : bank.graphics_workers) {
    if (wp.pool != VK_NULL_HANDLE) {
      const VkResult res = vkResetCommandPool(device, wp.pool, 0);
      if (res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanWorkerCommandPool::resetFrame] reset graphics pool failed: "
            "{}",
            static_cast<int>(res));
      }
    }
    wp.cursor = 0;
  }
  for (WorkerPool& wp : bank.compute_workers) {
    if (wp.pool != VK_NULL_HANDLE) {
      const VkResult res = vkResetCommandPool(device, wp.pool, 0);
      if (res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanWorkerCommandPool::resetFrame] reset compute pool failed: "
            "{}",
            static_cast<int>(res));
      }
    }
    wp.cursor = 0;
  }
}

VkCommandBuffer VulkanWorkerCommandPool::acquirePrimary(uint32_t frame_slot,
                                                        uint32_t worker_slot,
                                                        bool is_compute) {
  ASSERT(m_context != nullptr);
  ASSERT(frame_slot < m_frames.size());
  ASSERT(worker_slot < m_worker_slot_count);

  FrameBank& bank = m_frames[frame_slot];
  const bool use_compute_pool = is_compute && m_has_dedicated_compute;
  ASSERT(!is_compute || m_has_dedicated_compute);
  WorkerPool& wp = use_compute_pool ? bank.compute_workers[worker_slot]
                                    : bank.graphics_workers[worker_slot];
  ASSERT(wp.pool != VK_NULL_HANDLE);

  if (wp.cursor < static_cast<uint32_t>(wp.primary_cmds.size())) {
    return wp.primary_cmds[wp.cursor++];
  }

  VkCommandBufferAllocateInfo alloc_info{};
  alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
  alloc_info.commandPool = wp.pool;
  alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  alloc_info.commandBufferCount = 1;

  VkCommandBuffer cmd = VK_NULL_HANDLE;
  const VkResult res =
      vkAllocateCommandBuffers(m_context->getDevice(), &alloc_info, &cmd);
  if (res != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanWorkerCommandPool::acquirePrimary] allocate failed: {}",
        static_cast<int>(res));
  }
  wp.primary_cmds.push_back(cmd);
  ++wp.cursor;
  return cmd;
}

}  // namespace Blunder::vulkan_backend
