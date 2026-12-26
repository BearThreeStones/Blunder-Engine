#include "runtime/function/render/vulkan_backend/vulkan_custom_pass_runtime.h"

#include <algorithm>
#include <cstring>
#include <functional>

#include "runtime/core/base/macro.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"
#include "runtime/function/render/vulkan_backend/vulkan_transient_pool.h"

namespace Blunder::vulkan_backend {
namespace {

void addDiag(std::vector<RenderGraphDiagnostic>& diags,
             RenderGraphDiagCode code, std::string message,
             const std::string& node_id) {
  RenderGraphDiagnostic d{};
  d.code = code;
  d.severity = RenderGraphDiagSeverity::Error;
  d.node_id = node_id;
  d.message = std::move(message);
  diags.push_back(std::move(d));
}

VkDescriptorType toVkDescriptorType(ShaderDescriptorKind kind) {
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
  return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
}

VkShaderStageFlags toVkStageFlags(uint32_t stage_mask, CustomPassKind kind) {
  if (kind == CustomPassKind::Compute) {
    return VK_SHADER_STAGE_COMPUTE_BIT;
  }
  VkShaderStageFlags out = 0;
  if ((stage_mask & k_shader_stage_vertex) != 0u) {
    out |= VK_SHADER_STAGE_VERTEX_BIT;
  }
  if ((stage_mask & k_shader_stage_fragment) != 0u) {
    out |= VK_SHADER_STAGE_FRAGMENT_BIT;
  }
  return out != 0u ? out
                   : (VK_SHADER_STAGE_VERTEX_BIT |
                      VK_SHADER_STAGE_FRAGMENT_BIT);
}

bool bindingCompatible(const ShaderResourceBinding& reflected,
                       const CustomPassBindingSpec& spec) {
  switch (reflected.kind) {
    case ShaderDescriptorKind::SampledImage:
      return spec.shape == FrameGraphResourceShape::Texture &&
             spec.usage == FrameGraphUsage::Sampled;
    case ShaderDescriptorKind::StorageImage:
      return spec.shape == FrameGraphResourceShape::Texture &&
             spec.usage == FrameGraphUsage::Storage;
    case ShaderDescriptorKind::StorageBuffer:
      return spec.shape == FrameGraphResourceShape::Buffer &&
             spec.usage == FrameGraphUsage::Storage;
    case ShaderDescriptorKind::UniformBuffer:
      // Slice 5a custom passes support StructuredBuffer / RWStructuredBuffer
      // and push constants; UniformBuffer is not backed by transient/external
      // UNIFORM_BUFFER_BIT allocations.
      return false;
    case ShaderDescriptorKind::Sampler:
      return true;
  }
  return false;
}

constexpr uint64_t k_transient_fb_idle_evict_frames = 6u;

uint32_t ceilDiv(uint32_t a, uint32_t b) {
  const uint32_t d = b > 0u ? b : 1u;
  return (a + d - 1u) / d;
}

}  // namespace

bool VulkanCustomPassRuntime::FramebufferKey::operator==(
    const FramebufferKey& rhs) const {
  if (render_pass != rhs.render_pass || width != rhs.width ||
      height != rhs.height || view_count != rhs.view_count) {
    return false;
  }
  for (uint32_t i = 0; i < view_count; ++i) {
    if (views[i] != rhs.views[i] || allocation_ids[i] != rhs.allocation_ids[i]) {
      return false;
    }
  }
  return true;
}

size_t VulkanCustomPassRuntime::FramebufferKeyHash::operator()(
    const FramebufferKey& k) const {
  size_t h = std::hash<VkRenderPass>{}(k.render_pass);
  h ^= (static_cast<size_t>(k.width) << 16) ^ k.height;
  h ^= static_cast<size_t>(k.view_count) * 0x9e3779b9u;
  for (uint32_t i = 0; i < k.view_count; ++i) {
    h ^= std::hash<VkImageView>{}(k.views[i]) + 0x9e3779b9u + (h << 6) +
         (h >> 2);
    h ^= std::hash<uint64_t>{}(k.allocation_ids[i]) + 0x9e3779b9u + (h << 6) +
         (h >> 2);
  }
  return h;
}

VulkanCustomPassRuntime::~VulkanCustomPassRuntime() { shutdown(); }

bool VulkanCustomPassRuntime::createSamplers() {
  VkDevice dev = m_context->getDevice();
  auto make_sampler = [&](VkFilter filter, VkSampler& out_sampler) {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = filter;
    info.minFilter = filter;
    info.mipmapMode = filter == VK_FILTER_LINEAR
                          ? VK_SAMPLER_MIPMAP_MODE_LINEAR
                          : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.maxLod = 1.0f;
    return vkCreateSampler(dev, &info, nullptr, &out_sampler) == VK_SUCCESS;
  };
  return make_sampler(VK_FILTER_LINEAR, m_linear_sampler) &&
         make_sampler(VK_FILTER_NEAREST, m_nearest_sampler);
}

VkDescriptorPool VulkanCustomPassRuntime::createDescriptorPoolChunk() {
  VkDevice dev = m_context->getDevice();
  const VkDescriptorPoolSize pool_sizes[] = {
      {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 128},
      {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 128},
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 128},
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 64},
      {VK_DESCRIPTOR_TYPE_SAMPLER, 128},
  };
  VkDescriptorPoolCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  info.maxSets = 64;
  info.poolSizeCount =
      static_cast<uint32_t>(sizeof(pool_sizes) / sizeof(pool_sizes[0]));
  info.pPoolSizes = pool_sizes;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  if (vkCreateDescriptorPool(dev, &info, nullptr, &pool) != VK_SUCCESS) {
    return VK_NULL_HANDLE;
  }
  return pool;
}

