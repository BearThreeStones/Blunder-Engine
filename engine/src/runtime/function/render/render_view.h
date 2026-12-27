#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>

#include "runtime/core/math/math_types.h"

namespace Blunder {

struct ResolvedPlayCamera;

enum class ProjectionMode : uint32_t {
  perspective = 0,
  orthographic = 1,
};

struct ViewportRect {
  int32_t origin_x{0};
  int32_t origin_y{0};
  float logical_width{1280.0f};
  float logical_height{720.0f};
  float render_width{1280.0f};
  float render_height{720.0f};
  Vec2 window_to_logical_scale{1.0f, 1.0f};
  bool has_window{false};
};

struct RenderView {
  Mat4 view{1.0f};
  Mat4 projection{1.0f};
  Vec3 position{0.0f, 0.0f, 0.0f};
  Vec3 forward{0.0f, 0.0f, -1.0f};
  Vec3 right{1.0f, 0.0f, 0.0f};
  Vec3 up{0.0f, 0.0f, 1.0f};
  Vec3 focal_point{0.0f, 0.0f, 0.0f};
  float distance{18.0f};
  float near_clip{0.1f};
  float far_clip{100000.0f};
  float vertical_fov{glm::radians(45.0f)};
  float ortho_size{10.0f};
  ProjectionMode projection_mode{ProjectionMode::perspective};
  float projection_transition_t{0.0f};
  ViewportRect viewport{};
  bool valid{false};
};

/// Converts an existing scene ResolvedPlayCamera into a RenderView without
/// inventing a second scene camera struct.
BLUNDER_CORE_API RenderView fromResolvedPlayCamera(const ResolvedPlayCamera& cam,
                                                   const ViewportRect& viewport = {});

}  // namespace Blunder
