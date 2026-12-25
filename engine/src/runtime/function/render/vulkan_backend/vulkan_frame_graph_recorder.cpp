#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_image.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/function/render/vulkan_backend/vulkan_gpu_buffer.h"
#include "runtime/function/render/vulkan_backend/vulkan_gpu_texture.h"
#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_texture.h"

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
  const FrameGraphVulkanMapping mapped = mapFrameGraphBarrier(barrier, shape);

  if (mapped.is_buffer) {
    rhi::IGpuBuffer* buffer = m_graph->resolvedBuffer(barrier.resource);
    auto* gpu = static_cast<VulkanGpuBuffer*>(buffer);
    VkBuffer vk_buffer =
        (gpu != nullptr && gpu->nativeBuffer() != nullptr)
            ? gpu->nativeBuffer()->getBuffer()
            : VK_NULL_HANDLE;
    if (vk_buffer == VK_NULL_HANDLE) {
      LOG_FATAL(
          "[VulkanFrameGraphRecorder] buffer barrier missing VkBuffer "
          "(handle {})",
          barrier.resource.index);
    }
    VkBufferMemoryBarrier buffer_barrier{};
    buffer_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    buffer_barrier.srcAccessMask = mapped.src_access;
    buffer_barrier.dstAccessMask = mapped.dst_access;
    buffer_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    buffer_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    buffer_barrier.buffer = vk_buffer;
    buffer_barrier.offset = 0;
    buffer_barrier.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(m_command_buffer, mapped.src_stage, mapped.dst_stage,
                         0, 0, nullptr, 1, &buffer_barrier, 0, nullptr);
    return;
  }

  if (mapped.new_layout == VK_IMAGE_LAYOUT_UNDEFINED) {
    LOG_FATAL(
        "[VulkanFrameGraphRecorder] texture barrier resolved to "
        "VK_IMAGE_LAYOUT_UNDEFINED newLayout (handle {}, usage {})",
        barrier.resource.index, static_cast<int>(barrier.to.usage));
  }

  rhi::IGpuTexture* texture = m_graph->resolvedTexture(barrier.resource);
  VkImage image = VK_NULL_HANDLE;
  VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
  if (m_graph->resourceKind(barrier.resource) ==
      FrameGraphResourceKind::External) {
    auto* imported = static_cast<VulkanImportedGpuTexture*>(texture);
    if (imported != nullptr) {
      image = imported->vkImage();
      aspect = imported->aspectMask();
    }
  } else if (texture != nullptr) {
    auto* gpu = static_cast<VulkanGpuTexture*>(texture);
    if (gpu != nullptr && gpu->nativeTexture() != nullptr) {
      const VulkanImage& native = gpu->nativeTexture()->getImage();
      image = native.getImage();
      aspect = native.getAspectMask();
    }
  }
  if (image == VK_NULL_HANDLE) {
    LOG_FATAL(
        "[VulkanFrameGraphRecorder] texture barrier missing VkImage "
        "(handle {})",
        barrier.resource.index);
  }

  VkImageMemoryBarrier image_barrier{};
  image_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  image_barrier.srcAccessMask = mapped.src_access;
  image_barrier.dstAccessMask = mapped.dst_access;
  image_barrier.oldLayout = mapped.old_layout;
  image_barrier.newLayout = mapped.new_layout;
  image_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  image_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  image_barrier.image = image;
  image_barrier.subresourceRange.aspectMask = aspect;
  image_barrier.subresourceRange.baseMipLevel = 0;
  image_barrier.subresourceRange.levelCount = 1;
  image_barrier.subresourceRange.baseArrayLayer = 0;
  image_barrier.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(m_command_buffer, mapped.src_stage, mapped.dst_stage, 0,
                       0, nullptr, 0, nullptr, 1, &image_barrier);
}

}  // namespace Blunder::vulkan_backend