bool VulkanCustomPassRuntime::createDescriptorPools(uint32_t frames_in_flight) {
  m_frame_descriptor_pools.assign(frames_in_flight, {});
  for (uint32_t i = 0; i < frames_in_flight; ++i) {
    VkDescriptorPool pool = createDescriptorPoolChunk();
    if (pool == VK_NULL_HANDLE) {
      return false;
    }
    m_frame_descriptor_pools[i].push_back(pool);
  }
  return true;
}

VkDescriptorSet VulkanCustomPassRuntime::allocateDescriptorSet(
    uint32_t slot, VkDescriptorSetLayout layout) {
  VkDevice dev = m_context->getDevice();
  auto& chunks = m_frame_descriptor_pools[slot];
  for (size_t i = chunks.size(); i-- > 0;) {
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = chunks[i];
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &layout;
    VkDescriptorSet ds = VK_NULL_HANDLE;
    const VkResult res = vkAllocateDescriptorSets(dev, &ai, &ds);
    if (res == VK_SUCCESS) {
      return ds;
    }
    if (res != VK_ERROR_OUT_OF_POOL_MEMORY &&
        res != VK_ERROR_FRAGMENTED_POOL) {
      LOG_ERROR("[VulkanCustomPassRuntime] vkAllocateDescriptorSets failed: {}",
                static_cast<int>(res));
      return VK_NULL_HANDLE;
    }
  }
  VkDescriptorPool new_pool = createDescriptorPoolChunk();
  if (new_pool == VK_NULL_HANDLE) {
    LOG_ERROR("[VulkanCustomPassRuntime] failed to grow descriptor pool");
    return VK_NULL_HANDLE;
  }
  chunks.push_back(new_pool);
  VkDescriptorSetAllocateInfo ai{};
  ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  ai.descriptorPool = new_pool;
  ai.descriptorSetCount = 1;
  ai.pSetLayouts = &layout;
  VkDescriptorSet ds = VK_NULL_HANDLE;
  const VkResult res = vkAllocateDescriptorSets(dev, &ai, &ds);
  if (res != VK_SUCCESS) {
    LOG_ERROR(
        "[VulkanCustomPassRuntime] vkAllocateDescriptorSets retry failed: {}",
        static_cast<int>(res));
    return VK_NULL_HANDLE;
  }
  return ds;
}

bool VulkanCustomPassRuntime::initialize(VulkanContext* context,
                                         SlangCompiler* slang_compiler,
                                         uint32_t frames_in_flight) {
  shutdown();
  if (!context || !slang_compiler || frames_in_flight == 0u) {
    return false;
  }
  m_context = context;
  m_slang = slang_compiler;
  m_frames_in_flight = frames_in_flight;
  if (!createSamplers() || !createDescriptorPools(frames_in_flight)) {
    shutdown();
    return false;
  }
  return true;
}

void VulkanCustomPassRuntime::destroyBundle(PipelineBundle& b) {
  if (!m_context || m_context->getDevice() == VK_NULL_HANDLE) {
    return;
  }
  VkDevice dev = m_context->getDevice();
  if (b.pipeline != VK_NULL_HANDLE) {
    vkDestroyPipeline(dev, b.pipeline, nullptr);
    b.pipeline = VK_NULL_HANDLE;
  }
  if (b.render_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(dev, b.render_pass, nullptr);
    b.render_pass = VK_NULL_HANDLE;
  }
  if (b.pipeline_layout != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(dev, b.pipeline_layout, nullptr);
    b.pipeline_layout = VK_NULL_HANDLE;
  }
  if (b.desc_set_layout != VK_NULL_HANDLE) {
    vkDestroyDescriptorSetLayout(dev, b.desc_set_layout, nullptr);
    b.desc_set_layout = VK_NULL_HANDLE;
  }
}

void VulkanCustomPassRuntime::retireFramebuffersForRenderPass(VkRenderPass rp) {
  if (rp == VK_NULL_HANDLE) return;
  for (auto it = m_framebuffer_cache.begin();
       it != m_framebuffer_cache.end();) {
    if (it->first.render_pass == rp) {
      m_retired_framebuffers.push_back(RetiredFramebuffer{
          it->second.framebuffer, m_last_submitted_gfx, m_last_submitted_comp});
      it = m_framebuffer_cache.erase(it);
    } else {
      ++it;
    }
  }
}

void VulkanCustomPassRuntime::retireIdleTransientFramebuffers() {
  for (auto it = m_framebuffer_cache.begin();
       it != m_framebuffer_cache.end();) {
    if (it->second.has_transient_attachment &&
        m_frame_counter > it->second.last_used_frame &&
        (m_frame_counter - it->second.last_used_frame) >=
            k_transient_fb_idle_evict_frames) {
      m_retired_framebuffers.push_back(RetiredFramebuffer{
          it->second.framebuffer, m_last_submitted_gfx, m_last_submitted_comp});
      it = m_framebuffer_cache.erase(it);
    } else {
      ++it;
    }
  }
}

