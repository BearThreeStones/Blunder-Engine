#include "runtime/function/render/overlay/debug_draw_overlay.h"

#include <algorithm>
#include <cmath>
#include <vulkan/vulkan.h>

#include <glm/mat4x4.hpp>

#include "EASTL/memory.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/render/overlay/overlay_resources.h"
#include "runtime/function/render/overlay/overlay_state.h"
#include "runtime/function/render/rhi/rhi_desc.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/resource/asset/texture2d_asset.h"
#include "runtime/function/render/vulkan_backend/vulkan_command_list.h"
#include "runtime/function/render/vulkan_backend/vulkan_graphics_pipeline.h"

namespace Blunder {

namespace {

constexpr uint32_t k_min_storage_commands = 256u;

struct DebugDrawUniformData {
  glm::mat4 view{1.0f};
  glm::mat4 proj{1.0f};
  float line_width_px{1.0f};
  float viewport_width_px{1.0f};
  float viewport_height_px{1.0f};
  float command_count{0.0f};
  float alpha_mul{1.0f};
  float pad0{0.0f};
  float pad1{0.0f};
  float pad2{0.0f};
};

static_assert(sizeof(DebugDrawUniformData) == 160u,
              "DebugDrawUniformData must match debug_draw.slang std140 UBO");

uint32_t nextPow2(uint32_t value) {
  uint32_t cap = k_min_storage_commands;
  while (cap < value) {
    if (cap > (1u << 30)) {
      return value;
    }
    cap *= 2u;
  }
  return cap;
}

rhi::GraphicsPipelineDesc makeDebugDrawDesc(rhi::CompareOp depth_compare) {
  rhi::GraphicsPipelineDesc desc{};
  desc.shader_path = "engine/shaders/debug_draw.slang";
  desc.enable_vertex_input = false;
  desc.topology = rhi::PrimitiveTopology::TriangleList;
  desc.cull_mode = rhi::CullMode::None;
  desc.enable_blend = true;
  desc.enable_depth_test = false;
  desc.enable_depth_write = false;
  desc.depth_compare_op = depth_compare;
  desc.expected_descriptor_binding_count = 2;
  desc.expected_descriptor_bindings[0] = 0;
  desc.expected_descriptor_bindings[1] = 1;
  desc.expected_descriptor_kinds[0] = ShaderDescriptorKind::UniformBuffer;
  desc.expected_descriptor_kinds[1] = ShaderDescriptorKind::StorageBuffer;
  return desc;
}

struct Line3DRibbonUniformData {
  glm::mat4 view_proj{1.0f};
  glm::vec4 camera_pos{0.0f};
  glm::vec4 display_flags{0.0f};
};

static_assert(sizeof(Line3DRibbonUniformData) == 96u,
              "Line3DRibbonUniformData must match line3d_ribbon.slang std140");

rhi::GraphicsPipelineDesc makeRibbonDesc() {
  rhi::GraphicsPipelineDesc desc{};
  desc.shader_path = "engine/shaders/line3d_ribbon.slang";
  desc.enable_vertex_input = false;
  desc.topology = rhi::PrimitiveTopology::TriangleList;
  desc.cull_mode = rhi::CullMode::None;
  desc.enable_blend = true;
  desc.enable_depth_test = true;
  desc.enable_depth_write = false;
  desc.depth_compare_op = rhi::CompareOp::LessOrEqual;
  desc.expected_descriptor_binding_count = 4;
  desc.expected_descriptor_bindings[0] = 0;
  desc.expected_descriptor_bindings[1] = 1;
  desc.expected_descriptor_bindings[2] = 2;
  desc.expected_descriptor_bindings[3] = 3;
  desc.expected_descriptor_kinds[0] = ShaderDescriptorKind::UniformBuffer;
  desc.expected_descriptor_kinds[1] = ShaderDescriptorKind::StorageBuffer;
  desc.expected_descriptor_kinds[2] = ShaderDescriptorKind::SampledImage;
  desc.expected_descriptor_kinds[3] = ShaderDescriptorKind::Sampler;
  return desc;
}

}  // namespace

DebugDrawOverlay::~DebugDrawOverlay() {
  shutdown();
}

void DebugDrawOverlay::initialize(const OverlayResources& res,
                                  SlangCompiler* compiler,
                                  VkRenderPass render_pass) {
  ASSERT(res.vk_context);
  ASSERT(res.vk_allocator);
  ASSERT(compiler);
  ASSERT(render_pass != VK_NULL_HANDLE);

  m_vk_context = res.vk_context;
  m_vk_allocator = res.vk_allocator;

  m_xray_pipeline = eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_xray_pipeline->bind(m_vk_context, compiler);
  m_xray_pipeline->initializeWithRenderPass(
      render_pass, makeDebugDrawDesc(rhi::CompareOp::Greater));

  m_front_pipeline = eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_front_pipeline->bind(m_vk_context, compiler);
  m_front_pipeline->initializeWithRenderPass(
      render_pass, makeDebugDrawDesc(rhi::CompareOp::LessOrEqual));

  m_ribbon_pipeline = eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_ribbon_pipeline->bind(m_vk_context, compiler);
  m_ribbon_pipeline->initializeWithRenderPass(render_pass, makeRibbonDesc());

  const uint32_t frames = VulkanSync::k_max_frames_in_flight;
  m_uniform_xray.resize(frames);
  m_uniform_front.resize(frames);
  m_uniform_ribbon.resize(frames);
  m_storage_buffers.resize(frames);
  m_ribbon_buffers.resize(frames);
  for (uint32_t i = 0; i < frames; ++i) {
    m_uniform_xray[i] = eastl::make_unique<VulkanBuffer>();
    m_uniform_xray[i]->create(m_vk_allocator, sizeof(DebugDrawUniformData),
                              VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                              VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_uniform_front[i] = eastl::make_unique<VulkanBuffer>();
    m_uniform_front[i]->create(m_vk_allocator, sizeof(DebugDrawUniformData),
                               VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                               VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_uniform_ribbon[i] = eastl::make_unique<VulkanBuffer>();
    m_uniform_ribbon[i]->create(m_vk_allocator, sizeof(Line3DRibbonUniformData),
                                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_storage_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_storage_buffers[i]->create(
        m_vk_allocator,
        static_cast<VkDeviceSize>(k_min_storage_commands *
                                  sizeof(GizmoLineCommand)),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_ribbon_buffers[i] = eastl::make_unique<VulkanBuffer>();
    m_ribbon_buffers[i]->create(
        m_vk_allocator,
        static_cast<VkDeviceSize>(k_min_storage_commands *
                                  sizeof(Line3DRibbonSegment)),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
  }

  // 1x1 white fallback LUT texture so ribbon descriptors remain valid even
  // before a deferred render path publishes a world LUT view.
  {
    Asset::Meta meta{};
    meta.virtual_path = "generated://ribbon_lut_fallback";
    eastl::vector<uint8_t> pixels = {255u, 255u, 255u, 255u};
    Texture2DAsset asset(eastl::move(meta), 1u, 1u, 4u, eastl::move(pixels));
    m_fallback_lut = eastl::make_unique<VulkanTexture>();
    m_fallback_lut->createFromTexture2DAsset(m_vk_context, m_vk_allocator, asset);

    VkSamplerCreateInfo sampler_info{};
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = VK_FILTER_LINEAR;
    sampler_info.minFilter = VK_FILTER_LINEAR;
    sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(m_vk_context->getDevice(), &sampler_info, nullptr,
                    &m_fallback_lut_sampler);
  }

  VkDevice device = m_vk_context->getDevice();
  VkDescriptorPoolSize pool_sizes[4]{};
  pool_sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  pool_sizes[0].descriptorCount = frames * 3u;
  pool_sizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  pool_sizes[1].descriptorCount = frames * 3u;
  pool_sizes[2].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  pool_sizes[2].descriptorCount = frames;
  pool_sizes[3].type = VK_DESCRIPTOR_TYPE_SAMPLER;
  pool_sizes[3].descriptorCount = frames;

  VkDescriptorPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool_info.poolSizeCount = 4;
  pool_info.pPoolSizes = pool_sizes;
  pool_info.maxSets = frames * 3u;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  const VkResult pool_result =
      vkCreateDescriptorPool(device, &pool_info, nullptr, &pool);
  if (pool_result != VK_SUCCESS) {
    LOG_FATAL("[DebugDrawOverlay] vkCreateDescriptorPool failed: {}",
              static_cast<int>(pool_result));
  }
  m_descriptor_pool = reinterpret_cast<uintptr_t>(pool);

  const VkDescriptorSetLayout line_layout =
      m_front_pipeline->nativePipeline()->getDescriptorSetLayout();
  const VkDescriptorSetLayout ribbon_layout =
      m_ribbon_pipeline->nativePipeline()->getDescriptorSetLayout();
  eastl::vector<VkDescriptorSetLayout> layouts(frames * 3u, line_layout);
  for (uint32_t i = 0; i < frames; ++i) {
    layouts[frames * 2u + i] = ribbon_layout;
  }
  VkDescriptorSetAllocateInfo alloc_info{};
  alloc_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  alloc_info.descriptorPool = pool;
  alloc_info.descriptorSetCount = frames * 3u;
  alloc_info.pSetLayouts = layouts.data();

  eastl::vector<VkDescriptorSet> sets(frames * 3u);
  const VkResult set_result =
      vkAllocateDescriptorSets(device, &alloc_info, sets.data());
  if (set_result != VK_SUCCESS) {
    LOG_FATAL("[DebugDrawOverlay] vkAllocateDescriptorSets failed: {}",
              static_cast<int>(set_result));
  }
  m_sets_xray.resize(frames);
  m_sets_front.resize(frames);
  m_sets_ribbon.resize(frames);
  m_bound_ribbon_lut_view.resize(frames, VK_NULL_HANDLE);
  m_bound_ribbon_lut_sampler.resize(frames, VK_NULL_HANDLE);
  for (uint32_t i = 0; i < frames; ++i) {
    m_sets_xray[i] = reinterpret_cast<uintptr_t>(sets[i]);
    m_sets_front[i] = reinterpret_cast<uintptr_t>(sets[frames + i]);
    m_sets_ribbon[i] = reinterpret_cast<uintptr_t>(sets[frames * 2u + i]);
    updateFrameDescriptors(i);
    updateRibbonDescriptors(i, m_fallback_lut->getImageView(),
                            m_fallback_lut_sampler);
  }
}

void DebugDrawOverlay::shutdown() {
  if (m_vk_context == nullptr) {
    return;
  }
  VkDevice device = m_vk_context->getDevice();
  auto destroy_bufs = [](auto& bufs) {
    for (auto& buf : bufs) {
      if (buf) {
        buf->destroy();
        buf.reset();
      }
    }
    bufs.clear();
  };
  destroy_bufs(m_uniform_xray);
  destroy_bufs(m_uniform_front);
  destroy_bufs(m_uniform_ribbon);
  destroy_bufs(m_storage_buffers);
  destroy_bufs(m_ribbon_buffers);
  m_sets_xray.clear();
  m_sets_front.clear();
  m_sets_ribbon.clear();
  m_bound_ribbon_lut_view.clear();
  m_bound_ribbon_lut_sampler.clear();
  if (m_fallback_lut_sampler != VK_NULL_HANDLE) {
    vkDestroySampler(device, m_fallback_lut_sampler, nullptr);
    m_fallback_lut_sampler = VK_NULL_HANDLE;
  }
  if (m_fallback_lut) {
    m_fallback_lut->destroy();
    m_fallback_lut.reset();
  }
  if (m_descriptor_pool != 0) {
    vkDestroyDescriptorPool(
        device, reinterpret_cast<VkDescriptorPool>(m_descriptor_pool), nullptr);
    m_descriptor_pool = 0;
  }
  if (m_ribbon_pipeline) {
    m_ribbon_pipeline->shutdown();
    m_ribbon_pipeline.reset();
  }
  if (m_xray_pipeline) {
    m_xray_pipeline->shutdown();
    m_xray_pipeline.reset();
  }
  if (m_front_pipeline) {
    m_front_pipeline->shutdown();
    m_front_pipeline.reset();
  }
  m_vk_allocator = nullptr;
  m_vk_context = nullptr;
}

void DebugDrawOverlay::updateFrameDescriptors(uint32_t frame_slot) {
  auto write_set = [&](uintptr_t set_bits, VulkanBuffer& ubo) {
    const VkDescriptorSet set = reinterpret_cast<VkDescriptorSet>(set_bits);
    VkDescriptorBufferInfo ubo_info{};
    ubo_info.buffer = ubo.getBuffer();
    ubo_info.offset = 0;
    ubo_info.range = sizeof(DebugDrawUniformData);
    VkDescriptorBufferInfo ssbo_info{};
    ssbo_info.buffer = m_storage_buffers[frame_slot]->getBuffer();
    ssbo_info.offset = 0;
    ssbo_info.range = m_storage_buffers[frame_slot]->getSize();
    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].descriptorCount = 1;
    writes[0].pBufferInfo = &ubo_info;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = set;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].descriptorCount = 1;
    writes[1].pBufferInfo = &ssbo_info;
    vkUpdateDescriptorSets(m_vk_context->getDevice(), 2, writes, 0, nullptr);
  };
  write_set(m_sets_xray[frame_slot], *m_uniform_xray[frame_slot]);
  write_set(m_sets_front[frame_slot], *m_uniform_front[frame_slot]);
}

void DebugDrawOverlay::ensureStorageCapacity(uint32_t frame_slot,
                                             uint32_t command_count) {
  const uint32_t needed = std::max(command_count, 1u);
  const VkDeviceSize bytes =
      static_cast<VkDeviceSize>(needed * sizeof(GizmoLineCommand));
  if (m_storage_buffers[frame_slot] &&
      m_storage_buffers[frame_slot]->getSize() >= bytes) {
    return;
  }
  const uint32_t cap = nextPow2(needed);
  m_storage_buffers[frame_slot]->destroy();
  m_storage_buffers[frame_slot]->create(
      m_vk_allocator,
      static_cast<VkDeviceSize>(cap * sizeof(GizmoLineCommand)),
      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
  updateFrameDescriptors(frame_slot);
}

void DebugDrawOverlay::updateRibbonDescriptors(uint32_t frame_slot,
                                               VkImageView lut_view,
                                               VkSampler lut_sampler) {
  const VkImageView view =
      lut_view != VK_NULL_HANDLE ? lut_view
                                 : (m_fallback_lut ? m_fallback_lut->getImageView()
                                                   : VK_NULL_HANDLE);
  const VkSampler samp =
      lut_sampler != VK_NULL_HANDLE ? lut_sampler : m_fallback_lut_sampler;
  const VkDescriptorSet set =
      reinterpret_cast<VkDescriptorSet>(m_sets_ribbon[frame_slot]);
  VkDescriptorBufferInfo ubo_info{};
  ubo_info.buffer = m_uniform_ribbon[frame_slot]->getBuffer();
  ubo_info.offset = 0;
  ubo_info.range = sizeof(Line3DRibbonUniformData);
  VkDescriptorBufferInfo ssbo_info{};
  ssbo_info.buffer = m_ribbon_buffers[frame_slot]->getBuffer();
  ssbo_info.offset = 0;
  ssbo_info.range = m_ribbon_buffers[frame_slot]->getSize();
  VkDescriptorImageInfo lut_info{};
  lut_info.imageView = view;
  lut_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VkDescriptorImageInfo lut_sampler_info{};
  lut_sampler_info.sampler = samp;
  VkWriteDescriptorSet writes[4]{};
  writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[0].dstSet = set;
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].descriptorCount = 1;
  writes[0].pBufferInfo = &ubo_info;
  writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[1].dstSet = set;
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[1].descriptorCount = 1;
  writes[1].pBufferInfo = &ssbo_info;
  writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[2].dstSet = set;
  writes[2].dstBinding = 2;
  writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[2].descriptorCount = 1;
  writes[2].pImageInfo = &lut_info;
  writes[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[3].dstSet = set;
  writes[3].dstBinding = 3;
  writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[3].descriptorCount = 1;
  writes[3].pImageInfo = &lut_sampler_info;
  vkUpdateDescriptorSets(m_vk_context->getDevice(), 4, writes, 0, nullptr);
  if (frame_slot < m_bound_ribbon_lut_view.size()) {
    m_bound_ribbon_lut_view[frame_slot] = view;
    m_bound_ribbon_lut_sampler[frame_slot] = samp;
  }
}

void DebugDrawOverlay::ensureRibbonCapacity(uint32_t frame_slot,
                                            uint32_t segment_count) {
  const uint32_t needed = std::max(segment_count, 1u);
  const VkDeviceSize bytes =
      static_cast<VkDeviceSize>(needed * sizeof(Line3DRibbonSegment));
  if (m_ribbon_buffers[frame_slot] &&
      m_ribbon_buffers[frame_slot]->getSize() >= bytes) {
    return;
  }
  const uint32_t cap = nextPow2(needed);
  m_ribbon_buffers[frame_slot]->destroy();
  m_ribbon_buffers[frame_slot]->create(
      m_vk_allocator,
      static_cast<VkDeviceSize>(cap * sizeof(Line3DRibbonSegment)),
      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
  const VkImageView view = frame_slot < m_bound_ribbon_lut_view.size()
                               ? m_bound_ribbon_lut_view[frame_slot]
                               : VK_NULL_HANDLE;
  const VkSampler samp = frame_slot < m_bound_ribbon_lut_sampler.size()
                             ? m_bound_ribbon_lut_sampler[frame_slot]
                             : VK_NULL_HANDLE;
  updateRibbonDescriptors(frame_slot, view, samp);
}

DebugDrawBatchStats DebugDrawOverlay::draw(VkCommandBuffer cmd,
                                           const OverlayState& state) {
  DebugDrawBatchStats stats{};
  if (m_front_pipeline == nullptr || m_xray_pipeline == nullptr) {
    return stats;
  }

  const uint32_t frames = VulkanSync::k_max_frames_in_flight;
  const uint32_t frame_slot = state.frame_index % frames;

  // Depth-tested 3D camera-facing world-space ribbons (Line3DComponent).
  const uint32_t ribbon_count = DebugDraw::ribbonCount();
  if (ribbon_count > 0u && m_ribbon_pipeline != nullptr) {
    const VkImageView req_view =
        state.world_lut_view != 0
            ? reinterpret_cast<VkImageView>(state.world_lut_view)
            : (m_fallback_lut ? m_fallback_lut->getImageView() : VK_NULL_HANDLE);
    const VkSampler req_samp =
        state.world_lut_sampler != 0
            ? reinterpret_cast<VkSampler>(state.world_lut_sampler)
            : m_fallback_lut_sampler;
    if (frame_slot < m_bound_ribbon_lut_view.size() &&
        (m_bound_ribbon_lut_view[frame_slot] != req_view ||
         m_bound_ribbon_lut_sampler[frame_slot] != req_samp)) {
      updateRibbonDescriptors(frame_slot, req_view, req_samp);
    }
    ensureRibbonCapacity(frame_slot, ribbon_count);
    m_ribbon_buffers[frame_slot]->upload(
        DebugDraw::ribbonData(),
        static_cast<VkDeviceSize>(ribbon_count * sizeof(Line3DRibbonSegment)));
    const bool has_lut =
        state.world_lut_view != 0 && state.world_lut_sampler != 0;
    Line3DRibbonUniformData r_ubo{};
    r_ubo.view_proj = state.projection * state.view;
    r_ubo.camera_pos =
        glm::vec4(state.camera_position, static_cast<float>(ribbon_count));
    r_ubo.display_flags = glm::vec4(
        state.environment_enabled ? 1.0f : 0.0f,
        static_cast<float>(state.world_tonemap_mode),
        has_lut ? state.world_lut_strength : 0.0f, 0.0f);
    m_uniform_ribbon[frame_slot]->upload(&r_ubo, sizeof(r_ubo));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      m_ribbon_pipeline->nativePipeline()->getGraphicsPipeline());
    const VkDescriptorSet ribbon_set =
        reinterpret_cast<VkDescriptorSet>(m_sets_ribbon[frame_slot]);
    vkCmdBindDescriptorSets(
        cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
        m_ribbon_pipeline->nativePipeline()->getPipelineLayout(), 0, 1,
        &ribbon_set, 0, nullptr);
    vkCmdDraw(cmd, 6u, ribbon_count, 0u, 0u);
    stats.draw_calls += 1;
    stats.command_count += ribbon_count;
  }

  m_stream.clear();
  DebugDraw::expandLines(m_stream, state);
  const uint32_t line_count = m_stream.size();
  if (line_count == 0u) {
    return stats;
  }
  stats.command_count += line_count;

  DebugDrawUniformData uniform{};
  uniform.view = state.view;
  uniform.proj = state.projection;
  uniform.line_width_px = DebugDraw::k_default_width_px;
  uniform.viewport_width_px =
      std::max(static_cast<float>(state.viewport_width), 1.0f);
  uniform.viewport_height_px =
      std::max(static_cast<float>(state.viewport_height), 1.0f);
  uniform.command_count = static_cast<float>(line_count);

  ensureStorageCapacity(frame_slot, line_count);
  m_storage_buffers[frame_slot]->upload(
      m_stream.commands().data(),
      static_cast<VkDeviceSize>(line_count * sizeof(GizmoLineCommand)));

  uniform.alpha_mul = DebugDraw::k_xray_alpha;
  m_uniform_xray[frame_slot]->upload(&uniform, sizeof(uniform));
  uniform.alpha_mul = 1.0f;
  m_uniform_front[frame_slot]->upload(&uniform, sizeof(uniform));

  auto bind_draw = [&](vulkan_backend::VulkanGraphicsPipeline& pipeline,
                       uintptr_t set_bits) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      pipeline.nativePipeline()->getGraphicsPipeline());
    const VkDescriptorSet descriptor_set =
        reinterpret_cast<VkDescriptorSet>(set_bits);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            pipeline.nativePipeline()->getPipelineLayout(), 0,
                            1, &descriptor_set, 0, nullptr);
    vkCmdDraw(cmd, k_gizmo_line_batch_verts, line_count, 0, 0);
  };

  bind_draw(*m_front_pipeline, m_sets_front[frame_slot]);
  stats.draw_calls += 1;
  return stats;
}

}  // namespace Blunder
