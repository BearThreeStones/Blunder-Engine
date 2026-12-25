#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_executor.h"

#include "EASTL/unordered_map.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"

namespace Blunder::vulkan_backend {

VulkanFrameGraphExecutor::~VulkanFrameGraphExecutor() { shutdown(); }

void VulkanFrameGraphExecutor::initialize(VulkanContext* context,
                                          VulkanSync* sync,
                                          uint32_t frames_in_flight) {
  shutdown();
  if (context == nullptr || sync == nullptr ||
      context->getDevice() == VK_NULL_HANDLE) {
    return;
  }

  m_context = context;
  m_sync = sync;
  m_slots.resize(frames_in_flight > 0u ? frames_in_flight
                                       : VulkanSync::k_max_frames_in_flight);

  VkDevice device = m_context->getDevice();
  const uint32_t gfx_family = m_context->getGraphicsQueueFamily();
  const uint32_t comp_family = m_context->getComputeQueueFamily();
  const bool has_dedicated_compute = m_context->hasDedicatedComputeQueue();

  for (FrameSlot& slot : m_slots) {
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = gfx_family;
    const VkResult gfx_res =
        vkCreateCommandPool(device, &pool_info, nullptr, &slot.graphics_pool);
    if (gfx_res != VK_SUCCESS) {
      LOG_FATAL(
          "[VulkanFrameGraphExecutor::initialize] create graphics pool "
          "failed: {}",
          static_cast<int>(gfx_res));
    }

    if (has_dedicated_compute) {
      pool_info.queueFamilyIndex = comp_family;
      const VkResult comp_res =
          vkCreateCommandPool(device, &pool_info, nullptr, &slot.compute_pool);
      if (comp_res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanFrameGraphExecutor::initialize] create compute pool "
            "failed: {}",
            static_cast<int>(comp_res));
      }
    }
  }
}

void VulkanFrameGraphExecutor::shutdown() {
  if (m_context != nullptr && m_context->getDevice() != VK_NULL_HANDLE) {
    VkDevice device = m_context->getDevice();
    vkDeviceWaitIdle(device);
    for (FrameSlot& slot : m_slots) {
      if (slot.graphics_pool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, slot.graphics_pool, nullptr);
        slot.graphics_pool = VK_NULL_HANDLE;
      }
      slot.graphics_cmds.clear();
      slot.graphics_cursor = 0;
      if (slot.compute_pool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, slot.compute_pool, nullptr);
        slot.compute_pool = VK_NULL_HANDLE;
      }
      slot.compute_cmds.clear();
      slot.compute_cursor = 0;
    }
  }
  m_slots.clear();
  m_context = nullptr;
  m_sync = nullptr;
}

void VulkanFrameGraphExecutor::beginFrame(uint32_t frame_slot) {
  if (m_context == nullptr || m_context->getDevice() == VK_NULL_HANDLE ||
      frame_slot >= m_slots.size()) {
    return;
  }
  VkDevice device = m_context->getDevice();
  FrameSlot& slot = m_slots[frame_slot];
  if (slot.graphics_pool != VK_NULL_HANDLE) {
    const VkResult res = vkResetCommandPool(device, slot.graphics_pool, 0);
    if (res != VK_SUCCESS) {
      LOG_FATAL(
          "[VulkanFrameGraphExecutor::beginFrame] reset graphics pool failed: "
          "{}",
          static_cast<int>(res));
    }
  }
  slot.graphics_cursor = 0;

  if (slot.compute_pool != VK_NULL_HANDLE) {
    const VkResult res = vkResetCommandPool(device, slot.compute_pool, 0);
    if (res != VK_SUCCESS) {
      LOG_FATAL(
          "[VulkanFrameGraphExecutor::beginFrame] reset compute pool failed: "
          "{}",
          static_cast<int>(res));
    }
  }
  slot.compute_cursor = 0;
}

