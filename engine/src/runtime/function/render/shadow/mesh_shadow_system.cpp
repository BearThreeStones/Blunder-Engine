#include "runtime/function/render/shadow/mesh_shadow_system.h"

#include "runtime/function/render/render_draw_table.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <glm/gtc/matrix_inverse.hpp>

#include "EASTL/algorithm.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/forward/forward_shading.h"
#include "runtime/function/render/gpu_driven/gpu_driven_renderer.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/shadow/local_shadow_math.h"
#include "runtime/function/render/slang/shader_resource_layout.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/bindless_texture_table.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

namespace {

/// Unique-mesh descriptor sets per in-flight frame. Not a caster cap:
/// se-world is ~10k instances and ~252 meshes, so one set per mesh fits.
constexpr uint32_t k_shadow_mesh_sets = 1024u;
constexpr uint32_t k_shadow_ubo_slots = 8192u;
constexpr uint32_t k_max_skinned_shadow_draws = 128u;
constexpr uint32_t k_vsm_max_static_redraws_per_frame = 24u;
constexpr float k_vsm_dynamic_aabb_margin_metres = 0.15f;
/// One range per frame in flight. Play records the next frame while the GPU
/// is still drawing the previous frame's pages; a shared cursor starting at 0
/// overwrites those view-projections and the in-flight depth comes out fully lit.
uint32_t shadowUboFrameBegin(uint32_t frame) {
  const uint32_t per_frame =
      k_shadow_ubo_slots / VulkanSync::k_max_frames_in_flight;
  return (frame % VulkanSync::k_max_frames_in_flight) * per_frame;
}
uint32_t shadowUboFrameEnd(uint32_t frame) {
  return shadowUboFrameBegin(frame) +
         (k_shadow_ubo_slots / VulkanSync::k_max_frames_in_flight);
}
struct ShadowVsUniformCpu {
  glm::mat4 model{1.0f};
  glm::mat4 light_view{1.0f};
  glm::mat4 light_projection{1.0f};
};
void fillShadowSkinPalette(const eastl::vector<glm::mat4>& source,
                           GpuSkinPaletteData& out_palette) {
  const size_t count = eastl::min(source.size(), static_cast<size_t>(k_max_gpu_skin_joints));
  for (size_t i = 0; i < count; ++i) {
    out_palette.joint_matrices[i] = source[i];
  }
  for (size_t i = count; i < k_max_gpu_skin_joints; ++i) {
    out_palette.joint_matrices[i] = glm::mat4(1.0f);
  }
}
bool opaqueDrawIsShadowCaster(const ForwardOpaqueDraw& draw,
                              const LightComponent* light) {
  if (draw.vertex_buffer == nullptr || draw.index_buffer == nullptr ||
      draw.index_count == 0) {
    return false;
  }
  if (draw.alpha_mode == cgltf_alpha_mode_blend) {
    return false;
  }
  if (light != nullptr && !lightLinkingAffects(*light, draw.entity_id)) {
    return false;
  }
  return true;
}
/// CPU frustum stamp covers receivers; GPU mark+download was a 320KB hitch
/// every orbit frame and is no longer required for courtyard coverage.
constexpr bool k_vsm_gpu_page_mark = false;

uint64_t shadowContentHash(const glm::vec3& light_dir,
                           const eastl::vector<MeshShadowCasterDraw>& casters) {
  uint64_t hash = 14695981039346656037ull;
  auto mix = [&](const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
      hash ^= bytes[i];
      hash *= 1099511628211ull;
    }
  };
  mix(&light_dir, sizeof(light_dir));
  for (const MeshShadowCasterDraw& caster : casters) {
    if (caster.draw == nullptr) {
      continue;
    }
    const uintptr_t mesh = reinterpret_cast<uintptr_t>(caster.draw->gpu_mesh);
    mix(&mesh, sizeof(mesh));
    mix(&caster.draw->entity_id, sizeof(caster.draw->entity_id));
    // Do not mix per-frame model matrices. Animated TRS would invalidate every
    // VSM page each Play frame, flashing the picture like a toggling shadow pass.
  }
  return hash;
}

uint64_t gpuDrawsContentHash(const glm::vec3& light_dir,
                             const GpuDrivenDraw* draws, uint32_t count) {
  uint64_t hash = 14695981039346656037ull;
  auto mix = [&](const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
      hash ^= bytes[i];
      hash *= 1099511628211ull;
    }
  };
  mix(&light_dir, sizeof(light_dir));
  if (draws == nullptr) {
    return hash;
  }
  for (uint32_t i = 0; i < count; ++i) {
    const GpuDrivenDraw& draw = draws[i];
    if (!meshShadowDrawIsOpaqueCaster(draw)) {
      continue;
    }
    const uintptr_t mesh = reinterpret_cast<uintptr_t>(draw.gpu_mesh);
    mix(&mesh, sizeof(mesh));
    mix(&draw.entity_id, sizeof(draw.entity_id));
    mix(&draw.model, sizeof(draw.model));
  }
  return hash;
}

VkDescriptorType descType(ShaderDescriptorKind kind) {
  switch (kind) {
    case ShaderDescriptorKind::SampledImage:
      return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case ShaderDescriptorKind::Sampler:
      return VK_DESCRIPTOR_TYPE_SAMPLER;
    case ShaderDescriptorKind::StorageBuffer:
      return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    case ShaderDescriptorKind::StorageImage:
      return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    default:
      return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  }
}

void createCompareSampler(VkDevice device, float max_aniso, VkSampler* out) {
  VkSamplerCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
  info.magFilter = VK_FILTER_LINEAR;
  info.minFilter = VK_FILTER_LINEAR;
  info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
  info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
  info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
  info.compareEnable = VK_TRUE;
  info.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
  info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
  info.maxAnisotropy = max_aniso;
  if (vkCreateSampler(device, &info, nullptr, out) != VK_SUCCESS) {
    LOG_FATAL("[MeshShadowSystem] comparison sampler failed");
  }
}

}  // namespace

MeshShadowSystem::~MeshShadowSystem() { shutdown(); }

void MeshShadowSystem::initialize(VulkanContext* context, VulkanAllocator* allocator,
                                  SlangCompiler* compiler, bool full) {
  m_context = context;
  m_allocator = allocator;
  m_compiler = compiler;
  if (m_context == nullptr || m_allocator == nullptr) {
    return;
  }
  if (full && m_compiler == nullptr) {
    return;
  }
  m_mesh_shaders = full && m_context->meshShadersEnabled() &&
                   m_context->cmdDrawMeshTasksEXT() != nullptr;
  m_shader_output_layer = m_context->shaderOutputLayerEnabled();
  m_vsm_enabled = m_mesh_shaders;
  m_ubo_stride = 256;
  while (m_ubo_stride < sizeof(ShadowMeshUniformCpu)) {
    m_ubo_stride += 256;
  }
  m_skinned_palette_stride = static_cast<uint32_t>(sizeof(GpuSkinPaletteData));
  m_skinned_palette_stride = (m_skinned_palette_stride + 255u) & ~255u;
  m_flags_cpu.resize(k_vsm_virtual_pages, 0);
  m_page_table_cpu.resize(k_vsm_virtual_pages, k_vsm_unmarked_page);
  m_physical_capacity = k_vsm_physical_pages;
  if (m_context != nullptr) {
    const uint32_t max_layers = m_context->maxImageArrayLayers();
    if (max_layers > 0 && m_physical_capacity > max_layers) {
      m_physical_capacity = max_layers;
    }
  }
  m_physical_to_virtual.resize(m_physical_capacity, k_vsm_unmarked_page);
  m_vsm_cache_slots.assign(m_physical_capacity, VsmCacheSlot{});
  if (full) {
    createDepthPass();
  }
  createDepthArray(m_dummy, 1, 1, 1, false);
  if (m_vsm_enabled) {
    createDepthArray(m_vsm, k_vsm_page_texels, k_vsm_page_texels,
                     m_physical_capacity, false);
  } else {
    createDepthArray(m_vsm, 1, 1, 1, false);
  }
  if (full) {
    createDepthArray(m_points, 1, 1, 6, true);
    createDepthArray(m_spots, 1, 1, 1, false);
    m_points_full = false;
    m_spots_full = false;
    createCompareSampler(m_context->getDevice(), m_context->getMaxSamplerAnisotropy(),
                         &m_comparison_sampler);
  } else {
    createDepthArray(m_points, 1, 1, 6, true);
    createDepthArray(m_spots, 1, 1, 1, false);
    m_points_full = false;
    m_spots_full = false;
  }
  VkSamplerCreateInfo nearest{};
  nearest.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
  nearest.magFilter = VK_FILTER_NEAREST;
  nearest.minFilter = VK_FILTER_NEAREST;
  nearest.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  nearest.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  nearest.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkCreateSampler(m_context->getDevice(), &nearest, nullptr, &m_depth_sampler);
  createBuffers();
  if (full) {
    createPipelines();
    createDescriptors();
  }
  {
    VkCommandBuffer cmd = m_context->beginImmediateCommands();
    auto barrier_to_read = [&](const DepthArray& target) {
      if (target.image == VK_NULL_HANDLE) {
        return;
      }
      VkImageMemoryBarrier barrier{};
      barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      barrier.srcAccessMask = 0;
      barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
      barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      barrier.image = target.image;
      barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
      barrier.subresourceRange.levelCount = 1;
      barrier.subresourceRange.layerCount = target.layers;
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &barrier);
    };
    barrier_to_read(m_dummy);
    barrier_to_read(m_vsm);
    barrier_to_read(m_points);
    barrier_to_read(m_spots);
    m_context->endImmediateCommands(cmd);
  }
  LOG_INFO(
      "[MeshShadowSystem] meshShaders={} shaderOutputLayer={} vsm={} "
      "pageTableBytes={} physicalPoolBytes={} full={}",
      m_mesh_shaders ? 1 : 0, m_shader_output_layer ? 1 : 0, m_vsm_enabled ? 1 : 0,
      static_cast<unsigned long long>(vsmPageTableBytes()),
      static_cast<unsigned long long>(vsmPhysicalPoolBytes()), full ? 1 : 0);
}

void MeshShadowSystem::shutdown() {
  destroyDescriptors();
  destroyPipelines();
  destroyBuffers();
  destroyDepthArray(m_dummy);
  destroyDepthArray(m_vsm);
  destroyDepthArray(m_points);
  destroyDepthArray(m_spots);
  destroyDepthPass();
  if (m_context != nullptr) {
    VkDevice device = m_context->getDevice();
    if (m_comparison_sampler != VK_NULL_HANDLE) {
      vkDestroySampler(device, m_comparison_sampler, nullptr);
      m_comparison_sampler = VK_NULL_HANDLE;
    }
    if (m_depth_sampler != VK_NULL_HANDLE) {
      vkDestroySampler(device, m_depth_sampler, nullptr);
      m_depth_sampler = VK_NULL_HANDLE;
    }
  }
  m_points_full = false;
  m_spots_full = false;
  m_prev_static_opaque.clear();
  m_prev_dynamic_vsm_virts.clear();
  m_dynamic_virt_seen.clear();
  m_shadow_content_valid = false;
  m_static_casters_patched = false;
  std::memset(m_page_table_uploaded_version, 0,
              sizeof(m_page_table_uploaded_version));
  m_compiler = nullptr;
  m_allocator = nullptr;
  m_context = nullptr;
}

