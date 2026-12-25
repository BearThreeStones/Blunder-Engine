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
  return out;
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

VulkanBarrierCommand buildVulkanBarrierCommand(
    const FrameGraphBarrier& barrier, FrameGraphResourceShape shape,
    FrameGraphFormat format, VkImage image, VkImageAspectFlags aspect,
    uint32_t mip_levels, uint32_t array_layers, VkBuffer buffer) {
  const FrameGraphVulkanMapping mapped =
      mapFrameGraphBarrier(barrier, shape, format);
  VulkanBarrierCommand cmd{};
  cmd.is_buffer = mapped.is_buffer;
  cmd.src_stage = mapped.src_stage;
  cmd.dst_stage = mapped.dst_stage;

  if (mapped.is_buffer) {
    const bool is_read_read =
        !barrier.aliasing && !barrier.from.undefined &&
        barrier.from.access == FrameGraphAccessKind::Read &&
        barrier.to.access == FrameGraphAccessKind::Read;
    if (is_read_read && barrier.from.usage == barrier.to.usage) {
      cmd.should_emit = false;
      return cmd;
    }
    cmd.buffer_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    cmd.buffer_barrier.srcAccessMask = is_read_read ? 0u : mapped.src_access;
    cmd.buffer_barrier.dstAccessMask = mapped.dst_access;
    cmd.buffer_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    cmd.buffer_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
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
  if (is_read_read && barrier.from.usage == barrier.to.usage &&
      mapped.old_layout == mapped.new_layout) {
    cmd.should_emit = false;
    return cmd;
  }

  VkAccessFlags dst_access = mapped.dst_access;
  if (mapped.new_layout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
      (dst_access & VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) != 0 &&
      mapped.old_layout != VK_IMAGE_LAYOUT_UNDEFINED) {
    dst_access |= VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
  }
  if (mapped.new_layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL &&
      (dst_access & VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT) != 0 &&
      mapped.old_layout != VK_IMAGE_LAYOUT_UNDEFINED) {
    dst_access |= VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
  }

  cmd.image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  cmd.image_barrier.srcAccessMask = is_read_read ? 0u : mapped.src_access;
  cmd.image_barrier.dstAccessMask = dst_access;
  cmd.image_barrier.oldLayout = mapped.old_layout;
  cmd.image_barrier.newLayout = mapped.new_layout;
  cmd.image_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  cmd.image_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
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
                                    VkCommandBuffer command_buffer) {
  m_graph = graph;
  m_command_buffer = command_buffer;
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
        barrier, shape, desc.format, VK_NULL_HANDLE, 0, 1u, 1u, vk_buffer);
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
      vk_tex->mipLevels(), vk_tex->arrayLayers(), VK_NULL_HANDLE);
  if (!cmd.should_emit) {
    return;
  }
  vkCmdPipelineBarrier(m_command_buffer, cmd.src_stage, cmd.dst_stage, 0, 0,
                       nullptr, 0, nullptr, 1, &cmd.image_barrier);
}

}  // namespace Blunder::vulkan_backend
