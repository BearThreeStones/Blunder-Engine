#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "EASTL/string.h"
#include "EASTL/utility.h"
#include "EASTL/vector.h"

namespace Blunder {

struct MeshImportSettings {
  bool materials{true};
  bool animations{true};
  float scale{1.0f};
  /// glTF `meshes[mesh_index].primitives[primitive_index]`. Default 0/0 is
  /// the historical "first triangle primitive in the file" bind.
  uint32_t mesh_index{0};
  uint32_t primitive_index{0};
  /// When true, scene instantiation expands the full multi-mesh glTF node
  /// hierarchy (all meshes, skins, materials) under the entity instead of
  /// binding only a single mesh primitive.
  bool expand_hierarchy{false};
};

struct TextureImportSettings {
  bool srgb{true};
  bool generate_mips{false};
};

struct OptionalOverrideFloat {
  bool present{false};
  float value{0.0f};

  bool operator==(const OptionalOverrideFloat& other) const {
    return present == other.present && (!present || value == other.value);
  }
};

struct OptionalOverrideBool {
  bool present{false};
  bool value{false};

  bool operator==(const OptionalOverrideBool& other) const {
    return present == other.present && (!present || value == other.value);
  }
};

struct OptionalOverrideVec3 {
  bool present{false};
  glm::vec3 value{0.0f};

  bool operator==(const OptionalOverrideVec3& other) const {
    return present == other.present && (!present || value == other.value);
  }
};

struct OptionalOverrideVec4 {
  bool present{false};
  glm::vec4 value{1.0f};

  bool operator==(const OptionalOverrideVec4& other) const {
    return present == other.present && (!present || value == other.value);
  }
};

/// present + empty guid = suppress Import texture. Absent = keep Import.
struct OptionalOverrideSlot {
  bool present{false};
  eastl::string guid;

  bool operator==(const OptionalOverrideSlot& other) const {
    return present == other.present && (!present || guid == other.guid);
  }
};

struct MeshMaterialOverride {
  OptionalOverrideBool unlit;
  OptionalOverrideBool double_sided;
  OptionalOverrideBool camera_fade;
  OptionalOverrideBool paper_card;
  OptionalOverrideVec4 base_color;
  OptionalOverrideFloat metallic;
  OptionalOverrideFloat roughness;
  OptionalOverrideVec3 ambient;
  OptionalOverrideVec3 diffuse;
  OptionalOverrideVec3 specular;
  OptionalOverrideFloat shininess;
  OptionalOverrideSlot base_color_texture;
  OptionalOverrideSlot metallic_roughness_texture;
  OptionalOverrideSlot normal_texture;
  OptionalOverrideSlot occlusion_texture;

  bool empty() const {
    return !unlit.present && !double_sided.present && !camera_fade.present &&
           !paper_card.present && !base_color.present &&
           !metallic.present && !roughness.present && !ambient.present &&
           !diffuse.present && !specular.present && !shininess.present &&
           !base_color_texture.present &&
           !metallic_roughness_texture.present && !normal_texture.present &&
           !occlusion_texture.present;
  }

