#include "runtime/function/scene/character_controller_component.h"

namespace Blunder {
namespace {
float g_character_controller_frame_dt = 1.0f / 60.0f;
}  // namespace

void setCharacterControllerFrameDt(float dt) {
  g_character_controller_frame_dt = dt > 1.0e-6f ? dt : 1.0f / 60.0f;
}

float characterControllerFrameDt() {
  return g_character_controller_frame_dt;
}

}  // namespace Blunder