void MeshShadowSystem::createDepthPass() {
  VkAttachmentDescription depth{};
  depth.format = VK_FORMAT_D32_SFLOAT;
  depth.samples = VK_SAMPLE_COUNT_1_BIT;
  depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  depth.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  depth.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  depth.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  depth.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  VkAttachmentReference depth_ref{};
  depth_ref.attachment = 0;
  depth_ref.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  VkSubpassDescription subpass{};
  subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  subpass.pDepthStencilAttachment = &depth_ref;
  VkSubpassDependency deps[2]{};
  deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
  deps[0].dstSubpass = 0;
  deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  deps[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                         VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
  deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
  deps[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  deps[1].srcSubpass = 0;
  deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
  deps[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
  deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  deps[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  VkRenderPassCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
  info.attachmentCount = 1;
  info.pAttachments = &depth;
  info.subpassCount = 1;
  info.pSubpasses = &subpass;
  info.dependencyCount = 2;
  info.pDependencies = deps;
  if (vkCreateRenderPass(m_context->getDevice(), &info, nullptr, &m_depth_pass) !=
      VK_SUCCESS) {
    LOG_FATAL("[MeshShadowSystem] depth render pass failed");
  }
}

void MeshShadowSystem::destroyDepthPass() {
  if (m_context != nullptr && m_depth_pass != VK_NULL_HANDLE) {
    vkDestroyRenderPass(m_context->getDevice(), m_depth_pass, nullptr);
    m_depth_pass = VK_NULL_HANDLE;
  }
}

void MeshShadowSystem::createDepthArray(DepthArray& target, uint32_t width,
                                        uint32_t height, uint32_t layers,
                                        bool cube) {
  destroyDepthArray(target);
  target.width = width;
  target.height = height;
  target.layers = layers;
  target.cube = cube;
  VkImageCreateInfo image{};
  image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  image.imageType = VK_IMAGE_TYPE_2D;
  image.format = VK_FORMAT_D32_SFLOAT;
  image.extent = {width, height, 1};
  image.mipLevels = 1;
  image.arrayLayers = layers;
  image.samples = VK_SAMPLE_COUNT_1_BIT;
  image.tiling = VK_IMAGE_TILING_OPTIMAL;
  image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                VK_IMAGE_USAGE_SAMPLED_BIT;
  image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (cube) {
    image.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
  }
  VmaAllocationCreateInfo alloc{};
  alloc.usage = VMA_MEMORY_USAGE_GPU_ONLY;
  if (vmaCreateImage(m_allocator->getAllocator(), &image, &alloc, &target.image,
                     &target.allocation, nullptr) != VK_SUCCESS) {
    LOG_FATAL("[MeshShadowSystem] depth array image failed");
  }
  VkDevice device = m_context->getDevice();
  VkImageViewCreateInfo view{};
  view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  view.image = target.image;
  view.viewType = cube ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D_ARRAY;
  view.format = VK_FORMAT_D32_SFLOAT;
  view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
  view.subresourceRange.levelCount = 1;
  view.subresourceRange.layerCount = layers;
  if (vkCreateImageView(device, &view, nullptr, &target.array_view) != VK_SUCCESS) {
    LOG_FATAL("[MeshShadowSystem] array view failed");
  }
  if (cube) {
    view.viewType = VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
    view.subresourceRange.layerCount = layers;
    if (vkCreateImageView(device, &view, nullptr, &target.cube_view) != VK_SUCCESS) {
      LOG_FATAL("[MeshShadowSystem] cube view failed");
    }
  }
  target.layer_views.resize(layers);
  target.layer_fbs.resize(layers, VK_NULL_HANDLE);
  if (m_depth_pass != VK_NULL_HANDLE) {
    for (uint32_t i = 0; i < layers; ++i) {
      view.viewType = VK_IMAGE_VIEW_TYPE_2D;
      view.subresourceRange.baseArrayLayer = i;
      view.subresourceRange.layerCount = 1;
      if (vkCreateImageView(device, &view, nullptr, &target.layer_views[i]) !=
          VK_SUCCESS) {
        LOG_FATAL("[MeshShadowSystem] layer view failed");
      }
      VkFramebufferCreateInfo fb{};
      fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
      fb.renderPass = m_depth_pass;
      fb.attachmentCount = 1;
      fb.pAttachments = &target.layer_views[i];
      fb.width = width;
      fb.height = height;
      fb.layers = 1;
      if (vkCreateFramebuffer(device, &fb, nullptr, &target.layer_fbs[i]) !=
          VK_SUCCESS) {
        LOG_FATAL("[MeshShadowSystem] layer framebuffer failed");
      }
    }
    if (cube && layers >= 6) {
      const uint32_t slots = layers / 6u;
      target.slot_views.resize(slots, VK_NULL_HANDLE);
      target.slot_fbs.resize(slots, VK_NULL_HANDLE);
      for (uint32_t s = 0; s < slots; ++s) {
        view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        view.subresourceRange.baseArrayLayer = s * 6u;
        view.subresourceRange.layerCount = 6;
        if (vkCreateImageView(device, &view, nullptr, &target.slot_views[s]) !=
            VK_SUCCESS) {
          LOG_FATAL("[MeshShadowSystem] cube slot view failed");
        }
        VkFramebufferCreateInfo fb{};
        fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb.renderPass = m_depth_pass;
        fb.attachmentCount = 1;
        fb.pAttachments = &target.slot_views[s];
        fb.width = width;
        fb.height = height;
        fb.layers = 6;
        if (vkCreateFramebuffer(device, &fb, nullptr, &target.slot_fbs[s]) !=
            VK_SUCCESS) {
          LOG_WARN("[MeshShadowSystem] cube slot framebuffer failed; six-pass");
          target.slot_fbs[s] = VK_NULL_HANDLE;
        }
      }
    }
  } else {
    for (uint32_t i = 0; i < layers; ++i) {
      target.layer_views[i] = VK_NULL_HANDLE;
    }
  }
}

void MeshShadowSystem::destroyDepthArray(DepthArray& target) {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  if (target.layered_fb != VK_NULL_HANDLE) {
    vkDestroyFramebuffer(device, target.layered_fb, nullptr);
    target.layered_fb = VK_NULL_HANDLE;
  }
  for (VkFramebuffer fb : target.slot_fbs) {
    if (fb != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(device, fb, nullptr);
    }
  }
  target.slot_fbs.clear();
  for (VkImageView view : target.slot_views) {
    if (view != VK_NULL_HANDLE) {
      vkDestroyImageView(device, view, nullptr);
    }
  }
  target.slot_views.clear();
  for (VkFramebuffer fb : target.layer_fbs) {
    if (fb != VK_NULL_HANDLE) {
      vkDestroyFramebuffer(device, fb, nullptr);
    }
  }
  target.layer_fbs.clear();
  for (VkImageView view : target.layer_views) {
    if (view != VK_NULL_HANDLE) {
      vkDestroyImageView(device, view, nullptr);
    }
  }
  target.layer_views.clear();
  if (target.cube_view != VK_NULL_HANDLE) {
    vkDestroyImageView(device, target.cube_view, nullptr);
    target.cube_view = VK_NULL_HANDLE;
  }
  if (target.array_view != VK_NULL_HANDLE) {
    vkDestroyImageView(device, target.array_view, nullptr);
    target.array_view = VK_NULL_HANDLE;
  }
  if (target.image != VK_NULL_HANDLE) {
    vmaDestroyImage(m_allocator->getAllocator(), target.image, target.allocation);
    target.image = VK_NULL_HANDLE;
    target.allocation = VK_NULL_HANDLE;
  }
}

void MeshShadowSystem::ensureLocalShadowArray(bool points,
                                              uint32_t required_count) {
  if (required_count == 0u || m_context == nullptr || m_allocator == nullptr) {
    return;
  }
  if (points && m_points_full) {
    return;
  }
  if (!points && m_spots_full) {
    return;
  }
  // Safe one-time transition from 1x1 dummy array to full local shadow array.
  vkDeviceWaitIdle(m_context->getDevice());
  DepthArray& target = points ? m_points : m_spots;
  if (points) {
    createDepthArray(target, k_local_shadow_map_size, k_local_shadow_map_size,
                     k_max_point_shadow_maps * 6u, true);
    m_points_full = true;
  } else {
    createDepthArray(target, k_local_shadow_map_size, k_local_shadow_map_size,
                     k_max_spot_shadow_maps, false);
    m_spots_full = true;
  }
  VkCommandBuffer cmd = m_context->beginImmediateCommands();
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcAccessMask = 0;
  barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = target.image;
  barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
  barrier.subresourceRange.levelCount = 1;
  barrier.subresourceRange.layerCount = target.layers;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &barrier);
  m_context->endImmediateCommands(cmd);
  ++m_sampling_descriptor_version;
  LOG_INFO("[MeshShadowSystem] lazily allocated full {} shadow array",
           points ? "point" : "spot");
}

void MeshShadowSystem::ensureLegacyMeshBuffers() {
  if (m_allocator == nullptr) {
    return;
  }
  if (m_instances == nullptr) {
    m_instances = eastl::make_unique<VulkanBuffer>();
    m_instances->create(m_allocator,
                        sizeof(GpuDrivenInstanceGpu) * k_max_gpu_driven_instances,
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        VMA_MEMORY_USAGE_CPU_TO_GPU);
  }
  if (m_meshlets == nullptr) {
    m_meshlets = eastl::make_unique<VulkanBuffer>();
    m_meshlets->create(m_allocator,
                       sizeof(GpuDrivenMeshletGpu) * k_max_gpu_driven_meshlets,
                       VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                       VMA_MEMORY_USAGE_CPU_TO_GPU);
  }
}

void MeshShadowSystem::flushShadowUboRange(uint32_t begin_slot,
                                           uint32_t end_slot) {
  if (m_shadow_ubo == nullptr || end_slot <= begin_slot) {
    return;
  }
  const VkDeviceSize offset = static_cast<VkDeviceSize>(begin_slot) * m_ubo_stride;
  const VkDeviceSize size =
      static_cast<VkDeviceSize>(end_slot - begin_slot) * m_ubo_stride;
  m_shadow_ubo->flushRange(offset, size);
}

void MeshShadowSystem::createBuffers() {
  auto make_buf = [this](VkDeviceSize size, VkBufferUsageFlags usage,
                         VmaMemoryUsage mem) {
    auto buf = eastl::make_unique<VulkanBuffer>();
    buf->create(m_allocator, size, usage, mem);
    return buf;
  };
  eastl::vector<uint32_t> unmarked(k_vsm_virtual_pages, k_vsm_unmarked_page);
  for (uint32_t frame = 0; frame < k_frames; ++frame) {
    m_page_table[frame] = make_buf(vsmPageTableBytes(),
                                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                   VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_page_table[frame]->mapPersistent();
    m_page_table[frame]->upload(unmarked.data(), vsmPageTableBytes());
    m_page_table_uploaded_version[frame] = 0;
    if (k_vsm_gpu_page_mark) {
      m_page_flags_gpu[frame] = make_buf(
          vsmPageTableBytes(),
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
              VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
          VMA_MEMORY_USAGE_GPU_ONLY);
      m_page_flags_staging[frame] = make_buf(
          vsmPageTableBytes(), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
          VMA_MEMORY_USAGE_GPU_TO_CPU);
      m_mark_ubos[frame] = make_buf(256, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                    VMA_MEMORY_USAGE_CPU_TO_GPU);
    }
  }
  if (!m_vsm_enabled || !m_mesh_shaders) {
    ensureLegacyMeshBuffers();
  }
  m_shadow_ubo = make_buf(static_cast<VkDeviceSize>(m_ubo_stride) * k_shadow_ubo_slots,
                          VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                          VMA_MEMORY_USAGE_CPU_TO_GPU);
  m_shadow_ubo->mapPersistent();
  for (uint32_t frame = 0; frame < k_frames; ++frame) {
    m_skinned_palettes[frame] = make_buf(
        static_cast<VkDeviceSize>(m_skinned_palette_stride) *
            k_max_skinned_shadow_draws,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    m_skinned_palettes[frame]->mapPersistent();
  }
  if (k_vsm_gpu_page_mark) {
    eastl::vector<uint32_t> zero_flags(k_vsm_virtual_pages, 0u);
    for (uint32_t frame = 0; frame < k_frames; ++frame) {
      if (m_page_flags_staging[frame] != nullptr) {
        m_page_flags_staging[frame]->upload(zero_flags.data(), vsmPageTableBytes());
      }
    }
  }
}

void MeshShadowSystem::destroyBuffers() {
  auto drop = [](eastl::unique_ptr<VulkanBuffer>& buf) {
    if (buf) {
      buf->destroy();
      buf.reset();
    }
  };
  for (uint32_t frame = 0; frame < k_frames; ++frame) {
    drop(m_page_table[frame]);
    drop(m_page_flags_gpu[frame]);
    drop(m_page_flags_staging[frame]);
    drop(m_mark_ubos[frame]);
    drop(m_skinned_palettes[frame]);
  }
  drop(m_instances);
  drop(m_meshlets);
  drop(m_shadow_ubo);
}

void MeshShadowSystem::createPipelines() {
  auto make_module = [&](const eastl::vector<uint8_t>& spirv) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = spirv.size();
    info.pCode = reinterpret_cast<const uint32_t*>(spirv.data());
    VkShaderModule module = VK_NULL_HANDLE;
    vkCreateShaderModule(m_context->getDevice(), &info, nullptr, &module);
    return module;
  };
  auto make_vs_depth_pipe = [&](const char* shader_path, bool skinned,
                                VkDescriptorSetLayout* out_set_layout,
                                VkPipelineLayout* out_pipe_layout,
                                VkPipeline* out_pipeline) {
    const auto program = m_compiler->compileGraphicsProgram(
        shader_path, "vertexMain", "fragmentMain");
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    uint32_t binding_count = 1;
    if (skinned) {
      bindings[1].binding = 1;
      bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
      bindings[1].descriptorCount = 1;
      bindings[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
      binding_count = 2;
    }
    VkDescriptorSetLayoutCreateInfo set_info{};
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    set_info.bindingCount = binding_count;
    set_info.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(m_context->getDevice(), &set_info, nullptr,
                                    out_set_layout) != VK_SUCCESS) {
      LOG_FATAL("[MeshShadowSystem] {} set layout failed", shader_path);
    }
    VkPipelineLayoutCreateInfo pipe_info{};
    pipe_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipe_info.setLayoutCount = 1;
    pipe_info.pSetLayouts = out_set_layout;
    if (vkCreatePipelineLayout(m_context->getDevice(), &pipe_info, nullptr,
                               out_pipe_layout) != VK_SUCCESS) {
      LOG_FATAL("[MeshShadowSystem] {} pipeline layout failed", shader_path);
    }
    VkShaderModule vert = make_module(program.vertex.spirv_code);
    VkShaderModule frag = make_module(program.fragment.spirv_code);
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = program.vertex.entry_point_name.c_str();
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = program.fragment.entry_point_name.c_str();

    VkVertexInputBindingDescription vb_desc{};
    eastl::vector<VkVertexInputAttributeDescription> attrs;
    if (skinned) {
      vb_desc = SkinnedVertex::getBindingDescription();
      const auto sa = SkinnedVertex::getAttributeDescriptions();
      attrs.assign(sa.begin(), sa.end());
    } else {
      vb_desc = Vertex::getBindingDescription();
      const auto va = Vertex::getAttributeDescriptions();
      attrs.assign(va.begin(), va.end());
    }
    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &vb_desc;
    vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
    vi.pVertexAttributeDescriptions = attrs.data();
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.lineWidth = 1.0f;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.depthBiasEnable = VK_TRUE;
    raster.depthBiasConstantFactor = 1.25f;
    raster.depthBiasSlopeFactor = 1.75f;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 0;
    VkDynamicState dyn_states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyn_states;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkGraphicsPipelineCreateInfo gp{};
    gp.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &raster;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &blend;
    gp.pDynamicState = &dyn;
    gp.pDepthStencilState = &depth;
    gp.layout = *out_pipe_layout;
    gp.renderPass = m_depth_pass;
    const VkResult result = m_context->createGraphicsPipelines(1, &gp, out_pipeline);
    vkDestroyShaderModule(m_context->getDevice(), vert, nullptr);
    vkDestroyShaderModule(m_context->getDevice(), frag, nullptr);
    if (result != VK_SUCCESS) {
      LOG_FATAL("[MeshShadowSystem] VS depth pipeline '{}' failed: {}",
                shader_path, static_cast<int>(result));
    }
  };

  make_vs_depth_pipe("engine/shaders/shadow_depth.slang", false,
                     &m_opaque_vs_layout, &m_opaque_vs_pipe_layout,
                     &m_opaque_vs_pipeline);
  make_vs_depth_pipe("engine/shaders/shadow_depth_skinned.slang", true,
                     &m_skinned_vs_layout, &m_skinned_vs_pipe_layout,
                     &m_skinned_vs_pipeline);

  if (!m_mesh_shaders) {
    VulkanPipelineCreateInfo vs{};
    vs.shader_path = "engine/shaders/shadow_depth.slang";
    vs.enable_vertex_input = true;
    vs.cull_mode = VK_CULL_MODE_NONE;
    vs.enable_depth_test = true;
    vs.enable_depth_write = true;
    vs.enable_depth_bias = true;
    vs.depth_bias_constant_factor = 1.25f;
    vs.depth_bias_slope_factor = 1.75f;
    vs.depth_only_subpass = true;
    uint32_t count = 0;
    fillSequentialExpectedBindings(vs.expected_descriptor_bindings, &count, 1);
    vs.expected_descriptor_binding_count = count;
    vs.expected_descriptor_kinds[0] = ShaderDescriptorKind::UniformBuffer;
    m_vs_pipeline = eastl::make_unique<VulkanPipeline>();
    m_vs_pipeline->initialize(m_context, m_compiler, m_depth_pass, vs);
    return;
  }

  auto make_compute = [&](const char* path, uint32_t binding_count,
                          const uint32_t* bindings, const ShaderDescriptorKind* kinds,
                          VkDescriptorSetLayout* layout, VkPipelineLayout* pipe_layout,
                          VkPipeline* pipeline) {
    const auto program = m_compiler->compileComputeProgram(path, "main");
    uint32_t sets[8]{};
    if (!shaderResourceBindingsMatch(program.layout, bindings, binding_count, sets,
                                     kinds)) {
      LOG_FATAL("[MeshShadowSystem] layout mismatch {}", path);
    }
    eastl::vector<VkDescriptorSetLayoutBinding> layout_bindings;
    for (uint32_t i = 0; i < program.layout.count; ++i) {
      if (program.layout.bindings[i].set != 0) {
        continue;
      }
      VkDescriptorSetLayoutBinding b{};
      b.binding = program.layout.bindings[i].binding;
      b.descriptorType = descType(program.layout.bindings[i].kind);
      b.descriptorCount = 1;
      b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
      layout_bindings.push_back(b);
    }
    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.bindingCount = static_cast<uint32_t>(layout_bindings.size());
    layout_info.pBindings = layout_bindings.data();
    vkCreateDescriptorSetLayout(m_context->getDevice(), &layout_info, nullptr,
                                layout);
    VkPipelineLayoutCreateInfo pipe_info{};
    pipe_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipe_info.setLayoutCount = 1;
    pipe_info.pSetLayouts = layout;
    vkCreatePipelineLayout(m_context->getDevice(), &pipe_info, nullptr, pipe_layout);
    VkShaderModuleCreateInfo module_info{};
    module_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    module_info.codeSize = program.compute.spirv_code.size();
    module_info.pCode =
        reinterpret_cast<const uint32_t*>(program.compute.spirv_code.data());
    VkShaderModule module = VK_NULL_HANDLE;
    vkCreateShaderModule(m_context->getDevice(), &module_info, nullptr, &module);
    VkPipelineShaderStageCreateInfo stage{};
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stage.module = module;
    stage.pName = program.compute.entry_point_name.c_str();
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage = stage;
    cp.layout = *pipe_layout;
    vkCreateComputePipelines(m_context->getDevice(), VK_NULL_HANDLE, 1, &cp, nullptr,
                             pipeline);
    vkDestroyShaderModule(m_context->getDevice(), module, nullptr);
  };

  uint32_t mark_bindings[] = {0, 1, 2};
  ShaderDescriptorKind mark_kinds[] = {
      ShaderDescriptorKind::UniformBuffer, ShaderDescriptorKind::SampledImage,
      ShaderDescriptorKind::StorageBuffer};
  make_compute("engine/shaders/vsm_page_mark.slang", 3, mark_bindings, mark_kinds,
               &m_mark_layout, &m_mark_pipe_layout, &m_mark_pipeline);

  const auto mesh_program =
      m_compiler->compileMeshProgram("engine/shaders/shadow_mesh.slang");
  uint32_t mesh_bindings[] = {0, 1, 2, 3, 4, 5, 6, 7, 0, 1};
  uint32_t mesh_sets[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1};
  ShaderDescriptorKind mesh_kinds[] = {
      ShaderDescriptorKind::UniformBuffer,    ShaderDescriptorKind::StorageBuffer,
      ShaderDescriptorKind::StorageBuffer,    ShaderDescriptorKind::StorageBuffer,
      ShaderDescriptorKind::StorageBuffer,    ShaderDescriptorKind::StorageBuffer,
      ShaderDescriptorKind::StorageBuffer,    ShaderDescriptorKind::StorageBuffer,
      ShaderDescriptorKind::SampledImage,     ShaderDescriptorKind::Sampler};
  if (!shaderResourceBindingsMatch(mesh_program.layout, mesh_bindings, 10, mesh_sets,
                                   mesh_kinds)) {
    LOG_FATAL("[MeshShadowSystem] shadow_mesh.slang layout mismatch");
  }
  eastl::vector<VkDescriptorSetLayoutBinding> mesh_lb;
  for (uint32_t i = 0; i < mesh_program.layout.count; ++i) {
    if (mesh_program.layout.bindings[i].set != 0) {
      continue;
    }
    VkDescriptorSetLayoutBinding b{};
    b.binding = mesh_program.layout.bindings[i].binding;
    b.descriptorType = mesh_program.layout.bindings[i].kind ==
                               ShaderDescriptorKind::UniformBuffer
                           ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC
                           : descType(mesh_program.layout.bindings[i].kind);
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_TASK_BIT_EXT | VK_SHADER_STAGE_MESH_BIT_EXT |
                   VK_SHADER_STAGE_FRAGMENT_BIT;
    mesh_lb.push_back(b);
  }
  VkDescriptorSetLayoutCreateInfo mesh_layout_info{};
  mesh_layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  mesh_layout_info.bindingCount = static_cast<uint32_t>(mesh_lb.size());
  mesh_layout_info.pBindings = mesh_lb.data();
  vkCreateDescriptorSetLayout(m_context->getDevice(), &mesh_layout_info, nullptr,
                              &m_mesh_layout);
  VkDescriptorSetLayout mesh_set_layouts[2] = {
      m_mesh_layout,
      m_context->bindlessTextureTable().descriptorSetLayout()};
  VkPipelineLayoutCreateInfo mesh_pipe_info{};
  mesh_pipe_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  mesh_pipe_info.setLayoutCount = 2;
  mesh_pipe_info.pSetLayouts = mesh_set_layouts;
  vkCreatePipelineLayout(m_context->getDevice(), &mesh_pipe_info, nullptr,
                         &m_mesh_pipe_layout);

  auto make_mesh_pipe = [&](const char* mesh_entry, VkPipeline* out) {
    const auto program = m_compiler->compileMeshProgram(
        "engine/shaders/shadow_mesh.slang", "taskMain", mesh_entry, "fragmentMain");
    VkShaderModule task = make_module(program.task.spirv_code);
    VkShaderModule mesh = make_module(program.mesh.spirv_code);
    VkShaderModule frag = make_module(program.fragment.spirv_code);
    VkPipelineShaderStageCreateInfo stages[3]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_TASK_BIT_EXT;
    stages[0].module = task;
    stages[0].pName = program.task.entry_point_name.c_str();
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_MESH_BIT_EXT;
    stages[1].module = mesh;
    stages[1].pName = program.mesh.entry_point_name.c_str();
    stages[2].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[2].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[2].module = frag;
    stages[2].pName = program.fragment.entry_point_name.c_str();
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.lineWidth = 1.0f;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.depthBiasEnable = VK_TRUE;
    raster.depthBiasConstantFactor = 1.25f;
    raster.depthBiasSlopeFactor = 1.75f;
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 0;
    VkDynamicState dyn_states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyn_states;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkGraphicsPipelineCreateInfo gp{};
    gp.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp.stageCount = 3;
    gp.pStages = stages;
    gp.pViewportState = &viewport;
    gp.pRasterizationState = &raster;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &blend;
    gp.pDynamicState = &dyn;
    gp.pDepthStencilState = &depth;
    gp.layout = m_mesh_pipe_layout;
    gp.renderPass = m_depth_pass;
    const VkResult result = m_context->createGraphicsPipelines(1, &gp, out);
    vkDestroyShaderModule(m_context->getDevice(), task, nullptr);
    vkDestroyShaderModule(m_context->getDevice(), mesh, nullptr);
    vkDestroyShaderModule(m_context->getDevice(), frag, nullptr);
    if (result != VK_SUCCESS) {
      LOG_FATAL("[MeshShadowSystem] mesh pipeline '{}' failed: {}", mesh_entry,
                static_cast<int>(result));
    }
  };
  make_mesh_pipe("meshMain", &m_mesh_pipeline);
  if (m_shader_output_layer) {
    make_mesh_pipe("meshMainLayered", &m_mesh_layered_pipeline);
  }
}

void MeshShadowSystem::destroyPipelines() {
  VkDevice device = m_context != nullptr ? m_context->getDevice() : VK_NULL_HANDLE;
  auto drop_pipe = [&](VkPipeline& p) {
    if (device != VK_NULL_HANDLE && p != VK_NULL_HANDLE) {
      vkDestroyPipeline(device, p, nullptr);
      p = VK_NULL_HANDLE;
    }
  };
  auto drop_layout = [&](VkPipelineLayout& p) {
    if (device != VK_NULL_HANDLE && p != VK_NULL_HANDLE) {
      vkDestroyPipelineLayout(device, p, nullptr);
      p = VK_NULL_HANDLE;
    }
  };
  auto drop_set = [&](VkDescriptorSetLayout& p) {
    if (device != VK_NULL_HANDLE && p != VK_NULL_HANDLE) {
      vkDestroyDescriptorSetLayout(device, p, nullptr);
      p = VK_NULL_HANDLE;
    }
  };
  drop_pipe(m_mesh_pipeline);
  drop_pipe(m_mesh_layered_pipeline);
  drop_pipe(m_opaque_vs_pipeline);
  drop_pipe(m_skinned_vs_pipeline);
  drop_pipe(m_mark_pipeline);
  drop_layout(m_mesh_pipe_layout);
  drop_layout(m_opaque_vs_pipe_layout);
  drop_layout(m_skinned_vs_pipe_layout);
  drop_layout(m_mark_pipe_layout);
  drop_set(m_mesh_layout);
  drop_set(m_opaque_vs_layout);
  drop_set(m_skinned_vs_layout);
  drop_set(m_mark_layout);
  if (m_vs_pipeline) {
    m_vs_pipeline->shutdown();
    m_vs_pipeline.reset();
  }
}

void MeshShadowSystem::createDescriptors() {
  VkDevice device = m_context->getDevice();
  const uint32_t mesh_sets =
      m_mesh_layout != VK_NULL_HANDLE ? k_shadow_mesh_sets * k_frames : 0u;
  VkDescriptorPoolSize sizes[5]{};
  sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
  sizes[0].descriptorCount = mesh_sets + 8 + k_frames * 2u;
  sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  sizes[1].descriptorCount = 8 + k_frames;
  sizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  sizes[2].descriptorCount = mesh_sets * 7u + 16u + k_frames;
  sizes[3].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  sizes[3].descriptorCount = 8 + k_frames;
  sizes[4].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
  sizes[4].descriptorCount = k_frames;
  VkDescriptorPoolSize extra_sampler{};
  extra_sampler.type = VK_DESCRIPTOR_TYPE_SAMPLER;
  extra_sampler.descriptorCount = 8;
  VkDescriptorPoolSize pool_sizes[6] = {sizes[0], sizes[1], sizes[2], sizes[3],
                                        sizes[4], extra_sampler};
  VkDescriptorPoolCreateInfo pool{};
  pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
  pool.poolSizeCount = 6;
  pool.pPoolSizes = pool_sizes;
  pool.maxSets = mesh_sets + 8 + k_frames * 3u;
  vkCreateDescriptorPool(device, &pool, nullptr, &m_descriptor_pool);
  auto alloc = [&](VkDescriptorSetLayout layout, VkDescriptorSet* out) {
    if (layout == VK_NULL_HANDLE) {
      return;
    }
    VkDescriptorSetAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = m_descriptor_pool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &layout;
    vkAllocateDescriptorSets(device, &info, out);
  };
  m_mesh_sets.clear();
  if (m_mesh_layout != VK_NULL_HANDLE && mesh_sets > 0) {
    eastl::vector<VkDescriptorSetLayout> layouts(mesh_sets, m_mesh_layout);
    m_mesh_sets.resize(mesh_sets);
    VkDescriptorSetAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = m_descriptor_pool;
    info.descriptorSetCount = mesh_sets;
    info.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(device, &info, m_mesh_sets.data()) != VK_SUCCESS) {
      LOG_FATAL("[MeshShadowSystem] mesh descriptor sets failed");
    }
  }
  if (m_mark_layout != VK_NULL_HANDLE) {
    for (uint32_t frame = 0; frame < k_frames; ++frame) {
      alloc(m_mark_layout, &m_mark_sets[frame]);
    }
  }
  if (m_opaque_vs_layout != VK_NULL_HANDLE && m_shadow_ubo != nullptr) {
    for (uint32_t frame = 0; frame < k_frames; ++frame) {
      alloc(m_opaque_vs_layout, &m_opaque_vs_sets[frame]);
      VkDescriptorBufferInfo ubo_info{};
      ubo_info.buffer = m_shadow_ubo->getBuffer();
      ubo_info.offset = 0;
      ubo_info.range = sizeof(ShadowVsUniformCpu);
      VkWriteDescriptorSet write{};
      write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      write.dstSet = m_opaque_vs_sets[frame];
      write.dstBinding = 0;
      write.descriptorCount = 1;
      write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
      write.pBufferInfo = &ubo_info;
      vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
  }
  if (m_skinned_vs_layout != VK_NULL_HANDLE && m_shadow_ubo != nullptr) {
    for (uint32_t frame = 0; frame < k_frames; ++frame) {
      if (m_skinned_palettes[frame] == nullptr) {
        continue;
      }
      alloc(m_skinned_vs_layout, &m_skinned_vs_sets[frame]);
      VkDescriptorBufferInfo ubo_info{};
      ubo_info.buffer = m_shadow_ubo->getBuffer();
      ubo_info.offset = 0;
      ubo_info.range = sizeof(ShadowVsUniformCpu);
      VkDescriptorBufferInfo pal_info{};
      pal_info.buffer = m_skinned_palettes[frame]->getBuffer();
      pal_info.offset = 0;
      pal_info.range = sizeof(GpuSkinPaletteData);
      VkWriteDescriptorSet writes[2]{};
      writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[0].dstSet = m_skinned_vs_sets[frame];
      writes[0].dstBinding = 0;
      writes[0].descriptorCount = 1;
      writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
      writes[0].pBufferInfo = &ubo_info;
      writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[1].dstSet = m_skinned_vs_sets[frame];
      writes[1].dstBinding = 1;
      writes[1].descriptorCount = 1;
      writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
      writes[1].pBufferInfo = &pal_info;
      vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
    }
  }
  if (m_vs_pipeline != nullptr) {
    alloc(m_vs_pipeline->getDescriptorSetLayout(), &m_vs_set);
  }
}

void MeshShadowSystem::destroyDescriptors() {
  if (m_context != nullptr && m_descriptor_pool != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(m_context->getDevice(), m_descriptor_pool, nullptr);
    m_descriptor_pool = VK_NULL_HANDLE;
  }
  m_mesh_sets.clear();
  for (uint32_t frame = 0; frame < k_frames; ++frame) {
    m_opaque_vs_sets[frame] = VK_NULL_HANDLE;
    m_skinned_vs_sets[frame] = VK_NULL_HANDLE;
    m_mark_sets[frame] = VK_NULL_HANDLE;
  }
  m_vs_set = VK_NULL_HANDLE;
}

void MeshShadowSystem::uploadCasters(const GpuDrivenDraw* draws, uint32_t count,
                                     bool scene_static) {
  // When VSM + mesh shaders are active, GpuDrivenRenderer owns live shadow
  // instance/meshlet buffers. Skip packing/allocating dead legacy buffers.
  if (m_vsm_enabled && m_mesh_shaders) {
    m_casters_ready = true;
    m_last_caster_draw_count = count;
    m_caster_instances_dirty = false;
    return;
  }
  ensureLegacyMeshBuffers();
  if (scene_static && m_casters_ready && count == m_last_caster_draw_count) {
    if (m_caster_instances_dirty && m_instance_count > 0 &&
        m_instances != nullptr) {
      m_instances->upload(m_instance_cpu.data(),
                          sizeof(GpuDrivenInstanceGpu) * m_instance_count);
      m_caster_instances_dirty = false;
    }
    if (!m_mesh_sets_written[m_record_frame]) {
      writeBatchMeshSets();
      m_mesh_sets_written[m_record_frame] = true;
    }
    return;
  }
  collectOpaqueMeshletCasters(draws, count, m_casters);
  const uint32_t packed = packShadowCasterBatches(
      m_casters, k_max_gpu_driven_instances, k_max_gpu_driven_meshlets,
      k_shadow_mesh_sets, m_batches);
  if (packed < static_cast<uint32_t>(m_casters.size()) &&
      !m_logged_batch_overflow) {
    LOG_WARN(
        "[MeshShadowSystem] packed {} of {} shadow casters into {} unique-mesh "
        "batches",
        packed, static_cast<uint32_t>(m_casters.size()),
        static_cast<uint32_t>(m_batches.size()));
    m_logged_batch_overflow = true;
  }
  m_instance_cpu.clear();
  m_meshlet_cpu.clear();
  m_instance_meshes.clear();
  m_instance_count = 0;
  m_meshlet_count = 0;
  m_instance_cpu.reserve(packed);
  m_instance_meshes.reserve(packed);
  for (ShadowMeshBatch& batch : m_batches) {
    if (batch.mesh == nullptr) {
      continue;
    }
    const eastl::vector<GpuMeshletGpuRecord>& records =
        batch.mesh->getMeshletRecords();
    const uint32_t recs = static_cast<uint32_t>(
        eastl::min(records.size(), static_cast<size_t>(batch.meshlet_count)));
    batch.meshlet_offset = m_meshlet_count;
    batch.meshlet_count = 0;
    for (uint32_t r = 0; r < recs; ++r) {
      if (m_meshlet_count >= k_max_gpu_driven_meshlets) {
        break;
      }
      const GpuMeshletGpuRecord& rec = records[r];
      GpuDrivenMeshletGpu meshlet{};
      meshlet.sphere = rec.sphere;
      meshlet.cone = rec.cone;
      meshlet.instance_index = batch.instance_first;
      meshlet.vertex_offset = rec.vertex_offset;
      meshlet.vertex_count = rec.vertex_count;
      meshlet.triangle_offset = rec.triangle_offset;
      meshlet.triangle_count = rec.triangle_count;
      m_meshlet_cpu.push_back(meshlet);
      ++m_meshlet_count;
      ++batch.meshlet_count;
    }
    for (uint32_t n = 0; n < batch.instance_count; ++n) {
      const uint32_t index = batch.instance_first + n;
      const GpuDrivenDraw& draw = *m_casters[index].draw;
      GpuDrivenInstanceGpu inst{};
      inst.world = draw.model;
      inst.meshlet_offset = batch.meshlet_offset;
      inst.meshlet_count = batch.meshlet_count;
      inst.pad0 = draw.entity_id;
      m_instance_cpu.push_back(inst);
      m_instance_meshes.push_back(batch.mesh);
      ++m_instance_count;
    }
  }
  if (m_instance_count > 0) {
    m_instances->upload(m_instance_cpu.data(),
                        sizeof(GpuDrivenInstanceGpu) * m_instance_count);
  }
  if (m_meshlet_count > 0) {
    m_meshlets->upload(m_meshlet_cpu.data(),
                       sizeof(GpuDrivenMeshletGpu) * m_meshlet_count);
  }
  writeBatchMeshSets();
  for (bool& written : m_mesh_sets_written) {
    written = false;
  }
  m_mesh_sets_written[m_record_frame] = true;
  m_casters_ready = true;
  m_last_caster_draw_count = count;
  m_caster_instances_dirty = false;
  uint32_t max_slot = 0;
  bool any_valid = false;
  for (const GpuDrivenInstanceGpu& inst : m_instance_cpu) {
    if (!isValid(inst.pad0)) {
      continue;
    }
    const uint32_t slot = entitySlotIndex(inst.pad0);
    if (!any_valid || slot > max_slot) {
      max_slot = slot;
      any_valid = true;
    }
  }
  m_caster_index_by_entity.clear();
  if (any_valid) {
    m_caster_index_by_entity.assign(static_cast<size_t>(max_slot) + 1u, ~0u);
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_instance_cpu.size()); ++i) {
      const EntityId id = m_instance_cpu[i].pad0;
      if (isValid(id)) {
        const uint32_t slot = entitySlotIndex(id);
        if (slot <= max_slot) {
          m_caster_index_by_entity[slot] = i;
        }
      }
    }
  }
}

void MeshShadowSystem::patchCasterWorld(EntityId entity_id,
                                        const glm::mat4& model) {
  if (!isValid(entity_id)) {
    return;
  }
  if (m_vsm_enabled && m_mesh_shaders) {
    m_static_casters_patched = true;
    return;
  }
  const uint32_t slot = entitySlotIndex(entity_id);
  if (slot >= m_caster_index_by_entity.size()) {
    return;
  }
  const uint32_t index = m_caster_index_by_entity[slot];
  if (index == ~0u || index >= m_instance_cpu.size() ||
      m_instance_cpu[index].pad0 != entity_id) {
    return;
  }
  m_instance_cpu[index].world = model;
  m_caster_instances_dirty = true;
  m_static_casters_patched = true;
}

void MeshShadowSystem::patchCasterWorldsBatch(const RenderPosePatch* patches,
                                              size_t count) {
  if (patches == nullptr || count == 0u) {
    return;
  }
  if (m_vsm_enabled && m_mesh_shaders) {
    for (size_t k = 0u; k < count; ++k) {
      if (isValid(patches[k].entity_id)) {
        m_static_casters_patched = true;
        return;
      }
    }
    return;
  }
  bool any_changed = false;
  for (size_t k = 0u; k < count; ++k) {
    const EntityId entity_id = patches[k].entity_id;
    if (!isValid(entity_id)) {
      continue;
    }
    const uint32_t slot = entitySlotIndex(entity_id);
    if (slot >= m_caster_index_by_entity.size()) {
      continue;
    }
    const uint32_t index = m_caster_index_by_entity[slot];
    if (index == ~0u || index >= m_instance_cpu.size() ||
        m_instance_cpu[index].pad0 != entity_id) {
      continue;
    }
    m_instance_cpu[index].world = patches[k].model;
    any_changed = true;
  }
  if (any_changed) {
    m_caster_instances_dirty = true;
    m_static_casters_patched = true;
  }
}

void MeshShadowSystem::seedCastersForHeadlessTest(const GpuDrivenDraw* draws,
                                                  uint32_t count) {
  m_instance_cpu.clear();
  m_caster_index_by_entity.clear();
  m_instance_count = count;
  m_caster_instances_dirty = false;
  if (draws == nullptr || count == 0u) {
    return;
  }
  m_instance_cpu.resize(count);
  uint32_t max_slot = 0u;
  bool any_valid = false;
  for (uint32_t i = 0u; i < count; ++i) {
    GpuDrivenInstanceGpu inst{};
    inst.world = draws[i].model;
    inst.normal_matrix =
        glm::inverseTranspose(glm::mat4(glm::mat3(draws[i].model)));
    inst.pad0 = draws[i].entity_id;
    m_instance_cpu[i] = inst;
    if (isValid(draws[i].entity_id)) {
      const uint32_t slot = entitySlotIndex(draws[i].entity_id);
      if (!any_valid || slot > max_slot) {
        max_slot = slot;
        any_valid = true;
      }
    }
  }
  if (any_valid) {
    m_caster_index_by_entity.assign(static_cast<size_t>(max_slot) + 1u, ~0u);
    for (uint32_t i = 0u; i < count; ++i) {
      if (isValid(draws[i].entity_id)) {
        const uint32_t slot = entitySlotIndex(draws[i].entity_id);
        m_caster_index_by_entity[slot] = i;
      }
    }
  }
}

void MeshShadowSystem::setCasterIndexForHeadlessTest(uint32_t slot,
                                                     uint32_t caster_index) {
  if (slot >= m_caster_index_by_entity.size()) {
    m_caster_index_by_entity.resize(static_cast<size_t>(slot) + 1u, ~0u);
  }
  m_caster_index_by_entity[slot] = caster_index;
}

void MeshShadowSystem::uploadUboSlot(uint32_t slot, const void* data,
                                     VkDeviceSize size) {
  if (m_shadow_ubo == nullptr || data == nullptr) {
    return;
  }
  const VkDeviceSize offset = static_cast<VkDeviceSize>(slot) * m_ubo_stride;
  void* mapped = m_shadow_ubo->mappedPtr();
  if (mapped != nullptr) {
    std::memcpy(static_cast<uint8_t*>(mapped) + offset, data,
                static_cast<size_t>(size));
    return;
  }
  m_shadow_ubo->uploadAt(offset, data, size);
}

void MeshShadowSystem::writeBatchMeshSets() {
  if (m_mesh_sets.empty() || m_shadow_ubo == nullptr || m_instances == nullptr ||
      m_meshlets == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  const uint32_t set_base = m_record_frame * k_shadow_mesh_sets;
  const uint32_t n = eastl::min(
      static_cast<uint32_t>(m_batches.size()),
      eastl::min(k_shadow_mesh_sets,
                 static_cast<uint32_t>(m_mesh_sets.size() > set_base
                                           ? m_mesh_sets.size() - set_base
                                           : 0u)));
  VkDescriptorBufferInfo inst{};
  inst.buffer = m_instances->getBuffer();
  inst.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo meshlets{};
  meshlets.buffer = m_meshlets->getBuffer();
  meshlets.range = VK_WHOLE_SIZE;
  for (uint32_t i = 0; i < n; ++i) {
    GpuMesh* mesh = m_batches[i].mesh;
    if (mesh == nullptr || mesh->getVertexBuffer() == nullptr ||
        mesh->getMeshletVertexBuffer() == nullptr ||
        mesh->getMeshletTriangleBuffer() == nullptr) {
      continue;
    }
    VkDescriptorBufferInfo ubo_info{};
    ubo_info.buffer = m_shadow_ubo->getBuffer();
    ubo_info.range = m_ubo_stride;
    VkDescriptorBufferInfo verts{};
    verts.buffer = mesh->getVertexBuffer()->getBuffer();
    verts.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo mverts{};
    mverts.buffer = mesh->getMeshletVertexBuffer()->getBuffer();
    mverts.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo mtris{};
    mtris.buffer = mesh->getMeshletTriangleBuffer()->getBuffer();
    mtris.range = VK_WHOLE_SIZE;
    VkWriteDescriptorSet writes[6]{};
    for (uint32_t w = 0; w < 6; ++w) {
      writes[w].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[w].dstSet = m_mesh_sets[set_base + i];
      writes[w].descriptorCount = 1;
      writes[w].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    writes[0].pBufferInfo = &ubo_info;
    writes[1].dstBinding = 1;
    writes[1].pBufferInfo = &inst;
    writes[2].dstBinding = 2;
    writes[2].pBufferInfo = &meshlets;
    writes[3].dstBinding = 3;
    writes[3].pBufferInfo = &verts;
    writes[4].dstBinding = 4;
    writes[4].pBufferInfo = &mverts;
    writes[5].dstBinding = 5;
    writes[5].pBufferInfo = &mtris;
    vkUpdateDescriptorSets(device, 6, writes, 0, nullptr);
  }
}

void MeshShadowSystem::stampCameraPages() {
  for (uint32_t virt : m_stamp_virt) {
    if (virt < m_flags_cpu.size()) {
      m_flags_cpu[virt] = 0u;
    }
  }
  m_stamp_virt.clear();
  auto stamp_level = [&](const glm::vec3& world, uint32_t level) {
    uint32_t index = 0;
    if (!vsmWorldPageIndex(m_vsm_light_view, world, level, &index) ||
        index >= m_flags_cpu.size() || m_flags_cpu[index] != 0u) {
      return;
    }
    m_flags_cpu[index] = 1u;
    m_stamp_virt.push_back(index);
  };
  stamp_level(m_camera, k_vsm_first_level);
  // 7x7 around the eye at the finest level only. The old loop stamped that
  // neighborhood at every level 6–10, then the frustum grid stamped all five
  // again. A moving Play camera overflowed the 512-page pool; dropped pages
  // went fully lit or inherited a neighbor page and the shaded view flashed.
  const glm::vec3 axis_x(m_vsm_light_view[0][0], m_vsm_light_view[1][0],
                         m_vsm_light_view[2][0]);
  const glm::vec3 axis_y(m_vsm_light_view[0][1], m_vsm_light_view[1][1],
                         m_vsm_light_view[2][1]);
  {
    const float page = (2.0f * vsmClipmapRadius(k_vsm_first_level)) /
                       static_cast<float>(k_vsm_pages_per_axis);
    for (int iy = -3; iy <= 3; ++iy) {
      for (int ix = -3; ix <= 3; ++ix) {
        stamp_level(m_camera + axis_x * (page * static_cast<float>(ix)) +
                        axis_y * (page * static_cast<float>(iy)),
                    k_vsm_first_level);
      }
    }
  }
  // Coarse 9x9 so a fine stamp hole still has a last-level page. sampleVsmPages
  // falls through to that page and stays fully lit only when every covering
  // slot is 0xFFFFFFFF.
  {
    const float page = (2.0f * vsmClipmapRadius(k_vsm_last_level)) /
                       static_cast<float>(k_vsm_pages_per_axis);
    for (int iy = -4; iy <= 4; ++iy) {
      for (int ix = -4; ix <= 4; ++ix) {
        stamp_level(m_camera + axis_x * (page * static_cast<float>(ix)) +
                    axis_y * (page * static_cast<float>(iy)),
                    k_vsm_last_level);
      }
    }
  }
  // Visible frustum: march rays in world-space distance instead of fixed NDC
  // depths. With near=0.1/far=100, z_ndc=0.96 stops at ~2.4 m from the camera,
  // leaving the entire foreground (10-30 m out) unmapped at level 6 so it
  // falls straight through to the coarsest fallback level (32 m pages) and
  // creates a sharp clipmap boundary across the middle of the frame.
  const float ray_dists[] = {2.0f,  5.0f,  8.0f,  11.0f, 14.0f, 17.0f,
                             20.0f, 24.0f, 28.0f, 34.0f, 42.0f, 52.0f};
  constexpr int k_nx = 9;
  constexpr int k_ny = 7;
  for (int iy = 0; iy < k_ny; ++iy) {
    const float y = -1.0f + 2.0f * (static_cast<float>(iy) /
                                    static_cast<float>(k_ny - 1));
    for (int ix = 0; ix < k_nx; ++ix) {
      const float x = -1.0f + 2.0f * (static_cast<float>(ix) /
                                      static_cast<float>(k_nx - 1));
      const glm::vec4 near4 = m_inv_view_projection * glm::vec4(x, y, 0.0f, 1.0f);
      const glm::vec4 far4 = m_inv_view_projection * glm::vec4(x, y, 1.0f, 1.0f);
      if (std::abs(near4.w) < 1e-6f || std::abs(far4.w) < 1e-6f) {
        continue;
      }
      const glm::vec3 near_pt = glm::vec3(near4) / near4.w;
      const glm::vec3 far_pt = glm::vec3(far4) / far4.w;
      const glm::vec3 ray = far_pt - near_pt;
      const float ray_len = glm::length(ray);
      if (ray_len < 1e-4f) {
        continue;
      }
      const glm::vec3 dir = ray / ray_len;
      for (float d : ray_dists) {
        if (d > ray_len) {
          break;
        }
        const glm::vec3 world = near_pt + dir * d;
        const float dist = glm::length(world - m_camera);
        // Select clipmap level by world distance so foreground stays crisp at
        // the finest level without overflowing the physical page pool on wide
        // outdoor views.
        uint32_t level = k_vsm_first_level;
        float max_dist = 28.0f;
        while (level < k_vsm_last_level && dist > max_dist) {
          ++level;
          max_dist *= 2.0f;
        }
        stamp_level(world, level);
      }
    }
  }
}

void MeshShadowSystem::mergeGpuMarksFromStaging(uint32_t frame) {
  m_gpu_mark_count = 0;
  if (frame >= k_frames || m_page_flags_staging[frame] == nullptr ||
      m_flags_cpu.size() < k_vsm_virtual_pages) {
    return;
  }
  eastl::vector<uint32_t> gpu(k_vsm_virtual_pages, 0u);
  if (!m_page_flags_staging[frame]->download(gpu.data(), vsmPageTableBytes())) {
    return;
  }
  for (uint32_t i = 0; i < k_vsm_virtual_pages; ++i) {
    if (gpu[i] != 0u) {
      m_flags_cpu[i] = 1u;
      ++m_gpu_mark_count;
    }
  }
}

void MeshShadowSystem::barrierDepthArrayToShaderRead(VkCommandBuffer cmd,
                                                     const DepthArray& target,
                                                     uint32_t layers) {
  if (cmd == VK_NULL_HANDLE || target.image == VK_NULL_HANDLE || layers == 0) {
    return;
  }
  const uint32_t count = eastl::min(layers, target.layers);
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  barrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = target.image;
  barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
  barrier.subresourceRange.levelCount = 1;
  barrier.subresourceRange.layerCount = count;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &barrier);
}

void MeshShadowSystem::logVsmFrame() {
  const char* debug = std::getenv("BLUNDER_DEBUG_VSM");
  if (debug == nullptr || debug[0] == '\0' || debug[0] == '0') {
    return;
  }
  ++m_debug_frame;
  if (m_debug_frame > 8u && (m_debug_frame % 120u) != 0u) {
    return;
  }
  auto probe = [&](const glm::vec3& world, uint32_t* virt, uint32_t* slot,
                   float* clip_z) {
    *virt = k_vsm_unmarked_page;
    *slot = k_vsm_unmarked_page;
    *clip_z = -1.0f;
    const glm::vec3 light_pos = vsmWorldToLight(m_vsm_light_view, world);
    *clip_z = vsmLightSpaceClipDepth(light_pos.z);
    for (uint32_t level = k_vsm_first_level; level <= k_vsm_last_level; ++level) {
      uint32_t page_x = 0;
      uint32_t page_y = 0;
      glm::vec2 uv(0.0f);
      if (!vsmLightToPage(light_pos, level, page_x, page_y, uv)) {
        continue;
      }
      const uint32_t index = vsmVirtualPageIndex(level, page_x, page_y);
      if (index < m_page_table_cpu.size() &&
          m_page_table_cpu[index] != k_vsm_unmarked_page) {
        *virt = index;
        *slot = m_page_table_cpu[index];
        return;
      }
    }
  };
  uint32_t floor_virt = k_vsm_unmarked_page;
  uint32_t floor_slot = k_vsm_unmarked_page;
  float floor_z = -1.0f;
  uint32_t mid_virt = k_vsm_unmarked_page;
  uint32_t mid_slot = k_vsm_unmarked_page;
  float mid_z = -1.0f;
  probe(glm::vec3(0.0f, 0.0f, 0.0f), &floor_virt, &floor_slot, &floor_z);
  probe(glm::vec3(0.0f, -4.0f, 0.0f), &mid_virt, &mid_slot, &mid_z);
  LOG_INFO(
      "[MeshShadowSystem] frame={} vsm={} dir={} batches={} casters={} "
      "uniqueMeshlets={} marked={} "
      "gpuMarks={} overflow={} redraw={} light=({:.3f},{:.3f},{:.3f}) cam=({:.3f},{:.3f},"
      "{:.3f}) floorVirt={} floorSlot={} floorZ={:.4f} midVirt={} midSlot={} "
      "midZ={:.4f}",
      m_debug_frame, m_vsm_enabled ? 1 : 0, isValid(m_local.directional) ? 1 : 0,
      static_cast<uint32_t>(m_batches.size()), m_instance_count, m_meshlet_count,
      m_marked_count, m_gpu_mark_count, m_overflow, static_cast<uint32_t>(m_redraw_pages.size()),
      m_light_dir.x,
      m_light_dir.y, m_light_dir.z, m_camera.x, m_camera.y, m_camera.z, floor_virt,
      floor_slot, floor_z, mid_virt, mid_slot, mid_z);
}

void MeshShadowSystem::compactCpuFlags() {
  eastl::vector<VsmMarkedPageKey> marked;
  marked.reserve(m_stamp_virt.size());
  for (uint32_t virt : m_stamp_virt) {
    if (virt >= k_vsm_virtual_pages) {
      continue;
    }
    const uint32_t local = virt % k_vsm_pages_per_level;
    const uint32_t level = k_vsm_first_level + virt / k_vsm_pages_per_level;
    const uint32_t page_x = local % k_vsm_pages_per_axis;
    const uint32_t page_y = local / k_vsm_pages_per_axis;
    const VsmPageKey abs_key =
        vsmAbsolutePageKey(m_vsm_snap_xy, level, page_x, page_y);
    VsmMarkedPageKey key{};
    key.virt = virt;
    key.abs_x = abs_key.abs_x;
    key.abs_y = abs_key.abs_y;
    key.level = abs_key.level;
    marked.push_back(key);
  }
  if (m_vsm_cache_slots.size() != m_physical_capacity) {
    m_vsm_cache_slots.assign(m_physical_capacity, VsmCacheSlot{});
  }
  eastl::vector<uint32_t> redraw(m_physical_capacity, 0u);
  const VsmCacheResult cache = vsmRetainCachedPages(
      marked.data(), static_cast<uint32_t>(marked.size()), m_page_table_cpu.data(),
      m_vsm_cache_slots.data(), m_physical_capacity, m_physical_to_virtual.data(),
      redraw.data(), m_physical_capacity,       m_vsm_drop_cache, m_vsm_invalidate_content,
      m_vsm_epoch, k_vsm_reuse_delay_frames);
  m_marked_count = cache.assigned;
  m_overflow = cache.overflow;
  const bool allow_budget = m_vsm_epoch > 0u;
  std::vector<uint32_t> budgeted_redraw;
  const bool budget_unmapped = vsmSelectBudgetedStaticRedraws(
      m_vsm_cache_slots.data(), m_physical_capacity, m_page_table_cpu.data(),
      m_page_table_cpu.size(), allow_budget, k_vsm_max_static_redraws_per_frame,
      budgeted_redraw);
  m_redraw_pages.assign(budgeted_redraw.data(),
                        budgeted_redraw.data() + budgeted_redraw.size());
  if (cache.table_changed || budget_unmapped || cache.redraw_count > 0u ||
      m_vsm_drop_cache || m_vsm_invalidate_content ||
      !budgeted_redraw.empty() || m_vsm_epoch == 0u) {
    ++m_page_table_version;
  }
  m_vsm_drop_cache = false;
  m_vsm_invalidate_content = false;
  ++m_vsm_epoch;
  if (m_page_table[m_record_frame] != nullptr &&
      m_page_table_uploaded_version[m_record_frame] != m_page_table_version) {
    m_page_table[m_record_frame]->upload(m_page_table_cpu.data(),
                                         vsmPageTableBytes());
    m_page_table_uploaded_version[m_record_frame] = m_page_table_version;
  }
  if (m_overflow > 0 && !m_logged_page_overflow) {
    LOG_WARN("[MeshShadowSystem] VSM page pool overflow dropped {} pages",
             m_overflow);
    m_logged_page_overflow = true;
  }
}

void MeshShadowSystem::beginFrame(const ForwardFrameState& frame_state,
                                  const GpuDrivenDraw* gpu_draws,
                                  uint32_t gpu_draw_count, uint32_t frame_index) {
  m_record_frame = frame_index % k_frames;
  if (!frame_state.scene_static) {
    m_local = {};
    if (frame_state.lighting_scene != nullptr) {
      m_local = pickLocalShadowCasters(*frame_state.lighting_scene);
    } else if (isValid(frame_state.shadow_caster_id)) {
      m_local.directional = frame_state.shadow_caster_id;
    }
    m_light_dir = glm::vec3(0.45f, 0.7f, 0.55f);
    if (frame_state.lighting_scene != nullptr && isValid(m_local.directional)) {
      const Vec3 emit = lightWorldEmit(
          frame_state.lighting_scene->getWorldMatrix(m_local.directional));
      m_light_dir = lightShadingL(LightType::directional, emit, Vec3(0.0f), Vec3(0.0f));
    }
    if (frame_state.lighting_scene != nullptr) {
      // Spot far plane is the metre-authored range measured in world units.
      const float world_per_metre =
          sceneWorldUnitsPerMetre(*frame_state.lighting_scene);
      for (uint32_t i = 0; i < m_local.spot_count; ++i) {
        const EntityId id = m_local.spots[i];
        const LightComponent* light = frame_state.lighting_scene->getLight(id);
        if (light == nullptr) {
          continue;
        }
        const Mat4 world = frame_state.lighting_scene->getWorldMatrix(id);
        m_spot_vp[i] = makeSpotViewProjection(Vec3(world[3]), lightWorldEmit(world),
                                              light->outer_cone_degrees,
                                              light->range * world_per_metre);
      }
    }
  }
  m_camera = frame_state.camera_position;
  m_inv_view_projection =
      glm::inverse(frame_state.projection * frame_state.view);
  const uint32_t prev_caster_draw_count = m_last_caster_draw_count;
  const bool prev_casters_ready = m_casters_ready;
  const bool prev_casters_patched = m_static_casters_patched;
  m_static_casters_patched = false;
  uploadCasters(gpu_draws, gpu_draw_count, frame_state.scene_static);
  {
    const glm::vec3 delta = m_light_dir - m_cached_light_dir;
    const bool light_changed = !m_shadow_content_valid ||
                               (delta.x * delta.x + delta.y * delta.y +
                                delta.z * delta.z) > 1.0e-6f;
    const bool fast_static_skip = frame_state.scene_static &&
                                  prev_casters_ready &&
                                  gpu_draw_count == prev_caster_draw_count &&
                                  m_shadow_content_valid &&
                                  !prev_casters_patched;
    bool content_changed = !m_shadow_content_valid;
    if (m_vsm_enabled && m_mesh_shaders) {
      if (!fast_static_skip) {
        const uint64_t hash =
            gpuDrawsContentHash(m_light_dir, gpu_draws, gpu_draw_count);
        content_changed = !m_shadow_content_valid || !prev_casters_ready ||
                          gpu_draw_count != prev_caster_draw_count ||
                          prev_casters_patched || hash != m_shadow_content_hash;
        m_shadow_content_hash = hash;
      } else {
        content_changed = false;
      }
    } else if (!fast_static_skip) {
      const uint64_t hash = shadowContentHash(m_light_dir, m_casters);
      content_changed = !m_shadow_content_valid || prev_casters_patched ||
                        hash != m_shadow_content_hash;
      m_shadow_content_hash = hash;
    } else {
      content_changed = false;
    }
    m_vsm_drop_cache = light_changed;
    m_vsm_invalidate_content = content_changed && !light_changed;
    m_cached_light_dir = m_light_dir;
    m_shadow_content_valid = true;
    const glm::vec3 shine = -m_light_dir;
    if (!light_changed && m_vsm_snap_valid &&
        vsmKeepSnap(m_vsm_snap_xy, shine, m_camera)) {
      // Keep the previous light view so cached pages stay aligned.
    } else {
      m_vsm_light_view =
          makeVsmLightViewSnapped(shine, m_camera, &m_vsm_snap_xy);
      m_vsm_snap_valid = true;
    }
  }
  if (m_vsm_enabled && isValid(m_local.directional)) {
    stampCameraPages();
    if (k_vsm_gpu_page_mark) {
      mergeGpuMarksFromStaging(m_record_frame);
    } else {
      m_gpu_mark_count = 0;
    }
    compactCpuFlags();
  } else {
    m_marked_count = 0;
  }
  logVsmFrame();
  logDrops();
}

void MeshShadowSystem::logDrops() {
  if (m_local.point_dropped > 0 && !m_logged_point_drop) {
    LOG_WARN(
        "[MeshShadowSystem] dropped {} shadowing Point lights (cap {})",
        m_local.point_dropped, k_max_point_shadow_maps);
    m_logged_point_drop = true;
  }
  if (m_local.spot_dropped > 0 && !m_logged_spot_drop) {
    LOG_WARN("[MeshShadowSystem] dropped {} shadowing Spot lights (cap {})",
             m_local.spot_dropped, k_max_spot_shadow_maps);
    m_logged_spot_drop = true;
  }
}

void MeshShadowSystem::fillLinkIds(const LightComponent* light,
                                   ShadowMeshUniformCpu& ubo) const {
  ubo.link_count_pad = glm::uvec4(0);
  std::memset(ubo.link_ids, 0, sizeof(ubo.link_ids));
  if (light == nullptr || light->linking.empty()) {
    return;
  }
  const uint32_t n = static_cast<uint32_t>(
      eastl::min<size_t>(light->linking.size(), 16u));
  ubo.link_count_pad.x = n;
  for (uint32_t i = 0; i < n; ++i) {
    ubo.link_ids[i] = light->linking[i];
  }
}

void MeshShadowSystem::writeCulledMeshSets(GpuDrivenRenderer* gpu_driven) {
  if (gpu_driven == nullptr || m_mesh_sets.empty() || m_shadow_ubo == nullptr) {
    return;
  }
  const VkBuffer instances = gpu_driven->gpuInstanceBuffer(m_record_frame);
  const VkBuffer meshlets = gpu_driven->gpuMeshletBuffer(m_record_frame);
  const VkBuffer commands = gpu_driven->shadowIndirectCommands(m_record_frame);
  const VkBuffer compact = gpu_driven->shadowCompactIds(m_record_frame);
  if (instances == VK_NULL_HANDLE || meshlets == VK_NULL_HANDLE ||
      commands == VK_NULL_HANDLE || compact == VK_NULL_HANDLE) {
    return;
  }
  VkDevice device = m_context->getDevice();
  const uint32_t set_base = m_record_frame * k_shadow_mesh_sets;
  const uint32_t available =
      m_mesh_sets.size() > set_base
          ? static_cast<uint32_t>(m_mesh_sets.size() - set_base)
          : 0u;
  const uint32_t n = eastl::min(gpu_driven->meshBatchCount(),
                                eastl::min(k_shadow_mesh_sets, available));
  VkDescriptorBufferInfo inst{};
  inst.buffer = instances;
  inst.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo compact_info{};
  compact_info.buffer = compact;
  compact_info.range = VK_WHOLE_SIZE;
  for (uint32_t i = 0; i < n; ++i) {
    GpuDrivenRenderer::MeshBatchView batch{};
    if (!gpu_driven->copyMeshBatch(i, batch) || batch.mesh == nullptr ||
        batch.mesh->getVertexBuffer() == nullptr ||
        batch.mesh->getMeshletVertexBuffer() == nullptr ||
        batch.mesh->getMeshletTriangleBuffer() == nullptr ||
        m_mesh_sets[set_base + i] == VK_NULL_HANDLE) {
      continue;
    }
    VkDescriptorBufferInfo ubo_info{};
    ubo_info.buffer = m_shadow_ubo->getBuffer();
    ubo_info.range = m_ubo_stride;
    VkDescriptorBufferInfo meshlet_info{};
    meshlet_info.buffer = meshlets;
    meshlet_info.offset = static_cast<VkDeviceSize>(batch.expanded_first) *
                          sizeof(GpuDrivenMeshletGpu);
    meshlet_info.range = static_cast<VkDeviceSize>(batch.meshlet_count) *
                         sizeof(GpuDrivenMeshletGpu);
    VkDescriptorBufferInfo verts{};
    verts.buffer = batch.mesh->getVertexBuffer()->getBuffer();
    verts.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo mverts{};
    mverts.buffer = batch.mesh->getMeshletVertexBuffer()->getBuffer();
    mverts.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo mtris{};
    mtris.buffer = batch.mesh->getMeshletTriangleBuffer()->getBuffer();
    mtris.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo command_info{};
    command_info.buffer = commands;
    command_info.offset = static_cast<VkDeviceSize>(batch.meshlet_first) *
                          sizeof(DrawIndexedIndirectCommand);
    command_info.range = static_cast<VkDeviceSize>(batch.meshlet_count) *
                         sizeof(DrawIndexedIndirectCommand);
    VkWriteDescriptorSet writes[8]{};
    for (uint32_t w = 0; w < 8; ++w) {
      writes[w].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[w].dstSet = m_mesh_sets[set_base + i];
      writes[w].descriptorCount = 1;
      writes[w].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    writes[0].pBufferInfo = &ubo_info;
    writes[1].dstBinding = 1;
    writes[1].pBufferInfo = &inst;
    writes[2].dstBinding = 2;
    writes[2].pBufferInfo = &meshlet_info;
    writes[3].dstBinding = 3;
    writes[3].pBufferInfo = &verts;
    writes[4].dstBinding = 4;
    writes[4].pBufferInfo = &mverts;
    writes[5].dstBinding = 5;
    writes[5].pBufferInfo = &mtris;
    writes[6].dstBinding = 6;
    writes[6].pBufferInfo = &command_info;
    writes[7].dstBinding = 7;
    writes[7].pBufferInfo = &compact_info;
    vkUpdateDescriptorSets(device, 8, writes, 0, nullptr);
  }
}

namespace {

bool opaqueDrawOverlapsOrthoPage(const glm::mat4& view_proj,
                                 const ForwardOpaqueDraw& draw,
                                 float world_per_metre) {
  if (draw.has_world_bounds) {
    return vsmOrthoPageOverlapsAabb(view_proj, draw.world_bounds_min,
                                    draw.world_bounds_max);
  }
  // GLM is column-major: row 3 is [0][3], [1][3], [2][3], [3][3].
  const bool is_ortho =
      std::fabs(view_proj[3][3] - 1.0f) < 1e-4f &&
      std::fabs(view_proj[0][3]) < 1e-4f &&
      std::fabs(view_proj[1][3]) < 1e-4f &&
      std::fabs(view_proj[2][3]) < 1e-4f;
  if (!is_ortho) {
    return true;
  }
  const float sx = glm::length(glm::vec3(draw.model[0]));
  const float sy = glm::length(glm::vec3(draw.model[1]));
  const float sz = glm::length(glm::vec3(draw.model[2]));
  const float max_scale = std::max({sx, sy, sz, 1.0f});
  const float radius = 8.0f * max_scale * std::max(world_per_metre, 1.0f);
  const glm::vec4 clip = view_proj * glm::vec4(glm::vec3(draw.model[3]), 1.0f);
  const float rx = radius * (std::fabs(view_proj[0][0]) +
                             std::fabs(view_proj[1][0]) +
                             std::fabs(view_proj[2][0]));
  const float ry = radius * (std::fabs(view_proj[0][1]) +
                             std::fabs(view_proj[1][1]) +
                             std::fabs(view_proj[2][1]));
  return clip.x + rx >= -1.0f && clip.x - rx <= 1.0f &&
         clip.y + ry >= -1.0f && clip.y - ry <= 1.0f;
}

bool sameModelMatrix(const glm::mat4& a, const glm::mat4& b) {
  return std::memcmp(&a, &b, sizeof(glm::mat4)) == 0;
}

}  // namespace

void MeshShadowSystem::drawOpaqueShadowDraws(
    VkCommandBuffer cmd, const glm::mat4& view_proj,
    const ForwardOpaqueDraw* opaque_draws, uint32_t opaque_draw_count,
    const uint32_t* draw_palette_slots, const LightComponent* light) {
  if (opaque_draws == nullptr || opaque_draw_count == 0) {
    return;
  }
  const VkDescriptorSet opaque_set = m_opaque_vs_sets[m_record_frame];
  const VkDescriptorSet skinned_set = m_skinned_vs_sets[m_record_frame];
  const bool can_opaque =
      m_opaque_vs_pipeline != VK_NULL_HANDLE && opaque_set != VK_NULL_HANDLE;
  const bool can_skinned =
      m_skinned_vs_pipeline != VK_NULL_HANDLE && skinned_set != VK_NULL_HANDLE;
  if (!can_opaque && !can_skinned) {
    return;
  }

  uint32_t bound_kind = 0u;  // 0 none, 1 opaque, 2 skinned
  for (uint32_t i = 0; i < opaque_draw_count; ++i) {
    const ForwardOpaqueDraw& draw = opaque_draws[i];
    if (!opaqueDrawIsShadowCaster(draw, light)) {
      continue;
    }
    if (!opaqueDrawOverlapsOrthoPage(view_proj, draw, m_world_per_metre)) {
      continue;
    }
    const bool gpu_skinned = !draw.gpu_bone_palette.empty();
    if (gpu_skinned) {
      if (!can_skinned || draw_palette_slots == nullptr ||
          draw_palette_slots[i] == UINT32_MAX) {
        continue;
      }
    } else if (!can_opaque) {
      continue;
    }
    if (m_ubo_cursor >= shadowUboFrameEnd(m_record_frame)) {
      if (!m_logged_ubo_overflow) {
        LOG_WARN("[MeshShadowSystem] shadow UBO slots exhausted");
        m_logged_ubo_overflow = true;
      }
      return;
    }
    ShadowVsUniformCpu ubo{};
    ubo.model = draw.model;
    ubo.light_view = glm::mat4(1.0f);
    ubo.light_projection = view_proj;
    const uint32_t slot = m_ubo_cursor++;
    uploadUboSlot(slot, &ubo, sizeof(ubo));
    const uint32_t ubo_offset = slot * m_ubo_stride;

    if (gpu_skinned) {
      if (bound_kind != 2u) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          m_skinned_vs_pipeline);
        bound_kind = 2u;
      }
      const uint32_t dyn_offsets[2] = {
          ubo_offset, draw_palette_slots[i] * m_skinned_palette_stride};
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              m_skinned_vs_pipe_layout, 0, 1, &skinned_set, 2,
                              dyn_offsets);
    } else {
      if (bound_kind != 1u) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          m_opaque_vs_pipeline);
        bound_kind = 1u;
      }
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              m_opaque_vs_pipe_layout, 0, 1, &opaque_set, 1,
                              &ubo_offset);
    }
    VkBuffer vb = draw.vertex_buffer->getBuffer();
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &off);
    vkCmdBindIndexBuffer(cmd, draw.index_buffer->getBuffer(), 0,
                         VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, draw.index_count, 1, 0, 0, 0);
  }
}

