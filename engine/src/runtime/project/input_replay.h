#pragma once

#include "runtime/core/base/core_export.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Blunder {

constexpr const char* k_input_replay_schema_v1 = "blunder.input_replay.v1";

enum class ReplayKey : uint8_t {
  None = 0,
  Escape,
  Enter,
  Space,
  Tab,
  Backspace,
  Up,
  Down,
  Left,
  Right,
  F1,
  F2,
  F3,
  F4,
  F5,
  F6,
  F7,
  F8,
  F9,
  F10,
  F11,
  F12,
  Num0,
  Num1,
  Num2,
  Num3,
  Num4,
  Num5,
  Num6,
  Num7,
  Num8,
  Num9,
  A,
  B,
  C,
  D,
  E,
  F,
  G,
  H,
  I,
  J,
  K,
  L,
  M,
  N,
  O,
  P,
  Q,
  R,
  S,
  T,
  U,
  V,
  W,
  X,
  Y,
  Z,
  Count
};

enum class ReplayMouseButton : uint8_t {
  None = 0,
  Left = 1,
  Middle = 2,
  Right = 3,
};

enum class ReplayTimingMode : uint8_t {
  Seconds = 0,
  Frames = 1,
};

enum class ReplayActionType : uint8_t {
  MouseMove = 0,
  MouseMoveRel,
  MouseButtonDown,
  MouseButtonUp,
  KeyDown,
  KeyUp,
  Capture,
  Checkpoint,
};

struct ReplayNormalizedRect {
  float x{0.0f};
  float y{0.0f};
  float w{0.0f};
  float h{0.0f};
};

struct ReplayAction {
  double at_s{0.0};
  int64_t at_frame{0};
  uint64_t order{0};
  ReplayActionType type{ReplayActionType::Checkpoint};
  ReplayMouseButton button{ReplayMouseButton::None};
  ReplayKey key{ReplayKey::None};
  float x{0.5f};
  float y{0.5f};
  float dx{0.0f};
  float dy{0.0f};
  std::string id;
  std::vector<ReplayNormalizedRect> ignore_rects;
};

struct InputReplayTelemetryConfig {
  uint32_t sample_every_n_frames{10};
  std::vector<std::string> watch_entities;
};

struct InputReplayScript {
  std::string schema;
  std::string name;
  int resolution_w{1280};
  int resolution_h{720};
  ReplayTimingMode timing_mode{ReplayTimingMode::Seconds};
  double fixed_dt{1.0 / 60.0};
  double startup_wait_s{0.0};
  double end_at_s{0.0};
  InputReplayTelemetryConfig telemetry{};
  std::vector<ReplayAction> actions;
};

struct InputReplayParseResult {
  bool ok{false};
  InputReplayScript script{};
  std::string error;
};

struct InputReplayFrameStep {
  uint64_t frame_index{0};
  double elapsed_s{0.0};
  float cursor_norm_x{0.5f};
  float cursor_norm_y{0.5f};
  float mouse_rel_norm_dx{0.0f};
  float mouse_rel_norm_dy{0.0f};
  uint32_t buttons_mask{0};
  std::array<bool, static_cast<size_t>(ReplayKey::Count)> keys_down{};
  std::vector<ReplayAction> actions;
  bool finished{false};
};

/// Canonical key name helpers (case-insensitive parsing, canonical casing out).
BLUNDER_CORE_API ReplayKey parseReplayKey(std::string_view name);
BLUNDER_CORE_API const char* replayKeyName(ReplayKey key);
/// Standard USB HID / SDL3 scancode numeric value (0 when unknown/None).
BLUNDER_CORE_API int replayKeyToSdlScancode(ReplayKey key);

BLUNDER_CORE_API ReplayMouseButton parseReplayMouseButton(std::string_view name);
BLUNDER_CORE_API const char* replayMouseButtonName(ReplayMouseButton button);
BLUNDER_CORE_API uint32_t replayMouseButtonMask(ReplayMouseButton button);

/// Parse and expand a `blunder.input_replay.v1` JSON string for `target_name`
/// (e.g. "blunder" or "godot"). Fails closed on schema/type/range errors.
BLUNDER_CORE_API InputReplayParseResult parseInputReplayJson(
    std::string_view json_text, std::string_view target_name = "blunder",
    double fixed_dt_override = 0.0);

/// Load and parse a `blunder.input_replay.v1` JSON file from disk.
BLUNDER_CORE_API InputReplayParseResult loadInputReplayFile(
    const std::filesystem::path& path, std::string_view target_name = "blunder",
    double fixed_dt_override = 0.0);

/// Deterministic frame/time scheduler over an expanded `InputReplayScript`.
class BLUNDER_CORE_API InputReplayScheduler {
 public:
  explicit InputReplayScheduler(InputReplayScript script);

  void reset();
  /// Advance by `dt` seconds and return all actions due on this tick.
  InputReplayFrameStep advance(double dt);

  const InputReplayScript& script() const { return m_script; }
  bool isFinished() const { return m_finished; }
  uint64_t frameIndex() const { return m_frame_index; }
  double elapsedSeconds() const { return m_elapsed_s; }
  float cursorNormX() const { return m_cursor_x; }
  float cursorNormY() const { return m_cursor_y; }
  bool isButtonDown(ReplayMouseButton button) const;
  bool isKeyDown(ReplayKey key) const;

 private:
  InputReplayScript m_script{};
  size_t m_next_action{0};
  uint64_t m_frame_index{0};
  double m_elapsed_s{0.0};
  float m_cursor_x{0.5f};
  float m_cursor_y{0.5f};
  uint32_t m_buttons_mask{0};
  std::array<bool, static_cast<size_t>(ReplayKey::Count)> m_keys_down{};
  bool m_finished{false};
};

}  // namespace Blunder
