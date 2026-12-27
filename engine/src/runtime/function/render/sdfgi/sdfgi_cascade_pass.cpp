#include "runtime/function/render/sdfgi/sdfgi_cascade_pass.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <slang.h>
#include <vk_mem_alloc.h>

#include "EASTL/vector.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_shader.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

namespace {

VkPipeline createComputePipeline(VkDevice device, VkPipelineLayout layout,
                                 VkShaderModule module) {
  VkPipelineShaderStageCreateInfo stage{};
  stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  stage.module = module;
  stage.pName = "main";

  VkComputePipelineCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
  info.stage = stage;
  info.layout = layout;

  VkPipeline pipeline = VK_NULL_HANDLE;
  const VkResult result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1,
                                                   &info, nullptr, &pipeline);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] vkCreateComputePipelines failed: {}",
              static_cast<int>(result));
  }
  return pipeline;
}

VkPipeline createFullscreenPipeline(
    VulkanContext* context, VkRenderPass render_pass, VkPipelineLayout layout,
    const eastl::vector<VulkanShader::ShaderStage>& stages) {
  eastl::vector<VkPipelineShaderStageCreateInfo> stage_infos;
  stage_infos.reserve(stages.size());
  for (const auto& stage : stages) {
    VkPipelineShaderStageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage = stage.stage_flags;
    info.module = stage.module;
    info.pName = stage.entry_point.c_str();
    stage_infos.push_back(info);
  }

  VkPipelineVertexInputStateCreateInfo vertex_input{};
  vertex_input.sType =
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

  VkPipelineInputAssemblyStateCreateInfo input_assembly{};
  input_assembly.sType =
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
  input_assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

  VkPipelineViewportStateCreateInfo viewport_state{};
  viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
  viewport_state.viewportCount = 1;
  viewport_state.scissorCount = 1;

  VkPipelineRasterizationStateCreateInfo rasterizer{};
  rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
  rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
  rasterizer.cullMode = VK_CULL_MODE_NONE;
  rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rasterizer.lineWidth = 1.0f;

  VkPipelineMultisampleStateCreateInfo multisampling{};
  multisampling.sType =
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
  multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

  VkPipelineColorBlendAttachmentState blend_attachment{};
  blend_attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
      VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

  VkPipelineColorBlendStateCreateInfo color_blending{};
  color_blending.sType =
      VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
  color_blending.attachmentCount = 1;
  color_blending.pAttachments = &blend_attachment;

  VkDynamicState dynamic_states[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                     VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic_state{};
  dynamic_state.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
  dynamic_state.dynamicStateCount = 2;
  dynamic_state.pDynamicStates = dynamic_states;

  VkGraphicsPipelineCreateInfo pipeline_info{};
  pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
  pipeline_info.stageCount = static_cast<uint32_t>(stage_infos.size());
  pipeline_info.pStages = stage_infos.data();
  pipeline_info.pVertexInputState = &vertex_input;
  pipeline_info.pInputAssemblyState = &input_assembly;
  pipeline_info.pViewportState = &viewport_state;
  pipeline_info.pRasterizationState = &rasterizer;
  pipeline_info.pMultisampleState = &multisampling;
  pipeline_info.pColorBlendState = &color_blending;
  pipeline_info.pDynamicState = &dynamic_state;
  pipeline_info.layout = layout;
  pipeline_info.renderPass = render_pass;
  pipeline_info.subpass = 0;

  VkPipeline pipeline = VK_NULL_HANDLE;
  const VkResult result =
      context->createGraphicsPipelines(1, &pipeline_info, &pipeline);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] vkCreateGraphicsPipelines failed: {}",
              static_cast<int>(result));
  }
  return pipeline;
}

float halfToFloat(uint16_t h) {
  const uint32_t sign = (static_cast<uint32_t>(h) & 0x8000u) << 16;
  const uint32_t exp = (static_cast<uint32_t>(h) >> 10) & 0x1Fu;
  const uint32_t mant = static_cast<uint32_t>(h) & 0x03FFu;
  uint32_t bits = 0u;
  if (exp == 0u) {
    if (mant == 0u) {
      bits = sign;
    } else {
      uint32_t e = 127u - 14u;
      uint32_t m = mant;
      while ((m & 0x0400u) == 0u) {
        m <<= 1;
        --e;
      }
      m &= 0x03FFu;
      bits = sign | (e << 23) | (m << 13);
    }
  } else if (exp == 31u) {
    bits = sign | 0x7F800000u | (mant << 13);
  } else {
    bits = sign | ((exp + (127u - 15u)) << 23) | (mant << 13);
  }
  float f = 0.0f;
  std::memcpy(&f, &bits, sizeof(float));
  return f;
}

/// Builds an even-length JFA+2 step schedule for a voxel region with maximum
/// axis extent `max_extent` so the final nearest-triangle index always lands
/// in `jfaBufA`.
uint32_t buildJfaSchedule(int32_t max_extent, uint32_t out_steps[12]) {
  uint32_t count = 0u;
  if (max_extent <= 1) {
    out_steps[count++] = 1u;
    out_steps[count++] = 1u;
    return count;
  }
  uint32_t step = 1u;
  while ((step << 1u) < static_cast<uint32_t>(max_extent)) {
    step <<= 1u;
  }
  for (uint32_t s = step; s >= 1u; s >>= 1u) {
    out_steps[count++] = s;
  }
  if (step >= 2u) {
    out_steps[count++] = 2u;
    out_steps[count++] = 1u;
  }
  if ((count & 1u) != 0u) {
    out_steps[count++] = 1u;
  }
  return count;
}

/// Counts uploaded triangles whose voxelization-band-padded world AABB
/// intersects `region` inside `level`. Mirrors `sdfgi_cascade_voxelize.slang`.
uint32_t countIntersectingTriangles(
    const eastl::vector<SdfgiTriangleGpu>& triangles, uint32_t triangle_count,
    const SdfgiCascadeLevel& level, const SdfgiVoxelBox& region) {
  if (region.empty() || triangle_count == 0u || triangles.empty()) {
    return 0u;
  }
  const size_t n = std::min<size_t>(triangles.size(), triangle_count);
  const float band = level.cell_size * 1.5f;
  const glm::vec3 r_min =
      level.origin + glm::vec3(region.min_coord) * level.cell_size;
  const glm::vec3 r_max =
      level.origin + glm::vec3(region.max_coord) * level.cell_size;
  uint32_t hits = 0u;
  for (size_t i = 0; i < n; ++i) {
    const SdfgiTriangleGpu& tri = triangles[i];
    const glm::vec3 v0(tri.v0_albedo_r.x, tri.v0_albedo_r.y, tri.v0_albedo_r.z);
    const glm::vec3 v1(tri.v1_albedo_g.x, tri.v1_albedo_g.y, tri.v1_albedo_g.z);
    const glm::vec3 v2(tri.v2_albedo_b.x, tri.v2_albedo_b.y, tri.v2_albedo_b.z);
    const glm::vec3 t_min = glm::min(v0, glm::min(v1, v2)) - glm::vec3(band);
    const glm::vec3 t_max = glm::max(v0, glm::max(v1, v2)) + glm::vec3(band);
    if (t_max.x < r_min.x || t_min.x > r_max.x || t_max.y < r_min.y ||
        t_min.y > r_max.y || t_max.z < r_min.z || t_min.z > r_max.z) {
      continue;
    }
    ++hits;
  }
  return hits;
}

}  // namespace

SdfgiCascadePass::SdfgiCascadePass() = default;

SdfgiCascadePass::~SdfgiCascadePass() { shutdown(); }

void SdfgiCascadePass::initialize(VulkanContext* context,
                                  VulkanAllocator* allocator,
                                  SlangCompiler* compiler) {
  ASSERT(context);
  ASSERT(allocator);
  ASSERT(compiler);
  m_context = context;
  m_allocator = allocator;
  m_compiler = compiler;

  VkDevice device = m_context->getDevice();
  VkSamplerCreateInfo sampler{};
  sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
  sampler.magFilter = VK_FILTER_LINEAR;
  sampler.minFilter = VK_FILTER_LINEAR;
  sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  const VkResult sr = vkCreateSampler(device, &sampler, nullptr, &m_linear_sampler);
  if (sr != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] vkCreateSampler failed: {}",
              static_cast<int>(sr));
  }

  createVolumes();
  createScratchBuffers();
  createSliceRenderPass();
  createDescriptorResources();
  createPipelines();

  // Initialize a 1-triangle placeholder ring so descriptors stay valid before
  // any scene geometry is gathered.
  eastl::vector<SdfgiTriangleGpu> empty_tris;
  uploadTriangleBuffer(empty_tris);
  m_triangle_upload_count = 0;
  m_scene_gather_count = 0;
  invalidateScene();
}

void SdfgiCascadePass::shutdown() {
  if (m_context == nullptr) {
    return;
  }
  destroyPipelines();
  destroyDescriptorResources();
  destroySliceRenderPass();
  destroyScratchBuffers();
  destroyVolumes();

  VkDevice device = m_context->getDevice();
  if (m_linear_sampler != VK_NULL_HANDLE) {
    vkDestroySampler(device, m_linear_sampler, nullptr);
    m_linear_sampler = VK_NULL_HANDLE;
  }

  m_context = nullptr;
  m_allocator = nullptr;
  m_compiler = nullptr;
  m_synced_scene = nullptr;
  m_synced_scene_generation = ~uint64_t{0};
  m_synced_mesh_world_generation = ~uint64_t{0};
  m_cached_triangles.clear();
  m_geometry_synced = false;
  m_active_triangle_slot = 0;
  m_triangle_count = 0;
  m_triangle_capacity = 0;
  m_triangle_upload_count = 0;
  m_scene_gather_count = 0;
}

void SdfgiCascadePass::invalidateScene() {
  m_synced_scene = nullptr;
  m_synced_scene_generation = ~uint64_t{0};
  m_synced_mesh_world_generation = ~uint64_t{0};
  m_cached_triangles.clear();
  m_geometry_synced = false;
  for (uint32_t i = 0; i < k_sdfgi_cascade_count; ++i) {
    m_cascade_dirty[i] = true;
    m_probe_initialized[i] = false;
    m_radiance_needs_update[i] = true;
    m_radiance_preserve_valid[i] = false;
    m_radiance_valid_min[i] = glm::ivec3(0);
    m_radiance_valid_max[i] = glm::ivec3(0);
  }
  m_radiance_dirty = true;
}

void SdfgiCascadePass::dropFramebuffers() {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    if (m_slice_framebuffer[slot] != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(device, m_slice_framebuffer[slot], nullptr);
      m_slice_framebuffer[slot] = VK_NULL_HANDLE;
    }
    m_slice_color_view[slot] = VK_NULL_HANDLE;
    m_slice_fb_width[slot] = 0;
    m_slice_fb_height[slot] = 0;
  }
}

