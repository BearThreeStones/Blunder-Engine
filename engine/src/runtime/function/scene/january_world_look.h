#pragma once

#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/paper_look.h"

namespace Blunder {

class SceneInstance;

const EnvironmentComponent* pickEnvironment(const SceneInstance& scene);
PaperLookGlobals januaryPaperGlobals();

/// Runtime-bootstrap DogWalk January look: paper globals, environment Unique,
/// authored lights / light_area, snow, footprints. Not serialized.
void ensureJanuaryWorldLook(SceneInstance& scene);
void tickJanuaryWorldLook(SceneInstance& scene, float delta_time, bool paused);

}  // namespace Blunder
