#include "runtime/project/input_replay_runtime.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <string_view>
#include <utility>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <glm/trigonometric.hpp>
#include <stb_image_write.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "EASTL/vector.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/log/log_system.h"
#include "runtime/engine.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/scene_thumbnail/scene_still.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/play_camera_resolve.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/project/play_frame.h"
#include "runtime/resource/asset/mesh_asset.h"

namespace Blunder {
namespace {

// Guarantee our dependency-free HID table matches SDL3 scancodes exactly.
static_assert(SDL_SCANCODE_A == 4 && SDL_SCANCODE_Z == 29);
static_assert(SDL_SCANCODE_1 == 30 && SDL_SCANCODE_0 == 39);
static_assert(SDL_SCANCODE_RETURN == 40 && SDL_SCANCODE_ESCAPE == 41 &&
              SDL_SCANCODE_BACKSPACE == 42 && SDL_SCANCODE_TAB == 43 &&
              SDL_SCANCODE_SPACE == 44);
static_assert(SDL_SCANCODE_F1 == 58 && SDL_SCANCODE_F12 == 69);
static_assert(SDL_SCANCODE_RIGHT == 79 && SDL_SCANCODE_LEFT == 80 &&
              SDL_SCANCODE_DOWN == 81 && SDL_SCANCODE_UP == 82);

std::string toLowerAscii(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  return out;
}

std::string jsonEscape(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (unsigned char c : s) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20u) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
        break;
    }
  }
  return out;
}

const char* gameShellScreenName(GameShellScreen screen) {
  switch (screen) {
    case GameShellScreen::start:
      return "start";
    case GameShellScreen::gameplay:
      return "gameplay";
    case GameShellScreen::pause:
      return "pause";
    case GameShellScreen::settings:
      return "settings";
    default:
      return "unknown";
  }
}

uint8_t toSdlMouseButton(ReplayMouseButton button) {
  switch (button) {
    case ReplayMouseButton::Left:
      return SDL_BUTTON_LEFT;
    case ReplayMouseButton::Middle:
      return SDL_BUTTON_MIDDLE;
    case ReplayMouseButton::Right:
      return SDL_BUTTON_RIGHT;
    case ReplayMouseButton::None:
    default:
      return SDL_BUTTON_LEFT;
  }
}

SDL_Keycode toSdlKeycode(ReplayKey key) {
  return SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(replayKeyToSdlScancode(key)),
                                SDL_KMOD_NONE, false);
}

void stbWriteToFile(void* context, void* data, int size) {
  if (context == nullptr || data == nullptr || size <= 0) {
    return;
  }
  auto* file = static_cast<std::ofstream*>(context);
  file->write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
}

bool isInterestingTelemetryEntity(const SceneInstance& scene, EntityId id) {
  if (scene.getCamera(id) != nullptr ||
      scene.getCharacterController(id) != nullptr) {
    return true;
  }
  const MeshRendererComponent* mr = scene.getMeshRenderer(id);
  return mr != nullptr && mr->mesh && mr->mesh->isSkinned();
}