void SdfgiCascadePass::createVolume3D(Volume3D& volume, uint32_t resolution,
                                      const char* debug_label,
                                      bool concurrent) {
  VkDevice device = m_context->getDevice();
  const uint32_t queue_families[2] = {m_context->getGraphicsQueueFamily(),
                                      m_context->getComputeQueueFamily()};
  const bool use_concurrent =
      concurrent && m_context->hasDedicatedComputeQueue() &&
      queue_families[0] != queue_families[1];
  VkImageCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  info.imageType = VK_IMAGE_TYPE_3D;
  info.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  info.extent = {resolution, resolution, resolution};
  info.mipLevels = 1;
  info.arrayLayers = 1;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
               VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (use_concurrent) {
    info.sharingMode = VK_SHARING_MODE_CONCURRENT;
    info.queueFamilyIndexCount = 2;
    info.pQueueFamilyIndices = queue_families;
  } else {
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  }

  VmaAllocationCreateInfo alloc{};
  alloc.usage = VMA_MEMORY_USAGE_GPU_ONLY;
  const VkResult res =
      vmaCreateImage(m_allocator->getAllocator(), &info, &alloc, &volume.image,
                     &volume.allocation, nullptr);
  if (res != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] vmaCreateImage 3D {} failed: {}", debug_label,
              static_cast<int>(res));
  }

  VkImageViewCreateInfo view{};
  view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  view.image = volume.image;
  view.viewType = VK_IMAGE_VIEW_TYPE_3D;
  view.format = VK_FORMAT_R16G16B16A16_SFLOAT;
  view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  view.subresourceRange.levelCount = 1;
  view.subresourceRange.layerCount = 1;
  const VkResult vr = vkCreateImageView(device, &view, nullptr, &volume.view);
  if (vr != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] vkCreateImageView {} failed: {}", debug_label,
              static_cast<int>(vr));
  }
  volume.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  volume.resolution = resolution;
}

void SdfgiCascadePass::destroyVolume3D(Volume3D& volume) {
  VkDevice device = m_context->getDevice();
  if (volume.view != VK_NULL_HANDLE) {
    vkDestroyImageView(device, volume.view, nullptr);
    volume.view = VK_NULL_HANDLE;
  }
  if (volume.image != VK_NULL_HANDLE) {
    vmaDestroyImage(m_allocator->getAllocator(), volume.image,
                    volume.allocation);
    volume.image = VK_NULL_HANDLE;
    volume.allocation = VK_NULL_HANDLE;
  }
  volume.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  volume.resolution = 0;
}

void SdfgiCascadePass::createVolumes() {
  createVolume3D(m_scroll_scratch, k_sdfgi_cascade_resolution,
                 "scroll_scratch", false);
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    createVolume3D(m_cascades[c], k_sdfgi_cascade_resolution, "sdf_cascade",
                   true);
    createVolume3D(m_radiance_cascades[c], k_sdfgi_cascade_resolution,
                   "radiance_cascade", true);
    createVolume3D(m_probe_cascades[c], k_sdfgi_probe_resolution,
                   "probe_cascade", true);
    createVolume3D(m_probe_history[c], k_sdfgi_probe_resolution,
                   "probe_history", false);
    m_cascade_initialized[c] = false;
    m_radiance_initialized[c] = false;
    m_probe_initialized[c] = false;
    m_probe_origin[c] = glm::vec3(0.0f);
    m_probe_cell_size[c] = 0.0f;
    m_cascade_dirty[c] = true;
    m_radiance_needs_update[c] = true;
    m_radiance_preserve_valid[c] = false;
    m_radiance_valid_min[c] = glm::ivec3(0);
    m_radiance_valid_max[c] = glm::ivec3(0);
    m_cascade_scroll_count[c] = 0u;
    m_cascade_full_rebuild_count[c] = 0u;
    m_last_scroll_jfa_voxels[c] = 0u;
    m_last_scroll_jfa_workgroups[c] = 0u;
    m_last_scroll_intersecting_tris[c] = 0u;
    m_radiance_scroll_inject_count[c] = 0u;
    m_radiance_full_inject_count[c] = 0u;
    m_probe_scroll_count[c] = 0u;
    m_probe_full_reset_count[c] = 0u;
  }
  m_radiance_dirty = true;
}

void SdfgiCascadePass::destroyVolumes() {
  if (m_context == nullptr) {
    return;
  }
  destroyVolume3D(m_scroll_scratch);
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    destroyVolume3D(m_cascades[c]);
    destroyVolume3D(m_radiance_cascades[c]);
    destroyVolume3D(m_probe_cascades[c]);
    destroyVolume3D(m_probe_history[c]);
    m_cascade_initialized[c] = false;
    m_radiance_initialized[c] = false;
    m_probe_initialized[c] = false;
    m_probe_origin[c] = glm::vec3(0.0f);
    m_probe_cell_size[c] = 0.0f;
    m_radiance_needs_update[c] = true;
    m_radiance_preserve_valid[c] = false;
    m_radiance_valid_min[c] = glm::ivec3(0);
    m_radiance_valid_max[c] = glm::ivec3(0);
  }
  m_radiance_dirty = true;
}

void SdfgiCascadePass::createScratchBuffers() {
  const VkDeviceSize jfa_bytes =
      static_cast<VkDeviceSize>(k_sdfgi_cascade_voxel_count) * sizeof(uint32_t);
  m_jfa_buf_a = eastl::make_unique<VulkanBuffer>();
  m_jfa_buf_a->create(m_allocator, jfa_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                      VMA_MEMORY_USAGE_GPU_ONLY);

  m_jfa_buf_b = eastl::make_unique<VulkanBuffer>();
  m_jfa_buf_b->create(m_allocator, jfa_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                      VMA_MEMORY_USAGE_GPU_ONLY);

  m_inject_ubo = eastl::make_unique<VulkanBuffer>();
  m_inject_ubo->create(m_allocator, sizeof(SdfgiInjectUniformData),
                       VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                           VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                       VMA_MEMORY_USAGE_GPU_ONLY);

  m_probe_ubo = eastl::make_unique<VulkanBuffer>();
  m_probe_ubo->createConcurrent(
      m_allocator, sizeof(SdfgiProbeUniformData),
      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
      VMA_MEMORY_USAGE_GPU_ONLY,
      m_context != nullptr ? m_context->getGraphicsQueueFamily()
                           : VK_QUEUE_FAMILY_IGNORED,
      m_context != nullptr ? m_context->getComputeQueueFamily()
                           : VK_QUEUE_FAMILY_IGNORED);

  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    m_slice_ubo[slot] = eastl::make_unique<VulkanBuffer>();
    m_slice_ubo[slot]->create(m_allocator, sizeof(SliceDebugUniformData),
                              VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                              VMA_MEMORY_USAGE_CPU_TO_GPU);
  }
}

void SdfgiCascadePass::destroyScratchBuffers() {
  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    if (m_triangle_slots[slot].buffer) {
      m_triangle_slots[slot].buffer->destroy();
      m_triangle_slots[slot].buffer.reset();
    }
    m_triangle_slots[slot].recorded_since_upload = false;
    m_triangle_slots[slot].used_in_frame_slot.fill(false);
    m_triangle_slots[slot].used_without_frame_index = false;
    m_triangle_slots[slot].recorded_after_timeline = 0;
  }
  if (m_jfa_buf_a) {
    m_jfa_buf_a->destroy();
    m_jfa_buf_a.reset();
  }
  if (m_jfa_buf_b) {
    m_jfa_buf_b->destroy();
    m_jfa_buf_b.reset();
  }
  if (m_inject_ubo) {
    m_inject_ubo->destroy();
    m_inject_ubo.reset();
  }
  if (m_probe_ubo) {
    m_probe_ubo->destroy();
    m_probe_ubo.reset();
  }
  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    if (m_slice_ubo[slot]) {
      m_slice_ubo[slot]->destroy();
      m_slice_ubo[slot].reset();
    }
  }
}

void SdfgiCascadePass::createSliceRenderPass() {
  VkAttachmentDescription color{};
  color.format = VK_FORMAT_R8G8B8A8_UNORM;
  color.samples = VK_SAMPLE_COUNT_1_BIT;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  color.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  color.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

  VkAttachmentReference color_ref{};
  color_ref.attachment = 0;
  color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

  VkSubpassDescription subpass{};
  subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  subpass.colorAttachmentCount = 1;
  subpass.pColorAttachments = &color_ref;

  VkSubpassDependency dependency{};
  dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
  dependency.dstSubpass = 0;
  dependency.srcStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  dependency.srcAccessMask =
      VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
  dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

  VkRenderPassCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
  info.attachmentCount = 1;
  info.pAttachments = &color;
  info.subpassCount = 1;
  info.pSubpasses = &subpass;
  info.dependencyCount = 1;
  info.pDependencies = &dependency;
  const VkResult res = vkCreateRenderPass(m_context->getDevice(), &info,
                                          nullptr, &m_slice_render_pass);
  if (res != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] vkCreateRenderPass failed: {}",
              static_cast<int>(res));
  }

  VkAttachmentDescription fg_color = color;
  fg_color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  fg_color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  VkRenderPassCreateInfo fg_info = info;
  fg_info.pAttachments = &fg_color;
  const VkResult fg_res = vkCreateRenderPass(m_context->getDevice(), &fg_info,
                                             nullptr, &m_fg_slice_render_pass);
  if (fg_res != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] create fg slice render pass failed: {}",
              static_cast<int>(fg_res));
  }
}

void SdfgiCascadePass::destroySliceRenderPass() {
  if (m_context == nullptr) {
    return;
  }
  dropFramebuffers();
  if (m_fg_slice_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(m_context->getDevice(), m_fg_slice_render_pass,
                        nullptr);
    m_fg_slice_render_pass = VK_NULL_HANDLE;
  }
  if (m_slice_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(m_context->getDevice(), m_slice_render_pass, nullptr);
    m_slice_render_pass = VK_NULL_HANDLE;
  }
}