void VulkanCustomPassRuntime::shutdown() {
  if (m_context && m_context->getDevice() != VK_NULL_HANDLE) {
    VkDevice dev = m_context->getDevice();
    vkDeviceWaitIdle(dev);

    // Framebuffers reference render passes, so destroy them before bundles.
    for (auto& [k, entry] : m_framebuffer_cache) {
      if (entry.framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(dev, entry.framebuffer, nullptr);
      }
    }
    for (auto& rfb : m_retired_framebuffers) {
      if (rfb.framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(dev, rfb.framebuffer, nullptr);
      }
    }

    for (auto& [id, b] : m_active_bundles) destroyBundle(b);
    for (auto& [gen, vec] : m_staged_bundles) {
      for (auto& b : vec) destroyBundle(b);
    }
    for (auto& rb : m_retired_bundles) destroyBundle(rb.bundle);

    for (auto& chunks : m_frame_descriptor_pools) {
      for (VkDescriptorPool pool : chunks) {
        if (pool != VK_NULL_HANDLE) {
          vkDestroyDescriptorPool(dev, pool, nullptr);
        }
      }
    }
    if (m_linear_sampler != VK_NULL_HANDLE) {
      vkDestroySampler(dev, m_linear_sampler, nullptr);
    }
    if (m_nearest_sampler != VK_NULL_HANDLE) {
      vkDestroySampler(dev, m_nearest_sampler, nullptr);
    }
  }

  m_active_bundles.clear();
  m_active_by_node_id.clear();
  m_staged_bundles.clear();
  m_retired_bundles.clear();
  m_framebuffer_cache.clear();
  m_retired_framebuffers.clear();
  m_frame_descriptor_pools.clear();
  m_linear_sampler = VK_NULL_HANDLE;
  m_nearest_sampler = VK_NULL_HANDLE;
  m_context = nullptr;
  m_slang = nullptr;
  m_frames_in_flight = 0;
  m_frame_counter = 0;
  m_last_submitted_gfx = 0;
  m_last_submitted_comp = 0;
  m_last_completed_gfx = 0;
  m_last_completed_comp = 0;
}

void VulkanCustomPassRuntime::beginFrame(uint32_t frame_slot,
                                         uint64_t completed_gfx_timeline,
                                         uint64_t completed_comp_timeline) {
  if (!m_context || frame_slot >= m_frame_descriptor_pools.size()) {
    return;
  }
  ++m_frame_counter;
  for (VkDescriptorPool pool : m_frame_descriptor_pools[frame_slot]) {
    if (pool != VK_NULL_HANDLE) {
      vkResetDescriptorPool(m_context->getDevice(), pool, 0);
    }
  }
  retireIdleTransientFramebuffers();
  collectGarbage(completed_gfx_timeline, completed_comp_timeline);
}

void VulkanCustomPassRuntime::notifySubmitted(
    uint64_t submitted_gfx_timeline, uint64_t submitted_comp_timeline) {
  if (submitted_gfx_timeline > m_last_submitted_gfx) {
    m_last_submitted_gfx = submitted_gfx_timeline;
  }
  if (submitted_comp_timeline > m_last_submitted_comp) {
    m_last_submitted_comp = submitted_comp_timeline;
  }
}

void VulkanCustomPassRuntime::onResize(bool wait_idle_done) {
  if (!m_context || m_context->getDevice() == VK_NULL_HANDLE) {
    return;
  }
  VkDevice dev = m_context->getDevice();
  if (wait_idle_done) {
    for (auto& [k, entry] : m_framebuffer_cache) {
      if (entry.framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(dev, entry.framebuffer, nullptr);
      }
    }
    m_framebuffer_cache.clear();
    for (auto& rfb : m_retired_framebuffers) {
      if (rfb.framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(dev, rfb.framebuffer, nullptr);
      }
    }
    m_retired_framebuffers.clear();
    return;
  }
  for (auto& [k, entry] : m_framebuffer_cache) {
    m_retired_framebuffers.push_back(RetiredFramebuffer{
        entry.framebuffer, m_last_submitted_gfx, m_last_submitted_comp});
  }
  m_framebuffer_cache.clear();
}

void VulkanCustomPassRuntime::collectGarbage(
    uint64_t completed_gfx_timeline, uint64_t completed_comp_timeline) {
  if (completed_gfx_timeline > m_last_completed_gfx) {
    m_last_completed_gfx = completed_gfx_timeline;
  }
  if (completed_comp_timeline > m_last_completed_comp) {
    m_last_completed_comp = completed_comp_timeline;
  }
  if (!m_context || m_context->getDevice() == VK_NULL_HANDLE) {
    return;
  }
  VkDevice dev = m_context->getDevice();

  // Framebuffers first (they reference render passes).
  for (auto it = m_retired_framebuffers.begin();
       it != m_retired_framebuffers.end();) {
    if (m_last_completed_gfx >= it->retire_gfx_timeline &&
        m_last_completed_comp >= it->retire_comp_timeline) {
      if (it->framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(dev, it->framebuffer, nullptr);
      }
      it = m_retired_framebuffers.erase(it);
    } else {
      ++it;
    }
  }

  for (auto it = m_retired_bundles.begin(); it != m_retired_bundles.end();) {
    if (m_last_completed_gfx >= it->retire_gfx_timeline &&
        m_last_completed_comp >= it->retire_comp_timeline) {
      destroyBundle(it->bundle);
      it = m_retired_bundles.erase(it);
    } else {
      ++it;
    }
  }
}

