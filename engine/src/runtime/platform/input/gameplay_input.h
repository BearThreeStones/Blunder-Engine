#pragma once

namespace Blunder {

struct GameplayInputKeys {
  bool w{false};
  bool a{false};
  bool s{false};
  bool d{false};
  /// Arrow aliases OR'd with WASD by the host before sample (same Move axis).
  bool up{false};
  bool left{false};
  bool down{false};
  bool right{false};
  bool space{false};
  /// Window keyboard focus (Player: SDL input focus, not Focus Mode / Left Alt).
  /// Logged only. sample() does not require it: editor Play / project manager
  /// leave engine_player unfocused, and OS-wide WASD must still reach GetMove.
  bool focused{true};
  bool paused{false};
  bool player_host{false};
};

struct GameplayInputSnapshot {
  float move_x{0.f};
  float move_y{0.f};
  bool jump_pressed{false};
  /// Relative mouse motion, already scaled by the shell sensitivity.
  /// Not part of the keyboard stick.
  float mouse_dx{0.f};
  float mouse_dy{0.f};
};

class GameplayInputState {
 public:
  GameplayInputSnapshot sample(const GameplayInputKeys& keys);
  GameplayInputSnapshot current() const { return m_current; }
  void setMouseDelta(float x, float y);
  void reset();

 private:
  GameplayInputSnapshot m_current{};
  bool m_space_was_down{false};
};

GameplayInputState& gameplayInputState();

}  // namespace Blunder
