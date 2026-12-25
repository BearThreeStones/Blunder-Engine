#include "runtime/function/render/post/dof_pass.h"

#include <algorithm>

#include <slang.h>
#include <glm/gtc/matrix_inverse.hpp>
#include <vk_mem_alloc.h>

#include "EASTL/vector.h"
#include "runtime/core/base/macro.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_shader.h"

namespace Blunder {

namespace {

struct DofUniformData {
  glm::mat4 inv_projection{1.0f};
  glm::vec4 screen_params{1.0f};
  glm::vec4 dof_params{5.25f, 2.0f, 0.55f, 0.0f};
  glm::vec4 clip_params{0.1f, 100.0f, 0.0f, 0.0f};
  glm::vec4 far_params{13.0f, 2.0f, 0.0f, 0.0f};
};

}  // namespace

DofPass::~DofPass() { shutdown(); }

void DofPass::initialize(VulkanContext* context, VulkanAllocator* allocator,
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
  sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkCreateSampler(device, &sampler, nullptr, &m_linear_sampler);

  sampler.magFilter = VK_FILTER_NEAREST;
  sampler.minFilter = VK_FILTER_NEAREST;
  vkCreateSampler(device, &sampler, nullptr, &m_depth_sampler);

  for (uint32_t i = 0; i < k_slots; ++i) {
    m_uniform_buffer[i] = eastl::make_unique<VulkanBuffer>();
    m_uniform_buffer[i]->create(m_allocator, sizeof(DofUniformData),
                                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                VMA_MEMORY_USAGE_CPU_TO_GPU);
  }

  createRenderPass();
  createDescriptorResources();
  createPipeline();
}

void DofPass::shutdown() {
  if (m_context == nullptr) {
    return;
  }
  destroyPipeline();
  destroyDescriptorResources();
  destroyRenderPass();

  VkDevice device = m_context->getDevice();
  if (m_linear_sampler != VK_NULL_HANDLE) {
    vkDestroySampler(device, m_linear_sampler, nullptr);
    m_linear_sampler = VK_NULL_HANDLE;
  }
  if (m_depth_sampler != VK_NULL_HANDLE) {
    vkDestroySampler(device, m_depth_sampler, nullptr);
    m_depth_sampler = VK_NULL_HANDLE;
  }
  for (uint32_t i = 0; i < k_slots; ++i) {
    if (m_uniform_buffer[i]) {
      m_uniform_buffer[i]->destroy();
      m_uniform_buffer[i].reset();
    }
  }
  m_compiler = nullptr;
  m_allocator = nullptr;
  m_context = nullptr;
}

void DofPass::resize(uint32_t width, uint32_t height) {
  if (width == 0 || height == 0 || (width == m_width && height == m_height)) {
    return;
  }
  dropFramebuffers();
  m_width = width;
  m_height = height;
}

void DofPass::createRenderPass() {
  VkAttachmentDescription color{};
  color.format = VK_FORMAT_R8G8B8A8_UNORM;
  color.samples = VK_SAMPLE_COUNT_1_BIT;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  color.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

  VkAttachmentReference color_ref{};
  color_ref.attachment = 0;
  color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

  VkSubpassDescription subpass{};
  subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  subpass.colorAttachmentCount = 1;
  subpass.pColorAttachments = &color_ref;

  VkSubpassDependency dep{};
  dep.srcSubpass = VK_SUBPASS_EXTERNAL;
  dep.dstSubpass = 0;
  dep.srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  dep.srcAccessMask = VK_ACCESS_SHADER_READ_BIT |
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

  VkRenderPassCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
  info.attachmentCount = 1;
  info.pAttachments = &color;
  info.subpassCount = 1;
  info.pSubpasses = &subpass;
  info.dependencyCount = 1;
  info.pDependencies = &dep;

  const VkResult result =
      vkCreateRenderPass(m_context->getDevice(), &info, nullptr, &m_render_pass);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[DofPass] vkCreateRenderPass failed: {}", static_cast<int>(result));
  }
}

