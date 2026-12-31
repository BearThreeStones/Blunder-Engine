#pragma once

#include <cstdint>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include "runtime/function/render/blinn_phong_editor_settings.h"
#include "runtime/function/render/render_view.h"
#include "runtime/function/render/shadow/mesh_shadow_casters.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/paper_look.h"

namespace Blunder {

class MeshShadowSystem;
class SceneInstance;

enum class ForwardGridPlane : uint32_t {
  xy = 0,
  xz = 1,
  yz = 2,
};

/// Per-frame camera and editor shading inputs for the forward pass.
struct ForwardFrameState {
  glm::mat4 view{1.0f};
  glm::mat4 projection{1.0f};
  glm::vec3 camera_position{0.0f};
  glm::vec3 camera_forward{0.0f, 0.0f, -1.0f};
  float camera_distance{6.0f};
  float near_clip{0.1f};
  float far_clip{1000.0f};
  float vertical_fov{0.785398f};
  bool dof_enabled{false};
  float dof_near_distance{5.25f};
  float dof_transition{2.0f};
  float dof_amount{0.55f};
  bool dof_far_enabled{false};
  float dof_far_distance{13.0f};
  float dof_far_transition{2.0f};
  float ortho_size{10.0f};
  ProjectionMode projection_mode{ProjectionMode::perspective};
  float projection_transition_t{0.0f};
  ForwardGridPlane grid_plane{ForwardGridPlane::xy};
  BlinnPhongEditorSettings shading;
  glm::mat4 light_view{1.0f};
  glm::mat4 light_projection{1.0f};
  glm::mat4 light_view_projection{1.0f};
  float shadow_bias{0.002f};
  bool shadows_enabled{true};
  uint32_t viewport_width{1};
  uint32_t viewport_height{1};
  const SceneInstance* lighting_scene{nullptr};
  bool live_scene_lighting{false};
  EntityId shadow_caster_id{k_invalid_entity_id};
  LocalShadowCasters local_shadows{};
  MeshShadowSystem* mesh_shadows{nullptr};
  /// Editor camera-only records: scene identity, lights, and mesh list are
  /// unchanged, so skip CPU gather / caster rebuild / descriptor rewrites.
  bool scene_static{false};
  bool environment_enabled{false};
  bool defer_display_to_fog{false};
  PaperLookGlobals paper_look{};
  EnvironmentComponent world_environment{};
};

}  // namespace Blunder
