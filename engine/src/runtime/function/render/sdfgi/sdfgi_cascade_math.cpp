#include "runtime/function/render/sdfgi/sdfgi_cascade_math.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <cgltf.h>

#include "EASTL/string.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/object/object.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/light_eval.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/gltf_material_extras.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"

namespace Blunder {

namespace {

eastl::string toLowerSlash(const char* text) {
  eastl::string out;
  if (text == nullptr) {
    return out;
  }
  const size_t len = std::strlen(text);
  out.resize(len);
  for (size_t i = 0; i < len; ++i) {
    unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == '\\') {
      out[i] = '/';
    } else if (c >= 'A' && c <= 'Z') {
      out[i] = static_cast<char>(c - 'A' + 'a');
    } else {
      out[i] = static_cast<char>(c);
    }
  }
  return out;
}

bool containsAny(const eastl::string& haystack, const char* const* needles,
                 size_t count) {
  if (haystack.empty()) {
    return false;
  }
  for (size_t i = 0; i < count; ++i) {
    if (haystack.find(needles[i]) != eastl::string::npos) {
      return true;
    }
  }
  return false;
}

float srgbChannelToLinear(float c) {
  c = std::clamp(c, 0.0f, 1.0f);
  if (c <= 0.04045f) {
    return c / 12.92f;
  }
  return std::pow((c + 0.055f) / 1.055f, 2.4f);
}

glm::vec3 sampleTextureLinearRgb(const Texture2DAsset* texture,
                                 const glm::vec2& uv) {
  if (texture == nullptr || texture->getWidth() == 0 ||
      texture->getHeight() == 0 || texture->getChannels() < 3) {
    return glm::vec3(1.0f);
  }
  const uint8_t* pixels = texture->getPixelData();
  const size_t byte_size = texture->getPixelByteSize();
  const uint32_t w = texture->getWidth();
  const uint32_t h = texture->getHeight();
  const uint32_t ch = texture->getChannels();
  if (pixels == nullptr ||
      byte_size < static_cast<size_t>(w) * static_cast<size_t>(h) * ch) {
    return glm::vec3(1.0f);
  }

  float u = uv.x - std::floor(uv.x);
  float v = uv.y - std::floor(uv.y);
  const uint32_t px = std::min(
      static_cast<uint32_t>(std::clamp(u, 0.0f, 0.999999f) * static_cast<float>(w)),
      w - 1u);
  const uint32_t py = std::min(
      static_cast<uint32_t>(std::clamp(v, 0.0f, 0.999999f) * static_cast<float>(h)),
      h - 1u);
  const size_t offset =
      (static_cast<size_t>(py) * static_cast<size_t>(w) + px) * ch;
  return glm::vec3(
      srgbChannelToLinear(static_cast<float>(pixels[offset + 0]) / 255.0f),
      srgbChannelToLinear(static_cast<float>(pixels[offset + 1]) / 255.0f),
      srgbChannelToLinear(static_cast<float>(pixels[offset + 2]) / 255.0f));
}

bool entityOrAncestorInGroup(const SceneInstance& scene, EntityId id,
                             const char* group_name) {
  EntityId cursor = id;
  for (int depth = 0; depth < 32 && isValid(cursor); ++depth) {
    if (scene.isInGroup(cursor, group_name)) {
      return true;
    }
    const Entity* ent = scene.getEntity(cursor);
    if (ent == nullptr) {
      break;
    }
    cursor = ent->getParentId();
  }
  return false;
}

bool entityOrAncestorIsDynamic(const SceneInstance& scene, EntityId id) {
  EntityId cursor = id;
  for (int depth = 0; depth < 32 && isValid(cursor); ++depth) {
    if (scene.getCharacterController(cursor) != nullptr ||
        scene.getLeash(cursor) != nullptr) {
      return true;
    }
    if (const Object* obj = scene.findBoundObject(cursor)) {
      if (obj->hasSkeleton() || obj->hasAnimationPlayer() ||
          obj->hasAnimationTree()) {
        return true;
      }
    }
    const Entity* ent = scene.getEntity(cursor);
    if (ent == nullptr) {
      break;
    }
    cursor = ent->getParentId();
  }
  return false;
}

void appendSubdividedTriangle(const glm::vec3& p0, const glm::vec3& p1,
                              const glm::vec3& p2, const glm::vec3& normal,
                              const glm::vec3& albedo, float max_edge_length,
                              int depth,
                              eastl::vector<SdfgiTriangleGpu>& out_triangles,
                              bool& truncated) {
  if (out_triangles.size() >= k_sdfgi_max_triangles) {
    truncated = true;
    return;
  }

  const float e01 = glm::length(p1 - p0);
  const float e12 = glm::length(p2 - p1);
  const float e20 = glm::length(p0 - p2);
  const float longest = std::max(e01, std::max(e12, e20));

  if (max_edge_length > 0.0f && longest > max_edge_length && depth < 4) {
    if (e01 >= e12 && e01 >= e20) {
      const glm::vec3 m = 0.5f * (p0 + p1);
      appendSubdividedTriangle(p0, m, p2, normal, albedo, max_edge_length,
                               depth + 1, out_triangles, truncated);
      appendSubdividedTriangle(m, p1, p2, normal, albedo, max_edge_length,
                               depth + 1, out_triangles, truncated);
    } else if (e12 >= e20) {
      const glm::vec3 m = 0.5f * (p1 + p2);
      appendSubdividedTriangle(p0, p1, m, normal, albedo, max_edge_length,
                               depth + 1, out_triangles, truncated);
      appendSubdividedTriangle(p0, m, p2, normal, albedo, max_edge_length,
                               depth + 1, out_triangles, truncated);
    } else {
      const glm::vec3 m = 0.5f * (p2 + p0);
      appendSubdividedTriangle(p0, p1, m, normal, albedo, max_edge_length,
                               depth + 1, out_triangles, truncated);
      appendSubdividedTriangle(m, p1, p2, normal, albedo, max_edge_length,
                               depth + 1, out_triangles, truncated);
    }
    return;
  }

  SdfgiTriangleGpu gpu{};
  gpu.v0_albedo_r = glm::vec4(p0, albedo.r);
  gpu.v1_albedo_g = glm::vec4(p1, albedo.g);
  gpu.v2_albedo_b = glm::vec4(p2, albedo.b);
  gpu.normal_pad = glm::vec4(normal, 0.0f);
  out_triangles.push_back(gpu);
}

bool envTruthy(const char* value) {
  if (value == nullptr || value[0] == '\0') {
    return false;
  }
  return value[0] == '1' || value[0] == 't' || value[0] == 'T' ||
         value[0] == 'y' || value[0] == 'Y';
}

}  // namespace

