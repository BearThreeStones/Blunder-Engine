#pragma once

#include <cstdint>

#include <vulkan/vulkan.h>

#include "EASTL/vector.h"

#include "runtime/function/render/overlay/axes_overlay.h"
#include "runtime/function/render/overlay/camera_gizmo_overlay.h"
#include "runtime/function/render/overlay/debug_draw_overlay.h"
#include "runtime/function/render/overlay/debug_draw_pass.h"
#include "runtime/function/render/overlay/light_gizmo_overlay.h"
#include "runtime/function/render/overlay/grid_overlay.h"
#include "runtime/function/render/gizmo/transform_gizmo_overlay.h"
#include "runtime/function/render/overlay/navigate_gizmo_overlay.h"
#include "runtime/function/render/overlay/origins_overlay.h"
#include "runtime/function/render/overlay/outline_overlay.h"
#include "runtime/function/render/overlay/outline_targets.h"
#include "runtime/function/render/overlay/pick_overlay.h"
#include "runtime/function/render/pick/hybrid_gpu_pick_system.h"
#include "runtime/function/render/pick/pick_instance_buffer.h"
#include "runtime/function/render/overlay/pick_targets.h"
#include "runtime/function/render/overlay/overlay_anti_aliasing.h"
#include "runtime/function/render/overlay/overlay_line_pass.h"
#include "runtime/function/render/overlay/overlay_line_targets.h"
#include "runtime/function/render/overlay/overlay_resources.h"
#include "runtime/function/render/overlay/overlay_state.h"
#include "runtime/function/render/overlay/screen_overlay_pass.h"
#include "runtime/function/render/overlay/wireframe_overlay.h"

#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class OffscreenRenderTarget;
class RenderSystem;
class SceneInstance;
class SlangCompiler;
class ViewportPickSystem;
class VulkanAllocator;
class VulkanContext;
struct RenderView;

namespace rhi {
class IOffscreenRenderTarget;
}  // namespace rhi

struct ForwardFrameState;

/// Orchestrates overlay rendering in ordered phases:
///   1. draw_scene_overlays — inside forward pass after opaque, before blend
///   2. draw_overlay_lines — MRT line capture (OverlayLinePass)
///   3. draw_overlay_aa — composite AA lines onto main color
///   4. draw_screen_overlays — after SSAO (ScreenOverlayPass: gizmos / HUD)
class OverlaySystem final {
 public:
  OverlaySystem() = default;
  ~OverlaySystem();

  void initialize(VulkanContext* ctx, VulkanAllocator* alloc,
                  rhi::IOffscreenRenderTarget* offscreen,
                  SlangCompiler* compiler);
  void shutdown();
  void resize(uint32_t width, uint32_t height);

  void begin_sync(const ForwardFrameState& frame_state,
                  uint32_t current_frame);
  void setWorldDisplayGrade(bool look_enabled, int tonemap_mode,
                            float lut_strength, uint64_t lut_view,
                            uint64_t lut_sampler);

  bool hasActiveLineOverlays() const;
  bool hasActiveOutline() const;
  bool hasActiveDebugDraw() const;

  void draw_scene_overlays(VkCommandBuffer cmd);
  void draw_outline(VkCommandBuffer cmd);
  void draw_overlay_lines(VkCommandBuffer cmd);
  void draw_overlay_aa_with_snapshot(VkCommandBuffer cmd,
                                     VkImageView snapshot_view,
                                     uint64_t snapshot_id = 0);
  VkImage overlayLinesColorImage() const {
    return m_line_targets.overlayColorImage();
  }
  VkImageView overlayLinesColorView() const {
    return m_line_targets.overlayColorView();
  }
  VkImageLayout overlayLinesColorLayout() const {
    return m_line_targets.overlayColorLayout();
  }
  void setOverlayLinesColorLayout(VkImageLayout layout) {
    m_line_targets.setOverlayColorLayout(layout);
  }
  void draw_debug_draw(VkCommandBuffer cmd);
  void draw_screen_overlays(VkCommandBuffer cmd);

  EntityId pickAtWindowPosition(float window_x, float window_y,
                                const RenderView& view, SceneInstance& scene,
                                RenderSystem& render_system);