#if defined(_WIN32)
bool captureWin32ClientRgba(HWND hwnd, eastl::vector<uint8_t>& out_rgba,
                            uint32_t& out_w, uint32_t& out_h) {
  out_rgba.clear();
  out_w = 0;
  out_h = 0;
  if (hwnd == nullptr || !IsWindow(hwnd)) {
    return false;
  }
  RECT rc{};
  if (!GetClientRect(hwnd, &rc)) {
    return false;
  }
  const int w = static_cast<int>(rc.right - rc.left);
  const int h = static_cast<int>(rc.bottom - rc.top);
  if (w <= 0 || h <= 0) {
    return false;
  }

  HDC win_dc = GetDC(hwnd);
  if (win_dc == nullptr) {
    return false;
  }
  HDC mem_dc = CreateCompatibleDC(win_dc);
  if (mem_dc == nullptr) {
    ReleaseDC(hwnd, win_dc);
    return false;
  }

  BITMAPINFO bmi{};
  bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bmi.bmiHeader.biWidth = w;
  bmi.bmiHeader.biHeight = -h;  // top-down
  bmi.bmiHeader.biPlanes = 1;
  bmi.bmiHeader.biBitCount = 32;
  bmi.bmiHeader.biCompression = BI_RGB;

  void* bits = nullptr;
  HBITMAP dib = CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (dib == nullptr || bits == nullptr) {
    if (dib != nullptr) DeleteObject(dib);
    DeleteDC(mem_dc);
    ReleaseDC(hwnd, win_dc);
    return false;
  }

  HGDIOBJ old = SelectObject(mem_dc, dib);
  BOOL ok = PrintWindow(hwnd, mem_dc, PW_RENDERFULLCONTENT | PW_CLIENTONLY);
  if (!ok) {
    ok = BitBlt(mem_dc, 0, 0, w, h, win_dc, 0, 0, SRCCOPY);
  }
  if (ok) {
    const size_t pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
    out_rgba.resize(pixels * 4u);
    const uint8_t* src = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < pixels; ++i) {
      out_rgba[i * 4u + 0u] = src[i * 4u + 2u];
      out_rgba[i * 4u + 1u] = src[i * 4u + 1u];
      out_rgba[i * 4u + 2u] = src[i * 4u + 0u];
      out_rgba[i * 4u + 3u] = 255u;
    }
    out_w = static_cast<uint32_t>(w);
    out_h = static_cast<uint32_t>(h);
  }

  SelectObject(mem_dc, old);
  DeleteObject(dib);
  DeleteDC(mem_dc);
  ReleaseDC(hwnd, win_dc);
  return ok != FALSE;
}
#endif

}  // namespace

ReplayCaptureSource parseReplayCaptureSource(const std::string& name) {
  const std::string lower = toLowerAscii(name);
  if (lower == "offscreen") return ReplayCaptureSource::Offscreen;
  if (lower == "window") return ReplayCaptureSource::Window;
  return ReplayCaptureSource::Auto;
}

InputReplayRuntime::~InputReplayRuntime() {
  finalize();
  delete m_scheduler;
  m_scheduler = nullptr;
}

bool InputReplayRuntime::initialize(const std::filesystem::path& script_path,
                                    const std::filesystem::path& out_dir,
                                    const std::string& capture_source_name,
                                    double fixed_dt_override,
                                    std::string& out_error) {
  InputReplayParseResult parsed =
      loadInputReplayFile(script_path, "blunder", fixed_dt_override);
  if (!parsed.ok) {
    out_error = parsed.error;
    return false;
  }

  m_script_path = script_path;
  m_out_dir = out_dir;
  m_frames_dir = m_out_dir / "frames";
  std::error_code ec;
  std::filesystem::create_directories(m_frames_dir, ec);
  if (ec) {
    out_error = "Failed to create replay output directory: " + ec.message();
    return false;
  }

  m_telemetry_stream.open(m_out_dir / "telemetry.ndjson",
                          std::ios::binary | std::ios::trunc);
  if (!m_telemetry_stream) {
    out_error = "Failed to open telemetry.ndjson for writing";
    return false;
  }

  m_script = std::move(parsed.script);
  m_fixed_dt = m_script.fixed_dt > 0.0 ? m_script.fixed_dt : (1.0 / 60.0);
  m_resolution_w = m_script.resolution_w;
  m_resolution_h = m_script.resolution_h;
  m_capture_source = parseReplayCaptureSource(capture_source_name);

  delete m_scheduler;
  m_scheduler = new InputReplayScheduler(m_script);
  m_active = true;
  m_finished = false;
  m_finalized = false;
  m_first_capture_waited = false;
  m_have_prev_step = false;
  m_captures.clear();
  m_prev_entity_pos.clear();
  m_entity_total_dist.clear();

  if (g_runtime_global_context.m_logger_system) {
    LOG_INFO(
        "[InputReplay] initialized script='{}' actions={} res={}x{} "
        "fixed_dt={:.6f} end_at_s={:.3f}",
        m_script.name.c_str(), m_script.actions.size(), m_resolution_w,
        m_resolution_h, m_fixed_dt, m_script.end_at_s);
  }
  return true;
}