glm::vec4 sdfgiEvaluateVoxelCpu(const glm::vec3& world_pos,
                                const SdfgiTriangleGpu* triangles,
                                size_t triangle_count, float max_distance,
                                float tie_epsilon) {
  if (triangles == nullptr || triangle_count == 0) {
    return glm::vec4(0.0f, 0.0f, 0.0f, max_distance);
  }

  float best_dist = max_distance;
  float best_align = -1.0f;
  size_t best_index = triangle_count;
  glm::vec3 best_closest(0.0f);

  for (size_t i = 0; i < triangle_count; ++i) {
    const SdfgiTriangleGpu& tri = triangles[i];
    const glm::vec3 v0(tri.v0_albedo_r.x, tri.v0_albedo_r.y, tri.v0_albedo_r.z);
    const glm::vec3 v1(tri.v1_albedo_g.x, tri.v1_albedo_g.y, tri.v1_albedo_g.z);
    const glm::vec3 v2(tri.v2_albedo_b.x, tri.v2_albedo_b.y, tri.v2_albedo_b.z);
    const glm::vec3 n(tri.normal_pad.x, tri.normal_pad.y, tri.normal_pad.z);

    const glm::vec3 q = sdfgiClosestPointOnTriangle(world_pos, v0, v1, v2);
    const glm::vec3 diff = world_pos - q;
    const float dist = glm::length(diff);
    const float align =
        dist > 1e-6f ? std::fabs(glm::dot(diff / dist, n)) : 1.0f;

    const bool strictly_closer = dist + tie_epsilon < best_dist;
    const bool tie_better_normal =
        std::fabs(dist - best_dist) <= tie_epsilon && align > best_align;
    if (best_index == triangle_count || strictly_closer || tie_better_normal) {
      best_dist = dist;
      best_align = align;
      best_index = i;
      best_closest = q;
    }
  }

  if (best_index == triangle_count) {
    return glm::vec4(0.0f, 0.0f, 0.0f, max_distance);
  }

  const SdfgiTriangleGpu& win = triangles[best_index];
  const glm::vec3 albedo(win.v0_albedo_r.w, win.v1_albedo_g.w,
                         win.v2_albedo_b.w);
  const glm::vec3 normal(win.normal_pad.x, win.normal_pad.y, win.normal_pad.z);
  const glm::vec3 diff = world_pos - best_closest;
  float signed_dist = best_dist;
  if (best_dist < 1e-5f) {
    signed_dist = 0.0f;
  } else if (glm::dot(diff, normal) < 0.0f) {
    signed_dist = -best_dist;
  }
  return glm::vec4(albedo, signed_dist);
}

