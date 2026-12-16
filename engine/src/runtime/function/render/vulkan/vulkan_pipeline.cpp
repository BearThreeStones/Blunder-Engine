#include "runtime/function/render/vulkan/vulkan_pipeline.h"

#include <cstddef>

#include "EASTL/sort.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"

namespace Blunder {

namespace {

VkDescriptorType vkDescriptorType(ShaderDescriptorKind kind) {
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

VkShaderStageFlags vkShaderStageFlags(uint32_t stage_mask) {
  VkShaderStageFlags flags = 0;
  if ((stage_mask & k_shader_stage_vertex) != 0) {
    flags |= VK_SHADER_STAGE_VERTEX_BIT;
  }
  if ((stage_mask & k_shader_stage_fragment) != 0) {
    flags |= VK_SHADER_STAGE_FRAGMENT_BIT;
  }
  if ((stage_mask & k_shader_stage_compute) != 0) {
    flags |= VK_SHADER_STAGE_COMPUTE_BIT;
  }
  if ((stage_mask & k_shader_stage_task) != 0) {
    flags |= VK_SHADER_STAGE_TASK_BIT_EXT;
  }
  if ((stage_mask & k_shader_stage_mesh) != 0) {
    flags |= VK_SHADER_STAGE_MESH_BIT_EXT;
  }
  if (flags == 0) {
    flags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  }
  return flags;
}

void destroyPendingStages(VkDevice device,
                          eastl::vector<VulkanShader::ShaderStage>& stages) {
  for (VulkanShader::ShaderStage& stage : stages) {
    VulkanShader::destroyShaderModule(device, &stage.module);
  }
  stages.clear();
}

}  // namespace

void VulkanPipeline::initialize(VulkanContext* context,
                                SlangCompiler* slang_compiler,
                                VkRenderPass render_pass,
                                const VulkanPipelineCreateInfo& create_info) {
  ASSERT(context);
  ASSERT(slang_compiler);
  ASSERT(render_pass != VK_NULL_HANDLE);

  m_context = context;
  m_slang_compiler = slang_compiler;
  m_render_pass = render_pass;
  m_create_info = create_info;

  VulkanShader::GraphicsProgram program =
      VulkanShader::loadGraphicsProgramFromSlang(
          m_context->getDevice(), m_slang_compiler, m_create_info.shader_path);
  if (!shaderResourceBindingsMatch(
          program.layout, m_create_info.expected_descriptor_bindings,
          m_create_info.expected_descriptor_binding_count,
          m_create_info.expected_descriptor_sets,
          m_create_info.expected_descriptor_kinds)) {
    destroyPendingStages(m_context->getDevice(), program.stages);
    LOG_FATAL(
        "[VulkanPipeline] Shader resource layout does not match record-path "
        "bindings for '{}' (extracted {} bindings, expected {})",
        m_create_info.shader_path, program.layout.count,
        m_create_info.expected_descriptor_binding_count);
  }

  try {
    createDescriptorSetLayout(program.layout);
  } catch (...) {
    destroyPendingStages(m_context->getDevice(), program.stages);
    throw;
  }
  createGraphicsPipeline(program.stages);
  createCommandPool();
  createCommandBuffers();
}

void VulkanPipeline::shutdown() {
  if (!m_context) {
    return;
  }

  VkDevice device = m_context->getDevice();

  if (m_command_pool != VK_NULL_HANDLE) {
    vkDestroyCommandPool(device, m_command_pool, nullptr);
    m_command_pool = VK_NULL_HANDLE;
    m_command_buffers.clear();
  }

  if (m_graphics_pipeline != VK_NULL_HANDLE) {
    vkDestroyPipeline(device, m_graphics_pipeline, nullptr);
    m_graphics_pipeline = VK_NULL_HANDLE;
  }

  if (m_pipeline_layout != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(device, m_pipeline_layout, nullptr);
    m_pipeline_layout = VK_NULL_HANDLE;
  }

  if (m_owns_descriptor_set_layout && m_descriptor_set_layout != VK_NULL_HANDLE) {
    vkDestroyDescriptorSetLayout(device, m_descriptor_set_layout, nullptr);
    m_descriptor_set_layout = VK_NULL_HANDLE;
  } else {
    m_descriptor_set_layout = VK_NULL_HANDLE;
  }
  m_uses_bindless_texture_table = false;

  m_render_pass = VK_NULL_HANDLE;
  m_slang_compiler = nullptr;
  m_context = nullptr;
}

void VulkanPipeline::createGraphicsPipeline(
    eastl::vector<VulkanShader::ShaderStage>& shader_stages) {
  ASSERT(m_context);
  ASSERT(m_slang_compiler);
  ASSERT(m_render_pass != VK_NULL_HANDLE);

  VkDevice device = m_context->getDevice();

  eastl::vector<VkPipelineShaderStageCreateInfo> stage_infos;
  for (const VulkanShader::ShaderStage& stage : shader_stages) {
    VkPipelineShaderStageCreateInfo stage_info{};
    stage_info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage_info.stage = stage.stage_flags;
    stage_info.module = stage.module;
    stage_info.pName = stage.entry_point.c_str();
    stage_infos.push_back(stage_info);
  }

  VkPipelineVertexInputStateCreateInfo vertex_input_info{};
  vertex_input_info.sType =
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
  VkVertexInputBindingDescription binding_description{};
  eastl::vector<VkVertexInputAttributeDescription> attribute_descriptions;
  if (m_create_info.enable_vertex_input) {
    if (m_create_info.enable_skinned_vertex_input) {
      binding_description = SkinnedVertex::getBindingDescription();
      const auto skinned_attrs = SkinnedVertex::getAttributeDescriptions();
      attribute_descriptions.assign(skinned_attrs.begin(), skinned_attrs.end());
    } else {
      binding_description = Vertex::getBindingDescription();
      const auto static_attrs = Vertex::getAttributeDescriptions();
      attribute_descriptions.assign(static_attrs.begin(), static_attrs.end());
    }
    vertex_input_info.vertexBindingDescriptionCount = 1;
    vertex_input_info.pVertexBindingDescriptions = &binding_description;
    vertex_input_info.vertexAttributeDescriptionCount =
        static_cast<uint32_t>(attribute_descriptions.size());
    vertex_input_info.pVertexAttributeDescriptions = attribute_descriptions.data();
  }

  VkPipelineInputAssemblyStateCreateInfo input_assembly{};
  input_assembly.sType =
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
  input_assembly.topology = m_create_info.topology;
  input_assembly.primitiveRestartEnable = VK_FALSE;

  VkPipelineViewportStateCreateInfo viewport_state{};
  viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
  viewport_state.viewportCount = 1;
  viewport_state.scissorCount = 1;

  VkPipelineRasterizationStateCreateInfo rasterizer{};
  rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
  rasterizer.depthClampEnable =
      m_create_info.enable_depth_clamp ? VK_TRUE : VK_FALSE;
  rasterizer.rasterizerDiscardEnable = VK_FALSE;
  rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
  rasterizer.lineWidth = 1.0f;
  rasterizer.cullMode = m_create_info.cull_mode;
  rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rasterizer.depthBiasEnable =
      m_create_info.enable_depth_bias ? VK_TRUE : VK_FALSE;
  rasterizer.depthBiasConstantFactor = m_create_info.depth_bias_constant_factor;
  rasterizer.depthBiasSlopeFactor = m_create_info.depth_bias_slope_factor;

  VkPipelineMultisampleStateCreateInfo multisampling{};
  multisampling.sType =
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
  multisampling.sampleShadingEnable = VK_FALSE;
  multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

  VkPipelineColorBlendAttachmentState color_blend_attachment{};
  color_blend_attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
      VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  color_blend_attachment.blendEnable =
      m_create_info.enable_blend ? VK_TRUE : VK_FALSE;
  color_blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
  color_blend_attachment.dstColorBlendFactor =
      VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  color_blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
  color_blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  color_blend_attachment.dstAlphaBlendFactor =
      VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  color_blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;

  VkPipelineColorBlendAttachmentState
      color_blend_attachments[k_max_pipeline_color_attachments];
  uint32_t color_attachment_count = m_create_info.color_attachment_count;
  if (color_attachment_count == 0) {
    color_attachment_count = 1;
  }
  if (color_attachment_count > k_max_pipeline_color_attachments) {
    LOG_FATAL(
        "[VulkanPipeline::createGraphicsPipeline] color_attachment_count {} "
        "exceeds {}",
        color_attachment_count, k_max_pipeline_color_attachments);
  }
  for (uint32_t i = 0; i < color_attachment_count; ++i) {
    color_blend_attachments[i] = color_blend_attachment;
  }

  VkPipelineColorBlendStateCreateInfo color_blending{};
  color_blending.sType =
      VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
  color_blending.logicOpEnable = VK_FALSE;
  if (m_create_info.depth_only_subpass) {
    color_blending.attachmentCount = 0;
    color_blending.pAttachments = nullptr;
  } else {
    color_blending.attachmentCount = color_attachment_count;
    color_blending.pAttachments = color_blend_attachments;
  }

  VkDynamicState dynamic_states[4];
  uint32_t dynamic_state_count = 0;
  dynamic_states[dynamic_state_count++] = VK_DYNAMIC_STATE_VIEWPORT;
  dynamic_states[dynamic_state_count++] = VK_DYNAMIC_STATE_SCISSOR;
  if (m_create_info.enable_depth_bias) {
    dynamic_states[dynamic_state_count++] = VK_DYNAMIC_STATE_DEPTH_BIAS;
  }
  if (m_create_info.enable_fragment_shading_rate) {
    dynamic_states[dynamic_state_count++] =
        VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR;
  }
  VkPipelineDynamicStateCreateInfo dynamic_state{};
  dynamic_state.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
  dynamic_state.dynamicStateCount = dynamic_state_count;
  dynamic_state.pDynamicStates = dynamic_states;

  VkPipelineDepthStencilStateCreateInfo depth_stencil{};
  depth_stencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
  depth_stencil.depthTestEnable =
      m_create_info.enable_depth_test ? VK_TRUE : VK_FALSE;
  depth_stencil.depthWriteEnable =
      m_create_info.enable_depth_write ? VK_TRUE : VK_FALSE;
  depth_stencil.depthCompareOp = m_create_info.depth_compare_op;
  depth_stencil.depthBoundsTestEnable = VK_FALSE;
  depth_stencil.stencilTestEnable = VK_FALSE;

  VkDescriptorSetLayout set_layouts[2];
  set_layouts[0] = m_descriptor_set_layout;
  uint32_t set_layout_count = 1;
  if (m_uses_bindless_texture_table) {
    set_layouts[1] = m_context->bindlessTextureTable().descriptorSetLayout();
    set_layout_count = 2;
  }
  VkPipelineLayoutCreateInfo pipeline_layout_info{};
  pipeline_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pipeline_layout_info.setLayoutCount = set_layout_count;
  pipeline_layout_info.pSetLayouts = set_layouts;
  const VkResult layout_result = vkCreatePipelineLayout(
      device, &pipeline_layout_info, nullptr, &m_pipeline_layout);
  if (layout_result != VK_SUCCESS) {
    for (VulkanShader::ShaderStage& stage : shader_stages) {
      VulkanShader::destroyShaderModule(device, &stage.module);
    }
    LOG_FATAL(
        "[VulkanPipeline::createGraphicsPipeline] vkCreatePipelineLayout "
        "failed: {}",
        static_cast<int>(layout_result));
  }

  VkGraphicsPipelineCreateInfo pipeline_info{};
  pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
  pipeline_info.stageCount = static_cast<uint32_t>(stage_infos.size());
  pipeline_info.pStages = stage_infos.data();
  pipeline_info.pVertexInputState = &vertex_input_info;
  pipeline_info.pInputAssemblyState = &input_assembly;
  pipeline_info.pViewportState = &viewport_state;
  pipeline_info.pRasterizationState = &rasterizer;
  pipeline_info.pMultisampleState = &multisampling;
  pipeline_info.pColorBlendState =
      m_create_info.depth_only_subpass ? nullptr : &color_blending;
  pipeline_info.pDynamicState = &dynamic_state;
  pipeline_info.pDepthStencilState = &depth_stencil;
  pipeline_info.layout = m_pipeline_layout;
  pipeline_info.renderPass = m_render_pass;
  pipeline_info.subpass = 0;

  const VkResult pipeline_result = m_context->createGraphicsPipelines(
      1, &pipeline_info, &m_graphics_pipeline);

  for (VulkanShader::ShaderStage& stage : shader_stages) {
    VulkanShader::destroyShaderModule(device, &stage.module);
  }

  if (pipeline_result != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanPipeline::createGraphicsPipeline] vkCreateGraphicsPipelines "
        "failed: {}",
        static_cast<int>(pipeline_result));
  }
}

