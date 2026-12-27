#include "runtime/function/render/gpu_driven/gpu_driven_renderer.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#include <glm/common.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <slang.h>
#include <vk_mem_alloc.h>

#include "EASTL/algorithm.h"
#include "EASTL/sort.h"
#include "EASTL/unordered_map.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_shading.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/render_draw_table.h"
#include "runtime/function/render/gpu_driven/gpu_driven_cull.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/shadow/shadow_map_target.h"
#include "runtime/function/scene/light_eval.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/bindless_texture_table.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/render/vulkan/vulkan_shader.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/resource/asset/material_asset.h"

namespace Blunder {

namespace {

/// One slot per shadow page (and local face) recorded in a frame. Host writes
/// finish before submit, so a single shadow-cull uniform would leave every
/// dispatch reading the last page's frustum. Pages then clear to far and flash
/// fully lit. 512 VSM pages + 8 point cubes + 8 spots.
constexpr uint32_t k_shadow_cull_slots = 640u;
constexpr VkDeviceSize k_shadow_page_ubo_stride = 256u;
constexpr VkDeviceSize k_shadow_cull_stride = 512u;
static_assert(sizeof(GpuDrivenCullUniforms) <= k_shadow_cull_stride,
              "shadow cull slot must hold GpuDrivenCullUniforms");
static_assert(k_shadow_cull_stride % 256u == 0u,
              "dynamic uniform offset must be 256-aligned");

struct GpuDrivenGBufferUniformData {
  glm::mat4 model{1.0f};
  glm::mat4 view{1.0f};
  glm::mat4 projection{1.0f};
  glm::mat4 normal_matrix{1.0f};
  glm::vec4 base_color_factor{1.0f};
  glm::vec4 material_flags{0.0f};
  glm::vec4 metallic_roughness_factors{0.0f};
  glm::vec4 pbr_texture_flags{0.0f};
  glm::uvec4 bindless_texture_indices{0};
  glm::uvec4 receiver{0};
};

struct GpuDrivenShadowUniformData {
  glm::mat4 model{1.0f};
  glm::mat4 light_view{1.0f};
  glm::mat4 light_projection{1.0f};
};
static_assert(sizeof(GpuDrivenShadowUniformData) <= k_shadow_page_ubo_stride,
              "shadow page uniform must fit one ring slot");

struct HizUniformData {
  uint32_t src_width{1};
  uint32_t src_height{1};
  uint32_t dst_width{1};
  uint32_t dst_height{1};
  uint32_t src_is_depth{0};
  uint32_t pad0{0};
  uint32_t pad1{0};
  uint32_t pad2{0};
};

bool texturePathIsFoliage(const eastl::string& path) {
  return path.find("birch") != eastl::string::npos ||
         path.find("Birch") != eastl::string::npos ||
         path.find("pine") != eastl::string::npos ||
         path.find("Pine") != eastl::string::npos ||
         path.find("bush") != eastl::string::npos ||
         path.find("Bush") != eastl::string::npos ||
         path.find("tree") != eastl::string::npos ||
         path.find("Tree") != eastl::string::npos;
}

void logCpuFrustumCensus(const ForwardFrameState& frame_state,
                         const eastl::vector<GpuDrivenDraw>& draws,
                         const eastl::vector<GpuDrivenInstanceGpu>& instances,
                         const eastl::vector<GpuDrivenMeshletGpu>& meshlets) {
  static uint32_t s_logged = 0;
  if (s_logged >= 3u || draws.empty() || instances.empty()) {
    return;
  }
  ++s_logged;
  glm::vec4 planes[6]{};
  extractFrustumPlanes(frame_state.projection * frame_state.view, planes);
  uint32_t tree_inst = 0;
  uint32_t tree_pass = 0;
  uint32_t tree_fail = 0;
  uint32_t other_pass = 0;
  uint32_t other_fail = 0;
  glm::vec3 sample(0.0f);
  float sample_scale = 0.0f;
  uint32_t sample_indices = 0;
  bool have_sample = false;
  const uint32_t n = eastl::min(static_cast<uint32_t>(draws.size()),
                                static_cast<uint32_t>(instances.size()));
  for (uint32_t i = 0; i < n; ++i) {
    bool foliage = false;
    if (draws[i].material != nullptr) {
      const eastl::shared_ptr<Texture2DAsset>& albedo =
          draws[i].material->getBaseColorTextureAsset();
      if (albedo != nullptr) {
        foliage = texturePathIsFoliage(albedo->getVirtualPath());
      }
    }
    if (foliage) {
      ++tree_inst;
    }
    const glm::mat4& world = instances[i].world;
    const float max_scale = glm::max(
        glm::max(glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1]))),
        glm::length(glm::vec3(world[2])));
    if (foliage && !have_sample) {
      sample = glm::vec3(world[3]);
      sample_scale = max_scale;
      have_sample = true;
    }
    const uint32_t begin = instances[i].meshlet_offset;
    const uint32_t count = instances[i].meshlet_count;
    for (uint32_t m = 0; m < count; ++m) {
      if (begin + m >= meshlets.size()) {
        break;
      }
      const GpuDrivenMeshletGpu& meshlet = meshlets[begin + m];
      if (foliage && sample_indices == 0u) {
        sample_indices = meshlet.index_count;
      }
      const glm::vec3 center =
          glm::vec3(world * glm::vec4(glm::vec3(meshlet.sphere), 1.0f));
      const float radius = meshlet.sphere.w * glm::max(max_scale, 1.0e-6f);
      const bool pass = sphereInsideFrustum(center, radius, planes);
      if (foliage) {
        if (pass) {
          ++tree_pass;
        } else {
          ++tree_fail;
        }
      } else if (pass) {
        ++other_pass;
      } else {
        ++other_fail;
      }
    }
  }
  LOG_INFO(
      "[GpuDrivenRenderer] cpu frustum tree_inst={} tree_pass={} tree_fail={} "
      "other_pass={} other_fail={} sample=({:.2f},{:.2f},{:.2f}) scale={:.3f} "
      "indices={} cam=({:.2f},{:.2f},{:.2f})",
      tree_inst, tree_pass, tree_fail, other_pass, other_fail, sample.x, sample.y,
      sample.z, sample_scale, sample_indices, frame_state.camera_position.x,
      frame_state.camera_position.y, frame_state.camera_position.z);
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
      vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[GpuDrivenRenderer] vkCreateComputePipelines failed: {}",
              static_cast<int>(result));
  }
  return pipeline;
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
  VkBufferMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  barrier.srcAccessMask = src;
  barrier.dstAccessMask = dst;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer = buffer;
  barrier.size = VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, nullptr, 1, &barrier, 0,
                       nullptr);
}

VkBufferMemoryBarrier makeBufferBarrier(VkBuffer buffer, VkAccessFlags src,
                                        VkAccessFlags dst) {
  VkBufferMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  barrier.srcAccessMask = src;
  barrier.dstAccessMask = dst;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer = buffer;
  barrier.size = VK_WHOLE_SIZE;
  return barrier;
}

void expandAabbFromMeshletSphere(const glm::mat4& world, float max_scale,
                                 const glm::vec4& sphere, glm::vec3& io_min,
                                 glm::vec3& io_max, bool& io_has_bounds) {
  const glm::vec3 center =
      glm::vec3(world * glm::vec4(glm::vec3(sphere), 1.0f));
  const float radius = sphere.w * glm::max(max_scale, 1.0e-6f);
  const glm::vec3 bmin = center - glm::vec3(radius);
  const glm::vec3 bmax = center + glm::vec3(radius);
  if (!io_has_bounds) {
    io_min = bmin;
    io_max = bmax;
    io_has_bounds = true;
  } else {
    io_min = glm::min(io_min, bmin);
    io_max = glm::max(io_max, bmax);
  }
}

float maxMatrixScale(const glm::mat4& world) {
  return glm::max(
      glm::max(glm::length(glm::vec3(world[0])),
               glm::length(glm::vec3(world[1]))),
      glm::length(glm::vec3(world[2])));
}

uint64_t hashMix(uint64_t hash, uint64_t value) {
  hash ^= value;
  hash *= 1099511628211ull;
  return hash;
}

uint64_t hashFloatBits(uint64_t hash, float value) {
  uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  return hashMix(hash, bits);
}

uint64_t hashVec4Bits(uint64_t hash, const glm::vec4& value) {
  hash = hashFloatBits(hash, value.x);
  hash = hashFloatBits(hash, value.y);
  hash = hashFloatBits(hash, value.z);
  return hashFloatBits(hash, value.w);
}

uint64_t hashEvaluatedLights(const EvaluatedLight* lights, uint32_t count) {
  uint64_t hash = 14695981039346656037ull;
  hash = hashMix(hash, count);
  if (lights == nullptr) {
    return hash;
  }
  for (uint32_t i = 0; i < count; ++i) {
    hash = hashMix(hash, static_cast<uint32_t>(lights[i].entity_id));
    hash = hashMix(hash, static_cast<uint32_t>(lights[i].type));
    hash = hashFloatBits(hash, lights[i].color_times_intensity.x);
    hash = hashFloatBits(hash, lights[i].color_times_intensity.y);
    hash = hashFloatBits(hash, lights[i].color_times_intensity.z);
    hash = hashFloatBits(hash, lights[i].range);
  }
  return hash;
}

uint64_t hashDrawIdentity(const GpuDrivenDraw* draws, uint32_t count) {
  uint64_t hash = 14695981039346656037ull;
  hash = hashMix(hash, count);
  if (draws == nullptr) {
    return hash;
  }
  for (uint32_t i = 0; i < count; ++i) {
    const GpuDrivenDraw& draw = draws[i];
    hash = hashMix(hash, reinterpret_cast<uintptr_t>(draw.gpu_mesh));
    hash = hashMix(hash, reinterpret_cast<uintptr_t>(draw.material.get()));
    hash = hashMix(hash, reinterpret_cast<uintptr_t>(draw.base_color_texture));
    hash =
        hashMix(hash, reinterpret_cast<uintptr_t>(draw.metallic_roughness_texture));
    hash = hashMix(hash, reinterpret_cast<uintptr_t>(draw.normal_texture));
    hash = hashMix(hash, reinterpret_cast<uintptr_t>(draw.occlusion_texture));
    hash = hashMix(hash, draw.double_sided ? 1u : 0u);
    hash = hashMix(hash, static_cast<uint32_t>(draw.alpha_mode));
    hash = hashMix(hash, static_cast<uint32_t>(draw.entity_id));
    hash = hashFloatBits(hash, draw.alpha_cutoff);
    if (const MaterialAsset* material = draw.material.get()) {
      hash = hashVec4Bits(hash, material->getBaseColorFactor());
      hash = hashFloatBits(hash, material->getMetallicFactor());
      hash = hashFloatBits(hash, material->getRoughnessFactor());
      hash = hashFloatBits(hash, material->getAlphaCutoff());
      hash = hashMix(hash, static_cast<uint32_t>(material->getAlphaMode()));
      hash = hashMix(hash, material->isUnlit() ? 1u : 0u);
      hash = hashMix(hash, material->isPaperCard() ? 1u : 0u);
    }
  }
  return hash;
}

uint64_t hashDrawTransforms(const GpuDrivenDraw* draws, uint32_t count) {
  uint64_t hash = 14695981039346656037ull;
  hash = hashMix(hash, count);
  if (draws == nullptr) {
    return hash;
  }
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t* model = reinterpret_cast<const uint32_t*>(&draws[i].model);
    for (uint32_t word = 0; word < 16u; ++word) {
      hash = hashMix(hash, model[word]);
    }
  }
  return hash;
}

struct CachedMaterialPbrFields {
  glm::vec4 base_color_factor{1.0f};
  glm::vec4 metallic_roughness_factors{1.0f, 1.0f, 0.5f, 0.0f};
  glm::vec4 pbr_texture_flags{0.0f};
  glm::vec4 material_flags{0.0f};
};

void fillInstance(GpuDrivenInstanceGpu& inst, const GpuDrivenDraw& draw,
                  BindlessTextureTable* table, VulkanTexture* fallback,
                  eastl::unordered_map<uint64_t, CachedMaterialPbrFields>&
                      material_cache) {
  const MaterialAsset* material = draw.material.get();
  const cgltf_alpha_mode alpha_mode =
      material != nullptr ? material->getAlphaMode() : draw.alpha_mode;
  const float alpha_cutoff =
      material != nullptr ? material->getAlphaCutoff() : draw.alpha_cutoff;
  uint32_t cutoff_bits = 0u;
  std::memcpy(&cutoff_bits, &alpha_cutoff, sizeof(cutoff_bits));
  const uint64_t cache_key =
      (static_cast<uint64_t>(reinterpret_cast<uintptr_t>(material)) << 1u) ^
      (draw.double_sided ? 1ull : 0ull) ^
      (material == nullptr
           ? ((static_cast<uint64_t>(alpha_mode) << 40u) ^
              (static_cast<uint64_t>(cutoff_bits) << 44u))
           : 0ull);
  auto it = material_cache.find(cache_key);
  CachedMaterialPbrFields mat_fields{};
  if (it != material_cache.end()) {
    mat_fields = it->second;
  } else {
    ForwardMeshUniformData ubo{};
    applyPbrMaterialToMeshUniforms(ubo, material, alpha_mode, alpha_cutoff,
                                   draw.double_sided);
    mat_fields.base_color_factor = ubo.base_color_factor;
    mat_fields.metallic_roughness_factors = ubo.metallic_roughness_factors;
    mat_fields.pbr_texture_flags = ubo.pbr_texture_flags;
    mat_fields.material_flags = ubo.material_flags;
    material_cache.emplace(cache_key, mat_fields);
  }
  inst.world = draw.model;
  inst.normal_matrix = glm::inverseTranspose(glm::mat4(glm::mat3(draw.model)));
  auto bindless_index = [&](VulkanTexture* texture) -> uint32_t {
    if (table == nullptr || texture == nullptr || texture == fallback) {
      return BindlessTextureIndexTable::k_fallback_index;
    }
    return table->acquire(texture);
  };
  inst.bindless_texture_indices = glm::uvec4(
      bindless_index(draw.base_color_texture),
      bindless_index(draw.metallic_roughness_texture),
      bindless_index(draw.normal_texture), bindless_index(draw.occlusion_texture));
  inst.base_color_factor = mat_fields.base_color_factor;
  inst.metallic_roughness_factors = mat_fields.metallic_roughness_factors;
  inst.pbr_texture_flags = mat_fields.pbr_texture_flags;
  inst.material_flags = mat_fields.material_flags;
  // Bindless 0 is the checker fallback, not a PBR map. Keep material_flags.z
  // (roughness-only) so the shader still skips ORM B-as-metal, and do not
  // re-enable paper_rough as a tangent normal. Also clears material_flags.y
  // when albedo is still on slot 0 (pending TextureLoader).
  applyBindlessPbrMapFlags(inst.pbr_texture_flags, inst.bindless_texture_indices,
                           inst.material_flags);
  static uint32_t s_bindless_logs = 0;
  if (s_bindless_logs < 16u && draw.base_color_texture != nullptr &&
      draw.base_color_texture != fallback && draw.material != nullptr) {
    const eastl::shared_ptr<Texture2DAsset>& albedo =
        draw.material->getBaseColorTextureAsset();
    const eastl::string& tex_path =
        albedo ? albedo->getVirtualPath() : eastl::string{};
    const bool watch = tex_path.find("chocomel") != eastl::string::npos ||
                       tex_path.find("Chocomel") != eastl::string::npos ||
                       tex_path.find("snow_gen_albedo") != eastl::string::npos;
    if (watch) {
      ++s_bindless_logs;
      LOG_INFO(
          "[GpuDriven] bindless tex={} idx={} flags_y={:.0f} has_map={:.0f}",
          tex_path.c_str(), inst.bindless_texture_indices.x,
          inst.material_flags.y, mat_fields.material_flags.y);
    }
  }
  inst.receiver_id = draw.receiver_id;
  inst.flags = draw.double_sided ? k_gpu_driven_flag_two_sided : 0u;
  inst.pad0 = draw.entity_id;
}

}  // namespace

GpuDrivenRenderer::GpuDrivenRenderer() = default;

GpuDrivenRenderer::~GpuDrivenRenderer() { shutdown(); }

void GpuDrivenRenderer::initialize(VulkanContext* context, VulkanAllocator* allocator,
                                   SlangCompiler* compiler,
                                   VkRenderPass offscreen_pass,
                                   VkRenderPass shadow_pass,
                                   VkRenderPass gbuffer_pass) {
  m_context = context;
  m_allocator = allocator;
  m_compiler = compiler;
  if (m_context == nullptr || m_allocator == nullptr || m_compiler == nullptr ||
      offscreen_pass == VK_NULL_HANDLE) {
    return;
  }
  m_mesh_shaders_enabled = m_context->meshShadersEnabled();
  createBuffers();
  createPipelines(offscreen_pass, shadow_pass, gbuffer_pass);
  createDescriptors();
  createHiz(1, 1, /*allocate_full=*/false);
}

void GpuDrivenRenderer::shutdown() {
  m_hiz_effective_enabled = false;
  destroyHiz();
  destroyDescriptors();
  destroyPipelines();
  destroyBuffers();
  m_compiler = nullptr;
  m_allocator = nullptr;
  m_context = nullptr;
}