SdfgiSliceDebugSettings sdfgiSliceDebugSettingsFromEnv() {
  SdfgiSliceDebugSettings settings{};
  settings.enabled = envTruthy(std::getenv("BLUNDER_SDFGI_SLICE_DEBUG"));

  if (const char* cascade_env = std::getenv("BLUNDER_SDFGI_SLICE_CASCADE")) {
    char* end = nullptr;
    const long val = std::strtol(cascade_env, &end, 10);
    if (end != cascade_env && val >= 0) {
      settings.cascade_index =
          clampSdfgiCascadeIndex(static_cast<uint32_t>(val));
    }
  }

  if (const char* axis_env = std::getenv("BLUNDER_SDFGI_SLICE_AXIS")) {
    const char c = static_cast<char>(
        std::tolower(static_cast<unsigned char>(axis_env[0])));
    if (c == 'x' || c == '0') {
      settings.axis = SdfgiSliceAxis::x;
    } else if (c == 'y' || c == '1') {
      settings.axis = SdfgiSliceAxis::y;
    } else if (c == 'z' || c == '2') {
      settings.axis = SdfgiSliceAxis::z;
    }
  }

  if (const char* pos_env = std::getenv("BLUNDER_SDFGI_SLICE_POS")) {
    char* end = nullptr;
    const float val = std::strtof(pos_env, &end);
    if (end != pos_env) {
      settings.slice_position = clampSdfgiSlicePosition(val);
    }
  }

  if (const char* mode_env = std::getenv("BLUNDER_SDFGI_SLICE_MODE")) {
    const eastl::string lower = toLowerSlash(mode_env);
    if (lower == "split" || lower == "1") {
      settings.mode = SdfgiSliceVisualMode::split;
    } else if (lower == "albedo" || lower == "2") {
      settings.mode = SdfgiSliceVisualMode::albedo;
    } else if (lower == "radiance" || lower == "3") {
      settings.mode = SdfgiSliceVisualMode::radiance;
    } else {
      settings.mode = SdfgiSliceVisualMode::sdf;
    }
  }

  return settings;
}

