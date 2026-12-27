#include "runtime/function/render/forward/forward_shading.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/math/geometry.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_uint4.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec3.hpp>

#include "runtime/function/render/blinn_phong_editor_settings.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/shadow/mesh_shadow_casters.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/shadow/shadow_map_target.h"
#include "runtime/function/scene/light_eval.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/gltf_material_extras.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"

#include "EASTL/shared_ptr.h"

namespace Blunder {

namespace {

const glm::vec3 k_default_light_direction =
    glm::normalize(glm::vec3(0.45f, 0.7f, 0.55f));

constexpr float k_light_view_distance = 30.0f;

}  // namespace

void computeDirectionalLightMatrices(
    glm::vec3 light_dir, glm::vec3 focus, float ortho_half_extent,
    float near_plane, float far_plane, glm::mat4& out_light_view,
    glm::mat4& out_light_projection, glm::mat4& out_light_view_projection,
    float view_distance) {
  // `light_dir` is emit / shine (sun onto the scene). lookAt is −Z forward, so
  // the camera sits along −dir from the focus. Passing shading L puts it under
  // the floor and every receiver samples a cleared 1.0 depth.
  const float light_dir_length = glm::length(light_dir);
  const glm::vec3 normalized_light_dir =
      light_dir_length > 0.0001f ? light_dir / light_dir_length
                                 : k_default_light_direction;

  glm::vec3 up = kWorldUp;
  if (std::abs(glm::dot(normalized_light_dir, up)) > 0.95f) {
    up = kWorldForward;
  }

  const float distance =
      view_distance > 0.0001f ? view_distance : k_light_view_distance;
  const glm::vec3 light_position = focus - normalized_light_dir * distance;
  out_light_view = glm::lookAt(light_position, focus, up);
  // Match extractFrustumPlanes / the rest of classic gpu-driven shadow (OpenGL
  // clip Z). orthoZO here emptied the 1024 map after the emit look-at fix.
  out_light_projection = glm::ortho(-ortho_half_extent, ortho_half_extent,
                                    -ortho_half_extent, ortho_half_extent,
                                    near_plane, far_plane);
  out_light_projection[1][1] *= -1.0f;
  out_light_view_projection = out_light_projection * out_light_view;
}

void packStudioLight(ForwardMeshUniformData& mesh_ubo,
                     const BlinnPhongEditorSettings& editor,
                     const ForwardFrameState& frame_state) {
  const float light_dir_length = glm::length(editor.light_direction);
  const glm::vec3 light_dir =
      light_dir_length > 0.0001f
          ? editor.light_direction / light_dir_length
          : k_default_light_direction;
  mesh_ubo.light_direction = glm::vec4(light_dir, 0.0f);
  mesh_ubo.light_color = glm::vec4(editor.light_color, 0.0f);
  mesh_ubo.light_count = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
  GpuSceneLight& gpu = mesh_ubo.lights[0];
  gpu.position_type = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
  gpu.color_flags = glm::vec4(editor.light_color, 1.0f);
  gpu.emit_range = glm::vec4(-light_dir, 0.0f);
  gpu.cone_area = glm::vec4(1.0f, 0.0f, 1.0f, 0.0f);
  gpu.axis_x = glm::vec4(1.0f, 0.0f, 0.0f, frame_state.shadows_enabled ? 1.0f : 0.0f);
}

float gpuLightTypeCode(LightType type) {
  switch (type) {
    case LightType::point:
      return 1.0f;
    case LightType::spot:
      return 2.0f;
    case LightType::area:
      return 3.0f;
    case LightType::directional:
    default:
      return 0.0f;
  }
}

void packEvaluatedLight(GpuSceneLight& gpu, const EvaluatedLight& light,
                        EntityId shadow_caster_id, bool shadows_enabled,
                        const LocalShadowCasters* local_shadows) {
  gpu.position_type =
      glm::vec4(light.world_position, gpuLightTypeCode(light.type));
  const float illuminate =
      lightContributionIncludesIlluminate(light.contribution) ? 1.0f : 0.0f;
  gpu.color_flags = glm::vec4(light.color_times_intensity, illuminate);
  gpu.emit_range = glm::vec4(light.world_emit, light.range);
  const float area_or_blur =
      light.type == LightType::area ? light.width : light.shadow_blur;
  const float height_or_angular =
      light.type == LightType::area ? light.height : light.angular_distance;
  gpu.cone_area = glm::vec4(glm::cos(glm::radians(light.inner_cone_degrees)),
                            glm::cos(glm::radians(light.outer_cone_degrees)),
                            area_or_blur, height_or_angular);
  float code = k_shadow_code_none;
  if (local_shadows != nullptr) {
    code = shadowCodeForLight(light, shadow_caster_id, *local_shadows,
                              shadows_enabled);
  } else if (shadows_enabled && isValid(shadow_caster_id) &&
             light.entity_id == shadow_caster_id) {
    code = k_shadow_code_directional;
  }
  gpu.axis_x = glm::vec4(light.world_axis_x, code);
}

void packSceneLights(ForwardMeshUniformData& mesh_ubo,
                     const ForwardFrameState& frame_state,
                     EntityId mesh_entity_id) {
  mesh_ubo.ambient_color = glm::vec4(0.0f);
  mesh_ubo.light_count = glm::vec4(0.0f);
  if (frame_state.lighting_scene == nullptr) {
    return;
  }
  EvaluatedLight gathered[k_max_forward_scene_lights];
  const size_t count = gatherLightsForMesh(
      *frame_state.lighting_scene, mesh_entity_id, gathered,
      k_max_forward_scene_lights);
  mesh_ubo.light_count = glm::vec4(static_cast<float>(count), 0.0f, 0.0f, 0.0f);
  if (count > 0) {
    const Vec3 l = lightShadingL(gathered[0].type, gathered[0].world_emit,
                                 gathered[0].world_position, Vec3(0.0f));
    mesh_ubo.light_direction = glm::vec4(l, 0.0f);
    mesh_ubo.light_color = glm::vec4(gathered[0].color_times_intensity, 0.0f);
  }
  for (size_t i = 0; i < count; ++i) {
    packEvaluatedLight(mesh_ubo.lights[i], gathered[i],
                       frame_state.shadow_caster_id, frame_state.shadows_enabled,
                       &frame_state.local_shadows);
  }
}

void applyBlinnPhongToMeshUniforms(ForwardMeshUniformData& mesh_ubo,
                                    const MaterialAsset* material,
                                    const BlinnPhongEditorSettings& editor,
                                    const ForwardFrameState& frame_state,
                                    EntityId mesh_entity_id) {
  const glm::vec3 k_mesh_default_diffuse{1.0f, 1.0f, 1.0f};
  const glm::vec3 k_mesh_default_specular{0.4f, 0.4f, 0.4f};
  const glm::vec3 k_mesh_default_ambient{0.0f, 0.0f, 0.0f};
  constexpr float k_mesh_default_shininess = 32.0f;

  if (material != nullptr) {
    mesh_ubo.base_color_factor = material->getBaseColorFactor();
    mesh_ubo.diffuse_color = glm::vec4(material->getDiffuseColor(), 0.0f);
    mesh_ubo.specular_color_and_shininess =
        glm::vec4(material->getSpecularColor(), material->getShininess());
    mesh_ubo.material_flags = glm::vec4(
        material->isUnlit() ? 1.0f : 0.0f, 0.0f, 0.0f,
        material->isCameraFadeEnabled() ? 1.0f : 0.0f);
  } else {
    mesh_ubo.base_color_factor = glm::vec4(1.0f);
    mesh_ubo.diffuse_color = glm::vec4(k_mesh_default_diffuse, 0.0f);
    mesh_ubo.specular_color_and_shininess =
        glm::vec4(k_mesh_default_specular, k_mesh_default_shininess);
    mesh_ubo.material_flags = glm::vec4(0.0f);
  }

  if (frame_state.live_scene_lighting) {
    packSceneLights(mesh_ubo, frame_state, mesh_entity_id);
  } else {
    const glm::vec3 ambient =
        material != nullptr
            ? glm::max(material->getAmbientColor(), glm::vec3(0.0f))
            : k_mesh_default_ambient;
    mesh_ubo.ambient_color = glm::vec4(ambient, 0.0f);
    packStudioLight(mesh_ubo, editor, frame_state);
  }

  mesh_ubo.light_view_projection = frame_state.light_view_projection;
  const float inv_shadow_map_size =
      1.0f / static_cast<float>(ShadowMapTarget::k_shadow_map_size);
  const bool vsm_active =
      frame_state.mesh_shadows != nullptr &&
      frame_state.mesh_shadows->vsmEnabled();
  mesh_ubo.shadow_params = glm::vec4(
      frame_state.shadow_bias,
      (frame_state.shadows_enabled && !vsm_active) ? 1.0f : 0.0f,
      inv_shadow_map_size, 0.0f);
  if (frame_state.mesh_shadows != nullptr) {
    frame_state.mesh_shadows->applySamplingUniforms(mesh_ubo.shadow_sampling);
  }
}

void finalizeImportedPbrSampling(ForwardMeshUniformData& mesh_ubo,
                                 const MaterialAsset* material) {
  if (material == nullptr) {
    return;
  }

  const char* mr_uri = nullptr;
  if (const eastl::shared_ptr<Texture2DAsset>& mr =
          material->getMetallicRoughnessTextureAsset()) {
    mr_uri = mr->getVirtualPath().c_str();
  }
  const char* normal_uri = nullptr;
  if (const eastl::shared_ptr<Texture2DAsset>& normal =
          material->getNormalTextureAsset()) {
    normal_uri = normal->getVirtualPath().c_str();
  }
  const char* albedo_uri = nullptr;
  if (const eastl::shared_ptr<Texture2DAsset>& albedo =
          material->getBaseColorTextureAsset()) {
    albedo_uri = albedo->getVirtualPath().c_str();
  }
  const bool roughness_only = metallicRoughnessUriIsRoughnessOnly(mr_uri);
  const bool paper_grain = textureUriIsPaperGrain(normal_uri);
  const bool path_paper = textureUriIsPathPaperAlbedo(albedo_uri);
  const bool snow_paper = textureUriIsSnowPatchAlbedo(albedo_uri);
  const bool plateau_snow = textureUriIsPlateauSnowAlbedo(albedo_uri);
  const bool wall_snow = textureUriIsWallSnowAlbedo(albedo_uri);
  const bool creek_paper = textureUriIsCreekPaperAlbedo(albedo_uri);
  const bool water_film = textureUriIsWaterSurfaceFilm(albedo_uri);
  const bool dielectric_card =
      !water_film &&
      (roughness_only || paper_grain || path_paper || snow_paper ||
       plateau_snow || wall_snow || creek_paper || material->isPaperCard());
  if (dielectric_card) {
    mesh_ubo.metallic_roughness_factors.x = resolveImportedMetallicFactor(
        mesh_ubo.metallic_roughness_factors.x, GltfMaterialExtras{}, mr_uri);
    if (mesh_ubo.metallic_roughness_factors.x > 0.999f) {
      mesh_ubo.metallic_roughness_factors.x = 0.0f;
    }
    mesh_ubo.material_flags.z = 1.0f;
    mesh_ubo.pbr_texture_flags.w = 1.0f;
    mesh_ubo.pbr_texture_flags.y = 0.0f;
    // Keep materials lit by default (only explicit MaterialAsset::isUnlit()
    // sets material_flags.x) and preserve authored base_color_factor so
    // directional/spot lights, shadows, sky, and SDFGI shade all geometry.
    if (material->hasBaseColorTexture()) {
      mesh_ubo.metallic_roughness_factors.w =
          static_cast<float>(cgltf_alpha_mode_mask);
      mesh_ubo.metallic_roughness_factors.z = material->getAlphaCutoff();
    }
  }

  if (material->getAlphaMode() == cgltf_alpha_mode_mask ||
      (material->getAlphaMode() == cgltf_alpha_mode_blend &&
       material->getBaseColorFactor().a >= 0.999f &&
       material->hasBaseColorTexture())) {
    mesh_ubo.metallic_roughness_factors.w =
        static_cast<float>(cgltf_alpha_mode_mask);
    mesh_ubo.metallic_roughness_factors.z = material->getAlphaCutoff();
  }
}

void applyBindlessPbrMapFlags(glm::vec4& pbr_texture_flags,
                              const glm::uvec4& bindless_indices,
                              glm::vec4& material_flags) {
  if (bindless_indices.x == 0) {
    material_flags.y = 0.0f;
  }
  pbr_texture_flags.x = bindless_indices.y != 0 ? 1.0f : 0.0f;
  pbr_texture_flags.z = bindless_indices.w != 0 ? 1.0f : 0.0f;
  if (material_flags.z > 0.5f) {
    pbr_texture_flags.y = 0.0f;
  } else {
    pbr_texture_flags.y = bindless_indices.z != 0 ? 1.0f : 0.0f;
  }
}

void fillPbrMaterialFields(ForwardMeshUniformData& mesh_ubo,
                           const MaterialAsset* material,
                           cgltf_alpha_mode alpha_mode, float alpha_cutoff,
                           bool double_sided) {
  float metallic = 1.0f;
  float roughness = 1.0f;
  bool has_metallic_roughness_texture = false;
  const char* mr_uri = nullptr;
  if (material != nullptr) {
    mesh_ubo.base_color_factor = material->getBaseColorFactor();
    metallic = material->getMetallicFactor();
    roughness = material->getRoughnessFactor();
    has_metallic_roughness_texture = material->hasMetallicRoughnessTexture();
    if (const eastl::shared_ptr<Texture2DAsset>& mr =
            material->getMetallicRoughnessTextureAsset()) {
      mr_uri = mr->getVirtualPath().c_str();
    }
    mesh_ubo.material_flags.x = material->isUnlit() ? 1.0f : 0.0f;
    // y = has albedo map. Slot 0 is the smoke checker; untextured GEO
    // (snow patches) must use baseColorFactor, not bindless 0. Dummy paths,
    // dummy snow patches, plateau snow, and wall snow paper bind Godot albedo so
    // this flag is 1 and COLOR_0 RGB is skipped.
    mesh_ubo.material_flags.y =
        material->hasBaseColorTexture() ? 1.0f : 0.0f;
    mesh_ubo.material_flags.z = 0.0f;
    mesh_ubo.material_flags.w =
        material->isCameraFadeEnabled() ? 1.0f : 0.0f;
  } else {
    mesh_ubo.base_color_factor = glm::vec4(1.0f);
    mesh_ubo.material_flags = glm::vec4(0.0f);
  }

  // glTF defaults both factors to 1.0 when omitted, so an unauthored material
  // is indistinguishable from polished chrome. Metal has no diffuse lobe, and
  // with no IBL that renders the mesh black outside the specular highlight.
  if (!has_metallic_roughness_texture && metallic > 0.999f &&
      roughness > 0.999f) {
    metallic = 0.0f;
  }
  if (has_metallic_roughness_texture) {
    metallic = resolveImportedMetallicFactor(metallic, GltfMaterialExtras{},
                                             mr_uri);
  }

  mesh_ubo.metallic_roughness_factors =
      glm::vec4(metallic, roughness, alpha_cutoff,
                static_cast<float>(static_cast<int>(alpha_mode)));
  mesh_ubo.pbr_texture_flags = glm::vec4(
      material != nullptr && material->hasMetallicRoughnessTexture() ? 1.0f : 0.0f,
      material != nullptr && material->hasNormalTexture() ? 1.0f : 0.0f,
      material != nullptr && material->hasOcclusionTexture() ? 1.0f : 0.0f,
      double_sided ? 1.0f : 0.0f);
  finalizeImportedPbrSampling(mesh_ubo, material);
}

void applyPbrMaterialToMeshUniforms(ForwardMeshUniformData& mesh_ubo,
                                    const MaterialAsset* material,
                                    cgltf_alpha_mode alpha_mode,
                                    float alpha_cutoff, bool double_sided) {
  fillPbrMaterialFields(mesh_ubo, material, alpha_mode, alpha_cutoff,
                        double_sided);
}

void applyPbrToMeshUniforms(ForwardMeshUniformData& mesh_ubo,
                            const MaterialAsset* material,
                            const BlinnPhongEditorSettings& editor,
                            const ForwardFrameState& frame_state,
                            cgltf_alpha_mode alpha_mode, float alpha_cutoff,
                            bool double_sided, EntityId mesh_entity_id) {
  applyBlinnPhongToMeshUniforms(mesh_ubo, material, editor, frame_state,
                                mesh_entity_id);
  fillPbrMaterialFields(mesh_ubo, material, alpha_mode, alpha_cutoff,
                        double_sided);
}

float computeShadowOrthoHalfExtentFromAABB(const AABB& bounds,
                                         const glm::vec3& light_direction) {
  const glm::vec3 light_dir =
      glm::length(light_direction) > 0.0001f
          ? glm::normalize(light_direction)
          : k_default_light_direction;

  glm::vec3 tangent = glm::cross(light_dir, kWorldUp);
  if (glm::dot(tangent, tangent) < 0.0001f) {
    tangent = glm::cross(light_dir, kWorldForward);
  }
  tangent = glm::normalize(tangent);
  const glm::vec3 bitangent = glm::normalize(glm::cross(light_dir, tangent));

  const glm::vec3 corners[8] = {
      {bounds.min.x, bounds.min.y, bounds.min.z},
      {bounds.max.x, bounds.min.y, bounds.min.z},
      {bounds.min.x, bounds.max.y, bounds.min.z},
      {bounds.max.x, bounds.max.y, bounds.min.z},
      {bounds.min.x, bounds.min.y, bounds.max.z},
      {bounds.max.x, bounds.min.y, bounds.max.z},
      {bounds.min.x, bounds.max.y, bounds.max.z},
      {bounds.max.x, bounds.max.y, bounds.max.z},
  };

  float min_u = std::numeric_limits<float>::max();
  float max_u = std::numeric_limits<float>::lowest();
  float min_v = std::numeric_limits<float>::max();
  float max_v = std::numeric_limits<float>::lowest();
  for (const glm::vec3& corner : corners) {
    const float u = glm::dot(corner, tangent);
    const float v = glm::dot(corner, bitangent);
    min_u = std::min(min_u, u);
    max_u = std::max(max_u, u);
    min_v = std::min(min_v, v);
    max_v = std::max(max_v, v);
  }

  const float half_u = (max_u - min_u) * 0.5f;
  const float half_v = (max_v - min_v) * 0.5f;
  const float radius = std::sqrt(half_u * half_u + half_v * half_v);
  return std::max(radius * 1.05f, 2.0f);
}

DirectionalShadowPlacement computeDirectionalShadowPlacementFromAABB(
    const AABB& bounds, const glm::vec3& light_direction) {
  DirectionalShadowPlacement place;
  place.ortho_half_extent =
      computeShadowOrthoHalfExtentFromAABB(bounds, light_direction);
  const float radius = glm::length(bounds.extents());
  place.view_distance = std::max(radius * 1.1f, 8.0f);
  place.near_plane = 0.1f;
  place.far_plane = std::max(place.view_distance * 2.0f + 8.0f, 60.0f);
  return place;
}

}  // namespace Blunder