void SdfgiCascadePass::createDescriptorResources() {
  VkDevice device = m_context->getDevice();

  auto make_set_layout = [&](const VkDescriptorSetLayoutBinding* bindings,
                             uint32_t count, VkDescriptorSetLayout* out) {
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = count;
    info.pBindings = bindings;
    const VkResult res =
        vkCreateDescriptorSetLayout(device, &info, nullptr, out);
    if (res != VK_SUCCESS) {
      LOG_FATAL("[SdfgiCascadePass] vkCreateDescriptorSetLayout failed: {}",
                static_cast<int>(res));
    }
  };

  auto make_pipe_layout = [&](VkDescriptorSetLayout set_layout,
                              bool with_push_constants,
                              VkPipelineLayout* out) {
    VkPushConstantRange push_range{};
    push_range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    push_range.offset = 0;
    push_range.size = sizeof(PushData);

    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = 1;
    info.pSetLayouts = &set_layout;
    if (with_push_constants) {
      info.pushConstantRangeCount = 1;
      info.pPushConstantRanges = &push_range;
    }
    const VkResult res = vkCreatePipelineLayout(device, &info, nullptr, out);
    if (res != VK_SUCCESS) {
      LOG_FATAL("[SdfgiCascadePass] vkCreatePipelineLayout failed: {}",
                static_cast<int>(res));
    }
  };

  VkDescriptorSetLayoutBinding clear_b[1]{};
  clear_b[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  make_set_layout(clear_b, 1, &m_clear_layout);
  make_pipe_layout(m_clear_layout, true, &m_clear_pipeline_layout);

  VkDescriptorSetLayoutBinding vox_b[2]{};
  vox_b[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  vox_b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  make_set_layout(vox_b, 2, &m_voxelize_layout);
  make_pipe_layout(m_voxelize_layout, true, &m_voxelize_pipeline_layout);

  VkDescriptorSetLayoutBinding jfa_b[3]{};
  jfa_b[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  jfa_b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  jfa_b[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  make_set_layout(jfa_b, 3, &m_jfa_layout);
  make_pipe_layout(m_jfa_layout, true, &m_jfa_pipeline_layout);

  VkDescriptorSetLayoutBinding fin_b[3]{};
  fin_b[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  fin_b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  fin_b[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1,
              VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  make_set_layout(fin_b, 3, &m_finalize_layout);
  make_pipe_layout(m_finalize_layout, true, &m_finalize_pipeline_layout);

  VkDescriptorSetLayoutBinding inject_b[7]{};
  inject_b[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  inject_b[1] = {1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  inject_b[2] = {2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  inject_b[3] = {3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  inject_b[4] = {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  inject_b[5] = {5, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT,
                 nullptr};
  inject_b[6] = {6, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  make_set_layout(inject_b, 7, &m_inject_layout);
  make_pipe_layout(m_inject_layout, true, &m_inject_pipeline_layout);

  VkDescriptorSetLayoutBinding probe_b[15]{};
  probe_b[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  for (uint32_t b = 1; b <= 12; ++b) {
    probe_b[b] = {b, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                  VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  probe_b[13] = {13, VK_DESCRIPTOR_TYPE_SAMPLER, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  probe_b[14] = {14, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1,
                 VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  make_set_layout(probe_b, 15, &m_probe_layout);
  make_pipe_layout(m_probe_layout, true, &m_probe_pipeline_layout);

  VkDescriptorSetLayoutBinding slice_b[4]{};
  slice_b[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  slice_b[1] = {1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  slice_b[2] = {2, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT,
                nullptr};
  slice_b[3] = {3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
  make_set_layout(slice_b, 4, &m_slice_debug_layout);
  make_pipe_layout(m_slice_debug_layout, false, &m_slice_debug_pipeline_layout);

  // Pool sizes (with per-frame-in-flight triangle-ring descriptor sets):
  //  - clear: 1 SSBO (1 set)
  //  - voxelize x k_frames: 4 SSBO (2 sets)
  //  - jfa x (2 * k_frames): 12 SSBO (4 sets)
  //  - finalize x (k_frames * 4): 16 SSBO + 8 storage images (8 sets)
  //  - inject x4: 4 UBO + 16 sampled images + 4 samplers + 4 storage images
  //  - probe x4: 4 UBO + 48 sampled images + 4 samplers + 4 storage images
  //  - slice_debug x(2*4)=8: 8 UBO + 16 sampled images + 8 samplers
  VkDescriptorPoolSize pool_sizes[5]{};
  pool_sizes[0] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 48};
  pool_sizes[1] = {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 24};
  pool_sizes[2] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 24};
  pool_sizes[3] = {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 96};
  pool_sizes[4] = {VK_DESCRIPTOR_TYPE_SAMPLER, 24};

  VkDescriptorPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool_info.maxSets = 48;
  pool_info.poolSizeCount = 5;
  pool_info.pPoolSizes = pool_sizes;
  const VkResult pr =
      vkCreateDescriptorPool(device, &pool_info, nullptr, &m_descriptor_pool);
  if (pr != VK_SUCCESS) {
    LOG_FATAL("[SdfgiCascadePass] vkCreateDescriptorPool failed: {}",
              static_cast<int>(pr));
  }

  auto alloc_set = [&](VkDescriptorSetLayout layout) -> VkDescriptorSet {
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_descriptor_pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &layout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    const VkResult ar = vkAllocateDescriptorSets(device, &ai, &set);
    if (ar != VK_SUCCESS) {
      LOG_FATAL("[SdfgiCascadePass] vkAllocateDescriptorSets failed: {}",
                static_cast<int>(ar));
    }
    return set;
  };

  m_clear_set = alloc_set(m_clear_layout);
  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    m_voxelize_set[slot] = alloc_set(m_voxelize_layout);
    m_jfa_set_ab[slot] = alloc_set(m_jfa_layout);
    m_jfa_set_ba[slot] = alloc_set(m_jfa_layout);
    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      m_finalize_set[slot][c] = alloc_set(m_finalize_layout);
    }
  }
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    m_inject_set[c] = alloc_set(m_inject_layout);
    m_probe_set[c] = alloc_set(m_probe_layout);
  }
  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      m_slice_debug_set[slot][c] = alloc_set(m_slice_debug_layout);
    }
  }

  // Write static descriptors (JFA buffers, cascade views, slice UBOs + sampler).
  VkDescriptorBufferInfo buf_a_info{};
  buf_a_info.buffer = m_jfa_buf_a->getBuffer();
  buf_a_info.range = VK_WHOLE_SIZE;

  VkDescriptorBufferInfo buf_b_info{};
  buf_b_info.buffer = m_jfa_buf_b->getBuffer();
  buf_b_info.range = VK_WHOLE_SIZE;

  // clear set: binding 0 = buf A
  {
    VkWriteDescriptorSet w{};
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = m_clear_set;
    w.dstBinding = 0;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    w.pBufferInfo = &buf_a_info;
    vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
  }

  // Per-ring-slot voxelize/JFA/finalize static bindings (JFA A/B + cascade views).
  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    VkWriteDescriptorSet writes[5]{};
    for (int i = 0; i < 5; ++i) {
      writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[i].descriptorCount = 1;
      writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    writes[0].dstSet = m_voxelize_set[slot];
    writes[0].dstBinding = 1;
    writes[0].pBufferInfo = &buf_a_info;

    writes[1].dstSet = m_jfa_set_ab[slot];
    writes[1].dstBinding = 1;
    writes[1].pBufferInfo = &buf_a_info;

    writes[2].dstSet = m_jfa_set_ab[slot];
    writes[2].dstBinding = 2;
    writes[2].pBufferInfo = &buf_b_info;

    writes[3].dstSet = m_jfa_set_ba[slot];
    writes[3].dstBinding = 1;
    writes[3].pBufferInfo = &buf_b_info;

    writes[4].dstSet = m_jfa_set_ba[slot];
    writes[4].dstBinding = 2;
    writes[4].pBufferInfo = &buf_a_info;

    vkUpdateDescriptorSets(device, 5, writes, 0, nullptr);

    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      VkDescriptorImageInfo img{};
      img.imageView = m_cascades[c].view;
      img.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

      VkWriteDescriptorSet fin_writes[2]{};
      fin_writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      fin_writes[0].dstSet = m_finalize_set[slot][c];
      fin_writes[0].dstBinding = 1;
      fin_writes[0].descriptorCount = 1;
      fin_writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      fin_writes[0].pBufferInfo = &buf_a_info;

      fin_writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      fin_writes[1].dstSet = m_finalize_set[slot][c];
      fin_writes[1].dstBinding = 2;
      fin_writes[1].descriptorCount = 1;
      fin_writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
      fin_writes[1].pImageInfo = &img;
      vkUpdateDescriptorSets(device, 2, fin_writes, 0, nullptr);
    }
  }

  // slice debug sets: binding 0 = UBO, binding 1 = cascade[c] sampled image,
  // binding 2 = linear sampler, binding 3 = radiance[c] sampled image
  VkDescriptorImageInfo sampler_info{};
  sampler_info.sampler = m_linear_sampler;

  // inject sets: binding 0 = inject UBO, bindings 1..4 = all 4 SDF cascades,
  // binding 5 = linear sampler, binding 6 = radiance[c] storage image
  {
    VkDescriptorBufferInfo inject_ubo_info{};
    inject_ubo_info.buffer = m_inject_ubo->getBuffer();
    inject_ubo_info.range = sizeof(SdfgiInjectUniformData);

    VkDescriptorImageInfo sdf_infos[k_sdfgi_cascade_count]{};
    for (uint32_t k = 0; k < k_sdfgi_cascade_count; ++k) {
      sdf_infos[k].imageView = m_cascades[k].view;
      sdf_infos[k].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      VkDescriptorImageInfo rad_storage{};
      rad_storage.imageView = m_radiance_cascades[c].view;
      rad_storage.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

      VkWriteDescriptorSet writes[7]{};
      for (int i = 0; i < 7; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = m_inject_set[c];
        writes[i].descriptorCount = 1;
      }
      writes[0].dstBinding = 0;
      writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      writes[0].pBufferInfo = &inject_ubo_info;

      for (uint32_t k = 0; k < k_sdfgi_cascade_count; ++k) {
        writes[1 + k].dstBinding = 1 + k;
        writes[1 + k].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[1 + k].pImageInfo = &sdf_infos[k];
      }

      writes[5].dstBinding = 5;
      writes[5].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
      writes[5].pImageInfo = &sampler_info;

      writes[6].dstBinding = 6;
      writes[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
      writes[6].pImageInfo = &rad_storage;

      vkUpdateDescriptorSets(device, 7, writes, 0, nullptr);
    }
  }

  // probe sets: binding 0 = probe UBO, bindings 1..4 = all 4 SDF cascades,
  // bindings 5..8 = all 4 radiance cascades, bindings 9..12 = all 4 probe
  // history volumes, binding 13 = linear sampler, binding 14 = probe[c] storage
  {
    VkDescriptorBufferInfo probe_ubo_info{};
    probe_ubo_info.buffer = m_probe_ubo->getBuffer();
    probe_ubo_info.range = sizeof(SdfgiProbeUniformData);

    VkDescriptorImageInfo sdf_infos[k_sdfgi_cascade_count]{};
    VkDescriptorImageInfo rad_infos[k_sdfgi_cascade_count]{};
    VkDescriptorImageInfo hist_infos[k_sdfgi_cascade_count]{};
    for (uint32_t k = 0; k < k_sdfgi_cascade_count; ++k) {
      sdf_infos[k].imageView = m_cascades[k].view;
      sdf_infos[k].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      rad_infos[k].imageView = m_radiance_cascades[k].view;
      rad_infos[k].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      hist_infos[k].imageView = m_probe_history[k].view;
      hist_infos[k].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      VkDescriptorImageInfo probe_storage{};
      probe_storage.imageView = m_probe_cascades[c].view;
      probe_storage.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

      VkWriteDescriptorSet writes[15]{};
      for (int i = 0; i < 15; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = m_probe_set[c];
        writes[i].descriptorCount = 1;
      }
      writes[0].dstBinding = 0;
      writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      writes[0].pBufferInfo = &probe_ubo_info;

      for (uint32_t k = 0; k < k_sdfgi_cascade_count; ++k) {
        writes[1 + k].dstBinding = 1 + k;
        writes[1 + k].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[1 + k].pImageInfo = &sdf_infos[k];

        writes[5 + k].dstBinding = 5 + k;
        writes[5 + k].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[5 + k].pImageInfo = &rad_infos[k];

        writes[9 + k].dstBinding = 9 + k;
        writes[9 + k].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        writes[9 + k].pImageInfo = &hist_infos[k];
      }

      writes[13].dstBinding = 13;
      writes[13].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
      writes[13].pImageInfo = &sampler_info;

      writes[14].dstBinding = 14;
      writes[14].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
      writes[14].pImageInfo = &probe_storage;

      vkUpdateDescriptorSets(device, 15, writes, 0, nullptr);
    }
  }

  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    VkDescriptorBufferInfo ubo_info{};
    ubo_info.buffer = m_slice_ubo[slot]->getBuffer();
    ubo_info.range = sizeof(SliceDebugUniformData);

    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      VkDescriptorImageInfo img{};
      img.imageView = m_cascades[c].view;
      img.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

      VkDescriptorImageInfo rad_img{};
      rad_img.imageView = m_radiance_cascades[c].view;
      rad_img.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

      VkWriteDescriptorSet writes[4]{};
      for (int i = 0; i < 4; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = m_slice_debug_set[slot][c];
        writes[i].descriptorCount = 1;
      }
      writes[0].dstBinding = 0;
      writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      writes[0].pBufferInfo = &ubo_info;

      writes[1].dstBinding = 1;
      writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      writes[1].pImageInfo = &img;

      writes[2].dstBinding = 2;
      writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
      writes[2].pImageInfo = &sampler_info;

      writes[3].dstBinding = 3;
      writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      writes[3].pImageInfo = &rad_img;

      vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
    }
  }
}

void SdfgiCascadePass::destroyDescriptorResources() {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  if (m_descriptor_pool != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(device, m_descriptor_pool, nullptr);
    m_descriptor_pool = VK_NULL_HANDLE;
  }
  auto destroy_pl = [&](VkPipelineLayout& layout) {
    if (layout != VK_NULL_HANDLE) {
      vkDestroyPipelineLayout(device, layout, nullptr);
      layout = VK_NULL_HANDLE;
    }
  };
  destroy_pl(m_clear_pipeline_layout);
  destroy_pl(m_voxelize_pipeline_layout);
  destroy_pl(m_jfa_pipeline_layout);
  destroy_pl(m_finalize_pipeline_layout);
  destroy_pl(m_inject_pipeline_layout);
  destroy_pl(m_probe_pipeline_layout);
  destroy_pl(m_slice_debug_pipeline_layout);

  auto destroy_dsl = [&](VkDescriptorSetLayout& layout) {
    if (layout != VK_NULL_HANDLE) {
      vkDestroyDescriptorSetLayout(device, layout, nullptr);
      layout = VK_NULL_HANDLE;
    }
  };
  destroy_dsl(m_clear_layout);
  destroy_dsl(m_voxelize_layout);
  destroy_dsl(m_jfa_layout);
  destroy_dsl(m_finalize_layout);
  destroy_dsl(m_inject_layout);
  destroy_dsl(m_probe_layout);
  destroy_dsl(m_slice_debug_layout);
}

void SdfgiCascadePass::createPipelines() {
  VkDevice device = m_context->getDevice();
  eastl::vector<VulkanShader::EntryPointSpec> cs;
  cs.push_back({"main", VK_SHADER_STAGE_COMPUTE_BIT, SLANG_STAGE_COMPUTE});

  auto load_cs = [&](const char* path, VkPipelineLayout layout) {
    auto stages = VulkanShader::loadFromSlang(device, m_compiler, path, cs);
    VkPipeline pipeline =
        createComputePipeline(device, layout, stages.front().module);
    for (auto& stage : stages) {
      VulkanShader::destroyShaderModule(device, &stage.module);
    }
    return pipeline;
  };

  m_clear_pipeline = load_cs("engine/shaders/sdfgi_cascade_clear.slang",
                             m_clear_pipeline_layout);
  m_voxelize_pipeline = load_cs("engine/shaders/sdfgi_cascade_voxelize.slang",
                                m_voxelize_pipeline_layout);
  m_jfa_pipeline =
      load_cs("engine/shaders/sdfgi_cascade_jfa.slang", m_jfa_pipeline_layout);
  m_finalize_pipeline = load_cs("engine/shaders/sdfgi_cascade_finalize.slang",
                                m_finalize_pipeline_layout);
  m_inject_pipeline = load_cs("engine/shaders/sdfgi_cascade_inject.slang",
                              m_inject_pipeline_layout);
  m_probe_pipeline = load_cs("engine/shaders/sdfgi_cascade_probes.slang",
                             m_probe_pipeline_layout);

  eastl::vector<VulkanShader::EntryPointSpec> gfx;
  gfx.push_back({"vertexMain", VK_SHADER_STAGE_VERTEX_BIT, SLANG_STAGE_VERTEX});
  gfx.push_back(
      {"fragmentMain", VK_SHADER_STAGE_FRAGMENT_BIT, SLANG_STAGE_FRAGMENT});
  auto stages = VulkanShader::loadFromSlang(
      device, m_compiler, "engine/shaders/sdfgi_cascade_slice_debug.slang", gfx);
  m_slice_debug_pipeline = createFullscreenPipeline(
      m_context, m_slice_render_pass, m_slice_debug_pipeline_layout, stages);
  for (auto& stage : stages) {
    VulkanShader::destroyShaderModule(device, &stage.module);
  }
}

void SdfgiCascadePass::destroyPipelines() {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  auto destroy_p = [&](VkPipeline& pipeline) {
    if (pipeline != VK_NULL_HANDLE) {
      vkDestroyPipeline(device, pipeline, nullptr);
      pipeline = VK_NULL_HANDLE;
    }
  };
  destroy_p(m_clear_pipeline);
  destroy_p(m_voxelize_pipeline);
  destroy_p(m_jfa_pipeline);
  destroy_p(m_finalize_pipeline);
  destroy_p(m_inject_pipeline);
  destroy_p(m_probe_pipeline);
  destroy_p(m_slice_debug_pipeline);
}

void SdfgiCascadePass::waitForTriangleSlot(uint32_t slot) {
  if (slot >= k_frames || m_context == nullptr) {
    return;
  }
  TriangleBufferSlot& entry = m_triangle_slots[slot];
  if (!entry.recorded_since_upload) {
    return;
  }
  VulkanSync* sync = m_context->sync();
  if (sync != nullptr && sync->isTimelineAllocated()) {
    for (uint32_t f = 0; f < k_frames; ++f) {
      if (entry.used_in_frame_slot[f]) {
        const VkResult wait_res = sync->waitSlot(f, UINT64_MAX);
        if (wait_res != VK_SUCCESS) {
          LOG_WARN("[SdfgiCascadePass] waitSlot({}) returned {}", f,
                   static_cast<int>(wait_res));
        }
      }
    }
    if (entry.used_without_frame_index) {
      const uint64_t issued = sync->lastIssuedValue();
      if (issued > entry.recorded_after_timeline) {
        const VkResult wait_res =
            sync->waitValue(entry.recorded_after_timeline + 1u, UINT64_MAX);
        if (wait_res != VK_SUCCESS) {
          LOG_WARN("[SdfgiCascadePass] waitValue({}) returned {}",
                   static_cast<unsigned long long>(
                       entry.recorded_after_timeline + 1u),
                   static_cast<int>(wait_res));
        }
      }
    }
  } else {
    vkDeviceWaitIdle(m_context->getDevice());
  }
  entry.recorded_since_upload = false;
  entry.used_in_frame_slot.fill(false);
  entry.used_without_frame_index = false;
  entry.recorded_after_timeline = 0;
}

void SdfgiCascadePass::uploadTriangleBuffer(
    const eastl::vector<SdfgiTriangleGpu>& triangles) {
  const uint32_t count = static_cast<uint32_t>(
      std::min<size_t>(triangles.size(), k_sdfgi_max_triangles));
  const uint32_t needed_capacity = std::max(count, 1u);

  const bool need_recreate =
      !m_triangle_slots[0].buffer || needed_capacity > m_triangle_capacity;
  if (need_recreate) {
    if (m_triangle_slots[0].buffer) {
      vkDeviceWaitIdle(m_context->getDevice());
      for (uint32_t slot = 0; slot < k_frames; ++slot) {
        if (m_triangle_slots[slot].buffer) {
          m_triangle_slots[slot].buffer->destroy();
          m_triangle_slots[slot].buffer.reset();
        }
      }
    }
    const uint32_t alloc_capacity =
        std::min(std::max(needed_capacity, m_triangle_capacity * 2u),
                 k_sdfgi_max_triangles);
    const VkDeviceSize bytes =
        static_cast<VkDeviceSize>(alloc_capacity) * sizeof(SdfgiTriangleGpu);
    for (uint32_t slot = 0; slot < k_frames; ++slot) {
      m_triangle_slots[slot].buffer = eastl::make_unique<VulkanBuffer>();
      m_triangle_slots[slot].buffer->create(
          m_allocator, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
          VMA_MEMORY_USAGE_CPU_TO_GPU);
      m_triangle_slots[slot].recorded_since_upload = false;
      m_triangle_slots[slot].used_in_frame_slot.fill(false);
      m_triangle_slots[slot].used_without_frame_index = false;
      m_triangle_slots[slot].recorded_after_timeline = 0;
    }
    m_triangle_capacity = alloc_capacity;
    m_active_triangle_slot = 0;
    updateTriangleDescriptors();
  } else {
    // Advance to the next ring slot whenever the active slot has already been
    // referenced by a recorded cascade dispatch, and wait only on that target
    // slot's timeline fence if it is still in flight.
    const uint32_t target_slot =
        m_triangle_slots[m_active_triangle_slot].recorded_since_upload
            ? ((m_active_triangle_slot + 1u) % k_frames)
            : m_active_triangle_slot;
    waitForTriangleSlot(target_slot);
    m_active_triangle_slot = target_slot;
  }

  VulkanBuffer& target_buf = *m_triangle_slots[m_active_triangle_slot].buffer;
  if (count > 0) {
    target_buf.upload(
        triangles.data(),
        static_cast<VkDeviceSize>(count) * sizeof(SdfgiTriangleGpu));
  } else {
    SdfgiTriangleGpu zero{};
    target_buf.upload(&zero, sizeof(SdfgiTriangleGpu));
  }
  m_triangle_count = count;
  ++m_triangle_upload_count;
}

void SdfgiCascadePass::updateTriangleDescriptors() {
  if (m_context == nullptr) {
    return;
  }
  for (uint32_t slot = 0; slot < k_frames; ++slot) {
    if (!m_triangle_slots[slot].buffer) {
      continue;
    }
    VkDescriptorBufferInfo tri_info{};
    tri_info.buffer = m_triangle_slots[slot].buffer->getBuffer();
    tri_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet writes[3 + k_sdfgi_cascade_count]{};
    uint32_t n = 0;
    auto add = [&](VkDescriptorSet set) {
      writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[n].dstSet = set;
      writes[n].dstBinding = 0;
      writes[n].descriptorCount = 1;
      writes[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      writes[n].pBufferInfo = &tri_info;
      ++n;
    };
    add(m_voxelize_set[slot]);
    add(m_jfa_set_ab[slot]);
    add(m_jfa_set_ba[slot]);
    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      add(m_finalize_set[slot][c]);
    }
    vkUpdateDescriptorSets(m_context->getDevice(), n, writes, 0, nullptr);
  }
}

void SdfgiCascadePass::syncSceneGeometry(const SceneInstance* scene) {
  if (m_context == nullptr) {
    return;
  }
  if (scene == nullptr) {
    if (m_geometry_synced && m_triangle_count == 0 &&
        m_synced_scene == nullptr) {
      return;
    }
    eastl::vector<SdfgiTriangleGpu> empty_tris;
    uploadTriangleBuffer(empty_tris);
    m_cached_triangles.clear();
    m_gather_stats = SdfgiGatherStats{};
    m_synced_scene = nullptr;
    m_synced_scene_generation = ~uint64_t{0};
    m_synced_mesh_world_generation = ~uint64_t{0};
    m_geometry_synced = true;
    for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
      m_cascade_dirty[c] = true;
      m_probe_initialized[c] = false;
      m_radiance_needs_update[c] = true;
      m_radiance_preserve_valid[c] = false;
      m_radiance_valid_min[c] = glm::ivec3(0);
      m_radiance_valid_max[c] = glm::ivec3(0);
    }
    m_radiance_dirty = true;
    return;
  }

  const uint64_t generation = scene->sceneGeneration();
  const uint64_t mesh_world_generation = scene->meshWorldGeneration();
  if (m_geometry_synced && m_synced_scene == scene &&
      m_synced_scene_generation == generation &&
      m_synced_mesh_world_generation == mesh_world_generation) {
    return;
  }

  // When scene topology/bindings did not change and only mesh world matrices
  // updated, check the non-consuming change log before gathering so moving
  // dynamic/skinned/excluded meshes never trigger a full static gather.
  if (m_geometry_synced && m_synced_scene == scene &&
      m_synced_scene_generation == generation &&
      m_synced_mesh_world_generation != mesh_world_generation) {
    eastl::vector<EntityId> changed_ids;
    if (scene->collectMeshWorldChangesSince(m_synced_mesh_world_generation,
                                            changed_ids)) {
      std::sort(changed_ids.begin(), changed_ids.end());
      changed_ids.erase(std::unique(changed_ids.begin(), changed_ids.end()),
                        changed_ids.end());
      bool any_included = false;
      for (EntityId id : changed_ids) {
        const MeshRendererComponent* renderer = scene->getMeshRenderer(id);
        if (renderer != nullptr &&
            classifyMeshForSdfgi(*scene, id, *renderer) ==
                SdfgiMeshExclusionReason::Included) {
          any_included = true;
          break;
        }
      }
      if (!any_included) {
        m_synced_mesh_world_generation = mesh_world_generation;
        return;
      }
    }
  }

  eastl::vector<SdfgiTriangleGpu> triangles;
  SdfgiGatherStats stats{};
  ++m_scene_gather_count;
  gatherSdfgiStaticOpaqueTriangles(*scene, triangles, &stats);

  const bool same_as_cached =
      m_geometry_synced && triangles.size() == m_cached_triangles.size() &&
      (triangles.empty() ||
       std::memcmp(triangles.data(), m_cached_triangles.data(),
                   triangles.size() * sizeof(SdfgiTriangleGpu)) == 0);
  if (same_as_cached) {
    m_gather_stats = stats;
    m_synced_scene = scene;
    m_synced_scene_generation = generation;
    m_synced_mesh_world_generation = mesh_world_generation;
    return;
  }

  uploadTriangleBuffer(triangles);
  m_cached_triangles = eastl::move(triangles);
  m_gather_stats = stats;
  m_synced_scene = scene;
  m_synced_scene_generation = generation;
  m_synced_mesh_world_generation = mesh_world_generation;
  m_geometry_synced = true;
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    m_cascade_dirty[c] = true;
    m_probe_initialized[c] = false;
    m_radiance_needs_update[c] = true;
    m_radiance_preserve_valid[c] = false;
    m_radiance_valid_min[c] = glm::ivec3(0);
    m_radiance_valid_max[c] = glm::ivec3(0);
  }
  m_radiance_dirty = true;

  LOG_INFO(
      "[SdfgiCascade] gathered static opaque geometry: meshes={}/{} tris={} "
      "(excluded paper={} vegetation={} non_opaque={} skinned={} dynamic={} "
      "water={}{})",
      stats.included_meshes, stats.total_renderers, stats.included_triangles,
      stats.excluded_paper_sheet, stats.excluded_vegetation,
      stats.excluded_non_opaque, stats.excluded_skinned, stats.excluded_dynamic,
      stats.excluded_water_film, stats.truncated_to_cap ? " [CAPPED]" : "");
}

void SdfgiCascadePass::setTrianglesForTesting(
    const eastl::vector<SdfgiTriangleGpu>& triangles) {
  if (m_context == nullptr) {
    return;
  }
  uploadTriangleBuffer(triangles);
  const size_t uploaded =
      std::min<size_t>(triangles.size(), k_sdfgi_max_triangles);
  m_cached_triangles.assign(triangles.data(), triangles.data() + uploaded);
  m_gather_stats = SdfgiGatherStats{};
  m_gather_stats.included_triangles = m_triangle_count;
  m_synced_scene = nullptr;
  m_synced_scene_generation = ~uint64_t{0};
  m_synced_mesh_world_generation = ~uint64_t{0};
  m_geometry_synced = true;
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    m_cascade_dirty[c] = true;
    m_probe_initialized[c] = false;
    m_radiance_needs_update[c] = true;
    m_radiance_preserve_valid[c] = false;
    m_radiance_valid_min[c] = glm::ivec3(0);
    m_radiance_valid_max[c] = glm::ivec3(0);
  }
  m_radiance_dirty = true;
}

void SdfgiCascadePass::barrierComputeToCompute(VkCommandBuffer cmd) const {
  VkMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
  barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
  barrier.dstAccessMask =
      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0,
                       nullptr, 0, nullptr);
}

void SdfgiCascadePass::barrierVolume(VkCommandBuffer cmd, Volume3D& volume,
                                     VkImageLayout new_layout,
                                     VkAccessFlags src_access,
                                     VkAccessFlags dst_access,
                                     VkPipelineStageFlags src_stage,
                                     VkPipelineStageFlags dst_stage) {
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcAccessMask = src_access;
  barrier.dstAccessMask = dst_access;
  barrier.oldLayout = volume.layout;
  barrier.newLayout = new_layout;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = volume.image;
  barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  barrier.subresourceRange.levelCount = 1;
  barrier.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, nullptr, 0, nullptr, 1,
                       &barrier);
  volume.layout = new_layout;
}

void SdfgiCascadePass::shiftVolume3D(VkCommandBuffer cmd, Volume3D& volume,
                                     const glm::ivec3& src_offset,
                                     const glm::ivec3& dst_offset,
                                     const glm::ivec3& copy_extent,
                                     const glm::vec4& clear_color,
                                     bool async_compute_queue) {
  ASSERT(volume.image != VK_NULL_HANDLE);
  ASSERT(m_scroll_scratch.image != VK_NULL_HANDLE);
  ASSERT(volume.resolution == m_scroll_scratch.resolution);
  const VkPipelineStageFlags read_stages =
      async_compute_queue
          ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
          : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

  // 1. Copy overlapping sub-box from `volume` into `m_scroll_scratch` @ (0,0,0).
  barrierVolume(cmd, volume, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                volume.layout == VK_IMAGE_LAYOUT_UNDEFINED
                    ? 0u
                    : (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT),
                VK_ACCESS_TRANSFER_READ_BIT,
                volume.layout == VK_IMAGE_LAYOUT_UNDEFINED
                    ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                    : read_stages,
                VK_PIPELINE_STAGE_TRANSFER_BIT);

  barrierVolume(cmd, m_scroll_scratch, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                m_scroll_scratch.layout == VK_IMAGE_LAYOUT_UNDEFINED
                    ? 0u
                    : VK_ACCESS_TRANSFER_READ_BIT,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                m_scroll_scratch.layout == VK_IMAGE_LAYOUT_UNDEFINED
                    ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                    : VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT);

  VkImageCopy to_scratch{};
  to_scratch.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  to_scratch.srcSubresource.layerCount = 1;
  to_scratch.srcOffset = {src_offset.x, src_offset.y, src_offset.z};
  to_scratch.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  to_scratch.dstSubresource.layerCount = 1;
  to_scratch.dstOffset = {0, 0, 0};
  to_scratch.extent = {static_cast<uint32_t>(copy_extent.x),
                       static_cast<uint32_t>(copy_extent.y),
                       static_cast<uint32_t>(copy_extent.z)};
  vkCmdCopyImage(cmd, volume.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 m_scroll_scratch.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 1, &to_scratch);

  // 2. Wipe entire destination volume so the newly exposed slab cannot retain
  //    any stale texels from the scrolled-away location.
  barrierVolume(cmd, volume, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

  VkClearColorValue clear_val{};
  clear_val.float32[0] = clear_color.r;
  clear_val.float32[1] = clear_color.g;
  clear_val.float32[2] = clear_color.b;
  clear_val.float32[3] = clear_color.a;
  VkImageSubresourceRange range{};
  range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  range.levelCount = 1;
  range.layerCount = 1;
  vkCmdClearColorImage(cmd, volume.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       &clear_val, 1, &range);

  // 3. Copy preserved overlap back from `m_scroll_scratch` to `volume` @ dst.
  barrierVolume(cmd, volume, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
  barrierVolume(cmd, m_scroll_scratch, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

  VkImageCopy from_scratch{};
  from_scratch.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  from_scratch.srcSubresource.layerCount = 1;
  from_scratch.srcOffset = {0, 0, 0};
  from_scratch.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  from_scratch.dstSubresource.layerCount = 1;
  from_scratch.dstOffset = {dst_offset.x, dst_offset.y, dst_offset.z};
  from_scratch.extent = to_scratch.extent;
  vkCmdCopyImage(cmd, m_scroll_scratch.image,
                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, volume.image,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &from_scratch);
}

void SdfgiCascadePass::recordCascadeUpdate(VkCommandBuffer cmd,
                                           const glm::vec3& camera_position,
                                           float min_cell_size,
                                           uint32_t frame_index,
                                           bool async_compute_queue) {
  if (m_context == nullptr || cmd == VK_NULL_HANDLE) {
    return;
  }
  const VkPipelineStageFlags read_stages =
      async_compute_queue
          ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
          : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

  const SdfgiCascadeSet desired =
      computeSdfgiCascades(camera_position, min_cell_size);
  const uint32_t groups_tris = (m_triangle_count + 63u) / 64u;
  const uint32_t tri_slot = m_active_triangle_slot;
  bool dispatched_any = false;

  const SdfgiVoxelBox full_box{
      glm::ivec3(0), glm::ivec3(static_cast<int32_t>(k_sdfgi_cascade_resolution))};

  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    const SdfgiCascadeLevel& next = desired.levels[c];
    const SdfgiCascadeLevel& prev = m_cascade_set.levels[c];
    const SdfgiCascadeScrollPlan plan = computeSdfgiCascadeScrollPlan(
        prev, next, m_cascade_initialized[c], m_cascade_dirty[c]);

    if (!plan.full_rebuild && !plan.can_scroll) {
      continue;
    }

    dispatched_any = true;
    m_cascade_set.levels[c] = next;
    m_cascade_set.min_cell_size = desired.min_cell_size;

    auto dispatch_region = [&](const SdfgiVoxelBox& jfa_box,
                               const SdfgiVoxelBox& finalize_box,
                               bool preserve_overlap, bool run_jfa,
                               uint32_t& out_jfa_workgroups) {
      const glm::ivec3 jfa_ext = jfa_box.extent();
      const glm::ivec3 fin_ext = finalize_box.extent();
      const uint32_t jfa_gx = static_cast<uint32_t>((jfa_ext.x + 3) / 4);
      const uint32_t jfa_gy = static_cast<uint32_t>((jfa_ext.y + 3) / 4);
      const uint32_t jfa_gz = static_cast<uint32_t>((jfa_ext.z + 3) / 4);

      PushData push{};
      push.origin_cell = glm::vec4(next.origin, next.cell_size);
      push.grid_params =
          glm::uvec4(k_sdfgi_cascade_resolution, m_triangle_count, 1u, c);
      push.region_min = glm::ivec4(jfa_box.min_coord, 0);
      push.region_max = glm::ivec4(jfa_box.max_coord, 0);

      // 1. Clear jfaBufA over jfa_box to kSdfgiEmptyVoxel.
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_clear_pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                              m_clear_pipeline_layout, 0, 1, &m_clear_set, 0,
                              nullptr);
      vkCmdPushConstants(cmd, m_clear_pipeline_layout,
                         VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushData),
                         &push);
      vkCmdDispatch(cmd, jfa_gx, jfa_gy, jfa_gz);
      barrierComputeToCompute(cmd);

      // 2. Voxelize triangles intersecting jfa_box + run 3D JFA+2 over jfa_box.
      if (run_jfa && m_triangle_count > 0u) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                          m_voxelize_pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                m_voxelize_pipeline_layout, 0, 1,
                                &m_voxelize_set[tri_slot], 0, nullptr);
        vkCmdPushConstants(cmd, m_voxelize_pipeline_layout,
                           VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushData),
                           &push);
        vkCmdDispatch(cmd, groups_tris, 1, 1);
        barrierComputeToCompute(cmd);

        uint32_t jfa_steps[12]{};
        const int32_t max_dim =
            std::max(jfa_ext.x, std::max(jfa_ext.y, jfa_ext.z));
        const uint32_t step_count = buildJfaSchedule(max_dim, jfa_steps);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_jfa_pipeline);
        for (uint32_t s = 0; s < step_count; ++s) {
          push.grid_params.z = jfa_steps[s];
          VkDescriptorSet set =
              (s % 2u == 0u) ? m_jfa_set_ab[tri_slot] : m_jfa_set_ba[tri_slot];
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                  m_jfa_pipeline_layout, 0, 1, &set, 0,
                                  nullptr);
          vkCmdPushConstants(cmd, m_jfa_pipeline_layout,
                             VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushData),
                             &push);
          vkCmdDispatch(cmd, jfa_gx, jfa_gy, jfa_gz);
          barrierComputeToCompute(cmd);
          out_jfa_workgroups += jfa_gx * jfa_gy * jfa_gz;
        }
      }

      // 3. Finalize over finalize_box: exact signed distance + linear albedo ->
      //    3D R16G16B16A16F. On a scroll, preserved overlap voxels stay untouched.
      if (m_cascades[c].layout != VK_IMAGE_LAYOUT_GENERAL) {
        barrierVolume(
            cmd, m_cascades[c], VK_IMAGE_LAYOUT_GENERAL,
            m_cascades[c].layout == VK_IMAGE_LAYOUT_UNDEFINED
                ? 0u
                : (m_cascades[c].layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
                       ? VK_ACCESS_TRANSFER_WRITE_BIT
                       : VK_ACCESS_SHADER_READ_BIT),
            VK_ACCESS_SHADER_WRITE_BIT,
            m_cascades[c].layout == VK_IMAGE_LAYOUT_UNDEFINED
                ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                : (m_cascades[c].layout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
                       ? VK_PIPELINE_STAGE_TRANSFER_BIT
                       : read_stages),
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
      }

      push.grid_params.z = 1u;
      if (preserve_overlap) {
        push.preserve_min = glm::ivec4(plan.voxel_valid_min, 1);
        push.preserve_max = glm::ivec4(plan.voxel_valid_max, 0);
      } else {
        push.preserve_min = glm::ivec4(0);
        push.preserve_max = glm::ivec4(0);
      }
      push.region_min = glm::ivec4(finalize_box.min_coord, 0);
      push.region_max = glm::ivec4(finalize_box.max_coord, 0);

      const uint32_t fin_gx = static_cast<uint32_t>((fin_ext.x + 3) / 4);
      const uint32_t fin_gy = static_cast<uint32_t>((fin_ext.y + 3) / 4);
      const uint32_t fin_gz = static_cast<uint32_t>((fin_ext.z + 3) / 4);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                        m_finalize_pipeline);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                              m_finalize_pipeline_layout, 0, 1,
                              &m_finalize_set[tri_slot][c], 0, nullptr);
      vkCmdPushConstants(cmd, m_finalize_pipeline_layout,
                         VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushData),
                         &push);
      vkCmdDispatch(cmd, fin_gx, fin_gy, fin_gz);
    };

    if (plan.can_scroll) {
      // Shift SDF volume in-place (preserving overlap, wiping newly exposed slab
      // to max_dist).
      const float max_dist = next.extent * 1.7320508f;
      shiftVolume3D(cmd, m_cascades[c], plan.voxel_src_offset,
                    plan.voxel_dst_offset, plan.voxel_copy_extent,
                    glm::vec4(0.0f, 0.0f, 0.0f, max_dist), async_compute_queue);

      // Shift radiance volume together by the exact same voxel delta so overlap
      // keeps its injected radiance and the newly exposed slab is wiped clean.
      if (m_radiance_initialized[c]) {
        shiftVolume3D(cmd, m_radiance_cascades[c], plan.voxel_src_offset,
                      plan.voxel_dst_offset, plan.voxel_copy_extent,
                      glm::vec4(0.0f), async_compute_queue);
        barrierVolume(cmd, m_radiance_cascades[c],
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, read_stages);

        if (!m_radiance_needs_update[c]) {
          m_radiance_valid_min[c] = plan.voxel_valid_min;
          m_radiance_valid_max[c] = plan.voxel_valid_max;
          m_radiance_preserve_valid[c] = true;
        } else if (m_radiance_preserve_valid[c]) {
          const glm::ivec3 shifted_min =
              m_radiance_valid_min[c] - plan.voxel_delta;
          const glm::ivec3 shifted_max =
              m_radiance_valid_max[c] - plan.voxel_delta;
          m_radiance_valid_min[c] = glm::max(shifted_min, plan.voxel_valid_min);
          m_radiance_valid_max[c] = glm::min(shifted_max, plan.voxel_valid_max);
          if (m_radiance_valid_min[c].x >= m_radiance_valid_max[c].x ||
              m_radiance_valid_min[c].y >= m_radiance_valid_max[c].y ||
              m_radiance_valid_min[c].z >= m_radiance_valid_max[c].z) {
            m_radiance_preserve_valid[c] = false;
            m_radiance_valid_min[c] = glm::ivec3(0);
            m_radiance_valid_max[c] = glm::ivec3(0);
          }
        }
      }
      m_radiance_needs_update[c] = true;
      ++m_cascade_scroll_count[c];

      // Scope seeding, voxelization, and JFA to each newly exposed slab plus
      // k_sdfgi_scroll_slab_margin_cells (falling back to a single full-grid
      // JFA only if an extreme 3-axis scroll's padded slabs exceed 64^3).
      uint32_t total_slab_jfa_voxels = 0u;
      for (uint32_t s = 0; s < plan.slab_count; ++s) {
        total_slab_jfa_voxels += plan.slabs[s].jfa.voxelCount();
      }

      uint32_t scroll_jfa_voxels = 0u;
      uint32_t scroll_jfa_workgroups = 0u;
      uint32_t scroll_tris = 0u;
      if (total_slab_jfa_voxels < k_sdfgi_cascade_voxel_count) {
        bool ran_any_slab = false;
        for (uint32_t s = 0; s < plan.slab_count; ++s) {
          const SdfgiScrollSlab& slab = plan.slabs[s];
          const uint32_t tri_hits = countIntersectingTriangles(
              m_cached_triangles, m_triangle_count, next, slab.jfa);
          scroll_tris += tri_hits;
          if (tri_hits == 0u) {
            continue;
          }
          if (ran_any_slab) {
            barrierComputeToCompute(cmd);
          }
          scroll_jfa_voxels += slab.jfa.voxelCount();
          dispatch_region(slab.jfa, slab.exposed, true, true,
                          scroll_jfa_workgroups);
          ran_any_slab = true;
        }
      } else {
        const uint32_t tri_hits = countIntersectingTriangles(
            m_cached_triangles, m_triangle_count, next, full_box);
        scroll_tris = tri_hits;
        if (tri_hits > 0u) {
          scroll_jfa_voxels = k_sdfgi_cascade_voxel_count;
          dispatch_region(full_box, full_box, true, true,
                          scroll_jfa_workgroups);
        }
      }
      m_last_scroll_jfa_voxels[c] = scroll_jfa_voxels;
      m_last_scroll_jfa_workgroups[c] = scroll_jfa_workgroups;
      m_last_scroll_intersecting_tris[c] = scroll_tris;

      if (m_cascades[c].layout == VK_IMAGE_LAYOUT_GENERAL) {
        barrierVolume(cmd, m_cascades[c],
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, read_stages);
      } else {
        barrierVolume(cmd, m_cascades[c],
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, read_stages);
      }
    } else {
      // Full rebuild (first frame, geometry/cell_size change, or jump >= extent):
      // invalidate radiance and probe history for this cascade.
      m_probe_initialized[c] = false;
      m_radiance_needs_update[c] = true;
      m_radiance_preserve_valid[c] = false;
      m_radiance_valid_min[c] = glm::ivec3(0);
      m_radiance_valid_max[c] = glm::ivec3(0);
      ++m_cascade_full_rebuild_count[c];

      uint32_t full_jfa_workgroups = 0u;
      dispatch_region(full_box, full_box, false, m_triangle_count > 0u,
                      full_jfa_workgroups);
      barrierVolume(cmd, m_cascades[c],
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, read_stages);
    }

    m_cascade_initialized[c] = true;
    m_cascade_dirty[c] = false;
  }

  if (dispatched_any) {
    TriangleBufferSlot& entry = m_triangle_slots[tri_slot];
    entry.recorded_since_upload = true;
    if (frame_index != ~uint32_t{0}) {
      entry.used_in_frame_slot[frame_index % k_frames] = true;
    } else {
      entry.used_without_frame_index = true;
      if (VulkanSync* sync = m_context->sync()) {
        entry.recorded_after_timeline = sync->lastIssuedValue();
      }
    }
  }
}

