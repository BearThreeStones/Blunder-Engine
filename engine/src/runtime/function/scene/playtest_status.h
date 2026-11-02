#pragma once

#include "EASTL/string.h"

namespace Blunder {

class SceneInstance;

/// Numbers already on the leash, the follow camera, and the terrain ray.
/// The title bar is the readout Computer Use can see.
struct PlaytestNumbers {
  const char* terrain{"Gnd"};
  float dog_speed{0.0f};
  float kid_speed{0.0f};
  float leash_len{0.0f};
  float leash_max{0.0f};
  float stamina{0.0f};
  float pull{0.0f};
  bool dragging{false};
  int pivots{0};
  bool has_leash{false};
  const char* cam_mode{"-"};
  bool dof{false};
  bool magnet{false};
  bool has_cam{false};
};

/// `Ice d5.4 k0.0 L5.8/6 s3.2 drag p2 | Pan dof1 mag0`
eastl::string formatPlaytestStatus(const PlaytestNumbers& numbers);

/// Managed half (`fsm` / `loco` / `msg` / `game` / `save`). `PT ` logs land here
/// and do not enter the console ring.
void setPlaytestNote(const char* text);
const char* playtestNote();

eastl::string collectPlaytestStatus(SceneInstance& scene, float dt);

/// Player window focused. F6 cycles Follow / Action / Pan. F7 toggles near DOF.
/// F8 toggles the in-game debug lines (rope circle, camera line, magnet sphere).
/// The first player frame turns those lines on.
void pollPlaytestHotkeys(SceneInstance& scene, bool focused);

}  // namespace Blunder
