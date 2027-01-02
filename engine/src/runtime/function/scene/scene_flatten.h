#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <filesystem>

namespace Blunder {

class AssetImportService;
class AssetRegistry;
class FileSystem;
class Scene;

struct SceneFlattenAssetIdAlias {
  eastl::string from_id;
  eastl::string to_id;
};

struct SceneFlattenGameplayGroupRule {
  eastl::string path_contains;
  eastl::vector<eastl::string> groups;
};

/// Data-driven per-project rules replacing hardcoded asset suite, collider,
/// alias, gameplay group, and multi-GEO checks inside `scene_flatten`.
struct BLUNDER_CORE_API SceneFlattenRules {
  eastl::vector<eastl::string> skip_suite_tokens;
  eastl::vector<eastl::string> set_path_tokens;
  eastl::vector<eastl::string> library_path_tokens;
  eastl::vector<eastl::string> area_only_collider_tokens;
  eastl::vector<eastl::string> multi_geo_library_tokens;
  eastl::vector<SceneFlattenAssetIdAlias> missing_asset_id_aliases;
  eastl::vector<SceneFlattenGameplayGroupRule> gameplay_group_rules;

  bool empty() const {
    return skip_suite_tokens.empty() && set_path_tokens.empty() &&
           library_path_tokens.empty() && area_only_collider_tokens.empty() &&
           multi_geo_library_tokens.empty() &&
           missing_asset_id_aliases.empty() && gameplay_group_rules.empty();
  }
  void clear() {
    skip_suite_tokens.clear();
    set_path_tokens.clear();
    library_path_tokens.clear();
    area_only_collider_tokens.clear();
    multi_geo_library_tokens.clear();
    missing_asset_id_aliases.clear();
    gameplay_group_rules.clear();
  }

  bool loadFromFile(const std::filesystem::path& path);
  bool loadFromYamlText(const eastl::string& yaml_text);
};

struct SceneFlattenOptions {
  std::filesystem::path layout_gltf;
  std::filesystem::path asset_index_json;
  std::filesystem::path godot_root;
  std::filesystem::path output_scene;
  /// Optional project rules YAML (loaded when `rules` is empty).
  std::filesystem::path rules_yaml;
  /// In-memory rules overriding `rules_yaml` when non-empty.
  SceneFlattenRules rules;
  /// When set, reachable library/set/prop glTFs Import as Mesh Assets.
  AssetImportService* import_service{nullptr};
  AssetRegistry* asset_registry{nullptr};
  FileSystem* file_system{nullptr};
  eastl::string mesh_assets_folder{"assets/Meshes/flattened"};
  eastl::string resources_subfolder{"flattened"};
};

struct SceneFlattenStats {
  bool success{false};
  eastl::string error_message;
  int grouping_entities{0};
  int layout_instances{0};
  int nested_instances{0};
  int skipped_missing_id{0};
  int aliased_missing_id{0};
  int skipped_missing_file{0};
  int skipped_suite{0};
  int set_geo_mesh_refs{0};
  int col_collider_entities{0};
  int col_box_entities{0};
  int col_sphere_entities{0};
  int col_capsule_entities{0};
  int col_cylinder_entities{0};
  int col_trimesh_entities{0};
  int col_static_entities{0};
  int col_area_entities{0};
  int topple_foliage_entities{0};
  int wiggle_bush_entities{0};
  int imported_mesh_assets{0};
  eastl::string scene_guid;
  eastl::vector<eastl::string> skipped_ids;
};

/// Offline bake of Godot `instance_asset_id` extras into one flat Scene Asset.
/// Runtime load must not consult `asset_index.json`.
BLUNDER_CORE_API SceneFlattenStats bakeSceneFlatten(const SceneFlattenOptions& options);

/// Same bake into an in-memory Scene (no file write). `stats.success` still set.
BLUNDER_CORE_API SceneFlattenStats bakeSceneFlattenScene(const SceneFlattenOptions& options,
                                                         Scene& out_scene);

}  // namespace Blunder
