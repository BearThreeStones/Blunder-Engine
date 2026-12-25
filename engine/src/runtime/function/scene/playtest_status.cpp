#include "runtime/function/scene/playtest_status.h"

#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/platform/input/gameplay_input.h"

#include <SDL3/SDL_scancode.h>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace Blunder {

namespace {

constexpr int kNoteCap = 180;
constexpr int kReadingsCap = 256;

char g_note[kNoteCap] = {};
char g_readings[kReadingsCap] = {};

#if defined(_WIN32)
bool asyncDown(int vk) {
  return (GetAsyncKeyState(vk) & 0x8000) != 0;
}
#endif

}  // namespace

void setPlaytestNote(const char* text) {
  if (text == nullptr) {
    g_note[0] = '\0';
    return;
  }
  std::snprintf(g_note, sizeof(g_note), "%s", text);
}

const char* playtestNote() { return g_note; }

void setPlaytestReadings(const char* text) {
  if (text == nullptr) {
    g_readings[0] = '\0';
    return;
  }
  std::snprintf(g_readings, sizeof(g_readings), "%s", text);
}

const char* playtestReadings() { return g_readings; }

eastl::string collectPlaytestStatus(SceneInstance&, float) {
  if (g_readings[0] == '\0') {
    return {};
  }
  return eastl::string(g_readings);
}

void pollPlaytestHotkeys(SceneInstance&, bool focused) {
  static bool debug_draw_ready = false;
  if (!debug_draw_ready) {
    debug_draw_ready = true;
    DebugDraw::setInGameEnabled(true);
  }

  static bool was_f8 = false;
  bool f8 = false;
  const GameplayInputState& gi = gameplayInputState();
  if (gi.virtualKeysActive()) {
    f8 = gi.isVirtualKeyDown(SDL_SCANCODE_F8);
  } else {
#if defined(_WIN32)
    f8 = asyncDown(VK_F8);
#endif
  }
  if (focused && f8 && !was_f8) {
    DebugDraw::setInGameEnabled(!DebugDraw::inGameEnabled());
  }
  was_f8 = f8;
}

}  // namespace Blunder
