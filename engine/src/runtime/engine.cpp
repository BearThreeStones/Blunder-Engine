#include "runtime/engine.h"

#include <chrono>

#include "runtime/core/base/macro.h"
#include "runtime/core/debug/input_present_trace.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/core/event/application_event.h"
#include "runtime/core/event/key_event.h"
#include "runtime/core/event/mouse_event.h"
#include "runtime/core/layer/layer.h"
#include "runtime/core/layer/layer_stack.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/slint/slint_system.h"
#include "runtime/function/slint/window_pointer_map.h"
#include "runtime/function/ui/ui_host.h"
#include "runtime/platform/input/input_system.h"
#include "runtime/platform/input/gameplay_input.h"

#include <SDL3/SDL_mouse.h>
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/scene_thumbnail/scene_still.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/audio/dogwalk_audio.h"
#include "runtime/function/scene/january_world_look.h"
#include "runtime/function/scene/world_content_tick.h"
#include "runtime/function/scene/playtest_status.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/function/editor/placement_preview_controller.h"
#include "runtime/function/script/dotnet_host.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/core/event/mouse_event.h"
#include "runtime/resource/content_browser/content_browser_system.h"
#include "runtime/resource/asset_registry/asset_registry.h"
#include "runtime/function/editor/editor_scene_edit_system.h"
#include "runtime/project/editor_session_restore.h"
#include "runtime/project/input_replay_runtime.h"
#include "runtime/function/ui/active_scene_display.h"
#include "runtime/function/ui/engine_open_progress.h"
#include "runtime/function/editor/animation_preview_controller.h"
#include "runtime/function/editor/animation_sync_cine_preview_controller.h"
#include "runtime/function/render/transform_edit_viewport_notify.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/lifecycle.h"
#include "runtime/function/script/animation_frame.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/physics/physics_shapecast_trace.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/debug/tracy_instrument.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_gamepad.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <SDL3/SDL_system.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <string>

namespace Blunder {
bool g_is_editor_mode{false};
eastl::unordered_set<eastl::string> g_editor_tick_component_types{};

namespace {

constexpr const char* k_default_startup_scene_path =
    "assets/Scenes/pick_test.scene.asset";

const char* resolveStartupScenePath() {
  const char* env = std::getenv("BLUNDER_STARTUP_SCENE");
  if (env != nullptr && env[0] != '\0') {
    return env;
  }
  return k_default_startup_scene_path;
}

void focusEditorCameraOnActiveScene() {
  if (g_runtime_global_context.m_render_system) {
    g_runtime_global_context.m_render_system->requestSceneCameraFocus();
  }
}

void dumpPlayerProfilerIfRequested() {
  const char* path = std::getenv("BLUNDER_PROFILER_DUMP");
  if (path == nullptr || path[0] == '\0') {
    return;
  }
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  if (timing == nullptr) {
    return;
  }
  const FrameTimingSlot& slot = timing->ring().latest();
  FILE* file = std::fopen(path, "wb");
  if (file == nullptr) {
    return;
  }
  const bool playable =
      slot.fps >= 20.0f || (slot.fps <= 0.0f && slot.cpu_ms > 0.0f &&
                            slot.cpu_ms < 50.0f) ||
      slot.cpu_ms < 50.0f;
  std::fprintf(file,
               "{\"cpu_ms\":%.3f,\"gpu_ms\":%.3f,\"fps\":%.3f,"
               "\"instances\":%u,\"lights\":%u,\"batches\":%u,\"draws\":%u,"
               "\"playable\":%s}\n",
               static_cast<double>(slot.cpu_ms),
               static_cast<double>(slot.gpu_ms),
               static_cast<double>(slot.fps), slot.instance_count,
               slot.light_count, slot.batch_count, slot.draw_count,
               playable ? "true" : "false");
  std::fclose(file);
  LOG_INFO("[BlunderEngine] profiler dump {} cpu_ms={:.2f} fps={:.1f}", path,
           slot.cpu_ms, slot.fps);
}

void activateEditorScene(const eastl::string& virtual_path) {
  if (g_runtime_global_context.isQuitRequested()) {
    return;
  }
  LOG_INFO("[BlunderEngine] activateEditorScene '{}'", virtual_path.c_str());
  if (g_runtime_global_context.m_editor_scene_edit) {
    if (!g_runtime_global_context.m_editor_scene_edit->openScene(virtual_path)) {
      LOG_ERROR("[BlunderEngine] openScene failed for '{}'", virtual_path.c_str());
      return;
    }
  } else if (!g_runtime_global_context.m_scene_system || virtual_path.empty()) {
    return;
  } else {
    const eastl::shared_ptr<SceneInstance> instance =
        g_runtime_global_context.m_scene_system->loadScene(virtual_path);
    if (!instance) {
      LOG_ERROR("[BlunderEngine] failed to load scene '{}'", virtual_path.c_str());
      return;
    }
    g_runtime_global_context.m_scene_system->setActiveInstance(instance.get());
  }

  if (g_runtime_global_context.m_render_system &&
      g_runtime_global_context.m_scene_system) {
    LOG_INFO("[BlunderEngine] syncSceneToRender begin");
    syncSceneToRender(g_runtime_global_context.m_render_system.get(),
                      g_runtime_global_context.m_scene_system->getActiveInstance());
    LOG_INFO("[BlunderEngine] syncSceneToRender done");
  }
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->refreshEditorScenePanels();
  }

  focusEditorCameraOnActiveScene();
  LOG_INFO("[BlunderEngine] activateEditorScene done");
}

}  // namespace

namespace {

#if defined(_WIN32)
bool SDLCALL win32ModalResizeMessageHook(void* userdata, MSG* msg) {
  if (userdata == nullptr || msg == nullptr) {
    return true;
  }
  auto* engine = static_cast<BlunderEngine*>(userdata);
  switch (msg->message) {
    case WM_ENTERSIZEMOVE:
      engine->onWin32ModalResizeBegin();
      break;
    case WM_EXITSIZEMOVE:
      engine->onWin32ModalResizeEnd();
      break;
    case WM_SIZING:
      if (g_runtime_global_context.m_slint_system) {
        g_runtime_global_context.m_slint_system->noteWin32SizingTick();
      }
      break;
    case WM_SIZE: {
      if (msg->wParam == SIZE_MINIMIZED ||
          !g_runtime_global_context.m_slint_system) {
        break;
      }
      int client_w = static_cast<int>(LOWORD(msg->lParam));
      int client_h = static_cast<int>(HIWORD(msg->lParam));
      if (g_runtime_global_context.m_window_system) {
        void* hwnd = g_runtime_global_context.m_window_system->getNativeWin32Hwnd();
        if (hwnd != nullptr) {
          RECT client_rect{};
          if (GetClientRect(static_cast<HWND>(hwnd), &client_rect)) {
            const int rect_w =
                static_cast<int>(client_rect.right - client_rect.left);
            const int rect_h =
                static_cast<int>(client_rect.bottom - client_rect.top);
            if (rect_w > 0) {
              client_w = eastl::max(client_w, rect_w);
            }
            if (rect_h > 0) {
              client_h = eastl::max(client_h, rect_h);
            }
          }
        }
        if (client_w <= 0 || client_h <= 0) {
          const eastl::array<int, 2> px =
              g_runtime_global_context.m_window_system->getDrawableSize();
          client_w = px[0];
          client_h = px[1];
        }
      }
      g_runtime_global_context.m_slint_system->notifyWin32ClientAreaChanged(
          static_cast<uintptr_t>(msg->wParam), client_w, client_h);
      break;
    }
    default:
      break;
  }
  return true;
}
#endif

}  // namespace