void MeshShadowSystem::recordMeshTarget(
    VkCommandBuffer cmd, VkFramebuffer fb, VkExtent2D extent,
    const ShadowMeshUniformCpu& ubo, uint32_t layer_override,
    GpuDrivenRenderer* gpu_driven, const ForwardOpaqueDraw* opaque_draws,
    uint32_t opaque_draw_count, const uint32_t* draw_palette_slots,
    const LightComponent* light) {
  if (fb == VK_NULL_HANDLE) {
    return;
  }
  const bool use_indexed_shadow =
      gpu_driven != nullptr && gpu_driven->canUseShadowIndexedPage();
  const bool has_static =
      gpu_driven != nullptr && gpu_driven->meshBatchCount() > 0 &&
      gpu_driven->cullShadowView(cmd, m_record_frame, ubo.view_projection,
                                 ubo.link_ids, ubo.link_count_pad.x,
                                 /*pack_mesh_tasks=*/!use_indexed_shadow);
  const bool has_opaque = opaque_draws != nullptr && opaque_draw_count > 0;
  if (!has_static && !has_opaque) {
    return;
  }
  const bool indexed =
      has_static && use_indexed_shadow &&
      gpu_driven->prepareShadowIndexedPage(cmd, m_record_frame,
                                           ubo.view_projection);
  const bool mesh_tasks = has_static && !indexed &&
                          m_mesh_pipeline != VK_NULL_HANDLE &&
                          !m_mesh_sets.empty() &&
                          m_context->cmdDrawMeshTasksEXT() != nullptr;
  uint32_t dyn = 0;
  if (mesh_tasks) {
    if (m_ubo_cursor >= shadowUboFrameEnd(m_record_frame)) {
      if (!m_logged_ubo_overflow) {
        LOG_WARN("[MeshShadowSystem] shadow UBO slots exhausted");
        m_logged_ubo_overflow = true;
      }
      return;
    }
    ShadowMeshUniformCpu page = ubo;
    page.layer = layer_override;
    const uint32_t slot = m_ubo_cursor++;
    uploadUboSlot(slot, &page, sizeof(page));
    dyn = slot * m_ubo_stride;
  } else {
    (void)layer_override;
  }

  VkClearValue clear{};
  clear.depthStencil = {1.0f, 0};
  VkRenderPassBeginInfo begin{};
  begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  begin.renderPass = m_depth_pass;
  begin.framebuffer = fb;
  begin.renderArea.extent = extent;
  begin.clearValueCount = 1;
  begin.pClearValues = &clear;
  vkCmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
  VkViewport vp{};
  vp.width = static_cast<float>(extent.width);
  vp.height = static_cast<float>(extent.height);
  vp.maxDepth = 1.0f;
  VkRect2D scissor{};
  scissor.extent = extent;
  vkCmdSetViewport(cmd, 0, 1, &vp);
  vkCmdSetScissor(cmd, 0, 1, &scissor);
  if (indexed) {
    gpu_driven->recordShadowIndexedPage(cmd, m_record_frame);
  } else if (mesh_tasks) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_mesh_pipeline);

    const uint32_t set_base = m_record_frame * k_shadow_mesh_sets;
    const uint32_t available =
        m_mesh_sets.size() > set_base
            ? static_cast<uint32_t>(m_mesh_sets.size() - set_base)
            : 0u;
    const uint32_t n = eastl::min(gpu_driven->meshBatchCount(),
                                  eastl::min(k_shadow_mesh_sets, available));
    for (uint32_t i = 0; i < n; ++i) {
      GpuDrivenRenderer::MeshBatchView batch{};
      if (!gpu_driven->copyMeshBatch(i, batch) || batch.mesh == nullptr ||
          batch.mesh->getVertexBuffer() == nullptr ||
          batch.mesh->getMeshletVertexBuffer() == nullptr ||
          batch.mesh->getMeshletTriangleBuffer() == nullptr ||
          m_mesh_sets[set_base + i] == VK_NULL_HANDLE) {
        continue;
      }
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_mesh_pipe_layout,
                              0, 1, &m_mesh_sets[set_base + i], 1, &dyn);
      VkDescriptorSet bindless_set = m_context->bindlessTextureTable().descriptorSet();
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_mesh_pipe_layout,
                              1, 1, &bindless_set, 0, nullptr);
      gpu_driven->recordShadowMeshTaskDraw(cmd, m_record_frame, i, batch.meshlet_count);
    }
  }
  if (has_opaque) {
    drawOpaqueShadowDraws(cmd, ubo.view_projection, opaque_draws,
                          opaque_draw_count, draw_palette_slots, light);
  }
  vkCmdEndRenderPass(cmd);
}