void SdfgiCascadePass::recordLightInjection(
    VkCommandBuffer cmd, const SdfgiLightInjectInputs& inputs, bool force,
    bool async_compute_queue) {
  if (m_context == nullptr || cmd == VK_NULL_HANDLE) {
    return;
  }
  const VkPipelineStageFlags read_stages =
      async_compute_queue
          ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
          : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    if (!m_cascade_initialized[c]) {
      return;
    }
  }

  const bool inputs_changed = (inputs != m_last_inject_inputs);
  const bool global_full = force || inputs_changed || m_radiance_dirty;
  eastl::array<bool, k_sdfgi_cascade_count> need_cascade{};
  bool any_needed = false;
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    need_cascade[c] =
        global_full || !m_radiance_initialized[c] || m_radiance_needs_update[c];
    any_needed = any_needed || need_cascade[c];
  }
  if (!any_needed) {
    return;
  }

  SdfgiInjectUniformData ubo{};
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    const SdfgiCascadeLevel& level = m_cascade_set.levels[c];
    ubo.cascade_origin_cell[c] = glm::vec4(level.origin, level.cell_size);
  }

  const float sun_len = glm::length(inputs.sun_direction);
  const glm::vec3 sun_dir =
      sun_len > 1e-4f
          ? (inputs.sun_direction / sun_len)
          : glm::normalize(glm::vec3(-0.502215f, -0.479927f, 0.71934f));
  ubo.sun_dir_enabled = glm::vec4(sun_dir, inputs.sun_enabled ? 1.0f : 0.0f);
  ubo.sun_color = glm::vec4(inputs.sun_color, 0.0f);
  ubo.sky_top_energy = glm::vec4(glm::max(inputs.sky_top, glm::vec3(0.0f)),
                                 std::max(inputs.sky_energy, 0.0f));
  ubo.sky_horizon_curve =
      glm::vec4(glm::max(inputs.sky_horizon, glm::vec3(0.0f)),
                std::max(inputs.sky_curve, 0.01f));
  ubo.sky_sun = glm::vec4(inputs.sun_angle_max, inputs.sun_curve,
                          std::max(inputs.background_energy, 0.0f),
                          inputs.sky_enabled ? 1.0f : 0.0f);
  ubo.march_params = glm::vec4(
      static_cast<float>(std::clamp(inputs.sun_march_max_steps, 1u, 256u)),
      std::max(inputs.sun_march_start_bias_cells, 0.1f),
      std::max(inputs.sun_march_hit_epsilon_cells, 0.01f),
      std::max(inputs.sun_march_min_step_cells, 0.05f));

  // Ensure prior compute reads of m_inject_ubo complete before overwriting it.
  {
    VkBufferMemoryBarrier pre_update{};
    pre_update.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    pre_update.srcAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    pre_update.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    pre_update.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    pre_update.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    pre_update.buffer = m_inject_ubo->getBuffer();
    pre_update.offset = 0;
    pre_update.size = sizeof(SdfgiInjectUniformData);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1,
                         &pre_update, 0, nullptr);
  }

  vkCmdUpdateBuffer(cmd, m_inject_ubo->getBuffer(), 0,
                    sizeof(SdfgiInjectUniformData), &ubo);

  {
    VkBufferMemoryBarrier post_update{};
    post_update.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    post_update.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    post_update.dstAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    post_update.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    post_update.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    post_update.buffer = m_inject_ubo->getBuffer();
    post_update.offset = 0;
    post_update.size = sizeof(SdfgiInjectUniformData);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 1,
                         &post_update, 0, nullptr);
  }

  const uint32_t groups_grid = (k_sdfgi_cascade_resolution + 3u) / 4u;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_inject_pipeline);

  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    if (!need_cascade[c]) {
      continue;
    }

    Volume3D& rad = m_radiance_cascades[c];
    barrierVolume(cmd, rad, VK_IMAGE_LAYOUT_GENERAL,
                  rad.layout == VK_IMAGE_LAYOUT_UNDEFINED
                      ? 0u
                      : VK_ACCESS_SHADER_READ_BIT,
                  VK_ACCESS_SHADER_WRITE_BIT,
                  rad.layout == VK_IMAGE_LAYOUT_UNDEFINED
                      ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                      : read_stages,
                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

    const bool preserve_overlap =
        !global_full && m_radiance_initialized[c] && m_radiance_preserve_valid[c];
    const SdfgiCascadeLevel& level = m_cascade_set.levels[c];
    PushData push{};
    push.origin_cell = glm::vec4(level.origin, level.cell_size);
    push.grid_params =
        glm::uvec4(k_sdfgi_cascade_resolution, m_triangle_count, 1u, c);
    if (preserve_overlap) {
      push.preserve_min = glm::ivec4(m_radiance_valid_min[c], 1);
      push.preserve_max = glm::ivec4(m_radiance_valid_max[c], 0);
      ++m_radiance_scroll_inject_count[c];
    } else {
      push.preserve_min = glm::ivec4(0);
      push.preserve_max = glm::ivec4(0);
      ++m_radiance_full_inject_count[c];
    }

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                            m_inject_pipeline_layout, 0, 1, &m_inject_set[c], 0,
                            nullptr);
    vkCmdPushConstants(cmd, m_inject_pipeline_layout,
                       VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushData), &push);
    vkCmdDispatch(cmd, groups_grid, groups_grid, groups_grid);

    barrierVolume(cmd, rad, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, read_stages);
    m_radiance_initialized[c] = true;
    m_radiance_needs_update[c] = false;
    m_radiance_preserve_valid[c] = false;
    m_radiance_valid_min[c] = glm::ivec3(0);
    m_radiance_valid_max[c] = glm::ivec3(0);
  }

  m_radiance_dirty = false;
  m_last_inject_inputs = inputs;
}

