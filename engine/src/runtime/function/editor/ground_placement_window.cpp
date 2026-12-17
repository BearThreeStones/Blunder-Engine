#include "runtime/function/editor/ground_placement.h"

#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/render_view.h"
#include "runtime/function/render/viewport_unproject.h"

namespace Blunder {

Vec3 groundPlacementFromWindow(float logical_x, float logical_y) {
  RenderSystem* render_system = g_runtime_global_context.m_render_system.get();
  if (render_system == nullptr) {
    return Vec3(0.0f);
  }

  const RenderView view = render_system->activeViewportRenderView();
  if (!view.valid ||
      !isLogicalPositionInViewport(Vec2(logical_x, logical_y), view.viewport)) {
    return Vec3(0.0f);
  }

  const Ray ray =
      makeRayFromLogicalPosition(Vec2(logical_x, logical_y), view);
  return groundPlacementFromRay(ray);
}

}  // namespace Blunder