void InputReplayRuntime::beginFrame(float delta_time, BlunderEngine* engine,
                                    WindowSystem* window_system,
                                    bool is_headless,
                                    ReplayFrameInput& out_input) {
  out_input = {};
  if (!m_active || m_scheduler == nullptr) {
    return;
  }

  uint32_t vp_w = static_cast<uint32_t>(m_resolution_w > 0 ? m_resolution_w : 1280);
  uint32_t vp_h = static_cast<uint32_t>(m_resolution_h > 0 ? m_resolution_h : 720);
  if (!is_headless && window_system != nullptr) {
    const eastl::array<int, 2> size = window_system->getLogicalWindowSize();
    if (size[0] > 0 && size[1] > 0) {
      vp_w = static_cast<uint32_t>(size[0]);
      vp_h = static_cast<uint32_t>(size[1]);
    }
  }
  // Inverse of mapWindowPointerToLogical(): synthesize SDL client coordinates
  // in physical/drawable space on Win32 so HiDPI scaling does not divide twice.
  float ev_w = static_cast<float>(vp_w);
  float ev_h = static_cast<float>(vp_h);
#if defined(_WIN32)
  if (!is_headless && window_system != nullptr) {
    const eastl::array<int, 2> drawable = window_system->getDrawableSize();
    if (drawable[0] > static_cast<int>(vp_w) + 1 ||
        drawable[1] > static_cast<int>(vp_h) + 1) {
      ev_w = static_cast<float>(drawable[0]);
      ev_h = static_cast<float>(drawable[1]);
    } else {
      const float display_scale = window_system->getDisplayScale();
      if (display_scale > 1.01f) {
        ev_w *= display_scale;
        ev_h *= display_scale;
      }
    }
  }
#endif
  // Scale relative mouse deltas in physical/script pixel space so HiDPI
  // logical coordinates do not shrink virtual-stick motion.
  const float rel_w =
      m_resolution_w > 0 ? static_cast<float>(m_resolution_w) : ev_w;
  const float rel_h =
      m_resolution_h > 0 ? static_cast<float>(m_resolution_h) : ev_h;

  m_prev_step = m_current_step;
  m_current_step = m_scheduler->advance(delta_time);
  m_finished = m_current_step.finished;

  const SDL_WindowID window_id =
      window_system != nullptr ? window_system->getWindowId() : 0;

  // Dispatch synthetic SDL events so Slint HUD and input layers see the stream.
  if (engine != nullptr && !is_headless && window_system != nullptr) {
    for (const ReplayAction& act : m_current_step.actions) {
      SDL_Event ev{};
      switch (act.type) {
        case ReplayActionType::MouseMove:
          ev.type = SDL_EVENT_MOUSE_MOTION;
          ev.motion.windowID = window_id;
          ev.motion.x = act.x * ev_w;
          ev.motion.y = act.y * ev_h;
          ev.motion.xrel = 0.0f;
          ev.motion.yrel = 0.0f;
          engine->processSdlEvent(ev);
          break;
        case ReplayActionType::MouseMoveRel:
          ev.type = SDL_EVENT_MOUSE_MOTION;
          ev.motion.windowID = window_id;
          ev.motion.x = m_current_step.cursor_norm_x * ev_w;
          ev.motion.y = m_current_step.cursor_norm_y * ev_h;
          ev.motion.xrel = act.dx * rel_w;
          ev.motion.yrel = act.dy * rel_h;
          engine->processSdlEvent(ev);
          break;
        case ReplayActionType::MouseButtonDown:
          ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
          ev.button.windowID = window_id;
          ev.button.button = toSdlMouseButton(act.button);
          ev.button.down = true;
          ev.button.clicks = 1;
          ev.button.x = m_current_step.cursor_norm_x * ev_w;
          ev.button.y = m_current_step.cursor_norm_y * ev_h;
          engine->processSdlEvent(ev);
          break;
        case ReplayActionType::MouseButtonUp:
          ev.type = SDL_EVENT_MOUSE_BUTTON_UP;
          ev.button.windowID = window_id;
          ev.button.button = toSdlMouseButton(act.button);
          ev.button.down = false;
          ev.button.clicks = 1;
          ev.button.x = m_current_step.cursor_norm_x * ev_w;
          ev.button.y = m_current_step.cursor_norm_y * ev_h;
          engine->processSdlEvent(ev);
          break;
        case ReplayActionType::KeyDown:
          ev.type = SDL_EVENT_KEY_DOWN;
          ev.key.windowID = window_id;
          ev.key.scancode =
              static_cast<SDL_Scancode>(replayKeyToSdlScancode(act.key));
          ev.key.key = toSdlKeycode(act.key);
          ev.key.down = true;
          ev.key.repeat = false;
          engine->processSdlEvent(ev);
          break;
        case ReplayActionType::KeyUp:
          ev.type = SDL_EVENT_KEY_UP;
          ev.key.windowID = window_id;
          ev.key.scancode =
              static_cast<SDL_Scancode>(replayKeyToSdlScancode(act.key));
          ev.key.key = toSdlKeycode(act.key);
          ev.key.down = false;
          ev.key.repeat = false;
          engine->processSdlEvent(ev);
          break;
        case ReplayActionType::Capture:
        case ReplayActionType::Checkpoint:
          break;
      }
    }
  }

  // Update generic virtual key table on GameplayInputState.
  GameplayInputState& gi = gameplayInputState();
  gi.setVirtualKeysActive(true);
  gi.clearVirtualKeys();
  for (size_t i = 1; i < static_cast<size_t>(ReplayKey::Count); ++i) {
    if (m_current_step.keys_down[i]) {
      const int sc = replayKeyToSdlScancode(static_cast<ReplayKey>(i));
      if (sc > 0) {
        gi.setVirtualKeyState(sc, true);
      }
    }
  }

  auto kdown = [&](ReplayKey key) -> bool {
    return m_current_step.keys_down[static_cast<size_t>(key)];
  };

  out_input.keys.player_host = true;
  out_input.keys.focused = true;
  out_input.keys.paused = g_runtime_global_context.isPlayPaused();
  out_input.keys.w = kdown(ReplayKey::W);
  out_input.keys.a = kdown(ReplayKey::A);
  out_input.keys.s = kdown(ReplayKey::S);
  out_input.keys.d = kdown(ReplayKey::D);
  out_input.keys.up = kdown(ReplayKey::Up);
  out_input.keys.left = kdown(ReplayKey::Left);
  out_input.keys.down = kdown(ReplayKey::Down);
  out_input.keys.right = kdown(ReplayKey::Right);
  out_input.keys.space = kdown(ReplayKey::Space);
  out_input.keys.mouse_left =
      (m_current_step.buttons_mask &
       replayMouseButtonMask(ReplayMouseButton::Left)) != 0;
  out_input.esc_down = kdown(ReplayKey::Escape);
  out_input.cursor_x = m_current_step.cursor_norm_x * static_cast<float>(vp_w);
  out_input.cursor_y = m_current_step.cursor_norm_y * static_cast<float>(vp_h);
  out_input.mouse_dx = m_current_step.mouse_rel_norm_dx * rel_w;
  out_input.mouse_dy = m_current_step.mouse_rel_norm_dy * rel_h;
  out_input.viewport_w = vp_w;
  out_input.viewport_h = vp_h;

  m_last_input = out_input;
  m_have_prev_step = true;
}