SdfgiLightInjectInputs buildSdfgiLightInjectInputs(
    const SceneInstance* scene, const EnvironmentComponent* world_env,
    bool world_look_enabled, const glm::vec3* fallback_sun_dir,
    const glm::vec3* fallback_sun_color) {
  SdfgiLightInjectInputs out{};
  out.sun_direction = glm::normalize(glm::vec3(-0.502215f, -0.479927f, 0.71934f));

  if (scene != nullptr) {
    EvaluatedLight list[k_max_deferred_light_list]{};
    const size_t list_count =
        buildDeferredFullscreenLightList(*scene, list, k_max_deferred_light_list);
    for (size_t i = 0; i < list_count; ++i) {
      if (list[i].type == LightType::directional &&
          lightContributionIncludesIlluminate(list[i].contribution)) {
        const float emit_len = glm::length(list[i].world_emit);
        if (emit_len > 1e-4f) {
          out.sun_direction = -list[i].world_emit / emit_len;
        }
        out.sun_color = glm::max(list[i].color_times_intensity, glm::vec3(0.0f));
        out.sun_enabled = true;
        break;
      }
    }
  } else if (fallback_sun_dir != nullptr && fallback_sun_color != nullptr) {
    const float dir_len = glm::length(*fallback_sun_dir);
    out.sun_direction =
        dir_len > 1e-4f ? (*fallback_sun_dir / dir_len)
                        : glm::normalize(glm::vec3(0.45f, 0.7f, 0.55f));
    out.sun_color = glm::max(*fallback_sun_color, glm::vec3(0.0f));
    out.sun_enabled = true;
  }

  if (world_look_enabled && world_env != nullptr && world_env->sky_enabled) {
    out.sky_enabled = true;
    out.sky_top = glm::max(world_env->sky_top, glm::vec3(0.0f));
    out.sky_horizon = glm::max(world_env->sky_horizon, glm::vec3(0.0f));
    out.sky_curve = world_env->sky_curve;
    out.sky_energy = std::max(world_env->sky_energy, 0.0f);
    out.sun_angle_max = world_env->sun_angle_max;
    out.sun_curve = world_env->sun_curve;
    out.background_energy = std::max(world_env->background_energy, 0.0f);
  }

  return out;
}

bool pathLooksLikeSdfgiVegetation(const char* path_or_name) {
  if (path_or_name == nullptr || path_or_name[0] == '\0') {
    return false;
  }
  const eastl::string lower = toLowerSlash(path_or_name);
  static constexpr const char* k_vegetation_tokens[] = {
      "shrubs_and_grass/",
      "assets/lib/bushes/",
      "/bushes/",
      "bushlet",
      "foliage",
      "vegetation",
      "pine_leaves",
      "tree_leaves",
      "_leaves",
      "leaves_",
      "_leaf",
      "leaf_",
      "grass",
      "shrub",
      "reed",
      "fern",
      "hedge",
      "canopy",
      "flower",
      "weed",
  };
  return containsAny(lower, k_vegetation_tokens,
                     sizeof(k_vegetation_tokens) / sizeof(k_vegetation_tokens[0]));
}

bool materialLooksLikeSdfgiPaperSheet(const MaterialAsset* material,
                                      const char* mesh_path) {
  if (mesh_path != nullptr && mesh_path[0] != '\0') {
    if (meshSourceLooksLikeDummyPathSet(mesh_path) ||
        meshSourceLooksLikeDummySnowPatchSet(mesh_path)) {
      return true;
    }
    const eastl::string lower_mesh = toLowerSlash(mesh_path);
    static constexpr const char* k_paper_mesh_tokens[] = {
        "paper_card",
        "paper_sheet",
        "snow_patch",
        "snow_patches",
        "stone_plateau_snow",
        "stone_wall_snow",
    };
    if (containsAny(lower_mesh, k_paper_mesh_tokens,
                    sizeof(k_paper_mesh_tokens) /
                        sizeof(k_paper_mesh_tokens[0]))) {
      return true;
    }
  }

  if (material == nullptr) {
    return false;
  }
  if (material->isPaperCard()) {
    return true;
  }

  const char* mat_path = material->getVirtualPath().c_str();
  if (materialNameIsDummyPath(mat_path) ||
      materialNameIsDummySnowPatch(mat_path) ||
      materialNameIsSnowEdgePlateau(mat_path) ||
      materialNameIsWallSnow(mat_path)) {
    return true;
  }

  const char* albedo_uri = nullptr;
  if (const eastl::shared_ptr<Texture2DAsset>& tex =
          material->getBaseColorTextureAsset()) {
    albedo_uri = tex->getVirtualPath().c_str();
  }
  const char* mr_uri = nullptr;
  if (const eastl::shared_ptr<Texture2DAsset>& tex =
          material->getMetallicRoughnessTextureAsset()) {
    mr_uri = tex->getVirtualPath().c_str();
  }
  const char* normal_uri = nullptr;
  if (const eastl::shared_ptr<Texture2DAsset>& tex =
          material->getNormalTextureAsset()) {
    normal_uri = tex->getVirtualPath().c_str();
  }

  if (textureUriIsPaperGrain(normal_uri) ||
      textureUriIsPathPaperAlbedo(albedo_uri) ||
      textureUriIsSnowPatchAlbedo(albedo_uri) ||
      textureUriIsPlateauSnowAlbedo(albedo_uri) ||
      textureUriIsWallSnowAlbedo(albedo_uri) ||
      textureUriIsCreekPaperAlbedo(albedo_uri) ||
      metallicRoughnessUriIsRoughnessOnly(mr_uri)) {
    return true;
  }

  return false;
}

