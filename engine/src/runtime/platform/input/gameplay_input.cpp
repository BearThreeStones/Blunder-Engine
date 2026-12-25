#include "runtime/platform/input/gameplay_input.h"

#include "runtime/core/object/cine_segment_service.h"

#include <cmath>

namespace Blunder {

void GameplayInputState::reset() {
  m_current = {};
  m_frame_id = 0;
  m_action_was_down = false;
  m_pad_x = 0.f;
  m_pad_y = 0.f;
  m_pad_active = false;
  m_move_x = 0.f;
  m_move_y = 0.f;
  m_aim_x = 0.f;
  m_aim_y = 0.f;
  m_loco_active = false;
  m_virtual_keys_active = false;
  m_virtual_keys.fill(false);
}

void GameplayInputState::setVirtualKeysActive(bool active) {
  m_virtual_keys_active = active;
}

void GameplayInputState::setVirtualKeyState(int sdl_scancode, bool down) {
  if (sdl_scancode < 0 ||
      static_cast<size_t>(sdl_scancode) >= m_virtual_keys.size()) {
    return;
  }
  m_virtual_keys[static_cast<size_t>(sdl_scancode)] = down;
}

void GameplayInputState::clearVirtualKeys() { m_virtual_keys.fill(false); }

bool GameplayInputState::isVirtualKeyDown(int sdl_scancode) const {
  if (sdl_scancode < 0 ||
      static_cast<size_t>(sdl_scancode) >= m_virtual_keys.size()) {
    return false;
  }
  return m_virtual_keys[static_cast<size_t>(sdl_scancode)];
}

void GameplayInputState::setMouseDelta(float x, float y) {
  m_current.mouse_dx = x;
  m_current.mouse_dy = y;
}

void GameplayInputState::setPad(float x, float y, bool active) {
  m_pad_x = x;
  m_pad_y = y;
  m_pad_active = active;
}

void GameplayInputState::setLocomotion(float move_x, float move_y, float aim_x,
                                       float aim_y, bool active) {
  m_move_x = move_x;
  m_move_y = move_y;
  m_aim_x = aim_x;
  m_aim_y = aim_y;
  m_loco_active = active;
  m_current.move_x = move_x;
  m_current.move_y = move_y;
}

GameplayInputSnapshot GameplayInputState::sample(const GameplayInputKeys& keys) {
  ++m_frame_id;
  const bool cine_suppressed = cineSegmentService().isGameplayInputSuppressed();
  // engine_player only. Editor process stays idle (player_host false) so
  // Edit-mode WASD can still fly. Do not require SDL focus: editor Play keeps
  // the editor window focused and would zero pan otherwise.
  const bool authoritative =
      keys.player_host && !keys.paused && !cine_suppressed;
  const bool action_down = keys.mouse_left;

  if (!authoritative) {
    m_action_was_down = action_down;
    m_current = {};
    m_current.move_x = m_move_x;
    m_current.move_y = m_move_y;
  } else {
    float x = 0.f;
    float y = 0.f;
    if (keys.d || keys.right) {
      x += 1.f;
    }
    if (keys.a || keys.left) {
      x -= 1.f;
    }
    if (keys.w || keys.up) {
      y += 1.f;
    }
    if (keys.s || keys.down) {
      y -= 1.f;
    }
    const float len = std::sqrt(x * x + y * y);
    if (len > 1.e-6f) {
      x /= len;
      y /= len;
    }

    const bool action = action_down && !m_action_was_down;
    m_action_was_down = action_down;

    m_current.pan_x = x;
    m_current.pan_y = y;
    m_current.move_x = m_move_x;
    m_current.move_y = m_move_y;
    m_current.jump_pressed = action;
  }

  return m_current;
}

GameplayInputState& gameplayInputState() {
  static GameplayInputState s;
  return s;
}

}  // namespace Blunder
