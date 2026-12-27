#include "runtime/function/render/clustered/froxel_grid.h"
#include "runtime/function/render/deferred/deferred_render_path.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/geometric.hpp>
#include <stb_image.h>
#include <vulkan/vulkan.h>

#include "runtime/core/base/macro.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/gpu_driven/gpu_driven_renderer.h"
#include "runtime/function/render/gpu_driven/gpu_driven_types.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/rhi/rhi_desc.h"

#include "EASTL/vector.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_pass.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/shadow/shadow_map_target.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/viewport_style.h"
#include "runtime/function/render/vrs/vrs_rate.h"
#include "runtime/function/render/vulkan/bindless_texture_table.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/function/render/vulkan_backend/vulkan_command_list.h"
#include "runtime/function/render/vulkan_backend/vulkan_graphics_pipeline.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/gpu_skinning.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/light_eval.h"
#include "runtime/function/scene/paper_look.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/resource/asset/texture2d_asset.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/debug/gpu_timestamp_queries.h"
#include "runtime/function/debug/tracy_vk_instrument.h"

namespace Blunder {

namespace {

constexpr uint32_t kDeferredDescriptorFrames = VulkanSync::k_max_frames_in_flight;

GpuTimestampQueries* frameGpuQueries() {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  return timing != nullptr ? timing->gpuQueries() : nullptr;
}

#ifdef TRACY_ENABLE
TracyVkCtx frameTracyVk() {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  return timing != nullptr ? timing->tracyVk() : nullptr;
}
#endif

uint64_t hashMixU64(uint64_t hash, uint64_t value) {
  hash ^= value;
  hash *= 1099511628211ull;
  return hash;
}

uint64_t hashFloatBitsU64(uint64_t hash, float value) {
  uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  return hashMixU64(hash, bits);
}

VkDescriptorType descriptorType(ShaderDescriptorKind kind) {
  switch (kind) {
    case ShaderDescriptorKind::UniformBuffer:
      return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case ShaderDescriptorKind::SampledImage:
      return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case ShaderDescriptorKind::Sampler:
      return VK_DESCRIPTOR_TYPE_SAMPLER;
    case ShaderDescriptorKind::StorageBuffer:
      return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    case ShaderDescriptorKind::StorageImage:
      return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
  }
  return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
}

void cmdBufferBarrier(VkCommandBuffer cmd, VkBuffer buffer, VkAccessFlags src,
                      VkAccessFlags dst, VkPipelineStageFlags src_stage,
                      VkPipelineStageFlags dst_stage) {
  if (buffer == VK_NULL_HANDLE) {
    return;
  }
  VkBufferMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  barrier.srcAccessMask = src;
  barrier.dstAccessMask = dst;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer = buffer;
  barrier.offset = 0;
  barrier.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, nullptr, 1, &barrier, 0,
                       nullptr);
}

void cmdImageBarrier(VkCommandBuffer cmd, VkImage image, VkImageLayout old_layout,
                     VkImageLayout new_layout, VkAccessFlags src,
                     VkAccessFlags dst, VkPipelineStageFlags src_stage,
                     VkPipelineStageFlags dst_stage) {
  if (cmd == VK_NULL_HANDLE || image == VK_NULL_HANDLE) {
    return;
  }
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcAccessMask = src;
  barrier.dstAccessMask = dst;
  barrier.oldLayout = old_layout;
  barrier.newLayout = new_layout;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image;
  barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  barrier.subresourceRange.levelCount = 1;
  barrier.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, nullptr, 0, nullptr, 1,
                       &barrier);
}

bool editorVrsForcedOff() {
  const char* env = std::getenv("BLUNDER_EDITOR_VRS");
  return env != nullptr && (env[0] == '0' || env[0] == 'f' || env[0] == 'F');
}

VkPipeline createVkComputePipeline(VkDevice device, VkPipelineLayout layout,
                                   VkShaderModule module, const char* entry) {
  VkPipelineShaderStageCreateInfo stage{};
  stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  stage.module = module;
  stage.pName = entry;

  VkComputePipelineCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
  info.stage = stage;
  info.layout = layout;
  VkPipeline pipeline = VK_NULL_HANDLE;
  const VkResult result =
      vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &info, nullptr,
                               &pipeline);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] vkCreateComputePipelines failed: {}",
              static_cast<int>(result));
  }
  return pipeline;
}

uint32_t gbufferDescriptorIndex(uint32_t slot_index, uint32_t frame_index) {
  return slot_index * kDeferredDescriptorFrames + frame_index;
}

void bindViewportScissor(VkCommandBuffer cmd, uint32_t width, uint32_t height) {
  VkViewport viewport{};
  viewport.width = static_cast<float>(width);
  viewport.height = static_cast<float>(height);
  viewport.maxDepth = 1.0f;
  vkCmdSetViewport(cmd, 0, 1, &viewport);

  VkRect2D scissor{};
  scissor.extent = {width, height};
  vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void fillGpuSkinPalette(const eastl::vector<glm::mat4>& joint_matrices,
                        GpuSkinPaletteData& out_palette) {
  for (uint32_t i = 0; i < k_max_gpu_skin_joints; ++i) {
    out_palette.joint_matrices[i] = glm::mat4(1.0f);
  }
  const uint32_t copy_count = static_cast<uint32_t>(
      std::min(joint_matrices.size(), static_cast<size_t>(k_max_gpu_skin_joints)));
  for (uint32_t i = 0; i < copy_count; ++i) {
    out_palette.joint_matrices[i] = joint_matrices[i];
  }
}

VkFormat pickDeferredReceiverFormat(VkPhysicalDevice physical_device) {
  const VkFormat candidates[] = {VK_FORMAT_R32_UINT, VK_FORMAT_R16_UINT};
  const VkFormatFeatureFlags needed =
      VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
      VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
  for (VkFormat format : candidates) {
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(physical_device, format, &props);
    if ((props.optimalTilingFeatures & needed) == needed) {
      return format;
    }
  }
  LOG_FATAL(
      "[DeferredRenderPath] no UINT receiver format with color attachment + "
      "sampled image");
  return VK_FORMAT_R32_UINT;
}

void createColorImage(VulkanContext* context, VulkanAllocator* allocator,
                      uint32_t width, uint32_t height, VkFormat format,
                      const char* label, VkImage* out_image,
                      VmaAllocation* out_allocation, VkImageView* out_view) {
  VkImageCreateInfo image_info{};
  image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  image_info.imageType = VK_IMAGE_TYPE_2D;
  image_info.extent = {width, height, 1};
  image_info.mipLevels = 1;
  image_info.arrayLayers = 1;
  image_info.format = format;
  image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
  image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  image_info.usage =
      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  image_info.samples = VK_SAMPLE_COUNT_1_BIT;
  image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

  VmaAllocationCreateInfo alloc_info{};
  alloc_info.usage = VMA_MEMORY_USAGE_GPU_ONLY;

  VkResult result = vmaCreateImage(allocator->getAllocator(), &image_info,
                                   &alloc_info, out_image, out_allocation,
                                   nullptr);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] {} vmaCreateImage failed: {}", label,
              static_cast<int>(result));
  }

  VkImageViewCreateInfo view_info{};
  view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  view_info.image = *out_image;
  view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
  view_info.format = format;
  view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  view_info.subresourceRange.levelCount = 1;
  view_info.subresourceRange.layerCount = 1;
  result = vkCreateImageView(context->getDevice(), &view_info, nullptr, out_view);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] {} vkCreateImageView failed: {}", label,
              static_cast<int>(result));
  }
}

}  // namespace

DeferredRenderPath::DeferredRenderPath() = default;

DeferredRenderPath::~DeferredRenderPath() { shutdown(); }

void DeferredRenderPath::initialize(const DeferredRenderPathInit& init) {
  ASSERT(init.vk_context);
  ASSERT(init.vk_allocator);
  ASSERT(init.slang_compiler);
  ASSERT(init.offscreen);
  ASSERT(init.forward_path);

  m_vk_context = init.vk_context;
  m_vk_allocator = init.vk_allocator;
  m_slang_compiler = init.slang_compiler;
  m_offscreen = init.offscreen;
  m_forward_path = init.forward_path;
  m_shadow_map = init.shadow_map;
  m_fallback_texture = init.fallback_texture;
  m_mesh_shadows = init.mesh_shadows;
  m_sdfgi_cascade = init.sdfgi_cascade;
  m_frame_graph_managed = init.frame_graph_managed;
  m_receiver_format = pickDeferredReceiverFormat(m_vk_context->getPhysicalDevice());
  m_vrs_device = m_vk_context->fragmentShadingRateEnabled();
  m_fsr_texel = m_vk_context->fragmentShadingRateTexelSize();
  if (m_fsr_texel.width == 0) {
    m_fsr_texel.width = 1;
  }
  if (m_fsr_texel.height == 0) {
    m_fsr_texel.height = 1;
  }

  createRenderPasses();
  createPipelines();
  createWorldLutResources();
  createSdfgiFallbackResources();
  createDescriptorResources();

  const VkExtent2D extent = m_offscreen->getExtent();
  resize(extent.width, extent.height);

  LOG_INFO(
      "[DeferredRenderPath] ready: G-buffer {} planes (RGBA8 albedo+AO, RGBA8 "
      "oct-normal+metal+rough, UINT receiver format {}), light list cap {}, "
      "receiver slots {}, VRS {}",
      k_gbuffer_plane_count, static_cast<int>(m_receiver_format),
      static_cast<uint32_t>(k_max_deferred_light_list), k_max_receiver_slots,
      m_vrs_device ? 1 : 0);
}

void DeferredRenderPath::shutdown() {
  if (m_vk_context == nullptr) {
    return;
  }

  destroySlots();
  destroyDescriptorResources();
  destroySdfgiFallbackResources();
  destroyWorldLutResources();
  destroyPipelines();
  destroyRenderPasses();

  m_fallback_texture = nullptr;
  m_shadow_map = nullptr;
  m_mesh_shadows = nullptr;
  m_sdfgi_cascade = nullptr;
  m_forward_path = nullptr;
  m_offscreen = nullptr;
  m_slang_compiler = nullptr;
  m_vk_allocator = nullptr;
  m_vk_context = nullptr;
  m_width = 0;
  m_height = 0;
  m_last_sdfgi_look_flag = 0.0f;
}

void DeferredRenderPath::setSdfgiCascadePass(SdfgiCascadePass* sdfgi_cascade) {
  m_sdfgi_cascade = sdfgi_cascade;
  for (auto& views : m_bound_sdfgi_probe_views) {
    views.fill(VK_NULL_HANDLE);
  }
}