  bool operator==(const MeshMaterialOverride& other) const {
    return unlit == other.unlit && double_sided == other.double_sided &&
           camera_fade == other.camera_fade &&
           paper_card == other.paper_card &&
           base_color == other.base_color && metallic == other.metallic &&
           roughness == other.roughness && ambient == other.ambient &&
           diffuse == other.diffuse && specular == other.specular &&
           shininess == other.shininess &&
           base_color_texture == other.base_color_texture &&
           metallic_roughness_texture == other.metallic_roughness_texture &&
           normal_texture == other.normal_texture &&
           occlusion_texture == other.occlusion_texture;
  }
};

struct MeshAssetDescriptor;

/// `texture_guids` = Import-discovered ∪ non-empty override slot GUIDs.
BLUNDER_CORE_API void rebuildMeshTextureGuids(MeshAssetDescriptor& descriptor);

struct MeshAssetDescriptor {
  eastl::string guid;
  eastl::string source;
  eastl::string archived_source;
  /// Graph edges: Import-discovered ∪ non-empty override slots.
  eastl::vector<eastl::string> texture_guids;
  /// Import-discovered Texture GUIDs before override union. Empty on legacy
  /// descriptors: treat `texture_guids` as Import-only until first override write.
  eastl::vector<eastl::string> import_texture_guids;
  /// Deprecated packaging list (ADR 0028). Ignored on Import; cleared by migration.
  eastl::vector<eastl::string> companion_animation_sources;
  MeshImportSettings import{};
  MeshMaterialOverride material_override{};
  /// Unknown root YAML keys preserved on round-trip (Dump of each value).
  eastl::vector<eastl::pair<eastl::string, eastl::string>> unknown_root_fields;
};

struct TextureAssetDescriptor {
  eastl::string guid;
  eastl::string source;
  eastl::string archived_source;
  TextureImportSettings import{};
};

/// Sidecar next to `{guid}.meshbin`. Cooked bins store geometry only; this
/// keeps glTF albedo paths so load does not reopen the source for materials.
struct MeshCookedMaterialSidecar {
  glm::vec4 base_color_factor{1.0f};
  glm::vec3 ambient{0.15f};
  glm::vec3 diffuse{1.0f};
  glm::vec3 specular{0.4f};
  float shininess{32.0f};
  float metallic_factor{1.0f};
  float roughness_factor{1.0f};
  /// cgltf_alpha_mode: 0 opaque, 1 mask, 2 blend.
  uint32_t alpha_mode{0};
  float alpha_cutoff{0.5f};
  bool double_sided{false};
  bool unlit{false};
  bool camera_fade{false};
  bool paper_card{false};
  bool water_film{false};
  bool promote_water_to_opaque{false};
  eastl::string base_color_texture;
  eastl::string metallic_roughness_texture;
  eastl::string normal_texture;
  eastl::string occlusion_texture;
};

enum class AnimationInterpolation {
  Constant,
  Linear,
};

enum class AnimationChannel {
  Translation,
  Rotation,
  Scale,
};

enum class AnimationClipCoordinateSpace : uint8_t {
  GltfYUp = 0,
  EngineZUp = 1,
};

struct AnimationKeyframe {
  float time{0.0f};
  /// Translation/scale: 3 floats; rotation: 4 floats (quaternion xyzw).
  eastl::vector<float> value;

  bool operator==(const AnimationKeyframe& o) const {
    return time == o.time && value == o.value;
  }
  bool operator!=(const AnimationKeyframe& o) const { return !(*this == o); }
};

struct AnimationTrack {
  eastl::string bone;
  AnimationChannel channel{AnimationChannel::Translation};
  AnimationInterpolation interpolation{AnimationInterpolation::Constant};
  eastl::vector<AnimationKeyframe> keys;

  bool operator==(const AnimationTrack& o) const {
    return bone == o.bone && channel == o.channel &&
           interpolation == o.interpolation && keys == o.keys;
  }
  bool operator!=(const AnimationTrack& o) const { return !(*this == o); }
};

/// Timed logical event for method-track dispatch (Phase 5).
struct AnimationMethodKey {
  eastl::string name;
  float time{0.0f};
  eastl::vector<float> args;

  bool operator==(const AnimationMethodKey& o) const {
    return name == o.name && time == o.time && args == o.args;
  }
  bool operator!=(const AnimationMethodKey& o) const { return !(*this == o); }
};

struct AnimationClipData {
  static constexpr int kVersion = 1;
  eastl::string name;
  float duration{0.0f};
  AnimationClipCoordinateSpace coordinate_space{
      AnimationClipCoordinateSpace::GltfYUp};
  eastl::vector<AnimationTrack> tracks;
  eastl::vector<AnimationMethodKey> method_keys;

  bool operator==(const AnimationClipData& o) const {
    return name == o.name && duration == o.duration &&
           coordinate_space == o.coordinate_space && tracks == o.tracks &&
           method_keys == o.method_keys;
  }
  bool operator!=(const AnimationClipData& o) const { return !(*this == o); }
};

struct AnimationClipAssetDescriptor {
  eastl::string guid;
  eastl::string source;
  eastl::string archived_source;
  bool read_only{false};
  eastl::string origin;
};

/// Reusable AnimationTree topology body (Intermediate / Asset).
/// Version 2 also carries optional Blend2, TimeSeek, and bone-filter keys.
/// Files that omit them stay valid.
struct AnimationTreeTopologyData {
  static constexpr int kVersion = 2;

