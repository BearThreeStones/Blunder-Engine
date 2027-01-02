#pragma once

#include "runtime/core/base/core_export.h"

namespace Blunder {

/// One frame of walk, tether, and camera inputs from the game script.
/// The engine applies this. It does not own game-specific tuning numbers.
struct WalkDrive final {
  bool active{false};
  float follower_cap{0.0f};
  float accel{0.0f};
  float turn_angle{0.0f};
  float turn_full{1.0f};
  float walk_match{1.0f};
  float run_factor{1.0f};
  float move_gate{0.2f};
  float tether_max{0.0f};
  float sag_gone{0.0f};
  float spring_power{0.0f};
  float leader_walk{0.0f};
  float pull_start{0.0f};
  float pull_full{0.0f};
  float leader_pull_cap{0.0f};
  float slide_cap{0.0f};
  float pull_back_past{0.0f};
  float yank_fall{0.0f};
  float catch_up_distance{0.0f};
  float catch_up_ramp{0.0f};
  float camera_close{0.0f};
  float camera_far{0.0f};
  float camera_zoom_near{0.0f};
  float camera_tether_max{0.0f};
  int pose{0};
  int ice{0};
  /// When use_stick is set, the engine integrates this stick instead of the
  /// live gameplay pad. Tests leave it clear and keep driving the pad.
  float stick_x{0.0f};
  float stick_y{0.0f};
  int use_stick{0};
  /// When use_stamina is set, game vitals supply stamina and fallen state so
  /// pull/drag uses the same stamina as game vitals.
  float stamina{10.0f};
  int fallen{0};
  int use_stamina{0};
};

BLUNDER_CORE_API WalkDrive currentWalkDrive();
BLUNDER_CORE_API void setWalkDrive(const WalkDrive& drive);
BLUNDER_CORE_API void clearWalkDrive();

}  // namespace Blunder
