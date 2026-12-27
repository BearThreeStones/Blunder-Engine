#pragma once

#include "runtime/core/base/core_export.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Blunder {

struct GameplayInputKeys {
  bool w{false};
  bool a{false};
  bool s{false};
  bool d{false};
  /// Arrow aliases OR'd with WASD. Both are camera Pan, not the dog stick.
  bool up{false};
  bool left{false};
  bool down{false};
  bool right{false};
  bool space{false};
  /// Godot Action (left mouse). Not locomotion.
  bool mouse_left{false};
  /// Window keyboard focus (Player: SDL input focus, not Focus Mode / Left Alt).
  /// Logged only. sample() does not require it: editor Play / project manager
  /// leave engine_player unfocused, and OS-wide pan keys must still arrive.
  bool focused{true};
  bool paused{false};
  bool player_host{false};
};

struct GameplayInputSnapshot {
  /// Godot locomotion stick (captured-mouse virtual stick or joypad). Keyboard
  /// pan never writes this. Published by the managed InputController.
  float move_x{0.f};
  float move_y{0.f};
  /// WASD / arrows, normalized. W and Up are +Y (camera pan up), D and Right are +X.
  float pan_x{0.f};
  float pan_y{0.f};
  bool jump_pressed{false};
  /// Relative mouse motion in pixels. Not the locomotion stick by itself.
  float mouse_dx{0.f};
  float mouse_dy{0.f};
};

class BLUNDER_CORE_API GameplayInputState {
 public:
  GameplayInputSnapshot sample(const GameplayInputKeys& keys);
  GameplayInputSnapshot current() const { return m_current; }
  void setMouseDelta(float x, float y);
  void setPad(float x, float y, bool active);
  /// `aim` is the pre-deadzone mouse vector used to place the move cursor.
  /// `move` is the deadzone-remapped locomotion stick.
  void setLocomotion(float move_x, float move_y, float aim_x, float aim_y,
                     bool active);
  float padX() const { return m_pad_x; }
  float padY() const { return m_pad_y; }
  bool padActive() const { return m_pad_active; }
  float locomotionX() const { return m_move_x; }
  float locomotionY() const { return m_move_y; }
  float aimX() const { return m_aim_x; }
  float aimY() const { return m_aim_y; }
  bool locomotionActive() const { return m_loco_active; }
  uint64_t frameId() const { return m_frame_id; }
  void setVirtualKeysActive(bool active);
  bool virtualKeysActive() const { return m_virtual_keys_active; }
  void setVirtualKeyState(int sdl_scancode, bool down);
  void clearVirtualKeys();
  bool isVirtualKeyDown(int sdl_scancode) const;
  void reset();

 private:
  static constexpr size_t kMaxVirtualScancodes = 512;
  GameplayInputSnapshot m_current{};
  uint64_t m_frame_id{0};
  bool m_action_was_down{false};
  float m_pad_x{0.f};
  float m_pad_y{0.f};
  bool m_pad_active{false};
  float m_move_x{0.f};
  float m_move_y{0.f};
  float m_aim_x{0.f};
  float m_aim_y{0.f};
  bool m_loco_active{false};
  bool m_virtual_keys_active{false};
  std::array<bool, kMaxVirtualScancodes> m_virtual_keys{};
};

BLUNDER_CORE_API GameplayInputState& gameplayInputState();

}  // namespace Blunder