void BlunderEngine::onWin32ModalResizeBegin() {
  if (g_runtime_global_context.m_window_system) {
    g_runtime_global_context.m_window_system->setWin32ModalSizeLoopActive(true);
  }
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->setWin32SizeModalActive(true);
  }
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->notifyWindowResizeActivity();
  }
}

void BlunderEngine::onWin32ModalResizeEnd() {
  if (g_runtime_global_context.m_window_system) {
    g_runtime_global_context.m_window_system->setWin32ModalSizeLoopActive(false);
  }
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->setWin32SizeModalActive(false);
  }
  m_pending_finalize_window_resize = true;
}

void BlunderEngine::finalizePendingWindowResize() {
  if (!m_pending_finalize_window_resize) {
    return;
  }
  m_pending_finalize_window_resize = false;

  SlintSystem* slint = g_runtime_global_context.m_slint_system.get();
  if (slint) {
    // Layout commit only; keep resize cooldown so rendererTick/composite stay
    // deferred for subsequent frames (avoids one mega-stall frame on release).
    slint->finishLiveResizeModal();
    slint->applyPendingViewportInvalidate();
  }
}

void BlunderEngine::processSdlEvent(const SDL_Event& event) {
  WindowSystem* window_system = g_runtime_global_context.m_window_system.get();
  SlintSystem* slint_system = g_runtime_global_context.m_slint_system.get();
  if (!window_system) {
    return;
  }
  const bool route_to_layers =
      slint_system == nullptr || slint_system->shouldRouteMouseToInputLayers(event);
  window_system->dispatchApplicationEvent(event, route_to_layers);
}

void BlunderEngine::startEngine(const std::filesystem::path& project_root,
                                EngineHostMode host_mode) {
  startEngine(project_root, host_mode, {}, false);
}

void BlunderEngine::startEngine(const std::filesystem::path& project_root,
                                EngineHostMode host_mode,
                                const eastl::string& play_scene, bool headless,
                                int window_width, int window_height) {
  g_runtime_global_context.startSystems(project_root, host_mode, play_scene,
                                        headless, window_width, window_height);
  if (g_runtime_global_context.isQuitRequested()) {
    LOG_INFO("engine start aborted (window closed during Startup cover)");
    return;
  }

  if (g_runtime_global_context.m_window_system) {
    g_runtime_global_context.m_window_system->setEventCallback(
        [](Event& e) { onEvent(e); });
  }

#if defined(_WIN32)
  if (g_runtime_global_context.m_window_system) {
    SDL_SetWindowsMessageHook(win32ModalResizeMessageHook, this);
    LOG_INFO("[BlunderEngine] Win32 modal resize message hook installed");
  }
#endif

  LOG_INFO("engine start");
}

void BlunderEngine::onEvent(Event& e) {
  // Propagate to layers in reverse order (overlays first)
  // This allows overlays to consume events before game layers
  auto& layer_stack = g_runtime_global_context.m_layer_stack;
  for (auto it = layer_stack->rbegin(); it != layer_stack->rend(); ++it) {
    if (e.handled) break;
    (*it)->onEvent(e);
  }

  // ViewportInputLayer on the LayerStack forwards to RenderSystem.

  // Engine-level event handling
  EventDispatcher dispatcher(e);

  dispatcher.dispatch<WindowCloseEvent>([](WindowCloseEvent& event) {
    LOG_INFO("[Event] Window close requested");
    return true;
  });

  dispatcher.dispatch<KeyPressedEvent>([](KeyPressedEvent& event) {
    if (!event.isRepeat() && event.isCtrlDown() &&
        event.getKeyCode() == SDLK_S &&
        g_runtime_global_context.m_editor_scene_edit) {
      g_runtime_global_context.m_editor_scene_edit->saveActiveScene();
      return true;
    }
    return false;
  });

  dispatcher.dispatch<MouseButtonReleasedEvent>(
      [](MouseButtonReleasedEvent& event) {
        if (event.getMouseButton() != SDL_BUTTON_LEFT ||
            !g_runtime_global_context.m_slint_system) {
          return false;
        }
        if (!event.hasMousePosition()) {
          return false;
        }
        g_runtime_global_context.m_slint_system->trySelectContentBrowserTreeFolder(
            event.getX(), event.getY());
        return false;
      });
}

void BlunderEngine::shutdownEngine() {
  LOG_INFO("engine shutdown");
#if defined(_WIN32)
  SDL_SetWindowsMessageHook(nullptr, nullptr);
#endif

  g_runtime_global_context.shutdownSystems();
}

void BlunderEngine::initialize(const eastl::string& play_scene,
                               bool use_startup_scene_when_empty) {
  if (!g_runtime_global_context.m_asset_manager ||
      !g_runtime_global_context.m_render_system) {
    LOG_WARN("[BlunderEngine] initialize skipped startup asset verification because required systems are unavailable");
    engineOpenProgressDismiss();
    return;
  }

  if (g_runtime_global_context.m_content_browser &&
      g_runtime_global_context.hostMode() != EngineHostMode::Player &&
      !g_runtime_global_context.isHeadless()) {
    // Index + thumbs after the Live scene is up. Scanning Resources/ and
    // enqueueing every missing glTF/scene thumb used to stall SE-world open
    // (renderSceneAsset instantiates the forest; mesh thumbs parse glTFs).
    m_content_browser_refresh_pending = true;
    LOG_INFO("[BlunderEngine] defer content-browser refresh until first tick");
  } else if (g_runtime_global_context.isHeadless()) {
    LOG_INFO("[BlunderEngine] skip content-browser refresh (headless)");
  }

  if (g_runtime_global_context.m_scene_system) {
    eastl::string scene_path = play_scene;
    if (scene_path.empty() &&
        hostMountsEditorShell(g_runtime_global_context.hostMode(),
                              g_runtime_global_context.isHeadless())) {
      eastl::string remembered_guid;
      eastl::string guid_path;
      if (g_runtime_global_context.m_file_system) {
        EditorSessionRestoreRecord record;
        if (loadProjectEditorSessionRestore(*g_runtime_global_context.m_file_system,
                                            record)) {
          remembered_guid = record.last_live_guid;
          guid_path = resolveGuidToScenePath(
              g_runtime_global_context.m_asset_registry.get(), remembered_guid);
        }
      }
      eastl::string env_startup;
      if (const char* env = std::getenv("BLUNDER_STARTUP_SCENE");
          env != nullptr && env[0] != '\0') {
        env_startup = env;
      }
      eastl::string se_world;
      if (g_runtime_global_context.m_file_system) {
        se_world = projectSeWorldScenePathIfExists(
            *g_runtime_global_context.m_file_system);
      }
      scene_path = resolveWindowedLiveScenePath(
          {}, remembered_guid, guid_path, env_startup, k_default_startup_scene_path,
          se_world);
    } else if (scene_path.empty() && use_startup_scene_when_empty) {
      scene_path = resolveStartupScenePath();
    }
    if (!scene_path.empty()) {
      activateEditorScene(scene_path);
    }
    if (g_runtime_global_context.isQuitRequested()) {
      return;
    }
    if (engineOpenProgressIsVisible()) {
      engineOpenProgressCompleteOpeningScene();
    }
    if (SceneInstance* active =
            g_runtime_global_context.m_scene_system->getActiveInstance()) {
      LOG_INFO("[BlunderEngine] active scene '{}' (entities={})",
               active->getSourcePath().c_str(), active->getEntityCount());
    }
  }

  if (engineOpenProgressIsVisible() && m_content_browser_refresh_pending &&
      g_runtime_global_context.m_content_browser) {
    m_content_browser_refresh_pending = false;
    const ContentBrowserRefreshStats stats =
        g_runtime_global_context.m_content_browser->refresh();
    LOG_INFO(
        "[BlunderEngine] content index: {} entries (thumbnails: {} generated, "
        "{} cached, {} skipped, {} failed)",
        stats.entry_count, stats.thumbnails_generated, stats.thumbnails_cached,
        stats.thumbnails_skipped, stats.thumbnails_failed);
    if (g_runtime_global_context.m_ui_host) {
      g_runtime_global_context.m_ui_host->panels().markDirty(
          EditorPanelDirty::content_browser);
    }
    if (g_runtime_global_context.m_slint_system) {
      g_runtime_global_context.m_slint_system->syncContentBrowser();
    }
  }
  if (engineOpenProgressIsVisible()) {
    engineOpenProgressCompleteIndexing();
  }
}
void BlunderEngine::clear() {}

