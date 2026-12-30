#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <string>

#include "EASTL/vector.h"

#include <SDL3/SDL.h>
#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL_main.h>

#include "runtime/core/log/console_ring.h"
#include "runtime/engine.h"
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/script/dotnet_host.h"
#include "runtime/function/script/scene_behaviour_mount.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/project/authorship_issue.h"
#include "runtime/project/input_replay_runtime.h"
#include "runtime/project/play_authorship_patch.h"
#include "runtime/project/play_frame.h"
#include "runtime/project/play_ipc.h"
#include "runtime/project/play_pose_preview.h"
#include "runtime/project/play_step.h"
#include "runtime/project/player_launch.h"

namespace {

Blunder::BlunderEngine* g_engine = nullptr;
Blunder::PlayerLaunch g_launch{};
std::unique_ptr<Blunder::PlayIpcClient> g_play_ipc;
std::unique_ptr<Blunder::InputReplayRuntime> g_replay;
uint32_t g_pending_step_ticks = 0;
bool g_pending_play_frame = false;
bool g_pending_reload = false;
std::string g_pending_scripts_reload_dll;
std::string g_pending_patch_json;

void raisePlayerWindow() {
  if (Blunder::g_runtime_global_context.m_window_system) {
    Blunder::g_runtime_global_context.m_window_system->requestStartupForeground();
  }
}

void handlePlayIpcCommand(Blunder::PlayIpcHostCommand command) {
  using Blunder::PlayIpcCommand;
  switch (command.command) {
    case PlayIpcCommand::Pause:
      Blunder::g_runtime_global_context.setPlayPaused(true);
      break;
    case PlayIpcCommand::Resume:
      Blunder::g_runtime_global_context.setPlayPaused(false);
      break;
    case PlayIpcCommand::Stop:
      Blunder::g_runtime_global_context.requestQuit();
      if (Blunder::g_runtime_global_context.m_window_system) {
        Blunder::g_runtime_global_context.m_window_system->requestClose();
      }
      break;
    case PlayIpcCommand::Step:
      if (!Blunder::g_runtime_global_context.isPlayPaused()) {
        if (g_play_ipc) {
          g_play_ipc->sendError(Blunder::k_request_play_step_requires_pause);
        }
        break;
      }
      g_pending_step_ticks = command.step_ticks;
      break;
    case PlayIpcCommand::Frame:
      g_pending_play_frame = true;
      break;
    case PlayIpcCommand::Reload:
      g_pending_reload = true;
      break;
    case PlayIpcCommand::ReloadScripts:
      g_pending_scripts_reload_dll = command.scripts_dll_path;
      break;
    case PlayIpcCommand::Patch:
      g_pending_patch_json = command.patch_json;
      break;
    case PlayIpcCommand::Raise:
      raisePlayerWindow();
      break;
    case PlayIpcCommand::Unknown:
    default:
      break;
  }
}

void sendPlayFrame() {
  if (!g_play_ipc) {
    return;
  }
  if (g_engine) {
    auto pump = []() {
      if (g_engine) {
        (void)g_engine->tickOneFrame(g_engine->calculateDeltaTime());
      }
    };
    Blunder::waitUntilMeshUploadsIdle(60000, pump);
    Blunder::waitUntilTextureUploadsIdle(20000, pump);
  }
  eastl::vector<uint8_t> rgba;
  uint32_t width = 0;
  uint32_t height = 0;
  if (!Blunder::capturePlayProcessFrame(rgba, width, height)) {
    return;
  }
  Blunder::PlayIpcFrameRecord rec;
  rec.width = width;
  rec.height = height;
  rec.encoding = "rgba8";
  rec.rgba.assign(rgba.begin(), rgba.end());
  g_play_ipc->sendFrame(rec);
}

bool connectPlayIpc(const Blunder::PlayIpcEndpoint& endpoint) {
  g_play_ipc = std::make_unique<Blunder::PlayIpcClient>();
  // Editor already holds the listen socket; retry briefly while Starting.
  for (int attempt = 0; attempt < 50; ++attempt) {
    if (g_play_ipc->connect(endpoint)) {
      g_play_ipc->setCommandHandler(handlePlayIpcCommand);
      return true;
    }
    SDL_Delay(20);
  }
  g_play_ipc.reset();
  return false;
}

}  // namespace

SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv) {
  try {
    g_launch = Blunder::parsePlayerLaunch(argc, argv);
    if (!g_launch.ok) {
      std::cerr << g_launch.error.c_str() << '\n';
      return SDL_APP_FAILURE;
    }

    Blunder::PlayIpcEndpoint ipc_endpoint{};
    if (!g_launch.play_ipc.empty()) {
      ipc_endpoint = Blunder::parsePlayIpcEndpoint(g_launch.play_ipc);
      if (!ipc_endpoint.ok) {
        std::cerr << "[engine_player] invalid --play-ipc: "
                  << ipc_endpoint.error.c_str() << '\n';
        return SDL_APP_FAILURE;
      }
    }

    if (!g_launch.save_dir.empty()) {
      Blunder::GameShell::setSaveDirectoryOverride(g_launch.save_dir.c_str());
    }

    int launch_w = g_launch.resolution_w;
    int launch_h = g_launch.resolution_h;
    if (!g_launch.replay_script.empty()) {
      g_replay = std::make_unique<Blunder::InputReplayRuntime>();
      std::string replay_err;
      if (!g_replay->initialize(g_launch.replay_script, g_launch.replay_out,
                                g_launch.replay_capture_source,
                                static_cast<double>(g_launch.replay_fixed_dt),
                                replay_err)) {
        std::cerr << "[engine_player] invalid replay script: "
                  << replay_err.c_str() << '\n';
        g_replay.reset();
        return SDL_APP_FAILURE;
      }
      if (launch_w <= 0 || launch_h <= 0) {
        launch_w = g_replay->resolutionWidth();
        launch_h = g_replay->resolutionHeight();
      }
    }

    g_engine = new Blunder::BlunderEngine();
    *appstate = g_engine;
    if (g_replay) {
      g_engine->setInputReplayRuntime(g_replay.get());
    }
    if (g_launch.has_position) {
      Blunder::g_runtime_global_context.setStartupWindowPosition(
          g_launch.pos_x, g_launch.pos_y);
    }
    g_engine->startEngine(g_launch.project_root, Blunder::EngineHostMode::Player,
                          eastl::string(g_launch.scene.c_str()),
                          g_launch.headless, launch_w, launch_h);
    g_engine->initialize(eastl::string(g_launch.scene.c_str()));
    raisePlayerWindow();

    if (ipc_endpoint.ok) {
      if (!connectPlayIpc(ipc_endpoint)) {
        std::cerr << "[engine_player] failed to connect play-ipc "
                  << Blunder::formatPlayIpcEndpoint(ipc_endpoint).c_str()
                  << '\n';
        return SDL_APP_FAILURE;
      }
      if (!g_play_ipc->announceReady()) {
        std::cerr << "[engine_player] failed to announce play-ipc ready\n";
        return SDL_APP_FAILURE;
      }
      std::cerr << "[engine_player] play IPC ready on "
                << Blunder::formatPlayIpcEndpoint(ipc_endpoint).c_str() << '\n';
    }

    return SDL_APP_CONTINUE;
  } catch (const std::exception& e) {
    std::cerr << "SDL_AppInit failed: " << e.what() << std::endl;
    return SDL_APP_FAILURE;
  } catch (...) {
    std::cerr << "SDL_AppInit failed: unknown exception" << std::endl;
    return SDL_APP_FAILURE;
  }
}

