#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/line3d_component.h"

namespace Blunder {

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
  Vec3 color{0.95f, 0.95f, 0.9f};
};

}  // namespace Blunder
