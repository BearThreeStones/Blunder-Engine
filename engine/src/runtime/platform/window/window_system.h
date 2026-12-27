#pragma once

#include "runtime/core/base/core_export.h"

#include <SDL3/SDL.h>

#include <vulkan/vulkan.h>

#include "EASTL/array.h"
#include "EASTL/functional.h"

#include "runtime/core/event/event.h"

namespace Blunder {
struct WindowCreateInfo {
  int width{1280};
  int height{720};
  const char* title{"Blunder"};
  bool is_fullscreen{false};
  bool has_position{false};
  int pos_x{0};
  int pos_y{0};
};

class BLUNDER_CORE_API WindowSystem final {
 public:
  WindowSystem() = default;
  ~WindowSystem();

  void initialize(WindowCreateInfo create_info);
  void shutdown();
  void pumpEvents();
  /// Win32 modal resize/move loop (WM_ENTERSIZEMOVE). While true, pumpEvents
  /// must not call SDL_PollEvent/SDL_PumpEvents (they block — see SDL wiki).
  void setWin32ModalSizeLoopActive(bool active) {
    m_win32_modal_size_loop = active;
  }
  bool isWin32ModalSizeLoopActive() const { return m_win32_modal_size_loop; }
  bool shouldClose() const;
  void requestClose();
  void setTitle(const char* title);

  SDL_Window* getNativeWindow() const { return m_window; }
  SDL_WindowID getWindowId() const;
  eastl::array<int, 2> getWindowSize() const;
  /// Best-effort logical size (SDL + Win32 client rect when larger).
  eastl::array<int, 2> getLogicalWindowSize() const;
  eastl::array<int, 2> getDrawableSize() const;
  /// Win32 WM_SIZE client pixels (authoritative when SDL lags on maximize).
  void notifyClientPixelSize(int width, int height);
  /// Reads Win32 GetClientRect into notifyClientPixelSize (no-op off Windows).
  void refreshClientPixelSizeFromHwnd();
  /// SDL per-window DPI scale (preferred for Slint dispatch_scale_factor_change_event).
  float getDisplayScale() const;

  bool isMouseButtonDown(int button) const;
  bool getFocusMode() const { return m_is_focus_mode; }
  /// SDL window has keyboard focus (clicked/active), distinct from Focus Mode.
  bool hasInputFocus() const;
  /// Raise this window and steal OS foreground (Play spawn vs editor mouse-up).
  void bringToForeground();
  /// Drop WS_EX_TOPMOST so a later Play window can actually appear in front.
  void dropAlwaysOnTop();
  /// Restart the startup raise/flash so Play can show the game view after load.
  void requestStartupForeground();
  /// While startup frames remain and this window lacks input focus, raise again.
  void pumpStartupForeground();
  void setFocusMode(bool mode);
  void setSystemCursor(SDL_SystemCursor cursor);
  bool setCustomCursorFromFile(const char* file_path, int hotspot_x,
                               int hotspot_y);
  void clearSystemCursor();
  /// Player shell: WINDOWED / BORDERLESS / FULLSCREEN. Editor does not call.
  void applyGameShellWindow(const char* window_mode, int width, int height);
  /// Lock client pixel dimensions (e.g. deterministic replay). Prevents
  /// GameShell settings from resizing or switching to borderless/fullscreen.
  void setLockedClientSize(int width, int height);
  void clearLockedClientSize();
  bool hasLockedClientSize() const {
    return m_locked_client_w > 0 && m_locked_client_h > 0;
  }
  int lockedClientWidth() const { return m_locked_client_w; }
  int lockedClientHeight() const { return m_locked_client_h; }

  bool createVulkanSurface(VkInstance instance, VkSurfaceKHR* surface) const;
  eastl::array<const char*, 16> getRequiredVulkanExtensions(
      uint32_t* count) const;

  /// Native Win32 HWND backing this window, or nullptr if not on Windows.
  void* getNativeWin32Hwnd() const;
  /// Native Win32 HINSTANCE associated with the process, or nullptr.
  void* getNativeWin32HInstance() const;

  void setEventCallback(const EventCallbackFn& callback) {
    m_event_callback = callback;
  }
  void setNativeEventCallback(const eastl::function<void(const SDL_Event&)>& callback) {
    m_native_event_callback = callback;
  }

  bool processEvent(const SDL_Event& event);

  /// Dispatches one SDL event (used with SDL_MAIN_USE_CALLBACKS / SDL_AppEvent).
  /// When @p route_to_input_layers is false, only the native callback runs (e.g. Slint).
  void dispatchApplicationEvent(const SDL_Event& event,
                                bool route_to_input_layers = true);

 private:
  void refreshWindowPixelSize();
  void handleWindowEvent(const SDL_Event& event);
  void handleKeyboardEvent(const SDL_Event& event);
  void handleTextInputEvent(const SDL_Event& event);
  void handleMouseMotionEvent(const SDL_Event& event);
  void handleMouseButtonEvent(const SDL_Event& event);
  void handleMouseWheelEvent(const SDL_Event& event);
  void handleDropEvent(const SDL_Event& event);

  SDL_Window* m_window{nullptr};
  SDL_Cursor* m_system_cursor{nullptr};
  int m_width{0};
  int m_height{0};
  int m_client_pixel_w{0};
  int m_client_pixel_h{0};
  int m_locked_client_w{0};
  int m_locked_client_h{0};
  bool m_should_close{false};
  bool m_is_focus_mode{false};
  bool m_resize_notify_pending{false};
  bool m_win32_modal_size_loop{false};
  int m_startup_foreground_frames{0};
  EventCallbackFn m_event_callback;
  eastl::function<void(const SDL_Event&)> m_native_event_callback;
};
}  // namespace Blunder
