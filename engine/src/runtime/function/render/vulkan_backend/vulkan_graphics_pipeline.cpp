#include "runtime/function/render/vulkan_backend/vulkan_graphics_pipeline.h"

#include <vulkan/vulkan.h>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan_backend/vulkan_command_list.h"
#include "runtime/function/render/vulkan_backend/vulkan_offscreen_target.h"

namespace Blunder::vulkan_backend {

namespace {

VulkanPipelineCreateInfo toVulkanPipelineCreateInfo(
    const rhi::GraphicsPipelineDesc& desc) {
  VulkanPipelineCreateInfo info{};
  info.shader_path = desc.shader_path;
  info.enable_vertex_input = desc.enable_vertex_input;
  info.topology = desc.topology == rhi::PrimitiveTopology::LineList
                      ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST
                      : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  info.cull_mode = desc.cull_mode == rhi::CullMode::None ? VK_CULL_MODE_NONE
                                                         : VK_CULL_MODE_BACK_BIT;
  info.enable_blend = desc.enable_blend;
  info.enable_depth_test = desc.enable_depth_test;
  info.enable_depth_write = desc.enable_depth_write;
  info.enable_depth_bias = desc.enable_depth_bias;
  info.depth_bias_constant_factor = desc.depth_bias_constant_factor;
  info.depth_bias_slope_factor = desc.depth_bias_slope_factor;
  info.enable_skinned_vertex_input = desc.enable_skinned_vertex_input;
  info.expected_descriptor_binding_count = desc.expected_descriptor_binding_count;
  if (info.expected_descriptor_binding_count >
      k_max_expected_descriptor_bindings) {
    info.expected_descriptor_binding_count = k_max_expected_descriptor_bindings;
  }
  for (uint32_t i = 0; i < k_max_expected_descriptor_bindings; ++i) {
    info.expected_descriptor_bindings[i] = desc.expected_descriptor_bindings[i];
    info.expected_descriptor_sets[i] = desc.expected_descriptor_sets[i];
    info.expected_descriptor_kinds[i] = desc.expected_descriptor_kinds[i];
  }
  info.shared_descriptor_set_layout =
      static_cast<uintptr_t>(desc.shared_descriptor_set_layout);
  info.depth_only_subpass = desc.depth_only_subpass;
  info.color_attachment_count = desc.color_attachment_count;
  info.enable_fragment_shading_rate = desc.enable_fragment_shading_rate;
  switch (desc.depth_compare_op) {
    case rhi::CompareOp::Less:
      info.depth_compare_op = VK_COMPARE_OP_LESS;
      break;
    case rhi::CompareOp::Greater:
      info.depth_compare_op = VK_COMPARE_OP_GREATER;
      break;
    case rhi::CompareOp::GreaterOrEqual:
      info.depth_compare_op = VK_COMPARE_OP_GREATER_OR_EQUAL;
      break;
    case rhi::CompareOp::LessOrEqual:
    default:
      info.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
      break;
  }
  return info;
}

}  // namespace

VulkanGraphicsPipeline::VulkanGraphicsPipeline() = default;

VulkanGraphicsPipeline::~VulkanGraphicsPipeline() { shutdown(); }

void VulkanGraphicsPipeline::bind(VulkanContext* context,
                                  SlangCompiler* compiler) {
  m_context = context;
  m_compiler = compiler;
}

void VulkanGraphicsPipeline::initialize(
    rhi::IOffscreenRenderTarget& render_target,
    const rhi::GraphicsPipelineDesc& desc) {
  auto& vk_target = static_cast<VulkanOffscreenTarget&>(render_target);
  ASSERT(m_context && m_compiler && vk_target.nativeTarget());
  initializeWithRenderPass(vk_target.nativeTarget()->getRenderPass(), desc);
}

void VulkanGraphicsPipeline::initializeWithRenderPass(
    VkRenderPass render_pass, const rhi::GraphicsPipelineDesc& desc) {
  ASSERT(m_context && m_compiler);
  ASSERT(render_pass != VK_NULL_HANDLE);

  m_pipeline = eastl::make_shared<VulkanPipeline>();
  m_pipeline->initialize(m_context, m_compiler, render_pass,
                         toVulkanPipelineCreateInfo(desc));

  for (uint32_t i = 0; i < k_max_command_lists; ++i) {
    m_command_lists[i] = eastl::make_unique<VulkanCommandList>();
    m_command_lists[i]->bind(m_context, m_pipeline->getCommandBuffer(i));
  }
}

void VulkanGraphicsPipeline::shutdown() {
  if (m_pipeline) {
    m_pipeline->shutdown();
    m_pipeline.reset();
  }
  for (eastl::unique_ptr<VulkanCommandList>& list : m_command_lists) {
    list.reset();
  }
}

rhi::ICommandList* VulkanGraphicsPipeline::commandList(uint32_t frame_index) {
  return m_command_lists[frame_index % k_max_command_lists].get();
}

const rhi::ICommandList* VulkanGraphicsPipeline::commandList(
    uint32_t frame_index) const {
  return m_command_lists[frame_index % k_max_command_lists].get();
}

}  // namespace Blunder::vulkan_backend
