#pragma once

#include "runtime/core/base/core_export.h"

#include <cstddef>

namespace Blunder {

/// Godot / blender-studio extras on a glTF material.
struct GltfMaterialExtras {
  bool has_metallic{false};
  float metallic{1.0f};
  bool has_roughness{false};
  float roughness{1.0f};
  bool has_paper_color{false};
  float paper_color[3]{1.0f, 1.0f, 1.0f};
  bool has_albedo_color{false};
  float albedo_color[4]{1.0f, 1.0f, 1.0f, 1.0f};
};

/// Reads `material_info.metallic` / `material_info.roughness` /
/// `material_info.paper_color` / `material_info.albedo_color`, then top-level
/// `metallic` / `roughness` / `paper_color` / `albedo_color`. Does not match
/// `metallicFactor`.
BLUNDER_CORE_API bool parseGltfMaterialExtrasJson(const char* json, size_t length,
                                 GltfMaterialExtras& out);

/// `pine_leaves_roughness_01` is a roughness atlas, not packed ORM (B=metal).
/// Packed names (`metallic_roughness`, `orm`) stay ORM.
BLUNDER_CORE_API bool metallicRoughnessUriIsRoughnessOnly(const char* uri);

/// Godot paper grain (`paper_rough_256`) is exported in the glTF normal slot.
/// It is not a tangent-space normal map.
BLUNDER_CORE_API bool textureUriIsPaperGrain(const char* uri);

/// Extras metallic wins. Else a roughness-only map with spec-default metal 1
/// becomes dielectric so `metallic *= sampledMr.b` cannot chrome the card.
BLUNDER_CORE_API float resolveImportedMetallicFactor(float gltf_metallic_factor,
                                    const GltfMaterialExtras& extras,
                                    const char* metallic_roughness_uri);

BLUNDER_CORE_API float resolveImportedRoughnessFactor(float gltf_roughness_factor,
                                     const GltfMaterialExtras& extras);

}  // namespace Blunder
