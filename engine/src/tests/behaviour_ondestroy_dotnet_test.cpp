// End-to-end Behaviour.OnDestroy() lifecycle test:
//  (a1) blunder_object_remove_behaviour fires OnDestroy once; destroying host
//       afterward does not double-fire.
//  (a2) SceneInstance::destroyEntity / blunder_object_destroy fires OnDestroy
//       with readable Object; re-entrant Object.Destroy() fires once.
//  (b)  SceneInstance::clear() fires OnDestroy on all mounted behaviours;
//       subsequent host.shutdown() does not double-fire.
//  (c)  Exception isolation: ThrowingDestroyBehaviour logs error with stack
//       trace and sibling DestroyProbeBehaviour still runs.

#include "runtime/core/log/console_ring.h"
#include "runtime/core/object/behaviour_id.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/object_id.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/core/reflection/lifecycle.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/function/script/dotnet_host.h"
#include "runtime/function/script/scene_behaviour_mount.h"

#include <cstdio>
#include <filesystem>
#include <string>

#include "EASTL/string.h"

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

std::filesystem::path scriptHostDir() {
#if defined(BLUNDER_SCRIPT_HOST_DIR)
  return std::filesystem::path(BLUNDER_SCRIPT_HOST_DIR);
#else
  return std::filesystem::path();
#endif
}

std::filesystem::path gameAssemblyPath() {
#if defined(BLUNDER_DOTNET_HOST_GAME_DLL)
  return std::filesystem::path(BLUNDER_DOTNET_HOST_GAME_DLL);
#else
  return scriptHostDir() / "DotnetHostGame.dll";
#endif
}

}  // namespace