SdfgiMeshExclusionReason classifyMeshForSdfgi(
    const SceneInstance& scene, EntityId entity_id,
    const MeshRendererComponent& renderer) {
  if (!scene.isActiveInHierarchy(entity_id)) {
    return SdfgiMeshExclusionReason::Inactive;
  }
  if (!renderer.mesh || renderer.mesh->getVertexCount() == 0 ||
      renderer.mesh->getIndexCount() < 3) {
    return SdfgiMeshExclusionReason::MissingMesh;
  }
  if (renderer.mesh->isSkinned()) {
    return SdfgiMeshExclusionReason::Skinned;
  }
  if (entityOrAncestorIsDynamic(scene, entity_id)) {
    return SdfgiMeshExclusionReason::DynamicEntity;
  }

  // Gameplay foliage groups assigned by se_world_flatten / scene authoring.
  if (entityOrAncestorInGroup(scene, entity_id, "WiggleBush") ||
      entityOrAncestorInGroup(scene, entity_id, "ToppleFoliage") ||
      entityOrAncestorInGroup(scene, entity_id, "CollisionGrass") ||
      entityOrAncestorInGroup(scene, entity_id, "Foliage") ||
      entityOrAncestorInGroup(scene, entity_id, "Vegetation")) {
    return SdfgiMeshExclusionReason::Vegetation;
  }

  const MaterialAsset* material = renderer.material.get();
  if (material == nullptr) {
    material = renderer.mesh->getMaterialAsset().get();
  }

  // Check water surface films before opaque/paper rules.
  if (material != nullptr && material->getBaseColorTextureAsset()) {
    const char* albedo_uri =
        material->getBaseColorTextureAsset()->getVirtualPath().c_str();
    if (textureUriIsWaterSurfaceFilm(albedo_uri)) {
      return SdfgiMeshExclusionReason::WaterSurfaceFilm;
    }
  }

  // Static opaque only: exclude alpha-blend and alpha-mask (cutout cards).
  const cgltf_alpha_mode alpha_mode =
      material != nullptr ? material->getAlphaMode() : renderer.alpha_mode;
  if (alpha_mode != cgltf_alpha_mode_opaque) {
    return SdfgiMeshExclusionReason::NonOpaqueAlpha;
  }
  if (material != nullptr &&
      (material->isBlendTransparent() || material->isMaskTransparent() ||
       material->usesForwardTransparentPass() ||
       material->getBaseColorFactor().a < 0.999f)) {
    return SdfgiMeshExclusionReason::NonOpaqueAlpha;
  }

  const char* mesh_vp = renderer.mesh->getVirtualPath().c_str();
  const eastl::string mesh_abs(
      renderer.mesh->getAbsolutePath().generic_string().c_str());

  // Thin paper sheets stay out of the distance field.
  if (materialLooksLikeSdfgiPaperSheet(material, mesh_vp) ||
      materialLooksLikeSdfgiPaperSheet(material, mesh_abs.c_str())) {
    return SdfgiMeshExclusionReason::PaperSheet;
  }

  // Path / entity name conventions for vegetation & foliage.
  if (pathLooksLikeSdfgiVegetation(mesh_vp) ||
      pathLooksLikeSdfgiVegetation(mesh_abs.c_str())) {
    return SdfgiMeshExclusionReason::Vegetation;
  }
  if (material != nullptr) {
    if (pathLooksLikeSdfgiVegetation(material->getVirtualPath().c_str())) {
      return SdfgiMeshExclusionReason::Vegetation;
    }
    if (material->getBaseColorTextureAsset() &&
        pathLooksLikeSdfgiVegetation(
            material->getBaseColorTextureAsset()->getVirtualPath().c_str())) {
      return SdfgiMeshExclusionReason::Vegetation;
    }
  }
  EntityId cursor = entity_id;
  for (int depth = 0; depth < 4 && isValid(cursor); ++depth) {
    const Entity* ent = scene.getEntity(cursor);
    if (ent == nullptr) {
      break;
    }
    if (pathLooksLikeSdfgiVegetation(ent->getName().c_str())) {
      return SdfgiMeshExclusionReason::Vegetation;
    }
    cursor = ent->getParentId();
  }

  return SdfgiMeshExclusionReason::Included;
}

