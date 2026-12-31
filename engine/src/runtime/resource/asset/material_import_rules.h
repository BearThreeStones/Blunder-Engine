#pragma once

#include "runtime/core/base/core_export.h"

#include <cgltf.h>
#include <glm/vec3.hpp>

#include <filesystem>

#include "EASTL/string.h"
#include "EASTL/vector.h"

namespace Blunder {

/// Single data-driven rule for post-import material normalization and fallback
/// texture binding. Loaded from `<project_root>/material_import_rules.yaml`.
struct MaterialImportRule {
  eastl::string match_material_exact;
  eastl::string match_material_prefix;
  eastl::string match_albedo_contains;
  eastl::string match_mr_contains;
  eastl::string albedo_texture;
  bool has_fallback_albedo_rgb{false};
  glm::vec3 fallback_albedo_rgb{1.0f};
  bool has_texture_albedo_rgb{false};
  glm::vec3 texture_albedo_rgb{1.0f};
  bool has_double_sided{false};
  bool double_sided{false};
  bool has_alpha_mode{false};
  cgltf_alpha_mode alpha_mode{cgltf_alpha_mode_opaque};
  bool has_alpha_cutoff{false};
  float alpha_cutoff{0.5f};
  bool paper_card{false};
  bool water_film{false};
  bool promote_water_to_opaque{false};
  bool roughness_only_exempt{false};
};

/// Merged result of evaluating all matching `MaterialImportRule` entries for a
/// material.
struct MaterialImportRuleEval {
  eastl::string fallback_albedo_texture;
  bool has_fallback_albedo_rgb{false};
  glm::vec3 fallback_albedo_rgb{1.0f};
  bool has_texture_albedo_rgb{false};
  glm::vec3 texture_albedo_rgb{1.0f};
  bool has_double_sided{false};
  bool double_sided{false};
  bool has_alpha_mode{false};
  cgltf_alpha_mode alpha_mode{cgltf_alpha_mode_opaque};
  bool has_alpha_cutoff{false};
  float alpha_cutoff{0.5f};
  bool paper_card{false};
  bool water_film{false};
  bool promote_water_to_opaque{false};
  bool roughness_only_exempt{false};
};

/// Project-supplied asset import rules replacing hardcoded per-game material
/// filename checks inside the engine. Empty by default.
class BLUNDER_CORE_API ProjectMaterialImportRules {
 public:
  bool empty() const {
    return rehydrate_empty_albedo_mesh_tokens.empty() && material_rules.empty();
  }
  void clear() {
    rehydrate_empty_albedo_mesh_tokens.clear();
    material_rules.clear();
  }

  bool loadFromFile(const std::filesystem::path& path);
  bool loadFromYamlText(const eastl::string& yaml_text);

  bool shouldRehydrateEmptyAlbedo(const char* mesh_path) const;

  MaterialImportRuleEval evaluate(const char* material_name,
                                  const char* albedo_uri,
                                  const char* mr_uri) const;

  eastl::vector<eastl::string> rehydrate_empty_albedo_mesh_tokens;
  eastl::vector<MaterialImportRule> material_rules;
};

}  // namespace Blunder
