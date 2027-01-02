#include "runtime/function/render/render_system.h"

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/core/debug/input_present_trace.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/core/math/coordinate_system.h"
#include "runtime/core/math/geometry.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/editor/viewport_pick_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/blinn_phong_editor_settings.h"
#include "runtime/function/render/debug/renderdoc_capture.h"
#include "runtime/function/render/deferred/deferred_render_path.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/forward/forward_shading.h"
#include "runtime/function/render/gpu_driven/gpu_driven_renderer.h"
#include "runtime/function/render/headless_camera_math.h"
#include "runtime/function/render/i_editor_viewport_camera.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/overlay/camera_preview_resolve.h"
#include "runtime/function/render/overlay/overlay_system.h"
#include "runtime/function/render/player_authorship_input.h"
#include "runtime/function/render/render_system_internal.h"
#include "runtime/function/render/rhi/i_offscreen_render_target.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan_backend/vulkan_custom_pass_runtime.h"
#include "runtime/function/render/vulkan_backend/vulkan_transient_pool.h"
#include "runtime/function/scene/scene_environment_particles.h"
#include "runtime/function/scene/light_eval.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/slint/slint_system.h"
#include "runtime/function/slint/window_pointer_map.h"
#include "runtime/function/ui/ui_host.h"
#include "runtime/function/ui/viewport/ui_viewport_bridge.h"

