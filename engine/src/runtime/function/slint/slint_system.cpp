#include "runtime/function/editor/render_graph_editor_controller.h"
#include "runtime/function/editor/animation_clip_editor_controller.h"
#include "runtime/function/editor/animation_tree_editor_controller.h"
#include "runtime/function/slint/slint_system.h"

#include <slint.h>

#include "editor_window.h"

#include "project_manager.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "runtime/core/debug/input_present_trace.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_timer.h>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "EASTL/string.h"
#include "EASTL/utility.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/boot_work_heartbeat.h"
#include "runtime/core/log/console_ring.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/content_browser/content_browser_system.h"
#include "runtime/resource/content_browser/content_browser_delete.h"
#include "runtime/resource/content_browser/content_browser_names.h"
#include "runtime/resource/asset_import/asset_import_service.h"
#include "runtime/resource/asset_cook/asset_compiler_service.h"
#include "runtime/resource/asset_registry/asset_registry.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/project/project_file.h"
#include "runtime/project/external_editor.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/media/video_decoder.h"
#include "runtime/function/script/scripts_builder.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/debug/tracy_instrument.h"
#include "runtime/function/ui/docking/dock_types.h"
#include "runtime/function/ui/docking/dock_layout_snapshot.h"
#include "runtime/function/ui/startup_cover.h"
#include "runtime/function/ui/engine_open_progress.h"
#include "runtime/function/render/mesh_preview/mesh_preview_render.h"
#include "runtime/function/editor/document_history.h"
#include "runtime/function/editor/align_camera_actions.h"
#include "runtime/function/editor/animation_preview_controller.h"
#include "runtime/function/editor/animation_sync_cine_preview_controller.h"
#include "runtime/function/editor/animation_clip_binding_ops.h"
#include "runtime/function/editor/animation_clip_resolve.h"
#include "runtime/function/editor/animation_tree_canvas_document.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/editor/inspector_transform_ops.h"
#include "runtime/function/editor/viewport_pick_system.h"
#include "runtime/function/editor/editor_scene_edit_system.h"
#include "runtime/function/editor/ground_placement.h"
#include "runtime/function/editor/placement_preview_controller.h"
#include "runtime/resource/content_browser/content_browser_drop.h"
#include "runtime/function/ui/active_scene_display.h"
#include "runtime/function/editor/content_browser_commands.h"
#include "runtime/function/editor/document_history_helpers.h"
#include "runtime/function/editor/editor_commands.h"
#include "runtime/function/editor/inspector_add_ops.h"
#include "runtime/function/editor/inspector_animation_player_ops.h"
#include "runtime/function/editor/hierarchy_create_ops.h"
#include "runtime/function/editor/hierarchy_row_icons.h"
#include "runtime/function/editor/hierarchy_system.h"
#include "runtime/function/editor/object_active_ops.h"
#include "runtime/function/editor/inspector_behaviour_ops.h"
#include "runtime/function/editor/inspector_skeleton_modifier_ops.h"
#include "runtime/function/editor/inspector_asset_ops.h"
#include "runtime/function/editor/mesh_material_inspector_commands.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/mesh_material_override.h"
#include "runtime/function/editor/inspector_mesh_preview.h"
#include "runtime/core/object/object.h"
#include "runtime/function/script/behaviour_type_catalog.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/fog_component.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/localization.h"
#include "runtime/function/ui/layout/player_shell_chrome.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/render/i_editor_viewport_camera.h"
#include "runtime/function/slint/window_pointer_map.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/function/render/overlay/camera_preview_layout.h"
#include "runtime/function/render/overlay/navigate_gizmo_layout.h"
#include "runtime/function/render/gizmo/transform_gizmo_types.h"
#include "runtime/function/render/overlay/camera_preview_resolve.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/transform_edit_viewport_notify.h"
#include "runtime/function/ui/ui_callback_binder.h"
#include "runtime/function/ui/ui_events.h"
#include "runtime/function/ui/ui_host.h"
#include "runtime/project/play_session_controller.h"
#include "runtime/project/editor_session_restore.h"
#include "runtime/function/ui/view_models/editor_panels_view_model.h"
#include "runtime/function/ui/docking/dock_auto_hide.h"
#include "runtime/function/ui/docking/dock_floating_window_host.h"
#include "runtime/function/ui/docking/dock_widget.h"
#include "runtime/function/ui/docking/dock_node.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/project/project_file.h"

// Shared-Vulkan Skia helpers exist only on the Windows fork build. Linux Cloud
// and Merge CI use the official C++ SDK tarball (cmake/slint_linux.cmake).
#if defined(_WIN32) || defined(_WIN64)
#define BLUNDER_SLINT_FORK_SKIA 1
#else
#define BLUNDER_SLINT_FORK_SKIA 0
#endif

namespace Blunder {
namespace {

void copyHudSettingsToShell(const UiGenerated::PlayerHudWindowViewModel& vm,
                            GameShellSettings& settings) {
  settings.window_mode = vm.settings_window_mode.c_str();
  settings.resolution_x = vm.settings_resolution_x;
  settings.resolution_y = vm.settings_resolution_y;
  settings.master_volume = vm.settings_master_volume;
  settings.music_volume = vm.settings_music_volume;
  settings.ambience_volume = vm.settings_ambience_volume;
  settings.sfx_volume = vm.settings_sfx_volume;
  settings.ui_volume = vm.settings_ui_volume;
  settings.auto_save = vm.settings_auto_save;
  settings.shadow_quality = vm.settings_shadow.c_str();
  settings.dof_enabled = vm.settings_dof;
  settings.ss_aa = vm.settings_ss_aa ? 1 : 0;
  settings.bass_cut = vm.settings_bass_cut ? 1 : 0;
  settings.bass_freq = vm.settings_bass_freq;
  settings.audio_mono = vm.settings_mono ? 1 : 0;
  settings.mouse_sensitivity = vm.settings_mouse_sensitivity;
}

void copyShellSettingsToHud(const GameShellSettings& settings,
                            UiGenerated::PlayerHudWindowViewModel& vm) {
  vm.settings_window_mode = settings.window_mode.c_str();
  vm.settings_resolution_x = settings.resolution_x;
  vm.settings_resolution_y = settings.resolution_y;
  vm.settings_master_volume = settings.master_volume;
  vm.settings_music_volume = settings.music_volume;
  vm.settings_ambience_volume = settings.ambience_volume;
  vm.settings_sfx_volume = settings.sfx_volume;
  vm.settings_ui_volume = settings.ui_volume;
  vm.settings_auto_save = settings.auto_save;
  vm.settings_shadow = settings.shadow_quality.c_str();
  vm.settings_dof = settings.dof_enabled;
  vm.settings_ss_aa = settings.ss_aa != 0;
  vm.settings_bass_cut = settings.bass_cut != 0;
  vm.settings_bass_freq = settings.bass_freq;
  vm.settings_mono = settings.audio_mono != 0;
  vm.settings_mouse_sensitivity = settings.mouse_sensitivity;
}

slint::SharedString makeSpecialKeyString(std::u8string_view value) {
  std::string utf8(value.begin(), value.end());
  return slint::SharedString(utf8.c_str());
}

int utf8CharCount(std::string_view text) {
  int count = 0;
  for (const unsigned char byte : text) {
    if ((byte & 0xC0) != 0x80) {
      ++count;
    }
  }
  return count;
}

void dispatchUtf8Text(slint::Window& window, std::string_view text) {
  std::size_t index = 0;
  while (index < text.size()) {
    const unsigned char lead = static_cast<unsigned char>(text[index]);
    std::size_t length = 1;
    if ((lead & 0xE0) == 0xC0) {
      length = 2;
    } else if ((lead & 0xF0) == 0xE0) {
      length = 3;
    } else if ((lead & 0xF8) == 0xF0) {
      length = 4;
    }
    if (index + length > text.size()) {
      length = 1;
    }
    window.dispatch_key_press_event(
        slint::SharedString(std::string(text.substr(index, length)).c_str()));
    index += length;
  }
}

void dispatchBackspaces(slint::Window& window, int count) {
  namespace keys = slint::platform::key_codes;
  const slint::SharedString key = makeSpecialKeyString(keys::Backspace);
  for (int i = 0; i < count; ++i) {
    window.dispatch_key_press_event(key);
  }
}

// English IME often delivers the typed word as composition before a commit.
// Insert the new characters as they arrive, and do not insert the commit again.
std::string& imeComposition() {
  static std::string composition;
  return composition;
}

bool& browserSearchFocusFlag() {
  static bool focused = false;
  return focused;
}

bool browserSearchFieldFocused() { return browserSearchFocusFlag(); }

void applyImeComposition(slint::Window& window, std::string_view next_view) {
  std::string& composition = imeComposition();
  const std::string next(next_view);
  if (next == composition) {
    return;
  }
  std::size_t prefix = 0;
  const std::size_t shared = next.size() < composition.size() ? next.size() : composition.size();
  while (prefix < shared && next[prefix] == composition[prefix]) {
    ++prefix;
  }
  while (prefix > 0 && (static_cast<unsigned char>(next[prefix - 1]) & 0xC0) == 0x80) {
    --prefix;
  }
  dispatchBackspaces(window, utf8CharCount(std::string_view(composition).substr(prefix)));
  dispatchUtf8Text(window, std::string_view(next).substr(prefix));
  composition = next;
}

void commitImeText(slint::Window& window, std::string_view text) {
  std::string& composition = imeComposition();
  if (!composition.empty() && composition == text) {
    composition.clear();
    return;
  }
  if (!composition.empty()) {
    dispatchBackspaces(window, utf8CharCount(composition));
    composition.clear();
  }
  dispatchUtf8Text(window, text);
}

const char* renderingStateToString(slint::RenderingState state) {
  switch (state) {
    case slint::RenderingState::RenderingSetup:
      return "RenderingSetup";
    case slint::RenderingState::BeforeRendering:
      return "BeforeRendering";
    case slint::RenderingState::AfterRendering:
      return "AfterRendering";
    case slint::RenderingState::RenderingTeardown:
      return "RenderingTeardown";
    default:
      return "UnknownRenderingState";
  }
}

const char* graphicsApiToString(slint::GraphicsAPI graphics_api) {
  switch (graphics_api) {
    case slint::GraphicsAPI::NativeOpenGL:
      return "NativeOpenGL";
    case slint::GraphicsAPI::Inaccessible:
      return "Inaccessible";
    default:
      return "UnknownGraphicsAPI";
  }
}

SlintSystem::SlintPlatform* g_slint_platform_instance = nullptr;

int g_chrome_prev_logical_w = 0;
int g_chrome_prev_logical_h = 0;
int g_chrome_prev_px_w = 0;
int g_chrome_prev_px_h = 0;
float g_chrome_prev_scale = 0.0f;

void resetChromeSizeCache() {
  g_chrome_prev_logical_w = 0;
  g_chrome_prev_logical_h = 0;
  g_chrome_prev_px_w = 0;
  g_chrome_prev_px_h = 0;
  g_chrome_prev_scale = 0.0f;
}

}  // namespace

namespace {

class ScopedDispatchGuard final {
 public:
  explicit ScopedDispatchGuard(int& depth) : m_depth(depth) { ++m_depth; }
  ~ScopedDispatchGuard() { --m_depth; }

 private:
  int& m_depth;
};

bool slintPartialCompositeEnabledEnv() {
  const char* env = std::getenv("BLUNDER_SLINT_PARTIAL");
  if (env != nullptr && (env[0] == '0' || env[0] == 'f' || env[0] == 'F')) {
    return false;
  }
  return true;
}

eastl::string browserEntryDisplayName(const eastl::string& virtual_path) {
  eastl::string trimmed = virtual_path;
  if (!trimmed.empty() && trimmed.back() == '/') {
    trimmed.pop_back();
  }
  const size_t slash = trimmed.find_last_of('/');
  if (slash == eastl::string::npos) {
    return trimmed;
  }
  return trimmed.substr(slash + 1);
}

uint64_t editorViewportPresentMinIntervalNs() {
  const char* env = std::getenv("BLUNDER_EDITOR_VIEWPORT_PRESENT_MS");
  int interval_ms = 50;
  if (env != nullptr && env[0] != '\0') {
    interval_ms = std::atoi(env);
  }
  if (interval_ms <= 0) {
    return 0ull;
  }
  return static_cast<uint64_t>(interval_ms) * 1'000'000ull;
}

uint64_t readViewportPacingIntervalMs(const char* env_name, int default_ms) {
  const char* env = std::getenv(env_name);
  int interval_ms = default_ms;
  if (env != nullptr && env[0] != '\0') {
    interval_ms = std::atoi(env);
  }
  if (interval_ms <= 0) {
    return 0ull;
  }
  return static_cast<uint64_t>(interval_ms) * 1'000'000ull;
}

uint64_t g_adaptive_viewport_present_ns = 8'000'000ull;

}  // namespace

slint::PhysicalSize queryLogicalWindowSize(WindowSystem* window_system) {
  if (!window_system) {
    return slint::PhysicalSize{{1u, 1u}};
  }
  const eastl::array<int, 2> window_size = window_system->getLogicalWindowSize();
  return slint::PhysicalSize(
      {static_cast<uint32_t>(window_size[0]), static_cast<uint32_t>(window_size[1])});
}

/// SDL logical size can lag after maximize; derive logical points from physical px / DPI.
slint::PhysicalSize reconcileLogicalWithPhysical(WindowSystem* window_system,
                                                 slint::PhysicalSize physical_size,
                                                 slint::PhysicalSize reported_logical) {
  if (!window_system || physical_size.width == 0 || physical_size.height == 0) {
    return reported_logical;
  }
  const float scale = window_system->getDisplayScale();
  if (scale <= 0.0f) {
    return reported_logical;
  }
  const uint32_t from_physical_w =
      static_cast<uint32_t>(static_cast<float>(physical_size.width) / scale + 0.5f);
  const uint32_t from_physical_h =
      static_cast<uint32_t>(static_cast<float>(physical_size.height) / scale + 0.5f);
  return slint::PhysicalSize(
      {eastl::max(reported_logical.width, from_physical_w),
       eastl::max(reported_logical.height, from_physical_h)});
}

float queryWindowScaleFactor(WindowSystem* window_system) {
  if (!window_system) {
    return 1.0f;
  }
  const float display_scale = window_system->getDisplayScale();
  if (display_scale > 0.0f) {
    return display_scale;
  }
  const eastl::array<int, 2> logical_size = window_system->getLogicalWindowSize();
  const eastl::array<int, 2> drawable_size = window_system->getDrawableSize();
  if (logical_size[0] <= 0) {
    return 1.0f;
  }
  return static_cast<float>(drawable_size[0]) /
         static_cast<float>(logical_size[0]);
}

SlintSystem::SlintWindowAdapter::SlintWindowAdapter(
    WindowSystem* window_system, uint64_t vk_instance,
    uint64_t vk_physical_device, uint64_t vk_device, uint32_t vk_queue_family,
    SDL_Window* child_window)
    : m_window_system(window_system),
      m_child_window(child_window),
      m_vk_instance(vk_instance),
      m_vk_physical_device(vk_physical_device),
      m_vk_device(vk_device),
      m_vk_queue_family(vk_queue_family) {}

SlintSystem::SlintWindowAdapter::~SlintWindowAdapter() {
  if (g_slint_platform_instance != nullptr) {
    g_slint_platform_instance->clearWindowAdapterIf(this);
  }
}

SDL_Window* SlintSystem::SlintWindowAdapter::boundWindow() const {
  if (m_child_window) {
    return m_child_window;
  }
  return m_window_system ? m_window_system->getNativeWindow() : nullptr;
}

SDL_WindowID SlintSystem::SlintWindowAdapter::windowId() const {
  SDL_Window* window = boundWindow();
  return window ? SDL_GetWindowID(window) : 0;
}

SlintSystem::SlintSystem() = default;
SlintSystem::~SlintSystem() { shutdown(); }

slint::platform::AbstractRenderer& SlintSystem::SlintWindowAdapter::renderer() {
  ensureRenderer();
  return *m_renderer;
}

slint::PhysicalSize SlintSystem::SlintWindowAdapter::size() {
  SDL_Window* window = boundWindow();
  if (!window) {
    return slint::PhysicalSize{{1u, 1u}};
  }
  int width = 1;
  int height = 1;
  SDL_GetWindowSizeInPixels(window, &width, &height);
  return slint::PhysicalSize(
      {static_cast<uint32_t>(eastl::max(width, 1)),
       static_cast<uint32_t>(eastl::max(height, 1))});
}

void SlintSystem::SlintWindowAdapter::ensureRenderer() {
  if (m_renderer) {
    return;
  }
  SDL_Window* window = boundWindow();
  if (!window) {
    return;
  }
#if defined(_WIN32) || defined(_WIN64)
  void* hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                      SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
  void* hinstance = m_window_system ? m_window_system->getNativeWin32HInstance() : nullptr;
  const slint::PhysicalSize phys = size();
  if (!hwnd) {
    LOG_ERROR("[SlintSystem] native Win32 HWND is null");
    return;
  }
  slint::platform::NativeWindowHandle handle =
      slint::platform::NativeWindowHandle::from_win32(hwnd, hinstance);
  m_target_size = phys;
  m_committed_size = phys;
  m_renderer_size = phys;
  if (m_vk_device != 0) {
    // Shared-device path: composite on the engine's Vulkan device so the 3D
    // viewport image can be sampled zero-copy. Falls back internally to a
    // self-owned device if the shared handles cannot be adopted.
    LOG_INFO(
        "[SlintSystem] creating Skia renderer on shared engine Vulkan device");
    m_renderer = std::make_unique<slint::platform::SkiaRenderer>(
        handle, m_committed_size, m_vk_instance, m_vk_physical_device,
        m_vk_device, m_vk_queue_family);
  } else {
    m_renderer = std::make_unique<slint::platform::SkiaRenderer>(
        handle, m_committed_size);
  }
  // Records whether the shared-device path actually succeeded (the C++ ctor
  // falls back to a self-owned device on failure). Drives the engine's choice
  // between the zero-copy and CPU-readback viewport paths.
  m_uses_shared_device = m_renderer && m_renderer->uses_shared_vulkan();
  if (m_vk_device != 0 && !m_uses_shared_device) {
    LOG_WARN(
        "[SlintSystem] shared Vulkan device unavailable; using self-owned "
        "device (CPU viewport readback)");
  }
#else
  SDL_PropertiesID props = SDL_GetWindowProperties(window);
  void* display = SDL_GetPointerProperty(
      props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
  const uint32_t x_window = static_cast<uint32_t>(
      SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  const int screen = static_cast<int>(
      SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_SCREEN_NUMBER, 0));
  if (!display || x_window == 0) {
    LOG_ERROR("[SlintSystem] native X11 window is null");
    return;
  }
  const slint::PhysicalSize phys = size();
  slint::platform::NativeWindowHandle handle =
      slint::platform::NativeWindowHandle::from_x11_xlib(x_window, 0, display,
                                                         screen);
  m_target_size = phys;
  m_committed_size = phys;
  m_renderer_size = phys;
  m_renderer = std::make_unique<slint::platform::SkiaRenderer>(
      handle, m_committed_size);
  m_uses_shared_device = false;
#endif
}

void SlintSystem::SlintWindowAdapter::set_visible(bool visible) {
  m_visible = visible;
  if (visible) {
    ensureRenderer();
    float scale = 1.0f;
    if (m_child_window) {
      scale = SDL_GetWindowDisplayScale(m_child_window);
    } else if (m_window_system) {
      scale = queryWindowScaleFactor(m_window_system);
    }
    window().dispatch_scale_factor_change_event(scale);
    pollDrawableSize();
    commitWindowSize(true);
    request_redraw();
  }
}

void SlintSystem::SlintWindowAdapter::request_redraw() { m_needs_redraw = true; }

void SlintSystem::SlintWindowAdapter::update_window_properties(
    const WindowProperties& properties) {
  const slint::SharedString title = properties.title();
  if (title.empty()) {
    return;
  }
  const std::string_view title_view(title.data(), title.size());
  std::string title_string(title_view.begin(), title_view.end());
  if (SDL_Window* window = boundWindow()) {
    if (!SDL_SetWindowTitle(window, title_string.c_str())) {
      LOG_WARN("[SlintSystem] failed to set child window title: {}", SDL_GetError());
    }
    return;
  }
  if (m_window_system) {
    m_window_system->setTitle(title_string.c_str());
  }
}

void SlintSystem::SlintWindowAdapter::pollDrawableSize() {
  if (!m_visible) {
    return;
  }

  const slint::PhysicalSize physical_size = size();
  slint::PhysicalSize reported_logical{{physical_size.width, physical_size.height}};
  if (m_child_window) {
    int logical_w = 0;
    int logical_h = 0;
    SDL_GetWindowSize(m_child_window, &logical_w, &logical_h);
    reported_logical = slint::PhysicalSize{
        {static_cast<uint32_t>(eastl::max(logical_w, 1)),
         static_cast<uint32_t>(eastl::max(logical_h, 1))}};
  } else if (m_window_system) {
    const eastl::array<int, 2> logical = m_window_system->getLogicalWindowSize();
    reported_logical =
        slint::PhysicalSize{{static_cast<uint32_t>(logical[0]), static_cast<uint32_t>(logical[1])}};
  }
  const slint::PhysicalSize logical_size =
      m_child_window ? reported_logical
                     : reconcileLogicalWithPhysical(m_window_system, physical_size,
                                                    reported_logical);
  if (physical_size.width == m_target_size.width &&
      physical_size.height == m_target_size.height &&
      logical_size.width == m_target_logical_size.width &&
      logical_size.height == m_target_logical_size.height) {
    return;
  }

  const slint::PhysicalSize previous_target = m_target_size;
  m_target_size = physical_size;
  m_target_logical_size = logical_size;
  m_size_stable_frames = 0;

  if (previous_target.width > 0 && previous_target.height > 0) {
    const uint32_t dw = previous_target.width > physical_size.width
                            ? previous_target.width - physical_size.width
                            : physical_size.width - previous_target.width;
    const uint32_t dh = previous_target.height > physical_size.height
                            ? previous_target.height - physical_size.height
                            : physical_size.height - previous_target.height;
    if (dw > previous_target.width / 3u || dh > previous_target.height / 3u) {
      const bool growing =
          physical_size.width > previous_target.width ||
          physical_size.height > previous_target.height;
      // Maximize grows the client — suppressing present leaves the old quarter-layout
      // frame stretched until cooldown ends.
      if (!growing) {
        m_present_suppress_frames = eastl::max(m_present_suppress_frames, 4u);
      }
    }
  }
}

void SlintSystem::SlintWindowAdapter::refreshTargetSizesFromWindow() {
  if (!m_visible || boundWindow() == nullptr) {
    return;
  }
  const slint::PhysicalSize physical_size = size();
  slint::PhysicalSize reported_logical{{physical_size.width, physical_size.height}};
  if (m_child_window) {
    int logical_w = 0;
    int logical_h = 0;
    SDL_GetWindowSize(m_child_window, &logical_w, &logical_h);
    reported_logical = slint::PhysicalSize{
        {static_cast<uint32_t>(eastl::max(logical_w, 1)),
         static_cast<uint32_t>(eastl::max(logical_h, 1))}};
  } else if (m_window_system) {
    reported_logical = queryLogicalWindowSize(m_window_system);
  }
  const slint::PhysicalSize logical_size =
      m_child_window ? reported_logical
                     : reconcileLogicalWithPhysical(m_window_system, physical_size,
                                                    reported_logical);
  if (physical_size.width != m_target_size.width ||
      physical_size.height != m_target_size.height ||
      logical_size.width != m_target_logical_size.width ||
      logical_size.height != m_target_logical_size.height) {
    m_target_size = physical_size;
    m_target_logical_size = logical_size;
    m_size_stable_frames = 0;
  }
}

void SlintSystem::SlintWindowAdapter::applyWindowLayoutNow(int override_logical_w,
                                                           int override_logical_h) {
  if (!m_visible) {
    return;
  }

  refreshTargetSizesFromWindow();
  float layout_scale = 1.0f;
  if (m_child_window) {
    layout_scale = SDL_GetWindowDisplayScale(m_child_window);
  } else if (m_window_system) {
    layout_scale = queryWindowScaleFactor(m_window_system);
  }
  if (layout_scale > 0.0f && m_target_size.width > 0 && m_target_size.height > 0) {
    const uint32_t from_physical_w = static_cast<uint32_t>(
        static_cast<float>(m_target_size.width) / layout_scale + 0.5f);
    const uint32_t from_physical_h = static_cast<uint32_t>(
        static_cast<float>(m_target_size.height) / layout_scale + 0.5f);
    m_target_logical_size = slint::PhysicalSize(
        {eastl::max(from_physical_w, 1u), eastl::max(from_physical_h, 1u)});
  }
  if (override_logical_w > 0 && override_logical_h > 0) {
    const uint32_t override_w = static_cast<uint32_t>(override_logical_w);
    const uint32_t override_h = static_cast<uint32_t>(override_logical_h);
    m_target_logical_size = slint::PhysicalSize(
        {eastl::max(override_w, m_target_logical_size.width),
         eastl::max(override_h, m_target_logical_size.height)});
  }

  constexpr uint32_t k_min_present_extent = 8u;
  if (m_target_size.width < k_min_present_extent ||
      m_target_size.height < k_min_present_extent) {
    return;
  }

  const bool physical_size_changed =
      m_renderer &&
      (m_target_size.width != m_renderer_size.width ||
       m_target_size.height != m_renderer_size.height);
  if (physical_size_changed) {
    if (m_renderer) {
#if BLUNDER_SLINT_FORK_SKIA
      m_renderer->resize(m_target_size);
#else
      m_renderer.reset();
      ensureRenderer();
#endif
      if (m_owner) {
        m_owner->markFullSkiaRefresh();
      }
      request_redraw();
      m_present_suppress_frames = eastl::max(m_present_suppress_frames, 1u);
    }
  }

  if (!m_renderer) {
    ensureRenderer();
    if (!m_renderer) {
      return;
    }
    m_renderer_size = m_target_size;
    m_committed_size = m_target_size;
    m_committed_logical_size = m_target_logical_size;
  }

  float scale = 1.0f;
  if (m_child_window) {
    scale = SDL_GetWindowDisplayScale(m_child_window);
  } else if (m_window_system) {
    scale = queryWindowScaleFactor(m_window_system);
  }
  window().dispatch_resize_event(
      slint::LogicalSize({static_cast<float>(m_target_logical_size.width),
                          static_cast<float>(m_target_logical_size.height)}));
  window().dispatch_scale_factor_change_event(scale);
  m_committed_logical_size = m_target_logical_size;
  m_committed_size = m_target_size;
  m_renderer_size = m_target_size;
  m_size_stable_frames = 0;
}

void SlintSystem::SlintWindowAdapter::commitWindowSize(bool force) {
  if (!m_visible) {
    return;
  }

  refreshTargetSizesFromWindow();

  constexpr uint32_t k_min_present_extent = 8u;
  if (m_target_size.width < k_min_present_extent ||
      m_target_size.height < k_min_present_extent) {
    return;
  }

  const bool layout_pending =
      m_target_logical_size.width != m_committed_logical_size.width ||
      m_target_logical_size.height != m_committed_logical_size.height ||
      m_target_size.width != m_committed_size.width ||
      m_target_size.height != m_committed_size.height;
  if (!layout_pending) {
    return;
  }

  if (force) {
    applyWindowLayoutNow();
    return;
  }

  if (++m_size_stable_frames < 2u) {
    return;
  }

  applyWindowLayoutNow();
}

void SlintSystem::SlintWindowAdapter::suppressPresentFrames(uint32_t frame_count) {
  m_present_suppress_frames = eastl::max(m_present_suppress_frames, frame_count);
}

void SlintSystem::SlintWindowAdapter::markSkiaDirtyRegion(const float x, const float y,
                                                            const float width,
                                                            const float height) {
  if (!m_renderer || width <= 0.0f || height <= 0.0f ||
      m_owner == nullptr || !m_owner->slintPartialCompositeEnabled()) {
    return;
  }
#if BLUNDER_SLINT_FORK_SKIA
  m_renderer->mark_dirty_region(x, y, width, height);
#endif
}

void SlintSystem::SlintWindowAdapter::forceSkiaFullRefresh() {
#if BLUNDER_SLINT_FORK_SKIA
  if (m_renderer) {
    m_renderer->force_full_refresh();
  }
#endif
}

void SlintSystem::SlintWindowAdapter::compositeFrame() {
  if (!m_visible || !m_renderer) {
    return;
  }
  if (m_present_suppress_frames > 0) {
    --m_present_suppress_frames;
    request_redraw();
    return;
  }
  if (m_committed_size.width < 8u || m_committed_size.height < 8u ||
      m_committed_logical_size.width < 8u || m_committed_logical_size.height < 8u) {
    request_redraw();
    return;
  }
  if (m_target_logical_size.width != m_committed_logical_size.width ||
      m_target_logical_size.height != m_committed_logical_size.height ||
      m_target_size.width != m_committed_size.width ||
      m_target_size.height != m_committed_size.height) {
    applyWindowLayoutNow();
    if (m_present_suppress_frames > 0) {
      request_redraw();
      return;
    }
    if (m_target_logical_size.width != m_committed_logical_size.width ||
        m_target_logical_size.height != m_committed_logical_size.height) {
      request_redraw();
      return;
    }
  }

  // A new viewport image dirties the viewport rect. The frame-timing overlay
  // is a separate small rect so idle HUD updates do not repaint the window.
  const bool forced_full_refresh =
      m_owner && m_owner->consumePendingFullSkiaRefresh();
  const bool viewport_image_ready =
      m_owner && (m_owner->viewportFrameReady() || m_owner->viewportImageDirty());
  if (forced_full_refresh) {
#if BLUNDER_SLINT_FORK_SKIA
    m_renderer->force_full_refresh();
#endif
  } else if (m_owner && m_owner->slintPartialCompositeEnabled()) {
    if (viewport_image_ready) {
      m_owner->markViewportDirtyRegion();
    }
    m_owner->markFrameTimingHudDirtyRegion();
  }

  InputPresentPhaseTrace phases("composite-phases");
  phases.flag("fullRefresh", forced_full_refresh ? 1 : 0);
  const auto skia_start = std::chrono::steady_clock::now();
  try {
    m_renderer->render();
    m_needs_redraw = false;
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem] SkiaRenderer::render failed: {}", e.what());
    m_present_suppress_frames = 2u;
    return;
  } catch (...) {
    LOG_ERROR("[SlintSystem] SkiaRenderer::render failed: unknown exception");
    m_present_suppress_frames = 2u;
    return;
  }
  phases.mark("renderMs");
  {
    const auto skia_us = std::chrono::duration_cast<std::chrono::microseconds>(
                             std::chrono::steady_clock::now() - skia_start)
                             .count();
    g_adaptive_viewport_present_ns =
        eastl::max<uint64_t>(1'000'000ull, static_cast<uint64_t>(skia_us) * 1000ull);
  }
}

void SlintSystem::SlintWindowAdapter::renderIfNeeded() {
  pollDrawableSize();
  commitWindowSize();
  compositeFrame();
}

SlintSystem::SlintPlatform::SlintPlatform(
    WindowSystem* window_system, uint64_t vk_instance,
    uint64_t vk_physical_device, uint64_t vk_device, uint32_t vk_queue_family)
    : m_window_system(window_system),
      m_vk_instance(vk_instance),
      m_vk_physical_device(vk_physical_device),
      m_vk_device(vk_device),
      m_vk_queue_family(vk_queue_family) {}

std::unique_ptr<slint::platform::WindowAdapter>
SlintSystem::SlintPlatform::create_window_adapter() {
  if (m_offscreen_pending != nullptr && *m_offscreen_pending) {
    return std::move(*m_offscreen_pending);
  }
  if (m_pending_child_window != nullptr) {
    SDL_Window* child = m_pending_child_window;
    m_pending_child_window = nullptr;
    auto adapter = std::make_unique<SlintWindowAdapter>(m_window_system, 0, 0, 0, 0, child);
    m_child_adapters.push_back(adapter.get());
    return adapter;
  }
  auto adapter = std::make_unique<SlintWindowAdapter>(
      m_window_system, m_vk_instance, m_vk_physical_device, m_vk_device,
      m_vk_queue_family);
  m_window_adapter = adapter.get();
  return adapter;
}

SlintSystem::SlintWindowAdapter* SlintSystem::SlintPlatform::adapterForWindowId(
    const SDL_WindowID window_id) const {
  if (m_window_adapter != nullptr && m_window_adapter->windowId() == window_id) {
    return m_window_adapter;
  }
  for (SlintWindowAdapter* adapter : m_child_adapters) {
    if (adapter != nullptr && adapter->windowId() == window_id) {
      return adapter;
    }
  }
  return nullptr;
}

void SlintSystem::SlintPlatform::unregisterChildAdapter(SDL_Window* window) {
  if (!window) {
    return;
  }
  for (auto it = m_child_adapters.begin(); it != m_child_adapters.end(); ++it) {
    SlintWindowAdapter* adapter = *it;
    if (adapter != nullptr && adapter->boundWindow() == window) {
      m_child_adapters.erase(it);
      return;
    }
  }
}

slint::SharedString SlintSystem::mapKeycode(SDL_Keycode keycode) {
  // Fully qualify key_codes: Win32 wingdi.h declares ::Escape(HDC,...) which
  // collides with unqualified lookup when windows.h is included (SkiaRenderer).
  namespace keys = slint::platform::key_codes;

  switch (keycode) {
    case SDLK_RETURN:
      return makeSpecialKeyString(keys::Return);
    case SDLK_ESCAPE:
      return makeSpecialKeyString(keys::Escape);
    case SDLK_BACKSPACE:
      return makeSpecialKeyString(keys::Backspace);
    case SDLK_TAB:
      return makeSpecialKeyString(keys::Tab);
    case SDLK_SPACE:
      return makeSpecialKeyString(keys::Space);
    case SDLK_DELETE:
      return makeSpecialKeyString(keys::Delete);
    case SDLK_UP:
      return makeSpecialKeyString(keys::UpArrow);
    case SDLK_DOWN:
      return makeSpecialKeyString(keys::DownArrow);
    case SDLK_LEFT:
      return makeSpecialKeyString(keys::LeftArrow);
    case SDLK_RIGHT:
      return makeSpecialKeyString(keys::RightArrow);
    case SDLK_F2:
      return makeSpecialKeyString(keys::F2);
    default:
      if (keycode >= 32 && keycode <= 126) {
        char text[2] = {static_cast<char>(keycode), '\0'};
        return slint::SharedString(text);
      }
      return {};
  }
}

slint::PointerEventButton SlintSystem::mapPointerButton(Uint8 button) {
  switch (button) {
    case SDL_BUTTON_LEFT:
      return slint::PointerEventButton::Left;
    case SDL_BUTTON_MIDDLE:
      return slint::PointerEventButton::Middle;
    case SDL_BUTTON_RIGHT:
      return slint::PointerEventButton::Right;
    case SDL_BUTTON_X1:
      return slint::PointerEventButton::Back;
    case SDL_BUTTON_X2:
      return slint::PointerEventButton::Forward;
    default:
      return slint::PointerEventButton::Other;
  }
}

bool SlintSystem::isSpecialKey(SDL_Keycode keycode) {
  switch (keycode) {
    case SDLK_RETURN:
    case SDLK_ESCAPE:
    case SDLK_BACKSPACE:
    case SDLK_TAB:
    case SDLK_SPACE:
    case SDLK_DELETE:
    case SDLK_UP:
    case SDLK_DOWN:
    case SDLK_LEFT:
    case SDLK_RIGHT:
    case SDLK_F2:
      return true;
    default:
      return false;
  }
}

void SlintSystem::bindEditorWindowCallbacks() {
  if (!m_window_component) {
    return;
  }
  MainEditorWindow& component = **m_window_component;
  component.on_save_scene_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) { host.enqueue(UiEvent::simple(UiEventKind::saveScene)); }));
  component.on_save_scene_as_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::saveSceneAs));
      }));

  component.on_edit_undo_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) { host.enqueue(UiEvent::simple(UiEventKind::undo)); }));
  component.on_edit_redo_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) { host.enqueue(UiEvent::simple(UiEventKind::redo)); }));

  component.on_play_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::play));
      }));
  component.on_play_pause_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::playPause));
      }));
  component.on_play_stop_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::playStop));
      }));
  component.on_play_reload_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::playReload));
      }));
  component.on_anim_preview_play_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewPlay));
      }));
  component.on_anim_preview_pause_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewPause));
      }));
  component.on_anim_preview_stop_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewStop));
      }));
  component.on_anim_preview_loop_toggled(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewLoopToggle));
      }));
  component.on_anim_preview_params_edited(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewParamsEdited));
      }));
  component.on_anim_preview_timescale_pressed([this]() {
    if (AnimationPreviewController* preview =
            g_runtime_global_context.m_animation_preview.get()) {
      m_anim_timescale_before = preview->timeScale();
      m_anim_timescale_dragging = true;
    }
  });
  component.on_anim_preview_timescale_edited([this]() {
    applyAnimationPreviewLiveTimeScale();
  });
  component.on_anim_preview_seeked([this](float seconds) {
    applyAnimationPreviewSeek(seconds);
  });
  component.on_anim_preview_fire_target_changed(
      [this](const slint::SharedString& name) {
        applyAnimationPreviewClipChoice(name);
      });
  // Session chrome: filter and fold never reach Document History.
  component.on_anim_preview_anatomy_filter_changed(
      [this](const slint::SharedString& query) {
        if (AnimationPreviewController* preview =
                g_runtime_global_context.m_animation_preview.get()) {
          preview->setAnatomyFilter(eastl::string(query.data()));
        }
        syncAnimationWindowClipAnatomy(false);
      });
  component.on_anim_preview_anatomy_group_toggled(
      [this](const slint::SharedString& bone_name) {
        if (AnimationPreviewController* preview =
                g_runtime_global_context.m_animation_preview.get()) {
          preview->toggleAnatomyGroup(eastl::string(bone_name.data()));
        }
        syncAnimationWindowClipAnatomy(false);
      });
  component.on_anim_preview_sync_fire_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewSyncFire));
      }));
  component.on_anim_preview_enter_cine_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewEnterCine));
      }));
  component.on_anim_preview_end_cine_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewEndCine));
      }));
  bindAnimationWindowEditorCallbacks(component);
  bindAnimationTreePanelCallbacks(component);
  component.on_play_dirty_save_and_play(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::playDirtySaveAndPlay));
      }));
  component.on_play_dirty_play_last_saved(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::playDirtyPlayLastSaved));
      }));
  component.on_play_dirty_cancelled(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::playDirtyCancel));
      }));
  component.on_open_dirty_save_and_open(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host) {
        if (m_pending_browser_delete_after_dirty) {
          finishPendingBrowserDeleteAfterDirty(true);
          return;
        }
        host.enqueue(UiEvent::simple(UiEventKind::openDirtySaveAndOpen));
      }));
  component.on_open_dirty_discard_and_open(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host) {
        if (m_pending_browser_delete_after_dirty) {
          finishPendingBrowserDeleteAfterDirty(false);
          return;
        }
        host.enqueue(UiEvent::simple(UiEventKind::openDirtyDiscardAndOpen));
      }));
  component.on_open_dirty_cancelled(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host) {
        if (m_pending_browser_delete_after_dirty) {
          hideOpenDirtySceneDialog();
          m_pending_browser_delete_after_dirty = false;
          m_pending_browser_delete = {};
          return;
        }
        host.enqueue(UiEvent::simple(UiEventKind::openDirtyCancel));
      }));
  component.on_detection_reimport_all(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::detectionReimportAll));
      }));
  component.on_detection_reimport_dismissed(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::detectionReimportDismiss));
      }));

  component.on_viewport_projection_toggled([this]() {
    // Slint TouchArea callback intentionally ignored.
    // C++ handles the toggle via SDL MOUSE_BUTTON_DOWN or Win32 pointer poll.
    (void)this;
  });

  component.on_camera_preview_collapse_toggled([this]() {
    syncCameraPreviewFromSlint();
    if (!m_camera_preview_collapsed) {
      if (const auto services = lockServices()) {
        if (services->render_system) {
          services->render_system->requestViewportRedraw();
        }
      }
    }
    if (m_window_adapter) {
      m_viewport_frame_ready = true;
      m_window_adapter->request_redraw();
    }
  });



  component.on_hierarchy_entity_selected(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, int entity_id) {
        g_runtime_global_context.setContentBrowserHasInputFocus(false);
        m_hierarchy_handled_by_slint = true;
        UiSelectionMode mode = UiSelectionMode::replace;
        const SDL_Keymod mods = SDL_GetModState();
        if ((mods & SDL_KMOD_CTRL) != 0) {
          mode = UiSelectionMode::toggle;
        } else if ((mods & SDL_KMOD_SHIFT) != 0) {
          mode = UiSelectionMode::add;
        }
        host.enqueue(UiEvent::selectEntity(static_cast<EntityId>(entity_id), mode));
      }));

  component.on_hierarchy_entity_context_selected(
      [this](int entity_id) { applyHierarchyContextSelect(entity_id); });

  component.on_hierarchy_entity_toggle(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, int entity_id) {
        m_hierarchy_handled_by_slint = true;
        host.enqueue(UiEvent::toggleHierarchyNode(static_cast<EntityId>(entity_id)));
      }));

  component.on_hierarchy_create_requested(
      [this](int parent_id, const slint::SharedString& kind) {
        applyHierarchyCreateRequested(parent_id, eastl::string(kind.data()));
      });

  component.on_hierarchy_delete_requested(
      [this](int entity_id) { applyHierarchyDeleteRequested(entity_id); });

  component.on_hierarchy_icon_pressed(
      [this](int entity_id, float mouse_x, float row_width) {
        handleHierarchyIconPressed(entity_id, mouse_x, row_width);
      });

  component.on_hierarchy_active_checkbox_clicked([this](int entity_id) {
    const auto services = lockServices();
    if (!services || !services->scene) {
      return;
    }
    commitHierarchyActiveCheckbox(services->scene->getActiveInstance(),
                                  static_cast<EntityId>(entity_id));
  });
  component.on_hierarchy_active_toggle_requested([this]() {
    if (g_runtime_global_context.inlineRenameActive()) {
      return;
    }
    const auto services = lockServices();
    if (!services || !services->scene) {
      return;
    }
    commitHierarchyActiveToggle(services->scene->getActiveInstance());
  });
  component.on_inspector_object_active_toggled([this]() {
    const auto services = lockServices();
    if (!services || !services->scene) {
      return;
    }
    commitInspectorActiveCheckbox(services->scene->getActiveInstance());
  });

  component.on_attachment_preview_pin_toggled(
      [this](int entity_id, int kind, int index) {
        handlePreviewPinToggled(entity_id, kind, index);
      });
  component.on_attachment_preview_close_requested(
      [this](int entity_id, int kind, int index) {
        handlePreviewClose(entity_id, kind, index);
      });
  component.on_attachment_preview_focus_changed([this](bool focused) {
    g_runtime_global_context.setAttachmentPreviewHasInputFocus(focused);
  });
  component.on_attachment_preview_transform_edited(
      [this](int entity_id, int kind, int index, float pos_x, float pos_y,
             float pos_z, float rot_x, float rot_y, float rot_z, float scale_x,
             float scale_y, float scale_z) {
        applyPreviewTransform(entity_id, kind, index, pos_x, pos_y, pos_z, rot_x,
                              rot_y, rot_z, scale_x, scale_y, scale_z);
      });
  component.on_attachment_preview_camera_edited(
      [this](int entity_id, int kind, int index, float fov, float near_clip,
             float far_clip, bool is_main, bool commit) {
        applyPreviewCamera(entity_id, kind, index, fov, near_clip, far_clip,
                           is_main, commit);
      });
  component.on_attachment_preview_light_edited(
      [this](int entity_id, int kind, int index, int light_type, float color_r,
             float color_g, float color_b, float intensity, bool enabled,
             float range, bool commit) {
        applyPreviewLight(entity_id, kind, index, light_type, color_r, color_g,
                          color_b, intensity, enabled, range, commit);
      });
  component.on_attachment_preview_fog_edited(
      [this](int entity_id, int kind, int index, bool enabled, bool volumetric,
             float density, float falloff, float view_distance, float albedo_r,
             float albedo_g, float albedo_b, float scattering_g, bool commit) {
        applyPreviewFog(entity_id, kind, index, enabled, volumetric, density, falloff,
                        view_distance, albedo_r, albedo_g, albedo_b, scattering_g,
                        commit);
      });
  component.on_attachment_preview_collider_edited(
      [this](int entity_id, int kind, int index, int shape, int body, float layer,
             float mask, float box_x, float box_y, float box_z, float sphere_radius,
             float capsule_radius, float capsule_height, bool commit) {
        applyPreviewCollider(entity_id, kind, index, shape, body, layer, mask, box_x,
                             box_y, box_z, sphere_radius, capsule_radius, capsule_height,
                             commit);
      });
  component.on_attachment_preview_character_controller_edited(
      [this](int entity_id, int kind, int index, float radius, float height,
             float slope_limit, float step_height, float snap, float skin, float mask,
             bool commit) {
        applyPreviewCharacterController(entity_id, kind, index, radius, height,
                                        slope_limit, step_height, snap, skin, mask,
                                        commit);
      });
  component.on_attachment_preview_color_hex_entered(
      [this](int entity_id, int kind, int index, const slint::SharedString& hex) {
        applyPreviewColorHex(entity_id, kind, index, hex);
      });
  component.on_attachment_preview_unique_remove(
      [this](int entity_id, int kind, int index) {
        applyPreviewUniqueRemove(entity_id, kind, index);
      });
  component.on_attachment_preview_tree_canvas(
      [this](int entity_id, int kind, int index) {
        (void)kind;
        (void)index;
        applyPreviewTreeCanvas(entity_id);
      });
  component.on_attachment_preview_behaviour_remove(
      [this](int entity_id, int kind, int index) {
        applyPreviewBehaviourRemove(entity_id, kind, index);
      });
  component.on_attachment_preview_behaviour_prop(
      [this](int entity_id, int kind, int index, int behaviour_id,
             const slint::SharedString& key, const slint::SharedString& text,
             float number, bool bool_value, bool commit) {
        applyPreviewBehaviourProp(entity_id, kind, index, behaviour_id,
                                  eastl::string(key.data()),
                                  eastl::string(text.data()), number, bool_value,
                                  commit);
      });
  component.on_attachment_preview_modifier_remove(
      [this](int entity_id, int kind, int index) {
        applyPreviewModifierRemove(entity_id, kind, index);
      });
  component.on_attachment_preview_modifier_enabled(
      [this](int entity_id, int kind, int index, bool enabled) {
        applyPreviewModifierEnabled(entity_id, kind, index, enabled);
      });
  component.on_attachment_preview_modifier_field(
      [this](int entity_id, int kind, int index, const slint::SharedString& key,
             const slint::SharedString& text, float number, bool bool_value,
             bool commit) {
        applyPreviewModifierField(entity_id, kind, index, eastl::string(key.data()),
                                  eastl::string(text.data()), number, bool_value,
                                  commit);
      });

  component.on_inspector_transform_edited(UiCallbackBinder::bind(
      m_ui_host,
      [](UiHost& host) { host.enqueue(UiEvent::simple(UiEventKind::inspectorTransformEdited)); }));

  component.on_inspector_mesh_preview_orbit([this](float delta_x, float delta_y) {
    m_inspector_mesh_preview.orbit(delta_x, delta_y);
    tickInspectorMeshPreview();
  });
  component.on_inspector_mesh_preview_zoom([this](float delta) {
    m_inspector_mesh_preview.zoom(delta);
    tickInspectorMeshPreview();
  });
  component.on_inspector_mesh_preview_reset([this]() {
    m_inspector_mesh_preview.resetView();
    tickInspectorMeshPreview();
  });
  component.on_inspector_activated([this]() { onInspectorActivated(); });
  component.on_mesh_expand_hierarchy_toggled([this](bool checked) {
    commitMeshExpandHierarchy(checked);
  });
  component.on_mesh_material_unlit_toggled([this](bool checked) {
    commitMeshMaterialUnlit(checked);
  });
  component.on_mesh_material_double_sided_toggled([this](bool checked) {
    commitMeshMaterialDoubleSided(checked);
  });
  component.on_mesh_material_scalar_committed(
      [this](int field, float a, float b, float c, float d, bool commit) {
        applyMeshMaterialScalar(field, a, b, c, d, commit);
      });
  component.on_color_hex_entered(
      [this](int target, const slint::SharedString& hex) {
        applyInspectorColorHex(target, hex);
      });
  component.on_mesh_material_reset_requested([this]() { commitMeshMaterialReset(); });
  component.on_mesh_slot_pick_requested([this](int slot) { commitMeshSlotPick(slot); });
  component.on_mesh_slot_clear_requested([this](int slot) { commitMeshSlotClear(slot); });
  component.on_mesh_slot_drop_requested([this](int slot, const slint::SharedString& path) {
    commitMeshSlotDrop(slot, eastl::string(path.data()));
  });
  component.on_inspector_animation_clip_drop_requested(
      [this](int drop_target, const slint::SharedString& path) {
        commitAnimationClipDrop(drop_target, eastl::string(path.data()));
      });
  {
    auto ends_with = [](std::string_view value, std::string_view suffix) {
      return value.size() >= suffix.size() &&
             value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    auto& drag = component.global<EditorAssetDrag>();
    drag.on_path_to_transfer([ends_with](const slint::SharedString& path) {
      const std::string_view view(path.data(), path.size());
      if (ends_with(view, ".texture.yaml") ||
          ends_with(view, ".animation.yaml") ||
          ends_with(view, ".anim.asset")) {
        return slint::DataTransfer(path);
      }
      return slint::DataTransfer();
    });
    drag.on_transfer_to_path([](const slint::DataTransfer& data) {
      return data.plain_text().value_or(slint::SharedString());
    });
    drag.on_can_drop_texture([ends_with](const slint::DataTransfer& data) {
      const auto text = data.plain_text();
      if (!text.has_value()) {
        return false;
      }
      return ends_with(std::string_view(text->data(), text->size()), ".texture.yaml");
    });
    drag.on_can_drop_clip([ends_with](const slint::DataTransfer& data) {
      const auto text = data.plain_text();
      if (!text.has_value()) {
        return false;
      }
      const std::string_view view(text->data(), text->size());
      return ends_with(view, ".animation.yaml") ||
             ends_with(view, ".anim.asset");
    });
  }

  component.on_inspector_field_focus_changed([this](int field_id, bool focused) {
    if (focused) {
      m_inspector_focused_field = field_id;
      m_inspector_last_edited_field = field_id;
    } else if (m_inspector_focused_field == field_id) {
      m_inspector_focused_field = -1;
    }
  });

  component.on_inspector_field_text_committed(
      [this](int field_id, const slint::SharedString& text) {
        if (!m_window_component) {
          return;
        }
        char* end = nullptr;
        const float parsed = std::strtof(text.data(), &end);
        if (end == text.data()) {
          m_inspector_focused_field = -1;
          syncInspectorFromSelection();
          return;
        }
        m_inspector_last_edited_field = field_id;
        m_inspector_focused_field = -1;
        auto& ui = *m_window_component;
        switch (field_id) {
          case 0:
            ui->set_inspector_pos_x(parsed);
            ui->set_inspector_pos_x_mixed(false);
            break;
          case 1:
            ui->set_inspector_pos_y(parsed);
            ui->set_inspector_pos_y_mixed(false);
            break;
          case 2:
            ui->set_inspector_pos_z(parsed);
            ui->set_inspector_pos_z_mixed(false);
            break;
          case 3:
            ui->set_inspector_rot_x(parsed);
            ui->set_inspector_rot_x_mixed(false);
            break;
          case 4:
            ui->set_inspector_rot_y(parsed);
            ui->set_inspector_rot_y_mixed(false);
            break;
          case 5:
            ui->set_inspector_rot_z(parsed);
            ui->set_inspector_rot_z_mixed(false);
            break;
          case 6:
            ui->set_inspector_scale_x(parsed);
            ui->set_inspector_scale_x_mixed(false);
            break;
          case 7:
            ui->set_inspector_scale_y(parsed);
            ui->set_inspector_scale_y_mixed(false);
            break;
          case 8:
            ui->set_inspector_scale_z(parsed);
            ui->set_inspector_scale_z_mixed(false);
            break;
          case 9:
            ui->set_inspector_quat_x(parsed);
            break;
          case 10:
            ui->set_inspector_quat_y(parsed);
            break;
          case 11:
            ui->set_inspector_quat_z(parsed);
            break;
          case 12:
            ui->set_inspector_quat_w(parsed);
            break;
          default:
            break;
        }
        if (const auto host = m_ui_host.lock()) {
          host->enqueue(UiEvent::simple(UiEventKind::inspectorTransformEdited));
        }
      });

  component.on_inspector_rotation_mode_changed([this](bool euler) {
    m_inspector_rotation_mode = euler ? InspectorRotationEditMode::euler
                                      : InspectorRotationEditMode::quaternion;
    if (m_window_component) {
      (*m_window_component)->set_inspector_rotation_edit_mode_euler(euler);
    }
    m_inspector_focused_field = -1;
    syncInspectorFromSelection();
  });

  component.on_inspector_scale_link_toggled([this](bool linked) {
    m_inspector_scale_link = linked;
    if (m_window_component) {
      (*m_window_component)->set_inspector_scale_link_enabled(linked);
    }
  });

  component.on_inspector_multi_edit_mode_changed([this](bool absolute) {
    m_inspector_multi_edit_mode = absolute ? InspectorMultiEditMode::absolute
                                           : InspectorMultiEditMode::delta;
    if (m_window_component) {
      (*m_window_component)->set_inspector_multi_edit_absolute(absolute);
    }
    m_inspector_focused_field = -1;
    syncInspectorFromSelection();
  });

  component.on_inspector_add_behaviour([this](const slint::SharedString& type) {
    applyInspectorAddBehaviour(eastl::string(type.data()));
  });
  component.on_inspector_remove_behaviour([this](int behaviour_id) {
    applyInspectorRemoveBehaviour(static_cast<BehaviourId>(behaviour_id));
  });
  component.on_inspector_reorder_behaviour([this](int from_index, int to_index) {
    applyInspectorReorderBehaviours(static_cast<size_t>(from_index),
                                    static_cast<size_t>(to_index));
  });
  component.on_inspector_open_behaviour_script(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& type_name) {
        host.enqueue(UiEvent::withPath(UiEventKind::openBehaviourInExternalEditor,
                                       eastl::string(type_name.data())));
      }));
  component.on_inspector_commit_behaviour_prop(
      [this](int behaviour_id, const slint::SharedString& key,
             const slint::SharedString& text, float number, bool flag, bool commit) {
        applyInspectorBehaviourPropertyCommit(static_cast<BehaviourId>(behaviour_id),
                                              eastl::string(key.data()),
                                              eastl::string{}, eastl::string(text.data()),
                                              number, flag, commit);
      });
  component.on_inspector_add_skeleton_modifier([this](const slint::SharedString& type) {
    applyInspectorAddSkeletonModifier(eastl::string(type.data()));
  });
  component.on_inspector_remove_skeleton_modifier([this](int modifier_index) {
    applyInspectorRemoveSkeletonModifier(static_cast<size_t>(modifier_index));
  });
  component.on_inspector_reorder_skeleton_modifier([this](int from_index, int to_index) {
    applyInspectorReorderSkeletonModifiers(static_cast<size_t>(from_index),
                                           static_cast<size_t>(to_index));
  });
  component.on_inspector_set_skeleton_modifier_enabled([this](int modifier_index, bool enabled) {
    applyInspectorSkeletonModifierEnabledCommit(static_cast<size_t>(modifier_index), enabled);
  });
  component.on_inspector_commit_skeleton_modifier_field(
      [this](int modifier_index, const slint::SharedString& key,
             const slint::SharedString& text, float number, bool flag, bool commit) {
        applyInspectorSkeletonModifierFieldCommit(static_cast<size_t>(modifier_index),
                                                eastl::string(key.data()),
                                                eastl::string(text.data()), number, flag,
                                                commit);
      });
  component.on_inspector_camera_edited([this](bool commit) { applyInspectorCamera(commit); });
  component.on_inspector_camera_follow_edited(
      [this](bool commit) { applyInspectorCameraFollow(commit); });
  component.on_inspector_tether_edited(
      [this](bool commit) { applyInspectorTether(commit); });
  component.on_inspector_light_edited([this](bool commit) { applyInspectorLight(commit); });
  component.on_inspector_fog_edited([this](bool commit) { applyInspectorFog(commit); });
  component.on_inspector_environment_edited(
      [this](bool commit) { applyInspectorEnvironment(commit); });
  component.on_inspector_collider_edited(
      [this](bool commit) { applyInspectorCollider(commit); });
  component.on_inspector_character_controller_edited(
      [this](bool commit) { applyInspectorCharacterController(commit); });
  component.on_inspector_groups_edited([this]() { applyInspectorGroups(); });
  component.on_inspector_add_unique_attachment(
      [this](const slint::SharedString& kind) {
        applyInspectorAddUniqueAttachment(eastl::string(kind.data()));
      });
  component.on_inspector_remove_unique_attachment(
      [this](const slint::SharedString& kind) {
        applyInspectorRemoveUniqueAttachment(eastl::string(kind.data()));
      });
  component.on_inspector_add_clip([this]() { applyInspectorAddClipRow(); });
  component.on_inspector_remove_clip(
      [this](int entry_index) { applyInspectorRemoveClipRow(entry_index); });
  component.on_inspector_commit_animation_clip(
      [this](int entry_index, const slint::SharedString& clip_name,
             const slint::SharedString& clip_guid) {
        applyInspectorAnimationClipCommit(entry_index, eastl::string(clip_name.data()),
                                        eastl::string(clip_guid.data()));
      });
  component.on_inspector_open_clip_picker(
      [this](int target_index) { applyInspectorOpenClipPicker(target_index); });
  component.on_inspector_pick_clip_choice(
      [this](const slint::SharedString& guid, const slint::SharedString& stem,
             const slint::SharedString& display) {
        applyInspectorPickClipChoice(eastl::string(guid.data()),
                                     eastl::string(stem.data()),
                                     eastl::string(display.data()));
      });

  component.on_transform_mode_selected([](int mode) {
    if (!g_runtime_global_context.m_render_system) {
      return;
    }
    TransformGizmoMode gizmo_mode = TransformGizmoMode::none;
    switch (mode) {
      case 1:
        gizmo_mode = TransformGizmoMode::translate;
        break;
      case 2:
        gizmo_mode = TransformGizmoMode::rotate;
        break;
      case 3:
        gizmo_mode = TransformGizmoMode::scale;
        break;
      default:
        gizmo_mode = TransformGizmoMode::none;
        break;
    }
    g_runtime_global_context.m_render_system->setTransformGizmoMode(gizmo_mode);
    if (g_runtime_global_context.m_slint_system) {
      g_runtime_global_context.m_slint_system->syncTransformToolbarFromEngine();
    }
  });

  component.on_gizmo_space_toggled([this]() {
    if (g_runtime_global_context.m_render_system) {
      g_runtime_global_context.m_render_system->toggleTransformGizmoSpace();
      syncTransformToolbarFromEngine();
    }
  });

  component.on_scene_gizmos_toggled([this]() {
    if (g_runtime_global_context.m_render_system) {
      g_runtime_global_context.m_render_system->toggleSceneGizmosVisible();
    }
  });

  component.on_collision_gizmos_toggled([this]() {
    if (g_runtime_global_context.m_render_system) {
      g_runtime_global_context.m_render_system->toggleCollisionGizmosVisible();
    }
  });

  component.on_browser_refresh_requested(
      [this]() { requestContentBrowserButtonRefresh(); });
  component.on_browser_import_requested([this]() { queueOpenImportFileDialog(); });
  component.on_browser_new_scene_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::newSceneAsset,
                                       eastl::string(path.data())));
      }));
  component.on_browser_new_folder_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::newFolder,
                                       eastl::string(path.data())));
      }));
  component.on_browser_rename_requested(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, const slint::SharedString& path) {
        if (m_browser_selected_grid_paths.size() > 1) {
          return;
        }
        host.enqueue(UiEvent::withPath(UiEventKind::browserRename,
                                       eastl::string(path.data())));
      }));
  component.on_browser_delete_requested(
      [this](const slint::SharedString& path) {
        requestBrowserDelete(eastl::string(path.data()));
      });
  component.on_browser_inline_rename_commit(
      [this](const slint::SharedString& name) {
        commitBrowserInlineRename(eastl::string(name.data()));
      });
  component.on_browser_inline_rename_cancel(
      [this]() { cancelBrowserInlineRename(); });
  component.on_history_filter_changed([this]() { syncHistoryPanel(); });
  component.on_history_entry_clicked([this](int stack, int index) {
    jumpHistory(stack, index);
  });
  component.on_console_clear_clicked([this]() {
    ConsoleRing::instance().clear();
    syncConsolePanel();
  });
  component.on_console_collapse_toggled([this]() {
    if (m_window_component) {
      consoleViewSettings().collapse =
          m_window_component->operator->()->get_console_collapse();
    }
    syncConsolePanel();
  });
  component.on_console_clear_on_play_toggled([this]() {
    if (!m_window_component) {
      return;
    }
    auto& ui = *m_window_component->operator->();
    const bool enabled = ui.get_console_clear_on_play();
    consoleViewSettings().clear_on_play = enabled;
    if (PlaySessionController* session =
            g_runtime_global_context.m_play_session.get()) {
      session->setClearOnPlay(enabled);
    }
  });
  component.on_console_error_pause_toggled([this]() {
    if (!m_window_component) {
      return;
    }
    auto& ui = *m_window_component->operator->();
    const bool enabled = ui.get_console_error_pause();
    consoleViewSettings().error_pause = enabled;
    if (PlaySessionController* session =
            g_runtime_global_context.m_play_session.get()) {
      session->setErrorPause(enabled);
    }
  });
  component.on_console_filter_changed([this]() {
    if (m_window_component) {
      auto& ui = *m_window_component->operator->();
      consoleViewSettings().show_log = ui.get_console_filter_log();
      consoleViewSettings().show_warning = ui.get_console_filter_warning();
      consoleViewSettings().show_error = ui.get_console_filter_error();
    }
    syncConsolePanel();
  });
  component.on_console_search_edited([this]() {
    if (m_window_component) {
      consoleViewSettings().search =
          m_window_component->operator->()->get_console_search_text().data();
    }
    syncConsolePanel();
  });
  component.on_console_row_selected([this](int index) {
    if (!m_window_component) {
      return;
    }
    auto& ui = *m_window_component->operator->();
    ui.set_console_selected_index(index);
    consoleViewSettings().selected = index;
    const auto rows = ui.get_console_rows();
    if (!rows || index < 0 ||
        static_cast<std::size_t>(index) >= rows->row_count()) {
      ui.set_console_detail_text(slint::SharedString());
      ui.set_console_detail_stack(slint::SharedString());
      return;
    }
    const ConsoleRow row =
        rows->row_data(static_cast<std::size_t>(index)).value();
    ui.set_console_detail_text(row.text);
    ui.set_console_detail_stack(row.stack);
  });
  component.on_browser_delete_confirmed([this]() {
    hideBrowserDeleteDialog();
    applyPendingBrowserDelete();
  });
  component.on_browser_delete_cancelled([this]() {
    hideBrowserDeleteDialog();
    m_pending_browser_delete = {};
    m_pending_browser_delete_after_dirty = false;
  });
  component.on_browser_duplicate_scene_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::duplicateSceneAsset,
                                       eastl::string(path.data())));
      }));
  component.on_browser_open_scene_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::openSceneAsset,
                                       eastl::string(path.data())));
      }));
  component.on_browser_grid_select(
      [this](const slint::SharedString& path, bool ctrl, bool shift) {
        applyBrowserGridSelection(eastl::string(path.data()), ctrl, shift);
      });
  component.on_browser_item_double_clicked(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::openScriptInExternalEditor,
                                       eastl::string(path.data())));
      }));
  component.on_browser_sort_clicked([this](int column) {
    applyBrowserGridSort(column);
  });
  component.on_import_mesh_confirmed([this]() { completePendingMeshImport(); });
  component.on_import_mesh_cancelled([this]() {
    m_pending_mesh_import_paths.clear();
    if (m_window_component) {
      m_window_component->operator->()->set_import_mesh_dialog_visible(false);
    }
  });
  component.on_project_settings_opened([this]() {
    if (!m_window_component) {
      return;
    }
    auto& ui = *m_window_component->operator->();
    ProjectInfo info{};
    if (g_runtime_global_context.m_file_system) {
      const std::filesystem::path root =
          g_runtime_global_context.m_file_system->getProjectRoot();
      if (!root.empty()) {
        readProjectFile(root, info);
      }
    }
    auto fmt = [](float v) {
      char buf[32]{};
      std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(v));
      return slint::SharedString(buf);
    };
    ui.set_ps_font_file(slint::SharedString(info.ui_theme.font_file.c_str()));
    ui.set_ps_font_family(slint::SharedString(info.ui_theme.font_family.c_str()));
    ui.set_ps_reference_width(fmt(info.ui_theme.reference_width));
    ui.set_ps_reference_height(fmt(info.ui_theme.reference_height));
    ui.set_ps_default_font_size(fmt(info.ui_theme.default_font_size));
    ui.set_ps_version_font_size(fmt(info.ui_theme.version_font_size));
    ui.set_ps_credits_title_font_size(fmt(info.ui_theme.credits_title_font_size));
    ui.set_ps_pause_title_font_size(fmt(info.ui_theme.pause_title_font_size));
    ui.set_ps_settings_title_font_size(fmt(info.ui_theme.settings_title_font_size));
    ui.set_ps_settings_label_font_size(fmt(info.ui_theme.settings_label_font_size));
    ui.set_ps_group_credits_title_font_size(
        fmt(info.ui_theme.group_credits_title_font_size));
    ui.set_ps_group_credits_title_scale(
        fmt(info.ui_theme.group_credits_title_scale));
    ui.set_ps_popup_menu_scale_divisor(fmt(info.ui_theme.popup_menu_scale_divisor));
    ui.set_ps_menu_left_fraction(fmt(info.ui_theme.menu_left_fraction));
    ui.set_ps_menu_top_fraction(fmt(info.ui_theme.menu_top_fraction));
    ui.set_ps_menu_item_separation(fmt(info.ui_theme.menu_item_separation));
    ui.set_ps_cursor_mode(slint::SharedString(
        info.input_settings.cursor_mode.empty()
            ? "follow_mouse"
            : info.input_settings.cursor_mode.c_str()));
    ui.set_ps_menu_cursor_texture(
        slint::SharedString(info.input_settings.menu_cursor_texture.c_str()));
    ui.set_ps_gameplay_cursor_texture(
        slint::SharedString(info.input_settings.gameplay_cursor_texture.c_str()));
    ui.set_ps_stick_inner_deadzone(
        fmt(info.input_settings.virtual_stick_inner_deadzone));
    ui.set_ps_stick_outer_deadzone(
        fmt(info.input_settings.virtual_stick_outer_deadzone));
    ui.set_ps_mouse_sensitivity(fmt(info.input_settings.mouse_sensitivity));
    ui.set_ps_pan_smoothing(fmt(info.input_settings.pan_smoothing));
    const ExternalEditorSettings ext_editor =
        ExternalEditorSettingsStore::load();
    ui.set_ps_external_editor_exe(
        slint::SharedString(ext_editor.executable.c_str()));
    ui.set_ps_external_editor_args(
        slint::SharedString(ext_editor.args_template.c_str()));
    ui.set_project_settings_dialog_visible(true);
  });
  component.on_project_settings_saved([this]() {
    if (!m_window_component || !g_runtime_global_context.m_file_system) {
      return;
    }
    auto& ui = *m_window_component->operator->();
    const std::filesystem::path root =
        g_runtime_global_context.m_file_system->getProjectRoot();
    ProjectInfo info{};
    if (root.empty() || !readProjectFile(root, info)) {
      ui.set_project_settings_dialog_visible(false);
      return;
    }
    auto parse_float = [](const slint::SharedString& s, float fallback) {
      char* end = nullptr;
      const float v = std::strtof(s.data(), &end);
      return (end != s.data() && std::isfinite(v)) ? v : fallback;
    };
    info.ui_theme.font_file = ui.get_ps_font_file().data();
    info.ui_theme.font_family = ui.get_ps_font_family().data();
    info.ui_theme.reference_width =
        parse_float(ui.get_ps_reference_width(), info.ui_theme.reference_width);
    info.ui_theme.reference_height =
        parse_float(ui.get_ps_reference_height(), info.ui_theme.reference_height);
    info.ui_theme.default_font_size =
        parse_float(ui.get_ps_default_font_size(), info.ui_theme.default_font_size);
    info.ui_theme.version_font_size =
        parse_float(ui.get_ps_version_font_size(), info.ui_theme.version_font_size);
    info.ui_theme.credits_title_font_size = parse_float(
        ui.get_ps_credits_title_font_size(), info.ui_theme.credits_title_font_size);
    info.ui_theme.pause_title_font_size = parse_float(
        ui.get_ps_pause_title_font_size(), info.ui_theme.pause_title_font_size);
    info.ui_theme.settings_title_font_size = parse_float(
        ui.get_ps_settings_title_font_size(), info.ui_theme.settings_title_font_size);
    info.ui_theme.settings_label_font_size = parse_float(
        ui.get_ps_settings_label_font_size(), info.ui_theme.settings_label_font_size);
    info.ui_theme.group_credits_title_font_size =
        parse_float(ui.get_ps_group_credits_title_font_size(),
                    info.ui_theme.group_credits_title_font_size);
    info.ui_theme.group_credits_title_scale =
        parse_float(ui.get_ps_group_credits_title_scale(),
                    info.ui_theme.group_credits_title_scale);
    info.ui_theme.popup_menu_scale_divisor = parse_float(
        ui.get_ps_popup_menu_scale_divisor(), info.ui_theme.popup_menu_scale_divisor);
    info.ui_theme.menu_left_fraction =
        parse_float(ui.get_ps_menu_left_fraction(), info.ui_theme.menu_left_fraction);
    info.ui_theme.menu_top_fraction =
        parse_float(ui.get_ps_menu_top_fraction(), info.ui_theme.menu_top_fraction);
    info.ui_theme.menu_item_separation = parse_float(
        ui.get_ps_menu_item_separation(), info.ui_theme.menu_item_separation);
    info.input_settings.cursor_mode = ui.get_ps_cursor_mode().data();
    info.input_settings.menu_cursor_texture =
        ui.get_ps_menu_cursor_texture().data();
    info.input_settings.gameplay_cursor_texture =
        ui.get_ps_gameplay_cursor_texture().data();
    info.input_settings.virtual_stick_inner_deadzone = parse_float(
        ui.get_ps_stick_inner_deadzone(),
        info.input_settings.virtual_stick_inner_deadzone);
    info.input_settings.virtual_stick_outer_deadzone = parse_float(
        ui.get_ps_stick_outer_deadzone(),
        info.input_settings.virtual_stick_outer_deadzone);
    info.input_settings.mouse_sensitivity = parse_float(
        ui.get_ps_mouse_sensitivity(), info.input_settings.mouse_sensitivity);
    info.input_settings.pan_smoothing =
        parse_float(ui.get_ps_pan_smoothing(), info.input_settings.pan_smoothing);
    if (writeProjectInfo(info)) {
      GameShell::instance().reloadProjectConfig();
    }
    ExternalEditorSettings ext_editor{};
    ext_editor.executable = ui.get_ps_external_editor_exe().data();
    ext_editor.args_template = ui.get_ps_external_editor_args().data();
    if (!ext_editor.executable.empty()) {
      ExternalEditorSettingsStore::save(ext_editor);
    }
    ui.set_project_settings_dialog_visible(false);
  });
  component.on_project_settings_cancelled([this]() {
    if (m_window_component) {
      m_window_component->operator->()->set_project_settings_dialog_visible(false);
    }
  });
  component.on_piercing_entity_selected([this](const int entity_id) {
    onPiercingMenuEntitySelected(static_cast<EntityId>(entity_id));
  });
  component.on_piercing_menu_dismissed([this]() { hidePiercingMenu(); });
  component.on_view_menu_dismissed([this]() {
    if (m_window_component) {
      m_window_component->operator->()->set_view_menu_visible(false);
    }
  });
  component.on_view_align_view_to_camera_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::alignViewToCamera));
      }));
  component.on_view_align_camera_to_view_requested(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::alignCameraToView));
      }));
  component.on_profiler_dock_toggled([this]() { toggleProfilerDock(); });
  bindRenderGraphCallbacks(component);
  component.on_slint_preview_file_selected([this](int index) {
    m_slint_preview.selectFile(index);
  });
  component.on_slint_preview_focus_requested([this]() { focusSlintPreviewDock(); });
  component.on_slint_preview_node_selected([this](int node) { m_slint_preview.selectNode(node); });
  component.on_slint_preview_length_changed(
      [this](int slot, const slint::SharedString& text) {
        m_slint_preview.handleLengthEdit(slot, std::string_view(text), m_design_pointer_x);
      });
  component.on_slint_preview_component_dropped([this](const slint::SharedString& kind) {
    m_slint_preview.dropComponent(std::string(std::string_view(kind)));
  });
  component.on_slint_preview_new_page_requested([this]() { m_slint_preview.newPage(); });
  component.on_slint_preview_save_requested([this]() { m_slint_preview.save(); });
  component.on_slint_preview_discard_requested([this]() { m_slint_preview.discard(); });
  component.on_slint_preview_canvas_clicked(
      [this](float x, float y) { m_slint_preview.clickCanvas(x, y); });
  component.on_designer_control_name_committed([this](const slint::SharedString& name) {
    m_slint_preview.commitControlName(std::string_view(name));
  });
  component.on_designer_control_type_committed([this](const slint::SharedString& type) {
    m_slint_preview.commitControlType(std::string_view(type));
  });
  component.on_designer_property_index_selected(
      [this](int idx) { m_slint_preview.selectPropertyIndex(idx); });
  component.on_designer_property_direction_toggled(
      [this](bool in_out) { m_slint_preview.togglePropertyDirection(in_out); });
  component.on_designer_property_default_committed([this](const slint::SharedString& val) {
    m_slint_preview.commitPropertyDefault(std::string_view(val));
  });
  component.on_designer_layout_field_committed(
      [this](const slint::SharedString& field, const slint::SharedString& val) {
        m_slint_preview.commitLayoutField(std::string_view(field), std::string_view(val));
      });
  component.on_designer_control_text_committed([this](const slint::SharedString& text) {
    m_slint_preview.commitControlText(std::string_view(text));
  });
  component.on_designer_add_property_requested(
      [this](const slint::SharedString& name, const slint::SharedString& type, bool in_out,
             const slint::SharedString& def) {
        m_slint_preview.addProperty(std::string_view(name), std::string_view(type), in_out,
                                    std::string_view(def));
      });
  component.on_profiler_frame_clicked([this](int index) {
    m_profiler_selected_index = index;
    syncFrameTimingUi();
  });
  component.on_browser_folder_selected(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, const slint::SharedString& path) {
        g_runtime_global_context.setContentBrowserHasInputFocus(true);
        m_tree_folder_handled_by_slint = true;
        clearBrowserGridSelection();
        host.enqueue(UiEvent::withPath(UiEventKind::browserFolderSelected,
                                     eastl::string(path.data())));
      }));
  component.on_browser_folder_toggle(UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, const slint::SharedString& path) {
        m_tree_folder_handled_by_slint = true;
        host.enqueue(UiEvent::withPath(UiEventKind::browserFolderToggle,
                                     eastl::string(path.data())));
      }));
  component.on_browser_item_press(
      [this](const slint::SharedString& path, float x, float y) {
        const auto services = lockServices();
        if (!services || !services->content_browser) {
          return;
        }
        services->content_browser->dragController().beginPress(
            eastl::string(path.data()), x, y);
        m_drop_highlight_path.clear();
        m_viewport_drop_active = false;
        // Do not rebuild the grid here — replacing the model mid-press clears
        // thumbnails and can drop the TouchArea before item-release fires.
        if (m_window_component) {
          auto& ui = *m_window_component->operator->();
          ui.set_browser_drop_highlight_path(slint::SharedString());
          ui.set_browser_viewport_drop_active(false);
        }
      });
  component.on_browser_item_move(
      [this](const slint::SharedString& path, float x, float y) {
        (void)path;
        const auto services = lockServices();
        if (!services || !services->content_browser) {
          return;
        }
        services->content_browser->dragController().updateMove(x, y);
        if (services->content_browser->dragController().isDragging()) {
          updateContentBrowserDragSessionAtCursor();
        }
      });
  component.on_browser_item_release(
      [this](const slint::SharedString& path, float x, float y) {
        (void)x;
        (void)y;
        const auto services = lockServices();
        if (!services || !services->content_browser) {
          return;
        }
        ContentBrowserSystem& browser_system = *services->content_browser;
        ContentBrowserDragController& drag = browser_system.dragController();
        const bool was_dragging = drag.isDragging();

        if (was_dragging) {
          finishContentBrowserDragAtCursor();
          return;
        }

        drag.endPress();
        drag.reset();
        m_drop_highlight_path.clear();
        m_viewport_drop_active = false;
        if (m_window_component) {
          auto& ui = *m_window_component->operator->();
          ui.set_browser_drag_active(false);
          ui.set_browser_drag_source_path(slint::SharedString());
          ui.set_browser_drop_highlight_path(slint::SharedString());
          ui.set_browser_viewport_drop_active(false);
        }

        const eastl::string path_str(path.data());

        // Discrete navigation/open actions are routed through the UiEventQueue
        // so they run on the main thread outside Slint dispatch.
        const ContentEntry* entry = browser_system.findEntry(path_str);
        if (entry && entry->is_directory) {
          if (const auto host = m_ui_host.lock()) {
            host->enqueue(UiEvent::withPath(UiEventKind::browserFolderSelected,
                                            path_str));
          }
          return;
        }

        // ".scene.asset" is 12 chars — a wrong length silently disables open.
        constexpr const char k_scene_suffix[] = ".scene.asset";
        constexpr size_t k_scene_suffix_len = sizeof(k_scene_suffix) - 1u;
        if (path_str.size() >= k_scene_suffix_len &&
            path_str.compare(path_str.size() - k_scene_suffix_len,
                             k_scene_suffix_len, k_scene_suffix) == 0) {
          if (const auto host = m_ui_host.lock()) {
            host->enqueue(
                UiEvent::withPath(UiEventKind::openSceneAsset, path_str));
          }
          return;
        }

        if (isAnimationTreeAssetDescriptorPath(path_str)) {
          if (const auto host = m_ui_host.lock()) {
            host->enqueue(UiEvent::withPath(
                UiEventKind::openAnimationTreeAsset, path_str));
          }
          return;
        }

        if (isMeshAssetDescriptorPath(path_str)) {
          if (const auto host = m_ui_host.lock()) {
            host->enqueue(UiEvent::withPath(UiEventKind::browserMeshAssetSelected,
                                            path_str));
          }
        }
      });

  component.on_browser_search_changed(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& text) {
        host.enqueue(UiEvent::withPath(UiEventKind::browserSearchChanged,
                                     eastl::string(text.data())));
      }));
  component.on_browser_search_focus_changed([](bool focused) {
    browserSearchFocusFlag() = focused;
  });

  component.on_browser_path_segment_clicked(UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::browserPathSegmentClicked,
                                     eastl::string(path.data())));
      }));

  component.on_docking_tab_pressed([this](int widget_id, float x, float y) {
    m_dock_manager.beginDrag(static_cast<DockId>(widget_id), glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_tab_moved([this](float x, float y) {
    if (m_dock_manager.dragNeedsGlobalPointerPoll()) {
      return;
    }
    m_dock_manager.handleDragMove(glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_tab_released([this](float x, float y) {
    if (m_dock_manager.dragNeedsGlobalPointerPoll()) {
      return;
    }
    m_dock_manager.handleDragMove(glm::vec2{x, y});
    m_dock_manager.endDrag();
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_tab_activated([this](int widget_id) {
    m_dock_manager.activateWidget(static_cast<DockId>(widget_id));
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_widget_closed([this](int widget_id) {
    m_dock_manager.closeWidget(static_cast<DockId>(widget_id));
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_splitter_pressed([this](int, float, float) {
    m_splitter_resize_active = true;
  });
  component.on_docking_splitter_moved([this](int node_id, float x, float y) {
    m_dock_manager.resizeSplitter(static_cast<DockId>(node_id), glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_splitter_released([this]() {
    m_splitter_resize_active = false;
    noteDockLayoutSettled();
  });
  component.on_docking_floating_move_pressed([this](int node_id, float x, float y) {
    m_dock_manager.beginFloatingMove(static_cast<DockId>(node_id), glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_floating_resize_pressed([this](int node_id, float x, float y) {
    m_dock_manager.beginFloatingResize(static_cast<DockId>(node_id), glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_floating_moved([this](float x, float y) {
    m_dock_manager.updateFloatingInteraction(glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_floating_released([this]() {
    m_dock_manager.endFloatingInteraction();
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_floating_window_close([this](int node_id) {
    const std::shared_ptr<DockNode> node =
        m_dock_manager.findNode(static_cast<DockId>(node_id));
    if (node && node->isFloating()) {
      if (const auto content = node->floatingContent()) {
        if (const auto widget = content->activeWidget()) {
          m_dock_manager.closeWidget(widget->id());
          m_docking_model_dirty = true;
          noteDockLayoutSettled();
        }
      }
    }
  });

  component.on_docking_tab_pin_pressed([this](int widget_id) {
    if (m_dock_manager.pinWidgetToDefaultEdge(static_cast<DockId>(widget_id))) {
      m_docking_model_dirty = true;
      noteDockLayoutSettled();
    }
  });
  component.on_docking_auto_hide_tab_pressed([this](int widget_id) {
    cancelAutoHideHoverTimer();
    m_dock_manager.toggleAutoHideExpanded(static_cast<DockId>(widget_id));
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_auto_hide_tab_unpin([this](int widget_id) {
    cancelAutoHideHoverTimer();
    m_dock_manager.unpinAutoHide(static_cast<DockId>(widget_id));
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_auto_hide_overlay_minimize([this](int widget_id) {
    m_dock_manager.collapseAutoHide(static_cast<DockId>(widget_id));
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_auto_hide_overlay_close([this](int widget_id) {
    m_dock_manager.closeWidget(static_cast<DockId>(widget_id));
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });
  component.on_docking_auto_hide_overlay_resize_pressed([this](int widget_id, float x,
                                                              float y) {
    m_dock_manager.beginAutoHideResize(static_cast<DockId>(widget_id), glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_auto_hide_overlay_resize_moved([this](int, float x, float y) {
    m_dock_manager.updateAutoHideResize(glm::vec2{x, y});
    m_docking_model_dirty = true;
  });
  component.on_docking_auto_hide_overlay_resize_released([this]() {
    m_dock_manager.endAutoHideResize();
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  });

}

void SlintSystem::applyHotRefreshFollowup(const std::filesystem::path& file) {
  if (m_player_hud_mode) {
    return;
  }
  const SlintHotFollowup follow = slintHotRefreshFollowup(file, true);
  if (!follow.reapply_dock && !follow.rebind_callbacks) {
    return;
  }
  const std::string name = file.filename().string();
  const bool external_panel =
      name == "panel.slint" && file.parent_path().filename() == "extensions";
  if (name == "project_manager.slint") {
    rebindProjectManagerCallbacks();
    return;
  }
  if (m_project_manager_mode || !m_window_component) {
    return;
  }
  if (name == "extension_panel.slint") {
    m_dock_manager.reapplyPanelBesideContentBrowser(DockPanelKind::extension);
  } else if (external_panel) {
    m_dock_manager.reapplyPanelBesideContentBrowser(DockPanelKind::external_panel);
  } else if (name == "floating_panel_window.slint") {
    wireNativeFloatingCallbacks();
  } else if (name == "editor_window.slint") {
    m_dock_manager.reapplyDefaultPlacement();
    bindEditorWindowCallbacks();
    wireNativeFloatingCallbacks();
    noteDockLayoutSettled();
  }
  m_docking_model_dirty = true;
}

void SlintSystem::initialize(const SlintSystemInitInfo& init_info) {
  ASSERT(init_info.window_system);
  m_window_system = init_info.window_system;
  m_ui_host = init_info.ui_host;

  try {
    if (!g_slint_platform_instance) {
      auto platform = std::make_unique<SlintPlatform>(
          m_window_system, init_info.shared_vk_instance,
          init_info.shared_vk_physical_device, init_info.shared_vk_device,
          init_info.shared_vk_queue_family);
      g_slint_platform_instance = platform.get();
      slint::platform::set_platform(std::move(platform));
    }

    if (init_info.project_manager_mode) {
      LOG_INFO("[SlintSystem::initialize] creating Project Manager window");
      m_project_manager_mode = true;
      auto component = ::BlunderPm::ProjectManagerWindow::create();
      component->show();
      m_project_manager_component = component;
      m_project_manager_vm = {};
      m_project_manager_binding.reset();
      m_project_manager_binding.push(m_project_manager_vm, *m_project_manager_component->operator->());

      m_window_adapter = g_slint_platform_instance->getWindowAdapter();
      ASSERT(m_window_adapter);
      m_window_adapter->setOwner(this);

      m_window_system->setNativeEventCallback(
          [this](const SDL_Event& event) { return processEvent(event); });

      syncWindowChromeSize();
      m_force_window_commit = true;
      m_window_adapter->pollDrawableSize();
      m_window_adapter->commitWindowSize(true);
      LOG_INFO("[SlintSystem] project manager initialized");
      return;
    }

    if (init_info.player_hud_mode) {
      LOG_INFO("[SlintSystem::initialize] creating Player HUD window");
      m_player_hud_mode = true;
      GameShell::instance().reloadProjectConfig();
      std::string project_root_str;
      if (g_runtime_global_context.m_file_system) {
        project_root_str =
            g_runtime_global_context.m_file_system->getProjectRoot().generic_string();
      }
      const ProjectUiTheme& ui_theme = GameShell::instance().uiTheme();
      const std::string hud_rel_path(ui_theme.hud_slint_path.c_str());
      if (!hud_rel_path.empty() && !project_root_str.empty()) {
        std::string dyn_err;
        auto dyn = std::make_unique<SlintDynamicHud>();
        if (dyn->loadFromProject(
                std::filesystem::path(project_root_str), hud_rel_path,
                std::string(ui_theme.font_file.c_str()),
                /*show_window=*/true, &dyn_err)) {
          m_dynamic_hud = std::move(dyn);
          SlintDynamicHud::setActiveInstance(m_dynamic_hud.get());
          m_player_hud_component.reset();
          m_player_hud_vm = {};
          m_player_hud_binding.reset();
          m_window_adapter = g_slint_platform_instance->getWindowAdapter();
          ASSERT(m_window_adapter);
          m_window_adapter->setOwner(this);
          m_window_system->setNativeEventCallback(
              [this](const SDL_Event& event) { return processEvent(event); });
          syncWindowChromeSize();
          m_force_window_commit = true;
          m_window_adapter->pollDrawableSize();
          m_window_adapter->commitWindowSize(true);
          LOG_INFO("[SlintSystem] dynamic player HUD initialized: {}",
                   hud_rel_path);
          return;
        }
        LOG_WARN(
            "[SlintSystem] Dynamic HUD '{}' failed ({}); falling back to "
            "built-in PlayerHudWindow",
            hud_rel_path, dyn_err);
        dyn.reset();
      }
      auto component = ::BlunderPlayerHud::PlayerHudWindow::create();
      const std::string configured_font = resolveProjectUiFontPath(
          project_root_str, std::string(ui_theme.font_file.c_str()));
      if (!configured_font.empty()) {
        if (std::optional<slint::SharedString> font_error =
                component->window().window_handle().register_font_from_path(
                    slint::SharedString(configured_font.c_str()))) {
          LOG_WARN("[SlintSystem] Project UI font {} failed: {}", configured_font,
                   font_error->data());
        } else {
          LOG_INFO("[SlintSystem] Registered project UI font {}", configured_font);
        }
      }
      auto note_or = [](GameShellCommand command, auto fallback) {
        if (GameShell::instance().flowOwned()) {
          GameShell::instance().noteCommand(command);
        } else {
          fallback();
        }
      };
      component->on_new_game_clicked([note_or]() {
        note_or(GameShellCommand::NewGame, []() { GameShell::instance().newGame(); });
      });
      component->on_continue_clicked([note_or]() {
        note_or(GameShellCommand::Continue, []() { GameShell::instance().continueGame(); });
      });
      component->on_open_settings_clicked([note_or]() {
        note_or(GameShellCommand::OpenSettings, []() { GameShell::instance().openSettings(); });
      });
      component->on_apply_settings_clicked([this]() {
        if (!m_player_hud_component) {
          return;
        }
        auto& ui = *m_player_hud_component->operator->();
        m_player_hud_binding.pull(ui, m_player_hud_vm);
        copyHudSettingsToShell(m_player_hud_vm, GameShell::instance().settings());
        GameShell::instance().applySettings();
        if (GameShell::instance().flowOwned()) {
          GameShell::instance().noteCommand(GameShellCommand::ApplySettings);
        }
      });
      component->on_close_settings_clicked([note_or]() {
        note_or(GameShellCommand::CloseSettings, []() { GameShell::instance().closeSettings(); });
      });
      component->on_resume_clicked([note_or]() {
        note_or(GameShellCommand::Resume, []() { GameShell::instance().resume(); });
      });
      component->on_save_clicked([]() { GameShell::instance().pauseQuitAction(); });
      component->on_save_game_clicked([note_or]() {
        note_or(GameShellCommand::SaveGame, []() { GameShell::instance().saveGame(); });
      });
      component->on_load_game_clicked([note_or]() {
        note_or(GameShellCommand::LoadGame, []() { GameShell::instance().loadGame(); });
      });
      component->on_quit_to_menu_clicked([note_or]() {
        note_or(GameShellCommand::QuitToMenu, []() { GameShell::instance().quitToMenu(); });
      });
      component->on_quit_clicked([note_or]() {
        note_or(GameShellCommand::Quit, []() { GameShell::instance().quitGame(); });
      });
      component->on_credits_clicked([]() {
        GameShell::instance().setReturnFocusSettings(false);
        if (GameShell::instance().flowOwned()) {
          GameShell::instance().noteCommand(GameShellCommand::Credits);
        }
      });
      component->on_settings_live_clicked([this]() {
        if (!m_player_hud_component) {
          return;
        }
        auto& ui = *m_player_hud_component->operator->();
        m_player_hud_binding.pull(ui, m_player_hud_vm);
        copyHudSettingsToShell(m_player_hud_vm, GameShell::instance().settings());
        GameShell::instance().commitSettings();
      });
      component->on_reset_settings_clicked([this]() {
        if (!m_player_hud_component) {
          return;
        }
        auto& ui = *m_player_hud_component->operator->();
        m_player_hud_binding.pull(ui, m_player_hud_vm);
        GameShell::instance().resetSettingsPage(m_player_hud_vm.settings_tab);
        copyShellSettingsToHud(GameShell::instance().settings(), m_player_hud_vm);
        m_player_hud_binding.push(m_player_hud_vm, ui);
      });
      component->show();
      m_player_hud_component = component;
      m_player_hud_vm = {};
      m_player_hud_binding.reset();
      m_window_adapter = g_slint_platform_instance->getWindowAdapter();
      ASSERT(m_window_adapter);
      m_window_adapter->setOwner(this);
      m_window_system->setNativeEventCallback(
          [this](const SDL_Event& event) { return processEvent(event); });
      syncWindowChromeSize();
      m_force_window_commit = true;
      m_window_adapter->pollDrawableSize();
      m_window_adapter->commitWindowSize(true);
      LOG_INFO("[SlintSystem] player HUD initialized");
      return;
    }

    LOG_INFO(
        "[SlintSystem::initialize] creating Slint editor window and Skia renderer");

    auto component = MainEditorWindow::create();
    if (std::optional<slint::SetRenderingNotifierError> notifier_error =
        component->window().set_rendering_notifier(
          [](slint::RenderingState state,
             slint::GraphicsAPI graphics_api) {
            if (state == slint::RenderingState::RenderingSetup) {
            const char* graphics_api_name =
              graphicsApiToString(graphics_api);
            if (graphics_api == slint::GraphicsAPI::Inaccessible) {
              LOG_INFO(
                "[SlintSystem] Slint rendering setup via {}. "
                "This backend does not expose a native graphics API "
                "handle through the public C++ API; with "
                "RENDERER_SKIA_OPENGL disabled this is the expected "
                "shape for Vulkan-backed Skia.",
                graphics_api_name);
            } else {
              LOG_INFO(
                "[SlintSystem] Slint rendering setup via {}",
                graphics_api_name);
            }
            return;
            }

            if (state == slint::RenderingState::AfterRendering) {
              if (startupCoverIsActive()) {
                startupCoverDismiss();
              }
              return;
            }

            if (state == slint::RenderingState::RenderingTeardown) {
            LOG_INFO(
              "[SlintSystem] Slint rendering teardown for {}",
              graphicsApiToString(graphics_api));
            }
          })) {
      LOG_WARN(
        "[SlintSystem::initialize] failed to install Slint rendering "
        "notifier: {}",
        static_cast<int>(*notifier_error));
      startupCoverDismiss();
    }
    m_window_component = component;
    bindEditorWindowCallbacks();
    component->show();

    seedDockingWorkspace();

    m_window_adapter = g_slint_platform_instance->getWindowAdapter();
    ASSERT(m_window_adapter);
    m_window_adapter->setOwner(this);

    m_child_window_registry.reset(m_window_system);
    m_floating_host.initialize(m_window_system, this);
    wireNativeFloatingCallbacks();

    m_window_system->setNativeEventCallback(
        [this](const SDL_Event& event) { return processEvent(event); });

    syncWindowChromeSize();
    m_force_window_commit = true;
    m_window_adapter->pollDrawableSize();
    m_window_adapter->commitWindowSize(true);
    cacheLayoutRects();
    if (const auto services = lockServices()) {
      if (services->render_system) {
        if (IEditorViewportCamera* camera =
                services->render_system->editorViewportCamera()) {
          syncViewportProjectionMode(camera->getProjectionMode() ==
                                     ProjectionMode::perspective);
        }
      }
    }
    m_open_import_dialog_event = SDL_RegisterEvents(1);
    if (m_open_import_dialog_event == 0) {
      LOG_WARN("[SlintSystem] SDL_RegisterEvents failed for import dialog: {}",
               SDL_GetError());
    }

    LOG_INFO("[SlintSystem] editor initialized");
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::initialize] {}", e.what());
    if (m_dynamic_hud) {
      if (SlintDynamicHud::activeInstance() == m_dynamic_hud.get()) {
        SlintDynamicHud::setActiveInstance(nullptr);
      }
      m_dynamic_hud->unload();
      m_dynamic_hud.reset();
    }
    m_window_component.reset();
    m_player_hud_component.reset();
    m_project_manager_component.reset();
    m_project_manager_mode = false;
    m_player_hud_mode = false;
    m_window_adapter = nullptr;
    if (m_window_system) {
      m_window_system->requestClose();
    }
  } catch (...) {
    LOG_ERROR("[SlintSystem::initialize] unknown exception");
    if (m_dynamic_hud) {
      if (SlintDynamicHud::activeInstance() == m_dynamic_hud.get()) {
        SlintDynamicHud::setActiveInstance(nullptr);
      }
      m_dynamic_hud->unload();
      m_dynamic_hud.reset();
    }
    m_window_component.reset();
    m_player_hud_component.reset();
    m_project_manager_component.reset();
    m_project_manager_mode = false;
    m_player_hud_mode = false;
    m_window_adapter = nullptr;
    if (m_window_system) {
      m_window_system->requestClose();
    }
  }
}

void SlintSystem::presentStartupShell() {
  if (m_project_manager_mode || !m_window_adapter) {
    startupCoverDismiss();
    return;
  }
  m_window_adapter->clearPresentSuppress();
  for (int i = 0; i < 8 && startupCoverIsActive(); ++i) {
    m_window_adapter->renderIfNeeded();
  }
  if (startupCoverIsActive()) {
    LOG_WARN(
        "[SlintSystem] Startup cover still active after present; dismissing");
    startupCoverDismiss();
  }

  auto present_open_progress = [this]() {
    if (!m_window_component) {
      return;
    }
    m_window_component->operator->()->set_open_progress_visible(
        engineOpenProgressIsVisible());
    m_window_component->operator->()->set_open_progress_percent(
        engineOpenProgressPercent());
    m_window_component->operator->()->set_open_progress_caption(
        slint::SharedString(engineOpenProgressCaption()));
    m_window_component->operator->()->set_open_progress_elapsed_seconds(
        engineOpenProgressElapsedSeconds());
    if (m_window_adapter) {
      m_window_adapter->clearPresentSuppress();
      m_window_adapter->renderIfNeeded();
    }
  };

  if (engineOpenProgressTryShow(g_runtime_global_context.hostMode(),
                                g_runtime_global_context.isHeadless(),
                                m_project_manager_mode, m_window_system,
                                present_open_progress)) {
    setBootWorkHeartbeat([]() {
      if (engineOpenProgressPump()) {
        return true;
      }
      g_runtime_global_context.requestQuit();
      return false;
    });
    LOG_INFO("[SlintSystem] Editor open progress overlay shown");
  }
}

void SlintSystem::shutdown() {
  if (m_window_component) {
    persistEditorSessionDockLayout(m_dock_manager);
    if (g_runtime_global_context.m_editor_scene_edit) {
      rememberEditorSessionLiveScenePath(
          g_runtime_global_context.m_editor_scene_edit->activeScenePath());
    }
  }

  m_floating_host.shutdown();
  if (m_rg_dialog_state) {
    std::lock_guard<std::mutex> lock(m_rg_dialog_state->mutex);
    m_rg_dialog_state->alive = false;
  }
  m_rg_dialog_state.reset();
  m_rg_capture_once_pending = false;
  m_rg_panel_focused = false;
  if (g_runtime_global_context.m_render_system) {
    g_runtime_global_context.m_render_system->frameGraphLiveSnapshots()
        .setCaptureEnabled(false);
  }
  m_rg_controller.reset();
  m_anim_tree_controller.reset();
  m_anim_clip_controller.reset();
  m_anim_window_focused = false;
  m_anim_anatomy_synced = false;
  m_anim_anatomy_revision = 0;
  m_anim_clip_last_doc_rev = 0;
  m_anim_clip_last_ctrl_rev = 0;

  if (m_project_manager_component) {
    m_project_manager_component->operator->()->hide();
    m_project_manager_component.reset();
    m_project_manager_binding.reset();
  }

  if (m_dynamic_hud) {
    if (SlintDynamicHud::activeInstance() == m_dynamic_hud.get()) {
      SlintDynamicHud::setActiveInstance(nullptr);
    }
    m_dynamic_hud->unload();
    m_dynamic_hud.reset();
  }

  if (m_player_hud_component) {
    m_player_hud_component->operator->()->hide();
    m_player_hud_component.reset();
    m_player_hud_binding.reset();
  }

  if (m_window_component) {
    m_window_component->operator->()->hide();
    m_window_component.reset();
  }

  if (m_window_system) {
    m_window_system->setNativeEventCallback({});
  }

  m_window_adapter = nullptr;
  m_window_system = nullptr;
  m_project_manager_mode = false;
  m_player_hud_mode = false;
}

void SlintSystem::clearViewportExternalTexture() {
  m_borrowed_viewport_image_bound = false;
  m_borrowed_viewport_vk_image = 0;
  m_force_viewport_image_bind = true;
  m_viewport_frame_ready = false;
  m_viewport_image_stale = true;
  clearBorrowedViewportImageCache();
  if (m_window_component) {
    MainEditorWindow& ui = *m_window_component->operator->();
    ui.set_viewport_image(slint::Image{});
    ui.set_viewport_image_ready(false);
  } else if (m_player_hud_component) {
    ::BlunderPlayerHud::PlayerHudWindow& ui =
        *m_player_hud_component->operator->();
    ui.set_viewport_image(slint::Image{});
    m_player_hud_vm.viewport_image_ready = false;
    m_player_hud_binding.push(m_player_hud_vm, ui);
  } else if (hasDynamicHud()) {
    m_dynamic_hud->setViewportImage(slint::Image{}, false);
  }
  markFullSkiaRefresh();
}

void SlintSystem::clearBorrowedViewportImageCache() {
  for (BorrowedViewportImageCacheEntry& entry : m_borrowed_viewport_cache) {
    entry = {};
  }
}

slint::Image SlintSystem::borrowedViewportImageForHandle(const uint64_t image,
                                                         const uint32_t format,
                                                         const uint32_t layout,
                                                         const uint32_t width,
                                                         const uint32_t height) {
#if !BLUNDER_SLINT_FORK_SKIA
  (void)image;
  (void)format;
  (void)layout;
  (void)width;
  (void)height;
  return {};
#else
  for (BorrowedViewportImageCacheEntry& entry : m_borrowed_viewport_cache) {
    if (entry.vk_image == image && entry.width == width && entry.height == height) {
      return entry.image;
    }
  }

  uint32_t replace_slot = 0;
  for (uint32_t slot = 0; slot < m_borrowed_viewport_cache.size(); ++slot) {
    if (m_borrowed_viewport_cache[slot].vk_image == 0) {
      replace_slot = slot;
      break;
    }
  }

  BorrowedViewportImageCacheEntry& entry = m_borrowed_viewport_cache[replace_slot];
  entry.vk_image = image;
  entry.width = width;
  entry.height = height;
  entry.image = slint::Image::create_from_borrowed_vulkan_texture(
      image, format, layout, slint::Size<uint32_t>{width, height});
  return entry.image;
#endif
}

void SlintSystem::logViewportPresentPathOnce(const bool zero_copy_present) const {
  static bool s_logged = false;
  if (s_logged) {
    return;
  }
  s_logged = true;
  LOG_INFO(
      "[SlintSystem] viewport present path: zero_copy={} shared_device={} "
      "partial_slint={}",
      zero_copy_present, viewportUsesSharedDevice(),
      slintPartialCompositeEnabled());
}

void SlintSystem::applyPendingViewportInvalidate() {
  if (!m_pending_viewport_invalidate ||
      (!m_window_component && !m_player_hud_component && !hasDynamicHud())) {
    return;
  }
  m_pending_viewport_invalidate = false;
  markFullSkiaRefresh();
  m_viewport_image_stale = true;
  m_borrowed_viewport_image_bound = false;
  m_borrowed_viewport_vk_image = 0;
  clearBorrowedViewportImageCache();
  // Match Blender ThemeSpaceView3D / kViewportBackgroundRgb (0.22).
  static const uint8_t k_clear_pixel[4] = {56u, 56u, 56u, 255u};
  setViewportImageInternal(k_clear_pixel, 1u, 1u, true);
  LOG_INFO(
      "[SlintSystem] viewport invalidate: hide 3D image until next render ({}x{} "
      "logical)",
      m_cached_viewport_logical_rect.width,       m_cached_viewport_logical_rect.height);
}

bool SlintSystem::slintPartialCompositeEnabled() const {
  // Player HUD must keep partial dirty-rects enabled: zero-copy borrowed VkImage
  // content changes every GPU frame without a Slint Image property change, and
  // compositeFrame re-marks the full-window viewport rect before each present.
  // Disabling partial here left Rust Skia partial on with no dirty marks → the
  // window stayed on the #383838 clear. Frame-timing overlay still forces a full
  // Skia refresh while visible so Image dirty-rects cannot erase the HUD.
  return slintPartialCompositeEnabledEnv();
}

void SlintSystem::noteViewportLiveAuthoring() {
  m_last_viewport_interaction_ns = SDL_GetTicksNS();
  m_viewport_pacing_interactive = true;
  if (m_window_adapter) {
    m_window_adapter->request_redraw();
  }
}

void SlintSystem::markViewportDirtyRegion() {
  if (!slintPartialCompositeEnabled() || !m_window_adapter) {
    return;
  }
  float vp_x = 0.0f;
  float vp_y = 0.0f;
  float vp_w = 0.0f;
  float vp_h = 0.0f;
  if (m_window_component) {
    const auto& ui = *m_window_component;
    vp_w = ui->get_viewport_width();
    vp_h = ui->get_viewport_height();
    if (vp_w > 0.0f && vp_h > 0.0f) {
      vp_x = ui->get_viewport_origin_x();
      vp_y = ui->get_viewport_origin_y();
    }
  }
  if (vp_w <= 0.0f || vp_h <= 0.0f) {
    const ViewportLogicalRect& viewport = m_cached_viewport_logical_rect;
    vp_x = static_cast<float>(viewport.x);
    vp_y = static_cast<float>(viewport.y);
    vp_w = static_cast<float>(viewport.width);
    vp_h = static_cast<float>(viewport.height);
  }
  if (vp_w <= 0.0f || vp_h <= 0.0f) {
    return;
  }
  m_window_adapter->markSkiaDirtyRegion(vp_x, vp_y, vp_w, vp_h);
}

void SlintSystem::markFrameTimingHudDirtyRegion() {
  if (!frameTimingHudVisible() || !slintPartialCompositeEnabled() ||
      !m_window_adapter) {
    return;
  }
  float vp_x = 0.0f;
  float vp_y = 0.0f;
  float vp_w = 0.0f;
  float vp_h = 0.0f;
  if (m_window_component) {
    const auto& ui = *m_window_component;
    vp_w = ui->get_viewport_width();
    vp_h = ui->get_viewport_height();
    if (vp_w > 0.0f && vp_h > 0.0f) {
      vp_x = ui->get_viewport_origin_x();
      vp_y = ui->get_viewport_origin_y();
    }
  }
  if (vp_w <= 0.0f || vp_h <= 0.0f) {
    const ViewportLogicalRect& viewport = m_cached_viewport_logical_rect;
    vp_x = static_cast<float>(viewport.x);
    vp_y = static_cast<float>(viewport.y);
    vp_w = static_cast<float>(viewport.width);
    vp_h = static_cast<float>(viewport.height);
  }
  if (vp_w <= 0.0f || vp_h <= 0.0f) {
    return;
  }
  // frame_timing_hud.slint is 268px wide and grows with the pass list.
  constexpr float k_hud_w = 288.0f;
  constexpr float k_hud_h = 480.0f;
  const float width = std::min(k_hud_w, vp_w);
  const float height = std::min(k_hud_h, vp_h);
  const float y = vp_y + 8.0f;
  const float x = m_player_hud_mode
                      ? vp_x + 8.0f
                      : vp_x + std::max(0.0f, vp_w - width - 8.0f);
  m_window_adapter->markSkiaDirtyRegion(x, y, width, height);
}

void SlintSystem::markFullSkiaRefresh() { m_pending_full_skia_refresh = true; }

void SlintSystem::forceNextViewportImageBind() {
  m_force_viewport_image_bind = true;
  m_borrowed_viewport_image_bound = false;
  m_borrowed_viewport_vk_image = 0;
  clearBorrowedViewportImageCache();
  markFullSkiaRefresh();
  markViewportDirtyRegion();
  if (m_window_adapter) {
    m_window_adapter->request_redraw();
  }
}

bool SlintSystem::consumePendingFullSkiaRefresh() {
  if (!m_pending_full_skia_refresh) {
    return false;
  }
  m_pending_full_skia_refresh = false;
  return true;
}

void SlintSystem::setViewportImage(const uint8_t* pixels_rgba, uint32_t width,
                                   uint32_t height, bool request_composite) {
  setViewportImageInternal(pixels_rgba, width, height, false, request_composite);
}

void SlintSystem::setCameraPreviewImage(const uint8_t* pixels_rgba, uint32_t width,
                                        uint32_t height) {
  if (pixels_rgba == nullptr || width == 0 || height == 0 || !m_window_component) {
    return;
  }
  m_camera_preview_image_w = width;
  m_camera_preview_image_h = height;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    // Hand Slint a fresh SharedPixelBuffer every upload: writing in place into
    // a retained buffer detaches Slint's copy-on-write SharedVector and leaves
    // the preview stuck on the first frame ever bound.
    const slint::Image image(slint::SharedPixelBuffer<slint::Rgba8Pixel>(
        width, height, reinterpret_cast<const slint::Rgba8Pixel*>(pixels_rgba)));
    ui->set_camera_preview_image(image);
    m_viewport_frame_ready = true;
    markFullSkiaRefresh();
    if (slintPartialCompositeEnabled()) {
      markViewportDirtyRegion();
    }
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::setCameraPreviewImage] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::setCameraPreviewImage] unknown exception");
  }
}

void SlintSystem::clearCameraPreviewImage() {
  m_camera_preview_image_w = 0;
  m_camera_preview_image_h = 0;
  if (!m_window_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_window_component->operator->()->set_camera_preview_image(slint::Image());
    m_viewport_frame_ready = true;
    markFullSkiaRefresh();
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
  } catch (...) {
  }
}

void SlintSystem::clearInspectorMeshPreviewImage() {
  m_inspector_mesh_preview_image_w = 0;
  m_inspector_mesh_preview_image_h = 0;
  m_inspector_mesh_preview_pixel_buffer.reset();
  m_inspector_mesh_preview_slint_image_bound = false;
  if (!m_window_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    ui->set_inspector_mesh_preview_image(slint::Image());
    ui->set_inspector_mesh_preview_has_image(false);
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
  } catch (...) {
  }
}

void SlintSystem::pushInspectorMeshPreviewToSlint() {
  if (!m_window_component || !m_inspector_mesh_preview.hasRenderableImage()) {
    return;
  }
  const uint8_t* pixels = m_inspector_mesh_preview.rgba().data();
  const uint32_t width = m_inspector_mesh_preview.width();
  const uint32_t height = m_inspector_mesh_preview.height();
  if (pixels == nullptr || width == 0 || height == 0) {
    return;
  }

  const size_t byte_count = static_cast<size_t>(width) * height * 4u;
  const bool size_changed =
      width != m_inspector_mesh_preview_image_w ||
      height != m_inspector_mesh_preview_image_h;
  if (!m_inspector_mesh_preview_pixel_buffer || size_changed) {
    m_inspector_mesh_preview_pixel_buffer =
        slint::SharedPixelBuffer<slint::Rgba8Pixel>(width, height);
    m_inspector_mesh_preview_slint_image_bound = false;
  }
  std::memcpy(m_inspector_mesh_preview_pixel_buffer->begin(), pixels, byte_count);
  m_inspector_mesh_preview_image_w = width;
  m_inspector_mesh_preview_image_h = height;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    if (!m_inspector_mesh_preview_slint_image_bound) {
      ui->set_inspector_mesh_preview_image(
          slint::Image(*m_inspector_mesh_preview_pixel_buffer));
      m_inspector_mesh_preview_slint_image_bound = true;
    }
    ui->set_inspector_mesh_preview_has_image(true);
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::pushInspectorMeshPreviewToSlint] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::pushInspectorMeshPreviewToSlint] unknown exception");
  }
}

void SlintSystem::tickInspectorMeshPreview() {
  if (!m_inspector_asset_mode) {
    return;
  }
  MeshPreviewRenderService* service =
      g_runtime_global_context.m_mesh_preview_service.get();
  if (m_inspector_mesh_preview.tick(service)) {
    pushInspectorMeshPreviewToSlint();
  }
}

void SlintSystem::setViewportExternalTexture(uint64_t image, uint32_t format,
                                             uint32_t layout, uint32_t width,
                                             uint32_t height,
                                             bool request_composite) {
  m_last_viewport_external_bind_ok = false;
  if ((!m_window_component && !m_player_hud_component && !hasDynamicHud()) ||
      image == 0 || width == 0 || height == 0) {
    return;
  }
  if (m_slint_dispatch_depth > 0) {
    return;
  }
  static bool s_logged_first_zero_copy = false;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    const bool size_changed =
        width != m_viewport_upload_width || height != m_viewport_upload_height;
    logViewportPresentPathOnce(true);
    // Rebind the Slint image whenever the completed offscreen VkImage changes.
    // Requesting a Skia composite stays paced; writing the bound image is the hitch.
    m_viewport_image_stale = false;
    m_viewport_upload_width = width;
    m_viewport_upload_height = height;
    const bool force_rebind = m_force_viewport_image_bind;
    if (force_rebind) {
      clearBorrowedViewportImageCache();
    }
    const slint::Image viewport_image =
        borrowedViewportImageForHandle(image, format, layout, width, height);
    const bool image_changed =
        force_rebind || !m_borrowed_viewport_image_bound ||
        m_borrowed_viewport_vk_image != image;
    if (image_changed) {
      if (m_window_component) {
        MainEditorWindow& ui = *m_window_component->operator->();
        ui.set_viewport_image(viewport_image);
        ui.set_viewport_image_ready(true);
      } else if (m_player_hud_component) {
        ::BlunderPlayerHud::PlayerHudWindow& ui =
            *m_player_hud_component->operator->();
        ui.set_viewport_image(viewport_image);
        m_player_hud_vm.viewport_image_ready = true;
        m_player_hud_binding.push(m_player_hud_vm, ui);
      } else if (hasDynamicHud()) {
        m_dynamic_hud->setViewportImage(viewport_image, true);
      }
      m_borrowed_viewport_image_bound = true;
      m_borrowed_viewport_vk_image = image;
      m_force_viewport_image_bind = false;
    } else if (m_player_hud_component && !m_player_hud_vm.viewport_image_ready) {
      m_player_hud_vm.viewport_image_ready = true;
      m_player_hud_binding.push(m_player_hud_vm,
                                *m_player_hud_component->operator->());
    }
    const bool request_skia_composite =
        force_rebind || shouldRequestViewportComposite(request_composite);
    // Bind always means a new GPU frame is displayable. Do not let the
    // composite-request throttle clear this flag — endFrame is the present
    // pacer. Otherwise orbit binds are dropped until a Slint mouse-up redraw.
    m_viewport_frame_ready = true;
    m_last_viewport_external_bind_ok = true;
    if (force_rebind) {
      markFullSkiaRefresh();
    }
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
    if (request_skia_composite) {
      m_viewport_image_dirty = size_changed;
      if (!s_logged_first_zero_copy) {
        LOG_INFO(
            "[SlintSystem] zero-copy viewport: first shared VkImage present {}x{}",
            width, height);
        s_logged_first_zero_copy = true;
      }
      static bool s_zero_copy_needs_initial_full_refresh = true;
      if (size_changed || s_zero_copy_needs_initial_full_refresh) {
        markFullSkiaRefresh();
        s_zero_copy_needs_initial_full_refresh = false;
      } else if (slintPartialCompositeEnabled()) {
        markViewportDirtyRegion();
        markFrameTimingHudDirtyRegion();
      } else {
        markFullSkiaRefresh();
      }
    } else if (m_player_hud_mode ||
               (image_changed && slintPartialCompositeEnabled())) {
      // Player: even when composite pacing skips a Skia request, dirty the
      // full-window Image so the next present re-samples the borrowed VkImage.
      markViewportDirtyRegion();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::setViewportExternalTexture] {}", e.what());
  }
}

bool SlintSystem::viewportUsesSharedDevice() const {
  return m_window_adapter && m_window_adapter->usesSharedDevice();
}

uint64_t SlintSystem::editorViewportInteractiveRequestNs() const {
  return readViewportPacingIntervalMs("BLUNDER_EDITOR_VIEWPORT_INTERACTIVE_MS", 33);
}

uint64_t SlintSystem::editorViewportIdleRequestNs() const {
  return readViewportPacingIntervalMs("BLUNDER_EDITOR_VIEWPORT_IDLE_MS", 100);
}

uint64_t SlintSystem::editorViewportInteractiveHoldNs() const {
  return readViewportPacingIntervalMs("BLUNDER_EDITOR_VIEWPORT_INTERACTIVE_HOLD_MS", 150);
}

uint64_t SlintSystem::viewportCompositeMinGapNs() const {
  const uint64_t tier_floor = m_viewport_pacing_interactive
                                  ? editorViewportInteractiveRequestNs()
                                  : editorViewportIdleRequestNs();
  return eastl::max(g_adaptive_viewport_present_ns, tier_floor);
}

bool SlintSystem::wouldRequestViewportCompositePeek(
    const bool request_composite) const {
  if (!request_composite) {
    return false;
  }
  const uint64_t now_ns = SDL_GetTicksNS();
  const uint64_t min_gap_ns = viewportCompositeMinGapNs();
  return m_last_viewport_composite_request_ns == 0 ||
         now_ns - m_last_viewport_composite_request_ns >= min_gap_ns;
}

bool SlintSystem::shouldRequestViewportComposite(const bool request_composite) {
  if (!wouldRequestViewportCompositePeek(request_composite)) {
    return false;
  }
  m_last_viewport_composite_request_ns = SDL_GetTicksNS();
  return true;
}

void SlintSystem::updateViewportPacingTier() {
  bool signal = false;
  if (m_window_system && m_window_system->getFocusMode()) {
    signal = true;
  }
  if (RenderSystem* render_system =
          g_runtime_global_context.m_render_system.get()) {
    if (IEditorViewportCamera* camera = render_system->editorViewportCamera()) {
      signal = signal || camera->isViewportInteracting();
    }
    if (render_system->isTransformGizmoDragging()) {
      signal = true;
    }
  }
  if (g_runtime_global_context.m_animation_preview &&
      g_runtime_global_context.m_animation_preview->isPlaying()) {
    signal = true;
  }
  if (g_runtime_global_context.m_animation_sync_cine_preview &&
      g_runtime_global_context.m_animation_sync_cine_preview->isPlaying()) {
    signal = true;
  }
  if (PlaySessionController* session =
          g_runtime_global_context.m_play_session.get()) {
    if (session->reloadEnabled() && !session->poseOverlay().empty()) {
      signal = true;
    }
  }

  const uint64_t now_ns = SDL_GetTicksNS();
  const uint64_t hold_ns = editorViewportInteractiveHoldNs();
  if (signal) {
    m_last_viewport_interaction_ns = now_ns;
  }
  m_viewport_pacing_interactive =
      signal || (hold_ns > 0 && m_last_viewport_interaction_ns > 0 &&
                 now_ns - m_last_viewport_interaction_ns < hold_ns);
}

bool SlintSystem::wouldScheduleViewportComposite() const {
  return wouldRequestViewportCompositePeek(true);
}

void SlintSystem::setViewportImageInternal(const uint8_t* pixels_rgba,
                                           uint32_t width, uint32_t height,
                                           bool allow_during_dispatch,
                                           bool request_composite) {
  if ((!m_window_component && !m_player_hud_component && !hasDynamicHud()) ||
      !pixels_rgba || width == 0 || height == 0) {
    return;
  }
  if (!allow_during_dispatch && m_slint_dispatch_depth > 0) {
    return;
  }
  static bool s_logged_first_viewport_upload = false;
  static uint32_t s_last_upload_w = 0;
  static uint32_t s_last_upload_h = 0;
  const bool image_ready = width > 1u && height > 1u;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    const bool size_changed =
        width != m_viewport_upload_width || height != m_viewport_upload_height;
    // A bound slint::Image shares the pixel buffer's copy-on-write SharedVector:
    // writing into a retained buffer detaches it and the window keeps showing the
    // first frame. Hand Slint a fresh buffer every upload instead.
    const slint::Image image(slint::SharedPixelBuffer<slint::Rgba8Pixel>(
        width, height, reinterpret_cast<const slint::Rgba8Pixel*>(pixels_rgba)));
    if (m_window_component) {
      m_window_component->operator->()->set_viewport_image(image);
    } else if (m_player_hud_component) {
      m_player_hud_component->operator->()->set_viewport_image(image);
    }
    if (m_window_component) {
      m_window_component->operator->()->set_viewport_image_ready(image_ready);
    } else if (m_player_hud_component) {
      m_player_hud_vm.viewport_image_ready = image_ready;
      m_player_hud_binding.push(m_player_hud_vm, *m_player_hud_component->operator->());
    } else if (hasDynamicHud()) {
      m_dynamic_hud->setViewportImage(image, image_ready);
    }
    m_viewport_image_dirty = size_changed;
    m_viewport_image_stale = !image_ready;
    m_viewport_upload_width = width;
    m_viewport_upload_height = height;
    const bool request_skia_composite =
        image_ready && shouldRequestViewportComposite(request_composite);
    if (image_ready) {
      m_viewport_frame_ready = true;
      if (m_window_adapter) {
        m_window_adapter->request_redraw();
      }
    }
    if (request_skia_composite) {
      logViewportPresentPathOnce(false);
      if (size_changed) {
        markFullSkiaRefresh();
      } else if (slintPartialCompositeEnabled()) {
        markViewportDirtyRegion();
        markFrameTimingHudDirtyRegion();
      } else {
        markFullSkiaRefresh();
      }
    } else if (size_changed && m_window_adapter) {
      m_window_adapter->request_redraw();
    }
    if (image_ready) {
      if (!s_logged_first_viewport_upload) {
        LOG_INFO(
            "[SlintSystem] viewport Persp/Iso uses Slint overlay; first 3D upload "
            "{}x{}",
            width, height);
        s_logged_first_viewport_upload = true;
        s_last_upload_w = width;
        s_last_upload_h = height;
      } else if (width != s_last_upload_w || height != s_last_upload_h) {
        LOG_INFO("[SlintSystem] viewport image upload resized: {}x{} -> {}x{}",
                 s_last_upload_w, s_last_upload_h, width, height);
        s_last_upload_w = width;
        s_last_upload_h = height;
      }
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::setViewportImageInternal] {}", e.what());
    if (m_window_system) {
      m_window_system->requestClose();
    }
  } catch (...) {
    LOG_ERROR("[SlintSystem::setViewportImageInternal] unknown exception");
    if (m_window_system) {
      m_window_system->requestClose();
    }
  }
}

ViewportLogicalRect SlintSystem::getViewportLogicalRect() const {
  return m_cached_viewport_logical_rect;
}

eastl::array<uint32_t, 2> SlintSystem::getViewportLogicalSize() const {
  return {m_cached_viewport_logical_rect.width,
          m_cached_viewport_logical_rect.height};
}

eastl::array<uint32_t, 2> SlintSystem::getViewportRenderTargetSize() const {
  uint32_t vp_w = m_cached_viewport_logical_rect.width;
  uint32_t vp_h = m_cached_viewport_logical_rect.height;
  float scale = 1.0f;
  if (m_window_system) {
    scale = eastl::max(m_window_system->getDisplayScale(), 1.0f);
  }
  return {static_cast<uint32_t>(static_cast<float>(vp_w) * scale + 0.5f),
          static_cast<uint32_t>(static_cast<float>(vp_h) * scale + 0.5f)};
}

void SlintSystem::syncViewportProjectionMode(bool is_perspective) {
  if (!m_window_component) {
    return;
  }
  if (m_cached_viewport_is_perspective == is_perspective) {
    return;
  }
  m_cached_viewport_is_perspective = is_perspective;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_window_component->operator->()->set_viewport_is_perspective(is_perspective);
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncViewportProjectionMode] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncViewportProjectionMode] unknown exception");
  }
}

bool SlintSystem::froxelOccupancyHeatmapEnabled() const {
  if (!m_window_component) {
    return false;
  }
  try {
    return m_window_component->operator->()->get_froxel_occupancy_heatmap();
  } catch (...) {
    return false;
  }
}

void SlintSystem::toggleFroxelOccupancyHeatmap() {
  if (!m_window_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    ui->set_froxel_occupancy_heatmap(!ui->get_froxel_occupancy_heatmap());
    markFullSkiaRefresh();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::toggleFroxelOccupancyHeatmap] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::toggleFroxelOccupancyHeatmap] unknown exception");
  }
}

namespace {

slint::SharedString formatHudMs(float ms) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(ms));
  return slint::SharedString(buf);
}

template <typename Row>
std::shared_ptr<slint::VectorModel<Row>> makeHudPasses(const FrameTimingSlot& slot) {
  auto model = std::make_shared<slint::VectorModel<Row>>();
  for (uint32_t i = 0; i < slot.pass_count; ++i) {
    Row row{};
    row.name = slint::SharedString(slot.passes[i].name);
    row.ms_text = formatHudMs(slot.passes[i].gpu_ms);
    model->push_back(row);
  }
  return model;
}

float frameTimingHudBoxHeight(bool unreliable, uint32_t pass_count) {
  return 102.0f + (unreliable ? 31.0f : 0.0f) + static_cast<float>(pass_count) * 17.0f;
}

}  // namespace

bool SlintSystem::frameTimingHudVisible() const {
  try {
    if (m_window_component) {
      return m_window_component->operator->()->get_frame_timing_hud_visible();
    }
    if (m_player_hud_component) {
      m_player_hud_binding.pull(*m_player_hud_component->operator->(), m_player_hud_vm);
      return m_player_hud_vm.frame_timing_hud_visible;
    }
  } catch (...) {
  }
  return false;
}

void SlintSystem::toggleFrameTimingHud() {
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    bool visible = false;
    if (m_window_component) {
      auto& ui = *m_window_component;
      visible = !ui->get_frame_timing_hud_visible();
      ui->set_frame_timing_hud_visible(visible);
      markFullSkiaRefresh();
    } else if (m_player_hud_component) {
      auto& ui = *m_player_hud_component->operator->();
      m_player_hud_binding.pull(ui, m_player_hud_vm);
      visible = !m_player_hud_vm.frame_timing_hud_visible;
      m_player_hud_vm.frame_timing_hud_visible = visible;
      m_player_hud_binding.push(m_player_hud_vm, ui);
      markFullSkiaRefresh();
    } else {
      return;
    }
    if (m_window_adapter) {
      m_window_adapter->forceSkiaFullRefresh();
      m_window_adapter->request_redraw();
    }
    LOG_INFO("[FrameTiming] HUD {}", visible ? "on" : "off");
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::toggleFrameTimingHud] {}", e.what());
  }
}

void SlintSystem::enlargeProfilerDock() {
  const auto widget =
      m_dock_manager.findWidgetByPanelKind(DockPanelKind::profiler);
  if (!widget) {
    return;
  }
  auto node = widget->ownerContainer();
  if (!node) {
    return;
  }
  const float host_h = eastl::max(m_dock_manager.hostRect().height,
                                  eastl::max(m_docking_host_h, 1.0f));
  constexpr float k_min_profiler_h = 260.0f;
  for (auto parent = node->parent(); parent; parent = parent->parent()) {
    if (parent->isSplit() &&
        parent->splitDirection() == SplitDirection::vertical &&
        parent->second() == node) {
      const float ratio =
          std::clamp(1.0f - k_min_profiler_h / host_h, 0.50f, 0.70f);
      parent->setSplitRatio(ratio);
      LOG_INFO("[FrameTiming] profiler split ratio {:.2f} host_h {:.0f}",
               static_cast<double>(ratio), static_cast<double>(host_h));
    }
    node = parent;
  }
}

void SlintSystem::toggleProfilerDock() {
  if (m_player_hud_mode || m_project_manager_mode) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    if (const auto existing =
            m_dock_manager.findWidgetByPanelKind(DockPanelKind::profiler)) {
      m_dock_manager.closeWidget(existing->id());
    } else {
      auto widget = m_dock_manager.createWidget(
          defaultDockPanelTitle(DockPanelKind::profiler), DockPanelKind::profiler);
      m_dock_manager.dockToRoot(widget, DockSlot::bottom);
      enlargeProfilerDock();
    }
    m_docking_model_dirty = true;
    const bool dock_open =
        m_dock_manager.findWidgetByPanelKind(DockPanelKind::profiler) != nullptr;
    if (m_window_component) {
      m_window_component->operator->()->set_profiler_dock_open(dock_open);
    }
    markFullSkiaRefresh();
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
    LOG_INFO("[FrameTiming] profiler dock {}", dock_open ? "on" : "off");
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::toggleProfilerDock] {}", e.what());
  }
}

bool SlintSystem::dismissOpenOptionPopup() {
  if (!m_player_hud_component) {
    return false;
  }
  auto& ui = *m_player_hud_component->operator->();
  const int open_popup = ui.get_shell_open_option_popup();
  if (open_popup == 0) {
    return false;
  }
  m_player_hud_vm.shell_open_option_popup = 0;
  ui.set_shell_open_option_popup(0);
  markFullSkiaRefresh();
  return true;
}

void SlintSystem::syncGameShell() {
  if (!m_player_hud_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    GameShell& shell = GameShell::instance();
    auto& ui = *m_player_hud_component->operator->();
    // Pull user-edited two-way fields first so edits in Settings are preserved.
    m_player_hud_binding.pull(ui, m_player_hud_vm);
    const bool settings_now = shell.settingsVisible();
    if (settings_now && !m_prev_settings_visible) {
      m_player_hud_vm.settings_tab = 1;
      m_player_hud_vm.shell_open_option_popup = 0;
      ui.set_settings_tab(1);
      ui.set_shell_open_option_popup(0);
    }
    m_prev_settings_visible = settings_now;
    m_player_hud_vm.shell_start_visible = shell.startVisible();
    m_player_hud_vm.shell_pause_visible = shell.pauseVisible();
    m_player_hud_vm.shell_settings_visible = shell.settingsVisible();
    m_player_hud_vm.shell_continue_enabled = shell.continueEnabled();
    m_player_hud_vm.shell_can_save = shell.canSave();
    m_player_hud_vm.shell_subtitle = shell.subtitle().c_str();
    m_player_hud_vm.shell_subtitle_visible = shell.subtitleVisible();
    m_player_hud_vm.shell_fade = shell.fade();
    m_player_hud_vm.shell_body = shell.body().c_str();
    m_player_hud_vm.shell_body_visible = shell.bodyVisible();
    m_player_hud_vm.shell_pause_quit_label = shell.quitLabel().c_str();
    m_player_hud_vm.shell_cursor_x = shell.cursorX();
    m_player_hud_vm.shell_cursor_y = shell.cursorY();
    m_player_hud_vm.shell_cursor_frame = shell.cursorFrame();
    m_player_hud_vm.shell_cover_visible = shell.coverVisible();
    const Localization& loc = Localization::instance();
    m_player_hud_vm.tr_title = loc.tr("ui.title");
    m_player_hud_vm.tr_new_game = loc.tr("ui.new_game");
    m_player_hud_vm.tr_continue = loc.tr("ui.continue");
    m_player_hud_vm.tr_settings = loc.tr("ui.settings");
    m_player_hud_vm.tr_quit = loc.tr("ui.quit");
    m_player_hud_vm.tr_paused = loc.tr("ui.paused");
    m_player_hud_vm.tr_resume = loc.tr("ui.resume");
    m_player_hud_vm.tr_save = loc.tr("ui.save");
    m_player_hud_vm.tr_load = loc.tr("ui.load");
    m_player_hud_vm.tr_quit_to_menu = loc.tr("ui.quit_to_menu");
    m_player_hud_vm.tr_save_and_quit = loc.tr("ui.save_and_quit");
    m_player_hud_vm.tr_window_mode = loc.tr("ui.window_mode");
    m_player_hud_vm.tr_resolution = loc.tr("ui.resolution");
    m_player_hud_vm.tr_auto_save = loc.tr("ui.auto_save");
    m_player_hud_vm.tr_dof = loc.tr("ui.dof");
    m_player_hud_vm.tr_vol_master = loc.tr("ui.vol_master");
    m_player_hud_vm.tr_vol_music = loc.tr("ui.vol_music");
    m_player_hud_vm.tr_vol_ambience = loc.tr("ui.vol_ambience");
    m_player_hud_vm.tr_vol_sfx = loc.tr("ui.vol_sfx");
    m_player_hud_vm.tr_vol_ui = loc.tr("ui.vol_ui");
    m_player_hud_vm.tr_apply = loc.tr("ui.apply");
    m_player_hud_vm.tr_reset = loc.tr("ui.reset");
    m_player_hud_vm.tr_back = loc.tr("ui.back");
    m_player_hud_vm.tr_on = loc.tr("ui.on");
    m_player_hud_vm.tr_off = loc.tr("ui.off");
    m_player_hud_vm.tr_window_windowed = loc.tr("ui.window_windowed");
    m_player_hud_vm.tr_window_borderless = loc.tr("ui.window_borderless");
    const ProjectUiTheme& ui_theme = shell.uiTheme();
    const ProjectInputSettings& input_cfg = shell.inputSettings();
    m_player_hud_vm.tr_window_fullscreen = loc.tr("ui.window_fullscreen");
    if (!ui_theme.controls_action_hint.empty()) {
      m_player_hud_vm.tr_controls_action =
          ui_theme.controls_action_hint.c_str();
    } else if (loc.hasKey("ui.controls_action")) {
      m_player_hud_vm.tr_controls_action = loc.tr("ui.controls_action");
    } else {
      m_player_hud_vm.tr_controls_action = "Interact — Left Click";
    }
    std::vector<std::string> bubble_labels;
    bubble_labels.reserve(ui_theme.bubble_labels.size());
    for (const eastl::string& label : ui_theme.bubble_labels) {
      bubble_labels.emplace_back(label.c_str());
    }
    ShellChromeState chrome;
    if (shell.coverVisible()) {
      chrome.screen = ShellChromeScreen::cover;
    } else if (shell.settingsVisible()) {
      chrome.screen = ShellChromeScreen::settings;
      chrome.settings_tab = m_player_hud_vm.settings_tab;
    } else if (shell.pauseVisible()) {
      chrome.screen = ShellChromeScreen::pause;
    } else if (shell.startVisible()) {
      chrome.screen = ShellChromeScreen::title;
    } else {
      chrome.screen = ShellChromeScreen::gameplay;
    }
    chrome.cover_age = shell.coverAge();
    chrome.cover_seconds = shell.coverSeconds();
    chrome.credit_slide_seconds = shell.creditSlideSeconds();
    chrome.continue_enabled = shell.continueEnabled();
    chrome.can_save = shell.canSave();
    chrome.walked = shell.walked();
    chrome.subtitle = shell.subtitleVisible();
    chrome.wordmark_visible = shell.wordmarkVisible();
    chrome.wordmark_rising = shell.wordmarkRising();
    chrome.return_focus_settings = shell.returnFocusSettings();
    chrome.bubble_slot = shell.bubble();
    chrome.bubble_labels = &bubble_labels;
    chrome.action_label = ui_theme.controls_action_label.empty()
                              ? nullptr
                              : ui_theme.controls_action_label.c_str();
    const ShellChromeView presented = presentShellChrome(chrome, 1280.0f, 720.0f);
    auto pack_argb = [](const float c[4]) -> std::uint32_t {
      auto ch = [](float v) -> std::uint32_t {
        const float clamped = std::clamp(v, 0.0f, 1.0f);
        return static_cast<std::uint32_t>(std::lround(clamped * 255.0f));
      };
      return (ch(c[3]) << 24u) | (ch(c[0]) << 16u) | (ch(c[1]) << 8u) | ch(c[2]);
    };
    m_player_hud_vm.ui_font_family =
        std::string(ui_theme.font_family.c_str());
    m_player_hud_vm.ui_ref_width =
        ui_theme.reference_width > 1.0f ? ui_theme.reference_width : 3840.0f;
    m_player_hud_vm.ui_ref_height =
        ui_theme.reference_height > 1.0f ? ui_theme.reference_height : 2160.0f;
    m_player_hud_vm.ui_default_font_size = ui_theme.default_font_size;
    m_player_hud_vm.ui_version_font_size = ui_theme.version_font_size;
    m_player_hud_vm.ui_credits_title_font_size = ui_theme.credits_title_font_size;
    m_player_hud_vm.ui_pause_title_font_size = ui_theme.pause_title_font_size;
    m_player_hud_vm.ui_settings_title_font_size = ui_theme.settings_title_font_size;
    m_player_hud_vm.ui_settings_label_font_size = ui_theme.settings_label_font_size;
    m_player_hud_vm.ui_group_credits_font_size =
        ui_theme.group_credits_title_font_size;
    m_player_hud_vm.ui_group_credits_scale = ui_theme.group_credits_title_scale;
    m_player_hud_vm.ui_popup_menu_scale_divisor =
        ui_theme.popup_menu_scale_divisor > 1.0f
            ? ui_theme.popup_menu_scale_divisor
            : 2160.0f;
    m_player_hud_vm.ui_menu_left_fraction = ui_theme.menu_left_fraction;
    const bool use_return_center =
        shell.startVisible() && shell.returnFocusSettings() &&
        ui_theme.menu_return_center_x_fraction > 0.0f;
    m_player_hud_vm.ui_menu_center_x_fraction =
        use_return_center ? ui_theme.menu_return_center_x_fraction
                          : ui_theme.menu_center_x_fraction;
    m_player_hud_vm.ui_menu_align_center = ui_theme.menu_align_center;
    m_player_hud_vm.ui_menu_top_fraction = ui_theme.menu_top_fraction;
    m_player_hud_vm.ui_menu_separation = ui_theme.menu_item_separation;
    m_player_hud_vm.ui_text_color = pack_argb(ui_theme.text_color);
    m_player_hud_vm.ui_hover_color = pack_argb(ui_theme.hover_color);
    m_player_hud_vm.ui_outline_color = pack_argb(ui_theme.outline_color);
    m_player_hud_vm.ui_popup_bg_color = pack_argb(ui_theme.popup_bg_color);
    m_player_hud_vm.ui_pause_scrim_color = pack_argb(ui_theme.pause_scrim_color);
    m_player_hud_vm.ui_settings_backdrop_left_bleed =
        std::clamp(ui_theme.settings_backdrop_left_bleed_fraction, 0.0f, 0.5f);

    // Cache optional project-configured UI skin textures once per path.
    auto resolve_asset_abs = [](const eastl::string& rel) -> std::filesystem::path {
      if (rel.empty() || !g_runtime_global_context.m_file_system) {
        return {};
      }
      return g_runtime_global_context.m_file_system->resolveContentPath(
          std::filesystem::path(rel.c_str()));
    };
    auto try_load_img = [&](const eastl::string& rel, slint::Image& cached_img,
                            std::string& cached_key, bool& has_img) {
      const std::string key(rel.c_str());
      if (key == cached_key) return;
      cached_key = key;
      has_img = false;
      const std::filesystem::path abs = resolve_asset_abs(rel);
      std::error_code ec;
      if (!abs.empty() && std::filesystem::is_regular_file(abs, ec)) {
        cached_img = slint::Image::load_from_path(abs.string().c_str());
        has_img = true;
      }
    };
    struct CachedUiImages {
      std::string backdrop_k, tab_sel_k, tab_cyc_k, cb_e_k, cb_c_k;
      std::string tog_on_k, tog_off_k, sld_b_k, sld_f_k, sld_h_k;
      std::string dd_bg_k, dd_hov_k, key_back_k, key_rst_k, ctrl_k, gcur_k;
      slint::Image backdrop, tab_sel, tab_cyc, cb_e, cb_c;
      slint::Image tog_on, tog_off, sld_b, sld_f, sld_h;
      slint::Image dd_bg, dd_hov, key_back, key_rst, ctrl, gcur;
      slint::Image gcur_seq[8];
      bool has_gcur_seq[8]{};
      bool has_backdrop{false}, has_tab_sel{false}, has_tab_cyc{false};
      bool has_cb_e{false}, has_cb_c{false}, has_dd_bg{false}, has_dd_hov{false};
      bool has_tog_on{false}, has_tog_off{false};
      bool has_sld_b{false}, has_sld_f{false}, has_sld_h{false};
      bool has_key_back{false}, has_key_rst{false}, has_ctrl{false}, has_gcur{false};
      std::string prompt_k[GameShell::kMaxWorldPrompts];
      slint::Image prompt_img[GameShell::kMaxWorldPrompts];
      bool has_prompt[GameShell::kMaxWorldPrompts]{};
      std::string menu_cursor_key;
      bool menu_cursor_loaded{false};
      bool applied_menu_cursor{false};
    };
    static CachedUiImages s_ui_imgs;
    try_load_img(ui_theme.settings_backdrop_texture, s_ui_imgs.backdrop, s_ui_imgs.backdrop_k, s_ui_imgs.has_backdrop);
    try_load_img(ui_theme.tab_selection_texture, s_ui_imgs.tab_sel, s_ui_imgs.tab_sel_k, s_ui_imgs.has_tab_sel);
    try_load_img(ui_theme.tab_cycle_texture, s_ui_imgs.tab_cyc, s_ui_imgs.tab_cyc_k, s_ui_imgs.has_tab_cyc);
    try_load_img(ui_theme.checkbox_empty_texture, s_ui_imgs.cb_e, s_ui_imgs.cb_e_k, s_ui_imgs.has_cb_e);
    try_load_img(ui_theme.checkbox_checked_texture, s_ui_imgs.cb_c, s_ui_imgs.cb_c_k, s_ui_imgs.has_cb_c);
    try_load_img(ui_theme.toggle_on_texture, s_ui_imgs.tog_on, s_ui_imgs.tog_on_k, s_ui_imgs.has_tog_on);
    try_load_img(ui_theme.toggle_off_texture, s_ui_imgs.tog_off, s_ui_imgs.tog_off_k, s_ui_imgs.has_tog_off);
    try_load_img(ui_theme.slider_base_texture, s_ui_imgs.sld_b, s_ui_imgs.sld_b_k, s_ui_imgs.has_sld_b);
    try_load_img(ui_theme.slider_filled_texture, s_ui_imgs.sld_f, s_ui_imgs.sld_f_k, s_ui_imgs.has_sld_f);
    try_load_img(ui_theme.slider_handle_texture, s_ui_imgs.sld_h, s_ui_imgs.sld_h_k, s_ui_imgs.has_sld_h);
    try_load_img(ui_theme.dropdown_bg_texture, s_ui_imgs.dd_bg, s_ui_imgs.dd_bg_k, s_ui_imgs.has_dd_bg);
    try_load_img(ui_theme.dropdown_hover_texture, s_ui_imgs.dd_hov, s_ui_imgs.dd_hov_k, s_ui_imgs.has_dd_hov);
    try_load_img(ui_theme.keycap_back_texture, s_ui_imgs.key_back, s_ui_imgs.key_back_k, s_ui_imgs.has_key_back);
    try_load_img(ui_theme.keycap_reset_texture, s_ui_imgs.key_rst, s_ui_imgs.key_rst_k, s_ui_imgs.has_key_rst);
    try_load_img(ui_theme.controls_diagram_texture, s_ui_imgs.ctrl, s_ui_imgs.ctrl_k, s_ui_imgs.has_ctrl);
    const std::string prev_gcur_k = s_ui_imgs.gcur_k;
    try_load_img(input_cfg.gameplay_cursor_texture, s_ui_imgs.gcur, s_ui_imgs.gcur_k, s_ui_imgs.has_gcur);
    if (s_ui_imgs.gcur_k != prev_gcur_k) {
      for (int i = 0; i < 8; ++i) {
        s_ui_imgs.has_gcur_seq[i] = false;
      }
      // Generic sibling frame sequence discovery: "<dir>/<prefix>_0..7.png".
      const std::filesystem::path abs_gc = resolve_asset_abs(input_cfg.gameplay_cursor_texture);
      if (!abs_gc.empty()) {
        const std::string stem = abs_gc.stem().string();
        const std::string ext = abs_gc.extension().string();
        const size_t us = stem.rfind('_');
        if (us != std::string::npos && us + 1 < stem.size() &&
            std::isdigit(static_cast<unsigned char>(stem[us + 1]))) {
          const std::string prefix = stem.substr(0, us + 1);
          std::error_code ec;
          for (int i = 0; i < 8; ++i) {
            const std::filesystem::path frame_path =
                abs_gc.parent_path() / (prefix + std::to_string(i) + ext);
            if (std::filesystem::is_regular_file(frame_path, ec)) {
              s_ui_imgs.gcur_seq[i] = slint::Image::load_from_path(frame_path.string().c_str());
              s_ui_imgs.has_gcur_seq[i] = true;
            }
          }
        }
      }
    }

    if (s_ui_imgs.has_backdrop) ui.set_ui_settings_backdrop(s_ui_imgs.backdrop);
    ui.set_ui_has_settings_backdrop(s_ui_imgs.has_backdrop);
    if (s_ui_imgs.has_tab_sel) ui.set_ui_tab_selection(s_ui_imgs.tab_sel);
    ui.set_ui_has_tab_selection(s_ui_imgs.has_tab_sel);
    if (s_ui_imgs.has_tab_cyc) ui.set_ui_tab_cycle(s_ui_imgs.tab_cyc);
    ui.set_ui_has_tab_cycle(s_ui_imgs.has_tab_cyc);
    if (s_ui_imgs.has_cb_e) ui.set_ui_checkbox_empty(s_ui_imgs.cb_e);
    ui.set_ui_has_checkbox_empty(s_ui_imgs.has_cb_e);
    if (s_ui_imgs.has_cb_c) ui.set_ui_checkbox_checked(s_ui_imgs.cb_c);
    ui.set_ui_has_checkbox_checked(s_ui_imgs.has_cb_c);
    if (s_ui_imgs.has_tog_on) ui.set_ui_toggle_on(s_ui_imgs.tog_on);
    ui.set_ui_has_toggle_on(s_ui_imgs.has_tog_on);
    if (s_ui_imgs.has_tog_off) ui.set_ui_toggle_off(s_ui_imgs.tog_off);
    ui.set_ui_has_toggle_off(s_ui_imgs.has_tog_off);
    if (s_ui_imgs.has_sld_b) ui.set_ui_slider_base(s_ui_imgs.sld_b);
    ui.set_ui_has_slider_base(s_ui_imgs.has_sld_b);
    if (s_ui_imgs.has_sld_f) ui.set_ui_slider_fill(s_ui_imgs.sld_f);
    ui.set_ui_has_slider_fill(s_ui_imgs.has_sld_f);
    if (s_ui_imgs.has_sld_h) ui.set_ui_slider_handle(s_ui_imgs.sld_h);
    ui.set_ui_has_slider_handle(s_ui_imgs.has_sld_h);
    if (s_ui_imgs.has_dd_bg) ui.set_ui_dropdown_bg(s_ui_imgs.dd_bg);
    ui.set_ui_has_dropdown_bg(s_ui_imgs.has_dd_bg);
    if (s_ui_imgs.has_dd_hov) ui.set_ui_dropdown_hover(s_ui_imgs.dd_hov);
    ui.set_ui_has_dropdown_hover(s_ui_imgs.has_dd_hov);
    if (s_ui_imgs.has_key_back) ui.set_ui_keycap_back(s_ui_imgs.key_back);
    ui.set_ui_has_keycap_back(s_ui_imgs.has_key_back);
    if (s_ui_imgs.has_key_rst) ui.set_ui_keycap_reset(s_ui_imgs.key_rst);
    ui.set_ui_has_keycap_reset(s_ui_imgs.has_key_rst);
    if (s_ui_imgs.has_ctrl) ui.set_ui_controls_diagram(s_ui_imgs.ctrl);
    ui.set_ui_has_controls_diagram(s_ui_imgs.has_ctrl);
    const int seq_idx = std::clamp(shell.cursorSequenceFrame(), 0, 7);
    if (s_ui_imgs.has_gcur_seq[seq_idx]) {
      ui.set_shell_gameplay_cursor_image(s_ui_imgs.gcur_seq[seq_idx]);
      ui.set_shell_has_gameplay_cursor_image(true);
    } else {
      if (s_ui_imgs.has_gcur) ui.set_shell_gameplay_cursor_image(s_ui_imgs.gcur);
      ui.set_shell_has_gameplay_cursor_image(s_ui_imgs.has_gcur);
    }
    ui.set_shell_cursor_angle_rad(shell.cursorAngleRad());
    ui.set_shell_settings_from_pause(shell.settingsFromPause());

    // Project generic world-space diegetic prompt billboards through active play camera.
    {
      const bool prompts_allowed =
          chrome.screen == ShellChromeScreen::gameplay && !shell.coverVisible() &&
          !shell.videoActive();
      bool has_cam = false;
      ResolvedPlayCamera play_cam{};
      float log_w = 1280.0f;
      float log_h = 720.0f;
      if (prompts_allowed && g_runtime_global_context.m_scene_system) {
        if (SceneInstance* scene =
                g_runtime_global_context.m_scene_system->getActiveInstance()) {
          const slint::PhysicalSize win_px = ui.window().size();
          const float scale = std::max(0.5f, ui.window().scale_factor());
          if (win_px.width > 0 && win_px.height > 0) {
            log_w = static_cast<float>(win_px.width) / scale;
            log_h = static_cast<float>(win_px.height) / scale;
          }
          play_cam = resolvePlayCameraFromScene(
              *scene, log_w / std::max(1.0f, log_h));
          has_cam = play_cam.ok;
        }
      }
      auto project_prompt = [&](int slot, float& out_x, float& out_y,
                                float& out_size) -> bool {
        const GameShell::WorldPrompt& p = shell.worldPrompt(slot);
        if (!prompts_allowed || !has_cam || !p.visible) {
          return false;
        }
        try_load_img(p.texture_path, s_ui_imgs.prompt_img[slot],
                     s_ui_imgs.prompt_k[slot], s_ui_imgs.has_prompt[slot]);
        if (!s_ui_imgs.has_prompt[slot]) {
          return false;
        }
        const Vec4 clip = play_cam.projection * play_cam.view *
                          Vec4(p.world_x, p.world_y, p.world_z, 1.0f);
        if (clip.w <= 0.05f) {
          return false;
        }
        const Vec3 ndc = Vec3(clip) / clip.w;
        if (ndc.x < -1.2f || ndc.x > 1.2f || ndc.y < -1.2f || ndc.y > 1.2f) {
          return false;
        }
        out_x = (ndc.x * 0.5f + 0.5f) * log_w;
        out_y = (ndc.y * 0.5f + 0.5f) * log_h;
        out_size = p.size_px;
        return true;
      };
      float px = 0.0f, py = 0.0f, ps = 88.0f;
      if (project_prompt(0, px, py, ps)) {
        ui.set_shell_prompt_0_image(s_ui_imgs.prompt_img[0]);
        ui.set_shell_prompt_0_x(px);
        ui.set_shell_prompt_0_y(py);
        ui.set_shell_prompt_0_size(ps);
        ui.set_shell_prompt_0_visible(true);
      } else {
        ui.set_shell_prompt_0_visible(false);
      }
      if (project_prompt(1, px, py, ps)) {
        ui.set_shell_prompt_1_image(s_ui_imgs.prompt_img[1]);
        ui.set_shell_prompt_1_x(px);
        ui.set_shell_prompt_1_y(py);
        ui.set_shell_prompt_1_size(ps);
        ui.set_shell_prompt_1_visible(true);
      } else {
        ui.set_shell_prompt_1_visible(false);
      }
      if (project_prompt(2, px, py, ps)) {
        ui.set_shell_prompt_2_image(s_ui_imgs.prompt_img[2]);
        ui.set_shell_prompt_2_x(px);
        ui.set_shell_prompt_2_y(py);
        ui.set_shell_prompt_2_size(ps);
        ui.set_shell_prompt_2_visible(true);
      } else {
        ui.set_shell_prompt_2_visible(false);
      }
      if (project_prompt(3, px, py, ps)) {
        ui.set_shell_prompt_3_image(s_ui_imgs.prompt_img[3]);
        ui.set_shell_prompt_3_x(px);
        ui.set_shell_prompt_3_y(py);
        ui.set_shell_prompt_3_size(ps);
        ui.set_shell_prompt_3_visible(true);
      } else {
        ui.set_shell_prompt_3_visible(false);
      }
    }

    // Generic video frame playback (Credits / Cutscenes).
    static VideoDecoder s_video_decoder;
    static uint32_t s_video_gen = 0;
    static eastl::vector<uint8_t> s_video_rgba;
    const bool video_on = shell.videoActive();
    if (s_video_gen != shell.videoGeneration()) {
      s_video_gen = shell.videoGeneration();
      s_video_decoder.close();
      if (video_on) {
        const std::filesystem::path abs_video =
            resolve_asset_abs(shell.videoPath());
        if (!abs_video.empty()) {
          s_video_decoder.open(abs_video, shell.videoLoop());
        }
      }
    }
    bool video_updated = false;
    if (video_on && s_video_decoder.isOpen() && !shell.pauseVisible()) {
      const float video_dt =
          m_shell_delta_time > 0.0f ? std::clamp(m_shell_delta_time, 0.0f, 0.1f) : (1.0f / 60.0f);
      if (s_video_decoder.advance(video_dt, s_video_rgba) &&
          s_video_decoder.width() > 0 && s_video_decoder.height() > 0) {
        slint::SharedPixelBuffer<slint::Rgba8Pixel> pix(
            s_video_decoder.width(), s_video_decoder.height());
        std::memcpy(pix.begin(), s_video_rgba.data(),
                    static_cast<size_t>(s_video_decoder.width()) *
                        static_cast<size_t>(s_video_decoder.height()) * 4u);
        ui.set_shell_video_frame(slint::Image(pix));
        video_updated = true;
      }
    }
    ui.set_shell_video_active(video_on && s_video_decoder.isOpen());

    m_player_hud_vm.shell_wordmark_visible = presented.wordmark_visible;
    m_player_hud_vm.shell_wordmark_rise = shell.wordmarkRise();
    m_player_hud_vm.shell_bubble_visible =
        presented.bubble_slot != kShellBubbleNone &&
        !presented.bubble_name.empty();
    m_player_hud_vm.shell_bubble_text = presented.bubble_name;
    const bool gameplay_screen = chrome.screen == ShellChromeScreen::gameplay;
    const bool show_custom_cursor =
        gameplay_screen && presented.cursor_visible &&
        !shell.videoActive() && !shell.hold() &&
        input_cfg.cursor_mode != "system" && input_cfg.cursor_mode != "hidden";
    m_player_hud_vm.shell_cursor_visible = show_custom_cursor;
    // Preserve strict single OS cursor on menus (never draw Slint dot alongside OS cursor).
    if (WindowSystem* windows = g_runtime_global_context.m_window_system.get()) {
      if (!show_custom_cursor && !input_cfg.menu_cursor_texture.empty()) {
        const std::string cur_key(input_cfg.menu_cursor_texture.c_str());
        if (!s_ui_imgs.applied_menu_cursor || s_ui_imgs.menu_cursor_key != cur_key) {
          s_ui_imgs.menu_cursor_key = cur_key;
          const std::filesystem::path abs_cur =
              resolve_asset_abs(input_cfg.menu_cursor_texture);
          s_ui_imgs.menu_cursor_loaded =
              !abs_cur.empty() &&
              windows->setCustomCursorFromFile(
                  abs_cur.string().c_str(),
                  input_cfg.menu_cursor_hotspot[0],
                  input_cfg.menu_cursor_hotspot[1]);
          s_ui_imgs.applied_menu_cursor = true;
        }
      } else if (s_ui_imgs.applied_menu_cursor && show_custom_cursor) {
        windows->clearSystemCursor();
        s_ui_imgs.applied_menu_cursor = false;
      }
    }
    m_player_hud_vm.shell_focus =
        shell.menuFocusSlot() >= 0 ? shell.menuFocusSlot() : presented.focus_slot;
    if (!shell.settingsVisible()) {
      copyShellSettingsToHud(shell.settings(), m_player_hud_vm);
    }
    const bool pushed = m_player_hud_binding.push(m_player_hud_vm, ui);
    if ((pushed || video_updated) &&
        (shell.startVisible() || shell.pauseVisible() || shell.settingsVisible() ||
         shell.subtitleVisible() || shell.coverVisible() || shell.bodyVisible() ||
         shell.videoActive() || shell.fade() > 0.001f)) {
      markFullSkiaRefresh();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncGameShell] {}", e.what());
  }
}

void SlintSystem::syncFrameTimingUi() {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  if (timing == nullptr) {
    return;
  }
  const FrameTimingSlot& latest = timing->ring().latest();
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto apply_hud_scalars = [&](auto& ui) {
      ui.set_hud_fps(static_cast<int>(latest.fps));
      ui.set_hud_cpu_text(formatHudMs(latest.cpu_ms));
      ui.set_hud_gpu_text(formatHudMs(latest.gpu_ms));
      ui.set_hud_instance_count(static_cast<int>(latest.instance_count));
      ui.set_hud_light_count(static_cast<int>(latest.light_count));
      ui.set_hud_batch_count(static_cast<int>(latest.batch_count));
      ui.set_hud_draw_count(static_cast<int>(latest.draw_count));
      ui.set_hud_gpu_unreliable(timing->gpuTimingsUnreliable());
    };
    const float hud_box_h =
        frameTimingHudBoxHeight(timing->gpuTimingsUnreliable(), latest.pass_count);
    if (m_window_component) {
      const bool hud_visible = frameTimingHudVisible();
      if (hud_visible) {
        apply_hud_scalars(*m_window_component->operator->());
        m_window_component->operator->()->set_hud_box_height(hud_box_h);
        m_window_component->operator->()->set_hud_passes(
            makeHudPasses<FrameTimingPassRow>(latest));
      }
      const bool dock_open =
          m_dock_manager.findWidgetByPanelKind(DockPanelKind::profiler) != nullptr;
      m_window_component->operator->()->set_profiler_dock_open(dock_open);
      if (dock_open) {
        FrameTimingSlot chrono[k_frame_timing_ring_capacity];
        size_t count = 0;
        timing->ring().copyChronological(chrono, k_frame_timing_ring_capacity,
                                         &count);
        float peak = 1.0f;
        for (size_t i = 0; i < count; ++i) {
          peak = eastl::max(peak, chrono[i].cpu_ms);
          peak = eastl::max(peak, chrono[i].gpu_ms);
        }
        auto frames = std::make_shared<slint::VectorModel<ProfilerFrameBar>>();
        for (size_t i = 0; i < count; ++i) {
          ProfilerFrameBar bar{};
          bar.cpu_t = std::clamp(chrono[i].cpu_ms / peak, 0.0f, 1.0f);
          bar.gpu_t = std::clamp(chrono[i].gpu_ms / peak, 0.0f, 1.0f);
          frames->push_back(bar);
        }
        m_window_component->operator->()->set_profiler_frames(frames);
        const int selected = m_profiler_selected_index;
        const FrameTimingSlot* inspect = &latest;
        if (selected >= 0 && static_cast<size_t>(selected) < count) {
          inspect = &chrono[static_cast<size_t>(selected)];
        }
        auto lanes = std::make_shared<slint::VectorModel<ProfilerLaneRow>>();
        for (uint32_t z = 0; z < inspect->cpu_zone_count; ++z) {
          ProfilerLaneRow row{};
          row.name = slint::SharedString(inspect->cpu_zones[z].name);
          row.ms_text = formatHudMs(inspect->cpu_zones[z].cpu_ms);
          row.is_gpu = false;
          lanes->push_back(row);
        }
        for (uint32_t z = 0; z < inspect->pass_count; ++z) {
          ProfilerLaneRow row{};
          row.name = slint::SharedString(inspect->passes[z].name);
          row.ms_text = formatHudMs(inspect->passes[z].gpu_ms);
          row.is_gpu = true;
          lanes->push_back(row);
        }
        m_window_component->operator->()->set_profiler_lanes(lanes);
        m_window_component->operator->()->set_profiler_selected_index(selected);
        m_window_component->operator->()->set_profiler_inspect_name(
            slint::SharedString(selected >= 0 ? "frame" : "latest"));
        char detail[160];
        std::snprintf(detail, sizeof(detail),
                      "CPU %.2f ms  GPU %.2f ms  inst %u  batches %u  cmds %u",
                      static_cast<double>(inspect->cpu_ms),
                      static_cast<double>(inspect->gpu_ms),
                      inspect->instance_count, inspect->batch_count,
                      inspect->draw_count);
        m_window_component->operator->()->set_profiler_inspect_detail(
            slint::SharedString(detail));
      }
    }
    if (m_player_hud_component && frameTimingHudVisible()) {
      auto& ui = *m_player_hud_component->operator->();
      m_player_hud_vm.hud_fps = static_cast<int>(latest.fps);
      m_player_hud_vm.hud_cpu_text = std::string(std::string_view(formatHudMs(latest.cpu_ms)));
      m_player_hud_vm.hud_gpu_text = std::string(std::string_view(formatHudMs(latest.gpu_ms)));
      m_player_hud_vm.hud_instance_count = static_cast<int>(latest.instance_count);
      m_player_hud_vm.hud_light_count = static_cast<int>(latest.light_count);
      m_player_hud_vm.hud_batch_count = static_cast<int>(latest.batch_count);
      m_player_hud_vm.hud_draw_count = static_cast<int>(latest.draw_count);
      m_player_hud_vm.hud_gpu_unreliable = timing->gpuTimingsUnreliable();
      m_player_hud_vm.hud_box_height = hud_box_h;
      m_player_hud_binding.sync(m_player_hud_vm, ui);
      ui.set_hud_passes(makeHudPasses<::BlunderPlayerHud::FrameTimingPassRow>(latest));
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncFrameTimingUi] {}", e.what());
  }
}

void SlintSystem::syncFroxelViewportStats(uint32_t dropped_this_frame,
                                          uint64_t) {
  if (!m_window_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_window_component->operator->()->set_froxel_dropped_lights(
        static_cast<int>(dropped_this_frame));
  } catch (...) {
  }
}

bool SlintSystem::vrsRateMaskEnabled() const {
  if (!m_window_component) {
    return false;
  }
  try {
    return m_window_component->operator->()->get_vrs_rate_mask();
  } catch (...) {
    return false;
  }
}

void SlintSystem::setVrsRateMaskEnabled(bool enabled) {
  if (!m_window_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    ui->set_vrs_rate_mask(enabled);
    markFullSkiaRefresh();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::setVrsRateMaskEnabled] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::setVrsRateMaskEnabled] unknown exception");
  }
}

BlinnPhongEditorSettings SlintSystem::getBlinnPhongEditorSettings() const {
  BlinnPhongEditorSettings settings{};
  if (!m_window_component) {
    return settings;
  }

  try {
    const auto& ui = *m_window_component;
    settings.light_direction = glm::vec3(ui->get_light_dir_x(), ui->get_light_dir_y(),
                                         ui->get_light_dir_z());
    settings.light_color = glm::vec3(ui->get_light_color_r(), ui->get_light_color_g(),
                                     ui->get_light_color_b());
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::getBlinnPhongEditorSettings] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::getBlinnPhongEditorSettings] unknown exception");
  }

  return settings;
}

BlinnPhongEditorSettings SlintSystem::pullPreviewSettingsFromSlint() const {
  return getBlinnPhongEditorSettings();
}

void SlintSystem::pushPreviewSettingsToSlint(const BlinnPhongEditorSettings& settings) {
  if (!m_window_component) {
    return;
  }

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    ui->set_light_dir_x(settings.light_direction.x);
    ui->set_light_dir_y(settings.light_direction.y);
    ui->set_light_dir_z(settings.light_direction.z);
    ui->set_light_color_r(settings.light_color.r);
    ui->set_light_color_g(settings.light_color.g);
    ui->set_light_color_b(settings.light_color.b);
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::pushPreviewSettingsToSlint] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::pushPreviewSettingsToSlint] unknown exception");
  }
}

void SlintSystem::setBlinnPhongMaterialSource(const MaterialAsset* material) {
  m_blinn_phong_material_source = material;
}

void SlintSystem::syncBlinnPhongFromMaterialSource() {
  // Entity Inspector no longer hosts BRDF; Material Inspector owns those fields.
}

namespace {

slint::Image loadThumbnailImage(const eastl::string& cache_path) {
  if (cache_path.empty()) {
    return slint::Image();
  }
  try {
    // Slint file loader expects a native absolute path (spaces OK).
    const std::filesystem::path native(cache_path.c_str());
    const std::string native_str = native.lexically_normal().string();
    return slint::Image::load_from_path(
        slint::SharedString(native_str.c_str()));
  } catch (...) {
    return slint::Image();
  }
}

bool pointInRect(float x, float y, const BrowserLogicalRect& rect) {
  if (rect.width == 0 || rect.height == 0) {
    return false;
  }
  return x >= static_cast<float>(rect.x) &&
         y >= static_cast<float>(rect.y) &&
         x < static_cast<float>(rect.x + static_cast<int32_t>(rect.width)) &&
         y < static_cast<float>(rect.y + static_cast<int32_t>(rect.height));
}

BrowserLogicalRect readBrowserRectFromUi(const MainEditorWindow& ui) {
  BrowserLogicalRect rect{};
  const float w = ui.get_browser_width();
  const float h = ui.get_browser_height();
  rect.x = static_cast<int32_t>(ui.get_browser_origin_x());
  rect.y = static_cast<int32_t>(ui.get_browser_origin_y());
  rect.width = w > 0.0f ? static_cast<uint32_t>(w) : 0u;
  rect.height = h > 0.0f ? static_cast<uint32_t>(h) : 0u;
  return rect;
}

struct SlintPointerCoords {
  float x{0.0f};
  float y{0.0f};
};

SlintPointerCoords mapWindowPointerToSlint(WindowSystem* window_system, float x,
                                           float y) {
  const eastl::array<float, 2> logical =
      mapWindowPointerToLogical(window_system, x, y);
  return {logical[0], logical[1]};
}

struct WindowClientMouseState {
  float x{0.0f};
  float y{0.0f};
  bool left_down{false};
  const char* source{"none"};
};

bool querySdlLeftMouseDown() {
  return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
}



WindowClientMouseState queryWindowClientMouseState(WindowSystem* window_system) {
  WindowClientMouseState state{};
  if (window_system) {
    SDL_MouseButtonFlags buttons = SDL_GetMouseState(&state.x, &state.y);
    state.left_down = (buttons & SDL_BUTTON_LMASK) != 0;
    state.source = "sdl";
  }
  return state;
}

slint::LogicalPosition slintPointerPosition(WindowSystem* window_system, float window_x,
                                           float window_y) {
  const SlintPointerCoords pointer =
      mapWindowPointerToSlint(window_system, window_x, window_y);
  return slint::LogicalPosition({pointer.x, pointer.y});
}

int32_t resolveHierarchyTreeOriginY(const MainEditorWindow& ui) {
  const int32_t hierarchy_origin_y =
      static_cast<int32_t>(ui.get_hierarchy_origin_y());
  const int32_t slint_tree_y =
      static_cast<int32_t>(ui.get_hierarchy_tree_origin_y());
  constexpr int32_t k_max_tree_origin_below_panel = 120;
  if (slint_tree_y > hierarchy_origin_y &&
      slint_tree_y <= hierarchy_origin_y + k_max_tree_origin_below_panel) {
    return slint_tree_y;
  }
  constexpr int32_t k_tree_chrome_height_px = 36;
  return hierarchy_origin_y + k_tree_chrome_height_px;
}

int32_t resolveContentBrowserTreeOriginY(const MainEditorWindow& ui) {
  const int32_t browser_origin_y = static_cast<int32_t>(ui.get_browser_origin_y());
  const int32_t slint_tree_y =
      static_cast<int32_t>(ui.get_browser_tree_origin_y());
  // Slint absolute_position for the tree is in the same space as
  // browser-origin (window/logical layout units, not drawable pixels).
  constexpr int32_t k_max_tree_origin_below_browser = 220;
  if (slint_tree_y > browser_origin_y &&
      slint_tree_y <= browser_origin_y + k_max_tree_origin_below_browser) {
    return slint_tree_y;
  }
  // Fallback when grid layout reports a bogus tree Y (e.g. 394).
  constexpr int32_t k_tree_chrome_height_px = 66;
  return browser_origin_y + k_tree_chrome_height_px;
}

std::filesystem::path g_last_catalog_refresh_root;

bool loadInspectorBehaviourCatalog(eastl::vector<BehaviourCatalogType>& out) {
  out.clear();
  if (!g_runtime_global_context.m_file_system) {
    return false;
  }
  const std::filesystem::path project_root =
      g_runtime_global_context.m_file_system->getProjectRoot();
  if (g_last_catalog_refresh_root != project_root) {
    g_last_catalog_refresh_root = project_root;
    ensureProjectBehaviourCatalog(project_root);
  }
  const std::filesystem::path catalog_path =
      project_root / ".blunder" / "behaviour_catalog.json";
  eastl::string error;
  if (!loadBehaviourTypeCatalog(catalog_path, out, error)) {
    return false;
  }
  return true;
}

std::shared_ptr<slint::VectorModel<BehaviourRow>> makeBehaviourRowModel(
    const eastl::vector<InspectorBehaviourRowData>& rows) {
  auto model = std::make_shared<slint::VectorModel<BehaviourRow>>();
  for (const InspectorBehaviourRowData& row : rows) {
    BehaviourRow slint_row{};
    slint_row.behaviour_id = static_cast<int>(row.behaviour_id);
    slint_row.type_name = slint::SharedString(row.type_name.c_str());
    slint_row.missing = row.missing;
    auto prop_model = std::make_shared<slint::VectorModel<BehaviourPropRow>>();
    for (const InspectorBehaviourPropRowData& prop : row.props) {
      BehaviourPropRow slint_prop{};
      slint_prop.key = slint::SharedString(prop.key.c_str());
      slint_prop.kind = slint::SharedString(prop.kind.c_str());
      slint_prop.bool_value = prop.bool_value;
      slint_prop.number_value = prop.number_value;
      slint_prop.string_value = slint::SharedString(prop.string_value.c_str());
      slint_prop.missing_type = prop.missing_type;
      slint_prop.clip_name_invalid = prop.clip_name_invalid;
      prop_model->push_back(slint_prop);
    }
    slint_row.props = prop_model;
    model->push_back(slint_row);
  }
  return model;
}

std::shared_ptr<slint::VectorModel<slint::SharedString>> makeBehaviourTypeChoiceModel(
    const eastl::vector<eastl::string>& choices) {
  auto model = std::make_shared<slint::VectorModel<slint::SharedString>>();
  for (const eastl::string& choice : choices) {
    model->push_back(slint::SharedString(choice.c_str()));
  }
  return model;
}

std::shared_ptr<slint::VectorModel<HierarchyRowIcon>> makeHierarchyIconModel(
    const eastl::vector<HierarchyRowIconSlot>& icons) {
  auto model = std::make_shared<slint::VectorModel<HierarchyRowIcon>>();
  for (const HierarchyRowIconSlot& slot : icons) {
    HierarchyRowIcon row{};
    row.kind = static_cast<int>(slot.kind);
    row.index = slot.index;
    model->push_back(row);
  }
  return model;
}

std::shared_ptr<slint::VectorModel<SkeletonModifierRow>> makeSkeletonModifierRowModel(
    const eastl::vector<InspectorSkeletonModifierRowData>& rows) {
  auto model = std::make_shared<slint::VectorModel<SkeletonModifierRow>>();
  for (const InspectorSkeletonModifierRowData& row : rows) {
    SkeletonModifierRow slint_row{};
    slint_row.modifier_index = static_cast<int>(row.index);
    slint_row.type_name = slint::SharedString(row.type_name.c_str());
    slint_row.enabled = row.enabled;
    slint_row.missing = row.missing;
    slint_row.bone_name = slint::SharedString(row.bone_name.c_str());
    slint_row.open_amount = row.open_amount;
    slint_row.attach_driven = row.attach_driven;
    slint_row.target_x = row.target.x;
    slint_row.target_y = row.target.y;
    slint_row.target_z = row.target.z;
    slint_row.child_entity_name = slint::SharedString(row.child_entity_name.c_str());
    slint_row.end_bone_name = slint::SharedString(row.end_bone_name.c_str());
    slint_row.stiffness = row.stiffness;
    slint_row.drag = row.drag;
    slint_row.gravity_x = row.gravity.x;
    slint_row.gravity_y = row.gravity.y;
    slint_row.gravity_z = row.gravity.z;
    slint_row.end_bone_length = row.end_bone_length;
    model->push_back(slint_row);
  }
  return model;
}

std::shared_ptr<slint::VectorModel<slint::SharedString>> makeSkeletonModifierTypeChoiceModel(
    const eastl::vector<eastl::string>& choices) {
  return makeBehaviourTypeChoiceModel(choices);
}

std::shared_ptr<slint::VectorModel<AnimationClipRow>> makeAnimationClipRowModel(
    const eastl::vector<InspectorAnimationClipRowData>& rows) {
  auto model = std::make_shared<slint::VectorModel<AnimationClipRow>>();
  for (const InspectorAnimationClipRowData& row : rows) {
    AnimationClipRow slint_row{};
    slint_row.entry_index = row.entry_index;
    slint_row.clip_name = slint::SharedString(row.clip_name.c_str());
    slint_row.clip_guid = slint::SharedString(row.clip_guid.c_str());
    slint_row.clip_display = slint::SharedString(row.clip_display.c_str());
    slint_row.clip_invalid = row.clip_invalid;
    model->push_back(slint_row);
  }
  return model;
}

std::shared_ptr<slint::VectorModel<AnimationClipPickerRow>>
makeAnimationClipPickerModel(
    const eastl::vector<AnimationClipPickerEntry>& entries) {
  auto model = std::make_shared<slint::VectorModel<AnimationClipPickerRow>>();
  for (const AnimationClipPickerEntry& entry : entries) {
    AnimationClipPickerRow row{};
    row.display_name = slint::SharedString(entry.display_name.c_str());
    row.guid = slint::SharedString(entry.guid.c_str());
    row.stem = slint::SharedString(entry.stem.c_str());
    model->push_back(row);
  }
  return model;
}

size_t findBehaviourIndex(Object* object, BehaviourId behaviour_id) {
  if (object == nullptr) {
    return static_cast<size_t>(-1);
  }
  for (size_t i = 0; i < object->getBehaviourCount(); ++i) {
    if (object->getBehaviourIdAt(i) == behaviour_id) {
      return i;
    }
  }
  return static_cast<size_t>(-1);
}

eastl::string behaviourPropKindFromCatalog(const eastl::vector<BehaviourCatalogType>& catalog,
                                           const eastl::string& type_name,
                                           const eastl::string& key) {
  const BehaviourCatalogType* type = findBehaviourCatalogType(catalog, type_name);
  if (type == nullptr) {
    return {};
  }
  for (const BehaviourCatalogMember& member : type->members) {
    if (member.name == key) {
      return behaviourCatalogKindName(member.kind);
    }
  }
  return {};
}

void copyBehaviourRowsToSnapshot(const slint::Model<BehaviourRow>& rows,
                                 eastl::vector<NativeFloatBehaviourRow>& out_rows) {
  out_rows.clear();
  for (std::size_t i = 0; i < rows.row_count(); ++i) {
    const BehaviourRow row = rows.row_data(i).value();
    NativeFloatBehaviourRow copy{};
    copy.behaviour_id = row.behaviour_id;
    copy.type_name = row.type_name.data();
    copy.missing = row.missing;
    if (const auto* props = row.props.get()) {
      for (std::size_t pi = 0; pi < props->row_count(); ++pi) {
        const BehaviourPropRow prop = props->row_data(pi).value();
        NativeFloatBehaviourPropRow prop_copy{};
        prop_copy.key = prop.key.data();
        prop_copy.kind = prop.kind.data();
        prop_copy.bool_value = prop.bool_value;
        prop_copy.number_value = prop.number_value;
        prop_copy.string_value = prop.string_value.data();
        prop_copy.missing_type = prop.missing_type;
        prop_copy.clip_name_invalid = prop.clip_name_invalid;
        copy.props.push_back(eastl::move(prop_copy));
      }
    }
    out_rows.push_back(eastl::move(copy));
  }
}

void copySkeletonModifierRowsToSnapshot(
    const slint::Model<SkeletonModifierRow>& rows,
    eastl::vector<NativeFloatSkeletonModifierRow>& out_rows) {
  out_rows.clear();
  for (std::size_t i = 0; i < rows.row_count(); ++i) {
    const SkeletonModifierRow row = rows.row_data(i).value();
    NativeFloatSkeletonModifierRow copy{};
    copy.modifier_index = row.modifier_index;
    copy.type_name = row.type_name.data();
    copy.enabled = row.enabled;
    copy.missing = row.missing;
    copy.bone_name = row.bone_name.data();
    copy.open_amount = row.open_amount;
    copy.attach_driven = row.attach_driven;
    copy.target_x = row.target_x;
    copy.target_y = row.target_y;
    copy.target_z = row.target_z;
    copy.child_entity_name = row.child_entity_name.data();
    copy.end_bone_name = row.end_bone_name.data();
    copy.stiffness = row.stiffness;
    copy.drag = row.drag;
    copy.gravity_x = row.gravity_x;
    copy.gravity_y = row.gravity_y;
    copy.gravity_z = row.gravity_z;
    copy.end_bone_length = row.end_bone_length;
    out_rows.push_back(eastl::move(copy));
  }
}

}  // namespace

std::optional<UiContext::LockedServices> SlintSystem::lockServices() const {
  if (const auto host = m_ui_host.lock()) {
    return host->lockEditorServices();
  }
  return std::nullopt;
}

void SlintSystem::syncHierarchy() {
  const auto services = lockServices();
  if (!m_window_component || !services || !services->hierarchy) {
    return;
  }

  HierarchySystem& hierarchy = *services->hierarchy;
  EditorSelectionSystem* selection = services->selection.get();
  const EntityId primary =
      selection ? selection->getPrimarySelection() : k_invalid_entity_id;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto tree_model = std::make_shared<slint::VectorModel<HierarchyTreeRow>>();
    constexpr size_t k_max_slint_hierarchy_rows = 2048;
    const eastl::vector<EditorHierarchyTreeRow>& rows = hierarchy.treeRows();
    const size_t row_count =
        rows.size() < k_max_slint_hierarchy_rows ? rows.size()
                                                 : k_max_slint_hierarchy_rows;
    if (rows.size() > k_max_slint_hierarchy_rows) {
      LOG_WARN("[SlintSystem::syncHierarchy] truncated {} rows to {}",
               rows.size(), k_max_slint_hierarchy_rows);
    }
    for (size_t i = 0; i < row_count; ++i) {
      const EditorHierarchyTreeRow& row = rows[i];
      ::HierarchyTreeRow slint_row{};
      slint_row.entity_id = static_cast<int>(row.entity_id);
      slint_row.name = slint::SharedString(row.display_name.c_str());
      slint_row.depth = row.depth;
      slint_row.expanded = row.is_expanded;
      slint_row.has_children = row.has_children;
      slint_row.is_last_sibling = row.is_last_sibling;
      slint_row.ancestor_cont_mask = static_cast<int>(row.ancestor_cont_mask);
      slint_row.object_active = row.object_active;
      slint_row.active_in_hierarchy = row.active_in_hierarchy;
      slint_row.selected =
          selection != nullptr &&
          selection->isSelected(static_cast<EntityId>(row.entity_id));
      slint_row.icons = makeHierarchyIconModel(row.icons);
      tree_model->push_back(slint_row);
    }
    m_window_component->operator->()->set_hierarchy_tree_rows(tree_model);
    m_window_component->operator->()->set_hierarchy_selected_entity_id(
        isValid(primary) ? static_cast<int>(primary) : 0);
    hierarchy.clearDirty();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncHierarchy] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncHierarchy] unknown exception");
  }
  pruneUnpinnedPreviewCards(primary);
  syncActiveSceneIndicator();
}

void SlintSystem::syncActiveSceneIndicator() {
  if (!m_window_component) {
    return;
  }
  const auto services = lockServices();
  eastl::string path;
  bool dirty = false;
  if (services && services->editor_scene_edit) {
    path = services->editor_scene_edit->activeScenePath();
    dirty = services->editor_scene_edit->isDirty();
  }
  eastl::string project_name;
  if (g_runtime_global_context.m_file_system) {
    project_name = projectDisplayNameFromRoot(
        g_runtime_global_context.m_file_system->getProjectRoot());
  }
  if (m_scene_indicator_initialized && path == m_synced_scene_path &&
      dirty == m_synced_scene_dirty &&
      project_name == m_synced_project_display_name) {
    return;
  }
  m_scene_indicator_initialized = true;
  m_synced_scene_path = path;
  m_synced_scene_dirty = dirty;
  m_synced_project_display_name = project_name;

  const eastl::string title =
      formatEditorWindowTitle(project_name, path, dirty);
  const eastl::string wordmark = formatApplicationBarWordmark(project_name);
  const eastl::string label = formatHierarchySceneLabel(path, dirty);
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    ui->set_window_title(slint::SharedString(title.c_str()));
    ui->set_app_bar_wordmark(slint::SharedString(wordmark.c_str()));
    ui->set_hierarchy_scene_display_name(slint::SharedString(label.c_str()));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncActiveSceneIndicator] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncActiveSceneIndicator] unknown exception");
  }
}

void SlintSystem::setAssetInspectorSelection(
    const eastl::string& mesh_descriptor_path) {
  if (!shouldEnterAssetInspectorForBrowserPath(mesh_descriptor_path)) {
    return;
  }
  m_inspector_asset_mode = true;
  m_inspector_asset_virtual_path = mesh_descriptor_path;
  m_inspector_mesh_preview.bindMesh(mesh_descriptor_path);
  syncInspectorFromSelection();
  tickInspectorMeshPreview();
}

void SlintSystem::clearAssetInspectorSelection() {
  if (!m_inspector_asset_mode) {
    return;
  }
  m_inspector_asset_mode = false;
  m_inspector_asset_virtual_path.clear();
  m_inspector_mesh_preview.clear();
  clearInspectorMeshPreviewImage();
  syncInspectorFromSelection();
}

void SlintSystem::syncInspectorAssetMode() {
  if (!m_window_component) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }

  AssetInspectorIdentity identity{};
  resolveMeshAssetInspectorIdentity(
      m_inspector_asset_virtual_path,
      g_runtime_global_context.m_asset_registry.get(),
      g_runtime_global_context.m_file_system.get(), identity);

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_applying_inspector_sync = true;
    auto& ui = *m_window_component;

    ui->set_inspector_asset_mode(true);
    ui->set_inspector_has_selection(false);
    ui->set_inspector_entity_name(slint::SharedString(""));
    ui->set_inspector_object_active(true);
    ui->set_inspector_object_active_mixed(false);
    ui->set_inspector_multi_edit_visible(false);
    ui->set_inspector_asset_display_name(
        slint::SharedString(identity.display_name.c_str()));
    ui->set_inspector_asset_guid(slint::SharedString(identity.guid.c_str()));
    ui->set_inspector_asset_type(slint::SharedString(identity.type_label.c_str()));
    ui->set_inspector_asset_intermediate_path(
        slint::SharedString(identity.intermediate_path.c_str()));
    m_applying_inspector_sync = false;
  } catch (const std::exception& e) {
    m_applying_inspector_sync = false;
    LOG_ERROR("[SlintSystem::syncInspectorAssetMode] {}", e.what());
  } catch (...) {
    m_applying_inspector_sync = false;
    LOG_ERROR("[SlintSystem::syncInspectorAssetMode] unknown exception");
  }

  g_runtime_global_context.setInspectorAssetMode(true);
  pushMeshMaterialInspectorFields();
}

namespace {

bool endsWithPathSuffix(const eastl::string& path, const char* suffix) {
  const size_t n = std::strlen(suffix);
  return path.size() >= n && path.compare(path.size() - n, n, suffix) == 0;
}

OptionalOverrideSlot* meshSlot(MeshMaterialOverride& overlay, int slot) {
  switch (slot) {
    case 0:
      return &overlay.base_color_texture;
    case 1:
      return &overlay.metallic_roughness_texture;
    case 2:
      return &overlay.normal_texture;
    case 3:
      return &overlay.occlusion_texture;
    default:
      return nullptr;
  }
}

const OptionalOverrideSlot* meshSlot(const MeshMaterialOverride& overlay,
                                     int slot) {
  return meshSlot(const_cast<MeshMaterialOverride&>(overlay), slot);
}

bool descriptorsMaterialEqual(const MeshAssetDescriptor& a,
                              const MeshAssetDescriptor& b) {
  return a.material_override == b.material_override &&
         a.texture_guids == b.texture_guids;
}

bool parseCssHexRgb(const slint::SharedString& text, float& r, float& g,
                    float& b) {
  std::string s(text.data());
  while (!s.empty() &&
         std::isspace(static_cast<unsigned char>(s.front()))) {
    s.erase(s.begin());
  }
  while (!s.empty() &&
         std::isspace(static_cast<unsigned char>(s.back()))) {
    s.pop_back();
  }
  if (!s.empty() && s.front() == '#') {
    s.erase(s.begin());
  }
  if (s.size() == 3) {
    s = {s[0], s[0], s[1], s[1], s[2], s[2]};
  }
  if (s.size() != 6) {
    return false;
  }
  const auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') {
      return c - '0';
    }
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (c >= 'a' && c <= 'f') {
      return 10 + (c - 'a');
    }
    return -1;
  };
  int bytes[3]{};
  for (int i = 0; i < 3; ++i) {
    const int hi = nibble(s[static_cast<size_t>(i) * 2]);
    const int lo = nibble(s[static_cast<size_t>(i) * 2 + 1]);
    if (hi < 0 || lo < 0) {
      return false;
    }
    bytes[i] = hi * 16 + lo;
  }
  r = static_cast<float>(bytes[0]) / 255.0f;
  g = static_cast<float>(bytes[1]) / 255.0f;
  b = static_cast<float>(bytes[2]) / 255.0f;
  return true;
}

void patchMeshMaterialField(MeshAssetDescriptor& after, int field, float a,
                            float b, float c, float d) {
  MeshMaterialOverride& overlay = after.material_override;
  switch (field) {
    case 0:
      overlay.base_color.present = true;
      overlay.base_color.value = glm::vec4(a, b, c, d);
      break;
    case 1:
      overlay.metallic.present = true;
      overlay.metallic.value = a;
      break;
    case 2:
      overlay.roughness.present = true;
      overlay.roughness.value = a;
      break;
    case 3:
      overlay.ambient.present = true;
      overlay.ambient.value = glm::vec3(a, b, c);
      break;
    case 4:
      overlay.diffuse.present = true;
      overlay.diffuse.value = glm::vec3(a, b, c);
      break;
    case 5:
      overlay.specular.present = true;
      overlay.specular.value = glm::vec3(a, b, c);
      break;
    case 6:
      overlay.shininess.present = true;
      overlay.shininess.value = a;
      break;
    default:
      break;
  }
}

}  // namespace

void SlintSystem::onInspectorActivated() {
  g_runtime_global_context.setContentBrowserHasInputFocus(false);
  g_runtime_global_context.setAttachmentPreviewHasInputFocus(false);
  g_runtime_global_context.setInspectorHasInputFocus(true);
  g_runtime_global_context.setInspectorAssetMode(m_inspector_asset_mode);
}

void SlintSystem::pushMeshMaterialInspectorFields() {
  if (!m_window_component) {
    return;
  }
  auto& ui = *m_window_component;
  FileSystem* file_system = g_runtime_global_context.m_file_system.get();
  AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  AssetManager* assets = g_runtime_global_context.m_asset_manager.get();
  MeshAssetDescriptor descriptor{};
  if (!m_inspector_asset_mode ||
      !loadMeshAssetDescriptor(m_inspector_asset_virtual_path, file_system,
                               descriptor)) {
    ui->set_mesh_material_section_visible(false);
    return;
  }

  const MeshMaterialOverride& overlay = descriptor.material_override;
  eastl::shared_ptr<MaterialAsset> material;
  if (assets != nullptr) {
    if (const auto mesh = assets->loadMesh(m_inspector_asset_virtual_path)) {
      material = mesh->getMaterialAsset();
    }
  }

  const auto slotName = [&](const OptionalOverrideSlot& slot,
                            bool import_assigned) -> eastl::pair<eastl::string, bool> {
    if (slot.present) {
      if (slot.guid.empty()) {
        return {eastl::string(), false};
      }
      eastl::string path;
      if (registry != nullptr) {
        path = registry->resolveGuid(slot.guid);
      }
      if (path.empty()) {
        return {slot.guid, true};
      }
      return {meshAssetDisplayNameFromPath(path), true};
    }
    return {import_assigned ? eastl::string("Import") : eastl::string(),
            import_assigned};
  };

  glm::vec4 base_color(1.0f);
  if (overlay.base_color.present) {
    base_color = overlay.base_color.value;
  } else if (material) {
    base_color = material->getBaseColorFactor();
  }
  const float metallic = overlay.metallic.present
                             ? overlay.metallic.value
                             : (material ? material->getMetallicFactor() : 0.0f);
  const float roughness =
      overlay.roughness.present
          ? overlay.roughness.value
          : (material ? material->getRoughnessFactor() : 1.0f);
  glm::vec3 ambient(0.0f);
  if (overlay.ambient.present) {
    ambient = overlay.ambient.value;
  } else if (material) {
    ambient = material->getAmbientColor();
  }
  glm::vec3 diffuse(1.0f);
  if (overlay.diffuse.present) {
    diffuse = overlay.diffuse.value;
  } else if (material) {
    diffuse = material->getDiffuseColor();
  }
  glm::vec3 specular(0.4f);
  if (overlay.specular.present) {
    specular = overlay.specular.value;
  } else if (material) {
    specular = material->getSpecularColor();
  }
  const float shininess = overlay.shininess.present
                              ? overlay.shininess.value
                              : (material ? material->getShininess() : 32.0f);
  const bool unlit =
      overlay.unlit.present ? overlay.unlit.value
                            : (material ? material->isUnlit() : false);
  const bool double_sided =
      overlay.double_sided.present ? overlay.double_sided.value
                                   : (material ? material->isDoubleSided() : false);
  const bool expand_hierarchy = descriptor.import.expand_hierarchy;

  const auto base_slot =
      slotName(overlay.base_color_texture,
               material && material->hasBaseColorTexture());
  const auto metal_slot =
      slotName(overlay.metallic_roughness_texture,
               material && material->hasMetallicRoughnessTexture());
  const auto normal_slot =
      slotName(overlay.normal_texture, material && material->hasNormalTexture());
  const auto occlusion_slot = slotName(
      overlay.occlusion_texture, material && material->hasOcclusionTexture());

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    ui->set_mesh_material_section_visible(true);
    ui->set_mesh_expand_hierarchy(expand_hierarchy);
    ui->set_mesh_material_unlit(unlit);
    ui->set_mesh_material_double_sided(double_sided);
    ui->set_mesh_base_color_r(base_color.r);
    ui->set_mesh_base_color_g(base_color.g);
    ui->set_mesh_base_color_b(base_color.b);
    ui->set_mesh_base_color_a(base_color.a);
    ui->set_mesh_metallic(metallic);
    ui->set_mesh_roughness(roughness);
    ui->set_mesh_ambient_r(ambient.x);
    ui->set_mesh_ambient_g(ambient.y);
    ui->set_mesh_ambient_b(ambient.z);
    ui->set_mesh_diffuse_r(diffuse.x);
    ui->set_mesh_diffuse_g(diffuse.y);
    ui->set_mesh_diffuse_b(diffuse.z);
    ui->set_mesh_specular_r(specular.x);
    ui->set_mesh_specular_g(specular.y);
    ui->set_mesh_specular_b(specular.z);
    ui->set_mesh_shininess(shininess);
    ui->set_mesh_slot_base_color_name(slint::SharedString(base_slot.first.c_str()));
    ui->set_mesh_slot_base_color_assigned(base_slot.second);
    ui->set_mesh_slot_metallic_name(slint::SharedString(metal_slot.first.c_str()));
    ui->set_mesh_slot_metallic_assigned(metal_slot.second);
    ui->set_mesh_slot_normal_name(slint::SharedString(normal_slot.first.c_str()));
    ui->set_mesh_slot_normal_assigned(normal_slot.second);
    ui->set_mesh_slot_occlusion_name(
        slint::SharedString(occlusion_slot.first.c_str()));
    ui->set_mesh_slot_occlusion_assigned(occlusion_slot.second);
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::pushMeshMaterialInspectorFields] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::pushMeshMaterialInspectorFields] unknown exception");
  }
}

void SlintSystem::commitMeshMaterialPatch(
    MeshAssetDescriptor after, const char* label) {
  FileSystem* file_system = g_runtime_global_context.m_file_system.get();
  MeshAssetDescriptor before{};
  if (!loadMeshAssetDescriptor(m_inspector_asset_virtual_path, file_system,
                               before)) {
    return;
  }
  rebuildMeshTextureGuids(after);
  if (descriptorsMaterialEqual(before, after)) {
    return;
  }
  auto command = makeMeshMaterialOverrideCommand(
      file_system, g_runtime_global_context.m_asset_manager.get(),
      &m_inspector_mesh_preview, m_inspector_asset_virtual_path, before,
      after, eastl::string(label));
  if (!command) {
    return;
  }
  command->redo();
  pushGlobalCommand(eastl::move(command));
  pushMeshMaterialInspectorFields();
}

void SlintSystem::commitMeshExpandHierarchy(bool expand_hierarchy) {
  onInspectorActivated();
  m_inspector_mesh_material_edit_open = false;
  FileSystem* file_system = g_runtime_global_context.m_file_system.get();
  MeshAssetDescriptor before{};
  if (!loadMeshAssetDescriptor(m_inspector_asset_virtual_path, file_system,
                               before)) {
    return;
  }
  MeshAssetDescriptor after = before;
  after.import.expand_hierarchy = expand_hierarchy;
  if (before.import.expand_hierarchy == after.import.expand_hierarchy) {
    return;
  }
  auto command = makeMeshMaterialOverrideCommand(
      file_system, g_runtime_global_context.m_asset_manager.get(),
      &m_inspector_mesh_preview, m_inspector_asset_virtual_path, before,
      after, eastl::string("Edit Mesh Expand Hierarchy"));
  if (!command) {
    return;
  }
  command->redo();
  pushGlobalCommand(eastl::move(command));
  pushMeshMaterialInspectorFields();
}

void SlintSystem::commitMeshMaterialUnlit(bool unlit) {
  onInspectorActivated();
  m_inspector_mesh_material_edit_open = false;
  MeshAssetDescriptor after{};
  if (!loadMeshAssetDescriptor(m_inspector_asset_virtual_path,
                               g_runtime_global_context.m_file_system.get(),
                               after)) {
    return;
  }
  after.material_override.unlit.present = true;
  after.material_override.unlit.value = unlit;
  commitMeshMaterialPatch(eastl::move(after), "Edit Mesh Unlit");
}

void SlintSystem::commitMeshMaterialDoubleSided(bool double_sided) {
  onInspectorActivated();
  m_inspector_mesh_material_edit_open = false;
  MeshAssetDescriptor after{};
  if (!loadMeshAssetDescriptor(m_inspector_asset_virtual_path,
                               g_runtime_global_context.m_file_system.get(),
                               after)) {
    return;
  }
  after.material_override.double_sided.present = true;
  after.material_override.double_sided.value = double_sided;
  commitMeshMaterialPatch(eastl::move(after), "Edit Mesh Two-Sided");
}

void SlintSystem::applyMeshMaterialScalar(int field, float a, float b, float c,
                                          float d, bool commit) {
  onInspectorActivated();
  FileSystem* file_system = g_runtime_global_context.m_file_system.get();
  MeshAssetDescriptor disk{};
  if (!loadMeshAssetDescriptor(m_inspector_asset_virtual_path, file_system,
                               disk)) {
    return;
  }
  if (field < 0 || field > 6) {
    return;
  }
  if (!commit) {
    if (!m_inspector_mesh_material_edit_open) {
      m_inspector_mesh_material_edit_before = disk;
      m_inspector_mesh_material_edit_open = true;
    }
    MeshAssetDescriptor live = m_inspector_mesh_material_edit_before;
    patchMeshMaterialField(live, field, a, b, c, d);
    rebuildMeshTextureGuids(live);
    if (AssetManager* assets = g_runtime_global_context.m_asset_manager.get()) {
      assets->previewMeshMaterialOverride(m_inspector_asset_virtual_path,
                                          live.material_override);
    }
    m_inspector_mesh_preview.markDirty();
    tickInspectorMeshPreview();
    return;
  }
  const MeshAssetDescriptor command_before =
      m_inspector_mesh_material_edit_open ? m_inspector_mesh_material_edit_before
                                         : disk;
  m_inspector_mesh_material_edit_open = false;
  MeshAssetDescriptor after = command_before;
  patchMeshMaterialField(after, field, a, b, c, d);
  commitMeshMaterialPatch(eastl::move(after), "Edit Mesh Material");
}

void SlintSystem::applyInspectorColorHex(int target,
                                         const slint::SharedString& hex) {
  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
  if (!parseCssHexRgb(hex, r, g, b) || !m_window_component) {
    return;
  }
  auto& ui = *m_window_component;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    switch (target) {
      case 0:
        ui->set_inspector_light_color_r(r);
        ui->set_inspector_light_color_g(g);
        ui->set_inspector_light_color_b(b);
        break;
      case 1:
        ui->set_mesh_base_color_r(r);
        ui->set_mesh_base_color_g(g);
        ui->set_mesh_base_color_b(b);
        break;
      case 2:
        ui->set_mesh_ambient_r(r);
        ui->set_mesh_ambient_g(g);
        ui->set_mesh_ambient_b(b);
        break;
      case 3:
        ui->set_mesh_diffuse_r(r);
        ui->set_mesh_diffuse_g(g);
        ui->set_mesh_diffuse_b(b);
        break;
      case 4:
        ui->set_mesh_specular_r(r);
        ui->set_mesh_specular_g(g);
        ui->set_mesh_specular_b(b);
        break;
      case 5:
        ui->set_inspector_fog_albedo_r(r);
        ui->set_inspector_fog_albedo_g(g);
        ui->set_inspector_fog_albedo_b(b);
        break;
      case 6:
        ui->set_inspector_fog_emission_r(r);
        ui->set_inspector_fog_emission_g(g);
        ui->set_inspector_fog_emission_b(b);
        break;
      case 7:
        ui->set_inspector_env_sky_top_r(r);
        ui->set_inspector_env_sky_top_g(g);
        ui->set_inspector_env_sky_top_b(b);
        break;
      case 8:
        ui->set_inspector_env_sky_horizon_r(r);
        ui->set_inspector_env_sky_horizon_g(g);
        ui->set_inspector_env_sky_horizon_b(b);
        break;
      case 9:
        ui->set_inspector_env_bg_color_r(r);
        ui->set_inspector_env_bg_color_g(g);
        ui->set_inspector_env_bg_color_b(b);
        break;
      case 10:
        ui->set_inspector_tether_color_r(r);
        ui->set_inspector_tether_color_g(g);
        ui->set_inspector_tether_color_b(b);
        break;
      default:
        return;
    }
  } catch (...) {
    return;
  }
  if (target == 0) {
    applyInspectorLight(true);
    return;
  }
  if (target == 5 || target == 6) {
    applyInspectorFog(true);
    return;
  }
  if (target == 7 || target == 8 || target == 9) {
    applyInspectorEnvironment(true);
    return;
  }
  if (target == 10) {
    applyInspectorTether(true);
    return;
  }
  const int field = target == 1 ? 0 : (target == 2 ? 3 : (target == 3 ? 4 : 5));
  const float alpha =
      target == 1 ? ui->get_mesh_base_color_a() : 0.0f;
  applyMeshMaterialScalar(field, r, g, b, alpha, true);
}

void SlintSystem::applyPreviewColorHex(int entity_id, int kind, int index,
                                       const slint::SharedString& hex) {
  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
  if (!parseCssHexRgb(hex, r, g, b)) {
    return;
  }
  const auto services = lockServices();
  SceneInstance* scene =
      services && services->scene ? services->scene->getActiveInstance() : nullptr;
  if (scene == nullptr) {
    return;
  }
  const EntityId id = static_cast<EntityId>(entity_id);
  if (kind == static_cast<int>(HierarchyRowIconKind::Fog)) {
    const FogComponent* existing = scene->getFog(id);
    if (existing == nullptr) {
      return;
    }
    applyPreviewFog(entity_id, kind, index, existing->enabled, existing->volumetric_enabled,
                    existing->density, existing->height_falloff, existing->view_distance, r,
                    g, b, existing->scattering_g, true);
    syncAttachmentPreviewCards();
    return;
  }
  const LightComponent* existing = scene->getLight(id);
  if (existing == nullptr) {
    return;
  }
  applyPreviewLight(entity_id, kind, index, static_cast<int>(existing->type), r,
                    g, b, existing->intensity, existing->enabled,
                    existing->range, true);
  syncAttachmentPreviewCards();
}

void SlintSystem::commitMeshMaterialReset() {
  onInspectorActivated();
  m_inspector_mesh_material_edit_open = false;
  MeshAssetDescriptor after{};
  if (!loadMeshAssetDescriptor(m_inspector_asset_virtual_path,
                               g_runtime_global_context.m_file_system.get(),
                               after)) {
    return;
  }
  after.material_override = {};
  commitMeshMaterialPatch(eastl::move(after), "Reset Mesh Material Overrides");
}

eastl::string SlintSystem::guidFromBrowserTexture(bool from_drop) const {
  eastl::string path;
  if (from_drop && m_window_component) {
    path = (*m_window_component)->get_browser_drag_source_path().data();
  } else if (!m_browser_selected_grid_paths.empty()) {
    path = m_browser_selected_grid_paths.back();
  }
  if (!endsWithPathSuffix(path, ".texture.yaml")) {
    return {};
  }
  const AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  if (registry == nullptr) {
    return {};
  }
  return registry->findGuidForPath(path);
}

void SlintSystem::commitMeshSlotGuid(int slot, const eastl::string& guid,
                                     bool clear) {
  onInspectorActivated();
  MeshAssetDescriptor after{};
  if (!loadMeshAssetDescriptor(m_inspector_asset_virtual_path,
                               g_runtime_global_context.m_file_system.get(),
                               after)) {
    return;
  }
  OptionalOverrideSlot* overlay_slot = meshSlot(after.material_override, slot);
  if (overlay_slot == nullptr) {
    return;
  }
  overlay_slot->present = true;
  overlay_slot->guid = clear ? eastl::string() : guid;
  commitMeshMaterialPatch(eastl::move(after), "Edit Mesh Texture Slot");
}

void SlintSystem::commitMeshSlotPick(int slot) {
  const eastl::string guid = guidFromBrowserTexture(false);
  if (guid.empty()) {
    return;
  }
  commitMeshSlotGuid(slot, guid, false);
}

void SlintSystem::commitMeshSlotClear(int slot) {
  commitMeshSlotGuid(slot, {}, true);
}

void SlintSystem::commitMeshSlotDrop(int slot, const eastl::string& dropped_path) {
  eastl::string guid;
  if (!dropped_path.empty()) {
    if (!endsWithPathSuffix(dropped_path, ".texture.yaml")) {
      return;
    }
    const AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
    if (registry != nullptr) {
      guid = registry->findGuidForPath(dropped_path);
    }
  } else {
    guid = guidFromBrowserTexture(true);
  }
  if (guid.empty()) {
    return;
  }
  commitMeshSlotGuid(slot, guid, false);
}

void SlintSystem::commitAnimationClipDrop(int drop_target,
                                          const eastl::string& dropped_path) {
  if (drop_target == k_animation_clip_drop_miss ||
      !endsWithAnimationClipDescriptor(dropped_path)) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
  if (registry == nullptr) {
    return;
  }
  const eastl::string guid = registry->findGuidForPath(dropped_path);
  if (guid.empty()) {
    return;
  }
  eastl::vector<AnimationPlayer::ClipBinding> before;
  eastl::vector<AnimationPlayer::ClipBinding> after;
  const eastl::string stem = animationClipStemFromDescriptorPath(dropped_path);
  if (applyInspectorAnimationClipDrop(*scene, ids[0], drop_target, stem, guid,
                                      before, after)) {
    pushDocumentCommand(makeSetAnimationPlayerClipBindingsCommand(
        scene, ids[0], before, after, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    syncInspectorAnimationPlayerFromSelection();
    syncInspectorBehavioursFromSelection();
  }
}

void SlintSystem::syncInspectorFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  if (m_inspector_asset_mode) {
    syncInspectorAssetMode();
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_applying_inspector_sync = true;
    auto& ui = *m_window_component;

    const auto set_float_unless_focused = [&](int field_id, auto setter, float value) {
      if (m_inspector_focused_field == field_id) {
        return;
      }
      setter(value);
    };

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_asset_mode(false);
      ui->set_inspector_has_selection(false);
      ui->set_inspector_entity_name(slint::SharedString(""));
      ui->set_inspector_object_active(true);
      ui->set_inspector_object_active_mixed(false);
      ui->set_inspector_multi_edit_visible(false);
      ui->set_mesh_material_section_visible(false);
      g_runtime_global_context.setInspectorAssetMode(false);
      m_applying_inspector_sync = false;
      if (selection) {
        selection->clearDirty();
      }
      syncInspectorBehavioursFromSelection();
      syncInspectorSkeletonModifiersFromSelection();
      syncInspectorCameraFromSelection();
      syncInspectorCameraFollowFromSelection();
      syncInspectorTetherFromSelection();
      syncInspectorLightFromSelection();
      syncInspectorFogFromSelection();
      syncInspectorEnvironmentFromSelection();
      syncInspectorColliderFromSelection();
      syncInspectorCharacterControllerFromSelection();
      syncInspectorGroupsFromSelection();
      syncInspectorAnimationPlayerFromSelection();
      syncInspectorUniqueAttachmentsFromSelection();
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    Entity* primary = scene->getEntity(selection->getPrimarySelection());
    if (primary == nullptr || ids.empty()) {
      ui->set_inspector_asset_mode(false);
      ui->set_inspector_has_selection(false);
      ui->set_inspector_entity_name(slint::SharedString(""));
      ui->set_inspector_object_active(true);
      ui->set_inspector_object_active_mixed(false);
      ui->set_inspector_multi_edit_visible(false);
      ui->set_mesh_material_section_visible(false);
      g_runtime_global_context.setInspectorAssetMode(false);
      m_applying_inspector_sync = false;
      selection->clearDirty();
      syncInspectorBehavioursFromSelection();
      syncInspectorSkeletonModifiersFromSelection();
      syncInspectorCameraFromSelection();
      syncInspectorCameraFollowFromSelection();
      syncInspectorTetherFromSelection();
      syncInspectorLightFromSelection();
      syncInspectorFogFromSelection();
      syncInspectorEnvironmentFromSelection();
      syncInspectorColliderFromSelection();
      syncInspectorCharacterControllerFromSelection();
      syncInspectorGroupsFromSelection();
      syncInspectorAnimationPlayerFromSelection();
      syncInspectorUniqueAttachmentsFromSelection();
      return;
    }

    const bool multi = ids.size() > 1;
    const bool delta_mode =
        multi && m_inspector_multi_edit_mode == InspectorMultiEditMode::delta;
    const bool euler_mode =
        multi || m_inspector_rotation_mode == InspectorRotationEditMode::euler;

    ui->set_inspector_asset_mode(false);
    ui->set_mesh_material_section_visible(false);
    g_runtime_global_context.setInspectorAssetMode(false);
    ui->set_inspector_has_selection(true);
    if (multi) {
      char label[64];
      std::snprintf(label, sizeof(label), "%zu selected", ids.size());
      ui->set_inspector_entity_name(slint::SharedString(label));
    } else {
      ui->set_inspector_entity_name(
          slint::SharedString(primary->getName().c_str()));
    }
    bool any_active = false;
    bool any_inactive = false;
    for (EntityId id : ids) {
      if (scene->isObjectActive(id)) {
        any_active = true;
      } else {
        any_inactive = true;
      }
    }
    ui->set_inspector_object_active(any_active && !any_inactive);
    ui->set_inspector_object_active_mixed(any_active && any_inactive);
    ui->set_inspector_multi_edit_visible(multi);
    ui->set_inspector_multi_edit_absolute(
        m_inspector_multi_edit_mode == InspectorMultiEditMode::absolute);
    ui->set_inspector_scale_link_enabled(m_inspector_scale_link);
    ui->set_inspector_rotation_edit_mode_euler(euler_mode);

    auto gather_component = [&](auto getter) {
      float first = 0.0f;
      bool have = false;
      bool mixed = false;
      for (EntityId id : ids) {
        Entity* e = scene->getEntity(id);
        if (!e) {
          continue;
        }
        const float v = getter(*e);
        if (!have) {
          first = v;
          have = true;
        } else if (isMixedComponent(first, v)) {
          mixed = true;
        }
      }
      return std::pair<float, bool>{first, mixed};
    };

    // Position / Scale use Absolute|Delta. Rotation multi-edit is always Delta
    // (0 baseline) regardless of the Absolute/Delta toggle for TRS.
    const auto sync_trs_axis = [&](int field_id, auto setter, auto mixed_setter,
                                   auto getter) {
      const auto [value, mixed] = gather_component(getter);
      mixed_setter(multi && !delta_mode && mixed);
      if (delta_mode) {
        set_float_unless_focused(field_id, setter, 0.0f);
      } else if (!(multi && mixed)) {
        set_float_unless_focused(field_id, setter, value);
      }
    };
    const auto sync_rot_axis = [&](int field_id, auto setter, auto mixed_setter,
                                   auto getter) {
      const auto [value, mixed] = gather_component(getter);
      mixed_setter(false);
      if (multi) {
        set_float_unless_focused(field_id, setter, 0.0f);
      } else {
        set_float_unless_focused(field_id, setter, value);
      }
      (void)mixed;
    };

    sync_trs_axis(
        0, [&](float v) { ui->set_inspector_pos_x(v); },
        [&](bool m) { ui->set_inspector_pos_x_mixed(m); },
        [](Entity& e) { return e.getPosition().x; });
    sync_trs_axis(
        1, [&](float v) { ui->set_inspector_pos_y(v); },
        [&](bool m) { ui->set_inspector_pos_y_mixed(m); },
        [](Entity& e) { return e.getPosition().y; });
    sync_trs_axis(
        2, [&](float v) { ui->set_inspector_pos_z(v); },
        [&](bool m) { ui->set_inspector_pos_z_mixed(m); },
        [](Entity& e) { return e.getPosition().z; });

    sync_rot_axis(
        3, [&](float v) { ui->set_inspector_rot_x(v); },
        [&](bool m) { ui->set_inspector_rot_x_mixed(m); },
        [](Entity& e) {
          return SceneSerializer::rotationToEulerDegrees(e.getRotation()).x;
        });
    sync_rot_axis(
        4, [&](float v) { ui->set_inspector_rot_y(v); },
        [&](bool m) { ui->set_inspector_rot_y_mixed(m); },
        [](Entity& e) {
          return SceneSerializer::rotationToEulerDegrees(e.getRotation()).y;
        });
    sync_rot_axis(
        5, [&](float v) { ui->set_inspector_rot_z(v); },
        [&](bool m) { ui->set_inspector_rot_z_mixed(m); },
        [](Entity& e) {
          return SceneSerializer::rotationToEulerDegrees(e.getRotation()).z;
        });

    sync_trs_axis(
        6, [&](float v) { ui->set_inspector_scale_x(v); },
        [&](bool m) { ui->set_inspector_scale_x_mixed(m); },
        [](Entity& e) { return e.getScale().x; });
    sync_trs_axis(
        7, [&](float v) { ui->set_inspector_scale_y(v); },
        [&](bool m) { ui->set_inspector_scale_y_mixed(m); },
        [](Entity& e) { return e.getScale().y; });
    sync_trs_axis(
        8, [&](float v) { ui->set_inspector_scale_z(v); },
        [&](bool m) { ui->set_inspector_scale_z_mixed(m); },
        [](Entity& e) { return e.getScale().z; });

    if (!multi && !euler_mode) {
      const Quat q = normalizeQuaternion(primary->getRotation());
      set_float_unless_focused(9, [&](float v) { ui->set_inspector_quat_x(v); },
                               q.x);
      set_float_unless_focused(10, [&](float v) { ui->set_inspector_quat_y(v); },
                               q.y);
      set_float_unless_focused(11, [&](float v) { ui->set_inspector_quat_z(v); },
                               q.z);
      set_float_unless_focused(12, [&](float v) { ui->set_inspector_quat_w(v); },
                               q.w);
    }

    selection->clearDirty();
    m_applying_inspector_sync = false;
    syncInspectorBehavioursFromSelection();
    syncInspectorSkeletonModifiersFromSelection();
    syncInspectorCameraFromSelection();
    syncInspectorCameraFollowFromSelection();
    syncInspectorTetherFromSelection();
    syncInspectorLightFromSelection();
      syncInspectorFogFromSelection();
      syncInspectorEnvironmentFromSelection();
      syncInspectorColliderFromSelection();
      syncInspectorCharacterControllerFromSelection();
      syncInspectorGroupsFromSelection();
    syncInspectorAnimationPlayerFromSelection();
    syncInspectorUniqueAttachmentsFromSelection();
  } catch (const std::exception& e) {
    m_applying_inspector_sync = false;
    LOG_ERROR("[SlintSystem::syncInspectorFromSelection] {}", e.what());
  } catch (...) {
    m_applying_inspector_sync = false;
    LOG_ERROR("[SlintSystem::syncInspectorFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorTransform() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;
  if (!selection || !scene || !selection->hasSelection()) {
    return;
  }

  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.empty()) {
    return;
  }

  try {
    const auto& ui = *m_window_component;
    const bool multi = ids.size() > 1;
    const bool delta_mode =
        multi && m_inspector_multi_edit_mode == InspectorMultiEditMode::delta;
    const bool euler_mode =
        multi || m_inspector_rotation_mode == InspectorRotationEditMode::euler;

    m_inspector_scale_link = ui->get_inspector_scale_link_enabled();
    m_inspector_multi_edit_mode = ui->get_inspector_multi_edit_absolute()
                                      ? InspectorMultiEditMode::absolute
                                      : InspectorMultiEditMode::delta;
    if (!multi) {
      m_inspector_rotation_mode = ui->get_inspector_rotation_edit_mode_euler()
                                      ? InspectorRotationEditMode::euler
                                      : InspectorRotationEditMode::quaternion;
    }

    const Vec3 ui_pos(ui->get_inspector_pos_x(), ui->get_inspector_pos_y(),
                      ui->get_inspector_pos_z());
    const Vec3 ui_rot(ui->get_inspector_rot_x(), ui->get_inspector_rot_y(),
                      ui->get_inspector_rot_z());
    const Vec3 ui_scale(ui->get_inspector_scale_x(), ui->get_inspector_scale_y(),
                        ui->get_inspector_scale_z());
    const Quat ui_quat = normalizeQuaternion(
        Quat(ui->get_inspector_quat_w(), ui->get_inspector_quat_x(),
             ui->get_inspector_quat_y(), ui->get_inspector_quat_z()));

    auto dominant_axis = [](const Vec3& old_v, const Vec3& new_v) {
      int axis = 0;
      float best = std::fabs(new_v[0] - old_v[0]);
      for (int i = 1; i < 3; ++i) {
        const float d = std::fabs(new_v[i] - old_v[i]);
        if (d > best) {
          best = d;
          axis = i;
        }
      }
      return axis;
    };

    const bool single = ids.size() == 1;
    EntityId history_id = k_invalid_entity_id;
    Vec3 before_position{};
    Quat before_rotation{glm::identity<Quat>()};
    Vec3 before_scale{1.0f};
    const SelectionSnapshot selection_before = currentSelectionSnapshot();
    if (single) {
      history_id = ids[0];
      if (Entity* entity = scene->getEntity(history_id)) {
        before_position = entity->getPosition();
        before_rotation = entity->getRotation();
        before_scale = entity->getScale();
      } else {
        history_id = k_invalid_entity_id;
      }
    }

    for (EntityId id : ids) {
      Entity* entity = scene->getEntity(id);
      if (!entity) {
        continue;
      }

      const int edited = m_inspector_last_edited_field;

      // Position
      Vec3 pos = entity->getPosition();
      if (delta_mode) {
        applyDeltaComponent(ui_pos.x, pos.x);
        applyDeltaComponent(ui_pos.y, pos.y);
        applyDeltaComponent(ui_pos.z, pos.z);
      } else if (multi) {
        if (edited >= 0 && edited <= 2) {
          applyAbsoluteComponent(ui_pos[edited], pos[edited]);
        }
      } else {
        applyAbsoluteComponent(ui_pos.x, pos.x);
        applyAbsoluteComponent(ui_pos.y, pos.y);
        applyAbsoluteComponent(ui_pos.z, pos.z);
      }
      entity->setPosition(pos);

      // Scale
      const Vec3 old_scale = entity->getScale();
      Vec3 scale = old_scale;
      if (delta_mode) {
        if (m_inspector_scale_link) {
          const int axis = (edited >= 6 && edited <= 8)
                               ? (edited - 6)
                               : dominant_axis(Vec3(0.0f), ui_scale);
          scale =
              applyScaleLinkEdit(old_scale, axis, old_scale[axis] + ui_scale[axis]);
        } else {
          applyDeltaComponent(ui_scale.x, scale.x);
          applyDeltaComponent(ui_scale.y, scale.y);
          applyDeltaComponent(ui_scale.z, scale.z);
        }
      } else if (multi) {
        if (edited >= 6 && edited <= 8) {
          const int axis = edited - 6;
          if (m_inspector_scale_link) {
            scale = applyScaleLinkEdit(old_scale, axis, ui_scale[axis]);
          } else {
            applyAbsoluteComponent(ui_scale[axis], scale[axis]);
          }
        }
      } else if (m_inspector_scale_link) {
        const int axis = (edited >= 6 && edited <= 8)
                             ? (edited - 6)
                             : dominant_axis(old_scale, ui_scale);
        scale = applyScaleLinkEdit(old_scale, axis, ui_scale[axis]);
      } else {
        scale = ui_scale;
      }
      entity->setScale(scale);

      // Rotation: multi-select always Euler-delta; skip no-op to avoid euler roundtrip drift.
      if (multi) {
        const bool rot_edited = edited >= 3 && edited <= 5;
        const bool has_delta = std::fabs(ui_rot.x) + std::fabs(ui_rot.y) +
                                   std::fabs(ui_rot.z) >
                               1e-6f;
        if (rot_edited || has_delta) {
          entity->setRotation(
              applyEulerDeltaDegrees(entity->getRotation(), ui_rot));
        }
      } else if (euler_mode) {
        entity->setRotation(SceneSerializer::rotationFromEulerDegrees(ui_rot));
      } else {
        entity->setRotation(ui_quat);
      }
    }

    scene->markTransformsDirty();
    if (isValid(history_id)) {
      if (Entity* entity = scene->getEntity(history_id)) {
        const Vec3 after_position = entity->getPosition();
        const Quat after_rotation = entity->getRotation();
        const Vec3 after_scale = entity->getScale();
        if (before_position != after_position ||
            before_rotation != after_rotation ||
            before_scale != after_scale) {
          pushDocumentCommand(makeSetEntityTransformCommand(
              scene, history_id, before_position, before_rotation, before_scale,
              after_position, after_rotation, after_scale, selection_before,
              currentSelectionSnapshot()));
        }
      }
    } else if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    notifyViewportAfterInspectorTransformEdit(services->render_system.get(), this);

    if (multi) {
      syncInspectorFromSelection();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorTransform] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorTransform] unknown exception");
  }
}

namespace {

void fillFloatingAnimationSnapshot(MainEditorWindow& main,
                                   NativeFloatPanelSnapshot& snapshot) {
  snapshot.panel_kind = DockPanelKind::animation;
  snapshot.anim_preview_enabled = main.get_anim_preview_enabled();
  snapshot.anim_preview_playing = main.get_anim_preview_playing();
  snapshot.anim_preview_pause_enabled = main.get_anim_preview_pause_enabled();
  snapshot.anim_preview_stop_enabled = main.get_anim_preview_stop_enabled();
  snapshot.anim_preview_paused = main.get_anim_preview_paused();
  snapshot.anim_preview_looping = main.get_anim_preview_looping();
  snapshot.anim_preview_time_scale = main.get_anim_preview_time_scale();
  snapshot.anim_preview_time_scale_text =
      main.get_anim_preview_time_scale_text().data();
  snapshot.anim_preview_playhead = main.get_anim_preview_playhead();
  snapshot.anim_preview_clip_length = main.get_anim_preview_clip_length();
  snapshot.anim_preview_clip_name = main.get_anim_preview_clip_name().data();
  snapshot.anim_preview_clock_text = main.get_anim_preview_clock_text().data();
  snapshot.anim_preview_fire_target = main.get_anim_preview_fire_target().data();
  snapshot.anim_preview_in_cine = main.get_anim_preview_in_cine();
  snapshot.anim_preview_input_suppressed = main.get_anim_preview_input_suppressed();
  if (const auto clips = main.get_anim_preview_fire_clips()) {
    for (std::size_t i = 0; i < clips->row_count(); ++i) {
      snapshot.anim_preview_fire_clips.push_back(clips->row_data(i).value().data());
    }
  }
  snapshot.anim_preview_anatomy_filter =
      main.get_anim_preview_anatomy_filter().data();
  if (const auto anatomy = main.get_anim_preview_anatomy_rows()) {
    for (std::size_t i = 0; i < anatomy->row_count(); ++i) {
      const ClipAnatomyRow row = anatomy->row_data(i).value();
      NativeFloatClipAnatomyRow copy{};
      copy.is_group = row.is_group;
      copy.is_method_track = row.is_method_track;
      copy.bone = row.bone.data();
      copy.label = row.label.data();
      copy.channel = row.channel;
      copy.collapsed = row.collapsed;
      if (row.keys) {
        for (std::size_t k = 0; k < row.keys->row_count(); ++k) {
          const ClipAnatomyKey key = row.keys->row_data(k).value();
          NativeFloatClipAnatomyKey copy_key{};
          copy_key.time = key.time;
          copy_key.key_index = key.key_index;
          copy_key.selected = key.selected;
          copy_key.label = key.label.data();
          copy.keys.push_back(eastl::move(copy_key));
        }
      }
      snapshot.anim_preview_anatomy_rows.push_back(eastl::move(copy));
    }
  }
}

}  // namespace

void SlintSystem::syncAnimationWindowFromPreview() {
  if (!m_window_component) {
    return;
  }
  AnimationPreviewController* preview =
      g_runtime_global_context.m_animation_preview.get();
  if (preview == nullptr) {
    return;
  }
  auto& ui = *m_window_component->operator->();
  const bool bound = preview->windowBound();
  ui.set_anim_preview_enabled(bound);
  ui.set_anim_preview_playing(preview->isPlaying());
  ui.set_anim_preview_pause_enabled(preview->pauseEnabled());
  ui.set_anim_preview_stop_enabled(preview->stopEnabled());
  ui.set_anim_preview_paused(preview->isPaused());
  ui.set_anim_preview_looping(preview->isLooping());
  if (!m_anim_timescale_dragging) {
    ui.set_anim_preview_time_scale(preview->timeScale());
  }
  char scale_text[16];
  std::snprintf(scale_text, sizeof(scale_text), "%.2f",
                static_cast<double>(preview->timeScale()));
  ui.set_anim_preview_time_scale_text(slint::SharedString(scale_text));
  ui.set_anim_preview_playhead(preview->playbackPosition());
  ui.set_anim_preview_clip_length(preview->clipLength());
  ui.set_anim_preview_clip_name(slint::SharedString(preview->rulerClipName().c_str()));
  ui.set_anim_preview_clock_text(slint::SharedString(preview->clockReadout().c_str()));
  auto fire_model = std::make_shared<slint::VectorModel<slint::SharedString>>();
  for (const eastl::string& name : preview->fireClipNames()) {
    fire_model->push_back(slint::SharedString(name.c_str()));
  }
  ui.set_anim_preview_fire_clips(fire_model);
  ui.set_anim_preview_fire_target(slint::SharedString(preview->fireTarget().c_str()));
  ui.set_anim_preview_in_cine(preview->isInCine());
  ui.set_anim_preview_input_suppressed(preview->isInputSuppressed());
  ui.set_anim_preview_enter_cine_enabled(bound && !preview->isInCine());
  ui.set_anim_preview_end_cine_enabled(bound && preview->isInCine());
  ui.set_anim_preview_anatomy_filter(
      slint::SharedString(preview->anatomyFilter().c_str()));
  syncAnimationWindowClipAnatomy(false);
  pushFloatingAnimationWindowFromMain();
}

void SlintSystem::syncAnimationWindowClipAnatomy(const bool force) {
  syncAnimationWindowEditorPanel(force);
}

void SlintSystem::syncAnimationWindowPlaybackClock() {
  if (!m_window_component) {
    return;
  }
  AnimationPreviewController* preview =
      g_runtime_global_context.m_animation_preview.get();
  if (preview == nullptr) {
    return;
  }
  ScopedDispatchGuard guard(m_slint_dispatch_depth);
  auto& ui = *m_window_component->operator->();
  ui.set_anim_preview_playing(preview->isPlaying());
  ui.set_anim_preview_paused(preview->isPaused());
  ui.set_anim_preview_pause_enabled(preview->pauseEnabled());
  ui.set_anim_preview_stop_enabled(preview->stopEnabled());
  ui.set_anim_preview_playhead(preview->playbackPosition());
  ui.set_anim_preview_clip_length(preview->clipLength());
  ui.set_anim_preview_clip_name(
      slint::SharedString(preview->rulerClipName().c_str()));
  ui.set_anim_preview_clock_text(
      slint::SharedString(preview->clockReadout().c_str()));
  syncAnimationWindowClipAnatomy(false);
  pushFloatingAnimationWindowFromMain();
}

void SlintSystem::applyAnimationPreviewLiveTimeScale() {
  if (!m_window_component) {
    return;
  }
  AnimationPreviewController* preview =
      g_runtime_global_context.m_animation_preview.get();
  if (preview == nullptr || !preview->hasTarget()) {
    return;
  }
  preview->setTimeScale(
      m_window_component->operator->()->get_anim_preview_time_scale());
}

void SlintSystem::commitAnimationPreviewTimeScale() {
  applyAnimationPreviewParams();
}

void SlintSystem::applyAnimationPreviewSeek(const float seconds) {
  AnimationPreviewController* preview =
      g_runtime_global_context.m_animation_preview.get();
  if (preview == nullptr || !preview->windowBound()) {
    return;
  }
  preview->seekPlayback(seconds);
  if (const auto services = lockServices(); services && services->render_system) {
    services->render_system->requestViewportRedraw();
  }
}

void SlintSystem::applyAnimationPreviewClipChoice(const slint::SharedString& name) {
  if (AnimationPreviewController* preview =
          g_runtime_global_context.m_animation_preview.get()) {
    preview->setPreviewClip(eastl::string(name.data()));
  }
  syncAnimationWindowFromPreview();
  notifyViewportAfterAnimationPreviewFrame(
      g_runtime_global_context.m_render_system.get(), this);
}

void SlintSystem::pushFloatingAnimationWindowFromMain() {
  if (!m_window_component) {
    return;
  }
  MainEditorWindow& main = *m_window_component->operator->();
  for (const std::shared_ptr<DockNode>& node : m_dock_manager.floatingNodes()) {
    if (!node || !m_dock_manager.isNativeFloating(node->id())) {
      continue;
    }
    const std::shared_ptr<DockWidget> widget =
        node->floatingContent() ? node->floatingContent()->activeWidget() : nullptr;
    if (!widget || widget->panelKind() != DockPanelKind::animation) {
      continue;
    }
    NativeFloatPanelSnapshot snapshot;
    fillFloatingAnimationSnapshot(main, snapshot);
    fillFloatingAnimationEditorSnapshot(main, snapshot);
    m_floating_host.applyPanelSnapshot(node->id(), snapshot);
  }
}

void SlintSystem::applyAnimationPreviewParams() {
  AnimationPreviewController* preview =
      g_runtime_global_context.m_animation_preview.get();
  if (preview == nullptr || !preview->hasTarget()) {
    m_anim_timescale_dragging = false;
    return;
  }

  try {
    if (m_window_component) {
      preview->setTimeScale(
          m_window_component->operator->()->get_anim_preview_time_scale());
    }
    const float after = preview->timeScale();
    m_anim_timescale_dragging = false;
    if (std::fabs(after - m_anim_timescale_before) < 1.0e-4f) {
      return;
    }

    const auto services = lockServices();
    SceneInstance* scene =
        services && services->scene ? services->scene->getActiveInstance()
                                    : nullptr;
    EntityId entity_id = k_invalid_entity_id;
    if (services && services->selection &&
        services->selection->getSelectedIds().size() == 1) {
      entity_id = services->selection->getPrimarySelection();
    }
    if (scene != nullptr && isValid(entity_id)) {
      const SelectionSnapshot snap = currentSelectionSnapshot();
      pushDocumentCommand(makeSetAnimationPlayerTimeScaleCommand(
          scene, entity_id, m_anim_timescale_before, after, snap, snap));
    }
    m_anim_timescale_before = after;
    if (services && services->render_system) {
      services->render_system->requestViewportRedraw();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyAnimationPreviewParams] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyAnimationPreviewParams] unknown exception");
  }
}

void SlintSystem::fireAnimationSyncPreview() {
  AnimationPreviewController* preview =
      g_runtime_global_context.m_animation_preview.get();
  if (preview == nullptr || !preview->windowBound()) {
    return;
  }
  if (!preview->fire()) {
    return;
  }
  syncAnimationWindowFromPreview();
  notifyViewportAfterAnimationPreviewFrame(
      g_runtime_global_context.m_render_system.get(), this);
}

void SlintSystem::invalidateBehaviourCatalog() {
  g_last_catalog_refresh_root.clear();
  if (m_window_component) {
    syncInspectorBehavioursFromSelection();
  }
}

void SlintSystem::syncInspectorBehavioursFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    eastl::vector<BehaviourCatalogType> catalog;
    loadInspectorBehaviourCatalog(catalog);
    eastl::vector<eastl::string> type_choices;
    buildBehaviourTypeChoices(catalog, type_choices);

    eastl::vector<InspectorBehaviourRowData> rows;
    eastl::vector<eastl::string> clip_name_choices;
    if (selection != nullptr && scene != nullptr && selection->hasSelection()) {
      const eastl::vector<EntityId> ids = selection->getSelectedIds();
      if (ids.size() == 1) {
        Object* object = scene->findBoundObject(ids[0]);
        buildInspectorBehaviourRows(object, catalog, rows);
        buildBehaviourClipNameDropdownChoices(object, clip_name_choices);
      } else {
        clip_name_choices.push_back(eastl::string{});
      }
    } else {
      clip_name_choices.push_back(eastl::string{});
    }

    ui->set_inspector_behaviours(makeBehaviourRowModel(rows));
    ui->set_inspector_behaviour_type_choices(makeBehaviourTypeChoiceModel(type_choices));
    ui->set_inspector_behaviour_clip_name_choices(
        makeBehaviourTypeChoiceModel(clip_name_choices));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorBehavioursFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorBehavioursFromSelection] unknown exception");
  }
}

void SlintSystem::syncInspectorSkeletonModifiersFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    eastl::vector<eastl::string> type_choices;
    buildSkeletonModifierTypeChoices(type_choices);

    eastl::vector<InspectorSkeletonModifierRowData> rows;
    if (selection != nullptr && scene != nullptr && selection->hasSelection()) {
      const eastl::vector<EntityId> ids = selection->getSelectedIds();
      if (ids.size() == 1) {
        Object* object = scene->findBoundObject(ids[0]);
        buildInspectorSkeletonModifierRows(object, scene, rows);
      }
    }

    ui->set_inspector_skeleton_modifiers(makeSkeletonModifierRowModel(rows));
    ui->set_inspector_skeleton_modifier_type_choices(
        makeSkeletonModifierTypeChoiceModel(type_choices));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorSkeletonModifiersFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorSkeletonModifiersFromSelection] unknown exception");
  }
}

namespace {

void clearOtherMainCameras(SceneInstance& scene, EntityId keep_id) {
  scene.forEachCamera([&](EntityId entity_id, const CameraComponent& camera) {
    if (entity_id == keep_id || !camera.is_main) {
      return;
    }
    CameraComponent updated = camera;
    updated.is_main = false;
    scene.setCamera(entity_id, eastl::move(updated));
  });
}

}  // namespace

namespace {

int lightTypeToUi(LightType type) {
  return static_cast<int>(type);
}

LightType lightTypeFromUi(int value) {
  switch (value) {
    case 1:
      return LightType::point;
    case 2:
      return LightType::spot;
    case 3:
      return LightType::area;
    case 0:
    default:
      return LightType::directional;
  }
}

int lightContributionToUi(LightContribution contribution) {
  return static_cast<int>(contribution);
}

LightContribution lightContributionFromUi(int value) {
  switch (value) {
    case 1:
      return LightContribution::illuminateOnly;
    case 2:
      return LightContribution::shadowsOnly;
    case 0:
    default:
      return LightContribution::illuminateAndShadows;
  }
}

eastl::string formatLightLinkingText(const SceneInstance& scene,
                                     const LightComponent& light) {
  eastl::string out;
  for (const EntityId id : light.linking) {
    const Entity* entity = scene.getEntity(id);
    if (entity == nullptr) {
      continue;
    }
    if (!out.empty()) {
      out += ", ";
    }
    out += entity->getName();
  }
  return out;
}

void parseLightLinkingText(const SceneInstance& scene, const eastl::string& text,
                           eastl::vector<EntityId>& out_ids) {
  out_ids.clear();
  size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() &&
           (text[i] == ' ' || text[i] == '\t' || text[i] == ',')) {
      ++i;
    }
    const size_t start = i;
    while (i < text.size() && text[i] != ',') {
      ++i;
    }
    size_t end = i;
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
      --end;
    }
    if (end <= start) {
      continue;
    }
    const eastl::string name = text.substr(start, end - start);
    const EntityId id = scene.findEntityByName(name);
    if (!isValid(id) || scene.getMeshRenderer(id) == nullptr) {
      continue;
    }
    bool duplicate = false;
    for (const EntityId existing : out_ids) {
      if (existing == id) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      out_ids.push_back(id);
    }
  }
}

void sanitizeLightComponent(LightComponent& light) {
  light.intensity = std::max(light.intensity, 0.0f);
  light.range = std::max(light.range, 1e-3f);
  light.width = std::max(light.width, 1e-3f);
  light.height = std::max(light.height, 1e-3f);
  light.volumetric_fog_energy = std::max(light.volumetric_fog_energy, 0.0f);
  light.outer_cone_degrees = glm::clamp(light.outer_cone_degrees, 0.001f, 90.0f);
  light.inner_cone_degrees =
      glm::clamp(light.inner_cone_degrees, 0.0f, light.outer_cone_degrees - 0.001f);
}

bool camerasEqual(const CameraComponent& a, const CameraComponent& b) {
  return a.vertical_fov_degrees == b.vertical_fov_degrees &&
         a.near_clip == b.near_clip && a.far_clip == b.far_clip &&
         a.is_main == b.is_main && a.dof_enabled == b.dof_enabled &&
         a.dof_near_distance == b.dof_near_distance &&
         a.dof_transition == b.dof_transition && a.dof_amount == b.dof_amount;
}

bool lightsEqual(const LightComponent& a, const LightComponent& b) {
  if (a.type != b.type || a.color != b.color || a.intensity != b.intensity ||
      a.enabled != b.enabled || a.negative != b.negative ||
      a.contribution != b.contribution ||
      a.range != b.range || a.inner_cone_degrees != b.inner_cone_degrees ||
      a.outer_cone_degrees != b.outer_cone_degrees || a.width != b.width ||
      a.height != b.height || a.linking.size() != b.linking.size()) {
    return false;
  }
  for (size_t i = 0; i < a.linking.size(); ++i) {
    if (a.linking[i] != b.linking[i]) {
      return false;
    }
  }
  return true;
}

uint32_t inspectorMaskFromScalar(float v) {
  if (v < 0.0f) {
    return 0xFFFFFFFFu;
  }
  const long long rounded = std::llround(static_cast<double>(v));
  if (rounded < 0) {
    return 0xFFFFFFFFu;
  }
  if (rounded > static_cast<long long>(0xFFFFFFFFu)) {
    return 0xFFFFFFFFu;
  }
  return static_cast<uint32_t>(rounded);
}

float inspectorScalarFromMask(uint32_t v) {
  if (v == 0xFFFFFFFFu) {
    return -1.0f;
  }
  return static_cast<float>(v);
}

uint32_t inspectorLayerFromScalar(float v) {
  const long rounded = std::lround(static_cast<double>(v));
  if (rounded <= 0) {
    return 1u;
  }
  return static_cast<uint32_t>(rounded);
}

int clampColliderShape(int v) {
  if (v < 0) {
    return 0;
  }
  if (v > 3) {
    return 3;
  }
  return v;
}

int clampColliderBody(int v) {
  if (v < 0) {
    return 0;
  }
  if (v > 2) {
    return 2;
  }
  return v;
}

void applyColliderFields(ColliderComponent& after, int shape, int body, float layer,
                         float mask, float box_x, float box_y, float box_z,
                         float sphere_radius, float capsule_radius, float capsule_height) {
  after.shape = static_cast<ColliderShapeKind>(clampColliderShape(shape));
  after.body_kind = static_cast<ColliderBodyKind>(clampColliderBody(body));
  after.layer = inspectorLayerFromScalar(layer);
  after.mask = inspectorMaskFromScalar(mask);
  after.box_half_extents = Vec3(box_x, box_y, box_z);
  after.sphere_radius = sphere_radius;
  after.capsule_radius = capsule_radius;
  after.capsule_height = capsule_height;
  sanitizeColliderComponent(after);
}

void applyCctFields(CharacterControllerComponent& after, float radius, float height,
                    float slope_limit, float step_height, float snap, float skin,
                    float mask) {
  after.radius = radius;
  after.height = height;
  after.slope_limit_degrees = slope_limit;
  after.step_height = step_height;
  after.snap_length = snap;
  after.skin = skin;
  after.mask = inspectorMaskFromScalar(mask);
  sanitizeCharacterControllerComponent(after);
}

eastl::string formatEntityGroupsText(const eastl::vector<eastl::string>& groups) {
  eastl::string out;
  for (const eastl::string& name : groups) {
    if (name.empty()) {
      continue;
    }
    if (!out.empty()) {
      out += ", ";
    }
    out += name;
  }
  return out;
}

void parseEntityGroupsText(const eastl::string& text, eastl::vector<eastl::string>& out) {
  out.clear();
  size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == ',')) {
      ++i;
    }
    const size_t start = i;
    while (i < text.size() && text[i] != ',') {
      ++i;
    }
    size_t end = i;
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
      --end;
    }
    if (end <= start) {
      continue;
    }
    const eastl::string name = text.substr(start, end - start);
    bool duplicate = false;
    for (const eastl::string& existing : out) {
      if (existing == name) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      out.push_back(name);
    }
  }
}

}  // namespace

void SlintSystem::syncInspectorCameraFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_camera(false);
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_camera(false);
      return;
    }

    if (const CameraComponent* camera = scene->getCamera(ids[0])) {
      ui->set_inspector_has_camera(true);
      ui->set_inspector_camera_fov(camera->vertical_fov_degrees);
      ui->set_inspector_camera_near(camera->near_clip);
      ui->set_inspector_camera_far(camera->far_clip);
      ui->set_inspector_camera_is_main(camera->is_main);
      ui->set_inspector_camera_dof_enabled(camera->dof_enabled);
      ui->set_inspector_camera_dof_near(camera->dof_near_distance);
      ui->set_inspector_camera_dof_transition(camera->dof_transition);
      ui->set_inspector_camera_dof_amount(camera->dof_amount);
    } else {
      ui->set_inspector_has_camera(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorCameraFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorCameraFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorCamera(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const CameraComponent* existing_camera = scene->getCamera(entity_id);
  if (existing_camera == nullptr) {
    return;
  }

  try {
    const auto& ui = *m_window_component;
    const CameraComponent existing = *existing_camera;
    CameraComponent after = existing;
    after.vertical_fov_degrees = ui->get_inspector_camera_fov();
    after.near_clip = ui->get_inspector_camera_near();
    after.far_clip = ui->get_inspector_camera_far();
    after.is_main = ui->get_inspector_camera_is_main();
    after.dof_enabled = ui->get_inspector_camera_dof_enabled();
    after.dof_near_distance = std::max(ui->get_inspector_camera_dof_near(), 0.0f);
    after.dof_transition = std::max(ui->get_inspector_camera_dof_transition(), 0.01f);
    after.dof_amount = std::clamp(ui->get_inspector_camera_dof_amount(), 0.0f, 1.0f);
    if (camerasEqual(existing, after) && !m_inspector_camera_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_camera_edit_open) {
        m_inspector_camera_edit_before = existing;
        m_inspector_camera_edit_open = true;
      }
      if (!camerasEqual(existing, after)) {
        if (after.is_main) {
          clearOtherMainCameras(*scene, entity_id);
        }
        scene->setCamera(entity_id, after);
        notifyViewportAfterInspectorTransformEdit(services->render_system.get(), this);
      }
      return;
    }
    const CameraComponent command_before =
        m_inspector_camera_edit_open ? m_inspector_camera_edit_before : existing;
    m_inspector_camera_edit_open = false;
    if (camerasEqual(command_before, after)) {
      return;
    }
    if (after.is_main) {
      clearOtherMainCameras(*scene, entity_id);
    }
    scene->setCamera(entity_id, after);
    pushDocumentCommand(makeSetCameraComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    notifyViewportAfterInspectorTransformEdit(services->render_system.get(), this);
    syncInspectorCameraFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorCamera] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorCamera] unknown exception");
  }
}

void SlintSystem::syncInspectorLightFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_light(false);
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_light(false);
      return;
    }

    if (const LightComponent* light = scene->getLight(ids[0])) {
      ui->set_inspector_has_light(true);
      ui->set_inspector_light_type(lightTypeToUi(light->type));
      ui->set_inspector_light_color_r(light->color.r);
      ui->set_inspector_light_color_g(light->color.g);
      ui->set_inspector_light_color_b(light->color.b);
      ui->set_inspector_light_intensity(light->intensity);
      ui->set_inspector_light_enabled(light->enabled);
      ui->set_inspector_light_negative(light->negative);
      ui->set_inspector_light_contribution(lightContributionToUi(light->contribution));
      ui->set_inspector_light_range(light->range);
      ui->set_inspector_light_inner_cone(light->inner_cone_degrees);
      ui->set_inspector_light_outer_cone(light->outer_cone_degrees);
      ui->set_inspector_light_width(light->width);
      ui->set_inspector_light_height(light->height);
      ui->set_inspector_light_volumetric_fog_energy(light->volumetric_fog_energy);
      ui->set_inspector_light_linking_text(
          slint::SharedString(formatLightLinkingText(*scene, *light).c_str()));
    } else {
      ui->set_inspector_has_light(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorLightFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorLightFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorLight(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const LightComponent* existing_light = scene->getLight(entity_id);
  if (existing_light == nullptr) {
    return;
  }

  try {
    const auto& ui = *m_window_component;
    const LightComponent existing = *existing_light;
    LightComponent after = existing;
    after.type = lightTypeFromUi(ui->get_inspector_light_type());
    after.color = Vec3(ui->get_inspector_light_color_r(),
                       ui->get_inspector_light_color_g(),
                       ui->get_inspector_light_color_b());
    after.intensity = ui->get_inspector_light_intensity();
    after.enabled = ui->get_inspector_light_enabled();
    after.negative = ui->get_inspector_light_negative();
    after.contribution =
        lightContributionFromUi(ui->get_inspector_light_contribution());
    after.range = ui->get_inspector_light_range();
    after.inner_cone_degrees = ui->get_inspector_light_inner_cone();
    after.outer_cone_degrees = ui->get_inspector_light_outer_cone();
    after.width = ui->get_inspector_light_width();
    after.height = ui->get_inspector_light_height();
    after.volumetric_fog_energy = ui->get_inspector_light_volumetric_fog_energy();
    parseLightLinkingText(*scene, eastl::string(ui->get_inspector_light_linking_text().data()),
                          after.linking);
    sanitizeLightComponent(after);
    if (lightsEqual(existing, after) && !m_inspector_light_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_light_edit_open) {
        m_inspector_light_edit_before = existing;
        m_inspector_light_edit_open = true;
      }
      if (!lightsEqual(existing, after)) {
        scene->setLight(entity_id, after);
        notifyViewportAfterInspectorLightEdit(services->render_system.get(), this);
      }
      return;
    }
    const LightComponent command_before =
        m_inspector_light_edit_open ? m_inspector_light_edit_before : existing;
    m_inspector_light_edit_open = false;
    if (lightsEqual(command_before, after)) {
      return;
    }
    scene->setLight(entity_id, after);
    pushDocumentCommand(makeSetLightComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    notifyViewportAfterInspectorLightEdit(services->render_system.get(), this);
    syncInspectorLightFromSelection();
      syncInspectorFogFromSelection();
      syncInspectorColliderFromSelection();
      syncInspectorCharacterControllerFromSelection();
      syncInspectorGroupsFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorLight] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorLight] unknown exception");
  }
}

void SlintSystem::syncInspectorFogFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_fog(false);
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_fog(false);
      return;
    }

    if (const FogComponent* fog = scene->getFog(ids[0])) {
      ui->set_inspector_has_fog(true);
      ui->set_inspector_fog_enabled(fog->enabled);
      ui->set_inspector_fog_volumetric_enabled(fog->volumetric_enabled);
      ui->set_inspector_fog_density(fog->density);
      ui->set_inspector_fog_height_falloff(fog->height_falloff);
      ui->set_inspector_fog_view_distance(fog->view_distance);
      ui->set_inspector_fog_albedo_r(fog->albedo.r);
      ui->set_inspector_fog_albedo_g(fog->albedo.g);
      ui->set_inspector_fog_albedo_b(fog->albedo.b);
      ui->set_inspector_fog_g(fog->scattering_g);
      ui->set_inspector_fog_emission_r(fog->emission.r);
      ui->set_inspector_fog_emission_g(fog->emission.g);
      ui->set_inspector_fog_emission_b(fog->emission.b);
      ui->set_inspector_fog_emission_energy(fog->emission_energy);
      ui->set_inspector_fog_ambient_inject(fog->ambient_inject);
    } else {
      ui->set_inspector_has_fog(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorFogFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorFogFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorFog(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const FogComponent* existing_fog = scene->getFog(entity_id);
  if (existing_fog == nullptr) {
    return;
  }

  try {
    const auto& ui = *m_window_component;
    const FogComponent existing = *existing_fog;
    FogComponent after = existing;
    after.enabled = ui->get_inspector_fog_enabled();
    after.volumetric_enabled = ui->get_inspector_fog_volumetric_enabled();
    after.density = ui->get_inspector_fog_density();
    after.height_falloff = ui->get_inspector_fog_height_falloff();
    after.view_distance = ui->get_inspector_fog_view_distance();
    after.albedo = Vec3(ui->get_inspector_fog_albedo_r(), ui->get_inspector_fog_albedo_g(),
                        ui->get_inspector_fog_albedo_b());
    after.scattering_g = ui->get_inspector_fog_g();
    after.emission = Vec3(ui->get_inspector_fog_emission_r(),
                          ui->get_inspector_fog_emission_g(),
                          ui->get_inspector_fog_emission_b());
    after.emission_energy = ui->get_inspector_fog_emission_energy();
    after.ambient_inject = ui->get_inspector_fog_ambient_inject();
    sanitizeFogComponent(after);
    if (fogComponentsEqual(existing, after) && !m_inspector_fog_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_fog_edit_open) {
        m_inspector_fog_edit_before = existing;
        m_inspector_fog_edit_open = true;
      }
      if (!fogComponentsEqual(existing, after)) {
        scene->setFog(entity_id, after);
      }
      return;
    }
    const FogComponent command_before =
        m_inspector_fog_edit_open ? m_inspector_fog_edit_before : existing;
    m_inspector_fog_edit_open = false;
    if (fogComponentsEqual(command_before, after)) {
      return;
    }
    scene->setFog(entity_id, after);
    pushDocumentCommand(makeSetFogComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
      syncInspectorFogFromSelection();
      syncInspectorColliderFromSelection();
      syncInspectorCharacterControllerFromSelection();
      syncInspectorGroupsFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorFog] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorFog] unknown exception");
  }
}

void SlintSystem::syncInspectorEnvironmentFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }
  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_environment(false);
      return;
    }
    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_environment(false);
      return;
    }
    if (const EnvironmentComponent* env = scene->getEnvironment(ids[0])) {
      ui->set_inspector_has_environment(true);
      ui->set_inspector_env_enabled(env->enabled);
      ui->set_inspector_env_sky_enabled(env->sky_enabled);
      ui->set_inspector_env_ssao_enabled(env->ssao_enabled);
      ui->set_inspector_env_sdfgi_enabled(env->sdfgi_enabled);
      ui->set_inspector_env_glow_enabled(env->glow_enabled);
      ui->set_inspector_env_lut_enabled(env->lut_enabled);
      ui->set_inspector_env_tonemap_mode(env->tonemap_mode);
      ui->set_inspector_env_sky_top_r(env->sky_top.r);
      ui->set_inspector_env_sky_top_g(env->sky_top.g);
      ui->set_inspector_env_sky_top_b(env->sky_top.b);
      ui->set_inspector_env_sky_horizon_r(env->sky_horizon.r);
      ui->set_inspector_env_sky_horizon_g(env->sky_horizon.g);
      ui->set_inspector_env_sky_horizon_b(env->sky_horizon.b);
      ui->set_inspector_env_sky_curve(env->sky_curve);
      ui->set_inspector_env_sky_energy(env->sky_energy);
      ui->set_inspector_env_bg_color_r(env->background_color.r);
      ui->set_inspector_env_bg_color_g(env->background_color.g);
      ui->set_inspector_env_bg_color_b(env->background_color.b);
      ui->set_inspector_env_bg_energy(env->background_energy);
      ui->set_inspector_env_ssao_radius(env->ssao_radius);
      ui->set_inspector_env_ssao_intensity(env->ssao_intensity);
      ui->set_inspector_env_ssao_power(env->ssao_power);
      ui->set_inspector_env_ssao_strength(env->ssao_strength);
      ui->set_inspector_env_glow_strength(env->glow_strength);
      ui->set_inspector_env_glow_bloom(env->glow_bloom);
      ui->set_inspector_env_glow_level3(env->glow_level3);
      ui->set_inspector_env_color_lut_path(
          slint::SharedString(env->color_lut_path.c_str()));
    } else {
      ui->set_inspector_has_environment(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorEnvironmentFromSelection] {}", e.what());
  }
}

void SlintSystem::applyInspectorEnvironment(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const EnvironmentComponent* existing_env = scene->getEnvironment(entity_id);
  if (existing_env == nullptr) {
    return;
  }
  try {
    const auto& ui = *m_window_component;
    const EnvironmentComponent existing = *existing_env;
    EnvironmentComponent after = existing;
    after.enabled = ui->get_inspector_env_enabled();
    after.sky_enabled = ui->get_inspector_env_sky_enabled();
    after.ssao_enabled = ui->get_inspector_env_ssao_enabled();
    after.sdfgi_enabled = ui->get_inspector_env_sdfgi_enabled();
    after.glow_enabled = ui->get_inspector_env_glow_enabled();
    after.lut_enabled = ui->get_inspector_env_lut_enabled();
    after.tonemap_mode = ui->get_inspector_env_tonemap_mode();
    after.sky_top = Vec3(ui->get_inspector_env_sky_top_r(),
                         ui->get_inspector_env_sky_top_g(),
                         ui->get_inspector_env_sky_top_b());
    after.sky_horizon = Vec3(ui->get_inspector_env_sky_horizon_r(),
                             ui->get_inspector_env_sky_horizon_g(),
                             ui->get_inspector_env_sky_horizon_b());
    after.sky_curve = ui->get_inspector_env_sky_curve();
    after.sky_energy = ui->get_inspector_env_sky_energy();
    after.background_color = Vec3(ui->get_inspector_env_bg_color_r(),
                                  ui->get_inspector_env_bg_color_g(),
                                  ui->get_inspector_env_bg_color_b());
    after.background_energy = ui->get_inspector_env_bg_energy();
    after.ssao_radius = ui->get_inspector_env_ssao_radius();
    after.ssao_intensity = ui->get_inspector_env_ssao_intensity();
    after.ssao_power = ui->get_inspector_env_ssao_power();
    after.ssao_strength = ui->get_inspector_env_ssao_strength();
    after.glow_strength = ui->get_inspector_env_glow_strength();
    after.glow_bloom = ui->get_inspector_env_glow_bloom();
    after.glow_level3 = ui->get_inspector_env_glow_level3();
    after.color_lut_path = eastl::string(ui->get_inspector_env_color_lut_path().data());
    sanitizeEnvironmentComponent(after);
    if (environmentComponentsEqual(existing, after) && !m_inspector_environment_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_environment_edit_open) {
        m_inspector_environment_edit_before = existing;
        m_inspector_environment_edit_open = true;
      }
      if (!environmentComponentsEqual(existing, after)) {
        scene->setEnvironment(entity_id, after);
        notifyViewportAfterInspectorLightEdit(services->render_system.get(), this);
      }
      return;
    }
    const EnvironmentComponent command_before =
        m_inspector_environment_edit_open ? m_inspector_environment_edit_before : existing;
    m_inspector_environment_edit_open = false;
    if (environmentComponentsEqual(command_before, after)) {
      return;
    }
    scene->setEnvironment(entity_id, after);
    pushDocumentCommand(makeSetEnvironmentComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    notifyViewportAfterInspectorLightEdit(services->render_system.get(), this);
    syncInspectorEnvironmentFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorEnvironment] {}", e.what());
  }
}

void SlintSystem::syncInspectorCameraFollowFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }
  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_camera_follow(false);
      return;
    }
    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_camera_follow(false);
      return;
    }
    if (const CameraFollowComponent* follow = scene->getCameraFollow(ids[0])) {
      ui->set_inspector_has_camera_follow(true);
      ui->set_inspector_follow_enabled(follow->enabled);
      ui->set_inspector_follow_mode(slint::SharedString(follow->mode.c_str()));
      ui->set_inspector_follow_hybrid_blend(follow->hybrid_blend);
      ui->set_inspector_follow_smoothing(follow->smoothing);
      ui->set_inspector_follow_near_arm(follow->near_arm_length);
      ui->set_inspector_follow_far_arm(follow->far_arm_length);
      ui->set_inspector_follow_near_pitch(follow->near_pitch_degrees);
      ui->set_inspector_follow_far_pitch(follow->far_pitch_degrees);
      ui->set_inspector_follow_near_fov(follow->near_fov);
      ui->set_inspector_follow_far_fov(follow->far_fov);
      ui->set_inspector_follow_look_height(follow->look_height);
      ui->set_inspector_follow_zoom_threshold(follow->zoom_out_threshold);
      ui->set_inspector_follow_max_tether(follow->max_tether_length);
      ui->set_inspector_follow_close_share(follow->close_share);
      ui->set_inspector_follow_far_share(follow->far_share);
      ui->set_inspector_follow_pan_limit(follow->pan_limit);
      ui->set_inspector_follow_dof_enabled(follow->dof_enabled);
      ui->set_inspector_follow_dof_transition(follow->dof_transition);
      ui->set_inspector_follow_dof_amount(follow->dof_amount);
      ui->set_inspector_follow_primary_group(
          slint::SharedString(follow->primary_group.c_str()));
      ui->set_inspector_follow_secondary_group(
          slint::SharedString(follow->secondary_group.c_str()));
    } else {
      ui->set_inspector_has_camera_follow(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorCameraFollowFromSelection] {}", e.what());
  }
}

void SlintSystem::applyInspectorCameraFollow(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const CameraFollowComponent* existing_follow = scene->getCameraFollow(entity_id);
  if (existing_follow == nullptr) {
    return;
  }
  try {
    const auto& ui = *m_window_component;
    const CameraFollowComponent existing = *existing_follow;
    CameraFollowComponent after = existing;
    after.enabled = ui->get_inspector_follow_enabled();
    after.mode = eastl::string(ui->get_inspector_follow_mode().data());
    after.hybrid_blend = ui->get_inspector_follow_hybrid_blend();
    after.smoothing = ui->get_inspector_follow_smoothing();
    after.near_arm_length = ui->get_inspector_follow_near_arm();
    after.far_arm_length = ui->get_inspector_follow_far_arm();
    after.near_pitch_degrees = ui->get_inspector_follow_near_pitch();
    after.far_pitch_degrees = ui->get_inspector_follow_far_pitch();
    after.near_fov = ui->get_inspector_follow_near_fov();
    after.far_fov = ui->get_inspector_follow_far_fov();
    after.look_height = ui->get_inspector_follow_look_height();
    after.zoom_out_threshold = ui->get_inspector_follow_zoom_threshold();
    after.max_tether_length = ui->get_inspector_follow_max_tether();
    after.close_share = ui->get_inspector_follow_close_share();
    after.far_share = ui->get_inspector_follow_far_share();
    after.pan_limit = ui->get_inspector_follow_pan_limit();
    after.dof_enabled = ui->get_inspector_follow_dof_enabled();
    after.dof_transition = ui->get_inspector_follow_dof_transition();
    after.dof_amount = ui->get_inspector_follow_dof_amount();
    after.primary_group = eastl::string(ui->get_inspector_follow_primary_group().data());
    after.secondary_group =
        eastl::string(ui->get_inspector_follow_secondary_group().data());
    sanitizeCameraFollowComponent(after);
    if (cameraFollowComponentsEqual(existing, after) &&
        !m_inspector_camera_follow_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_camera_follow_edit_open) {
        m_inspector_camera_follow_edit_before = existing;
        m_inspector_camera_follow_edit_open = true;
      }
      if (!cameraFollowComponentsEqual(existing, after)) {
        scene->setCameraFollow(entity_id, after);
        notifyViewportAfterInspectorTransformEdit(services->render_system.get(),
                                                  this);
      }
      return;
    }
    const CameraFollowComponent command_before =
        m_inspector_camera_follow_edit_open ? m_inspector_camera_follow_edit_before
                                            : existing;
    m_inspector_camera_follow_edit_open = false;
    if (cameraFollowComponentsEqual(command_before, after)) {
      return;
    }
    scene->setCameraFollow(entity_id, after);
    pushDocumentCommand(makeSetCameraFollowComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    notifyViewportAfterInspectorTransformEdit(services->render_system.get(),
                                              this);
    syncInspectorCameraFollowFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorCameraFollow] {}", e.what());
  }
}

void SlintSystem::syncInspectorTetherFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }
  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_tether(false);
      return;
    }
    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_tether(false);
      return;
    }
    if (const TetherComponent* tether = scene->getTether(ids[0])) {
      ui->set_inspector_has_tether(true);
      ui->set_inspector_tether_enabled(tether->enabled);
      ui->set_inspector_tether_primary_group(
          slint::SharedString(tether->primary_group.c_str()));
      ui->set_inspector_tether_handler_group(
          slint::SharedString(tether->handler_group.c_str()));
      ui->set_inspector_tether_pivot_group(
          slint::SharedString(tether->pivot_group.c_str()));
      ui->set_inspector_tether_secured_anchor(
          slint::SharedString(tether->secured_anchor_entity.c_str()));
      ui->set_inspector_tether_max_length(tether->max_length);
      ui->set_inspector_tether_locking_threshold(tether->locking_threshold);
      ui->set_inspector_tether_ribbon_width(tether->ribbon_width);
      ui->set_inspector_tether_color_r(tether->color.r);
      ui->set_inspector_tether_color_g(tether->color.g);
      ui->set_inspector_tether_color_b(tether->color.b);
      ui->set_inspector_tether_fixed_height(tether->fixed_height);
      ui->set_inspector_tether_start_secured(tether->start_secured);
    } else {
      ui->set_inspector_has_tether(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorTetherFromSelection] {}", e.what());
  }
}

void SlintSystem::applyInspectorTether(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const TetherComponent* existing_tether = scene->getTether(entity_id);
  if (existing_tether == nullptr) {
    return;
  }
  try {
    const auto& ui = *m_window_component;
    const TetherComponent existing = *existing_tether;
    TetherComponent after = existing;
    after.enabled = ui->get_inspector_tether_enabled();
    after.primary_group = eastl::string(ui->get_inspector_tether_primary_group().data());
    after.handler_group = eastl::string(ui->get_inspector_tether_handler_group().data());
    after.pivot_group = eastl::string(ui->get_inspector_tether_pivot_group().data());
    after.secured_anchor_entity =
        eastl::string(ui->get_inspector_tether_secured_anchor().data());
    after.max_length = ui->get_inspector_tether_max_length();
    after.locking_threshold = ui->get_inspector_tether_locking_threshold();
    after.ribbon_width = ui->get_inspector_tether_ribbon_width();
    after.color = Vec3(ui->get_inspector_tether_color_r(),
                       ui->get_inspector_tether_color_g(),
                       ui->get_inspector_tether_color_b());
    after.fixed_height = ui->get_inspector_tether_fixed_height();
    after.start_secured = ui->get_inspector_tether_start_secured();
    sanitizeTetherComponent(after);
    if (tetherComponentsEqual(existing, after) && !m_inspector_tether_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_tether_edit_open) {
        m_inspector_tether_edit_before = existing;
        m_inspector_tether_edit_open = true;
      }
      if (!tetherComponentsEqual(existing, after)) {
        scene->setTether(entity_id, after);
      }
      return;
    }
    const TetherComponent command_before =
        m_inspector_tether_edit_open ? m_inspector_tether_edit_before : existing;
    m_inspector_tether_edit_open = false;
    if (tetherComponentsEqual(command_before, after)) {
      return;
    }
    scene->setTether(entity_id, after);
    pushDocumentCommand(makeSetTetherComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    syncInspectorTetherFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorTether] {}", e.what());
  }
}

void SlintSystem::syncInspectorColliderFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_collider(false);
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_collider(false);
      return;
    }

    if (const ColliderComponent* collider = scene->getCollider(ids[0])) {
      ui->set_inspector_has_collider(true);
      ui->set_inspector_collider_shape(static_cast<int>(collider->shape));
      ui->set_inspector_collider_body(static_cast<int>(collider->body_kind));
      ui->set_inspector_collider_layer(static_cast<float>(collider->layer));
      ui->set_inspector_collider_mask(inspectorScalarFromMask(collider->mask));
      ui->set_inspector_collider_box_x(collider->box_half_extents.x);
      ui->set_inspector_collider_box_y(collider->box_half_extents.y);
      ui->set_inspector_collider_box_z(collider->box_half_extents.z);
      ui->set_inspector_collider_sphere_radius(collider->sphere_radius);
      ui->set_inspector_collider_capsule_radius(collider->capsule_radius);
      ui->set_inspector_collider_capsule_height(collider->capsule_height);
    } else {
      ui->set_inspector_has_collider(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorColliderFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorColliderFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorCollider(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const ColliderComponent* existing_collider = scene->getCollider(entity_id);
  if (existing_collider == nullptr) {
    return;
  }

  try {
    const auto& ui = *m_window_component;
    const ColliderComponent existing = *existing_collider;
    ColliderComponent after = existing;
    applyColliderFields(after, ui->get_inspector_collider_shape(),
                        ui->get_inspector_collider_body(),
                        ui->get_inspector_collider_layer(),
                        ui->get_inspector_collider_mask(),
                        ui->get_inspector_collider_box_x(),
                        ui->get_inspector_collider_box_y(),
                        ui->get_inspector_collider_box_z(),
                        ui->get_inspector_collider_sphere_radius(),
                        ui->get_inspector_collider_capsule_radius(),
                        ui->get_inspector_collider_capsule_height());
    if (colliderComponentsEqual(existing, after) && !m_inspector_collider_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_collider_edit_open) {
        m_inspector_collider_edit_before = existing;
        m_inspector_collider_edit_open = true;
      }
      if (!colliderComponentsEqual(existing, after)) {
        scene->setCollider(entity_id, after);
      }
      return;
    }
    const ColliderComponent command_before =
        m_inspector_collider_edit_open ? m_inspector_collider_edit_before : existing;
    m_inspector_collider_edit_open = false;
    if (colliderComponentsEqual(command_before, after)) {
      return;
    }
    scene->setCollider(entity_id, after);
    pushDocumentCommand(makeSetColliderComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    syncInspectorColliderFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorCollider] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorCollider] unknown exception");
  }
}

void SlintSystem::syncInspectorCharacterControllerFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_character_controller(false);
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_character_controller(false);
      return;
    }

    if (const CharacterControllerComponent* cct = scene->getCharacterController(ids[0])) {
      ui->set_inspector_has_character_controller(true);
      ui->set_inspector_cct_radius(cct->radius);
      ui->set_inspector_cct_height(cct->height);
      ui->set_inspector_cct_slope_limit(cct->slope_limit_degrees);
      ui->set_inspector_cct_step_height(cct->step_height);
      ui->set_inspector_cct_snap(cct->snap_length);
      ui->set_inspector_cct_skin(cct->skin);
      ui->set_inspector_cct_mask(inspectorScalarFromMask(cct->mask));
    } else {
      ui->set_inspector_has_character_controller(false);
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorCharacterControllerFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorCharacterControllerFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorCharacterController(bool commit) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  const CharacterControllerComponent* existing_cct = scene->getCharacterController(entity_id);
  if (existing_cct == nullptr) {
    return;
  }

  try {
    const auto& ui = *m_window_component;
    const CharacterControllerComponent existing = *existing_cct;
    CharacterControllerComponent after = existing;
    applyCctFields(after, ui->get_inspector_cct_radius(), ui->get_inspector_cct_height(),
                   ui->get_inspector_cct_slope_limit(), ui->get_inspector_cct_step_height(),
                   ui->get_inspector_cct_snap(), ui->get_inspector_cct_skin(),
                   ui->get_inspector_cct_mask());
    if (characterControllerAuthoredEqual(existing, after) && !m_inspector_cct_edit_open) {
      return;
    }
    if (!commit) {
      if (!m_inspector_cct_edit_open) {
        m_inspector_cct_edit_before = existing;
        m_inspector_cct_edit_open = true;
      }
      if (!characterControllerAuthoredEqual(existing, after)) {
        scene->setCharacterController(entity_id, after);
      }
      return;
    }
    const CharacterControllerComponent command_before =
        m_inspector_cct_edit_open ? m_inspector_cct_edit_before : existing;
    m_inspector_cct_edit_open = false;
    if (characterControllerAuthoredEqual(command_before, after)) {
      return;
    }
    scene->setCharacterController(entity_id, after);
    pushDocumentCommand(makeSetCharacterControllerComponentCommand(
        scene, entity_id, command_before, after, SelectionSnapshot{entity_id},
        SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    syncInspectorCharacterControllerFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorCharacterController] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorCharacterController] unknown exception");
  }
}

void SlintSystem::syncInspectorGroupsFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_groups_text(slint::SharedString(""));
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_groups_text(slint::SharedString(""));
      return;
    }

    ui->set_inspector_groups_text(
        slint::SharedString(formatEntityGroupsText(scene->getGroups(ids[0])).c_str()));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorGroupsFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorGroupsFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorGroups() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    const auto& ui = *m_window_component;
    eastl::vector<eastl::string> before = scene->getGroups(entity_id);
    eastl::vector<eastl::string> after;
    parseEntityGroupsText(eastl::string(ui->get_inspector_groups_text().data()), after);
    if (before == after) {
      return;
    }
    scene->setGroups(entity_id, after);
    pushDocumentCommand(makeSetEntityGroupsCommand(
        scene, entity_id, eastl::move(before), eastl::move(after),
        SelectionSnapshot{entity_id}, SelectionSnapshot{entity_id}));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    syncInspectorGroupsFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorGroups] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorGroups] unknown exception");
  }
}

void notifyAnimationPreviewAfterSkeletonModifierEdit(RenderSystem* render_system);

void SlintSystem::applyInspectorAddUniqueAttachment(const eastl::string& kind_name) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  InspectorUniqueKind kind{};
  if (!parseInspectorUniqueKind(kind_name, kind)) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  AssetManager* assets = g_runtime_global_context.m_asset_manager.get();

  try {
    const InspectorUniqueAddResult result =
        applyInspectorUniqueAdd(assets, *scene, entity_id, kind);
    if (result.already_present) {
      return;
    }
    const bool created_anything =
        result.created_object || result.created_skeleton || result.created_player ||
        result.created_tree || result.created_camera ||
        result.created_camera_follow || result.created_tether ||
        result.created_light ||
        result.created_fog || result.created_environment ||
        result.created_collider || result.created_character_controller;
    if (!created_anything) {
      return;
    }
    pushDocumentCommand(makeAddUniqueAttachmentCommand(
        scene, assets, entity_id, kind, result, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorBehavioursFromSelection();
    syncInspectorSkeletonModifiersFromSelection();
    syncInspectorCameraFromSelection();
    syncInspectorCameraFollowFromSelection();
    syncInspectorTetherFromSelection();
    syncInspectorLightFromSelection();
      syncInspectorFogFromSelection();
      syncInspectorEnvironmentFromSelection();
      syncInspectorColliderFromSelection();
      syncInspectorCharacterControllerFromSelection();
      syncInspectorGroupsFromSelection();
    syncInspectorAnimationPlayerFromSelection();
    syncInspectorUniqueAttachmentsFromSelection();
    notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorAddUniqueAttachment] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorAddUniqueAttachment] unknown exception");
  }
}

void SlintSystem::applyHierarchyCreateRequested(int parent_entity_id,
                                                const eastl::string& kind_name) {
  HierarchyCreateKind kind{};
  if (!parseHierarchyCreateKind(kind_name, kind)) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->scene) {
    return;
  }
  SceneInstance* scene = services->scene->getActiveInstance();
  if (scene == nullptr) {
    return;
  }

  const EntityId parent_id = static_cast<EntityId>(parent_entity_id);
  const SelectionSnapshot selection_before = currentSelectionSnapshot();
  const HierarchyCreateResult result =
      applyHierarchyCreate(scene, parent_id, kind);
  if (!result.created) {
    return;
  }

  if (services->selection) {
    services->selection->setSelection(result.entity_id);
  }

  eastl::string name;
  if (const Entity* entity = scene->getEntity(result.entity_id)) {
    name = entity->getName();
  }
  pushDocumentCommand(makeSpawnEntityCommand(
      scene, result.entity_id, selection_before,
      SelectionSnapshot{result.entity_id}, hierarchyCreateCommandLabel(name)));

  if (services->hierarchy) {
    if (isValid(parent_id)) {
      services->hierarchy->ensureExpanded(parent_id);
    }
    services->hierarchy->rebuildVisibleTree(scene);
    services->hierarchy->markDirty();
  }

  syncHierarchy();
  syncInspectorFromSelection();
  if (services->render_system) {
    services->render_system->requestViewportRedraw();
  }
}

void SlintSystem::applyHierarchyDeleteRequested(int entity_id) {
  const auto services = lockServices();
  if (!services || !services->editor_scene_edit || !services->selection) {
    return;
  }

  const EntityId id = static_cast<EntityId>(entity_id);
  if (!isValid(id)) {
    return;
  }
  services->selection->setSelection(id);
  if (!services->editor_scene_edit->softDeleteSelection()) {
    return;
  }

  syncHierarchy();
  syncInspectorFromSelection();
  pruneGonePreviewCards();
  if (services->render_system) {
    services->render_system->requestViewportRedraw();
  }
}

void SlintSystem::patchHierarchySelectionHighlight(EntityId selected) {
  if (!m_window_component) {
    return;
  }
  auto& ui = *m_window_component->operator->();
  const auto rows = ui.get_hierarchy_tree_rows();
  if (rows) {
    const int selected_i = isValid(selected) ? static_cast<int>(selected) : 0;
    for (std::size_t i = 0; i < rows->row_count(); ++i) {
      std::optional<HierarchyTreeRow> row = rows->row_data(i);
      if (!row.has_value()) {
        continue;
      }
      const bool want = selected_i != 0 && row->entity_id == selected_i;
      if (row->selected == want) {
        continue;
      }
      row->selected = want;
      rows->set_row_data(i, *row);
    }
  }
  ui.set_hierarchy_selected_entity_id(
      isValid(selected) ? static_cast<int>(selected) : 0);
  pruneUnpinnedPreviewCards(selected);
}

void SlintSystem::applyHierarchyContextSelect(int entity_id) {
  const auto services = lockServices();
  if (!services || !services->selection) {
    return;
  }
  const EntityId id = static_cast<EntityId>(entity_id);
  if (!isValid(id)) {
    return;
  }

  g_runtime_global_context.setContentBrowserHasInputFocus(false);
  m_hierarchy_handled_by_slint = true;
  clearAssetInspectorSelection();
  services->selection->setSelection(id);

  if (AnimationPreviewController* preview =
          g_runtime_global_context.m_animation_preview.get()) {
    SceneInstance* scene =
        services->scene ? services->scene->getActiveInstance() : nullptr;
    preview->bindSelection(scene, services->selection->getPrimarySelection(),
                           services->selection->getSelectedIds().size());
  }

  patchHierarchySelectionHighlight(id);
  syncInspectorFromSelection();
}

void SlintSystem::tryHierarchyRowContextSelect(float logical_x, float logical_y) {
  const auto services = lockServices();
  if (!m_window_component || !services || !services->hierarchy) {
    return;
  }

  MainEditorWindow& ui = *m_window_component->operator->();
  const float hierarchy_x = ui.get_hierarchy_origin_x();
  const float hierarchy_y = ui.get_hierarchy_origin_y();
  const float hierarchy_w = ui.get_hierarchy_width();
  const float hierarchy_h = ui.get_hierarchy_height();
  if (hierarchy_w <= 0.0f || hierarchy_h <= 0.0f) {
    return;
  }
  if (logical_x < hierarchy_x || logical_x >= hierarchy_x + hierarchy_w ||
      logical_y < hierarchy_y || logical_y >= hierarchy_y + hierarchy_h) {
    return;
  }

  const int32_t tree_origin_y = resolveHierarchyTreeOriginY(ui);
  constexpr float k_row_pitch = 22.0f;
  const int32_t row_index = services->hierarchy->hitTestRow(
      logical_x, logical_y, tree_origin_y, k_row_pitch);
  if (row_index < 0) {
    return;
  }
  const auto& rows = services->hierarchy->treeRows();
  if (static_cast<size_t>(row_index) >= rows.size()) {
    return;
  }
  applyHierarchyContextSelect(
      static_cast<int>(rows[static_cast<size_t>(row_index)].entity_id));
}

void SlintSystem::applyInspectorRemoveUniqueAttachment(const eastl::string& kind_name) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  InspectorUniqueKind kind{};
  if (!parseInspectorUniqueKind(kind_name, kind)) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  AssetManager* assets = g_runtime_global_context.m_asset_manager.get();

  try {
    InspectorUniqueRemoveSnapshot snapshot;
    if (!applyInspectorUniqueRemove(assets, *scene, entity_id, kind, snapshot)) {
      return;
    }
    pushDocumentCommand(makeRemoveUniqueAttachmentCommand(
        scene, assets, entity_id, kind, eastl::move(snapshot),
        currentSelectionSnapshot(), currentSelectionSnapshot()));
    syncInspectorBehavioursFromSelection();
    syncInspectorSkeletonModifiersFromSelection();
    syncInspectorCameraFromSelection();
    syncInspectorCameraFollowFromSelection();
    syncInspectorTetherFromSelection();
    syncInspectorLightFromSelection();
      syncInspectorFogFromSelection();
      syncInspectorEnvironmentFromSelection();
      syncInspectorColliderFromSelection();
      syncInspectorCharacterControllerFromSelection();
      syncInspectorGroupsFromSelection();
    syncInspectorAnimationPlayerFromSelection();
    syncInspectorUniqueAttachmentsFromSelection();
    notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveUniqueAttachment] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveUniqueAttachment] unknown exception");
  }
}

void SlintSystem::applyInspectorAddClipRow() {
  applyInspectorOpenClipPicker(-1);
}

void SlintSystem::applyInspectorOpenClipPicker(int target_index) {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  Object* object = scene->findBoundObject(ids[0]);
  if (object == nullptr || !object->hasAnimationPlayer()) {
    return;
  }
  if (target_index >= 0) {
    const size_t count =
        object->getAnimationPlayer()->getClipMapEntryCount();
    if (static_cast<size_t>(target_index) >= count) {
      return;
    }
  }

  try {
    eastl::vector<AnimationClipPickerEntry> entries;
    listRegisteredAnimationClips(g_runtime_global_context.m_asset_registry.get(),
                                 entries);
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    ui->set_inspector_clip_picker_choices(makeAnimationClipPickerModel(entries));
    ui->set_inspector_clip_picker_target_index(target_index);
    ui->set_inspector_clip_picker_open(true);
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorOpenClipPicker] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorOpenClipPicker] unknown exception");
  }
}

void SlintSystem::applyInspectorPickClipChoice(const eastl::string& guid,
                                               const eastl::string& stem,
                                               const eastl::string& /*display*/) {
  if (!m_window_component || m_applying_inspector_sync || guid.empty()) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  MainEditorWindow& ui = *m_window_component->operator->();
  const int target_index = ui.get_inspector_clip_picker_target_index();
  try {
    eastl::vector<AnimationPlayer::ClipBinding> before;
    eastl::vector<AnimationPlayer::ClipBinding> after;
    bool ok = false;
    if (target_index < 0) {
      eastl::string name = stem;
      if (name.empty()) {
        name = animationClipDisplayNameForGuid(
            guid, g_runtime_global_context.m_asset_registry.get());
      }
      ok = applyInspectorAddClipBinding(*scene, entity_id, name, guid, before,
                                        after);
    } else {
      ok = applyInspectorRetargetClipBinding(
          *scene, entity_id, static_cast<size_t>(target_index), guid, before,
          after);
    }
    ui.set_inspector_clip_picker_open(false);
    if (!ok) {
      syncInspectorAnimationPlayerFromSelection();
      return;
    }
    pushDocumentCommand(makeSetAnimationPlayerClipBindingsCommand(
        scene, entity_id, before, after, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    syncInspectorAnimationPlayerFromSelection();
    syncInspectorBehavioursFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorPickClipChoice] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorPickClipChoice] unknown exception");
  }
}

void SlintSystem::applyInspectorRemoveClipRow(int entry_index) {
  if (!m_window_component || m_applying_inspector_sync || entry_index < 0) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  try {
    eastl::vector<AnimationPlayer::ClipBinding> before;
    eastl::vector<AnimationPlayer::ClipBinding> after;
    if (!applyInspectorRemoveClip(*scene, entity_id, static_cast<size_t>(entry_index),
                                  before, after)) {
      return;
    }
    pushDocumentCommand(makeSetAnimationPlayerClipBindingsCommand(
        scene, entity_id, before, after, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorAnimationPlayerFromSelection();
    syncInspectorBehavioursFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveClipRow] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveClipRow] unknown exception");
  }
}

void SlintSystem::syncInspectorUniqueAttachmentsFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    bool add_enabled = false;
    bool has_skeleton = false;
    bool has_tree = false;
    bool remove_skeleton = true;
    if (selection != nullptr && scene != nullptr && selection->hasSelection()) {
      const eastl::vector<EntityId> ids = selection->getSelectedIds();
      if (ids.size() == 1) {
        add_enabled = true;
        Object* object = scene->findBoundObject(ids[0]);
        has_skeleton = object != nullptr && object->hasSkeleton();
        has_tree = object != nullptr && object->hasAnimationTree();
        remove_skeleton = !isSkeletonRemoveBlocked(object);
      }
    }
    ui->set_inspector_add_menu_enabled(add_enabled);
    ui->set_inspector_has_skeleton(has_skeleton);
    ui->set_inspector_has_animation_tree(has_tree);
    ui->set_inspector_remove_skeleton_enabled(remove_skeleton);
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorUniqueAttachmentsFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorUniqueAttachmentsFromSelection] unknown exception");
  }
}

void SlintSystem::syncInspectorAnimationPlayerFromSelection() {
  if (!m_window_component || m_applying_inspector_sync) {
    return;
  }

  const auto services = lockServices();
  if (!services) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene =
      services->scene ? services->scene->getActiveInstance() : nullptr;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;

    if (!selection || !scene || !selection->hasSelection()) {
      ui->set_inspector_has_animation_player(false);
      ui->set_inspector_animation_clips(makeAnimationClipRowModel({}));
      return;
    }

    const eastl::vector<EntityId> ids = selection->getSelectedIds();
    if (ids.size() != 1) {
      ui->set_inspector_has_animation_player(false);
      ui->set_inspector_animation_clips(makeAnimationClipRowModel({}));
      return;
    }

    Object* object = scene->findBoundObject(ids[0]);
    if (object == nullptr || !object->hasAnimationPlayer()) {
      ui->set_inspector_has_animation_player(false);
      ui->set_inspector_animation_clips(makeAnimationClipRowModel({}));
      return;
    }

    eastl::vector<InspectorAnimationClipRowData> rows;
    buildInspectorAnimationClipRows(
        object, g_runtime_global_context.m_asset_registry.get(), rows);
    ui->set_inspector_has_animation_player(true);
    ui->set_inspector_animation_clips(makeAnimationClipRowModel(rows));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncInspectorAnimationPlayerFromSelection] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncInspectorAnimationPlayerFromSelection] unknown exception");
  }
}

void SlintSystem::applyInspectorAnimationClipCommit(int entry_index,
                                                     const eastl::string& clip_name,
                                                     const eastl::string& clip_guid) {
  if (!m_window_component || m_applying_inspector_sync || entry_index < 0) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];
  Object* object = scene->findBoundObject(entity_id);
  if (object == nullptr || !object->hasAnimationPlayer()) {
    return;
  }

  try {
    const eastl::vector<AnimationPlayer::ClipBinding> before_bindings =
        clipBindingsFromObject(object);
    if (entry_index >= static_cast<int>(before_bindings.size())) {
      return;
    }

    eastl::vector<AnimationPlayer::ClipBinding> after_bindings = before_bindings;
    after_bindings[static_cast<size_t>(entry_index)].name = clip_name;
    after_bindings[static_cast<size_t>(entry_index)].guid = clip_guid;
    const AnimationPlayer::ClipBinding& before_entry =
        before_bindings[static_cast<size_t>(entry_index)];
    const AnimationPlayer::ClipBinding& after_entry =
        after_bindings[static_cast<size_t>(entry_index)];
    if (before_entry.name == after_entry.name && before_entry.guid == after_entry.guid) {
      return;
    }

    if (!clipBindingLogicalNamesUnique(
            sanitizeClipBindingsDiscardDualEmpty(after_bindings))) {
      syncInspectorAnimationPlayerFromSelection();
      return;
    }
    if (!applyClipBindingsToObject(object, after_bindings)) {
      syncInspectorAnimationPlayerFromSelection();
      return;
    }
    pushDocumentCommand(makeSetAnimationPlayerClipBindingsCommand(
        scene, entity_id, before_bindings,
        sanitizeClipBindingsDiscardDualEmpty(after_bindings),
        currentSelectionSnapshot(), currentSelectionSnapshot()));
    if (services->editor_scene_edit) {
      services->editor_scene_edit->markDirty();
    }
    syncInspectorAnimationPlayerFromSelection();
    syncInspectorBehavioursFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorAnimationClipCommit] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorAnimationClipCommit] unknown exception");
  }
}

void SlintSystem::applyInspectorAddBehaviour(const eastl::string& clr_type) {
  if (clr_type.empty()) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    const BehaviourId created_id = object->addBehaviour(clr_type);
    if (!isValidBehaviourId(created_id)) {
      return;
    }
    pushDocumentCommand(makeAddBehaviourCommand(
        scene, entity_id, clr_type, created_id, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorBehavioursFromSelection();
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorAddBehaviour] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorAddBehaviour] unknown exception");
  }
}

void SlintSystem::applyInspectorRemoveBehaviour(BehaviourId behaviour_id) {
  if (!isValidBehaviourId(behaviour_id)) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    const size_t index_at_remove = findBehaviourIndex(object, behaviour_id);
    if (index_at_remove == static_cast<size_t>(-1)) {
      return;
    }
    const char* type_name = object->getBehaviourTypeName(behaviour_id);
    if (type_name == nullptr) {
      return;
    }
    eastl::vector<SceneBehaviourProperty> properties;
    if (const eastl::vector<SceneBehaviourProperty>* bag =
            object->getBehaviourProperties(behaviour_id);
        bag != nullptr) {
      properties = *bag;
    }
    if (!object->removeBehaviour(behaviour_id)) {
      return;
    }
    pushDocumentCommand(makeRemoveBehaviourCommand(
        scene, entity_id, behaviour_id, index_at_remove, type_name,
        eastl::move(properties), currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorBehavioursFromSelection();
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveBehaviour] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveBehaviour] unknown exception");
  }
}

void SlintSystem::applyInspectorReorderBehaviours(size_t from_index, size_t to_index) {
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    if (!object->moveBehaviour(from_index, to_index)) {
      return;
    }
    pushDocumentCommand(makeReorderBehavioursCommand(
        scene, entity_id, from_index, to_index, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorBehavioursFromSelection();
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorReorderBehaviours] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorReorderBehaviours] unknown exception");
  }
}

void SlintSystem::applyInspectorBehaviourPropertyCommit(BehaviourId behaviour_id,
                                                        const eastl::string& key,
                                                        const eastl::string& kind,
                                                        const eastl::string& text_value,
                                                        float number_value, bool bool_value,
                                                        bool commit) {
  if (!isValidBehaviourId(behaviour_id) || key.empty()) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    eastl::vector<BehaviourCatalogType> catalog;
    loadInspectorBehaviourCatalog(catalog);
    const char* type_name = object->getBehaviourTypeName(behaviour_id);
    if (type_name == nullptr) {
      return;
    }
    eastl::string resolved_kind = kind;
    if (resolved_kind.empty()) {
      resolved_kind =
          behaviourPropKindFromCatalog(catalog, type_name, key);
    }
    if (resolved_kind.empty()) {
      return;
    }

    const Variant after =
        variantFromInspectorCommit(resolved_kind, text_value, number_value, bool_value);

    eastl::vector<SceneBehaviourProperty> bag;
    if (const eastl::vector<SceneBehaviourProperty>* existing =
            object->getBehaviourProperties(behaviour_id);
        existing != nullptr) {
      bag = *existing;
    }

    Variant before;
    bool found = false;
    for (const SceneBehaviourProperty& prop : bag) {
      if (prop.key == key) {
        before = prop.value;
        found = true;
        break;
      }
    }
    if (!found) {
      if (resolved_kind == "bool") {
        before = Variant(false);
      } else if (resolved_kind == "number") {
        before = Variant(0.0f);
      } else {
        before = Variant(eastl::string{});
      }
    }

    auto write_bag = [&]() {
      bool updated = false;
      for (SceneBehaviourProperty& prop : bag) {
        if (prop.key == key) {
          prop.value = after;
          updated = true;
          break;
        }
      }
      if (!updated) {
        SceneBehaviourProperty prop;
        prop.key = key;
        prop.value = after;
        bag.push_back(eastl::move(prop));
      }
      object->setBehaviourProperties(behaviour_id, bag);
    };

    if (!commit) {
      if (!m_inspector_behaviour_edit_open ||
          m_inspector_behaviour_edit_id != behaviour_id ||
          m_inspector_behaviour_edit_key != key) {
        m_inspector_behaviour_edit_open = true;
        m_inspector_behaviour_edit_id = behaviour_id;
        m_inspector_behaviour_edit_key = key;
        m_inspector_behaviour_edit_before = before;
      }
      if (before != after) {
        write_bag();
      }
      return;
    }

    const Variant command_before =
        (m_inspector_behaviour_edit_open &&
         m_inspector_behaviour_edit_id == behaviour_id &&
         m_inspector_behaviour_edit_key == key)
            ? m_inspector_behaviour_edit_before
            : before;
    m_inspector_behaviour_edit_open = false;
    if (before != after) {
      write_bag();
    }
    if (command_before == after) {
      syncInspectorBehavioursFromSelection();
      return;
    }

    pushDocumentCommand(makeSetBehaviourPropertyCommand(
        scene, entity_id, behaviour_id, key, command_before, after,
        currentSelectionSnapshot(), currentSelectionSnapshot()));
    syncInspectorBehavioursFromSelection();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorBehaviourPropertyCommit] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorBehaviourPropertyCommit] unknown exception");
  }
}

void notifyAnimationPreviewAfterSkeletonModifierEdit(RenderSystem* render_system) {
  if (AnimationPreviewController* preview =
          g_runtime_global_context.m_animation_preview.get();
      preview != nullptr && preview->hasTarget()) {
    preview->resampleBoundSkeleton();
  }
  if (render_system != nullptr) {
    render_system->requestViewportRedraw();
  }
}

void SlintSystem::applyInspectorAddSkeletonModifier(const eastl::string& type_name) {
  if (type_name.empty()) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->ensureBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    object->ensureSkeleton();
    const size_t index_at_add = object->getSkeletonModifierCount();
    if (addSkeletonModifierByType(object, type_name) == nullptr) {
      return;
    }
    pushDocumentCommand(makeAddSkeletonModifierCommand(
        scene, entity_id, type_name, index_at_add, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorSkeletonModifiersFromSelection();
    notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorAddSkeletonModifier] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorAddSkeletonModifier] unknown exception");
  }
}

void SlintSystem::applyInspectorRemoveSkeletonModifier(size_t modifier_index) {
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr || modifier_index >= object->getSkeletonModifierCount()) {
      return;
    }
    SceneSkeletonModifierDef snapshot;
    if (!captureSkeletonModifierDef(*scene, *object, modifier_index, snapshot)) {
      return;
    }
    if (!object->removeSkeletonModifierAt(modifier_index)) {
      return;
    }
    pushDocumentCommand(makeRemoveSkeletonModifierCommand(
        scene, entity_id, modifier_index, snapshot, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorSkeletonModifiersFromSelection();
    notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveSkeletonModifier] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorRemoveSkeletonModifier] unknown exception");
  }
}

void SlintSystem::applyInspectorReorderSkeletonModifiers(size_t from_index,
                                                         size_t to_index) {
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr) {
      return;
    }
    if (!object->moveSkeletonModifier(from_index, to_index)) {
      return;
    }
    pushDocumentCommand(makeReorderSkeletonModifiersCommand(
        scene, entity_id, from_index, to_index, currentSelectionSnapshot(),
        currentSelectionSnapshot()));
    syncInspectorSkeletonModifiersFromSelection();
    notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
    rebuildHierarchyAfterAttachmentChange();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorReorderSkeletonModifiers] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorReorderSkeletonModifiers] unknown exception");
  }
}

void SlintSystem::applyInspectorSkeletonModifierEnabledCommit(size_t modifier_index,
                                                              bool enabled) {
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr || modifier_index >= object->getSkeletonModifierCount()) {
      return;
    }
    SkeletonModifier* modifier = object->getSkeletonModifierAt(modifier_index);
    if (modifier == nullptr) {
      return;
    }
    const bool before_enabled = modifier->isEnabled();
    if (before_enabled == enabled) {
      syncInspectorSkeletonModifiersFromSelection();
      return;
    }
    modifier->setEnabled(enabled);
    pushDocumentCommand(makeSetSkeletonModifierEnabledCommand(
        scene, entity_id, modifier_index, before_enabled, enabled,
        currentSelectionSnapshot(), currentSelectionSnapshot()));
    syncInspectorSkeletonModifiersFromSelection();
    notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorSkeletonModifierEnabledCommit] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorSkeletonModifierEnabledCommit] unknown exception");
  }
}

void SlintSystem::applyInspectorSkeletonModifierFieldCommit(size_t modifier_index,
                                                              const eastl::string& key,
                                                              const eastl::string& text_value,
                                                              float number_value,
                                                              bool bool_value, bool commit) {
  if (key.empty()) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->selection || !services->scene) {
    return;
  }
  EditorSelectionSystem* selection = services->selection.get();
  SceneInstance* scene = services->scene->getActiveInstance();
  if (selection == nullptr || scene == nullptr || !selection->hasSelection()) {
    return;
  }
  const eastl::vector<EntityId> ids = selection->getSelectedIds();
  if (ids.size() != 1) {
    return;
  }
  const EntityId entity_id = ids[0];

  try {
    Object* object = scene->findBoundObject(entity_id);
    if (object == nullptr || modifier_index >= object->getSkeletonModifierCount()) {
      return;
    }
    SkeletonModifier* live = object->getSkeletonModifierAt(modifier_index);
    if (live != nullptr && live->isMissing()) {
      return;
    }
    SceneSkeletonModifierDef current_def;
    if (!captureSkeletonModifierDef(*scene, *object, modifier_index, current_def)) {
      return;
    }
    SceneSkeletonModifierDef after_def = current_def;
    if (key == "bone_name") {
      after_def.bone_name = text_value;
    } else if (key == "open_amount") {
      after_def.open_amount = number_value;
    } else if (key == "attach_driven") {
      after_def.attach_driven = bool_value;
    } else if (key == "child_entity_name") {
      after_def.child_entity_name = text_value;
    } else if (key == "target_x") {
      after_def.target.x = number_value;
    } else if (key == "target_y") {
      after_def.target.y = number_value;
    } else if (key == "target_z") {
      after_def.target.z = number_value;
    } else if (key == "end_bone_name") {
      after_def.end_bone_name = text_value;
    } else if (key == "stiffness") {
      after_def.stiffness = number_value;
    } else if (key == "drag") {
      after_def.drag = number_value;
    } else if (key == "gravity_x") {
      after_def.gravity.x = number_value;
    } else if (key == "gravity_y") {
      after_def.gravity.y = number_value;
    } else if (key == "gravity_z") {
      after_def.gravity.z = number_value;
    } else if (key == "end_bone_length") {
      after_def.end_bone_length = number_value;
    } else {
      return;
    }

    const auto defs_equal = skeletonModifierDefsEqual;
    if (defs_equal(current_def, after_def) && !m_inspector_modifier_edit_open) {
      if (commit) {
        syncInspectorSkeletonModifiersFromSelection();
      }
      return;
    }
    if (!commit) {
      if (!m_inspector_modifier_edit_open ||
          m_inspector_modifier_edit_index != modifier_index ||
          m_inspector_modifier_edit_key != key) {
        m_inspector_modifier_edit_open = true;
        m_inspector_modifier_edit_index = modifier_index;
        m_inspector_modifier_edit_key = key;
        m_inspector_modifier_edit_before = current_def;
      }
      if (!defs_equal(current_def, after_def)) {
        applySkeletonModifierFieldsOnObject(scene, object, modifier_index, after_def);
        notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
      }
      return;
    }
    const SceneSkeletonModifierDef command_before =
        (m_inspector_modifier_edit_open &&
         m_inspector_modifier_edit_index == modifier_index &&
         m_inspector_modifier_edit_key == key)
            ? m_inspector_modifier_edit_before
            : current_def;
    m_inspector_modifier_edit_open = false;
    if (!defs_equal(current_def, after_def)) {
      applySkeletonModifierFieldsOnObject(scene, object, modifier_index, after_def);
    }
    if (defs_equal(command_before, after_def)) {
      syncInspectorSkeletonModifiersFromSelection();
      return;
    }
    pushDocumentCommand(makeSetSkeletonModifierDefCommand(
        scene, entity_id, modifier_index, command_before, after_def,
        currentSelectionSnapshot(), currentSelectionSnapshot()));
    syncInspectorSkeletonModifiersFromSelection();
    notifyAnimationPreviewAfterSkeletonModifierEdit(services->render_system.get());
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::applyInspectorSkeletonModifierFieldCommit] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::applyInspectorSkeletonModifierFieldCommit] unknown exception");
  }
}

void SlintSystem::refreshEditorScenePanels() {
  if (const auto services = lockServices()) {
    if (services->scene && services->hierarchy) {
      services->hierarchy->rebuildVisibleTree(services->scene->getActiveInstance());
      services->hierarchy->markDirty();
    }
  }
  syncHierarchy();
  syncInspectorFromSelection();
  syncTransformToolbarFromEngine();
  syncCameraPreviewFromEngine();
  syncAnimationTreePanel(true);
  syncActiveSceneIndicator();
  pruneGonePreviewCards();
  syncAttachmentPreviewCards();
}

void SlintSystem::syncAnimationTreeCanvas() {
  if (!m_window_component) {
    return;
  }
  if (AnimationTreeCanvasSession::instance().document().isOpen()) {
    ensureAnimationTreeDockOpen();
  }
  syncAnimationTreePanel(true);
}

void SlintSystem::syncCameraPreviewFromSlint() {
  if (!m_window_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    m_camera_preview_collapsed = ui->get_camera_preview_collapsed();
    m_camera_preview_content_w =
        static_cast<float>(ui->get_camera_preview_content_w());
    m_camera_preview_content_h =
        static_cast<float>(ui->get_camera_preview_content_h());

    constexpr float k_title_bar_h = 22.f;
    const float panel_w = m_camera_preview_content_w;
    const float panel_h = m_camera_preview_collapsed
                              ? k_title_bar_h
                              : (k_title_bar_h + m_camera_preview_content_h);

    float host_w = static_cast<float>(m_cached_viewport_logical_rect.width);
    float host_h = static_cast<float>(m_cached_viewport_logical_rect.height);
    if (host_w <= 0.f || host_h <= 0.f) {
      host_w = ui->get_viewport_width();
      host_h = ui->get_viewport_height();
    }

    float panel_x = static_cast<float>(ui->get_camera_preview_panel_x());
    float panel_y = static_cast<float>(ui->get_camera_preview_panel_y());
    if (!ui->get_camera_preview_position_initialized()) {
      panel_x = eastl::max(0.f, host_w - panel_w - 10.f);
      panel_y = eastl::max(0.f, host_h - panel_h - 10.f);
    }

    m_camera_preview_panel_rect.x = static_cast<int32_t>(panel_x);
    m_camera_preview_panel_rect.y = static_cast<int32_t>(panel_y);
    m_camera_preview_panel_rect.width =
        static_cast<uint32_t>(eastl::max(0.f, panel_w));
    m_camera_preview_panel_rect.height =
        static_cast<uint32_t>(eastl::max(0.f, panel_h));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncCameraPreviewFromSlint] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncCameraPreviewFromSlint] unknown exception");
  }
}

void SlintSystem::syncCameraPreviewFromEngine() {
  if (!m_window_component) {
    return;
  }

  bool visible = false;
  eastl::string title = "Camera";
  if (const auto services = lockServices()) {
    EditorSelectionSystem* selection = services->selection.get();
    SceneInstance* scene =
        services->scene ? services->scene->getActiveInstance() : nullptr;
    if (selection && scene && selection->hasSelection()) {
      const eastl::vector<EntityId> ids = selection->getSelectedIds();
      const CameraPreviewTargetResult target = resolveCameraPreviewTarget(
          *scene, selection->getPrimarySelection(), ids);
      if (target.ok) {
        visible = true;
        if (Entity* entity = scene->getEntity(target.entity_id)) {
          title = entity->getName();
        }
      }
    }
  }

  m_camera_preview_visible = visible;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    ui->set_camera_preview_visible(visible);
    ui->set_camera_preview_title(slint::SharedString(title.c_str()));
    if (!visible) {
      clearCameraPreviewImage();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncCameraPreviewFromEngine] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncCameraPreviewFromEngine] unknown exception");
  }
}

void SlintSystem::syncTransformToolbarFromEngine() {
  if (!m_window_component || !g_runtime_global_context.m_render_system) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& ui = *m_window_component;
    TransformGizmoMode mode =
        g_runtime_global_context.m_render_system->getTransformGizmoMode();
    int slint_mode = 0;
    switch (mode) {
      case TransformGizmoMode::translate:
        slint_mode = 1;
        break;
      case TransformGizmoMode::rotate:
        slint_mode = 2;
        break;
      case TransformGizmoMode::scale:
        slint_mode = 3;
        break;
      default:
        slint_mode = 0;
        break;
    }
    ui->set_transform_gizmo_mode(slint_mode);
    ui->set_transform_gizmo_space_global(
        g_runtime_global_context.m_render_system->isTransformGizmoSpaceGlobal());
    ui->set_scene_gizmos_visible(
        g_runtime_global_context.m_render_system->areSceneGizmosVisible());
    ui->set_collision_gizmos_visible(
        g_runtime_global_context.m_render_system->areCollisionGizmosVisible());
    if (g_runtime_global_context.m_document_history ||
        g_runtime_global_context.m_global_history) {
      const EditorUndoScope scope = resolveUndoScope(
          g_runtime_global_context.contentBrowserHasInputFocus(),
          g_runtime_global_context.inlineRenameActive(),
          g_runtime_global_context.assetInspectorHasUndoFocus(),
          g_runtime_global_context.attachmentPreviewHasInputFocus());
      DocumentHistory* history = nullptr;
      if (scope == EditorUndoScope::global) {
        history = g_runtime_global_context.m_global_history.get();
      } else if (scope == EditorUndoScope::document) {
        history = g_runtime_global_context.m_document_history.get();
      }
      ui->set_edit_can_undo(history != nullptr && history->canUndo());
      ui->set_edit_can_redo(history != nullptr && history->canRedo());
    }
    syncHistoryPanel();
    syncConsolePanel();
    syncRenderGraphPanel();
    if (PlaySessionController* session =
            g_runtime_global_context.m_play_session.get()) {
      session->poll();
      ui->set_play_pause_enabled(session->pauseEnabled());
      ui->set_play_stop_enabled(session->stopEnabled());
      ui->set_play_reload_enabled(session->reloadEnabled());
      ui->set_play_session_paused(session->state() ==
                                  PlaySessionState::Paused);
    }
    if (AnimationPreviewController* preview =
            g_runtime_global_context.m_animation_preview.get()) {
      if (g_runtime_global_context.m_editor_selection &&
          g_runtime_global_context.m_scene_system) {
        SceneInstance* scene =
            g_runtime_global_context.m_scene_system->getActiveInstance();
        if (g_runtime_global_context.m_editor_selection->isDirty()) {
          const EntityId selection =
              g_runtime_global_context.m_editor_selection->getPrimarySelection();
          const size_t selected_count =
              g_runtime_global_context.m_editor_selection->getSelectedIds().size();
          preview->bindSelection(scene, selection, selected_count);
          eastl::vector<Object*> sync_objects;
          if (scene != nullptr) {
            for (EntityId entity_id :
                 g_runtime_global_context.m_editor_selection->getSelectedIds()) {
              if (!isValid(entity_id)) {
                continue;
              }
              Object* object = scene->findBoundObject(entity_id);
              if (object == nullptr) {
                object = scene->ensureBoundObject(entity_id);
              }
              if (object != nullptr && object->hasAnimationPlayer()) {
                wireAnimationPlayerAssetResolver(*object->getAnimationPlayer());
                sync_objects.push_back(object);
              }
            }
          }
          if (AnimationSyncCinePreviewController* sync_cine_preview =
                  g_runtime_global_context.m_animation_sync_cine_preview.get()) {
            sync_cine_preview->bindObjects(sync_objects);
          }
          g_runtime_global_context.m_editor_selection->clearDirty();
        }
      }
      syncAnimationWindowFromPreview();
    }
    syncAnimationTreePanel();
  } catch (...) {
  }
}

namespace {

void onImportFileDialogCallback(void* userdata, const char* const* filelist,
                                int filter) {
  (void)filter;
  auto* slint_system = static_cast<SlintSystem*>(userdata);
  if (slint_system == nullptr) {
    return;
  }
  if (filelist == nullptr) {
    const char* err = SDL_GetError();
    LOG_ERROR("[SDL_Dialog] file dialog callback error: {}", err ? err : "unknown error");
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Import Error",
                             err ? err : "Unknown file dialog error",
                             slint_system->getWindowSystem() ? slint_system->getWindowSystem()->getNativeWindow() : nullptr);
    return;
  }
  if (*filelist == nullptr) {
    LOG_INFO("[SDL_Dialog] file dialog cancelled by user");
    return;
  }
  eastl::vector<eastl::string> paths;
  for (int index = 0; filelist[index] != nullptr; ++index) {
    paths.push_back(eastl::string(filelist[index]));
  }
  slint_system->queueFileDialogImports(paths);
}

eastl::string extensionLowerFromPath(const eastl::string& absolute_path) {
  const size_t dot = absolute_path.find_last_of('.');
  if (dot == eastl::string::npos) {
    return eastl::string();
  }
  eastl::string ext(absolute_path.c_str() + dot);
  for (char& c : ext) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return ext;
}

}  // namespace

void SlintSystem::queueFileDialogImports(
    const eastl::vector<eastl::string>& paths) {
  m_pending_file_dialog_paths.insert(m_pending_file_dialog_paths.end(),
                                     paths.begin(), paths.end());
}

void SlintSystem::finalizeAssetImport(
    const eastl::vector<ImportResult>& results) {
  if (results.empty()) {
    LOG_WARN("[SlintSystem] Import finished with 0 asset descriptors "
             "(nothing registered — check Import Mesh animations checkbox / logs)");
    return;
  }

  for (const ImportResult& result : results) {
    if (!result.success || result.descriptor_virtual_path.empty()) {
      continue;
    }
    LOG_INFO("[SlintSystem] imported asset: {}",
             result.descriptor_virtual_path.c_str());
  }

  if (const auto services = lockServices(); services && services->asset_compiler) {
    services->asset_compiler->cookIfStale();
  }
  syncContentBrowser();
  LOG_INFO("[SlintSystem] imported {} asset descriptor(s) into the selected folder",
           results.size());
}

void SlintSystem::clearBrowserGridSelection() {
  m_browser_selected_grid_paths.clear();
  m_browser_selection_anchor_path.clear();
  if (m_window_component) {
    m_window_component->operator->()->set_browser_selected_grid_path(
        slint::SharedString());
  }
}

bool SlintSystem::isBrowserGridPathSelected(const eastl::string& path) const {
  for (const eastl::string& selected : m_browser_selected_grid_paths) {
    if (selected == path) {
      return true;
    }
  }
  return false;
}

void SlintSystem::applyBrowserGridSelection(const eastl::string& path, bool ctrl,
                                            bool shift) {
  g_runtime_global_context.setContentBrowserHasInputFocus(true);
  if (path.empty()) {
    return;
  }

  if (shift && !m_browser_selection_anchor_path.empty()) {
    const auto services = lockServices();
    if (services && services->content_browser) {
      const eastl::vector<ContentBrowserGridItem>& items =
          services->content_browser->gridItems();
      int anchor_index = -1;
      int click_index = -1;
      for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (items[static_cast<size_t>(i)].virtual_path ==
            m_browser_selection_anchor_path) {
          anchor_index = i;
        }
        if (items[static_cast<size_t>(i)].virtual_path == path) {
          click_index = i;
        }
      }
      if (anchor_index >= 0 && click_index >= 0) {
        const int begin = anchor_index < click_index ? anchor_index : click_index;
        const int end = anchor_index < click_index ? click_index : anchor_index;
        if (!ctrl) {
          m_browser_selected_grid_paths.clear();
        }
        for (int i = begin; i <= end; ++i) {
          const eastl::string& candidate =
              items[static_cast<size_t>(i)].virtual_path;
          if (!isBrowserGridPathSelected(candidate)) {
            m_browser_selected_grid_paths.push_back(candidate);
          }
        }
      } else {
        m_browser_selected_grid_paths.clear();
        m_browser_selected_grid_paths.push_back(path);
        m_browser_selection_anchor_path = path;
      }
    } else {
      m_browser_selected_grid_paths.clear();
      m_browser_selected_grid_paths.push_back(path);
      m_browser_selection_anchor_path = path;
    }
  } else if (ctrl) {
    if (isBrowserGridPathSelected(path)) {
      eastl::vector<eastl::string> remaining;
      remaining.reserve(m_browser_selected_grid_paths.size());
      for (const eastl::string& selected : m_browser_selected_grid_paths) {
        if (selected != path) {
          remaining.push_back(selected);
        }
      }
      m_browser_selected_grid_paths = eastl::move(remaining);
    } else {
      m_browser_selected_grid_paths.push_back(path);
    }
    m_browser_selection_anchor_path = path;
  } else {
    m_browser_selected_grid_paths.clear();
    m_browser_selected_grid_paths.push_back(path);
    m_browser_selection_anchor_path = path;
  }

  eastl::string primary;
  if (isBrowserGridPathSelected(path)) {
    primary = path;
  } else if (!m_browser_selected_grid_paths.empty()) {
    primary = m_browser_selected_grid_paths.back();
  }
  if (m_window_component) {
    m_window_component->operator->()->set_browser_selected_grid_path(
        slint::SharedString(primary.c_str()));
  }
  refreshBrowserGridSelectionVisuals();
}

void SlintSystem::applyBrowserGridSort(int column) {
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    return;
  }
  services->content_browser->setGridSort(
      static_cast<BrowserGridSortColumn>(column));
  syncContentBrowser();
}

void SlintSystem::refreshBrowserGridSelectionVisuals() {
  if (!m_window_component) {
    return;
  }
  const auto existing =
      m_window_component->operator->()->get_browser_grid_rows();
  auto grid_model =
      std::dynamic_pointer_cast<slint::VectorModel<BrowserGridRow>>(existing);
  if (!grid_model) {
    // Fallback only when the model type is unexpected — keep thumbs intact
    // when possible by avoiding a full rebuild on the common path.
    return;
  }

  const int row_count = grid_model->row_count();
  for (int i = 0; i < row_count; ++i) {
    const std::optional<BrowserGridRow> current = grid_model->row_data(i);
    if (!current.has_value()) {
      continue;
    }
    BrowserGridRow row = *current;
    const bool selected =
        isBrowserGridPathSelected(eastl::string(row.path.data()));
    if (row.selected == selected) {
      continue;
    }
    row.selected = selected;
    grid_model->set_row_data(i, row);
  }
}

void SlintSystem::deleteSelectedBrowserAssets() {
  requestBrowserDelete({});
}

BrowserDeleteServices SlintSystem::browserDeleteServices(
    const UiContext::LockedServices& services) const {
  BrowserDeleteServices out;
  out.browser = services.content_browser.get();
  out.import = services.asset_import.get();
  out.registry = g_runtime_global_context.m_asset_registry.get();
  out.compiler = services.asset_compiler.get();
  out.file_system = g_runtime_global_context.m_file_system.get();
  out.scene_edit = services.editor_scene_edit.get();
  out.scene_system = services.scene.get();
  return out;
}

void SlintSystem::showBrowserDeleteDialog() {
  if (!m_window_component) {
    return;
  }
  auto& ui = *m_window_component->operator->();
  ui.set_browser_delete_dialog_name(
      slint::SharedString(m_pending_browser_delete.confirm_name.c_str()));
  ui.set_browser_delete_dialog_asset_count(
      static_cast<int>(m_pending_browser_delete.asset_count));
  ui.set_browser_delete_dialog_visible(true);
}

void SlintSystem::hideBrowserDeleteDialog() {
  if (!m_window_component) {
    return;
  }
  m_window_component->operator->()->set_browser_delete_dialog_visible(false);
}

void SlintSystem::applyPendingBrowserDelete() {
  if (!m_pending_browser_delete.ok) {
    return;
  }
  const auto services = lockServices();
  if (!services) {
    m_pending_browser_delete = {};
    return;
  }
  BrowserDeleteSnapshot snapshot;
  eastl::string error;
  const BrowserDeleteServices delete_services = browserDeleteServices(*services);
  if (!snapshotAndApplyBrowserDelete(delete_services, m_pending_browser_delete,
                                     snapshot, &error)) {
    LOG_WARN("[ContentBrowser] Delete failed: {}", error.c_str());
    m_pending_browser_delete = {};
    return;
  }
  pushGlobalCommand(makeDeleteBrowserEntriesCommand(
      delete_services, m_pending_browser_delete, eastl::move(snapshot)));
  m_pending_browser_delete = {};
  clearBrowserGridSelection();
  syncContentBrowser();
  syncHistoryPanel();
}

void SlintSystem::finishPendingBrowserDeleteAfterDirty(bool save_first) {
  hideOpenDirtySceneDialog();
  m_pending_browser_delete_after_dirty = false;
  if (!m_pending_browser_delete.ok) {
    return;
  }
  if (save_first) {
    const auto services = lockServices();
    if (!services || !services->editor_scene_edit ||
        !services->editor_scene_edit->saveActiveScene()) {
      LOG_WARN("[ContentBrowser] Delete aborted: save failed");
      m_pending_browser_delete = {};
      return;
    }
  }
  if (m_pending_browser_delete.needs_confirm) {
    showBrowserDeleteDialog();
    return;
  }
  applyPendingBrowserDelete();
}

void SlintSystem::requestBrowserDelete(const eastl::string& extra_path) {
  if (g_runtime_global_context.inlineRenameActive()) {
    return;
  }
  hideBrowserDeleteDialog();
  m_pending_browser_delete_after_dirty = false;

  eastl::vector<eastl::string> paths;
  if (!extra_path.empty() && isBrowserGridPathSelected(extra_path)) {
    paths = m_browser_selected_grid_paths;
  } else if (!extra_path.empty()) {
    paths.push_back(extra_path);
  } else {
    paths = m_browser_selected_grid_paths;
  }
  if (paths.empty()) {
    LOG_WARN("[ContentBrowser] Delete ignored: no item selected");
    return;
  }

  const auto services = lockServices();
  if (!services || !services->content_browser) {
    LOG_WARN("[ContentBrowser] Delete ignored: services unavailable");
    return;
  }

  m_pending_browser_delete =
      buildBrowserDeleteSet(browserDeleteServices(*services), paths);
  if (!m_pending_browser_delete.ok) {
    LOG_WARN("[ContentBrowser] Delete refused: {}",
             m_pending_browser_delete.error.c_str());
    m_pending_browser_delete = {};
    return;
  }

  if (m_pending_browser_delete.contains_open_scene && services->editor_scene_edit &&
      services->editor_scene_edit->isDirty()) {
    m_pending_browser_delete_after_dirty = true;
    showOpenDirtySceneDialog();
    return;
  }
  if (m_pending_browser_delete.needs_confirm) {
    showBrowserDeleteDialog();
    return;
  }
  applyPendingBrowserDelete();
}

void SlintSystem::requestBrowserInlineRename() {
  if (g_runtime_global_context.inlineRenameActive()) {
    return;
  }
  if (m_browser_selected_grid_paths.size() != 1) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    return;
  }
  g_runtime_global_context.setContentBrowserHasInputFocus(true);
  services->content_browser->beginInlineRename(m_browser_selected_grid_paths[0]);
  g_runtime_global_context.setInlineRenameActive(
      !services->content_browser->pendingInlineRenamePath().empty());
  syncBrowserInlineRename();
}

void SlintSystem::commitBrowserInlineRename(const eastl::string& new_name) {
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    cancelBrowserInlineRename();
    return;
  }
  ContentBrowserSystem& browser = *services->content_browser;
  const eastl::string path = browser.pendingInlineRenamePath();
  if (path.empty()) {
    cancelBrowserInlineRename();
    return;
  }
  const ContentEntry* entry = browser.findEntry(path);
  if (entry == nullptr) {
    cancelBrowserInlineRename();
    return;
  }
  const bool is_directory = entry->is_directory;
  eastl::string from_name = browserEntryDisplayName(path);
  if (!is_directory) {
    eastl::string stem;
    eastl::string suffix;
    splitBrowserFileName(from_name, stem, suffix);
    from_name = stem;
  }
  const ContentBrowserMutateResult renamed = browser.renameEntry(path, new_name);
  if (!renamed.success) {
    if (renamed.error == "illegal name" || renamed.error == "collision") {
      LOG_WARN("[ContentBrowser] Rename stayed in edit: {}",
               renamed.error.c_str());
      return;
    }
    cancelBrowserInlineRename();
    return;
  }
  g_runtime_global_context.setInlineRenameActive(false);
  m_synced_inline_rename_path.clear();
  if (renamed.virtual_path != path) {
    const eastl::string to_name = trimBrowserEntryName(new_name);
    pushGlobalCommand(makeRenameEntryCommand(
        &browser, path, renamed.virtual_path, from_name, to_name, is_directory));
  }
  selectBrowserGridPath(renamed.virtual_path);
  syncContentBrowser();
  syncHistoryPanel();
}

void SlintSystem::cancelBrowserInlineRename() {
  const auto services = lockServices();
  if (services && services->content_browser) {
    services->content_browser->clearPendingInlineRename();
  }
  g_runtime_global_context.setInlineRenameActive(false);
  m_synced_inline_rename_path.clear();
  if (m_window_component) {
    auto& ui = *m_window_component->operator->();
    ui.set_browser_inline_rename_path(slint::SharedString());
    ui.set_browser_inline_rename_buffer(slint::SharedString());
  }
}

void SlintSystem::jumpHistory(int stack, int index) {
  DocumentHistory* history =
      stack == 1 ? g_runtime_global_context.m_global_history.get()
                 : g_runtime_global_context.m_document_history.get();
  if (history == nullptr || index < 0) {
    return;
  }
  if (!history->jumpTo(static_cast<size_t>(index) + 1)) {
    return;
  }
  if (stack == 1) {
    const auto services = lockServices();
    if (services && services->content_browser) {
      services->content_browser->refresh();
    }
    syncContentBrowser();
  } else {
    const auto services = lockServices();
    if (services && services->editor_scene_edit) {
      if (history->isDirtyRelativeToSave()) {
        services->editor_scene_edit->markDirty();
      } else {
        services->editor_scene_edit->clearDirty();
      }
    }
    refreshEditorScenePanels();
    if (services && services->render_system) {
      services->render_system->requestViewportRedraw();
    }
  }
  syncHistoryPanel();
}

void SlintSystem::syncHistoryPanel() {
  if (!m_window_component) {
    return;
  }
  try {
    auto& ui = *m_window_component->operator->();
    const bool filter_scene = ui.get_history_filter_scene();
    const bool filter_global = ui.get_history_filter_global();
    DocumentHistory* document = g_runtime_global_context.m_document_history.get();
    DocumentHistory* global = g_runtime_global_context.m_global_history.get();
    const size_t doc_count = document != nullptr ? document->commandCount() : 0;
    const size_t doc_cursor = document != nullptr ? document->cursor() : 0;
    const size_t global_count = global != nullptr ? global->commandCount() : 0;
    const size_t global_cursor = global != nullptr ? global->cursor() : 0;
    if (doc_count == m_history_panel_doc_count &&
        doc_cursor == m_history_panel_doc_cursor &&
        global_count == m_history_panel_global_count &&
        global_cursor == m_history_panel_global_cursor &&
        filter_scene == m_history_panel_filter_scene &&
        filter_global == m_history_panel_filter_global) {
      return;
    }
    m_history_panel_doc_count = doc_count;
    m_history_panel_doc_cursor = doc_cursor;
    m_history_panel_global_count = global_count;
    m_history_panel_global_cursor = global_cursor;
    m_history_panel_filter_scene = filter_scene;
    m_history_panel_filter_global = filter_global;

    auto model = std::make_shared<slint::VectorModel<HistoryRow>>();
    const auto append_group = [&](const char* title, int stack,
                                  DocumentHistory* history) {
      if (history == nullptr) {
        return;
      }
      HistoryRow header{};
      header.label = slint::SharedString(title);
      header.index = 0;
      header.stack = stack;
      header.is_applied = false;
      header.is_current = false;
      header.is_group = true;
      model->push_back(header);
      const size_t count = history->commandCount();
      const size_t cursor = history->cursor();
      for (size_t i = 0; i < count; ++i) {
        const IEditorCommand* command = history->commandAt(i);
        HistoryRow row{};
        row.label = slint::SharedString(
            command != nullptr ? command->label().c_str() : "Edit");
        row.index = static_cast<int>(i);
        row.stack = stack;
        row.is_applied = i < cursor;
        row.is_current = cursor > 0 && i == cursor - 1;
        row.is_group = false;
        model->push_back(row);
      }
    };
    if (filter_scene || filter_global) {
      if (filter_scene) {
        append_group("Scene", 0, document);
      }
      if (filter_global) {
        append_group("Global", 1, global);
      }
    }
    ui.set_history_rows(model);
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncHistoryPanel] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncHistoryPanel] unknown exception");
  }
}

void SlintSystem::showImportMeshDialogForPendingPaths() {
  if (!m_window_component || m_pending_mesh_import_paths.empty()) {
    return;
  }
  m_window_component->operator->()->set_import_mesh_dialog_visible(true);
  m_window_component->operator->()->set_import_mesh_materials(true);
  m_window_component->operator->()->set_import_mesh_animations(true);
  m_window_component->operator->()->set_import_mesh_expand_hierarchy(false);
  m_window_component->operator->()->set_import_mesh_scale(1.0f);
}

void SlintSystem::showPlayDirtySceneDialog(bool reload_copy) {
  if (!m_window_component) {
    return;
  }
  auto& ui = *m_window_component;
  if (reload_copy) {
    ui->set_play_dirty_body_text(
        slint::SharedString("Save before Reload, reload the last saved asset, or cancel."));
    ui->set_play_dirty_save_text(slint::SharedString("Save and Reload"));
    ui->set_play_dirty_last_saved_text(
        slint::SharedString("Reload Last Saved"));
  } else {
    ui->set_play_dirty_body_text(
        slint::SharedString("Save before Play, play the last saved asset, or cancel."));
    ui->set_play_dirty_save_text(slint::SharedString("Save and Play"));
    ui->set_play_dirty_last_saved_text(
        slint::SharedString("Play Last Saved"));
  }
  ui->set_play_dirty_dialog_visible(true);
}

void SlintSystem::hidePlayDirtySceneDialog() {
  if (!m_window_component) {
    return;
  }
  m_window_component->operator->()->set_play_dirty_dialog_visible(false);
}

void SlintSystem::showOpenDirtySceneDialog() {
  if (!m_window_component) {
    return;
  }
  m_window_component->operator->()->set_open_dirty_dialog_visible(true);
}

void SlintSystem::hideOpenDirtySceneDialog() {
  if (!m_window_component) {
    return;
  }
  m_window_component->operator->()->set_open_dirty_dialog_visible(false);
}

void SlintSystem::selectBrowserGridPath(const eastl::string& virtual_path) {
  if (!m_window_component || virtual_path.empty()) {
    return;
  }
  m_browser_selected_grid_paths.clear();
  m_browser_selected_grid_paths.push_back(virtual_path);
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_window_component->operator->()->set_browser_selected_grid_path(
        slint::SharedString(virtual_path.c_str()));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::selectBrowserGridPath] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::selectBrowserGridPath] unknown exception");
  }
  syncContentBrowser();
}

void SlintSystem::showDetectionReimportDialog(int asset_count) {
  if (!m_window_component) {
    return;
  }
  m_window_component->operator->()->set_detection_reimport_asset_count(
      asset_count > 0 ? asset_count : 1);
  m_window_component->operator->()->set_detection_reimport_dialog_visible(true);
}

void SlintSystem::hideDetectionReimportDialog() {
  if (!m_window_component) {
    return;
  }
  m_window_component->operator->()->set_detection_reimport_dialog_visible(false);
}

void SlintSystem::showPiercingMenu(const eastl::vector<PiercingMenuItem>& items,
                                   const float window_x, const float window_y,
                                   const bool add_mode) {
  if (!m_window_component || items.empty()) {
    return;
  }

  m_piercing_menu_add_mode = add_mode;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    const eastl::array<float, 2> logical =
        mapWindowPointerToLogical(m_window_system, window_x, window_y);
    auto rows_model = std::make_shared<slint::VectorModel<PiercingMenuRow>>();
    for (const PiercingMenuItem& item : items) {
      PiercingMenuRow row{};
      row.entity_id = static_cast<int>(item.entity_id);
      row.name = slint::SharedString(item.name.c_str());
      rows_model->push_back(row);
    }
    auto& ui = *m_window_component;
    ui->set_piercing_menu_rows(rows_model);
    ui->set_piercing_menu_anchor_x(logical[0]);
    ui->set_piercing_menu_anchor_y(logical[1]);
    ui->set_piercing_menu_visible(true);
    markFullSkiaRefresh();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::showPiercingMenu] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::showPiercingMenu] unknown exception");
  }
}

void SlintSystem::hidePiercingMenu() {
  if (!m_window_component) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_window_component->operator->()->set_piercing_menu_visible(false);
    markViewportDirtyRegion();
  } catch (...) {
  }
}

bool SlintSystem::isPiercingMenuVisible() const {
  if (!m_window_component) {
    return false;
  }
  try {
    return m_window_component->operator->()->get_piercing_menu_visible();
  } catch (...) {
    return false;
  }
}

void SlintSystem::onPiercingMenuEntitySelected(const EntityId entity_id) {
  if (g_runtime_global_context.m_viewport_pick) {
    g_runtime_global_context.m_viewport_pick->suppressNextLeftReleasePick();
  }
  hidePiercingMenu();
  if (!isValid(entity_id)) {
    return;
  }

  EditorSelectionSystem* selection = g_runtime_global_context.m_editor_selection.get();
  if (selection == nullptr) {
    return;
  }

  if (m_piercing_menu_add_mode) {
    selection->addToSelection(entity_id);
  } else {
    selection->setSelection(entity_id);
  }

  if (g_runtime_global_context.m_ui_host) {
    g_runtime_global_context.m_ui_host->panels().markDirty(
        EditorPanelDirty::inspector);
    g_runtime_global_context.m_ui_host->panels().markDirty(
        EditorPanelDirty::hierarchy);
  }
  syncInspectorFromSelection();
  syncHierarchy();
}

void SlintSystem::completePendingMeshImport() {
  const auto services = lockServices();
  if (!m_window_component || !services || !services->asset_import ||
      !services->content_browser || m_pending_mesh_import_paths.empty()) {
    return;
  }

  MeshImportSettings settings{};
  settings.materials = m_window_component->operator->()->get_import_mesh_materials();
  settings.animations =
      m_window_component->operator->()->get_import_mesh_animations();
  settings.expand_hierarchy =
      m_window_component->operator->()->get_import_mesh_expand_hierarchy();
  settings.scale = m_window_component->operator->()->get_import_mesh_scale();

  const eastl::string target_folder = services->content_browser->selectedFolder();
  const eastl::vector<ImportResult> results =
      services->asset_import->importExternalFiles(
          m_pending_mesh_import_paths, target_folder, settings);

  m_pending_mesh_import_paths.clear();
  m_window_component->operator->()->set_import_mesh_dialog_visible(false);
  finalizeAssetImport(results);
}

void SlintSystem::processPendingAssetImports() {
  if (m_pending_file_dialog_paths.empty()) {
    return;
  }

  const auto services = lockServices();
  if (!services || !services->asset_import || !services->content_browser) {
    m_pending_file_dialog_paths.clear();
    return;
  }

  eastl::vector<eastl::string> paths = m_pending_file_dialog_paths;
  m_pending_file_dialog_paths.clear();

  eastl::vector<eastl::string> mesh_paths;
  eastl::vector<eastl::string> direct_paths;
  for (const eastl::string& path : paths) {
    const eastl::string ext = extensionLowerFromPath(path);
    if (AssetImportService::isMeshIntermediateExtension(ext)) {
      mesh_paths.push_back(path);
    } else if (AssetImportService::isTextureIntermediateExtension(ext)) {
      direct_paths.push_back(path);
    }
  }

  const eastl::string target_folder = services->content_browser->selectedFolder();

  if (!direct_paths.empty()) {
    finalizeAssetImport(services->asset_import->importExternalFiles(
        direct_paths, target_folder));
  }

  if (!mesh_paths.empty()) {
    m_pending_mesh_import_paths.insert(m_pending_mesh_import_paths.end(),
                                       mesh_paths.begin(), mesh_paths.end());
    showImportMeshDialogForPendingPaths();
  }
}

void SlintSystem::queueOpenImportFileDialog() {
  if (m_open_import_dialog_event != 0) {
    SDL_Event user_event{};
    user_event.type = m_open_import_dialog_event;
    user_event.user.code = 1;
    user_event.user.data1 = this;
    if (!SDL_PushEvent(&user_event)) {
      LOG_WARN("[SlintSystem] SDL_PushEvent(import dialog) failed: {}",
               SDL_GetError());
      m_pending_file_dialog_is_import = true;
    }
    return;
  }
  m_pending_file_dialog_is_import = true;
}

void SlintSystem::openImportFileDialog() {
  if (!m_window_system) {
    return;
  }

  SDL_ClearError();

  static const SDL_DialogFileFilter filters[] = {
      {"Models and Images", "gltf;glb;png;jpg;jpeg;bmp;tga"},
      {"All Files", "*"},
  };

  SDL_Window* parent_window = m_window_system->getNativeWindow();
  if (parent_window != nullptr) {
    SDL_RaiseWindow(parent_window);
  }

  SDL_ShowOpenFileDialog(onImportFileDialogCallback, this, parent_window, filters,
                         2, nullptr, true);
  SDL_PumpEvents();

  const char* err = SDL_GetError();
  if (err && *err) {
    SDL_ClearError();
    SDL_ShowOpenFileDialog(onImportFileDialogCallback, this, nullptr, filters, 2,
                           nullptr, true);
    SDL_PumpEvents();
    err = SDL_GetError();
  }
  if (err && *err) {
    LOG_ERROR("[SDL_Dialog] SDL_ShowOpenFileDialog failed to start: {}", err);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Import Dialog Error", err, m_window_system->getNativeWindow());
  } else {
    LOG_INFO("[SDL_Dialog] SDL_ShowOpenFileDialog successfully called");
  }
}

void SlintSystem::syncBrowserInlineRename() {
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    return;
  }
  if (services->content_browser->pendingInlineRenamePath() ==
      m_synced_inline_rename_path) {
    return;
  }
  // Apply on the next beginFrame so the context menu can finish closing before
  // rename fields change visibility (same-frame Skia render panicked in Slint).
  m_defer_inline_rename_sync = true;
}

void SlintSystem::flushBrowserInlineRenameToSlint() {
  const auto services = lockServices();
  if (!m_window_component || !services || !services->content_browser) {
    return;
  }
  ContentBrowserSystem& browser_system = *services->content_browser;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    const eastl::string& pending = browser_system.pendingInlineRenamePath();
    g_runtime_global_context.setInlineRenameActive(!pending.empty());
    if (pending == m_synced_inline_rename_path) {
      return;
    }
    m_synced_inline_rename_path = pending;
    m_window_component->operator->()->set_browser_inline_rename_path(
        slint::SharedString(pending.c_str()));
    if (pending.empty()) {
      m_window_component->operator->()->set_browser_inline_rename_buffer(
          slint::SharedString());
      return;
    }
    eastl::string display = browserEntryDisplayName(pending);
    eastl::string buffer = display;
    const ContentEntry* entry = browser_system.findEntry(pending);
    if (entry != nullptr && !entry->is_directory) {
      eastl::string suffix;
      splitBrowserFileName(display, buffer, suffix);
    }
    m_window_component->operator->()->set_browser_inline_rename_buffer(
        slint::SharedString(buffer.c_str()));
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::flushBrowserInlineRenameToSlint] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::flushBrowserInlineRenameToSlint] unknown exception");
  }
}

void SlintSystem::syncContentBrowser() {
  const auto services = lockServices();
  if (!m_window_component || !services || !services->content_browser) {
    return;
  }
  ContentBrowserSystem& browser_system = *services->content_browser;

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto tree_model = std::make_shared<slint::VectorModel<BrowserTreeRow>>();
    for (const ContentBrowserTreeRow& row : browser_system.treeRows()) {
      BrowserTreeRow slint_row{};
      slint_row.path = slint::SharedString(row.virtual_path.c_str());
      slint_row.name = slint::SharedString(row.display_name.c_str());
      slint_row.depth = row.depth;
      slint_row.is_dir = row.is_directory;
      slint_row.expanded = row.is_expanded;
      slint_row.has_children = row.has_children;
      tree_model->push_back(slint_row);
    }
    m_window_component->operator->()->set_browser_tree_rows(tree_model);

    // Replacing the grid model recreates every tile TextInput. Skip while a
    // rename is open so the field keeps focus and typed text.
    const bool renaming = !browser_system.pendingInlineRenamePath().empty();
    if (!renaming) {
      auto grid_model = std::make_shared<slint::VectorModel<BrowserGridRow>>();
      for (const ContentBrowserGridItem& item : browser_system.gridItems()) {
        BrowserGridRow slint_row{};
        slint_row.path = slint::SharedString(item.virtual_path.c_str());
        slint_row.name = slint::SharedString(item.display_name.c_str());
        slint_row.thumb = loadThumbnailImage(item.thumbnail_cache_path);
        slint_row.is_dir = item.is_directory;
        slint_row.is_scene = !item.is_directory &&
                             item.virtual_path.size() >= 12 &&
                             item.virtual_path.compare(
                                 item.virtual_path.size() - 12, 12,
                                 ".scene.asset") == 0;
        slint_row.selected = isBrowserGridPathSelected(item.virtual_path);
        slint_row.type_kind = static_cast<int>(item.type_kind);
        slint_row.type_label = slint::SharedString(item.type_label.c_str());
        slint_row.size_text = slint::SharedString(item.size_text.c_str());
        slint_row.date_text = slint::SharedString(item.date_text.c_str());
        grid_model->push_back(slint_row);
      }
      m_window_component->operator->()->set_browser_grid_rows(grid_model);
    }
    m_window_component->operator->()->set_browser_sort_column(
        static_cast<int>(browser_system.gridSortColumn()));
    m_window_component->operator->()->set_browser_sort_ascending(
        browser_system.gridSortAscending());

    // Path segments (breadcrumb).
    auto path_model =
        std::make_shared<slint::VectorModel<BrowserPathSegment>>();
    for (const ContentBrowserPathSegment& seg :
         browser_system.pathSegments()) {
      BrowserPathSegment slint_seg{};
      slint_seg.path = slint::SharedString(seg.virtual_path.c_str());
      slint_seg.name = slint::SharedString(seg.display_name.c_str());
      path_model->push_back(slint_seg);
    }
    m_window_component->operator->()->set_browser_path_segments(path_model);

    // Status text and selected folder.
    m_window_component->operator->()->set_browser_status_text(
        slint::SharedString(browser_system.statusText().c_str()));
    m_window_component->operator->()->set_browser_selected_folder_path(
        slint::SharedString(browser_system.selectedFolder().c_str()));

    const ContentBrowserDragController& drag = browser_system.dragController();
    m_window_component->operator->()->set_browser_drag_active(drag.isDragging());
    m_window_component->operator->()->set_browser_drag_source_path(
        slint::SharedString(drag.sourcePath().c_str()));
    m_window_component->operator->()->set_browser_drop_highlight_path(
        slint::SharedString(m_drop_highlight_path.c_str()));
    m_window_component->operator->()->set_browser_viewport_drop_active(
        m_viewport_drop_active);

    syncBrowserInlineRename();
    syncHistoryPanel();
    syncConsolePanel();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncContentBrowser] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncContentBrowser] unknown exception");
  }
}

BrowserLogicalRect SlintSystem::getBrowserLogicalRect() const {
  return m_cached_browser_logical_rect;
}

bool SlintSystem::isPointerOverViewport(float logical_x, float logical_y) const {
  return pointInRect(logical_x, logical_y, m_cached_viewport_logical_rect);
}

bool SlintSystem::isDockLayoutDragActive() const {
  return m_dock_manager.drag().isActive();
}

bool SlintSystem::isSplitterResizeInteractionActive() const {
  return m_splitter_resize_active || m_dock_manager.isAutoHideResizeActive();
}

void SlintSystem::cancelAutoHideHoverTimer() {
  m_auto_hide_hover_widget_id = k_invalid_dock_id;
  m_auto_hide_hover_deadline_ms = 0;
}

void SlintSystem::pollAutoHidePointerHover() {
  if (!testAutoHideFlag(m_dock_manager.autoHideConfig(),
                        DockAutoHideFlag::show_on_mouse_over)) {
    return;
  }
  if (!m_window_component || m_last_mouse_window_x < 0.0f) {
    return;
  }
  const slint::LogicalPosition logical =
      slintPointerPosition(m_window_system, m_last_mouse_window_x, m_last_mouse_window_y);
  const float local_x = logical.x - m_window_component->operator->()->get_docking_origin_x();
  const float local_y = logical.y - m_window_component->operator->()->get_docking_origin_y();
  const DockLayoutModel model = m_dock_manager.buildLayoutModel();

  DockId hovered_tab{k_invalid_dock_id};
  for (const DockAutoHideTabView& tab : model.auto_hide_tabs) {
    if (tab.rect.contains(glm::vec2{local_x, local_y})) {
      hovered_tab = tab.widget_id;
      break;
    }
  }

  DockRect overlay_hit{};
  const bool over_overlay =
      m_dock_manager.hitTestExpandedAutoHideOverlay(glm::vec2{local_x, local_y}, overlay_hit);

  if (hovered_tab != k_invalid_dock_id) {
    if (m_auto_hide_hover_widget_id != hovered_tab || !m_auto_hide_hover_expand) {
      m_auto_hide_hover_widget_id = hovered_tab;
      m_auto_hide_hover_expand = true;
      m_auto_hide_hover_deadline_ms =
          static_cast<uint64_t>(SDL_GetTicks()) + k_auto_hide_hover_delay_ms;
    }
    return;
  }

  if (over_overlay) {
    cancelAutoHideHoverTimer();
    return;
  }

  if (m_auto_hide_hover_widget_id != k_invalid_dock_id && m_auto_hide_hover_expand) {
    m_auto_hide_hover_expand = false;
    m_auto_hide_hover_deadline_ms =
        static_cast<uint64_t>(SDL_GetTicks()) + k_auto_hide_hover_delay_ms;
    return;
  }
  cancelAutoHideHoverTimer();
}

void SlintSystem::tickAutoHideHover() {
  pollAutoHidePointerHover();
  if (m_auto_hide_hover_widget_id == k_invalid_dock_id || m_auto_hide_hover_deadline_ms == 0) {
    return;
  }
  if (static_cast<uint64_t>(SDL_GetTicks()) < m_auto_hide_hover_deadline_ms) {
    return;
  }
  const DockId widget_id = m_auto_hide_hover_widget_id;
  cancelAutoHideHoverTimer();
  if (m_auto_hide_hover_expand) {
    m_dock_manager.expandAutoHide(widget_id);
  } else {
    m_dock_manager.collapseAutoHide(widget_id);
  }
  m_docking_model_dirty = true;
}

void SlintSystem::tickGlobalDockPointerPoll() {
  if (!m_window_system || !m_window_component) {
    return;
  }
  const bool drag_active = m_dock_manager.drag().isActive();
  const bool float_active = m_dock_manager.isFloatingInteractionActive();
  if (!drag_active && !float_active) {
    return;
  }

  float global_x = 0.0f;
  float global_y = 0.0f;
  const SDL_MouseButtonFlags buttons = SDL_GetGlobalMouseState(&global_x, &global_y);
  const bool left_down = (buttons & SDL_BUTTON_LMASK) != 0;

  const float origin_x = m_window_component->operator->()->get_docking_origin_x();
  const float origin_y = m_window_component->operator->()->get_docking_origin_y();
  const int screen_x = static_cast<int>(global_x + 0.5f);
  const int screen_y = static_cast<int>(global_y + 0.5f);
  const bool native_float_drag = m_dock_manager.nativeFloatingNodeForActiveDrag().has_value();
  const glm::vec2 dock =
      native_float_drag ? m_child_window_registry.screenToDockLocal(screen_x, screen_y, origin_x,
                                                                    origin_y)
                        : m_child_window_registry.pointerToDockLocal(screen_x, screen_y, origin_x,
                                                                     origin_y);

  if (drag_active) {
    if (m_dock_manager.dragNeedsGlobalPointerPoll()) {
      m_dock_manager.handleDragMove(dock);
      m_docking_model_dirty = true;
      if (!left_down) {
        const DockId hidden_float = m_hidden_native_float_during_drag;
        m_hidden_native_float_during_drag = k_invalid_dock_id;
        m_dock_manager.endDrag();
        m_docking_model_dirty = true;
        noteDockLayoutSettled();
        if (hidden_float != k_invalid_dock_id && m_dock_manager.findNode(hidden_float)) {
          m_floating_host.setFloatVisible(hidden_float, true);
        }
      }
    }
    return;
  }

  m_dock_manager.updateFloatingInteraction(dock);
  m_docking_model_dirty = true;
  if (!left_down) {
    m_dock_manager.endFloatingInteraction();
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  }
}

void SlintSystem::hideNativeFloatForActiveTabDrag() {
  if (const auto float_id = m_dock_manager.nativeFloatingNodeForActiveDrag()) {
    m_hidden_native_float_during_drag = *float_id;
    m_floating_host.setFloatVisible(*float_id, false);
  }
}

void SlintSystem::restoreHiddenNativeFloatAfterTabDrag() {
  const DockId hidden_id = m_hidden_native_float_during_drag;
  m_hidden_native_float_during_drag = k_invalid_dock_id;
  if (hidden_id == k_invalid_dock_id) {
    return;
  }
  if (m_dock_manager.findNode(hidden_id)) {
    m_floating_host.setFloatVisible(hidden_id, true);
  }
}

void SlintSystem::handleAutoHideOutsideClick(float logical_x, float logical_y) {
  if (!testAutoHideFlag(m_dock_manager.autoHideConfig(),
                        DockAutoHideFlag::close_on_outside_click)) {
    return;
  }
  if (!m_window_component) {
    return;
  }
  const float local_x = logical_x - m_window_component->operator->()->get_docking_origin_x();
  const float local_y = logical_y - m_window_component->operator->()->get_docking_origin_y();
  DockRect hit_rect{};
  if (m_dock_manager.hitTestExpandedAutoHideOverlay(glm::vec2{local_x, local_y}, hit_rect)) {
    return;
  }
  m_dock_manager.collapseAllAutoHide();
  m_docking_model_dirty = true;
}

bool SlintSystem::isEditorCameraInteracting() const {
  if (RenderSystem* render_system =
          g_runtime_global_context.m_render_system.get()) {
    if (IEditorViewportCamera* camera = render_system->editorViewportCamera()) {
      return camera->isViewportInteracting();
    }
  }
  return false;
}

bool SlintSystem::shouldDeferHeavyFrameWork() const {
  if (m_player_hud_mode || m_project_manager_mode) {
    return false;
  }
  if (m_window_system && m_window_system->getFocusMode()) {
    return false;
  }
  if (isEditorCameraInteracting()) {
    return false;
  }
  if (m_win32_size_modal || m_resize_cooldown_frames > 0 ||
      m_layout_cooldown_frames > 0) {
    return true;
  }
  return false;
}

bool SlintSystem::shouldSuppressSlintPointerForViewportCamera(
    const SDL_Event& event) const {
  if (event.type != SDL_EVENT_MOUSE_MOTION &&
      event.type != SDL_EVENT_MOUSE_BUTTON_DOWN &&
      event.type != SDL_EVENT_MOUSE_BUTTON_UP) {
    return false;
  }
  if (m_window_system && m_window_system->getFocusMode()) {
    return true;
  }
  if (isEditorCameraInteracting()) {
    return true;
  }
  if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      (event.button.button == SDL_BUTTON_RIGHT ||
       event.button.button == SDL_BUTTON_MIDDLE) &&
      shouldRouteMouseToInputLayers(event)) {
    return true;
  }
  return false;
}

bool SlintSystem::isPointerOverDockSplitter(float logical_x,
                                            float logical_y) const {
  constexpr float k_splitter_hit_thickness = 7.0f;
  for (const CachedDockSplitterRect& s : m_cached_splitter_logical_rects) {
    const float pad_x =
        s.vertical
            ? std::max(0.0f, (k_splitter_hit_thickness - s.width) * 0.5f)
            : 0.0f;
    const float pad_y =
        s.vertical
            ? 0.0f
            : std::max(0.0f, (k_splitter_hit_thickness - s.height) * 0.5f);
    if (logical_x >= s.x - pad_x && logical_x < s.x + s.width + pad_x &&
        logical_y >= s.y - pad_y && logical_y < s.y + s.height + pad_y) {
      return true;
    }
  }
  return false;
}

bool SlintSystem::isPointerOverRenderGraphPanel(float logical_x,
                                                float logical_y) const {
  if (!m_docking_has_render_graph) {
    return false;
  }
  const ViewportLogicalRect& r = m_cached_rg_logical_rect;
  return logical_x >= static_cast<float>(r.x) &&
         logical_x < static_cast<float>(r.x) + static_cast<float>(r.width) &&
         logical_y >= static_cast<float>(r.y) &&
         logical_y < static_cast<float>(r.y) + static_cast<float>(r.height);
}

bool SlintSystem::shouldRouteMouseToInputLayers(const SDL_Event& event) const {
  // Block input layers (camera orbit etc.) while a modal dialog is open.
  if (m_window_component &&
      (m_window_component->operator->()->get_import_mesh_dialog_visible() ||
       m_window_component->operator->()->get_play_dirty_dialog_visible())) {
    return false;
  }
  if (isPiercingMenuVisible()) {
    return false;
  }
  if (!m_docking_has_viewport) {
    return false;
  }
  // Editor camera: RMB camera-pivot orbit, MMB origin orbit, Shift+MMB pan.
  // Keep routing motion even if the cursor leaves the
  // viewport tile. Do not wait for hide-cursor focus mode (that starts in onUpdate).
  if (m_window_system && m_window_system->getFocusMode()) {
    return true;
  }
  if (isEditorCameraInteracting()) {
    return true;
  }
  float px = m_last_mouse_window_x;
  float py = m_last_mouse_window_y;
  if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
      event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    px = static_cast<float>(event.button.x);
    py = static_cast<float>(event.button.y);
  }
  const eastl::array<float, 2> logical =
      mapWindowPointerToLogical(m_window_system, px, py);
  if (probeCameraPreviewPanelAtLogical(logical[0], logical[1])) {
    return false;
  }
  if (isPointerOverDockSplitter(logical[0], logical[1])) {
    return false;
  }
  const ViewportLogicalRect& vp = m_cached_viewport_logical_rect;
  const float vp_right = static_cast<float>(vp.x) + static_cast<float>(vp.width);
  const float vp_bottom = static_cast<float>(vp.y) + static_cast<float>(vp.height);
  return logical[0] >= static_cast<float>(vp.x) && logical[0] < vp_right &&
         logical[1] >= static_cast<float>(vp.y) && logical[1] < vp_bottom;
}

bool SlintSystem::probeProjectionButtonAtLogical(float logical_x,
                                                float logical_y) const {
  if (m_window_component &&
      m_window_component->operator->()->get_view_menu_visible()) {
    return false;
  }
  // Hit-test must match ViewportProjectionToggle.slint (Slint layout), not the
  // chrome-expanded cache used for Vulkan render target sizing (G79).
  float vp_x = 0.0f;
  float vp_y = 0.0f;
  float vp_w = 0.0f;
  float vp_h = 0.0f;
  if (m_window_component) {
    const auto& ui = *m_window_component;
    vp_w = ui->get_viewport_width();
    vp_h = ui->get_viewport_height();
    if (vp_w > 0.0f && vp_h > 0.0f) {
      vp_x = ui->get_viewport_origin_x();
      vp_y = ui->get_viewport_origin_y();
    }
  }
  if (vp_w <= 0.0f || vp_h <= 0.0f) {
    vp_x = static_cast<float>(m_cached_viewport_logical_rect.x);
    vp_y = static_cast<float>(m_cached_viewport_logical_rect.y);
    vp_w = static_cast<float>(m_cached_viewport_logical_rect.width);
    vp_h = static_cast<float>(m_cached_viewport_logical_rect.height);
  }
  if (vp_w <= 0.0f || vp_h <= 0.0f) {
    return false;
  }

  if (hitProjectionToggleAtWindowLogical(logical_x, logical_y, vp_x, vp_y, vp_w, vp_h)) {
    return true;
  }

  const uint32_t vp_w_u = static_cast<uint32_t>(vp_w);
  const uint32_t vp_h_u = static_cast<uint32_t>(vp_h);
  if (logical_x >= vp_x && logical_y >= vp_y && logical_x < vp_x + vp_w &&
      logical_y < vp_y + vp_h) {
    const float local_x = logical_x - vp_x;
    const float local_y = logical_y - vp_y;
    if (hitTestProjectionButtonViewportLocal(local_x, local_y, vp_w_u, vp_h_u)) {
      return true;
    }
    if (hitViewportTopRightChromeLocal(local_x, local_y, vp_w, vp_h)) {
      return true;
    }
  }
  return false;
}

bool SlintSystem::probeCameraPreviewPanelAtLogical(float logical_x,
                                                   float logical_y) const {
  if (!m_camera_preview_visible) {
    return false;
  }
  const ViewportLogicalRect& vp = m_cached_viewport_logical_rect;
  if (vp.width == 0u || vp.height == 0u) {
    return false;
  }
  const float local_x = logical_x - static_cast<float>(vp.x);
  const float local_y = logical_y - static_cast<float>(vp.y);
  const auto& panel = m_camera_preview_panel_rect;
  if (panel.width == 0u || panel.height == 0u) {
    return false;
  }
  return hitCameraPreviewPanelLocal(
      local_x, local_y, static_cast<float>(panel.x), static_cast<float>(panel.y),
      static_cast<float>(panel.width), static_cast<float>(panel.height));
}

bool SlintSystem::probeCameraPreviewPanelAtWindow(float window_x,
                                                  float window_y) const {
  if (!m_window_system) {
    return false;
  }
  const SlintPointerCoords ptr =
      mapWindowPointerToSlint(m_window_system, window_x, window_y);
  return probeCameraPreviewPanelAtLogical(ptr.x, ptr.y);
}

bool SlintSystem::probeProjectionButtonAtWindow(float window_x,
                                                 float window_y) const {
  if (!m_window_system) {
    return false;
  }
  const SlintPointerCoords ptr =
      mapWindowPointerToSlint(m_window_system, window_x, window_y);
  return probeProjectionButtonAtLogical(ptr.x, ptr.y);
}

bool SlintSystem::applyViewportProjection(bool is_perspective, const char* source) {
  const auto services = lockServices();
  if (!services || !services->render_system) {
    return false;
  }
  IEditorViewportCamera* camera =
      services->render_system->editorViewportCamera();
  if (camera == nullptr) {
    return false;
  }

  const ProjectionMode mode =
      is_perspective ? ProjectionMode::perspective
                     : ProjectionMode::orthographic;
  if (camera->getProjectionMode() != mode) {
    camera->setProjectionMode(mode);
  }
  syncViewportProjectionMode(is_perspective);

  LOG_INFO("[SlintSystem] viewport projection -> {} ({})",
           is_perspective ? "perspective" : "orthographic",
           source != nullptr ? source : "unknown");

  return true;
}

void SlintSystem::requestViewportProjectionToggle(const char* source) {
  if (m_projection_toggle_consumed_this_frame) {
    return;
  }
  const auto services = lockServices();
  if (!services || !services->render_system || !m_window_component) {
    return;
  }
  IEditorViewportCamera* camera =
      services->render_system->editorViewportCamera();
  if (camera == nullptr) {
    return;
  }
  const bool is_perspective =
      camera->getProjectionMode() == ProjectionMode::perspective;
  const bool next_perspective = !is_perspective;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_window_component->operator->()->set_viewport_is_perspective(next_perspective);
  } catch (...) {
    // Slint property update failed; still apply the camera change.
  }
  applyViewportProjection(next_perspective, source != nullptr ? source : "engine");
  m_projection_toggle_consumed_this_frame = true;
}

bool SlintSystem::tryToggleProjectionAtWindow(float window_x, float window_y) {
  cacheViewportLogicalRectOnly();
  if (probeProjectionButtonAtWindow(window_x, window_y)) {
    requestViewportProjectionToggle("render_mouse_press");
    return true;
  }

  return false;
}

void SlintSystem::finishContentBrowserDrag(float logical_x, float logical_y) {
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    return;
  }

  ContentBrowserSystem& browser_system = *services->content_browser;
  ContentBrowserDragController& drag = browser_system.dragController();
  if (!drag.isDragging()) {
    return;
  }

  const eastl::string source = drag.sourcePath();
  drag.endPress();

  if (g_runtime_global_context.m_placement_preview) {
    g_runtime_global_context.m_placement_preview->clear();
  }
  clearContentBrowserDragCursor();

  if (!source.empty()) {
    if (isPointerOverViewport(logical_x, logical_y) &&
        services->editor_scene_edit) {
      const bool source_is_folder = !source.empty() && source.back() == '/';
      if (!source_is_folder) {
        const SpawnAssetResult spawn_result =
            services->editor_scene_edit->spawnAssetAtWindowPosition(
                source, logical_x, logical_y);
        if (spawn_result.success && services->render_system && services->scene) {
          syncSceneToRender(services->render_system.get(),
                            services->scene->getActiveInstance());
          refreshEditorScenePanels();
        }
      }
    } else if (!m_drop_highlight_path.empty()) {
      eastl::string original_parent = source;
      if (!original_parent.empty() && original_parent.back() == '/') {
        original_parent.pop_back();
      }
      const size_t slash = original_parent.find_last_of('/');
      if (slash != eastl::string::npos) {
        original_parent = original_parent.substr(0, slash + 1);
      } else {
        original_parent.clear();
      }
      const bool is_directory = !source.empty() && source.back() == '/';
      if (browser_system.canReparentEntry(source, m_drop_highlight_path) &&
          browser_system.reparentEntry(source, m_drop_highlight_path)) {
        pushGlobalCommand(makeReparentEntryCommand(
            &browser_system, source, m_drop_highlight_path, original_parent,
            is_directory));
      }
    }
  }

  m_drop_highlight_path.clear();
  m_viewport_drop_active = false;
  drag.reset();
  syncContentBrowser();
  if (services->render_system) {
    services->render_system->requestViewportRedraw();
  }
}

void SlintSystem::finishContentBrowserDragAtCursor() {
  const WindowClientMouseState mouse =
      queryWindowClientMouseState(m_window_system);
  const SlintPointerCoords pointer =
      mapWindowPointerToSlint(m_window_system, mouse.x, mouse.y);
  finishContentBrowserDrag(pointer.x, pointer.y);
}

void SlintSystem::updateContentBrowserDragSessionAtCursor() {
  const WindowClientMouseState mouse =
      queryWindowClientMouseState(m_window_system);
  const SlintPointerCoords pointer =
      mapWindowPointerToSlint(m_window_system, mouse.x, mouse.y);
  updateContentBrowserDragSession(pointer.x, pointer.y);
}

void SlintSystem::applyContentBrowserDragCursor(int kind) {
  if (m_window_system == nullptr) {
    return;
  }
  if (m_browser_drag_cursor_active && m_browser_drag_cursor_kind == kind) {
    return;
  }

  SDL_SystemCursor sdl_cursor = SDL_SYSTEM_CURSOR_DEFAULT;
  switch (static_cast<ContentBrowserDragCursorKind>(kind)) {
    case ContentBrowserDragCursorKind::pointer:
      sdl_cursor = SDL_SYSTEM_CURSOR_POINTER;
      break;
    case ContentBrowserDragCursorKind::move:
      sdl_cursor = SDL_SYSTEM_CURSOR_MOVE;
      break;
    case ContentBrowserDragCursorKind::not_allowed:
      sdl_cursor = SDL_SYSTEM_CURSOR_NOT_ALLOWED;
      break;
    case ContentBrowserDragCursorKind::default_arrow:
    default:
      sdl_cursor = SDL_SYSTEM_CURSOR_DEFAULT;
      break;
  }
  m_window_system->setSystemCursor(sdl_cursor);
  m_browser_drag_cursor_active = true;
  m_browser_drag_cursor_kind = kind;
}

void SlintSystem::clearContentBrowserDragCursor() {
  if (!m_browser_drag_cursor_active) {
    return;
  }
  if (m_window_system != nullptr) {
    m_window_system->clearSystemCursor();
  }
  m_browser_drag_cursor_active = false;
  m_browser_drag_cursor_kind = -1;
}

void SlintSystem::updateContentBrowserDragSession(float logical_x,
                                                  float logical_y) {
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    return;
  }

  ContentBrowserDragController& drag =
      services->content_browser->dragController();
  PlacementPreviewController* preview =
      g_runtime_global_context.m_placement_preview.get();

  if (!drag.isDragging()) {
    if (preview != nullptr && preview->isVisible()) {
      preview->clear();
      if (services->render_system) {
        services->render_system->requestViewportRedraw();
      }
    }
    clearContentBrowserDragCursor();
    return;
  }

  const bool over_viewport = isPointerOverViewport(logical_x, logical_y);
  const ContentBrowserDropKind kind = classifyContentBrowserDrop(drag.sourcePath());
  const bool over_folder = !over_viewport && !m_drop_highlight_path.empty();
  const bool legal_folder_drop =
      over_folder &&
      services->content_browser->canReparentEntry(drag.sourcePath(),
                                                 m_drop_highlight_path);

  if (preview != nullptr) {
    const bool was_visible = preview->isVisible();
    preview->setSourcePath(drag.sourcePath());
    preview->setPointerOverViewport(over_viewport);
    if (over_viewport && kind == ContentBrowserDropKind::mesh) {
      preview->setGroundPosition(groundPlacementFromWindow(logical_x, logical_y));
      if (g_runtime_global_context.m_asset_manager) {
        preview->ensureLoaded(*g_runtime_global_context.m_asset_manager);
      }
    }
    if (preview->isVisible() || was_visible) {
      if (services->render_system) {
        services->render_system->requestViewportRedraw();
      }
    }
  }

  applyContentBrowserDragCursor(static_cast<int>(
      resolveContentBrowserDragCursor(true, over_viewport, legal_folder_drop,
                                      kind)));
}

void SlintSystem::cancelContentBrowserDrag() {
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    return;
  }

  ContentBrowserDragController& drag =
      services->content_browser->dragController();
  const bool was_dragging = drag.isDragging();
  drag.reset();
  if (g_runtime_global_context.m_placement_preview) {
    g_runtime_global_context.m_placement_preview->clear();
  }
  m_drop_highlight_path.clear();
  m_viewport_drop_active = false;
  clearContentBrowserDragCursor();
  if (was_dragging) {
    syncContentBrowser();
    if (services->render_system) {
      services->render_system->requestViewportRedraw();
    }
  }
}

BrowserLogicalRect SlintSystem::getHierarchyLogicalRect() const {
  return m_cached_hierarchy_logical_rect;
}

bool SlintSystem::isContentBrowserDragActive() const {
  const auto services = lockServices();
  if (!services || !services->content_browser) {
    return false;
  }
  return services->content_browser->dragController().isDragging();
}

void SlintSystem::clearContentBrowserSlintClickFlag() {
  m_tree_folder_handled_by_slint = false;
}

void SlintSystem::beginContentBrowserInputFrame() {
  m_tree_folder_handled_by_slint = false;
  m_hierarchy_handled_by_slint = false;
}

void SlintSystem::requestContentBrowserButtonRefresh() {
  m_content_browser_button_refresh = true;
}

bool SlintSystem::consumeContentBrowserButtonRefresh() {
  const bool pending = m_content_browser_button_refresh;
  m_content_browser_button_refresh = false;
  return pending;
}

void SlintSystem::clearHierarchySlintClickFlag() {
  m_hierarchy_handled_by_slint = false;
}

void SlintSystem::tickProjectionTogglePointerPoll() {
  if (!m_window_system || !m_window_component) {
    return;
  }
  if (isDockLayoutDragActive() || isSplitterResizeInteractionActive()) {
    return;
  }

  const WindowClientMouseState mouse =
      queryWindowClientMouseState(m_window_system);
  cacheViewportLogicalRectOnly();
  const SlintPointerCoords ptr =
      mapWindowPointerToSlint(m_window_system, mouse.x, mouse.y);
  // Use only the precise hit-test that matches the Slint TouchArea bounds.
  // No generous viewport-quadrant fallback.
  const bool chrome_hit = probeProjectionButtonAtLogical(ptr.x, ptr.y);

  const bool was_down = m_left_mouse_down_prev;
  const bool pressed_edge = mouse.left_down && !was_down;

  if (pressed_edge) {
    if (chrome_hit && m_projection_toggle_sdl_frame != m_frame_counter &&
        (m_frame_counter == 0 || m_projection_toggle_sdl_frame != m_frame_counter - 1)) {
      // SDL did NOT already handle this press — fire as fallback.
      requestViewportProjectionToggle("chrome_win32_poll_press");
    }
  }

  // Win32 poll must track button state even when Skia never delivers SDL mouse-up.
  m_left_mouse_down_prev = mouse.left_down;
}

void SlintSystem::tickContentBrowserTreePointerPoll() {
  if (!m_window_system || !m_window_component) {
    return;
  }

  if (const auto services = lockServices();
      !services || !services->content_browser) {
    const WindowClientMouseState mouse =
        queryWindowClientMouseState(m_window_system);
    m_left_mouse_down_prev = mouse.left_down;
    return;
  }

  const WindowClientMouseState mouse =
      queryWindowClientMouseState(m_window_system);
  const SlintPointerCoords pointer =
      mapWindowPointerToSlint(m_window_system, mouse.x, mouse.y);

  if (mouse.left_down && !m_left_mouse_down_prev) {
    cacheLayoutRects();
    if (!m_hierarchy_handled_by_slint) {
      trySelectHierarchyEntity(pointer.x, pointer.y);
    }
    if (!m_tree_folder_handled_by_slint) {
      trySelectContentBrowserTreeFolder(pointer.x, pointer.y);
    }
  }

  m_left_mouse_down_prev = mouse.left_down;
}

void SlintSystem::tickHierarchyPointerPoll() {
  (void)0;
}

bool SlintSystem::trySelectHierarchyEntity(float window_x, float window_y) {
  const auto services = lockServices();
  if (!m_window_system || !m_window_component || !services ||
      !services->hierarchy || !services->selection) {
    return false;
  }

  if (m_hierarchy_handled_by_slint) {
    return false;
  }

  if (m_window_component) {
    const MainEditorWindow& ui = *m_window_component->operator->();
    m_cached_hierarchy_logical_rect.x =
        static_cast<int32_t>(ui.get_hierarchy_origin_x());
    m_cached_hierarchy_logical_rect.y =
        static_cast<int32_t>(ui.get_hierarchy_origin_y());
    const float hierarchy_w = ui.get_hierarchy_width();
    const float hierarchy_h = ui.get_hierarchy_height();
    m_cached_hierarchy_logical_rect.width =
        hierarchy_w > 0.0f ? static_cast<uint32_t>(hierarchy_w) : 0u;
    m_cached_hierarchy_logical_rect.height =
        hierarchy_h > 0.0f ? static_cast<uint32_t>(hierarchy_h) : 0u;
  }

  HierarchySystem& hierarchy = *services->hierarchy;
  EditorSelectionSystem& selection = *services->selection;

  const int32_t hierarchy_origin_x = m_cached_hierarchy_logical_rect.x;
  const int32_t tree_origin_y =
      m_window_component
          ? resolveHierarchyTreeOriginY(*m_window_component->operator->())
          : m_cached_hierarchy_logical_rect.y + 36;

  constexpr float k_row_pitch = 22.0f;
  const bool selected = hierarchy.selectEntityAt(
      window_x, window_y, hierarchy_origin_x, tree_origin_y,
      static_cast<float>(m_cached_hierarchy_logical_rect.width),
      static_cast<float>(m_cached_hierarchy_logical_rect.height), k_row_pitch,
      selection);
  if (selected) {
    m_hierarchy_handled_by_slint = true;
    clearAssetInspectorSelection();
    syncInspectorFromSelection();
    syncHierarchy();
  }
  return selected;
}

bool SlintSystem::trySelectContentBrowserTreeFolder(float window_x,
                                                    float window_y) {
  const auto services = lockServices();
  if (!m_window_system || !m_window_component || !services ||
      !services->content_browser) {
    return false;
  }

  if (m_tree_folder_handled_by_slint) {
    return false;
  }

  ContentBrowserSystem& browser_system = *services->content_browser;
  if (browser_system.dragController().isDragging()) {
    return false;
  }

  if (m_window_component) {
    m_cached_browser_logical_rect =
        readBrowserRectFromUi(*m_window_component->operator->());
  }

  const MainEditorWindow& ui = *m_window_component->operator->();
  const int32_t browser_origin_x = static_cast<int32_t>(ui.get_browser_origin_x());
  const BrowserLogicalRect browser_rect = readBrowserRectFromUi(ui);
  const int32_t tree_origin_y = resolveContentBrowserTreeOriginY(ui);
  constexpr float k_tree_row_pitch_px = 24.0f;
  const float tree_panel_height =
      static_cast<float>(ui.get_browser_tree_panel_height());
  const float tree_panel_width =
      static_cast<float>(ui.get_browser_tree_panel_width());
  if (tree_panel_height <= 0.0f || tree_panel_width <= 0.0f) {
    return false;
  }
  const bool in_browser_x =
      window_x >= static_cast<float>(browser_origin_x) &&
      window_x <
          static_cast<float>(browser_origin_x) + tree_panel_width;
  const bool in_tree_band =
      in_browser_x && window_y >= static_cast<float>(tree_origin_y) &&
      window_y < static_cast<float>(tree_origin_y) + tree_panel_height;
  if (!in_tree_band) {
    return false;
  }

  const eastl::string folder = browser_system.hitTestFolderAt(
      window_x, window_y, tree_origin_y, k_tree_row_pitch_px);
  if (folder.empty()) {
    return false;
  }

  m_tree_folder_handled_by_slint = true;

  browser_system.setSelectedFolder(folder);
  syncContentBrowser();
  return true;
}

void SlintSystem::syncWindowChromeSize(int override_logical_w,
                                       int override_logical_h) {
  // Player HUD has no editor MainEditorWindow; still must size the Slint root
  // to the HWND or the viewport Image stays at preferred 1280x720 in a corner.
  if ((!m_window_component && !m_player_hud_component && !hasDynamicHud()) ||
      !m_window_system || !m_window_adapter) {
    return;
  }

  m_window_system->refreshClientPixelSizeFromHwnd();

  const eastl::array<int, 2> sdl_win = m_window_system->getWindowSize();
  const eastl::array<int, 2> logical_win = m_window_system->getLogicalWindowSize();
  const eastl::array<int, 2> px = m_window_system->getDrawableSize();
  const float scale = queryWindowScaleFactor(m_window_system);
  const int derived_logical_w =
      scale > 0.0f ? static_cast<int>(static_cast<float>(px[0]) / scale + 0.5f) : logical_win[0];
  const int derived_logical_h =
      scale > 0.0f ? static_cast<int>(static_cast<float>(px[1]) / scale + 0.5f)
                     : logical_win[1];
  const int reconciled_w = eastl::max(logical_win[0], derived_logical_w);
  const int reconciled_h = eastl::max(logical_win[1], derived_logical_h);
  const int logical_w = override_logical_w > 0
                            ? eastl::max(override_logical_w, reconciled_w)
                            : reconciled_w;
  const int logical_h = override_logical_h > 0
                            ? eastl::max(override_logical_h, reconciled_h)
                            : reconciled_h;

  const bool size_changed =
      g_chrome_prev_logical_w == 0 || logical_w != g_chrome_prev_logical_w ||
      logical_h != g_chrome_prev_logical_h;
  const bool px_changed =
      g_chrome_prev_px_w == 0 || px[0] != g_chrome_prev_px_w ||
      px[1] != g_chrome_prev_px_h;
  const bool scale_changed =
      g_chrome_prev_scale <= 0.0f || std::fabs(scale - g_chrome_prev_scale) > 0.01f;
  const bool force_resync =
      m_layout_resync_frames > 0 && (size_changed || px_changed || scale_changed);
  if (!size_changed && !px_changed && !scale_changed && !force_resync &&
      m_maximize_layout_frames == 0) {
    return;
  }

  if (g_chrome_prev_logical_w > 0 &&
      (std::abs(logical_w - g_chrome_prev_logical_w) > 48 ||
       std::abs(logical_h - g_chrome_prev_logical_h) > 48)) {
    m_force_window_commit = true;
    m_layout_resync_frames = k_layout_resync_frames;
  }
  if (g_chrome_prev_px_w > 0 &&
      (std::abs(px[0] - g_chrome_prev_px_w) > 48 ||
       std::abs(px[1] - g_chrome_prev_px_h) > 48)) {
    m_force_window_commit = true;
    m_layout_resync_frames = k_layout_resync_frames;
  }
  g_chrome_prev_logical_w = logical_w;
  g_chrome_prev_logical_h = logical_h;
  g_chrome_prev_px_w = px[0];
  g_chrome_prev_px_h = px[1];
  g_chrome_prev_scale = scale;

  m_window_adapter->pollDrawableSize();
  m_window_adapter->applyWindowLayoutNow(logical_w, logical_h);
  m_window_adapter->request_redraw();
}

void SlintSystem::cacheLayoutRects() {
  if (m_window_component) {
    const uint32_t vp_w = m_cached_viewport_logical_rect.width;
    const uint32_t vp_h = m_cached_viewport_logical_rect.height;

    const bool viewport_changed =
        m_last_viewport_w != 0 &&
        (vp_w != m_last_viewport_w || vp_h != m_last_viewport_h);
    if (viewport_changed) {
      m_layout_cooldown_frames = k_layout_cooldown_frames;
      m_pending_viewport_invalidate = true;
    }
    m_last_viewport_w = vp_w;
    m_last_viewport_h = vp_h;
    if (!viewport_changed && m_layout_cooldown_frames > 0) {
      --m_layout_cooldown_frames;
    }
  } else {
    m_cached_viewport_logical_rect = {};
    m_cached_browser_logical_rect = {};
    m_cached_hierarchy_logical_rect = {};
  }
}

void SlintSystem::cacheViewportLogicalRectOnly() {
  // Keep chrome expansion in sync during defer_heavy (splitter drag) frames too.
  cacheLayoutRects();
}

void SlintSystem::refreshBrowserRectCache() {
  if (!m_window_component) {
    return;
  }
  m_cached_browser_logical_rect =
      readBrowserRectFromUi(*m_window_component->operator->());
}

void SlintSystem::notifyWindowResizeActivity() {
  m_resize_cooldown_frames = k_resize_cooldown_frames;
}

bool SlintSystem::shouldSkipSkiaPresentDuringDefer() const {
  // Only skip present during live Win32 border drag (OS stretches the last frame).
  // Maximize/restore must still composite so the new layout is visible immediately.
  return m_win32_size_modal;
}

void SlintSystem::notifyWin32ClientAreaChanged(uintptr_t wm_size_param, int client_w,
                                               int client_h) {
  resetChromeSizeCache();
  m_layout_resync_frames = k_layout_resync_frames;
  m_force_window_commit = true;
  m_window_resize_active = true;
  // WM_SIZE (maximize/restore) is instantaneous — do not arm resize cooldown; that
  // defers Skia present and leaves the UI drawn at the old size in a larger HWND.
  m_resize_cooldown_frames = 0;
#if defined(_WIN32)
  // WM_SIZE wParam == SIZE_MAXIMIZED (2) — avoid including windows.h in this TU.
  if (wm_size_param == 2u) {
    m_maximize_layout_frames = k_maximize_layout_frames;
  }
#endif
  try {
    if (m_window_system) {
      if (client_w > 0 && client_h > 0) {
        m_window_system->notifyClientPixelSize(client_w, client_h);
      } else {
        m_window_system->refreshClientPixelSizeFromHwnd();
      }
    }
    if (m_window_adapter) {
      m_window_adapter->pollDrawableSize();
    }
    if (m_slint_dispatch_depth == 0) {
      syncWindowChromeSize();
      slint::platform::update_timers_and_animations();
      if (m_window_adapter) {
        m_window_adapter->request_redraw();
      }
      cacheLayoutRects();
    } else {
      m_pending_win32_chrome_sync = true;
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::notifyWin32ClientAreaChanged] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::notifyWin32ClientAreaChanged] unknown exception");
  }
  applyPendingViewportInvalidate();
}

void SlintSystem::noteWin32SizingTick() {
  notifyWindowResizeActivity();
  try {
    if (m_window_adapter) {
      m_window_adapter->pollDrawableSize();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::noteWin32SizingTick] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::noteWin32SizingTick] unknown exception");
  }
}

void SlintSystem::clearDeferAfterWindowResize() {
  m_resize_cooldown_frames = 0;
  m_layout_cooldown_frames = 0;
  m_window_resize_active = false;
}

void SlintSystem::finishLiveResizeModal() {
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    slint::platform::update_timers_and_animations();
    resetChromeSizeCache();
    if (m_window_adapter) {
      m_window_adapter->pollDrawableSize();
      m_window_adapter->commitWindowSize(true);
    }
    syncWindowChromeSize();
    cacheLayoutRects();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::finishLiveResizeModal] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::finishLiveResizeModal] unknown exception");
  }
  applyPendingViewportInvalidate();
}



void SlintSystem::processCoalescedSdlMouseMotion() {
  if (!m_pending_sdl_mouse_motion) {
    return;
  }
  m_pending_sdl_mouse_motion = false;
  m_sdl_motion_events_coalesced = 0;

  if (m_window_system && m_window_system->getFocusMode()) {
    return;
  }
  if (isEditorCameraInteracting()) {
    return;
  }

  if (m_window_resize_active || !m_window_adapter || !m_window_component) {
    return;
  }

  const float window_x = m_last_mouse_window_x;
  const float window_y = m_last_mouse_window_y;

  const auto drag_services = lockServices();
  if (!isDockLayoutDragActive() && drag_services && drag_services->content_browser &&
      drag_services->content_browser->dragController().isDragging()) {
    ContentBrowserSystem& browser_system = *drag_services->content_browser;
    const slint::LogicalPosition logical_pos =
        slintPointerPosition(m_window_system, window_x, window_y);

    if (isPointerOverViewport(logical_pos.x, logical_pos.y)) {
      if (!m_drop_highlight_path.empty() || !m_viewport_drop_active) {
        m_drop_highlight_path.clear();
        m_viewport_drop_active = true;
        m_pending_content_browser_sync = true;
      }
    } else {
      if (m_viewport_drop_active) {
        m_viewport_drop_active = false;
        m_pending_content_browser_sync = true;
      }
      const int32_t tree_origin_y =
          resolveContentBrowserTreeOriginY(*m_window_component->operator->());
      const eastl::string new_highlight = browser_system.hitTestFolderAt(
          logical_pos.x, logical_pos.y, tree_origin_y, 24.0f);
      if (new_highlight != m_drop_highlight_path) {
        m_drop_highlight_path = new_highlight;
        m_pending_content_browser_sync = true;
      }
    }
    updateContentBrowserDragSession(logical_pos.x, logical_pos.y);
    return;
  }

  m_pending_pointer_x = window_x;
  m_pending_pointer_y = window_y;
  m_pending_pointer_move = true;
  ++m_coalesced_pointer_moves;
}

void SlintSystem::flushPendingPointerMove() {
  if (!m_pending_pointer_move || !m_window_adapter || !m_window_system) {
    return;
  }
  if (m_window_system->getFocusMode() || isEditorCameraInteracting()) {
    m_pending_pointer_move = false;
    m_coalesced_pointer_moves = 0;
    return;
  }
  m_pending_pointer_move = false;
  m_coalesced_pointer_moves = 0;
  slint::Window& window = m_window_adapter->window();
  window.dispatch_pointer_move_event(
      slintPointerPosition(m_window_system, m_pending_pointer_x, m_pending_pointer_y));
}

bool SlintSystem::shouldPresentSkiaFrame() const {
  if (!m_window_adapter) {
    return false;
  }
  if (m_pending_dock_layout_present) {
    return true;
  }
  if (m_pending_full_skia_refresh) {
    return true;
  }
  if (m_window_adapter->needsRedraw()) {
    return true;
  }
  // Viewport VkImage rebind / upload requests a composite.
  return m_viewport_frame_ready;
}

void SlintSystem::compositeEditorFrame() {
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    if (m_window_adapter) {
      m_window_adapter->compositeFrame();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::compositeEditorFrame] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::compositeEditorFrame] unknown exception");
  }
}

void SlintSystem::seedDockingWorkspace() {
  bool restored = false;
  if (editorSessionRestoreEnabled()) {
    if (FileSystem* file_system = g_runtime_global_context.m_file_system.get()) {
      EditorSessionRestoreRecord record;
      if (loadProjectEditorSessionRestore(*file_system, record) && record.has_dock) {
        restored = m_dock_manager.applyLayoutSnapshot(record.dock);
      }
    }
  }
  if (!restored) {
    m_dock_manager.clearWorkspace();
  }
  m_dock_manager.injectMissingDefaultPanels();
  loadExternalPanel();
  m_docking_model_dirty = true;
}

void SlintSystem::publishExternalPanelImage() {
  if (m_window_component) {
    MainEditorWindow& ui = **m_window_component;
    ui.set_external_panel_error(slint::SharedString(m_external_panel_error.c_str()));
    ui.set_external_panel_has_image(m_external_panel_has_image);
    if (m_external_panel_has_image) {
      ui.set_external_panel_image(m_external_panel_image);
    }
  }
  m_floating_host.publishExternalPanel(m_external_panel_has_image, m_external_panel_image,
                                        m_external_panel_error);
}

void SlintSystem::noteDockLayoutSettled() {
  persistEditorSessionDockLayout(m_dock_manager);
}

void SlintSystem::armOffscreenWindowAdapter(
    std::unique_ptr<slint::platform::WindowAdapter>& pending) {
  if (g_slint_platform_instance != nullptr) {
    g_slint_platform_instance->armOffscreen(&pending);
  }
}

void SlintSystem::clearOffscreenWindowAdapter() {
  if (g_slint_platform_instance != nullptr) {
    g_slint_platform_instance->armOffscreen(nullptr);
  }
}

void SlintSystem::publishSlintPreviewToFloating(
    const std::shared_ptr<slint::Model<slint::SharedString>>& files, int selected_index,
    const slint::Image& image, bool has_image, bool push_image,
    const slint::SharedString& error_text, const slint::SharedString& status_text,
    const std::shared_ptr<slint::Model<SlintDesignRow>>& hierarchy, int node,
    const slint::SharedString& node_label,
    const std::shared_ptr<slint::Model<SlintLengthRow>>& lengths,
    const std::shared_ptr<slint::Model<slint::SharedString>>& library, bool dirty, bool switch_ask,
    const UiGenerated::SlintDesignerInspectorPanelViewModel& inspector_vm,
    std::uint64_t generation) {
  m_floating_host.applySlintPreview(files, selected_index, image, has_image, push_image, error_text,
                                    status_text, hierarchy, node, node_label, lengths, library,
                                    dirty, switch_ask, inspector_vm, generation);
}

bool SlintSystem::slintPreviewDockIsActive() {
  if (!m_window_component || m_player_hud_mode || m_project_manager_mode) {
    return false;
  }
  const auto widget = m_dock_manager.findWidgetByPanelKind(DockPanelKind::slint_preview);
  if (!widget) {
    return false;
  }
  if (!widget->isAutoHide()) {
    if (const auto container = widget->ownerContainer()) {
      const auto active = container->activeWidget();
      if (active && active->id() == widget->id()) {
        return true;
      }
    }
  }
  const DockLayoutModel model = m_dock_manager.buildLayoutModel();
  for (const DockAutoHideOverlayView& overlay : model.auto_hide_overlays) {
    if (overlay.panel_kind == DockPanelKind::slint_preview && overlay.content_rect.valid()) {
      return true;
    }
  }
  return false;
}

void SlintSystem::focusSlintPreviewDock() {
  if (m_player_hud_mode || m_project_manager_mode) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_dock_manager.injectMissingDefaultPanels();
    if (const auto widget =
            m_dock_manager.findWidgetByPanelKind(DockPanelKind::slint_preview)) {
      m_dock_manager.activateWidget(widget->id());
    }
    m_docking_model_dirty = true;
    markFullSkiaRefresh();
    if (m_window_adapter) {
      m_window_adapter->request_redraw();
    }
  } catch (const std::exception& ex) {
    LOG_ERROR("[SlintSystem::focusSlintPreviewDock] {}", ex.what());
  }
}

void SlintSystem::tickSlintPreview() {
  if (!m_window_component || m_player_hud_mode || m_project_manager_mode) {
    return;
  }
  SlintPreviewSurface surface;
  float native_w = 0.0f;
  float native_h = 0.0f;
  if (m_floating_host.slintPreviewImageSize(native_w, native_h)) {
    surface.visible = true;
    surface.logical_width = native_w;
    surface.logical_height = native_h;
  } else if (const auto widget =
                 m_dock_manager.findWidgetByPanelKind(DockPanelKind::slint_preview)) {
    bool showing = widget->isAutoHide();
    if (!showing) {
      if (const auto container = widget->ownerContainer()) {
        const auto active = container->activeWidget();
        showing = active && active->id() == widget->id();
      }
    }
    if (!showing) {
      surface.visible = false;
    } else {
    const DockLayoutModel model = m_dock_manager.buildLayoutModel();
    for (const DockTileView& tile : model.tiles) {
      if (tile.active_panel_kind != DockPanelKind::slint_preview || !tile.content_rect.valid()) {
        continue;
      }
      surface.visible = true;
      surface.logical_width = m_preview_canvas_w > 1.0f
                                 ? m_preview_canvas_w
                                 : tile.content_rect.width - k_slint_preview_list_width;
      if (surface.logical_width < 1.0f) {
        surface.logical_width = 1.0f;
      }
      surface.logical_height = m_preview_canvas_h > 1.0f ? m_preview_canvas_h : tile.content_rect.height;
    }
    for (const DockAutoHideOverlayView& overlay : model.auto_hide_overlays) {
      if (overlay.panel_kind != DockPanelKind::slint_preview || !overlay.content_rect.valid()) {
        continue;
      }
      surface.visible = true;
      surface.logical_width = m_preview_canvas_w > 1.0f
                                 ? m_preview_canvas_w
                                 : overlay.content_rect.width - k_slint_preview_list_width;
      if (surface.logical_width < 1.0f) {
        surface.logical_width = 1.0f;
      }
      surface.logical_height =
          m_preview_canvas_h > 1.0f ? m_preview_canvas_h : overlay.content_rect.height;
    }
    }
  }
  if (m_window_adapter) {
    surface.scale = m_window_adapter->window().scale_factor();
  }
  if (surface.scale < 0.1f) {
    surface.scale = 1.0f;
  }
  try {
    if (m_slint_preview.lengthScrubActive()) {
      m_slint_preview.updateLengthScrub(m_design_pointer_x);
      if (!querySdlLeftMouseDown()) {
        m_slint_preview.endLengthScrub();
      }
    }
    if (m_slint_preview.tick(*this, *(*m_window_component), surface)) {
      if (m_window_adapter) {
        m_window_adapter->request_redraw();
      }
    }
  } catch (const std::exception& ex) {
    LOG_ERROR("[SlintSystem::tickSlintPreview] {}", ex.what());
  }
}

void SlintSystem::syncDockingWorkspace() {
  if (!m_window_component) {
    return;
  }
  auto& component = *m_window_component;
  component->set_docking_visible(true);

  float window_w = 1600.0f;
  float window_h = 900.0f;
  if (m_window_system) {
    const eastl::array<int, 2> logical = m_window_system->getLogicalWindowSize();
    if (logical[0] >= 8 && logical[1] >= 8) {
      window_w = static_cast<float>(logical[0]);
      window_h = static_cast<float>(logical[1]);
    }
  }
  constexpr float k_app_bar_height = 48.0f;
  const float slint_host_w = component->get_docking_width();
  const float slint_host_h = component->get_docking_height();
  const float host_w = slint_host_w > 1.0f ? slint_host_w : std::max(1.0f, window_w);
  const float host_h =
      slint_host_h > 1.0f ? slint_host_h : std::max(1.0f, window_h - k_app_bar_height);
  // Slint layout can report sub-pixel jitter; avoid forcing a full-window Skia
  // composite every frame when only float noise changes.
  const bool size_changed =
      std::fabs(host_w - m_docking_host_w) > 0.5f ||
      std::fabs(host_h - m_docking_host_h) > 0.5f;
  const bool docking_changed = m_docking_model_dirty;
  if (!docking_changed && !size_changed) {
    return;
  }
  m_docking_host_w = host_w;
  m_docking_host_h = host_h;
  m_docking_model_dirty = false;
  if (docking_changed || size_changed) {
    markFullSkiaRefresh();
    m_pending_dock_layout_present = true;
  }

  m_dock_manager.setHostRect(makeDockRect(0.0f, 0.0f, host_w, host_h));
  const DockLayoutModel model = m_dock_manager.buildLayoutModel();

  m_docking_has_viewport = false;
  m_docking_has_render_graph = false;
  bool has_hierarchy = false;
  bool has_browser = false;
  DockRect hierarchy_rect{};
  DockRect browser_rect{};
  DockRect render_graph_rect{};

  for (const DockTileView& scan : model.tiles) {
    if (scan.active_panel_kind == DockPanelKind::viewport) {
      m_docking_has_viewport = true;
      m_docking_viewport_local_rect = scan.content_rect;
    } else if (scan.active_panel_kind == DockPanelKind::hierarchy) {
      has_hierarchy = true;
      hierarchy_rect = scan.content_rect;
    } else if (scan.active_panel_kind == DockPanelKind::content_browser) {
      has_browser = true;
      browser_rect = scan.content_rect;
    } else if (scan.active_panel_kind == DockPanelKind::render_graph) {
      m_docking_has_render_graph = true;
      render_graph_rect = scan.content_rect;
    }
  }
  for (const DockAutoHideOverlayView& overlay : model.auto_hide_overlays) {
    if (overlay.panel_kind == DockPanelKind::viewport) {
      m_docking_has_viewport = true;
      m_docking_viewport_local_rect = overlay.content_rect;
    } else if (overlay.panel_kind == DockPanelKind::hierarchy) {
      has_hierarchy = true;
      hierarchy_rect = overlay.content_rect;
    } else if (overlay.panel_kind == DockPanelKind::content_browser) {
      has_browser = true;
      browser_rect = overlay.content_rect;
    } else if (overlay.panel_kind == DockPanelKind::render_graph) {
      m_docking_has_render_graph = true;
      render_graph_rect = overlay.content_rect;
    }
  }

  const float vp_origin_x = component->get_docking_origin_x();
  const float vp_origin_y = component->get_docking_origin_y();

  if (m_docking_has_render_graph) {
    ViewportLogicalRect rg_rect;
    rg_rect.x = static_cast<int32_t>(vp_origin_x + render_graph_rect.x);
    rg_rect.y = static_cast<int32_t>(vp_origin_y + render_graph_rect.y);
    rg_rect.width =
        static_cast<uint32_t>(std::max(0.0f, render_graph_rect.width));
    rg_rect.height =
        static_cast<uint32_t>(std::max(0.0f, render_graph_rect.height));
    m_cached_rg_logical_rect = rg_rect;
  } else {
    m_cached_rg_logical_rect = {};
  }

  if (m_docking_has_viewport) {
    ViewportLogicalRect docked_rect;
    docked_rect.x = static_cast<int32_t>(vp_origin_x + m_docking_viewport_local_rect.x);
    docked_rect.y = static_cast<int32_t>(vp_origin_y + m_docking_viewport_local_rect.y);
    docked_rect.width = static_cast<uint32_t>(std::max(0.0f, m_docking_viewport_local_rect.width));
    docked_rect.height = static_cast<uint32_t>(std::max(0.0f, m_docking_viewport_local_rect.height));
    m_cached_viewport_logical_rect = docked_rect;

    component->set_viewport_origin_x(vp_origin_x + m_docking_viewport_local_rect.x);
    component->set_viewport_origin_y(vp_origin_y + m_docking_viewport_local_rect.y);
    component->set_viewport_width(m_docking_viewport_local_rect.width);
    component->set_viewport_height(m_docking_viewport_local_rect.height);
  } else {
    component->set_viewport_width(0.0f);
    component->set_viewport_height(0.0f);
  }

  if (has_hierarchy) {
    ViewportLogicalRect docked_rect;
    docked_rect.x = static_cast<int32_t>(vp_origin_x + hierarchy_rect.x);
    docked_rect.y = static_cast<int32_t>(vp_origin_y + hierarchy_rect.y);
    docked_rect.width = static_cast<uint32_t>(std::max(0.0f, hierarchy_rect.width));
    docked_rect.height = static_cast<uint32_t>(std::max(0.0f, hierarchy_rect.height));
    m_cached_hierarchy_logical_rect = docked_rect;

    component->set_hierarchy_origin_x(vp_origin_x + hierarchy_rect.x);
    component->set_hierarchy_origin_y(vp_origin_y + hierarchy_rect.y);
    component->set_hierarchy_width(hierarchy_rect.width);
    component->set_hierarchy_height(hierarchy_rect.height);
  } else {
    m_cached_hierarchy_logical_rect = {};
    component->set_hierarchy_width(0.0f);
    component->set_hierarchy_height(0.0f);
  }

  if (has_browser) {
    ViewportLogicalRect docked_rect;
    docked_rect.x = static_cast<int32_t>(vp_origin_x + browser_rect.x);
    docked_rect.y = static_cast<int32_t>(vp_origin_y + browser_rect.y);
    docked_rect.width = static_cast<uint32_t>(std::max(0.0f, browser_rect.width));
    docked_rect.height = static_cast<uint32_t>(std::max(0.0f, browser_rect.height));
    m_cached_browser_logical_rect = docked_rect;

    component->set_browser_origin_x(vp_origin_x + browser_rect.x);
    component->set_browser_origin_y(vp_origin_y + browser_rect.y);
    component->set_browser_width(browser_rect.width);
    component->set_browser_height(browser_rect.height);
  } else {
    m_cached_browser_logical_rect = {};
    component->set_browser_width(0.0f);
    component->set_browser_height(0.0f);
  }

  float preview_w = 0.0f;
  float preview_h = 0.0f;
  for (const DockTileView& tile : model.tiles) {
    if (tile.active_panel_kind == DockPanelKind::slint_preview && tile.content_rect.valid()) {
      preview_w = tile.content_rect.width;
      preview_h = tile.content_rect.height;
    }
  }
  for (const DockAutoHideOverlayView& overlay : model.auto_hide_overlays) {
    if (overlay.panel_kind == DockPanelKind::slint_preview && overlay.content_rect.valid()) {
      preview_w = overlay.content_rect.width;
      preview_h = overlay.content_rect.height;
    }
  }
  if (preview_w > 1.0f && preview_h > 1.0f) {
    component->set_slint_preview_panel_width(preview_w);
    component->set_slint_preview_panel_height(preview_h);
    constexpr float k_preview_list_width = 200.0f;
    constexpr float k_preview_inspector_width = 220.0f;
    m_preview_canvas_w =
        std::max(1.0f, preview_w - k_preview_list_width - k_preview_inspector_width);
    m_preview_canvas_h = std::max(1.0f, preview_h);
  }

  auto tile_existing = component->get_docking_tiles();
  auto tile_model = std::dynamic_pointer_cast<slint::VectorModel<DockTile>>(tile_existing);
  if (!tile_model) {
    tile_model = std::make_shared<slint::VectorModel<DockTile>>();
    component->set_docking_tiles(tile_model);
  }
  size_t tile_idx = 0;
  float profiler_content_h = 0.0f;
  for (const DockTileView& view : model.tiles) {
    DockTile row{};
    row.node_id = static_cast<int>(view.node_id);
    row.tab_x = view.tab_bar_rect.x;
    row.tab_y = view.tab_bar_rect.y;
    row.tab_width = view.tab_bar_rect.width;
    row.tab_height = view.tab_bar_rect.height;
    row.content_x = view.content_rect.x;
    row.content_y = view.content_rect.y;
    row.content_width = view.content_rect.width;
    row.content_height = view.content_rect.height;
    row.active_widget_id = static_cast<int>(view.active_widget_id);
    row.active_panel_kind = static_cast<int>(view.active_panel_kind);
    row.floating = view.floating;
    if (view.active_panel_kind == DockPanelKind::profiler) {
      profiler_content_h = view.content_rect.height;
    }

    if (tile_idx < tile_model->row_count()) {
      tile_model->set_row_data(tile_idx, row);
    } else {
      tile_model->push_back(row);
    }
    tile_idx++;
  }
  while (tile_model->row_count() > model.tiles.size()) {
    tile_model->erase(tile_model->row_count() - 1);
  }
  if (profiler_content_h > 0.0f) {
    LOG_INFO("[FrameTiming] profiler pane {:.0f}px",
             static_cast<double>(profiler_content_h));
    if (profiler_content_h < 160.0f) {
      static float s_last_short_profiler_h = -1.0f;
      if (std::fabs(profiler_content_h - s_last_short_profiler_h) > 1.0f) {
        s_last_short_profiler_h = profiler_content_h;
        enlargeProfilerDock();
        m_docking_model_dirty = true;
      }
    }
  }

  auto tab_existing = component->get_docking_tabs();
  auto tab_model = std::dynamic_pointer_cast<slint::VectorModel<DockTab>>(tab_existing);
  if (!tab_model) {
    tab_model = std::make_shared<slint::VectorModel<DockTab>>();
    component->set_docking_tabs(tab_model);
  }
  size_t tab_idx = 0;
  for (const DockTabView& view : model.tabs) {
    DockTab row{};
    row.widget_id = static_cast<int>(view.widget_id);
    row.container_id = static_cast<int>(view.container_id);
    row.title = slint::SharedString(view.title.c_str());
    row.panel_kind = static_cast<int>(view.panel_kind);
    row.active = view.active;
    row.show_pin = view.show_pin;
    row.x = view.rect.x;
    row.y = view.rect.y;
    row.width = view.rect.width;
    row.height = view.rect.height;

    if (tab_idx < tab_model->row_count()) {
      tab_model->set_row_data(tab_idx, row);
    } else {
      tab_model->push_back(row);
    }
    tab_idx++;
  }
  while (tab_model->row_count() > model.tabs.size()) {
    tab_model->erase(tab_model->row_count() - 1);
  }

  auto splitter_existing = component->get_docking_splitters();
  auto splitter_model = std::dynamic_pointer_cast<slint::VectorModel<DockSplitterHandle>>(splitter_existing);
  if (!splitter_model) {
    splitter_model = std::make_shared<slint::VectorModel<DockSplitterHandle>>();
    component->set_docking_splitters(splitter_model);
  }
  size_t splitter_idx = 0;
  m_cached_splitter_logical_rects.clear();
  m_cached_splitter_logical_rects.reserve(model.splitters.size());
  for (const DockSplitterView& view : model.splitters) {
    CachedDockSplitterRect cached{};
    cached.x = vp_origin_x + view.rect.x;
    cached.y = vp_origin_y + view.rect.y;
    cached.width = view.rect.width;
    cached.height = view.rect.height;
    cached.vertical = view.vertical_handle;
    m_cached_splitter_logical_rects.push_back(cached);

    DockSplitterHandle row{};
    row.node_id = static_cast<int>(view.node_id);
    row.x = view.rect.x;
    row.y = view.rect.y;
    row.width = view.rect.width;
    row.height = view.rect.height;
    row.vertical = view.vertical_handle;

    if (splitter_idx < splitter_model->row_count()) {
      splitter_model->set_row_data(splitter_idx, row);
    } else {
      splitter_model->push_back(row);
    }
    splitter_idx++;
  }
  while (splitter_model->row_count() > model.splitters.size()) {
    splitter_model->erase(splitter_model->row_count() - 1);
  }

  auto guide_existing = component->get_docking_guides();
  auto guide_model = std::dynamic_pointer_cast<slint::VectorModel<DockGuide>>(guide_existing);
  if (!guide_model) {
    guide_model = std::make_shared<slint::VectorModel<DockGuide>>();
    component->set_docking_guides(guide_model);
  }
  size_t guide_idx = 0;
  for (const DockGuideView& view : model.guides) {
    DockGuide row{};
    row.slot = static_cast<int>(view.slot);
    row.x = view.rect.x;
    row.y = view.rect.y;
    row.width = view.rect.width;
    row.height = view.rect.height;
    row.highlighted = view.highlighted;
    row.faint = view.faint;

    if (guide_idx < guide_model->row_count()) {
      guide_model->set_row_data(guide_idx, row);
    } else {
      guide_model->push_back(row);
    }
    guide_idx++;
  }
  while (guide_model->row_count() > model.guides.size()) {
    guide_model->erase(guide_model->row_count() - 1);
  }

  auto floating_existing = component->get_docking_floatings();
  auto floating_model = std::dynamic_pointer_cast<slint::VectorModel<DockFloating>>(floating_existing);
  if (!floating_model) {
    floating_model = std::make_shared<slint::VectorModel<DockFloating>>();
    component->set_docking_floatings(floating_model);
  }
  size_t floating_idx = 0;
  for (const DockFloatingView& view : model.floatings) {
    DockFloating row{};
    row.node_id = static_cast<int>(view.node_id);
    row.x = view.frame_rect.x;
    row.y = view.frame_rect.y;
    row.width = view.frame_rect.width;
    row.height = view.frame_rect.height;
    row.chrome_height = view.title_rect.height;
    row.grip_size = view.grip_rect.width;
    row.title = slint::SharedString(view.title.c_str());

    if (floating_idx < floating_model->row_count()) {
      floating_model->set_row_data(floating_idx, row);
    } else {
      floating_model->push_back(row);
    }
    floating_idx++;
  }
  while (floating_model->row_count() > model.floatings.size()) {
    floating_model->erase(floating_model->row_count() - 1);
  }

  DockPreview preview{};
  preview.visible = model.preview.visible;
  preview.x = model.preview.rect.x;
  preview.y = model.preview.rect.y;
  preview.width = model.preview.rect.width;
  preview.height = model.preview.rect.height;
  component->set_docking_preview(preview);

  auto host_guide_existing = component->get_docking_host_guides();
  auto host_guide_model =
      std::dynamic_pointer_cast<slint::VectorModel<DockHostGuide>>(host_guide_existing);
  if (!host_guide_model) {
    host_guide_model = std::make_shared<slint::VectorModel<DockHostGuide>>();
    component->set_docking_host_guides(host_guide_model);
  }
  size_t host_guide_idx = 0;
  for (const DockHostGuideView& view : model.host_guides) {
    DockHostGuide row{};
    row.slot = static_cast<int>(view.slot);
    row.x = view.rect.x;
    row.y = view.rect.y;
    row.width = view.rect.width;
    row.height = view.rect.height;
    row.highlighted = view.highlighted;
    row.faint = view.faint;

    if (host_guide_idx < host_guide_model->row_count()) {
      host_guide_model->set_row_data(host_guide_idx, row);
    } else {
      host_guide_model->push_back(row);
    }
    host_guide_idx++;
  }
  while (host_guide_model->row_count() > model.host_guides.size()) {
    host_guide_model->erase(host_guide_model->row_count() - 1);
  }

  DockPreview host_preview{};
  host_preview.visible = model.host_dock_preview.visible;
  host_preview.x = model.host_dock_preview.rect.x;
  host_preview.y = model.host_dock_preview.rect.y;
  host_preview.width = model.host_dock_preview.rect.width;
  host_preview.height = model.host_dock_preview.rect.height;
  component->set_docking_host_dock_preview(host_preview);

  component->set_docking_cross_guides_visible(model.cross_guides_visible);

  DockAutoHideDropPreview ah_drop_preview{};
  ah_drop_preview.visible = model.auto_hide_drop_preview.visible;
  ah_drop_preview.edge = model.auto_hide_drop_preview.edge;
  ah_drop_preview.x = model.auto_hide_drop_preview.rect.x;
  ah_drop_preview.y = model.auto_hide_drop_preview.rect.y;
  ah_drop_preview.width = model.auto_hide_drop_preview.rect.width;
  ah_drop_preview.height = model.auto_hide_drop_preview.rect.height;
  component->set_docking_auto_hide_drop_preview(ah_drop_preview);

  component->set_docking_drag_active(m_dock_manager.drag().isActive());

  DockDragPreview drag_preview{};
  drag_preview.visible = model.drag_floating_preview.visible;
  drag_preview.x = model.drag_floating_preview.rect.x;
  drag_preview.y = model.drag_floating_preview.rect.y;
  drag_preview.width = model.drag_floating_preview.rect.width;
  drag_preview.height = model.drag_floating_preview.rect.height;
  drag_preview.title = slint::SharedString(model.drag_floating_preview.title.c_str());
  component->set_docking_drag_preview(drag_preview);

  auto ah_tab_existing = component->get_docking_auto_hide_tabs();
  auto ah_tab_model =
      std::dynamic_pointer_cast<slint::VectorModel<DockAutoHideTab>>(ah_tab_existing);
  if (!ah_tab_model) {
    ah_tab_model = std::make_shared<slint::VectorModel<DockAutoHideTab>>();
    component->set_docking_auto_hide_tabs(ah_tab_model);
  }
  size_t ah_tab_idx = 0;
  for (const DockAutoHideTabView& view : model.auto_hide_tabs) {
    DockAutoHideTab row{};
    row.widget_id = static_cast<int>(view.widget_id);
    row.edge = view.edge;
    row.title = slint::SharedString(view.title.c_str());
    row.panel_kind = static_cast<int>(view.panel_kind);
    row.expanded = view.expanded;
    row.x = view.rect.x;
    row.y = view.rect.y;
    row.width = view.rect.width;
    row.height = view.rect.height;
    if (ah_tab_idx < ah_tab_model->row_count()) {
      ah_tab_model->set_row_data(ah_tab_idx, row);
    } else {
      ah_tab_model->push_back(row);
    }
    ++ah_tab_idx;
  }
  while (ah_tab_model->row_count() > model.auto_hide_tabs.size()) {
    ah_tab_model->erase(ah_tab_model->row_count() - 1);
  }

  auto ah_overlay_existing = component->get_docking_auto_hide_overlays();
  auto ah_overlay_model =
      std::dynamic_pointer_cast<slint::VectorModel<DockAutoHideOverlay>>(ah_overlay_existing);
  if (!ah_overlay_model) {
    ah_overlay_model = std::make_shared<slint::VectorModel<DockAutoHideOverlay>>();
    component->set_docking_auto_hide_overlays(ah_overlay_model);
  }
  size_t ah_overlay_idx = 0;
  for (const DockAutoHideOverlayView& view : model.auto_hide_overlays) {
    DockAutoHideOverlay row{};
    row.widget_id = static_cast<int>(view.widget_id);
    row.edge = view.edge;
    row.title = slint::SharedString(view.title.c_str());
    row.panel_kind = static_cast<int>(view.panel_kind);
    row.frame_x = view.frame_rect.x;
    row.frame_y = view.frame_rect.y;
    row.frame_width = view.frame_rect.width;
    row.frame_height = view.frame_rect.height;
    row.title_x = view.title_rect.x;
    row.title_y = view.title_rect.y;
    row.title_width = view.title_rect.width;
    row.title_height = view.title_rect.height;
    row.content_x = view.content_rect.x;
    row.content_y = view.content_rect.y;
    row.content_width = view.content_rect.width;
    row.content_height = view.content_rect.height;
    row.resize_x = view.resize_rect.x;
    row.resize_y = view.resize_rect.y;
    row.resize_width = view.resize_rect.width;
    row.resize_height = view.resize_rect.height;
    row.show_close = view.show_close;
    row.show_minimize = view.show_minimize;
    if (ah_overlay_idx < ah_overlay_model->row_count()) {
      ah_overlay_model->set_row_data(ah_overlay_idx, row);
    } else {
      ah_overlay_model->push_back(row);
    }
    ++ah_overlay_idx;
  }
  while (ah_overlay_model->row_count() > model.auto_hide_overlays.size()) {
    ah_overlay_model->erase(ah_overlay_model->row_count() - 1);
  }

  syncNativeFloatingWindows(model);
}

void SlintSystem::syncNativeFloatingWindows(const DockLayoutModel& model) {
  if (!m_window_component) {
    return;
  }
  MainEditorWindow& main = *m_window_component->operator->();
  const float origin_x = main.get_docking_origin_x();
  const float origin_y = main.get_docking_origin_y();
  m_floating_host.sync(m_dock_manager, model, origin_x, origin_y);

  for (const std::shared_ptr<DockNode>& node : m_dock_manager.floatingNodes()) {
    if (!node || !m_dock_manager.isNativeFloating(node->id())) {
      continue;
    }
    const std::shared_ptr<DockWidget> widget =
        node->floatingContent() ? node->floatingContent()->activeWidget() : nullptr;
    if (!widget) {
      continue;
    }

    NativeFloatPanelSnapshot snapshot;
    snapshot.panel_kind = widget->panelKind();
    switch (snapshot.panel_kind) {
      case DockPanelKind::hierarchy: {
        if (const auto rows = main.get_hierarchy_tree_rows()) {
          for (std::size_t i = 0; i < rows->row_count(); ++i) {
            const HierarchyTreeRow row = rows->row_data(i).value();
            NativeFloatHierarchyRow copy{};
            copy.entity_id = row.entity_id;
            copy.name = row.name.data();
            copy.depth = row.depth;
            copy.expanded = row.expanded;
            copy.has_children = row.has_children;
            copy.selected = row.selected;
            copy.is_last_sibling = row.is_last_sibling;
            copy.ancestor_cont_mask = row.ancestor_cont_mask;
            copy.object_active = row.object_active;
            copy.active_in_hierarchy = row.active_in_hierarchy;
            if (row.icons) {
              for (std::size_t k = 0; k < row.icons->row_count(); ++k) {
                const auto icon = row.icons->row_data(k);
                if (!icon.has_value()) {
                  continue;
                }
                copy.icon_kinds.push_back(icon->kind);
                copy.icon_indices.push_back(icon->index);
              }
            }
            snapshot.hierarchy_rows.push_back(eastl::move(copy));
          }
        }
        snapshot.hierarchy_selected_entity_id = main.get_hierarchy_selected_entity_id();
        snapshot.hierarchy_scene_display_name =
            main.get_hierarchy_scene_display_name().data();
        break;
      }
      case DockPanelKind::inspector:
        snapshot.inspector_has_selection = main.get_inspector_has_selection();
        snapshot.inspector_entity_name = main.get_inspector_entity_name().data();
        snapshot.inspector_object_active = main.get_inspector_object_active();
        snapshot.inspector_object_active_mixed =
            main.get_inspector_object_active_mixed();
        snapshot.inspector_pos_x = main.get_inspector_pos_x();
        snapshot.inspector_pos_y = main.get_inspector_pos_y();
        snapshot.inspector_pos_z = main.get_inspector_pos_z();
        snapshot.inspector_rot_x = main.get_inspector_rot_x();
        snapshot.inspector_rot_y = main.get_inspector_rot_y();
        snapshot.inspector_rot_z = main.get_inspector_rot_z();
        snapshot.inspector_scale_x = main.get_inspector_scale_x();
        snapshot.inspector_scale_y = main.get_inspector_scale_y();
        snapshot.inspector_scale_z = main.get_inspector_scale_z();
        snapshot.inspector_quat_x = main.get_inspector_quat_x();
        snapshot.inspector_quat_y = main.get_inspector_quat_y();
        snapshot.inspector_quat_z = main.get_inspector_quat_z();
        snapshot.inspector_quat_w = main.get_inspector_quat_w();
        snapshot.inspector_pos_x_mixed = main.get_inspector_pos_x_mixed();
        snapshot.inspector_pos_y_mixed = main.get_inspector_pos_y_mixed();
        snapshot.inspector_pos_z_mixed = main.get_inspector_pos_z_mixed();
        snapshot.inspector_rot_x_mixed = main.get_inspector_rot_x_mixed();
        snapshot.inspector_rot_y_mixed = main.get_inspector_rot_y_mixed();
        snapshot.inspector_rot_z_mixed = main.get_inspector_rot_z_mixed();
        snapshot.inspector_scale_x_mixed = main.get_inspector_scale_x_mixed();
        snapshot.inspector_scale_y_mixed = main.get_inspector_scale_y_mixed();
        snapshot.inspector_scale_z_mixed = main.get_inspector_scale_z_mixed();
        snapshot.inspector_transform_expanded = main.get_inspector_transform_expanded();
        snapshot.inspector_rotation_edit_mode_euler =
            main.get_inspector_rotation_edit_mode_euler();
        snapshot.inspector_scale_link_enabled = main.get_inspector_scale_link_enabled();
        snapshot.inspector_multi_edit_visible = main.get_inspector_multi_edit_visible();
        snapshot.inspector_multi_edit_absolute = main.get_inspector_multi_edit_absolute();
        if (const auto behaviour_rows = main.get_inspector_behaviours()) {
          copyBehaviourRowsToSnapshot(*behaviour_rows, snapshot.inspector_behaviours);
        }
        if (const auto choices = main.get_inspector_behaviour_type_choices()) {
          snapshot.inspector_behaviour_type_choices.clear();
          for (std::size_t ci = 0; ci < choices->row_count(); ++ci) {
            snapshot.inspector_behaviour_type_choices.push_back(
                choices->row_data(ci).value().data());
          }
        }
        if (const auto clip_choices =
                main.get_inspector_behaviour_clip_name_choices()) {
          snapshot.inspector_behaviour_clip_name_choices.clear();
          for (std::size_t ci = 0; ci < clip_choices->row_count(); ++ci) {
            snapshot.inspector_behaviour_clip_name_choices.push_back(
                clip_choices->row_data(ci).value().data());
          }
        }
        snapshot.inspector_behaviours_expanded = main.get_inspector_behaviours_expanded();
        if (const auto skeleton_rows = main.get_inspector_skeleton_modifiers()) {
          copySkeletonModifierRowsToSnapshot(*skeleton_rows,
                                             snapshot.inspector_skeleton_modifiers);
        }
        if (const auto skeleton_choices = main.get_inspector_skeleton_modifier_type_choices()) {
          snapshot.inspector_skeleton_modifier_type_choices.clear();
          for (std::size_t ci = 0; ci < skeleton_choices->row_count(); ++ci) {
            snapshot.inspector_skeleton_modifier_type_choices.push_back(
                skeleton_choices->row_data(ci).value().data());
          }
        }
        snapshot.inspector_skeleton_modifiers_expanded =
            main.get_inspector_skeleton_modifiers_expanded();
        snapshot.inspector_has_camera = main.get_inspector_has_camera();
        snapshot.inspector_camera_fov = main.get_inspector_camera_fov();
        snapshot.inspector_camera_near = main.get_inspector_camera_near();
        snapshot.inspector_camera_far = main.get_inspector_camera_far();
        snapshot.inspector_camera_is_main = main.get_inspector_camera_is_main();
        snapshot.inspector_camera_dof_enabled = main.get_inspector_camera_dof_enabled();
        snapshot.inspector_camera_dof_near = main.get_inspector_camera_dof_near();
        snapshot.inspector_camera_dof_transition =
            main.get_inspector_camera_dof_transition();
        snapshot.inspector_camera_dof_amount = main.get_inspector_camera_dof_amount();
        snapshot.inspector_camera_expanded = main.get_inspector_camera_expanded();
        snapshot.inspector_has_camera_follow = main.get_inspector_has_camera_follow();
        snapshot.inspector_follow_enabled = main.get_inspector_follow_enabled();
        snapshot.inspector_follow_mode = main.get_inspector_follow_mode().data();
        snapshot.inspector_follow_hybrid_blend =
            main.get_inspector_follow_hybrid_blend();
        snapshot.inspector_follow_smoothing = main.get_inspector_follow_smoothing();
        snapshot.inspector_follow_near_arm = main.get_inspector_follow_near_arm();
        snapshot.inspector_follow_far_arm = main.get_inspector_follow_far_arm();
        snapshot.inspector_follow_near_pitch = main.get_inspector_follow_near_pitch();
        snapshot.inspector_follow_far_pitch = main.get_inspector_follow_far_pitch();
        snapshot.inspector_follow_near_fov = main.get_inspector_follow_near_fov();
        snapshot.inspector_follow_far_fov = main.get_inspector_follow_far_fov();
        snapshot.inspector_follow_look_height = main.get_inspector_follow_look_height();
        snapshot.inspector_follow_zoom_threshold =
            main.get_inspector_follow_zoom_threshold();
        snapshot.inspector_follow_max_tether = main.get_inspector_follow_max_tether();
        snapshot.inspector_follow_close_share = main.get_inspector_follow_close_share();
        snapshot.inspector_follow_far_share = main.get_inspector_follow_far_share();
        snapshot.inspector_follow_pan_limit = main.get_inspector_follow_pan_limit();
        snapshot.inspector_follow_dof_enabled = main.get_inspector_follow_dof_enabled();
        snapshot.inspector_follow_dof_transition =
            main.get_inspector_follow_dof_transition();
        snapshot.inspector_follow_dof_amount = main.get_inspector_follow_dof_amount();
        snapshot.inspector_follow_primary_group =
            main.get_inspector_follow_primary_group().data();
        snapshot.inspector_follow_secondary_group =
            main.get_inspector_follow_secondary_group().data();
        snapshot.inspector_camera_follow_expanded =
            main.get_inspector_camera_follow_expanded();
        snapshot.inspector_has_tether = main.get_inspector_has_tether();
        snapshot.inspector_tether_enabled = main.get_inspector_tether_enabled();
        snapshot.inspector_tether_primary_group =
            main.get_inspector_tether_primary_group().data();
        snapshot.inspector_tether_handler_group =
            main.get_inspector_tether_handler_group().data();
        snapshot.inspector_tether_pivot_group =
            main.get_inspector_tether_pivot_group().data();
        snapshot.inspector_tether_secured_anchor =
            main.get_inspector_tether_secured_anchor().data();
        snapshot.inspector_tether_max_length = main.get_inspector_tether_max_length();
        snapshot.inspector_tether_locking_threshold =
            main.get_inspector_tether_locking_threshold();
        snapshot.inspector_tether_ribbon_width = main.get_inspector_tether_ribbon_width();
        snapshot.inspector_tether_color_r = main.get_inspector_tether_color_r();
        snapshot.inspector_tether_color_g = main.get_inspector_tether_color_g();
        snapshot.inspector_tether_color_b = main.get_inspector_tether_color_b();
        snapshot.inspector_tether_fixed_height = main.get_inspector_tether_fixed_height();
        snapshot.inspector_tether_start_secured = main.get_inspector_tether_start_secured();
        snapshot.inspector_tether_expanded = main.get_inspector_tether_expanded();
        snapshot.inspector_has_light = main.get_inspector_has_light();
        snapshot.inspector_light_type = main.get_inspector_light_type();
        snapshot.inspector_light_color_r = main.get_inspector_light_color_r();
        snapshot.inspector_light_color_g = main.get_inspector_light_color_g();
        snapshot.inspector_light_color_b = main.get_inspector_light_color_b();
        snapshot.inspector_light_intensity = main.get_inspector_light_intensity();
        snapshot.inspector_light_enabled = main.get_inspector_light_enabled();
        snapshot.inspector_light_negative = main.get_inspector_light_negative();
        snapshot.inspector_light_contribution = main.get_inspector_light_contribution();
        snapshot.inspector_light_range = main.get_inspector_light_range();
        snapshot.inspector_light_inner_cone = main.get_inspector_light_inner_cone();
        snapshot.inspector_light_outer_cone = main.get_inspector_light_outer_cone();
        snapshot.inspector_light_width = main.get_inspector_light_width();
        snapshot.inspector_light_height = main.get_inspector_light_height();
        snapshot.inspector_light_volumetric_fog_energy = main.get_inspector_light_volumetric_fog_energy();
        snapshot.inspector_light_linking_text =
            main.get_inspector_light_linking_text().data();
        snapshot.inspector_light_expanded = main.get_inspector_light_expanded();
        snapshot.inspector_has_fog = main.get_inspector_has_fog();
        snapshot.inspector_fog_enabled = main.get_inspector_fog_enabled();
        snapshot.inspector_fog_volumetric_enabled =
            main.get_inspector_fog_volumetric_enabled();
        snapshot.inspector_fog_density = main.get_inspector_fog_density();
        snapshot.inspector_fog_height_falloff = main.get_inspector_fog_height_falloff();
        snapshot.inspector_fog_view_distance = main.get_inspector_fog_view_distance();
        snapshot.inspector_fog_albedo_r = main.get_inspector_fog_albedo_r();
        snapshot.inspector_fog_albedo_g = main.get_inspector_fog_albedo_g();
        snapshot.inspector_fog_albedo_b = main.get_inspector_fog_albedo_b();
        snapshot.inspector_fog_g = main.get_inspector_fog_g();
        snapshot.inspector_fog_emission_r = main.get_inspector_fog_emission_r();
        snapshot.inspector_fog_emission_g = main.get_inspector_fog_emission_g();
        snapshot.inspector_fog_emission_b = main.get_inspector_fog_emission_b();
        snapshot.inspector_fog_emission_energy = main.get_inspector_fog_emission_energy();
        snapshot.inspector_fog_ambient_inject = main.get_inspector_fog_ambient_inject();
        snapshot.inspector_fog_expanded = main.get_inspector_fog_expanded();
        snapshot.inspector_has_environment = main.get_inspector_has_environment();
        snapshot.inspector_env_enabled = main.get_inspector_env_enabled();
        snapshot.inspector_env_sky_enabled = main.get_inspector_env_sky_enabled();
        snapshot.inspector_env_ssao_enabled = main.get_inspector_env_ssao_enabled();
        snapshot.inspector_env_sdfgi_enabled = main.get_inspector_env_sdfgi_enabled();
        snapshot.inspector_env_glow_enabled = main.get_inspector_env_glow_enabled();
        snapshot.inspector_env_lut_enabled = main.get_inspector_env_lut_enabled();
        snapshot.inspector_env_tonemap_mode = main.get_inspector_env_tonemap_mode();
        snapshot.inspector_env_sky_top_r = main.get_inspector_env_sky_top_r();
        snapshot.inspector_env_sky_top_g = main.get_inspector_env_sky_top_g();
        snapshot.inspector_env_sky_top_b = main.get_inspector_env_sky_top_b();
        snapshot.inspector_env_sky_horizon_r = main.get_inspector_env_sky_horizon_r();
        snapshot.inspector_env_sky_horizon_g = main.get_inspector_env_sky_horizon_g();
        snapshot.inspector_env_sky_horizon_b = main.get_inspector_env_sky_horizon_b();
        snapshot.inspector_env_sky_curve = main.get_inspector_env_sky_curve();
        snapshot.inspector_env_sky_energy = main.get_inspector_env_sky_energy();
        snapshot.inspector_env_bg_color_r = main.get_inspector_env_bg_color_r();
        snapshot.inspector_env_bg_color_g = main.get_inspector_env_bg_color_g();
        snapshot.inspector_env_bg_color_b = main.get_inspector_env_bg_color_b();
        snapshot.inspector_env_bg_energy = main.get_inspector_env_bg_energy();
        snapshot.inspector_env_ssao_radius = main.get_inspector_env_ssao_radius();
        snapshot.inspector_env_ssao_intensity = main.get_inspector_env_ssao_intensity();
        snapshot.inspector_env_ssao_power = main.get_inspector_env_ssao_power();
        snapshot.inspector_env_ssao_strength = main.get_inspector_env_ssao_strength();
        snapshot.inspector_env_glow_strength = main.get_inspector_env_glow_strength();
        snapshot.inspector_env_glow_bloom = main.get_inspector_env_glow_bloom();
        snapshot.inspector_env_glow_level3 = main.get_inspector_env_glow_level3();
        snapshot.inspector_env_color_lut_path =
            main.get_inspector_env_color_lut_path().data();
        snapshot.inspector_environment_expanded =
            main.get_inspector_environment_expanded();
        snapshot.inspector_has_collider = main.get_inspector_has_collider();
        snapshot.inspector_collider_shape = main.get_inspector_collider_shape();
        snapshot.inspector_collider_body = main.get_inspector_collider_body();
        snapshot.inspector_collider_layer = main.get_inspector_collider_layer();
        snapshot.inspector_collider_mask = main.get_inspector_collider_mask();
        snapshot.inspector_collider_box_x = main.get_inspector_collider_box_x();
        snapshot.inspector_collider_box_y = main.get_inspector_collider_box_y();
        snapshot.inspector_collider_box_z = main.get_inspector_collider_box_z();
        snapshot.inspector_collider_sphere_radius =
            main.get_inspector_collider_sphere_radius();
        snapshot.inspector_collider_capsule_radius =
            main.get_inspector_collider_capsule_radius();
        snapshot.inspector_collider_capsule_height =
            main.get_inspector_collider_capsule_height();
        snapshot.inspector_collider_expanded = main.get_inspector_collider_expanded();
        snapshot.inspector_has_character_controller =
            main.get_inspector_has_character_controller();
        snapshot.inspector_cct_radius = main.get_inspector_cct_radius();
        snapshot.inspector_cct_height = main.get_inspector_cct_height();
        snapshot.inspector_cct_slope_limit = main.get_inspector_cct_slope_limit();
        snapshot.inspector_cct_step_height = main.get_inspector_cct_step_height();
        snapshot.inspector_cct_snap = main.get_inspector_cct_snap();
        snapshot.inspector_cct_skin = main.get_inspector_cct_skin();
        snapshot.inspector_cct_mask = main.get_inspector_cct_mask();
        snapshot.inspector_character_controller_expanded =
            main.get_inspector_character_controller_expanded();
        snapshot.inspector_groups_text = main.get_inspector_groups_text().data();
        snapshot.inspector_has_animation_player =
            main.get_inspector_has_animation_player();
        snapshot.inspector_animation_clips.clear();
        if (const auto clip_rows = main.get_inspector_animation_clips()) {
          for (std::size_t ci = 0; ci < clip_rows->row_count(); ++ci) {
            const AnimationClipRow row = clip_rows->row_data(ci).value();
            NativeFloatAnimationClipRow copy{};
            copy.entry_index = row.entry_index;
            copy.clip_name = row.clip_name.data();
            copy.clip_guid = row.clip_guid.data();
            copy.clip_display = row.clip_display.data();
            copy.clip_invalid = row.clip_invalid;
            snapshot.inspector_animation_clips.push_back(eastl::move(copy));
          }
        }
        snapshot.inspector_animation_player_expanded =
            main.get_inspector_animation_player_expanded();
        snapshot.inspector_add_menu_enabled = main.get_inspector_add_menu_enabled();
        snapshot.inspector_has_skeleton = main.get_inspector_has_skeleton();
        snapshot.inspector_has_animation_tree = main.get_inspector_has_animation_tree();
        snapshot.inspector_remove_skeleton_enabled =
            main.get_inspector_remove_skeleton_enabled();
        snapshot.inspector_asset_mode = main.get_inspector_asset_mode();
        snapshot.inspector_asset_display_name =
            main.get_inspector_asset_display_name().data();
        snapshot.inspector_asset_guid = main.get_inspector_asset_guid().data();
        snapshot.inspector_asset_type = main.get_inspector_asset_type().data();
        snapshot.inspector_asset_intermediate_path =
            main.get_inspector_asset_intermediate_path().data();
        snapshot.mesh_material_section_visible =
            main.get_mesh_material_section_visible();
        snapshot.mesh_expand_hierarchy = main.get_mesh_expand_hierarchy();
        snapshot.mesh_material_unlit = main.get_mesh_material_unlit();
        snapshot.mesh_material_double_sided = main.get_mesh_material_double_sided();
        snapshot.mesh_base_color_r = main.get_mesh_base_color_r();
        snapshot.mesh_base_color_g = main.get_mesh_base_color_g();
        snapshot.mesh_base_color_b = main.get_mesh_base_color_b();
        snapshot.mesh_base_color_a = main.get_mesh_base_color_a();
        snapshot.mesh_metallic = main.get_mesh_metallic();
        snapshot.mesh_roughness = main.get_mesh_roughness();
        snapshot.mesh_ambient_r = main.get_mesh_ambient_r();
        snapshot.mesh_ambient_g = main.get_mesh_ambient_g();
        snapshot.mesh_ambient_b = main.get_mesh_ambient_b();
        snapshot.mesh_diffuse_r = main.get_mesh_diffuse_r();
        snapshot.mesh_diffuse_g = main.get_mesh_diffuse_g();
        snapshot.mesh_diffuse_b = main.get_mesh_diffuse_b();
        snapshot.mesh_specular_r = main.get_mesh_specular_r();
        snapshot.mesh_specular_g = main.get_mesh_specular_g();
        snapshot.mesh_specular_b = main.get_mesh_specular_b();
        snapshot.mesh_shininess = main.get_mesh_shininess();
        snapshot.mesh_slot_base_color_name =
            main.get_mesh_slot_base_color_name().data();
        snapshot.mesh_slot_base_color_assigned =
            main.get_mesh_slot_base_color_assigned();
        snapshot.mesh_slot_metallic_name = main.get_mesh_slot_metallic_name().data();
        snapshot.mesh_slot_metallic_assigned = main.get_mesh_slot_metallic_assigned();
        snapshot.mesh_slot_normal_name = main.get_mesh_slot_normal_name().data();
        snapshot.mesh_slot_normal_assigned = main.get_mesh_slot_normal_assigned();
        snapshot.mesh_slot_occlusion_name =
            main.get_mesh_slot_occlusion_name().data();
        snapshot.mesh_slot_occlusion_assigned =
            main.get_mesh_slot_occlusion_assigned();
        break;
      case DockPanelKind::content_browser: {
        if (const auto tree_rows = main.get_browser_tree_rows()) {
          for (std::size_t i = 0; i < tree_rows->row_count(); ++i) {
            const BrowserTreeRow row = tree_rows->row_data(i).value();
            NativeFloatBrowserTreeRow copy{};
            copy.path = row.path.data();
            copy.name = row.name.data();
            copy.depth = row.depth;
            copy.is_dir = row.is_dir;
            copy.expanded = row.expanded;
            copy.has_children = row.has_children;
            snapshot.browser_tree_rows.push_back(eastl::move(copy));
          }
        }
        if (const auto grid_rows = main.get_browser_grid_rows()) {
          for (std::size_t i = 0; i < grid_rows->row_count(); ++i) {
            const BrowserGridRow row = grid_rows->row_data(i).value();
            NativeFloatBrowserGridRow copy{};
            copy.path = row.path.data();
            copy.name = row.name.data();
            copy.thumb = row.thumb;
            copy.is_dir = row.is_dir;
            copy.is_scene = row.is_scene;
            copy.selected = row.selected;
            copy.type_kind = row.type_kind;
            copy.type_label = row.type_label.data();
            copy.size_text = row.size_text.data();
            copy.date_text = row.date_text.data();
            snapshot.browser_grid_rows.push_back(eastl::move(copy));
          }
        }
        if (const auto path_segments = main.get_browser_path_segments()) {
          for (std::size_t i = 0; i < path_segments->row_count(); ++i) {
            const BrowserPathSegment segment = path_segments->row_data(i).value();
            NativeFloatBrowserPathSegment copy{};
            copy.path = segment.path.data();
            copy.name = segment.name.data();
            snapshot.browser_path_segments.push_back(eastl::move(copy));
          }
        }
        snapshot.browser_drag_active = main.get_browser_drag_active();
        snapshot.browser_drag_source_path = main.get_browser_drag_source_path().data();
        snapshot.browser_drop_highlight_path = main.get_browser_drop_highlight_path().data();
        snapshot.browser_viewport_drop_active = main.get_browser_viewport_drop_active();
        snapshot.browser_status_text = main.get_browser_status_text().data();
        snapshot.browser_selected_folder_path = main.get_browser_selected_folder_path().data();
        snapshot.browser_thumb_size = static_cast<float>(main.get_browser_thumb_size());
        snapshot.browser_details_view = main.get_browser_details_view();
        snapshot.browser_sort_column = main.get_browser_sort_column();
        snapshot.browser_sort_ascending = main.get_browser_sort_ascending();
        snapshot.history_filter_scene = main.get_history_filter_scene();
        snapshot.history_filter_global = main.get_history_filter_global();
        snapshot.browser_inline_rename_path =
            main.get_browser_inline_rename_path().data();
        snapshot.browser_inline_rename_buffer =
            main.get_browser_inline_rename_buffer().data();
        if (const auto history_rows = main.get_history_rows()) {
          for (std::size_t i = 0; i < history_rows->row_count(); ++i) {
            const HistoryRow row = history_rows->row_data(i).value();
            NativeFloatHistoryRow copy{};
            copy.label = row.label.data();
            copy.index = row.index;
            copy.stack = row.stack;
            copy.is_applied = row.is_applied;
            copy.is_current = row.is_current;
            copy.is_group = row.is_group;
            snapshot.history_rows.push_back(eastl::move(copy));
          }
        }
        break;
      }
      case DockPanelKind::animation:
        fillFloatingAnimationSnapshot(main, snapshot);
        fillFloatingAnimationEditorSnapshot(main, snapshot);
        break;
      case DockPanelKind::console: {
        if (const auto rows = main.get_console_rows()) {
          for (std::size_t i = 0; i < rows->row_count(); ++i) {
            const ConsoleRow row = rows->row_data(i).value();
            NativeFloatConsoleRow copy{};
            copy.time = row.time.data();
            copy.severity = row.severity;
            copy.text = row.text.data();
            copy.stack = row.stack.data();
            copy.origin = row.origin;
            copy.count = row.count;
            copy.ring_index = row.ring_index;
            snapshot.console_rows.push_back(eastl::move(copy));
          }
        }
        snapshot.console_selected_index = main.get_console_selected_index();
        snapshot.console_detail_text = main.get_console_detail_text().data();
        snapshot.console_detail_stack = main.get_console_detail_stack().data();
        snapshot.console_collapse = main.get_console_collapse();
        snapshot.console_clear_on_play = main.get_console_clear_on_play();
        snapshot.console_error_pause = main.get_console_error_pause();
        snapshot.console_filter_log = main.get_console_filter_log();
        snapshot.console_filter_warning = main.get_console_filter_warning();
        snapshot.console_filter_error = main.get_console_filter_error();
        snapshot.console_count_log = main.get_console_count_log();
        snapshot.console_count_warning = main.get_console_count_warning();
        snapshot.console_count_error = main.get_console_count_error();
        snapshot.console_search_text = main.get_console_search_text().data();
        break;
      }
      default:
        break;
    }
    m_floating_host.applyPanelSnapshot(node->id(), snapshot);
  }
}


void SlintSystem::wireNativeFloatingCallbacks() {
  DockFloatingWindowHost::Callbacks callbacks;
  callbacks.on_slint_preview_file_selected = [this](int index) {
    m_slint_preview.selectFile(index);
  };
  callbacks.on_slint_preview_node_selected = [this](int node) {
    m_slint_preview.selectNode(node);
  };
  callbacks.on_slint_preview_length_changed = [this](int slot, const slint::SharedString& text) {
    m_slint_preview.handleLengthEdit(slot, std::string_view(text), m_design_pointer_x);
  };
  callbacks.on_slint_preview_component_dropped = [this](const slint::SharedString& kind) {
    m_slint_preview.dropComponent(std::string(std::string_view(kind)));
  };
  callbacks.on_slint_preview_new_page_requested = [this]() { m_slint_preview.newPage(); };
  callbacks.on_slint_preview_save_requested = [this]() { m_slint_preview.save(); };
  callbacks.on_slint_preview_discard_requested = [this]() { m_slint_preview.discard(); };
  callbacks.on_slint_preview_canvas_clicked = [this](float x, float y) {
    m_slint_preview.clickCanvas(x, y);
  };
  callbacks.on_designer_control_name_committed = [this](const slint::SharedString& name) {
    m_slint_preview.commitControlName(std::string_view(name));
  };
  callbacks.on_designer_control_type_committed = [this](const slint::SharedString& type) {
    m_slint_preview.commitControlType(std::string_view(type));
  };
  callbacks.on_designer_property_index_selected = [this](int idx) {
    m_slint_preview.selectPropertyIndex(idx);
  };
  callbacks.on_designer_property_direction_toggled = [this](bool in_out) {
    m_slint_preview.togglePropertyDirection(in_out);
  };
  callbacks.on_designer_property_default_committed = [this](const slint::SharedString& val) {
    m_slint_preview.commitPropertyDefault(std::string_view(val));
  };
  callbacks.on_designer_layout_field_committed = [this](const slint::SharedString& field,
                                                        const slint::SharedString& val) {
    m_slint_preview.commitLayoutField(std::string_view(field), std::string_view(val));
  };
  callbacks.on_designer_control_text_committed = [this](const slint::SharedString& text) {
    m_slint_preview.commitControlText(std::string_view(text));
  };
  callbacks.on_designer_add_property_requested =
      [this](const slint::SharedString& name, const slint::SharedString& type, bool in_out,
             const slint::SharedString& def) {
        m_slint_preview.addProperty(std::string_view(name), std::string_view(type), in_out,
                                    std::string_view(def));
      };
  callbacks.on_docking_dirty = [this]() { m_docking_model_dirty = true; };
  callbacks.on_close_widget = [this](DockId widget_id) {
    m_dock_manager.closeWidget(widget_id);
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  };
  callbacks.on_floating_pressed = [this](DockId node_id, float x, float y, bool resize,
                                         DockResizeEdge edge) {
    if (resize) {
      m_dock_manager.beginFloatingResize(node_id, glm::vec2{x, y}, edge);
    } else {
      m_dock_manager.beginFloatingMove(node_id, glm::vec2{x, y});
    }
    m_docking_model_dirty = true;
  };
  callbacks.on_floating_moved = [this](float x, float y) {
    m_dock_manager.updateFloatingInteraction(glm::vec2{x, y});
    m_docking_model_dirty = true;
  };
  callbacks.on_floating_released = [this]() {
    m_dock_manager.endFloatingInteraction();
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  };
  callbacks.on_tab_pressed = [this](DockId widget_id, float x, float y) {
    m_dock_manager.beginDrag(widget_id, glm::vec2{x, y});
    hideNativeFloatForActiveTabDrag();
    m_docking_model_dirty = true;
  };
  callbacks.on_tab_moved = [this](float x, float y) {
    if (m_dock_manager.dragNeedsGlobalPointerPoll()) {
      return;
    }
    m_dock_manager.handleDragMove(glm::vec2{x, y});
    m_docking_model_dirty = true;
  };
  callbacks.on_tab_released = [this](float x, float y) {
    if (m_dock_manager.dragNeedsGlobalPointerPoll()) {
      return;
    }
    m_dock_manager.handleDragMove(glm::vec2{x, y});
    restoreHiddenNativeFloatAfterTabDrag();
    m_dock_manager.endDrag();
    m_docking_model_dirty = true;
    noteDockLayoutSettled();
  };
  callbacks.on_hierarchy_entity_selected = [this](int entity_id) {
    g_runtime_global_context.setContentBrowserHasInputFocus(false);
    m_hierarchy_handled_by_slint = true;
    if (const auto host = m_ui_host.lock()) {
      UiSelectionMode mode = UiSelectionMode::replace;
      const SDL_Keymod mods = SDL_GetModState();
      if ((mods & SDL_KMOD_CTRL) != 0) {
        mode = UiSelectionMode::toggle;
      } else if ((mods & SDL_KMOD_SHIFT) != 0) {
        mode = UiSelectionMode::add;
      }
      host->enqueue(UiEvent::selectEntity(static_cast<EntityId>(entity_id), mode));
    }
  };
  callbacks.on_hierarchy_entity_context_selected = [this](int entity_id) {
    applyHierarchyContextSelect(entity_id);
  };
  callbacks.on_hierarchy_entity_toggle = [this](int entity_id) {
    m_hierarchy_handled_by_slint = true;
    if (const auto host = m_ui_host.lock()) {
      host->enqueue(UiEvent::toggleHierarchyNode(static_cast<EntityId>(entity_id)));
    }
  };
  callbacks.on_hierarchy_create_requested =
      [this](int parent_id, const slint::SharedString& kind) {
        applyHierarchyCreateRequested(parent_id, eastl::string(kind.data()));
      };
  callbacks.on_hierarchy_delete_requested =
      [this](int entity_id) { applyHierarchyDeleteRequested(entity_id); };
  callbacks.on_hierarchy_icon_pressed =
      [this](int entity_id, float mouse_x, float row_width) {
        handleHierarchyIconPressed(entity_id, mouse_x, row_width);
      };
  callbacks.on_hierarchy_active_checkbox_clicked = [this](int entity_id) {
    const auto services = lockServices();
    if (!services || !services->scene) {
      return;
    }
    commitHierarchyActiveCheckbox(services->scene->getActiveInstance(),
                                  static_cast<EntityId>(entity_id));
  };
  callbacks.on_hierarchy_active_toggle_requested = [this]() {
    if (g_runtime_global_context.inlineRenameActive()) {
      return;
    }
    const auto services = lockServices();
    if (!services || !services->scene) {
      return;
    }
    commitHierarchyActiveToggle(services->scene->getActiveInstance());
  };
  callbacks.on_inspector_object_active_toggled = [this]() {
    const auto services = lockServices();
    if (!services || !services->scene) {
      return;
    }
    commitInspectorActiveCheckbox(services->scene->getActiveInstance());
  };
  callbacks.on_inspector_activated = [this]() { onInspectorActivated(); };
  callbacks.on_mesh_expand_hierarchy_toggled = [this](bool checked) {
    commitMeshExpandHierarchy(checked);
  };
  callbacks.on_mesh_material_unlit_toggled = [this](bool checked) {
    commitMeshMaterialUnlit(checked);
  };
  callbacks.on_mesh_material_double_sided_toggled = [this](bool checked) {
    commitMeshMaterialDoubleSided(checked);
  };
  callbacks.on_mesh_material_scalar_committed =
      [this](int field, float a, float b, float c, float d, bool commit) {
        applyMeshMaterialScalar(field, a, b, c, d, commit);
      };
  callbacks.on_color_hex_entered =
      [this](int target, const slint::SharedString& hex) {
        applyInspectorColorHex(target, hex);
      };
  callbacks.on_mesh_material_reset_requested = [this]() { commitMeshMaterialReset(); };
  callbacks.on_mesh_slot_pick_requested = [this](int slot) { commitMeshSlotPick(slot); };
  callbacks.on_mesh_slot_clear_requested = [this](int slot) { commitMeshSlotClear(slot); };
  callbacks.on_mesh_slot_drop_requested = [this](int slot, const slint::SharedString& path) {
    commitMeshSlotDrop(slot, eastl::string(path.data()));
  };
  callbacks.on_inspector_animation_clip_drop_requested =
      [this](int drop_target, const slint::SharedString& path) {
        commitAnimationClipDrop(drop_target, eastl::string(path.data()));
      };
  callbacks.on_inspector_transform_edited = [this]() {
    if (const auto host = m_ui_host.lock()) {
      host->enqueue(UiEvent::simple(UiEventKind::inspectorTransformEdited));
    }
  };
  callbacks.on_inspector_field_focus_changed = [this](int field_id, bool focused) {
    if (focused) {
      m_inspector_focused_field = field_id;
      m_inspector_last_edited_field = field_id;
    } else if (m_inspector_focused_field == field_id) {
      m_inspector_focused_field = -1;
    }
  };
  callbacks.on_inspector_field_text_committed =
      [this](int field_id, const slint::SharedString& text) {
        if (m_window_component) {
          // Reuse main-window handler path via the same enqueue after property set.
          // Floating edits update the floating component; sync main then apply.
          char* end = nullptr;
          const float parsed = std::strtof(text.data(), &end);
          if (end == text.data()) {
            m_inspector_focused_field = -1;
            syncInspectorFromSelection();
            return;
          }
          m_inspector_last_edited_field = field_id;
          m_inspector_focused_field = -1;
          auto& ui = *m_window_component;
          switch (field_id) {
            case 0:
              ui->set_inspector_pos_x(parsed);
              ui->set_inspector_pos_x_mixed(false);
              break;
            case 1:
              ui->set_inspector_pos_y(parsed);
              ui->set_inspector_pos_y_mixed(false);
              break;
            case 2:
              ui->set_inspector_pos_z(parsed);
              ui->set_inspector_pos_z_mixed(false);
              break;
            case 3:
              ui->set_inspector_rot_x(parsed);
              ui->set_inspector_rot_x_mixed(false);
              break;
            case 4:
              ui->set_inspector_rot_y(parsed);
              ui->set_inspector_rot_y_mixed(false);
              break;
            case 5:
              ui->set_inspector_rot_z(parsed);
              ui->set_inspector_rot_z_mixed(false);
              break;
            case 6:
              ui->set_inspector_scale_x(parsed);
              ui->set_inspector_scale_x_mixed(false);
              break;
            case 7:
              ui->set_inspector_scale_y(parsed);
              ui->set_inspector_scale_y_mixed(false);
              break;
            case 8:
              ui->set_inspector_scale_z(parsed);
              ui->set_inspector_scale_z_mixed(false);
              break;
            case 9:
              ui->set_inspector_quat_x(parsed);
              break;
            case 10:
              ui->set_inspector_quat_y(parsed);
              break;
            case 11:
              ui->set_inspector_quat_z(parsed);
              break;
            case 12:
              ui->set_inspector_quat_w(parsed);
              break;
            default:
              break;
          }
        }
        if (const auto host = m_ui_host.lock()) {
          host->enqueue(UiEvent::simple(UiEventKind::inspectorTransformEdited));
        }
      };
  callbacks.on_inspector_rotation_mode_changed = [this](bool euler) {
    m_inspector_rotation_mode = euler ? InspectorRotationEditMode::euler
                                      : InspectorRotationEditMode::quaternion;
    if (m_window_component) {
      (*m_window_component)->set_inspector_rotation_edit_mode_euler(euler);
    }
    m_inspector_focused_field = -1;
    syncInspectorFromSelection();
  };
  callbacks.on_inspector_scale_link_toggled = [this](bool linked) {
    m_inspector_scale_link = linked;
    if (m_window_component) {
      (*m_window_component)->set_inspector_scale_link_enabled(linked);
    }
  };
  callbacks.on_inspector_multi_edit_mode_changed = [this](bool absolute) {
    m_inspector_multi_edit_mode = absolute ? InspectorMultiEditMode::absolute
                                           : InspectorMultiEditMode::delta;
    if (m_window_component) {
      (*m_window_component)->set_inspector_multi_edit_absolute(absolute);
    }
    m_inspector_focused_field = -1;
    syncInspectorFromSelection();
  };
  callbacks.on_inspector_add_behaviour = [this](const slint::SharedString& type) {
    applyInspectorAddBehaviour(eastl::string(type.data()));
  };
  callbacks.on_inspector_remove_behaviour = [this](int behaviour_id) {
    applyInspectorRemoveBehaviour(static_cast<BehaviourId>(behaviour_id));
  };
  callbacks.on_inspector_reorder_behaviour = [this](int from_index, int to_index) {
    applyInspectorReorderBehaviours(static_cast<size_t>(from_index),
                                    static_cast<size_t>(to_index));
  };
  callbacks.on_inspector_open_behaviour_script =
      [this](const slint::SharedString& type_name) {
        if (auto host = m_ui_host.lock()) {
          host->enqueue(
              UiEvent::withPath(UiEventKind::openBehaviourInExternalEditor,
                                eastl::string(type_name.data())));
        }
      };
  callbacks.on_inspector_commit_behaviour_prop =
      [this](int behaviour_id, const slint::SharedString& key,
             const slint::SharedString& text, float number, bool flag, bool commit) {
        applyInspectorBehaviourPropertyCommit(static_cast<BehaviourId>(behaviour_id),
                                             eastl::string(key.data()), eastl::string{},
                                             eastl::string(text.data()), number, flag,
                                             commit);
      };
  callbacks.on_inspector_add_skeleton_modifier = [this](const slint::SharedString& type) {
    applyInspectorAddSkeletonModifier(eastl::string(type.data()));
  };
  callbacks.on_inspector_remove_skeleton_modifier = [this](int modifier_index) {
    applyInspectorRemoveSkeletonModifier(static_cast<size_t>(modifier_index));
  };
  callbacks.on_inspector_reorder_skeleton_modifier = [this](int from_index, int to_index) {
    applyInspectorReorderSkeletonModifiers(static_cast<size_t>(from_index),
                                           static_cast<size_t>(to_index));
  };
  callbacks.on_inspector_set_skeleton_modifier_enabled = [this](int modifier_index, bool enabled) {
    applyInspectorSkeletonModifierEnabledCommit(static_cast<size_t>(modifier_index), enabled);
  };
  callbacks.on_inspector_commit_skeleton_modifier_field =
      [this](int modifier_index, const slint::SharedString& key,
             const slint::SharedString& text, float number, bool flag, bool commit) {
        applyInspectorSkeletonModifierFieldCommit(static_cast<size_t>(modifier_index),
                                                eastl::string(key.data()),
                                                eastl::string(text.data()), number, flag,
                                                commit);
      };
  callbacks.on_inspector_sync_from_float = [this](const NativeFloatPanelSnapshot& back) {
    if (!m_window_component) {
      return;
    }
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    auto& main = *(*m_window_component);
    main.set_inspector_camera_fov(back.inspector_camera_fov);
    main.set_inspector_camera_near(back.inspector_camera_near);
    main.set_inspector_camera_far(back.inspector_camera_far);
    main.set_inspector_camera_is_main(back.inspector_camera_is_main);
    main.set_inspector_camera_dof_enabled(back.inspector_camera_dof_enabled);
    main.set_inspector_camera_dof_near(back.inspector_camera_dof_near);
    main.set_inspector_camera_dof_transition(back.inspector_camera_dof_transition);
    main.set_inspector_camera_dof_amount(back.inspector_camera_dof_amount);
    main.set_inspector_follow_enabled(back.inspector_follow_enabled);
    main.set_inspector_follow_mode(slint::SharedString(back.inspector_follow_mode.c_str()));
    main.set_inspector_follow_hybrid_blend(back.inspector_follow_hybrid_blend);
    main.set_inspector_follow_smoothing(back.inspector_follow_smoothing);
    main.set_inspector_follow_near_arm(back.inspector_follow_near_arm);
    main.set_inspector_follow_far_arm(back.inspector_follow_far_arm);
    main.set_inspector_follow_near_pitch(back.inspector_follow_near_pitch);
    main.set_inspector_follow_far_pitch(back.inspector_follow_far_pitch);
    main.set_inspector_follow_near_fov(back.inspector_follow_near_fov);
    main.set_inspector_follow_far_fov(back.inspector_follow_far_fov);
    main.set_inspector_follow_look_height(back.inspector_follow_look_height);
    main.set_inspector_follow_zoom_threshold(back.inspector_follow_zoom_threshold);
    main.set_inspector_follow_max_tether(back.inspector_follow_max_tether);
    main.set_inspector_follow_close_share(back.inspector_follow_close_share);
    main.set_inspector_follow_far_share(back.inspector_follow_far_share);
    main.set_inspector_follow_pan_limit(back.inspector_follow_pan_limit);
    main.set_inspector_follow_dof_enabled(back.inspector_follow_dof_enabled);
    main.set_inspector_follow_dof_transition(back.inspector_follow_dof_transition);
    main.set_inspector_follow_dof_amount(back.inspector_follow_dof_amount);
    main.set_inspector_follow_primary_group(
        slint::SharedString(back.inspector_follow_primary_group.c_str()));
    main.set_inspector_follow_secondary_group(
        slint::SharedString(back.inspector_follow_secondary_group.c_str()));
    main.set_inspector_tether_enabled(back.inspector_tether_enabled);
    main.set_inspector_tether_primary_group(
        slint::SharedString(back.inspector_tether_primary_group.c_str()));
    main.set_inspector_tether_handler_group(
        slint::SharedString(back.inspector_tether_handler_group.c_str()));
    main.set_inspector_tether_pivot_group(
        slint::SharedString(back.inspector_tether_pivot_group.c_str()));
    main.set_inspector_tether_secured_anchor(
        slint::SharedString(back.inspector_tether_secured_anchor.c_str()));
    main.set_inspector_tether_max_length(back.inspector_tether_max_length);
    main.set_inspector_tether_locking_threshold(back.inspector_tether_locking_threshold);
    main.set_inspector_tether_ribbon_width(back.inspector_tether_ribbon_width);
    main.set_inspector_tether_color_r(back.inspector_tether_color_r);
    main.set_inspector_tether_color_g(back.inspector_tether_color_g);
    main.set_inspector_tether_color_b(back.inspector_tether_color_b);
    main.set_inspector_tether_fixed_height(back.inspector_tether_fixed_height);
    main.set_inspector_tether_start_secured(back.inspector_tether_start_secured);
    main.set_inspector_light_type(back.inspector_light_type);
    main.set_inspector_light_color_r(back.inspector_light_color_r);
    main.set_inspector_light_color_g(back.inspector_light_color_g);
    main.set_inspector_light_color_b(back.inspector_light_color_b);
    main.set_inspector_light_intensity(back.inspector_light_intensity);
    main.set_inspector_light_enabled(back.inspector_light_enabled);
    main.set_inspector_light_negative(back.inspector_light_negative);
    main.set_inspector_light_contribution(back.inspector_light_contribution);
    main.set_inspector_light_range(back.inspector_light_range);
    main.set_inspector_light_inner_cone(back.inspector_light_inner_cone);
    main.set_inspector_light_outer_cone(back.inspector_light_outer_cone);
    main.set_inspector_light_width(back.inspector_light_width);
    main.set_inspector_light_height(back.inspector_light_height);
    main.set_inspector_light_volumetric_fog_energy(back.inspector_light_volumetric_fog_energy);
    main.set_inspector_light_linking_text(
        slint::SharedString(back.inspector_light_linking_text.c_str()));
    main.set_inspector_fog_enabled(back.inspector_fog_enabled);
    main.set_inspector_fog_volumetric_enabled(back.inspector_fog_volumetric_enabled);
    main.set_inspector_fog_density(back.inspector_fog_density);
    main.set_inspector_fog_height_falloff(back.inspector_fog_height_falloff);
    main.set_inspector_fog_view_distance(back.inspector_fog_view_distance);
    main.set_inspector_fog_albedo_r(back.inspector_fog_albedo_r);
    main.set_inspector_fog_albedo_g(back.inspector_fog_albedo_g);
    main.set_inspector_fog_albedo_b(back.inspector_fog_albedo_b);
    main.set_inspector_fog_g(back.inspector_fog_g);
    main.set_inspector_fog_emission_r(back.inspector_fog_emission_r);
    main.set_inspector_fog_emission_g(back.inspector_fog_emission_g);
    main.set_inspector_fog_emission_b(back.inspector_fog_emission_b);
    main.set_inspector_fog_emission_energy(back.inspector_fog_emission_energy);
    main.set_inspector_fog_ambient_inject(back.inspector_fog_ambient_inject);
    main.set_inspector_env_enabled(back.inspector_env_enabled);
    main.set_inspector_env_sky_enabled(back.inspector_env_sky_enabled);
    main.set_inspector_env_ssao_enabled(back.inspector_env_ssao_enabled);
    main.set_inspector_env_sdfgi_enabled(back.inspector_env_sdfgi_enabled);
    main.set_inspector_env_glow_enabled(back.inspector_env_glow_enabled);
    main.set_inspector_env_lut_enabled(back.inspector_env_lut_enabled);
    main.set_inspector_env_tonemap_mode(back.inspector_env_tonemap_mode);
    main.set_inspector_env_sky_top_r(back.inspector_env_sky_top_r);
    main.set_inspector_env_sky_top_g(back.inspector_env_sky_top_g);
    main.set_inspector_env_sky_top_b(back.inspector_env_sky_top_b);
    main.set_inspector_env_sky_horizon_r(back.inspector_env_sky_horizon_r);
    main.set_inspector_env_sky_horizon_g(back.inspector_env_sky_horizon_g);
    main.set_inspector_env_sky_horizon_b(back.inspector_env_sky_horizon_b);
    main.set_inspector_env_sky_curve(back.inspector_env_sky_curve);
    main.set_inspector_env_sky_energy(back.inspector_env_sky_energy);
    main.set_inspector_env_bg_color_r(back.inspector_env_bg_color_r);
    main.set_inspector_env_bg_color_g(back.inspector_env_bg_color_g);
    main.set_inspector_env_bg_color_b(back.inspector_env_bg_color_b);
    main.set_inspector_env_bg_energy(back.inspector_env_bg_energy);
    main.set_inspector_env_ssao_radius(back.inspector_env_ssao_radius);
    main.set_inspector_env_ssao_intensity(back.inspector_env_ssao_intensity);
    main.set_inspector_env_ssao_power(back.inspector_env_ssao_power);
    main.set_inspector_env_ssao_strength(back.inspector_env_ssao_strength);
    main.set_inspector_env_glow_strength(back.inspector_env_glow_strength);
    main.set_inspector_env_glow_bloom(back.inspector_env_glow_bloom);
    main.set_inspector_env_glow_level3(back.inspector_env_glow_level3);
    main.set_inspector_env_color_lut_path(
        slint::SharedString(back.inspector_env_color_lut_path.c_str()));
    main.set_mesh_expand_hierarchy(back.mesh_expand_hierarchy);
    main.set_mesh_material_unlit(back.mesh_material_unlit);
    main.set_mesh_material_double_sided(back.mesh_material_double_sided);
  };
  callbacks.on_inspector_camera_edited = [this](bool commit) { applyInspectorCamera(commit); };
  callbacks.on_inspector_camera_follow_edited = [this](bool commit) {
    applyInspectorCameraFollow(commit);
  };
  callbacks.on_inspector_tether_edited = [this](bool commit) {
    applyInspectorTether(commit);
  };
  callbacks.on_inspector_light_edited = [this](bool commit) { applyInspectorLight(commit); };
  callbacks.on_inspector_fog_edited = [this](bool commit) { applyInspectorFog(commit); };
  callbacks.on_inspector_environment_edited = [this](bool commit) {
    applyInspectorEnvironment(commit);
  };
  callbacks.on_inspector_collider_edited = [this](bool commit) {
    applyInspectorCollider(commit);
  };
  callbacks.on_inspector_character_controller_edited = [this](bool commit) {
    applyInspectorCharacterController(commit);
  };
  callbacks.on_inspector_groups_edited = [this]() { applyInspectorGroups(); };
  callbacks.on_inspector_add_unique_attachment =
      [this](const slint::SharedString& kind) {
        applyInspectorAddUniqueAttachment(eastl::string(kind.data()));
      };
  callbacks.on_inspector_remove_unique_attachment =
      [this](const slint::SharedString& kind) {
        applyInspectorRemoveUniqueAttachment(eastl::string(kind.data()));
      };
  callbacks.on_inspector_add_clip = [this]() { applyInspectorAddClipRow(); };
  callbacks.on_inspector_remove_clip = [this](int entry_index) {
    applyInspectorRemoveClipRow(entry_index);
  };
  callbacks.on_inspector_commit_animation_clip =
      [this](int entry_index, const slint::SharedString& clip_name,
             const slint::SharedString& clip_guid) {
        applyInspectorAnimationClipCommit(entry_index, eastl::string(clip_name.data()),
                                        eastl::string(clip_guid.data()));
      };
  callbacks.on_inspector_open_clip_picker = [this](int target_index) {
    applyInspectorOpenClipPicker(target_index);
  };
  callbacks.on_inspector_pick_clip_choice =
      [this](const slint::SharedString& guid, const slint::SharedString& stem,
             const slint::SharedString& display) {
        applyInspectorPickClipChoice(eastl::string(guid.data()),
                                     eastl::string(stem.data()),
                                     eastl::string(display.data()));
      };
  callbacks.on_browser_folder_selected = UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, const slint::SharedString& path) {
        g_runtime_global_context.setContentBrowserHasInputFocus(true);
        m_tree_folder_handled_by_slint = true;
        clearBrowserGridSelection();
        host.enqueue(UiEvent::withPath(UiEventKind::browserFolderSelected,
                                     eastl::string(path.data())));
      });
  callbacks.on_browser_folder_toggle = UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, const slint::SharedString& path) {
        m_tree_folder_handled_by_slint = true;
        host.enqueue(UiEvent::withPath(UiEventKind::browserFolderToggle,
                                     eastl::string(path.data())));
      });
  callbacks.on_browser_refresh_requested = [this]() { requestContentBrowserButtonRefresh(); };
  callbacks.on_browser_import_requested = [this]() { queueOpenImportFileDialog(); };
  callbacks.on_browser_new_scene_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::newSceneAsset,
                                       eastl::string(path.data())));
      });
  callbacks.on_browser_new_folder_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::newFolder,
                                       eastl::string(path.data())));
      });
  callbacks.on_browser_rename_requested = UiCallbackBinder::bind(
      m_ui_host, [this](UiHost& host, const slint::SharedString& path) {
        if (m_browser_selected_grid_paths.size() > 1) {
          return;
        }
        host.enqueue(UiEvent::withPath(UiEventKind::browserRename,
                                       eastl::string(path.data())));
      });
  callbacks.on_browser_delete_requested =
      [this](const slint::SharedString& path) {
        requestBrowserDelete(eastl::string(path.data()));
      };
  callbacks.on_history_filter_changed = [this](bool scene, bool global) {
    if (m_window_component) {
      auto& ui = *m_window_component->operator->();
      ui.set_history_filter_scene(scene);
      ui.set_history_filter_global(global);
    }
    m_history_panel_filter_scene = !scene;
    syncHistoryPanel();
    syncConsolePanel();
  };
  callbacks.on_history_entry_clicked = [this](int stack, int index) {
    jumpHistory(stack, index);
  };
  callbacks.on_console_clear_clicked = [this]() {
    ConsoleRing::instance().clear();
    syncConsolePanel();
  };
  callbacks.on_console_collapse_toggled = [this](bool collapse) {
    consoleViewSettings().collapse = collapse;
    if (m_window_component) {
      m_window_component->operator->()->set_console_collapse(collapse);
    }
    syncConsolePanel();
  };
  callbacks.on_console_clear_on_play_toggled = [this](bool enabled) {
    consoleViewSettings().clear_on_play = enabled;
    if (m_window_component) {
      m_window_component->operator->()->set_console_clear_on_play(enabled);
    }
    if (PlaySessionController* session =
            g_runtime_global_context.m_play_session.get()) {
      session->setClearOnPlay(enabled);
    }
  };
  callbacks.on_console_error_pause_toggled = [this](bool enabled) {
    consoleViewSettings().error_pause = enabled;
    if (m_window_component) {
      m_window_component->operator->()->set_console_error_pause(enabled);
    }
    if (PlaySessionController* session =
            g_runtime_global_context.m_play_session.get()) {
      session->setErrorPause(enabled);
    }
  };
  callbacks.on_console_filter_changed = [this](bool log, bool warning,
                                               bool error) {
    consoleViewSettings().show_log = log;
    consoleViewSettings().show_warning = warning;
    consoleViewSettings().show_error = error;
    if (m_window_component) {
      auto& ui = *m_window_component->operator->();
      ui.set_console_filter_log(log);
      ui.set_console_filter_warning(warning);
      ui.set_console_filter_error(error);
    }
    syncConsolePanel();
  };
  callbacks.on_console_search_edited = [this](const slint::SharedString& text) {
    consoleViewSettings().search = text.data();
    if (m_window_component) {
      m_window_component->operator->()->set_console_search_text(text);
    }
    syncConsolePanel();
  };
  callbacks.on_console_row_selected = [this](int index) {
    if (m_window_component) {
      m_window_component->operator->()->set_console_selected_index(index);
    }
    consoleViewSettings().selected = index;
    syncConsolePanel();
  };
  callbacks.on_browser_inline_rename_commit =
      [this](const slint::SharedString& name) {
        commitBrowserInlineRename(eastl::string(name.data()));
      };
  callbacks.on_browser_inline_rename_cancel = [this]() {
    cancelBrowserInlineRename();
  };
  callbacks.on_browser_grid_select =
      [this](const slint::SharedString& path, bool ctrl, bool shift) {
        applyBrowserGridSelection(eastl::string(path.data()), ctrl, shift);
      };
  callbacks.on_browser_item_double_clicked =
      [this](const slint::SharedString& path) {
        if (auto host = m_ui_host.lock()) {
          host->enqueue(
              UiEvent::withPath(UiEventKind::openScriptInExternalEditor,
                                eastl::string(path.data())));
        }
      };
  callbacks.on_browser_sort_clicked = [this](int column) {
    applyBrowserGridSort(column);
  };
  callbacks.on_browser_item_press = [this](const slint::SharedString& path, float x, float y) {
    const auto services = lockServices();
    if (!services || !services->content_browser) {
      return;
    }
    services->content_browser->dragController().beginPress(eastl::string(path.data()), x, y);
    m_drop_highlight_path.clear();
    m_viewport_drop_active = false;
    if (m_window_component) {
      auto& ui = *m_window_component->operator->();
      ui.set_browser_drop_highlight_path(slint::SharedString());
      ui.set_browser_viewport_drop_active(false);
    }
  };
  callbacks.on_browser_item_move = [this](const slint::SharedString& path, float x, float y) {
    (void)path;
    const auto services = lockServices();
    if (!services || !services->content_browser) {
      return;
    }
    services->content_browser->dragController().updateMove(x, y);
  };
  callbacks.on_browser_item_release = [this](const slint::SharedString& path, float x, float y) {
    (void)path;
    (void)x;
    (void)y;
    finishContentBrowserDragAtCursor();
  };
  callbacks.on_browser_search_changed = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& text) {
        host.enqueue(UiEvent::withPath(UiEventKind::browserSearchChanged,
                                     eastl::string(text.data())));
      });
  callbacks.on_browser_path_segment_clicked = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host, const slint::SharedString& path) {
        host.enqueue(UiEvent::withPath(UiEventKind::browserPathSegmentClicked,
                                     eastl::string(path.data())));
      });
  callbacks.on_anim_preview_play_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewPlay));
      });
  callbacks.on_anim_preview_pause_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewPause));
      });
  callbacks.on_anim_preview_stop_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewStop));
      });
  callbacks.on_anim_preview_loop_toggled = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewLoopToggle));
      });
  callbacks.on_anim_preview_params_edited = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewParamsEdited));
      });
  callbacks.on_anim_preview_timescale_pressed = [this]() {
    if (AnimationPreviewController* preview =
            g_runtime_global_context.m_animation_preview.get()) {
      m_anim_timescale_before = preview->timeScale();
      m_anim_timescale_dragging = true;
    }
  };
  callbacks.on_anim_preview_timescale_edited = [this]() {
    applyAnimationPreviewLiveTimeScale();
  };
  callbacks.on_anim_preview_sync_fire_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewSyncFire));
      });
  callbacks.on_anim_preview_enter_cine_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewEnterCine));
      });
  callbacks.on_anim_preview_end_cine_requested = UiCallbackBinder::bind(
      m_ui_host, [](UiHost& host) {
        host.enqueue(UiEvent::simple(UiEventKind::animPreviewEndCine));
      });
  callbacks.on_anim_preview_seeked = [this](float seconds) {
    applyAnimationPreviewSeek(seconds);
  };
  callbacks.on_anim_preview_fire_target_changed =
      [this](const slint::SharedString& name) {
        applyAnimationPreviewClipChoice(name);
      };
  // Session chrome: filter and fold never reach Document History.
  callbacks.on_anim_preview_anatomy_filter_changed =
      [this](const slint::SharedString& query) {
        if (AnimationPreviewController* preview =
                g_runtime_global_context.m_animation_preview.get()) {
          preview->setAnatomyFilter(eastl::string(query.data()));
        }
        syncAnimationWindowClipAnatomy(false);
      };
  callbacks.on_anim_preview_anatomy_group_toggled =
      [this](const slint::SharedString& bone_name) {
        if (AnimationPreviewController* preview =
                g_runtime_global_context.m_animation_preview.get()) {
          preview->toggleAnatomyGroup(eastl::string(bone_name.data()));
        }
        syncAnimationWindowClipAnatomy(false);
      };
  bindFloatingAnimationWindowEditorCallbacks(callbacks);
  m_floating_host.setCallbacks(eastl::move(callbacks));
}

void SlintSystem::setPendingSlintChildWindow(SDL_Window* window) {
  if (g_slint_platform_instance != nullptr) {
    g_slint_platform_instance->setPendingChildWindow(window);
  }
}

void SlintSystem::unregisterSlintChildAdapter(SDL_Window* window) {
  if (g_slint_platform_instance != nullptr) {
    g_slint_platform_instance->unregisterChildAdapter(window);
  }
}

SlintSystem::SlintWindowAdapter* SlintSystem::slintAdapterForWindow(
    const SDL_WindowID window_id) const {
  if (g_slint_platform_instance == nullptr) {
    return nullptr;
  }
  return g_slint_platform_instance->adapterForWindowId(window_id);
}

void SlintSystem::renderSlintAdapter(SlintWindowAdapter* adapter) {
  if (!adapter) {
    return;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    adapter->pollDrawableSize();
    adapter->commitWindowSize(false);
    adapter->renderIfNeeded();
  } catch (...) {
  }
}

namespace {

SDL_Cursor* cachedSystemCursor(SDL_SystemCursor id) {
  static SDL_Cursor* cache[32]{};
  const size_t idx = static_cast<size_t>(id);
  if (idx < 32 && cache[idx] != nullptr) {
    return cache[idx];
  }
  SDL_Cursor* cursor = SDL_CreateSystemCursor(id);
  if (idx < 32) {
    cache[idx] = cursor;
  }
  return cursor;
}

DockResizeEdge hitFloatResizeEdge(float width, float height, float x, float y) {
  // Keep in sync with DockChromeMetrics.bar-height in docking_panel.slint
  constexpr float k_chrome_top = 32.0f;
  constexpr float k_edge = 5.0f;
  constexpr float k_grip = 14.0f;

  if (y < k_chrome_top || width <= 0.0f || height <= k_chrome_top) {
    return DockResizeEdge::none;
  }

  if (x >= width - k_grip && y >= height - k_grip) {
    return DockResizeEdge::south_east;
  }

  const bool in_content_y = y >= k_chrome_top + k_edge && y < height - k_edge;
  const bool in_content_x = x >= k_edge && x < width - k_edge;

  if (y < k_chrome_top + k_edge && x <= k_edge) {
    return DockResizeEdge::north_west;
  }
  if (y < k_chrome_top + k_edge && x >= width - k_edge) {
    return DockResizeEdge::north_east;
  }
  if (y >= height - k_edge && x <= k_edge) {
    return DockResizeEdge::south_west;
  }
  if (y < k_chrome_top + k_edge && in_content_x) {
    return DockResizeEdge::north;
  }
  if (y >= height - k_edge && in_content_x) {
    return DockResizeEdge::south;
  }
  if (x <= k_edge && in_content_y) {
    return DockResizeEdge::west;
  }
  if (x >= width - k_edge && in_content_y) {
    return DockResizeEdge::east;
  }
  return DockResizeEdge::none;
}

SDL_Cursor* cursorForResizeEdge(DockResizeEdge edge) {
  switch (edge) {
    case DockResizeEdge::east:
    case DockResizeEdge::west:
      return cachedSystemCursor(SDL_SYSTEM_CURSOR_EW_RESIZE);
    case DockResizeEdge::north:
    case DockResizeEdge::south:
      return cachedSystemCursor(SDL_SYSTEM_CURSOR_NS_RESIZE);
    case DockResizeEdge::south_east:
    case DockResizeEdge::north_west:
      return cachedSystemCursor(SDL_SYSTEM_CURSOR_NWSE_RESIZE);
    case DockResizeEdge::north_east:
    case DockResizeEdge::south_west:
      return cachedSystemCursor(SDL_SYSTEM_CURSOR_NESW_RESIZE);
    default:
      return cachedSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
  }
}

}  // namespace

void SlintSystem::updateNativeFloatResizeCursor(SlintWindowAdapter* adapter, float logical_x,
                                                float logical_y) {
  if (!adapter || !adapter->isChildWindow()) {
    return;
  }
  SDL_Window* window = adapter->boundWindow();
  if (!window) {
    return;
  }
  int logical_w = 0;
  int logical_h = 0;
  SDL_GetWindowSize(window, &logical_w, &logical_h);
  if (logical_w <= 0 || logical_h <= 0) {
    return;
  }

  constexpr float k_title_h = 22.0f;
  if (logical_y < k_title_h) {
    SDL_SetCursor(cachedSystemCursor(SDL_SYSTEM_CURSOR_MOVE));
    return;
  }

  const DockResizeEdge edge = hitFloatResizeEdge(static_cast<float>(logical_w),
                                                static_cast<float>(logical_h), logical_x,
                                                logical_y);
  SDL_SetCursor(cursorForResizeEdge(edge));
}

void SlintSystem::clearNativeFloatResizeCursor() {
  SDL_SetCursor(cachedSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT));
}

bool SlintSystem::processSlintAdapterEvent(SlintWindowAdapter* adapter,
                                           const SDL_Event& event) {
  if (!adapter) {
    return false;
  }
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    slint::Window& window = adapter->window();
    const SDL_WindowID window_id = adapter->windowId();
    if (window_id == 0) {
      return false;
    }

    auto mapPointer = [adapter](float x, float y) -> slint::LogicalPosition {
      const eastl::array<float, 2> logical =
          mapSdlWindowPointerToLogical(adapter->boundWindow(), x, y);
      return slint::LogicalPosition({logical[0], logical[1]});
    };

    switch (event.type) {
      case SDL_EVENT_WINDOW_RESIZED:
      case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        if (event.window.windowID == window_id) {
          adapter->pollDrawableSize();
          adapter->commitWindowSize(true);
          adapter->request_redraw();
        }
        break;
      case SDL_EVENT_WINDOW_FOCUS_GAINED:
        if (event.window.windowID == window_id) {
          window.dispatch_window_active_changed_event(true);
        }
        break;
      case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (event.window.windowID == window_id) {
          window.dispatch_window_active_changed_event(false);
        }
        break;
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (event.window.windowID == window_id) {
          window.dispatch_close_requested_event();
        }
        break;
      case SDL_EVENT_MOUSE_MOTION:
        if (event.motion.windowID == window_id) {
          const eastl::array<float, 2> logical =
              mapSdlWindowPointerToLogical(adapter->boundWindow(),
                                           static_cast<float>(event.motion.x),
                                           static_cast<float>(event.motion.y));
          m_design_pointer_x = logical[0];
          window.dispatch_pointer_move_event(
              slint::LogicalPosition({logical[0], logical[1]}));
          if (adapter->isChildWindow()) {
            updateNativeFloatResizeCursor(adapter, logical[0], logical[1]);
          }
        }
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event.button.windowID == window_id) {
          const slint::LogicalPosition pressed =
              mapPointer(static_cast<float>(event.button.x),
                         static_cast<float>(event.button.y));
          m_design_pointer_x = pressed.x;
          window.dispatch_pointer_press_event(pressed, mapPointerButton(event.button.button));
        }
        break;
      case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.windowID == window_id) {
          const slint::LogicalPosition released =
              mapPointer(static_cast<float>(event.button.x),
                         static_cast<float>(event.button.y));
          m_design_pointer_x = released.x;
          window.dispatch_pointer_release_event(released, mapPointerButton(event.button.button));
          if (adapter->isChildWindow()) {
            clearNativeFloatResizeCursor();
          }
        }
        break;
      case SDL_EVENT_MOUSE_WHEEL:
        if (event.wheel.windowID == window_id) {
          window.dispatch_pointer_scroll_event(
              mapPointer(static_cast<float>(event.wheel.mouse_x),
                         static_cast<float>(event.wheel.mouse_y)),
              static_cast<float>(event.wheel.x), static_cast<float>(event.wheel.y));
        }
        break;
      case SDL_EVENT_KEY_DOWN:
        if (event.key.windowID == window_id) {
          if (!event.key.repeat && event.key.key == SDLK_ESCAPE &&
              isContentBrowserDragActive()) {
            cancelContentBrowserDrag();
            break;
          }
          if (!event.key.repeat && event.key.key == SDLK_BACKSPACE &&
            m_player_hud_mode && m_player_hud_component &&
            GameShell::instance().settingsVisible()) {
          auto& ui = *m_player_hud_component->operator->();
          m_player_hud_binding.pull(ui, m_player_hud_vm);
          GameShell::instance().resetSettingsPage(m_player_hud_vm.settings_tab);
          copyShellSettingsToHud(GameShell::instance().settings(),
                                 m_player_hud_vm);
          m_player_hud_binding.push(m_player_hud_vm, ui);
          break;
        }
        if (!event.key.repeat && m_player_hud_mode && m_player_hud_component &&
            (GameShell::instance().startVisible() ||
             GameShell::instance().pauseVisible())) {
          if (event.key.key == SDLK_UP || event.key.scancode == SDL_SCANCODE_UP) {
            GameShell::instance().moveMenuFocus(-1);
            break;
          }
          if (event.key.key == SDLK_DOWN || event.key.scancode == SDL_SCANCODE_DOWN) {
            GameShell::instance().moveMenuFocus(1);
            break;
          }
          if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER ||
              event.key.key == SDLK_SPACE ||
              event.key.scancode == SDL_SCANCODE_RETURN ||
              event.key.scancode == SDL_SCANCODE_SPACE) {
            if (GameShell::instance().activateFocusedMenuItem()) {
              break;
            }
          }
        }
        if (!event.key.repeat && event.key.key == SDLK_F2) {
            requestBrowserInlineRename();
          }
          const slint::SharedString text = mapKeycode(event.key.key);
          if (!text.empty()) {
            window.dispatch_key_press_event(text);
          }
        }
        break;
      case SDL_EVENT_KEY_UP:
        if (event.key.windowID == window_id) {
          const slint::SharedString text = mapKeycode(event.key.key);
          if (!text.empty()) {
            window.dispatch_key_release_event(text);
          }
        }
        break;
      default:
        return false;
    }
    return true;
  } catch (...) {
    return false;
  }
}

void SlintSystem::beginFrame() {
  InputPresentPhaseTrace phases("begin-phases");
  if (m_project_manager_mode) {
    try {
      ScopedDispatchGuard guard(m_slint_dispatch_depth);
      ++m_frame_counter;
      slint::platform::update_timers_and_animations();
      if (m_window_adapter) {
        m_window_adapter->pollDrawableSize();
        syncWindowChromeSize();
        m_window_adapter->commitWindowSize(m_force_window_commit);
        m_force_window_commit = false;
      }
    } catch (const std::exception& e) {
      LOG_ERROR("[SlintSystem::beginFrame] project manager: {}", e.what());
    } catch (...) {
      LOG_ERROR("[SlintSystem::beginFrame] project manager: unknown exception");
    }
    return;
  }

  if (m_player_hud_mode) {
    try {
      ScopedDispatchGuard guard(m_slint_dispatch_depth);
      ++m_frame_counter;
      slint::platform::update_timers_and_animations();
      if (m_window_adapter) {
        m_window_adapter->pollDrawableSize();
      }
      // Size Slint root to the HWND before commit — otherwise PlayerHudWindow
      // stays at preferred 1280x720 and letterboxes inside a larger client.
      syncWindowChromeSize();
      if (m_window_adapter) {
        m_window_adapter->commitWindowSize(true);
        m_force_window_commit = false;
      }
      if (m_window_system) {
        eastl::array<int, 2> size = m_window_system->getWindowSize();
        m_cached_viewport_logical_rect.x = 0;
        m_cached_viewport_logical_rect.y = 0;
        m_cached_viewport_logical_rect.width =
            static_cast<uint32_t>(size[0] > 0 ? size[0] : 1);
        m_cached_viewport_logical_rect.height =
            static_cast<uint32_t>(size[1] > 0 ? size[1] : 1);
      }
      syncFrameTimingUi();
      syncGameShell();
      if (frameTimingHudVisible()) {
        markFrameTimingHudDirtyRegion();
        if (m_window_adapter) {
          m_window_adapter->request_redraw();
        }
      }
    } catch (const std::exception& e) {
      LOG_ERROR("[SlintSystem::beginFrame] player HUD: {}", e.what());
    } catch (...) {
      LOG_ERROR("[SlintSystem::beginFrame] player HUD: unknown exception");
    }
    return;
  }

  if (PlaySessionController* session =
          g_runtime_global_context.m_play_session.get()) {
    session->poll();
    if (session->reloadEnabled() && !session->poseOverlay().empty()) {
      noteViewportLiveAuthoring();
      markViewportDirtyRegion();
      if (g_runtime_global_context.m_render_system) {
        g_runtime_global_context.m_render_system->requestViewportRedraw();
      }
    }
    if (m_window_component) {
      try {
        ScopedDispatchGuard guard(m_slint_dispatch_depth);
        auto& ui = *m_window_component;
        ui->set_play_pause_enabled(session->pauseEnabled());
        ui->set_play_stop_enabled(session->stopEnabled());
        ui->set_play_reload_enabled(session->reloadEnabled());
        ui->set_play_session_paused(session->state() ==
                                    PlaySessionState::Paused);
      } catch (...) {
      }
    }
  }

  if (m_pending_file_dialog_is_import) {
    m_pending_file_dialog_is_import = false;
    openImportFileDialog();
  }
  processPendingRenderGraphDialogs();
  phases.mark("sessionMs");

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    m_projection_toggle_consumed_this_frame = false;
    ++m_frame_counter;
    if (m_defer_inline_rename_sync) {
      m_defer_inline_rename_sync = false;
      flushBrowserInlineRenameToSlint();
    }
    updateViewportPacingTier();
    tickAutoHideHover();
    tickGlobalDockPointerPoll();
    processPendingAssetImports();
    phases.mark("pollsMs");
    processCoalescedSdlMouseMotion();
    flushPendingPointerMove();
    phases.mark("pointerMs");
    if (m_pending_content_browser_sync) {
      m_pending_content_browser_sync = false;
      syncContentBrowser();
    }
    phases.mark("browserMs");
    const bool defer_heavy = shouldDeferHeavyFrameWork();
    const bool splitter_interaction = isSplitterResizeInteractionActive();
    if (!defer_heavy) {
      slint::platform::update_timers_and_animations();
    }
    phases.mark("timersMs");
    // Drain after timers so ContextMenuArea popups close before MenuItem
    // callbacks run.
    if (const auto ui_host = m_ui_host.lock()) {
      ui_host->drainEventQueue();
    }
    phases.mark("drainMs");
    if (m_window_adapter) {
      const uint32_t resize_events_this_frame = m_resize_events_pumped;
      m_resize_events_pumped = 0;

      if (resize_events_this_frame > 0) {
        m_resize_cooldown_frames = k_resize_cooldown_frames;
      } else if (m_resize_cooldown_frames > 0) {
        --m_resize_cooldown_frames;
      }

      if (m_pending_win32_chrome_sync) {
        m_pending_win32_chrome_sync = false;
        syncWindowChromeSize();
      }
      if (m_maximize_layout_frames > 0) {
        --m_maximize_layout_frames;
        m_force_window_commit = true;
        m_resize_cooldown_frames = 0;
        if (m_window_system) {
          m_window_system->refreshClientPixelSizeFromHwnd();
        }
        syncWindowChromeSize();
        if (m_window_adapter) {
          m_window_adapter->request_redraw();
        }
      }
      if (!splitter_interaction) {
        // Always poll: defer must not leave stale logical size after maximize (H-A).
        m_window_adapter->pollDrawableSize();
      }
      if (m_layout_resync_frames > 0) {
        --m_layout_resync_frames;
      }
      if (!splitter_interaction) {
        syncWindowChromeSize();
        if (!defer_heavy || m_force_window_commit) {
          m_window_adapter->commitWindowSize(m_force_window_commit);
          syncWindowChromeSize();
        } else if (m_layout_resync_frames > 0) {
          syncWindowChromeSize();
        }
      } else if (m_force_window_commit) {
        m_window_adapter->commitWindowSize(true);
      }
      m_force_window_commit = false;
    }
    phases.mark("windowMs");
    if (shouldSkipSkiaPresentDuringDefer() || splitter_interaction) {
      cacheViewportLogicalRectOnly();
    } else {
      cacheLayoutRects();
    }
    phases.mark("layoutMs");
    syncDockingWorkspace();
    tickSlintPreview();
    m_slint_hot_refresh.tick(*this);
    tickProjectionTogglePointerPoll();
    phases.mark("dockMs");
    if (!defer_heavy) {
      syncCameraPreviewFromSlint();
      syncCameraPreviewFromEngine();
      phases.mark("previewMs");
      if (const auto ui_host = m_ui_host.lock()) {
        ui_host->tickEditorPanels();
        phases.mark("panelsMs");
        ui_host->syncPreviewSettingsFromPresentation();
        phases.mark("settingsMs");
      }
    }
    syncFrameTimingUi();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::beginFrame] {}", e.what());
    if (m_window_system) {
      m_window_system->requestClose();
    }
  } catch (...) {
    LOG_ERROR("[SlintSystem::beginFrame] unknown exception");
    if (m_window_system) {
      m_window_system->requestClose();
    }
  }
}

void SlintSystem::endFrame() {
  if (m_project_manager_mode) {
    try {
      ScopedDispatchGuard guard(m_slint_dispatch_depth);
      // Match editor present gating: Skia Vulkan composite is expensive; typing
      // in LineEdit must not wait on a full-window render every idle iterate.
      if (m_window_adapter && m_window_adapter->needsRedraw()) {
        m_window_adapter->compositeFrame();
      }
      m_window_resize_active = false;
    } catch (const std::exception& e) {
      LOG_ERROR("[SlintSystem::endFrame] project manager: {}", e.what());
    } catch (...) {
      LOG_ERROR("[SlintSystem::endFrame] project manager: unknown exception");
    }
    return;
  }

  if (m_player_hud_mode) {
    try {
      ScopedDispatchGuard guard(m_slint_dispatch_depth);
      if (m_window_adapter &&
          (m_viewport_frame_ready || m_window_adapter->needsRedraw() ||
           m_pending_full_skia_refresh)) {
        FrameMarkStart("slint-present");
        m_window_adapter->compositeFrame();
        FrameMarkEnd("slint-present");
        m_viewport_image_dirty = false;
        m_viewport_frame_ready = false;
      }
      m_window_resize_active = false;
    } catch (const std::exception& e) {
      LOG_ERROR("[SlintSystem::endFrame] player HUD: {}", e.what());
    } catch (...) {
      LOG_ERROR("[SlintSystem::endFrame] player HUD: unknown exception");
    }
    return;
  }

  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    if (m_window_adapter) {
      if (m_pending_dock_layout_present) {
        m_pending_dock_layout_present = false;
        FrameMarkStart("slint-present");
        m_window_adapter->compositeFrame();
        FrameMarkEnd("slint-present");
        m_viewport_image_dirty = false;
        m_viewport_frame_ready = false;
        cacheViewportLogicalRectOnly();
      } else {
        const bool defer_heavy = shouldDeferHeavyFrameWork();
        const bool splitter_interaction = isSplitterResizeInteractionActive();
        if (defer_heavy) {
          if (shouldSkipSkiaPresentDuringDefer()) {
            m_window_adapter->request_redraw();
          } else if (splitter_interaction) {
            // Throttle Skia during splitter drags — still show live layout feedback.
            static uint64_t s_last_splitter_present_ns = 0;
            const uint64_t now_ns = SDL_GetTicksNS();
            if (s_last_splitter_present_ns == 0 ||
                now_ns - s_last_splitter_present_ns >= 16'000'000) {
              s_last_splitter_present_ns = now_ns;
              FrameMarkStart("slint-present");
              m_window_adapter->compositeFrame();
              FrameMarkEnd("slint-present");
              m_viewport_image_dirty = false;
              m_viewport_frame_ready = false;
            } else {
              m_window_adapter->request_redraw();
            }
          } else {
            static uint64_t s_last_defer_present_ns = 0;
            const uint64_t now_ns = SDL_GetTicksNS();
            if (s_last_defer_present_ns == 0 ||
                now_ns - s_last_defer_present_ns >= 50'000'000) {
              s_last_defer_present_ns = now_ns;
              FrameMarkStart("slint-present");
              m_window_adapter->compositeFrame();
              FrameMarkEnd("slint-present");
              m_viewport_image_dirty = false;
              m_viewport_frame_ready = false;
            } else {
              m_window_adapter->request_redraw();
            }
          }
        } else if (shouldPresentSkiaFrame()) {
          static uint64_t s_last_full_composite_ns = 0;
          const uint64_t now_ns = SDL_GetTicksNS();
          const bool orbiting =
              isEditorCameraInteracting() ||
              (m_window_system && m_window_system->getFocusMode());
          const bool ui_animating =
              m_window_adapter->needsRedraw() && !m_viewport_image_dirty;
          const bool viewport_updating = m_viewport_frame_ready;
          const uint64_t tier_request_ns =
              m_viewport_pacing_interactive ? editorViewportInteractiveRequestNs()
                                            : editorViewportIdleRequestNs();
          const uint64_t min_interval_ns =
              viewport_updating
                  ? (m_viewport_pacing_interactive
                         ? tier_request_ns
                         : eastl::max(editorViewportPresentMinIntervalNs(),
                                      tier_request_ns))
                  : ui_animating ? 16'000'000ull
                                 : 33'000'000ull;
          if (m_pending_full_skia_refresh || s_last_full_composite_ns == 0 ||
              now_ns - s_last_full_composite_ns >= min_interval_ns) {
            s_last_full_composite_ns = now_ns;
            FrameMarkStart("slint-present");
            m_window_adapter->compositeFrame();
            FrameMarkEnd("slint-present");
            m_viewport_image_dirty = false;
            m_viewport_frame_ready = false;
            cacheLayoutRects();
            char present_data[192];
            std::snprintf(
                present_data, sizeof(present_data),
                "{\"interactive\":%d,\"focus\":%d,\"orbit\":%d,\"minMs\":%.3f}",
                m_viewport_pacing_interactive ? 1 : 0,
                (m_window_system && m_window_system->getFocusMode()) ? 1 : 0,
                orbiting ? 1 : 0,
                static_cast<double>(min_interval_ns) / 1'000'000.0);
            traceInputPresent("skia-present", present_data);
          } else {
            m_window_adapter->request_redraw();
            char skip_data[192];
            std::snprintf(
                skip_data, sizeof(skip_data),
                "{\"reason\":\"interval\",\"interactive\":%d,\"focus\":%d}",
                m_viewport_pacing_interactive ? 1 : 0,
                (m_window_system && m_window_system->getFocusMode()) ? 1 : 0);
            traceInputPresent("skia-skip", skip_data);
          }
        } else if (m_window_system && m_window_system->getFocusMode()) {
          traceInputPresent("skia-skip",
                            "{\"reason\":\"not-ready\",\"focus\":1}");
        }
      }
    }
    m_window_resize_active = false;
    m_floating_host.renderFrames();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::endFrame] {}", e.what());
    if (m_window_system) {
      m_window_system->requestClose();
    }
  } catch (...) {
    LOG_ERROR("[SlintSystem::endFrame] unknown exception");
    if (m_window_system) {
      m_window_system->requestClose();
    }
  }
}

void SlintSystem::update() {
  beginFrame();
  endFrame();
}

bool SlintSystem::processEvent(const SDL_Event& event) {
  if (inputPresentTraceEnabled() && (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                                     event.type == SDL_EVENT_MOUSE_BUTTON_UP)) {
    const ViewportLogicalRect& vp = m_cached_viewport_logical_rect;
    char data[256];
    std::snprintf(data, sizeof(data),
                  "{\"button\":%d,\"down\":%d,\"x\":%.1f,\"y\":%.1f,\"route\":%d,"
                  "\"vp\":[%d,%d,%d,%d],\"dockVp\":%d,\"focus\":%d}",
                  static_cast<int>(event.button.button),
                  event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1 : 0,
                  static_cast<float>(event.button.x),
                  static_cast<float>(event.button.y),
                  shouldRouteMouseToInputLayers(event) ? 1 : 0, vp.x, vp.y,
                  vp.width, vp.height, m_docking_has_viewport ? 1 : 0,
                  (m_window_system && m_window_system->getFocusMode()) ? 1 : 0);
    traceInputPresent("pointer-button-sdl", data);
  }
  if (shouldSuppressSlintPointerForViewportCamera(event)) {
    if (event.type == SDL_EVENT_MOUSE_MOTION) {
      m_last_mouse_window_x = static_cast<float>(event.motion.x);
      m_last_mouse_window_y = static_cast<float>(event.motion.y);
      char data[160];
      std::snprintf(data, sizeof(data),
                    "{\"xrel\":%.2f,\"yrel\":%.2f,\"focus\":1}",
                    static_cast<float>(event.motion.xrel),
                    static_cast<float>(event.motion.yrel));
      traceInputPresent("pointer-motion-camera", data);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
               event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
      if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && m_rg_panel_focused) {
        const SlintPointerCoords logical_ptr = mapWindowPointerToSlint(
            m_window_system, static_cast<float>(event.button.x),
            static_cast<float>(event.button.y));
        if (!isPointerOverRenderGraphPanel(logical_ptr.x, logical_ptr.y)) {
          m_rg_panel_focused = false;
        }
      }
      m_last_mouse_window_x = static_cast<float>(event.button.x);
      m_last_mouse_window_y = static_cast<float>(event.button.y);
      char data[128];
      std::snprintf(data, sizeof(data),
                    "{\"button\":%d,\"down\":%d,\"x\":%.1f,\"y\":%.1f}",
                    static_cast<int>(event.button.button),
                    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1 : 0,
                    static_cast<float>(event.button.x),
                    static_cast<float>(event.button.y));
      traceInputPresent("pointer-button-camera", data);
    }
    return false;
  }

  if (m_floating_host.processEvent(event)) {
    return false;
  }

  if (m_open_import_dialog_event != 0 &&
      event.type == m_open_import_dialog_event) {
    openImportFileDialog();
    return false;
  }

  if (!m_window_adapter ||
      (!m_window_component && !m_project_manager_component &&
       !m_player_hud_component && !hasDynamicHud())) {
    return false;
  }
  bool consumed = false;
  try {
    ScopedDispatchGuard guard(m_slint_dispatch_depth);
    slint::Window& window = m_window_adapter->window();
    const SDL_WindowID window_id = m_window_system->getWindowId();

    switch (event.type) {
      case SDL_EVENT_WINDOW_EXPOSED:
        if (event.window.windowID == window_id && event.window.data1 != 0 &&
            m_window_adapter) {
          notifyWindowResizeActivity();
          m_window_resize_active = true;
          m_window_adapter->request_redraw();
        }
        break;
      case SDL_EVENT_WINDOW_RESIZED:
        if (event.window.windowID == window_id && m_window_adapter) {
          m_window_resize_active = true;
          m_layout_resync_frames = k_layout_resync_frames;
          ++m_resize_events_pumped;
          m_force_window_commit = true;
          resetChromeSizeCache();
          if (m_window_system) {
            m_window_system->refreshClientPixelSizeFromHwnd();
          }
          m_window_adapter->pollDrawableSize();
          {
            const eastl::array<int, 2> px = m_window_system->getDrawableSize();
            const float scale = queryWindowScaleFactor(m_window_system);
            const int derived_w =
                scale > 0.0f
                    ? static_cast<int>(static_cast<float>(px[0]) / scale + 0.5f)
                    : static_cast<int>(event.window.data1);
            // Growing client (maximize): do not arm resize cooldown — it defers the
            // Skia present that WM_SIZE / reconcile just prepared.
            if (derived_w <= static_cast<int>(event.window.data1) + 48) {
              m_resize_cooldown_frames = k_resize_cooldown_frames;
            } else {
              m_resize_cooldown_frames = 0;
            }
          }
          m_pending_win32_chrome_sync = true;
          if (m_resize_cooldown_frames > 0) {
            m_window_adapter->clearPresentSuppress();
          }
          // H31: defer Skia composite — synchronous render per resize SDL event
          // starves SDL_AppIterate during border drag.
          m_window_adapter->request_redraw();
          cacheLayoutRects();
        }
        break;
      case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        if (event.window.windowID == window_id && m_window_adapter) {
          m_window_resize_active = true;
          m_layout_resync_frames = k_layout_resync_frames;
          ++m_resize_events_pumped;
          m_force_window_commit = true;
          resetChromeSizeCache();
          if (m_window_system) {
            m_window_system->refreshClientPixelSizeFromHwnd();
          }
          m_window_adapter->pollDrawableSize();
          {
            const eastl::array<int, 2> px = m_window_system->getDrawableSize();
            const float scale = queryWindowScaleFactor(m_window_system);
            const int derived_w =
                scale > 0.0f
                    ? static_cast<int>(static_cast<float>(px[0]) / scale + 0.5f)
                    : 0;
            const eastl::array<int, 2> logical =
                m_window_system->getLogicalWindowSize();
            if (derived_w > logical[0] + 48) {
              m_resize_cooldown_frames = 0;
            } else {
              m_resize_cooldown_frames = k_resize_cooldown_frames;
            }
          }
          m_pending_win32_chrome_sync = true;
          if (m_resize_cooldown_frames > 0) {
            m_window_adapter->clearPresentSuppress();
          }
          m_window_adapter->request_redraw();
          cacheLayoutRects();
        }
        break;
      case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
      case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
      case SDL_EVENT_WINDOW_MAXIMIZED:
      case SDL_EVENT_WINDOW_RESTORED:
        if (event.window.windowID == window_id && m_window_adapter) {
          m_window_resize_active = true;
          m_resize_cooldown_frames = 0;
          ++m_resize_events_pumped;
          m_force_window_commit = true;
          m_layout_resync_frames = k_layout_resync_frames;
          if (event.type == SDL_EVENT_WINDOW_MAXIMIZED) {
            m_maximize_layout_frames = k_maximize_layout_frames;
          }
          resetChromeSizeCache();
          if (m_window_system) {
            m_window_system->refreshClientPixelSizeFromHwnd();
          }
          m_window_adapter->pollDrawableSize();
          syncWindowChromeSize();
          cacheLayoutRects();
          m_window_adapter->request_redraw();
        }
        break;
      case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        if (event.window.windowID == window_id) {
          window.dispatch_scale_factor_change_event(
              queryWindowScaleFactor(m_window_system));
          m_window_adapter->request_redraw();
        }
        break;
      case SDL_EVENT_WINDOW_FOCUS_GAINED:
        if (event.window.windowID == window_id) {
          window.dispatch_window_active_changed_event(true);
        }
        break;
      case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (event.window.windowID == window_id) {
          window.dispatch_window_active_changed_event(false);
        }
        break;
      case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        if (event.window.windowID == window_id) {
          window.dispatch_pointer_exit_event();
        }
        break;
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (event.window.windowID == window_id) {
          window.dispatch_close_requested_event();
        }
        break;
      case SDL_EVENT_MOUSE_MOTION:
        if (event.motion.windowID == window_id) {
          m_last_mouse_window_x = static_cast<float>(event.motion.x);
          m_last_mouse_window_y = static_cast<float>(event.motion.y);
          m_design_pointer_x =
              slintPointerPosition(m_window_system, m_last_mouse_window_x, m_last_mouse_window_y)
                  .x;
          m_pending_sdl_mouse_motion = true;
          ++m_sdl_motion_events_coalesced;
        }
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event.button.windowID == window_id) {
          if (m_window_resize_active && m_win32_size_modal) {
            break;
          }
          const float raw_x = static_cast<float>(event.button.x);
          const float raw_y = static_cast<float>(event.button.y);
          const SlintPointerCoords logical_ptr =
              mapWindowPointerToSlint(m_window_system, raw_x, raw_y);
          m_last_mouse_window_x = raw_x;
          m_last_mouse_window_y = raw_y;
          m_design_pointer_x = logical_ptr.x;
          if (event.button.button == SDL_BUTTON_LEFT) {
            cacheViewportLogicalRectOnly();
            cacheLayoutRects();
          }
          if (m_rg_panel_focused &&
              !isPointerOverRenderGraphPanel(logical_ptr.x, logical_ptr.y)) {
            m_rg_panel_focused = false;
          }
          const bool modal_dialog_open = m_window_component &&
              (m_window_component->operator->()->get_import_mesh_dialog_visible() ||
               m_window_component->operator->()->get_play_dirty_dialog_visible());
          if (event.button.button == SDL_BUTTON_LEFT && !modal_dialog_open) {
            const bool proj_hit =
                probeProjectionButtonAtLogical(logical_ptr.x, logical_ptr.y);
            if (proj_hit) {
              requestViewportProjectionToggle("chrome_sdl_press");
              m_projection_toggle_sdl_frame = m_frame_counter;
              m_left_mouse_down_prev = true;
              break;
            }
          }
          if (event.button.button == SDL_BUTTON_RIGHT && !modal_dialog_open) {
            tryHierarchyRowContextSelect(logical_ptr.x, logical_ptr.y);
          }
          flushPendingPointerMove();
          window.dispatch_pointer_press_event(
              slintPointerPosition(m_window_system, raw_x, raw_y),
              mapPointerButton(event.button.button));
        }
        break;
      case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.windowID == window_id) {
          if (m_win32_size_modal) {
            break;
          }
          const float window_x = static_cast<float>(event.button.x);
          const float window_y = static_cast<float>(event.button.y);
          m_design_pointer_x = slintPointerPosition(m_window_system, window_x, window_y).x;
          flushPendingPointerMove();
          if (!isDockLayoutDragActive()) {
            if (event.button.button == SDL_BUTTON_LEFT) {
              cacheViewportLogicalRectOnly();
              m_left_mouse_down_prev = false;
            }
            if (const auto release_services = lockServices();
                event.button.button == SDL_BUTTON_LEFT && release_services &&
                release_services->content_browser && m_window_component) {
              const slint::LogicalPosition logical_pos =
                  slintPointerPosition(m_window_system, window_x, window_y);
              finishContentBrowserDrag(logical_pos.x, logical_pos.y);
            }
            if (event.button.button == SDL_BUTTON_LEFT && m_window_component) {
              const slint::LogicalPosition logical_pos =
                  slintPointerPosition(m_window_system, window_x, window_y);
              handleAutoHideOutsideClick(logical_pos.x, logical_pos.y);
            }
          }
          window.dispatch_pointer_release_event(
              slintPointerPosition(m_window_system, window_x, window_y),
              mapPointerButton(event.button.button));
          if (!isDockLayoutDragActive() && event.button.button == SDL_BUTTON_LEFT &&
              !m_tree_folder_handled_by_slint) {
            const slint::LogicalPosition logical_pos =
                slintPointerPosition(m_window_system, window_x, window_y);
            trySelectContentBrowserTreeFolder(logical_pos.x, logical_pos.y);
          }
        }
        break;
      case SDL_EVENT_MOUSE_WHEEL:
        if (event.wheel.windowID == window_id) {
          if (m_window_resize_active || isDockLayoutDragActive()) {
            break;
          }
          const float window_x = static_cast<float>(event.wheel.mouse_x);
          const float window_y = static_cast<float>(event.wheel.mouse_y);
          const float wheel_x = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                                    ? -event.wheel.x
                                    : event.wheel.x;
          const float wheel_y = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                                    ? -event.wheel.y
                                    : event.wheel.y;
          window.dispatch_pointer_scroll_event(
              slintPointerPosition(m_window_system, window_x, window_y),
              wheel_x * 20.0f, wheel_y * 20.0f);
        }
        break;
      case SDL_EVENT_KEY_DOWN: {
        const bool for_this_window = event.key.windowID == window_id;
        // SDL stamps key.windowID from keyboard focus. Win32 PostMessage still
        // reaches this HWND after focus returns to another process, but the
        // event id is 0, so a focus-only check drops every press after the
        // first foreground grab. Hotkeys only; do not route text that way.
        const bool unfocused_hotkey = event.key.windowID == 0 && !event.key.repeat;
        if ((for_this_window || unfocused_hotkey) && !event.key.repeat &&
            !g_runtime_global_context.inlineRenameActive()) {
          const bool f3 = event.key.key == SDLK_F3 ||
                          event.key.scancode == SDL_SCANCODE_F3;
          const bool f4 = event.key.key == SDLK_F4 ||
                          event.key.scancode == SDL_SCANCODE_F4;
          const bool alt = (event.key.mod & SDL_KMOD_ALT) != 0;
          if (f3) {
            toggleFrameTimingHud();
          } else if (f4 && !alt && !m_player_hud_mode) {
            toggleProfilerDock();
          }
        }
        if (!for_this_window) {
          break;
        }
        if (!event.key.repeat && event.key.key == SDLK_ESCAPE &&
            m_dock_manager.drag().isActive()) {
          m_dock_manager.cancelDrag();
          m_docking_model_dirty = true;
          break;
        }
        if (!event.key.repeat && event.key.key == SDLK_ESCAPE &&
            isContentBrowserDragActive()) {
          cancelContentBrowserDrag();
          break;
        }
        if (!event.key.repeat && event.key.key == SDLK_BACKSPACE &&
            m_player_hud_mode && m_player_hud_component &&
            GameShell::instance().settingsVisible()) {
          auto& ui = *m_player_hud_component->operator->();
          m_player_hud_binding.pull(ui, m_player_hud_vm);
          GameShell::instance().resetSettingsPage(m_player_hud_vm.settings_tab);
          copyShellSettingsToHud(GameShell::instance().settings(),
                                 m_player_hud_vm);
          m_player_hud_binding.push(m_player_hud_vm, ui);
          break;
        }
        if (!event.key.repeat && m_player_hud_mode && m_player_hud_component &&
            (GameShell::instance().startVisible() ||
             GameShell::instance().pauseVisible())) {
          if (event.key.key == SDLK_UP || event.key.scancode == SDL_SCANCODE_UP) {
            GameShell::instance().moveMenuFocus(-1);
            break;
          }
          if (event.key.key == SDLK_DOWN || event.key.scancode == SDL_SCANCODE_DOWN) {
            GameShell::instance().moveMenuFocus(1);
            break;
          }
          if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER ||
              event.key.key == SDLK_SPACE ||
              event.key.scancode == SDL_SCANCODE_RETURN ||
              event.key.scancode == SDL_SCANCODE_SPACE) {
            if (GameShell::instance().activateFocusedMenuItem()) {
              break;
            }
          }
        }
        if (!event.key.repeat && event.key.key == SDLK_F2) {
          requestBrowserInlineRename();
        }
        if (!event.key.repeat && event.key.key == SDLK_P &&
            !g_runtime_global_context.inlineRenameActive() &&
            !browserSearchFieldFocused()) {
          requestViewportProjectionToggle("keyboard_p");
        }
        if (!event.key.repeat && event.key.key == SDLK_H &&
            !g_runtime_global_context.inlineRenameActive() &&
            !browserSearchFieldFocused() &&
            !m_player_hud_mode) {
          toggleFroxelOccupancyHeatmap();
        }
        const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
        const bool extra_mod =
            (event.key.mod & (SDL_KMOD_ALT | SDL_KMOD_SHIFT | SDL_KMOD_GUI)) != 0;
        if (!event.key.repeat && event.key.key == SDLK_S && ctrl && !extra_mod &&
            !g_runtime_global_context.inlineRenameActive() && slintPreviewDockIsActive()) {
          m_slint_preview.save();
          consumed = true;
          break;
        }
        if (!browserSearchFieldFocused() &&
            (handleRenderGraphShortcut(event) ||
             handleAnimationWindowShortcut(event) ||
             handleAnimationTreeShortcut(event))) {
          consumed = true;
          break;
        }
        const slint::SharedString key_text = mapKeycode(event.key.key);
        if (!key_text.empty() && isSpecialKey(event.key.key)) {
          if (event.key.repeat) {
            window.dispatch_key_press_repeat_event(key_text);
          } else {
            window.dispatch_key_press_event(key_text);
          }
        }
        break;
      }
      case SDL_EVENT_KEY_UP:
        if (event.key.windowID == window_id) {
          const slint::SharedString key_text = mapKeycode(event.key.key);
          if (!key_text.empty() && isSpecialKey(event.key.key)) {
            window.dispatch_key_release_event(key_text);
          }
        }
        break;
      case SDL_EVENT_TEXT_EDITING:
        if (event.edit.windowID == window_id && event.edit.text) {
          applyImeComposition(window, event.edit.text);
        }
        break;
      case SDL_EVENT_TEXT_INPUT:
        if (event.text.windowID == window_id && event.text.text) {
          commitImeText(window, event.text.text);
        }
        break;
      case SDL_EVENT_DROP_BEGIN:
        if (event.drop.windowID == window_id) {
          refreshBrowserRectCache();
          m_pending_os_drop_files.clear();
          m_os_drop_targets_browser =
              pointInRect(event.drop.x, event.drop.y, m_cached_browser_logical_rect);
        }
        break;
      case SDL_EVENT_DROP_FILE:
        if (event.drop.windowID == window_id && event.drop.data) {
          refreshBrowserRectCache();
          m_pending_os_drop_files.push_back(
              eastl::string(event.drop.data));
          if (!m_os_drop_targets_browser) {
            m_os_drop_targets_browser = pointInRect(
                event.drop.x, event.drop.y, m_cached_browser_logical_rect);
          }
        }
        break;
      case SDL_EVENT_DROP_COMPLETE:
        if (event.drop.windowID == window_id && m_os_drop_targets_browser &&
            !m_pending_os_drop_files.empty()) {
          eastl::vector<eastl::string> mesh_paths;
          eastl::vector<eastl::string> direct_paths;
          for (const eastl::string& path : m_pending_os_drop_files) {
            const eastl::string ext = extensionLowerFromPath(path);
            if (AssetImportService::isMeshIntermediateExtension(ext)) {
              mesh_paths.push_back(path);
            } else if (AssetImportService::isTextureIntermediateExtension(ext)) {
              direct_paths.push_back(path);
            }
          }

          if (const auto drop_services = lockServices();
              drop_services && drop_services->asset_import &&
              drop_services->content_browser) {
            const eastl::string target_folder =
                drop_services->content_browser->selectedFolder();
            if (!direct_paths.empty()) {
              finalizeAssetImport(drop_services->asset_import->importExternalFiles(
                  direct_paths, target_folder));
            }
            if (!mesh_paths.empty()) {
              m_pending_mesh_import_paths.insert(m_pending_mesh_import_paths.end(),
                                                 mesh_paths.begin(),
                                                 mesh_paths.end());
              showImportMeshDialogForPendingPaths();
            }
          }
        }
        m_pending_os_drop_files.clear();
        m_os_drop_targets_browser = false;
        break;
      default:
        break;
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::processEvent] {}", e.what());
    if (m_window_system) {
      m_window_system->requestClose();
    }
  } catch (...) {
    LOG_ERROR("[SlintSystem::processEvent] unknown exception");
    if (m_window_system) {
      m_window_system->requestClose();
    }
  }
  applyPendingViewportInvalidate();
  return consumed;
}
bool SlintSystem::projectManagerNeedsRedraw() const {
  return m_project_manager_mode && m_window_adapter != nullptr &&
         m_window_adapter->needsRedraw();
}

void SlintSystem::setProjectManagerRows(
    const eastl::vector<slint::SharedString>& names,
    const eastl::vector<slint::SharedString>& paths,
    const eastl::vector<bool>& missing,
    const eastl::vector<slint::SharedString>& last_opened) {
  if (!m_project_manager_component) {
    return;
  }
  auto model = std::make_shared<slint::VectorModel<::BlunderPm::ProjectRow>>();
  const size_t count = names.size();
  for (size_t i = 0; i < count; ++i) {
    ::BlunderPm::ProjectRow row{};
    row.name = names[i];
    row.path = i < paths.size() ? paths[i] : slint::SharedString();
    row.missing = i < missing.size() ? missing[i] : false;
    row.last_opened =
        i < last_opened.size() ? last_opened[i] : slint::SharedString("—");
    model->push_back(row);
  }
  m_project_manager_component->operator->()->set_projects(model);
}

void SlintSystem::setProjectManagerStatus(const slint::SharedString& text) {
  if (m_project_manager_component) {
    m_project_manager_vm.status_text = std::string(std::string_view(text));
    m_project_manager_binding.push(m_project_manager_vm,
                                   *m_project_manager_component->operator->());
  }
}

void SlintSystem::setProjectManagerSelectedIndex(int index) {
  if (m_project_manager_component) {
    m_project_manager_vm.selected_index = index;
    m_project_manager_binding.push(m_project_manager_vm,
                                   *m_project_manager_component->operator->());
  }
}

int SlintSystem::projectManagerSelectedIndex() const {
  if (!m_project_manager_component) {
    return -1;
  }
  m_project_manager_binding.pull(*m_project_manager_component->operator->(), m_project_manager_vm);
  return m_project_manager_vm.selected_index;
}

void SlintSystem::setProjectManagerCallbacks(
    ProjectManagerCallback on_open, ProjectManagerCallback on_remove,
    ProjectManagerCallback on_show_create, ProjectManagerCallback on_show_import,
    ProjectManagerCallback on_create_browse,
    ProjectManagerCallback on_create_confirm,
    ProjectManagerCallback on_create_cancel,
    ProjectManagerCallback on_import_browse,
    ProjectManagerCallback on_import_confirm,
    ProjectManagerCallback on_import_cancel,
    ProjectManagerIntCallback on_selection) {
  m_pm_on_open = on_open;
  m_pm_on_remove = on_remove;
  m_pm_on_show_create = on_show_create;
  m_pm_on_show_import = on_show_import;
  m_pm_on_create_browse = on_create_browse;
  m_pm_on_create_confirm = on_create_confirm;
  m_pm_on_create_cancel = on_create_cancel;
  m_pm_on_import_browse = on_import_browse;
  m_pm_on_import_confirm = on_import_confirm;
  m_pm_on_import_cancel = on_import_cancel;
  m_pm_on_selection = on_selection;
  m_pm_callbacks_set = true;
  rebindProjectManagerCallbacks();
}

void SlintSystem::rebindProjectManagerCallbacks() {
  if (!m_pm_callbacks_set || !m_project_manager_component) {
    return;
  }
  ::BlunderPm::ProjectManagerWindow& ui = *m_project_manager_component->operator->();
  ui.on_open_requested([this]() {
    if (m_pm_on_open) {
      m_pm_on_open();
    }
  });
  ui.on_remove_requested([this]() {
    if (m_pm_on_remove) {
      m_pm_on_remove();
    }
  });
  ui.on_show_create_requested([this]() {
    if (m_pm_on_show_create) {
      m_pm_on_show_create();
    }
  });
  ui.on_show_import_requested([this]() {
    if (m_pm_on_show_import) {
      m_pm_on_show_import();
    }
  });
  ui.on_create_browse_requested([this]() {
    if (m_pm_on_create_browse) {
      m_pm_on_create_browse();
    }
  });
  ui.on_create_confirm_requested([this]() {
    if (m_pm_on_create_confirm) {
      m_pm_on_create_confirm();
    }
  });
  ui.on_create_cancel_requested([this]() {
    if (m_pm_on_create_cancel) {
      m_pm_on_create_cancel();
    }
  });
  ui.on_import_browse_requested([this]() {
    if (m_pm_on_import_browse) {
      m_pm_on_import_browse();
    }
  });
  ui.on_import_confirm_requested([this]() {
    if (m_pm_on_import_confirm) {
      m_pm_on_import_confirm();
    }
  });
  ui.on_import_cancel_requested([this]() {
    if (m_pm_on_import_cancel) {
      m_pm_on_import_cancel();
    }
  });
  ui.on_selection_changed([this](int index) {
    if (m_pm_on_selection) {
      m_pm_on_selection(index);
    }
  });
}

bool SlintSystem::projectManagerCreateDialogVisible() const {
  if (!m_project_manager_component) {
    return false;
  }
  m_project_manager_binding.pull(*m_project_manager_component->operator->(), m_project_manager_vm);
  return m_project_manager_vm.create_dialog_visible;
}

void SlintSystem::setProjectManagerCreateDialogVisible(bool visible) {
  if (m_project_manager_component) {
    m_project_manager_vm.create_dialog_visible = visible;
    m_project_manager_binding.push(m_project_manager_vm,
                                   *m_project_manager_component->operator->());
  }
}

slint::SharedString SlintSystem::projectManagerCreateName() const {
  if (!m_project_manager_component) {
    return {};
  }
  m_project_manager_binding.pull(*m_project_manager_component->operator->(), m_project_manager_vm);
  return slint::SharedString(m_project_manager_vm.create_name);
}

void SlintSystem::setProjectManagerCreateName(const slint::SharedString& name) {
  if (m_project_manager_component) {
    m_project_manager_vm.create_name = std::string(std::string_view(name));
    m_project_manager_binding.push(m_project_manager_vm,
                                   *m_project_manager_component->operator->());
  }
}

slint::SharedString SlintSystem::projectManagerCreatePath() const {
  if (!m_project_manager_component) {
    return {};
  }
  m_project_manager_binding.pull(*m_project_manager_component->operator->(), m_project_manager_vm);
  return slint::SharedString(m_project_manager_vm.create_path);
}

void SlintSystem::setProjectManagerCreatePath(const slint::SharedString& path) {
  if (m_project_manager_component) {
    m_project_manager_vm.create_path = std::string(std::string_view(path));
    m_project_manager_binding.push(m_project_manager_vm,
                                   *m_project_manager_component->operator->());
  }
}

bool SlintSystem::projectManagerCreateFolder() const {
  if (!m_project_manager_component) {
    return true;
  }
  m_project_manager_binding.pull(*m_project_manager_component->operator->(), m_project_manager_vm);
  return m_project_manager_vm.create_folder;
}

bool SlintSystem::projectManagerImportDialogVisible() const {
  if (!m_project_manager_component) {
    return false;
  }
  m_project_manager_binding.pull(*m_project_manager_component->operator->(), m_project_manager_vm);
  return m_project_manager_vm.import_dialog_visible;
}

void SlintSystem::setProjectManagerImportDialogVisible(bool visible) {
  if (m_project_manager_component) {
    m_project_manager_vm.import_dialog_visible = visible;
    m_project_manager_binding.push(m_project_manager_vm,
                                   *m_project_manager_component->operator->());
  }
}

slint::SharedString SlintSystem::projectManagerImportPath() const {
  if (!m_project_manager_component) {
    return {};
  }
  m_project_manager_binding.pull(*m_project_manager_component->operator->(), m_project_manager_vm);
  return slint::SharedString(m_project_manager_vm.import_path);
}

void SlintSystem::setProjectManagerImportPath(const slint::SharedString& path) {
  if (m_project_manager_component) {
    m_project_manager_vm.import_path = std::string(std::string_view(path));
    m_project_manager_binding.push(m_project_manager_vm,
                                   *m_project_manager_component->operator->());
  }
}

}  // namespace Blunder
