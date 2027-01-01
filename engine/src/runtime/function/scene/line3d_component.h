#pragma once

#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

namespace Blunder {

/// Generic polyline. Not a tether, a path, or a follower. The game sets the
/// points. The engine draws the line when it is visible.
struct Line3DComponent final {
  bool visible{true};
  bool lit{false};
  float width{0.05f};
  Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
  eastl::vector<Vec3> points;
};

}  // namespace Blunder