void gatherSdfgiStaticOpaqueTriangles(
    const SceneInstance& scene,
    eastl::vector<SdfgiTriangleGpu>& out_triangles, SdfgiGatherStats* out_stats,
    float max_edge_length) {
  out_triangles.clear();
  SdfgiGatherStats stats{};

  scene.forEachMeshRenderer(
      [&](EntityId entity_id, const MeshRendererComponent& renderer) {
        ++stats.total_renderers;
        const SdfgiMeshExclusionReason reason =
            classifyMeshForSdfgi(scene, entity_id, renderer);
        switch (reason) {
          case SdfgiMeshExclusionReason::Included:
            break;
          case SdfgiMeshExclusionReason::Inactive:
            ++stats.excluded_inactive;
            return;
          case SdfgiMeshExclusionReason::MissingMesh:
            ++stats.excluded_missing_mesh;
            return;
          case SdfgiMeshExclusionReason::Skinned:
            ++stats.excluded_skinned;
            return;
          case SdfgiMeshExclusionReason::DynamicEntity:
            ++stats.excluded_dynamic;
            return;
          case SdfgiMeshExclusionReason::NonOpaqueAlpha:
            ++stats.excluded_non_opaque;
            return;
          case SdfgiMeshExclusionReason::WaterSurfaceFilm:
            ++stats.excluded_water_film;
            return;
          case SdfgiMeshExclusionReason::PaperSheet:
            ++stats.excluded_paper_sheet;
            return;
          case SdfgiMeshExclusionReason::Vegetation:
            ++stats.excluded_vegetation;
            return;
        }

        const MeshAsset& mesh = *renderer.mesh;
        const eastl::vector<MeshVertex>& vertices = mesh.getVertices();
        const eastl::vector<uint32_t>& indices = mesh.getIndices();
        const glm::mat4 world = scene.getWorldMatrix(entity_id);
        const glm::mat3 world3(world);
        const float det = glm::determinant(world3);
        const bool flip_winding = det < 0.0f;
        const glm::mat3 normal_mat =
            std::fabs(det) > 1e-12f ? glm::transpose(glm::inverse(world3))
                                    : glm::mat3(1.0f);

        const MaterialAsset* material = renderer.material.get();
        if (material == nullptr) {
          material = mesh.getMaterialAsset().get();
        }
        glm::vec3 mat_albedo(0.8f);
        const Texture2DAsset* albedo_tex = nullptr;
        if (material != nullptr) {
          const glm::vec4& base = material->getBaseColorFactor();
          mat_albedo = glm::clamp(glm::vec3(base.r, base.g, base.b),
                                  glm::vec3(0.0f), glm::vec3(1.0f));
          albedo_tex = material->getBaseColorTextureAsset().get();
        }

        ++stats.included_meshes;
        const size_t tri_count = indices.size() / 3u;
        for (size_t t = 0; t < tri_count; ++t) {
          if (out_triangles.size() >= k_sdfgi_max_triangles) {
            stats.truncated_to_cap = true;
            break;
          }
          const uint32_t i0 = indices[t * 3u + 0u];
          const uint32_t i1 = indices[t * 3u + 1u];
          const uint32_t i2 = indices[t * 3u + 2u];
          if (i0 >= vertices.size() || i1 >= vertices.size() ||
              i2 >= vertices.size()) {
            continue;
          }

          const MeshVertex& v0 = vertices[i0];
          const MeshVertex& v1 = vertices[i1];
          const MeshVertex& v2 = vertices[i2];

          const glm::vec3 p0 = glm::vec3(world * glm::vec4(v0.position, 1.0f));
          const glm::vec3 p1 = glm::vec3(world * glm::vec4(v1.position, 1.0f));
          const glm::vec3 p2 = glm::vec3(world * glm::vec4(v2.position, 1.0f));

          glm::vec3 cross_n = glm::cross(p1 - p0, p2 - p0);
          const float area2 = glm::length(cross_n);
          if (area2 < 1e-8f) {
            continue;
          }
          glm::vec3 face_normal = cross_n / area2;
          if (flip_winding) {
            face_normal = -face_normal;
          }
          // Align face normal with authored vertex normals if well-defined.
          const glm::vec3 avg_vn =
              normal_mat * (v0.normal + v1.normal + v2.normal);
          if (glm::dot(avg_vn, avg_vn) > 1e-6f &&
              glm::dot(face_normal, avg_vn) < 0.0f) {
            face_normal = -face_normal;
          }

          const glm::vec3 avg_vcolor =
              glm::clamp((glm::vec3(v0.color) + glm::vec3(v1.color) +
                          glm::vec3(v2.color)) /
                             3.0f,
                         glm::vec3(0.0f), glm::vec3(1.0f));
          const glm::vec2 centroid_uv = (v0.uv + v1.uv + v2.uv) / 3.0f;
          const glm::vec3 tex_rgb =
              sampleTextureLinearRgb(albedo_tex, centroid_uv);
          const glm::vec3 tri_albedo =
              glm::clamp(mat_albedo * avg_vcolor * tex_rgb, glm::vec3(0.0f),
                         glm::vec3(1.0f));

          appendSubdividedTriangle(p0, p1, p2, face_normal, tri_albedo,
                                   max_edge_length, 0, out_triangles,
                                   stats.truncated_to_cap);
        }
      });

  stats.included_triangles = static_cast<uint32_t>(out_triangles.size());
  if (out_stats != nullptr) {
    *out_stats = stats;
  }
}

