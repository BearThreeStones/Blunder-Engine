#include "runtime/function/render/overlay/origins_overlay.h"

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "EASTL/unordered_set.h"

#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/overlay/overlay_resources.h"
#include "runtime/function/render/overlay/overlay_state.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"

namespace Blunder {

void buildSceneOriginCommands(const SceneInstance& scene,
                              EntityId selected_entity,
                              GizmoLineCommandStream& out,
                              uint32_t max_origins) {
  out.clear();
  if (max_origins == 0u) {
    return;
  }
  const glm::vec4 selected_color(1.0f, 0.62f, 0.15f, 1.0f);
  const glm::vec4 normal_color(0.85f, 0.85f, 0.85f, 0.72f);

  eastl::unordered_set<EntityId> seen;
  uint32_t emitted = 0u;
  auto emit_origin = [&](EntityId id) {
    if (emitted >= max_origins || !scene.isActiveInHierarchy(id)) {
      return;
    }
    if (!seen.insert(id).second) {
      return;
    }
    const glm::vec3 pos = glm::vec3(scene.getWorldMatrix(id)[3]);
    const glm::vec4& color =
        (isValid(selected_entity) && id == selected_entity) ? selected_color
                                                            : normal_color;
    out.push(GizmoLineDrawStyle::origin_disc, pos, pos, pos, color, 0.0f);
    ++emitted;
  };

  scene.forEachMeshRenderer(
      [&](EntityId id, const MeshRendererComponent&) { emit_origin(id); });
  scene.forEachCamera(
      [&](EntityId id, const CameraComponent&) { emit_origin(id); });
  scene.forEachLight(
      [&](EntityId id, const LightComponent&) { emit_origin(id); });
}

OriginsOverlay::~OriginsOverlay() { shutdown(); }

void OriginsOverlay::initialize(const OverlayResources& res,
                                SlangCompiler* compiler) {
  m_batch.initialize(res, compiler, res.screen_render_pass, false);
}

void OriginsOverlay::shutdown() { m_batch.shutdown(); }

void OriginsOverlay::begin_sync(OverlayResources& /*res*/,
                                const OverlayState& /*state*/) {
  enabled_ = m_visible;
}

void OriginsOverlay::draw_screen(VkCommandBuffer cmd,
                                 const OverlayState& state) {
  if (!enabled_ || !g_runtime_global_context.m_scene_system) {
    return;
  }
  const SceneInstance* scene =
      g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return;
  }
  EntityId selected = k_invalid_entity_id;
  if (g_runtime_global_context.m_editor_selection &&
      g_runtime_global_context.m_editor_selection->hasSelection()) {
    selected = g_runtime_global_context.m_editor_selection->getSelection();
  }
  buildSceneOriginCommands(*scene, selected, m_batch.stream());
  m_batch.flush(cmd, state, 1.0f);
}

}  // namespace Blunder
