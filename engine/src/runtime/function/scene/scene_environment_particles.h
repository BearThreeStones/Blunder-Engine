#pragma once

#include <cstddef>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/base/core_export.h"
#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/fog_component.h"
#include "runtime/function/scene/paper_look.h"

namespace Blunder {

class SceneInstance;

struct WorldLookDirectionalDef final {
  eastl::string name;
  eastl::string parent_area;
  Vec3 position{0.0f};
  Vec3 emit{0.0f, 0.0f, -1.0f};
  Vec3 color{1.0f};
  float energy{1.0f};
  bool shadows{false};
  bool illuminate_and_shadows{false};
};

struct WorldLookSpotDef final {
  eastl::string name;
  eastl::string parent_area;
  Vec3 position{0.0f};
  Vec3 emit{0.0f, 0.0f, -1.0f};
  Vec3 color{1.0f};
  float energy{1.0f};
  float range{10.0f};
  float outer_cone_degrees{45.0f};
  bool negative{false};
};

struct WorldLookLightAreaDef final {
  eastl::string name;
  bool invert{false};
  float fade_time{5.0f};
  float dimming_target_factor{0.0f};
};

struct WorldLookAreaVolumeDef final {
  eastl::string area_name;
  Vec3 center{0.0f};
  float radius{1.0f};
  float half_height{1.0f};
};

struct WorldLookPreset final {
  bool has_environment{false};
  EnvironmentComponent environment{};
  bool has_fog{false};
  FogComponent fog{};
  eastl::vector<WorldLookDirectionalDef> directionals;
  eastl::vector<WorldLookSpotDef> spots;
  eastl::vector<WorldLookLightAreaDef> light_areas;
  eastl::vector<WorldLookAreaVolumeDef> area_volumes;
};

BLUNDER_CORE_API
const EnvironmentComponent* pickEnvironment(const SceneInstance& scene);
BLUNDER_CORE_API
PaperLookGlobals scenePaperLookGlobals();
BLUNDER_CORE_API
void setScenePaperLookGlobals(const PaperLookGlobals& globals);
BLUNDER_CORE_API
void setScenePaperWearFocus(int index, const Vec3& world_pos);
BLUNDER_CORE_API
void resetScenePaperLookGlobals();

BLUNDER_CORE_API
bool loadWorldLookPresetFile(const char* file_path,
                             WorldLookPreset& out_preset);
BLUNDER_CORE_API
bool loadWorldLookPresetFromText(const char* yaml_text,
                                 WorldLookPreset& out_preset);
BLUNDER_CORE_API
void applyWorldLookPreset(SceneInstance& scene, const WorldLookPreset& preset,
                          const Vec3* initial_focus_points = nullptr,
                          size_t initial_focus_count = 0,
                          bool disable_existing_directionals = true);

BLUNDER_CORE_API
void tickSceneLightAreas(SceneInstance& scene, const Vec3* focus_points,
                         size_t focus_count, float delta_time);
BLUNDER_CORE_API
void tickSceneParticles(SceneInstance& scene, float delta_time, bool paused);
BLUNDER_CORE_API
void tickSceneEnvironmentAndParticles(SceneInstance& scene, float delta_time,
                                      bool paused);
BLUNDER_CORE_API
void resetSceneEnvironmentAndParticles();
BLUNDER_CORE_API
void querySceneParticleStats(SceneInstance& scene, int& out_particles_alive,
                             int& out_multimesh_active,
                             int& out_collision_boxes);

}  // namespace Blunder