void GpuDrivenRenderer::createBuffers() {
  auto make_host_buf = [this](VkDeviceSize size, VkBufferUsageFlags usage) {
    auto buf = eastl::make_unique<VulkanBuffer>();
    buf->create(m_allocator, size, usage, VMA_MEMORY_USAGE_CPU_TO_GPU);
    return buf;
  };
  auto make_device_buf = [this](VkDeviceSize size, VkBufferUsageFlags usage) {
    auto buf = eastl::make_unique<VulkanBuffer>();
    buf->create(m_allocator, size, usage, VMA_MEMORY_USAGE_GPU_ONLY);
    return buf;
  };
  for (uint32_t i = 0; i < k_frames; ++i) {
    FrameBuffers& frame = m_frames[i];
    frame.instances =
        make_host_buf(sizeof(GpuDrivenInstanceGpu) * k_max_gpu_driven_instances,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    frame.meshlets =
        make_host_buf(sizeof(GpuDrivenMeshletGpu) * k_max_gpu_driven_meshlets,
                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    const VkBufferUsageFlags cmd_usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                         VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                         VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const VkBufferUsageFlags count_usage =
        cmd_usage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    const VkDeviceSize cmd_bytes =
        sizeof(DrawIndexedIndirectCommand) * k_max_gpu_driven_meshlets;
    frame.early_cmds = make_device_buf(cmd_bytes, cmd_usage);
    frame.late_cmds = make_device_buf(cmd_bytes, cmd_usage);
    frame.shadow_cmds = make_device_buf(cmd_bytes, cmd_usage);
    const VkDeviceSize count_bytes = sizeof(uint32_t) * k_max_mesh_batches;
    frame.early_counts = make_device_buf(count_bytes, count_usage);
    frame.late_counts = make_device_buf(count_bytes, count_usage);
    frame.shadow_counts = make_device_buf(count_bytes, count_usage);
    const VkDeviceSize mesh_task_cmd_bytes =
        sizeof(DrawMeshTasksIndirectCommand) * k_max_mesh_batches;
    frame.early_mesh_task_cmds = make_device_buf(mesh_task_cmd_bytes, cmd_usage);
    frame.late_mesh_task_cmds = make_device_buf(mesh_task_cmd_bytes, cmd_usage);
    frame.shadow_mesh_task_cmds = make_device_buf(mesh_task_cmd_bytes, cmd_usage);
    frame.early_mesh_task_draw_counts = make_device_buf(count_bytes, cmd_usage);
    frame.late_mesh_task_draw_counts = make_device_buf(count_bytes, cmd_usage);
    frame.shadow_mesh_task_draw_counts = make_device_buf(count_bytes, cmd_usage);
    frame.early_count_readback = eastl::make_unique<VulkanBuffer>();
    frame.early_count_readback->create(m_allocator, count_bytes,
                                       VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                       VMA_MEMORY_USAGE_GPU_TO_CPU);
    frame.late_count_readback = eastl::make_unique<VulkanBuffer>();
    frame.late_count_readback->create(m_allocator, count_bytes,
                                      VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                      VMA_MEMORY_USAGE_GPU_TO_CPU);
    frame.batch_bases =
        make_host_buf(count_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    frame.unique_counts =
        make_host_buf(count_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    frame.unique_firsts =
        make_host_buf(count_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    const VkDeviceSize unique_bytes =
        sizeof(uint32_t) * k_max_gpu_driven_meshlets;
    const VkBufferUsageFlags id_usage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    frame.compact_bases =
        make_host_buf(unique_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    frame.unique_batch =
        make_host_buf(unique_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    frame.unique_expanded =
        make_host_buf(unique_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    frame.early_instance_counts = make_device_buf(unique_bytes, id_usage);
    frame.late_instance_counts = make_device_buf(unique_bytes, id_usage);
    frame.shadow_instance_counts = make_device_buf(unique_bytes, id_usage);
    frame.early_compact_ids = make_device_buf(unique_bytes, id_usage);
    frame.late_compact_ids = make_device_buf(unique_bytes, id_usage);
    frame.shadow_compact_ids = make_device_buf(unique_bytes, id_usage);
    for (uint32_t v = 0; v < k_view_slots; ++v) {
      frame.cull_ubo[v] = make_host_buf(sizeof(GpuDrivenCullUniforms),
                                        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
      frame.emit_ubo[v] = make_host_buf(sizeof(GpuDrivenEmitUniforms),
                                        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
      frame.mesh_task_pack_ubo[v] = make_host_buf(
          sizeof(GpuDrivenMeshTaskPackUniforms),
          VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
      frame.gbuffer_ubo[v] = make_host_buf(sizeof(GpuDrivenGBufferUniformData),
                                           VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    }
    frame.retest_ubo = make_host_buf(sizeof(GpuDrivenHizRetestUniforms),
                                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    frame.shadow_cull_ubo = make_host_buf(
        k_shadow_cull_stride * k_shadow_cull_slots,
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    frame.shadow_cull_ubo->mapPersistent();
    frame.shadow_emit_ubo = make_host_buf(sizeof(GpuDrivenEmitUniforms),
                                          VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    frame.shadow_emit_ubo->mapPersistent();
    frame.shadow_mesh_task_pack_ubo = make_host_buf(
        sizeof(GpuDrivenMeshTaskPackUniforms), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    frame.view_ubo = make_host_buf(sizeof(ForwardMeshUniformData),
                                   VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    frame.shadow_ubo = make_host_buf(
        k_shadow_page_ubo_stride * GpuDrivenRenderer::k_shadow_page_slots,
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    frame.shadow_ubo->mapPersistent();
    for (uint32_t mip = 0; mip < k_max_hiz_mips; ++mip) {
      frame.hiz_ubos[mip] =
          make_host_buf(sizeof(HizUniformData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    }
  }
  m_shadow_dummy_ssbo = make_device_buf(
      256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
               VK_BUFFER_USAGE_TRANSFER_DST_BIT |
               VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  if (m_context != nullptr && m_shadow_dummy_ssbo != nullptr &&
      m_shadow_dummy_ssbo->getBuffer() != VK_NULL_HANDLE) {
    VkCommandBuffer cmd = m_context->beginImmediateCommands();
    vkCmdFillBuffer(cmd, m_shadow_dummy_ssbo->getBuffer(), 0, 256, 0);
    cmdBufferBarrier(cmd, m_shadow_dummy_ssbo->getBuffer(),
                     VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    m_context->endImmediateCommands(cmd);
  }
}

void GpuDrivenRenderer::destroyBuffers() {
  for (uint32_t i = 0; i < k_frames; ++i) {
    FrameBuffers& frame = m_frames[i];
    auto drop = [](eastl::unique_ptr<VulkanBuffer>& buf) {
      if (buf) {
        buf->destroy();
        buf.reset();
      }
    };
    drop(frame.instances);
    drop(frame.meshlets);
    drop(frame.early_cmds);
    drop(frame.late_cmds);
    drop(frame.shadow_cmds);
    drop(frame.early_counts);
    drop(frame.late_counts);
    drop(frame.shadow_counts);
    drop(frame.early_mesh_task_cmds);
    drop(frame.late_mesh_task_cmds);
    drop(frame.shadow_mesh_task_cmds);
    drop(frame.early_mesh_task_draw_counts);
    drop(frame.late_mesh_task_draw_counts);
    drop(frame.shadow_mesh_task_draw_counts);
    drop(frame.early_count_readback);
    drop(frame.late_count_readback);
    drop(frame.batch_bases);
    drop(frame.unique_counts);
    drop(frame.unique_firsts);
    drop(frame.compact_bases);
    drop(frame.unique_batch);
    drop(frame.unique_expanded);
    drop(frame.early_instance_counts);
    drop(frame.late_instance_counts);
    drop(frame.shadow_instance_counts);
    drop(frame.early_compact_ids);
    drop(frame.late_compact_ids);
    drop(frame.shadow_compact_ids);
    for (uint32_t v = 0; v < k_view_slots; ++v) {
      drop(frame.cull_ubo[v]);
      drop(frame.emit_ubo[v]);
      drop(frame.mesh_task_pack_ubo[v]);
      drop(frame.gbuffer_ubo[v]);
    }
    drop(frame.shadow_cull_ubo);
    drop(frame.retest_ubo);
    drop(frame.shadow_emit_ubo);
    drop(frame.shadow_mesh_task_pack_ubo);
    drop(frame.view_ubo);
    drop(frame.shadow_ubo);
    for (uint32_t mip = 0; mip < k_max_hiz_mips; ++mip) {
      drop(frame.hiz_ubos[mip]);
    }
  }
  if (m_shadow_dummy_ssbo) {
    m_shadow_dummy_ssbo->destroy();
    m_shadow_dummy_ssbo.reset();
  }
  std::memset(m_shadow_cull_desc_written, 0, sizeof(m_shadow_cull_desc_written));
  std::memset(m_shadow_emit_desc_written, 0, sizeof(m_shadow_emit_desc_written));
  std::memset(m_shadow_page_desc_written, 0, sizeof(m_shadow_page_desc_written));
  std::memset(m_static_buffers_barriered, 0, sizeof(m_static_buffers_barriered));
  std::memset(m_shadow_cull_flushed, 0, sizeof(m_shadow_cull_flushed));
  std::memset(m_shadow_page_flushed, 0, sizeof(m_shadow_page_flushed));
}

void GpuDrivenRenderer::createComputePipeline(
    const char* shader_path, const uint32_t* bindings, const uint32_t* sets,
    uint32_t binding_count, const ShaderDescriptorKind* kinds,
    VkDescriptorSetLayout* layout, VkPipelineLayout* pipe_layout,
    VkPipeline* pipeline, bool dynamic_uniform) {
  const SlangCompiler::ComputeProgramResult program =
      m_compiler->compileComputeProgram(shader_path, "main");
  if (!shaderResourceBindingsMatch(program.layout, bindings, binding_count, sets,
                                   kinds)) {
    LOG_FATAL(
        "[GpuDrivenRenderer] Shader resource layout does not match record-path "
        "bindings for '{}' (extracted {} bindings, expected {})",
        shader_path, program.layout.count, binding_count);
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
  if (dynamic_uniform) {
    for (VkDescriptorSetLayoutBinding& binding : layout_bindings) {
      if (binding.binding == 0 &&
          binding.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
        binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
      }
    }
  }
  VkDescriptorSetLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout_info.bindingCount = static_cast<uint32_t>(layout_bindings.size());
  layout_info.pBindings = layout_bindings.data();
  vkCreateDescriptorSetLayout(m_context->getDevice(), &layout_info, nullptr, layout);

  VkPipelineLayoutCreateInfo pipe_layout_info{};
  pipe_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pipe_layout_info.setLayoutCount = 1;
  pipe_layout_info.pSetLayouts = layout;
  vkCreatePipelineLayout(m_context->getDevice(), &pipe_layout_info, nullptr,
                         pipe_layout);

  VkShaderModuleCreateInfo module_info{};
  module_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  module_info.codeSize = program.compute.spirv_code.size();
  module_info.pCode =
      reinterpret_cast<const uint32_t*>(program.compute.spirv_code.data());
  VkShaderModule module = VK_NULL_HANDLE;
  vkCreateShaderModule(m_context->getDevice(), &module_info, nullptr, &module);
  *pipeline = createVkComputePipeline(m_context->getDevice(), *pipe_layout, module,
                                      program.compute.entry_point_name.c_str());
  vkDestroyShaderModule(m_context->getDevice(), module, nullptr);
}

void GpuDrivenRenderer::createPipelines(VkRenderPass offscreen_pass,
                                        VkRenderPass shadow_pass,
                                        VkRenderPass gbuffer_pass) {
  VulkanPipelineCreateInfo pbr{};
  pbr.shader_path = "engine/shaders/pbr_gpu_driven.slang";
  pbr.enable_vertex_input = true;
  pbr.cull_mode = VK_CULL_MODE_NONE;
  pbr.enable_depth_test = true;
  pbr.enable_depth_write = true;
  fillGpuDrivenPbrExpectedBindings(pbr.expected_descriptor_bindings,
                                   pbr.expected_descriptor_sets,
                                   &pbr.expected_descriptor_binding_count,
                                   pbr.expected_descriptor_kinds);
  m_pbr_pipeline = eastl::make_unique<VulkanPipeline>();
  m_pbr_pipeline->initialize(m_context, m_compiler, offscreen_pass, pbr);

  if (shadow_pass != VK_NULL_HANDLE) {
    VulkanPipelineCreateInfo shadow{};
    shadow.shader_path = "engine/shaders/shadow_gpu_driven.slang";
    shadow.enable_vertex_input = true;
    shadow.cull_mode = VK_CULL_MODE_NONE;
    shadow.enable_depth_test = true;
    shadow.enable_depth_write = true;
    shadow.depth_compare_op = VK_COMPARE_OP_LESS_OR_EQUAL;
    shadow.enable_depth_bias = true;
    shadow.depth_bias_constant_factor = 1.25f;
    shadow.depth_bias_slope_factor = 1.75f;
    // A clamped near-plane triangle becomes a solid depth-0 block. Clip it.
    shadow.enable_depth_clamp = false;
    shadow.depth_only_subpass = true;
    fillGpuDrivenShadowExpectedBindings(
        shadow.expected_descriptor_bindings, shadow.expected_descriptor_sets,
        &shadow.expected_descriptor_binding_count, shadow.expected_descriptor_kinds);
    m_shadow_pipeline = eastl::make_unique<VulkanPipeline>();
    m_shadow_pipeline->initialize(m_context, m_compiler, shadow_pass, shadow);
  }

  if (gbuffer_pass != VK_NULL_HANDLE) {
    VulkanPipelineCreateInfo gbuffer{};
    gbuffer.shader_path = "engine/shaders/gbuffer_gpu_driven.slang";
    gbuffer.enable_vertex_input = true;
    gbuffer.cull_mode = VK_CULL_MODE_NONE;
    gbuffer.enable_depth_test = true;
    gbuffer.enable_depth_write = true;
    gbuffer.color_attachment_count = 3;
    fillGpuDrivenGBufferExpectedBindings(
        gbuffer.expected_descriptor_bindings, gbuffer.expected_descriptor_sets,
        &gbuffer.expected_descriptor_binding_count,
        gbuffer.expected_descriptor_kinds);
    m_gbuffer_pipeline = eastl::make_unique<VulkanPipeline>();
    m_gbuffer_pipeline->initialize(m_context, m_compiler, gbuffer_pass, gbuffer);
  }

  uint32_t cull_bindings[k_max_expected_descriptor_bindings];
  uint32_t cull_sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind cull_kinds[k_max_expected_descriptor_bindings];
  uint32_t cull_count = 0;
  fillMeshletCullExpectedBindings(cull_bindings, cull_sets, &cull_count, cull_kinds);
  createComputePipeline("engine/shaders/meshlet_cull.slang", cull_bindings, cull_sets,
                        cull_count, cull_kinds, &m_cull_layout, &m_cull_pipe_layout,
                        &m_cull_pipeline, true);

  uint32_t emit_bindings[k_max_expected_descriptor_bindings];
  uint32_t emit_sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind emit_kinds[k_max_expected_descriptor_bindings];
  uint32_t emit_count = 0;
  fillMeshletEmitExpectedBindings(emit_bindings, emit_sets, &emit_count, emit_kinds);
  createComputePipeline("engine/shaders/meshlet_emit.slang", emit_bindings, emit_sets,
                        emit_count, emit_kinds, &m_emit_layout, &m_emit_pipe_layout,
                        &m_emit_pipeline);

  uint32_t pack_bindings[k_max_expected_descriptor_bindings];
  uint32_t pack_sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind pack_kinds[k_max_expected_descriptor_bindings];
  uint32_t pack_count = 0;
  fillMeshTaskCmdPackExpectedBindings(pack_bindings, pack_sets, &pack_count,
                                      pack_kinds);
  createComputePipeline("engine/shaders/mesh_task_cmd_pack.slang", pack_bindings,
                        pack_sets, pack_count, pack_kinds, &m_mesh_task_pack_layout,
                        &m_mesh_task_pack_pipe_layout, &m_mesh_task_pack_pipeline);

  uint32_t hiz_bindings[k_max_expected_descriptor_bindings];
  uint32_t hiz_sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind hiz_kinds[k_max_expected_descriptor_bindings];
  uint32_t hiz_count = 0;
  fillHizPyramidExpectedBindings(hiz_bindings, hiz_sets, &hiz_count, hiz_kinds);
  createComputePipeline("engine/shaders/hiz_pyramid.slang", hiz_bindings, hiz_sets,
                        hiz_count, hiz_kinds, &m_hiz_layout, &m_hiz_pipe_layout,
                        &m_hiz_pipeline);
  uint32_t retest_bindings[k_max_expected_descriptor_bindings];
  uint32_t retest_sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind retest_kinds[k_max_expected_descriptor_bindings];
  uint32_t retest_count = 0;
  fillMeshletHizRetestExpectedBindings(retest_bindings, retest_sets, &retest_count,
                                       retest_kinds);
  createComputePipeline("engine/shaders/meshlet_hiz_retest.slang", retest_bindings,
                        retest_sets, retest_count, retest_kinds, &m_retest_layout,
                        &m_retest_pipe_layout, &m_retest_pipeline);

  if (m_mesh_shaders_enabled) {
    createMeshPipeline(offscreen_pass);
    if (gbuffer_pass != VK_NULL_HANDLE) {
      createGBufferMeshPipeline(gbuffer_pass);
    }
  }
}

void GpuDrivenRenderer::createMeshPipeline(VkRenderPass render_pass) {
  const SlangCompiler::MeshProgramResult program =
      m_compiler->compileMeshProgram("engine/shaders/pbr_mesh.slang");
  uint32_t bindings[k_max_expected_descriptor_bindings];
  uint32_t sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind kinds[k_max_expected_descriptor_bindings];
  uint32_t count = 0;
  fillGpuDrivenMeshExpectedBindings(bindings, sets, &count, kinds);
  if (!shaderResourceBindingsMatch(program.layout, bindings, count, sets, kinds)) {
    LOG_FATAL(
        "[GpuDrivenRenderer] Shader resource layout does not match record-path "
        "bindings for 'engine/shaders/pbr_mesh.slang' (extracted {} bindings, "
        "expected {})",
        program.layout.count, count);
  }

  eastl::vector<VkDescriptorSetLayoutBinding> layout_bindings;
  bool uses_bindless = false;
  for (uint32_t i = 0; i < program.layout.count; ++i) {
    const ShaderResourceBinding& resource = program.layout.bindings[i];
    if (resource.set == 1) {
      uses_bindless = true;
      continue;
    }
    VkDescriptorSetLayoutBinding b{};
    b.binding = resource.binding;
    b.descriptorType = descriptorType(resource.kind);
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_TASK_BIT_EXT | VK_SHADER_STAGE_MESH_BIT_EXT |
                   VK_SHADER_STAGE_FRAGMENT_BIT;
    layout_bindings.push_back(b);
  }
  VkDescriptorSetLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout_info.bindingCount = static_cast<uint32_t>(layout_bindings.size());
  layout_info.pBindings = layout_bindings.data();
  vkCreateDescriptorSetLayout(m_context->getDevice(), &layout_info, nullptr,
                              &m_mesh_layout);

  VkDescriptorSetLayout set_layouts[2] = {
      m_mesh_layout, m_context->bindlessTextureTable().descriptorSetLayout()};
  VkPipelineLayoutCreateInfo pipe_layout_info{};
  pipe_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pipe_layout_info.setLayoutCount = uses_bindless ? 2u : 1u;
  pipe_layout_info.pSetLayouts = set_layouts;
  vkCreatePipelineLayout(m_context->getDevice(), &pipe_layout_info, nullptr,
                         &m_mesh_pipe_layout);

  auto make_module = [this](const eastl::vector<uint8_t>& spirv) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = spirv.size();
    info.pCode = reinterpret_cast<const uint32_t*>(spirv.data());
    VkShaderModule module = VK_NULL_HANDLE;
    vkCreateShaderModule(m_context->getDevice(), &info, nullptr, &module);
    return module;
  };
  VkShaderModule task_mod = make_module(program.task.spirv_code);
  VkShaderModule mesh_mod = make_module(program.mesh.spirv_code);
  VkShaderModule frag_mod = make_module(program.fragment.spirv_code);

  VkPipelineShaderStageCreateInfo stages[3]{};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_TASK_BIT_EXT;
  stages[0].module = task_mod;
  stages[0].pName = program.task.entry_point_name.c_str();
  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_MESH_BIT_EXT;
  stages[1].module = mesh_mod;
  stages[1].pName = program.mesh.entry_point_name.c_str();
  stages[2].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[2].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[2].module = frag_mod;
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
  VkPipelineMultisampleStateCreateInfo ms{};
  ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState blend_attach{};
  blend_attach.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  VkPipelineColorBlendStateCreateInfo blend{};
  blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
  blend.attachmentCount = 1;
  blend.pAttachments = &blend_attach;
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
  gp.renderPass = render_pass;
  const VkResult result =
      m_context->createGraphicsPipelines(1, &gp, &m_mesh_pipeline);
  vkDestroyShaderModule(m_context->getDevice(), task_mod, nullptr);
  vkDestroyShaderModule(m_context->getDevice(), mesh_mod, nullptr);
  vkDestroyShaderModule(m_context->getDevice(), frag_mod, nullptr);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[GpuDrivenRenderer] mesh pipeline create failed: {}",
              static_cast<int>(result));
  }
}

void GpuDrivenRenderer::createGBufferMeshPipeline(VkRenderPass render_pass) {
  const SlangCompiler::MeshProgramResult program =
      m_compiler->compileMeshProgram("engine/shaders/gbuffer_mesh.slang");
  uint32_t bindings[k_max_expected_descriptor_bindings];
  uint32_t sets[k_max_expected_descriptor_bindings];
  ShaderDescriptorKind kinds[k_max_expected_descriptor_bindings];
  uint32_t count = 0;
  fillGpuDrivenGBufferMeshExpectedBindings(bindings, sets, &count, kinds);
  if (!shaderResourceBindingsMatch(program.layout, bindings, count, sets, kinds)) {
    LOG_FATAL(
        "[GpuDrivenRenderer] Shader resource layout does not match record-path "
        "bindings for 'engine/shaders/gbuffer_mesh.slang' (extracted {} bindings, "
        "expected {})",
        program.layout.count, count);
  }

  eastl::vector<VkDescriptorSetLayoutBinding> layout_bindings;
  bool uses_bindless = false;
  for (uint32_t i = 0; i < program.layout.count; ++i) {
    const ShaderResourceBinding& resource = program.layout.bindings[i];
    if (resource.set == 1) {
      uses_bindless = true;
      continue;
    }
    VkDescriptorSetLayoutBinding b{};
    b.binding = resource.binding;
    b.descriptorType = descriptorType(resource.kind);
    b.descriptorCount = 1;
    b.stageFlags = VK_SHADER_STAGE_TASK_BIT_EXT | VK_SHADER_STAGE_MESH_BIT_EXT |
                   VK_SHADER_STAGE_FRAGMENT_BIT;
    layout_bindings.push_back(b);
  }
  VkDescriptorSetLayoutCreateInfo layout_info{};
  layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout_info.bindingCount = static_cast<uint32_t>(layout_bindings.size());
  layout_info.pBindings = layout_bindings.data();
  vkCreateDescriptorSetLayout(m_context->getDevice(), &layout_info, nullptr,
                              &m_gbuffer_mesh_layout);

  VkDescriptorSetLayout set_layouts[2] = {
      m_gbuffer_mesh_layout,
      m_context->bindlessTextureTable().descriptorSetLayout()};
  VkPipelineLayoutCreateInfo pipe_layout_info{};
  pipe_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pipe_layout_info.setLayoutCount = uses_bindless ? 2u : 1u;
  pipe_layout_info.pSetLayouts = set_layouts;
  vkCreatePipelineLayout(m_context->getDevice(), &pipe_layout_info, nullptr,
                         &m_gbuffer_mesh_pipe_layout);

  auto make_module = [this](const eastl::vector<uint8_t>& spirv) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = spirv.size();
    info.pCode = reinterpret_cast<const uint32_t*>(spirv.data());
    VkShaderModule module = VK_NULL_HANDLE;
    vkCreateShaderModule(m_context->getDevice(), &info, nullptr, &module);
    return module;
  };
  VkShaderModule task_mod = make_module(program.task.spirv_code);
  VkShaderModule mesh_mod = make_module(program.mesh.spirv_code);
  VkShaderModule frag_mod = make_module(program.fragment.spirv_code);

  VkPipelineShaderStageCreateInfo stages[3]{};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_TASK_BIT_EXT;
  stages[0].module = task_mod;
  stages[0].pName = program.task.entry_point_name.c_str();
  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_MESH_BIT_EXT;
  stages[1].module = mesh_mod;
  stages[1].pName = program.mesh.entry_point_name.c_str();
  stages[2].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[2].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[2].module = frag_mod;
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
  VkPipelineMultisampleStateCreateInfo ms{};
  ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState blend_attach[3]{};
  for (uint32_t i = 0; i < 3; ++i) {
    blend_attach[i].colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
  }
  VkPipelineColorBlendStateCreateInfo blend{};
  blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
  blend.attachmentCount = 3;
  blend.pAttachments = blend_attach;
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
  gp.layout = m_gbuffer_mesh_pipe_layout;
  gp.renderPass = render_pass;
  const VkResult result =
      m_context->createGraphicsPipelines(1, &gp, &m_gbuffer_mesh_pipeline);
  vkDestroyShaderModule(m_context->getDevice(), task_mod, nullptr);
  vkDestroyShaderModule(m_context->getDevice(), mesh_mod, nullptr);
  vkDestroyShaderModule(m_context->getDevice(), frag_mod, nullptr);
  if (result != VK_SUCCESS) {
    LOG_FATAL("[GpuDrivenRenderer] gbuffer mesh pipeline create failed: {}",
              static_cast<int>(result));
  }
}

void GpuDrivenRenderer::destroyPipelines() {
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
  auto drop_set_layout = [&](VkDescriptorSetLayout& p) {
    if (device != VK_NULL_HANDLE && p != VK_NULL_HANDLE) {
      vkDestroyDescriptorSetLayout(device, p, nullptr);
      p = VK_NULL_HANDLE;
    }
  };
  drop_pipe(m_mesh_pipeline);
  drop_layout(m_mesh_pipe_layout);
  drop_set_layout(m_mesh_layout);
  drop_pipe(m_gbuffer_mesh_pipeline);
  drop_layout(m_gbuffer_mesh_pipe_layout);
  drop_set_layout(m_gbuffer_mesh_layout);
  drop_pipe(m_hiz_pipeline);
  drop_layout(m_hiz_pipe_layout);
  drop_set_layout(m_hiz_layout);
  drop_pipe(m_retest_pipeline);
  drop_layout(m_retest_pipe_layout);
  drop_set_layout(m_retest_layout);
  drop_pipe(m_cull_pipeline);
  drop_layout(m_cull_pipe_layout);
  drop_set_layout(m_cull_layout);
  drop_pipe(m_emit_pipeline);
  drop_layout(m_emit_pipe_layout);
  drop_set_layout(m_emit_layout);
  drop_pipe(m_mesh_task_pack_pipeline);
  drop_layout(m_mesh_task_pack_pipe_layout);
  drop_set_layout(m_mesh_task_pack_layout);
  if (m_gbuffer_pipeline) {
    m_gbuffer_pipeline->shutdown();
    m_gbuffer_pipeline.reset();
  }
  if (m_shadow_pipeline) {
    m_shadow_pipeline->shutdown();
    m_shadow_pipeline.reset();
  }
  if (m_pbr_pipeline) {
    m_pbr_pipeline->shutdown();
    m_pbr_pipeline.reset();
  }
}

void GpuDrivenRenderer::createDescriptors() {
  VkDevice device = m_context->getDevice();
  const uint32_t mesh_set_count = k_frames * 2u * k_max_mesh_batches;
  const uint32_t gbuffer_mesh_set_count =
      m_mesh_shaders_enabled && m_gbuffer_mesh_layout != VK_NULL_HANDLE
          ? mesh_set_count
          : 0u;
  const uint32_t hiz_set_count = k_frames * k_max_hiz_mips;
  VkDescriptorPoolSize sizes[6]{};
  sizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  sizes[0].descriptorCount =
      64u + hiz_set_count + k_frames * (12u + k_view_slots * 6u) +
      gbuffer_mesh_set_count + k_frames * k_shadow_page_slots;
  sizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  sizes[1].descriptorCount = 128u + mesh_set_count * 10u +
                              gbuffer_mesh_set_count * 8u +
                              k_frames * (128u + k_view_slots * 40u);
  sizes[2].type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  sizes[2].descriptorCount =
      64u + hiz_set_count + mesh_set_count * 3u + k_frames * (16u + k_view_slots * 2u);
  sizes[3].type = VK_DESCRIPTOR_TYPE_SAMPLER;
  sizes[3].descriptorCount =
      64u + hiz_set_count + k_frames * (8u + k_view_slots * 2u);
  sizes[4].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
  sizes[4].descriptorCount = eastl::max(16u, hiz_set_count);
  sizes[5].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
  sizes[5].descriptorCount = k_frames * (k_view_slots + 1u);
  VkDescriptorPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
  pool_info.poolSizeCount = 6;
  pool_info.pPoolSizes = sizes;
  pool_info.maxSets =
      32u + mesh_set_count + gbuffer_mesh_set_count + hiz_set_count +
      k_frames * (16u + k_view_slots * 6u) + k_frames * k_shadow_page_slots;
  if (vkCreateDescriptorPool(device, &pool_info, nullptr, &m_descriptor_pool) !=
      VK_SUCCESS) {
    LOG_FATAL("[GpuDrivenRenderer] vkCreateDescriptorPool failed");
  }

  auto alloc = [&](VkDescriptorSetLayout layout, uint32_t count, VkDescriptorSet* out) {
    eastl::vector<VkDescriptorSetLayout> layouts(count, layout);
    VkDescriptorSetAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = m_descriptor_pool;
    info.descriptorSetCount = count;
    info.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(device, &info, out) != VK_SUCCESS) {
      LOG_FATAL("[GpuDrivenRenderer] vkAllocateDescriptorSets failed");
    }
  };
  for (uint32_t f = 0; f < k_frames; ++f) {
    alloc(m_cull_layout, k_view_slots, m_cull_sets[f]);
    alloc(m_emit_layout, k_view_slots, m_emit_sets[f]);
    alloc(m_mesh_task_pack_layout, k_view_slots, m_mesh_task_pack_sets[f]);
  }
  alloc(m_cull_layout, k_frames, m_shadow_cull_sets);
  alloc(m_emit_layout, k_frames, m_shadow_emit_sets);
  alloc(m_mesh_task_pack_layout, k_frames, m_shadow_mesh_task_pack_sets);
  if (m_retest_layout != VK_NULL_HANDLE) {
    alloc(m_retest_layout, k_frames, m_retest_sets);
  }
  for (uint32_t f = 0; f < k_frames; ++f) {
    alloc(m_hiz_layout, k_max_hiz_mips, m_hiz_sets[f]);
  }
  alloc(m_pbr_pipeline->getDescriptorSetLayout(), k_frames, m_pbr_sets);
  if (m_gbuffer_pipeline) {
    for (uint32_t f = 0; f < k_frames; ++f) {
      for (uint32_t v = 0; v < k_view_slots; ++v) {
        alloc(m_gbuffer_pipeline->getDescriptorSetLayout(), 2u,
              m_gbuffer_sets[f][v]);
      }
    }
  }
  if (m_shadow_pipeline) {
    alloc(m_shadow_pipeline->getDescriptorSetLayout(), k_frames, m_shadow_sets);
    for (uint32_t frame = 0; frame < k_frames; ++frame) {
      alloc(m_shadow_pipeline->getDescriptorSetLayout(), k_shadow_page_slots,
            m_shadow_page_sets[frame]);
    }
  }
  if (m_mesh_shaders_enabled && m_mesh_layout != VK_NULL_HANDLE) {
    for (uint32_t f = 0; f < k_frames; ++f) {
      alloc(m_mesh_layout, k_max_mesh_batches, m_mesh_sets[f][0]);
      alloc(m_mesh_layout, k_max_mesh_batches, m_mesh_sets[f][1]);
    }
  }
  if (m_mesh_shaders_enabled && m_gbuffer_mesh_layout != VK_NULL_HANDLE) {
    for (uint32_t f = 0; f < k_frames; ++f) {
      alloc(m_gbuffer_mesh_layout, k_max_mesh_batches, m_gbuffer_mesh_sets[f][0]);
      alloc(m_gbuffer_mesh_layout, k_max_mesh_batches, m_gbuffer_mesh_sets[f][1]);
    }
  }
}

void GpuDrivenRenderer::destroyDescriptors() {
  if (m_context != nullptr && m_descriptor_pool != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(m_context->getDevice(), m_descriptor_pool, nullptr);
    m_descriptor_pool = VK_NULL_HANDLE;
  }
}

void GpuDrivenRenderer::createHiz(uint32_t width, uint32_t height,
                                  bool allocate_full) {
  destroyHiz();
  if (m_context == nullptr || m_allocator == nullptr) {
    return;
  }
  m_hiz_width = eastl::max(1u, width);
  m_hiz_height = eastl::max(1u, height);

  VkSamplerCreateInfo sampler_info{};
  sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
  sampler_info.magFilter = VK_FILTER_NEAREST;
  sampler_info.minFilter = VK_FILTER_NEAREST;
  sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkCreateSampler(m_context->getDevice(), &sampler_info, nullptr, &m_hiz_sampler);

  if (allocate_full) {
    for (uint32_t i = 0; i < k_frames; ++i) {
      ensureHizAllocated(i);
    }
  }

  VkImageCreateInfo dummy_info{};
  dummy_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  dummy_info.imageType = VK_IMAGE_TYPE_2D;
  dummy_info.format = VK_FORMAT_R32_SFLOAT;
  dummy_info.extent = {1, 1, 1};
  dummy_info.mipLevels = 1;
  dummy_info.arrayLayers = 1;
  dummy_info.samples = VK_SAMPLE_COUNT_1_BIT;
  dummy_info.tiling = VK_IMAGE_TILING_OPTIMAL;
  dummy_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  dummy_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VmaAllocationCreateInfo dummy_alloc{};
  dummy_alloc.usage = VMA_MEMORY_USAGE_GPU_ONLY;
  vmaCreateImage(m_allocator->getAllocator(), &dummy_info, &dummy_alloc,
                 &m_dummy_hiz_image, &m_dummy_hiz_alloc, nullptr);
  VkImageViewCreateInfo dummy_view{};
  dummy_view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  dummy_view.image = m_dummy_hiz_image;
  dummy_view.viewType = VK_IMAGE_VIEW_TYPE_2D;
  dummy_view.format = VK_FORMAT_R32_SFLOAT;
  dummy_view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  dummy_view.subresourceRange.levelCount = 1;
  dummy_view.subresourceRange.layerCount = 1;
  vkCreateImageView(m_context->getDevice(), &dummy_view, nullptr, &m_dummy_hiz_view);

  VkCommandBuffer cmd = m_context->beginImmediateCommands();
  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  barrier.image = m_dummy_hiz_image;
  barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  barrier.subresourceRange.levelCount = 1;
  barrier.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &barrier);
  m_context->endImmediateCommands(cmd);
}

void GpuDrivenRenderer::destroyHiz() {
  if (m_context == nullptr) {
    return;
  }
  VkDevice device = m_context->getDevice();
  auto drop_pyramid = [&](HizPyramid& pyramid) {
    for (uint32_t i = 0; i < k_max_hiz_mips; ++i) {
      if (pyramid.mip_views[i] != VK_NULL_HANDLE) {
        vkDestroyImageView(device, pyramid.mip_views[i], nullptr);
        pyramid.mip_views[i] = VK_NULL_HANDLE;
      }
    }
    if (pyramid.sampled_view != VK_NULL_HANDLE) {
      vkDestroyImageView(device, pyramid.sampled_view, nullptr);
      pyramid.sampled_view = VK_NULL_HANDLE;
    }
    if (pyramid.image != VK_NULL_HANDLE) {
      vmaDestroyImage(m_allocator->getAllocator(), pyramid.image, pyramid.allocation);
      pyramid.image = VK_NULL_HANDLE;
      pyramid.allocation = VK_NULL_HANDLE;
    }
    pyramid.built = false;
  };
  for (uint32_t i = 0; i < k_frames; ++i) {
    drop_pyramid(m_hiz[i]);
  }
  if (m_dummy_hiz_view != VK_NULL_HANDLE) {
    vkDestroyImageView(device, m_dummy_hiz_view, nullptr);
    m_dummy_hiz_view = VK_NULL_HANDLE;
  }
  if (m_dummy_hiz_image != VK_NULL_HANDLE) {
    vmaDestroyImage(m_allocator->getAllocator(), m_dummy_hiz_image, m_dummy_hiz_alloc);
    m_dummy_hiz_image = VK_NULL_HANDLE;
    m_dummy_hiz_alloc = VK_NULL_HANDLE;
  }
  if (m_hiz_sampler != VK_NULL_HANDLE) {
    vkDestroySampler(device, m_hiz_sampler, nullptr);
    m_hiz_sampler = VK_NULL_HANDLE;
  }
  std::memset(m_hiz_bound_src, 0, sizeof(m_hiz_bound_src));
  std::memset(m_hiz_bound_dst, 0, sizeof(m_hiz_bound_dst));
  std::memset(m_cull_hiz_bound, 0, sizeof(m_cull_hiz_bound));
  std::memset(m_shadow_cull_hiz_bound, 0, sizeof(m_shadow_cull_hiz_bound));
  std::memset(m_shadow_cull_desc_written, 0, sizeof(m_shadow_cull_desc_written));
}

void GpuDrivenRenderer::ensureHizAllocated(uint32_t frame) {
  frame %= k_frames;
  HizPyramid& pyramid = m_hiz[frame];
  if (m_context == nullptr || m_allocator == nullptr ||
      m_hiz_width == 0 || m_hiz_height == 0 ||
      (pyramid.image != VK_NULL_HANDLE && pyramid.width == m_hiz_width &&
       pyramid.height == m_hiz_height)) {
    return;
  }
  VkDevice device = m_context->getDevice();
  for (uint32_t i = 0; i < k_max_hiz_mips; ++i) {
    if (pyramid.mip_views[i] != VK_NULL_HANDLE) {
      vkDestroyImageView(device, pyramid.mip_views[i], nullptr);
      pyramid.mip_views[i] = VK_NULL_HANDLE;
    }
  }
  if (pyramid.sampled_view != VK_NULL_HANDLE) {
    vkDestroyImageView(device, pyramid.sampled_view, nullptr);
    pyramid.sampled_view = VK_NULL_HANDLE;
  }
  if (pyramid.image != VK_NULL_HANDLE) {
    vmaDestroyImage(m_allocator->getAllocator(), pyramid.image, pyramid.allocation);
    pyramid.image = VK_NULL_HANDLE;
    pyramid.allocation = VK_NULL_HANDLE;
  }
  pyramid.width = m_hiz_width;
  pyramid.height = m_hiz_height;
  pyramid.mip_count = 1;
  uint32_t mw = pyramid.width;
  uint32_t mh = pyramid.height;
  while (mw > 1 || mh > 1) {
    mw = eastl::max(1u, mw / 2u);
    mh = eastl::max(1u, mh / 2u);
    ++pyramid.mip_count;
    if (pyramid.mip_count >= k_max_hiz_mips) {
      break;
    }
  }
  VkImageCreateInfo image_info{};
  image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  image_info.imageType = VK_IMAGE_TYPE_2D;
  image_info.format = VK_FORMAT_R32_SFLOAT;
  image_info.extent = {pyramid.width, pyramid.height, 1};
  image_info.mipLevels = pyramid.mip_count;
  image_info.arrayLayers = 1;
  image_info.samples = VK_SAMPLE_COUNT_1_BIT;
  image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
  image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  VmaAllocationCreateInfo alloc_info{};
  alloc_info.usage = VMA_MEMORY_USAGE_GPU_ONLY;
  vmaCreateImage(m_allocator->getAllocator(), &image_info, &alloc_info,
                 &pyramid.image, &pyramid.allocation, nullptr);
  VkImageViewCreateInfo view_info{};
  view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  view_info.image = pyramid.image;
  view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
  view_info.format = VK_FORMAT_R32_SFLOAT;
  view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  view_info.subresourceRange.levelCount = pyramid.mip_count;
  view_info.subresourceRange.layerCount = 1;
  vkCreateImageView(device, &view_info, nullptr, &pyramid.sampled_view);
  for (uint32_t mip = 0; mip < pyramid.mip_count; ++mip) {
    view_info.subresourceRange.baseMipLevel = mip;
    view_info.subresourceRange.levelCount = 1;
    vkCreateImageView(device, &view_info, nullptr, &pyramid.mip_views[mip]);
  }
  pyramid.built = false;
  std::memset(m_hiz_bound_src[frame], 0, sizeof(m_hiz_bound_src[frame]));
  std::memset(m_hiz_bound_dst[frame], 0, sizeof(m_hiz_bound_dst[frame]));
}

void GpuDrivenRenderer::resizeHiZ(uint32_t width, uint32_t height) {
  if (width == 0 || height == 0) {
    return;
  }
  if (width == m_hiz_width && height == m_hiz_height) {
    return;
  }
  // Defer allocating full 2K R32F pyramids until recordBuildHiZ actually runs
  // (Player mode disables Hi-Z and saves ~37.5 MB VRAM).
  createHiz(width, height, /*allocate_full=*/false);
}

void GpuDrivenRenderer::invalidatePackedIdentity() {
  for (uint32_t i = 0; i < k_frames; ++i) {
    m_uploaded_fingerprint[i] = 0;
    m_uploaded_identity_fingerprint[i] = 0;
  }
  m_identity_fingerprint = 0;
  m_transform_fingerprint = 0;
  m_packed_fingerprint = 0;
  m_mask_fingerprint = 0;
  m_lights_fingerprint = 0;
}

void GpuDrivenRenderer::invalidateSceneOcclusion() {
  invalidatePackedIdentity();
  for (uint32_t i = 0; i < k_frames; ++i) {
    m_hiz[i].built = false;
  }
  std::memset(m_cull_hiz_bound, 0, sizeof(m_cull_hiz_bound));
  std::memset(m_shadow_cull_hiz_bound, 0, sizeof(m_shadow_cull_hiz_bound));
}

void GpuDrivenRenderer::packDraws(const GpuDrivenDraw* draws, uint32_t count,
                                  const ForwardFrameState& frame_state) {
  m_packed_draws.clear();
  m_batches.clear();
  m_instance_cpu.clear();
  m_meshlet_cpu.clear();
  m_batch_base_cpu.clear();
  m_unique_count_cpu.clear();
  m_unique_first_cpu.clear();
  m_compact_base_cpu.clear();
  m_unique_batch_cpu.clear();
  m_unique_expanded_cpu.clear();
  m_instance_batch_index.clear();
  m_instance_count = 0;
  m_meshlet_count = 0;
  m_unique_meshlet_count = 0;
  m_packed_index_by_entity.clear();
  if (draws == nullptr || count == 0) {
    return;
  }
  BindlessTextureTable* table = &m_context->bindlessTextureTable();
  VulkanTexture* fallback = table->fallback();
  eastl::unordered_map<uint64_t, CachedMaterialPbrFields> material_cache;
  material_cache.reserve(256u);
  (void)frame_state;
  GpuMesh* current_mesh = nullptr;
  for (uint32_t i = 0; i < count; ++i) {
    const GpuDrivenDraw& draw = draws[i];
    if (draw.gpu_mesh == nullptr || !draw.gpu_mesh->hasMeshlets()) {
      continue;
    }
    if (m_instance_count >= k_max_gpu_driven_instances) {
      break;
    }
    const eastl::vector<GpuMeshletGpuRecord>& records =
        draw.gpu_mesh->getMeshletRecords();
    if (m_meshlet_count + records.size() > k_max_gpu_driven_meshlets) {
      break;
    }
    const bool new_batch =
        current_mesh != draw.gpu_mesh || m_batches.empty();
    if (new_batch && m_batches.size() >= k_max_mesh_batches) {
      LOG_ERROR(
          "[GpuDrivenRenderer] mesh batch limit reached ({}); remaining "
          "GPU-driven draws are dropped",
          k_max_mesh_batches);
      break;
    }
    if (new_batch &&
        m_unique_meshlet_count + records.size() > k_max_gpu_driven_meshlets) {
      break;
    }
    GpuDrivenDraw packed = draw;
    packed.receiver_id = k_gpu_driven_cpu_receiver_slots + m_instance_count;
    m_packed_draws.push_back(packed);

    GpuDrivenInstanceGpu inst{};
    fillInstance(inst, packed, table, fallback, material_cache);
    inst.meshlet_offset = m_meshlet_count;
    inst.meshlet_count = static_cast<uint32_t>(records.size());
    m_instance_cpu.push_back(inst);

    if (new_batch) {
      MeshBatch batch{};
      batch.mesh = draw.gpu_mesh;
      batch.expanded_first = m_meshlet_count;
      batch.meshlet_first = m_unique_meshlet_count;
      batch.meshlet_count = static_cast<uint32_t>(records.size());
      batch.instance_first = m_instance_count;
      batch.instance_count = 0;
      m_batches.push_back(batch);
      current_mesh = draw.gpu_mesh;
    }
    m_batches.back().instance_count += 1;
    const uint32_t batch_index = static_cast<uint32_t>(m_batches.size() - 1u);
    m_instance_batch_index.push_back(batch_index);
    const float max_scale = maxMatrixScale(draw.model);
    MeshBatch& batch_ref = m_batches.back();
    const uint32_t skip_cone_bit =
        draw.double_sided ? k_gpu_driven_flag_skip_cone : 0u;
    const uint32_t not_caster_bit = draw.alpha_mode == cgltf_alpha_mode_blend
                                        ? k_gpu_driven_flag_not_shadow_caster
                                        : 0u;
    for (const GpuMeshletGpuRecord& rec : records) {
      expandAabbFromMeshletSphere(draw.model, max_scale, rec.sphere,
                                  batch_ref.world_min, batch_ref.world_max,
                                  batch_ref.has_world_bounds);
      GpuDrivenMeshletGpu meshlet{};
      meshlet.sphere = rec.sphere;
      meshlet.cone = rec.cone;
      meshlet.instance_index = m_instance_count;
      meshlet.first_index = rec.first_index;
      meshlet.index_count = rec.index_count;
      meshlet.flags = (batch_index << k_gpu_driven_meshlet_batch_shift) |
                      skip_cone_bit | not_caster_bit;
      meshlet.vertex_offset = rec.vertex_offset;
      meshlet.vertex_count = rec.vertex_count;
      meshlet.triangle_offset = rec.triangle_offset;
      meshlet.triangle_count = rec.triangle_count;
      m_meshlet_cpu.push_back(meshlet);
      ++m_meshlet_count;
    }
    ++m_instance_count;
  }

  m_batch_base_cpu.resize(m_batches.size());
  m_unique_count_cpu.resize(m_batches.size());
  m_unique_first_cpu.resize(m_batches.size());
  m_unique_meshlet_count = 0;
  uint32_t compact_cursor = 0;
  for (uint32_t b = 0; b < m_batches.size(); ++b) {
    MeshBatch& batch = m_batches[b];
    m_batch_base_cpu[b] = batch.expanded_first;
    m_unique_first_cpu[b] = m_unique_meshlet_count;
    m_unique_count_cpu[b] = batch.meshlet_count;
    batch.meshlet_first = m_unique_meshlet_count;
    for (uint32_t m = 0; m < batch.meshlet_count; ++m) {
      m_compact_base_cpu.push_back(compact_cursor);
      m_unique_batch_cpu.push_back(b);
      m_unique_expanded_cpu.push_back(batch.expanded_first + m);
      compact_cursor += batch.instance_count;
      ++m_unique_meshlet_count;
    }
  }
  ASSERT(compact_cursor <= k_max_gpu_driven_meshlets);
  uint32_t max_slot = 0;
  bool any_valid = false;
  for (const GpuDrivenDraw& packed : m_packed_draws) {
    if (!isValid(packed.entity_id)) {
      continue;
    }
    const uint32_t slot = entitySlotIndex(packed.entity_id);
    if (!any_valid || slot > max_slot) {
      max_slot = slot;
      any_valid = true;
    }
  }
  m_packed_index_by_entity.clear();
  if (any_valid) {
    m_packed_index_by_entity.assign(static_cast<size_t>(max_slot) + 1u, ~0u);
    for (uint32_t i = 0; i < static_cast<uint32_t>(m_packed_draws.size()); ++i) {
      const EntityId id = m_packed_draws[i].entity_id;
      if (isValid(id)) {
        const uint32_t slot = entitySlotIndex(id);
        if (slot <= max_slot) {
          m_packed_index_by_entity[slot] = i;
        }
      }
    }
  }
  LOG_INFO(
      "[GpuDrivenRenderer] packed {} instances, {} meshlets, {} unique, {} "
      "batches; compact_indirect={} mesh_shaders={}",
      m_instance_count, m_meshlet_count, m_unique_meshlet_count,
      static_cast<uint32_t>(m_batches.size()),
      compactIndirectEnabled() ? 1 : 0, m_mesh_shaders_enabled ? 1 : 0);
}

void GpuDrivenRenderer::updateBatchBoundsForInstance(uint32_t instance_index,
                                                     const glm::mat4& model) {
  if (instance_index >= m_instance_batch_index.size() ||
      instance_index >= m_instance_cpu.size()) {
    return;
  }
  const uint32_t batch_idx = m_instance_batch_index[instance_index];
  if (batch_idx >= m_batches.size()) {
    return;
  }
  MeshBatch& batch = m_batches[batch_idx];
  const uint32_t begin = m_instance_cpu[instance_index].meshlet_offset;
  const uint32_t count = m_instance_cpu[instance_index].meshlet_count;
  if (count == 0u || begin + count > m_meshlet_cpu.size()) {
    batch.has_world_bounds = false;
    return;
  }
  const float max_scale = maxMatrixScale(model);
  for (uint32_t m = 0u; m < count; ++m) {
    expandAabbFromMeshletSphere(model, max_scale, m_meshlet_cpu[begin + m].sphere,
                                batch.world_min, batch.world_max,
                                batch.has_world_bounds);
  }
}

void GpuDrivenRenderer::patchInstanceWorld(EntityId entity_id,
                                           const glm::mat4& model) {
  if (!isValid(entity_id)) {
    return;
  }
  const uint32_t slot = entitySlotIndex(entity_id);
  if (slot >= m_packed_index_by_entity.size()) {
    return;
  }
  const uint32_t index = m_packed_index_by_entity[slot];
  if (index == ~0u || index >= m_instance_count ||
      index >= m_packed_draws.size() || index >= m_instance_cpu.size() ||
      m_packed_draws[index].entity_id != entity_id) {
    return;
  }
  m_packed_draws[index].model = model;
  m_instance_cpu[index].world = model;
  m_instance_cpu[index].normal_matrix =
      glm::inverseTranspose(glm::mat4(glm::mat3(model)));
  if (index < m_sorted_draws.size()) {
    m_sorted_draws[index].model = model;
  }
  updateBatchBoundsForInstance(index, model);
  m_packed_fingerprint ^= 0x9e3779b97f4a7c15ull + entity_id;
  for (uint32_t frame = 0; frame < k_frames; ++frame) {
    m_uploaded_fingerprint[frame] = 0;
  }
}

void GpuDrivenRenderer::patchInstanceWorldsBatch(const RenderPosePatch* patches,
                                                 size_t count,
                                                 JobSystem* job_system) {
  if (patches == nullptr || count == 0u) {
    return;
  }

  ++m_batch_stamp;
  if (m_batch_stamp == 0u) {
    m_batch_stamp = 1u;
    eastl::fill(m_batch_slot_stamp.begin(), m_batch_slot_stamp.end(), 0u);
  }
  if (m_batch_slot_stamp.size() < m_packed_index_by_entity.size()) {
    m_batch_slot_stamp.resize(m_packed_index_by_entity.size(), 0u);
    m_batch_slot_task_idx.resize(m_packed_index_by_entity.size(), 0u);
  }

  m_patch_batch_scratch.clear();
  if (m_patch_batch_scratch.capacity() < count) {
    m_patch_batch_scratch.reserve(count);
  }

  for (size_t k = 0u; k < count; ++k) {
    const EntityId entity_id = patches[k].entity_id;
    if (!isValid(entity_id)) {
      continue;
    }
    const uint32_t slot = entitySlotIndex(entity_id);
    if (slot >= m_packed_index_by_entity.size()) {
      continue;
    }
    const uint32_t index = m_packed_index_by_entity[slot];
    if (index == ~0u || index >= m_instance_count ||
        index >= m_packed_draws.size() || index >= m_instance_cpu.size() ||
        m_packed_draws[index].entity_id != entity_id) {
      continue;
    }
    if (m_batch_slot_stamp[slot] == m_batch_stamp) {
      m_patch_batch_scratch[m_batch_slot_task_idx[slot]].model =
          patches[k].model;
      continue;
    }
    const uint32_t task_idx = static_cast<uint32_t>(m_patch_batch_scratch.size());
    m_batch_slot_stamp[slot] = m_batch_stamp;
    m_batch_slot_task_idx[slot] = task_idx;
    m_patch_batch_scratch.push_back(
        ResolvedInstancePatch{index, entity_id, patches[k].model});
  }

  const uint32_t resolved_count =
      static_cast<uint32_t>(m_patch_batch_scratch.size());
  if (resolved_count == 0u) {
    return;
  }

  const ResolvedInstancePatch* tasks = m_patch_batch_scratch.data();
  GpuDrivenDraw* packed_draws = m_packed_draws.data();
  GpuDrivenInstanceGpu* instances = m_instance_cpu.data();
  GpuDrivenDraw* sorted_draws =
      m_sorted_draws.empty() ? nullptr : m_sorted_draws.data();
  const uint32_t sorted_count = static_cast<uint32_t>(m_sorted_draws.size());

  parallelForRange(
      job_system, 0u, resolved_count, k_parallel_min_grain,
      [=](uint32_t c_begin, uint32_t c_end) {
        for (uint32_t j = c_begin; j < c_end; ++j) {
          const ResolvedInstancePatch& task = tasks[j];
          const uint32_t idx = task.packed_index;
          packed_draws[idx].model = task.model;
          instances[idx].world = task.model;
          instances[idx].normal_matrix =
              glm::inverseTranspose(glm::mat4(glm::mat3(task.model)));
          if (sorted_draws != nullptr && idx < sorted_count) {
            sorted_draws[idx].model = task.model;
          }
        }
      });

  for (uint32_t j = 0u; j < resolved_count; ++j) {
    updateBatchBoundsForInstance(tasks[j].packed_index, tasks[j].model);
    m_packed_fingerprint ^= 0x9e3779b97f4a7c15ull + tasks[j].entity_id;
  }
  for (uint32_t frame = 0; frame < k_frames; ++frame) {
    m_uploaded_fingerprint[frame] = 0;
  }
}

void GpuDrivenRenderer::updateInstanceTransforms(const GpuDrivenDraw* draws,
                                                 uint32_t count,
                                                 JobSystem* job_system) {
  if (draws == nullptr) {
    return;
  }
  const uint32_t n = eastl::min(
      eastl::min(m_instance_count, count),
      eastl::min(static_cast<uint32_t>(m_packed_draws.size()),
                 static_cast<uint32_t>(m_instance_cpu.size())));
  GpuDrivenDraw* packed_draws = m_packed_draws.data();
  GpuDrivenInstanceGpu* instances = m_instance_cpu.data();
  parallelForRange(
      job_system, 0u, n, k_parallel_min_grain,
      [=](uint32_t c_begin, uint32_t c_end) {
        for (uint32_t i = c_begin; i < c_end; ++i) {
          packed_draws[i].model = draws[i].model;
          instances[i].world = draws[i].model;
          instances[i].normal_matrix =
              glm::inverseTranspose(glm::mat4(glm::mat3(draws[i].model)));
        }
      });
  for (uint32_t i = 0u; i < n; ++i) {
    updateBatchBoundsForInstance(i, draws[i].model);
  }
}

JobSystem* GpuDrivenRenderer::resolveJobSystem() const {
  if (m_has_job_system_override) {
    return m_job_system_override;
  }
  return g_runtime_global_context.m_job_system.get();
}

void GpuDrivenRenderer::seedInstancesForHeadlessTest(const GpuDrivenDraw* draws,
                                                     uint32_t count) {
  m_packed_draws.clear();
  m_sorted_draws.clear();
  m_instance_cpu.clear();
  m_packed_index_by_entity.clear();
  m_batch_slot_stamp.clear();
  m_batch_slot_task_idx.clear();
  m_patch_batch_scratch.clear();
  m_batch_stamp = 0u;
  m_instance_count = count;
  m_packed_fingerprint = 0x123456789abcdef0ull;
  for (uint32_t frame = 0u; frame < k_frames; ++frame) {
    m_uploaded_fingerprint[frame] = m_packed_fingerprint;
  }
  if (draws == nullptr || count == 0u) {
    return;
  }
  m_packed_draws.assign(draws, draws + count);
  m_sorted_draws.assign(draws, draws + count);
  m_instance_cpu.resize(count);
  uint32_t max_slot = 0u;
  bool any_valid = false;
  for (uint32_t i = 0u; i < count; ++i) {
    GpuDrivenInstanceGpu inst{};
    inst.world = draws[i].model;
    inst.normal_matrix =
        glm::inverseTranspose(glm::mat4(glm::mat3(draws[i].model)));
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
    m_packed_index_by_entity.assign(static_cast<size_t>(max_slot) + 1u, ~0u);
    for (uint32_t i = 0u; i < count; ++i) {
      if (isValid(draws[i].entity_id)) {
        const uint32_t slot = entitySlotIndex(draws[i].entity_id);
        m_packed_index_by_entity[slot] = i;
      }
    }
  }
}

void GpuDrivenRenderer::setPackedIndexForHeadlessTest(uint32_t slot,
                                                      uint32_t packed_index) {
  if (slot >= m_packed_index_by_entity.size()) {
    m_packed_index_by_entity.resize(static_cast<size_t>(slot) + 1u, ~0u);
  }
  m_packed_index_by_entity[slot] = packed_index;
}

void GpuDrivenRenderer::updateInstanceTransformsForHeadlessTest(
    const GpuDrivenDraw* draws, uint32_t count, JobSystem* job_system) {
  updateInstanceTransforms(draws, count, job_system);
}

void GpuDrivenRenderer::updateCullDescriptors(uint32_t frame, VkDescriptorSet set,
                                              VulkanBuffer* ubo, VkImageView hiz_view,
                                              bool hiz_enabled, bool shadow) {
  ASSERT(set != VK_NULL_HANDLE);
  ASSERT(ubo != nullptr);
  if (shadow && m_shadow_cull_desc_written[frame]) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorBufferInfo ubo_info{};
  ubo_info.buffer = ubo->getBuffer();
  ubo_info.range = sizeof(GpuDrivenCullUniforms);
  VkDescriptorBufferInfo instances{};
  instances.buffer = buffers.instances->getBuffer();
  instances.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo meshlets{};
  meshlets.buffer = buffers.meshlets->getBuffer();
  meshlets.range = VK_WHOLE_SIZE;
  VkDescriptorImageInfo hiz{};
  hiz.imageView = hiz_enabled ? hiz_view : m_dummy_hiz_view;
  hiz.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  hiz.sampler = m_hiz_sampler;
  auto ssbo = [](VulkanBuffer* buf) {
    VkDescriptorBufferInfo info{};
    info.buffer = buf->getBuffer();
    info.range = VK_WHOLE_SIZE;
    return info;
  };
  VkDescriptorBufferInfo batch_bases = ssbo(buffers.batch_bases.get());
  VkDescriptorBufferInfo unique_counts = ssbo(buffers.unique_counts.get());
  VkDescriptorBufferInfo unique_firsts = ssbo(buffers.unique_firsts.get());
  VkDescriptorBufferInfo compact_bases = ssbo(buffers.compact_bases.get());
  VkDescriptorBufferInfo early_inst =
      ssbo(shadow ? buffers.shadow_instance_counts.get()
                  : buffers.early_instance_counts.get());
  VkDescriptorBufferInfo late_inst =
      ssbo(shadow ? m_shadow_dummy_ssbo.get()
                  : buffers.late_instance_counts.get());
  VkDescriptorBufferInfo early_ids =
      ssbo(shadow ? buffers.shadow_compact_ids.get()
                  : buffers.early_compact_ids.get());
  VkDescriptorBufferInfo late_ids =
      ssbo(shadow ? m_shadow_dummy_ssbo.get()
                  : buffers.late_compact_ids.get());
  VkWriteDescriptorSet writes[13]{};
  for (uint32_t i = 0; i < 13; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = set;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  }
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
  writes[0].pBufferInfo = &ubo_info;
  writes[1].dstBinding = 1;
  writes[1].pBufferInfo = &instances;
  writes[2].dstBinding = 2;
  writes[2].pBufferInfo = &meshlets;
  writes[3].dstBinding = 3;
  writes[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[3].pImageInfo = &hiz;
  writes[4].dstBinding = 4;
  writes[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[4].pImageInfo = &hiz;
  writes[5].dstBinding = 5;
  writes[5].pBufferInfo = &batch_bases;
  writes[6].dstBinding = 6;
  writes[6].pBufferInfo = &unique_counts;
  writes[7].dstBinding = 7;
  writes[7].pBufferInfo = &unique_firsts;
  writes[8].dstBinding = 8;
  writes[8].pBufferInfo = &compact_bases;
  writes[9].dstBinding = 9;
  writes[9].pBufferInfo = &early_inst;
  writes[10].dstBinding = 10;
  writes[10].pBufferInfo = &late_inst;
  writes[11].dstBinding = 11;
  writes[11].pBufferInfo = &early_ids;
  writes[12].dstBinding = 12;
  writes[12].pBufferInfo = &late_ids;
  vkUpdateDescriptorSets(m_context->getDevice(), 13, writes, 0, nullptr);
  if (shadow) {
    m_shadow_cull_desc_written[frame] = true;
  }
}

bool GpuDrivenRenderer::compactIndirectEnabled() const {
  return m_context != nullptr && m_context->drawIndirectCountEnabled();
}

bool GpuDrivenRenderer::meshTaskSurvivingDispatchEnabled() const {
  if (!compactIndirectEnabled() || m_context == nullptr ||
      m_mesh_task_pack_pipeline == VK_NULL_HANDLE) {
    return false;
  }
  return m_context->cmdDrawMeshTasksIndirectCountEXT() != nullptr ||
         m_context->cmdDrawMeshTasksIndirectEXT() != nullptr;
}

void GpuDrivenRenderer::updateMeshTaskPackDescriptors(uint32_t frame, bool shadow,
                                                      uint32_t view_slot) {
  view_slot %= k_view_slots;
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorSet set = shadow ? m_shadow_mesh_task_pack_sets[frame]
                               : m_mesh_task_pack_sets[frame][view_slot];
  VulkanBuffer* pack_ubo = shadow ? buffers.shadow_mesh_task_pack_ubo.get()
                                  : buffers.mesh_task_pack_ubo[view_slot].get();
  if (set == VK_NULL_HANDLE || pack_ubo == nullptr) {
    return;
  }
  auto ssbo = [](VulkanBuffer* buf) {
    VkDescriptorBufferInfo info{};
    info.buffer = buf->getBuffer();
    info.range = VK_WHOLE_SIZE;
    return info;
  };
  VkDescriptorBufferInfo ubo_info{};
  ubo_info.buffer = pack_ubo->getBuffer();
  ubo_info.range = sizeof(GpuDrivenMeshTaskPackUniforms);
  VkDescriptorBufferInfo early_counts =
      ssbo(shadow ? buffers.shadow_counts.get() : buffers.early_counts.get());
  VkDescriptorBufferInfo late_counts = ssbo(buffers.late_counts.get());
  VkDescriptorBufferInfo early_cmds = ssbo(
      shadow ? buffers.shadow_mesh_task_cmds.get() : buffers.early_mesh_task_cmds.get());
  VkDescriptorBufferInfo late_cmds = ssbo(buffers.late_mesh_task_cmds.get());
  VkDescriptorBufferInfo early_draws = ssbo(
      shadow ? buffers.shadow_mesh_task_draw_counts.get()
             : buffers.early_mesh_task_draw_counts.get());
  VkDescriptorBufferInfo late_draws =
      ssbo(buffers.late_mesh_task_draw_counts.get());
  VkWriteDescriptorSet writes[7]{};
  for (uint32_t i = 0; i < 7; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = set;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  }
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].pBufferInfo = &ubo_info;
  writes[1].dstBinding = 1;
  writes[1].pBufferInfo = &early_counts;
  writes[2].dstBinding = 2;
  writes[2].pBufferInfo = &late_counts;
  writes[3].dstBinding = 3;
  writes[3].pBufferInfo = &early_cmds;
  writes[4].dstBinding = 4;
  writes[4].pBufferInfo = &late_cmds;
  writes[5].dstBinding = 5;
  writes[5].pBufferInfo = &early_draws;
  writes[6].dstBinding = 6;
  writes[6].pBufferInfo = &late_draws;
  vkUpdateDescriptorSets(m_context->getDevice(), 7, writes, 0, nullptr);
}

void GpuDrivenRenderer::dispatchMeshTaskCmdPack(VkCommandBuffer cmd,
                                                uint32_t frame,
                                                uint32_t view_slot) {
  if (!meshTaskSurvivingDispatchEnabled()) {
    return;
  }
  view_slot %= k_view_slots;
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorSet set = m_mesh_task_pack_sets[frame][view_slot];
  VulkanBuffer* ubo = buffers.mesh_task_pack_ubo[view_slot].get();
  if (set == VK_NULL_HANDLE || ubo == nullptr ||
      buffers.early_mesh_task_cmds == nullptr) {
    return;
  }
  const uint32_t batch_count =
      eastl::max(1u, static_cast<uint32_t>(m_batches.size()));
  GpuDrivenMeshTaskPackUniforms uniforms{};
  uniforms.batch_count = batch_count;
  uniforms.pack_shadow = 0u;
  ubo->upload(&uniforms, sizeof(uniforms));
  updateMeshTaskPackDescriptors(frame, false, view_slot);

  VkBuffer early_cmds = buffers.early_mesh_task_cmds->getBuffer();
  VkBuffer late_cmds = buffers.late_mesh_task_cmds->getBuffer();
  VkBuffer early_draws = buffers.early_mesh_task_draw_counts->getBuffer();
  VkBuffer late_draws = buffers.late_mesh_task_draw_counts->getBuffer();
  const VkDeviceSize cmd_bytes =
      static_cast<VkDeviceSize>(sizeof(DrawMeshTasksIndirectCommand) * batch_count);
  const VkDeviceSize draw_bytes =
      static_cast<VkDeviceSize>(sizeof(uint32_t) * batch_count);
  const VkAccessFlags fill_src = VK_ACCESS_INDIRECT_COMMAND_READ_BIT |
                                 VK_ACCESS_SHADER_READ_BIT |
                                 VK_ACCESS_SHADER_WRITE_BIT;
  const VkPipelineStageFlags fill_src_stage =
      VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
      VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT | VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
  cmdBufferBarrier(cmd, early_cmds, fill_src, VK_ACCESS_TRANSFER_WRITE_BIT,
                   fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT);
  cmdBufferBarrier(cmd, late_cmds, fill_src, VK_ACCESS_TRANSFER_WRITE_BIT,
                   fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT);
  cmdBufferBarrier(cmd, early_draws, fill_src, VK_ACCESS_TRANSFER_WRITE_BIT,
                   fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT);
  cmdBufferBarrier(cmd, late_draws, fill_src, VK_ACCESS_TRANSFER_WRITE_BIT,
                   fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdFillBuffer(cmd, early_cmds, 0, cmd_bytes, 0);
  vkCmdFillBuffer(cmd, late_cmds, 0, cmd_bytes, 0);
  vkCmdFillBuffer(cmd, early_draws, 0, draw_bytes, 0);
  vkCmdFillBuffer(cmd, late_draws, 0, draw_bytes, 0);
  cmdBufferBarrier(cmd, early_cmds, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, late_cmds, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, early_draws, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, late_draws, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, ubo->getBuffer(), VK_ACCESS_HOST_WRITE_BIT,
                   VK_ACCESS_UNIFORM_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_mesh_task_pack_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                          m_mesh_task_pack_pipe_layout, 0, 1, &set, 0, nullptr);
  const uint32_t groups = (batch_count + 63u) / 64u;
  vkCmdDispatch(cmd, groups, 1, 1);
  cmdBufferBarrier(cmd, early_cmds, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);
  cmdBufferBarrier(cmd, late_cmds, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);
  cmdBufferBarrier(cmd, early_draws, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);
  cmdBufferBarrier(cmd, late_draws, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);
}

void GpuDrivenRenderer::dispatchShadowMeshTaskPack(VkCommandBuffer cmd,
                                                     uint32_t frame) {
  if (!meshTaskSurvivingDispatchEnabled()) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorSet set = m_shadow_mesh_task_pack_sets[frame];
  VulkanBuffer* ubo = buffers.shadow_mesh_task_pack_ubo.get();
  if (set == VK_NULL_HANDLE || ubo == nullptr ||
      buffers.shadow_mesh_task_cmds == nullptr ||
      buffers.shadow_counts == nullptr) {
    return;
  }
  const uint32_t batch_count =
      eastl::max(1u, static_cast<uint32_t>(m_batches.size()));
  GpuDrivenMeshTaskPackUniforms uniforms{};
  uniforms.batch_count = batch_count;
  uniforms.pack_shadow = 1u;
  ubo->upload(&uniforms, sizeof(uniforms));
  updateMeshTaskPackDescriptors(frame, true);

  VkBuffer task_cmds = buffers.shadow_mesh_task_cmds->getBuffer();
  VkBuffer draw_counts = buffers.shadow_mesh_task_draw_counts->getBuffer();
  const VkDeviceSize cmd_bytes =
      static_cast<VkDeviceSize>(sizeof(DrawMeshTasksIndirectCommand) * batch_count);
  const VkDeviceSize draw_bytes =
      static_cast<VkDeviceSize>(sizeof(uint32_t) * batch_count);
  const VkAccessFlags fill_src = VK_ACCESS_INDIRECT_COMMAND_READ_BIT |
                                 VK_ACCESS_SHADER_READ_BIT |
                                 VK_ACCESS_SHADER_WRITE_BIT;
  const VkPipelineStageFlags fill_src_stage =
      VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
      VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT | VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
  cmdBufferBarrier(cmd, task_cmds, fill_src, VK_ACCESS_TRANSFER_WRITE_BIT,
                   fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT);
  cmdBufferBarrier(cmd, draw_counts, fill_src, VK_ACCESS_TRANSFER_WRITE_BIT,
                   fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdFillBuffer(cmd, task_cmds, 0, cmd_bytes, 0);
  vkCmdFillBuffer(cmd, draw_counts, 0, draw_bytes, 0);
  cmdBufferBarrier(cmd, task_cmds, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, draw_counts, VK_ACCESS_TRANSFER_WRITE_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, buffers.shadow_counts->getBuffer(),
                   VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT,
                   VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, ubo->getBuffer(), VK_ACCESS_HOST_WRITE_BIT,
                   VK_ACCESS_UNIFORM_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_mesh_task_pack_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                          m_mesh_task_pack_pipe_layout, 0, 1, &set, 0, nullptr);
  vkCmdDispatch(cmd, (batch_count + 63u) / 64u, 1, 1);
  cmdBufferBarrier(cmd, task_cmds, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);
  cmdBufferBarrier(cmd, draw_counts, VK_ACCESS_SHADER_WRITE_BIT,
                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);
}

void GpuDrivenRenderer::recordMeshTasksForBatch(VkCommandBuffer cmd, uint32_t frame,
                                                 bool late, uint32_t batch_i,
                                                 uint32_t meshlet_count,
                                                 bool shadow_view) {
  // Color draws one task per unique meshlet. Emit stores that meshlet's
  // command at commands[uniqueLocal]; instanceCount is 0 when it was culled,
  // so the extra tasks no-op. IndirectCount used a single groupCount that the
  // shadow pack could retarget before submit, which dropped the forest to
  // meshlet 0 (or to nothing) whenever a VSM page redrew.
  if (!shadow_view && meshlet_count > 0u &&
      m_context->cmdDrawMeshTasksEXT() != nullptr) {
    (void)late;
    (void)batch_i;
    m_context->cmdDrawMeshTasksEXT()(cmd, meshlet_count, 1, 1);
    return;
  }
  if (meshTaskSurvivingDispatchEnabled()) {
    FrameBuffers& buffers = m_frames[frame];
    if (shadow_view && (buffers.shadow_mesh_task_cmds == nullptr ||
                        buffers.shadow_mesh_task_draw_counts == nullptr)) {
      return;
    }
    VkBuffer task_cmds = shadow_view ? buffers.shadow_mesh_task_cmds->getBuffer()
                         : late       ? buffers.late_mesh_task_cmds->getBuffer()
                                      : buffers.early_mesh_task_cmds->getBuffer();
    VkBuffer draw_counts = shadow_view
                               ? buffers.shadow_mesh_task_draw_counts->getBuffer()
                           : late ? buffers.late_mesh_task_draw_counts->getBuffer()
                                  : buffers.early_mesh_task_draw_counts->getBuffer();
    const VkDeviceSize cmd_offset =
        static_cast<VkDeviceSize>(batch_i) * sizeof(DrawMeshTasksIndirectCommand);
    const uint32_t stride =
        static_cast<uint32_t>(sizeof(DrawMeshTasksIndirectCommand));
    // One {surviving,1,1} per batch — not N×{1,1,1} (that resets dtid).
    if (const PFN_vkCmdDrawMeshTasksIndirectCountEXT draw_count =
            m_context->cmdDrawMeshTasksIndirectCountEXT()) {
      draw_count(cmd, task_cmds, cmd_offset, draw_counts,
                 static_cast<VkDeviceSize>(batch_i) * sizeof(uint32_t), 1u, stride);
      return;
    }
    if (const PFN_vkCmdDrawMeshTasksIndirectEXT draw_indirect =
            m_context->cmdDrawMeshTasksIndirectEXT()) {
      draw_indirect(cmd, task_cmds, cmd_offset, 1u, stride);
      return;
    }
  }
  m_context->cmdDrawMeshTasksEXT()(cmd, meshlet_count, 1, 1);
}

bool GpuDrivenRenderer::latePassEnabled() const {
  return m_late_pass_enabled;
}

void GpuDrivenRenderer::copyHudCounts(VkCommandBuffer cmd, uint32_t frame) {
  FrameBuffers& buffers = m_frames[frame];
  const uint32_t batch_count = static_cast<uint32_t>(m_batches.size());
  if (batch_count == 0 || buffers.early_count_readback == nullptr ||
      buffers.late_count_readback == nullptr) {
    m_hud_copied_batches[frame] = 0;
    return;
  }
  const VkDeviceSize bytes =
      static_cast<VkDeviceSize>(sizeof(uint32_t) * batch_count);
  VkBufferCopy copy{};
  copy.size = bytes;
  vkCmdCopyBuffer(cmd, buffers.early_counts->getBuffer(),
                  buffers.early_count_readback->getBuffer(), 1, &copy);
  vkCmdCopyBuffer(cmd, buffers.late_counts->getBuffer(),
                  buffers.late_count_readback->getBuffer(), 1, &copy);
  cmdBufferBarrier(cmd, buffers.early_count_readback->getBuffer(),
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT);
  cmdBufferBarrier(cmd, buffers.late_count_readback->getBuffer(),
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT);
  m_hud_copied_batches[frame] = batch_count;
}

void GpuDrivenRenderer::harvestHudCounts(uint32_t frame) {
  frame %= k_frames;
  FrameBuffers& buffers = m_frames[frame];
  const uint32_t n = m_hud_copied_batches[frame];
  if (n == 0 || n > k_max_mesh_batches ||
      buffers.early_count_readback == nullptr ||
      buffers.late_count_readback == nullptr) {
    return;
  }
  uint32_t early[k_max_mesh_batches];
  uint32_t late[k_max_mesh_batches];
  const VkDeviceSize bytes = static_cast<VkDeviceSize>(sizeof(uint32_t) * n);
  if (!buffers.early_count_readback->download(early, bytes) ||
      !buffers.late_count_readback->download(late, bytes)) {
    return;
  }
  m_surviving_early = sumCompactCountBuffer(early, n);
  m_surviving_late = sumCompactCountBuffer(late, n);
  static uint32_t s_logged_survivors = 0;
  if (s_logged_survivors < 6u) {
    ++s_logged_survivors;
    LOG_INFO("[GpuDrivenRenderer] mesh survivors early={} late={} batches={}",
             m_surviving_early, m_surviving_late, n);
  }
}

void GpuDrivenRenderer::updateEmitDescriptors(uint32_t frame, bool shadow,
                                              uint32_t view_slot) {
  view_slot %= k_view_slots;
  if (shadow && m_shadow_emit_desc_written[frame]) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorSet set =
      shadow ? m_shadow_emit_sets[frame] : m_emit_sets[frame][view_slot];
  VulkanBuffer* ubo = shadow ? buffers.shadow_emit_ubo.get()
                             : buffers.emit_ubo[view_slot].get();
  ASSERT(set != VK_NULL_HANDLE);
  ASSERT(ubo != nullptr);
  auto ssbo = [](VulkanBuffer* buf) {
    VkDescriptorBufferInfo info{};
    info.buffer = buf->getBuffer();
    info.range = VK_WHOLE_SIZE;
    return info;
  };
  VkDescriptorBufferInfo ubo_info{};
  ubo_info.buffer = ubo->getBuffer();
  ubo_info.range = sizeof(GpuDrivenEmitUniforms);
  VkDescriptorBufferInfo meshlets = ssbo(buffers.meshlets.get());
  VkDescriptorBufferInfo unique_expanded = ssbo(buffers.unique_expanded.get());
  VkDescriptorBufferInfo unique_batch = ssbo(buffers.unique_batch.get());
  VkDescriptorBufferInfo batch_bases = ssbo(buffers.batch_bases.get());
  VkDescriptorBufferInfo unique_firsts = ssbo(buffers.unique_firsts.get());
  VkDescriptorBufferInfo compact_bases = ssbo(buffers.compact_bases.get());
  VkDescriptorBufferInfo early_inst =
      ssbo(shadow ? buffers.shadow_instance_counts.get()
                  : buffers.early_instance_counts.get());
  VkDescriptorBufferInfo late_inst =
      ssbo(shadow ? m_shadow_dummy_ssbo.get()
                  : buffers.late_instance_counts.get());
  VkDescriptorBufferInfo early_cmds =
      ssbo(shadow ? buffers.shadow_cmds.get() : buffers.early_cmds.get());
  VkDescriptorBufferInfo late_cmds =
      ssbo(shadow ? m_shadow_dummy_ssbo.get() : buffers.late_cmds.get());
  VkDescriptorBufferInfo early_counts =
      ssbo(shadow ? buffers.shadow_counts.get() : buffers.early_counts.get());
  VkDescriptorBufferInfo late_counts =
      ssbo(shadow ? m_shadow_dummy_ssbo.get() : buffers.late_counts.get());
  VkWriteDescriptorSet writes[13]{};
  for (uint32_t i = 0; i < 13; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = set;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  }
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].pBufferInfo = &ubo_info;
  writes[1].dstBinding = 1;
  writes[1].pBufferInfo = &meshlets;
  writes[2].dstBinding = 2;
  writes[2].pBufferInfo = &unique_expanded;
  writes[3].dstBinding = 3;
  writes[3].pBufferInfo = &unique_batch;
  writes[4].dstBinding = 4;
  writes[4].pBufferInfo = &batch_bases;
  writes[5].dstBinding = 5;
  writes[5].pBufferInfo = &unique_firsts;
  writes[6].dstBinding = 6;
  writes[6].pBufferInfo = &compact_bases;
  writes[7].dstBinding = 7;
  writes[7].pBufferInfo = &early_inst;
  writes[8].dstBinding = 8;
  writes[8].pBufferInfo = &late_inst;
  writes[9].dstBinding = 9;
  writes[9].pBufferInfo = &early_cmds;
  writes[10].dstBinding = 10;
  writes[10].pBufferInfo = &late_cmds;
  writes[11].dstBinding = 11;
  writes[11].pBufferInfo = &early_counts;
  writes[12].dstBinding = 12;
  writes[12].pBufferInfo = &late_counts;
  vkUpdateDescriptorSets(m_context->getDevice(), 13, writes, 0, nullptr);
  if (shadow) {
    m_shadow_emit_desc_written[frame] = true;
  }
}

void GpuDrivenRenderer::dispatchCull(VkCommandBuffer cmd, uint32_t frame,
                                     VkDescriptorSet set, VulkanBuffer* ubo,
                                     const glm::mat4& view_projection,
                                     const glm::vec3& camera, bool hiz_enabled,
                                     bool skip_cone, bool shadow, bool casters_only,
                                     const uint32_t* link_ids, uint32_t link_count,
                                     VkDeviceSize ubo_offset) {
  if (m_meshlet_count == 0 || m_unique_meshlet_count == 0 ||
      m_cull_pipeline == VK_NULL_HANDLE || set == VK_NULL_HANDLE ||
      ubo == nullptr) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  VkBuffer early_inst = shadow ? buffers.shadow_instance_counts->getBuffer()
                               : buffers.early_instance_counts->getBuffer();
  VkBuffer late_inst = shadow ? VK_NULL_HANDLE
                              : buffers.late_instance_counts->getBuffer();
  VkBuffer early_ids = shadow ? buffers.shadow_compact_ids->getBuffer()
                              : buffers.early_compact_ids->getBuffer();
  VkBuffer late_ids = shadow ? VK_NULL_HANDLE
                             : buffers.late_compact_ids->getBuffer();
  const VkAccessFlags fill_src_access =
      VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
  const VkPipelineStageFlags fill_src_stage =
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
      VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT |
      VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
  {
    VkBufferMemoryBarrier pre[4]{};
    uint32_t n = 0u;
    pre[n++] = makeBufferBarrier(early_inst, fill_src_access,
                                 VK_ACCESS_TRANSFER_WRITE_BIT);
    if (late_inst != VK_NULL_HANDLE) {
      pre[n++] = makeBufferBarrier(late_inst, fill_src_access,
                                   VK_ACCESS_TRANSFER_WRITE_BIT);
    }
    vkCmdPipelineBarrier(cmd, fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                         0, nullptr, n, pre, 0, nullptr);
  }
  {
    VkBufferMemoryBarrier id_pre[2]{};
    uint32_t n = 0u;
    id_pre[n++] = makeBufferBarrier(early_ids, fill_src_access,
                                    VK_ACCESS_SHADER_WRITE_BIT);
    if (late_ids != VK_NULL_HANDLE) {
      id_pre[n++] = makeBufferBarrier(late_ids, fill_src_access,
                                      VK_ACCESS_SHADER_WRITE_BIT);
    }
    vkCmdPipelineBarrier(cmd, fill_src_stage,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, n,
                         id_pre, 0, nullptr);
  }

  const uint32_t prev = (frame + k_frames - 1u) % k_frames;
  const bool can_hiz = hiz_enabled && m_hiz[prev].built;
  if (!shadow) {
    m_late_pass_enabled = can_hiz;
  }
  updateCullDescriptors(frame, set, ubo, m_hiz[prev].sampled_view, can_hiz,
                        shadow);

  GpuDrivenCullUniforms uniforms{};
  uniforms.view_projection = view_projection;
  uniforms.camera_position = glm::vec4(camera, 1.0f);
  extractFrustumPlanes(view_projection, uniforms.frustum_planes);
  uniforms.meshlet_count = m_meshlet_count;
  uniforms.hiz_enabled = can_hiz ? 1u : 0u;
  uniforms.hiz_mip_count = m_hiz[prev].mip_count;
  uniforms.skip_cone = skip_cone ? 1u : 0u;
  uniforms.compact_commands = compactIndirectEnabled() ? 1u : 0u;
  uniforms.hiz_size = glm::vec4(static_cast<float>(m_hiz[prev].width),
                                static_cast<float>(m_hiz[prev].height), 0.0f, 0.0f);
  uniforms.casters_only = casters_only ? 1u : 0u;
  uniforms.link_count = 0u;
  if (link_ids != nullptr && link_count > 0u) {
    uniforms.link_count = eastl::min(link_count, 16u);
    for (uint32_t i = 0; i < uniforms.link_count; ++i) {
      uniforms.link_ids[i >> 2u][i & 3u] = link_ids[i];
    }
  }
  if (shadow && ubo->mappedPtr() != nullptr) {
    std::memcpy(static_cast<uint8_t*>(ubo->mappedPtr()) + ubo_offset, &uniforms,
                sizeof(uniforms));
  } else {
    ubo->uploadAt(ubo_offset, &uniforms, sizeof(uniforms));
  }

  const VkDeviceSize inst_bytes =
      static_cast<VkDeviceSize>(sizeof(uint32_t) * m_unique_meshlet_count);
  vkCmdFillBuffer(cmd, early_inst, 0, inst_bytes, 0);
  if (late_inst != VK_NULL_HANDLE) {
    vkCmdFillBuffer(cmd, late_inst, 0, inst_bytes, 0);
  }
  const VkPipelineStageFlags graphics_shader_stages =
      VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
      VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT |
      VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
  {
    VkBufferMemoryBarrier fill_done[2]{};
    uint32_t n = 0u;
    fill_done[n++] = makeBufferBarrier(early_inst, VK_ACCESS_TRANSFER_WRITE_BIT,
                                       VK_ACCESS_SHADER_WRITE_BIT);
    if (late_inst != VK_NULL_HANDLE) {
      fill_done[n++] = makeBufferBarrier(
          late_inst, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    }
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, n,
                         fill_done, 0, nullptr);
  }

  // Host-written static buffers only need one barrier per frame after upload
  // (avoids 6-8 redundant HOST_WRITE barriers on every shadow page).
  if (!shadow || !m_static_buffers_barriered[frame]) {
    VkBufferMemoryBarrier host_barriers[7]{
        makeBufferBarrier(buffers.instances->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(buffers.meshlets->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(buffers.batch_bases->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(buffers.unique_counts->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(buffers.unique_firsts->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(buffers.compact_bases->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(ubo->getBuffer(), VK_ACCESS_HOST_WRITE_BIT,
                          VK_ACCESS_UNIFORM_READ_BIT),
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                             graphics_shader_stages,
                         0, 0, nullptr, 7, host_barriers, 0, nullptr);
    if (shadow) {
      m_static_buffers_barriered[frame] = true;
    }
  } else {
    cmdBufferBarrier(cmd, ubo->getBuffer(), VK_ACCESS_HOST_WRITE_BIT,
                     VK_ACCESS_UNIFORM_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_cull_pipeline);
  const uint32_t dynamic_offset = static_cast<uint32_t>(ubo_offset);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_cull_pipe_layout, 0,
                          1, &set, 1, &dynamic_offset);
  const uint32_t groups = (m_meshlet_count + 63u) / 64u;
  vkCmdDispatch(cmd, groups, 1, 1);
  const VkAccessFlags compact_dst_access = VK_ACCESS_SHADER_READ_BIT;
  const VkPipelineStageFlags compact_dst_stage =
      shadow ? (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                VK_PIPELINE_STAGE_VERTEX_SHADER_BIT)
             : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | graphics_shader_stages);
  {
    VkBufferMemoryBarrier post[5]{};
    uint32_t n = 0u;
    post[n++] = makeBufferBarrier(early_inst, VK_ACCESS_SHADER_WRITE_BIT,
                                  compact_dst_access);
    if (late_inst != VK_NULL_HANDLE) {
      post[n++] = makeBufferBarrier(late_inst, VK_ACCESS_SHADER_WRITE_BIT,
                                    compact_dst_access);
    }
    post[n++] = makeBufferBarrier(early_ids, VK_ACCESS_SHADER_WRITE_BIT,
                                  compact_dst_access);
    if (late_ids != VK_NULL_HANDLE) {
      post[n++] = makeBufferBarrier(late_ids, VK_ACCESS_SHADER_WRITE_BIT,
                                    compact_dst_access);
    }
    if (!shadow) {
      post[n++] = makeBufferBarrier(buffers.instances->getBuffer(),
                                    VK_ACCESS_SHADER_READ_BIT,
                                    VK_ACCESS_SHADER_READ_BIT);
    }
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         compact_dst_stage, 0, 0, nullptr, n, post, 0, nullptr);
  }
}

void GpuDrivenRenderer::dispatchEmit(VkCommandBuffer cmd, uint32_t frame,
                                     bool shadow, uint32_t view_slot,
                                     bool pack_mesh_tasks) {
  if (m_unique_meshlet_count == 0 || m_emit_pipeline == VK_NULL_HANDLE) {
    return;
  }
  view_slot %= k_view_slots;
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorSet set =
      shadow ? m_shadow_emit_sets[frame] : m_emit_sets[frame][view_slot];
  VulkanBuffer* ubo = shadow ? buffers.shadow_emit_ubo.get()
                             : buffers.emit_ubo[view_slot].get();
  if (set == VK_NULL_HANDLE || ubo == nullptr) {
    return;
  }
  VkBuffer early_cmds = shadow ? buffers.shadow_cmds->getBuffer()
                               : buffers.early_cmds->getBuffer();
  VkBuffer late_cmds = shadow ? VK_NULL_HANDLE : buffers.late_cmds->getBuffer();
  VkBuffer early_counts = shadow ? buffers.shadow_counts->getBuffer()
                                 : buffers.early_counts->getBuffer();
  VkBuffer late_counts =
      shadow ? VK_NULL_HANDLE : buffers.late_counts->getBuffer();
  // Same PRIMARY may already have Viewport G-buffer INDIRECT_COMMAND_READ and
  // a HUD vkCmdCopyBuffer TRANSFER_READ on these buffers (Camera Preview recull).
  const VkAccessFlags fill_src_access = VK_ACCESS_INDIRECT_COMMAND_READ_BIT |
                                        VK_ACCESS_TRANSFER_READ_BIT |
                                        VK_ACCESS_SHADER_READ_BIT |
                                        VK_ACCESS_SHADER_WRITE_BIT;
  const VkPipelineStageFlags fill_src_stage =
      VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT |
      VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT |
      VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT |
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  {
    VkBufferMemoryBarrier pre[4]{};
    uint32_t n = 0u;
    pre[n++] = makeBufferBarrier(early_cmds, fill_src_access,
                                 VK_ACCESS_TRANSFER_WRITE_BIT);
    if (late_cmds != VK_NULL_HANDLE) {
      pre[n++] = makeBufferBarrier(late_cmds, fill_src_access,
                                   VK_ACCESS_TRANSFER_WRITE_BIT);
    }
    pre[n++] = makeBufferBarrier(early_counts, fill_src_access,
                                 VK_ACCESS_TRANSFER_WRITE_BIT);
    if (late_counts != VK_NULL_HANDLE) {
      pre[n++] = makeBufferBarrier(late_counts, fill_src_access,
                                   VK_ACCESS_TRANSFER_WRITE_BIT);
    }
    vkCmdPipelineBarrier(cmd, fill_src_stage, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                         0, nullptr, n, pre, 0, nullptr);
  }

  updateEmitDescriptors(frame, shadow, view_slot);

  GpuDrivenEmitUniforms uniforms{};
  uniforms.unique_count = m_unique_meshlet_count;
  // Camera commands stay at uniqueLocal so DrawMeshTasks(meshlet_count) can
  // read them. Shadow keeps the compact prefix for its indirect group count.
  uniforms.compact_commands =
      shadow && compactIndirectEnabled() ? 1u : 0u;
  uniforms.skip_late = shadow ? 1u : 0u;
  if (shadow && ubo->mappedPtr() != nullptr) {
    std::memcpy(ubo->mappedPtr(), &uniforms, sizeof(uniforms));
    ubo->flushRange(0, sizeof(uniforms));
  } else {
    ubo->upload(&uniforms, sizeof(uniforms));
  }

  const uint32_t batch_count =
      eastl::max(1u, static_cast<uint32_t>(m_batches.size()));
  const VkDeviceSize count_bytes =
      static_cast<VkDeviceSize>(sizeof(uint32_t) * batch_count);
  const VkDeviceSize cmd_bytes = static_cast<VkDeviceSize>(
      sizeof(DrawIndexedIndirectCommand) * m_unique_meshlet_count);
  vkCmdFillBuffer(cmd, early_counts, 0, count_bytes, 0);
  if (late_counts != VK_NULL_HANDLE) {
    vkCmdFillBuffer(cmd, late_counts, 0, count_bytes, 0);
  }
  vkCmdFillBuffer(cmd, early_cmds, 0, cmd_bytes, 0);
  if (late_cmds != VK_NULL_HANDLE) {
    vkCmdFillBuffer(cmd, late_cmds, 0, cmd_bytes, 0);
  }
  {
    VkBufferMemoryBarrier fill_done[4]{};
    uint32_t n = 0u;
    fill_done[n++] = makeBufferBarrier(early_counts,
                                       VK_ACCESS_TRANSFER_WRITE_BIT,
                                       VK_ACCESS_SHADER_WRITE_BIT);
    if (late_counts != VK_NULL_HANDLE) {
      fill_done[n++] = makeBufferBarrier(late_counts,
                                         VK_ACCESS_TRANSFER_WRITE_BIT,
                                         VK_ACCESS_SHADER_WRITE_BIT);
    }
    fill_done[n++] = makeBufferBarrier(early_cmds, VK_ACCESS_TRANSFER_WRITE_BIT,
                                       VK_ACCESS_SHADER_WRITE_BIT);
    if (late_cmds != VK_NULL_HANDLE) {
      fill_done[n++] = makeBufferBarrier(
          late_cmds, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    }
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, n,
                         fill_done, 0, nullptr);
  }
  if (!shadow) {
    VkBufferMemoryBarrier host_barriers[3]{
        makeBufferBarrier(buffers.unique_expanded->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(buffers.unique_batch->getBuffer(),
                          VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT),
        makeBufferBarrier(ubo->getBuffer(), VK_ACCESS_HOST_WRITE_BIT,
                          VK_ACCESS_UNIFORM_READ_BIT),
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 3,
                         host_barriers, 0, nullptr);
  } else {
    cmdBufferBarrier(cmd, ubo->getBuffer(), VK_ACCESS_HOST_WRITE_BIT,
                     VK_ACCESS_UNIFORM_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_emit_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_emit_pipe_layout, 0,
                          1, &set, 0, nullptr);
  const uint32_t groups = (m_unique_meshlet_count + 63u) / 64u;
  vkCmdDispatch(cmd, groups, 1, 1);
  if (!shadow) {
    const VkAccessFlags cmd_dst_access =
        VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    const VkPipelineStageFlags cmd_dst_stage =
        VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT |
        VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT |
        VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
    const VkAccessFlags count_dst_access =
        VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT |
        VK_ACCESS_SHADER_READ_BIT;
    const VkPipelineStageFlags count_dst_stage =
        VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT |
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    VkBufferMemoryBarrier post[4]{
        makeBufferBarrier(early_cmds, VK_ACCESS_SHADER_WRITE_BIT,
                          cmd_dst_access),
        makeBufferBarrier(late_cmds, VK_ACCESS_SHADER_WRITE_BIT,
                          cmd_dst_access),
        makeBufferBarrier(early_counts, VK_ACCESS_SHADER_WRITE_BIT,
                          count_dst_access),
        makeBufferBarrier(late_counts, VK_ACCESS_SHADER_WRITE_BIT,
                          count_dst_access),
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         cmd_dst_stage | count_dst_stage, 0, 0, nullptr, 4,
                         post, 0, nullptr);
    if (pack_mesh_tasks) {
      dispatchMeshTaskCmdPack(cmd, frame, view_slot);
    }
  } else {
    VkAccessFlags dst_access = VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    VkPipelineStageFlags dst_stage = VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;
    if (pack_mesh_tasks) {
      dst_access |= VK_ACCESS_SHADER_READ_BIT;
      dst_stage |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
      if (m_mesh_shaders_enabled) {
        dst_stage |= VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT |
                     VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
      }
    }
    VkBufferMemoryBarrier post[2]{
        makeBufferBarrier(early_cmds, VK_ACCESS_SHADER_WRITE_BIT, dst_access),
        makeBufferBarrier(early_counts, VK_ACCESS_SHADER_WRITE_BIT, dst_access),
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, dst_stage,
                         0, 0, nullptr, 2, post, 0, nullptr);
    if (pack_mesh_tasks) {
      dispatchShadowMeshTaskPack(cmd, frame);
    }
  }
}

void GpuDrivenRenderer::uploadAndCull(VkCommandBuffer cmd, uint32_t frame,
                                      const GpuDrivenDraw* draws, uint32_t count,
                                      const ForwardFrameState& frame_state,
                                      bool enable_hiz, bool copy_hud_counts,
                                      uint32_t view_slot) {
  frame %= k_frames;
  view_slot %= k_view_slots;
  const bool primary_view = view_slot == k_viewport_view_slot;
  if (g_runtime_global_context.hostMode() == EngineHostMode::Player) {
    enable_hiz = false;
  }
  if (primary_view) {
    if (m_hiz_effective_enabled && !enable_hiz) {
      for (uint32_t i = 0; i < k_frames; ++i) {
        m_hiz[i].built = false;
      }
    }
    m_hiz_effective_enabled = enable_hiz;
  }
  const GpuDrivenDraw* pack_draws = draws;
  uint32_t pack_count = count;
  PhysicsFrameTrace& trace = PhysicsFrameTrace::current();
  trace.record_gpu_driven_draw_gen = m_source_draw_generation;
  const bool can_skip =
      draws != nullptr && count > 1 && m_identity_fingerprint != 0 &&
      m_source_draw_generation == m_sorted_draw_generation &&
      m_sorted_draws.size() == count;
  if (can_skip) {
    pack_draws = m_sorted_draws.data();
    pack_count = static_cast<uint32_t>(m_sorted_draws.size());
    trace.record_gpu_driven_skip_n = 1;
  } else if (draws != nullptr && count > 1) {
    // One batch per unique GpuMesh. Entity order switches meshes every
    // instance (SE-world ~10k) and hits k_max_mesh_batches=512 after ~575
    // draws, dropping the forest and overflowing some record paths.
    {
      PhysicsFrameTimer copy_timer(&PhysicsFrameTrace::record_copy_ms);
      m_sorted_draws.assign(draws, draws + count);
    }
    {
      PhysicsFrameTimer sort_timer(&PhysicsFrameTrace::record_sort_ms);
      eastl::sort(m_sorted_draws.begin(), m_sorted_draws.end(),
                  [](const GpuDrivenDraw& a, const GpuDrivenDraw& b) {
                    if (a.gpu_mesh != b.gpu_mesh) {
                      return a.gpu_mesh < b.gpu_mesh;
                    }
                    return a.entity_id < b.entity_id;
                  });
    }
    pack_draws = m_sorted_draws.data();
    pack_count = static_cast<uint32_t>(m_sorted_draws.size());
    m_sorted_draw_generation = m_source_draw_generation;
  } else {
    m_sorted_draws.clear();
    m_sorted_draw_generation = m_source_draw_generation;
  }
  uint64_t identity = m_identity_fingerprint;
  uint64_t transforms = m_transform_fingerprint;
  // `scene_static` means the camera moved but the packed mesh *set* did not.
  // That is already `can_skip` (same draw generation + count). Streaming
  // se-world grows the GPU-driven list after the first sparse pack while
  // viewport_render_generation stays still, so scene_static stays true.
  // Skipping the identity hash then keeps the empty pack and the forest
  // never draws (only skinned characters + overlay gizmos).
  if (!can_skip) {
    {
      PhysicsFrameTimer hash_id_timer(&PhysicsFrameTrace::record_hash_identity_ms);
      identity = hashDrawIdentity(pack_draws, pack_count);
    }
    {
      PhysicsFrameTimer hash_xf_timer(&PhysicsFrameTrace::record_hash_transform_ms);
      transforms = hashDrawTransforms(pack_draws, pack_count);
    }
  }
  bool packed_identity_changed = false;
  if (identity != m_identity_fingerprint) {
    {
      PhysicsFrameTimer pack_timer(&PhysicsFrameTrace::record_pack_ms);
      packDraws(pack_draws, pack_count, frame_state);
    }
    m_identity_fingerprint = identity;
    m_transform_fingerprint = transforms;
    packed_identity_changed = true;
  } else if (transforms != m_transform_fingerprint) {
    {
      PhysicsFrameTimer instance_timer(&PhysicsFrameTrace::record_instance_ms);
      updateInstanceTransforms(pack_draws, pack_count, resolveJobSystem());
    }
    m_transform_fingerprint = transforms;
  }
  if (m_instance_count == 0) {
    m_late_pass_enabled = false;
    m_surviving_early = 0;
    m_surviving_late = 0;
    m_hud_copied_batches[frame] = 0;
    return;
  }

  EvaluatedLight scene_lights[k_max_forward_scene_lights];
  uint32_t scene_light_count = 0;
  ForwardMeshUniformData view_ubo{};
  if (primary_view) {
    view_ubo.view = frame_state.view;
    view_ubo.projection = frame_state.projection;
    view_ubo.camera_position = glm::vec4(frame_state.camera_position, 1.0f);
    applyPbrToMeshUniforms(view_ubo, nullptr, frame_state.shading, frame_state,
                           cgltf_alpha_mode_opaque, 0.5f, false,
                           k_invalid_entity_id);
    if (frame_state.live_scene_lighting && frame_state.lighting_scene != nullptr) {
      scene_light_count = static_cast<uint32_t>(buildDeferredLightList(
          *frame_state.lighting_scene, scene_lights, k_max_forward_scene_lights,
          &frame_state.camera_position));
      view_ubo.light_count =
          glm::vec4(static_cast<float>(scene_light_count), 0.0f, 0.0f, 0.0f);
      for (uint32_t i = 0; i < scene_light_count; ++i) {
        packEvaluatedLight(view_ubo.lights[i], scene_lights[i],
                           frame_state.shadow_caster_id, frame_state.shadows_enabled,
                           &frame_state.local_shadows);
      }
    }
    if (frame_state.live_scene_lighting && !frame_state.world_look_enabled) {
      view_ubo.ambient_color =
          glm::max(view_ubo.ambient_color,
                   glm::vec4(k_live_lighting_ambient_floor));
    }

    {
      PhysicsFrameTimer cull_timer(&PhysicsFrameTrace::record_cull_ms);
      const uint64_t lights = hashEvaluatedLights(scene_lights, scene_light_count);
      if (packed_identity_changed || lights != m_lights_fingerprint) {
        uint64_t mask_hash = 14695981039346656037ull;
        if (!frame_state.live_scene_lighting ||
            frame_state.lighting_scene == nullptr) {
          for (uint32_t i = 0; i < m_instance_count; ++i) {
            m_instance_cpu[i].light_mask = 1u;
            mask_hash = hashMix(mask_hash, 1u);
          }
        } else if (scene_light_count == 0u) {
          for (uint32_t i = 0; i < m_instance_count; ++i) {
            m_instance_cpu[i].light_mask = 0u;
            mask_hash = hashMix(mask_hash, 0u);
          }
        } else {
          eastl::vector<EntityId> receiver_entities;
          eastl::vector<uint32_t> masks;
          receiver_entities.resize(m_instance_count);
          masks.resize(m_instance_count);
          for (uint32_t i = 0; i < m_instance_count; ++i) {
            receiver_entities[i] = m_packed_draws[i].entity_id;
          }
          buildGatherLightMasks(*frame_state.lighting_scene, scene_lights,
                                scene_light_count, receiver_entities.data(),
                                m_instance_count, masks.data());
          for (uint32_t i = 0; i < m_instance_count; ++i) {
            m_instance_cpu[i].light_mask = masks[i];
            mask_hash = hashMix(mask_hash, masks[i]);
          }
        }
        m_mask_fingerprint = mask_hash;
        m_lights_fingerprint = lights;
      }
      m_packed_fingerprint = identity ^ transforms ^ m_mask_fingerprint;
    }
  } else if (m_packed_fingerprint == 0) {
    m_packed_fingerprint = identity ^ transforms ^ m_mask_fingerprint;
  }

  FrameBuffers& buffers = m_frames[frame];
  {
    PhysicsFrameTimer upload_timer(&PhysicsFrameTrace::record_upload_ms);
    if (m_uploaded_fingerprint[frame] != m_packed_fingerprint) {
      buffers.instances->upload(m_instance_cpu.data(),
                                sizeof(GpuDrivenInstanceGpu) * m_instance_count);
      m_uploaded_fingerprint[frame] = m_packed_fingerprint;
      m_static_buffers_barriered[frame] = false;
    }
    if (m_uploaded_identity_fingerprint[frame] != m_identity_fingerprint) {
      if (m_meshlet_count > 0) {
        buffers.meshlets->upload(m_meshlet_cpu.data(),
                                 sizeof(GpuDrivenMeshletGpu) * m_meshlet_count);
      }
      if (!m_batch_base_cpu.empty()) {
        buffers.batch_bases->upload(m_batch_base_cpu.data(),
                                    sizeof(uint32_t) * m_batch_base_cpu.size());
      }
      if (!m_unique_count_cpu.empty()) {
        buffers.unique_counts->upload(m_unique_count_cpu.data(),
                                      sizeof(uint32_t) * m_unique_count_cpu.size());
        buffers.unique_firsts->upload(m_unique_first_cpu.data(),
                                      sizeof(uint32_t) * m_unique_first_cpu.size());
      }
      if (!m_compact_base_cpu.empty()) {
        buffers.compact_bases->upload(
            m_compact_base_cpu.data(),
            sizeof(uint32_t) * m_compact_base_cpu.size());
        buffers.unique_batch->upload(m_unique_batch_cpu.data(),
                                     sizeof(uint32_t) * m_unique_batch_cpu.size());
        buffers.unique_expanded->upload(
            m_unique_expanded_cpu.data(),
            sizeof(uint32_t) * m_unique_expanded_cpu.size());
      }
      m_uploaded_identity_fingerprint[frame] = m_identity_fingerprint;
      m_static_buffers_barriered[frame] = false;
    }

    if (primary_view) {
      buffers.view_ubo->upload(&view_ubo, sizeof(view_ubo));
    }

    GpuDrivenGBufferUniformData gbuffer_ubo{};
    gbuffer_ubo.view = frame_state.view;
    gbuffer_ubo.projection = frame_state.projection;
    buffers.gbuffer_ubo[view_slot]->upload(&gbuffer_ubo, sizeof(gbuffer_ubo));

    if (primary_view) {
      GpuDrivenShadowUniformData shadow_ubo{};
      shadow_ubo.light_view = frame_state.light_view;
      shadow_ubo.light_projection = frame_state.light_projection;
      buffers.shadow_ubo->upload(&shadow_ubo, sizeof(shadow_ubo));
    }
  }

  {
    PhysicsFrameTimer cull_timer(&PhysicsFrameTrace::record_cull_ms);
    const bool can_cull = m_meshlet_count > 0 && m_unique_meshlet_count > 0 &&
                         m_cull_pipeline != VK_NULL_HANDLE &&
                         m_emit_pipeline != VK_NULL_HANDLE;
    if (can_cull) {
      if (primary_view) {
        logCpuFrustumCensus(frame_state, m_packed_draws, m_instance_cpu,
                            m_meshlet_cpu);
      }
      dispatchCull(cmd, frame, m_cull_sets[frame][view_slot],
                   buffers.cull_ubo[view_slot].get(),
                   frame_state.projection * frame_state.view,
                   frame_state.camera_position, enable_hiz, false, false, false,
                   nullptr, 0u, 0u);
      dispatchEmit(cmd, frame, false, view_slot);
      if (copy_hud_counts) {
        copyHudCounts(cmd, frame);
      }
    } else if (copy_hud_counts) {
      m_hud_copied_batches[frame] = 0;
    }
    // gbuffer_mesh.slang reads view/projection in the mesh stage. A VS/FS-only
    // barrier left task/mesh on a zero UBO: packed se-world meshlets survived
    // cull (cull_ubo is fine) but rasterized to nothing. Skinned opaque still
    // drew, so the viewport was dog/kid/gizmos on gray.
    const VkPipelineStageFlags mesh_ubo_stages =
        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
        VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT |
        VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
    if (primary_view) {
      cmdBufferBarrier(cmd, buffers.view_ubo->getBuffer(),
                       VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_UNIFORM_READ_BIT,
                       VK_PIPELINE_STAGE_HOST_BIT, mesh_ubo_stages);
      cmdBufferBarrier(cmd, buffers.shadow_ubo->getBuffer(),
                       VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_UNIFORM_READ_BIT,
                       VK_PIPELINE_STAGE_HOST_BIT, mesh_ubo_stages);
    }
    cmdBufferBarrier(cmd, buffers.gbuffer_ubo[view_slot]->getBuffer(),
                     VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_UNIFORM_READ_BIT,
                     VK_PIPELINE_STAGE_HOST_BIT, mesh_ubo_stages);
  }
}

void GpuDrivenRenderer::recordShadowCull(VkCommandBuffer cmd, uint32_t frame,
                                         const ForwardFrameState& frame_state) {
  frame %= k_frames;
  if (m_meshlet_count == 0 || m_unique_meshlet_count == 0) {
    return;
  }
  dispatchCull(cmd, frame, m_shadow_cull_sets[frame],
               m_frames[frame].shadow_cull_ubo.get(),
               frame_state.light_view_projection, frame_state.camera_position,
               false, true, true, false, nullptr, 0u, 0u);
  if (m_frames[frame].shadow_cull_ubo != nullptr) {
    m_frames[frame].shadow_cull_ubo->flushRange(0, sizeof(GpuDrivenCullUniforms));
  }
  dispatchEmit(cmd, frame, true);
}

void GpuDrivenRenderer::resetShadowPageCull(uint32_t frame) {
  frame %= k_frames;
  m_shadow_cull_cursor[frame] = 0;
  m_shadow_page_cursor[frame] = 0;
  m_shadow_page_bound[frame] = 0;
  m_shadow_cull_flushed[frame] = 0;
  m_shadow_page_flushed[frame] = 0;
}

void GpuDrivenRenderer::flushShadowUbos(uint32_t frame) {
  frame %= k_frames;
  FrameBuffers& buffers = m_frames[frame];
  if (buffers.shadow_cull_ubo != nullptr &&
      m_shadow_cull_cursor[frame] > m_shadow_cull_flushed[frame]) {
    const uint32_t start = m_shadow_cull_flushed[frame];
    const uint32_t count = m_shadow_cull_cursor[frame] - start;
    buffers.shadow_cull_ubo->flushRange(
        static_cast<VkDeviceSize>(start) * k_shadow_cull_stride,
        static_cast<VkDeviceSize>(count) * k_shadow_cull_stride);
    m_shadow_cull_flushed[frame] = m_shadow_cull_cursor[frame];
  }
  if (buffers.shadow_ubo != nullptr &&
      m_shadow_page_cursor[frame] > m_shadow_page_flushed[frame]) {
    const uint32_t start = m_shadow_page_flushed[frame];
    const uint32_t count = m_shadow_page_cursor[frame] - start;
    buffers.shadow_ubo->flushRange(
        static_cast<VkDeviceSize>(start) * k_shadow_page_ubo_stride,
        static_cast<VkDeviceSize>(count) * k_shadow_page_ubo_stride);
    m_shadow_page_flushed[frame] = m_shadow_page_cursor[frame];
  }
}

bool GpuDrivenRenderer::canUseShadowIndexedPage() const {
  return m_shadow_pipeline != nullptr &&
         m_shadow_page_sets[0][0] != VK_NULL_HANDLE;
}

bool GpuDrivenRenderer::prepareShadowIndexedPage(
    VkCommandBuffer cmd, uint32_t frame, const glm::mat4& view_projection) {
  frame %= k_frames;
  FrameBuffers& buffers = m_frames[frame];
  if (m_shadow_pipeline == nullptr || buffers.shadow_ubo == nullptr ||
      buffers.instances == nullptr || buffers.shadow_compact_ids == nullptr ||
      m_shadow_page_sets[frame][0] == VK_NULL_HANDLE) {
    return false;
  }
  if (m_shadow_page_cursor[frame] >= k_shadow_page_slots) {
    if (!m_logged_shadow_cull_overflow) {
      LOG_WARN("[GpuDrivenRenderer] shadow page uniform ring exhausted");
      m_logged_shadow_cull_overflow = true;
    }
    return false;
  }
  const uint32_t slot = m_shadow_page_cursor[frame]++;
  extractFrustumPlanes(view_projection, m_shadow_page_planes[frame]);
  GpuDrivenShadowUniformData ubo{};
  ubo.light_view = glm::mat4(1.0f);
  ubo.light_projection = view_projection;
  const VkDeviceSize ubo_offset =
      static_cast<VkDeviceSize>(slot) * k_shadow_page_ubo_stride;
  if (buffers.shadow_ubo->mappedPtr() != nullptr) {
    std::memcpy(static_cast<uint8_t*>(buffers.shadow_ubo->mappedPtr()) +
                    ubo_offset,
                &ubo, sizeof(ubo));
  } else {
    buffers.shadow_ubo->uploadAt(ubo_offset, &ubo, sizeof(ubo));
  }
  if (!m_shadow_page_desc_written[frame][slot]) {
    VkDescriptorBufferInfo ubo_info{};
    ubo_info.buffer = buffers.shadow_ubo->getBuffer();
    ubo_info.offset = ubo_offset;
    ubo_info.range = sizeof(ubo);
    VkDescriptorBufferInfo instances{};
    instances.buffer = buffers.instances->getBuffer();
    instances.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo compact{};
    compact.buffer = buffers.shadow_compact_ids->getBuffer();
    compact.range = VK_WHOLE_SIZE;
    VkWriteDescriptorSet writes[3]{};
    for (uint32_t i = 0; i < 3; ++i) {
      writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[i].dstSet = m_shadow_page_sets[frame][slot];
      writes[i].descriptorCount = 1;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &ubo_info;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].pBufferInfo = &instances;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[2].pBufferInfo = &compact;
    vkUpdateDescriptorSets(m_context->getDevice(), 3, writes, 0, nullptr);
    m_shadow_page_desc_written[frame][slot] = true;
  }
  cmdBufferBarrier(cmd, buffers.shadow_ubo->getBuffer(),
                   VK_ACCESS_HOST_WRITE_BIT, VK_ACCESS_UNIFORM_READ_BIT,
                   VK_PIPELINE_STAGE_HOST_BIT,
                   VK_PIPELINE_STAGE_VERTEX_SHADER_BIT);
  m_shadow_page_bound[frame] = slot;
  return true;
}

void GpuDrivenRenderer::recordShadowIndexedPage(VkCommandBuffer cmd,
                                                uint32_t frame) {
  frame %= k_frames;
  if (m_shadow_pipeline == nullptr || m_batches.empty() ||
      m_shadow_page_cursor[frame] == 0) {
    return;
  }
  const uint32_t slot = m_shadow_page_bound[frame];
  VkDescriptorSet set = m_shadow_page_sets[frame][slot];
  if (set == VK_NULL_HANDLE) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    m_shadow_pipeline->getGraphicsPipeline());
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          m_shadow_pipeline->getPipelineLayout(), 0, 1, &set, 0,
                          nullptr);
  if (m_shadow_pipeline->usesBindlessTextureTable()) {
    VkDescriptorSet table = m_context->bindlessTextureTable().descriptorSet();
    if (table != VK_NULL_HANDLE) {
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              m_shadow_pipeline->getPipelineLayout(), 1, 1,
                              &table, 0, nullptr);
    }
  }
  VkBuffer cmd_buffer = buffers.shadow_cmds->getBuffer();
  VkBuffer count_buffer = buffers.shadow_counts->getBuffer();
  const uint32_t stride = sizeof(DrawIndexedIndirectCommand);
  const bool compact = compactIndirectEnabled();
  const PFN_vkCmdDrawIndexedIndirectCount draw_count =
      compact ? m_context->cmdDrawIndexedIndirectCount() : nullptr;
  const uint32_t max_indirect = m_context->maxDrawIndirectCount();
  const bool multi_draw = m_context->multiDrawIndirectEnabled();
  const glm::vec4* planes = m_shadow_page_planes[frame];
  uint32_t batch_i = 0;
  for (const MeshBatch& batch : m_batches) {
    if (batch_i >= k_max_mesh_batches) {
      break;
    }
    if (batch.mesh == nullptr || batch.meshlet_count == 0 ||
        batch.mesh->getMeshletIndexBuffer() == nullptr ||
        batch.mesh->getVertexBuffer() == nullptr) {
      ++batch_i;
      continue;
    }
    if (batch.has_world_bounds &&
        !aabbInsideFrustum(batch.world_min, batch.world_max, planes)) {
      ++batch_i;
      continue;
    }
    VkBuffer vb = batch.mesh->getVertexBuffer()->getBuffer();
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &offset);
    vkCmdBindIndexBuffer(cmd, batch.mesh->getMeshletIndexBuffer()->getBuffer(),
                         0, VK_INDEX_TYPE_UINT32);
    const VkDeviceSize indirect_offset =
        static_cast<VkDeviceSize>(batch.meshlet_first) * stride;
    if (draw_count != nullptr) {
      const uint32_t max_draws = eastl::min(batch.meshlet_count, max_indirect);
      draw_count(cmd, cmd_buffer, indirect_offset, count_buffer,
                 static_cast<VkDeviceSize>(batch_i) * sizeof(uint32_t),
                 max_draws, stride);
    } else if (multi_draw) {
      vkCmdDrawIndexedIndirect(cmd, cmd_buffer, indirect_offset,
                               batch.meshlet_count, stride);
    } else {
      for (uint32_t i = 0; i < batch.meshlet_count; ++i) {
        vkCmdDrawIndexedIndirect(cmd, cmd_buffer,
                                 indirect_offset + static_cast<VkDeviceSize>(i) * stride,
                                 1, stride);
      }
    }
    ++batch_i;
  }
}

bool GpuDrivenRenderer::cullShadowView(VkCommandBuffer cmd, uint32_t frame,
                                       const glm::mat4& view_projection,
                                       const uint32_t* link_ids,
                                       uint32_t link_count,
                                       bool pack_mesh_tasks) {
  frame %= k_frames;
  if (m_meshlet_count == 0 || m_unique_meshlet_count == 0 ||
      m_frames[frame].shadow_cull_ubo == nullptr) {
    return false;
  }
  if (m_shadow_cull_cursor[frame] >= k_shadow_cull_slots) {
    if (!m_logged_shadow_cull_overflow) {
      LOG_WARN("[GpuDrivenRenderer] shadow cull uniform ring exhausted");
      m_logged_shadow_cull_overflow = true;
    }
    return false;
  }
  const uint32_t slot = m_shadow_cull_cursor[frame]++;
  const VkDeviceSize offset = static_cast<VkDeviceSize>(slot) * k_shadow_cull_stride;
  dispatchCull(cmd, frame, m_shadow_cull_sets[frame],
               m_frames[frame].shadow_cull_ubo.get(), view_projection,
               glm::vec3(0.0f), false, true, true, true, link_ids, link_count,
               offset);
  dispatchEmit(cmd, frame, true, k_viewport_view_slot, pack_mesh_tasks);
  return true;
}

void GpuDrivenRenderer::dispatchHizRetest(VkCommandBuffer cmd, uint32_t frame,
                                          const glm::mat4& view_projection,
                                          const glm::vec3& camera) {
  if (m_retest_pipeline == VK_NULL_HANDLE || m_unique_meshlet_count == 0 ||
      m_retest_sets[frame] == VK_NULL_HANDLE ||
      m_frames[frame].retest_ubo == nullptr) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  const bool hiz_ready = m_hiz[frame].built && m_hiz[frame].sampled_view != VK_NULL_HANDLE;
  GpuDrivenHizRetestUniforms uniforms{};
  uniforms.view_projection = view_projection;
  uniforms.camera_position = glm::vec4(camera, 1.0f);
  uniforms.unique_count = m_unique_meshlet_count;
  uniforms.hiz_size = glm::vec4(static_cast<float>(m_hiz[frame].width),
                                static_cast<float>(m_hiz[frame].height),
                                static_cast<float>(m_hiz[frame].mip_count),
                                hiz_ready ? 1.0f : 0.0f);
  buffers.retest_ubo->upload(&uniforms, sizeof(uniforms));

  auto ssbo = [](VulkanBuffer* buf) {
    VkDescriptorBufferInfo info{};
    info.buffer = buf->getBuffer();
    info.range = VK_WHOLE_SIZE;
    return info;
  };
  VkDescriptorBufferInfo ubo_info{};
  ubo_info.buffer = buffers.retest_ubo->getBuffer();
  ubo_info.range = sizeof(GpuDrivenHizRetestUniforms);
  VkDescriptorBufferInfo instances = ssbo(buffers.instances.get());
  VkDescriptorBufferInfo meshlets = ssbo(buffers.meshlets.get());
  VkDescriptorBufferInfo unique_expanded = ssbo(buffers.unique_expanded.get());
  VkDescriptorBufferInfo compact_bases = ssbo(buffers.compact_bases.get());
  VkDescriptorBufferInfo late_counts = ssbo(buffers.late_instance_counts.get());
  VkDescriptorBufferInfo late_ids = ssbo(buffers.late_compact_ids.get());
  VkDescriptorImageInfo hiz{};
  hiz.imageView = hiz_ready ? m_hiz[frame].sampled_view : m_dummy_hiz_view;
  hiz.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  hiz.sampler = m_hiz_sampler;
  VkWriteDescriptorSet writes[9]{};
  for (uint32_t i = 0; i < 9; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = m_retest_sets[frame];
    writes[i].descriptorCount = 1;
    writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  }
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].pBufferInfo = &ubo_info;
  writes[1].dstBinding = 1;
  writes[1].pBufferInfo = &instances;
  writes[2].dstBinding = 2;
  writes[2].pBufferInfo = &meshlets;
  writes[3].dstBinding = 3;
  writes[3].pBufferInfo = &unique_expanded;
  writes[4].dstBinding = 4;
  writes[4].pBufferInfo = &compact_bases;
  writes[5].dstBinding = 5;
  writes[5].pBufferInfo = &late_counts;
  writes[6].dstBinding = 6;
  writes[6].pBufferInfo = &late_ids;
  writes[7].dstBinding = 7;
  writes[7].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[7].pImageInfo = &hiz;
  writes[8].dstBinding = 8;
  writes[8].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[8].pImageInfo = &hiz;
  vkUpdateDescriptorSets(m_context->getDevice(), 9, writes, 0, nullptr);

  const VkAccessFlags src_access =
      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
  const VkPipelineStageFlags src_stage =
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TASK_SHADER_BIT_EXT |
      VK_PIPELINE_STAGE_MESH_SHADER_BIT_EXT;
  cmdBufferBarrier(cmd, buffers.late_instance_counts->getBuffer(), src_access,
                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, src_stage,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, buffers.late_compact_ids->getBuffer(), src_access,
                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, src_stage,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, buffers.retest_ubo->getBuffer(), VK_ACCESS_HOST_WRITE_BIT,
                   VK_ACCESS_UNIFORM_READ_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_retest_pipeline);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_retest_pipe_layout,
                          0, 1, &m_retest_sets[frame], 0, nullptr);
  vkCmdDispatch(cmd, (m_unique_meshlet_count + 63u) / 64u, 1, 1);
  cmdBufferBarrier(cmd, buffers.late_instance_counts->getBuffer(),
                   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  cmdBufferBarrier(cmd, buffers.late_compact_ids->getBuffer(),
                   VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
}

void GpuDrivenRenderer::resolveLateOcclusion(VkCommandBuffer cmd, uint32_t frame,
                                             const glm::mat4& view_projection,
                                             const glm::vec3& camera) {
  frame %= k_frames;
  if (!m_late_pass_enabled || m_unique_meshlet_count == 0) {
    return;
  }
  dispatchHizRetest(cmd, frame, view_projection, camera);
  dispatchEmit(cmd, frame, false);
  copyHudCounts(cmd, frame);
}

bool GpuDrivenRenderer::copyMeshBatch(uint32_t index, MeshBatchView& out) const {
  if (index >= m_batches.size()) {
    return false;
  }
  const MeshBatch& batch = m_batches[index];
  out.mesh = batch.mesh;
  out.meshlet_first = batch.meshlet_first;
  out.meshlet_count = batch.meshlet_count;
  out.expanded_first = batch.expanded_first;
  return batch.mesh != nullptr && batch.meshlet_count > 0;
}

VkBuffer GpuDrivenRenderer::gpuInstanceBuffer(uint32_t frame) const {
  frame %= k_frames;
  return m_frames[frame].instances != nullptr ? m_frames[frame].instances->getBuffer()
                                              : VK_NULL_HANDLE;
}

VkBuffer GpuDrivenRenderer::gpuMeshletBuffer(uint32_t frame) const {
  frame %= k_frames;
  return m_frames[frame].meshlets != nullptr ? m_frames[frame].meshlets->getBuffer()
                                             : VK_NULL_HANDLE;
}

VkBuffer GpuDrivenRenderer::earlyIndirectBuffer(uint32_t frame,
                                                uint64_t* out_size) const {
  frame %= k_frames;
  const VulkanBuffer* buf = m_frames[frame].early_cmds.get();
  if (out_size != nullptr) {
    *out_size = buf != nullptr ? static_cast<uint64_t>(buf->getSize()) : 0u;
  }
  return buf != nullptr ? buf->getBuffer() : VK_NULL_HANDLE;
}

VkBuffer GpuDrivenRenderer::lateIndirectBuffer(uint32_t frame,
                                               uint64_t* out_size) const {
  frame %= k_frames;
  const VulkanBuffer* buf = m_frames[frame].late_cmds.get();
  if (out_size != nullptr) {
    *out_size = buf != nullptr ? static_cast<uint64_t>(buf->getSize()) : 0u;
  }
  return buf != nullptr ? buf->getBuffer() : VK_NULL_HANDLE;
}

VkBuffer GpuDrivenRenderer::shadowIndirectCommands(uint32_t frame) const {
  frame %= k_frames;
  return m_frames[frame].shadow_cmds != nullptr
             ? m_frames[frame].shadow_cmds->getBuffer()
             : VK_NULL_HANDLE;
}

VkBuffer GpuDrivenRenderer::shadowCompactIds(uint32_t frame) const {
  frame %= k_frames;
  return m_frames[frame].shadow_compact_ids != nullptr
             ? m_frames[frame].shadow_compact_ids->getBuffer()
             : VK_NULL_HANDLE;
}

void GpuDrivenRenderer::recordShadowMeshTaskDraw(VkCommandBuffer cmd, uint32_t frame,
                                                 uint32_t batch_index,
                                                 uint32_t meshlet_count) {
  frame %= k_frames;
  recordMeshTasksForBatch(cmd, frame, false, batch_index, meshlet_count, true);
}

void GpuDrivenRenderer::writePbrDescriptors(uint32_t frame, ShadowMapTarget* shadow,
                                            VulkanTexture* fallback, bool late) {
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorBufferInfo ubo{};
  ubo.buffer = buffers.view_ubo->getBuffer();
  ubo.range = sizeof(ForwardMeshUniformData);
  VkDescriptorImageInfo shadow_image{};
  VkDescriptorImageInfo shadow_sampler{};
  if (shadow != nullptr) {
    shadow_image.imageView = shadow->getDepthImageView();
    shadow_image.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    shadow_sampler.sampler = shadow->getComparisonSampler();
  } else if (fallback != nullptr) {
    shadow_image.imageView = fallback->getImageView();
    shadow_image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    shadow_sampler.sampler = fallback->getSampler();
  }
  VkDescriptorBufferInfo instances{};
  instances.buffer = buffers.instances->getBuffer();
  instances.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo compact{};
  compact.buffer = late ? buffers.late_compact_ids->getBuffer()
                        : buffers.early_compact_ids->getBuffer();
  compact.range = VK_WHOLE_SIZE;
  VkWriteDescriptorSet writes[5]{};
  for (uint32_t i = 0; i < 5; ++i) {
    writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet = m_pbr_sets[frame];
    writes[i].descriptorCount = 1;
  }
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].pBufferInfo = &ubo;
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  writes[1].pImageInfo = &shadow_image;
  writes[2].dstBinding = 2;
  writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
  writes[2].pImageInfo = &shadow_sampler;
  writes[3].dstBinding = 3;
  writes[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[3].pBufferInfo = &instances;
  writes[4].dstBinding = 8;
  writes[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[4].pBufferInfo = &compact;
  vkUpdateDescriptorSets(m_context->getDevice(), 5, writes, 0, nullptr);
  if (m_mesh_shadows != nullptr) {
    m_mesh_shadows->writeSamplingDescriptors(m_context->getDevice(),
                                            m_pbr_sets[frame], 4, frame);
  }
}

void GpuDrivenRenderer::writeGBufferDescriptors(uint32_t frame, bool late,
                                                uint32_t view_slot) {
  view_slot %= k_view_slots;
  VkDescriptorSet set = m_gbuffer_sets[frame][view_slot][late ? 1u : 0u];
  if (set == VK_NULL_HANDLE) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorBufferInfo ubo{};
  ubo.buffer = buffers.gbuffer_ubo[view_slot]->getBuffer();
  ubo.range = sizeof(GpuDrivenGBufferUniformData);
  VkDescriptorBufferInfo instances{};
  instances.buffer = buffers.instances->getBuffer();
  instances.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo compact{};
  compact.buffer = late ? buffers.late_compact_ids->getBuffer()
                        : buffers.early_compact_ids->getBuffer();
  compact.range = VK_WHOLE_SIZE;
  VkWriteDescriptorSet writes[3]{};
  writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[0].dstSet = set;
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].descriptorCount = 1;
  writes[0].pBufferInfo = &ubo;
  writes[1] = writes[0];
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[1].pBufferInfo = &instances;
  writes[2] = writes[1];
  writes[2].dstBinding = 2;
  writes[2].pBufferInfo = &compact;
  vkUpdateDescriptorSets(m_context->getDevice(), 3, writes, 0, nullptr);
}

void GpuDrivenRenderer::writeShadowDescriptors(uint32_t frame) {
  if (m_shadow_sets[frame] == VK_NULL_HANDLE) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  VkDescriptorBufferInfo ubo{};
  ubo.buffer = buffers.shadow_ubo->getBuffer();
  ubo.range = sizeof(GpuDrivenShadowUniformData);
  VkDescriptorBufferInfo instances{};
  instances.buffer = buffers.instances->getBuffer();
  instances.range = VK_WHOLE_SIZE;
  VkDescriptorBufferInfo compact{};
  compact.buffer = buffers.shadow_compact_ids->getBuffer();
  compact.range = VK_WHOLE_SIZE;
  VkWriteDescriptorSet writes[3]{};
  writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  writes[0].dstSet = m_shadow_sets[frame];
  writes[0].dstBinding = 0;
  writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  writes[0].descriptorCount = 1;
  writes[0].pBufferInfo = &ubo;
  writes[1] = writes[0];
  writes[1].dstBinding = 1;
  writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  writes[1].pBufferInfo = &instances;
  writes[2] = writes[1];
  writes[2].dstBinding = 2;
  writes[2].pBufferInfo = &compact;
  vkUpdateDescriptorSets(m_context->getDevice(), 3, writes, 0, nullptr);
}

void GpuDrivenRenderer::recordIndirectBatches(
    VkCommandBuffer cmd, uint32_t frame, bool late, bool gbuffer, bool shadow,
    ShadowMapTarget* shadow_map, VulkanTexture* fallback, bool draw_all_unique,
    uint32_t view_slot) {
  if (m_packed_draws.empty() || m_meshlet_count == 0 || m_batches.empty()) {
    return;
  }
  view_slot %= k_view_slots;
  FrameBuffers& buffers = m_frames[frame];
  VulkanPipeline* pipeline = shadow ? m_shadow_pipeline.get()
                                    : (gbuffer ? m_gbuffer_pipeline.get()
                                               : m_pbr_pipeline.get());
  if (pipeline == nullptr) {
    return;
  }
  if (!gbuffer && !shadow) {
    writePbrDescriptors(frame, shadow_map, fallback, late);
  } else if (gbuffer) {
    writeGBufferDescriptors(frame, late, view_slot);
  } else {
    writeShadowDescriptors(frame);
  }
  VkDescriptorSet set =
      shadow ? m_shadow_sets[frame]
             : (gbuffer ? m_gbuffer_sets[frame][view_slot][late ? 1u : 0u]
                        : m_pbr_sets[frame]);
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    pipeline->getGraphicsPipeline());
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          pipeline->getPipelineLayout(), 0, 1, &set, 0, nullptr);
  if (pipeline->usesBindlessTextureTable()) {
    VkDescriptorSet table = m_context->bindlessTextureTable().descriptorSet();
    if (table != VK_NULL_HANDLE) {
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              pipeline->getPipelineLayout(), 1, 1, &table, 0,
                              nullptr);
    }
  }

  VkBuffer cmd_buffer = shadow ? buffers.shadow_cmds->getBuffer()
                               : (late ? buffers.late_cmds->getBuffer()
                                       : buffers.early_cmds->getBuffer());
  VkBuffer count_buffer = shadow ? buffers.shadow_counts->getBuffer()
                                 : (late ? buffers.late_counts->getBuffer()
                                         : buffers.early_counts->getBuffer());
  const uint32_t stride = sizeof(DrawIndexedIndirectCommand);
  const bool compact = compactIndirectEnabled();
  const PFN_vkCmdDrawIndexedIndirectCount draw_count =
      compact ? m_context->cmdDrawIndexedIndirectCount() : nullptr;
  const bool multi_draw = m_context->multiDrawIndirectEnabled();
  const uint32_t max_indirect = m_context->maxDrawIndirectCount();
  uint32_t batch_i = 0;
  for (const MeshBatch& batch : m_batches) {
    if (batch_i >= k_max_mesh_batches) {
      break;
    }
    if (batch.mesh == nullptr || batch.meshlet_count == 0 ||
        batch.mesh->getMeshletIndexBuffer() == nullptr ||
        batch.mesh->getVertexBuffer() == nullptr) {
      ++batch_i;
      continue;
    }
    VkBuffer vb = batch.mesh->getVertexBuffer()->getBuffer();
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &offset);
    vkCmdBindIndexBuffer(cmd, batch.mesh->getMeshletIndexBuffer()->getBuffer(), 0,
                         VK_INDEX_TYPE_UINT32);
    const VkDeviceSize indirect_offset =
        static_cast<VkDeviceSize>(batch.meshlet_first) * stride;
    const uint32_t max_draws = eastl::min(batch.meshlet_count, max_indirect);
    // Color G-buffer draws every unique slot. Culled meshlets keep
    // instanceCount 0, so they no-op. IndirectCount would only replay the
    // compact prefix, and the mesh-task path was rasterizing none of it.
    if (!draw_all_unique && draw_count != nullptr) {
      draw_count(cmd, cmd_buffer, indirect_offset, count_buffer,
                 static_cast<VkDeviceSize>(batch_i) * sizeof(uint32_t), max_draws,
                 stride);
    } else if (multi_draw) {
      vkCmdDrawIndexedIndirect(cmd, cmd_buffer, indirect_offset, batch.meshlet_count,
                               stride);
    } else {
      for (uint32_t i = 0; i < batch.meshlet_count; ++i) {
        vkCmdDrawIndexedIndirect(cmd, cmd_buffer, indirect_offset + i * stride, 1,
                                 stride);
      }
    }
    ++batch_i;
  }
}

void GpuDrivenRenderer::recordOpaqueIndirect(VkCommandBuffer cmd, uint32_t frame,
                                             const ForwardFrameState&, bool late,
                                             ShadowMapTarget* shadow,
                                             VulkanTexture* fallback) {
  frame %= k_frames;
  if (m_mesh_shaders_enabled && m_mesh_pipeline != VK_NULL_HANDLE &&
      m_context->cmdDrawMeshTasksEXT() != nullptr) {
    FrameBuffers& buffers = m_frames[frame];
    writePbrDescriptors(frame, shadow, fallback, late);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_mesh_pipeline);
    VkDescriptorSet table = m_context->bindlessTextureTable().descriptorSet();
    uint32_t batch_i = 0;
    for (const MeshBatch& batch : m_batches) {
      if (batch_i >= k_max_mesh_batches) {
        break;
      }
      if (batch.mesh == nullptr ||
          batch.mesh->getMeshletVertexBuffer() == nullptr ||
          batch.mesh->getMeshletTriangleBuffer() == nullptr ||
          batch.mesh->getVertexBuffer() == nullptr) {
        ++batch_i;
        continue;
      }
      VkDescriptorSet set = m_mesh_sets[frame][late ? 1u : 0u][batch_i];
      VkDescriptorBufferInfo ubo{};
      ubo.buffer = buffers.view_ubo->getBuffer();
      ubo.range = sizeof(ForwardMeshUniformData);
      VkDescriptorImageInfo shadow_image{};
      VkDescriptorImageInfo shadow_sampler{};
      if (shadow != nullptr) {
        shadow_image.imageView = shadow->getDepthImageView();
        shadow_image.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        shadow_sampler.sampler = shadow->getComparisonSampler();
      } else if (fallback != nullptr) {
        shadow_image.imageView = fallback->getImageView();
        shadow_image.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        shadow_sampler.sampler = fallback->getSampler();
      }
      VkDescriptorBufferInfo instances{};
      instances.buffer = buffers.instances->getBuffer();
      instances.range = VK_WHOLE_SIZE;
      VkDescriptorBufferInfo commands{};
      commands.buffer = late ? buffers.late_cmds->getBuffer()
                             : buffers.early_cmds->getBuffer();
      commands.offset = static_cast<VkDeviceSize>(batch.meshlet_first) *
                        sizeof(DrawIndexedIndirectCommand);
      commands.range = static_cast<VkDeviceSize>(batch.meshlet_count) *
                       sizeof(DrawIndexedIndirectCommand);
      VkDescriptorBufferInfo verts{};
      verts.buffer = batch.mesh->getVertexBuffer()->getBuffer();
      verts.range = VK_WHOLE_SIZE;
      VkDescriptorBufferInfo meshlet_verts{};
      meshlet_verts.buffer = batch.mesh->getMeshletVertexBuffer()->getBuffer();
      meshlet_verts.range = VK_WHOLE_SIZE;
      VkDescriptorBufferInfo meshlet_tris{};
      meshlet_tris.buffer = batch.mesh->getMeshletTriangleBuffer()->getBuffer();
      meshlet_tris.range = VK_WHOLE_SIZE;
      VkDescriptorBufferInfo meshlets{};
      meshlets.buffer = buffers.meshlets->getBuffer();
      meshlets.offset = static_cast<VkDeviceSize>(batch.expanded_first) *
                        sizeof(GpuDrivenMeshletGpu);
      meshlets.range = static_cast<VkDeviceSize>(batch.meshlet_count) *
                       sizeof(GpuDrivenMeshletGpu);
      VkDescriptorBufferInfo compact{};
      compact.buffer = late ? buffers.late_compact_ids->getBuffer()
                            : buffers.early_compact_ids->getBuffer();
      compact.range = VK_WHOLE_SIZE;
      VkWriteDescriptorSet writes[10]{};
      for (uint32_t i = 0; i < 10; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      }
      writes[0].dstBinding = 0;
      writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
      writes[0].pBufferInfo = &ubo;
      writes[1].dstBinding = 1;
      writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      writes[1].pImageInfo = &shadow_image;
      writes[2].dstBinding = 2;
      writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
      writes[2].pImageInfo = &shadow_sampler;
      writes[3].dstBinding = 3;
      writes[3].pBufferInfo = &instances;
      writes[4].dstBinding = 4;
      writes[4].pBufferInfo = &commands;
      writes[5].dstBinding = 5;
      writes[5].pBufferInfo = &verts;
      writes[6].dstBinding = 6;
      writes[6].pBufferInfo = &meshlet_verts;
      writes[7].dstBinding = 7;
      writes[7].pBufferInfo = &meshlet_tris;
      writes[8].dstBinding = 8;
      writes[8].pBufferInfo = &meshlets;
      writes[9].dstBinding = 13;
      writes[9].pBufferInfo = &compact;
      vkUpdateDescriptorSets(m_context->getDevice(), 10, writes, 0, nullptr);
      if (m_mesh_shadows != nullptr) {
        m_mesh_shadows->writeSamplingDescriptors(m_context->getDevice(), set, 9,
                                                 frame);
      }
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              m_mesh_pipe_layout, 0, 1, &set, 0, nullptr);
      if (table != VK_NULL_HANDLE) {
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                m_mesh_pipe_layout, 1, 1, &table, 0, nullptr);
      }
      recordMeshTasksForBatch(cmd, frame, late, batch_i, batch.meshlet_count, false);
      ++batch_i;
    }
    return;
  }
  recordIndirectBatches(cmd, frame, late, false, false, shadow, fallback);
}

void GpuDrivenRenderer::recordGBufferIndirect(VkCommandBuffer cmd, uint32_t frame,
                                              const ForwardFrameState&, bool late,
                                              VulkanTexture* fallback,
                                              uint32_t view_slot) {
  frame %= k_frames;
  // Mesh-task G-buffer draws on this GPU packed the forest (10k instances)
  // and then wrote no fragments: the amplification shader's payload never
  // became mesh-shader work, so Play stayed sky, dog, and kid. Indexed draws
  // consume the same per-meshlet commands. Every unique slot is submitted;
  // instanceCount 0 is a no-op, so a later shadow pack cannot retarget one
  // shared group count and blank the picture.
  recordIndirectBatches(cmd, frame, late, true, false, nullptr, fallback,
                        /*draw_all_unique=*/true, view_slot);
}

void GpuDrivenRenderer::recordGBufferMeshIndirect(VkCommandBuffer cmd,
                                                   uint32_t frame, bool late) {
  if (m_packed_draws.empty() || m_meshlet_count == 0 || m_batches.empty()) {
    return;
  }
  FrameBuffers& buffers = m_frames[frame];
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_gbuffer_mesh_pipeline);
  VkDescriptorSet table = m_context->bindlessTextureTable().descriptorSet();
  uint32_t batch_i = 0;
  for (const MeshBatch& batch : m_batches) {
    if (batch_i >= k_max_mesh_batches) {
      break;
    }
    if (batch.mesh == nullptr ||
        batch.mesh->getMeshletVertexBuffer() == nullptr ||
        batch.mesh->getMeshletTriangleBuffer() == nullptr ||
        batch.mesh->getVertexBuffer() == nullptr) {
      ++batch_i;
      continue;
    }
    VkDescriptorSet set = m_gbuffer_mesh_sets[frame][late ? 1u : 0u][batch_i];
    VkDescriptorBufferInfo ubo{};
    ubo.buffer = buffers.gbuffer_ubo[k_viewport_view_slot]->getBuffer();
    ubo.range = sizeof(GpuDrivenGBufferUniformData);
    VkDescriptorBufferInfo instances{};
    instances.buffer = buffers.instances->getBuffer();
    instances.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo commands{};
    commands.buffer = late ? buffers.late_cmds->getBuffer()
                           : buffers.early_cmds->getBuffer();
    commands.offset = static_cast<VkDeviceSize>(batch.meshlet_first) *
                      sizeof(DrawIndexedIndirectCommand);
    commands.range = static_cast<VkDeviceSize>(batch.meshlet_count) *
                     sizeof(DrawIndexedIndirectCommand);
    VkDescriptorBufferInfo verts{};
    verts.buffer = batch.mesh->getVertexBuffer()->getBuffer();
    verts.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo meshlet_verts{};
    meshlet_verts.buffer = batch.mesh->getMeshletVertexBuffer()->getBuffer();
    meshlet_verts.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo meshlet_tris{};
    meshlet_tris.buffer = batch.mesh->getMeshletTriangleBuffer()->getBuffer();
    meshlet_tris.range = VK_WHOLE_SIZE;
    VkDescriptorBufferInfo meshlets{};
    meshlets.buffer = buffers.meshlets->getBuffer();
    meshlets.offset = static_cast<VkDeviceSize>(batch.expanded_first) *
                      sizeof(GpuDrivenMeshletGpu);
    meshlets.range = static_cast<VkDeviceSize>(batch.meshlet_count) *
                     sizeof(GpuDrivenMeshletGpu);
    VkDescriptorBufferInfo compact{};
    compact.buffer = late ? buffers.late_compact_ids->getBuffer()
                          : buffers.early_compact_ids->getBuffer();
    compact.range = VK_WHOLE_SIZE;
    VkWriteDescriptorSet writes[8]{};
    for (uint32_t i = 0; i < 8; ++i) {
      writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[i].dstSet = set;
      writes[i].descriptorCount = 1;
      writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &ubo;
    writes[1].dstBinding = 1;
    writes[1].pBufferInfo = &instances;
    writes[2].dstBinding = 2;
    writes[2].pBufferInfo = &commands;
    writes[3].dstBinding = 3;
    writes[3].pBufferInfo = &verts;
    writes[4].dstBinding = 4;
    writes[4].pBufferInfo = &meshlet_verts;
    writes[5].dstBinding = 5;
    writes[5].pBufferInfo = &meshlet_tris;
    writes[6].dstBinding = 6;
    writes[6].pBufferInfo = &meshlets;
    writes[7].dstBinding = 7;
    writes[7].pBufferInfo = &compact;
    vkUpdateDescriptorSets(m_context->getDevice(), 8, writes, 0, nullptr);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            m_gbuffer_mesh_pipe_layout, 0, 1, &set, 0, nullptr);
    if (table != VK_NULL_HANDLE) {
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              m_gbuffer_mesh_pipe_layout, 1, 1, &table, 0,
                              nullptr);
    }
    // Compact emit packs surviving DrawIndexed cmds; mesh-task pack writes one
    // {surviving,1,1} per batch. IndirectCount draw-count is 0/1 (not N×{1,1,1}).
    recordMeshTasksForBatch(cmd, frame, late, batch_i, batch.meshlet_count, false);
    ++batch_i;
  }
}

void GpuDrivenRenderer::recordShadowIndirect(VkCommandBuffer cmd, uint32_t frame,
                                             const ForwardFrameState&) {
  frame %= k_frames;
  recordIndirectBatches(cmd, frame, false, false, true, nullptr, nullptr);
}

void GpuDrivenRenderer::recordBuildHiZ(VkCommandBuffer cmd, uint32_t frame,
                                       VkImageView depth_view, uint32_t width,
                                       uint32_t height, VkImage depth_image) {
  frame %= k_frames;
  if (!m_hiz_effective_enabled || m_hiz_pipeline == VK_NULL_HANDLE ||
      depth_view == VK_NULL_HANDLE) {
    return;
  }
  if (width != m_hiz_width || height != m_hiz_height) {
    return;
  }
  ensureHizAllocated(frame);
  HizPyramid& pyramid = m_hiz[frame];
  if (pyramid.image == VK_NULL_HANDLE) {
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

  VkImageMemoryBarrier to_general{};
  to_general.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  to_general.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  to_general.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  to_general.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  to_general.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  to_general.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
  to_general.image = pyramid.image;
  to_general.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  to_general.subresourceRange.levelCount = pyramid.mip_count;
  to_general.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &to_general);

  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_hiz_pipeline);
  uint32_t src_w = width;
  uint32_t src_h = height;
  for (uint32_t mip = 0; mip < pyramid.mip_count; ++mip) {
    const uint32_t dst_w = eastl::max(1u, src_w / (mip == 0 ? 1u : 2u));
    const uint32_t dst_h = eastl::max(1u, src_h / (mip == 0 ? 1u : 2u));
    const uint32_t out_w = eastl::max(1u, pyramid.width >> mip);
    const uint32_t out_h = eastl::max(1u, pyramid.height >> mip);
    (void)dst_w;
    (void)dst_h;
    HizUniformData ubo{};
    ubo.src_width = mip == 0 ? width : eastl::max(1u, pyramid.width >> (mip - 1));
    ubo.src_height = mip == 0 ? height : eastl::max(1u, pyramid.height >> (mip - 1));
    ubo.dst_width = out_w;
    ubo.dst_height = out_h;
    ubo.src_is_depth = mip == 0 ? 1u : 0u;
    m_frames[frame].hiz_ubos[mip]->upload(&ubo, sizeof(ubo));

    VkDescriptorBufferInfo ubo_info{};
    ubo_info.buffer = m_frames[frame].hiz_ubos[mip]->getBuffer();
    ubo_info.range = sizeof(HizUniformData);
    VkDescriptorImageInfo src_info{};
    src_info.imageView = mip == 0 ? depth_view : pyramid.mip_views[mip - 1];
    src_info.imageLayout = mip == 0 ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                                    : VK_IMAGE_LAYOUT_GENERAL;
    src_info.sampler = m_hiz_sampler;
    VkDescriptorImageInfo dst_info{};
    dst_info.imageView = pyramid.mip_views[mip];
    dst_info.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    VkWriteDescriptorSet writes[4]{};
    for (uint32_t i = 0; i < 4; ++i) {
      writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[i].dstSet = m_hiz_sets[frame][mip];
      writes[i].descriptorCount = 1;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &ubo_info;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    writes[1].pImageInfo = &src_info;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    writes[2].pImageInfo = &src_info;
    writes[3].dstBinding = 3;
    writes[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[3].pImageInfo = &dst_info;
    if (m_hiz_bound_src[frame][mip] != src_info.imageView ||
        m_hiz_bound_dst[frame][mip] != dst_info.imageView) {
      vkUpdateDescriptorSets(m_context->getDevice(), 4, writes, 0, nullptr);
      m_hiz_bound_src[frame][mip] = src_info.imageView;
      m_hiz_bound_dst[frame][mip] = dst_info.imageView;
    }
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_hiz_pipe_layout, 0,
                            1, &m_hiz_sets[frame][mip], 0, nullptr);
    vkCmdDispatch(cmd, (out_w + 7u) / 8u, (out_h + 7u) / 8u, 1);
    VkImageMemoryBarrier mip_barrier = to_general;
    mip_barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    mip_barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    mip_barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    mip_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    mip_barrier.subresourceRange.baseMipLevel = mip;
    mip_barrier.subresourceRange.levelCount = 1;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &mip_barrier);
    src_w = out_w;
    src_h = out_h;
  }

  VkImageMemoryBarrier to_sampled = to_general;
  to_sampled.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
  to_sampled.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  to_sampled.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
  to_sampled.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0,
                       nullptr, 1, &to_sampled);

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
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                             VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                             VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &depth_release);
  }
  pyramid.built = true;
}

}  // namespace Blunder
