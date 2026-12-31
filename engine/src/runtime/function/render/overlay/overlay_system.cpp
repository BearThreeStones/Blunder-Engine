#include "runtime/function/render/overlay/overlay_system.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/editor/viewport_pick_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/render_view.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/render/overlay/editor_overlay_policy.h"
#include "runtime/function/render/overlay/overlay_gizmo_pick.h"
#include "runtime/function/render/overlay/overlay_state.h"

#include <optional>
#include "runtime/function/render/rhi/i_offscreen_render_target.h"
#include "runtime/function/render/rhi/rhi_types.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/secondary_command_buffer_pool.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan_backend/vulkan_offscreen_target.h"

namespace Blunder {

OverlaySystem::~OverlaySystem() {
  shutdown();
}

void OverlaySystem::initialize(VulkanContext* ctx, VulkanAllocator* alloc,
                               rhi::IOffscreenRenderTarget* offscreen,
                               SlangCompiler* compiler) {
  m_resources.vk_context = ctx;
  m_resources.vk_allocator = alloc;
  m_resources.slang_compiler = compiler;
  m_resources.offscreen = offscreen;

  auto& vk_target =
      static_cast<vulkan_backend::VulkanOffscreenTarget&>(*offscreen);
  m_native_offscreen = vk_target.nativeTarget();
  ASSERT(m_native_offscreen);

  m_screen_pass.initialize(ctx, m_native_offscreen);
  m_resources.scene_render_pass = m_native_offscreen->getRenderPass();
  m_resources.screen_render_pass = m_screen_pass.renderPass();

  m_debug_draw_pass.initialize(ctx, m_native_offscreen);
  m_resources.debug_draw_render_pass = m_debug_draw_pass.renderPass();

  const bool overlays_active = authorshipOverlaysActive();
  m_line_targets.initialize(ctx, alloc, m_native_offscreen, overlays_active);
  m_line_pass.initialize(ctx, m_native_offscreen, &m_line_targets,
                         overlays_active);

  const VkExtent2D extent = m_native_offscreen->getExtent();
  m_outline_targets.initialize(ctx, alloc);
  if (overlays_active) {
    m_outline_targets.resize(extent.width, extent.height);
  }
  m_outline.initialize(ctx, alloc, m_native_offscreen, compiler, &m_outline_targets);

  m_pick_targets.initialize(ctx, alloc);
  if (overlays_active) {
    m_pick_targets.resize(extent.width, extent.height);
  }
  m_pick.initialize(ctx, alloc, compiler, &m_pick_targets);
  m_hybrid_pick.initialize(ctx, alloc, compiler, &m_pick);

  m_grid.initialize(ctx, alloc, m_resources, compiler);
  m_axes.initialize(m_resources, compiler);
  m_wireframe.initialize(m_resources, compiler);
  m_origins.initialize(m_resources, compiler);
  m_navigate_gizmo.initialize(m_resources, compiler);
  m_transform_gizmo.initialize(m_resources, compiler);
  m_camera_gizmo.initialize(m_resources, compiler);
  m_light_gizmo.initialize(m_resources, compiler);
  m_debug_draw.initialize(m_resources, compiler, m_debug_draw_pass.renderPass());
  m_anti_aliasing.initialize(ctx, alloc, offscreen, compiler, &m_line_targets);
}

void OverlaySystem::shutdown() {
  m_hybrid_pick.shutdown();
  m_pick_instances.shutdownGpu(m_resources.vk_context ? m_resources.vk_context->sync()
                                                      : nullptr);
  m_anti_aliasing.shutdown();
  m_pick.shutdown();
  m_pick_targets.shutdown();
  m_outline.shutdown();
  m_outline_targets.shutdown();
  m_navigate_gizmo.shutdown();
  m_transform_gizmo.shutdown();
  m_camera_gizmo.shutdown();
  m_light_gizmo.shutdown();
  m_debug_draw.shutdown();
  m_origins.shutdown();
  m_wireframe.shutdown();
  m_axes.shutdown();
  m_grid.shutdown();
  m_line_pass.shutdown();
  m_line_targets.shutdown();
  m_debug_draw_pass.shutdown();
  m_screen_pass.shutdown();

  m_native_offscreen = nullptr;
  m_resources.scene_render_pass = VK_NULL_HANDLE;
  m_resources.screen_render_pass = VK_NULL_HANDLE;
  m_resources.debug_draw_render_pass = VK_NULL_HANDLE;
  m_resources.offscreen = nullptr;
  m_resources.slang_compiler = nullptr;
  m_resources.vk_allocator = nullptr;
  m_resources.vk_context = nullptr;
}

void OverlaySystem::resize(uint32_t width, uint32_t height) {
  if (!authorshipOverlaysActive()) {
    return;
  }
  m_line_targets.resize(width, height);
  m_line_pass.resize(width, height);
  m_outline_targets.resize(width, height);
  m_outline.resize(width, height);
  m_pick_targets.resize(width, height);
  m_pick.resize(width, height);
  m_anti_aliasing.resize(width, height);
}

void OverlaySystem::rebuildPickInstancesIfNeeded(SceneInstance& scene,
                                                 RenderSystem& render_system) {
  VulkanSync* sync =
      m_resources.vk_context ? m_resources.vk_context->sync() : nullptr;
  if (m_pick_instances.hasRetiredGpuBuffers()) {
    m_pick_instances.reclaimGpu(sync);
  }
  if (!m_pick_instances_dirty && !scene.isWorldMatricesDirty() &&
      m_pick_instances.isSyncedWith(scene, &render_system)) {
    return;
  }
  m_pick_instances.syncIncremental(scene, &render_system,
                                   render_system.resolveJobSystem());
  m_pick_instances.uploadToGpu(m_resources.vk_allocator, sync);
  m_pick_instances_dirty = false;
}

bool OverlaySystem::authorshipOverlaysActive() const {
  return editorOverlaysEnabled(g_runtime_global_context.hostMode());
}

void OverlaySystem::disableAuthorshipOverlays() {
  m_grid.enabled_ = false;
  m_axes.enabled_ = false;
  m_wireframe.enabled_ = false;
  m_origins.enabled_ = false;
  m_outline.enabled_ = false;
  m_navigate_gizmo.enabled_ = false;
  m_transform_gizmo.enabled_ = false;
  m_camera_gizmo.enabled_ = false;
  m_light_gizmo.enabled_ = false;
  m_anti_aliasing.enabled_ = false;
}

void OverlaySystem::setSceneGizmosVisible(const bool visible) {
  if (m_scene_gizmos_visible == visible) {
    return;
  }
  m_scene_gizmos_visible = visible;
  if (!visible) {
    m_transform_gizmo.controller().clearHover();
    m_transform_gizmo.enabled_ = false;
    m_camera_gizmo.enabled_ = false;
    m_light_gizmo.enabled_ = false;
  }
}

void OverlaySystem::setCollisionGizmosVisible(const bool visible) {
  if (m_collision_gizmos_visible == visible) {
    return;
  }
  m_collision_gizmos_visible = visible;
}

bool OverlaySystem::debugDrawInGameEnabled() const {
  return DebugDraw::inGameEnabled();
}

void OverlaySystem::setDebugDrawInGameEnabled(const bool enabled) {
  DebugDraw::setInGameEnabled(enabled);
}

void OverlaySystem::begin_sync(const ForwardFrameState& frame_state,
                               uint32_t current_frame) {
  m_state = OverlayState::fromFrameState(frame_state, current_frame);
  m_state.gizmo_mode = m_transform_gizmo.controller().getMode();
  m_state.gizmo_space = m_transform_gizmo.controller().getSpace();

  if (!authorshipOverlaysActive()) {
    m_state.has_selection = false;
    disableAuthorshipOverlays();
    return;
  }

  if (g_runtime_global_context.m_editor_selection &&
      g_runtime_global_context.m_editor_selection->hasSelection() &&
      g_runtime_global_context.m_scene_system) {
    if (SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      m_state.has_selection = true;
      const EntityId selected =
          g_runtime_global_context.m_editor_selection->getSelection();
      if (!scene->isActiveInHierarchy(selected)) {
        m_state.has_selection = false;
      } else {
        m_state.selection_world = scene->getWorldMatrix(selected);
      }
    }
  }

  m_grid.begin_sync(m_resources, m_state);
  m_axes.begin_sync(m_resources, m_state);
  m_wireframe.begin_sync(m_resources, m_state);
  m_origins.begin_sync(m_resources, m_state);
  m_outline.begin_sync(m_resources, m_state);
  m_navigate_gizmo.begin_sync(m_resources, m_state);
  m_transform_gizmo.begin_sync(m_resources, m_state);
  m_camera_gizmo.begin_sync(m_resources, m_state);
  m_light_gizmo.begin_sync(m_resources, m_state);
  if (!sceneAuthorshipGizmosEnabled(g_runtime_global_context.hostMode(),
                                    m_scene_gizmos_visible)) {
    m_transform_gizmo.enabled_ = false;
    m_camera_gizmo.enabled_ = false;
    m_light_gizmo.enabled_ = false;
  }
  m_anti_aliasing.begin_sync(m_resources, m_state);
}

void OverlaySystem::setWorldDisplayGrade(bool look_enabled, int tonemap_mode,
                                         float lut_strength, uint64_t lut_view,
                                         uint64_t lut_sampler) {
  m_state.environment_enabled = look_enabled;
  m_state.world_tonemap_mode = tonemap_mode;
  m_state.world_lut_strength = lut_strength;
  m_state.world_lut_view = lut_view;
  m_state.world_lut_sampler = lut_sampler;
}

bool OverlaySystem::hasActiveLineOverlays() const {
  return false;
}

bool OverlaySystem::hasActiveOutline() const {
  return m_outline.isEnabled();
}

bool OverlaySystem::hasActiveDebugDraw() const {
  if (DebugDraw::commandCount() == 0u && DebugDraw::ribbonCount() == 0u) {
    return false;
  }
  return debugDrawVisible(g_runtime_global_context.hostMode(),
                          DebugDraw::inGameEnabled()) ||
         DebugDraw::gameplayOverlayActive();
}

void OverlaySystem::draw_scene_overlays(VkCommandBuffer cmd) {
  if (!authorshipOverlaysActive()) {
    return;
  }
  // Grid depth-tests against opaque meshes; blend meshes then composite over it.
  m_grid.draw(cmd, m_state);
  m_axes.draw(cmd, m_state);
  m_wireframe.draw(cmd, m_state);
}

void OverlaySystem::draw_outline(VkCommandBuffer cmd) {
  if (!authorshipOverlaysActive()) {
    return;
  }
  if (!m_outline.isEnabled()) {
    return;
  }
  m_outline.drawPrepass(cmd, m_state);
  m_outline.drawResolve(cmd, m_native_offscreen, m_state);
}

void OverlaySystem::draw_overlay_lines(VkCommandBuffer cmd) {
  if (!authorshipOverlaysActive()) {
    return;
  }
  if (m_line_targets.framebuffer() == VK_NULL_HANDLE &&
      m_native_offscreen != nullptr) {
    const VkExtent2D extent = m_native_offscreen->getExtent();
    m_line_pass.resize(extent.width, extent.height);
  }
  m_line_pass.begin(cmd, rhi::SubpassContents::Secondary);
  SecondaryCommandBufferPool& pool =
      m_resources.vk_context->secondaryCommandBuffers();
  const VkCommandBuffer secondary = pool.begin(
      SecondaryStream::viewport, SecondaryPass::overlay_lines,
      m_state.frame_index, m_line_pass.renderPass(), m_line_pass.framebuffer());
  m_line_pass.bindViewportScissor(secondary);
  m_axes.draw_line(secondary, m_state);
  m_wireframe.draw_line(secondary, m_state);
  pool.end(SecondaryStream::viewport, SecondaryPass::overlay_lines,
           m_state.frame_index);
  SecondaryCommandBufferPool::execute(cmd, secondary);
  m_line_pass.end(cmd);
}

void OverlaySystem::draw_overlay_aa_with_snapshot(VkCommandBuffer cmd,
                                                  VkImageView snapshot_view,
                                                  uint64_t snapshot_id) {
  if (!authorshipOverlaysActive()) {
    return;
  }
  m_anti_aliasing.applyWithSnapshot(cmd, m_native_offscreen, snapshot_view,
                                    m_state, snapshot_id);
}

void OverlaySystem::draw_debug_draw(VkCommandBuffer cmd) {
  if (!hasActiveDebugDraw()) {
    return;
  }
  m_debug_draw_pass.begin(cmd, rhi::SubpassContents::Secondary);
  SecondaryCommandBufferPool& pool =
      m_resources.vk_context->secondaryCommandBuffers();
  const VkCommandBuffer secondary = pool.begin(
      SecondaryStream::viewport, SecondaryPass::debug_draw, m_state.frame_index,
      m_debug_draw_pass.renderPass(), m_native_offscreen->getFramebuffer());
  m_debug_draw_pass.bindViewportScissor(secondary, m_state.viewport_width,
                                        m_state.viewport_height);
  m_debug_draw.draw(secondary, m_state);
  pool.end(SecondaryStream::viewport, SecondaryPass::debug_draw,
           m_state.frame_index);
  SecondaryCommandBufferPool::execute(cmd, secondary);
  m_debug_draw_pass.end(cmd);
}

void OverlaySystem::draw_screen_overlays(VkCommandBuffer cmd) {
  if (!authorshipOverlaysActive()) {
    return;
  }
  m_screen_pass.begin(cmd, rhi::SubpassContents::Secondary);
  SecondaryCommandBufferPool& pool =
      m_resources.vk_context->secondaryCommandBuffers();
  const VkCommandBuffer secondary = pool.begin(
      SecondaryStream::viewport, SecondaryPass::screen_overlay,
      m_state.frame_index, m_screen_pass.renderPass(),
      m_native_offscreen->getFramebuffer());
  m_camera_gizmo.draw_screen(secondary, m_state);
  m_light_gizmo.draw_screen(secondary, m_state);
  m_origins.draw_screen(secondary, m_state);
  m_transform_gizmo.draw_screen(secondary, m_state);
  m_navigate_gizmo.draw_screen(secondary, m_state);
  pool.end(SecondaryStream::viewport, SecondaryPass::screen_overlay,
           m_state.frame_index);
  SecondaryCommandBufferPool::execute(cmd, secondary);
  m_screen_pass.end(cmd);
}

bool OverlaySystem::tryHandleCameraOrLightGizmoClick(const Vec2& window_position,
                                                     const RenderView& view) {
  if (!authorshipOverlaysActive() ||
      !sceneAuthorshipGizmosEnabled(g_runtime_global_context.hostMode(),
                                    m_scene_gizmos_visible)) {
    return false;
  }
  const std::optional<OverlayGizmoPickHit> camera_hit =
      m_camera_gizmo.hitTest(window_position, view);
  const std::optional<OverlayGizmoPickHit> light_hit =
      m_light_gizmo.hitTest(window_position, view);
  const std::optional<OverlayGizmoPickHit> best =
      pickCloserOverlayGizmoHit(camera_hit, light_hit);
  if (!best.has_value()) {
    return false;
  }
  if (g_runtime_global_context.m_editor_selection) {
    g_runtime_global_context.m_editor_selection->setSelection(best->entity_id);
  }
  if (g_runtime_global_context.m_viewport_pick) {
    g_runtime_global_context.m_viewport_pick->suppressNextLeftReleasePick();
  }
  return true;
}

EntityId OverlaySystem::pickAtWindowPosition(const float window_x,
                                             const float window_y,
                                             const RenderView& view,
                                             SceneInstance& scene,
                                             RenderSystem& render_system) {
  if (m_pick_targets.prepassFramebuffer() == VK_NULL_HANDLE &&
      m_native_offscreen != nullptr) {
    const VkExtent2D extent = m_native_offscreen->getExtent();
    m_pick_targets.resize(extent.width, extent.height);
    m_pick.resize(extent.width, extent.height);
  }
  rebuildPickInstancesIfNeeded(scene, render_system);
  return m_pick.pickAtWindowPosition(window_x, window_y, view, scene,
                                     render_system);
}

eastl::vector<EntityId> OverlaySystem::pickAllAtWindowPosition(
    const float window_x, const float window_y, const RenderView& view,
    SceneInstance& scene, RenderSystem& render_system) {
  if (m_pick_targets.prepassFramebuffer() == VK_NULL_HANDLE &&
      m_native_offscreen != nullptr) {
    const VkExtent2D extent = m_native_offscreen->getExtent();
    m_pick_targets.resize(extent.width, extent.height);
    m_pick.resize(extent.width, extent.height);
  }
  rebuildPickInstancesIfNeeded(scene, render_system);
  return m_pick.pickAllAtWindowPosition(window_x, window_y, view, scene,
                                        render_system);
}

void OverlaySystem::pollHybridPick(SceneInstance& scene,
                                   RenderSystem& render_system,
                                   ViewportPickSystem& viewport_pick) {
  if (m_pick_targets.prepassFramebuffer() == VK_NULL_HANDLE &&
      m_native_offscreen != nullptr) {
    const VkExtent2D extent = m_native_offscreen->getExtent();
    m_pick_targets.resize(extent.width, extent.height);
    m_pick.resize(extent.width, extent.height);
  }
  m_hybrid_pick.poll(scene, render_system, viewport_pick);
}

}  // namespace Blunder
