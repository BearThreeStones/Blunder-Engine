// End-to-end true in-process C# script hot-reload test:
//  - Builds a temporary companion DLL + game fixture DLL (+ PDB) referencing
//    staged Blunder.Api.dll with Private=false.
//  - Loads v1 into a collectible ALC via MemoryStream, mounts behaviours, ticks.
//  - Overwrites & rebuilds v2 (removing one Behaviour type) onto the EXACT SAME
//    DLL + PDB paths while v1 is loaded (proves zero Windows file locks).
//  - Reloads in-process via reloadRuntimeScriptsInProcess, asserts:
//      * old_alc_unloaded == true (WeakReference.IsAlive == false)
//      * v2 [ModuleInitializer] ran
//      * v2 code + companion DLL executed with preserved runtime & bag props
//      * removed type skipped gracefully with script_peer == nullptr
//      * missing DLL fails before unload
//      * corrupt DLL fails cleanly after unload and recovers on valid reload
//      * multi-object BehaviourId == 1 peer isolation holds across reload

#include "runtime/core/log/log_system.h"
#include "runtime/core/object/behaviour_id.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/core/reflection/lifecycle.h"
#include "runtime/core/reflection/variant.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/function/script/dotnet_host.h"
#include "runtime/function/script/scene_behaviour_mount.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "EASTL/string.h"

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

fs::path scriptHostDir() {
#if defined(BLUNDER_SCRIPT_HOST_DIR)
  return fs::path(BLUNDER_SCRIPT_HOST_DIR);
#else
  return fs::path();
#endif
}

bool writeTextFile(const fs::path& path, const std::string& content) {
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) {
    return false;
  }
  out.write(content.data(), static_cast<std::streamsize>(content.size()));
  return out.good();
}

std::string readTextFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return {};
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::string jsonEscapePath(const fs::path& path) {
  const std::string generic = path.generic_string();
  std::string out;
  out.reserve(generic.size() + 4);
  for (char c : generic) {
    if (c == '"' || c == '\\') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  return out;
}

#ifdef _WIN32
std::wstring quoteArg(const std::wstring& arg) {
  if (arg.find_first_of(L" \t\"") == std::wstring::npos) {
    return arg;
  }
  std::wstring out = L"\"";
  for (wchar_t c : arg) {
    if (c == L'"') {
      out += L"\\\"";
    } else {
      out += c;
    }
  }
  out += L'"';
  return out;
}

int runDotnetBuild(const fs::path& csproj, const fs::path& out_dir) {
  std::wstring cmd = L"dotnet build ";
  cmd += quoteArg(csproj.wstring());
  cmd += L" -c Debug --no-incremental --nologo -o ";
  cmd += quoteArg(out_dir.wstring());

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  const BOOL ok =
      CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                     CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  if (!ok) {
    return -1;
  }
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD exit_code = 1;
  GetExitCodeProcess(pi.hProcess, &exit_code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return static_cast<int>(exit_code);
}
#else
int runDotnetBuild(const fs::path& csproj, const fs::path& out_dir) {
  const std::string cmd = "dotnet build \"" + csproj.string() +
                          "\" -c Debug --no-incremental --nologo -o \"" +
                          out_dir.string() + "\"";
  return std::system(cmd.c_str());
}
#endif

std::string makeCompanionCsproj() {
  return R"(<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net10.0</TargetFramework>
    <ImplicitUsings>enable</ImplicitUsings>
    <Nullable>enable</Nullable>
    <DebugType>portable</DebugType>
  </PropertyGroup>
</Project>
)";
}

std::string makeFixtureCsproj(const fs::path& api_dll,
                              const fs::path& companion_csproj) {
  return "<Project Sdk=\"Microsoft.NET.Sdk\">\n"
         "  <PropertyGroup>\n"
         "    <TargetFramework>net10.0</TargetFramework>\n"
         "    <ImplicitUsings>enable</ImplicitUsings>\n"
         "    <Nullable>enable</Nullable>\n"
         "    <DebugType>portable</DebugType>\n"
         "  </PropertyGroup>\n"
         "  <ItemGroup>\n"
         "    <ProjectReference Include=\"" +
         companion_csproj.generic_string() +
         "\" />\n"
         "    <Reference Include=\"Blunder.Api\">\n"
         "      <HintPath>" +
         api_dll.generic_string() +
         "</HintPath>\n"
         "      <Private>false</Private>\n"
         "    </Reference>\n"
         "  </ItemGroup>\n"
         "</Project>\n";
}

std::string makeCompanionSource(const char* tag) {
  return std::string(R"(namespace HotReloadCompanion;

public static class CompanionInfo
{
    public const string Tag = ")") +
         tag + R"(";
}
)";
}

