#include "runtime/platform/input/gameplay_input.h"

#include "runtime/core/object/cine_segment_service.h"

#include <cmath>
#include <cstdio>

namespace {
int g_failures = 0;
void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}
bool near1(float v) { return std::fabs(v - 1.f) < 1e-4f; }
bool near0(float v) { return std::fabs(v) < 1e-4f; }
}  // namespace

int main() {
  using namespace Blunder;
  GameplayInputState state;

  GameplayInputKeys base{};
  base.player_host = true;
  base.focused = true;
  base.paused = false;

  // Idle defaults
  {
    auto snap = state.sample(base);
    expect_true("idle move x", near0(snap.move_x));
    expect_true("idle move y", near0(snap.move_y));
    expect_true("idle pan x", near0(snap.pan_x));
    expect_true("idle pan y", near0(snap.pan_y));
    expect_true("idle jump", !snap.jump_pressed);
  }

  // W is pan +Y, not locomotion
  {
    state.reset();
    auto k = base;
    k.w = true;
    auto snap = state.sample(k);
    expect_true("w pans +y", near1(snap.pan_y) && near0(snap.pan_x));
    expect_true("w does not walk", near0(snap.move_x) && near0(snap.move_y));
  }

  // D is pan +X
  {
    state.reset();
    auto k = base;
    k.d = true;
    auto snap = state.sample(k);
    expect_true("d pans +x", near1(snap.pan_x) && near0(snap.pan_y));
    expect_true("d does not walk", near0(snap.move_x) && near0(snap.move_y));
  }

  // Arrow Right is pan +X
  {
    state.reset();
    auto k = base;
    k.right = true;
    auto snap = state.sample(k);
    expect_true("arrow right pans +x", near1(snap.pan_x) && near0(snap.pan_y));
  }

  // Arrow Up is pan +Y
  {
    state.reset();
    auto k = base;
    k.up = true;
    auto snap = state.sample(k);
    expect_true("arrow up pans +y", near1(snap.pan_y) && near0(snap.pan_x));
  }

  // A+D cancel X
  {
    state.reset();
    auto k = base;
    k.a = true;
    k.d = true;
    auto snap = state.sample(k);
    expect_true("ad cancel", near0(snap.pan_x) && near0(snap.pan_y));
  }

  // W+D diagonal normalize
  {
    state.reset();
    auto k = base;
    k.w = true;
    k.d = true;
    auto snap = state.sample(k);
    const float len =
        std::sqrt(snap.pan_x * snap.pan_x + snap.pan_y * snap.pan_y);
    expect_true("diag len~1", near1(len));
    expect_true("diag does not walk", near0(snap.move_x) && near0(snap.move_y));
  }

  // Space is not Action
  {
    state.reset();
    auto k = base;
    k.space = true;
    expect_true("space is not action", !state.sample(k).jump_pressed);
  }

  // Left mouse is the Action edge
  {
    state.reset();
    auto k = base;
    k.mouse_left = true;
    auto snap1 = state.sample(k);
    expect_true("action edge1", snap1.jump_pressed);
    expect_true("action current same", state.current().jump_pressed);
    auto snap2 = state.sample(k);
    expect_true("action held not edge", !snap2.jump_pressed);
  }

  // Non-player idle
  {
    state.reset();
    auto k = base;
    k.player_host = false;
    k.w = true;
    k.mouse_left = true;
    auto snap = state.sample(k);
    expect_true("nonplayer idle pan", near0(snap.pan_x) && near0(snap.pan_y));
    expect_true("nonplayer idle jump", !snap.jump_pressed);
  }

  // Unfocused Player still samples (editor Play keeps the editor focused)
  {
    state.reset();
    auto k = base;
    k.focused = false;
    k.w = true;
    k.mouse_left = true;
    auto snap = state.sample(k);
    expect_true("unfocus player pan y", near1(snap.pan_y) && near0(snap.pan_x));
    expect_true("unfocus player action edge", snap.jump_pressed);
    auto held = state.sample(k);
    expect_true("unfocus action held not edge", !held.jump_pressed);
  }

  // Pause discards action; resume no buffered edge
  {
    state.reset();
    auto k = base;
    k.paused = true;
    k.mouse_left = true;
    expect_true("pause no action", !state.sample(k).jump_pressed);
    k.mouse_left = false;
    state.sample(k);
    k.paused = false;
    k.mouse_left = false;
    expect_true("resume no buffer", !state.sample(k).jump_pressed);
  }

  // CINE suppression yields idle gameplay input
  {
    CineSegmentService& cine = cineSegmentService();
    cine.resetForTests();
    state.reset();
    auto k = base;
    k.d = true;
    k.mouse_left = true;

    expect_true("cine enter with suppress", cine.enter(true));
    auto suppressed = state.sample(k);
    expect_true("cine suppress pan x", near0(suppressed.pan_x));
    expect_true("cine suppress pan y", near0(suppressed.pan_y));
    expect_true("cine suppress jump", !suppressed.jump_pressed);

    k.mouse_left = false;
    state.sample(k);
    expect_true("cine end restores input", cine.end());
    k.mouse_left = true;
    auto restored = state.sample(k);
    expect_true("cine restore pan", near1(restored.pan_x) && near0(restored.pan_y));
    expect_true("cine restore action edge", restored.jump_pressed);

    cine.resetForTests();
  }

  // CINE without suppress does not gate gameplay input
  {
    CineSegmentService& cine = cineSegmentService();
    cine.resetForTests();
    state.reset();
    auto k = base;
    k.w = true;

    expect_true("cine enter without suppress", cine.enter(false));
    auto snap = state.sample(k);
    expect_true("no suppress pan y", near1(snap.pan_y));
    expect_true("no suppress still not walking", near0(snap.move_y));

    cine.resetForTests();
  }

  // Virtual key override storage (used by deterministic replay)
  {
    state.reset();
    expect_true("virtual keys off by default", !state.virtualKeysActive());
    expect_true("virtual key false when inactive", !state.isVirtualKeyDown(64));
    state.setVirtualKeysActive(true);
    state.setVirtualKeyState(64, true);
    expect_true("virtual keys active", state.virtualKeysActive());
    expect_true("virtual F7 down", state.isVirtualKeyDown(64));
    expect_true("virtual F6 up", !state.isVirtualKeyDown(63));
    expect_true("virtual out-of-range safe", !state.isVirtualKeyDown(-1) &&
                                                !state.isVirtualKeyDown(999));
    state.clearVirtualKeys();
    expect_true("virtual cleared", !state.isVirtualKeyDown(64));
    state.setVirtualKeyState(63, true);
    state.reset();
    expect_true("reset clears virtual state",
                !state.virtualKeysActive() && !state.isVirtualKeyDown(63));
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("gameplay_input_test: OK\n");
  return 0;
}
