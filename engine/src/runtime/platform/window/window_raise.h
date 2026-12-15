#pragma once

#include <cstdint>

namespace Blunder {

/// Play/editor raise must not leave WS_EX_TOPMOST set. A stuck topmost editor
/// covers `engine_player`: the user keeps flying the editor camera and never
/// sees the game view. HWND_TOPMOST is only a momentary z-order flash.
inline constexpr bool k_window_raise_keeps_topmost = false;

struct NativeWindowCandidate {
  std::uintptr_t hwnd{0};
  int width{0};
  int height{0};
  bool visible{false};
  bool owned{false};
};

/// Prefer the largest visible unowned HWND. Skip tiny helper windows (SDL/IME).
inline NativeWindowCandidate pickRaiseWindow(const NativeWindowCandidate* candidates,
                                             uint32_t count) {
  NativeWindowCandidate best{};
  long best_area = 0;
  for (uint32_t i = 0; i < count; ++i) {
    if (candidates == nullptr) {
      break;
    }
    const NativeWindowCandidate& c = candidates[i];
    if (!c.visible || c.owned || c.hwnd == 0) {
      continue;
    }
    const long area = static_cast<long>(c.width) * static_cast<long>(c.height);
    if (area <= 32 * 32) {
      continue;
    }
    if (area > best_area) {
      best_area = area;
      best = c;
    }
  }
  return best;
}

}  // namespace Blunder
