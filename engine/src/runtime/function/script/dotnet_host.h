#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include "runtime/core/object/behaviour_id.h"
#include "runtime/core/object/object_id.h"
#include "runtime/core/reflection/engine_c_abi.h"

#include <filesystem>

namespace Blunder {

struct ScriptReloadResult {
  bool ok{false};
  bool old_alc_unloaded{true};
  eastl::string error;
};

/// In-process CoreCLR host (nethost / hostfxr) that loads Blunder.ScriptHost.
/// Start failure is non-fatal: returns false and fills out_error (caller logs).
class BLUNDER_CORE_API DotNetHost {
 public:
  DotNetHost() = default;
  ~DotNetHost() { shutdown(); }

  DotNetHost(const DotNetHost&) = delete;
  DotNetHost& operator=(const DotNetHost&) = delete;

  /// Start ScriptHost and register `abi` into Blunder.Api before lifecycle hooks.
  /// Editor: fill via `blunder_native_abi_fill_from_process`.
  /// Approach A tests: fill via `blunder_native_abi_fill_from_module` (SHARED).
  bool start(const std::filesystem::path& script_host_dll,
             const std::filesystem::path& runtimeconfig,
             const BlunderNativeAbi& abi, eastl::string& out_error);

  bool loadGameAssembly(const std::filesystem::path& game_dll,
                        eastl::string& out_error);

  /// Detaches all native peers, clears managed delegate/handle registries,
  /// unloads the collectible game AssemblyLoadContext, and runs a bounded GC
  /// loop verifying via WeakReference that the ALC was reclaimed.
  bool unloadGameAssembly(bool* out_unloaded, eastl::string& out_error);

  /// Fail-fast validation before unload, then unloads the current game ALC
  /// and loads `game_dll` (+ sibling PDB) from memory streams into a fresh
  /// collectible ALC.
  ScriptReloadResult reloadGameAssembly(const std::filesystem::path& game_dll);

  bool attachBehaviour(ObjectId object, const char* clr_type_name,
                       BehaviourId* out_id, eastl::string& out_error);

  /// Apply JSON object of bool/number/string fields onto a mounted Behaviour.
  /// Unknown keys are skipped by ScriptHost.
  bool applyBehaviourProperties(ObjectId object, BehaviourId behaviour_id,
                                const char* utf8_json,
                                eastl::string& out_error);

  /// Capture supported public instance fields/properties from a mounted
  /// Behaviour as a UTF-8 JSON object for hot-reload state preservation.
  bool captureBehaviourProperties(ObjectId object, BehaviourId behaviour_id,
                                  eastl::string& out_json,
                                  eastl::string& out_error);

  /// Test seam: resolve `HostExports.GetProbeTickCount` / sibling FoundSibling
  /// / GetProbePropertyOk via reflection on the already-loaded game assembly.
  bool resolveProbeTickCount(const std::filesystem::path& script_host_dll,
                             eastl::string& out_error);
  int getProbeTickCount() const;
  int getProbeSiblingFound() const;
  /// 1 when ProbeBehaviour Ready captured expected property-bag values.
  int getProbePropertyOk() const;
  int getMessageProbeCount() const;
  int getMessageProbeLastId() const;
  int getDestroyProbeCount() const;
  int getDestroyProbeLastObjectId() const;
  int getDestroyProbeObjectReadable() const;
  /// 1 when object-slot bag overrode scene declaration on mount.
  int getProbeObjectBagWinsOk() const;

  /// True after a successful `loadGameAssembly`.
  bool hasGameAssembly() const { return m_game_assembly_loaded; }

  /// Path passed to the most recent successful `loadGameAssembly`.
  const std::filesystem::path& loadedGameAssemblyPath() const {
    return m_loaded_game_dll;
  }

  /// One project C# gameplay frame (camera, tether, walk). No-op when the host is down.
  bool tickGameplay(float delta_time, bool paused);

  void shutdown();
  bool isRunning() const { return m_running; }

 private:
  bool resolveExports(const std::filesystem::path& script_host_dll,
                      eastl::string& out_error);
  bool registerNativeAbi(const BlunderNativeAbi& abi, eastl::string& out_error);
  void closeHandles();

  bool m_running{false};
  void* m_hostfxr_lib{nullptr};
  void* m_host_context{nullptr};  // hostfxr_handle
  void* m_load_assembly_and_get_fn{nullptr};

  using LoadGameAssemblyFn = int (*)(const char* utf8_path);
  using UnloadGameAssemblyFn = int (*)(int* out_unloaded);
  using AttachBehaviourFn = int (*)(uint64_t object_id, const char* utf8_type,
                                    uint64_t* out_behaviour_id);
  using ApplyBehaviourPropertiesFn = int (*)(uint64_t object_id,
                                             uint64_t behaviour_id,
                                             const char* utf8_json);
  using CaptureBehaviourPropertiesFn = int (*)(uint64_t object_id,
                                               uint64_t behaviour_id,
                                               char* utf8_out, int capacity,
                                               int* out_length);
  using RegisterNativeAbiFn = int (*)(const BlunderNativeAbi* abi);
  using RegisterLifecycleHooksFn = void (*)();
  using ShutdownCleanupFn = void (*)();
  using TickGameplayFn = void (*)(float delta_time, int paused);
  using GetProbeTickCountFn = int (*)();

  LoadGameAssemblyFn m_load_game{nullptr};
  UnloadGameAssemblyFn m_unload_game{nullptr};
  AttachBehaviourFn m_attach{nullptr};
  ApplyBehaviourPropertiesFn m_apply_props{nullptr};
  CaptureBehaviourPropertiesFn m_capture_props{nullptr};
  RegisterNativeAbiFn m_register_abi{nullptr};
  RegisterLifecycleHooksFn m_register_hooks{nullptr};
  ShutdownCleanupFn m_shutdown_cleanup{nullptr};
  TickGameplayFn m_tick_gameplay{nullptr};
  GetProbeTickCountFn m_get_probe_tick{nullptr};
  GetProbeTickCountFn m_get_probe_sibling{nullptr};
  GetProbeTickCountFn m_get_probe_property_ok{nullptr};
  GetProbeTickCountFn m_get_message_probe_count{nullptr};
  GetProbeTickCountFn m_get_message_probe_last_id{nullptr};
  GetProbeTickCountFn m_get_destroy_probe_count{nullptr};
  GetProbeTickCountFn m_get_destroy_probe_last_object_id{nullptr};
  GetProbeTickCountFn m_get_destroy_probe_object_readable{nullptr};
  GetProbeTickCountFn m_get_probe_object_bag_wins_ok{nullptr};
  bool m_game_assembly_loaded{false};
  std::filesystem::path m_loaded_game_dll;
};

}  // namespace Blunder