std::string makeV1Source(const fs::path& init_log) {
  return R"(using System.Globalization;
using System.IO;
using System.Runtime.CompilerServices;
using Blunder;
using HotReloadCompanion;

namespace HotReloadFixture;

public static class ModuleHooks
{
    static readonly Action<float, bool> s_tickHook = (dt, paused) => { };
    static readonly Action<string, float> s_subtitleSink = (t, s) => { };
    static readonly Action<string, string, float> s_labelSink = (e, t, s) => { };
    static readonly Func<string> s_save = () => "{}";
    static readonly Action<string> s_load = _ => { };
    static readonly Action<float> s_topple = _ => { };
    static readonly Action<float> s_wiggle = _ => { };
    static readonly Action<AudioBusVolumes> s_audio = _ => { };
    static readonly Action<float> s_flow = _ => { };

    [ModuleInitializer]
    public static void Init()
    {
        GameplayHost.SetTickHook(s_tickHook);
        WorldContent.SetTestSinks(s_subtitleSink, s_labelSink);
        Persist.Register(s_save, s_load);
        Topple.Register(s_topple);
        Wiggle.Register(s_wiggle);
        Audio.SetBusVolumeSinkForTests(s_audio);
        PlayShell.SetHook(s_flow);
        File.AppendAllText(@")" +
         init_log.generic_string() + R"(", "MODULE_INIT_V1\n");
    }
}

public sealed class HotReloadProbeBehaviour : Behaviour
{
    public bool EnabledFlag = false;
    public float Speed = 1.0f;
    public string Label = "default";
    public int TickCount = 0;
    public string StateFile = "";
    public int ReadyCount { get; set; }

    public int CodeVersion => 1;

    public override void Ready()
    {
        ReadyCount += 1;
    }

    public override void Tick(float deltaTime)
    {
        TickCount += 1;
        Speed = 7.25f;
        WriteState();
    }

    public override void OnDestroy()
    {
        File.AppendAllText(@")" +
         init_log.generic_string() + R"(", $"DESTROY_V1:{Label}\n");
    }

    void WriteState()
    {
        if (string.IsNullOrEmpty(StateFile))
        {
            return;
        }
        string line = string.Format(
            CultureInfo.InvariantCulture,
            "codeVer={0}|ticks={1}|speed={2}|label={3}|flag={4}|ready={5}|obj={6}|bid={7}|comp={8}",
            CodeVersion, TickCount, Speed, Label, EnabledFlag, ReadyCount,
            Object.Id, BehaviourId, CompanionInfo.Tag);
        File.WriteAllText(StateFile, line);
    }
}

public sealed class RemovedInV2Behaviour : Behaviour
{
    public override void Tick(float deltaTime) { }

    public override void OnDestroy()
    {
        File.AppendAllText(@")" +
         init_log.generic_string() + R"(", "DESTROY_REMOVED\n");
    }
}

public sealed class ThrowingDestroyV1Behaviour : Behaviour
{
    public override void OnDestroy()
    {
        throw new InvalidOperationException("throwing destroy v1");
    }
}
)";
}