namespace Blunder {

namespace {

constexpr float k_shadow_ortho_half_extent = 14.0f;
constexpr float k_shadow_near_plane = 0.1f;
constexpr float k_shadow_far_plane = 60.0f;

void publishFrameTimingCounts(const ForwardFrameState& frame_state,
                              uint32_t instance_count, uint32_t batch_count,
                              uint32_t draw_count) {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  if (timing == nullptr) {
    return;
  }
  uint32_t lights = 0;
  if (frame_state.lighting_scene != nullptr) {
    const SceneInstance& scene = *frame_state.lighting_scene;
    const float metres = sceneWorldUnitsPerMetre(scene);
    scene.forEachLight([&](EntityId id, const LightComponent& light) {
      if (!light.enabled || !scene.isActiveInHierarchy(id)) {
        return;
      }
      if (light.type != LightType::point && light.type != LightType::spot) {
        ++lights;
        return;
      }
      float range = light.range;
      if (metres > 0.0f && std::fabs(metres - 1.0f) > 1.0e-6f) {
        range *= metres;
      }
      const Vec3 pos = Vec3(scene.getWorldMatrix(id)[3]);
      if (punctualLightReachesCamera(pos, range, frame_state.camera_position)) {
        ++lights;
      }
    });
  }
  timing->setCounts(instance_count, lights, batch_count, draw_count);
  static int s_light_log = 0;
  if (s_light_log < 4 && instance_count > 10000u) {
    ++s_light_log;
    LOG_INFO("[Lights] hud={} instances={} batches={}", lights, instance_count,
             batch_count);
  }
}

void harvestReadyGpuTimestamps(VulkanSync* sync,
                               GpuDrivenRenderer* gpu_driven) {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  if (timing == nullptr || sync == nullptr) {
    return;
  }
  for (uint32_t slot = 0; slot < VulkanSync::k_max_frames_in_flight; ++slot) {
    if (sync->slotReached(slot)) {
      timing->harvestGpuSlot(slot);
      if (gpu_driven != nullptr) {
        gpu_driven->harvestHudCounts(slot);
      }
    }
  }
}

bool editorShadowsForcedOff() {
  const char* env = std::getenv("BLUNDER_EDITOR_SHADOWS");
  return env != nullptr && (env[0] == '0' || env[0] == 'f' || env[0] == 'F');
}

bool playFrameAabbRequested() {
  const char* env = std::getenv("BLUNDER_PLAY_FRAME_AABB");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
}

bool playUsesWorldAabbCamera() {
  // Windowed player presents the scene Main Camera. LOOKAT / world AABB is
  // the headless screenshot / frame-pack path only.
  if (!g_runtime_global_context.isHeadless()) {
    return false;
  }
  Vec3 unused_eye;
  Vec3 unused_target;
  if (parseLookatEnv(std::getenv("BLUNDER_PLAY_LOOKAT"), unused_eye,
                     unused_target)) {
    return false;
  }
  return playFrameAabbRequested() ||
         (g_runtime_global_context.hostMode() == EngineHostMode::Player);
}

float editorRenderScale() {
  // Player HUD fills the window; do not inherit the Editor's default 0.85
  // downscale (that left a letterboxed present and made resize/readback thrash).
  if (g_runtime_global_context.hostMode() == EngineHostMode::Player) {
    const char* env = std::getenv("BLUNDER_PLAYER_RENDER_SCALE");
    if (env == nullptr || env[0] == '\0') {
      return 1.0f;
    }
    const float scale = static_cast<float>(std::atof(env));
    return std::clamp(scale, 0.25f, 1.0f);
  }
  const char* env = std::getenv("BLUNDER_EDITOR_RENDER_SCALE");
  if (env == nullptr || env[0] == '\0') {
    return 0.85f;
  }
  const float scale = static_cast<float>(std::atof(env));
  return std::clamp(scale, 0.25f, 1.0f);
}

bool matricesNearlyEqual(const glm::mat4& a, const glm::mat4& b) {
  const float* pa = &a[0][0];
  const float* pb = &b[0][0];
  for (int i = 0; i < 16; ++i) {
    const float scale = std::max({1.0f, std::fabs(pa[i]), std::fabs(pb[i])});
    if (std::fabs(pa[i] - pb[i]) > 1e-4f * scale) {
      return false;
    }
  }
  return true;
}

uint64_t computeSceneLightFingerprint(const SceneInstance* scene) {
  uint64_t light_fingerprint = 14695981039346656037ull;
  if (scene == nullptr) {
    return light_fingerprint;
  }
  scene->forEachLight([&](EntityId id, const LightComponent& light) {
    const uint32_t intensity_bits =
        *reinterpret_cast<const uint32_t*>(&light.intensity);
    const uint32_t fog_energy_bits =
        *reinterpret_cast<const uint32_t*>(&light.volumetric_fog_energy);
    const uint32_t shadow_blur_bits =
        *reinterpret_cast<const uint32_t*>(&light.shadow_blur);
    const uint32_t angular_distance_bits =
        *reinterpret_cast<const uint32_t*>(&light.angular_distance);
    light_fingerprint ^= static_cast<uint64_t>(id) ^
                         (light.enabled ? 1ull : 0ull) ^
                         (static_cast<uint64_t>(light.type) << 32) ^
                         intensity_bits ^
                         (static_cast<uint64_t>(fog_energy_bits) << 16) ^
                         (static_cast<uint64_t>(shadow_blur_bits) << 24) ^
                         (static_cast<uint64_t>(angular_distance_bits) << 40);
    light_fingerprint *= 1099511628211ull;
  });
  return light_fingerprint;
}

}  // namespace

void RenderSystem::buildViewportDrawLists(
    const glm::vec3& camera_position,
    eastl::vector<ForwardOpaqueDraw>& opaque_draws,
    eastl::vector<ForwardOpaqueDraw>& transparent_draws) {
  JobSystem* draw_jobs = resolveJobSystem();
  opaque_draws.clear();
  m_draw_table.buildForwardOpaqueDraws(opaque_draws, draw_jobs);

  transparent_draws.clear();
  m_draw_table.buildSortedTransparentDraws(camera_position, transparent_draws,
                                           m_transparent_sort_scratch,
                                           /*include_bone_palette=*/true,
                                           draw_jobs);
}

void RenderSystem::tickVulkan(float delta_time, uint32_t target_width,
                              uint32_t target_height) {
  InputPresentPhaseTrace phases("render-phases");
  const float render_scale = editorRenderScale();
  if (render_scale < 0.999f) {
    target_width = eastl::max(
        16u, static_cast<uint32_t>(static_cast<float>(target_width) * render_scale));
    target_height = eastl::max(
        16u, static_cast<uint32_t>(static_cast<float>(target_height) * render_scale));
  }

  resizeOffscreenIfNeeded(target_width, target_height);
  flushOffscreenResizeToTarget(target_width, target_height);
  applyDeferredOffscreenResize();
  ensureCameraPreviewOffscreenIfNeeded();
  syncCameraPreviewSkipClear();

  tryPresentCameraPreview();
  phases.mark("resizePreviewMs");

  const rhi::Extent2D offscreen_extent_rhi = m_offscreen->extent();
  const VkExtent2D offscreen_extent{offscreen_extent_rhi.width,
                                    offscreen_extent_rhi.height};
  if (offscreen_extent.width == 0 || offscreen_extent.height == 0) {
    return;
  }
  if (m_defer_viewport_for_texture_residency) {
    m_defer_viewport_for_texture_residency = false;
    requestViewportRedraw();
  }
  if (target_width > 0 && target_height > 0 &&
      (offscreen_extent.width != target_width ||
       offscreen_extent.height != target_height)) {
    return;
  }

  // Player has no editor viewport camera and authorship clicks are off.
  // Skip the per-frame GPU pick rebuild in Player mode.
  const bool authorship_pick =
      playerAuthorshipInputEnabled(g_runtime_global_context.hostMode());

  if (authorship_pick && g_runtime_global_context.m_viewport_pick) {
    g_runtime_global_context.m_viewport_pick->tickDeferredPickRequest();
  }

  if (authorship_pick) {
    pollViewportPickIfActive();
  }
  phases.mark("pickMs");

  VkInstance instance = render_system_detail::vkCtx(this)->getInstance();
  if (m_renderdoc_capture) {
    m_renderdoc_capture->beginFrame(instance);
  }

  glm::mat4 view(1.0f);
  glm::mat4 projection(1.0f);
  ProjectionMode projection_mode = ProjectionMode::perspective;
  float projection_transition_t = 0.0f;
  glm::vec3 camera_position(2.0f, 2.0f, 2.0f);
  glm::vec3 camera_forward = glm::normalize(glm::vec3(-1.0f, -1.0f, -1.0f));
  float camera_distance = 6.0f;
  float near_clip = 0.1f;
  float far_clip = 1000.0f;
  float vertical_fov = glm::radians(45.0f);
  float ortho_size = 10.0f;
  bool play_dof_enabled = false;
  float play_dof_near_distance = 5.25f;
  float play_dof_transition = 2.0f;
  float play_dof_amount = 0.55f;
  bool play_dof_far_enabled = false;
  float play_dof_far_distance = 13.0f;
  float play_dof_far_transition = 2.0f;
  const bool player =
      g_runtime_global_context.hostMode() == EngineHostMode::Player;
  if (player) {
    SceneInstance* scene =
        g_runtime_global_context.m_scene_system
            ? g_runtime_global_context.m_scene_system->getActiveInstance()
            : nullptr;
    const float aspect =
        static_cast<float>(offscreen_extent.width) /
        static_cast<float>(eastl::max(1u, offscreen_extent.height));
    ViewportRect play_viewport{};
    play_viewport.origin_x = 0;
    play_viewport.origin_y = 0;
    play_viewport.logical_width = static_cast<float>(offscreen_extent.width);
    play_viewport.logical_height = static_cast<float>(offscreen_extent.height);
    play_viewport.render_width = static_cast<float>(offscreen_extent.width);
    play_viewport.render_height = static_cast<float>(offscreen_extent.height);
    bool used_play_camera = false;
    Vec3 play_lookat_eye;
    Vec3 play_lookat_target;
    const bool has_play_lookat = parseLookatEnv(
        std::getenv("BLUNDER_PLAY_LOOKAT"), play_lookat_eye, play_lookat_target);
    if (has_play_lookat && g_runtime_global_context.isHeadless()) {
      const RenderView rv = computeLookAtRenderView(
          play_lookat_eye, play_lookat_target, play_viewport);
      if (rv.valid) {
        view = rv.view;
        projection = rv.projection;
        projection_mode = rv.projection_mode;
        camera_position = rv.position;
        camera_forward = rv.forward;
        camera_distance = rv.distance;
        near_clip = rv.near_clip;
        far_clip = rv.far_clip;
        vertical_fov = rv.vertical_fov;
        ortho_size = rv.ortho_size;
        invalidateGpuDrivenOcclusion();
        requestViewportRedraw();
        used_play_camera = true;
      }
    }
    if (!used_play_camera && playUsesWorldAabbCamera() && scene != nullptr) {
      if (!scene->hasWorldBounds()) {
        scene->rebuildWorldBoundsFromMeshes();
      }
      if (scene->hasWorldBounds()) {
        const RenderView rv = computeWorldAabbRenderView(
            scene->getWorldBounds(), play_viewport);
        if (rv.valid) {
          view = rv.view;
          projection = rv.projection;
          projection_mode = rv.projection_mode;
          camera_position = rv.position;
          camera_forward = rv.forward;
          camera_distance = rv.distance;
          near_clip = rv.near_clip;
          far_clip = rv.far_clip;
          vertical_fov = rv.vertical_fov;
          ortho_size = rv.ortho_size;
          invalidateGpuDrivenOcclusion();
          requestViewportRedraw();
          used_play_camera = true;
        }
      }
    }
    if (!used_play_camera) {
      ResolvedPlayCamera cam =
          scene ? resolvePlayCameraFromScene(*scene, aspect)
                : ResolvedPlayCamera{};
      if (!cam.ok) {
        pollViewportPresent();
        return;
      }
      {
        static EntityId s_logged_play_camera = k_invalid_entity_id;
        if (s_logged_play_camera != cam.entity_id) {
          s_logged_play_camera = cam.entity_id;
          const Entity* entity = scene->getEntity(cam.entity_id);
          const CameraComponent* cc = scene->getCamera(cam.entity_id);
          LOG_INFO("[RenderSystem] play camera '{}' id={} is_main={}",
                   entity ? entity->getName().c_str() : "?", cam.entity_id,
                   (cc && cc->is_main) ? 1 : 0);
        }
      }
      view = cam.view;
      projection = cam.projection;
      camera_position = cam.position;
      camera_forward = cam.forward;
      near_clip = cam.near_clip;
      far_clip = cam.far_clip;
      vertical_fov = cam.vertical_fov_radians;
      play_dof_enabled = cam.dof_enabled;
      play_dof_near_distance = cam.dof_near_distance;
      play_dof_transition = cam.dof_transition;
      play_dof_amount = cam.dof_amount;
      play_dof_far_enabled = cam.dof_far_enabled;
      play_dof_far_distance = cam.dof_far_distance;
      play_dof_far_transition = cam.dof_far_transition;
    }
  } else if (m_editor_viewport_camera) {
    ViewportRect vp_rect{};
    vp_rect.origin_x = 0;
    vp_rect.origin_y = 0;
    vp_rect.logical_width = static_cast<float>(offscreen_extent.width);
    vp_rect.logical_height = static_cast<float>(offscreen_extent.height);
    vp_rect.render_width = static_cast<float>(offscreen_extent.width);
    vp_rect.render_height = static_cast<float>(offscreen_extent.height);
    vp_rect.window_to_logical_scale = windowToLogicalScale(m_window_system);
    vp_rect.has_window = (m_window_system != nullptr);
    if (m_viewport_layout_source) {
      const ViewportLogicalRect viewport_rect =
          m_viewport_layout_source->getViewportLogicalRect();
      vp_rect.origin_x = viewport_rect.x;
      vp_rect.origin_y = viewport_rect.y;
      if (viewport_rect.width > 0 && viewport_rect.height > 0) {
        vp_rect.logical_width = static_cast<float>(viewport_rect.width);
        vp_rect.logical_height = static_cast<float>(viewport_rect.height);
      }
    }

    SceneInstance* active_scene =
        g_runtime_global_context.m_scene_system != nullptr
            ? g_runtime_global_context.m_scene_system->getActiveInstance()
            : nullptr;
    bool force_redraw = false;
    const RenderView rv = m_editor_viewport_camera->tickViewport(
        delta_time, vp_rect, active_scene, force_redraw);
    if (force_redraw) {
      m_force_viewport_render = true;
    }
    m_current_render_view = rv;

    view = rv.view;
    projection = rv.projection;
    projection_mode = rv.projection_mode;
    projection_transition_t = rv.projection_transition_t;
    camera_position = rv.position;
    camera_forward = rv.forward;
    camera_distance = rv.distance;
    near_clip = rv.near_clip;
    far_clip = rv.far_clip;
    vertical_fov = rv.vertical_fov;
    ortho_size = rv.ortho_size;
  } else if (m_current_render_view.valid) {
    view = m_current_render_view.view;
    projection = m_current_render_view.projection;
    projection_mode = m_current_render_view.projection_mode;
    projection_transition_t = m_current_render_view.projection_transition_t;
    camera_position = m_current_render_view.position;
    camera_forward = m_current_render_view.forward;
    camera_distance = m_current_render_view.distance;
    near_clip = m_current_render_view.near_clip;
    far_clip = m_current_render_view.far_clip;
    vertical_fov = m_current_render_view.vertical_fov;
    ortho_size = m_current_render_view.ortho_size;
  } else {
    view = glm::lookAt(glm::vec3(2.0f, 2.0f, 2.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                       kWorldUp);
    const float aspect = static_cast<float>(offscreen_extent.width) /
                         static_cast<float>(offscreen_extent.height);
    glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 10.0f);
    proj[1][1] *= -1.0f;
    projection = proj;
    far_clip = 10.0f;
  }
  phases.mark("cameraMs");

  ForwardFrameState frame_state{};
  frame_state.view = view;
  frame_state.projection = projection;
  frame_state.camera_position = camera_position;
  frame_state.camera_forward = camera_forward;
  frame_state.camera_distance = camera_distance;
  frame_state.near_clip = near_clip;
  frame_state.far_clip = far_clip;
  frame_state.vertical_fov = vertical_fov;
  frame_state.dof_enabled = play_dof_enabled;
  frame_state.dof_near_distance = play_dof_near_distance;
  frame_state.dof_transition = play_dof_transition;
  frame_state.dof_amount = play_dof_amount;
  frame_state.dof_far_enabled = play_dof_far_enabled;
  frame_state.dof_far_distance = play_dof_far_distance;
  frame_state.dof_far_transition = play_dof_far_transition;
  frame_state.ortho_size = ortho_size;
  frame_state.projection_mode = projection_mode;
  frame_state.projection_transition_t = projection_transition_t;
  frame_state.grid_plane = ForwardGridPlane::xy;
  frame_state.viewport_width = offscreen_extent.width;
  frame_state.viewport_height = offscreen_extent.height;
  if (m_viewport_layout_source != nullptr) {
    auto* slint_layout = static_cast<SlintSystem*>(m_viewport_layout_source);
    slint_layout->syncViewportProjectionMode(
        projection_mode == ProjectionMode::perspective);
  }
  if (m_preview_settings_source != nullptr) {
    const BlinnPhongEditorSettings preview =
        m_preview_settings_source->previewSettings().get();
    frame_state.shading.light_direction = preview.light_direction;
    frame_state.shading.light_color = preview.light_color;
  }
  frame_state.shading.ssao_enabled = false;
  if (m_viewport_layout_source != nullptr) {
    auto* slint_layout = static_cast<SlintSystem*>(m_viewport_layout_source);
    frame_state.shading.froxel_occupancy_heatmap =
        slint_layout->froxelOccupancyHeatmapEnabled();
    frame_state.shading.vrs_rate_mask = slint_layout->vrsRateMaskEnabled();
    if (frame_state.shading.froxel_occupancy_heatmap && !m_deferred_path) {
      static bool s_logged_heatmap_without_deferred = false;
      if (!s_logged_heatmap_without_deferred) {
        s_logged_heatmap_without_deferred = true;
        LOG_WARN(
            "[RenderSystem] Froxel occupancy heatmap is on, but the Viewport "
            "is not on the Deferred path (BLUNDER_EDITOR_DEFERRED=0). Overlay "
            "will not draw.");
      }
    }
  }
  SceneInstance* active_scene = nullptr;
  if (g_runtime_global_context.m_scene_system != nullptr) {
    active_scene = g_runtime_global_context.m_scene_system->getActiveInstance();
  }
  if (active_scene != nullptr) {
    if (const EnvironmentComponent* env = pickEnvironment(*active_scene)) {
      frame_state.environment_enabled = env->enabled;
      frame_state.world_environment = *env;
      frame_state.paper_look = scenePaperLookGlobals();
      frame_state.shading.ssao_enabled = env->enabled && env->ssao_enabled;
      frame_state.shading.ssao_radius = env->ssao_radius;
      frame_state.shading.ssao_strength = env->ssao_strength;
    }
  }
  frame_state.lighting_scene = active_scene;
  frame_state.live_scene_lighting = true;
  frame_state.shadow_caster_id = k_invalid_entity_id;
  glm::vec3 shadow_light_dir = glm::normalize(glm::vec3(0.45f, 0.7f, 0.55f));
  if (active_scene != nullptr) {
    frame_state.shadow_caster_id = pickDirectionalShadowCaster(*active_scene);
    if (isValid(frame_state.shadow_caster_id)) {
      const Vec3 emit =
          lightWorldEmit(active_scene->getWorldMatrix(frame_state.shadow_caster_id));
      // lookAt is -Z forward. Pass emit (sun onto the scene), not shading L,
      // or the ortho camera sits under the floor and the 1024 map stays empty.
      shadow_light_dir = emit;
    }
  }
  const bool host_is_player =
      g_runtime_global_context.hostMode() == EngineHostMode::Player;
  if (active_scene != nullptr) {
    frame_state.local_shadows = pickLocalShadowCasters(*active_scene);
  }
  frame_state.mesh_shadows = m_mesh_shadows.get();
  const bool has_shadow_casters =
      isValid(frame_state.local_shadows.directional) ||
      frame_state.local_shadows.point_count > 0 ||
      frame_state.local_shadows.spot_count > 0;
  frame_state.shadows_enabled =
      has_shadow_casters && (host_is_player || !editorShadowsForcedOff());

  glm::vec3 shadow_focus(0.0f);
  float shadow_ortho_half_extent = k_shadow_ortho_half_extent;
  float shadow_view_distance = 30.0f;
  float shadow_near_plane = k_shadow_near_plane;
  float shadow_far_plane = k_shadow_far_plane;
  if (active_scene != nullptr && active_scene->hasWorldBounds()) {
    const AABB& bounds = active_scene->getWorldBounds();
    shadow_focus = bounds.center();
    const DirectionalShadowPlacement place =
        computeDirectionalShadowPlacementFromAABB(bounds, shadow_light_dir);
    shadow_ortho_half_extent = place.ortho_half_extent;
    shadow_view_distance = place.view_distance;
    shadow_near_plane = place.near_plane;
    shadow_far_plane = place.far_plane;
  }

  computeDirectionalLightMatrices(
      shadow_light_dir, shadow_focus, shadow_ortho_half_extent,
      shadow_near_plane, shadow_far_plane, frame_state.light_view,
      frame_state.light_projection, frame_state.light_view_projection,
      shadow_view_distance);

  const bool viewport_target_changed =
      target_width != m_last_viewport_target_w ||
      target_height != m_last_viewport_target_h;
  const bool camera_changed =
      !matricesNearlyEqual(view, m_last_viewport_view) ||
      !matricesNearlyEqual(projection, m_last_viewport_projection);
  const bool scene_changed =
      m_viewport_render_generation != m_last_rendered_viewport_generation ||
      active_scene != m_last_rendered_scene_instance;
  // Player camera always moves; the packed mesh *set* does not. Treating Player
  // as never-static rebuilt VSM casters and lighting masks every frame.
  frame_state.scene_static = !scene_changed;
  const bool heatmap_changed = frame_state.shading.froxel_occupancy_heatmap !=
                               m_last_rendered_froxel_heatmap;
  const bool vrs_mask_changed =
      frame_state.shading.vrs_rate_mask != m_last_rendered_vrs_rate_mask;
  const bool sdfgi_debug_changed =
      m_sdfgi_slice_debug != m_last_rendered_sdfgi_slice_debug;
  uint32_t packed_instances = 0;
  uint32_t packed_batches = 0;
  uint32_t surviving_cmds = 0;
  if (m_gpu_driven_renderer) {
    packed_instances = m_gpu_driven_renderer->instanceCount();
    packed_batches = m_gpu_driven_renderer->batchCount();
    surviving_cmds = m_gpu_driven_renderer->survivingIndirectCount();
    if (packed_instances == 0) {
      surviving_cmds = 0;
    }
  }
  publishFrameTimingCounts(frame_state, packed_instances, packed_batches,
                           surviving_cmds);
  // Programmatic LOOKAT / AABB snaps change the view without pointer
  // interaction. Skipping that record keeps presenting the origin-grid
  // frame while Unique gizmos sit on the courtyard.
  const bool skip_camera_only_zero_copy = false;
  // Texture residency sets the dirty bit from pumpTextureLoader, which runs
  // before this idle check. Returning here left draws on the fallback slot,
  // and the coverage clip then deleted untextured birch cards.
  const bool textures_dirty = m_mesh_draw_textures_dirty;
  if (textures_dirty) {
    refreshMeshDrawTextures();
    m_mesh_draw_textures_dirty = false;
  }
  if (host_is_player) {
    static uint32_t s_play_draw_log = 0;
    if (s_play_draw_log < 8u || (s_play_draw_log % 240u) == 0u) {
      LOG_INFO("[Play] opaque={} transparent={} gpu_draws={} packed_batches={}",
               static_cast<uint32_t>(m_draw_table.opaqueCount()),
               static_cast<uint32_t>(m_draw_table.transparentCount()),
               static_cast<uint32_t>(m_draw_table.gpuDrivenCount()),
               packed_batches);
    }
    ++s_play_draw_log;
  }
  // Idle editor and idle Play share this. A pose write or a camera move
  // still records. Re-recording a large test scene while the follow camera and the
  // characters are still is the Debug frame cost.
  const uint64_t light_fingerprint =
      computeSceneLightFingerprint(frame_state.lighting_scene);
  const bool lights_changed =
      light_fingerprint != m_recorded_light_fingerprint;
  const bool dof_changed =
      frame_state.dof_enabled != m_last_rendered_dof_enabled ||
      std::fabs(frame_state.dof_amount - m_last_rendered_dof_amount) > 1e-4f ||
      std::fabs(frame_state.dof_near_distance - m_last_rendered_dof_near) > 1e-3f ||
      frame_state.dof_far_enabled != m_last_rendered_dof_far_enabled ||
      std::fabs(frame_state.dof_far_distance - m_last_rendered_dof_far_distance) > 1e-3f ||
      std::fabs(frame_state.dof_far_transition - m_last_rendered_dof_far_transition) > 1e-3f;
  const bool world_still = !textures_dirty && !m_force_viewport_render &&
                           !viewport_target_changed && !camera_changed &&
                           !scene_changed && !heatmap_changed &&
                           !vrs_mask_changed && !sdfgi_debug_changed &&
                           !m_pose_dirty && !lights_changed && !dof_changed;
  if (world_still) {
    m_pose_dirty = false;
    phases.flag("skip", 1);
    harvestReadyGpuTimestamps(render_system_detail::vkSync(this),
                              m_gpu_driven_renderer.get());
    pollViewportPresent();
    return;
  }
  m_pose_dirty = false;
  m_recorded_light_fingerprint = light_fingerprint;

  if (authorship_pick && m_overlay_system && active_scene != nullptr) {
    m_overlay_system->rebuildPickInstancesIfNeeded(*active_scene, *this);
  }

  if (skip_camera_only_zero_copy) {
    phases.flag("skip", 2);
    pollViewportPresent();
    return;
  }

  // Two frames in flight and one of the two images is pinned as the Slint-bound
  // texture, so exactly one slot is recordable. Bind whatever the GPU finished
  // before claiming that slot: tryBeginRecordingSlot() gates on the same
  // slotReached() the presenter needs, so without this the recorder always wins
  // the race and overwrites the finished image before it is ever shown. Orbit
  // then submits at the GPU rate while the Viewport shows one frame per drag.
  pollViewportPresent();

  uint64_t bound_vk = 0;
  if (usesZeroCopyViewport() && m_viewport_layout_source != nullptr) {
    bound_vk = static_cast<SlintSystem*>(m_viewport_layout_source)
                   ->boundViewportVkImage();
    if (OffscreenRenderTarget* offscreen =
            render_system_detail::vkOffscreenRt(this)) {
      const uint64_t write_vk = reinterpret_cast<uint64_t>(
          offscreen->getImage(m_current_frame));
      if (bound_vk != 0 && write_vk == bound_vk) {
        const uint32_t other =
            (m_current_frame + 1u) % VulkanSync::k_max_frames_in_flight;
        const uint64_t other_vk =
            reinterpret_cast<uint64_t>(offscreen->getImage(other));
        if (other_vk != bound_vk) {
          m_current_frame = other;
        }
      }
    }
  }

  if (!tryBeginRecordingSlot(m_current_frame)) {
    phases.flag("skip", 3);
    harvestReadyGpuTimestamps(render_system_detail::vkSync(this),
                              m_gpu_driven_renderer.get());
    pollViewportPresent();
    if (m_viewport_render_generation != m_last_rendered_viewport_generation) {
      m_force_viewport_render = true;
    }
    return;
  }
  phases.mark("beginSlotMs");

  if (OffscreenRenderTarget* offscreen =
          render_system_detail::vkOffscreenRt(this)) {
    offscreen->setActiveBufferIndex(m_current_frame);
  }

  eastl::vector<ForwardOpaqueDraw>& opaque_draws = m_opaque_forward_scratch;
  eastl::vector<ForwardOpaqueDraw>& transparent_draws =
      m_transparent_forward_scratch;
  buildViewportDrawLists(frame_state.camera_position, opaque_draws,
                         transparent_draws);

  phases.mark("drawListMs");
  uint32_t preview_width = 0;
  uint32_t preview_height = 0;
  bool preview_recorded = false;
  ViewportGraphSubmitResult exec_result{};
  {
    PhysicsFrameTimer record_timer(&PhysicsFrameTrace::record_ms);
    auto graphics_prologue = [&](VkCommandBuffer cmd) {
      if (FrameTimingService* timing =
              g_runtime_global_context.m_frame_timing.get()) {
        timing->beginGpuSlot(cmd, m_current_frame);
      }
      if (m_overlay_system) {
        m_overlay_system->begin_sync(frame_state, m_current_frame);
      }
    };
    auto graphics_epilogue = [&](VkCommandBuffer cmd) {
      preview_recorded = recordCameraPreviewPass(
          cmd, frame_state, opaque_draws, transparent_draws, m_current_frame,
          preview_width, preview_height);
      if (FrameTimingService* timing =
              g_runtime_global_context.m_frame_timing.get()) {
        timing->collectTracy(cmd);
      }
    };

    // Editor viewport shading + overlays + Copy Sink (ADR 0067 / 0068 / 0069 / 0080).
    // Camera Preview runs in the Graphics epilogue after the viewport graph.
    exec_result = recordAndSubmitViewportGraph(
        frame_state, opaque_draws.data(),
        static_cast<uint32_t>(opaque_draws.size()), transparent_draws.data(),
        static_cast<uint32_t>(transparent_draws.size()), m_current_frame,
        host_is_player, graphics_prologue, graphics_epilogue);
    if (m_deferred_path && m_viewport_layout_source != nullptr &&
        !host_is_player) {
      static_cast<SlintSystem*>(m_viewport_layout_source)
          ->syncFroxelViewportStats(
              m_deferred_path->froxelDroppedLightAssignments(),
              m_deferred_path->froxelDroppedLightAssignmentsTotal());
    }
  }
  phases.mark("recordMs");

  render_system_detail::vkSync(this)->setSlotValue(
      m_current_frame, exec_result.final_graphics_timeline);
  render_system_detail::vkSync(this)->setComputeSlotValue(
      m_current_frame, exec_result.final_compute_timeline);
  m_prev_frame_graphics_timeline = exec_result.final_graphics_timeline;
  if (m_transient_pool) {
    m_transient_pool->notifySubmitted(exec_result.final_graphics_timeline,
                                      exec_result.final_compute_timeline);
  }
  if (m_custom_pass_runtime) {
    m_custom_pass_runtime->notifySubmitted(exec_result.final_graphics_timeline,
                                           exec_result.final_compute_timeline);
  }
  phases.mark("submitMs");

  if (preview_recorded) {
    m_camera_preview_readback_pending = true;
    m_camera_preview_readback_slot = m_current_frame;
    m_camera_preview_readback_w = preview_width;
    m_camera_preview_readback_h = preview_height;
  }

  const bool zero_copy_viewport = usesZeroCopyViewport();
  if (zero_copy_viewport) {
    notifyZeroCopySubmitted(m_current_frame, offscreen_extent.width,
                            offscreen_extent.height);
    pollViewportPresent();
  } else if (m_viewport_bridge) {
    m_viewport_bridge->notifyGpuSubmitted(m_current_frame, offscreen_extent.width,
                                          offscreen_extent.height);
    // Async readback: do NOT block on the timeline here. pollAndPresent() polls
    // the slot value to check if any previous frame's staging copy has completed.
    pollViewportPresent();
  }
  phases.mark("presentPollMs");

  if (m_viewport_layout_source != nullptr) {
    static_cast<SlintSystem*>(m_viewport_layout_source)->syncViewportProjectionMode(
        projection_mode == ProjectionMode::perspective);
  }

  if (m_renderdoc_capture) {
    m_renderdoc_capture->endFrame(instance);
  }

  m_last_viewport_view = view;
  m_last_viewport_projection = projection;
  m_last_viewport_target_w = target_width;
  m_last_viewport_target_h = target_height;
  m_last_rendered_viewport_generation = m_viewport_render_generation;
  m_last_rendered_froxel_heatmap = frame_state.shading.froxel_occupancy_heatmap;
  m_last_rendered_vrs_rate_mask = frame_state.shading.vrs_rate_mask;
  m_last_rendered_dof_enabled = frame_state.dof_enabled;
  m_last_rendered_dof_amount = frame_state.dof_amount;
  m_last_rendered_dof_near = frame_state.dof_near_distance;
  m_last_rendered_dof_far_enabled = frame_state.dof_far_enabled;
  m_last_rendered_dof_far_distance = frame_state.dof_far_distance;
  m_last_rendered_dof_far_transition = frame_state.dof_far_transition;
  m_last_rendered_sdfgi_slice_debug = m_sdfgi_slice_debug;
  m_last_rendered_scene_instance = active_scene;
  m_force_viewport_render = false;

  m_current_frame = (m_current_frame + 1) % VulkanSync::k_max_frames_in_flight;
}

}  // namespace Blunder
