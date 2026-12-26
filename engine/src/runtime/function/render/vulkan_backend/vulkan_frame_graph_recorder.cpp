#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"

namespace Blunder::vulkan_backend {
namespace {

VkImageLayout toVkImageLayout(FrameGraphImageLayout layout) {
  switch (layout) {
    case FrameGraphImageLayout::Undefined:
      return VK_IMAGE_LAYOUT_UNDEFINED;
    case FrameGraphImageLayout::General:
      return VK_IMAGE_LAYOUT_GENERAL;
    case FrameGraphImageLayout::ColorAttachmentOptimal:
      return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    case FrameGraphImageLayout::DepthStencilAttachmentOptimal:
      return VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    case FrameGraphImageLayout::DepthStencilReadOnlyOptimal:
      return VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    case FrameGraphImageLayout::ShaderReadOnlyOptimal:
      return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    case FrameGraphImageLayout::TransferSrcOptimal:
      return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    case FrameGraphImageLayout::TransferDstOptimal:
      return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    case FrameGraphImageLayout::FragmentShadingRateAttachmentOptimal:
      return VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
  }
  LOG_FATAL("[VulkanFrameGraphRecorder] unmapped FrameGraphImageLayout {}",
            static_cast<int>(layout));
  return VK_IMAGE_LAYOUT_UNDEFINED;
}

VkPipelineStageFlags toVkPipelineStageFlags(FrameGraphStageFlags flags) {
  VkPipelineStageFlags out = 0;
  if ((flags & FrameGraphStage::k_top_of_pipe) != 0)
    out |= VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
  if ((flags & FrameGraphStage::k_draw_indirect) != 0)
    out |= VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;
  if ((flags & FrameGraphStage::k_early_fragment_tests) != 0)
    out |= VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
  if ((flags & FrameGraphStage::k_fragment_shader) != 0)
    out |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  if ((flags & FrameGraphStage::k_late_fragment_tests) != 0)
    out |= VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
  if ((flags & FrameGraphStage::k_color_attachment_output) != 0)
    out |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  if ((flags & FrameGraphStage::k_compute_shader) != 0)
    out |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  if ((flags & FrameGraphStage::k_transfer) != 0)
    out |= VK_PIPELINE_STAGE_TRANSFER_BIT;
  if ((flags & FrameGraphStage::k_fragment_shading_rate_attachment) != 0)
    out |= VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
  if ((flags & FrameGraphStage::k_bottom_of_pipe) != 0)
    out |= VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
  return out;
}

constexpr VkPipelineStageFlags k_vk_compute_queue_stage_mask =
    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
    VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;

VkPipelineStageFlags sanitizeVkStagesForCompute(VkPipelineStageFlags stages) {
  const VkPipelineStageFlags masked = stages & k_vk_compute_queue_stage_mask;
  return masked != 0 ? masked : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
}

VkAccessFlags toVkAccessFlags(FrameGraphAccessFlags flags) {
  VkAccessFlags out = 0;
  if ((flags & FrameGraphAccess::k_indirect_command_read) != 0)
    out |= VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
  if ((flags & FrameGraphAccess::k_shader_read) != 0)
    out |= VK_ACCESS_SHADER_READ_BIT;
  if ((flags & FrameGraphAccess::k_shader_write) != 0)
    out |= VK_ACCESS_SHADER_WRITE_BIT;
  if ((flags & FrameGraphAccess::k_color_attachment_read) != 0)
    out |= VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
  if ((flags & FrameGraphAccess::k_color_attachment_write) != 0)
    out |= VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  if ((flags & FrameGraphAccess::k_depth_stencil_attachment_read) != 0)
    out |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
  if ((flags & FrameGraphAccess::k_depth_stencil_attachment_write) != 0)
    out |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  if ((flags & FrameGraphAccess::k_transfer_read) != 0)
    out |= VK_ACCESS_TRANSFER_READ_BIT;
  if ((flags & FrameGraphAccess::k_transfer_write) != 0)
    out |= VK_ACCESS_TRANSFER_WRITE_BIT;
  if ((flags & FrameGraphAccess::k_fragment_shading_rate_attachment_read) != 0)
    out |= VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR;
  return out;
}

}  // namespace

FrameGraphVulkanMapping mapFrameGraphBarrier(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape) {
  const FrameGraphBarrierSync sync =
      deriveFrameGraphBarrierSync(barrier, shape);
  FrameGraphVulkanMapping mapped{};
  mapped.is_buffer = sync.is_buffer;
  mapped.old_layout = toVkImageLayout(sync.src.layout);
  mapped.new_layout = toVkImageLayout(sync.dst.layout);
  mapped.src_stage = toVkPipelineStageFlags(sync.src.stage);
  mapped.dst_stage = toVkPipelineStageFlags(sync.dst.stage);
  mapped.src_access = toVkAccessFlags(sync.src.access);
  mapped.dst_access = toVkAccessFlags(sync.dst.access);
  return mapped;
}

FrameGraphVulkanMapping mapFrameGraphBarrier(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape,
    FrameGraphFormat format) {
  const FrameGraphBarrierSync sync =
      deriveFrameGraphBarrierSync(barrier, shape, format);
  FrameGraphVulkanMapping mapped{};
  mapped.is_buffer = sync.is_buffer;
  mapped.old_layout = toVkImageLayout(sync.src.layout);
  mapped.new_layout = toVkImageLayout(sync.dst.layout);
  mapped.src_stage = toVkPipelineStageFlags(sync.src.stage);
  mapped.dst_stage = toVkPipelineStageFlags(sync.dst.stage);
  mapped.src_access = toVkAccessFlags(sync.src.access);
  mapped.dst_access = toVkAccessFlags(sync.dst.access);
  return mapped;
}

VkPipelineStageFlags toVkPipelineStageFlagsForQueue(
    FrameGraphStageFlags flags, FrameGraphQueueKind queue,
    bool dedicated_compute_active) {
  const VkPipelineStageFlags out = toVkPipelineStageFlags(flags);
  if (dedicated_compute_active && queue == FrameGraphQueueKind::AsyncCompute) {
    return sanitizeVkStagesForCompute(out);
  }
  return out;
}

VulkanBarrierCommand buildVulkanBarrierCommand(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape,
    FrameGraphFormat format, VkImage image, VkImageAspectFlags aspect,
    uint32_t mip_levels, uint32_t array_layers, VkBuffer buffer,
    uint32_t graphics_queue_family, uint32_t compute_queue_family) {
  VulkanBarrierCommand cmd{};
  const bool is_qfot =
      (barrier.qfot != FrameGraphQfotKind::None) &&
      (graphics_queue_family != VK_QUEUE_FAMILY_IGNORED) &&
      (compute_queue_family != VK_QUEUE_FAMILY_IGNORED) &&
      (graphics_queue_family != compute_queue_family);
  // If a graph compiled with QFOT barriers is ever recorded on a fallback
  // device (!is_qfot), suppress the Release half and let the Acquire half emit
  // a single intra-queue barrier with restored source sync state (P1-4).
  if (!is_qfot && barrier.qfot == FrameGraphQfotKind::Release) {
    cmd.should_emit = false;
    return cmd;
  }

  FrameGraphBarrier effective_barrier = barrier;
  if (!is_qfot && barrier.qfot == FrameGraphQfotKind::Acquire) {
    effective_barrier.qfot = FrameGraphQfotKind::None;
  }
  const FrameGraphVulkanMapping mapped =
      mapFrameGraphBarrier(effective_barrier, shape, format);
  cmd.is_buffer = mapped.is_buffer;
  cmd.src_stage = mapped.src_stage;
  cmd.dst_stage = mapped.dst_stage;

  const uint32_t src_qf =
      is_qfot ? ((barrier.src_queue == FrameGraphQueueKind::AsyncCompute)
                     ? compute_queue_family
                     : graphics_queue_family)
              : VK_QUEUE_FAMILY_IGNORED;
  const uint32_t dst_qf =
      is_qfot ? ((barrier.dst_queue == FrameGraphQueueKind::AsyncCompute)
                     ? compute_queue_family
                     : graphics_queue_family)
              : VK_QUEUE_FAMILY_IGNORED;

  const bool is_release = is_qfot && barrier.qfot == FrameGraphQfotKind::Release;
  const bool is_acquire = is_qfot && barrier.qfot == FrameGraphQfotKind::Acquire;
  const bool is_concurrent_cross_queue =
      !is_qfot && (barrier.qfot == FrameGraphQfotKind::None) &&
      (graphics_queue_family != VK_QUEUE_FAMILY_IGNORED) &&
      (compute_queue_family != VK_QUEUE_FAMILY_IGNORED) &&
      (graphics_queue_family != compute_queue_family) &&
      (barrier.src_queue != barrier.dst_queue);

  if (is_release) {
    cmd.dst_stage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    if (barrier.src_queue == FrameGraphQueueKind::AsyncCompute) {
      cmd.src_stage = sanitizeVkStagesForCompute(cmd.src_stage);
    }
  } else if (is_acquire) {
    if (barrier.dst_queue == FrameGraphQueueKind::AsyncCompute) {
      cmd.dst_stage = sanitizeVkStagesForCompute(cmd.dst_stage);
    }
    // Match the semaphore wait dstStageMask so the Acquire layout transition
    // executes after the cross-queue timeline semaphore wait completes.
    cmd.src_stage = cmd.dst_stage;
  } else if (is_concurrent_cross_queue) {
    if (barrier.dst_queue == FrameGraphQueueKind::AsyncCompute) {
      cmd.dst_stage = sanitizeVkStagesForCompute(cmd.dst_stage);
    }
    // The cross-queue timeline semaphore already orders producer writes before
    // this queue's dst_stage; keep src_stage on the active queue so Compute
    // never sees Graphics stage bits.
    cmd.src_stage = cmd.dst_stage;
  } else if (graphics_queue_family != VK_QUEUE_FAMILY_IGNORED &&
             compute_queue_family != VK_QUEUE_FAMILY_IGNORED &&
             graphics_queue_family != compute_queue_family &&
             barrier.src_queue == FrameGraphQueueKind::AsyncCompute &&
             barrier.dst_queue == FrameGraphQueueKind::AsyncCompute) {
    cmd.src_stage = sanitizeVkStagesForCompute(cmd.src_stage);
    cmd.dst_stage = sanitizeVkStagesForCompute(cmd.dst_stage);
  }

  if (mapped.is_buffer) {
    const bool is_read_read =
        !barrier.aliasing && !barrier.from.undefined &&
        barrier.from.access == FrameGraphAccessKind::Read &&
        barrier.to.access == FrameGraphAccessKind::Read;
    if (!is_qfot && is_read_read && barrier.from.usage == barrier.to.usage) {
      cmd.should_emit = false;
      return cmd;
    }
    cmd.buffer_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    cmd.buffer_barrier.srcAccessMask =
        (is_acquire || is_concurrent_cross_queue || is_read_read)
            ? 0u
            : mapped.src_access;
    cmd.buffer_barrier.dstAccessMask = is_release ? 0u : mapped.dst_access;
    cmd.buffer_barrier.srcQueueFamilyIndex = src_qf;
    cmd.buffer_barrier.dstQueueFamilyIndex = dst_qf;
    cmd.buffer_barrier.buffer = buffer;
    cmd.buffer_barrier.offset = 0;
    cmd.buffer_barrier.size = VK_WHOLE_SIZE;
    cmd.should_emit = true;
    return cmd;
  }

  const bool is_read_read =
      !barrier.aliasing && !barrier.from.undefined &&
      barrier.from.access == FrameGraphAccessKind::Read &&
      barrier.to.access == FrameGraphAccessKind::Read;
  if (!is_qfot && is_read_read && barrier.from.usage == barrier.to.usage &&
      mapped.old_layout == mapped.new_layout) {
    cmd.should_emit = false;
    return cmd;
  }

  VkAccessFlags dst_access = is_release ? 0u : mapped.dst_access;
  if (!is_release) {
    if (mapped.new_layout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
        (dst_access & VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) != 0 &&
        mapped.old_layout != VK_IMAGE_LAYOUT_UNDEFINED) {
      dst_access |= VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
    }
    if (mapped.new_layout ==
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL &&
        (dst_access & VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT) != 0 &&
        mapped.old_layout != VK_IMAGE_LAYOUT_UNDEFINED) {
      dst_access |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    }
  }

  cmd.image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  cmd.image_barrier.srcAccessMask =
      (is_acquire || is_concurrent_cross_queue || is_read_read)
          ? 0u
          : mapped.src_access;
  cmd.image_barrier.dstAccessMask = dst_access;
  cmd.image_barrier.oldLayout = mapped.old_layout;
  cmd.image_barrier.newLayout = mapped.new_layout;
  cmd.image_barrier.srcQueueFamilyIndex = src_qf;
  cmd.image_barrier.dstQueueFamilyIndex = dst_qf;
  cmd.image_barrier.image = image;
  cmd.image_barrier.subresourceRange.aspectMask = aspect;
  cmd.image_barrier.subresourceRange.baseMipLevel = 0;
  cmd.image_barrier.subresourceRange.levelCount =
      mip_levels > 0u ? mip_levels : 1u;
  cmd.image_barrier.subresourceRange.baseArrayLayer = 0;
  cmd.image_barrier.subresourceRange.layerCount =
      array_layers > 0u ? array_layers : 1u;
  cmd.should_emit = true;
  return cmd;
}

void VulkanFrameGraphRecorder::bind(FrameGraph* graph,
                                    VkCommandBuffer command_buffer,
                                    FrameGraphQueueKind active_queue,
                                    uint32_t graphics_queue_family,
                                    uint32_t compute_queue_family,
                                    bool dedicated_compute_active) {
  m_graph = graph;
  m_command_buffer = command_buffer;
  m_active_queue = active_queue;
  m_graphics_queue_family = graphics_queue_family;
  m_compute_queue_family = compute_queue_family;
  m_dedicated_compute_active = dedicated_compute_active;
}

void VulkanFrameGraphRecorder::pipelineBarrier(
    const FrameGraphBarrier& barrier) {
  if (m_graph == nullptr || m_command_buffer == VK_NULL_HANDLE) {
    LOG_FATAL("[VulkanFrameGraphRecorder] pipelineBarrier without bind");
  }

  const FrameGraphResourceShape shape = m_graph->resourceShape(barrier.resource);
  const FrameGraphResourceDesc desc = m_graph->resourceDesc(barrier.resource);

  if (shape == FrameGraphResourceShape::Buffer) {
    rhi::IGpuBuffer* buffer = m_graph->resolvedBuffer(barrier.resource);
    auto* vk_buf = static_cast<IVulkanGpuBuffer*>(buffer);
    const VkBuffer vk_buffer =
        vk_buf != nullptr ? vk_buf->vkBuffer() : VK_NULL_HANDLE;
    if (vk_buffer == VK_NULL_HANDLE) {
      LOG_FATAL(
          "[VulkanFrameGraphRecorder] buffer barrier missing VkBuffer "
          "(handle {})",
          barrier.resource.index);
    }
    const VulkanBarrierCommand cmd = buildVulkanBarrierCommand(
        barrier, shape, desc.format, VK_NULL_HANDLE, 0, 1u, 1u, vk_buffer,
        m_graphics_queue_family, m_compute_queue_family);
    if (!cmd.should_emit) {
      return;
    }
    vkCmdPipelineBarrier(m_command_buffer, cmd.src_stage, cmd.dst_stage, 0, 0,
                         nullptr, 1, &cmd.buffer_barrier, 0, nullptr);
    return;
  }

  const FrameGraphVulkanMapping mapped =
      mapFrameGraphBarrier(barrier, shape, desc.format);
  if (mapped.new_layout == VK_IMAGE_LAYOUT_UNDEFINED) {
    LOG_FATAL(
        "[VulkanFrameGraphRecorder] texture barrier resolved to "
        "VK_IMAGE_LAYOUT_UNDEFINED newLayout (handle {}, usage {})",
        barrier.resource.index, static_cast<int>(barrier.to.usage));
  }

  rhi::IGpuTexture* texture = m_graph->resolvedTexture(barrier.resource);
  auto* vk_tex = static_cast<IVulkanGpuTexture*>(texture);
  const VkImage image = vk_tex != nullptr ? vk_tex->vkImage() : VK_NULL_HANDLE;
  if (image == VK_NULL_HANDLE) {
    LOG_FATAL(
        "[VulkanFrameGraphRecorder] texture barrier missing VkImage "
        "(handle {})",
        barrier.resource.index);
  }
  const VulkanBarrierCommand cmd = buildVulkanBarrierCommand(
      barrier, shape, desc.format, image, vk_tex->aspectMask(),
      vk_tex->mipLevels(), vk_tex->arrayLayers(), VK_NULL_HANDLE,
      m_graphics_queue_family, m_compute_queue_family);
  if (!cmd.should_emit) {
    return;
  }
  vkCmdPipelineBarrier(m_command_buffer, cmd.src_stage, cmd.dst_stage, 0, 0,
                       nullptr, 0, nullptr, 1, &cmd.image_barrier);
}

}  // namespace Blunder::vulkan_backend
