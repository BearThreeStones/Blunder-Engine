#include "runtime/core/log/console_ring.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/play_camera_resolve.h"
#include "runtime/function/scene/walk_drive.h"
#include "runtime/resource/asset/asset.h"

#include "EASTL/allocator.h"
#include "EASTL/string.h"
#include "EASTL/unordered_map.h"

#include <cstdio>
#include <cstdlib>

namespace {

int g_failures = 0;

void expect(const char* name, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "[FAIL] %s\n", name);
    ++g_failures;
  }
}

class TestAsset final : public Blunder::Asset {
 public:
  explicit TestAsset(const char* path)
      : Asset(Type::Unknown, Meta{eastl::string(path), {}, 0}) {}
};

}  // namespace

int main() {
  using namespace Blunder;

  // 1. ClassDB & ObjectDB single instance across executable <-> blunder_engine_core <-> blunder_engine_c
  ClassDB::initialize();
  const BlunderObjectId c_id = blunder_object_create();
  expect("blunder_object_create returned valid id", c_id != 0);
  expect("ObjectDB::get finds object created by blunder_engine_c",
         ObjectDB::get(static_cast<ObjectId>(c_id)) != nullptr);
  expect("blunder_object_is_valid agrees with ObjectDB",
         blunder_object_is_valid(c_id) == 1);
  expect("blunder_object_destroy succeeds",
         blunder_object_destroy(c_id) == BLUNDER_ENGINE_OK);
  expect("ObjectDB::get is null after blunder_object_destroy",
         ObjectDB::get(static_cast<ObjectId>(c_id)) == nullptr);

  // Reverse direction: create in core, observe in blunder_engine_c.
  const ObjectId core_id = ObjectDB::create();
  expect("ObjectDB::create returned valid id", core_id != k_invalid_object_id);
  expect("blunder_object_is_valid finds object created by core",
         blunder_object_is_valid(static_cast<BlunderObjectId>(core_id)) == 1);
  ObjectDB::destroy(core_id);
  expect("blunder_object_is_valid is 0 after ObjectDB::destroy",
         blunder_object_is_valid(static_cast<BlunderObjectId>(core_id)) == 0);

  // 2. RuntimeGlobalContext accessible as imported data symbol
  g_runtime_global_context.setPlayPaused(true);
  expect("g_runtime_global_context pause flag set",
         g_runtime_global_context.isPlayPaused());
  g_runtime_global_context.setPlayPaused(false);
  expect("g_runtime_global_context pause flag cleared",
         !g_runtime_global_context.isPlayPaused());

  // 3. Asset runtime ID counter (moved out-of-line into blunder_engine_core)
  TestAsset a1("virtual://test_a");
  TestAsset a2("virtual://test_b");
  expect("Asset runtime IDs are non-zero and strictly increasing",
         a1.runtimeId() > 0 && a2.runtimeId() > a1.runtimeId());

  // 4. CharacterController frame dt (moved out-of-line into blunder_engine_core)
  setCharacterControllerFrameDt(0.025f);
  expect("characterControllerFrameDt round-trips",
         characterControllerFrameDt() > 0.024f &&
             characterControllerFrameDt() < 0.026f);
  setCharacterControllerFrameDt(1.0f / 60.0f);

  // 5. Debug camera override (moved out-of-line into blunder_engine_core)
  const EntityId override_id = makeEntityId(7, 3);
  setDebugCameraOverrideEntityId(override_id);
  expect("debugCameraOverrideEntityId round-trips",
         getDebugCameraOverrideEntityId() == override_id);
  setDebugCameraOverrideEntityId(k_invalid_entity_id);
  expect("debugCameraOverrideEntityId clears",
         !isValid(getDebugCameraOverrideEntityId()));

  // 6. WalkDrive single instance across blunder_engine_core <-> blunder_engine_c
  clearWalkDrive();
  BlunderWalkDrive c_drive{};
  c_drive.follower_cap = 3.5f;
  c_drive.accel = 9.0f;
  expect("blunder_walk_submit succeeds",
         blunder_walk_submit(&c_drive) == BLUNDER_ENGINE_OK);
  const WalkDrive seen = currentWalkDrive();
  expect("currentWalkDrive sees blunder_walk_submit state",
         seen.active && seen.follower_cap > 3.4f && seen.follower_cap < 3.6f &&
             seen.accel > 8.9f && seen.accel < 9.1f);
  clearWalkDrive();
  expect("clearWalkDrive resets active flag", !currentWalkDrive().active);

  // 7. ConsoleRing singleton
  ConsoleRing& ring = ConsoleRing::instance();
  const size_t before = ring.size();
  ring.append(ConsoleSeverity::Log, ConsoleOrigin::EditorSession, "shared-core-smoke");
  expect("ConsoleRing::instance appends entry",
         ring.size() == before + 1 || ring.size() == kConsoleCapacity);

  // 8. EASTL allocator & empty-bucket array cross-DLL safety
  eastl::allocator* default_alloc = eastl::GetDefaultAllocator();
  expect("eastl::GetDefaultAllocator non-null", default_alloc != nullptr);
  {
    eastl::unordered_map<eastl::string, int> empty_map;
    expect("empty eastl::unordered_map starts empty", empty_map.empty());
    empty_map["key"] = 42;
    expect("eastl::unordered_map lookup works", empty_map["key"] == 42);
  }

  ClassDB::shutdown();

  if (g_failures != 0) {
    std::fprintf(stderr, "shared_core_singletons_test FAILED (%d failures)\n",
                 g_failures);
    return 1;
  }
  std::printf("shared_core_singletons_test PASSED\n");
  return 0;
}