void MeshShadowSystem::recordVsTarget(
    VkCommandBuffer cmd, VkFramebuffer fb, VkExtent2D extent,
    const glm::mat4& view_proj, const ForwardOpaqueDraw* opaque_draws,
    uint32_t opaque_draw_count, const uint32_t* draw_palette_slots,
    const LightComponent* light, uint32_t) {
  if (m_opaque_vs_pipeline == nullptr || fb == VK_NULL_HANDLE ||
      m_opaque_vs_sets[m_record_frame] == VK_NULL_HANDLE) {
    return;
  }
  VkClearValue clear{};
  clear.depthStencil = {1.0f, 0};
  VkRenderPassBeginInfo begin{};
  begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  begin.renderPass = m_depth_pass;
  begin.framebuffer = fb;
  begin.renderArea.extent = extent;
  begin.clearValueCount = 1;
  begin.pClearValues = &clear;
  vkCmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
  VkViewport vp{};
  vp.width = static_cast<float>(extent.width);
  vp.height = static_cast<float>(extent.height);
  vp.maxDepth = 1.0f;
  VkRect2D scissor{};
  scissor.extent = extent;
  vkCmdSetViewport(cmd, 0, 1, &vp);
  vkCmdSetScissor(cmd, 0, 1, &scissor);
  VkDescriptorSet opaque_set = m_opaque_vs_sets[m_record_frame];
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_opaque_vs_pipeline);
  for (const MeshShadowCasterDraw& caster : m_casters) {
    if (caster.draw == nullptr || caster.draw->gpu_mesh == nullptr) {
      continue;
    }
    GpuMesh* mesh = caster.draw->gpu_mesh;
    if (mesh->getVertexBuffer() == nullptr || mesh->getIndexBuffer() == nullptr) {
      continue;
    }
    if (m_ubo_cursor >= shadowUboFrameEnd(m_record_frame)) {
      continue;
    }
    ShadowVsUniformCpu ubo{};
    ubo.model = caster.draw->model;
    ubo.light_view = glm::mat4(1.0f);
    ubo.light_projection = view_proj;
    const uint32_t slot = m_ubo_cursor++;
    uploadUboSlot(slot, &ubo, sizeof(ubo));
    const uint32_t ubo_offset = slot * m_ubo_stride;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            m_opaque_vs_pipe_layout, 0, 1, &opaque_set, 1,
                            &ubo_offset);
    VkBuffer vb = mesh->getVertexBuffer()->getBuffer();
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &off);
    vkCmdBindIndexBuffer(cmd, mesh->getIndexBuffer()->getBuffer(), 0,
                         VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, mesh->getIndexCount(), 1, 0, 0, 0);
  }
  drawOpaqueShadowDraws(cmd, view_proj, opaque_draws, opaque_draw_count,
                        draw_palette_slots, light);
  vkCmdEndRenderPass(cmd);
}