void BlunderEngine::pushLayer(Layer* layer) {
  g_runtime_global_context.m_layer_stack->pushLayer(layer);
  layer->onAttach();
}

void BlunderEngine::pushOverlay(Layer* overlay) {
  g_runtime_global_context.m_layer_stack->pushOverlay(overlay);
  overlay->onAttach();
}

void BlunderEngine::preparePlayerFirstFrames() {
  if (m_player_first_frames_ready) {
    return;
  }
  m_player_first_frames_ready = true;
  if (g_runtime_global_context.hostMode() != EngineHostMode::Player) {
    return;
  }

  RenderSystem* render = g_runtime_global_context.m_render_system.get();
  SceneInstance* scene = nullptr;
  if (g_runtime_global_context.m_scene_system) {
    scene = g_runtime_global_context.m_scene_system->getActiveInstance();
  }
  uint32_t uploaded = 0;
  if (render != nullptr) {
    uploaded = render->drainGpuMeshUploads(scene);
  }
  LOG_INFO(
      "[BlunderEngine] player drained {} GpuMeshes before first timed frame",
      uploaded);

  // Uncounted ticks absorb physics world build, February content, offscreen
  // resize hysteresis, and the first GPU-driven pack of the now-complete set.
  m_count_player_smoke = false;
  for (int i = 0; i < 3; ++i) {
    (void)tickOneFrame(1.0f / 60.0f);
  }
  if (render != nullptr) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(15);
    while (render->textureUploadInFlightCount() > 0u &&
           std::chrono::steady_clock::now() < deadline) {
      render->pumpTextureLoader();
      SDL_PumpEvents();
    }
    for (int i = 0; i < 4; ++i) {
      render->pumpTextureLoader();
    }
    render->invalidateMeshDrawListSync();
    // One more tick so bindless identity packs once with resident textures.
    (void)tickOneFrame(1.0f / 60.0f);
  }
  m_count_player_smoke = true;
  m_player_smoke_frames = 0;
  m_frame_count = 0;
  m_average_duration = 0.f;
  m_fps = 0;
  m_frame_timer.reset();
}

void BlunderEngine::run() {
  eastl::shared_ptr<WindowSystem> window_system =
      g_runtime_global_context.m_window_system;
  if (!g_runtime_global_context.isHeadless()) {
    ASSERT(window_system);
  }

  preparePlayerFirstFrames();
  m_frame_timer.reset();

  while (true) {
    if (g_runtime_global_context.isQuitRequested()) {
      break;
    }
    if (window_system && window_system->shouldClose()) {
      break;
    }
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      processSdlEvent(event);
    }
    const float delta_time = calculateDeltaTime();
    if (!tickOneFrame(delta_time)) {
      break;
    }
  }
}

float BlunderEngine::calculateDeltaTime() { return m_frame_timer.tick(); }

namespace {
void pollGameplayPad(float& out_x, float& out_y, bool& out_active) {
  out_x = 0.f;
  out_y = 0.f;
  out_active = false;
  static bool s_gamepad_init_tried = false;
  if (!s_gamepad_init_tried) {
    s_gamepad_init_tried = true;
    if ((SDL_WasInit(SDL_INIT_GAMEPAD) & SDL_INIT_GAMEPAD) == 0) {
      (void)SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    }
  }
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  if (ids == nullptr || count <= 0) {
    if (ids != nullptr) {
      SDL_free(ids);
    }
    return;
  }
  static SDL_Gamepad* pad = nullptr;
  static SDL_JoystickID opened = 0;
  if (pad == nullptr || opened != ids[0]) {
    if (pad != nullptr) {
      SDL_CloseGamepad(pad);
      pad = nullptr;
    }
    pad = SDL_OpenGamepad(ids[0]);
    opened = ids[0];
  }
  SDL_free(ids);
  if (pad == nullptr) {
    return;
  }
  out_x = static_cast<float>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX)) /
          32767.f;
  out_y = static_cast<float>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)) /
          32767.f;
  out_active = (out_x * out_x + out_y * out_y) > (0.2f * 0.2f);
}
}  // namespace