  struct BlendSpace1DPointDef {
    eastl::string clip_name;
    float scalar{0.0f};
    bool operator==(const BlendSpace1DPointDef& o) const {
      return clip_name == o.clip_name && scalar == o.scalar;
    }
  };
  struct BlendSpace1DDef {
    eastl::string node_name;
    float scalar{0.0f};
    float min_scalar{0.0f};
    float max_scalar{1.0f};
    eastl::vector<BlendSpace1DPointDef> points;
    bool operator==(const BlendSpace1DDef& o) const {
      return node_name == o.node_name && scalar == o.scalar &&
             min_scalar == o.min_scalar && max_scalar == o.max_scalar &&
             points == o.points;
    }
  };
  struct BlendSpace2DPointDef {
    eastl::string clip_name;
    float x{0.0f};
    float y{0.0f};
    bool operator==(const BlendSpace2DPointDef& o) const {
      return clip_name == o.clip_name && x == o.x && y == o.y;
    }
  };
  struct BlendSpace2DDef {
    eastl::string node_name;
    float x{0.0f};
    float y{0.0f};
    float min_x{-1.0f};
    float max_x{1.0f};
    float min_y{-1.0f};
    float max_y{1.0f};
    eastl::vector<BlendSpace2DPointDef> points;
    bool operator==(const BlendSpace2DDef& o) const {
      return node_name == o.node_name && x == o.x && y == o.y &&
             min_x == o.min_x && max_x == o.max_x &&
             min_y == o.min_y && max_y == o.max_y && points == o.points;
    }
  };
  struct Blend2Def {
    eastl::string node_name;
    eastl::string clip_a;
    eastl::string clip_b;
    float amount{0.0f};
    bool bone_filter_enabled{false};
    eastl::vector<eastl::string> bone_filter;
    bool operator==(const Blend2Def& o) const {
      return node_name == o.node_name && clip_a == o.clip_a &&
             clip_b == o.clip_b && amount == o.amount &&
             bone_filter_enabled == o.bone_filter_enabled &&
             bone_filter == o.bone_filter;
    }
  };
  struct StateDef {
    eastl::string name;
    /// "clip" | "blendSpace1D" | "blendSpace2D" | "blend2"
    eastl::string kind{"clip"};
    eastl::string clip_name;
    eastl::string blend_space_node;
    bool operator==(const StateDef& o) const {
      return name == o.name && kind == o.kind && clip_name == o.clip_name &&
             blend_space_node == o.blend_space_node;
    }
  };
  struct TreeParamDef {
    eastl::string name;
    /// "bool" | "float" | "int" | "trigger"
    eastl::string kind{"float"};
    bool bool_default{false};
    float float_default{0.0f};
    int int_default{0};
    bool operator==(const TreeParamDef& o) const {
      return name == o.name && kind == o.kind &&
             bool_default == o.bool_default &&
             float_default == o.float_default &&
             int_default == o.int_default;
    }
  };
  struct TransitionConditionDef {
    /// "treeParam" | "blendSpace1DScalar" | "blendSpace2DX" | "blendSpace2DY" | "add2Weight"
    eastl::string source{"treeParam"};
    eastl::string param_name;
    bool is_bool_predicate{false};
    bool is_int_predicate{false};
    /// "eq" | "ne" | "lt" | "le" | "gt" | "ge"
    eastl::string op{"eq"};
    float float_operand{0.0f};
    bool bool_operand{true};
    int int_operand{0};
    bool operator==(const TransitionConditionDef& o) const {
      return source == o.source && param_name == o.param_name &&
             is_bool_predicate == o.is_bool_predicate &&
             is_int_predicate == o.is_int_predicate && op == o.op &&
             float_operand == o.float_operand &&
             bool_operand == o.bool_operand &&
             int_operand == o.int_operand;
    }
  };
  struct TransitionDef {
    eastl::string from_state;
    eastl::string to_state;
    /// Legacy flat single-condition fields (kept for 100% C++ & YAML backward compatibility).
    eastl::string source{"treeParam"};
    eastl::string param_name;
    bool is_bool_predicate{false};
    eastl::string op{"eq"};
    float float_operand{0.0f};
    bool bool_operand{true};
    int priority{0};
    /// Slice 1: Per-edge crossfade duration in seconds (<= 0 = instant hard cut).
    float fade_duration{0.0f};
    /// Slice 1: When true, transition can only fire at current state clip end (ANDed with conditions).
    bool at_end{false};
    /// Slice 1: Multi-condition AND list. When non-empty, authoritative over legacy flat fields.
    eastl::vector<TransitionConditionDef> conditions;
    bool operator==(const TransitionDef& o) const {
      return from_state == o.from_state && to_state == o.to_state &&
             source == o.source && param_name == o.param_name &&
             is_bool_predicate == o.is_bool_predicate && op == o.op &&
             float_operand == o.float_operand &&
             bool_operand == o.bool_operand && priority == o.priority &&
             fade_duration == o.fade_duration && at_end == o.at_end &&
             conditions == o.conditions;
    }
  };
  struct CanvasLayoutNodeDef {
    eastl::string node_id;
    float x{0.0f};
    float y{0.0f};
    bool operator==(const CanvasLayoutNodeDef& o) const {
      return node_id == o.node_id && x == o.x && y == o.y;
    }
  };