void MeshShadowSystem::recordPageMark(VkCommandBuffer cmd, VkImageView depth_view,
                                      VkImage depth_image, uint32_t width,
                                      uint32_t height,
                                      const glm::mat4& inv_view_projection,
                                      uint32_t frame_index) {
  if (!k_vsm_gpu_page_mark) {
    return;
  }
  const uint32_t frame = frame_index % k_frames;
  if (!m_vsm_enabled || m_mark_pipeline == VK_NULL_HANDLE ||
      depth_view == VK_NULL_HANDLE || m_mark_sets[frame] == VK_NULL_HANDLE ||
      m_mark_ubos[frame] == nullptr || m_page_flags_gpu[frame] == nullptr) {
    return;
  }
  if (depth_image != VK_NULL_HANDLE) {
    VkImageMemoryBarrier depth_ready{};
    depth_ready.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    depth_ready.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depth_ready.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    depth_ready.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depth_ready.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depth_ready.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depth_ready.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depth_ready.image = depth_image;
    depth_ready.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    depth_ready.subresourceRange.levelCount = 1;
    depth_ready.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &depth_ready);
  }

  struct MarkUbo {
    glm::mat4 inv_view_projection;
    glm::mat4 light_view;
    glm::vec4 origin_levels;
    glm::vec4 vsm_params;
    glm::vec4 depth_size;
  } ubo{};
  ubo.inv_view_projection = inv_view_projection;
  ubo.light_view = m_vsm_light_view;
  ubo.origin_levels = glm::vec4(m_camera, static_cast<float>(k_vsm_first_level));
  ubo.vsm_params = glm::vec4(static_cast<float>(k_vsm_last_level),
                             static_cast<float>(k_vsm_pages_per_axis), 0.0f, 1.0f);
  ubo.depth_size = glm::vec4(static_cast<float>(width), static_cast<float>(height),
                             0.0f, 0.0f);
  m_mark_ubos[frame]->upload(&ubo, sizeof(ubo));

  vkCmdFillBuffer(cmd, m_page_flags_gpu[frame]->getBuffer(), 0,
                  vsmPageTableBytes(), 0);
  VkBufferMemoryBarrier fill_ready{};
  fill_ready.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  fill_ready.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  fill_ready.dstAccessMask =
      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
  fill_ready.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  fill_ready.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  fill_ready.buffer = m_page_flags_gpu[frame]->getBuffer();
  fill_ready.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 1,
                       &fill_ready, 0, nullptr);

  VkDescriptorBufferInfo ubo_info{};
  ubo_info.buffer = m_mark_ubos[frame]->getBuffer();
  ubo_info.range = sizeof(ubo);
  VkDescriptorImageInfo depth{};
  depth.imageView = depth_view;
  depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  VkDescriptorBufferInfo flags{};
  flags.buffer = m_page_flags_gpu[frame]->getBuffer();
  flags.range = VK_WHOLE_SIZE;
  VkWriteDescriptorSet writes[3]{};
  for (auto& w : writes) {
    w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    w.dstSet = m_mark_sets[frame];
    w.descriptorCount = 1;
  }
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].pBufferInfo = &ubo_info;
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[1].pImageInfo = &depth;
  writes[2].dstBinding = 2;
  writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[2].pBufferInfo = &flags;
  vkUpdateDescriptorSets(m_context->getDevice(), 3, writes, 0, nullptr);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_mark_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_mark_pipe_layout, 0,
                          1, &m_mark_sets[frame], 0, nullptr);
  vkCmdDispatch(cmd, (width + 7u) / 8u, (height + 7u) / 8u, 1);

  VkBufferMemoryBarrier flags_done = fill_ready;
  flags_done.srcAccessMask =
      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
  flags_done.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1,
                       &flags_done, 0, nullptr);
  if (m_page_flags_staging[frame] != nullptr) {
    VkBufferCopy copy{};
    copy.size = vsmPageTableBytes();
    vkCmdCopyBuffer(cmd, m_page_flags_gpu[frame]->getBuffer(),
                    m_page_flags_staging[frame]->getBuffer(), 1, &copy);
    VkBufferMemoryBarrier to_host{};
    to_host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    to_host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    to_host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    to_host.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_host.buffer = m_page_flags_staging[frame]->getBuffer();
    to_host.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &to_host,
                         0, nullptr);
  }
  if (depth_image != VK_NULL_HANDLE) {
    VkImageMemoryBarrier depth_release{};
    depth_release.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    depth_release.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    depth_release.dstAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depth_release.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depth_release.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    depth_release.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depth_release.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    depth_release.image = depth_image;
    depth_release.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    depth_release.subresourceRange.levelCount = 1;
    depth_release.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                             VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                             VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &depth_release);
  }
}