bool VulkanCustomPassRuntime::prepareCustomPass(
    const CustomPassCompileDesc& desc, uint64_t& out_runtime_handle,
    std::vector<RenderGraphDiagnostic>& out_diagnostics) {
  out_runtime_handle = 0;
  if (!m_context || !m_slang) {
    addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
            "VulkanCustomPassRuntime is not initialized", desc.node_id);
    return false;
  }

  VkDevice dev = m_context->getDevice();
  PipelineBundle bundle{};
  bundle.handle = m_next_handle++;
  bundle.node_id = desc.node_id;
  bundle.kind = desc.pass_kind;
  bundle.load_op = desc.load_op;
  bundle.sampler_filter = desc.sampler_filter;
  bundle.push_constant_size =
      static_cast<uint32_t>(desc.push_constant_bytes.size());
  bundle.push_constant_stages =
      desc.pass_kind == CustomPassKind::Compute
          ? VK_SHADER_STAGE_COMPUTE_BIT
          : (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);

  ShaderResourceLayout reflected_layout{};
  eastl::string slang_err;
  VkShaderModule vs_mod = VK_NULL_HANDLE;
  VkShaderModule fs_mod = VK_NULL_HANDLE;
  VkShaderModule cs_mod = VK_NULL_HANDLE;
  std::string vs_entry = desc.vertex_entry;
  std::string fs_entry = desc.fragment_entry;
  std::string cs_entry = desc.entry_point;

  auto cleanup_modules = [&]() {
    if (vs_mod != VK_NULL_HANDLE) vkDestroyShaderModule(dev, vs_mod, nullptr);
    if (fs_mod != VK_NULL_HANDLE) vkDestroyShaderModule(dev, fs_mod, nullptr);
    if (cs_mod != VK_NULL_HANDLE) vkDestroyShaderModule(dev, cs_mod, nullptr);
  };

  auto create_module = [&](const eastl::vector<uint8_t>& spirv,
                           VkShaderModule& out_mod) -> bool {
    if (spirv.empty() || (spirv.size() % 4u) != 0u) return false;
    std::vector<uint32_t> aligned_words(spirv.size() / 4u);
    std::memcpy(aligned_words.data(), spirv.data(), spirv.size());
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = spirv.size();
    info.pCode = aligned_words.data();
    return vkCreateShaderModule(dev, &info, nullptr, &out_mod) == VK_SUCCESS;
  };

  if (desc.pass_kind == CustomPassKind::Compute) {
    SlangCompiler::ComputeProgramResult prog{};
    if (!m_slang->tryCompileComputeProgram(desc.shader_path.c_str(),
                                           desc.entry_point.c_str(), prog,
                                           &slang_err)) {
      addDiag(out_diagnostics, RenderGraphDiagCode::ShaderCompileError,
              std::string(slang_err.c_str(), slang_err.size()), desc.node_id);
      return false;
    }
    reflected_layout = prog.layout;
    if (!create_module(prog.compute.spirv_code, cs_mod)) {
      addDiag(out_diagnostics, RenderGraphDiagCode::ShaderCompileError,
              "Failed to create compute VkShaderModule", desc.node_id);
      return false;
    }
  } else {
    SlangCompiler::GraphicsProgramResult prog{};
    if (!m_slang->tryCompileGraphicsProgram(
            desc.shader_path.c_str(), desc.vertex_entry.c_str(),
            desc.fragment_entry.c_str(), prog, &slang_err)) {
      addDiag(out_diagnostics, RenderGraphDiagCode::ShaderCompileError,
              std::string(slang_err.c_str(), slang_err.size()), desc.node_id);
      return false;
    }
    reflected_layout = prog.layout;
    if (!create_module(prog.vertex.spirv_code, vs_mod) ||
        !create_module(prog.fragment.spirv_code, fs_mod)) {
      cleanup_modules();
      addDiag(out_diagnostics, RenderGraphDiagCode::ShaderCompileError,
              "Failed to create graphics VkShaderModule", desc.node_id);
      return false;
    }
  }

  // Validate reflected push constant block size against declared push constants.
  if (reflected_layout.push_constant_size > bundle.push_constant_size) {
    cleanup_modules();
    addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
            "Shader expects " +
                std::to_string(reflected_layout.push_constant_size) +
                " push-constant bytes, but node declares only " +
                std::to_string(bundle.push_constant_size),
            desc.node_id);
    return false;
  }

  // Validate reflected bindings against declared ports (set 0 only).
  std::vector<VkDescriptorSetLayoutBinding> dsl_bindings;
  dsl_bindings.reserve(reflected_layout.count);
  for (uint32_t i = 0; i < reflected_layout.count; ++i) {
    const ShaderResourceBinding& rb = reflected_layout.bindings[i];
    if (rb.set != 0u) {
      cleanup_modules();
      addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
              "Custom pass shader uses unsupported descriptor set " +
                  std::to_string(rb.set) + " (only set 0 is supported)",
              desc.node_id);
      return false;
    }
    if (rb.kind != ShaderDescriptorKind::Sampler) {
      bool matched = false;
      for (const auto& spec : desc.bindings) {
        if (spec.usage == FrameGraphUsage::ColorAttachment) continue;
        if (spec.set == rb.set && spec.binding == rb.binding) {
          if (!bindingCompatible(rb, spec)) {
            cleanup_modules();
            addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
                    "Port '" + spec.port_name + "' at binding " +
                        std::to_string(rb.binding) +
                        " is incompatible with shader descriptor kind",
                    desc.node_id);
            return false;
          }
          matched = true;
          break;
        }
      }
      if (!matched) {
        cleanup_modules();
        addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
                "Shader expects descriptor binding " +
                    std::to_string(rb.binding) +
                    " in set 0 with no matching declared port",
                desc.node_id);
        return false;
      }
    }

    VkDescriptorSetLayoutBinding lb{};
    lb.binding = rb.binding;
    lb.descriptorType = toVkDescriptorType(rb.kind);
    lb.descriptorCount = 1;
    lb.stageFlags = toVkStageFlags(rb.stage_mask, desc.pass_kind);
    dsl_bindings.push_back(lb);
    bundle.reflected_bindings.push_back(
        ReflectedBindingInfo{rb.set, rb.binding, rb.kind});
  }

  VkDescriptorSetLayoutCreateInfo dsl_info{};
  dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  dsl_info.bindingCount = static_cast<uint32_t>(dsl_bindings.size());
  dsl_info.pBindings = dsl_bindings.empty() ? nullptr : dsl_bindings.data();
  if (vkCreateDescriptorSetLayout(dev, &dsl_info, nullptr,
                                  &bundle.desc_set_layout) != VK_SUCCESS) {
    cleanup_modules();
    addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
            "vkCreateDescriptorSetLayout failed", desc.node_id);
    return false;
  }

  VkPushConstantRange pc_range{};
  pc_range.stageFlags = bundle.push_constant_stages;
  pc_range.offset = 0;
  pc_range.size = bundle.push_constant_size;

  VkPipelineLayoutCreateInfo pl_info{};
  pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pl_info.setLayoutCount = 1;
  pl_info.pSetLayouts = &bundle.desc_set_layout;
  if (bundle.push_constant_size > 0u) {
    pl_info.pushConstantRangeCount = 1;
    pl_info.pPushConstantRanges = &pc_range;
  }
  if (vkCreatePipelineLayout(dev, &pl_info, nullptr, &bundle.pipeline_layout) !=
      VK_SUCCESS) {
    cleanup_modules();
    destroyBundle(bundle);
    addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
            "vkCreatePipelineLayout failed", desc.node_id);
    return false;
  }

  if (desc.pass_kind == CustomPassKind::Compute) {
    VkPipelineShaderStageCreateInfo stage{};
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stage.module = cs_mod;
    stage.pName = cs_entry.c_str();

    VkComputePipelineCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    ci.stage = stage;
    ci.layout = bundle.pipeline_layout;
    const VkResult res =
        m_context->createComputePipelines(1, &ci, &bundle.pipeline);
    cleanup_modules();
    if (res != VK_SUCCESS || bundle.pipeline == VK_NULL_HANDLE) {
      destroyBundle(bundle);
      addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
              "createComputePipelines failed: " +
                  std::to_string(static_cast<int>(res)),
              desc.node_id);
      return false;
    }
  } else {
    // Collect ColorAttachment outputs ordered by binding index.
    std::vector<CustomPassBindingSpec> color_outputs;
    for (const auto& b : desc.bindings) {
      if (b.direction == RenderGraphPortDirection::Output &&
          b.usage == FrameGraphUsage::ColorAttachment) {
        color_outputs.push_back(b);
      }
    }
    std::sort(color_outputs.begin(), color_outputs.end(),
              [](const auto& a, const auto& b) {
                return a.binding < b.binding;
              });
    if (color_outputs.empty() || color_outputs.size() > 4u) {
      cleanup_modules();
      destroyBundle(bundle);
      addDiag(out_diagnostics, RenderGraphDiagCode::InvalidCustomPassConfig,
              "CustomFullscreenPass requires 1..4 ColorAttachment outputs",
              desc.node_id);
      return false;
    }
    bundle.color_target_count = static_cast<uint32_t>(color_outputs.size());

    std::vector<VkAttachmentDescription> attachments;
    std::vector<VkAttachmentReference> color_refs;
    std::vector<VkPipelineColorBlendAttachmentState> blend_states;
    attachments.reserve(color_outputs.size());
    color_refs.reserve(color_outputs.size());
    blend_states.reserve(color_outputs.size());

    for (uint32_t i = 0; i < color_outputs.size(); ++i) {
      VkFormat fmt = toVkFormat(color_outputs[i].format);
      if (fmt == VK_FORMAT_UNDEFINED) {
        cleanup_modules();
        destroyBundle(bundle);
        addDiag(out_diagnostics, RenderGraphDiagCode::ResourceFormatMismatch,
                "ColorAttachment '" + color_outputs[i].port_name +
                    "' has undefined format",
                desc.node_id);
        return false;
      }
      VkAttachmentDescription ad{};
      ad.format = fmt;
      ad.samples = VK_SAMPLE_COUNT_1_BIT;
      ad.loadOp = desc.load_op == CustomLoadOp::Load
                      ? VK_ATTACHMENT_LOAD_OP_LOAD
                      : VK_ATTACHMENT_LOAD_OP_CLEAR;
      ad.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      ad.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
      ad.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
      ad.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      ad.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      attachments.push_back(ad);

      VkAttachmentReference ref{};
      ref.attachment = i;
      ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
      color_refs.push_back(ref);

      VkPipelineColorBlendAttachmentState bs{};
      bs.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
      if (desc.blend_enable) {
        bs.blendEnable = VK_TRUE;
        bs.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        bs.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        bs.colorBlendOp = VK_BLEND_OP_ADD;
        bs.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        bs.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        bs.alphaBlendOp = VK_BLEND_OP_ADD;
      }
      blend_states.push_back(bs);
    }

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = static_cast<uint32_t>(color_refs.size());
    subpass.pColorAttachments = color_refs.data();

    VkRenderPassCreateInfo rp_info{};
    rp_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp_info.attachmentCount = static_cast<uint32_t>(attachments.size());
    rp_info.pAttachments = attachments.data();
    rp_info.subpassCount = 1;
    rp_info.pSubpasses = &subpass;
    if (vkCreateRenderPass(dev, &rp_info, nullptr, &bundle.render_pass) !=
        VK_SUCCESS) {
      cleanup_modules();
      destroyBundle(bundle);
      addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
              "vkCreateRenderPass failed", desc.node_id);
      return false;
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs_mod;
    stages[0].pName = vs_entry.c_str();
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs_mod;
    stages[1].pName = fs_entry.c_str();

    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{};
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = static_cast<uint32_t>(blend_states.size());
    cb.pAttachments = blend_states.data();
    const VkDynamicState dyn_states[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                         VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyn_states;

    VkGraphicsPipelineCreateInfo gpi{};
    gpi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpi.stageCount = 2;
    gpi.pStages = stages;
    gpi.pVertexInputState = &vi;
    gpi.pInputAssemblyState = &ia;
    gpi.pViewportState = &vp;
    gpi.pRasterizationState = &rs;
    gpi.pMultisampleState = &ms;
    gpi.pDepthStencilState = &ds;
    gpi.pColorBlendState = &cb;
    gpi.pDynamicState = &dyn;
    gpi.layout = bundle.pipeline_layout;
    gpi.renderPass = bundle.render_pass;
    gpi.subpass = 0;

    const VkResult res =
        m_context->createGraphicsPipelines(1, &gpi, &bundle.pipeline);
    cleanup_modules();
    if (res != VK_SUCCESS || bundle.pipeline == VK_NULL_HANDLE) {
      destroyBundle(bundle);
      addDiag(out_diagnostics, RenderGraphDiagCode::PipelineBindError,
              "createGraphicsPipelines failed: " +
                  std::to_string(static_cast<int>(res)),
              desc.node_id);
      return false;
    }
  }

  out_runtime_handle = bundle.handle;
  m_staged_bundles[desc.staging_generation].push_back(std::move(bundle));
  return true;
}