bool InputReplayRuntime::writePngRgba(const std::filesystem::path& path,
                                      const uint8_t* rgba, uint32_t width,
                                      uint32_t height) {
  if (rgba == nullptr || width == 0 || height == 0) {
    return false;
  }
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    return false;
  }
  const int rc = stbi_write_png_to_func(
      &stbWriteToFile, &out, static_cast<int>(width), static_cast<int>(height),
      4, rgba, static_cast<int>(width * 4u));
  out.flush();
  return rc != 0 && static_cast<bool>(out);
}

bool InputReplayRuntime::captureFrame(const ReplayAction& cap,
                                      WindowSystem* window_system,
                                      bool is_headless,
                                      ReplayCaptureManifestEntry& out_entry) {
  if (!m_first_capture_waited) {
    m_first_capture_waited = true;
    waitUntilMeshUploadsIdle(15000, {});
    waitUntilTextureUploadsIdle(10000, {});
  }

  eastl::vector<uint8_t> rgba;
  uint32_t w = 0;
  uint32_t h = 0;
  std::string used_source;

  const bool try_window =
      !is_headless && window_system != nullptr &&
      (m_capture_source == ReplayCaptureSource::Window ||
       m_capture_source == ReplayCaptureSource::Auto);

#if defined(_WIN32)
  if (try_window) {
    HWND hwnd = static_cast<HWND>(window_system->getNativeWin32Hwnd());
    if (captureWin32ClientRgba(hwnd, rgba, w, h)) {
      used_source = "window";
    }
  }
#else
  (void)try_window;
#endif

  if (rgba.empty() && m_capture_source != ReplayCaptureSource::Window) {
    if (g_runtime_global_context.m_render_system &&
        g_runtime_global_context.m_render_system->readbackOffscreenRgba(rgba, w,
                                                                       h)) {
      used_source = "offscreen";
    } else if (capturePlayProcessFrame(rgba, w, h)) {
      used_source = "offscreen";
    }
  }

  if (rgba.empty() || w == 0 || h == 0) {
    if (g_runtime_global_context.m_logger_system) {
      LOG_WARN("[InputReplay] capture '{}' failed (no image data)",
               cap.id.c_str());
    }
    return false;
  }

  const std::string filename = cap.id + ".png";
  const std::filesystem::path full_path = m_frames_dir / filename;
  if (!writePngRgba(full_path, rgba.data(), w, h)) {
    if (g_runtime_global_context.m_logger_system) {
      LOG_WARN("[InputReplay] capture '{}' failed writing PNG '{}'",
               cap.id.c_str(), full_path.generic_string().c_str());
    }
    return false;
  }

  m_resolved_source_label = used_source;
  out_entry.id = cap.id;
  out_entry.path = std::string("frames/") + filename;
  out_entry.frame_index = m_current_step.frame_index;
  out_entry.elapsed_s = m_current_step.elapsed_s;
  out_entry.width = w;
  out_entry.height = h;
  out_entry.source = used_source;
  out_entry.ignore_rects = cap.ignore_rects;
  if (g_runtime_global_context.m_logger_system) {
    LOG_INFO("[InputReplay] captured '{}' ({}x{}, {}) at frame {} ({:.3f}s)",
             cap.id.c_str(), w, h, used_source.c_str(),
             m_current_step.frame_index, m_current_step.elapsed_s);
  }
  return true;
}