void MeshShadowSystem::recordFill(VkCommandBuffer cmd,
                                  const ForwardFrameState& frame_state,
                                  const ForwardOpaqueDraw* opaque_draws,
                                  uint32_t opaque_draw_count, uint32_t frame_index,
                                  GpuDrivenRenderer* gpu_driven) {
  if (!frame_state.shadows_enabled) {
    return;
  }
  (void)frame_index;
  const uint32_t frame_ubo_begin = shadowUboFrameBegin(m_record_frame);
  m_ubo_cursor = frame_ubo_begin;
  if (gpu_driven != nullptr) {
    gpu_driven->resetShadowPageCull(m_record_frame);
  }
  const SceneInstance* scene = frame_state.lighting_scene;
  auto light_of = [&](EntityId id) -> const LightComponent* {
    return scene != nullptr ? scene->getLight(id) : nullptr;
  };
  if (m_local.point_count > 0u) {
    ensureLocalShadowArray(true, m_local.point_count);
  }
  if (m_local.spot_count > 0u) {
    ensureLocalShadowArray(false, m_local.spot_count);
  }
  // Single batched GPU-side execution + memory dependency ordering previous
  // frame's lighting reads before this frame's depth clears on the graphics
  // queue — eliminates the per-frame CPU waitSlot(other) pipeline stall.
  {
    VkImageMemoryBarrier pre_barriers[3]{};
    uint32_t pre_count = 0u;
    auto push_pre = [&](const DepthArray& target, uint32_t layers) {
      if (target.image == VK_NULL_HANDLE || layers == 0u) {
        return;
      }
      VkImageMemoryBarrier& b = pre_barriers[pre_count++];
      b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
      b.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
      b.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      b.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
      b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b.image = target.image;
      b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
      b.subresourceRange.levelCount = 1;
      b.subresourceRange.layerCount = eastl::min(layers, target.layers);
    };
    if (m_vsm_enabled && isValid(m_local.directional)) {
      push_pre(m_vsm, m_vsm.layers);
    }
    if (m_local.point_count > 0u) {
      push_pre(m_points, m_local.point_count * 6u);
    }
    if (m_local.spot_count > 0u) {
      push_pre(m_spots, m_local.spot_count);
    }
    if (pre_count > 0u) {
      vkCmdPipelineBarrier(
          cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
          VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
          0, 0, nullptr, 0, nullptr, pre_count, pre_barriers);
    }
  }
  const bool use_mesh = m_mesh_shaders && m_mesh_pipeline != VK_NULL_HANDLE &&
                        gpu_driven != nullptr && gpu_driven->meshBatchCount() > 0;
  if (use_mesh && !gpu_driven->canUseShadowIndexedPage()) {
    writeCulledMeshSets(gpu_driven);
  }
  const VkExtent2D page_extent{k_vsm_page_texels, k_vsm_page_texels};
  const VkExtent2D local_extent{k_local_shadow_map_size, k_local_shadow_map_size};
  const float world_per_metre =
      scene != nullptr ? sceneWorldUnitsPerMetre(*scene) : 1.0f;
  m_world_per_metre = world_per_metre;

  // Upload any GPU-skinned bone palettes once per frame (persistently mapped).
  eastl::vector<uint32_t> draw_palette_slots;
  if (opaque_draws != nullptr && opaque_draw_count > 0) {
    draw_palette_slots.assign(opaque_draw_count, UINT32_MAX);
    VulkanBuffer* pal_buf = m_skinned_palettes[m_record_frame].get();
    uint32_t pal_cursor = 0;
    uint8_t* mapped_pal =
        pal_buf != nullptr ? static_cast<uint8_t*>(pal_buf->mappedPtr())
                           : nullptr;
    if (pal_buf != nullptr && mapped_pal != nullptr) {
      for (uint32_t i = 0; i < opaque_draw_count; ++i) {
        const ForwardOpaqueDraw& draw = opaque_draws[i];
        if (draw.gpu_bone_palette.empty() ||
            draw.alpha_mode == cgltf_alpha_mode_blend ||
            draw.vertex_buffer == nullptr || draw.index_buffer == nullptr ||
            draw.index_count == 0) {
          continue;
        }
        if (pal_cursor >= k_max_skinned_shadow_draws) {
          break;
        }
        GpuSkinPaletteData palette{};
        fillShadowSkinPalette(draw.gpu_bone_palette, palette);
        const VkDeviceSize off =
            static_cast<VkDeviceSize>(pal_cursor) * m_skinned_palette_stride;
        std::memcpy(mapped_pal + off, &palette, sizeof(palette));
        draw_palette_slots[i] = pal_cursor++;
      }
      if (pal_cursor > 0u) {
        pal_buf->flushRange(
            0, static_cast<VkDeviceSize>(pal_cursor) * m_skinned_palette_stride);
      }
    }
  }

  if (m_vsm_enabled && isValid(m_local.directional)) {
    const LightComponent* dir_light = light_of(m_local.directional);
    ShadowMeshUniformCpu ubo{};
    fillLinkIds(dir_light, ubo);
    ubo.mode = 0;

    // Track VSM pages overlapped by dynamic opaque draws using tight world
    // AABBs (with PCF margin). Unskinned draws only invalidate pages when
    // their transform changes or they are newly added/removed.
    eastl::vector<uint32_t> cur_dynamic_virts;
    if (m_dynamic_virt_seen.size() < m_page_table_cpu.size()) {
      m_dynamic_virt_seen.assign(m_page_table_cpu.size(), 0u);
    }
    eastl::vector<uint32_t> pages_to_draw = m_redraw_pages;
    eastl::vector<uint8_t> page_seen(m_physical_capacity, 0u);
    for (uint32_t phys : pages_to_draw) {
      if (phys < page_seen.size()) {
        page_seen[phys] = 1u;
      }
    }
    auto enqueue_virt = [&](uint32_t virt) {
      if (virt >= m_page_table_cpu.size()) {
        return;
      }
      const uint32_t phys = m_page_table_cpu[virt];
      if (phys != k_vsm_unmarked_page && phys < page_seen.size() &&
          page_seen[phys] == 0u) {
        page_seen[phys] = 1u;
        pages_to_draw.push_back(phys);
      }
    };
    auto record_dynamic_virt = [&](uint32_t virt) {
      if (virt >= m_dynamic_virt_seen.size() || m_dynamic_virt_seen[virt] != 0u) {
        return;
      }
      m_dynamic_virt_seen[virt] = 1u;
      cur_dynamic_virts.push_back(virt);
      enqueue_virt(virt);
    };

    eastl::vector<StaticOpaqueTrack> cur_static_opaque;
    eastl::vector<uint8_t> prev_matched(m_prev_static_opaque.size(), 0u);
    if (opaque_draws != nullptr && opaque_draw_count > 0) {
      const float max_dist = 40.0f * world_per_metre;
      const float caster_radius = 2.5f * world_per_metre;
      const float aabb_margin = k_vsm_dynamic_aabb_margin_metres * world_per_metre;
      constexpr uint32_t k_max_aabb_virts = 256u;
      uint32_t aabb_virts[k_max_aabb_virts];
      auto invalidate_bounds = [&](bool has_bounds, const glm::vec3& bmin,
                                   const glm::vec3& bmax,
                                   const glm::vec3& pos, bool is_dynamic) {
        if (has_bounds) {
          const uint32_t hit_count = vsmCollectAabbPages(
              m_vsm_light_view, bmin, bmax, m_page_table_cpu.data(),
              m_page_table_cpu.size(), aabb_margin, aabb_virts,
              k_max_aabb_virts);
          for (uint32_t h = 0u; h < hit_count; ++h) {
            if (is_dynamic) {
              record_dynamic_virt(aabb_virts[h]);
            } else {
              enqueue_virt(aabb_virts[h]);
            }
          }
          return;
        }
        const glm::vec3 light_pos = vsmWorldToLight(m_vsm_light_view, pos);
        for (uint32_t level = k_vsm_first_level; level <= k_vsm_last_level;
             ++level) {
          uint32_t cx = 0;
          uint32_t cy = 0;
          glm::vec2 cuv(0.0f);
          if (!vsmLightToPage(light_pos, level, cx, cy, cuv)) {
            continue;
          }
          const float radius = vsmClipmapRadius(level);
          const float page_size =
              (2.0f * radius) / static_cast<float>(k_vsm_pages_per_axis);
          const int32_t pad = eastl::max<int32_t>(
              1, static_cast<int32_t>(std::ceil(caster_radius / page_size)));
          const int32_t min_x =
              eastl::max<int32_t>(0, static_cast<int32_t>(cx) - pad);
          const int32_t max_x = eastl::min<int32_t>(
              static_cast<int32_t>(k_vsm_pages_per_axis) - 1,
              static_cast<int32_t>(cx) + pad);
          const int32_t min_y =
              eastl::max<int32_t>(0, static_cast<int32_t>(cy) - pad);
          const int32_t max_y = eastl::min<int32_t>(
              static_cast<int32_t>(k_vsm_pages_per_axis) - 1,
              static_cast<int32_t>(cy) + pad);
          for (int32_t py = min_y; py <= max_y; ++py) {
            for (int32_t px = min_x; px <= max_x; ++px) {
              const uint32_t virt = vsmVirtualPageIndex(
                  level, static_cast<uint32_t>(px), static_cast<uint32_t>(py));
              if (virt < m_page_table_cpu.size() &&
                  m_page_table_cpu[virt] != k_vsm_unmarked_page) {
                if (is_dynamic) {
                  record_dynamic_virt(virt);
                } else {
                  enqueue_virt(virt);
                }
              }
            }
          }
        }
      };

      for (uint32_t i = 0; i < opaque_draw_count; ++i) {
        const ForwardOpaqueDraw& draw = opaque_draws[i];
        if (!opaqueDrawIsShadowCaster(draw, dir_light)) {
          continue;
        }
        const glm::vec3 world_pos(draw.model[3]);
        if (glm::length(world_pos - m_camera) > max_dist) {
          continue;
        }
        const bool is_skinned = !draw.gpu_bone_palette.empty();
        // Match unskinned opaque primitives 1-to-1 by (entity_id, vb, ib).
        if (!is_skinned && isValid(draw.entity_id)) {
          const StaticOpaqueTrack* prev = nullptr;
          for (size_t pi = 0; pi < m_prev_static_opaque.size(); ++pi) {
            if (prev_matched[pi] != 0u) {
              continue;
            }
            const StaticOpaqueTrack& t = m_prev_static_opaque[pi];
            if (t.entity_id == draw.entity_id &&
                t.vertex_buffer == draw.vertex_buffer &&
                t.index_buffer == draw.index_buffer) {
              prev_matched[pi] = 1u;
              prev = &t;
              break;
            }
          }
          if (prev != nullptr && sameModelMatrix(prev->model, draw.model)) {
            cur_static_opaque.push_back(*prev);
            continue;
          }
          // Moved: project previous world bounds against the current light
          // view and page table so camera/snap/light changes never leave ghosts.
          if (prev != nullptr) {
            invalidate_bounds(prev->has_world_bounds, prev->world_bounds_min,
                              prev->world_bounds_max, glm::vec3(prev->model[3]),
                              false);
          }
        }

        const bool is_dynamic = is_skinned || !isValid(draw.entity_id);
        invalidate_bounds(draw.has_world_bounds, draw.world_bounds_min,
                          draw.world_bounds_max, world_pos, is_dynamic);
        if (!is_dynamic) {
          StaticOpaqueTrack track{};
          track.entity_id = draw.entity_id;
          track.vertex_buffer = draw.vertex_buffer;
          track.index_buffer = draw.index_buffer;
          track.model = draw.model;
          track.world_bounds_min = draw.world_bounds_min;
          track.world_bounds_max = draw.world_bounds_max;
          track.has_world_bounds = draw.has_world_bounds;
          cur_static_opaque.push_back(track);
        }
      }
      // Clear pages vacated by unskinned opaque primitives that disappeared.
      for (size_t pi = 0; pi < m_prev_static_opaque.size(); ++pi) {
        if (prev_matched[pi] != 0u) {
          continue;
        }
        const StaticOpaqueTrack& prev = m_prev_static_opaque[pi];
        invalidate_bounds(prev.has_world_bounds, prev.world_bounds_min,
                          prev.world_bounds_max, glm::vec3(prev.model[3]),
                          false);
      }
    } else if (!m_prev_static_opaque.empty()) {
      const float caster_radius = 2.5f * world_per_metre;
      const float aabb_margin = k_vsm_dynamic_aabb_margin_metres * world_per_metre;
      constexpr uint32_t k_max_aabb_virts = 256u;
      uint32_t aabb_virts[k_max_aabb_virts];
      for (const StaticOpaqueTrack& prev : m_prev_static_opaque) {
        if (prev.has_world_bounds) {
          const uint32_t hit_count = vsmCollectAabbPages(
              m_vsm_light_view, prev.world_bounds_min, prev.world_bounds_max,
              m_page_table_cpu.data(), m_page_table_cpu.size(), aabb_margin,
              aabb_virts, k_max_aabb_virts);
          for (uint32_t h = 0u; h < hit_count; ++h) {
            enqueue_virt(aabb_virts[h]);
          }
        } else {
          const glm::vec3 light_pos =
              vsmWorldToLight(m_vsm_light_view, glm::vec3(prev.model[3]));
          for (uint32_t level = k_vsm_first_level; level <= k_vsm_last_level;
               ++level) {
            uint32_t cx = 0;
            uint32_t cy = 0;
            glm::vec2 cuv(0.0f);
            if (!vsmLightToPage(light_pos, level, cx, cy, cuv)) {
              continue;
            }
            const float radius = vsmClipmapRadius(level);
            const float page_size =
                (2.0f * radius) / static_cast<float>(k_vsm_pages_per_axis);
            const int32_t pad = eastl::max<int32_t>(
                1, static_cast<int32_t>(std::ceil(caster_radius / page_size)));
            const int32_t min_x =
                eastl::max<int32_t>(0, static_cast<int32_t>(cx) - pad);
            const int32_t max_x = eastl::min<int32_t>(
                static_cast<int32_t>(k_vsm_pages_per_axis) - 1,
                static_cast<int32_t>(cx) + pad);
            const int32_t min_y =
                eastl::max<int32_t>(0, static_cast<int32_t>(cy) - pad);
            const int32_t max_y = eastl::min<int32_t>(
                static_cast<int32_t>(k_vsm_pages_per_axis) - 1,
                static_cast<int32_t>(cy) + pad);
            for (int32_t py = min_y; py <= max_y; ++py) {
              for (int32_t px = min_x; px <= max_x; ++px) {
                const uint32_t virt = vsmVirtualPageIndex(
                    level, static_cast<uint32_t>(px), static_cast<uint32_t>(py));
                if (virt < m_page_table_cpu.size() &&
                    m_page_table_cpu[virt] != k_vsm_unmarked_page) {
                  enqueue_virt(virt);
                }
              }
            }
          }
        }
      }
    }
    m_prev_static_opaque = eastl::move(cur_static_opaque);
    for (uint32_t virt : cur_dynamic_virts) {
      m_dynamic_virt_seen[virt] = 0u;
    }
    for (uint32_t virt : m_prev_dynamic_vsm_virts) {
      enqueue_virt(virt);
    }
    m_prev_dynamic_vsm_virts = eastl::move(cur_dynamic_virts);

    for (uint32_t phys : pages_to_draw) {
      if (phys >= m_vsm.layer_fbs.size() || phys >= m_physical_to_virtual.size()) {
        continue;
      }
      const uint32_t virt = m_physical_to_virtual[phys];
      if (virt == k_vsm_unmarked_page) {
        continue;
      }
      if (phys < m_vsm_cache_slots.size()) {
        m_vsm_cache_slots[phys].dirty = 0u;
      }
      const uint32_t local = virt % k_vsm_pages_per_level;
      const uint32_t level = k_vsm_first_level + virt / k_vsm_pages_per_level;
      const uint32_t page_x = local % k_vsm_pages_per_axis;
      const uint32_t page_y = local / k_vsm_pages_per_axis;
      ubo.view_projection =
          vsmPageViewProjection(m_vsm_light_view, level, page_x, page_y);
      if (use_mesh) {
        recordMeshTarget(cmd, m_vsm.layer_fbs[phys], page_extent, ubo, phys,
                         gpu_driven, opaque_draws, opaque_draw_count,
                         draw_palette_slots.empty() ? nullptr
                                                    : draw_palette_slots.data(),
                         dir_light);
      } else if (!m_mesh_shaders) {
        recordVsTarget(cmd, m_vsm.layer_fbs[phys], page_extent, ubo.view_projection,
                       opaque_draws, opaque_draw_count,
                       draw_palette_slots.empty() ? nullptr
                                                  : draw_palette_slots.data(),
                       dir_light, m_record_frame);
      }
    }
  }

  // Cube far plane is the metre-authored range measured in world units.
  for (uint32_t p = 0; p < m_local.point_count; ++p) {
    const LightComponent* light = light_of(m_local.points[p]);
    glm::vec3 pos(0.0f);
    float range = 10.0f * world_per_metre;
    if (scene != nullptr) {
      pos = Vec3(scene->getWorldMatrix(m_local.points[p])[3]);
    }
    if (light != nullptr) {
      range = light->range * world_per_metre;
    }
    ShadowMeshUniformCpu ubo{};
    fillLinkIds(light, ubo);
    ubo.light_position_range = glm::vec4(pos, range);
    ubo.mode = 1;
    for (uint32_t face = 0; face < 6; ++face) {
      const uint32_t layer = p * 6u + face;
      if (layer >= m_points.layer_fbs.size()) {
        break;
      }
      ubo.view_projection = makePointCubeFaceViewProjection(pos, face, range);
      if (use_mesh) {
        recordMeshTarget(cmd, m_points.layer_fbs[layer], local_extent, ubo, layer,
                         gpu_driven, opaque_draws, opaque_draw_count,
                         draw_palette_slots.empty() ? nullptr
                                                    : draw_palette_slots.data(),
                         light);
      } else {
        recordVsTarget(cmd, m_points.layer_fbs[layer], local_extent,
                       ubo.view_projection, opaque_draws, opaque_draw_count,
                       draw_palette_slots.empty() ? nullptr
                                                  : draw_palette_slots.data(),
                       light, m_record_frame);
      }
    }
  }

  for (uint32_t s = 0; s < m_local.spot_count; ++s) {
    if (s >= m_spots.layer_fbs.size()) {
      break;
    }
    const LightComponent* spot_light = light_of(m_local.spots[s]);
    ShadowMeshUniformCpu ubo{};
    fillLinkIds(spot_light, ubo);
    ubo.view_projection = m_spot_vp[s];
    ubo.mode = 2;
    if (use_mesh) {
      recordMeshTarget(cmd, m_spots.layer_fbs[s], local_extent, ubo, s, gpu_driven,
                       opaque_draws, opaque_draw_count,
                       draw_palette_slots.empty() ? nullptr
                                                  : draw_palette_slots.data(),
                       spot_light);
    } else {
      recordVsTarget(cmd, m_spots.layer_fbs[s], local_extent, ubo.view_projection,
                     opaque_draws, opaque_draw_count,
                     draw_palette_slots.empty() ? nullptr
                                                : draw_palette_slots.data(),
                     spot_light, m_record_frame);
    }
  }

  flushShadowUboRange(frame_ubo_begin, m_ubo_cursor);
  if (gpu_driven != nullptr) {
    gpu_driven->flushShadowUbos(m_record_frame);
  }
  if (m_vsm_enabled && m_vsm.image != VK_NULL_HANDLE) {
    barrierDepthArrayToShaderRead(cmd, m_vsm, m_vsm.layers);
  }
  if (m_local.point_count > 0) {
    barrierDepthArrayToShaderRead(cmd, m_points, m_local.point_count * 6u);
  }
  if (m_local.spot_count > 0) {
    barrierDepthArrayToShaderRead(cmd, m_spots, m_local.spot_count);
  }
}