bool VulkanCustomPassRuntime::lookupActivePass(
    std::string_view node_id, uint64_t& out_runtime_handle) const {
  auto it = m_active_by_node_id.find(std::string(node_id));
  if (it == m_active_by_node_id.end()) {
    return false;
  }
  out_runtime_handle = it->second;
  return true;
}

void VulkanCustomPassRuntime::commitPreparedPasses(uint64_t staging_generation) {
  // Move previous active bundles to timeline-gated retirement.
  for (auto& [handle, bundle] : m_active_bundles) {
    retireFramebuffersForRenderPass(bundle.render_pass);
    m_retired_bundles.push_back(RetiredBundle{
        std::move(bundle), m_last_submitted_gfx, m_last_submitted_comp});
  }
  m_active_bundles.clear();
  m_active_by_node_id.clear();

  auto sit = m_staged_bundles.find(staging_generation);
  if (sit != m_staged_bundles.end()) {
    for (auto& bundle : sit->second) {
      const uint64_t h = bundle.handle;
      m_active_by_node_id[bundle.node_id] = h;
      m_active_bundles.emplace(h, std::move(bundle));
    }
    m_staged_bundles.erase(sit);
  }
}

void VulkanCustomPassRuntime::discardPreparedPasses(
    uint64_t staging_generation) {
  auto sit = m_staged_bundles.find(staging_generation);
  if (sit == m_staged_bundles.end()) {
    return;
  }
  for (auto& b : sit->second) {
    destroyBundle(b);
  }
  m_staged_bundles.erase(sit);
}

