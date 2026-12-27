#pragma once

#include "runtime/core/base/core_export.h"

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <glm/ext/vector_uint4.hpp>

#include <cgltf.h>

#include "runtime/core/math/geometry.h"
#include "runtime/function/render/shadow/virtual_shadow_map.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/gpu_skinning.h"

namespace Blunder {

class MaterialAsset;
class SceneInstance;
struct BlinnPhongEditorSettings;
struct EvaluatedLight;
struct ForwardFrameState;
struct LocalShadowCasters;

constexpr uint32_t k_max_forward_scene_lights = 8;

struct GpuSceneLight {
  glm::vec4 position_type{0.0f};
  glm::vec4 color_flags{0.0f};
  glm::vec4 emit_range{0.0f, 0.0f, -1.0f, 0.0f};
  glm::vec4 cone_area{0.0f};
  glm::vec4 axis_x{1.0f, 0.0f, 0.0f, 0.0f};
};

/// GPU bone palette SSBO shared with skinned shaders; see k_max_gpu_skin_joints.
/// Memory is 512 column-major mat4 = 32 KiB. Shaders bind this as
/// ByteAddressBuffer and Load4 at joint*64 + col*16, then blend GLM columns
/// (see gpu_skin_palette.slang). Do not rebuild a float4x4 from the columns.
struct GpuSkinPaletteData {
  glm::mat4 joint_matrices[k_max_gpu_skin_joints];
};
static_assert(sizeof(GpuSkinPaletteData) ==
                  sizeof(glm::mat4) * k_max_gpu_skin_joints,
              "GpuSkinPaletteData must be a tight mat4 array");

/// Mesh UBO layout shared with engine/shaders/basic.slang / pbr.slang (std140).
struct ForwardMeshUniformData {
  glm::mat4 model;
  glm::mat4 view;
  glm::mat4 projection;
  glm::vec4 camera_position{0.0f};
  glm::vec4 light_direction{0.45f, 0.7f, 0.55f, 0.0f};
  glm::vec4 light_color{1.0f};
  glm::vec4 base_color_factor{1.0f};
  glm::vec4 ambient_color{0.15f, 0.15f, 0.15f, 0.0f};
  glm::vec4 diffuse_color{0.85f, 0.85f, 0.85f, 0.0f};
  glm::vec4 specular_color_and_shininess{0.4f, 0.4f, 0.4f, 32.0f};
  glm::vec4 material_flags{0.0f};  // x unlit/paper, y albedo map, z roughness-only MR
  glm::mat4 normal_matrix{1.0f};
  glm::mat4 light_view_projection{1.0f};
  glm::vec4 shadow_params{0.0f};
  glm::vec4 metallic_roughness_factors{1.0f, 1.0f, 0.5f, 0.0f};
  glm::vec4 pbr_texture_flags{0.0f};
  glm::uvec4 bindless_texture_indices{0};
  glm::vec4 light_count{0.0f};
  GpuSceneLight lights[k_max_forward_scene_lights];
  ShadowSamplingUniform shadow_sampling{};
};

/// Live scene lighting has no IBL. GPU-driven / deferred both multiply
/// albedo by this floor so a clipped directional map cannot zero the forest.
constexpr float k_live_lighting_ambient_floor = 0.22f;

struct DirectionalShadowPlacement {
  float view_distance{30.0f};
  float near_plane{0.1f};
  float far_plane{60.0f};
  float ortho_half_extent{14.0f};
};

BLUNDER_CORE_API void computeDirectionalLightMatrices(
    glm::vec3 light_dir, glm::vec3 focus, float ortho_half_extent,
    float near_plane, float far_plane, glm::mat4& out_light_view,
    glm::mat4& out_light_projection, glm::mat4& out_light_view_projection,
    float view_distance = 30.0f);

/// Packs one evaluated Light into the GPU layout shared by pbr.slang and
/// deferred_lighting.slang. `axis_x.w` is the shadow code: 0 none, 1 directional
/// VSM/classic, 2+i point cube slot, 10+i spot slot.
BLUNDER_CORE_API void packEvaluatedLight(GpuSceneLight& gpu, const EvaluatedLight& light,
                        EntityId shadow_caster_id, bool shadows_enabled,
                        const LocalShadowCasters* local_shadows = nullptr);

BLUNDER_CORE_API void applyBlinnPhongToMeshUniforms(ForwardMeshUniformData& mesh_ubo,
                                    const MaterialAsset* material,
                                    const BlinnPhongEditorSettings& editor,
                                    const ForwardFrameState& frame_state,
                                    EntityId mesh_entity_id = k_invalid_entity_id);

BLUNDER_CORE_API void applyPbrToMeshUniforms(ForwardMeshUniformData& mesh_ubo,
                            const MaterialAsset* material,
                            const BlinnPhongEditorSettings& editor,
                            const ForwardFrameState& frame_state,
                            cgltf_alpha_mode alpha_mode, float alpha_cutoff,
                            bool double_sided,
                            EntityId mesh_entity_id = k_invalid_entity_id);

/// Material-only PBR fields (base_color_factor, metallic_roughness_factors,
/// pbr_texture_flags, material_flags) without packing scene lights or shadow
/// uniforms. Used by GPU-driven instance packing where `ubo.lights` is unused.
BLUNDER_CORE_API void applyPbrMaterialToMeshUniforms(
    ForwardMeshUniformData& mesh_ubo, const MaterialAsset* material,
    cgltf_alpha_mode alpha_mode, float alpha_cutoff, bool double_sided);

/// GPU pack: roughness-named MR maps are not glTF ORM. Zero spec-default
/// metal, skip B-as-metal (`material_flags.z`), MASK cutout, two-sided cards,
/// and skip non-tangent grain maps while preserving lit PBR shading and
/// authored baseColorFactor.
BLUNDER_CORE_API void finalizeImportedPbrSampling(ForwardMeshUniformData& mesh_ubo,
                                 const MaterialAsset* material);

/// Bindless 0 is the checker fallback. Roughness-only / paper cards keep
/// `pbr_texture_flags.y` off so `paper_rough` cannot be sampled as a normal.
/// Clears `material_flags.y` when albedo bindless is 0 so pending TextureLoader
/// residency uses baseColorFactor instead of smoke-checker.
BLUNDER_CORE_API void applyBindlessPbrMapFlags(glm::vec4& pbr_texture_flags,
                              const glm::uvec4& bindless_indices,
                              glm::vec4& material_flags);

BLUNDER_CORE_API float computeShadowOrthoHalfExtentFromAABB(const AABB& bounds,
                                           const glm::vec3& light_direction);

/// Sits the directional ortho camera outside `bounds` so no AABB corner is
/// behind the light or past `far_plane`. The 30/60 courtyard defaults clip a
/// ~175 m forest and shade it black.
BLUNDER_CORE_API DirectionalShadowPlacement computeDirectionalShadowPlacementFromAABB(
    const AABB& bounds, const glm::vec3& light_direction);

}  // namespace Blunder