void DeferredRenderPath::createRenderPasses() {
  VkDevice device = m_vk_context->getDevice();

  {
    const VkFormat plane_formats[k_gbuffer_plane_count] = {
        k_albedo_ao_format, k_normal_metal_rough_format, m_receiver_format};

    VkAttachmentDescription attachments[k_gbuffer_plane_count + 1]{};
    VkAttachmentReference color_refs[k_gbuffer_plane_count]{};
    for (uint32_t i = 0; i < k_gbuffer_plane_count; ++i) {
      attachments[i].format = plane_formats[i];
      attachments[i].samples = VK_SAMPLE_COUNT_1_BIT;
      attachments[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
      attachments[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      attachments[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
      attachments[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
      attachments[i].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      attachments[i].finalLayout = m_frame_graph_managed
                                       ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                       : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      color_refs[i].attachment = i;
      color_refs[i].layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }

    // Shared viewport offscreen depth: CLEAR here (this is the first depth
    // write of the frame); lighting and the LOAD overlay pass read it after.
    VkAttachmentDescription& depth = attachments[k_gbuffer_plane_count];
    depth.format = VK_FORMAT_D32_SFLOAT;
    depth.samples = VK_SAMPLE_COUNT_1_BIT;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depth.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depth.finalLayout = m_frame_graph_managed
                            ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                            : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    VkAttachmentReference depth_ref{};
    depth_ref.attachment = k_gbuffer_plane_count;
    depth_ref.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = k_gbuffer_plane_count;
    subpass.pColorAttachments = color_refs;
    subpass.pDepthStencilAttachment = &depth_ref;

    VkSubpassDependency dependencies[2]{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                   VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependencies[0].dstAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    dependencies[1].srcAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependencies[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    VkRenderPassCreateInfo rp_info{};
    rp_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp_info.attachmentCount = k_gbuffer_plane_count + 1;
    rp_info.pAttachments = attachments;
    rp_info.subpassCount = 1;
    rp_info.pSubpasses = &subpass;
    rp_info.dependencyCount = 2;
    rp_info.pDependencies = dependencies;

    const VkResult result =
        vkCreateRenderPass(device, &rp_info, nullptr, &m_gbuffer_render_pass);
    if (result != VK_SUCCESS) {
      LOG_FATAL("[DeferredRenderPath] G-buffer vkCreateRenderPass failed: {}",
                static_cast<int>(result));
    }

    for (uint32_t i = 0; i < k_gbuffer_plane_count; ++i) {
      attachments[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
      attachments[i].initialLayout = m_frame_graph_managed
                                         ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                         : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      attachments[i].finalLayout = m_frame_graph_managed
                                       ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                       : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.initialLayout = m_frame_graph_managed
                              ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                              : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depth.finalLayout = m_frame_graph_managed
                            ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                            : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const VkResult load_result = vkCreateRenderPass(
        device, &rp_info, nullptr, &m_gbuffer_load_render_pass);
    if (load_result != VK_SUCCESS) {
      LOG_FATAL("[DeferredRenderPath] G-buffer load vkCreateRenderPass failed: {}",
                static_cast<int>(load_result));
    }
  }

  {
    // Lighting writes the viewport offscreen color (CLEAR; the fullscreen
    // triangle covers every pixel). No depth attachment: depth is sampled.
    VkAttachmentDescription color{};
    color.format = m_offscreen->getFormat();
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = m_frame_graph_managed
                            ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                            : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference color_ref{};
    color_ref.attachment = 0;
    color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;

    VkSubpassDependency dependencies[3]{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                   VK_PIPELINE_STAGE_TRANSFER_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[0].srcAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependencies[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;
    // By-region attachment deps do not cover host-written buffers. Without
    // this, one frames-in-flight slot keeps sampling a zero page table / UBO
    // and the far half of Play toggles between lit snow and a solid shadow.
    dependencies[2].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[2].dstSubpass = 0;
    dependencies[2].srcStageMask = VK_PIPELINE_STAGE_HOST_BIT |
                                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                   VK_PIPELINE_STAGE_TRANSFER_BIT;
    dependencies[2].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[2].srcAccessMask = VK_ACCESS_HOST_WRITE_BIT |
                                    VK_ACCESS_SHADER_WRITE_BIT |
                                    VK_ACCESS_TRANSFER_WRITE_BIT;
    dependencies[2].dstAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT;
    dependencies[2].dependencyFlags = 0;
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                   VK_PIPELINE_STAGE_TRANSFER_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT |
                                    VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                                    VK_ACCESS_TRANSFER_READ_BIT;
    dependencies[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

    VkRenderPassCreateInfo rp_info{};
    rp_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp_info.attachmentCount = 1;
    rp_info.pAttachments = &color;
    rp_info.subpassCount = 1;
    rp_info.pSubpasses = &subpass;
    rp_info.dependencyCount = 3;
    rp_info.pDependencies = dependencies;

    const VkResult result =
        vkCreateRenderPass(device, &rp_info, nullptr, &m_lighting_render_pass);
    if (result != VK_SUCCESS) {
      LOG_FATAL("[DeferredRenderPath] lighting vkCreateRenderPass failed: {}",
                static_cast<int>(result));
    }

    color.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    const VkResult hdr_result =
        vkCreateRenderPass(device, &rp_info, nullptr, &m_lighting_hdr_render_pass);
    if (hdr_result != VK_SUCCESS) {
      LOG_FATAL("[DeferredRenderPath] HDR lighting vkCreateRenderPass failed: {}",
                static_cast<int>(hdr_result));
    }

    // Lit pre-fog HDR ribbon pass: LOAD HDR color + LOAD read-only depth.
    VkAttachmentDescription ribbon_attachments[2]{};
    ribbon_attachments[0].format = VK_FORMAT_R16G16B16A16_SFLOAT;
    ribbon_attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    ribbon_attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ribbon_attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ribbon_attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ribbon_attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    ribbon_attachments[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ribbon_attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    ribbon_attachments[1].format = VK_FORMAT_D32_SFLOAT;
    ribbon_attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    ribbon_attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    ribbon_attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ribbon_attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ribbon_attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    ribbon_attachments[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    ribbon_attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    VkAttachmentReference ribbon_color_ref{};
    ribbon_color_ref.attachment = 0;
    ribbon_color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference ribbon_depth_ref{};
    ribbon_depth_ref.attachment = 1;
    ribbon_depth_ref.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    VkSubpassDescription ribbon_subpass{};
    ribbon_subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    ribbon_subpass.colorAttachmentCount = 1;
    ribbon_subpass.pColorAttachments = &ribbon_color_ref;
    ribbon_subpass.pDepthStencilAttachment = &ribbon_depth_ref;

    VkSubpassDependency ribbon_deps[2]{};
    ribbon_deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    ribbon_deps[0].dstSubpass = 0;
    ribbon_deps[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                  VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    ribbon_deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    ribbon_deps[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    ribbon_deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    ribbon_deps[0].dependencyFlags = 0;

    ribbon_deps[1].srcSubpass = 0;
    ribbon_deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    ribbon_deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    ribbon_deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                  VK_PIPELINE_STAGE_TRANSFER_BIT;
    ribbon_deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    ribbon_deps[1].dstAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
    ribbon_deps[1].dependencyFlags = 0;

    VkRenderPassCreateInfo ribbon_rp_info{};
    ribbon_rp_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    ribbon_rp_info.attachmentCount = 2;
    ribbon_rp_info.pAttachments = ribbon_attachments;
    ribbon_rp_info.subpassCount = 1;
    ribbon_rp_info.pSubpasses = &ribbon_subpass;
    ribbon_rp_info.dependencyCount = 2;
    ribbon_rp_info.pDependencies = ribbon_deps;

    const VkResult ribbon_rp_result = vkCreateRenderPass(
        device, &ribbon_rp_info, nullptr, &m_hdr_ribbon_render_pass);
    if (ribbon_rp_result != VK_SUCCESS) {
      LOG_FATAL("[DeferredRenderPath] HDR ribbon vkCreateRenderPass failed: {}",
                static_cast<int>(ribbon_rp_result));
    }
  }

  if (m_vrs_device) {
    createLightingVrsRenderPass();
  }
}

void DeferredRenderPath::destroyRenderPasses() {
  if (m_vk_context == nullptr) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();
  if (m_rate_mask_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_rate_mask_render_pass, nullptr);
    m_rate_mask_render_pass = VK_NULL_HANDLE;
  }
  if (m_lighting_vrs_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_lighting_vrs_render_pass, nullptr);
    m_lighting_vrs_render_pass = VK_NULL_HANDLE;
  }
  if (m_hdr_ribbon_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_hdr_ribbon_render_pass, nullptr);
    m_hdr_ribbon_render_pass = VK_NULL_HANDLE;
  }
  if (m_lighting_hdr_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_lighting_hdr_render_pass, nullptr);
    m_lighting_hdr_render_pass = VK_NULL_HANDLE;
  }
  if (m_lighting_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_lighting_render_pass, nullptr);
    m_lighting_render_pass = VK_NULL_HANDLE;
  }
  if (m_gbuffer_load_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_gbuffer_load_render_pass, nullptr);
    m_gbuffer_load_render_pass = VK_NULL_HANDLE;
  }
  if (m_gbuffer_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_gbuffer_render_pass, nullptr);
    m_gbuffer_render_pass = VK_NULL_HANDLE;
  }
}

void DeferredRenderPath::createLightingVrsRenderPass() {
  PFN_vkCreateRenderPass2 create_rp2 = m_vk_context->createRenderPass2();
  if (create_rp2 == nullptr) {
    m_vrs_device = false;
    return;
  }
  VkDevice device = m_vk_context->getDevice();

  VkAttachmentDescription2 attachments[2]{};
  attachments[0].sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
  attachments[0].format = m_offscreen->getFormat();
  attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
  attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  attachments[0].finalLayout = m_frame_graph_managed
                                   ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                   : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

  attachments[1].sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
  attachments[1].format = VK_FORMAT_R8_UINT;
  attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
  attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  attachments[1].initialLayout =
      VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
  attachments[1].finalLayout =
      VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;

  VkAttachmentReference2 color_ref{};
  color_ref.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
  color_ref.attachment = 0;
  color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

  VkAttachmentReference2 fsr_ref{};
  fsr_ref.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
  fsr_ref.attachment = 1;
  fsr_ref.layout = VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;

  VkFragmentShadingRateAttachmentInfoKHR fsr_info{};
  fsr_info.sType = VK_STRUCTURE_TYPE_FRAGMENT_SHADING_RATE_ATTACHMENT_INFO_KHR;
  fsr_info.pFragmentShadingRateAttachment = &fsr_ref;
  fsr_info.shadingRateAttachmentTexelSize = m_fsr_texel;

  VkSubpassDescription2 subpass{};
  subpass.sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2;
  subpass.pNext = &fsr_info;
  subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  subpass.colorAttachmentCount = 1;
  subpass.pColorAttachments = &color_ref;

  VkSubpassDependency2 dependencies[3]{};
  dependencies[0].sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
  dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
  dependencies[0].dstSubpass = 0;
  dependencies[0].srcStageMask =
      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT |
      VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
  dependencies[0].dstStageMask =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
      VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
  dependencies[0].srcAccessMask =
      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT |
      VK_ACCESS_TRANSFER_READ_BIT |
      VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR;
  dependencies[0].dstAccessMask =
      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
      VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR;
  dependencies[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;
  dependencies[2].sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
  dependencies[2].srcSubpass = VK_SUBPASS_EXTERNAL;
  dependencies[2].dstSubpass = 0;
  dependencies[2].srcStageMask = VK_PIPELINE_STAGE_HOST_BIT |
                                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                 VK_PIPELINE_STAGE_TRANSFER_BIT;
  dependencies[2].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  dependencies[2].srcAccessMask = VK_ACCESS_HOST_WRITE_BIT |
                                  VK_ACCESS_SHADER_WRITE_BIT |
                                  VK_ACCESS_TRANSFER_WRITE_BIT;
  dependencies[2].dstAccessMask =
      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT;
  dependencies[2].dependencyFlags = 0;
  dependencies[1].sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
  dependencies[1].srcSubpass = 0;
  dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
  dependencies[1].srcStageMask =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
      VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
  dependencies[1].dstStageMask =
      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
      VK_PIPELINE_STAGE_TRANSFER_BIT;
  dependencies[1].srcAccessMask =
      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
      VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR;
  dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT |
                                  VK_ACCESS_SHADER_WRITE_BIT |
                                  VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                                  VK_ACCESS_TRANSFER_READ_BIT;
  dependencies[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

  VkRenderPassCreateInfo2 rp_info{};
  rp_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2;
  rp_info.attachmentCount = 2;
  rp_info.pAttachments = attachments;
  rp_info.subpassCount = 1;
  rp_info.pSubpasses = &subpass;
  rp_info.dependencyCount = 3;
  rp_info.pDependencies = dependencies;

  const VkResult result =
      create_rp2(device, &rp_info, nullptr, &m_lighting_vrs_render_pass);
  if (result != VK_SUCCESS) {
    LOG_WARN(
        "[DeferredRenderPath] lighting VRS vkCreateRenderPass2 failed ({}); "
        "lighting stays 1×1",
        static_cast<int>(result));
    m_lighting_vrs_render_pass = VK_NULL_HANDLE;
    teardownAttachmentVrs();
    return;
  }

  VkAttachmentDescription mask_color{};
  mask_color.format = m_offscreen->getFormat();
  mask_color.samples = VK_SAMPLE_COUNT_1_BIT;
  mask_color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
  mask_color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  mask_color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  mask_color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  mask_color.initialLayout = m_frame_graph_managed
                                 ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                 : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  mask_color.finalLayout = m_frame_graph_managed
                               ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                               : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VkAttachmentReference mask_ref{};
  mask_ref.attachment = 0;
  mask_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  VkSubpassDescription mask_subpass{};
  mask_subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  mask_subpass.colorAttachmentCount = 1;
  mask_subpass.pColorAttachments = &mask_ref;
  VkSubpassDependency mask_deps[2]{};
  mask_deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
  mask_deps[0].dstSubpass = 0;
  mask_deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  mask_deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  mask_deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
  mask_deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  mask_deps[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;
  mask_deps[1].srcSubpass = 0;
  mask_deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
  mask_deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  mask_deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                              VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_TRANSFER_BIT;
  mask_deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  mask_deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT |
                               VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                               VK_ACCESS_TRANSFER_READ_BIT;
  mask_deps[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;
  VkRenderPassCreateInfo mask_info{};
  mask_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
  mask_info.attachmentCount = 1;
  mask_info.pAttachments = &mask_color;
  mask_info.subpassCount = 1;
  mask_info.pSubpasses = &mask_subpass;
  mask_info.dependencyCount = 2;
  mask_info.pDependencies = mask_deps;
  const VkResult mask_result =
      vkCreateRenderPass(device, &mask_info, nullptr, &m_rate_mask_render_pass);
  if (mask_result != VK_SUCCESS) {
    LOG_WARN(
        "[DeferredRenderPath] VRS mask vkCreateRenderPass failed ({}); lighting "
        "stays 1×1",
        static_cast<int>(mask_result));
    m_rate_mask_render_pass = VK_NULL_HANDLE;
    teardownAttachmentVrs();
    return;
  }
}

void DeferredRenderPath::teardownAttachmentVrs() {
  if (m_vk_context != nullptr) {
    VkDevice device = m_vk_context->getDevice();
    for (uint32_t slot = 0; slot < OffscreenRenderTarget::k_buffer_count; ++slot) {
      GBufferSlot& data = m_slots[slot];
      if (data.lighting_vrs_framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(device, data.lighting_vrs_framebuffer, nullptr);
        data.lighting_vrs_framebuffer = VK_NULL_HANDLE;
      }
    }
    for (uint32_t slot = 0; slot < OffscreenRenderTarget::k_buffer_count; ++slot) {
      GBufferSlot& data = m_slots[slot];
      if (data.rate_view != VK_NULL_HANDLE) {
        vkDestroyImageView(device, data.rate_view, nullptr);
        data.rate_view = VK_NULL_HANDLE;
      }
      if (data.rate_image != VK_NULL_HANDLE && m_vk_allocator != nullptr) {
        vmaDestroyImage(m_vk_allocator->getAllocator(), data.rate_image,
                        data.rate_allocation);
        data.rate_image = VK_NULL_HANDLE;
        data.rate_allocation = VK_NULL_HANDLE;
      }
    }
  }
  if (m_rate_mask_pipeline) {
    m_rate_mask_pipeline->shutdown();
    m_rate_mask_pipeline.reset();
  }
  if (m_lighting_vrs_pipeline) {
    m_lighting_vrs_pipeline->shutdown();
    m_lighting_vrs_pipeline.reset();
  }
  destroyVrsSobelPipeline();
  if (m_vk_context != nullptr) {
    VkDevice device = m_vk_context->getDevice();
    if (m_rate_mask_render_pass != VK_NULL_HANDLE) {
      vkDestroyRenderPass(device, m_rate_mask_render_pass, nullptr);
      m_rate_mask_render_pass = VK_NULL_HANDLE;
    }
    if (m_lighting_vrs_render_pass != VK_NULL_HANDLE) {
      vkDestroyRenderPass(device, m_lighting_vrs_render_pass, nullptr);
      m_lighting_vrs_render_pass = VK_NULL_HANDLE;
    }
  }
  m_vrs_device = false;
}

void DeferredRenderPath::createPipelines() {
  ASSERT(m_gbuffer_render_pass != VK_NULL_HANDLE);
  ASSERT(m_lighting_render_pass != VK_NULL_HANDLE);

  // Exact-match Shader resource layout: VulkanPipeline LOG_FATALs when the
  // extracted bindings differ from these record-path expectations.
  rhi::GraphicsPipelineDesc gbuffer_desc{};
  gbuffer_desc.shader_path = "engine/shaders/gbuffer.slang";
  gbuffer_desc.enable_vertex_input = true;
  gbuffer_desc.cull_mode = rhi::CullMode::None;
  gbuffer_desc.enable_depth_test = true;
  gbuffer_desc.enable_depth_write = true;
  gbuffer_desc.color_attachment_count = k_gbuffer_plane_count;
  fillGBufferExpectedBindings(gbuffer_desc.expected_descriptor_bindings,
                              gbuffer_desc.expected_descriptor_sets,
                              &gbuffer_desc.expected_descriptor_binding_count,
                              false, gbuffer_desc.expected_descriptor_kinds);
  m_gbuffer_pipeline =
      eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_gbuffer_pipeline->bind(m_vk_context, m_slang_compiler);
  m_gbuffer_pipeline->initializeWithRenderPass(m_gbuffer_render_pass,
                                               gbuffer_desc);

  rhi::GraphicsPipelineDesc skinned_desc = gbuffer_desc;
  skinned_desc.shader_path = "engine/shaders/gbuffer_skinned.slang";
  skinned_desc.enable_skinned_vertex_input = true;
  fillGBufferExpectedBindings(skinned_desc.expected_descriptor_bindings,
                              skinned_desc.expected_descriptor_sets,
                              &skinned_desc.expected_descriptor_binding_count,
                              true, skinned_desc.expected_descriptor_kinds);
  m_skinned_gbuffer_pipeline =
      eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_skinned_gbuffer_pipeline->bind(m_vk_context, m_slang_compiler);
  m_skinned_gbuffer_pipeline->initializeWithRenderPass(m_gbuffer_render_pass,
                                                       skinned_desc);

  rhi::GraphicsPipelineDesc lighting_desc{};
  lighting_desc.shader_path = "engine/shaders/deferred_lighting.slang";
  lighting_desc.enable_vertex_input = false;
  lighting_desc.cull_mode = rhi::CullMode::None;
  lighting_desc.enable_depth_test = false;
  lighting_desc.enable_depth_write = false;
  lighting_desc.color_attachment_count = 1;
  fillDeferredLightingExpectedBindings(
      lighting_desc.expected_descriptor_bindings,
      lighting_desc.expected_descriptor_sets,
      &lighting_desc.expected_descriptor_binding_count,
      lighting_desc.expected_descriptor_kinds);
  m_lighting_pipeline =
      eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_lighting_pipeline->bind(m_vk_context, m_slang_compiler);
  m_lighting_pipeline->initializeWithRenderPass(m_lighting_render_pass,
                                                lighting_desc);
  if (m_lighting_pipeline->nativePipeline()->usesBindlessTextureTable()) {
    LOG_FATAL(
        "[DeferredRenderPath] deferred_lighting.slang must not bind the "
        "Bindless texture table");
  }
  if (m_lighting_hdr_render_pass != VK_NULL_HANDLE) {
    rhi::GraphicsPipelineDesc lighting_hdr_desc = lighting_desc;
    lighting_hdr_desc.shared_descriptor_set_layout = reinterpret_cast<uint64_t>(
        m_lighting_pipeline->nativePipeline()->getDescriptorSetLayout());
    m_lighting_hdr_pipeline =
        eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
    m_lighting_hdr_pipeline->bind(m_vk_context, m_slang_compiler);
    m_lighting_hdr_pipeline->initializeWithRenderPass(m_lighting_hdr_render_pass,
                                                      lighting_hdr_desc);
  }
  if (m_hdr_ribbon_render_pass != VK_NULL_HANDLE) {
    rhi::GraphicsPipelineDesc ribbon_desc{};
    ribbon_desc.shader_path = "engine/shaders/line3d_ribbon_lit.slang";
    ribbon_desc.enable_vertex_input = false;
    ribbon_desc.topology = rhi::PrimitiveTopology::TriangleList;
    ribbon_desc.cull_mode = rhi::CullMode::None;
    ribbon_desc.enable_blend = true;
    ribbon_desc.enable_depth_test = true;
    ribbon_desc.enable_depth_write = false;
    ribbon_desc.depth_compare_op = rhi::CompareOp::LessOrEqual;
    ribbon_desc.color_attachment_count = 1;
    ribbon_desc.expected_descriptor_binding_count = 2;
    ribbon_desc.expected_descriptor_bindings[0] = 0;
    ribbon_desc.expected_descriptor_bindings[1] = 1;
    ribbon_desc.expected_descriptor_kinds[0] = ShaderDescriptorKind::UniformBuffer;
    ribbon_desc.expected_descriptor_kinds[1] = ShaderDescriptorKind::StorageBuffer;
    m_lit_ribbon_pipeline =
        eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
    m_lit_ribbon_pipeline->bind(m_vk_context, m_slang_compiler);
    m_lit_ribbon_pipeline->initializeWithRenderPass(m_hdr_ribbon_render_pass,
                                                    ribbon_desc);
    createHdrRibbonResources();
  }
  if (m_lighting_vrs_render_pass != VK_NULL_HANDLE) {
    rhi::GraphicsPipelineDesc lighting_vrs_desc = lighting_desc;
    lighting_vrs_desc.enable_fragment_shading_rate = true;
    lighting_vrs_desc.shared_descriptor_set_layout = reinterpret_cast<uint64_t>(
        m_lighting_pipeline->nativePipeline()->getDescriptorSetLayout());
    m_lighting_vrs_pipeline =
        eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
    m_lighting_vrs_pipeline->bind(m_vk_context, m_slang_compiler);
    m_lighting_vrs_pipeline->initializeWithRenderPass(m_lighting_vrs_render_pass,
                                                      lighting_vrs_desc);
  }
  if (m_rate_mask_render_pass != VK_NULL_HANDLE) {
    rhi::GraphicsPipelineDesc mask_desc{};
    mask_desc.shader_path = "engine/shaders/vrs_rate_mask.slang";
    mask_desc.enable_vertex_input = false;
    mask_desc.cull_mode = rhi::CullMode::None;
    mask_desc.enable_depth_test = false;
    mask_desc.enable_depth_write = false;
    mask_desc.color_attachment_count = 1;
    fillVrsRateMaskExpectedBindings(
        mask_desc.expected_descriptor_bindings, mask_desc.expected_descriptor_sets,
        &mask_desc.expected_descriptor_binding_count,
        mask_desc.expected_descriptor_kinds);
    m_rate_mask_pipeline =
        eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
    m_rate_mask_pipeline->bind(m_vk_context, m_slang_compiler);
    m_rate_mask_pipeline->initializeWithRenderPass(m_rate_mask_render_pass,
                                                   mask_desc);
    if (m_rate_mask_pipeline->nativePipeline()->usesBindlessTextureTable()) {
      LOG_FATAL(
          "[DeferredRenderPath] vrs_rate_mask.slang must not bind the Bindless "
          "texture table");
    }
  }
  createFroxelFillPipeline();
  if (m_vrs_device) {
    createVrsSobelPipeline();
  }
}

void DeferredRenderPath::destroyPipelines() {
  destroyVrsSobelPipeline();
  destroyFroxelFillPipeline();
  if (m_rate_mask_pipeline) {
    m_rate_mask_pipeline->shutdown();
    m_rate_mask_pipeline.reset();
  }
  if (m_lighting_vrs_pipeline) {
    m_lighting_vrs_pipeline->shutdown();
    m_lighting_vrs_pipeline.reset();
  }
  destroyHdrRibbonResources();
  if (m_lit_ribbon_pipeline) {
    m_lit_ribbon_pipeline->shutdown();
    m_lit_ribbon_pipeline.reset();
  }
  if (m_lighting_hdr_pipeline) {
    m_lighting_hdr_pipeline->shutdown();
    m_lighting_hdr_pipeline.reset();
  }
  if (m_lighting_pipeline) {
    m_lighting_pipeline->shutdown();
    m_lighting_pipeline.reset();
  }
  if (m_skinned_gbuffer_pipeline) {
    m_skinned_gbuffer_pipeline->shutdown();
    m_skinned_gbuffer_pipeline.reset();
  }
  if (m_gbuffer_pipeline) {
    m_gbuffer_pipeline->shutdown();
    m_gbuffer_pipeline.reset();
  }
}

void DeferredRenderPath::createDescriptorResources() {
  VkDevice device = m_vk_context->getDevice();
  const uint32_t total_slot_sets = k_max_receiver_slots * kDeferredDescriptorFrames;

  m_gbuffer_uniform_buffers.resize(total_slot_sets);
  m_skinned_gbuffer_uniform_buffers.resize(total_slot_sets);
  m_skinned_bone_palette_buffers.resize(total_slot_sets);
  for (uint32_t i = 0; i < total_slot_sets; ++i) {
    m_gbuffer_uniform_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_gbuffer_uniform_buffers[i]->create(
        m_vk_allocator, sizeof(GBufferMeshUniformData),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_skinned_gbuffer_uniform_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_skinned_gbuffer_uniform_buffers[i]->create(
        m_vk_allocator, sizeof(GBufferMeshUniformData),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_skinned_bone_palette_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_skinned_bone_palette_buffers[i]->create(
        m_vk_allocator, sizeof(GpuSkinPaletteData),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
  }
  m_lighting_uniform_buffers.resize(kDeferredDescriptorFrames);
  m_receiver_mask_buffers.resize(kDeferredDescriptorFrames);
  m_froxel_fill_ubos.resize(kDeferredDescriptorFrames);
  m_clustered_light_buffers.resize(kDeferredDescriptorFrames);
  m_froxel_overflow_buffers.resize(kDeferredDescriptorFrames);
  m_froxel_overflow_readbacks.resize(kDeferredDescriptorFrames);
  m_clustered_mask_buffers.resize(kDeferredDescriptorFrames);
  if (m_vrs_device) {
    m_vrs_sobel_ubos.resize(kDeferredDescriptorFrames);
    m_vrs_mask_ubos.resize(kDeferredDescriptorFrames);
  }
  for (uint32_t i = 0; i < kDeferredDescriptorFrames; ++i) {
    m_lighting_uniform_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_lighting_uniform_buffers[i]->create(
        m_vk_allocator, sizeof(DeferredLightingUniformData),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_receiver_mask_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_receiver_mask_buffers[i]->create(
        m_vk_allocator,
        sizeof(uint32_t) * k_gpu_driven_receiver_slot_count,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_froxel_fill_ubos[i] = eastl::make_unique<VulkanBuffer>();
    m_froxel_fill_ubos[i]->create(
        m_vk_allocator, sizeof(FroxelFillUniformData),
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_clustered_light_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_clustered_light_buffers[i]->createConcurrent(
        m_vk_allocator, sizeof(GpuSceneLight) * k_max_clustered_lights,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU,
        m_vk_context->getGraphicsQueueFamily(),
        m_vk_context->getComputeQueueFamily());
    m_froxel_overflow_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_froxel_overflow_buffers[i]->create(
        m_vk_allocator, sizeof(uint32_t),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VMA_MEMORY_USAGE_GPU_ONLY);
    m_froxel_overflow_readbacks[i] = eastl::make_unique<VulkanBuffer>();
    m_froxel_overflow_readbacks[i]->create(
        m_vk_allocator, sizeof(uint32_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VMA_MEMORY_USAGE_GPU_TO_CPU);
    const uint32_t overflow_zero = 0;
    m_froxel_overflow_readbacks[i]->upload(&overflow_zero,
                                           sizeof(overflow_zero));
    m_clustered_mask_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_clustered_mask_buffers[i]->create(
        m_vk_allocator,
        sizeof(uint32_t) * k_gpu_driven_receiver_slot_count *
            k_clustered_mask_words,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    if (m_vrs_device) {
      m_vrs_sobel_ubos[i] = eastl::make_unique<VulkanBuffer>();
      m_vrs_sobel_ubos[i]->create(m_vk_allocator, sizeof(VrsSobelUniformData),
                                  VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                  VMA_MEMORY_USAGE_CPU_TO_GPU);
      m_vrs_mask_ubos[i] = eastl::make_unique<VulkanBuffer>();
      m_vrs_mask_ubos[i]->create(m_vk_allocator, sizeof(VrsRateMaskUniformData),
                                 VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                 VMA_MEMORY_USAGE_CPU_TO_GPU);
    }
  }
  recreateFroxelGridBuffers(std::max(1u, m_width), std::max(1u, m_height));

  // static: 1 UBO; skinned: 1 UBO + 1 SSBO palette; lighting: 1 UBO; fill: 1 UBO;
  // VRS: 2 UBO. lighting images: 5 sampled + 1 sampler; lighting SSBO: 5;
  // fill SSBO: 4. Sobel: sampled color + storage rate; mask: sampled rate.
  const uint32_t vrs_sets = m_vrs_device ? kDeferredDescriptorFrames * 2u : 0u;
  VkDescriptorPoolSize pool_sizes[5]{};
  uint32_t pool_size_count = 4;
  pool_sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  pool_sizes[0].descriptorCount =
      total_slot_sets * 2u + kDeferredDescriptorFrames * 2u +
      (m_vrs_device ? kDeferredDescriptorFrames * 2u : 0u);
  pool_sizes[1].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  pool_sizes[1].descriptorCount = kDeferredDescriptorFrames * 13u +
                                  (m_vrs_device ? kDeferredDescriptorFrames * 2u : 0u);
  pool_sizes[2].type = VK_DESCRIPTOR_TYPE_SAMPLER;
  pool_sizes[2].descriptorCount = kDeferredDescriptorFrames * 2u;
  pool_sizes[3].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  pool_sizes[3].descriptorCount =
      kDeferredDescriptorFrames * 10u + total_slot_sets;
  if (m_vrs_device) {
    pool_sizes[4].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    pool_sizes[4].descriptorCount = kDeferredDescriptorFrames;
    pool_size_count = 5;
  }

  VkDescriptorPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool_info.poolSizeCount = pool_size_count;
  pool_info.pPoolSizes = pool_sizes;
  pool_info.maxSets = total_slot_sets * 2u + kDeferredDescriptorFrames * 2u + vrs_sets;
  const VkResult pool_result =
      vkCreateDescriptorPool(device, &pool_info, nullptr, &m_descriptor_pool);
  if (pool_result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] vkCreateDescriptorPool failed: {}",
              static_cast<int>(pool_result));
  }

  auto allocate_sets = [&](VkDescriptorSetLayout layout, uint32_t count,
                           VkDescriptorSet* out_sets, const char* label) {
    eastl::vector<VkDescriptorSetLayout> layouts(count, layout);
    VkDescriptorSetAllocateInfo alloc_info{};
    alloc_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc_info.descriptorPool = m_descriptor_pool;
    alloc_info.descriptorSetCount = count;
    alloc_info.pSetLayouts = layouts.data();
    const VkResult result =
        vkAllocateDescriptorSets(device, &alloc_info, out_sets);
    if (result != VK_SUCCESS) {
      LOG_FATAL("[DeferredRenderPath] {} vkAllocateDescriptorSets failed: {}",
                label, static_cast<int>(result));
    }
  };

  m_gbuffer_descriptor_sets.resize(total_slot_sets);
  allocate_sets(m_gbuffer_pipeline->nativePipeline()->getDescriptorSetLayout(),
                total_slot_sets, m_gbuffer_descriptor_sets.data(), "G-buffer");
  m_skinned_gbuffer_descriptor_sets.resize(total_slot_sets);
  allocate_sets(
      m_skinned_gbuffer_pipeline->nativePipeline()->getDescriptorSetLayout(),
      total_slot_sets, m_skinned_gbuffer_descriptor_sets.data(),
      "skinned G-buffer");
  allocate_sets(m_lighting_pipeline->nativePipeline()->getDescriptorSetLayout(),
                kDeferredDescriptorFrames, m_lighting_descriptor_sets.data(),
                "lighting");
  allocate_sets(m_froxel_fill_set_layout, kDeferredDescriptorFrames,
                m_froxel_fill_descriptor_sets.data(), "froxel fill");
  if (m_vrs_device && m_vrs_sobel_set_layout != VK_NULL_HANDLE) {
    allocate_sets(m_vrs_sobel_set_layout, kDeferredDescriptorFrames,
                  m_vrs_sobel_descriptor_sets.data(), "vrs sobel");
  }
  if (m_rate_mask_pipeline) {
    allocate_sets(m_rate_mask_pipeline->nativePipeline()->getDescriptorSetLayout(),
                  kDeferredDescriptorFrames, m_vrs_mask_descriptor_sets.data(),
                  "vrs mask");
  }

  for (uint32_t i = 0; i < total_slot_sets; ++i) {
    VkDescriptorBufferInfo mesh_info{};
    mesh_info.buffer = m_gbuffer_uniform_buffers[i]->getBuffer();
    mesh_info.range = sizeof(GBufferMeshUniformData);

    VkDescriptorBufferInfo skinned_mesh_info{};
    skinned_mesh_info.buffer = m_skinned_gbuffer_uniform_buffers[i]->getBuffer();
    skinned_mesh_info.range = sizeof(GBufferMeshUniformData);

    VkDescriptorBufferInfo bone_info{};
    bone_info.buffer = m_skinned_bone_palette_buffers[i]->getBuffer();
    bone_info.range = sizeof(GpuSkinPaletteData);

    VkWriteDescriptorSet writes[3]{};
    for (VkWriteDescriptorSet& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.descriptorCount = 1;
    }
    writes[0].dstSet = m_gbuffer_descriptor_sets[i];
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &mesh_info;
    writes[1].dstSet = m_skinned_gbuffer_descriptor_sets[i];
    writes[1].dstBinding = 0;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[1].pBufferInfo = &skinned_mesh_info;
    writes[2].dstSet = m_skinned_gbuffer_descriptor_sets[i];
    writes[2].dstBinding = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[2].pBufferInfo = &bone_info;
    vkUpdateDescriptorSets(device, 3, writes, 0, nullptr);
  }

  for (uint32_t i = 0; i < kDeferredDescriptorFrames; ++i) {
    writeFroxelDescriptors(i);
  }
}

void DeferredRenderPath::createWorldLutResources(const eastl::string& lut_path) {
  destroyWorldLutResources();
  if (m_vk_context == nullptr || m_vk_allocator == nullptr) {
    return;
  }

  // Locate project-relative 3D LUT strip (e.g. "Resources/Textures/lut.png")
  // configured on EnvironmentComponent; fall back to identity 33^3 LUT.
  eastl::vector<std::filesystem::path> candidates;
  if (!lut_path.empty() && g_runtime_global_context.m_file_system) {
    const std::filesystem::path configured(lut_path.c_str());
    const std::filesystem::path resolved =
        g_runtime_global_context.m_file_system->resolveContentPath(configured);
    if (!resolved.empty()) {
      candidates.push_back(resolved);
    }
    const std::filesystem::path root =
        g_runtime_global_context.m_file_system->getProjectRoot();
    if (!configured.is_absolute() && !root.empty()) {
      candidates.push_back(root / configured);
    }
  }
  m_loaded_lut_path = lut_path;

  uint32_t lut_w = 0;
  uint32_t lut_h = 0;
  eastl::vector<uint8_t> rgba;
  std::filesystem::path loaded_path;
  for (const std::filesystem::path& path : candidates) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
      continue;
    }
    int w = 0;
    int h = 0;
    int ch = 0;
    stbi_uc* decoded = stbi_load(path.string().c_str(), &w, &h, &ch, 4);
    if (decoded != nullptr && w > 0 && h > 1 && (w % h) == 0) {
      lut_w = static_cast<uint32_t>(w);
      lut_h = static_cast<uint32_t>(h);
      rgba.assign(decoded, decoded + static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
      loaded_path = path;
      stbi_image_free(decoded);
      break;
    }
    if (decoded != nullptr) {
      stbi_image_free(decoded);
    }
  }

  if (rgba.empty()) {
    constexpr uint32_t kN = 33u;
    lut_w = kN * kN;
    lut_h = kN;
    rgba.resize(static_cast<size_t>(lut_w) * static_cast<size_t>(lut_h) * 4u);
    for (uint32_t b = 0; b < kN; ++b) {
      for (uint32_t g = 0; g < kN; ++g) {
        for (uint32_t r = 0; r < kN; ++r) {
          const uint32_t x = b * kN + r;
          const size_t idx = (static_cast<size_t>(g) * lut_w + x) * 4u;
          rgba[idx + 0] = static_cast<uint8_t>((r * 255u + (kN - 1u) / 2u) / (kN - 1u));
          rgba[idx + 1] = static_cast<uint8_t>((g * 255u + (kN - 1u) / 2u) / (kN - 1u));
          rgba[idx + 2] = static_cast<uint8_t>((b * 255u + (kN - 1u) / 2u) / (kN - 1u));
          rgba[idx + 3] = 255u;
        }
      }
    }
  }

  Asset::Meta meta{};
  meta.virtual_path = loaded_path.empty()
                          ? eastl::string("generated://world_lut_identity")
                          : eastl::string(loaded_path.generic_string().c_str());
  Texture2DAsset lut_asset(eastl::move(meta), lut_w, lut_h, 4u, eastl::move(rgba));
  m_world_lut_texture = eastl::make_unique<VulkanTexture>();
  m_world_lut_texture->createFromTexture2DAsset(m_vk_context, m_vk_allocator, lut_asset);

  VkSamplerCreateInfo sampler_info{};
  sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
  sampler_info.magFilter = VK_FILTER_LINEAR;
  sampler_info.minFilter = VK_FILTER_LINEAR;
  sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler_info.minLod = 0.0f;
  sampler_info.maxLod = 0.0f;
  const VkResult sr =
      vkCreateSampler(m_vk_context->getDevice(), &sampler_info, nullptr, &m_world_lut_sampler);
  if (sr != VK_SUCCESS) {
    LOG_WARN("[DeferredRenderPath] world LUT vkCreateSampler failed: {}", static_cast<int>(sr));
    m_world_lut_sampler = VK_NULL_HANDLE;
  }
  LOG_INFO("[DeferredRenderPath] world LUT ready: {}x{} ({})", lut_w, lut_h,
           loaded_path.empty() ? "identity fallback" : loaded_path.generic_string().c_str());
}

void DeferredRenderPath::destroyWorldLutResources() {
  if (m_world_lut_sampler != VK_NULL_HANDLE && m_vk_context != nullptr) {
    vkDestroySampler(m_vk_context->getDevice(), m_world_lut_sampler, nullptr);
    m_world_lut_sampler = VK_NULL_HANDLE;
  }
  if (m_world_lut_texture) {
    m_world_lut_texture->destroy();
    m_world_lut_texture.reset();
  }
}

void DeferredRenderPath::createSdfgiFallbackResources() {
  destroySdfgiFallbackResources();
  if (m_vk_context == nullptr || m_vk_allocator == nullptr) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();

  VkImageCreateInfo image_info{};
  image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  image_info.imageType = VK_IMAGE_TYPE_3D;
  image_info.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  image_info.extent = {1u, 1u, 1u};
  image_info.mipLevels = 1u;
  image_info.arrayLayers = 1u;
  image_info.samples = VK_SAMPLE_COUNT_1_BIT;
  image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
  image_info.usage =
      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

  VmaAllocationCreateInfo alloc_info{};
  alloc_info.usage = VMA_MEMORY_USAGE_GPU_ONLY;
  VkResult result = vmaCreateImage(
      m_vk_allocator->getAllocator(), &image_info, &alloc_info,
      &m_sdfgi_fallback_image, &m_sdfgi_fallback_allocation, nullptr);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] SDFGI fallback 3D vmaCreateImage failed: {}",
              static_cast<int>(result));
  }

  VkImageViewCreateInfo view_info{};
  view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  view_info.image = m_sdfgi_fallback_image;
  view_info.viewType = VK_IMAGE_VIEW_TYPE_3D;
  view_info.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  view_info.subresourceRange.levelCount = 1u;
  view_info.subresourceRange.layerCount = 1u;
  result = vkCreateImageView(device, &view_info, nullptr, &m_sdfgi_fallback_view);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] SDFGI fallback 3D vkCreateImageView failed: {}",
              static_cast<int>(result));
  }

  VkCommandBuffer cmd = m_vk_context->beginImmediateCommands();
  VkClearColorValue zero_clear{};
  VkImageSubresourceRange range{};
  range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  range.levelCount = 1u;
  range.layerCount = 1u;
  cmdImageBarrier(cmd, m_sdfgi_fallback_image, VK_IMAGE_LAYOUT_UNDEFINED,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                  VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdClearColorImage(cmd, m_sdfgi_fallback_image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero_clear, 1,
                       &range);
  cmdImageBarrier(cmd, m_sdfgi_fallback_image,
                  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  m_vk_context->endImmediateCommands(cmd);
}

void DeferredRenderPath::destroySdfgiFallbackResources() {
  if (m_sdfgi_fallback_view != VK_NULL_HANDLE && m_vk_context != nullptr) {
    vkDestroyImageView(m_vk_context->getDevice(), m_sdfgi_fallback_view, nullptr);
    m_sdfgi_fallback_view = VK_NULL_HANDLE;
  }
  if (m_sdfgi_fallback_image != VK_NULL_HANDLE && m_vk_allocator != nullptr) {
    vmaDestroyImage(m_vk_allocator->getAllocator(), m_sdfgi_fallback_image,
                    m_sdfgi_fallback_allocation);
    m_sdfgi_fallback_image = VK_NULL_HANDLE;
    m_sdfgi_fallback_allocation = VK_NULL_HANDLE;
  }
}

void DeferredRenderPath::destroyDescriptorResources() {
  if (m_vk_context == nullptr) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();

  m_gbuffer_descriptor_sets.clear();
  m_skinned_gbuffer_descriptor_sets.clear();
  for (VkDescriptorSet& set : m_lighting_descriptor_sets) {
    set = VK_NULL_HANDLE;
  }
  for (VkDescriptorSet& set : m_froxel_fill_descriptor_sets) {
    set = VK_NULL_HANDLE;
  }
  for (VkDescriptorSet& set : m_vrs_sobel_descriptor_sets) {
    set = VK_NULL_HANDLE;
  }
  for (VkDescriptorSet& set : m_vrs_mask_descriptor_sets) {
    set = VK_NULL_HANDLE;
  }
  if (m_descriptor_pool != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(device, m_descriptor_pool, nullptr);
    m_descriptor_pool = VK_NULL_HANDLE;
  }

  auto destroy_buffers = [](eastl::vector<eastl::unique_ptr<VulkanBuffer>>& list) {
    for (eastl::unique_ptr<VulkanBuffer>& buf : list) {
      if (buf) {
        buf->destroy();
        buf.reset();
      }
    }
    list.clear();
  };
  destroy_buffers(m_gbuffer_uniform_buffers);
  destroy_buffers(m_skinned_gbuffer_uniform_buffers);
  destroy_buffers(m_skinned_bone_palette_buffers);
  destroy_buffers(m_lighting_uniform_buffers);
  destroy_buffers(m_receiver_mask_buffers);
  destroy_buffers(m_froxel_fill_ubos);
  destroy_buffers(m_clustered_light_buffers);
  destroy_buffers(m_froxel_index_buffers);
  destroy_buffers(m_froxel_count_buffers);
  destroy_buffers(m_froxel_overflow_buffers);
  destroy_buffers(m_froxel_overflow_readbacks);
  destroy_buffers(m_clustered_mask_buffers);
  destroy_buffers(m_vrs_sobel_ubos);
  destroy_buffers(m_vrs_mask_ubos);
  m_lighting_desc_slot.fill(~0u);
  m_froxel_desc_written.fill(0);
  for (auto& views : m_bound_sdfgi_probe_views) {
    views.fill(VK_NULL_HANDLE);
  }
}

void DeferredRenderPath::resize(uint32_t width, uint32_t height) {
  if (m_vk_context == nullptr || width == 0 || height == 0) {
    return;
  }
  destroySlots();
  m_width = width;
  m_height = height;
  m_rate_width = (width + m_fsr_texel.width - 1) / m_fsr_texel.width;
  m_rate_height = (height + m_fsr_texel.height - 1) / m_fsr_texel.height;
  if (m_rate_width == 0) {
    m_rate_width = 1;
  }
  if (m_rate_height == 0) {
    m_rate_height = 1;
  }
  recreateFroxelGridBuffers(width, height);
  for (uint32_t frame = 0; frame < kDeferredDescriptorFrames; ++frame) {
    writeFroxelDescriptors(frame);
  }
  for (uint32_t slot = 0; slot < OffscreenRenderTarget::k_buffer_count; ++slot) {
    createSlot(slot);
  }
  if (m_vrs_device && m_lighting_vrs_render_pass != VK_NULL_HANDLE) {
    for (uint32_t slot = 0; slot < OffscreenRenderTarget::k_buffer_count; ++slot) {
      createSlotFramebuffers(slot);
    }
    clearRateImages();
  }
}

void DeferredRenderPath::dropGpuTargets() { destroySlots(); }

void DeferredRenderPath::createSlot(uint32_t slot_index) {
  ASSERT(slot_index < OffscreenRenderTarget::k_buffer_count);
  ASSERT(m_gbuffer_render_pass != VK_NULL_HANDLE);
  ASSERT(m_lighting_render_pass != VK_NULL_HANDLE);
  ASSERT(m_width > 0 && m_height > 0);

  GBufferSlot& slot = m_slots[slot_index];
  VkDevice device = m_vk_context->getDevice();

  const VkFormat plane_formats[k_gbuffer_plane_count] = {
      k_albedo_ao_format, k_normal_metal_rough_format, m_receiver_format};
  const char* plane_labels[k_gbuffer_plane_count] = {
      "albedo+AO", "oct-normal+metal+rough", "receiver"};
  VkResult result = VK_SUCCESS;
  if (!m_frame_graph_managed) {
    for (uint32_t i = 0; i < k_gbuffer_plane_count; ++i) {
      createColorImage(m_vk_context, m_vk_allocator, m_width, m_height,
                       plane_formats[i], plane_labels[i], &slot.images[i],
                       &slot.allocations[i], &slot.views[i]);
    }

    VkImageView gbuffer_attachments[k_gbuffer_plane_count + 1] = {
        slot.views[0], slot.views[1], slot.views[2],
        m_offscreen->getDepthImageView(slot_index)};
    VkFramebufferCreateInfo gbuffer_fb{};
    gbuffer_fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    gbuffer_fb.renderPass = m_gbuffer_render_pass;
    gbuffer_fb.attachmentCount = k_gbuffer_plane_count + 1;
    gbuffer_fb.pAttachments = gbuffer_attachments;
    gbuffer_fb.width = m_width;
    gbuffer_fb.height = m_height;
    gbuffer_fb.layers = 1;
    result = vkCreateFramebuffer(device, &gbuffer_fb, nullptr,
                                 &slot.gbuffer_framebuffer);
    if (result != VK_SUCCESS) {
      LOG_FATAL(
          "[DeferredRenderPath] G-buffer vkCreateFramebuffer failed (slot {}): {}",
          slot_index, static_cast<int>(result));
    }
  }

  VkImageView lighting_attachment = m_offscreen->getImageView(slot_index);
  VkFramebufferCreateInfo lighting_fb{};
  lighting_fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
  lighting_fb.renderPass = m_lighting_render_pass;
  lighting_fb.attachmentCount = 1;
  lighting_fb.pAttachments = &lighting_attachment;
  lighting_fb.width = m_width;
  lighting_fb.height = m_height;
  lighting_fb.layers = 1;
  result = vkCreateFramebuffer(device, &lighting_fb, nullptr,
                               &slot.lighting_framebuffer);
  if (result != VK_SUCCESS) {
    LOG_FATAL(
        "[DeferredRenderPath] lighting vkCreateFramebuffer failed (slot {}): {}",
        slot_index, static_cast<int>(result));
  }

  if (!m_frame_graph_managed && m_lighting_hdr_render_pass != VK_NULL_HANDLE) {
    createColorImage(m_vk_context, m_vk_allocator, m_width, m_height,
                     VK_FORMAT_R16G16B16A16_SFLOAT, "lighting_hdr",
                     &slot.hdr_color_image, &slot.hdr_color_allocation,
                     &slot.hdr_color_view);
    VkFramebufferCreateInfo hdr_fb{};
    hdr_fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    hdr_fb.renderPass = m_lighting_hdr_render_pass;
    hdr_fb.attachmentCount = 1;
    hdr_fb.pAttachments = &slot.hdr_color_view;
    hdr_fb.width = m_width;
    hdr_fb.height = m_height;
    hdr_fb.layers = 1;
    result = vkCreateFramebuffer(device, &hdr_fb, nullptr,
                                 &slot.lighting_hdr_framebuffer);
    if (result != VK_SUCCESS) {
      LOG_FATAL(
          "[DeferredRenderPath] HDR lighting vkCreateFramebuffer failed (slot {}): {}",
          slot_index, static_cast<int>(result));
    }

    if (m_hdr_ribbon_render_pass != VK_NULL_HANDLE) {
      VkImageView ribbon_views[2] = {slot.hdr_color_view,
                                     m_offscreen->getDepthImageView(slot_index)};
      VkFramebufferCreateInfo ribbon_fb{};
      ribbon_fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
      ribbon_fb.renderPass = m_hdr_ribbon_render_pass;
      ribbon_fb.attachmentCount = 2;
      ribbon_fb.pAttachments = ribbon_views;
      ribbon_fb.width = m_width;
      ribbon_fb.height = m_height;
      ribbon_fb.layers = 1;
      result = vkCreateFramebuffer(device, &ribbon_fb, nullptr,
                                   &slot.hdr_ribbon_framebuffer);
      if (result != VK_SUCCESS) {
        LOG_FATAL(
            "[DeferredRenderPath] HDR ribbon vkCreateFramebuffer failed (slot {}): {}",
            slot_index, static_cast<int>(result));
      }
    }
  }

  if (m_vrs_device && m_lighting_vrs_render_pass != VK_NULL_HANDLE) {
    VkImageCreateInfo rate_info{};
    rate_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    rate_info.imageType = VK_IMAGE_TYPE_2D;
    rate_info.extent = {m_rate_width, m_rate_height, 1};
    rate_info.mipLevels = 1;
    rate_info.arrayLayers = 1;
    rate_info.format = VK_FORMAT_R8_UINT;
    rate_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    rate_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    rate_info.usage = VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR |
                      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    rate_info.samples = VK_SAMPLE_COUNT_1_BIT;
    const uint32_t queue_families[2] = {
        m_vk_context->getGraphicsQueueFamily(),
        m_vk_context->getComputeQueueFamily()};
    if (m_vk_context->hasDedicatedComputeQueue() &&
        queue_families[0] != queue_families[1]) {
      rate_info.sharingMode = VK_SHARING_MODE_CONCURRENT;
      rate_info.queueFamilyIndexCount = 2;
      rate_info.pQueueFamilyIndices = queue_families;
    } else {
      rate_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    VmaAllocationCreateInfo alloc_info{};
    alloc_info.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    result = vmaCreateImage(m_vk_allocator->getAllocator(), &rate_info,
                            &alloc_info, &slot.rate_image, &slot.rate_allocation,
                            nullptr);
    if (result != VK_SUCCESS) {
      LOG_WARN(
          "[DeferredRenderPath] VRS rate vmaCreateImage failed (slot {}): {}; "
          "lighting stays 1×1",
          slot_index, static_cast<int>(result));
      slot.rate_image = VK_NULL_HANDLE;
      slot.rate_allocation = VK_NULL_HANDLE;
      slot.rate_layout = VK_IMAGE_LAYOUT_UNDEFINED;
      teardownAttachmentVrs();
      return;
    }
    slot.rate_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = slot.rate_image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = VK_FORMAT_R8_UINT;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.layerCount = 1;
    result = vkCreateImageView(device, &view_info, nullptr, &slot.rate_view);
    if (result != VK_SUCCESS) {
      LOG_WARN(
          "[DeferredRenderPath] VRS rate vkCreateImageView failed (slot {}): {}; "
          "lighting stays 1×1",
          slot_index, static_cast<int>(result));
      slot.rate_view = VK_NULL_HANDLE;
      teardownAttachmentVrs();
      return;
    }
  }
}

void DeferredRenderPath::createSlotFramebuffers(uint32_t slot_index) {
  ASSERT(slot_index < OffscreenRenderTarget::k_buffer_count);
  if (m_lighting_vrs_render_pass == VK_NULL_HANDLE) {
    return;
  }
  GBufferSlot& slot = m_slots[slot_index];
  const uint32_t prev =
      (slot_index + OffscreenRenderTarget::k_buffer_count - 1) %
      OffscreenRenderTarget::k_buffer_count;
  if (slot.rate_view == VK_NULL_HANDLE || m_slots[prev].rate_view == VK_NULL_HANDLE) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();
  VkImageView attachments[2] = {m_offscreen->getImageView(slot_index),
                                m_slots[prev].rate_view};
  VkFramebufferCreateInfo fb{};
  fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
  fb.renderPass = m_lighting_vrs_render_pass;
  fb.attachmentCount = 2;
  fb.pAttachments = attachments;
  fb.width = m_width;
  fb.height = m_height;
  fb.layers = 1;
  const VkResult result =
      vkCreateFramebuffer(device, &fb, nullptr, &slot.lighting_vrs_framebuffer);
  if (result != VK_SUCCESS) {
    LOG_WARN(
        "[DeferredRenderPath] lighting VRS vkCreateFramebuffer failed (slot {}): "
        "{}; lighting stays 1×1",
        slot_index, static_cast<int>(result));
    slot.lighting_vrs_framebuffer = VK_NULL_HANDLE;
    teardownAttachmentVrs();
  }
}

void DeferredRenderPath::clearRateImages() {
  if (!m_vrs_device || m_vk_context == nullptr) {
    return;
  }
  VkCommandBuffer cmd = m_vk_context->beginImmediateCommands();
  VkClearColorValue clear{};
  clear.uint32[0] = k_vrs_texel_1x1;
  VkImageSubresourceRange range{};
  range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  range.levelCount = 1;
  range.layerCount = 1;
  for (uint32_t slot = 0; slot < OffscreenRenderTarget::k_buffer_count; ++slot) {
    GBufferSlot& data = m_slots[slot];
    if (data.rate_image == VK_NULL_HANDLE) {
      continue;
    }
    cmdImageBarrier(cmd, data.rate_image, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);
    vkCmdClearColorImage(cmd, data.rate_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         &clear, 1, &range);
    cmdImageBarrier(
        cmd, data.rate_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR);
    data.rate_layout =
        VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
  }
  m_vk_context->endImmediateCommands(cmd);
}

void DeferredRenderPath::destroySlot(uint32_t slot_index) {
  ASSERT(slot_index < OffscreenRenderTarget::k_buffer_count);
  GBufferSlot& slot = m_slots[slot_index];
  VkDevice device = m_vk_context->getDevice();

  if (slot.lighting_vrs_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.lighting_vrs_framebuffer, nullptr);
    slot.lighting_vrs_framebuffer = VK_NULL_HANDLE;
  }
  if (slot.hdr_ribbon_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.hdr_ribbon_framebuffer, nullptr);
    slot.hdr_ribbon_framebuffer = VK_NULL_HANDLE;
  }
  if (slot.lighting_hdr_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.lighting_hdr_framebuffer, nullptr);
    slot.lighting_hdr_framebuffer = VK_NULL_HANDLE;
  }
  if (slot.hdr_color_view != VK_NULL_HANDLE) {
    vkDestroyImageView(device, slot.hdr_color_view, nullptr);
    slot.hdr_color_view = VK_NULL_HANDLE;
  }
  if (slot.hdr_color_image != VK_NULL_HANDLE) {
    vmaDestroyImage(m_vk_allocator->getAllocator(), slot.hdr_color_image,
                    slot.hdr_color_allocation);
    slot.hdr_color_image = VK_NULL_HANDLE;
    slot.hdr_color_allocation = VK_NULL_HANDLE;
  }
  if (slot.lighting_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.lighting_framebuffer, nullptr);
    slot.lighting_framebuffer = VK_NULL_HANDLE;
  }
  if (slot.gbuffer_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.gbuffer_framebuffer, nullptr);
    slot.gbuffer_framebuffer = VK_NULL_HANDLE;
  }
  if (slot.rate_view != VK_NULL_HANDLE) {
    vkDestroyImageView(device, slot.rate_view, nullptr);
    slot.rate_view = VK_NULL_HANDLE;
  }
  if (slot.rate_image != VK_NULL_HANDLE) {
    vmaDestroyImage(m_vk_allocator->getAllocator(), slot.rate_image,
                    slot.rate_allocation);
    slot.rate_image = VK_NULL_HANDLE;
    slot.rate_allocation = VK_NULL_HANDLE;
  }
  for (uint32_t i = 0; i < k_gbuffer_plane_count; ++i) {
    if (slot.views[i] != VK_NULL_HANDLE) {
      vkDestroyImageView(device, slot.views[i], nullptr);
      slot.views[i] = VK_NULL_HANDLE;
    }
    if (slot.images[i] != VK_NULL_HANDLE) {
      vmaDestroyImage(m_vk_allocator->getAllocator(), slot.images[i],
                      slot.allocations[i]);
      slot.images[i] = VK_NULL_HANDLE;
      slot.allocations[i] = VK_NULL_HANDLE;
    }
  }
  m_bound_gbuffer_views[slot_index].fill(VK_NULL_HANDLE);
  m_bound_gbuffer_ids[slot_index].fill(0u);
  m_bound_hdr_views[slot_index].fill(VK_NULL_HANDLE);
  m_bound_hdr_ids[slot_index] = 0u;
  if (slot_index < m_lighting_desc_slot.size()) {
    m_lighting_desc_slot[slot_index] = ~0u;
    m_lighting_desc_views[slot_index].fill(VK_NULL_HANDLE);
    m_lighting_desc_ids[slot_index].fill(0u);
  }
}

void DeferredRenderPath::destroySlots() {
  if (m_vk_context == nullptr) {
    return;
  }
  // Each lighting_vrs_framebuffer samples the other FIF slot's rate_view.
  // Destroy every VRS framebuffer before any rate view/image.
  VkDevice device = m_vk_context->getDevice();
  for (uint32_t slot = 0; slot < OffscreenRenderTarget::k_buffer_count; ++slot) {
    GBufferSlot& data = m_slots[slot];
    if (data.lighting_vrs_framebuffer != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(device, data.lighting_vrs_framebuffer, nullptr);
      data.lighting_vrs_framebuffer = VK_NULL_HANDLE;
    }
  }
  for (uint32_t slot = 0; slot < OffscreenRenderTarget::k_buffer_count; ++slot) {
    destroySlot(slot);
  }
  m_width = 0;
  m_height = 0;
  m_rate_width = 0;
  m_rate_height = 0;
  m_lighting_desc_slot.fill(~0u);
}

void DeferredRenderPath::drawGBufferList(VkCommandBuffer cmd,
                                         const ForwardFrameState& frame_state,
                                         const ForwardOpaqueDraw* opaque_draws,
                                         uint32_t opaque_draw_count,
                                         uint32_t frame_index) {
  if (opaque_draws == nullptr || opaque_draw_count == 0) {
    return;
  }

  BindlessTextureTable* table = &m_vk_context->bindlessTextureTable();
  auto bindlessIndex = [&](VulkanTexture* texture) -> uint32_t {
    if (texture == nullptr || texture == m_fallback_texture) {
      return BindlessTextureIndexTable::k_fallback_index;
    }
    return table->acquire(texture);
  };

  // Material rules (unauthored-chrome default, alpha mode, two-sided) come
  // from applyPbrToMeshUniforms so both Render Paths agree. A studio copy of
  // the frame state keeps that call from gathering lights per draw; the
  // Deferred light list is uploaded once by the lighting pass instead.
  ForwardFrameState material_state = frame_state;
  material_state.live_scene_lighting = false;
  material_state.lighting_scene = nullptr;

  vulkan_backend::VulkanGraphicsPipeline* last_pipeline = nullptr;
  uint32_t drawn = 0;
  uint32_t skipped = 0;
  for (uint32_t draw_i = 0; draw_i < opaque_draw_count; ++draw_i) {
    const ForwardOpaqueDraw& draw = opaque_draws[draw_i];
    if (draw.vertex_buffer == nullptr || draw.index_buffer == nullptr ||
        draw.index_count == 0 || draw.slot_index >= k_max_receiver_slots) {
      ++skipped;
      continue;
    }

    const bool gpu_skinned = !draw.gpu_bone_palette.empty();
    vulkan_backend::VulkanGraphicsPipeline* active_pipeline =
        gpu_skinned ? m_skinned_gbuffer_pipeline.get() : m_gbuffer_pipeline.get();
    if (active_pipeline == nullptr) {
      ++skipped;
      continue;
    }
    VulkanPipeline* native = active_pipeline->nativePipeline();

    if (active_pipeline != last_pipeline) {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                        native->getGraphicsPipeline());
      if (native->usesBindlessTextureTable()) {
        const VkDescriptorSet table_set = table->descriptorSet();
        if (table_set != VK_NULL_HANDLE) {
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                  native->getPipelineLayout(), 1, 1, &table_set,
                                  0, nullptr);
        }
      }
      last_pipeline = active_pipeline;
    }

    const uint32_t descriptor_index =
        gbufferDescriptorIndex(draw.slot_index, frame_index);
    if (descriptor_index >= m_gbuffer_descriptor_sets.size()) {
      ++skipped;
      continue;
    }

    ForwardMeshUniformData material{};
    applyPbrToMeshUniforms(
        material, draw.material, frame_state.shading, material_state,
        draw.material != nullptr ? draw.material->getAlphaMode()
                                 : draw.alpha_mode,
        draw.material != nullptr ? draw.material->getAlphaCutoff()
                                 : draw.alpha_cutoff,
        draw.double_sided, draw.entity_id);

    GBufferMeshUniformData mesh_ubo{};
    mesh_ubo.model = draw.model;
    mesh_ubo.view = frame_state.view;
    mesh_ubo.projection = frame_state.projection;
    mesh_ubo.normal_matrix = draw.normal_matrix;
    mesh_ubo.base_color_factor = material.base_color_factor;
    mesh_ubo.material_flags = material.material_flags;
    mesh_ubo.metallic_roughness_factors = material.metallic_roughness_factors;
    mesh_ubo.pbr_texture_flags = material.pbr_texture_flags;
    mesh_ubo.bindless_texture_indices = glm::uvec4(
        bindlessIndex(draw.base_color_texture),
        bindlessIndex(draw.metallic_roughness_texture),
        bindlessIndex(draw.normal_texture),
        bindlessIndex(draw.occlusion_texture));
    // Overflow returns index 0; do not treat slot-0 pixels as extra PBR maps.
    // material_flags.z (roughness-only) stays so B is not ORM metal and
    // paper_rough is not sampled as a tangent normal.
    applyBindlessPbrMapFlags(mesh_ubo.pbr_texture_flags,
                             mesh_ubo.bindless_texture_indices,
                             mesh_ubo.material_flags);
    if (draw.material != nullptr) {
      const eastl::shared_ptr<Texture2DAsset>& albedo =
          draw.material->getBaseColorTextureAsset();
      if (albedo) {
        const eastl::string& tex_path = albedo->getVirtualPath();
        if (tex_path.find("chocomel") != eastl::string::npos ||
            tex_path.find("Chocomel") != eastl::string::npos) {
          static uint32_t s_def_logs = 0;
          static uint32_t s_last_idx = UINT32_MAX;
          const uint32_t idx = mesh_ubo.bindless_texture_indices.x;
          const bool interesting =
              idx != s_last_idx || s_def_logs < 4u ||
              (idx == 0u && (s_def_logs % 120u) == 0u);
          if (interesting && s_def_logs < 40u) {
            ++s_def_logs;
            s_last_idx = idx;
            LOG_INFO(
                "[Deferred] bindless chocomel idx={} flags_y={:.0f} "
                "skinned={} tex_ptr={} fallback={}",
                idx, mesh_ubo.material_flags.y, gpu_skinned ? 1 : 0,
                draw.base_color_texture != nullptr ? 1 : 0,
                draw.base_color_texture == m_fallback_texture ? 1 : 0);
          }
        }
      }
    }
    mesh_ubo.receiver = glm::uvec4(draw.slot_index, 0u, 0u, 0u);

    VkDescriptorSet descriptor_set = VK_NULL_HANDLE;
    if (gpu_skinned) {
      GpuSkinPaletteData palette{};
      fillGpuSkinPalette(draw.gpu_bone_palette, palette);
      m_skinned_bone_palette_buffers[descriptor_index]->upload(&palette,
                                                               sizeof(palette));
      m_skinned_gbuffer_uniform_buffers[descriptor_index]->upload(
          &mesh_ubo, sizeof(mesh_ubo));
      descriptor_set = m_skinned_gbuffer_descriptor_sets[descriptor_index];
    } else {
      m_gbuffer_uniform_buffers[descriptor_index]->upload(&mesh_ubo,
                                                          sizeof(mesh_ubo));
      descriptor_set = m_gbuffer_descriptor_sets[descriptor_index];
    }

    VkBuffer vertex_buffers[] = {draw.vertex_buffer->getBuffer()};
    VkDeviceSize vertex_offsets[] = {0};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            native->getPipelineLayout(), 0, 1, &descriptor_set,
                            0, nullptr);
    vkCmdBindVertexBuffers(cmd, 0, 1, vertex_buffers, vertex_offsets);
    vkCmdBindIndexBuffer(cmd, draw.index_buffer->getBuffer(), 0,
                         VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, draw.index_count, 1, 0, 0, 0);
    ++drawn;
  }
  {
    static int s_gb = 0;
    if (s_gb < 4) {
      ++s_gb;
      if (FILE* dump = std::fopen(
              "E:/cursor/stores/bc-a87e1603-397e-40c2-ac5d-d4373b287a4a/"
              "internal/gizmo-cam.log",
              "a")) {
        const glm::vec4 clip =
            frame_state.projection * frame_state.view *
            glm::vec4(-60.0f, 40.0f, 650.0f, 1.0f);
        std::fprintf(dump,
                     "gbuffer n=%d count=%u drawn=%u skipped=%u idx0=%u "
                     "clip.w=%.2f ndc=(%.3f,%.3f,%.3f) cam=(%.1f,%.1f,%.1f)\n",
                     s_gb, opaque_draw_count, drawn, skipped,
                     opaque_draws[0].index_count, clip.w,
                     clip.x / std::max(clip.w, 1e-6f),
                     clip.y / std::max(clip.w, 1e-6f),
                     clip.z / std::max(clip.w, 1e-6f),
                     frame_state.camera_position.x, frame_state.camera_position.y,
                     frame_state.camera_position.z);
        std::fclose(dump);
      }
    }
  }
}

void DeferredRenderPath::uploadFroxelUniforms(
    const ForwardFrameState& frame_state, uint32_t frame_index,
    bool use_clustered_froxels) {
  const FroxelGridDim dim = makeFroxelGridDim(std::max(1u, m_width),
                                              std::max(1u, m_height));
  m_froxel_dim = dim;
  const glm::vec4 froxel_screen(
      static_cast<float>(dim.width_px), static_cast<float>(dim.height_px),
      static_cast<float>(dim.tiles_x), static_cast<float>(dim.tiles_y));
  const SceneInstance* scene =
      frame_state.live_scene_lighting ? frame_state.lighting_scene : nullptr;
  float lighting_far = frame_state.far_clip;
  if (scene != nullptr && scene->hasWorldBounds()) {
    const AABB& bounds = scene->getWorldBounds();
    lighting_far = clusteredLightingFar(frame_state.far_clip,
                                        glm::length(bounds.max - bounds.min),
                                        frame_state.camera_distance);
  }
  const glm::vec4 froxel_z(
      frame_state.near_clip, lighting_far,
      static_cast<float>(dim.slices), static_cast<float>(dim.tile_size_px));

  EvaluatedLight clustered[k_max_clustered_lights];
  size_t clustered_count = 0;
  if (use_clustered_froxels && scene != nullptr) {
    clustered_count = buildClusteredPointSpotList(
        *scene, clustered, k_max_clustered_lights, &frame_state.camera_position);
  }
  m_uploaded_clustered_light_count = static_cast<uint32_t>(clustered_count);

  GpuSceneLight clustered_gpu[k_max_clustered_lights]{};
  for (size_t i = 0; i < clustered_count; ++i) {
    packEvaluatedLight(clustered_gpu[i], clustered[i],
                       frame_state.shadow_caster_id, frame_state.shadows_enabled,
                       &frame_state.local_shadows);
  }

  uint64_t clustered_data_fp = 14695981039346656037ull;
  clustered_data_fp = hashMixU64(clustered_data_fp, clustered_count);
  for (size_t i = 0; i < clustered_count; ++i) {
    clustered_data_fp = hashMixU64(
        clustered_data_fp, static_cast<uint32_t>(clustered[i].entity_id));
    clustered_data_fp =
        hashFloatBitsU64(clustered_data_fp, clustered[i].color_times_intensity.x);
    clustered_data_fp =
        hashFloatBitsU64(clustered_data_fp, clustered[i].color_times_intensity.y);
    clustered_data_fp =
        hashFloatBitsU64(clustered_data_fp, clustered[i].color_times_intensity.z);
    clustered_data_fp =
        hashFloatBitsU64(clustered_data_fp, clustered[i].world_position.x);
    clustered_data_fp =
        hashFloatBitsU64(clustered_data_fp, clustered[i].world_position.y);
    clustered_data_fp =
        hashFloatBitsU64(clustered_data_fp, clustered[i].world_position.z);
    clustered_data_fp = hashFloatBitsU64(clustered_data_fp, clustered[i].range);
  }
  if (clustered_data_fp != m_clustered_light_data_fingerprint) {
    std::memcpy(m_cached_clustered_gpu, clustered_gpu, sizeof(clustered_gpu));
    m_clustered_light_data_fingerprint = clustered_data_fp;
  }
  if (m_uploaded_clustered_light_data_fingerprint[frame_index] !=
      m_clustered_light_data_fingerprint) {
    m_clustered_light_buffers[frame_index]->upload(
        m_cached_clustered_gpu, sizeof(GpuSceneLight) * k_max_clustered_lights);
    m_uploaded_clustered_light_data_fingerprint[frame_index] =
        m_clustered_light_data_fingerprint;
  }

  FroxelFillUniformData fill{};
  fill.view = frame_state.view;
  fill.inv_projection = glm::inverse(frame_state.projection);
  fill.screen = froxel_screen;
  fill.z_params = froxel_z;
  fill.light_count = glm::vec4(static_cast<float>(clustered_count), 0.0f, 0.0f,
                               0.0f);
  m_froxel_fill_ubos[frame_index]->upload(&fill, sizeof(fill));
}

void DeferredRenderPath::syncWorldLut(const ForwardFrameState& frame_state) {
  if (!frame_state.world_look_enabled || m_vk_context == nullptr) {
    return;
  }
  const EnvironmentComponent& env = frame_state.world_environment;
  const eastl::string effective_lut_path =
      env.lut_enabled ? env.color_lut_path : eastl::string{};
  if (effective_lut_path != m_loaded_lut_path) {
    vkDeviceWaitIdle(m_vk_context->getDevice());
    createWorldLutResources(effective_lut_path);
    m_lighting_desc_slot = {~0u, ~0u};
  }
}

void DeferredRenderPath::uploadLightingUniforms(
    const ForwardFrameState& frame_state, const ForwardOpaqueDraw* opaque_draws,
    uint32_t opaque_draw_count, uint32_t frame_index,
    GpuDrivenRenderer* gpu_driven, bool use_clustered_froxels) {
  DeferredLightingUniformData ubo{};
  ubo.inv_view_projection =
      glm::inverse(frame_state.projection * frame_state.view);
  ubo.light_view_projection = frame_state.light_view_projection;
  ubo.camera_position = glm::vec4(frame_state.camera_position, 1.0f);
  const float inv_shadow_map_size =
      1.0f / static_cast<float>(ShadowMapTarget::k_shadow_map_size);
  const bool vsm_active =
      frame_state.mesh_shadows != nullptr &&
      frame_state.mesh_shadows->vsmEnabled();
  ubo.shadow_params = glm::vec4(
      frame_state.shadow_bias,
      (frame_state.shadows_enabled && !vsm_active) ? 1.0f : 0.0f,
      inv_shadow_map_size, 0.0f);
  if (frame_state.mesh_shadows != nullptr) {
    frame_state.mesh_shadows->applySamplingUniforms(ubo.shadow_sampling);
  }
  // Live lighting has no IBL. Keep a floor so a clipped directional map
  // cannot zero albedo (SE-world forest is ~175 m; courtyard far was 60).
  // DogWalk world look already has authored suns, sky, and SDFGI. Stacking
  // this floor on snow albedo lifts the whole frame, including shadows.
  ubo.ambient_color = frame_state.world_look_enabled
                          ? glm::vec4(0.0f)
                          : glm::vec4(k_live_lighting_ambient_floor);
  ubo.background_color = viewportBackgroundColor();
  ubo.view = frame_state.view;

  const FroxelGridDim dim = makeFroxelGridDim(std::max(1u, m_width),
                                              std::max(1u, m_height));
  m_froxel_dim = dim;
  const glm::vec4 froxel_screen(
      static_cast<float>(dim.width_px), static_cast<float>(dim.height_px),
      static_cast<float>(dim.tiles_x), static_cast<float>(dim.tiles_y));
  const SceneInstance* scene =
      frame_state.live_scene_lighting ? frame_state.lighting_scene : nullptr;
  float lighting_far = frame_state.far_clip;
  if (scene != nullptr && scene->hasWorldBounds()) {
    const AABB& bounds = scene->getWorldBounds();
    lighting_far = clusteredLightingFar(frame_state.far_clip,
                                        glm::length(bounds.max - bounds.min),
                                        frame_state.camera_distance);
  }
  const glm::vec4 froxel_z(
      frame_state.near_clip, lighting_far,
      static_cast<float>(dim.slices), static_cast<float>(dim.tile_size_px));
  ubo.froxel_screen = froxel_screen;
  ubo.froxel_z = froxel_z;

  EvaluatedLight list[k_max_deferred_light_list]{};
  size_t list_count = 0;
  if (scene != nullptr) {
    list_count = buildDeferredFullscreenLightList(
        *scene, list, k_max_deferred_light_list);
    ubo.light_count = glm::vec4(static_cast<float>(list_count), 0.0f,
                                frame_state.defer_display_to_fog ? 1.0f : 0.0f,
                                0.0f);
    for (size_t i = 0; i < list_count; ++i) {
      packEvaluatedLight(ubo.lights[i], list[i], frame_state.shadow_caster_id,
                         frame_state.shadows_enabled, &frame_state.local_shadows);
    }
  } else {
    const float light_dir_length = glm::length(frame_state.shading.light_direction);
    const glm::vec3 light_dir =
        light_dir_length > 0.0001f
            ? frame_state.shading.light_direction / light_dir_length
            : glm::normalize(glm::vec3(0.45f, 0.7f, 0.55f));
    GpuSceneLight& gpu = ubo.lights[0];
    gpu.position_type = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    gpu.color_flags = glm::vec4(frame_state.shading.light_color, 1.0f);
    gpu.emit_range = glm::vec4(-light_dir, 0.0f);
    gpu.cone_area = glm::vec4(1.0f, 0.0f, 1.0f, 0.0f);
    gpu.axis_x = glm::vec4(1.0f, 0.0f, 0.0f,
                           frame_state.shadows_enabled ? 1.0f : 0.0f);
    list_count = 1;
    ubo.light_count = glm::vec4(1.0f, 0.0f,
                                frame_state.defer_display_to_fog ? 1.0f : 0.0f,
                                0.0f);
    ubo.ambient_color = glm::vec4(frame_state.shading.ambient_color, 0.0f);
  }

  EvaluatedLight clustered[k_max_clustered_lights];
  size_t clustered_count = 0;
  if (use_clustered_froxels && scene != nullptr) {
    clustered_count = buildClusteredPointSpotList(
        *scene, clustered, k_max_clustered_lights, &frame_state.camera_position);
  }
  ubo.clustered_params = glm::vec4(
      static_cast<float>(clustered_count),
      (use_clustered_froxels && frame_state.shading.froxel_occupancy_heatmap)
          ? 1.0f
          : 0.0f,
      frame_state.dof_enabled ? frame_state.dof_amount : 0.0f,
      frame_state.dof_near_distance);
  ubo.view_projection = frame_state.projection * frame_state.view;
  m_last_sdfgi_look_flag = 0.0f;
  if (frame_state.world_look_enabled) {
    const EnvironmentComponent& env = frame_state.world_environment;
    if (!m_frame_graph_managed) {
      syncWorldLut(frame_state);
    }
    const PaperLookGlobals& paper = frame_state.paper_look;
    ubo.light_count.y = static_cast<float>(std::clamp(env.tonemap_mode, 0, 3));
    ubo.paper_chocomel = glm::vec4(paper.chocomel_position, 1.0f);
    ubo.paper_pinda = glm::vec4(paper.pinda_position, 1.0f);
    ubo.sky_top_energy = glm::vec4(env.sky_top, env.sky_energy);
    ubo.sky_horizon_curve = glm::vec4(env.sky_horizon, env.sky_curve);
    const bool sdfgi_volumes_ready =
        m_sdfgi_cascade != nullptr && m_sdfgi_cascade->allProbesReady();
    const float sdfgi_mode =
        !env.sdfgi_enabled ? 0.0f : (sdfgi_volumes_ready ? 2.0f : 1.0f);
    ubo.look_flags = glm::vec4(env.sky_enabled ? 1.0f : 0.0f,
                               env.ssr_enabled ? 1.0f : 0.0f,
                               sdfgi_mode,
                               env.glow_enabled ? 1.0f : 0.0f);
    m_last_sdfgi_look_flag = sdfgi_mode;
    ubo.ssr_params =
        glm::vec4(static_cast<float>(env.ssr_max_steps), env.ssr_fade_in,
                  env.ssr_fade_out, env.ssr_depth_tolerance);
    ubo.glow_lut = glm::vec4(env.glow_strength, env.glow_bloom, env.glow_level3,
                             env.lut_enabled ? 1.0f : 0.0f);
    ubo.sky_sun = glm::vec4(env.sun_angle_max, env.sun_curve,
                            env.background_energy, env.sdfgi_bounce_feedback);
    ubo.sky_cover = glm::vec4(std::clamp(env.sky_cover_opacity, 0.0f, 1.0f),
                              0.0f, 0.0f, 0.0f);
    ubo.ambient_color.w = std::clamp(env.ambient_sky_contribution, 0.0f, 1.0f) *
                          std::max(env.background_energy, 0.0f);
    if (sdfgi_volumes_ready) {
      for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
        ubo.sdfgi_cascade_origin_cell[c] = m_sdfgi_cascade->probeOriginCell(c);
      }
    }
    if (env.sky_enabled) {
      ubo.background_color = glm::vec4(env.background_color, 1.0f);
    }
  }
  {
    float ign_scale_x = 1.0f;
    float ign_scale_y = 1.0f;
    if (g_runtime_global_context.m_window_system != nullptr && m_width > 0u &&
        m_height > 0u) {
      const eastl::array<int, 2> drawable =
          g_runtime_global_context.m_window_system->getDrawableSize();
      if (drawable[0] > 0 && drawable[1] > 0 &&
          static_cast<uint32_t>(drawable[0]) < m_width &&
          static_cast<uint32_t>(drawable[1]) < m_height) {
        ign_scale_x =
            static_cast<float>(drawable[0]) / static_cast<float>(m_width);
        ign_scale_y =
            static_cast<float>(drawable[1]) / static_cast<float>(m_height);
      }
    }
    ubo.sky_cover.y = ign_scale_x;
    ubo.sky_cover.z = ign_scale_y;
  }

  // Always fingerprint active light membership even when `scene_static` is
  // true: runtime LightArea zoning fades spot energies and toggles spot enabled
  // flags while static forest geometry stays untouched.
  // Clustered light buffer and froxel fill UBO are uploaded separately in
  // uploadFroxelUniforms() so Wave 0 AsyncCompute cannot race with lighting.
  uint64_t light_membership_fp = 14695981039346656037ull;
  light_membership_fp = hashMixU64(light_membership_fp, clustered_count);
  for (size_t i = 0; i < clustered_count; ++i) {
    light_membership_fp =
        hashMixU64(light_membership_fp, static_cast<uint32_t>(clustered[i].entity_id));
  }
  light_membership_fp = hashMixU64(light_membership_fp, list_count);
  for (size_t i = 0; i < list_count; ++i) {
    light_membership_fp =
        hashMixU64(light_membership_fp, static_cast<uint32_t>(list[i].entity_id));
  }

  const bool light_membership_changed =
      light_membership_fp != m_light_membership_fingerprint;
  bool rebuild_masks =
      m_receiver_mask_cpu.size() != k_gpu_driven_receiver_slot_count ||
      light_membership_changed;
  uint64_t mask_fp = m_lighting_mask_fingerprint;
  if (!frame_state.scene_static || mask_fp == 0 || rebuild_masks) {
    mask_fp = 14695981039346656037ull;
    mask_fp = hashMixU64(mask_fp, opaque_draw_count);
    if (opaque_draws != nullptr) {
      for (uint32_t draw_i = 0; draw_i < opaque_draw_count; ++draw_i) {
        mask_fp = hashMixU64(mask_fp, static_cast<uint32_t>(opaque_draws[draw_i].entity_id));
        mask_fp = hashMixU64(mask_fp, opaque_draws[draw_i].slot_index);
      }
    }
    if (gpu_driven != nullptr) {
      const eastl::vector<GpuDrivenDraw>& packed = gpu_driven->packedDraws();
      mask_fp = hashMixU64(mask_fp, packed.size());
      for (const GpuDrivenDraw& draw : packed) {
        mask_fp = hashMixU64(mask_fp, static_cast<uint32_t>(draw.entity_id));
        mask_fp = hashMixU64(mask_fp, draw.receiver_id);
      }
    }
    mask_fp = hashMixU64(mask_fp, light_membership_fp);
    rebuild_masks = mask_fp != m_lighting_mask_fingerprint || rebuild_masks;
  } else {
    rebuild_masks = false;
  }
  if (rebuild_masks) {
    m_receiver_mask_cpu.assign(k_gpu_driven_receiver_slot_count, 0u);
    m_clustered_mask_cpu.assign(
        static_cast<size_t>(k_gpu_driven_receiver_slot_count) * k_clustered_mask_words,
        0u);

    auto fill_ubo_mask = [&](uint32_t slot, EntityId entity_id) {
      if (scene == nullptr || list_count == 0 ||
          slot >= k_gpu_driven_receiver_slot_count) {
        return;
      }
      EvaluatedLight per_receiver[k_max_evaluated_lights_per_mesh];
      const size_t affecting = evaluateLightsForReceiver(
          *scene, entity_id, list, list_count, per_receiver,
          k_max_evaluated_lights_per_mesh);
      uint32_t mask = 0;
      for (size_t j = 0; j < affecting; ++j) {
        for (size_t k = 0; k < list_count; ++k) {
          if (list[k].entity_id == per_receiver[j].entity_id) {
            mask |= 1u << static_cast<uint32_t>(k);
            break;
          }
        }
      }
      m_receiver_mask_cpu[slot] = mask;
    };
    auto fill_clustered_mask = [&](uint32_t slot, EntityId entity_id) {
      if (scene == nullptr || clustered_count == 0 ||
          slot >= k_gpu_driven_receiver_slot_count) {
        return;
      }
      EvaluatedLight per_receiver[k_max_clustered_lights];
      const size_t affecting = evaluateLightsForReceiver(
          *scene, entity_id, clustered, clustered_count, per_receiver,
          k_max_clustered_lights);
      uint32_t* words =
          m_clustered_mask_cpu.data() +
          static_cast<size_t>(slot) * k_clustered_mask_words;
      for (size_t j = 0; j < affecting; ++j) {
        for (size_t k = 0; k < clustered_count; ++k) {
          if (clustered[k].entity_id == per_receiver[j].entity_id) {
            words[k >> 5] |= 1u << (static_cast<uint32_t>(k) & 31u);
            break;
          }
        }
      }
    };
    auto fill_masks = [&](uint32_t slot, EntityId entity_id) {
      fill_ubo_mask(slot, entity_id);
      fill_clustered_mask(slot, entity_id);
    };

    if (opaque_draws != nullptr) {
      for (uint32_t draw_i = 0; draw_i < opaque_draw_count; ++draw_i) {
        const ForwardOpaqueDraw& draw = opaque_draws[draw_i];
        fill_masks(draw.slot_index, draw.entity_id);
      }
    }
    if (gpu_driven != nullptr) {
      const eastl::vector<GpuDrivenDraw>& packed = gpu_driven->packedDraws();
      for (const GpuDrivenDraw& draw : packed) {
        fill_masks(draw.receiver_id, draw.entity_id);
      }
    }
    if (scene == nullptr && list_count > 0) {
      uint32_t studio_mask = 0;
      for (size_t i = 0; i < list_count && i < 32; ++i) {
        studio_mask |= 1u << static_cast<uint32_t>(i);
      }
      m_receiver_mask_cpu.assign(k_gpu_driven_receiver_slot_count, studio_mask);
    }
    m_light_membership_fingerprint = light_membership_fp;
    m_lighting_mask_fingerprint = mask_fp;
  }

  m_lighting_uniform_buffers[frame_index]->upload(&ubo, sizeof(ubo));
  if (m_uploaded_lighting_mask_fingerprint[frame_index] != m_lighting_mask_fingerprint) {
    m_receiver_mask_buffers[frame_index]->upload(
        m_receiver_mask_cpu.data(), sizeof(uint32_t) * k_gpu_driven_receiver_slot_count);
    m_clustered_mask_buffers[frame_index]->upload(
        m_clustered_mask_cpu.data(),
        sizeof(uint32_t) * k_gpu_driven_receiver_slot_count *
            k_clustered_mask_words);
    m_uploaded_lighting_mask_fingerprint[frame_index] = m_lighting_mask_fingerprint;
  }
}

void DeferredRenderPath::barrierLightingHostWrites(VkCommandBuffer cmd,
                                                   uint32_t frame_index) const {
  if (cmd == VK_NULL_HANDLE || frame_index >= m_lighting_uniform_buffers.size()) {
    return;
  }
  const VkPipelineStageFlags fragment = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  auto barrier = [&](const eastl::unique_ptr<VulkanBuffer>& buffer,
                     VkAccessFlags dst) {
    if (!buffer) {
      return;
    }
    cmdBufferBarrier(cmd, buffer->getBuffer(), VK_ACCESS_HOST_WRITE_BIT, dst,
                     VK_PIPELINE_STAGE_HOST_BIT, fragment);
  };
  barrier(m_lighting_uniform_buffers[frame_index], VK_ACCESS_UNIFORM_READ_BIT);
  if (frame_index < m_receiver_mask_buffers.size()) {
    barrier(m_receiver_mask_buffers[frame_index], VK_ACCESS_SHADER_READ_BIT);
  }
  if (frame_index < m_clustered_light_buffers.size()) {
    barrier(m_clustered_light_buffers[frame_index], VK_ACCESS_SHADER_READ_BIT);
  }
  if (frame_index < m_clustered_mask_buffers.size()) {
    barrier(m_clustered_mask_buffers[frame_index], VK_ACCESS_SHADER_READ_BIT);
  }
  if (m_mesh_shadows != nullptr) {
    m_mesh_shadows->barrierPageTable(cmd, frame_index);
  }
}

void DeferredRenderPath::writeSdfgiProbeDescriptors(uint32_t frame_index) {
  if (m_vk_context == nullptr || frame_index >= m_lighting_descriptor_sets.size() ||
      m_lighting_descriptor_sets[frame_index] == VK_NULL_HANDLE) {
    return;
  }
  const bool probes_ready =
      m_sdfgi_cascade != nullptr && m_sdfgi_cascade->allProbesReady();
  eastl::array<VkImageView, k_sdfgi_cascade_count> desired{};
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    desired[c] =
        probes_ready ? m_sdfgi_cascade->probeImageView(c) : m_sdfgi_fallback_view;
  }
  if (desired == m_bound_sdfgi_probe_views[frame_index]) {
    return;
  }
  VkDescriptorImageInfo probe_infos[k_sdfgi_cascade_count]{};
  VkWriteDescriptorSet writes[k_sdfgi_cascade_count]{};
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    ASSERT(desired[c] != VK_NULL_HANDLE);
    probe_infos[c].imageView = desired[c];
    probe_infos[c].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    writes[c].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[c].dstSet = m_lighting_descriptor_sets[frame_index];
    writes[c].dstBinding = 18u + c;
    writes[c].descriptorCount = 1u;
    writes[c].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[c].pImageInfo = &probe_infos[c];
  }
  vkUpdateDescriptorSets(m_vk_context->getDevice(), k_sdfgi_cascade_count, writes,
                         0, nullptr);
  m_bound_sdfgi_probe_views[frame_index] = desired;
}

void DeferredRenderPath::writeLightingDescriptors(uint32_t frame_index,
                                                  uint32_t slot_index) {
  const GBufferSlot& slot = m_slots[slot_index];
  writeLightingDescriptorsForViews(frame_index, slot_index, slot.views[0],
                                   slot.views[1], slot.views[2]);
}

void DeferredRenderPath::writeLightingDescriptorsForViews(
    uint32_t frame_index, uint32_t slot_index, VkImageView albedo_view,
    VkImageView normal_view, VkImageView receiver_view, uint64_t albedo_id,
    uint64_t normal_id, uint64_t receiver_id) {
  // G-buffer images stay on this slot, but the VSM page table is a different
  // host-written buffer per frame. Refresh that binding even when the slot
  // matches, or one frame keeps sampling the table from before the first fill.
  if (m_vk_context != nullptr && m_mesh_shadows != nullptr &&
      frame_index < m_lighting_descriptor_sets.size() &&
      m_lighting_descriptor_sets[frame_index] != VK_NULL_HANDLE) {
    m_mesh_shadows->writeSamplingDescriptors(
        m_vk_context->getDevice(), m_lighting_descriptor_sets[frame_index], 12,
        frame_index);
  }
  writeSdfgiProbeDescriptors(frame_index);
  const eastl::array<VkImageView, k_gbuffer_plane_count> desired_views{
      albedo_view, normal_view, receiver_view};
  const eastl::array<uint64_t, k_gbuffer_plane_count> desired_ids{
      albedo_id, normal_id, receiver_id};
  if (frame_index < m_lighting_desc_slot.size() &&
      m_lighting_desc_slot[frame_index] == slot_index &&
      m_lighting_desc_views[frame_index] == desired_views &&
      m_lighting_desc_ids[frame_index] == desired_ids) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();

  VkDescriptorImageInfo plane_infos[k_gbuffer_plane_count]{};
  for (uint32_t i = 0; i < k_gbuffer_plane_count; ++i) {
    plane_infos[i].imageView = desired_views[i];
    plane_infos[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }
  VkDescriptorImageInfo depth_info{};
  depth_info.imageView = m_offscreen->getDepthImageView(slot_index);
  depth_info.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

  VkDescriptorImageInfo shadow_image_info{};
  VkDescriptorImageInfo shadow_sampler_info{};
  if (m_shadow_map != nullptr) {
    shadow_image_info.imageView = m_shadow_map->getDepthImageView();
    shadow_image_info.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    shadow_sampler_info.sampler = m_shadow_map->getComparisonSampler();
  } else if (m_fallback_texture != nullptr) {
    shadow_image_info.imageView = m_fallback_texture->getImageView();
    shadow_image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    shadow_sampler_info.sampler = m_fallback_texture->getSampler();
  } else {
    LOG_FATAL(
        "[DeferredRenderPath] Shader resource layout requires shadow bindings "
        "5 and 6, but neither a ShadowMapTarget nor a fallback texture is "
        "available");
  }

  VkDescriptorImageInfo lut_image_info{};
  VkDescriptorImageInfo lut_sampler_info{};
  if (m_world_lut_texture != nullptr &&
      m_world_lut_texture->getImageView() != VK_NULL_HANDLE) {
    lut_image_info.imageView = m_world_lut_texture->getImageView();
    lut_image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    lut_sampler_info.sampler = m_world_lut_sampler != VK_NULL_HANDLE
                                   ? m_world_lut_sampler
                                   : m_world_lut_texture->getSampler();
  } else if (m_fallback_texture != nullptr) {
    lut_image_info.imageView = m_fallback_texture->getImageView();
    lut_image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    lut_sampler_info.sampler = m_fallback_texture->getSampler();
  } else {
    lut_image_info = shadow_image_info;
    lut_sampler_info = shadow_sampler_info;
  }

  VkWriteDescriptorSet writes[8]{};
  for (uint32_t i = 0; i < 8; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = m_lighting_descriptor_sets[frame_index];
    writes[i].descriptorCount = 1;
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  }
  writes[0].dstBinding = 1;
  writes[0].pImageInfo = &plane_infos[0];
  writes[1].dstBinding = 2;
  writes[1].pImageInfo = &plane_infos[1];
  writes[2].dstBinding = 3;
  writes[2].pImageInfo = &plane_infos[2];
  writes[3].dstBinding = 4;
  writes[3].pImageInfo = &depth_info;
  writes[4].dstBinding = 5;
  writes[4].pImageInfo = &shadow_image_info;
  writes[5].dstBinding = 6;
  writes[5].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[5].pImageInfo = &shadow_sampler_info;
  writes[6].dstBinding = 16;
  writes[6].pImageInfo = &lut_image_info;
  writes[7].dstBinding = 17;
  writes[7].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[7].pImageInfo = &lut_sampler_info;
  vkUpdateDescriptorSets(device, 8, writes, 0, nullptr);
  if (m_mesh_shadows != nullptr) {
    m_mesh_shadows->writeSamplingDescriptors(
        device, m_lighting_descriptor_sets[frame_index], 12, frame_index);
  }
  if (frame_index < m_lighting_desc_slot.size()) {
    m_lighting_desc_slot[frame_index] = slot_index;
    m_lighting_desc_views[frame_index] = desired_views;
    m_lighting_desc_ids[frame_index] = desired_ids;
  }
}

void DeferredRenderPath::writeFroxelDescriptors(uint32_t frame_index) {
  if (frame_index >= kDeferredDescriptorFrames || m_vk_context == nullptr) {
    return;
  }
  if (frame_index < m_froxel_desc_written.size() &&
      m_froxel_desc_written[frame_index] != 0) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();

  if (m_lighting_descriptor_sets[frame_index] != VK_NULL_HANDLE &&
      m_lighting_uniform_buffers[frame_index] &&
      m_receiver_mask_buffers[frame_index] &&
      m_clustered_light_buffers[frame_index] &&
      m_froxel_index_buffers.size() > frame_index &&
      m_froxel_index_buffers[frame_index] &&
      m_froxel_count_buffers.size() > frame_index &&
      m_froxel_count_buffers[frame_index] &&
      m_clustered_mask_buffers[frame_index]) {
    VkDescriptorBufferInfo ubo{};
    ubo.buffer = m_lighting_uniform_buffers[frame_index]->getBuffer();
    ubo.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo masks{};
    masks.buffer = m_receiver_mask_buffers[frame_index]->getBuffer();
    masks.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo clustered{};
    clustered.buffer = m_clustered_light_buffers[frame_index]->getBuffer();
    clustered.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo indices{};
    indices.buffer = m_froxel_index_buffers[frame_index]->getBuffer();
    indices.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo counts{};
    counts.buffer = m_froxel_count_buffers[frame_index]->getBuffer();
    counts.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo clustered_masks{};
    clustered_masks.buffer = m_clustered_mask_buffers[frame_index]->getBuffer();
    clustered_masks.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet writes[6]{};
    for (VkWriteDescriptorSet& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = m_lighting_descriptor_sets[frame_index];
      write.descriptorCount = 1;
      write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &ubo;
    writes[1].dstBinding = 7;
    writes[1].pBufferInfo = &masks;
    writes[2].dstBinding = 8;
    writes[2].pBufferInfo = &clustered;
    writes[3].dstBinding = 9;
    writes[3].pBufferInfo = &indices;
    writes[4].dstBinding = 10;
    writes[4].pBufferInfo = &counts;
    writes[5].dstBinding = 11;
    writes[5].pBufferInfo = &clustered_masks;
    vkUpdateDescriptorSets(device, 6, writes, 0, nullptr);
  }

  if (m_froxel_fill_descriptor_sets[frame_index] == VK_NULL_HANDLE ||
      !m_froxel_fill_ubos[frame_index] || !m_clustered_light_buffers[frame_index] ||
      m_froxel_index_buffers.size() <= frame_index ||
      !m_froxel_index_buffers[frame_index] ||
      m_froxel_count_buffers.size() <= frame_index ||
      !m_froxel_count_buffers[frame_index] ||
      !m_froxel_overflow_buffers[frame_index]) {
    return;
  }

  VkDescriptorBufferInfo fill_ubo{};
  fill_ubo.buffer = m_froxel_fill_ubos[frame_index]->getBuffer();
  fill_ubo.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo fill_clustered{};
  fill_clustered.buffer = m_clustered_light_buffers[frame_index]->getBuffer();
  fill_clustered.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo fill_indices{};
  fill_indices.buffer = m_froxel_index_buffers[frame_index]->getBuffer();
  fill_indices.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo fill_counts{};
  fill_counts.buffer = m_froxel_count_buffers[frame_index]->getBuffer();
  fill_counts.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo fill_overflow{};
  fill_overflow.buffer = m_froxel_overflow_buffers[frame_index]->getBuffer();
  fill_overflow.range = VK_WHOLE_SIZE;

  VkWriteDescriptorSet fill_writes[5]{};
  for (VkWriteDescriptorSet& write : fill_writes) {
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = m_froxel_fill_descriptor_sets[frame_index];
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  }
  fill_writes[0].dstBinding = 0;
  fill_writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  fill_writes[0].pBufferInfo = &fill_ubo;
  fill_writes[1].dstBinding = 1;
  fill_writes[1].pBufferInfo = &fill_clustered;
  fill_writes[2].dstBinding = 2;
  fill_writes[2].pBufferInfo = &fill_indices;
  fill_writes[3].dstBinding = 3;
  fill_writes[3].pBufferInfo = &fill_counts;
  fill_writes[4].dstBinding = 4;
  fill_writes[4].pBufferInfo = &fill_overflow;
  vkUpdateDescriptorSets(device, 5, fill_writes, 0, nullptr);
  if (frame_index < m_froxel_desc_written.size()) {
    m_froxel_desc_written[frame_index] = 1;
  }
}

void DeferredRenderPath::createFroxelFillPipeline() {
  ASSERT(m_vk_context);
  ASSERT(m_slang_compiler);
  uint32_t bindings[k_max_expected_descriptor_bindings];
  uint32_t sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind kinds[k_max_expected_descriptor_bindings]{};
  uint32_t binding_count = 0;
  fillFroxelFillExpectedBindings(bindings, sets, &binding_count, kinds);

  const SlangCompiler::ComputeProgramResult program =
      m_slang_compiler->compileComputeProgram("engine/shaders/froxel_fill.slang",
                                              "main");
  if (!shaderResourceBindingsMatch(program.layout, bindings, binding_count, sets,
                                   kinds)) {
    LOG_FATAL(
        "[DeferredRenderPath] froxel_fill.slang resource layout does not match "
        "record-path bindings (extracted {}, expected {})",
        program.layout.count, binding_count);
  }

  eastl::vector<VkDescriptorSetLayoutBinding> layout_bindings;
  for (uint32_t i = 0; i < program.layout.count; ++i) {
    const ShaderResourceBinding& resource = program.layout.bindings[i];
    if (resource.set != 0) {
      continue;
    }
    VkDescriptorSetLayoutBinding b{};
    b.binding = resource.binding;
    b.descriptorType = descriptorType(resource.kind);
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    layout_bindings.push_back(b);
  }

  VkDevice device = m_vk_context->getDevice();
  VkDescriptorSetLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout_info.bindingCount = static_cast<uint32_t>(layout_bindings.size());
  layout_info.pBindings = layout_bindings.data();
  const VkResult layout_result = vkCreateDescriptorSetLayout(
      device, &layout_info, nullptr, &m_froxel_fill_set_layout);
  if (layout_result != VK_SUCCESS) {
    LOG_FATAL(
        "[DeferredRenderPath] froxel fill vkCreateDescriptorSetLayout failed: "
        "{}",
        static_cast<int>(layout_result));
  }

  VkPipelineLayoutCreateInfo pipe_layout_info{};
  pipe_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pipe_layout_info.setLayoutCount = 1;
  pipe_layout_info.pSetLayouts = &m_froxel_fill_set_layout;
  const VkResult pipe_layout_result = vkCreatePipelineLayout(
      device, &pipe_layout_info, nullptr, &m_froxel_fill_pipe_layout);
  if (pipe_layout_result != VK_SUCCESS) {
    LOG_FATAL(
        "[DeferredRenderPath] froxel fill vkCreatePipelineLayout failed: {}",
        static_cast<int>(pipe_layout_result));
  }

  VkShaderModuleCreateInfo module_info{};
  module_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  module_info.codeSize = program.compute.spirv_code.size();
  module_info.pCode =
      reinterpret_cast<const uint32_t*>(program.compute.spirv_code.data());
  VkShaderModule module = VK_NULL_HANDLE;
  const VkResult module_result =
      vkCreateShaderModule(device, &module_info, nullptr, &module);
  if (module_result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] froxel fill vkCreateShaderModule failed: {}",
              static_cast<int>(module_result));
  }
  m_froxel_fill_pipeline = createVkComputePipeline(
      device, m_froxel_fill_pipe_layout, module,
      program.compute.entry_point_name.c_str());
  vkDestroyShaderModule(device, module, nullptr);
}

void DeferredRenderPath::destroyFroxelFillPipeline() {
  if (m_vk_context == nullptr) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();
  if (m_froxel_fill_pipeline != VK_NULL_HANDLE) {
    vkDestroyPipeline(device, m_froxel_fill_pipeline, nullptr);
    m_froxel_fill_pipeline = VK_NULL_HANDLE;
  }
  if (m_froxel_fill_pipe_layout != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(device, m_froxel_fill_pipe_layout, nullptr);
    m_froxel_fill_pipe_layout = VK_NULL_HANDLE;
  }
  if (m_froxel_fill_set_layout != VK_NULL_HANDLE) {
    vkDestroyDescriptorSetLayout(device, m_froxel_fill_set_layout, nullptr);
    m_froxel_fill_set_layout = VK_NULL_HANDLE;
  }
}

void DeferredRenderPath::createVrsSobelPipeline() {
  ASSERT(m_vk_context);
  ASSERT(m_slang_compiler);
  uint32_t bindings[k_max_expected_descriptor_bindings];
  uint32_t sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind kinds[k_max_expected_descriptor_bindings]{};
  uint32_t binding_count = 0;
  fillVrsSobelExpectedBindings(bindings, sets, &binding_count, kinds);

  const SlangCompiler::ComputeProgramResult program =
      m_slang_compiler->compileComputeProgram("engine/shaders/vrs_sobel.slang",
                                              "main");
  if (!shaderResourceBindingsMatch(program.layout, bindings, binding_count, sets,
                                   kinds)) {
    LOG_FATAL(
        "[DeferredRenderPath] vrs_sobel.slang resource layout does not match "
        "record-path bindings (extracted {}, expected {})",
        program.layout.count, binding_count);
  }

  eastl::vector<VkDescriptorSetLayoutBinding> layout_bindings;
  for (uint32_t i = 0; i < program.layout.count; ++i) {
    const ShaderResourceBinding& resource = program.layout.bindings[i];
    if (resource.set != 0) {
      continue;
    }
    VkDescriptorSetLayoutBinding b{};
    b.binding = resource.binding;
    b.descriptorType = descriptorType(resource.kind);
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    layout_bindings.push_back(b);
  }

  VkDevice device = m_vk_context->getDevice();
  VkDescriptorSetLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout_info.bindingCount = static_cast<uint32_t>(layout_bindings.size());
  layout_info.pBindings = layout_bindings.data();
  const VkResult layout_result = vkCreateDescriptorSetLayout(
      device, &layout_info, nullptr, &m_vrs_sobel_set_layout);
  if (layout_result != VK_SUCCESS) {
    LOG_FATAL(
        "[DeferredRenderPath] VRS Sobel vkCreateDescriptorSetLayout failed: {}",
        static_cast<int>(layout_result));
  }

  VkPipelineLayoutCreateInfo pipe_layout_info{};
  pipe_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pipe_layout_info.setLayoutCount = 1;
  pipe_layout_info.pSetLayouts = &m_vrs_sobel_set_layout;
  const VkResult pipe_layout_result = vkCreatePipelineLayout(
      device, &pipe_layout_info, nullptr, &m_vrs_sobel_pipe_layout);
  if (pipe_layout_result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] VRS Sobel vkCreatePipelineLayout failed: {}",
              static_cast<int>(pipe_layout_result));
  }

  VkShaderModuleCreateInfo module_info{};
  module_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  module_info.codeSize = program.compute.spirv_code.size();
  module_info.pCode =
      reinterpret_cast<const uint32_t*>(program.compute.spirv_code.data());
  VkShaderModule module = VK_NULL_HANDLE;
  const VkResult module_result =
      vkCreateShaderModule(device, &module_info, nullptr, &module);
  if (module_result != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] VRS Sobel vkCreateShaderModule failed: {}",
              static_cast<int>(module_result));
  }
  m_vrs_sobel_pipeline = createVkComputePipeline(
      device, m_vrs_sobel_pipe_layout, module,
      program.compute.entry_point_name.c_str());
  vkDestroyShaderModule(device, module, nullptr);
}

