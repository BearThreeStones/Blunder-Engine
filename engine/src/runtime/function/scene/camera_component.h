#pragma once

namespace Blunder {

struct CameraComponent final {
  float vertical_fov_degrees{45.0f};
  float near_clip{0.1f};
  float far_clip{1000.0f};
  bool is_main{false};
  /// Godot CameraAttributesPractical near DOF. Disabled until a follow rig or
  /// authored camera turns it on.
  bool dof_enabled{false};
  float dof_near_distance{5.25f};
  float dof_transition{2.0f};
  float dof_amount{0.55f};
  bool dof_far_enabled{false};
  float dof_far_distance{13.0f};
  float dof_far_transition{2.0f};
};

}  // namespace Blunder