std::string makeV2Source(const fs::path& init_log) {
  return R"(using System.Globalization;
using System.IO;
using System.Runtime.CompilerServices;
using Blunder;
using HotReloadCompanion;

namespace HotReloadFixture;

public static class ModuleHooks
{
    static readonly Action<float, bool> s_tickHook = (dt, paused) => { };
    static readonly Action<string, float> s_subtitleSink = (t, s) => { };
    static readonly Action<string, string, float> s_labelSink = (e, t, s) => { };
    static readonly Func<string> s_save = () => "{}";
    static readonly Action<string> s_load = _ => { };
    static readonly Action<float> s_topple = _ => { };
    static readonly Action<float> s_wiggle = _ => { };
    static readonly Action<AudioBusVolumes> s_audio = _ => { };
    static readonly Action<float> s_flow = _ => { };

    [ModuleInitializer]
    public static void Init()
    {
        GameplayHost.SetTickHook(s_tickHook);
        WorldContent.SetTestSinks(s_subtitleSink, s_labelSink);
        Persist.Register(s_save, s_load);
        Topple.Register(s_topple);
        Wiggle.Register(s_wiggle);
        Audio.SetBusVolumeSinkForTests(s_audio);
        PlayShell.SetHook(s_flow);
        File.AppendAllText(@")" +
         init_log.generic_string() + R"(", "MODULE_INIT_V2\n");
    }
}

public sealed class HotReloadProbeBehaviour : Behaviour
{
    public bool EnabledFlag = false;
    public float Speed = 1.0f;
    public string Label = "default";
    public int TickCount = 0;
    public string StateFile = "";
    public int ReadyCount { get; set; }

    public int CodeVersion => 2;

    public override void Ready()
    {
        ReadyCount += 1;
    }

    public override void Tick(float deltaTime)
    {
        TickCount += 10;
        WriteState();
    }

    void WriteState()
    {
        if (string.IsNullOrEmpty(StateFile))
        {
            return;
        }
        string line = string.Format(
            CultureInfo.InvariantCulture,
            "codeVer={0}|ticks={1}|speed={2}|label={3}|flag={4}|ready={5}|obj={6}|bid={7}|comp={8}",
            CodeVersion, TickCount, Speed, Label, EnabledFlag, ReadyCount,
            Object.Id, BehaviourId, CompanionInfo.Tag);
        File.WriteAllText(StateFile, line);
    }
}
)";
}

}  // namespace

