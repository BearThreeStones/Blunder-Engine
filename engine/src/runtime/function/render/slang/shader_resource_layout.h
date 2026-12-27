#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

namespace Blunder {

enum class ShaderDescriptorKind : uint8_t {
  UniformBuffer = 0,
  SampledImage = 1,
  Sampler = 2,
  StorageBuffer = 3,
  StorageImage = 4,
};

constexpr uint32_t k_shader_stage_vertex = 1u;
constexpr uint32_t k_shader_stage_fragment = 2u;
constexpr uint32_t k_shader_stage_compute = 4u;
constexpr uint32_t k_shader_stage_task = 8u;
constexpr uint32_t k_shader_stage_mesh = 16u;

struct ShaderResourceBinding {
  uint32_t set{0};
  uint32_t binding{0};
  ShaderDescriptorKind kind{ShaderDescriptorKind::UniformBuffer};
  uint32_t stage_mask{k_shader_stage_vertex | k_shader_stage_fragment};
};

constexpr uint32_t k_max_expected_descriptor_bindings = 24;

struct ShaderResourceLayout {
  ShaderResourceBinding bindings[k_max_expected_descriptor_bindings]{};
  uint32_t count{0};
  uint32_t push_constant_size{0};
};

constexpr uint32_t k_pbr_descriptor_binding_count = 9;
constexpr uint32_t k_skinned_pbr_descriptor_binding_count = 10;
constexpr uint32_t k_shadow_descriptor_binding_count = 1;
constexpr uint32_t k_skinned_shadow_descriptor_binding_count = 2;
/// Deferred G-buffer geometry: set 0 mesh UBO (+ bone palette SSBO when
/// skinned), set 1 Bindless textures + samplers.
constexpr uint32_t k_gbuffer_descriptor_binding_count = 3;
constexpr uint32_t k_skinned_gbuffer_descriptor_binding_count = 4;
/// Deferred lighting: UBO, 3 G-buffer planes, depth, shadow map, shadow sampler,
/// receiver light-mask SSBO, clustered lights, froxel indices/counts, clustered
/// receiver-mask SSBO, VSM pages/table, point cubes, spot maps, world LUT +
/// sampler, and 4 SDFGI 16^3 probe volumes.
constexpr uint32_t k_deferred_lighting_descriptor_binding_count = 22;
constexpr uint32_t k_froxel_fill_descriptor_binding_count = 5;
constexpr uint32_t k_vrs_sobel_descriptor_binding_count = 3;
constexpr uint32_t k_vrs_rate_mask_descriptor_binding_count = 2;
constexpr uint32_t k_gpu_driven_pbr_descriptor_binding_count = 11;
constexpr uint32_t k_gpu_driven_gbuffer_descriptor_binding_count = 5;
constexpr uint32_t k_gpu_driven_shadow_descriptor_binding_count = 5;
constexpr uint32_t k_meshlet_cull_descriptor_binding_count = 13;
constexpr uint32_t k_meshlet_emit_descriptor_binding_count = 13;
constexpr uint32_t k_mesh_task_cmd_pack_descriptor_binding_count = 7;
constexpr uint32_t k_hiz_pyramid_descriptor_binding_count = 4;
constexpr uint32_t k_meshlet_hiz_retest_descriptor_binding_count = 9;
constexpr uint32_t k_gpu_driven_mesh_descriptor_binding_count = 16;
constexpr uint32_t k_gpu_driven_gbuffer_mesh_descriptor_binding_count = 10;
constexpr uint32_t k_sdfgi_cascade_clear_descriptor_binding_count = 1;
constexpr uint32_t k_sdfgi_cascade_voxelize_descriptor_binding_count = 2;
constexpr uint32_t k_sdfgi_cascade_jfa_descriptor_binding_count = 3;
constexpr uint32_t k_sdfgi_cascade_finalize_descriptor_binding_count = 3;
constexpr uint32_t k_sdfgi_cascade_inject_descriptor_binding_count = 7;
constexpr uint32_t k_sdfgi_cascade_probes_descriptor_binding_count = 15;
constexpr uint32_t k_sdfgi_cascade_slice_debug_descriptor_binding_count = 4;

/// True when extracted (set, binding[, kind]) tuples equal expected tuples.
/// `expected_sets` nullptr means every expected binding is set 0.
/// `expected_kinds` nullptr skips kind comparison.
BLUNDER_CORE_API bool shaderResourceBindingsMatch(const ShaderResourceLayout& layout,
                                 const uint32_t* expected_bindings,
                                 uint32_t expected_count,
                                 const uint32_t* expected_sets = nullptr,
                                 const ShaderDescriptorKind* expected_kinds =
                                     nullptr);

BLUNDER_CORE_API void fillSequentialExpectedBindings(uint32_t* bindings, uint32_t* count,
                                    uint32_t n);

BLUNDER_CORE_API void fillSkinnedShadowExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                       uint32_t* count,
                                       ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillPbrMeshExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                 uint32_t* count, bool skinned,
                                 ShaderDescriptorKind* kinds);

/// `engine/shaders/gbuffer.slang` / `gbuffer_skinned.slang` record-path bindings.
BLUNDER_CORE_API void fillGBufferExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                 uint32_t* count, bool skinned,
                                 ShaderDescriptorKind* kinds);

/// `engine/shaders/deferred_lighting.slang` record-path bindings (set 0 only).
BLUNDER_CORE_API void fillDeferredLightingExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                          uint32_t* count,
                                          ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillFroxelFillExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                    uint32_t* count,
                                    ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillVrsSobelExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                  uint32_t* count,
                                  ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillVrsRateMaskExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                     uint32_t* count,
                                     ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillGpuDrivenPbrExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                      uint32_t* count,
                                      ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillGpuDrivenGBufferExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                          uint32_t* count,
                                          ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillGpuDrivenShadowExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                         uint32_t* count,
                                         ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillMeshletCullExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                     uint32_t* count,
                                     ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillMeshletEmitExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                     uint32_t* count,
                                     ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillMeshTaskCmdPackExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                         uint32_t* count,
                                         ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillHizPyramidExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                    uint32_t* count,
                                    ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillMeshletHizRetestExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                          uint32_t* count,
                                          ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillGpuDrivenMeshExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                       uint32_t* count,
                                       ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillGpuDrivenGBufferMeshExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                              uint32_t* count,
                                              ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillSdfgiCascadeClearExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                           uint32_t* count,
                                           ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillSdfgiCascadeVoxelizeExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                              uint32_t* count,
                                              ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillSdfgiCascadeJfaExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                         uint32_t* count,
                                         ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillSdfgiCascadeFinalizeExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                              uint32_t* count,
                                              ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillSdfgiCascadeInjectExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                            uint32_t* count,
                                            ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillSdfgiCascadeProbesExpectedBindings(uint32_t* bindings, uint32_t* sets,
                                            uint32_t* count,
                                            ShaderDescriptorKind* kinds);

BLUNDER_CORE_API void fillSdfgiCascadeSliceDebugExpectedBindings(uint32_t* bindings,
                                                uint32_t* sets, uint32_t* count,
                                                ShaderDescriptorKind* kinds);

}  // namespace Blunder