void InputReplayRuntime::emitTelemetry(SceneInstance* scene, const char* kind,
                                       const std::string& event_id) {
  if (!m_telemetry_stream) {
    return;
  }

  const GameShell& shell = GameShell::instance();
  const GameplayInputSnapshot snap = gameplayInputState().current();
  const char* screen_name =
      shell.coverVisible() ? "cover" : gameShellScreenName(shell.screen());

  std::ostringstream ss;
  ss << std::fixed << std::setprecision(5);
  ss << "{\"frame\":" << m_current_step.frame_index
     << ",\"t\":" << m_current_step.elapsed_s
     << ",\"kind\":\"" << jsonEscape(kind) << "\"";
  if (!event_id.empty()) {
    ss << ",\"id\":\"" << jsonEscape(event_id) << "\"";
  }
  ss << ",\"ui\":{\"screen\":\"" << screen_name
     << "\",\"cover\":" << (shell.coverVisible() ? "true" : "false")
     << ",\"paused\":"
     << (g_runtime_global_context.isPlayPaused() ? "true" : "false") << "}";

  ss << ",\"input\":{\"cursor_norm\":[" << m_current_step.cursor_norm_x << ","
     << m_current_step.cursor_norm_y << "],\"mouse_delta\":["
     << m_last_input.mouse_dx << "," << m_last_input.mouse_dy << "],\"move\":["
     << snap.move_x << "," << snap.move_y << "],\"pan\":[" << snap.pan_x << ","
     << snap.pan_y << "],\"buttons\":" << m_current_step.buttons_mask
     << ",\"keys\":[";
  bool first_key = true;
  for (size_t i = 1; i < static_cast<size_t>(ReplayKey::Count); ++i) {
    if (!m_current_step.keys_down[i]) continue;
    if (!first_key) ss << ",";
    first_key = false;
    ss << "\"" << replayKeyName(static_cast<ReplayKey>(i)) << "\"";
  }
  ss << "]}";

  ss << ",\"camera\":";
  if (scene != nullptr) {
    const float aspect =
        m_resolution_h > 0
            ? static_cast<float>(m_resolution_w) /
                  static_cast<float>(m_resolution_h)
            : (16.0f / 9.0f);
    const ResolvedPlayCamera cam = resolvePlayCameraFromScene(*scene, aspect);
    if (cam.ok) {
      std::string cam_name;
      if (const Entity* cam_ent = scene->getEntity(cam.entity_id)) {
        cam_name = cam_ent->getName().c_str();
      }
      const float fov_deg = glm::degrees(cam.vertical_fov_radians);
      ss << "{\"ok\":true,\"name\":\"" << jsonEscape(cam_name)
         << "\",\"pos\":[" << cam.position.x << "," << cam.position.y << ","
         << cam.position.z << "],\"forward\":[" << cam.forward.x << ","
         << cam.forward.y << "," << cam.forward.z << "],\"fov_deg\":" << fov_deg
         << "}";
    } else {
      ss << "{\"ok\":false}";
    }
  } else {
    ss << "{\"ok\":false}";
  }

  ss << ",\"entities\":[";
  if (scene != nullptr) {
    const bool use_watch = !m_script.telemetry.watch_entities.empty();
    auto matches_watch = [&](const std::string& name) -> bool {
      for (const std::string& w : m_script.telemetry.watch_entities) {
        if (w == name) return true;
      }
      return false;
    };

    bool first_ent = true;
    scene->forEachEntity([&](EntityId id, const Entity& ent) {
      if (ent.isTombstoned() || ent.getName().empty()) {
        return;
      }
      const std::string name(ent.getName().c_str());
      const Mat4 world = scene->getWorldMatrix(id);
      const glm::vec3 pos(world[3]);

      double frame_dist = 0.0;
      const auto prev_it = m_prev_entity_pos.find(name);
      if (prev_it != m_prev_entity_pos.end()) {
        frame_dist = static_cast<double>(glm::length(pos - prev_it->second));
      }
      m_prev_entity_pos[name] = pos;
      double& total_dist = m_entity_total_dist[name];
      total_dist += frame_dist;

      const bool log_it = use_watch ? matches_watch(name)
                                    : (isInterestingTelemetryEntity(*scene, id) ||
                                       frame_dist > 1e-4);
      if (!log_it) {
        return;
      }

      const Quat& rot = ent.getRotation();
      if (!first_ent) ss << ",";
      first_ent = false;
      ss << "{\"name\":\"" << jsonEscape(name) << "\",\"pos\":[" << pos.x << ","
         << pos.y << "," << pos.z << "],\"rot\":[" << rot.x << "," << rot.y
         << "," << rot.z << "," << rot.w << "],\"frame_dist\":" << frame_dist
         << ",\"total_dist\":" << total_dist << "}";
    });
  }
  ss << "]}\n";
  m_telemetry_stream << ss.str();
}