const char* sdfgiExclusionReasonName(SdfgiMeshExclusionReason reason) {
  switch (reason) {
    case SdfgiMeshExclusionReason::Included:
      return "Included";
    case SdfgiMeshExclusionReason::Inactive:
      return "Inactive";
    case SdfgiMeshExclusionReason::MissingMesh:
      return "MissingMesh";
    case SdfgiMeshExclusionReason::Skinned:
      return "Skinned";
    case SdfgiMeshExclusionReason::DynamicEntity:
      return "DynamicEntity";
    case SdfgiMeshExclusionReason::NonOpaqueAlpha:
      return "NonOpaqueAlpha";
    case SdfgiMeshExclusionReason::WaterSurfaceFilm:
      return "WaterSurfaceFilm";
    case SdfgiMeshExclusionReason::PaperSheet:
      return "PaperSheet";
    case SdfgiMeshExclusionReason::Vegetation:
      return "Vegetation";
    default:
      return "Unknown";
  }
}

const char* sdfgiSliceAxisName(SdfgiSliceAxis axis) {
  switch (axis) {
    case SdfgiSliceAxis::x:
      return "X (YZ plane)";
    case SdfgiSliceAxis::y:
      return "Y (XZ plane)";
    case SdfgiSliceAxis::z:
    default:
      return "Z (XY plane)";
  }
}

const char* sdfgiSliceModeName(SdfgiSliceVisualMode mode) {
  switch (mode) {
    case SdfgiSliceVisualMode::sdf:
      return "sdf";
    case SdfgiSliceVisualMode::split:
      return "split";
    case SdfgiSliceVisualMode::albedo:
      return "albedo";
    case SdfgiSliceVisualMode::radiance:
      return "radiance";
    default:
      return "sdf";
  }
}

}  // namespace Blunder