void DofPass::dropFramebuffers() {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  for (uint32_t i = 0; i < k_slots; ++i) {
    if (m_framebuffer[i] != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(device, m_framebuffer[i], nullptr);
      m_framebuffer[i] = VK_NULL_HANDLE;
    }
    m_framebuffer_color_view[i] = VK_NULL_HANDLE;
    m_desc_valid[i] = false;
    m_desc_snapshot_view[i] = VK_NULL_HANDLE;
    m_desc_snapshot_id[i] = 0u;
    m_desc_depth_view[i] = VK_NULL_HANDLE;
  }
}

void DofPass::destroyRenderPass() {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  for (uint32_t i = 0; i < k_slots; ++i) {
    if (m_framebuffer[i] != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(device, m_framebuffer[i], nullptr);
      m_framebuffer[i] = VK_NULL_HANDLE;
      m_framebuffer_color_view[i] = VK_NULL_HANDLE;
    }
  }
  if (m_render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(device, m_render_pass, nullptr);
    m_render_pass = VK_NULL_HANDLE;
  }
}

void DofPass::createDescriptorResources() {
  VkDevice device = m_context->getDevice();

  VkDescriptorSetLayoutBinding bindings[5]{};
  bindings[0].binding = 0;
  bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  bindings[0].descriptorCount = 1;
  bindings[0].stageFlags =
      VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  bindings[1].binding = 1;
  bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  bindings[1].descriptorCount = 1;
  bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  bindings[2].binding = 2;
  bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  bindings[2].descriptorCount = 1;
  bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  bindings[3].binding = 3;
  bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  bindings[3].descriptorCount = 1;
  bindings[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  bindings[4].binding = 4;
  bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  bindings[4].descriptorCount = 1;
  bindings[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

  VkDescriptorSetLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout_info.bindingCount = 5;
  layout_info.pBindings = bindings;
  vkCreateDescriptorSetLayout(device, &layout_info, nullptr, &m_descriptor_layout);

  VkPipelineLayoutCreateInfo pipe_layout{};
  pipe_layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pipe_layout.setLayoutCount = 1;
  pipe_layout.pSetLayouts = &m_descriptor_layout;
  vkCreatePipelineLayout(device, &pipe_layout, nullptr, &m_pipeline_layout);

  VkDescriptorPoolSize pool_sizes[3]{};
  pool_sizes[0] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, k_slots};
  pool_sizes[1] = {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, k_slots * 2u};
  pool_sizes[2] = {VK_DESCRIPTOR_TYPE_SAMPLER, k_slots * 2u};

  VkDescriptorPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool_info.maxSets = k_slots;
  pool_info.poolSizeCount = 3;
  pool_info.pPoolSizes = pool_sizes;
  vkCreateDescriptorPool(device, &pool_info, nullptr, &m_descriptor_pool);

  VkDescriptorSetLayout layouts[k_slots] = {m_descriptor_layout, m_descriptor_layout};
  VkDescriptorSetAllocateInfo alloc{};
  alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  alloc.descriptorPool = m_descriptor_pool;
  alloc.descriptorSetCount = k_slots;
  alloc.pSetLayouts = layouts;
  vkAllocateDescriptorSets(device, &alloc, m_descriptor_set);
}

void DofPass::destroyDescriptorResources() {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  if (m_descriptor_pool != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(device, m_descriptor_pool, nullptr);
    m_descriptor_pool = VK_NULL_HANDLE;
  }
  if (m_pipeline_layout != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(device, m_pipeline_layout, nullptr);
    m_pipeline_layout = VK_NULL_HANDLE;
  }
  if (m_descriptor_layout != VK_NULL_HANDLE) {
    vkDestroyDescriptorSetLayout(device, m_descriptor_layout, nullptr);
    m_descriptor_layout = VK_NULL_HANDLE;
  }
  for (uint32_t i = 0; i < k_slots; ++i) {
    m_descriptor_set[i] = VK_NULL_HANDLE;
    m_desc_valid[i] = false;
    m_desc_depth_view[i] = VK_NULL_HANDLE;
  }
}

void DofPass::createPipeline() {
  VkDevice device = m_context->getDevice();
  eastl::vector<VulkanShader::EntryPointSpec> entries;
  entries.push_back(
      {"vertexMain", VK_SHADER_STAGE_VERTEX_BIT, SLANG_STAGE_VERTEX});
  entries.push_back(
      {"fragmentMain", VK_SHADER_STAGE_FRAGMENT_BIT, SLANG_STAGE_FRAGMENT});

  auto stages = VulkanShader::loadFromSlang(
      device, m_compiler, "engine/shaders/dof.slang", entries);
  if (stages.empty()) {
    LOG_ERROR("[DofPass] Failed to load shader stages for dof.slang");
    return;
  }

  eastl::vector<VkPipelineShaderStageCreateInfo> stage_infos;
  stage_infos.reserve(stages.size());
  for (const VulkanShader::ShaderStage& stage : stages) {
    VkPipelineShaderStageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage = stage.stage_flags;
    info.module = stage.module;
    info.pName = stage.entry_point.c_str();
    stage_infos.push_back(info);
  }

  VkPipelineVertexInputStateCreateInfo vertex_input{};
  vertex_input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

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
  blend_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT |
                                    VK_COLOR_COMPONENT_G_BIT |
                                    VK_COLOR_COMPONENT_B_BIT |
                                    VK_COLOR_COMPONENT_A_BIT;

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
  pipeline_info.layout = m_pipeline_layout;
  pipeline_info.renderPass = m_render_pass;
  pipeline_info.subpass = 0;

  const VkResult result =
      m_context->createGraphicsPipelines(1, &pipeline_info, &m_pipeline);
  for (auto& stage : stages) {
    VulkanShader::destroyShaderModule(device, &stage.module);
  }
  if (result != VK_SUCCESS) {
    LOG_FATAL("[DofPass] createGraphicsPipelines failed: {}",
              static_cast<int>(result));
  }
}

void DofPass::destroyPipeline() {
  if (m_context != nullptr && m_pipeline != VK_NULL_HANDLE) {
    vkDestroyPipeline(m_context->getDevice(), m_pipeline, nullptr);
    m_pipeline = VK_NULL_HANDLE;
  }
}

void DofPass::writeDescriptorsForView(uint32_t slot,
                                      OffscreenRenderTarget* offscreen,
                                      VkImageView snapshot_view) {
  VkDescriptorBufferInfo ubo{};
  ubo.buffer = m_uniform_buffer[slot]->getBuffer();
  ubo.range = sizeof(DofUniformData);

  VkDescriptorImageInfo scene{};
  scene.imageView = snapshot_view;
  scene.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

  VkDescriptorImageInfo scene_sampler{};
  scene_sampler.sampler = m_linear_sampler;

  VkDescriptorImageInfo depth{};
  depth.imageView = offscreen->getDepthImageView();
  depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

  VkDescriptorImageInfo depth_sampler{};
  depth_sampler.sampler = m_depth_sampler;

  VkWriteDescriptorSet writes[5]{};
  for (uint32_t i = 0; i < 5; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = m_descriptor_set[slot];
    writes[i].descriptorCount = 1;
  }
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].pBufferInfo = &ubo;
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[1].pImageInfo = &scene;
  writes[2].dstBinding = 2;
  writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[2].pImageInfo = &scene_sampler;
  writes[3].dstBinding = 3;
  writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[3].pImageInfo = &depth;
  writes[4].dstBinding = 4;
  writes[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[4].pImageInfo = &depth_sampler;
  vkUpdateDescriptorSets(m_context->getDevice(), 5, writes, 0, nullptr);
}

void DofPass::recordApply(VkCommandBuffer cmd, OffscreenRenderTarget* offscreen,
                          VkImageView snapshot_view,
                          const ForwardFrameState& frame_state,
                          uint32_t frame_index, uint64_t snapshot_id) {
  if (offscreen == nullptr || m_pipeline == VK_NULL_HANDLE ||
      snapshot_view == VK_NULL_HANDLE || !frame_state.dof_enabled ||
      frame_state.dof_amount <= 0.001f) {
    return;
  }

  const VkExtent2D extent = offscreen->getExtent();
  if (extent.width == 0 || extent.height == 0) {
    return;
  }
  if (extent.width != m_width || extent.height != m_height) {
    dropFramebuffers();
    m_width = extent.width;
    m_height = extent.height;
  }

  const uint32_t slot = frame_index % k_slots;
  DofUniformData ubo{};
  ubo.inv_projection = glm::inverse(frame_state.projection);
  ubo.screen_params = glm::vec4(
      static_cast<float>(m_width), static_cast<float>(m_height),
      1.0f / static_cast<float>(m_width), 1.0f / static_cast<float>(m_height));
  ubo.dof_params = glm::vec4(
      std::max(frame_state.dof_near_distance, 0.05f),
      std::max(frame_state.dof_transition, 0.25f),
      std::clamp(frame_state.dof_amount, 0.0f, 1.0f),
      frame_state.dof_enabled ? 1.0f : 0.0f);
  ubo.clip_params =
      glm::vec4(frame_state.near_clip, frame_state.far_clip, 0.0f, 0.0f);
  ubo.far_params = glm::vec4(std::max(frame_state.dof_far_distance, 0.05f),
                             std::max(frame_state.dof_far_transition, 0.25f),
                             frame_state.dof_far_enabled ? 1.0f : 0.0f, 0.0f);
  m_uniform_buffer[slot]->upload(&ubo, sizeof(ubo));

  const VkImageView depth_view = offscreen->getDepthImageView();
  if (!m_desc_valid[slot] || m_desc_depth_view[slot] != depth_view ||
      m_desc_snapshot_view[slot] != snapshot_view ||
      m_desc_snapshot_id[slot] != snapshot_id) {
    writeDescriptorsForView(slot, offscreen, snapshot_view);
    m_desc_valid[slot] = true;
    m_desc_depth_view[slot] = depth_view;
    m_desc_snapshot_view[slot] = snapshot_view;
    m_desc_snapshot_id[slot] = snapshot_id;
  }

  VkImageView color_view = offscreen->getImageView();
  if (m_framebuffer[slot] == VK_NULL_HANDLE ||
      m_framebuffer_color_view[slot] != color_view) {
    if (m_framebuffer[slot] != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(m_context->getDevice(), m_framebuffer[slot], nullptr);
      m_framebuffer[slot] = VK_NULL_HANDLE;
    }
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = m_render_pass;
    fb.attachmentCount = 1;
    fb.pAttachments = &color_view;
    fb.width = m_width;
    fb.height = m_height;
    fb.layers = 1;
    vkCreateFramebuffer(m_context->getDevice(), &fb, nullptr,
                        &m_framebuffer[slot]);
    m_framebuffer_color_view[slot] = color_view;
  }

  VkRenderPassBeginInfo begin{};
  begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  begin.renderPass = m_render_pass;
  begin.framebuffer = m_framebuffer[slot];
  begin.renderArea.extent = {m_width, m_height};
  vkCmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          m_pipeline_layout, 0, 1, &m_descriptor_set[slot], 0,
                          nullptr);
  VkViewport viewport{};
  viewport.width = static_cast<float>(m_width);
  viewport.height = static_cast<float>(m_height);
  viewport.maxDepth = 1.0f;
  VkRect2D scissor{{0, 0}, {m_width, m_height}};
  vkCmdSetViewport(cmd, 0, 1, &viewport);
  vkCmdSetScissor(cmd, 0, 1, &scissor);
  vkCmdDraw(cmd, 3, 1, 0, 0);
  vkCmdEndRenderPass(cmd);
  offscreen->setCurrentLayout(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
}

}  // namespace Blunder