VkFramebuffer VulkanCustomPassRuntime::getOrCreateFramebuffer(
    const PipelineBundle& bundle, const VkImageView* views,
    const uint64_t* allocation_ids, uint32_t view_count, uint32_t width,
    uint32_t height) {
  FramebufferKey key{};
  key.render_pass = bundle.render_pass;
  key.width = width;
  key.height = height;
  key.view_count = view_count;
  bool has_transient = false;
  for (uint32_t i = 0; i < view_count; ++i) {
    key.views[i] = views[i];
    key.allocation_ids[i] = allocation_ids ? allocation_ids[i] : 0u;
    if (key.allocation_ids[i] != 0u) {
      has_transient = true;
    }
  }

  auto it = m_framebuffer_cache.find(key);
  if (it != m_framebuffer_cache.end()) {
    it->second.last_used_frame = m_frame_counter;
    return it->second.framebuffer;
  }

  // Evict any stale cached entry whose VkImageView handle was reused with a
  // different monotonic allocation_id (the old view has been destroyed).
  for (auto cit = m_framebuffer_cache.begin();
       cit != m_framebuffer_cache.end();) {
    bool view_reused = false;
    for (uint32_t i = 0; i < view_count && !view_reused; ++i) {
      if (views[i] == VK_NULL_HANDLE) continue;
      for (uint32_t j = 0; j < cit->first.view_count; ++j) {
        if (cit->first.views[j] == views[i] &&
            cit->first.allocation_ids[j] != key.allocation_ids[i]) {
          view_reused = true;
          break;
        }
      }
    }
    if (view_reused) {
      m_retired_framebuffers.push_back(RetiredFramebuffer{
          cit->second.framebuffer, m_last_submitted_gfx,
          m_last_submitted_comp});
      cit = m_framebuffer_cache.erase(cit);
    } else {
      ++cit;
    }
  }

  VkFramebufferCreateInfo fbi{};
  fbi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
  fbi.renderPass = bundle.render_pass;
  fbi.attachmentCount = view_count;
  fbi.pAttachments = views;
  fbi.width = width;
  fbi.height = height;
  fbi.layers = 1;

  VkFramebuffer fb = VK_NULL_HANDLE;
  if (vkCreateFramebuffer(m_context->getDevice(), &fbi, nullptr, &fb) !=
      VK_SUCCESS) {
    return VK_NULL_HANDLE;
  }
  m_framebuffer_cache.emplace(
      key, CachedFramebuffer{fb, m_frame_counter, has_transient});
  return fb;
}

