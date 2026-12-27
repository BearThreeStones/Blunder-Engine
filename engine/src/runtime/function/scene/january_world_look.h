#pragma once

#include "runtime/core/base/core_export.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/paper_look.h"

namespace Blunder {

class SceneInstance;

BLUNDER_CORE_API
const EnvironmentComponent* pickEnvironment(const SceneInstance& scene);
BLUNDER_CORE_API
PaperLookGlobals januaryPaperGlobals();

/// Runtime-bootstrap DogWalk January look: paper globals, environment Unique,
/// authored lights / light_area, snow, footprints. Not serialized.
BLUNDER_CORE_API
void ensureJanuaryWorldLook(SceneInstance& scene);
BLUNDER_CORE_API
void tickJanuaryWorldLook(SceneInstance& scene, float delta_time, bool paused);
/// Generic scene particle and multimesh simulation + overlay draw (works for
/// any scene regardless of whether JanuaryWorldLook is present).
BLUNDER_CORE_API
void tickSceneParticles(SceneInstance& scene, float delta_time, bool paused);
BLUNDER_CORE_API
void resetJanuaryWorldLook();
BLUNDER_CORE_API
void queryJanuaryParticleStats(SceneInstance& scene, int& out_snow_alive,
                               int& out_footprints_active,
                               int& out_collision_boxes);

}  // namespace Blunder
