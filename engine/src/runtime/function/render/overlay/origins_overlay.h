#pragma once

#include <cstdint>

#include <vulkan/vulkan.h>

#include "runtime/core/base/core_export.h"
#include "runtime/function/render/overlay/gizmo_line_batch.h"
#include "runtime/function/render/overlay/gizmo_line_command.h"
#include "runtime/function/render/overlay/overlay_base.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class SceneInstance;
class SlangCompiler;
struct OverlayResources;
struct OverlayState;

/// Pure command-stream builder for scene entity origin discs (unit-testable without Vulkan).
BLUNDER_CORE_API void buildSceneOriginCommands(const SceneInstance& scene,
                                               EntityId selected_entity,
                                               GizmoLineCommandStream& out,
                                               uint32_t max_origins = 4096u);

/// Overlay for drawing object origin points in ScreenOverlayPass (no depth test).
class OriginsOverlay final : public Overlay {
 public:
  OriginsOverlay() = default;
  ~OriginsOverlay() override;

  void initialize(const OverlayResources& res, SlangCompiler* compiler);
  void shutdown();

  void setVisible(bool visible) { m_visible = visible; }
  bool visible() const { return m_visible; }

  void begin_sync(OverlayResources& res, const OverlayState& state) override;
  void draw_screen(VkCommandBuffer cmd, const OverlayState& state) override;

 private:
  GizmoLineBatch m_batch;
  bool m_visible{false};
};

}  // namespace Blunder