void VulkanPipeline::createDescriptorSetLayout(
    const ShaderResourceLayout& layout) {
  ASSERT(m_context);

  m_uses_bindless_texture_table = false;
  for (uint32_t i = 0; i < layout.count; ++i) {
    if (layout.bindings[i].set == 1) {
      m_uses_bindless_texture_table = true;
    } else if (layout.bindings[i].set != 0) {
      LOG_FATAL(
          "[VulkanPipeline::createDescriptorSetLayout] extracted set {} is "
          "not 0 or 1",
          layout.bindings[i].set);
    }
  }

  if (m_create_info.shared_descriptor_set_layout != 0) {
    m_descriptor_set_layout = reinterpret_cast<VkDescriptorSetLayout>(
        m_create_info.shared_descriptor_set_layout);
    m_owns_descriptor_set_layout = false;
    return;
  }

  m_owns_descriptor_set_layout = true;

  if (layout.count > k_max_expected_descriptor_bindings) {
    LOG_FATAL(
        "[VulkanPipeline::createDescriptorSetLayout] extracted {} bindings, "
        "max is {}",
        layout.count, k_max_expected_descriptor_bindings);
  }

  ShaderResourceBinding ordered[k_max_expected_descriptor_bindings];
  const uint32_t ordered_count = layout.count;
  for (uint32_t i = 0; i < ordered_count; ++i) {
    ordered[i] = layout.bindings[i];
  }
  eastl::sort(ordered, ordered + ordered_count,
              [](const ShaderResourceBinding& a,
                 const ShaderResourceBinding& b) {
                if (a.set != b.set) {
                  return a.set < b.set;
                }
                return a.binding < b.binding;
              });

  eastl::vector<VkDescriptorSetLayoutBinding> bindings;
  bindings.reserve(ordered_count);
  for (uint32_t i = 0; i < ordered_count; ++i) {
    const ShaderResourceBinding& resource = ordered[i];
    if (resource.set != 0) {
      continue;
    }
    VkDescriptorSetLayoutBinding layout_binding{};
    layout_binding.binding = resource.binding;
    layout_binding.descriptorType = vkDescriptorType(resource.kind);
    layout_binding.descriptorCount = 1;
    layout_binding.stageFlags = vkShaderStageFlags(resource.stage_mask);
    layout_binding.pImmutableSamplers = nullptr;
    bindings.push_back(layout_binding);
  }

  VkDescriptorSetLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout_info.bindingCount = static_cast<uint32_t>(bindings.size());
  layout_info.pBindings = bindings.data();

  const VkResult result = vkCreateDescriptorSetLayout(
      m_context->getDevice(), &layout_info, nullptr, &m_descriptor_set_layout);
  if (result != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanPipeline::createDescriptorSetLayout] "
        "vkCreateDescriptorSetLayout failed: {}",
        static_cast<int>(result));
  }
}

void VulkanPipeline::createCommandPool() {
  ASSERT(m_context);

  VkCommandPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
  pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pool_info.queueFamilyIndex = m_context->getGraphicsQueueFamily();

  const VkResult result = vkCreateCommandPool(
      m_context->getDevice(), &pool_info, nullptr, &m_command_pool);
  if (result != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanPipeline::createCommandPool] vkCreateCommandPool failed: {}",
        static_cast<int>(result));
  }
}

void VulkanPipeline::createCommandBuffers() {
  ASSERT(m_context);
  ASSERT(m_command_pool != VK_NULL_HANDLE);

  m_command_buffers.resize(VulkanSync::k_max_frames_in_flight);

  VkCommandBufferAllocateInfo alloc_info{};
  alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
  alloc_info.commandPool = m_command_pool;
  alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  alloc_info.commandBufferCount =
      static_cast<uint32_t>(m_command_buffers.size());

  const VkResult result = vkAllocateCommandBuffers(
      m_context->getDevice(), &alloc_info, m_command_buffers.data());
  if (result != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanPipeline::createCommandBuffers] vkAllocateCommandBuffers "
        "failed: {}",
        static_cast<int>(result));
  }
}

}  // namespace Blunder