void VulkanCustomPassRuntime::recordCustomPass(
    uint64_t runtime_handle, const CustomPassRecordContext& ctx,
    IFrameGraphRecorder& recorder) {
  if (!m_context || !ctx.graph) return;
  auto bit = m_active_bundles.find(runtime_handle);
  if (bit == m_active_bundles.end()) {
    LOG_WARN("[VulkanCustomPassRuntime] unknown runtime handle {}",
             runtime_handle);
    return;
  }
  const PipelineBundle& bundle = bit->second;
  auto* vk_rec = dynamic_cast<VulkanFrameGraphRecorder*>(&recorder);
  if (!vk_rec) return;
  VkCommandBuffer cmd = vk_rec->activeCommandBuffer();
  if (cmd == VK_NULL_HANDLE) return;

  const uint32_t slot =
      ctx.frame_slot % std::max(1u, m_frames_in_flight);
  VkDevice dev = m_context->getDevice();

  // Allocate & write descriptor set from the growable per-FIF pool chain.
  VkDescriptorSet desc_set = VK_NULL_HANDLE;
  if (!bundle.reflected_bindings.empty()) {
    desc_set = allocateDescriptorSet(slot, bundle.desc_set_layout);
    if (desc_set == VK_NULL_HANDLE) {
      return;
    }

    std::vector<VkDescriptorImageInfo> img_infos;
    std::vector<VkDescriptorBufferInfo> buf_infos;
    std::vector<VkWriteDescriptorSet> writes;
    img_infos.reserve(bundle.reflected_bindings.size());
    buf_infos.reserve(bundle.reflected_bindings.size());
    writes.reserve(bundle.reflected_bindings.size());

    for (const auto& rb : bundle.reflected_bindings) {
      VkWriteDescriptorSet w{};
      w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet = desc_set;
      w.dstBinding = rb.binding;
      w.descriptorCount = 1;
      w.descriptorType = toVkDescriptorType(rb.kind);

      if (rb.kind == ShaderDescriptorKind::Sampler) {
        VkDescriptorImageInfo ii{};
        ii.sampler = bundle.sampler_filter == CustomSamplerFilter::Nearest
                         ? m_nearest_sampler
                         : m_linear_sampler;
        img_infos.push_back(ii);
        w.pImageInfo = &img_infos.back();
        writes.push_back(w);
        continue;
      }

      const CustomPassBindingSpec* matched = nullptr;
      for (const auto& b : ctx.resolved_bindings) {
        if (b.usage == FrameGraphUsage::ColorAttachment) continue;
        if (b.set == rb.set && b.binding == rb.binding) {
          matched = &b;
          break;
        }
      }
      if (!matched) {
        LOG_ERROR(
            "[VulkanCustomPassRuntime] unmatched reflected binding {} on node "
            "'{}'; aborting pass draw/dispatch",
            rb.binding, bundle.node_id.c_str());
        return;
      }

      if (rb.kind == ShaderDescriptorKind::SampledImage ||
          rb.kind == ShaderDescriptorKind::StorageImage) {
        const auto* vk_tex = dynamic_cast<const IVulkanGpuTexture*>(
            ctx.graph->resolvedTexture(matched->handle));
        if (!vk_tex) {
          LOG_ERROR("[VulkanCustomPassRuntime] missing texture for binding {}",
                    rb.binding);
          return;
        }
        VkDescriptorImageInfo ii{};
        ii.imageView = vk_tex->vkImageView();
        if (rb.kind == ShaderDescriptorKind::StorageImage) {
          ii.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        } else if (isDepthFormat(matched->format)) {
          ii.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        } else {
          ii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        img_infos.push_back(ii);
        w.pImageInfo = &img_infos.back();
        writes.push_back(w);
      } else {
        const auto* vk_buf = dynamic_cast<const IVulkanGpuBuffer*>(
            ctx.graph->resolvedBuffer(matched->handle));
        if (!vk_buf) {
          LOG_ERROR("[VulkanCustomPassRuntime] missing buffer for binding {}",
                    rb.binding);
          return;
        }
        VkDescriptorBufferInfo bi{};
        bi.buffer = vk_buf->vkBuffer();
        bi.offset = 0;
        bi.range = VK_WHOLE_SIZE;
        buf_infos.push_back(bi);
        w.pBufferInfo = &buf_infos.back();
        writes.push_back(w);
      }
    }

    if (!writes.empty()) {
      vkUpdateDescriptorSets(dev, static_cast<uint32_t>(writes.size()),
                             writes.data(), 0, nullptr);
    }
  }

  const VkPipelineBindPoint bp = bundle.kind == CustomPassKind::Compute
                                     ? VK_PIPELINE_BIND_POINT_COMPUTE
                                     : VK_PIPELINE_BIND_POINT_GRAPHICS;

  if (bundle.kind == CustomPassKind::Compute) {
    vkCmdBindPipeline(cmd, bp, bundle.pipeline);
    if (desc_set != VK_NULL_HANDLE) {
      vkCmdBindDescriptorSets(cmd, bp, bundle.pipeline_layout, 0, 1, &desc_set,
                              0, nullptr);
    }
    if (bundle.push_constant_size > 0u) {
      if (ctx.push_constant_bytes.size() < bundle.push_constant_size) {
        LOG_ERROR(
            "[VulkanCustomPassRuntime] push constant buffer too small on node "
            "'{}' (have {}, need {})",
            bundle.node_id.c_str(), ctx.push_constant_bytes.size(),
            bundle.push_constant_size);
        return;
      }
      vkCmdPushConstants(cmd, bundle.pipeline_layout,
                         bundle.push_constant_stages, 0,
                         bundle.push_constant_size,
                         ctx.push_constant_bytes.data());
    }

    uint32_t gx = std::max(1u, ctx.dispatch_xyz[0]);
    uint32_t gy = std::max(1u, ctx.dispatch_xyz[1]);
    uint32_t gz = std::max(1u, ctx.dispatch_xyz[2]);
    if (ctx.dispatch_mode == CustomDispatchMode::ViewportScaled) {
      gx = ceilDiv(std::max(1u, ctx.viewport_width), ctx.group_size_xyz[0]);
      gy = ceilDiv(std::max(1u, ctx.viewport_height), ctx.group_size_xyz[1]);
      gz = std::max(1u, ctx.dispatch_xyz[2]);
    } else if (ctx.dispatch_mode == CustomDispatchMode::OutputScaled) {
      uint32_t ow = ctx.viewport_width;
      uint32_t oh = ctx.viewport_height;
      uint32_t od = 1u;
      for (const auto& b : ctx.resolved_bindings) {
        if (b.direction == RenderGraphPortDirection::Output &&
            b.shape == FrameGraphResourceShape::Texture) {
          const FrameGraphResourceDesc rd = ctx.graph->resourceDesc(b.handle);
          ow = std::max(1u, rd.width);
          oh = std::max(1u, rd.height);
          od = std::max(1u, rd.depth);
          break;
        }
      }
      gx = ceilDiv(ow, ctx.group_size_xyz[0]);
      gy = ceilDiv(oh, ctx.group_size_xyz[1]);
      gz = ceilDiv(od, ctx.group_size_xyz[2]);
    }
    vkCmdDispatch(cmd, gx, gy, gz);
    return;
  }

  // Fullscreen graphics pass.
  std::vector<const CustomPassBindingSpec*> color_outputs;
  for (const auto& b : ctx.resolved_bindings) {
    if (b.direction == RenderGraphPortDirection::Output &&
        b.usage == FrameGraphUsage::ColorAttachment) {
      color_outputs.push_back(&b);
    }
  }
  std::sort(color_outputs.begin(), color_outputs.end(),
            [](const auto* a, const auto* b) {
              return a->binding < b->binding;
            });
  if (color_outputs.empty() || color_outputs.size() > 4u) return;

  VkImageView views[4]{};
  uint64_t allocation_ids[4]{};
  uint32_t rt_w = ctx.viewport_width;
  uint32_t rt_h = ctx.viewport_height;
  for (size_t i = 0; i < color_outputs.size(); ++i) {
    const auto* vk_tex = dynamic_cast<const IVulkanGpuTexture*>(
        ctx.graph->resolvedTexture(color_outputs[i]->handle));
    if (!vk_tex) {
      LOG_ERROR("[VulkanCustomPassRuntime] missing color attachment '{}'",
                color_outputs[i]->port_name.c_str());
      return;
    }
    views[i] = vk_tex->vkImageView();
    allocation_ids[i] = vk_tex->allocationId();
    const FrameGraphResourceDesc rd =
        ctx.graph->resourceDesc(color_outputs[i]->handle);
    const uint32_t att_w = rd.width > 0u ? rd.width : ctx.viewport_width;
    const uint32_t att_h = rd.height > 0u ? rd.height : ctx.viewport_height;
    if (i == 0) {
      rt_w = att_w;
      rt_h = att_h;
    } else if (att_w != rt_w || att_h != rt_h) {
      LOG_ERROR(
          "[VulkanCustomPassRuntime] MRT extent mismatch on node '{}' "
          "(attachment 0 is {}x{}, attachment {} is {}x{})",
          bundle.node_id.c_str(), rt_w, rt_h, i, att_w, att_h);
      return;
    }
  }

  const uint32_t view_count = static_cast<uint32_t>(color_outputs.size());
  VkFramebuffer fb = getOrCreateFramebuffer(bundle, views, allocation_ids,
                                            view_count, rt_w, rt_h);
  if (fb == VK_NULL_HANDLE) {
    LOG_ERROR("[VulkanCustomPassRuntime] vkCreateFramebuffer failed");
    return;
  }

  VkClearValue clear_vals[4]{};
  for (uint32_t i = 0; i < view_count; ++i) {
    clear_vals[i].color.float32[0] = ctx.clear_color[0];
    clear_vals[i].color.float32[1] = ctx.clear_color[1];
    clear_vals[i].color.float32[2] = ctx.clear_color[2];
    clear_vals[i].color.float32[3] = ctx.clear_color[3];
  }

  VkRenderPassBeginInfo rpbi{};
  rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rpbi.renderPass = bundle.render_pass;
  rpbi.framebuffer = fb;
  rpbi.renderArea.offset = {0, 0};
  rpbi.renderArea.extent = {rt_w, rt_h};
  if (bundle.load_op == CustomLoadOp::Clear) {
    rpbi.clearValueCount = view_count;
    rpbi.pClearValues = clear_vals;
  }

  vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
  vkCmdBindPipeline(cmd, bp, bundle.pipeline);
  VkViewport viewport{};
  viewport.x = 0.0f;
  viewport.y = 0.0f;
  viewport.width = static_cast<float>(rt_w);
  viewport.height = static_cast<float>(rt_h);
  viewport.minDepth = 0.0f;
  viewport.maxDepth = 1.0f;
  vkCmdSetViewport(cmd, 0, 1, &viewport);

  VkRect2D scissor{};
  scissor.offset = {0, 0};
  scissor.extent = {rt_w, rt_h};
  vkCmdSetScissor(cmd, 0, 1, &scissor);

  if (desc_set != VK_NULL_HANDLE) {
    vkCmdBindDescriptorSets(cmd, bp, bundle.pipeline_layout, 0, 1, &desc_set, 0,
                            nullptr);
  }
  if (bundle.push_constant_size > 0u) {
    if (ctx.push_constant_bytes.size() < bundle.push_constant_size) {
      LOG_ERROR(
          "[VulkanCustomPassRuntime] push constant buffer too small on node "
          "'{}' (have {}, need {})",
          bundle.node_id.c_str(), ctx.push_constant_bytes.size(),
          bundle.push_constant_size);
      vkCmdEndRenderPass(cmd);
      return;
    }
    vkCmdPushConstants(cmd, bundle.pipeline_layout, bundle.push_constant_stages,
                       0, bundle.push_constant_size,
                       ctx.push_constant_bytes.data());
  }
  vkCmdDraw(cmd, 3, 1, 0, 0);
  vkCmdEndRenderPass(cmd);
}

}  // namespace Blunder::vulkan_backend