void MeshShadowSystem::barrierPageTable(VkCommandBuffer cmd,
                                           uint32_t frame) const {
  if (cmd == VK_NULL_HANDLE) {
    return;
  }
  const uint32_t slot = frame % k_frames;
  if (m_page_table[slot] == nullptr) {
    return;
  }
  VkBufferMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  barrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer = m_page_table[slot]->getBuffer();
  barrier.offset = 0;
  barrier.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 1,
                       &barrier, 0, nullptr);
}

void MeshShadowSystem::writeSamplingDescriptors(VkDevice device, VkDescriptorSet set,
                                                uint32_t first_binding,
                                                uint32_t frame) const {
  const uint32_t slot = frame % k_frames;
  if (set == VK_NULL_HANDLE || device == VK_NULL_HANDLE ||
      m_page_table[slot] == nullptr) {
    return;
  }
  VkDescriptorImageInfo pages{};
  pages.imageView = m_vsm.array_view != VK_NULL_HANDLE ? m_vsm.array_view
                                                       : m_dummy.array_view;
  pages.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  VkDescriptorBufferInfo table{};
  table.buffer = m_page_table[slot]->getBuffer();
  table.range = VK_WHOLE_SIZE;
  VkDescriptorImageInfo cubes{};
  cubes.imageView = m_points.cube_view != VK_NULL_HANDLE ? m_points.cube_view
                                                         : m_dummy.array_view;
  cubes.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  VkDescriptorImageInfo spots{};
  spots.imageView = m_spots.array_view != VK_NULL_HANDLE ? m_spots.array_view
                                                         : m_dummy.array_view;
  spots.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  VkWriteDescriptorSet writes[4]{};
  for (uint32_t i = 0; i < 4; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = set;
    writes[i].dstBinding = first_binding + i;
    writes[i].descriptorCount = 1;
  }
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[0].pImageInfo = &pages;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[1].pBufferInfo = &table;
  writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[2].pImageInfo = &cubes;
  writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[3].pImageInfo = &spots;
  vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
}

void MeshShadowSystem::applySamplingUniforms(ShadowSamplingUniform& sampling) const {
  sampling.vsm_origin_levels =
      glm::vec4(m_camera, static_cast<float>(k_vsm_first_level));
  sampling.vsm_params =
      glm::vec4(static_cast<float>(k_vsm_last_level),
                static_cast<float>(k_vsm_pages_per_axis),
                1.0f / static_cast<float>(k_vsm_page_texels),
                m_vsm_enabled && isValid(m_local.directional) ? 1.0f : 0.0f);
  sampling.vsm_light_view = m_vsm_light_view;
  for (uint32_t i = 0; i < k_max_spot_shadow_maps; ++i) {
    sampling.spot_view_projections[i] = m_spot_vp[i];
  }
}

}  // namespace Blunder