int main() {
  using namespace Blunder;

  ensureLogger();
  ObjectDB::clear();
  ClassDB::initialize();

  const fs::path host_dir = scriptHostDir();
  const fs::path script_host_dll = host_dir / "Blunder.ScriptHost.dll";
  const fs::path runtimeconfig =
      host_dir / "Blunder.ScriptHost.runtimeconfig.json";
  const fs::path api_dll = host_dir / "Blunder.Api.dll";

  const auto stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  const fs::path temp_root =
      fs::temp_directory_path() /
      ("blunder_hot_reload_test_" + std::to_string(stamp));
  const fs::path companion_dir = temp_root / "HotReloadCompanion";
  const fs::path fixture_dir = temp_root / "HotReloadFixture";
  const fs::path out_dir = temp_root / "scripts_bin";
  const fs::path game_dll = out_dir / "HotReloadFixture.dll";
  const fs::path game_pdb = out_dir / "HotReloadFixture.pdb";
  const fs::path init_log = temp_root / "init_log.txt";
  const fs::path actor_state = temp_root / "actor_state.txt";
  const fs::path obj_a_state = temp_root / "obj_a_state.txt";
  const fs::path obj_b_state = temp_root / "obj_b_state.txt";

  const fs::path companion_csproj = companion_dir / "HotReloadCompanion.csproj";
  const fs::path companion_cs = companion_dir / "CompanionInfo.cs";
  const fs::path fixture_csproj = fixture_dir / "HotReloadFixture.csproj";
  const fs::path fixture_cs = fixture_dir / "Behaviours.cs";

  expect_true("write companion csproj",
              writeTextFile(companion_csproj, makeCompanionCsproj()));
  expect_true("write companion v1",
              writeTextFile(companion_cs, makeCompanionSource("COMP_V1")));
  expect_true("write fixture csproj",
              writeTextFile(fixture_csproj,
                            makeFixtureCsproj(api_dll, companion_csproj)));
  expect_true("write fixture v1",
              writeTextFile(fixture_cs, makeV1Source(init_log)));

  const int build_v1 = runDotnetBuild(fixture_csproj, out_dir);
  expect_true("dotnet build v1 exits 0", build_v1 == 0);
  expect_true("v1 dll exists", fs::is_regular_file(game_dll));
  expect_true("v1 pdb exists", fs::is_regular_file(game_pdb));

  BlunderNativeAbi native_abi{};
  blunder_native_abi_fill_from_process(&native_abi);
  expect_true("process abi populated", native_abi.object_create != nullptr);

  DotNetHost host;
  eastl::string err;
  const bool started = host.start(script_host_dll, runtimeconfig, native_abi, err);
  if (!started) {
    std::fprintf(stderr, "start error: %s\n", err.c_str());
  }
  expect_true("host start", started);

  bool loaded = false;
  if (started) {
    loaded = host.loadGameAssembly(game_dll, err);
    if (!loaded) {
      std::fprintf(stderr, "load v1 error: %s\n", err.c_str());
    }
  }
  expect_true("load v1 ok", loaded);
  expect_true("hasGameAssembly after v1", host.hasGameAssembly());

  if (started && loaded) {
    const std::string init_after_v1 = readTextFile(init_log);
    expect_true("v1 ModuleInitializer ran",
                init_after_v1.find("MODULE_INIT_V1") != std::string::npos);

    const std::string scene_json =
        "{\n"
        "  \"type\": \"Scene\",\n"
        "  \"guid\": \"11111111-2222-4333-8444-555555555555\",\n"
        "  \"entities\": [\n"
        "    {\n"
        "      \"name\": \"Actor\",\n"
        "      \"position\": [0, 0, 0],\n"
        "      \"rotation\": [0, 0, 0],\n"
        "      \"rotationMode\": \"euler_degrees\",\n"
        "      \"behaviours\": [\n"
        "        {\n"
        "          \"type\": \"HotReloadFixture.HotReloadProbeBehaviour\",\n"
        "          \"id\": 1,\n"
        "          \"properties\": {\n"
        "            \"EnabledFlag\": true,\n"
        "            \"Speed\": 1.5,\n"
        "            \"Label\": \"persisted\",\n"
        "            \"StateFile\": \"" +
        jsonEscapePath(actor_state) +
        "\"\n"
        "          }\n"
        "        },\n"
        "        {\n"
        "          \"type\": \"HotReloadFixture.RemovedInV2Behaviour\",\n"
        "          \"id\": 2,\n"
        "          \"properties\": {}\n"
        "        },\n"
        "        {\n"
        "          \"type\": \"HotReloadFixture.ThrowingDestroyV1Behaviour\",\n"
        "          \"id\": 3,\n"
        "          \"properties\": {}\n"
        "        }\n"
        "      ]\n"
        "    }\n"
        "  ]\n"
        "}\n";

    Scene scene;
    expect_true("deserialize scene",
                SceneSerializer::deserialize(eastl::string(scene_json.c_str()),
                                             scene));
    SceneInstance instance;
    instance.instantiate(scene);

    const EntityId actor_id = instance.findEntityByName("Actor");
    Object* actor = ObjectDB::findByEntityId(actor_id);
    expect_true("actor object bound", actor != nullptr);

    mountSceneBehaviours(instance, host, &scene);
    if (actor != nullptr) {
      expect_true(
          "v1 slot 1 peer non-null",
          actor->getBehaviourScriptPeer(static_cast<BehaviourId>(1)) != nullptr);
      expect_true(
          "v1 slot 2 peer non-null",
          actor->getBehaviourScriptPeer(static_cast<BehaviourId>(2)) != nullptr);
      LifecycleDispatch::invokeReady(actor);
      LifecycleDispatch::invokeTick(actor, 0.016f);
    }

    const std::string v1_state = readTextFile(actor_state);
    expect_true("v1 codeVer=1",
                v1_state.find("codeVer=1") != std::string::npos);
    expect_true("v1 ticks=1", v1_state.find("ticks=1|") != std::string::npos);
    expect_true("v1 mutated speed=7.25",
                v1_state.find("speed=7.25|") != std::string::npos);
    expect_true("v1 label=persisted",
                v1_state.find("label=persisted|") != std::string::npos);
    expect_true("v1 flag=True",
                v1_state.find("flag=True|") != std::string::npos);
    expect_true("v1 comp=COMP_V1",
                v1_state.find("comp=COMP_V1") != std::string::npos);

    // Overwrite source & rebuild directly onto the SAME loaded DLL + PDB paths.
    expect_true("write companion v2",
                writeTextFile(companion_cs, makeCompanionSource("COMP_V2")));
    expect_true("write fixture v2",
                writeTextFile(fixture_cs, makeV2Source(init_log)));
    const int build_v2 = runDotnetBuild(fixture_csproj, out_dir);
    expect_true("in-place overwrite dotnet build v2 exits 0 (no file lock)",
                build_v2 == 0);

    // Hot reload in-process.
    const SceneScriptsReloadReport reload =
        reloadRuntimeScriptsInProcess(host, &instance, &scene, game_dll);
    if (!reload.ok) {
      std::fprintf(stderr, "reload error: %s\n", reload.error.c_str());
    }
    expect_true("reload ok", reload.ok);
    expect_true("old ALC unloaded (WeakReference.IsAlive == false)",
                reload.old_alc_unloaded);
    expect_true("remounted_count == 1", reload.remounted_count == 1);
    expect_true("skipped_count == 2", reload.skipped_count == 2);
    expect_true("skipped_types contains RemovedInV2Behaviour",
                reload.skipped_types.size() == 2 &&
                    reload.skipped_types[0] ==
                        "HotReloadFixture.RemovedInV2Behaviour");

    const std::string init_after_v2 = readTextFile(init_log);
    expect_true("v2 ModuleInitializer ran",
                init_after_v2.find("MODULE_INIT_V2") != std::string::npos);
    expect_true("v1 probe OnDestroy ran before ALC unload",
                init_after_v2.find("DESTROY_V1:persisted") != std::string::npos);
    expect_true("v1 removed OnDestroy ran before ALC unload",
                init_after_v2.find("DESTROY_REMOVED") != std::string::npos);

    if (actor != nullptr) {
      expect_true(
          "v2 slot 1 peer non-null",
          actor->getBehaviourScriptPeer(static_cast<BehaviourId>(1)) != nullptr);
      expect_true(
          "removed slot 2 peer null",
          actor->getBehaviourScriptPeer(static_cast<BehaviourId>(2)) == nullptr);
      expect_true("slot 1 ready reset after reload",
                  !actor->isBehaviourReadyInvoked(static_cast<BehaviourId>(1)));
      LifecycleDispatch::invokeReady(actor);
      LifecycleDispatch::invokeTick(actor, 0.016f);
    }

    const std::string v2_state = readTextFile(actor_state);
    expect_true("v2 codeVer=2",
                v2_state.find("codeVer=2") != std::string::npos);
    expect_true("v2 ticks=11 (preserved 1 + v2 +=10)",
                v2_state.find("ticks=11|") != std::string::npos);
    expect_true("v2 speed=7.25 preserved runtime mutation",
                v2_state.find("speed=7.25|") != std::string::npos);
    expect_true("v2 label=persisted preserved",
                v2_state.find("label=persisted|") != std::string::npos);
    expect_true("v2 flag=True preserved",
                v2_state.find("flag=True|") != std::string::npos);
    expect_true("v2 ready count preserved + re-invoked (2)",
                v2_state.find("ready=2|") != std::string::npos);
    expect_true("v2 companion updated to COMP_V2",
                v2_state.find("comp=COMP_V2") != std::string::npos);

    // Failure path 1: Missing DLL must fail BEFORE unloading v2.
    const ScriptReloadResult missing_res =
        host.reloadGameAssembly(temp_root / "missing.dll");
    expect_true("missing dll reload fails", !missing_res.ok);
    expect_true("missing dll leaves v2 loaded", host.hasGameAssembly());
    if (actor != nullptr) {
      LifecycleDispatch::invokeTick(actor, 0.016f);
    }
    const std::string after_missing = readTextFile(actor_state);
    expect_true("v2 still ticks after missing dll failure (ticks=21)",
                after_missing.find("ticks=21|") != std::string::npos);

    // Failure path 2: Corrupt DLL fails cleanly after unload; tick is safe no-op.
    const fs::path corrupt_dll = temp_root / "corrupt.dll";
    expect_true("write corrupt dll",
                writeTextFile(corrupt_dll, "NOT_A_VALID_PE_ASSEMBLY_123456"));
    const ScriptReloadResult corrupt_res = host.reloadGameAssembly(corrupt_dll);
    expect_true("corrupt dll reload fails", !corrupt_res.ok);
    expect_true("corrupt dll unloaded old ALC", corrupt_res.old_alc_unloaded);
    expect_true("hasGameAssembly false after corrupt load",
                !host.hasGameAssembly());
    if (actor != nullptr) {
      LifecycleDispatch::invokeTick(actor, 0.016f);
    }

    // Recovery: Reload valid v2 DLL again cleanly.
    const SceneScriptsReloadReport recovery =
        reloadRuntimeScriptsInProcess(host, &instance, &scene, game_dll);
    expect_true("recovery reload ok", recovery.ok);
    expect_true("recovery hasGameAssembly", host.hasGameAssembly());
    if (actor != nullptr) {
      LifecycleDispatch::invokeReady(actor);
      LifecycleDispatch::invokeTick(actor, 0.016f);
    }

    instance.clear();

    // Multi-object BehaviourId == 1 peer isolation across reload.
    const std::string multi_json =
        "{\n"
        "  \"type\": \"Scene\",\n"
        "  \"guid\": \"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee\",\n"
        "  \"entities\": [\n"
        "    {\n"
        "      \"name\": \"ObjA\",\n"
        "      \"position\": [0, 0, 0],\n"
        "      \"rotation\": [0, 0, 0],\n"
        "      \"rotationMode\": \"euler_degrees\",\n"
        "      \"behaviours\": [\n"
        "        {\n"
        "          \"type\": \"HotReloadFixture.HotReloadProbeBehaviour\",\n"
        "          \"id\": 1,\n"
        "          \"properties\": {\n"
        "            \"Label\": \"alpha\",\n"
        "            \"StateFile\": \"" +
        jsonEscapePath(obj_a_state) +
        "\"\n"
        "          }\n"
        "        }\n"
        "      ]\n"
        "    },\n"
        "    {\n"
        "      \"name\": \"ObjB\",\n"
        "      \"position\": [1, 0, 0],\n"
        "      \"rotation\": [0, 0, 0],\n"
        "      \"rotationMode\": \"euler_degrees\",\n"
        "      \"behaviours\": [\n"
        "        {\n"
        "          \"type\": \"HotReloadFixture.HotReloadProbeBehaviour\",\n"
        "          \"id\": 1,\n"
        "          \"properties\": {\n"
        "            \"Label\": \"beta\",\n"
        "            \"StateFile\": \"" +
        jsonEscapePath(obj_b_state) +
        "\"\n"
        "          }\n"
        "        }\n"
        "      ]\n"
        "    }\n"
        "  ]\n"
        "}\n";

    Scene multi_scene;
    expect_true("deserialize multi scene",
                SceneSerializer::deserialize(eastl::string(multi_json.c_str()),
                                             multi_scene));
    SceneInstance multi_inst;
    multi_inst.instantiate(multi_scene);
    Object* obj_a = ObjectDB::findByEntityId(multi_inst.findEntityByName("ObjA"));
    Object* obj_b = ObjectDB::findByEntityId(multi_inst.findEntityByName("ObjB"));
    expect_true("multi ObjA and ObjB bound",
                obj_a != nullptr && obj_b != nullptr);
    mountSceneBehaviours(multi_inst, host, &multi_scene);
    if (obj_a != nullptr && obj_b != nullptr) {
      LifecycleDispatch::invokeReady(obj_a);
      LifecycleDispatch::invokeReady(obj_b);
      LifecycleDispatch::invokeTick(obj_a, 0.016f);
      LifecycleDispatch::invokeTick(obj_b, 0.016f);
    }
    expect_true("multi pre-reload ObjA alpha",
                readTextFile(obj_a_state).find("label=alpha|") !=
                    std::string::npos);
    expect_true("multi pre-reload ObjB beta",
                readTextFile(obj_b_state).find("label=beta|") !=
                    std::string::npos);

    const SceneScriptsReloadReport multi_reload =
        reloadRuntimeScriptsInProcess(host, &multi_inst, &multi_scene, game_dll);
    expect_true("multi reload ok", multi_reload.ok);
    expect_true("multi reload old ALC unloaded", multi_reload.old_alc_unloaded);
    expect_true("multi reload remounted 2", multi_reload.remounted_count == 2);
    if (obj_a != nullptr && obj_b != nullptr) {
      LifecycleDispatch::invokeReady(obj_a);
      LifecycleDispatch::invokeReady(obj_b);
      LifecycleDispatch::invokeTick(obj_a, 0.016f);
      LifecycleDispatch::invokeTick(obj_b, 0.016f);
    }
    const std::string a_after = readTextFile(obj_a_state);
    const std::string b_after = readTextFile(obj_b_state);
    expect_true("multi post-reload ObjA still alpha",
                a_after.find("label=alpha|") != std::string::npos);
    expect_true("multi post-reload ObjB still beta",
                b_after.find("label=beta|") != std::string::npos);
    expect_true("multi post-reload ObjA ticks=20",
                a_after.find("ticks=20|") != std::string::npos);
    expect_true("multi post-reload ObjB ticks=20",
                b_after.find("ticks=20|") != std::string::npos);

    multi_inst.clear();
  }

  host.shutdown();
  ClassDB::shutdown();
  ObjectDB::clear();
  g_runtime_global_context.m_logger_system.reset();

  std::error_code ec;
  fs::remove_all(temp_root, ec);

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "dotnet_hot_reload_test OK\n");
  return 0;
}
