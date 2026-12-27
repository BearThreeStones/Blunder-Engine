#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <vulkan/vulkan.h>

#include "runtime/function/render/frame_graph/frame_graph.h"

namespace Blunder {
namespace vulkan_backend {

struct FrameGraphVulkanMapping {
  VkPipelineStageFlags src_stage{VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
  VkPipelineStageFlags dst_stage{VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
  VkAccessFlags src_access{0};
  VkAccessFlags dst_access{0};
  VkImageLayout old_layout{VK_IMAGE_LAYOUT_UNDEFINED};
  VkImageLayout new_layout{VK_IMAGE_LAYOUT_UNDEFINED};
  bool is_buffer{false};
};

struct VulkanBarrierCommand {
  bool should_emit{false};
  bool is_buffer{false};
  VkPipelineStageFlags src_stage{VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
  VkPipelineStageFlags dst_stage{VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
  VkImageMemoryBarrier image_barrier{};
  VkBufferMemoryBarrier buffer_barrier{};
};

BLUNDER_CORE_API FrameGraphVulkanMapping mapFrameGraphBarrier(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape);
BLUNDER_CORE_API FrameGraphVulkanMapping mapFrameGraphBarrier(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape,
    FrameGraphFormat format);

BLUNDER_CORE_API VulkanBarrierCommand buildVulkanBarrierCommand(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape,
    FrameGraphFormat format, VkImage image, VkImageAspectFlags aspect,
    uint32_t mip_levels, uint32_t array_layers, VkBuffer buffer,
    uint32_t graphics_queue_family = VK_QUEUE_FAMILY_IGNORED,
    uint32_t compute_queue_family = VK_QUEUE_FAMILY_IGNORED);

BLUNDER_CORE_API VkPipelineStageFlags toVkPipelineStageFlagsForQueue(
    FrameGraphStageFlags flags, FrameGraphQueueKind queue,
    bool dedicated_compute_active);

class BLUNDER_CORE_API VulkanFrameGraphRecorder final : public IFrameGraphRecorder {
 public:
  void bind(FrameGraph* graph, VkCommandBuffer command_buffer,
            FrameGraphQueueKind active_queue = FrameGraphQueueKind::Graphics,
            uint32_t graphics_queue_family = VK_QUEUE_FAMILY_IGNORED,
            uint32_t compute_queue_family = VK_QUEUE_FAMILY_IGNORED,
            bool dedicated_compute_active = false);

  void pipelineBarrier(const FrameGraphBarrier& barrier) override;

  VkCommandBuffer activeCommandBuffer() const { return m_command_buffer; }
  FrameGraphQueueKind activeQueue() const { return m_active_queue; }
  bool isOnDedicatedComputeQueue() const {
    return m_dedicated_compute_active &&
           m_active_queue == FrameGraphQueueKind::AsyncCompute;
  }

 private:
  FrameGraph* m_graph{nullptr};
  VkCommandBuffer m_command_buffer{VK_NULL_HANDLE};
  FrameGraphQueueKind m_active_queue{FrameGraphQueueKind::Graphics};
  uint32_t m_graphics_queue_family{VK_QUEUE_FAMILY_IGNORED};
  uint32_t m_compute_queue_family{VK_QUEUE_FAMILY_IGNORED};
  bool m_dedicated_compute_active{false};
};

}  // namespace vulkan_backend
}  // namespace Blunder