void SdfgiCascadePass::recordProbeUpdate(
    VkCommandBuffer cmd, const SdfgiLightInjectInputs& inputs,
    bool async_compute_queue) {
  if (m_context == nullptr || cmd == VK_NULL_HANDLE) {
    return;
  }
  const VkPipelineStageFlags read_stages =
      async_compute_queue
          ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
          : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    if (!m_cascade_initialized[c] || !m_radiance_initialized[c]) {
      return;
    }
  }

  eastl::array<bool, k_sdfgi_cascade_count> history_valid{};
  eastl::array<SdfgiCascadeScrollPlan, k_sdfgi_cascade_count> probe_plans{};
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    const SdfgiCascadeLevel& level = m_cascade_set.levels[c];
    SdfgiCascadeLevel prev_probe_level = level;
    prev_probe_level.origin = m_probe_origin[c];
    prev_probe_level.cell_size = m_probe_cell_size[c];
    probe_plans[c] = computeSdfgiCascadeScrollPlan(
        prev_probe_level, level, m_probe_initialized[c], false);
    const bool stationary =
        !probe_plans[c].full_rebuild && !probe_plans[c].can_scroll;
    const bool scrolled_probes =
        probe_plans[c].can_scroll && probe_plans[c].probes_can_scroll;
    history_valid[c] = stationary || scrolled_probes;
  }

  // Prepare per-cascade probe history snapshots:
  //  - Stationary: full 16^3 copy from previous frame.
  //  - Scrolled by a multiple of 4 voxels: wipe history to zero (invalidating
  //    the newly exposed slab) and copy only the overlapping probe box shifted
  //    by floor(voxel_delta / 4), preserving irradiance + history weight.
  //  - Non-multiple-of-4 voxel delta, jump >= cascade extent, or Frame 0: clear
  //    history to zero so unmapped / reset probes rebuild cleanly.
  VkImageSubresourceRange color_range{};
  color_range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  color_range.levelCount = 1;
  color_range.layerCount = 1;

  VkClearColorValue zero_clear{};

  VkImageCopy full_copy_region{};
  full_copy_region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  full_copy_region.srcSubresource.layerCount = 1;
  full_copy_region.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  full_copy_region.dstSubresource.layerCount = 1;
  full_copy_region.extent = {k_sdfgi_probe_resolution, k_sdfgi_probe_resolution,
                             k_sdfgi_probe_resolution};

  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    Volume3D& curr = m_probe_cascades[c];
    Volume3D& hist = m_probe_history[c];
    const SdfgiCascadeScrollPlan& plan = probe_plans[c];
    const bool stationary = !plan.full_rebuild && !plan.can_scroll;
    const bool scrolled_probes = plan.can_scroll && plan.probes_can_scroll;

    if (stationary) {
      barrierVolume(cmd, curr, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                    read_stages, VK_PIPELINE_STAGE_TRANSFER_BIT);
      barrierVolume(cmd, hist, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    hist.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? 0u
                        : VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    hist.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                        : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);

      vkCmdCopyImage(cmd, curr.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     hist.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                     &full_copy_region);

      barrierVolume(cmd, hist, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
      barrierVolume(cmd, curr, VK_IMAGE_LAYOUT_GENERAL,
                    VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    } else if (scrolled_probes) {
      barrierVolume(cmd, hist, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    hist.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? 0u
                        : VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    hist.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                        : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);

      vkCmdClearColorImage(cmd, hist.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero_clear, 1,
                           &color_range);

      barrierVolume(cmd, hist, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);
      barrierVolume(cmd, curr, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                    read_stages, VK_PIPELINE_STAGE_TRANSFER_BIT);

      VkImageCopy overlap_copy{};
      overlap_copy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      overlap_copy.srcSubresource.layerCount = 1;
      overlap_copy.srcOffset = {plan.probe_src_offset.x,
                                plan.probe_src_offset.y,
                                plan.probe_src_offset.z};
      overlap_copy.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      overlap_copy.dstSubresource.layerCount = 1;
      overlap_copy.dstOffset = {plan.probe_dst_offset.x,
                                plan.probe_dst_offset.y,
                                plan.probe_dst_offset.z};
      overlap_copy.extent = {static_cast<uint32_t>(plan.probe_copy_extent.x),
                             static_cast<uint32_t>(plan.probe_copy_extent.y),
                             static_cast<uint32_t>(plan.probe_copy_extent.z)};
      vkCmdCopyImage(cmd, curr.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     hist.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                     &overlap_copy);

      barrierVolume(cmd, hist, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
      barrierVolume(cmd, curr, VK_IMAGE_LAYOUT_GENERAL,
                    VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
      ++m_probe_scroll_count[c];
    } else {
      barrierVolume(cmd, hist, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    hist.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? 0u
                        : VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    hist.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                        : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);

      vkCmdClearColorImage(cmd, hist.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero_clear, 1,
                           &color_range);

      barrierVolume(cmd, hist, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
      barrierVolume(cmd, curr, VK_IMAGE_LAYOUT_GENERAL,
                    curr.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? 0u
                        : VK_ACCESS_SHADER_READ_BIT,
                    VK_ACCESS_SHADER_WRITE_BIT,
                    curr.layout == VK_IMAGE_LAYOUT_UNDEFINED
                        ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                        : read_stages,
                    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
      ++m_probe_full_reset_count[c];
    }
  }

  SdfgiProbeUniformData ubo{};
  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    const SdfgiCascadeLevel& level = m_cascade_set.levels[c];
    ubo.cascade_origin_cell[c] = glm::vec4(level.origin, level.cell_size);
  }
  ubo.history_valid = glm::vec4(
      history_valid[0] ? 1.0f : 0.0f, history_valid[1] ? 1.0f : 0.0f,
      history_valid[2] ? 1.0f : 0.0f, history_valid[3] ? 1.0f : 0.0f);

  const float sun_len = glm::length(inputs.sun_direction);
  const glm::vec3 sun_dir =
      sun_len > 1e-4f
          ? (inputs.sun_direction / sun_len)
          : glm::normalize(glm::vec3(-0.502215f, -0.479927f, 0.71934f));
  ubo.sun_dir_enabled = glm::vec4(sun_dir, inputs.sun_enabled ? 1.0f : 0.0f);
  ubo.sky_top_energy = glm::vec4(glm::max(inputs.sky_top, glm::vec3(0.0f)),
                                 std::max(inputs.sky_energy, 0.0f));
  ubo.sky_horizon_curve =
      glm::vec4(glm::max(inputs.sky_horizon, glm::vec3(0.0f)),
                std::max(inputs.sky_curve, 0.01f));
  ubo.sky_sun = glm::vec4(inputs.sun_angle_max, inputs.sun_curve,
                          std::max(inputs.background_energy, 0.0f),
                          inputs.sky_enabled ? 1.0f : 0.0f);
  ubo.trace_params = glm::vec4(
      static_cast<float>(k_sdfgi_probe_march_max_steps),
      k_sdfgi_probe_march_hit_epsilon_cells,
      k_sdfgi_probe_march_min_step_cells, k_sdfgi_probe_bounce_attenuation);
  ubo.blend_params =
      glm::vec4(k_sdfgi_probe_history_blend, k_sdfgi_probe_current_blend,
                k_sdfgi_probe_march_start_bias_cells, 0.0f);

  // Ensure prior compute reads of m_probe_ubo complete before overwriting it.
  {
    VkBufferMemoryBarrier pre_update{};
    pre_update.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    pre_update.srcAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    pre_update.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    pre_update.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    pre_update.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    pre_update.buffer = m_probe_ubo->getBuffer();
    pre_update.offset = 0;
    pre_update.size = sizeof(SdfgiProbeUniformData);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1,
                         &pre_update, 0, nullptr);
  }

  vkCmdUpdateBuffer(cmd, m_probe_ubo->getBuffer(), 0,
                    sizeof(SdfgiProbeUniformData), &ubo);

  {
    VkBufferMemoryBarrier post_update{};
    post_update.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    post_update.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    post_update.dstAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    post_update.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    post_update.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    post_update.buffer = m_probe_ubo->getBuffer();
    post_update.offset = 0;
    post_update.size = sizeof(SdfgiProbeUniformData);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 1,
                         &post_update, 0, nullptr);
  }

  const uint32_t groups_probes = (k_sdfgi_probe_resolution + 3u) / 4u;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_probe_pipeline);

  for (uint32_t c = 0; c < k_sdfgi_cascade_count; ++c) {
    const SdfgiCascadeLevel& level = m_cascade_set.levels[c];
    PushData push{};
    push.origin_cell = glm::vec4(level.origin, level.cell_size);
    push.grid_params = glm::uvec4(k_sdfgi_probe_resolution, 0u,
                                  history_valid[c] ? 1u : 0u, c);

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                            m_probe_pipeline_layout, 0, 1, &m_probe_set[c], 0,
                            nullptr);
    vkCmdPushConstants(cmd, m_probe_pipeline_layout,
                       VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushData), &push);
    vkCmdDispatch(cmd, groups_probes, groups_probes, groups_probes);

    barrierVolume(cmd, m_probe_cascades[c],
                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, read_stages);

    m_probe_initialized[c] = true;
    m_probe_origin[c] = level.origin;
    m_probe_cell_size[c] = level.cell_size;
  }
}

