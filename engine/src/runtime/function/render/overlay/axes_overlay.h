#pragma once

#include <vulkan/vulkan.h>

#include "runtime/core/base/core_export.h"
#include "runtime/function/render/overlay/gizmo_line_batch.h"
#include "runtime/function/render/overlay/gizmo_line_command.h"
#include "runtime/function/render/overlay/overlay_base.h"

namespace Blunder {

class SlangCompiler;
struct OverlayResources;
struct OverlayState;

/// Pure command-stream builder for world origin XYZ axes (unit-testable without Vulkan).
BLUNDER_CORE_API void buildWorldAxesCommands(const OverlayState& state,
                                             GizmoLineCommandStream& out);

/// Overlay for drawing depth-tested world origin axis lines in the scene pass.
class AxesOverlay final : public Overlay {
 public:
  AxesOverlay() = default;
  ~AxesOverlay() override;

  void initialize(const OverlayResources& res, SlangCompiler* compiler);
  void shutdown();

  void setVisible(bool visible) { m_visible = visible; }
  bool visible() const { return m_visible; }

  void begin_sync(OverlayResources& res, const OverlayState& state) override;
  void draw(VkCommandBuffer cmd, const OverlayState& state) override;

 private:
  GizmoLineBatch m_batch;
  bool m_visible{false};
};

}  // namespace Blunder
