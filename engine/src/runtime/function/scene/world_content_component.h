#pragma once

#include <cstdint>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

enum class BirdAnimState : uint8_t { none, idle, flying, waiting };

struct BirdComponent final {
  uint8_t type{1};
  bool custom_rotation{false};
  BirdAnimState state{BirdAnimState::none};
  float idle_blend{0.0f};
  float fly_blend{0.0f};
  float timer{0.0f};
  bool visible{true};
  Vec3 rest_position{0.0f};
  Quat rest_rotation{};
};

enum class CollectibleState : uint8_t { world, held, placed };

struct CollectibleComponent final {
  int item_id{0};
  CollectibleState state{CollectibleState::world};
  Vec3 rest_position{0.0f};
  Quat rest_rotation{};
};

struct Path3DComponent final {
  eastl::vector<Vec3> samples;
  float length{0.0f};
  bool closed{true};
};

struct PathFollowComponent final {
  EntityId path_id{k_invalid_entity_id};
  float progress{0.0f};
  float speed{-0.2f};
};

struct Label3DComponent final {
  eastl::string text;
  bool visible{false};
  float height{1.45f};
  float age{0.0f};
  float duration{2.5f};
};

struct CameraShotComponent final {
  bool ending{false};
  float fov_degrees{25.0f};
  float far_clip{25.0f};
};

struct SnowmanComponent final {
  bool has_hat{false};
  bool has_nose{false};
  bool has_cane{false};
  bool has_arm{false};
};

struct GateComponent final {
  bool opened{false};
  float open_t{0.0f};
  Quat rest_rotation{1.0f, 0.0f, 0.0f, 0.0f};
  bool rest_rotation_captured{false};
};

inline bool snowmanComplete(const SnowmanComponent& snowman) {
  return snowman.has_hat && snowman.has_nose && snowman.has_cane &&
         snowman.has_arm;
}

}  // namespace Blunder