bool BlunderEngine::tickOneFrame(float delta_time) {
  ZoneScoped;
  setCharacterControllerFrameDt(delta_time);
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  if (timing != nullptr) {
    timing->beginTick(delta_time);
  }

  {
  CpuZoneScope tick_zone(timing, "tick");

  InputPresentPhaseTrace phases("frame-phases");
  PhysicsFrameTrace::current().reset();
  BehaviourFrameTrace::current().reset();
  finalizePendingWindowResize();

  g_runtime_global_context.m_memory_system.beginFrame();

  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->beginContentBrowserInputFrame();
  }

  SlintSystem* slint_system = g_runtime_global_context.m_slint_system.get();

  // Layout/viewport cooldown is updated in beginFrame — evaluate defer after that
  // so rendererTick does not run on the same frame the dock splitter resizes the viewport.
  if (slint_system) {
    slint_system->setShellDeltaTime(delta_time);
    slint_system->beginFrame();
    slint_system->applyPendingViewportInvalidate();
  }
  phases.mark("beginMs");

  const bool defer_heavy =
      slint_system != nullptr && slint_system->shouldDeferHeavyFrameWork();
  phases.flag("defer", defer_heavy ? 1 : 0);

  static bool s_was_defer_heavy = false;
  if (s_was_defer_heavy && !defer_heavy && slint_system) {
    slint_system->applyPendingViewportInvalidate();
  }
  s_was_defer_heavy = defer_heavy;

  if (!defer_heavy) {
    const bool tick_content_browser = !g_runtime_global_context.isHeadless();
    if (tick_content_browser && m_content_browser_refresh_pending &&
        g_runtime_global_context.m_content_browser) {
      m_content_browser_refresh_pending = false;
      const ContentBrowserRefreshStats stats =
          g_runtime_global_context.m_content_browser->refresh();
      LOG_INFO(
          "[BlunderEngine] content index: {} entries (thumbnails: {} generated, "
          "{} cached, {} skipped, {} failed)",
          stats.entry_count, stats.thumbnails_generated, stats.thumbnails_cached,
          stats.thumbnails_skipped, stats.thumbnails_failed);
      if (g_runtime_global_context.m_ui_host) {
        g_runtime_global_context.m_ui_host->panels().markDirty(
            EditorPanelDirty::content_browser);
      }
      if (slint_system) {
        slint_system->syncContentBrowser();
      }
    }
    if (g_runtime_global_context.m_asset_manager) {
      // 2/frame * ~10k leftover hydrates is minutes of checker. Sidecar bind
      // is cheap; drain the queue in one tick after first present.
      const size_t hydrated =
          g_runtime_global_context.m_asset_manager->tickDeferredGltfMaterials(
              ~0u);
      if (hydrated > 0) {
        if (SceneSystem* scenes = g_runtime_global_context.m_scene_system.get()) {
          if (SceneInstance* active = scenes->getActiveInstance()) {
            active->rebindMeshRendererMaterialsFromMeshes();
          }
        }
        // GPU-driven pack is sticky while scene_static: identity is not
        // rehashed, so hydrate after the first pack used to leave chrome/BLEND
        // on the instance SSBO. Bust the fingerprint, not only the present.
        if (RenderSystem* render = g_runtime_global_context.m_render_system.get()) {
          render->bumpGpuDrivenDrawGeneration();
          render->invalidateGpuDrivenOcclusion();
          render->requestViewportRedraw();
        }
      }
    }
    if (tick_content_browser && slint_system &&
        slint_system->consumeContentBrowserButtonRefresh() &&
        g_runtime_global_context.m_content_browser) {
      g_runtime_global_context.m_content_browser->refresh();
      slint_system->syncContentBrowser();
    }
    if (tick_content_browser && g_runtime_global_context.m_content_browser &&
        g_runtime_global_context.m_content_browser->tickFileWatch()) {
      g_runtime_global_context.m_content_browser->refresh();
      if (slint_system) {
        slint_system->syncContentBrowser();
      }
    }
    if (tick_content_browser && g_runtime_global_context.m_content_browser &&
        slint_system &&
        g_runtime_global_context.m_content_browser
            ->hasPendingDetectionPrompt()) {
      const int count = static_cast<int>(
          g_runtime_global_context.m_content_browser->pendingDetectionGuids()
              .size());
      slint_system->showDetectionReimportDialog(count);
    }

    if (tick_content_browser && g_runtime_global_context.m_content_browser &&
        g_runtime_global_context.m_content_browser->tickThumbnailQueue()) {
      if (slint_system) {
        slint_system->syncContentBrowser();
      }
    }

    g_runtime_global_context.m_input_system->tick();

    {
      GameplayInputKeys keys{};
      keys.player_host =
          g_runtime_global_context.hostMode() == EngineHostMode::Player;
      keys.paused = g_runtime_global_context.isPlayPaused();
      keys.focused = false;
      const bool replay_active =
          keys.player_host && m_input_replay != nullptr &&
          m_input_replay->isActive() && m_count_player_smoke;
      ReplayFrameInput replay_input{};
      if (replay_active) {
        m_input_replay->beginFrame(
            delta_time, this, g_runtime_global_context.m_window_system.get(),
            g_runtime_global_context.isHeadless(), replay_input);
        keys = replay_input.keys;
      }
      int key_count = 0;
      const bool* kb = replay_active ? nullptr : SDL_GetKeyboardState(&key_count);
      if (!replay_active && g_runtime_global_context.m_window_system) {
        if (keys.player_host) {
          g_runtime_global_context.m_window_system->pumpStartupForeground();
        }
        keys.focused =
            g_runtime_global_context.m_window_system->hasInputFocus();
      }
      if (!replay_active && kb != nullptr) {
        keys.w = kb[SDL_SCANCODE_W];
        keys.a = kb[SDL_SCANCODE_A];
        keys.s = kb[SDL_SCANCODE_S];
        keys.d = kb[SDL_SCANCODE_D];
        keys.up = kb[SDL_SCANCODE_UP];
        keys.left = kb[SDL_SCANCODE_LEFT];
        keys.down = kb[SDL_SCANCODE_DOWN];
        keys.right = kb[SDL_SCANCODE_RIGHT];
        keys.space = kb[SDL_SCANCODE_SPACE];
      }
#if defined(_WIN32)
      // SDL keyboard state tracks the focused window. Poll OS keys in
      // engine_player even when the editor still has focus (Play / project
      // manager). Editor process does not enter this branch (player_host false).
      if (keys.player_host && !replay_active) {
        auto async_down = [](int vk) -> bool {
          return (GetAsyncKeyState(vk) & 0x8000) != 0;
        };
        keys.w = keys.w || async_down('W');
        keys.a = keys.a || async_down('A');
        keys.s = keys.s || async_down('S');
        keys.d = keys.d || async_down('D');
        keys.up = keys.up || async_down(VK_UP);
        keys.left = keys.left || async_down(VK_LEFT);
        keys.down = keys.down || async_down(VK_DOWN);
        keys.right = keys.right || async_down(VK_RIGHT);
        keys.space = keys.space || async_down(VK_SPACE);
      }
#endif
      float cursor_x = replay_active ? replay_input.cursor_x : 0.0f;
      float cursor_y = replay_active ? replay_input.cursor_y : 0.0f;
      bool cursor_in_client = replay_active;
      if (keys.player_host && !replay_active) {
        const SDL_MouseButtonFlags buttons = SDL_GetMouseState(&cursor_x, &cursor_y);
        keys.mouse_left = (buttons & SDL_BUTTON_LMASK) != 0;
#if defined(_WIN32)
        keys.mouse_left =
            keys.mouse_left || ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
        if (g_runtime_global_context.m_window_system) {
          HWND hwnd = static_cast<HWND>(
              g_runtime_global_context.m_window_system->getNativeWin32Hwnd());
          if (hwnd != nullptr) {
            POINT pt{};
            RECT rc{};
            if (GetCursorPos(&pt) && GetClientRect(hwnd, &rc)) {
              POINT client_pt = pt;
              if (ScreenToClient(hwnd, &client_pt)) {
                cursor_in_client = PtInRect(&rc, client_pt) != 0;
                const eastl::array<float, 2> mapped = mapWindowPointerToLogical(
                    g_runtime_global_context.m_window_system.get(),
                    static_cast<float>(client_pt.x),
                    static_cast<float>(client_pt.y));
                cursor_x = mapped[0];
                cursor_y = mapped[1];
              }
            }
          }
        }
#endif
      }
      const GameplayInputSnapshot snap = gameplayInputState().sample(keys);
      if (keys.player_host) {
        float mouse_dx = replay_active ? replay_input.mouse_dx : 0.0f;
        float mouse_dy = replay_active ? replay_input.mouse_dy : 0.0f;
        if (!replay_active) {
          // Relative deltas only. Never call SDL_SetWindowRelativeMouseMode,
          // ClipCursor, or SetCapture.
          SDL_GetRelativeMouseState(&mouse_dx, &mouse_dy);
#if defined(_WIN32)
          {
            static bool s_have_cursor_pt = false;
            static POINT s_prev_cursor_pt{};
            const bool active_gameplay =
                keys.focused && !keys.paused &&
                !GameShell::instance().gameplayPaused();
            POINT cur_pt{};
            if (!active_gameplay) {
              s_have_cursor_pt = false;
              mouse_dx = 0.0f;
              mouse_dy = 0.0f;
            } else if (GetCursorPos(&cur_pt)) {
              if (!s_have_cursor_pt) {
                mouse_dx = 0.0f;
                mouse_dy = 0.0f;
              } else if ((keys.focused || cursor_in_client) &&
                         mouse_dx == 0.0f && mouse_dy == 0.0f) {
                mouse_dx = static_cast<float>(cur_pt.x - s_prev_cursor_pt.x);
                mouse_dy = static_cast<float>(cur_pt.y - s_prev_cursor_pt.y);
              }
              s_prev_cursor_pt = cur_pt;
              s_have_cursor_pt = true;
            }
          }
#endif
        }
        gameplayInputState().setMouseDelta(mouse_dx, mouse_dy);
        float pad_x = 0.0f;
        float pad_y = 0.0f;
        bool pad_active = false;
        if (!replay_active) {
          pollGameplayPad(pad_x, pad_y, pad_active);
        }
        gameplayInputState().setPad(pad_x, pad_y, pad_active);
      } else {
        gameplayInputState().setMouseDelta(0.0f, 0.0f);
        gameplayInputState().setPad(0.0f, 0.0f, false);
      }
      if (keys.player_host) {
        uint32_t window_w = replay_active ? replay_input.viewport_w : 1u;
        uint32_t window_h = replay_active ? replay_input.viewport_h : 1u;
        if (!replay_active && g_runtime_global_context.m_window_system) {
          eastl::array<int, 2> size =
              g_runtime_global_context.m_window_system->getLogicalWindowSize();
          if (size[0] <= 0 || size[1] <= 0) {
            size = g_runtime_global_context.m_window_system->getWindowSize();
          }
          window_w = static_cast<uint32_t>(size[0] > 0 ? size[0] : 1);
          window_h = static_cast<uint32_t>(size[1] > 0 ? size[1] : 1);
        }
        static bool s_esc_was_down = false;
        bool esc_down = false;
        if (replay_active) {
          esc_down = replay_input.esc_down;
        } else {
          esc_down = kb != nullptr && kb[SDL_SCANCODE_ESCAPE];
#if defined(_WIN32)
          esc_down = esc_down || ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0);
#endif
        }
        bool esc_pressed = esc_down && !s_esc_was_down;
        s_esc_was_down = esc_down;
        if (esc_pressed && slint_system != nullptr &&
            slint_system->dismissOpenOptionPopup()) {
          esc_pressed = false;
        }
        GameShell::instance().tick(delta_time, true, esc_pressed, snap.move_x,
                                   snap.move_y, cursor_x, cursor_y, window_w,
                                   window_h);
      }
      if (keys.player_host) {
        static int s_move_diag_frames = 0;
        static int s_move_diag_enabled = -1;
        if (s_move_diag_enabled < 0) {
          const char* env = std::getenv("BLUNDER_GAMEPLAY_MOVE_DIAG");
          s_move_diag_enabled =
              (env != nullptr && env[0] != '\0' && env[0] != '0') ? 1 : 0;
        }
        if (s_move_diag_enabled == 1 && s_move_diag_frames < 120000) {
          ++s_move_diag_frames;
          const char* path_env = std::getenv("BLUNDER_GAMEPLAY_MOVE_DIAG_PATH");
          const char* path =
              (path_env != nullptr && path_env[0] != '\0')
                  ? path_env
                  : "gameplay-move-diag.ndjson";
          static FILE* diag = nullptr;
          static bool diag_opened = false;
          if (!diag_opened) {
            diag_opened = true;
            diag = std::fopen(path, "ab");
          }
          if (diag != nullptr) {
            std::fprintf(
                diag,
                "{\"f\":%d,\"focused\":%s,\"paused\":%s,"
                "\"mx\":%.4f,\"my\":%.4f,\"jump\":%s,"
                "\"w\":%d,\"a\":%d,\"s\":%d,\"d\":%d}\n",
                s_move_diag_frames, keys.focused ? "true" : "false",
                keys.paused ? "true" : "false", snap.move_x, snap.move_y,
                snap.jump_pressed ? "true" : "false", keys.w ? 1 : 0,
                keys.a ? 1 : 0, keys.s ? 1 : 0, keys.d ? 1 : 0);
            if ((s_move_diag_frames % 30) == 0) {
              std::fflush(diag);
            }
          }
        }
        if (g_runtime_global_context.m_scene_system) {
          if (SceneInstance* playtest_scene =
                  g_runtime_global_context.m_scene_system->getActiveInstance()) {
            pollPlaytestHotkeys(*playtest_scene, keys.focused);
          }
        }
      }
    }
    phases.mark("inputMs");

    for (Layer* layer : *g_runtime_global_context.m_layer_stack) {
      layer->onUpdate(delta_time);
    }
    phases.mark("layersMs");

    if (g_runtime_global_context.m_scene_system) {
      const auto scene_tick1_t0 = std::chrono::steady_clock::now();
      g_runtime_global_context.m_scene_system->tick(delta_time);
      phases.set("sceneTick1Ms",
                 std::chrono::duration<double, std::milli>(
                     std::chrono::steady_clock::now() - scene_tick1_t0)
                     .count());
      if (g_runtime_global_context.hostMode() == EngineHostMode::Editor &&
          g_runtime_global_context.m_animation_preview) {
        // Hitch / layout-defer frames report multi-second dt; a 0.5s idle clip
        // would otherwise pause on the first real tick (non-looping preview).
        constexpr float k_max_preview_dt = 1.0f / 15.0f;
        const float preview_dt =
            delta_time > k_max_preview_dt ? k_max_preview_dt : delta_time;
        AnimationPreviewController* anim_preview =
            g_runtime_global_context.m_animation_preview.get();
        const bool preview_was_playing = anim_preview->isPlaying();
        anim_preview->tick(preview_dt);
        // Edit-mode viewport skips Vulkan when the camera is idle. Preview pose
        // still advances; without a dirty mark the last presented frame freezes.
        if (preview_was_playing || anim_preview->isPlaying()) {
          notifyViewportAfterAnimationPreviewFrame(
              g_runtime_global_context.m_render_system.get(),
              g_runtime_global_context.m_slint_system.get());
          if (g_runtime_global_context.m_slint_system) {
            g_runtime_global_context.m_slint_system
                ->syncAnimationWindowPlaybackClock();
          }
        }
      }
      if (g_runtime_global_context.hostMode() == EngineHostMode::Editor &&
          g_runtime_global_context.m_animation_sync_cine_preview) {
        AnimationSyncCinePreviewController* cine_preview =
            g_runtime_global_context.m_animation_sync_cine_preview.get();
        cine_preview->tick(delta_time);
        if (cine_preview->isPlaying()) {
          notifyViewportAfterAnimationPreviewFrame(
              g_runtime_global_context.m_render_system.get(),
              g_runtime_global_context.m_slint_system.get());
        }
      }
    }
    phases.mark("sceneTickMs");

    {
      const auto physics_tick_t0 = std::chrono::steady_clock::now();
      if (g_runtime_global_context.m_physics_manager &&
          g_runtime_global_context.m_scene_system) {
        SceneInstance* physics_scene =
            g_runtime_global_context.m_scene_system->getActiveInstance();
        if (physics_scene != nullptr) {
          g_runtime_global_context.m_physics_manager->ensureWorld(*physics_scene);
        }
        const bool play_host =
            g_runtime_global_context.hostMode() == EngineHostMode::Player;
        g_runtime_global_context.m_physics_manager->tick(
            delta_time, play_host, g_runtime_global_context.isPlayPaused());
      }
      phases.set("physicsTickMs",
                 std::chrono::duration<double, std::milli>(
                     std::chrono::steady_clock::now() - physics_tick_t0)
                     .count());
    }
    phases.mark("physicsMs");

    // Drive Behaviour Ready/Tick when CoreCLR ScriptHost is running.
    // Ready is once-per-peer (BehaviourSlot::ready_invoked). Pause skips Tick.
    {
      const auto behaviour_t0 = std::chrono::steady_clock::now();
      if (g_runtime_global_context.m_dotnet_host &&
          g_runtime_global_context.m_dotnet_host->isRunning()) {
        struct TickArgs {
          float dt;
          bool paused;
          bool visual_anims;
        } tick_args{
            delta_time, g_runtime_global_context.isPlayPaused(),
            g_runtime_global_context.hostMode() == EngineHostMode::Player &&
                GameShell::instance().visualAnimationsActive()};
        ShapecastTrace::beginBehaviourTick();
        ObjectDB::forEach(
            [](Object* object, void* user) {
              const auto* args = static_cast<const TickArgs*>(user);
              BehaviourFrameTrace& behaviour = BehaviourFrameTrace::current();
              ++behaviour.objects_visited;
              const auto walk_t0 = std::chrono::steady_clock::now();
              if (object != nullptr && object->hasEntity() &&
                  g_runtime_global_context.m_scene_system) {
                SceneInstance* scene =
                    g_runtime_global_context.m_scene_system->getActiveInstance();
                if (scene != nullptr &&
                    !scene->isActiveInHierarchy(object->getEntityId())) {
                  behaviour.walk_ms +=
                      std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - walk_t0)
                          .count();
                  return;
                }
              }
              behaviour.walk_ms += std::chrono::duration<double, std::milli>(
                                       std::chrono::steady_clock::now() - walk_t0)
                                       .count();
              ++behaviour.objects_ticked;
              tickObjectAnimationPlayFrame(object, args->dt, args->paused,
                                           args->visual_anims);
            },
            &tick_args);
        ShapecastTrace::emitBehaviourTick();
      }
      phases.set("behaviourMs",
                 std::chrono::duration<double, std::milli>(
                     std::chrono::steady_clock::now() - behaviour_t0)
                     .count());
      {
        const BehaviourFrameTrace& behaviour = BehaviourFrameTrace::current();
        phases.set("behaviourWalkMs", behaviour.walk_ms);
        phases.set("behaviourTickMs", behaviour.tick_ms);
        phases.set("behaviourAnimMs", behaviour.anim_ms);
        phases.set("animEvalMs", behaviour.anim_eval_ms);
        phases.set("animSampleMs", behaviour.anim_sample_ms);
        phases.set("animSampleFindBoneMs", behaviour.anim_sample_find_bone_ms);
        phases.flag("animSampleFindBoneN",
                    static_cast<int>(behaviour.anim_sample_find_bone_n));
        phases.set("animModifierMs", behaviour.anim_modifier_ms);
        phases.set("animRebuildMs", behaviour.anim_rebuild_ms);
        phases.set("animRebuildResizeMs", behaviour.anim_rebuild_resize_ms);
        phases.set("animRebuildGlobalMs", behaviour.anim_rebuild_global_ms);
        phases.set("animRebuildPaletteMs", behaviour.anim_rebuild_palette_ms);
        phases.set("animRebuildLocalMs", behaviour.anim_rebuild_local_ms);
        phases.set("animRebuildParentMs", behaviour.anim_rebuild_parent_ms);
        phases.set("animPoseAppliedMs", behaviour.anim_pose_applied_ms);
        phases.flag("animRebuildBones",
                    static_cast<int>(behaviour.anim_rebuild_bones));
        phases.flag("animRebuildGlobalCalls",
                    static_cast<int>(behaviour.anim_rebuild_global_calls));
        phases.flag("behaviourObjects",
                    static_cast<int>(behaviour.objects_visited));
        phases.flag("behaviourTicked",
                    static_cast<int>(behaviour.objects_ticked));
        phases.flag("bhN", static_cast<int>(behaviour.call_count));
        for (uint32_t i = 0; i < behaviour.call_count && i < 8; ++i) {
          char key[16];
          std::snprintf(key, sizeof(key), "bh%u", i);
          phases.setStr(key, behaviour.calls[i].name);
          std::snprintf(key, sizeof(key), "bh%uMs", i);
          phases.set(key, behaviour.calls[i].ms);
          std::snprintf(key, sizeof(key), "bh%uN", i);
          phases.flag(key, static_cast<int>(behaviour.calls[i].count));
        }
      }
    }
    phases.mark("behaviourMs");

    // Player host ticks DogWalk C# (camera, leash, walk) after Behaviour TRS.
    // Editor Play keeps fly.
    if (g_runtime_global_context.m_scene_system) {
      if (SceneInstance* follow_scene =
              g_runtime_global_context.m_scene_system->getActiveInstance()) {
        const bool player_host =
            g_runtime_global_context.hostMode() == EngineHostMode::Player;
        if (player_host && g_runtime_global_context.m_dotnet_host &&
            g_runtime_global_context.m_dotnet_host->isRunning()) {
          g_runtime_global_context.m_dotnet_host->tickGameplay(
              delta_time, g_runtime_global_context.isPlayPaused());
        }
        phases.mark("followMs");
        tickJanuaryWorldLook(*follow_scene, delta_time,
                             g_runtime_global_context.isPlayPaused());
        phases.mark("januaryMs");
        tickWorldContent(*follow_scene, delta_time,
                         g_runtime_global_context.isPlayPaused());
        phases.mark("februaryMs");
        tickDogWalkAudio(follow_scene, delta_time,
                         g_runtime_global_context.isPlayPaused(), player_host);
        phases.mark("audioMs");
      }
    }

    // Rebuild world matrices after Behaviour TRS, then snapshot the draw list.
    // Second SceneSystem::tick is required: the first tick is before physics +
    // Behaviour, which may mark transforms dirty. This pass rebuilds those
    // matrices so sync sees the post-TRS pose. MeshLoader::tick repeats; the
    // world-matrix rebuild is the work that is not redundant.
    {
      CpuZoneScope scene_sync_zone(timing, "scene-sync");
      ZoneScopedN("scene-sync");
      if (g_runtime_global_context.m_scene_system &&
          g_runtime_global_context.m_render_system) {
        const auto scene_tick2_t0 = std::chrono::steady_clock::now();
        g_runtime_global_context.m_scene_system->tick(delta_time);
        phases.set("sceneTick2Ms",
                   std::chrono::duration<double, std::milli>(
                       std::chrono::steady_clock::now() - scene_tick2_t0)
                       .count());
        SceneInstance* instance =
            g_runtime_global_context.m_scene_system->getActiveInstance();
        PlacementPreviewController* preview =
            g_runtime_global_context.m_placement_preview.get();
        const bool preview_visible = preview != nullptr && preview->isVisible();
        if (instance != nullptr) {
          drawLine3Ds(*instance);
        }
        if (instance != nullptr || preview_visible) {
          syncSceneToRender(g_runtime_global_context.m_render_system.get(),
                            instance);
          if (preview_visible) {
            preview->submitToRender(
                g_runtime_global_context.m_render_system.get());
          }
        }
      }
    }
    phases.mark("syncMs");
    {
      const PhysicsFrameTrace& physics_frame = PhysicsFrameTrace::current();
      phases.flag("physicsSteps", static_cast<int>(physics_frame.steps));
      phases.set("physicsStepMs", physics_frame.step_ms);
      phases.flag("rebuilds", static_cast<int>(physics_frame.rebuilds));
      phases.set("rebuildMs", physics_frame.rebuild_ms);
      phases.set("shapecastMs", physics_frame.shapecast_ms);
      phases.flag("shapecastCount", static_cast<int>(physics_frame.shapecasts));
      phases.set("pumpMs", physics_frame.pump_ms);
      phases.set("pumpTexMs", physics_frame.pump_tex_ms);
      phases.set("pumpMeshMs", physics_frame.pump_mesh_ms);
      phases.set("syncRestMs", physics_frame.sync_rest_ms);
      phases.set("syncPatchMs", physics_frame.sync_patch_ms);
      phases.set("syncPatchPrepareMs", physics_frame.sync_patch_prepare_ms);
      phases.set("syncPatchKeyMs", physics_frame.sync_patch_key_ms);
      phases.set("syncPatchSkeletonMs", physics_frame.sync_patch_skeleton_ms);
      phases.set("syncPatchLookupMs", physics_frame.sync_patch_lookup_ms);
      phases.set("syncPatchCpuSkinMs", physics_frame.sync_patch_cpu_skin_ms);
      phases.set("syncPatchUploadMs", physics_frame.sync_patch_upload_ms);
      phases.set("syncPatchPaletteMs", physics_frame.sync_patch_palette_ms);
      phases.set("syncPatchScanMs", physics_frame.sync_patch_scan_ms);
      phases.set("syncPatchWriteMs", physics_frame.sync_patch_write_ms);
      phases.flag("syncPatchScanN",
                  static_cast<int>(physics_frame.sync_patch_scan_n));
      phases.flag("syncPatchSkinnedN",
                  static_cast<int>(physics_frame.sync_patch_skinned_n));
      phases.flag("syncPatchExtraN",
                  static_cast<int>(physics_frame.sync_patch_extra_n));
      phases.flag("syncPatchGpuSkinN",
                  static_cast<int>(physics_frame.sync_patch_gpu_skin_n));
      phases.flag("syncPatchCpuSkinN",
                  static_cast<int>(physics_frame.sync_patch_cpu_skin_n));
      phases.flag("syncPatchPaletteJointsMax",
                  static_cast<int>(physics_frame.sync_patch_palette_joints_max));
      phases.set("meshLoaderMs", physics_frame.mesh_loader_ms);
      phases.set("bindStreamedMs", physics_frame.bind_streamed_ms);
      phases.set("colliderSyncMs", physics_frame.collider_sync_ms);
    }
  }

  calculateFPS(delta_time);

  if (slint_system) {
    if (!defer_heavy && !m_skip_renderer_after_defer) {
      rendererTick(delta_time);
      phases.flag("renderRan", 1);
    } else {
      phases.flag("renderRan", 0);
    }
    {
      const PhysicsFrameTrace& rec = PhysicsFrameTrace::current();
      phases.set("recordMs", rec.record_ms);
      phases.set("recordCopyMs", rec.record_copy_ms);
      phases.set("recordSortMs", rec.record_sort_ms);
      phases.set("recordHashIdentityMs", rec.record_hash_identity_ms);
      phases.set("recordHashTransformMs", rec.record_hash_transform_ms);
      phases.set("recordPackMs", rec.record_pack_ms);
      phases.set("recordInstanceMs", rec.record_instance_ms);
      phases.set("recordUploadMs", rec.record_upload_ms);
      phases.set("recordCullMs", rec.record_cull_ms);
      phases.set("recordShadowMs", rec.record_shadow_ms);
      phases.set("recordGBufferMs", rec.record_gbuffer_ms);
      phases.set("recordLightingMs", rec.record_lighting_ms);
      phases.set("recordCmdMs", rec.record_cmd_ms);
      phases.set("recordGpuDrivenSkipN", rec.record_gpu_driven_skip_n);
      phases.set("recordGpuDrivenDrawGen", rec.record_gpu_driven_draw_gen);
    }
    phases.mark("renderMs");
    if (m_skip_renderer_after_defer) {
      m_skip_renderer_after_defer = false;
    }
    slint_system->endFrame();
    phases.mark("endMs");
  } else if (!defer_heavy && !m_skip_renderer_after_defer) {
    // Player host: no Slint chrome — still drive the render tick (drawable size).
    rendererTick(delta_time);
    {
      const PhysicsFrameTrace& rec = PhysicsFrameTrace::current();
      phases.set("recordMs", rec.record_ms);
      phases.set("recordCopyMs", rec.record_copy_ms);
      phases.set("recordSortMs", rec.record_sort_ms);
      phases.set("recordHashIdentityMs", rec.record_hash_identity_ms);
      phases.set("recordHashTransformMs", rec.record_hash_transform_ms);
      phases.set("recordPackMs", rec.record_pack_ms);
      phases.set("recordInstanceMs", rec.record_instance_ms);
      phases.set("recordUploadMs", rec.record_upload_ms);
      phases.set("recordCullMs", rec.record_cull_ms);
      phases.set("recordShadowMs", rec.record_shadow_ms);
      phases.set("recordGBufferMs", rec.record_gbuffer_ms);
      phases.set("recordLightingMs", rec.record_lighting_ms);
      phases.set("recordCmdMs", rec.record_cmd_ms);
      phases.set("recordGpuDrivenSkipN", rec.record_gpu_driven_skip_n);
      phases.set("recordGpuDrivenDrawGen", rec.record_gpu_driven_draw_gen);
    }
  }
  if (!slint_system && m_skip_renderer_after_defer) {
    m_skip_renderer_after_defer = false;
  }