  eastl::string base_blend_space_node;
  eastl::string base_blend_space_2d_node;
  eastl::string base_blend2_node;
  eastl::string start_state;
  eastl::string add2_clip;
  bool add2_bone_filter_enabled{false};
  eastl::vector<eastl::string> add2_bone_filter;
  /// When true, TimeSeek also dispatches method keys crossed by the seek.
  bool time_seek_explicit_elapse{false};
  eastl::string oneshot_clip;
  eastl::vector<BlendSpace1DDef> blend_spaces_1d;
  eastl::vector<BlendSpace2DDef> blend_spaces_2d;
  eastl::vector<Blend2Def> blend2_nodes;
  eastl::vector<StateDef> states;
  eastl::vector<TreeParamDef> tree_params;
  eastl::vector<TransitionDef> transitions;
  eastl::vector<CanvasLayoutNodeDef> canvas_layout;

  bool operator==(const AnimationTreeTopologyData& o) const {
    return base_blend_space_node == o.base_blend_space_node &&
           base_blend_space_2d_node == o.base_blend_space_2d_node &&
           base_blend2_node == o.base_blend2_node &&
           start_state == o.start_state && add2_clip == o.add2_clip &&
           add2_bone_filter_enabled == o.add2_bone_filter_enabled &&
           add2_bone_filter == o.add2_bone_filter &&
           time_seek_explicit_elapse == o.time_seek_explicit_elapse &&
           oneshot_clip == o.oneshot_clip &&
           blend_spaces_1d == o.blend_spaces_1d &&
           blend_spaces_2d == o.blend_spaces_2d &&
           blend2_nodes == o.blend2_nodes && states == o.states &&
           tree_params == o.tree_params && transitions == o.transitions &&
           canvas_layout == o.canvas_layout;
  }
  bool operator!=(const AnimationTreeTopologyData& o) const {
    return !(*this == o);
  }
};

struct AnimationTreeAssetDescriptor {
  eastl::string guid;
  eastl::string source;
  eastl::string archived_source;
};

/// Small scene-instance allowlist over Asset base (Phase 5 D).
struct AnimationTreeInstanceOverrides {
  struct ScalarOverride {
    eastl::string node_name;
    float value{0.0f};
  };
  struct Param2DOverride {
    eastl::string node_name;
    float x{0.0f};
    float y{0.0f};
  };
  struct Blend2AmountOverride {
    eastl::string node_name;
    float amount{0.0f};
  };

  bool has_active{false};
  bool active{false};
  bool has_add2_weight{false};
  float add2_weight{0.0f};
  eastl::string current_state;
  eastl::vector<ScalarOverride> blend_space_scalars;
  eastl::vector<Param2DOverride> blend_space_2d_params;
  eastl::vector<Blend2AmountOverride> blend2_amounts;
};

}  // namespace Blunder
