#pragma once

#include <algorithm>

#include "EASTL/string.h"
#include "runtime/core/math/math_types.h"

namespace Blunder {

/// Scene-authored generic tether configuration.
struct TetherComponent final {
  bool enabled{true};
  eastl::string primary_group;
  eastl::string handler_group;
  eastl::string pivot_group;
  eastl::string secured_anchor_entity;
  float max_length{6.0f};
  float locking_threshold{4.5f};
  float ribbon_width{0.03f};
  Vec3 color{1.0f, 0.341333f, 0.24f};
  float fixed_height{0.35f};
  bool start_secured{false};
  bool lit{true};
};

inline void sanitizeTetherComponent(TetherComponent& tether) {
  tether.max_length = std::max(tether.max_length, 0.1f);
  tether.locking_threshold =
      std::clamp(tether.locking_threshold, 0.0f, tether.max_length);
  tether.ribbon_width = std::max(tether.ribbon_width, 0.001f);
  tether.fixed_height = std::max(tether.fixed_height, 0.0f);
  tether.color.x = std::clamp(tether.color.x, 0.0f, 1.0f);
  tether.color.y = std::clamp(tether.color.y, 0.0f, 1.0f);
  tether.color.z = std::clamp(tether.color.z, 0.0f, 1.0f);
}

inline bool tetherComponentsEqual(const TetherComponent& a,
                                  const TetherComponent& b) {
  return a.enabled == b.enabled && a.primary_group == b.primary_group &&
         a.handler_group == b.handler_group && a.pivot_group == b.pivot_group &&
         a.secured_anchor_entity == b.secured_anchor_entity &&
         a.max_length == b.max_length &&
         a.locking_threshold == b.locking_threshold &&
         a.ribbon_width == b.ribbon_width && a.color == b.color &&
         a.fixed_height == b.fixed_height && a.start_secured == b.start_secured &&
         a.lit == b.lit;
}

}  // namespace Blunder