#ifdef ENABLE_PHYSICS_DEBUG_RENDERER
  if (!defer_heavy && g_runtime_global_context.m_physics_manager) {
    g_runtime_global_context.m_physics_manager->renderPhysicsWorld(delta_time);
  }
#endif

  const bool player_title_fps =
      slint_system != nullptr && slint_system->isPlayerHudMode();
  if (!defer_heavy && g_runtime_global_context.m_window_system &&
      (slint_system == nullptr || player_title_fps)) {
    eastl::string title = "Blunder";
    if (g_runtime_global_context.m_editor_scene_edit) {
      const eastl::string& scene_path =
          g_runtime_global_context.m_editor_scene_edit->activeScenePath();
      if (!scene_path.empty()) {
        title += " - ";
        title += sceneShortNameFromVirtualPath(scene_path);
        if (g_runtime_global_context.m_editor_scene_edit->isDirty()) {
          title.push_back('*');
        }
      }
    }
    title += " - ";
    title += std::to_string(getFPS()).c_str();
    title += " FPS";
    if (player_title_fps && g_runtime_global_context.m_scene_system) {
      if (SceneInstance* playtest_scene =
              g_runtime_global_context.m_scene_system->getActiveInstance()) {
        const eastl::string readings =
            collectPlaytestStatus(*playtest_scene, delta_time);
        if (!readings.empty()) {
          title += " | ";
          title += readings;
        }
        const char* note = playtestNote();
        if (note != nullptr && note[0] != '\0') {
          title += " | ";
          title += note;
        }
      }
    }
    g_runtime_global_context.m_window_system->setTitle(title.c_str());
  }

  }

  FrameMark;
  if (timing != nullptr) {
    timing->endTick(getFPS());
  }

  if (g_runtime_global_context.hostMode() == EngineHostMode::Player &&
      m_count_player_smoke && m_input_replay != nullptr &&
      m_input_replay->isActive()) {
    SceneInstance* scene =
        g_runtime_global_context.m_scene_system
            ? g_runtime_global_context.m_scene_system->getActiveInstance()
            : nullptr;
    m_input_replay->endFrame(scene,
                             g_runtime_global_context.m_window_system.get(),
                             g_runtime_global_context.isHeadless());
    if (m_input_replay->isFinished()) {
      LOG_INFO("[BlunderEngine] Input replay completed cleanly");
      dumpPlayerProfilerIfRequested();
      return false;
    }
  }

  // Smoke / automated exit: BLUNDER_PLAYER_MAX_FRAMES=N leaves after N frames
  // without requiring a GUI close (proves Player loop stays up past init).
  if (g_runtime_global_context.hostMode() == EngineHostMode::Player &&
      m_count_player_smoke) {
    if (const char* max_frames_env = std::getenv("BLUNDER_PLAYER_MAX_FRAMES")) {
      const int max_frames = std::atoi(max_frames_env);
      if (max_frames > 0) {
        ++m_player_smoke_frames;
        if (m_player_smoke_frames >= max_frames) {
          LOG_INFO("[BlunderEngine] Player smoke exit after {} frames",
                   m_player_smoke_frames);
          dumpPlayerProfilerIfRequested();
          return false;
        }
      }
    }
  }

  bool should_window_close = g_runtime_global_context.isQuitRequested();
  if (g_runtime_global_context.m_window_system) {
    should_window_close =
        should_window_close ||
        g_runtime_global_context.m_window_system->shouldClose();
  }
  if (should_window_close &&
      g_runtime_global_context.hostMode() == EngineHostMode::Player) {
    dumpPlayerProfilerIfRequested();
  }

  return !should_window_close;
}