void InputReplayRuntime::endFrame(SceneInstance* scene,
                                  WindowSystem* window_system,
                                  bool is_headless) {
  if (!m_active) {
    return;
  }

  bool emitted_event = false;
  for (const ReplayAction& act : m_current_step.actions) {
    if (act.type == ReplayActionType::Capture) {
      ReplayCaptureManifestEntry entry{};
      if (captureFrame(act, window_system, is_headless, entry)) {
        m_captures.push_back(std::move(entry));
      }
      emitTelemetry(scene, "capture", act.id);
      emitted_event = true;
    } else if (act.type == ReplayActionType::Checkpoint) {
      emitTelemetry(scene, "checkpoint", act.id);
      emitted_event = true;
    }
  }

  const uint32_t every = m_script.telemetry.sample_every_n_frames;
  if (!emitted_event && every > 0 &&
      (m_current_step.frame_index % every) == 0) {
    emitTelemetry(scene, "sample", {});
  }
  if (m_finished) {
    emitTelemetry(scene, "end", {});
    finalize();
  }
}

void InputReplayRuntime::writeManifest() {
  std::ofstream out(m_out_dir / "manifest.json",
                    std::ios::binary | std::ios::trunc);
  if (!out) {
    return;
  }
  out << std::fixed << std::setprecision(6);
  out << "{\n"
      << "  \"schema\": \"" << k_input_replay_schema_v1 << "\",\n"
      << "  \"target\": \"blunder\",\n"
      << "  \"script_name\": \"" << jsonEscape(m_script.name) << "\",\n"
      << "  \"script_path\": \"" << jsonEscape(m_script_path.generic_string())
      << "\",\n"
      << "  \"resolution\": [" << m_resolution_w << ", " << m_resolution_h
      << "],\n"
      << "  \"timing_mode\": \""
      << (m_script.timing_mode == ReplayTimingMode::Frames ? "frames"
                                                           : "seconds")
      << "\",\n"
      << "  \"fixed_dt\": " << m_fixed_dt << ",\n"
      << "  \"end_at_s\": " << m_script.end_at_s << ",\n"
      << "  \"capture_source\": \"" << jsonEscape(m_resolved_source_label)
      << "\",\n"
      << "  \"telemetry\": \"telemetry.ndjson\",\n"
      << "  \"captures\": [\n";
  for (size_t i = 0; i < m_captures.size(); ++i) {
    const ReplayCaptureManifestEntry& c = m_captures[i];
    out << "    {\n"
        << "      \"id\": \"" << jsonEscape(c.id) << "\",\n"
        << "      \"path\": \"" << jsonEscape(c.path) << "\",\n"
        << "      \"frame\": " << c.frame_index << ",\n"
        << "      \"t\": " << c.elapsed_s << ",\n"
        << "      \"width\": " << c.width << ",\n"
        << "      \"height\": " << c.height << ",\n"
        << "      \"source\": \"" << jsonEscape(c.source) << "\",\n"
        << "      \"ignore_rects\": [";
    for (size_t j = 0; j < c.ignore_rects.size(); ++j) {
      const ReplayNormalizedRect& r = c.ignore_rects[j];
      if (j > 0) out << ", ";
      out << "[" << r.x << ", " << r.y << ", " << r.w << ", " << r.h << "]";
    }
    out << "]\n    }" << (i + 1 < m_captures.size() ? "," : "") << "\n";
  }
  out << "  ]\n}\n";
  out.flush();
}

void InputReplayRuntime::finalize() {
  if (!m_active || m_finalized) {
    return;
  }
  m_finalized = true;
  gameplayInputState().setVirtualKeysActive(false);
  gameplayInputState().clearVirtualKeys();
  if (m_telemetry_stream.is_open()) {
    m_telemetry_stream.flush();
    m_telemetry_stream.close();
  }
  writeManifest();
}

}  // namespace Blunder