VkCommandBuffer VulkanFrameGraphExecutor::acquireCommandBuffer(
    uint32_t frame_slot, bool is_compute) {
  ASSERT(m_context != nullptr);
  ASSERT(frame_slot < m_slots.size());
  FrameSlot& slot = m_slots[frame_slot];

  VkCommandPool pool = is_compute ? slot.compute_pool : slot.graphics_pool;
  eastl::vector<VkCommandBuffer>& cmds =
      is_compute ? slot.compute_cmds : slot.graphics_cmds;
  uint32_t& cursor = is_compute ? slot.compute_cursor : slot.graphics_cursor;

  if (cursor < cmds.size()) {
    return cmds[cursor++];
  }

  VkCommandBufferAllocateInfo alloc_info{};
  alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
  alloc_info.commandPool = pool;
  alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  alloc_info.commandBufferCount = 1;

  VkCommandBuffer cmd = VK_NULL_HANDLE;
  const VkResult res =
      vkAllocateCommandBuffers(m_context->getDevice(), &alloc_info, &cmd);
  if (res != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanFrameGraphExecutor::acquireCommandBuffer] allocate failed: {}",
        static_cast<int>(res));
  }
  cmds.push_back(cmd);
  ++cursor;
  return cmd;
}

VulkanFrameGraphExecutor::ExecuteSubmitResult
VulkanFrameGraphExecutor::executeAndSubmit(FrameGraph& graph,
                                           const ExecuteSubmitParams& params) {
  ExecuteSubmitResult result{};
  if (m_context == nullptr || m_sync == nullptr ||
      params.frame_slot >= m_slots.size()) {
    return result;
  }

  const auto& submissions = graph.submissions();
  if (submissions.empty()) {
    return result;
  }

  const bool has_dedicated_compute = m_context->hasDedicatedComputeQueue();
  if (graph.dedicatedAsyncComputeEnabled() && !has_dedicated_compute) {
    LOG_ERROR(
        "[VulkanFrameGraphExecutor::executeAndSubmit] graph was compiled for "
        "dedicated AsyncCompute, but device has no dedicated compute queue");
    return result;
  }
  const uint32_t gfx_family = m_context->getGraphicsQueueFamily();
  const uint32_t comp_family = m_context->getComputeQueueFamily();
  VkQueue gfx_queue = m_context->getGraphicsQueue();
  VkQueue comp_queue = m_context->getComputeQueue();

  uint32_t first_graphics_sub = ~0u;
  uint32_t last_graphics_sub = ~0u;
  uint32_t first_compute_sub = ~0u;
  uint32_t last_compute_sub = ~0u;

  for (size_t i = 0; i < submissions.size(); ++i) {
    const bool use_compute =
        has_dedicated_compute &&
        (submissions[i].queue == FrameGraphQueueKind::AsyncCompute);
    if (use_compute) {
      if (first_compute_sub == ~0u) {
        first_compute_sub = static_cast<uint32_t>(i);
      }
      last_compute_sub = static_cast<uint32_t>(i);
    } else {
      if (first_graphics_sub == ~0u) {
        first_graphics_sub = static_cast<uint32_t>(i);
      }
      last_graphics_sub = static_cast<uint32_t>(i);
    }
  }

  eastl::unordered_map<uint64_t, uint64_t> graphics_sync_map;
  eastl::unordered_map<uint64_t, uint64_t> compute_sync_map;
  uint64_t max_graphics_waited_on_compute = 0;
  bool external_compute_wait_done = false;
  VulkanFrameGraphRecorder recorder;

  for (size_t i = 0; i < submissions.size(); ++i) {
    const FrameGraphSubmission& sub = submissions[i];
    const bool use_compute =
        has_dedicated_compute &&
        (sub.queue == FrameGraphQueueKind::AsyncCompute);
    VkCommandBuffer cmd = acquireCommandBuffer(params.frame_slot, use_compute);

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    const VkResult begin_res = vkBeginCommandBuffer(cmd, &begin_info);
    if (begin_res != VK_SUCCESS) {
      LOG_FATAL(
          "[VulkanFrameGraphExecutor::executeAndSubmit] vkBeginCommandBuffer "
          "failed: {}",
          static_cast<int>(begin_res));
    }

    if (!use_compute && static_cast<uint32_t>(i) == first_graphics_sub &&
        params.graphics_prologue) {
      params.graphics_prologue(cmd);
    }

    recorder.bind(&graph, cmd, sub.queue, gfx_family, comp_family, use_compute);
    const FrameGraphExecuteResult exec_res =
        graph.executeSubmission(static_cast<uint32_t>(i), recorder);
    if (!exec_res.ok) {
      vkEndCommandBuffer(cmd);
      return result;
    }

    if (!use_compute && static_cast<uint32_t>(i) == last_graphics_sub &&
        params.graphics_epilogue) {
      params.graphics_epilogue(cmd);
    }

    const VkResult end_res = vkEndCommandBuffer(cmd);
    if (end_res != VK_SUCCESS) {
      LOG_FATAL(
          "[VulkanFrameGraphExecutor::executeAndSubmit] vkEndCommandBuffer "
          "failed: {}",
          static_cast<int>(end_res));
    }

    eastl::vector<VulkanSync::TimelineWait> waits;
    waits.reserve(sub.waits.size() + 2);
    for (const FrameGraphSemaphoreWait& w : sub.waits) {
      const bool wait_compute =
          (w.source_queue == FrameGraphQueueKind::AsyncCompute);
      if (wait_compute) {
        auto it = compute_sync_map.find(w.timeline_value);
        if (it == compute_sync_map.end() || it->second == 0) {
          continue;
        }
        const VkPipelineStageFlags stage =
            toVkPipelineStageFlagsForQueue(w.dst_stages, sub.queue, use_compute);
        waits.push_back(VulkanSync::TimelineWait{
            m_sync->computeTimelineSemaphore(), it->second, stage});
        if (!use_compute && it->second > max_graphics_waited_on_compute) {
          max_graphics_waited_on_compute = it->second;
        }
      } else {
        auto it = graphics_sync_map.find(w.timeline_value);
        if (it == graphics_sync_map.end() || it->second == 0) {
          continue;
        }
        const VkPipelineStageFlags stage =
            toVkPipelineStageFlagsForQueue(w.dst_stages, sub.queue, use_compute);
        waits.push_back(VulkanSync::TimelineWait{
            m_sync->timelineSemaphore(), it->second, stage});
      }
    }

    if (use_compute && !external_compute_wait_done &&
        params.async_compute_external_wait_value > 0 &&
        static_cast<uint32_t>(i) == first_compute_sub) {
      constexpr VkPipelineStageFlags k_compute_legal_stages =
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT |
          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
          VK_PIPELINE_STAGE_TRANSFER_BIT |
          VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
      VkPipelineStageFlags ext_stage =
          params.async_compute_external_wait_stage & k_compute_legal_stages;
      if (ext_stage == 0) {
        ext_stage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
      }
      waits.push_back(VulkanSync::TimelineWait{
          m_sync->timelineSemaphore(),
          params.async_compute_external_wait_value, ext_stage});
      external_compute_wait_done = true;
    }

    if (!use_compute && static_cast<uint32_t>(i) == last_graphics_sub &&
        result.final_compute_timeline > max_graphics_waited_on_compute) {
      waits.push_back(VulkanSync::TimelineWait{
          m_sync->computeTimelineSemaphore(), result.final_compute_timeline,
          VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT});
      max_graphics_waited_on_compute = result.final_compute_timeline;
    }

    const bool need_signal =
        (sub.signal_value != 0) ||
        (!use_compute && static_cast<uint32_t>(i) == last_graphics_sub) ||
        (use_compute && static_cast<uint32_t>(i) == last_compute_sub);

    const uint64_t signaled = m_sync->queueSubmitTimeline(
        use_compute ? comp_queue : gfx_queue, use_compute, &cmd, 1,
        waits.empty() ? nullptr : waits.data(),
        static_cast<uint32_t>(waits.size()), need_signal);

    if (use_compute) {
      ++result.compute_submissions;
      if (sub.signal_value != 0) {
        compute_sync_map[sub.signal_value] = signaled;
      }
      if (signaled > result.final_compute_timeline) {
        result.final_compute_timeline = signaled;
      }
    } else {
      ++result.graphics_submissions;
      if (sub.signal_value != 0) {
        graphics_sync_map[sub.signal_value] = signaled;
      }
      if (signaled > result.final_graphics_timeline) {
        result.final_graphics_timeline = signaled;
      }
    }
  }

  result.ok = true;
  return result;
}

}  // namespace Blunder::vulkan_backend