// void BlunderEngine::logicalTick(float delta_time) {
//   g_runtime_global_context.m_world_manager->tick(delta_time);
//   g_runtime_global_context.m_input_system->tick();
// }
//
bool BlunderEngine::rendererTick(float delta_time) {
  SlintSystem* slint_system = g_runtime_global_context.m_slint_system.get();
  if (slint_system && slint_system->shouldDeferHeavyFrameWork()) {
    return true;
  }
  static bool s_logged_viewport_ready = false;
  static uint32_t s_last_viewport_w = 0;
  static uint32_t s_last_viewport_h = 0;

  // Use the central viewport rectangle reported by Slint as the off-screen
  // RT target size, falling back to the drawable surface size before the
  // first Slint layout has computed it.
  uint32_t target_w = 0;
  uint32_t target_h = 0;
  if (slint_system) {
    const eastl::array<uint32_t, 2> logical_vp = slint_system->getViewportLogicalSize();
    const eastl::array<uint32_t, 2> render_vp =
        slint_system->getViewportRenderTargetSize();
    target_w = render_vp[0];
    target_h = render_vp[1];
    if (logical_vp[0] > 0 && logical_vp[1] > 0) {
      if (!s_logged_viewport_ready) {
        LOG_INFO("[BlunderEngine] Slint viewport ready: {}x{} (render {}x{})",
                 logical_vp[0], logical_vp[1], target_w, target_h);
        s_logged_viewport_ready = true;
      } else if (logical_vp[0] != s_last_viewport_w ||
                 logical_vp[1] != s_last_viewport_h) {
        LOG_INFO("[BlunderEngine] Slint viewport changed: {}x{} -> {}x{} (render {}x{})",
                 s_last_viewport_w, s_last_viewport_h, logical_vp[0], logical_vp[1],
                 target_w, target_h);
      }
      s_last_viewport_w = logical_vp[0];
      s_last_viewport_h = logical_vp[1];
    }
  }
  if (target_w == 0 || target_h == 0) {
    if (g_runtime_global_context.m_window_system) {
      eastl::array<int, 2> drawable =
          g_runtime_global_context.m_window_system->getDrawableSize();
      target_w = static_cast<uint32_t>(drawable[0] > 0 ? drawable[0] : 1);
      target_h = static_cast<uint32_t>(drawable[1] > 0 ? drawable[1] : 1);
    } else if (g_runtime_global_context.lockedRenderWidth() > 0 &&
               g_runtime_global_context.lockedRenderHeight() > 0) {
      target_w =
          static_cast<uint32_t>(g_runtime_global_context.lockedRenderWidth());
      target_h =
          static_cast<uint32_t>(g_runtime_global_context.lockedRenderHeight());
    } else {
      const SceneStillExtent cap = captureStillExtent();
      target_w = cap.width;
      target_h = cap.height;
    }
  }
  // Guard against degenerate sizes during transient layouts (folded panels,
  // window minimised, etc.) to avoid creating tiny render targets that get
  // immediately invalidated on the next frame.
  constexpr uint32_t k_min_viewport_extent = 16u;
  if (target_w < k_min_viewport_extent) target_w = k_min_viewport_extent;
  if (target_h < k_min_viewport_extent) target_h = k_min_viewport_extent;

  g_runtime_global_context.m_render_system->tick(delta_time, target_w, target_h);
  return true;
}

const float BlunderEngine::s_fps_alpha = 1.f / 100;
void BlunderEngine::calculateFPS(float delta_time) {
  m_frame_count++;

  if (m_frame_count == 1) {
    m_average_duration = delta_time;
  } else {
    m_average_duration =
        m_average_duration * (1 - s_fps_alpha) + delta_time * s_fps_alpha;
  }

  m_fps = static_cast<int>(1.f / m_average_duration);
}
}  // namespace Blunder