  eastl::vector<EntityId> pickAllAtWindowPosition(float window_x, float window_y,
                                                  const RenderView& view,
                                                  SceneInstance& scene,
                                                  RenderSystem& render_system);

  HybridGpuPickSystem& hybridPick() { return m_hybrid_pick; }
  const HybridGpuPickSystem& hybridPick() const { return m_hybrid_pick; }

  void markPickInstancesDirty() { m_pick_instances_dirty = true; }
  void rebuildPickInstancesIfNeeded(SceneInstance& scene, RenderSystem& render_system);
  const PickInstanceBuffer& pickInstances() const { return m_pick_instances; }
  PickInstanceBuffer& pickInstancesMutable() { return m_pick_instances; }

  void pollHybridPick(SceneInstance& scene, RenderSystem& render_system,
                      ViewportPickSystem& viewport_pick);

  GridOverlay& grid() { return m_grid; }
  AxesOverlay& axes() { return m_axes; }
  WireframeOverlay& wireframe() { return m_wireframe; }
  OutlineOverlay& outline() { return m_outline; }
  OriginsOverlay& origins() { return m_origins; }
  NavigateGizmoOverlay& navigate_gizmo() { return m_navigate_gizmo; }
  TransformGizmoOverlay& transform_gizmo() { return m_transform_gizmo; }
  CameraGizmoOverlay& camera_gizmo() { return m_camera_gizmo; }
  LightGizmoOverlay& light_gizmo() { return m_light_gizmo; }

  /// Session-persisted Unity-style Scene Gizmos toggle. Navigate HUD is separate.
  bool sceneGizmosVisible() const { return m_scene_gizmos_visible; }
  void setSceneGizmosVisible(bool visible);

  /// Collision wireframes (static colliders + CCT). Default off (dog-ground-walk Q7).
  bool collisionGizmosVisible() const { return m_collision_gizmos_visible; }
  void setCollisionGizmosVisible(bool visible);

  bool axesOverlayVisible() const { return m_axes.visible(); }
  void setAxesOverlayVisible(bool visible) { m_axes.setVisible(visible); }
  bool originsOverlayVisible() const { return m_origins.visible(); }
  void setOriginsOverlayVisible(bool visible) { m_origins.setVisible(visible); }
  bool wireframeOverlayVisible() const { return m_wireframe.visible(); }
  void setWireframeOverlayVisible(bool visible) {
    m_wireframe.setVisible(visible);
  }

  bool debugDrawInGameEnabled() const;
  void setDebugDrawInGameEnabled(bool enabled);

  bool tryHandleCameraOrLightGizmoClick(const Vec2& window_position,
                                        const RenderView& view);
  OverlayAntiAliasing& anti_aliasing() { return m_anti_aliasing; }

 private:
  bool authorshipOverlaysActive() const;
  void disableAuthorshipOverlays();

  OverlayState m_state;
  OverlayResources m_resources;
  OffscreenRenderTarget* m_native_offscreen{nullptr};

  ScreenOverlayPass m_screen_pass;
  DebugDrawPass m_debug_draw_pass;
  OverlayLineTargets m_line_targets;
  OverlayLinePass m_line_pass;

  OutlineTargets m_outline_targets;
  OutlineOverlay m_outline;

  PickTargets m_pick_targets;
  PickOverlay m_pick;
  HybridGpuPickSystem m_hybrid_pick;
  PickInstanceBuffer m_pick_instances;
  bool m_pick_instances_dirty{true};

  GridOverlay m_grid;
  AxesOverlay m_axes;
  WireframeOverlay m_wireframe;
  OriginsOverlay m_origins;
  NavigateGizmoOverlay m_navigate_gizmo;
  TransformGizmoOverlay m_transform_gizmo;
  CameraGizmoOverlay m_camera_gizmo;
  LightGizmoOverlay m_light_gizmo;
  DebugDrawOverlay m_debug_draw;
  OverlayAntiAliasing m_anti_aliasing;
  bool m_scene_gizmos_visible{true};
  bool m_collision_gizmos_visible{false};
};

}  // namespace Blunder