VkBuffer SdfgiCascadePass::probeUniformBuffer(uint64_t* out_size) const {
  if (out_size != nullptr) {
    *out_size = m_probe_ubo ? static_cast<uint64_t>(m_probe_ubo->getSize()) : 0u;
  }
  return m_probe_ubo ? m_probe_ubo->getBuffer() : VK_NULL_HANDLE;
}

void SdfgiCascadePass::recordSliceDebug(VkCommandBuffer cmd,
                                        OffscreenRenderTarget* offscreen,
                                        const glm::vec3& camera_position,
                                        const SdfgiSliceDebugSettings& settings,
                                        uint32_t frame_index,
                                        bool frame_graph_managed) {
  if (m_context == nullptr || cmd == VK_NULL_HANDLE || offscreen == nullptr ||
      !settings.enabled) {
    return;
  }

  const uint32_t slot = frame_index % k_frames;
  const uint32_t cascade = clampSdfgiCascadeIndex(settings.cascade_index);
  if (!m_cascade_initialized[cascade]) {
    return;
  }

  const VkExtent2D extent = offscreen->getExtent();
  const VkImageView color_view = offscreen->getImageView();
  if (extent.width == 0 || extent.height == 0 || color_view == VK_NULL_HANDLE) {
    return;
  }

  // Ensure radiance volume has a valid SHADER_READ_ONLY_OPTIMAL layout even if
  // slice debug is called before recordLightInjection().
  Volume3D& rad_vol = m_radiance_cascades[cascade];
  if (rad_vol.layout == VK_IMAGE_LAYOUT_UNDEFINED) {
    barrierVolume(cmd, rad_vol, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0u,
                  VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkClearColorValue zero_clear{};
    VkImageSubresourceRange range{};
    range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    range.levelCount = 1;
    range.layerCount = 1;
    vkCmdClearColorImage(cmd, rad_vol.image,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero_clear, 1,
                         &range);
    barrierVolume(cmd, rad_vol, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  }

  if (m_slice_framebuffer[slot] == VK_NULL_HANDLE ||
      m_slice_color_view[slot] != color_view ||
      m_slice_fb_width[slot] != extent.width ||
      m_slice_fb_height[slot] != extent.height) {
    if (m_slice_framebuffer[slot] != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(m_context->getDevice(), m_slice_framebuffer[slot],
                           nullptr);
      m_slice_framebuffer[slot] = VK_NULL_HANDLE;
    }
    VkFramebufferCreateInfo fb_info{};
    fb_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb_info.renderPass = m_slice_render_pass;
    fb_info.attachmentCount = 1;
    fb_info.pAttachments = &color_view;
    fb_info.width = extent.width;
    fb_info.height = extent.height;
    fb_info.layers = 1;
    const VkResult fbr = vkCreateFramebuffer(
        m_context->getDevice(), &fb_info, nullptr, &m_slice_framebuffer[slot]);
    if (fbr != VK_SUCCESS) {
      LOG_FATAL("[SdfgiCascadePass] vkCreateFramebuffer failed: {}",
                static_cast<int>(fbr));
    }
    m_slice_color_view[slot] = color_view;
    m_slice_fb_width[slot] = extent.width;
    m_slice_fb_height[slot] = extent.height;
  }

  const SdfgiCascadeLevel& level = m_cascade_set.levels[cascade];
  SliceDebugUniformData ubo{};
  ubo.cascade_origin_cell = glm::vec4(level.origin, level.cell_size);
  ubo.slice_params = glm::vec4(static_cast<float>(cascade),
                               static_cast<float>(settings.axis),
                               clampSdfgiSlicePosition(settings.slice_position),
                               static_cast<float>(settings.mode));
  ubo.viewport_and_range = glm::vec4(
      static_cast<float>(extent.width), static_cast<float>(extent.height),
      static_cast<float>(k_sdfgi_cascade_resolution), level.extent);
  ubo.camera_pos_pad = glm::vec4(camera_position, 0.0f);
  m_slice_ubo[slot]->upload(&ubo, sizeof(SliceDebugUniformData));

  VkRenderPassBeginInfo rp_begin{};
  rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rp_begin.renderPass =
      frame_graph_managed ? m_fg_slice_render_pass : m_slice_render_pass;
  rp_begin.framebuffer = m_slice_framebuffer[slot];
  rp_begin.renderArea.offset = {0, 0};
  rp_begin.renderArea.extent = extent;
  vkCmdBeginRenderPass(cmd, &rp_begin, VK_SUBPASS_CONTENTS_INLINE);

  VkViewport viewport{};
  viewport.width = static_cast<float>(extent.width);
  viewport.height = static_cast<float>(extent.height);
  viewport.maxDepth = 1.0f;
  vkCmdSetViewport(cmd, 0, 1, &viewport);

  VkRect2D scissor{};
  scissor.extent = extent;
  vkCmdSetScissor(cmd, 0, 1, &scissor);

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    m_slice_debug_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          m_slice_debug_pipeline_layout, 0, 1,
                          &m_slice_debug_set[slot][cascade], 0, nullptr);
  vkCmdDraw(cmd, 3, 1, 0, 0);
  vkCmdEndRenderPass(cmd);
}

bool SdfgiCascadePass::readbackVolume3D(
    Volume3D& vol, eastl::vector<glm::vec4>& out_voxels) {
  if (m_context == nullptr || m_allocator == nullptr ||
      vol.image == VK_NULL_HANDLE || vol.resolution == 0) {
    return false;
  }

  const uint32_t res = vol.resolution;
  const uint32_t voxel_count = res * res * res;
  const VkDeviceSize byte_size =
      static_cast<VkDeviceSize>(voxel_count) * 4u * sizeof(uint16_t);
  VulkanBuffer staging;
  staging.create(m_allocator, byte_size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VMA_MEMORY_USAGE_GPU_TO_CPU);

  const VkImageLayout prev_layout = vol.layout;

  VkCommandBuffer cmd = m_context->beginImmediateCommands();
  barrierVolume(cmd, vol, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT);

  VkBufferImageCopy region{};
  region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  region.imageSubresource.mipLevel = 0;
  region.imageSubresource.baseArrayLayer = 0;
  region.imageSubresource.layerCount = 1;
  region.imageExtent = {res, res, res};
  vkCmdCopyImageToBuffer(cmd, vol.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         staging.getBuffer(), 1, &region);

  const VkImageLayout restore_layout =
      prev_layout == VK_IMAGE_LAYOUT_UNDEFINED
          ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
          : prev_layout;
  barrierVolume(cmd, vol, restore_layout, VK_ACCESS_TRANSFER_READ_BIT,
                VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
  m_context->endImmediateCommands(cmd);

  eastl::vector<uint16_t> raw_halfs(voxel_count * 4u);
  const bool ok = staging.download(raw_halfs.data(), byte_size);
  staging.destroy();
  if (!ok) {
    return false;
  }

  out_voxels.resize(voxel_count);
  for (uint32_t i = 0; i < voxel_count; ++i) {
    out_voxels[i] = glm::vec4(halfToFloat(raw_halfs[i * 4u + 0u]),
                              halfToFloat(raw_halfs[i * 4u + 1u]),
                              halfToFloat(raw_halfs[i * 4u + 2u]),
                              halfToFloat(raw_halfs[i * 4u + 3u]));
  }
  return true;
}

bool SdfgiCascadePass::readbackCascadeVolume(
    uint32_t cascade_index, eastl::vector<glm::vec4>& out_voxels) {
  if (cascade_index >= k_sdfgi_cascade_count ||
      !m_cascade_initialized[cascade_index]) {
    return false;
  }
  return readbackVolume3D(m_cascades[cascade_index], out_voxels);
}

bool SdfgiCascadePass::readbackRadianceVolume(
    uint32_t cascade_index, eastl::vector<glm::vec4>& out_voxels) {
  if (cascade_index >= k_sdfgi_cascade_count ||
      !m_radiance_initialized[cascade_index]) {
    return false;
  }
  return readbackVolume3D(m_radiance_cascades[cascade_index], out_voxels);
}

bool SdfgiCascadePass::readbackProbeVolume(
    uint32_t cascade_index, eastl::vector<glm::vec4>& out_probes) {
  if (cascade_index >= k_sdfgi_cascade_count ||
      !m_probe_initialized[cascade_index]) {
    return false;
  }
  return readbackVolume3D(m_probe_cascades[cascade_index], out_probes);
}

}  // namespace Blunder
