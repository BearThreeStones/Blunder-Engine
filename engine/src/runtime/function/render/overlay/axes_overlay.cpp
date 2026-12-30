#include "runtime/function/render/overlay/axes_overlay.h"

#include <algorithm>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "runtime/function/render/overlay/overlay_resources.h"
#include "runtime/function/render/overlay/overlay_state.h"

namespace Blunder {

void buildWorldAxesCommands(const OverlayState& state,
                            GizmoLineCommandStream& out) {
  out.clear();
  const float base_dist =
      state.is_perspective ? state.camera_distance : state.ortho_size;
  const float length = std::clamp(base_dist * 0.6f, 2.0f, 500.0f);
  const glm::vec3 origin(0.0f);

  // Positive axes
  out.push(GizmoLineDrawStyle::line, origin, glm::vec3(length, 0.0f, 0.0f),
           origin, glm::vec4(0.90f, 0.25f, 0.28f, 0.95f), 1.5f);
  out.push(GizmoLineDrawStyle::line, origin, glm::vec3(0.0f, length, 0.0f),
           origin, glm::vec4(0.32f, 0.78f, 0.42f, 0.95f), 1.5f);
  out.push(GizmoLineDrawStyle::line, origin, glm::vec3(0.0f, 0.0f, length),
           origin, glm::vec4(0.28f, 0.58f, 0.95f, 0.95f), 1.5f);

  // Dimmer negative axes
  out.push(GizmoLineDrawStyle::line, origin, glm::vec3(-length, 0.0f, 0.0f),
           origin, glm::vec4(0.90f, 0.25f, 0.28f, 0.35f), 1.5f);
  out.push(GizmoLineDrawStyle::line, origin, glm::vec3(0.0f, -length, 0.0f),
           origin, glm::vec4(0.32f, 0.78f, 0.42f, 0.35f), 1.5f);
  out.push(GizmoLineDrawStyle::line, origin, glm::vec3(0.0f, 0.0f, -length),
           origin, glm::vec4(0.28f, 0.58f, 0.95f, 0.35f), 1.5f);
}

AxesOverlay::~AxesOverlay() { shutdown(); }

void AxesOverlay::initialize(const OverlayResources& res,
                             SlangCompiler* compiler) {
  m_batch.initialize(res, compiler, res.scene_render_pass, true);
}

void AxesOverlay::shutdown() { m_batch.shutdown(); }

void AxesOverlay::begin_sync(OverlayResources& /*res*/,
                             const OverlayState& /*state*/) {
  enabled_ = m_visible;
}

void AxesOverlay::draw(VkCommandBuffer cmd, const OverlayState& state) {
  if (!enabled_) {
    return;
  }
  buildWorldAxesCommands(state, m_batch.stream());
  m_batch.flush(cmd, state, 1.5f);
}

}  // namespace Blunder
