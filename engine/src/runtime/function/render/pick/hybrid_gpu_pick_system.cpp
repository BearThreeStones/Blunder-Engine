#include "runtime/function/render/pick/hybrid_gpu_pick_system.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/editor/viewport_pick_system.h"
#include "runtime/function/render/overlay/overlay_system.h"
#include "runtime/function/render/overlay/pick_overlay.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/render_view.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/viewport_unproject.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/scene/scene_instance.h"

namespace Blunder {

void HybridGpuPickSystem::initialize(VulkanContext* ctx, VulkanAllocator* alloc,
                                     SlangCompiler* compiler,
                                     PickOverlay* pick_overlay) {
  m_context = ctx;
  m_pick_overlay = pick_overlay;
  m_broad_phase.initialize(ctx, alloc, compiler);

  if (m_context == nullptr) {
    return;
  }
}

void HybridGpuPickSystem::shutdown() {
  cancelInFlight();
  m_broad_phase.shutdown();
  m_pick_overlay = nullptr;
  m_context = nullptr;
  m_render_system = nullptr;
}

void HybridGpuPickSystem::resetGpuPass() {
  if (m_context == nullptr) {
    return;
  }
  if (m_gpu_pass.command_buffer != VK_NULL_HANDLE) {
    m_context->freeImmediateCommandBuffer(m_gpu_pass.command_buffer);
    m_gpu_pass.command_buffer = VK_NULL_HANDLE;
  }
  m_gpu_pass.timeline_value = 0;
  m_gpu_pass.active = false;
}

void HybridGpuPickSystem::cancelInFlight() {
  if (m_context != nullptr && m_context->sync() != nullptr &&
      m_gpu_pass.active && m_gpu_pass.timeline_value != 0) {
    m_context->sync()->waitValue(m_gpu_pass.timeline_value, UINT64_MAX);
  }
  resetGpuPass();
  m_request_active = false;
  m_result_ready = false;
  m_active_pass = ActivePickPass::none;
  m_narrow_draws.clear();
  m_sorted_broad_hits.clear();
  m_broad_promoted_hits.clear();
  m_render_system = nullptr;
  m_request_scene_uid = 0;
  m_request_catalog_gen = 0;
}

void HybridGpuPickSystem::requestPick(const float window_x, const float window_y,
                                      const uint16_t modifier_flags,
                                      const PickRequestKind kind,
                                      const RenderView& view,
                                      SceneInstance& scene,
                                      RenderSystem& render_system) {
  if (m_pick_overlay == nullptr || m_context == nullptr) {
    return;
  }

  cancelInFlight();

  m_window_x = window_x;
  m_window_y = window_y;
  m_modifier_flags = modifier_flags;
  m_kind = kind;
  m_request_active = true;
  m_result_ready = false;
  m_render_system = &render_system;
  m_request_scene_uid = scene.instanceUid();
  m_request_catalog_gen = render_system.gpuMeshCatalogGeneration();

  if (!beginPickRequest(view, scene, render_system)) {
    m_request_active = false;
    m_render_system = nullptr;
    m_request_scene_uid = 0;
    m_request_catalog_gen = 0;
    return;
  }

  OverlaySystem* overlay = render_system.getOverlaySystem();
  const VkBuffer instance_buffer = overlay->pickInstances().gpuBuffer();
  const uint32_t instance_count = overlay->pickInstances().gpuInstanceCount();
  if (instance_buffer == VK_NULL_HANDLE || instance_count == 0) {
    m_request_active = false;
    m_render_system = nullptr;
    m_request_scene_uid = 0;
    m_request_catalog_gen = 0;
    return;
  }

  const Ray ray = makeRayFromWindowPosition(glm::vec2(window_x, window_y), view);
  submitBroadPass(ray, instance_buffer, instance_count,
                  &overlay->pickInstancesMutable());
}

bool HybridGpuPickSystem::beginPickRequest(const RenderView& view,
                                           SceneInstance& scene,
                                           RenderSystem& render_system) {
  if (!m_pick_overlay->resolvePickPixel(m_window_x, m_window_y, view, m_pixel_x,
                                        m_pixel_y)) {
    return false;
  }

  OverlaySystem* overlay = render_system.getOverlaySystem();
  if (overlay == nullptr) {
    return false;
  }
  overlay->rebuildPickInstancesIfNeeded(scene, render_system);

  if (overlay->pickInstances().gpuInstanceCount() == 0) {
    return false;
  }

  m_view = view.view;
  m_projection = view.projection;
  return true;
}

void HybridGpuPickSystem::setBroadPassSubmitHookForHeadlessTest(
    BroadPassSubmitHook hook, void* user) {
  m_broad_submit_hook = hook;
  m_broad_submit_user = user;
}

void HybridGpuPickSystem::submitBroadPassForHeadlessTest(
    const Ray& ray, VkBuffer instance_buffer, const uint32_t instance_count,
    PickInstanceBuffer* pick_instances) {
  submitBroadPass(ray, instance_buffer, instance_count, pick_instances);
}

void HybridGpuPickSystem::submitBroadPass(const Ray& ray, VkBuffer instance_buffer,
                                          const uint32_t instance_count,
                                          PickInstanceBuffer* pick_instances) {
  if (m_broad_submit_hook == nullptr &&
      (m_context == nullptr || m_render_system == nullptr)) {
    return;
  }

  resetGpuPass();
  m_active_pass = ActivePickPass::broad;

  if (m_broad_submit_hook != nullptr) {
    m_gpu_pass.timeline_value = m_broad_submit_hook(
        m_broad_submit_user, ray, instance_buffer, instance_count);
  } else {
    m_gpu_pass.command_buffer = m_context->beginImmediateCommands();
    m_broad_phase.recordDispatch(m_gpu_pass.command_buffer, ray, instance_buffer,
                                 instance_count);
    m_gpu_pass.timeline_value = m_context->submitImmediateCommandsNoWait(
        m_gpu_pass.command_buffer);
  }
  if (pick_instances != nullptr && instance_buffer != VK_NULL_HANDLE &&
      instance_count > 0 && m_gpu_pass.timeline_value != 0) {
    pick_instances->notifyGpuReadSubmitted(m_gpu_pass.timeline_value);
  }
  m_gpu_pass.active = true;
}

void HybridGpuPickSystem::submitNarrowPass() {
  if (m_pick_overlay == nullptr || m_context == nullptr ||
      m_render_system == nullptr || m_narrow_draws.empty()) {
    return;
  }

  resetGpuPass();
  m_active_pass = ActivePickPass::narrow;

  m_gpu_pass.command_buffer = m_context->beginImmediateCommands();
  m_pick_overlay->recordPixelPickPass(m_gpu_pass.command_buffer, m_pixel_x,
                                      m_pixel_y, m_narrow_draws, m_view,
                                      m_projection, *m_render_system);
  m_gpu_pass.timeline_value = m_context->submitImmediateCommandsNoWait(
      m_gpu_pass.command_buffer);
  m_gpu_pass.active = true;
}

void HybridGpuPickSystem::finishPickRequest() {
  m_ready_result.kind = m_kind;
  m_ready_result.window_x = m_window_x;
  m_ready_result.window_y = m_window_y;
  m_ready_result.modifier_flags = m_modifier_flags;
  m_ready_result.peel_hits = m_broad_promoted_hits;
  m_ready_result.entity_id =
      m_broad_promoted_hits.empty() ? k_invalid_entity_id
                                    : m_broad_promoted_hits.front();

  m_result_ready = true;
  m_request_active = false;
  m_active_pass = ActivePickPass::none;
  m_render_system = nullptr;
  m_request_scene_uid = 0;
  m_request_catalog_gen = 0;
  resetGpuPass();
}

PickFetchStatus HybridGpuPickSystem::tryFetch(PickResult& out) {
  if (m_result_ready) {
    out = m_ready_result;
    m_result_ready = false;
    return PickFetchStatus::ready;
  }
  if (m_request_active || m_gpu_pass.active) {
    return PickFetchStatus::pending;
  }
  return PickFetchStatus::idle;
}

void HybridGpuPickSystem::poll(SceneInstance& scene,
                               RenderSystem& render_system,
                               ViewportPickSystem& viewport_pick) {
  if (m_context == nullptr || m_pick_overlay == nullptr) {
    return;
  }

  if (m_gpu_pass.active && m_context->sync() != nullptr) {
    if (!m_context->sync()->valueReached(m_gpu_pass.timeline_value)) {
      return;
    }

    m_gpu_pass.active = false;

    // Abort cleanly with a miss if scene identity or GPU mesh catalog changed
    // while this pick pass was in flight (prevents cross-scene hits and UAF).
    if (m_request_scene_uid != scene.instanceUid() ||
        m_request_catalog_gen != render_system.gpuMeshCatalogGeneration()) {
      m_broad_promoted_hits.clear();
      m_narrow_draws.clear();
      finishPickRequest();
      PickResult result{};
      if (tryFetch(result) == PickFetchStatus::ready) {
        viewport_pick.deliverPickResult(result, scene);
      }
      return;
    }

    if (m_active_pass == ActivePickPass::broad) {
      eastl::vector<BroadHit> broad_hits;
      m_broad_phase.readbackHits(broad_hits);
      m_sorted_broad_hits = sortBroadHitsByDistance(eastl::move(broad_hits));
      m_broad_promoted_hits =
          promoteAndDedupeBroadHits(scene, m_sorted_broad_hits);

      if (m_kind == PickRequestKind::piercing_menu) {
        finishPickRequest();
        PickResult result{};
        if (tryFetch(result) == PickFetchStatus::ready) {
          viewport_pick.deliverPickResult(result, scene);
        }
        return;
      }

      if (m_broad_promoted_hits.empty()) {
        finishPickRequest();
        PickResult result{};
        if (tryFetch(result) == PickFetchStatus::ready) {
          viewport_pick.deliverPickResult(result, scene);
        }
        return;
      }

      eastl::vector<EntityId> broad_leaf_ids;
      broad_leaf_ids.reserve(m_sorted_broad_hits.size());
      for (const BroadHit& hit : m_sorted_broad_hits) {
        broad_leaf_ids.push_back(hit.entity_id);
      }
      OverlaySystem* overlay = render_system.getOverlaySystem();
      if (overlay != nullptr) {
        if (!overlay->pickInstances().isSyncedWith(scene, &render_system)) {
          overlay->rebuildPickInstancesIfNeeded(scene, render_system);
        }
        if (!overlay->pickInstances().isSyncedWith(scene, &render_system)) {
          m_broad_promoted_hits.clear();
          m_narrow_draws.clear();
          finishPickRequest();
          PickResult result{};
          if (tryFetch(result) == PickFetchStatus::ready) {
            viewport_pick.deliverPickResult(result, scene);
          }
          return;
        }
        overlay->pickInstances().extractPickDrawsForEntities(broad_leaf_ids,
                                                             m_narrow_draws);
      } else {
        m_narrow_draws.clear();
      }
      if (m_narrow_draws.empty()) {
        finishPickRequest();
        PickResult result{};
        if (tryFetch(result) == PickFetchStatus::ready) {
          viewport_pick.deliverPickResult(result, scene);
        }
        return;
      }

      submitNarrowPass();
      return;
    }

    if (m_active_pass == ActivePickPass::narrow) {
      const PickOverlay::PickSample sample =
          m_pick_overlay->readSubmittedPickSample();
      if (!PickOverlay::isPickSampleMiss(sample.entity_id, sample.depth) &&
          !m_broad_promoted_hits.empty()) {
        (void)sample;
      }

      finishPickRequest();
      PickResult result{};
      if (tryFetch(result) == PickFetchStatus::ready) {
        viewport_pick.deliverPickResult(result, scene);
      }
      return;
    }

    resetGpuPass();
    return;
  }

  if (m_result_ready) {
    PickResult result{};
    if (tryFetch(result) == PickFetchStatus::ready) {
      viewport_pick.deliverPickResult(result, scene);
    }
  }
}

}  // namespace Blunder