SDL_AppResult SDL_AppIterate(void* appstate) {
  auto* engine = static_cast<Blunder::BlunderEngine*>(appstate);
  if (!engine) {
    return SDL_APP_FAILURE;
  }
  try {
    if (g_play_ipc) {
      g_play_ipc->poll();
      for (Blunder::ConsoleMessage& msg :
           Blunder::ConsoleRing::instance().takePendingForward()) {
        Blunder::PlayIpcLogRecord rec;
        switch (msg.severity) {
          case Blunder::ConsoleSeverity::Warning:
            rec.sev = "warning";
            break;
          case Blunder::ConsoleSeverity::Error:
            rec.sev = "error";
            break;
          case Blunder::ConsoleSeverity::Log:
          default:
            rec.sev = "log";
            break;
        }
        rec.text = std::move(msg.text);
        rec.stack = std::move(msg.stack);
        rec.ms = msg.unix_ms;
        g_play_ipc->sendLog(rec);
      }
    }
    if (g_pending_reload) {
      g_pending_reload = false;
      bool ok = false;
      if (Blunder::SceneSystem* scenes =
              Blunder::g_runtime_global_context.m_scene_system.get()) {
        ok = scenes->reloadActiveFromDisk();
        if (ok) {
          Blunder::GameShell::instance().applyCameraSettings();
        }
      }
      if (g_play_ipc) {
        g_play_ipc->sendReloadAck(ok);
      }
    }
    if (!g_pending_scripts_reload_dll.empty()) {
      const std::string dll_path = std::move(g_pending_scripts_reload_dll);
      g_pending_scripts_reload_dll.clear();
      Blunder::PlayIpcScriptsReloadRecord ack;
      if (Blunder::DotNetHost* host =
              Blunder::g_runtime_global_context.m_dotnet_host.get()) {
        Blunder::SceneInstance* active =
            Blunder::g_runtime_global_context.m_scene_system
                ? Blunder::g_runtime_global_context.m_scene_system
                      ->getActiveInstance()
                : nullptr;
        const Blunder::SceneScriptsReloadReport report =
            Blunder::reloadRuntimeScriptsInProcess(
                *host, active, nullptr,
                std::filesystem::path(dll_path));
        ack.ok = report.ok;
        ack.unloaded = report.old_alc_unloaded;
        ack.remounted = report.remounted_count;
        ack.skipped = report.skipped_count;
        ack.error = report.error.c_str();
      } else {
        ack.ok = false;
        ack.error = "DotNetHost unavailable";
      }
      if (g_play_ipc) {
        g_play_ipc->sendScriptsReloadAck(ack);
      }
    }
    if (!g_pending_patch_json.empty()) {
      const std::string json = std::move(g_pending_patch_json);
      g_pending_patch_json.clear();
      std::string unknown;
      if (!Blunder::applyPlayAuthorshipPatchOnActiveScene(
              Blunder::g_runtime_global_context.m_scene_system.get(), json,
              &unknown) &&
          !unknown.empty() && g_play_ipc) {
        Blunder::PlayIpcIssueRecord issue;
        issue.sev = "warning";
        issue.code = Blunder::k_issue_play_patch_unknown_address;
        issue.address = unknown;
        g_play_ipc->sendIssue(issue);
      }
    }
    if (g_pending_step_ticks > 0) {
      const uint32_t ticks = g_pending_step_ticks;
      g_pending_step_ticks = 0;
      if (Blunder::g_runtime_global_context.isPlayPaused()) {
        Blunder::g_runtime_global_context.setPlayPaused(false);
        Blunder::applyPlayStep(true, ticks, [&](float dt) {
          (void)engine->tickOneFrame(dt);
        });
        Blunder::g_runtime_global_context.setPlayPaused(true);
      }
    } else {
      engine->preparePlayerFirstFrames();
      const float delta_time =
          (g_replay && g_replay->isActive() && g_replay->fixedDt() > 0.0)
              ? static_cast<float>(g_replay->fixedDt())
              : engine->calculateDeltaTime();
      if (!engine->tickOneFrame(delta_time)) {
        return SDL_APP_SUCCESS;
      }
    }
    if (g_pending_play_frame) {
      g_pending_play_frame = false;
      sendPlayFrame();
    }
    if (g_play_ipc) {
      Blunder::PlayIpcPosesRecord poses;
      Blunder::collectPlayPosesFromActiveScene(
          Blunder::g_runtime_global_context.m_scene_system.get(), poses);
      g_play_ipc->sendPoses(poses);
    }
    return SDL_APP_CONTINUE;
  } catch (const std::exception& e) {
    std::cerr << "SDL_AppIterate failed: " << e.what() << std::endl;
    return SDL_APP_FAILURE;
  } catch (...) {
    std::cerr << "SDL_AppIterate failed: unknown exception" << std::endl;
    return SDL_APP_FAILURE;
  }
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
  if (!event) {
    return SDL_APP_CONTINUE;
  }
  if (event->type == SDL_EVENT_QUIT) {
    return SDL_APP_SUCCESS;
  }

  auto* engine = static_cast<Blunder::BlunderEngine*>(appstate);
  if (!engine) {
    return SDL_APP_CONTINUE;
  }
  try {
    engine->processSdlEvent(*event);
  } catch (const std::exception& e) {
    std::cerr << "SDL_AppEvent failed: " << e.what() << std::endl;
    return SDL_APP_FAILURE;
  } catch (...) {
    std::cerr << "SDL_AppEvent failed: unknown exception" << std::endl;
    return SDL_APP_FAILURE;
  }
  return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result) {
  (void)result;
  if (g_replay) {
    g_replay->finalize();
  }
  g_play_ipc.reset();
  auto* engine = static_cast<Blunder::BlunderEngine*>(appstate);
  if (!engine) {
    engine = g_engine;
  }
  if (engine) {
    try {
      engine->setInputReplayRuntime(nullptr);
      engine->clear();
      engine->shutdownEngine();
    } catch (...) {
    }
    delete engine;
  }
  g_replay.reset();
  g_engine = nullptr;
}
