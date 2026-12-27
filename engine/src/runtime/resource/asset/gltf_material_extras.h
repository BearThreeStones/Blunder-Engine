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

/// Blender placeholder `DUMMY-path-*`. Godot remaps these via
/// `material_index.json` / glTF import `_subresources` onto paper ShaderMaterials
/// with dirt albedo PNGs. The exported glTF keeps the dummy 0.8 gray and no
/// texture, so Blunder must bind the Godot map (or a dirt factor) itself.
BLUNDER_CORE_API bool materialNameIsDummyPath(const char* name);

/// Godot `path_1_albedo` / `path_7_albedo` / `path_faint_albedo` / snowman strip.
BLUNDER_CORE_API bool textureUriIsPathPaperAlbedo(const char* uri);

/// `SL-fence-paths` / `SL-hub-paths` / `SL-clearing-path` mesh yaml or glTF.
BLUNDER_CORE_API bool meshSourceLooksLikeDummyPathSet(const char* path);

/// File name under `resources/se-world/assets/lib/textures/`. Null if unknown.
BLUNDER_CORE_API const char* dummyPathAlbedoFileName(const char* material_name);

/// Mean dirt of Godot `path_1_albedo` when the PNG is missing.
BLUNDER_CORE_API void dummyPathFallbackAlbedoRgb(float out[3]);

/// Blender placeholder `DUMMY-snow_patch_*`. Godot remaps these via
/// `SL-*-snow_patches.gltf.import` / `SL-clearing-snow.gltf.import` onto paper
/// ShaderMaterials with `snow_gen_albedo-01.png`. The exported glTF keeps dummy
/// 0.8 gray, no albedo URI, and COLOR_0 G as paper wear (R=B=0, A=1).
BLUNDER_CORE_API bool materialNameIsDummySnowPatch(const char* name);

/// Godot `snow_gen_albedo-01` snow paper.
BLUNDER_CORE_API bool textureUriIsSnowPatchAlbedo(const char* uri);

/// `SL-hub-snow_patches` / `SL-fence-snow_patches` / `SL-clearing-snow`
/// mesh yaml or glTF.
BLUNDER_CORE_API bool meshSourceLooksLikeDummySnowPatchSet(const char* path);

/// File name under `resources/se-world/assets/textures/`. Null if unknown.
BLUNDER_CORE_API const char* dummySnowPatchAlbedoFileName(const char* material_name);

/// Godot `snow_patch_01.tres` `albedo_color` when the PNG is missing.
BLUNDER_CORE_API void dummySnowPatchFallbackAlbedoRgb(float out[3]);

/// Godot `snow_edge_plateau.tres` on `GEO-stone_plateau_snow_*`.
BLUNDER_CORE_API bool materialNameIsSnowEdgePlateau(const char* name);

/// Godot `snow_wall_top.tres` / `snow_edge_stone_wall.tres` on
/// `GEO-stone_wall_snow_*`.
BLUNDER_CORE_API bool materialNameIsWallSnow(const char* name);

/// Godot `stone_plateau_albedo` paper on cliff snow overlays.
BLUNDER_CORE_API bool textureUriIsPlateauSnowAlbedo(const char* uri);

/// Godot `snow_edge_plateaus-albedo` paper on wall-snow mid-sections.
/// `snow_wall_top` reuses `snow_gen_albedo-01` (`textureUriIsSnowPatchAlbedo`).
BLUNDER_CORE_API bool textureUriIsWallSnowAlbedo(const char* uri);

/// Godot remaps `creek_bed` / `creek_edge` onto `creek-bed.png` /
/// `creek-snow_edge.png` paper. Water stays a film (`promoteWaterSurfaceFilmToOpaque`).
BLUNDER_CORE_API bool textureUriIsCreekPaperAlbedo(const char* uri);

/// Pond ice (`ice_surface_squiggles`) and creek water (`creek_water_surface`).
/// Not paper cards — extras still carry `paper_color` from the Blender export.
BLUNDER_CORE_API bool textureUriIsWaterSurfaceFilm(const char* uri);

/// `SL-world-creek` mesh yaml or glTF. Empty cooked sidecars must re-hydrate
/// so the Godot albedo URIs bind.
BLUNDER_CORE_API bool meshSourceLooksLikeWorldCreek(const char* path);

/// Extras metallic wins. Else a roughness-only map with spec-default metal 1
/// becomes dielectric so `metallic *= sampledMr.b` cannot chrome the card.
BLUNDER_CORE_API float resolveImportedMetallicFactor(float gltf_metallic_factor,
                                    const GltfMaterialExtras& extras,
                                    const char* metallic_roughness_uri);

BLUNDER_CORE_API float resolveImportedRoughnessFactor(float gltf_roughness_factor,
                                     const GltfMaterialExtras& extras);

}  // namespace Blunder
