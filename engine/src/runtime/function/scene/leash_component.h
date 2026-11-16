#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"

#include <algorithm>
#include <cstdint>

namespace Blunder {

enum class LeashSide : uint8_t {
  Left = 0,
  Right = 1,
  Unclear = 2,
};

struct LeashRelation final {
  EntityId pivot{k_invalid_entity_id};
  LeashSide side{LeashSide::Left};
  bool inside{false};
};

/// Gameplay rope between dog and handler. CameraFollow.leash_length is zoom
/// only — this Unique is the Line3D between characters (Godot leash.gd).
struct LeashComponent final {
  bool enabled{true};
  /// Godot player.tscn maxmimum_leash_length.
  float max_length{6.0f};
  /// Godot leash_locking_threshold. dragging_distance = max - this.
  float locking_threshold{0.5f};
  float ribbon_width{0.03f};
  float fixed_height{0.5f};
  /// Horizontal length where sag is gone. 0 until a script sets it.
  float sag_gone{0.0f};
  /// Script-owned ends. The solver uses these instead of the group positions.
  bool ends_set{false};
  Vec3 end_a{0.0f};
  Vec3 end_b{0.0f};

  eastl::string dog_group{"Chocomel"};
  eastl::string handler_group{"Pinda"};
  eastl::string pivot_group{"LeashPivots"};

  EntityId dog_entity{k_invalid_entity_id};
  EntityId handler_entity{k_invalid_entity_id};

  float path_length{0.0f};
  float pull_factor{0.0f};
  float stamina{10.0f};
  bool leash_limit_reached{false};
  bool leash_limit_just_reached{false};
  /// Set when the leash yanks the kid down. Drag uses this, not stamina.
  bool fallen{false};
  bool dragging{false};

  eastl::vector<Vec3> points;
  /// Size is points.size()-1 when the polyline is live. Index 0 is the
  /// handler end (invalid). Interior entries are snapped LeashPivot ids.
  eastl::vector<EntityId> snapped;
  eastl::vector<eastl::vector<LeashRelation>> relations;
  eastl::vector<Vec3> visual_points;

  Vec3 prev_handler{0.0f};
  Vec3 prev_dog{0.0f};
  bool prev_initialized{false};
};

inline void sanitizeLeashComponent(LeashComponent& leash) {
  leash.max_length = std::max(leash.max_length, 0.5f);
  leash.locking_threshold =
      std::clamp(leash.locking_threshold, 0.05f, leash.max_length - 0.05f);
  leash.ribbon_width = std::max(leash.ribbon_width, 1e-3f);
  leash.fixed_height = std::max(leash.fixed_height, 0.0f);
  leash.sag_gone = std::max(leash.sag_gone, 0.0f);
  leash.stamina = std::clamp(leash.stamina, 0.0f, 10.0f);
  leash.path_length = std::max(leash.path_length, 0.0f);
  leash.pull_factor = std::clamp(leash.pull_factor, 0.0f, 1.0f);
}

inline float leashDraggingDistance(const LeashComponent& leash) {
  return std::max(leash.max_length - leash.locking_threshold, 0.05f);
}

}  // namespace Blunder
