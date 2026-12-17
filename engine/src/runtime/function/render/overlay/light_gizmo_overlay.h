#pragma once

#include <optional>

#include <vulkan/vulkan.h>

#include <glm/mat4x4.hpp>

#include "runtime/core/math/math_types.h"
#include "runtime/function/render/overlay/gizmo_line_batch.h"
#include "runtime/function/render/overlay/gizmo_line_command.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/render/overlay/overlay_base.h"
#include "runtime/function/render/overlay/overlay_gizmo_pick.h"

namespace Blunder {

class SlangCompiler;

struct OverlayResources;
struct OverlayState;
struct RenderView;

/// Type-shaped Light Gizmo wires for scene Light Components.
class LightGizmoOverlay final : public Overlay {
 public:
  LightGizmoOverlay() = default;
  ~LightGizmoOverlay();

  void initialize(const OverlayResources& res, SlangCompiler* compiler);
  void shutdown();

  void begin_sync(OverlayResources& res, const OverlayState& state) override;
  void draw_screen(VkCommandBuffer cmd, const OverlayState& state) override;

  std::optional<OverlayGizmoPickHit> hitTest(const Vec2& window_position,
                                             const RenderView& view) const;

 private:
  GizmoLineBatch m_batch;
  eastl::vector<GizmoLineCommand> m_collision_cache;
  glm::mat4 m_collision_view{1.0f};
  glm::mat4 m_collision_proj{1.0f};
  const SceneInstance* m_collision_scene{nullptr};
  uint64_t m_collision_fingerprint{0};
  bool m_collision_cache_valid{false};
};

}  // namespace Blunder