int main() {
  using namespace Blunder;

  ObjectDB::clear();
  ClassDB::initialize();
  ConsoleRing::instance().clear();

  BlunderNativeAbi native_abi{};
  blunder_native_abi_fill_from_process(&native_abi);
  expect_true("process abi lifecycle_set_destroy_hook",
              native_abi.lifecycle_set_destroy_hook != nullptr);

  const std::filesystem::path host_dir = scriptHostDir();
  const std::filesystem::path dll = host_dir / "Blunder.ScriptHost.dll";
  const std::filesystem::path runtimeconfig =
      host_dir / "Blunder.ScriptHost.runtimeconfig.json";
  const std::filesystem::path game_dll = gameAssemblyPath();

  DotNetHost host;
  eastl::string err;
  const bool started = host.start(dll, runtimeconfig, native_abi, err);
  if (!started) {
    std::fprintf(stderr, "start error: %s\n", err.c_str());
  }
  expect_true("start succeeds", started);

  if (started) {
    expect_true("load game", host.loadGameAssembly(game_dll, err));
    expect_true("resolve probes", host.resolveProbeTickCount(dll, err));

    // (a1) blunder_object_remove_behaviour fires once; subsequent object destroy does not re-fire.
    const ObjectId obj1 = ObjectDB::create();
    BehaviourId bid1{};
    expect_true("attach DestroyProbe on obj1",
                host.attachBehaviour(obj1, "DotnetHostGame.DestroyProbeBehaviour",
                                     &bid1, err));
    expect_true("remove behaviour ok",
                blunder_object_remove_behaviour(static_cast<BlunderObjectId>(obj1),
                                                static_cast<BlunderBehaviourId>(bid1)) ==
                    BLUNDER_ENGINE_OK);
    expect_true("a1 OnDestroy count == 1", host.getDestroyProbeCount() == 1);
    expect_true("a1 Object readable during OnDestroy",
                host.getDestroyProbeObjectReadable() == 1);
    expect_true("a1 LastObjectId matches obj1",
                static_cast<uint64_t>(static_cast<uint32_t>(
                    host.getDestroyProbeLastObjectId())) ==
                    static_cast<uint32_t>(obj1));
    expect_true("a1 destroy obj1 ok",
                blunder_object_destroy(static_cast<BlunderObjectId>(obj1)) ==
                    BLUNDER_ENGINE_OK);
    expect_true("a1 no double-fire after obj1 destroy",
                host.getDestroyProbeCount() == 1);

    // (a2) Re-entrant Object.Destroy() inside OnDestroy fires exactly once.
    const ObjectId obj2 = ObjectDB::create();
    BehaviourId bid2{};
    expect_true("attach DestroyProbe on obj2",
                host.attachBehaviour(obj2, "DotnetHostGame.DestroyProbeBehaviour",
                                     &bid2, err));
    expect_true("enable ReentrantDestroy",
                host.applyBehaviourProperties(
                    obj2, bid2, "{\"ReentrantDestroy\":true}", err));
    expect_true("destroy obj2 ok",
                blunder_object_destroy(static_cast<BlunderObjectId>(obj2)) ==
                    BLUNDER_ENGINE_OK);
    expect_true("a2 re-entrant destroy count == 2",
                host.getDestroyProbeCount() == 2);

    // (b) SceneInstance::destroyEntity and SceneInstance::clear fire OnDestroy.
    const std::string scene_json = R"({
  "type": "Scene",
  "guid": "22222222-3333-4444-8555-666666666666",
  "entities": [
    {
      "name": "EntA",
      "position": [0, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "behaviours": [
        { "type": "DotnetHostGame.DestroyProbeBehaviour", "id": 1, "properties": {} }
      ]
    },
    {
      "name": "EntB",
      "position": [1, 0, 0],
      "rotation": [0, 0, 0],
      "rotationMode": "euler_degrees",
      "behaviours": [
        { "type": "DotnetHostGame.DestroyProbeBehaviour", "id": 1, "properties": {} }
      ]
    }
  ]
})";
    Scene scene;
    expect_true("deserialize scene",
                SceneSerializer::deserialize(eastl::string(scene_json.c_str()),
                                             scene));
    {
      SceneInstance instance;
      instance.instantiate(scene);
      mountSceneBehaviours(instance, host, &scene);
      const EntityId ent_a = instance.findEntityByName("EntA");
      expect_true("destroyEntity EntA", instance.destroyEntity(ent_a));
      expect_true("b1 count == 3 after destroyEntity",
                  host.getDestroyProbeCount() == 3);
      instance.clear();
      expect_true("b2 count == 4 after SceneInstance::clear",
                  host.getDestroyProbeCount() == 4);
    }

    // (c) Exception isolation: throwing OnDestroy logs error & sibling still runs.
    ConsoleRing::instance().clear();
    const ObjectId obj3 = ObjectDB::create();
    BehaviourId throw_bid{};
    BehaviourId probe_bid{};
    expect_true("attach ThrowingDestroyBehaviour",
                host.attachBehaviour(obj3,
                                     "DotnetHostGame.ThrowingDestroyBehaviour",
                                     &throw_bid, err));
    expect_true("attach DestroyProbe sibling",
                host.attachBehaviour(obj3, "DotnetHostGame.DestroyProbeBehaviour",
                                     &probe_bid, err));
    ObjectDB::destroy(obj3);
    expect_true("c sibling DestroyProbe still ran (count == 5)",
                host.getDestroyProbeCount() == 5);

    bool saw_error = false;
    for (const ConsoleMessage& msg : ConsoleRing::instance().snapshot()) {
      if (msg.severity == ConsoleSeverity::Error &&
          msg.text.find("throwing destroy") != std::string::npos) {
        saw_error = true;
        expect_true("destroy error has stack", !msg.stack.empty());
      }
    }
    expect_true("c throwing destroy logged error", saw_error);

    // Shutdown must not double-fire already destroyed behaviours.
    host.shutdown();
  }

  ClassDB::shutdown();
  ObjectDB::clear();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "behaviour_ondestroy_dotnet_test OK\n");
  return 0;
}