void DeferredRenderPath::destroyVrsSobelPipeline() {
  if (m_vk_context == nullptr) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();
  if (m_vrs_sobel_pipeline != VK_NULL_HANDLE) {
    vkDestroyPipeline(device, m_vrs_sobel_pipeline, nullptr);
    m_vrs_sobel_pipeline = VK_NULL_HANDLE;
  }
  if (m_vrs_sobel_pipe_layout != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(device, m_vrs_sobel_pipe_layout, nullptr);
    m_vrs_sobel_pipe_layout = VK_NULL_HANDLE;
  }
  if (m_vrs_sobel_set_layout != VK_NULL_HANDLE) {
    vkDestroyDescriptorSetLayout(device, m_vrs_sobel_set_layout, nullptr);
    m_vrs_sobel_set_layout = VK_NULL_HANDLE;
  }
}

bool DeferredRenderPath::vrsAttachmentEnabled() const {
  return m_vrs_device && !editorVrsForcedOff() &&
         m_lighting_vrs_render_pass != VK_NULL_HANDLE &&
         m_lighting_vrs_pipeline != nullptr && m_vk_context != nullptr &&
         m_vk_context->cmdSetFragmentShadingRateKHR() != nullptr;
}

void DeferredRenderPath::writeVrsSobelDescriptors(uint32_t frame_index,
                                                  uint32_t slot_index) {
  if (frame_index >= kDeferredDescriptorFrames || m_vk_context == nullptr) {
    return;
  }
  const GBufferSlot& slot = m_slots[slot_index];
  VkDevice device = m_vk_context->getDevice();

  if (m_vrs_sobel_descriptor_sets[frame_index] != VK_NULL_HANDLE &&
      frame_index < m_vrs_sobel_ubos.size() && m_vrs_sobel_ubos[frame_index] &&
      slot.rate_view != VK_NULL_HANDLE) {
    VkDescriptorBufferInfo ubo{};
    ubo.buffer = m_vrs_sobel_ubos[frame_index]->getBuffer();
    ubo.range = VK_WHOLE_SIZE;
    VkDescriptorImageInfo color{};
    color.imageView = m_offscreen->getImageView(slot_index);
    color.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo rate{};
    rate.imageView = slot.rate_view;
    rate.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkWriteDescriptorSet writes[3]{};
    for (VkWriteDescriptorSet& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = m_vrs_sobel_descriptor_sets[frame_index];
      write.descriptorCount = 1;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &ubo;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[1].pImageInfo = &color;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[2].pImageInfo = &rate;
    vkUpdateDescriptorSets(device, 3, writes, 0, nullptr);
  }
}

void DeferredRenderPath::writeVrsMaskDescriptors(uint32_t frame_index,
                                                 uint32_t slot_index) {
  if (frame_index >= kDeferredDescriptorFrames || m_vk_context == nullptr) {
    return;
  }
  const GBufferSlot& slot = m_slots[slot_index];
  VkDevice device = m_vk_context->getDevice();

  if (m_vrs_mask_descriptor_sets[frame_index] != VK_NULL_HANDLE &&
      frame_index < m_vrs_mask_ubos.size() && m_vrs_mask_ubos[frame_index] &&
      slot.rate_view != VK_NULL_HANDLE) {
    VkDescriptorBufferInfo ubo{};
    ubo.buffer = m_vrs_mask_ubos[frame_index]->getBuffer();
    ubo.range = VK_WHOLE_SIZE;
    VkDescriptorImageInfo rate{};
    rate.imageView = slot.rate_view;
    rate.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet writes[2]{};
    for (VkWriteDescriptorSet& write : writes) {
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = m_vrs_mask_descriptor_sets[frame_index];
      write.descriptorCount = 1;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &ubo;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[1].pImageInfo = &rate;
    vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
  }
}

void DeferredRenderPath::recordVrsSobel(VkCommandBuffer cmd, uint32_t frame_index,
                                        uint32_t slot_index,
                                        bool frame_graph_managed) {
  if (cmd == VK_NULL_HANDLE || m_vrs_sobel_pipeline == VK_NULL_HANDLE ||
      frame_index >= kDeferredDescriptorFrames) {
    return;
  }
  const GBufferSlot& slot = m_slots[slot_index];
  if (slot.rate_image == VK_NULL_HANDLE ||
      m_vrs_sobel_descriptor_sets[frame_index] == VK_NULL_HANDLE) {
    return;
  }

  VrsSobelUniformData ubo{};
  ubo.sizes = glm::uvec4(m_width, m_height, m_rate_width, m_rate_height);
  ubo.texel = glm::vec4(static_cast<float>(m_fsr_texel.width),
                        static_cast<float>(m_fsr_texel.height),
                        k_vrs_sobel_threshold, 0.0f);
  m_vrs_sobel_ubos[frame_index]->upload(&ubo, sizeof(ubo));
  writeVrsSobelDescriptors(frame_index, slot_index);

  if (frame_graph_managed) {
    // vrs_sobel overwrites every texel of rate_image; rate_image uses
    // VK_SHARING_MODE_CONCURRENT when a dedicated compute queue is active so
    // no QFOT is required across frames or Graphics init/reads. FrameGraph
    // handles the post-dispatch timeline semaphore wait and layout barrier.
    cmdImageBarrier(cmd, slot.rate_image, VK_IMAGE_LAYOUT_UNDEFINED,
                    VK_IMAGE_LAYOUT_GENERAL, 0u, VK_ACCESS_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  } else {
    cmdImageBarrier(
        cmd, slot.rate_image,
        VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR,
        VK_ACCESS_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_vrs_sobel_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                          m_vrs_sobel_pipe_layout, 0, 1,
                          &m_vrs_sobel_descriptor_sets[frame_index], 0, nullptr);
  const uint32_t groups_x = (m_rate_width + 15u) / 16u;
  const uint32_t groups_y = (m_rate_height + 15u) / 16u;
  vkCmdDispatch(cmd, std::max(1u, groups_x), std::max(1u, groups_y), 1);

  if (!frame_graph_managed) {
    cmdImageBarrier(
        cmd, slot.rate_image, VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR,
        VK_ACCESS_SHADER_WRITE_BIT,
        VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR);
  }
  const_cast<GBufferSlot&>(slot).rate_layout =
      frame_graph_managed
          ? VK_IMAGE_LAYOUT_GENERAL
          : VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
}

void DeferredRenderPath::recordVrsRateMask(VkCommandBuffer cmd,
                                           uint32_t frame_index,
                                           uint32_t slot_index,
                                           VkExtent2D extent,
                                           bool frame_graph_managed) {
  if (cmd == VK_NULL_HANDLE || m_rate_mask_pipeline == nullptr ||
      m_rate_mask_render_pass == VK_NULL_HANDLE ||
      frame_index >= kDeferredDescriptorFrames) {
    return;
  }
  const GBufferSlot& slot = m_slots[slot_index];
  if (slot.rate_image == VK_NULL_HANDLE ||
      slot.lighting_framebuffer == VK_NULL_HANDLE ||
      m_vrs_mask_descriptor_sets[frame_index] == VK_NULL_HANDLE) {
    return;
  }

  VrsRateMaskUniformData ubo{};
  ubo.sizes = glm::uvec4(m_width, m_height, m_rate_width, m_rate_height);
  ubo.texel = glm::vec4(static_cast<float>(m_fsr_texel.width),
                        static_cast<float>(m_fsr_texel.height), 0.0f, 0.0f);
  m_vrs_mask_ubos[frame_index]->upload(&ubo, sizeof(ubo));
  writeVrsMaskDescriptors(frame_index, slot_index);

  if (!frame_graph_managed) {
    cmdImageBarrier(
        cmd, slot.rate_image,
        VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR,
        VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  }

  VkRenderPassBeginInfo rp_begin{};
  rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rp_begin.renderPass = m_rate_mask_render_pass;
  rp_begin.framebuffer = slot.lighting_framebuffer;
  rp_begin.renderArea.extent = extent;
  vkCmdBeginRenderPass(cmd, &rp_begin, VK_SUBPASS_CONTENTS_INLINE);
  VulkanPipeline* native = m_rate_mask_pipeline->nativePipeline();
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    native->getGraphicsPipeline());
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          native->getPipelineLayout(), 0, 1,
                          &m_vrs_mask_descriptor_sets[frame_index], 0, nullptr);
  bindViewportScissor(cmd, extent.width, extent.height);
  vkCmdDraw(cmd, 3, 1, 0, 0);
  vkCmdEndRenderPass(cmd);

  if (!frame_graph_managed) {
    cmdImageBarrier(
        cmd, slot.rate_image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR,
        VK_ACCESS_SHADER_READ_BIT,
        VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR);
  }
}

void DeferredRenderPath::recreateFroxelGridBuffers(uint32_t width,
                                                   uint32_t height) {
  if (m_vk_allocator == nullptr) {
    return;
  }
  const FroxelGridDim dim = makeFroxelGridDim(width, height);
  const bool same_dim =
      dim.tiles_x == m_froxel_dim.tiles_x && dim.tiles_y == m_froxel_dim.tiles_y &&
      dim.slices == m_froxel_dim.slices &&
      dim.tile_size_px == m_froxel_dim.tile_size_px &&
      dim.width_px == m_froxel_dim.width_px &&
      dim.height_px == m_froxel_dim.height_px;
  if (same_dim && m_froxel_index_buffers.size() == kDeferredDescriptorFrames &&
      m_froxel_count_buffers.size() == kDeferredDescriptorFrames &&
      m_froxel_index_buffers[0] && m_froxel_count_buffers[0]) {
    return;
  }
  m_froxel_dim = dim;
  m_froxel_desc_written.fill(0);

  auto reset_list = [](eastl::vector<eastl::unique_ptr<VulkanBuffer>>& list) {
    for (eastl::unique_ptr<VulkanBuffer>& buf : list) {
      if (buf) {
        buf->destroy();
        buf.reset();
      }
    }
    list.clear();
    list.resize(kDeferredDescriptorFrames);
  };
  reset_list(m_froxel_index_buffers);
  reset_list(m_froxel_count_buffers);

  const VkDeviceSize index_bytes =
      sizeof(uint32_t) * std::max(1u, froxelIndexBufferCount(dim));
  const VkDeviceSize count_bytes =
      sizeof(uint32_t) * std::max(1u, froxelCount(dim));
  const uint32_t gfx_qf = m_vk_context != nullptr
                              ? m_vk_context->getGraphicsQueueFamily()
                              : VK_QUEUE_FAMILY_IGNORED;
  const uint32_t comp_qf = m_vk_context != nullptr
                               ? m_vk_context->getComputeQueueFamily()
                               : VK_QUEUE_FAMILY_IGNORED;
  for (uint32_t i = 0; i < kDeferredDescriptorFrames; ++i) {
    m_froxel_index_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_froxel_index_buffers[i]->createConcurrent(
        m_vk_allocator, index_bytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VMA_MEMORY_USAGE_GPU_ONLY, gfx_qf, comp_qf);
    m_froxel_count_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_froxel_count_buffers[i]->createConcurrent(
        m_vk_allocator, count_bytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VMA_MEMORY_USAGE_GPU_ONLY, gfx_qf, comp_qf);
  }
}

void DeferredRenderPath::recordFroxelFill(VkCommandBuffer cmd,
                                          const ForwardFrameState& frame_state,
                                          uint32_t frame_index,
                                          bool skip_output_shader_barriers) {
  if (cmd == VK_NULL_HANDLE || frame_index >= kDeferredDescriptorFrames ||
      m_froxel_fill_pipeline == VK_NULL_HANDLE ||
      m_froxel_fill_pipe_layout == VK_NULL_HANDLE ||
      m_froxel_fill_descriptor_sets[frame_index] == VK_NULL_HANDLE ||
      !m_froxel_count_buffers[frame_index] ||
      !m_froxel_overflow_buffers[frame_index] ||
      !m_froxel_overflow_readbacks[frame_index] ||
      !m_froxel_index_buffers[frame_index]) {
    return;
  }

  uint32_t dropped = 0;
  const bool read_overflow = frame_state.shading.froxel_occupancy_heatmap;
  if (read_overflow &&
      m_froxel_overflow_readbacks[frame_index]->download(&dropped,
                                                        sizeof(dropped))) {
    m_froxel_dropped_light_assignments = dropped;
    if (dropped > 0) {
      m_froxel_dropped_light_assignments_total += dropped;
      LOG_INFO(
          "[DeferredRenderPath] froxel overflow: dropped {} light assignments "
          "this frame (total {})",
          dropped, m_froxel_dropped_light_assignments_total);
    }
  }

  vkCmdFillBuffer(cmd, m_froxel_count_buffers[frame_index]->getBuffer(), 0,
                  m_froxel_count_buffers[frame_index]->getSize(), 0);
  vkCmdFillBuffer(cmd, m_froxel_overflow_buffers[frame_index]->getBuffer(), 0,
                  m_froxel_overflow_buffers[frame_index]->getSize(), 0);

  VkBufferMemoryBarrier fill_barriers[2]{};
  for (VkBufferMemoryBarrier& barrier : fill_barriers) {
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.offset = 0;
    barrier.size = VK_WHOLE_SIZE;
  }
  fill_barriers[0].buffer = m_froxel_count_buffers[frame_index]->getBuffer();
  fill_barriers[1].buffer = m_froxel_overflow_buffers[frame_index]->getBuffer();
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 2,
                       fill_barriers, 0, nullptr);

  if (m_uploaded_clustered_light_count > 0) {
    const uint32_t cells = froxelCount(m_froxel_dim);
    const VkDeviceSize count_bytes =
        sizeof(uint32_t) * std::max(1u, cells);
    const VkDeviceSize index_bytes =
        sizeof(uint32_t) * std::max(1u, froxelIndexBufferCount(m_froxel_dim));
    if (m_froxel_count_buffers[frame_index]->getSize() < count_bytes ||
        m_froxel_index_buffers[frame_index]->getSize() < index_bytes) {
      LOG_ERROR(
          "[DeferredRenderPath] froxel buffers smaller than UBO grid "
          "({}x{}x{}); skipping fill",
          m_froxel_dim.tiles_x, m_froxel_dim.tiles_y, m_froxel_dim.slices);
    } else {
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                        m_froxel_fill_pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                              m_froxel_fill_pipe_layout, 0, 1,
                              &m_froxel_fill_descriptor_sets[frame_index], 0,
                              nullptr);
      const uint32_t groups_x = ceilDivU32(m_froxel_dim.tiles_x, 4u);
      const uint32_t groups_y = ceilDivU32(m_froxel_dim.tiles_y, 4u);
      const uint32_t groups_z = ceilDivU32(m_froxel_dim.slices, 4u);
      vkCmdDispatch(cmd, std::max(1u, groups_x), std::max(1u, groups_y),
                    std::max(1u, groups_z));
    }
  }

  cmdBufferBarrier(cmd, m_froxel_overflow_buffers[frame_index]->getBuffer(),
                   VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_TRANSFER_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT);
  if (read_overflow) {
    VkBufferCopy overflow_copy{};
    overflow_copy.size = sizeof(uint32_t);
    vkCmdCopyBuffer(cmd, m_froxel_overflow_buffers[frame_index]->getBuffer(),
                    m_froxel_overflow_readbacks[frame_index]->getBuffer(), 1,
                    &overflow_copy);
    cmdBufferBarrier(cmd, m_froxel_overflow_readbacks[frame_index]->getBuffer(),
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT);
  }

  if (!skip_output_shader_barriers) {
    cmdBufferBarrier(cmd, m_froxel_index_buffers[frame_index]->getBuffer(),
                     VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    cmdBufferBarrier(cmd, m_froxel_count_buffers[frame_index]->getBuffer(),
                     VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_ACCESS_SHADER_READ_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                         VK_PIPELINE_STAGE_TRANSFER_BIT,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  }
}

void DeferredRenderPath::cmdBarrierForLoadPass(VkCommandBuffer cmd) {
  // Lighting wrote the offscreen color; G-buffer wrote depth and lighting read
  // it. The LOAD overlay pass expects SHADER_READ_ONLY /
  // DEPTH_STENCIL_READ_ONLY as initial layouts and reads both as attachments.
  VkImageMemoryBarrier barriers[2]{};
  barriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barriers[0].image = m_offscreen->getImage();
  barriers[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  barriers[0].subresourceRange.levelCount = 1;
  barriers[0].subresourceRange.layerCount = 1;
  barriers[0].oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  barriers[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  barriers[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  barriers[0].dstAccessMask =
      VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

  barriers[1] = barriers[0];
  barriers[1].image = m_offscreen->getDepthImage();
  barriers[1].subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
  barriers[1].oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  barriers[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  barriers[1].srcAccessMask =
      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
  barriers[1].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                              VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

  vkCmdPipelineBarrier(cmd,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                           VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
                           VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                           VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                       0, 0, nullptr, 0, nullptr, 2, barriers);
}

bool DeferredRenderPath::prepareViewportRecord(uint32_t frame_index,
                                               VkExtent2D* extent,
                                               uint32_t* slot_index) const {
  ASSERT(m_vk_context);
  ASSERT(m_offscreen);
  ASSERT(m_forward_path);
  ASSERT(extent);
  ASSERT(slot_index);

  const VkExtent2D current = m_offscreen->getExtent();
  if (current.width == 0 || current.height == 0) {
    return false;
  }
  if (current.width != m_width || current.height != m_height) {
    // Recreating both FIF G-buffer sets here would destroy in-flight
    // framebuffers. applyDeferredOffscreenResize waits idle, then dropGpuTargets
    // before OffscreenRenderTarget::resize.
    return false;
  }

  ASSERT(frame_index < kDeferredDescriptorFrames);
  const uint32_t slot = m_offscreen->getActiveBufferIndex();
  const GBufferSlot& slot_data = m_slots[slot];
  ASSERT(slot_data.gbuffer_framebuffer != VK_NULL_HANDLE);
  ASSERT(slot_data.lighting_framebuffer != VK_NULL_HANDLE);
  *extent = current;
  *slot_index = slot;
  return true;
}

void DeferredRenderPath::recordGBufferPass(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    const ForwardOpaqueDraw* opaque_draws, uint32_t opaque_draw_count,
    uint32_t frame_index, GpuDrivenRenderer* gpu_driven,
    const GpuDrivenDraw* gpu_draws, uint32_t gpu_draw_count,
    SecondaryStream stream) {
  VkExtent2D extent{};
  uint32_t slot_index = 0;
  if (!prepareViewportRecord(frame_index, &extent, &slot_index)) {
    if (g_runtime_global_context.m_render_system) {
      g_runtime_global_context.m_render_system->requestViewportRedraw();
    }
    return;
  }

  const GBufferSlot& slot = m_slots[slot_index];
  SecondaryCommandBufferPool& pool = m_vk_context->secondaryCommandBuffers();
  ASSERT(pool.isAllocated());

  const bool record_gpu = gpu_driven != nullptr && gpu_draws != nullptr &&
                          gpu_draw_count > 0;
  const bool viewport_stream = stream == SecondaryStream::viewport;
  const uint32_t gpu_view_slot = GpuDrivenRenderer::viewSlotForCameraPreview(
      stream == SecondaryStream::camera_preview);
  if (record_gpu) {
    if (viewport_stream) {
      GpuPassScope gpu(frameGpuQueries(), command_buffer,
                       GpuTimestampZone::internal_cull);
      BLUNDER_TRACY_VK_ZONE(frameTracyVk(), command_buffer, "cull");
      gpu_driven->uploadAndCull(
          command_buffer, frame_index, gpu_draws, gpu_draw_count, frame_state,
          viewport_stream && frame_state.camera_distance < 2000.0f,
          /*copy_hud_counts=*/true, gpu_view_slot);
    } else {
      gpu_driven->uploadAndCull(
          command_buffer, frame_index, gpu_draws, gpu_draw_count, frame_state,
          false, /*copy_hud_counts=*/false, gpu_view_slot);
    }
  }

  if (viewport_stream || stream == SecondaryStream::immediate) {
    PhysicsFrameTimer shadow_timer(&PhysicsFrameTrace::record_shadow_ms);
    if (viewport_stream) {
      GpuPassScope gpu(frameGpuQueries(), command_buffer,
                       GpuTimestampZone::internal_shadow);
      BLUNDER_TRACY_VK_ZONE(frameTracyVk(), command_buffer, "shadow");
      m_forward_path->recordShadowPass(command_buffer, frame_state, opaque_draws,
                                       opaque_draw_count, frame_index, stream,
                                       frame_index,
                                       record_gpu ? gpu_driven : nullptr, gpu_draws,
                                       gpu_draw_count);
    } else {
      m_forward_path->recordShadowPass(command_buffer, frame_state, opaque_draws,
                                       opaque_draw_count, frame_index, stream,
                                       frame_index,
                                       record_gpu ? gpu_driven : nullptr, gpu_draws,
                                       gpu_draw_count);
    }
  }

  {
    PhysicsFrameTimer gbuffer_timer(&PhysicsFrameTrace::record_gbuffer_ms);
    VkClearValue clears[k_gbuffer_plane_count + 1]{};
    clears[0].color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    clears[1].color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    clears[2].color.uint32[0] = k_receiver_no_geometry;
    clears[k_gbuffer_plane_count].depthStencil = {1.0f, 0};

    VkRenderPassBeginInfo rp_begin{};
    rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp_begin.renderPass = m_gbuffer_render_pass;
    rp_begin.framebuffer = slot.gbuffer_framebuffer;
    rp_begin.renderArea.extent = extent;
    rp_begin.clearValueCount = k_gbuffer_plane_count + 1;
    rp_begin.pClearValues = clears;
    vkCmdBeginRenderPass(command_buffer, &rp_begin,
                         VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
    m_offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

    const VkCommandBuffer gbuffer_secondary =
        pool.begin(stream, SecondaryPass::gbuffer_opaque, frame_index,
                   m_gbuffer_render_pass, slot.gbuffer_framebuffer);
    bindViewportScissor(gbuffer_secondary, extent.width, extent.height);
    drawGBufferList(gbuffer_secondary, frame_state, opaque_draws,
                    opaque_draw_count, frame_index);
    if (record_gpu) {
      gpu_driven->recordGBufferIndirect(gbuffer_secondary, frame_index,
                                        frame_state, false, m_fallback_texture,
                                        gpu_view_slot);
    }
    pool.end(stream, SecondaryPass::gbuffer_opaque, frame_index);
    SecondaryCommandBufferPool::execute(command_buffer, gbuffer_secondary);
    vkCmdEndRenderPass(command_buffer);
    m_offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

    const bool late = record_gpu && gpu_driven->latePassEnabled() &&
                      m_gbuffer_load_render_pass != VK_NULL_HANDLE;
    if (late) {
      gpu_driven->recordBuildHiZ(command_buffer, frame_index,
                                 m_offscreen->getDepthImageView(slot_index),
                                 extent.width, extent.height,
                                 m_offscreen->getDepthImage(slot_index));
      gpu_driven->resolveLateOcclusion(command_buffer, frame_index,
                                       frame_state.projection * frame_state.view,
                                       frame_state.camera_position);
      VkRenderPassBeginInfo load_begin{};
      load_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
      load_begin.renderPass = m_gbuffer_load_render_pass;
      load_begin.framebuffer = slot.gbuffer_framebuffer;
      load_begin.renderArea.extent = extent;
      vkCmdBeginRenderPass(command_buffer, &load_begin,
                           VK_SUBPASS_CONTENTS_INLINE);
      m_offscreen->setDepthLayout(
          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
      bindViewportScissor(command_buffer, extent.width, extent.height);
      gpu_driven->recordGBufferIndirect(command_buffer, frame_index, frame_state,
                                        true, m_fallback_texture,
                                        gpu_view_slot);
      vkCmdEndRenderPass(command_buffer);
      m_offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    }

    if (m_mesh_shadows != nullptr && m_mesh_shadows->vsmEnabled()) {
      m_mesh_shadows->recordPageMark(
          command_buffer, m_offscreen->getDepthImageView(slot_index),
          m_offscreen->getDepthImage(slot_index), extent.width, extent.height,
          glm::inverse(frame_state.projection * frame_state.view), frame_index);
    }

    if (record_gpu && (viewport_stream || late)) {
      gpu_driven->recordBuildHiZ(command_buffer, frame_index,
                                 m_offscreen->getDepthImageView(slot_index),
                                 extent.width, extent.height,
                                 m_offscreen->getDepthImage(slot_index));
    }
  }
}

void DeferredRenderPath::recordLightingPass(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    const ForwardOpaqueDraw* opaque_draws, uint32_t opaque_draw_count,
    const ForwardOpaqueDraw* transparent_draws,
    uint32_t transparent_draw_count, uint32_t frame_index,
    GpuDrivenRenderer* gpu_driven, SecondaryStream stream, bool draw_overlays) {
  PhysicsFrameTimer lighting_timer(&PhysicsFrameTrace::record_lighting_ms);
  VkExtent2D extent{};
  uint32_t slot_index = 0;
  if (!prepareViewportRecord(frame_index, &extent, &slot_index)) {
    if (g_runtime_global_context.m_render_system) {
      g_runtime_global_context.m_render_system->requestViewportRedraw();
    }
    return;
  }

  const GBufferSlot& slot = m_slots[slot_index];
  SecondaryCommandBufferPool& pool = m_vk_context->secondaryCommandBuffers();
  ASSERT(pool.isAllocated());

  const bool use_clustered_froxels = stream == SecondaryStream::viewport;
  const bool use_hdr = frame_state.defer_display_to_fog &&
                       m_lighting_hdr_render_pass != VK_NULL_HANDLE &&
                       m_lighting_hdr_pipeline != nullptr &&
                       slot.lighting_hdr_framebuffer != VK_NULL_HANDLE;
  const bool use_vrs = !use_hdr && stream == SecondaryStream::viewport &&
                       vrsAttachmentEnabled() &&
                       slot.lighting_vrs_framebuffer != VK_NULL_HANDLE &&
                       m_lighting_vrs_pipeline != nullptr;
  VkRenderPass lighting_rp =
      use_hdr ? m_lighting_hdr_render_pass
              : (use_vrs ? m_lighting_vrs_render_pass : m_lighting_render_pass);
  VkFramebuffer lighting_fb =
      use_hdr ? slot.lighting_hdr_framebuffer
              : (use_vrs ? slot.lighting_vrs_framebuffer : slot.lighting_framebuffer);
  vulkan_backend::VulkanGraphicsPipeline* lighting_pipe =
      use_hdr ? m_lighting_hdr_pipeline.get()
              : (use_vrs ? m_lighting_vrs_pipeline.get() : m_lighting_pipeline.get());
  ASSERT(lighting_pipe != nullptr && lighting_pipe->nativePipeline() != nullptr);

  // Lighting: fullscreen triangle into the offscreen color (CLEAR).
  {
    uploadFroxelUniforms(frame_state, frame_index, use_clustered_froxels);
    uploadLightingUniforms(frame_state, opaque_draws, opaque_draw_count,
                           frame_index, gpu_driven, use_clustered_froxels);
    barrierLightingHostWrites(command_buffer, frame_index);
    writeLightingDescriptors(frame_index, slot_index);
    writeFroxelDescriptors(frame_index);
    if (use_clustered_froxels) {
      GpuPassScope gpu(frameGpuQueries(), command_buffer,
                       GpuTimestampZone::internal_froxel);
      BLUNDER_TRACY_VK_ZONE(frameTracyVk(), command_buffer, "froxel");
      recordFroxelFill(command_buffer, frame_state, frame_index);
    } else {
      // Clear froxel light counts to 0 without dispatching clustered fill
      // (m_uploaded_clustered_light_count == 0 when use_clustered_froxels is false).
      recordFroxelFill(command_buffer, frame_state, frame_index);
    }

    {
      const bool viewport = stream == SecondaryStream::viewport;
      GpuPassScope gpu(viewport ? frameGpuQueries() : nullptr, command_buffer,
                       GpuTimestampZone::internal_lighting_triangle);
      BLUNDER_TRACY_VK_ZONE(viewport ? frameTracyVk() : nullptr, command_buffer,
                            "lighting.triangle");
      VkClearValue clear{};
      clear.color = {{kViewportBackgroundRgb, kViewportBackgroundRgb,
                      kViewportBackgroundRgb, 1.0f}};
      VkRenderPassBeginInfo rp_begin{};
      rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
      rp_begin.renderPass = lighting_rp;
      rp_begin.framebuffer = lighting_fb;
      rp_begin.renderArea.extent = extent;
      rp_begin.clearValueCount = 1;
      rp_begin.pClearValues = &clear;
      vkCmdBeginRenderPass(command_buffer, &rp_begin,
                           VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
      if (!use_hdr) {
        m_offscreen->setCurrentLayout(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      }

      const VkCommandBuffer lighting_secondary =
          pool.begin(stream, SecondaryPass::deferred_lighting, frame_index,
                     lighting_rp, lighting_fb);
      VulkanPipeline* native = lighting_pipe->nativePipeline();
      vkCmdBindPipeline(lighting_secondary, VK_PIPELINE_BIND_POINT_GRAPHICS,
                        native->getGraphicsPipeline());
      vkCmdBindDescriptorSets(lighting_secondary, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              native->getPipelineLayout(), 0, 1,
                              &m_lighting_descriptor_sets[frame_index], 0,
                              nullptr);
      if (use_vrs) {
        VkExtent2D fragment_size{1, 1};
        VkFragmentShadingRateCombinerOpKHR combiners[2] = {
            VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR,
            VK_FRAGMENT_SHADING_RATE_COMBINER_OP_REPLACE_KHR};
        m_vk_context->cmdSetFragmentShadingRateKHR()(lighting_secondary,
                                                     &fragment_size, combiners);
      }
      bindViewportScissor(lighting_secondary, extent.width, extent.height);
      vkCmdDraw(lighting_secondary, 3, 1, 0, 0);
      pool.end(stream, SecondaryPass::deferred_lighting, frame_index);
      SecondaryCommandBufferPool::execute(command_buffer, lighting_secondary);
      vkCmdEndRenderPass(command_buffer);
      if (!use_hdr) {
        m_offscreen->setCurrentLayout(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      }
    }
  }

  if (use_hdr) {
    return;
  }

  const bool run_sobel = use_vrs && !frame_state.shading.froxel_occupancy_heatmap;
  if (run_sobel) {
    recordVrsSobel(command_buffer, frame_index, slot_index);
  }
  const bool run_mask =
      draw_overlays && stream == SecondaryStream::viewport &&
      frame_state.shading.vrs_rate_mask && use_vrs &&
      !frame_state.shading.froxel_occupancy_heatmap;
  if (run_mask) {
    recordVrsRateMask(command_buffer, frame_index, slot_index, extent);
  }

  // Barriers on the PRIMARY, then LOAD color + depth for scene overlays and
  // blend-transparent Forward draws (same secondaries as ForwardRenderPath).
  cmdBarrierForLoadPass(command_buffer);
  m_offscreen->beginLoadRenderPass(command_buffer,
                                   VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
  const uint32_t forward_descriptor_frame =
      (stream == SecondaryStream::camera_preview)
          ? ForwardRenderPath::cameraPreviewDescriptorFrame(frame_index)
          : frame_index;
  m_forward_path->recordSceneOverlayAndTransparent(
      command_buffer, m_offscreen->getLoadRenderPass(),
      m_offscreen->getFramebuffer(), extent, frame_state, transparent_draws,
      transparent_draw_count, forward_descriptor_frame, draw_overlays, stream,
      frame_index);
  m_offscreen->endLoadRenderPass(command_buffer);
}

void DeferredRenderPath::createHdrRibbonResources() {
  if (m_vk_context == nullptr || m_vk_allocator == nullptr ||
      m_lit_ribbon_pipeline == nullptr) {
    return;
  }
  constexpr uint32_t k_min_segments = 256u;
  constexpr uint32_t k_frames = VulkanSync::k_max_frames_in_flight;
  constexpr VkDeviceSize k_ubo_size = 272u;  // Line3DRibbonLitUniformData std140
  m_hdr_ribbon_uniform_buffers.resize(k_frames);
  m_hdr_ribbon_segment_buffers.resize(k_frames);
  for (uint32_t i = 0; i < k_frames; ++i) {
    m_hdr_ribbon_uniform_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_hdr_ribbon_uniform_buffers[i]->create(
        m_vk_allocator, k_ubo_size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_hdr_ribbon_segment_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_hdr_ribbon_segment_buffers[i]->create(
        m_vk_allocator,
        static_cast<VkDeviceSize>(k_min_segments * sizeof(Line3DRibbonSegment)),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
  }

  VkDevice device = m_vk_context->getDevice();
  VkDescriptorPoolSize pool_sizes[2]{};
  pool_sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  pool_sizes[0].descriptorCount = k_frames;
  pool_sizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  pool_sizes[1].descriptorCount = k_frames;
  VkDescriptorPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = pool_sizes;
  pool_info.maxSets = k_frames;
  const VkResult pool_res = vkCreateDescriptorPool(
      device, &pool_info, nullptr, &m_hdr_ribbon_descriptor_pool);
  if (pool_res != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] HDR ribbon descriptor pool failed: {}",
              static_cast<int>(pool_res));
  }

  const VkDescriptorSetLayout layout =
      m_lit_ribbon_pipeline->nativePipeline()->getDescriptorSetLayout();
  VkDescriptorSetLayout layouts[k_frames];
  for (uint32_t i = 0; i < k_frames; ++i) {
    layouts[i] = layout;
  }
  VkDescriptorSetAllocateInfo alloc_info{};
  alloc_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  alloc_info.descriptorPool = m_hdr_ribbon_descriptor_pool;
  alloc_info.descriptorSetCount = k_frames;
  alloc_info.pSetLayouts = layouts;
  const VkResult set_res = vkAllocateDescriptorSets(
      device, &alloc_info, m_hdr_ribbon_descriptor_sets.data());
  if (set_res != VK_SUCCESS) {
    LOG_FATAL("[DeferredRenderPath] HDR ribbon descriptor sets failed: {}",
              static_cast<int>(set_res));
  }
  for (uint32_t i = 0; i < k_frames; ++i) {
    VkDescriptorBufferInfo ubo_info{};
    ubo_info.buffer = m_hdr_ribbon_uniform_buffers[i]->getBuffer();
    ubo_info.offset = 0;
    ubo_info.range = k_ubo_size;
    VkDescriptorBufferInfo ssbo_info{};
    ssbo_info.buffer = m_hdr_ribbon_segment_buffers[i]->getBuffer();
    ssbo_info.offset = 0;
    ssbo_info.range = m_hdr_ribbon_segment_buffers[i]->getSize();
    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = m_hdr_ribbon_descriptor_sets[i];
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].descriptorCount = 1;
    writes[0].pBufferInfo = &ubo_info;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = m_hdr_ribbon_descriptor_sets[i];
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].descriptorCount = 1;
    writes[1].pBufferInfo = &ssbo_info;
    vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
  }
}

void DeferredRenderPath::destroyHdrRibbonResources() {
  if (m_vk_context == nullptr) {
    return;
  }
  for (auto& buf : m_hdr_ribbon_uniform_buffers) {
    if (buf) {
      buf->destroy();
      buf.reset();
    }
  }
  m_hdr_ribbon_uniform_buffers.clear();
  for (auto& buf : m_hdr_ribbon_segment_buffers) {
    if (buf) {
      buf->destroy();
      buf.reset();
    }
  }
  m_hdr_ribbon_segment_buffers.clear();
  if (m_hdr_ribbon_descriptor_pool != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(m_vk_context->getDevice(),
                            m_hdr_ribbon_descriptor_pool, nullptr);
    m_hdr_ribbon_descriptor_pool = VK_NULL_HANDLE;
  }
  m_hdr_ribbon_descriptor_sets.fill(VK_NULL_HANDLE);
}

void DeferredRenderPath::ensureHdrRibbonCapacity(uint32_t frame_slot,
                                                 uint32_t segment_count) {
  const uint32_t needed = std::max(segment_count, 1u);
  const VkDeviceSize bytes =
      static_cast<VkDeviceSize>(needed * sizeof(Line3DRibbonSegment));
  if (m_hdr_ribbon_segment_buffers[frame_slot] &&
      m_hdr_ribbon_segment_buffers[frame_slot]->getSize() >= bytes) {
    return;
  }
  uint32_t cap = 256u;
  while (cap < needed && cap < (1u << 28)) {
    cap *= 2u;
  }
  m_hdr_ribbon_segment_buffers[frame_slot]->destroy();
  m_hdr_ribbon_segment_buffers[frame_slot]->create(
      m_vk_allocator,
      static_cast<VkDeviceSize>(cap * sizeof(Line3DRibbonSegment)),
      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
  VkDescriptorBufferInfo ssbo_info{};
  ssbo_info.buffer = m_hdr_ribbon_segment_buffers[frame_slot]->getBuffer();
  ssbo_info.offset = 0;
  ssbo_info.range = m_hdr_ribbon_segment_buffers[frame_slot]->getSize();
  VkWriteDescriptorSet write{};
  write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  write.dstSet = m_hdr_ribbon_descriptor_sets[frame_slot];
  write.dstBinding = 1;
  write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  write.descriptorCount = 1;
  write.pBufferInfo = &ssbo_info;
  vkUpdateDescriptorSets(m_vk_context->getDevice(), 1, &write, 0, nullptr);
}

void DeferredRenderPath::recordHdrLitRibbons(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    uint32_t frame_index) {
  const uint32_t count = DebugDraw::litRibbonCount();
  if (count == 0u || m_lit_ribbon_pipeline == nullptr ||
      m_hdr_ribbon_render_pass == VK_NULL_HANDLE ||
      m_hdr_ribbon_descriptor_pool == VK_NULL_HANDLE) {
    return;
  }
  VkExtent2D extent{};
  uint32_t slot_index = 0;
  if (!prepareViewportRecord(frame_index, &extent, &slot_index)) {
    return;
  }
  const GBufferSlot& slot = m_slots[slot_index];
  if (slot.hdr_ribbon_framebuffer == VK_NULL_HANDLE) {
    return;
  }
  const uint32_t fslot = frame_index % VulkanSync::k_max_frames_in_flight;
  ensureHdrRibbonCapacity(fslot, count);
  m_hdr_ribbon_segment_buffers[fslot]->upload(
      DebugDraw::litRibbonData(),
      static_cast<VkDeviceSize>(count * sizeof(Line3DRibbonSegment)));

  struct Line3DRibbonLitUniformData {
    glm::mat4 view_proj{1.0f};
    glm::vec4 camera_pos{0.0f};
    glm::vec4 sky_top_energy{0.0f};
    glm::vec4 sky_horizon_curve{0.0f};
    glm::vec4 sky_sun{0.0f};
    glm::vec4 ambient_light_params{0.0f};
    glm::vec4 dir_light_colors[4]{};
    glm::vec4 dir_light_dirs[4]{};
  };
  static_assert(sizeof(Line3DRibbonLitUniformData) == 272u,
                "Line3DRibbonLitUniformData must match line3d_ribbon_lit.slang");

  Line3DRibbonLitUniformData r_ubo{};
  r_ubo.view_proj = frame_state.projection * frame_state.view;
  r_ubo.camera_pos =
      glm::vec4(frame_state.camera_position, static_cast<float>(count));
  const bool world_look = frame_state.world_look_enabled;
  if (world_look) {
    const EnvironmentComponent& env = frame_state.world_environment;
    r_ubo.sky_top_energy = glm::vec4(env.sky_top, env.sky_energy);
    r_ubo.sky_horizon_curve = glm::vec4(env.sky_horizon, env.sky_curve);
    r_ubo.sky_sun = glm::vec4(env.sun_angle_max, env.sun_curve,
                              env.background_energy,
                              std::clamp(env.sky_cover_opacity, 0.0f, 1.0f));
    const float sky_scale =
        std::clamp(env.ambient_sky_contribution, 0.0f, 1.0f) *
        std::max(env.background_energy, 0.0f);
    r_ubo.ambient_light_params =
        glm::vec4(env.sky_enabled ? 1.0f : 0.0f, sky_scale, 0.0f, 1.0f);
  } else {
    const float amb = (frame_state.shading.ambient_color.x +
                       frame_state.shading.ambient_color.y +
                       frame_state.shading.ambient_color.z) /
                      3.0f;
    r_ubo.ambient_light_params = glm::vec4(0.0f, amb, 0.0f, 0.0f);
  }

  const SceneInstance* scene =
      frame_state.live_scene_lighting ? frame_state.lighting_scene : nullptr;
  if (scene != nullptr) {
    EvaluatedLight list[k_max_deferred_light_list]{};
    const size_t list_count =
        buildDeferredFullscreenLightList(*scene, list, k_max_deferred_light_list);
    uint32_t dir_written = 0;
    for (size_t i = 0; i < list_count && dir_written < 4u; ++i) {
      if (list[i].type != LightType::directional ||
          !lightContributionIncludesIlluminate(list[i].contribution)) {
        continue;
      }
      r_ubo.dir_light_colors[dir_written] =
          glm::vec4(list[i].color_times_intensity, 1.0f);
      r_ubo.dir_light_dirs[dir_written] = glm::vec4(list[i].world_emit, 0.0f);
      ++dir_written;
    }
    r_ubo.ambient_light_params.z = static_cast<float>(dir_written);
  }
  m_hdr_ribbon_uniform_buffers[fslot]->upload(&r_ubo, sizeof(r_ubo));

  cmdImageBarrier(command_buffer, slot.hdr_color_image,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
                  VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                      VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

  VkRenderPassBeginInfo rp_begin{};
  rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rp_begin.renderPass = m_hdr_ribbon_render_pass;
  rp_begin.framebuffer = slot.hdr_ribbon_framebuffer;
  rp_begin.renderArea.extent = extent;
  vkCmdBeginRenderPass(command_buffer, &rp_begin, VK_SUBPASS_CONTENTS_INLINE);
  VulkanPipeline* native = m_lit_ribbon_pipeline->nativePipeline();
  vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    native->getGraphicsPipeline());
  vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          native->getPipelineLayout(), 0, 1,
                          &m_hdr_ribbon_descriptor_sets[fslot], 0, nullptr);
  bindViewportScissor(command_buffer, extent.width, extent.height);
  vkCmdDraw(command_buffer, 6u, count, 0u, 0u);
  vkCmdEndRenderPass(command_buffer);

  cmdImageBarrier(command_buffer, slot.hdr_color_image,
                  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                  VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT,
                  VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                      VK_PIPELINE_STAGE_TRANSFER_BIT);
}

void DeferredRenderPath::recordPostLightingPass(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    const ForwardOpaqueDraw* transparent_draws,
    uint32_t transparent_draw_count, uint32_t frame_index,
    SecondaryStream stream, bool draw_overlays) {
  VkExtent2D extent{};
  uint32_t slot_index = 0;
  if (!prepareViewportRecord(frame_index, &extent, &slot_index)) {
    return;
  }
  cmdBarrierForLoadPass(command_buffer);
  m_offscreen->beginLoadRenderPass(command_buffer,
                                   VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
  const uint32_t forward_descriptor_frame =
      (stream == SecondaryStream::camera_preview)
          ? ForwardRenderPath::cameraPreviewDescriptorFrame(frame_index)
          : frame_index;
  m_forward_path->recordSceneOverlayAndTransparent(
      command_buffer, m_offscreen->getLoadRenderPass(),
      m_offscreen->getFramebuffer(), extent, frame_state, transparent_draws,
      transparent_draw_count, forward_descriptor_frame, draw_overlays, stream,
      frame_index);
  m_offscreen->endLoadRenderPass(command_buffer);
}

VkImageView DeferredRenderPath::hdrSceneView(uint32_t frame_index) const {
  const uint32_t slot_index = m_offscreen != nullptr
                                  ? m_offscreen->getActiveBufferIndex()
                                  : (frame_index % OffscreenRenderTarget::k_buffer_count);
  return m_slots[slot_index].hdr_color_view;
}

VkImageView DeferredRenderPath::worldLutView() const {
  return m_world_lut_texture ? m_world_lut_texture->getImageView()
                             : VK_NULL_HANDLE;
}

VkBuffer DeferredRenderPath::froxelIndexBuffer(uint32_t frame_index,
                                               uint64_t* out_size) const {
  if (frame_index >= m_froxel_index_buffers.size() ||
      !m_froxel_index_buffers[frame_index]) {
    if (out_size != nullptr) {
      *out_size = 0u;
    }
    return VK_NULL_HANDLE;
  }
  const VulkanBuffer* buf = m_froxel_index_buffers[frame_index].get();
  if (out_size != nullptr) {
    *out_size = static_cast<uint64_t>(buf->getSize());
  }
  return buf->getBuffer();
}

VkBuffer DeferredRenderPath::froxelCountBuffer(uint32_t frame_index,
                                               uint64_t* out_size) const {
  if (frame_index >= m_froxel_count_buffers.size() ||
      !m_froxel_count_buffers[frame_index]) {
    if (out_size != nullptr) {
      *out_size = 0u;
    }
    return VK_NULL_HANDLE;
  }
  const VulkanBuffer* buf = m_froxel_count_buffers[frame_index].get();
  if (out_size != nullptr) {
    *out_size = static_cast<uint64_t>(buf->getSize());
  }
  return buf->getBuffer();
}

VkImage DeferredRenderPath::vrsRateImage(uint32_t slot_index) const {
  return slot_index < m_slots.size() ? m_slots[slot_index].rate_image
                                     : VK_NULL_HANDLE;
}

VkImageView DeferredRenderPath::vrsRateView(uint32_t slot_index) const {
  return slot_index < m_slots.size() ? m_slots[slot_index].rate_view
                                     : VK_NULL_HANDLE;
}

VkImageLayout DeferredRenderPath::vrsRateLayout(uint32_t slot_index) const {
  return slot_index < m_slots.size() ? m_slots[slot_index].rate_layout
                                     : VK_IMAGE_LAYOUT_UNDEFINED;
}

void DeferredRenderPath::setVrsRateLayout(uint32_t slot_index,
                                          VkImageLayout layout) {
  if (slot_index < m_slots.size()) {
    m_slots[slot_index].rate_layout = layout;
  }
}

void DeferredRenderPath::ensureFgGBufferFramebuffer(
    uint32_t slot_index, VkImageView albedo_view, VkImageView normal_view,
    VkImageView receiver_view, VkImageView depth_view, uint64_t albedo_id,
    uint64_t normal_id, uint64_t receiver_id) {
  ASSERT(slot_index < OffscreenRenderTarget::k_buffer_count);
  const eastl::array<VkImageView, k_gbuffer_plane_count + 1> desired{
      albedo_view, normal_view, receiver_view, depth_view};
  const eastl::array<uint64_t, k_gbuffer_plane_count> desired_ids{
      albedo_id, normal_id, receiver_id};
  GBufferSlot& slot = m_slots[slot_index];
  if (slot.gbuffer_framebuffer != VK_NULL_HANDLE &&
      m_bound_gbuffer_views[slot_index] == desired &&
      m_bound_gbuffer_ids[slot_index] == desired_ids) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();
  if (slot.gbuffer_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.gbuffer_framebuffer, nullptr);
    slot.gbuffer_framebuffer = VK_NULL_HANDLE;
  }
  VkFramebufferCreateInfo fb{};
  fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
  fb.renderPass = m_gbuffer_render_pass;
  fb.attachmentCount = k_gbuffer_plane_count + 1;
  fb.pAttachments = desired.data();
  fb.width = m_width;
  fb.height = m_height;
  fb.layers = 1;
  const VkResult res =
      vkCreateFramebuffer(device, &fb, nullptr, &slot.gbuffer_framebuffer);
  if (res != VK_SUCCESS) {
    LOG_FATAL(
        "[DeferredRenderPath] FG G-buffer vkCreateFramebuffer failed (slot {}): {}",
        slot_index, static_cast<int>(res));
  }
  m_bound_gbuffer_views[slot_index] = desired;
  m_bound_gbuffer_ids[slot_index] = desired_ids;
}

void DeferredRenderPath::ensureFgHdrFramebuffers(uint32_t slot_index,
                                                 VkImageView hdr_view,
                                                 VkImageView depth_view,
                                                 uint64_t hdr_id) {
  ASSERT(slot_index < OffscreenRenderTarget::k_buffer_count);
  if (hdr_view == VK_NULL_HANDLE ||
      m_lighting_hdr_render_pass == VK_NULL_HANDLE) {
    return;
  }
  const eastl::array<VkImageView, 2> desired{hdr_view, depth_view};
  GBufferSlot& slot = m_slots[slot_index];
  if (slot.lighting_hdr_framebuffer != VK_NULL_HANDLE &&
      m_bound_hdr_views[slot_index] == desired &&
      m_bound_hdr_ids[slot_index] == hdr_id) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();
  if (slot.lighting_hdr_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.lighting_hdr_framebuffer, nullptr);
    slot.lighting_hdr_framebuffer = VK_NULL_HANDLE;
  }
  if (slot.hdr_ribbon_framebuffer != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, slot.hdr_ribbon_framebuffer, nullptr);
    slot.hdr_ribbon_framebuffer = VK_NULL_HANDLE;
  }
  VkFramebufferCreateInfo hdr_fb{};
  hdr_fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
  hdr_fb.renderPass = m_lighting_hdr_render_pass;
  hdr_fb.attachmentCount = 1;
  hdr_fb.pAttachments = &hdr_view;
  hdr_fb.width = m_width;
  hdr_fb.height = m_height;
  hdr_fb.layers = 1;
  VkResult res = vkCreateFramebuffer(device, &hdr_fb, nullptr,
                                     &slot.lighting_hdr_framebuffer);
  if (res != VK_SUCCESS) {
    LOG_FATAL(
        "[DeferredRenderPath] FG HDR lighting vkCreateFramebuffer failed (slot {}): {}",
        slot_index, static_cast<int>(res));
  }
  if (m_hdr_ribbon_render_pass != VK_NULL_HANDLE &&
      depth_view != VK_NULL_HANDLE) {
    VkFramebufferCreateInfo ribbon_fb{};
    ribbon_fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    ribbon_fb.renderPass = m_hdr_ribbon_render_pass;
    ribbon_fb.attachmentCount = 2;
    ribbon_fb.pAttachments = desired.data();
    ribbon_fb.width = m_width;
    ribbon_fb.height = m_height;
    ribbon_fb.layers = 1;
    res = vkCreateFramebuffer(device, &ribbon_fb, nullptr,
                              &slot.hdr_ribbon_framebuffer);
    if (res != VK_SUCCESS) {
      LOG_FATAL(
          "[DeferredRenderPath] FG HDR ribbon vkCreateFramebuffer failed (slot {}): {}",
          slot_index, static_cast<int>(res));
    }
  }
  m_bound_hdr_views[slot_index] = desired;
  m_bound_hdr_ids[slot_index] = hdr_id;
}

void DeferredRenderPath::recordGBufferEarly(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    const ForwardOpaqueDraw* opaque_draws, uint32_t opaque_draw_count,
    uint32_t frame_index, GpuDrivenRenderer* gpu_driven,
    VkImageView albedo_view, VkImageView normal_view, VkImageView receiver_view,
    SecondaryStream stream, uint64_t albedo_id, uint64_t normal_id,
    uint64_t receiver_id) {
  if (m_offscreen == nullptr || m_width == 0 || m_height == 0) {
    return;
  }
  const VkExtent2D extent = m_offscreen->getExtent();
  if (extent.width != m_width || extent.height != m_height) {
    if (g_runtime_global_context.m_render_system) {
      g_runtime_global_context.m_render_system->requestViewportRedraw();
    }
    return;
  }
  const uint32_t slot_index = m_offscreen->getActiveBufferIndex();
  ensureFgGBufferFramebuffer(slot_index, albedo_view, normal_view,
                             receiver_view,
                             m_offscreen->getDepthImageView(slot_index),
                             albedo_id, normal_id, receiver_id);
  const GBufferSlot& slot = m_slots[slot_index];
  SecondaryCommandBufferPool& pool = m_vk_context->secondaryCommandBuffers();
  ASSERT(pool.isAllocated());
  const uint32_t gpu_view_slot = GpuDrivenRenderer::viewSlotForCameraPreview(
      stream == SecondaryStream::camera_preview);

  PhysicsFrameTimer gbuffer_timer(&PhysicsFrameTrace::record_gbuffer_ms);
  VkClearValue clears[k_gbuffer_plane_count + 1]{};
  clears[0].color = {{0.0f, 0.0f, 0.0f, 0.0f}};
  clears[1].color = {{0.0f, 0.0f, 0.0f, 0.0f}};
  clears[2].color.uint32[0] = k_receiver_no_geometry;
  clears[k_gbuffer_plane_count].depthStencil = {1.0f, 0};

  VkRenderPassBeginInfo rp_begin{};
  rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rp_begin.renderPass = m_gbuffer_render_pass;
  rp_begin.framebuffer = slot.gbuffer_framebuffer;
  rp_begin.renderArea.extent = extent;
  rp_begin.clearValueCount = k_gbuffer_plane_count + 1;
  rp_begin.pClearValues = clears;
  vkCmdBeginRenderPass(command_buffer, &rp_begin,
                       VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
  m_offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

  const VkCommandBuffer gbuffer_secondary =
      pool.begin(stream, SecondaryPass::gbuffer_opaque, frame_index,
                 m_gbuffer_render_pass, slot.gbuffer_framebuffer);
  bindViewportScissor(gbuffer_secondary, extent.width, extent.height);
  drawGBufferList(gbuffer_secondary, frame_state, opaque_draws,
                  opaque_draw_count, frame_index);
  if (gpu_driven != nullptr) {
    gpu_driven->recordGBufferIndirect(gbuffer_secondary, frame_index,
                                      frame_state, false, m_fallback_texture,
                                      gpu_view_slot);
  }
  pool.end(stream, SecondaryPass::gbuffer_opaque, frame_index);
  SecondaryCommandBufferPool::execute(command_buffer, gbuffer_secondary);
  vkCmdEndRenderPass(command_buffer);
}

void DeferredRenderPath::recordGBufferLate(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    uint32_t frame_index, GpuDrivenRenderer* gpu_driven,
    VkImageView albedo_view, VkImageView normal_view, VkImageView receiver_view,
    SecondaryStream stream, uint64_t albedo_id, uint64_t normal_id,
    uint64_t receiver_id) {
  if (m_offscreen == nullptr || gpu_driven == nullptr ||
      m_gbuffer_load_render_pass == VK_NULL_HANDLE) {
    return;
  }
  const VkExtent2D extent = m_offscreen->getExtent();
  if (extent.width != m_width || extent.height != m_height) {
    return;
  }
  const uint32_t slot_index = m_offscreen->getActiveBufferIndex();
  ensureFgGBufferFramebuffer(slot_index, albedo_view, normal_view,
                             receiver_view,
                             m_offscreen->getDepthImageView(slot_index),
                             albedo_id, normal_id, receiver_id);
  const GBufferSlot& slot = m_slots[slot_index];
  const uint32_t gpu_view_slot = GpuDrivenRenderer::viewSlotForCameraPreview(
      stream == SecondaryStream::camera_preview);

  VkRenderPassBeginInfo load_begin{};
  load_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  load_begin.renderPass = m_gbuffer_load_render_pass;
  load_begin.framebuffer = slot.gbuffer_framebuffer;
  load_begin.renderArea.extent = extent;
  vkCmdBeginRenderPass(command_buffer, &load_begin, VK_SUBPASS_CONTENTS_INLINE);
  m_offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
  bindViewportScissor(command_buffer, extent.width, extent.height);
  gpu_driven->recordGBufferIndirect(command_buffer, frame_index, frame_state,
                                    true, m_fallback_texture, gpu_view_slot);
  vkCmdEndRenderPass(command_buffer);
}

void DeferredRenderPath::recordDepthPostStage(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    uint32_t frame_index, GpuDrivenRenderer* gpu_driven) {
  if (m_offscreen == nullptr) {
    return;
  }
  const VkExtent2D extent = m_offscreen->getExtent();
  if (extent.width != m_width || extent.height != m_height) {
    return;
  }
  const uint32_t slot_index = m_offscreen->getActiveBufferIndex();
  if (m_mesh_shadows != nullptr && m_mesh_shadows->vsmEnabled()) {
    m_mesh_shadows->recordPageMark(
        command_buffer, m_offscreen->getDepthImageView(slot_index),
        m_offscreen->getDepthImage(slot_index), extent.width, extent.height,
        glm::inverse(frame_state.projection * frame_state.view), frame_index);
  }
  if (gpu_driven != nullptr) {
    gpu_driven->recordBuildHiZ(command_buffer, frame_index,
                               m_offscreen->getDepthImageView(slot_index),
                               extent.width, extent.height,
                               m_offscreen->getDepthImage(slot_index));
  }
}

void DeferredRenderPath::recordFroxelFillStage(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    uint32_t frame_index, bool use_clustered_froxels,
    bool on_async_compute_queue) {
  if (m_offscreen == nullptr || m_width == 0 || m_height == 0) {
    return;
  }
  uploadFroxelUniforms(frame_state, frame_index, use_clustered_froxels);
  if (on_async_compute_queue) {
    if (frame_index < m_froxel_fill_ubos.size() &&
        m_froxel_fill_ubos[frame_index]) {
      cmdBufferBarrier(command_buffer,
                       m_froxel_fill_ubos[frame_index]->getBuffer(),
                       VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_UNIFORM_READ_BIT,
                       VK_PIPELINE_STAGE_HOST_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    if (frame_index < m_clustered_light_buffers.size() &&
        m_clustered_light_buffers[frame_index]) {
      cmdBufferBarrier(command_buffer,
                       m_clustered_light_buffers[frame_index]->getBuffer(),
                       VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                       VK_PIPELINE_STAGE_HOST_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
  } else {
    barrierLightingHostWrites(command_buffer, frame_index);
  }
  writeFroxelDescriptors(frame_index);
  if (use_clustered_froxels && !on_async_compute_queue) {
    GpuPassScope gpu(frameGpuQueries(), command_buffer,
                     GpuTimestampZone::internal_froxel);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), command_buffer, "froxel");
    recordFroxelFill(command_buffer, frame_state, frame_index,
                     /*skip_output_shader_barriers=*/true);
  } else {
    // Compute-queue timestamp profiling (using computeTimestampValidBits()) is
    // deferred to a follow-up slice; Graphics-queue query/Tracy scopes cannot
    // be recorded on a dedicated Async Compute command buffer.
    recordFroxelFill(command_buffer, frame_state, frame_index,
                     /*skip_output_shader_barriers=*/true);
  }
}

void DeferredRenderPath::recordLightingStage(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    const ForwardOpaqueDraw* opaque_draws, uint32_t opaque_draw_count,
    uint32_t frame_index, GpuDrivenRenderer* gpu_driven,
    VkImageView albedo_view, VkImageView normal_view,
    VkImageView receiver_view, VkImageView hdr_view, SecondaryStream stream,
    uint64_t albedo_id, uint64_t normal_id, uint64_t receiver_id,
    uint64_t hdr_id, bool use_clustered_froxels) {
  PhysicsFrameTimer lighting_timer(&PhysicsFrameTrace::record_lighting_ms);
  if (m_offscreen == nullptr || m_width == 0 || m_height == 0) {
    return;
  }
  // Upload lighting UBO and receiver light masks here (after on_cull and
  // on_shadow have completed on Graphics) so gpu_driven->packedDraws() and
  // mesh_shadows sampling uniforms are current (P0-4).
  uploadLightingUniforms(frame_state, opaque_draws, opaque_draw_count,
                         frame_index, gpu_driven, use_clustered_froxels);
  barrierLightingHostWrites(command_buffer, frame_index);
  const VkExtent2D extent = m_offscreen->getExtent();
  if (extent.width != m_width || extent.height != m_height) {
    return;
  }
  const uint32_t slot_index = m_offscreen->getActiveBufferIndex();
  const bool use_hdr = frame_state.defer_display_to_fog &&
                       hdr_view != VK_NULL_HANDLE &&
                       m_lighting_hdr_render_pass != VK_NULL_HANDLE &&
                       m_lighting_hdr_pipeline != nullptr;
  if (use_hdr) {
    ensureFgHdrFramebuffers(slot_index, hdr_view,
                            m_offscreen->getDepthImageView(slot_index), hdr_id);
  }
  const GBufferSlot& slot = m_slots[slot_index];
  const bool use_vrs = !use_hdr && stream == SecondaryStream::viewport &&
                       vrsAttachmentEnabled() &&
                       slot.lighting_vrs_framebuffer != VK_NULL_HANDLE &&
                       m_lighting_vrs_pipeline != nullptr;
  VkRenderPass lighting_rp =
      use_hdr ? m_lighting_hdr_render_pass
              : (use_vrs ? m_lighting_vrs_render_pass : m_lighting_render_pass);
  VkFramebuffer lighting_fb =
      use_hdr ? slot.lighting_hdr_framebuffer
              : (use_vrs ? slot.lighting_vrs_framebuffer
                         : slot.lighting_framebuffer);
  vulkan_backend::VulkanGraphicsPipeline* lighting_pipe =
      use_hdr ? m_lighting_hdr_pipeline.get()
              : (use_vrs ? m_lighting_vrs_pipeline.get()
                         : m_lighting_pipeline.get());
  ASSERT(lighting_pipe != nullptr && lighting_pipe->nativePipeline() != nullptr);

  writeLightingDescriptorsForViews(frame_index, slot_index, albedo_view,
                                   normal_view, receiver_view, albedo_id,
                                   normal_id, receiver_id);

  const bool viewport = stream == SecondaryStream::viewport;
  GpuPassScope gpu(viewport ? frameGpuQueries() : nullptr, command_buffer,
                   GpuTimestampZone::internal_lighting_triangle);
  BLUNDER_TRACY_VK_ZONE(viewport ? frameTracyVk() : nullptr, command_buffer,
                        "lighting.triangle");
  VkClearValue clear{};
  clear.color = {{kViewportBackgroundRgb, kViewportBackgroundRgb,
                  kViewportBackgroundRgb, 1.0f}};
  VkRenderPassBeginInfo rp_begin{};
  rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rp_begin.renderPass = lighting_rp;
  rp_begin.framebuffer = lighting_fb;
  rp_begin.renderArea.extent = extent;
  rp_begin.clearValueCount = 1;
  rp_begin.pClearValues = &clear;
  vkCmdBeginRenderPass(command_buffer, &rp_begin,
                       VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
  if (!use_hdr) {
    m_offscreen->setCurrentLayout(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
  }
  SecondaryCommandBufferPool& pool = m_vk_context->secondaryCommandBuffers();
  const VkCommandBuffer lighting_secondary =
      pool.begin(stream, SecondaryPass::deferred_lighting, frame_index,
                 lighting_rp, lighting_fb);
  VulkanPipeline* native = lighting_pipe->nativePipeline();
  vkCmdBindPipeline(lighting_secondary, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    native->getGraphicsPipeline());
  vkCmdBindDescriptorSets(lighting_secondary, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          native->getPipelineLayout(), 0, 1,
                          &m_lighting_descriptor_sets[frame_index], 0, nullptr);
  if (use_vrs) {
    VkExtent2D fragment_size{1, 1};
    VkFragmentShadingRateCombinerOpKHR combiners[2] = {
        VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR,
        VK_FRAGMENT_SHADING_RATE_COMBINER_OP_REPLACE_KHR};
    m_vk_context->cmdSetFragmentShadingRateKHR()(lighting_secondary,
                                                 &fragment_size, combiners);
  }
  bindViewportScissor(lighting_secondary, extent.width, extent.height);
  vkCmdDraw(lighting_secondary, 3, 1, 0, 0);
  pool.end(stream, SecondaryPass::deferred_lighting, frame_index);
  SecondaryCommandBufferPool::execute(command_buffer, lighting_secondary);
  vkCmdEndRenderPass(command_buffer);
}

void DeferredRenderPath::recordVrsSobelStage(VkCommandBuffer command_buffer,
                                             uint32_t frame_index,
                                             uint32_t slot_index,
                                             bool frame_graph_managed) {
  recordVrsSobel(command_buffer, frame_index, slot_index, frame_graph_managed);
}

void DeferredRenderPath::recordVrsRateMaskStage(VkCommandBuffer command_buffer,
                                                uint32_t frame_index,
                                                uint32_t slot_index,
                                                bool frame_graph_managed) {
  if (m_offscreen == nullptr) {
    return;
  }
  recordVrsRateMask(command_buffer, frame_index, slot_index,
                    m_offscreen->getExtent(), frame_graph_managed);
}

void DeferredRenderPath::recordHdrLitRibbonsStage(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    uint32_t frame_index, VkImageView hdr_view, uint64_t hdr_id) {
  const uint32_t count = DebugDraw::litRibbonCount();
  if (count == 0u || m_lit_ribbon_pipeline == nullptr ||
      m_hdr_ribbon_render_pass == VK_NULL_HANDLE ||
      m_hdr_ribbon_descriptor_pool == VK_NULL_HANDLE ||
      hdr_view == VK_NULL_HANDLE || m_offscreen == nullptr) {
    return;
  }
  const VkExtent2D extent = m_offscreen->getExtent();
  if (extent.width != m_width || extent.height != m_height) {
    return;
  }
  const uint32_t slot_index = m_offscreen->getActiveBufferIndex();
  ensureFgHdrFramebuffers(slot_index, hdr_view,
                          m_offscreen->getDepthImageView(slot_index), hdr_id);
  const GBufferSlot& slot = m_slots[slot_index];
  if (slot.hdr_ribbon_framebuffer == VK_NULL_HANDLE) {
    return;
  }
  const uint32_t fslot = frame_index % VulkanSync::k_max_frames_in_flight;
  ensureHdrRibbonCapacity(fslot, count);
  m_hdr_ribbon_segment_buffers[fslot]->upload(
      DebugDraw::litRibbonData(),
      static_cast<VkDeviceSize>(count * sizeof(Line3DRibbonSegment)));

  struct Line3DRibbonLitUniformData {
    glm::mat4 view_proj{1.0f};
    glm::vec4 camera_pos{0.0f};
    glm::vec4 sky_top_energy{0.0f};
    glm::vec4 sky_horizon_curve{0.0f};
    glm::vec4 sky_sun{0.0f};
    glm::vec4 ambient_light_params{0.0f};
    glm::vec4 dir_light_colors[4]{};
    glm::vec4 dir_light_dirs[4]{};
  };
  Line3DRibbonLitUniformData r_ubo{};
  r_ubo.view_proj = frame_state.projection * frame_state.view;
  r_ubo.camera_pos =
      glm::vec4(frame_state.camera_position, static_cast<float>(count));
  const bool world_look = frame_state.world_look_enabled;
  if (world_look) {
    const EnvironmentComponent& env = frame_state.world_environment;
    r_ubo.sky_top_energy = glm::vec4(env.sky_top, env.sky_energy);
    r_ubo.sky_horizon_curve = glm::vec4(env.sky_horizon, env.sky_curve);
    r_ubo.sky_sun = glm::vec4(env.sun_angle_max, env.sun_curve,
                              env.background_energy,
                              std::clamp(env.sky_cover_opacity, 0.0f, 1.0f));
    const float sky_scale =
        std::clamp(env.ambient_sky_contribution, 0.0f, 1.0f) *
        std::max(env.background_energy, 0.0f);
    r_ubo.ambient_light_params =
        glm::vec4(env.sky_enabled ? 1.0f : 0.0f, sky_scale, 0.0f, 1.0f);
  } else {
    const float amb = (frame_state.shading.ambient_color.x +
                       frame_state.shading.ambient_color.y +
                       frame_state.shading.ambient_color.z) /
                      3.0f;
    r_ubo.ambient_light_params = glm::vec4(0.0f, amb, 0.0f, 0.0f);
  }
  const SceneInstance* scene =
      frame_state.live_scene_lighting ? frame_state.lighting_scene : nullptr;
  if (scene != nullptr) {
    EvaluatedLight list[k_max_deferred_light_list]{};
    const size_t list_count =
        buildDeferredFullscreenLightList(*scene, list, k_max_deferred_light_list);
    uint32_t dir_written = 0;
    for (size_t i = 0; i < list_count && dir_written < 4u; ++i) {
      if (list[i].type != LightType::directional ||
          !lightContributionIncludesIlluminate(list[i].contribution)) {
        continue;
      }
      r_ubo.dir_light_colors[dir_written] =
          glm::vec4(list[i].color_times_intensity, 1.0f);
      r_ubo.dir_light_dirs[dir_written] = glm::vec4(list[i].world_emit, 0.0f);
      ++dir_written;
    }
    r_ubo.ambient_light_params.z = static_cast<float>(dir_written);
  }
  m_hdr_ribbon_uniform_buffers[fslot]->upload(&r_ubo, sizeof(r_ubo));

  VkRenderPassBeginInfo rp_begin{};
  rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rp_begin.renderPass = m_hdr_ribbon_render_pass;
  rp_begin.framebuffer = slot.hdr_ribbon_framebuffer;
  rp_begin.renderArea.extent = extent;
  vkCmdBeginRenderPass(command_buffer, &rp_begin, VK_SUBPASS_CONTENTS_INLINE);
  VulkanPipeline* native = m_lit_ribbon_pipeline->nativePipeline();
  vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    native->getGraphicsPipeline());
  vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          native->getPipelineLayout(), 0, 1,
                          &m_hdr_ribbon_descriptor_sets[fslot], 0, nullptr);
  bindViewportScissor(command_buffer, extent.width, extent.height);
  vkCmdDraw(command_buffer, 6u, count, 0u, 0u);
  vkCmdEndRenderPass(command_buffer);
}

void DeferredRenderPath::recordPostLightingStage(
    VkCommandBuffer command_buffer, const ForwardFrameState& frame_state,
    const ForwardOpaqueDraw* transparent_draws,
    uint32_t transparent_draw_count, uint32_t frame_index,
    SecondaryStream stream, bool draw_overlays) {
  if (m_offscreen == nullptr) {
    return;
  }
  const VkExtent2D extent = m_offscreen->getExtent();
  if (extent.width != m_width || extent.height != m_height) {
    return;
  }
  m_offscreen->beginFgLoadDepthReadOnlyPass(
      command_buffer, VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
  const uint32_t forward_descriptor_frame =
      (stream == SecondaryStream::camera_preview)
          ? ForwardRenderPath::cameraPreviewDescriptorFrame(frame_index)
          : frame_index;
  m_forward_path->recordSceneOverlayAndTransparent(
      command_buffer, m_offscreen->getLoadDepthReadOnlyRenderPass(),
      m_offscreen->getFramebuffer(), extent, frame_state, transparent_draws,
      transparent_draw_count, forward_descriptor_frame, draw_overlays, stream,
      frame_index);
  m_offscreen->endFgLoadDepthReadOnlyPass(command_buffer);
}

}  // namespace Blunder
