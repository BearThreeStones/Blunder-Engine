#include "runtime/function/global/global_context.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

#include <SDL3/SDL.h>

#include "runtime/core/base/macro.h"
#include "runtime/core/layer/layer_stack.h"
#include "runtime/core/log/console_ring.h"
#include "runtime/core/log/log_system.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/mesh_loader.h"
#include "runtime/core/reflection/class_db.h"
#include "runtime/engine.h"
// #include "runtime/function/framework/world/world_manager.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/rhi/i_render_backend.h"
#include "runtime/function/script/dotnet_host.h"
#include "runtime/function/script/scene_behaviour_mount.h"
#include "runtime/function/script/scripts_builder.h"
#include "runtime/project/play_preflight.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/core/reflection/native_abi_provider.h"
#include "runtime/function/slint/slint_system.h"
#include "runtime/function/ui/editor_service_handles.h"
#include "runtime/function/ui/ui_host.h"
#include "runtime/function/ui/active_scene_display.h"
#include "runtime/function/ui/startup_cover.h"
#include "runtime/function/ui/engine_open_progress.h"
#include "runtime/function/ui/viewport/sdl_viewport_sink.h"
#include "runtime/function/ui/viewport/slint_viewport_sink.h"
#include "runtime/function/ui/viewport/ui_viewport_bridge.h"
#include "runtime/core/layer/layer.h"
#include "runtime/function/ui/viewport/viewport_input_layer.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/platform/input/input_system.h"
// #include "runtime/function/particle/particle_manager.h"
#include "runtime/function/audio/audio_system.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/resource/asset_registry/asset_registry.h"
#include "runtime/resource/asset_import/asset_import_service.h"
#include "runtime/resource/asset_cook/asset_compiler_service.h"
#include "runtime/resource/thumbnail/thumbnail_generator.h"
#include "runtime/function/render/mesh_preview/mesh_preview_offscreen_backend.h"
#include "runtime/function/render/mesh_preview/mesh_preview_render.h"
#include "runtime/function/render/scene_thumbnail/scene_thumbnail_render.h"
#include "runtime/resource/content_browser/content_browser_system.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/editor/hierarchy_system.h"
#include "runtime/function/editor/editor_scene_edit_system.h"
#include "runtime/function/editor/placement_preview_controller.h"
#include "runtime/function/editor/animation_preview_controller.h"
#include "runtime/function/editor/animation_sync_cine_preview_controller.h"
#include "runtime/function/editor/document_history.h"
#include "runtime/function/editor/authorship_system.h"
#include "runtime/project/play_authorship_patch.h"
#include "runtime/function/editor/viewport_pick_system.h"
#include "runtime/project/play_session_controller.h"
// #include "runtime/resource/config_manager/config_manager.h"

namespace Blunder {
namespace {

bool envFlagEnabled(const char* name) {
  const char* value = std::getenv(name);
  if (value == nullptr || value[0] == '\0') {
    return false;
  }
  return value[0] == '1' || value[0] == 't' || value[0] == 'T' ||
         value[0] == 'y' || value[0] == 'Y';
}

std::filesystem::path findProjectGameAssembly(
    const std::filesystem::path& project_root) {
  namespace fs = std::filesystem;
  const fs::path out_dir = project_root / ".blunder" / "scripts_bin";
  std::error_code ec;
  if (!fs::is_directory(out_dir, ec)) {
    return {};
  }
  for (const fs::directory_entry& entry : fs::directory_iterator(out_dir, ec)) {
    if (ec || !entry.is_regular_file(ec)) {
      continue;
    }
    if (entry.path().extension() != ".dll") {
      continue;
    }
    const std::string name = entry.path().filename().string();
    if (name == "Blunder.Api.dll" || name == "Blunder.ScriptHost.dll") {
      continue;
    }
    return entry.path();
  }
  return {};
}

void tryStartDotNetHost(RuntimeGlobalContext& ctx, bool force_start) {
  // Product Play runs DotNetHost in engine_player (force_start). Edit Mode does
  // not auto-start a host for authorship — BLUNDER_DOTNET_SCRIPTS=1 is debug /
  // Approach A / editor_dotnet_host_test opt-in only (see docs/agents/testing.md).
  // Avoid setting that env while using editor Play (would start a second host).
  if (!force_start && !envFlagEnabled("BLUNDER_DOTNET_SCRIPTS")) {
    return;
  }
  if (!ctx.m_file_system) {
    return;
  }

  const std::filesystem::path exe_dir = ctx.m_file_system->getExecutableDir();
  const std::filesystem::path script_host_dll =
      exe_dir / "Blunder.ScriptHost.dll";
  const std::filesystem::path runtimeconfig =
      exe_dir / "Blunder.ScriptHost.runtimeconfig.json";

  ctx.m_dotnet_host = eastl::make_unique<DotNetHost>();
  eastl::string error;
  BlunderNativeAbi native_abi{};
  if (!fillProcessNativeAbi(&native_abi)) {
    LOG_WARN("[DotNetHost] failed to resolve blunder_engine_c NativeAbi");
    ctx.m_dotnet_host.reset();
    return;
  }
  if (!ctx.m_dotnet_host->start(script_host_dll, runtimeconfig, native_abi,
                                error)) {
    LOG_WARN("[DotNetHost] start failed (non-fatal): {}", error.c_str());
    ctx.m_dotnet_host.reset();
    return;
  }
  LOG_INFO("[DotNetHost] ScriptHost running");

  // Standalone Player shows New Game and does not pass through the editor
  // Play preflight. A stale `.blunder/scripts_bin` DLL (MoveAndSlide, no
  // WalkDrive) is what Play loads unless we rebuild dirty Scripts here.
  if (force_start &&
      areProjectScriptsDirty(ctx.m_file_system->getProjectRoot())) {
    const ScriptsBuildResult built =
        buildProjectScripts(ctx.m_file_system->getProjectRoot());
    if (!built.ok) {
      LOG_WARN("[DotNetHost] scripts build failed (non-fatal): {}",
               built.error.empty() ? "unknown" : built.error.c_str());
    }
  }

  // Single ObjectDB: ScriptHost uses the process-registered C-ABI table
  // (fill_from_process above). Load project Scripts when present under
  // .blunder/scripts_bin (non-fatal if missing).
  const std::filesystem::path game_dll =
      findProjectGameAssembly(ctx.m_file_system->getProjectRoot());
  if (game_dll.empty()) {
    LOG_INFO(
        "[DotNetHost] no game DLL under .blunder/scripts_bin (host only)");
    return;
  }
  if (!ctx.m_dotnet_host->loadGameAssembly(game_dll, error)) {
    LOG_WARN("[DotNetHost] loadGameAssembly failed (non-fatal): {}",
             error.c_str());
  } else {
    LOG_INFO("[DotNetHost] loaded game assembly {}",
             game_dll.generic_string().c_str());
    // Host may start after scenes are already loaded (or reload game DLL).
    if (ctx.m_scene_system) {
      for (const eastl::shared_ptr<SceneInstance>& instance :
           ctx.m_scene_system->getLoadedInstances()) {
        if (instance) {
          mountSceneBehaviours(*instance, *ctx.m_dotnet_host, nullptr);
        }
      }
    }
  }
}

void wireMeshPreviewThumbnails(RuntimeGlobalContext& ctx) {
  if (!ctx.m_render_system || !ctx.m_thumbnail_generator ||
      !ctx.m_asset_manager) {
    return;
  }
  rhi::IRenderBackend* backend = ctx.m_render_system->getRenderBackend();
  if (backend == nullptr) {
    return;
  }

  ctx.m_mesh_preview_backend = eastl::make_unique<MeshPreviewOffscreenBackend>();
  if (!ctx.m_mesh_preview_backend->initialize(backend,
                                            ctx.m_asset_manager.get())) {
    ctx.m_mesh_preview_backend.reset();
    return;
  }

  ctx.m_mesh_preview_service = eastl::make_unique<MeshPreviewRenderService>();
  MeshPreviewRenderServiceInit preview_init{};
  preview_init.asset_manager = ctx.m_asset_manager.get();
  preview_init.backend = ctx.m_mesh_preview_backend.get();
  ctx.m_mesh_preview_service->initialize(preview_init);
  ctx.m_thumbnail_generator->setMeshPreviewService(
      ctx.m_mesh_preview_service.get());

  ctx.m_scene_thumbnail_service = eastl::make_unique<SceneThumbnailRenderService>();
  ctx.m_scene_thumbnail_service->initialize(ctx.m_asset_manager.get(),
                                            ctx.m_file_system.get(),
                                            ctx.m_mesh_preview_backend.get());
  ctx.m_thumbnail_generator->setSceneThumbnailService(
      ctx.m_scene_thumbnail_service.get());
}

bool abortStartupCoverBoot() {
  if (startupCoverIsActive()) {
    if (startupCoverPump()) {
      return false;
    }
    g_runtime_global_context.requestQuit();
    return true;
  }
  if (engineOpenProgressIsVisible()) {
    if (engineOpenProgressPump()) {
      return false;
    }
    g_runtime_global_context.requestQuit();
    return true;
  }
  return false;
}

}  // namespace

RuntimeGlobalContext::RuntimeGlobalContext() = default;
RuntimeGlobalContext::~RuntimeGlobalContext() = default;

RuntimeGlobalContext g_runtime_global_context;

void RuntimeGlobalContext::startSystems(
    const std::filesystem::path& project_root, EngineHostMode host_mode,
    const eastl::string& play_scene, bool headless, int window_width,
    int window_height) {
  m_host_mode = host_mode;
  m_headless = headless;
  m_locked_render_width = (window_width > 0 && window_height > 0) ? window_width : 0;
  m_locked_render_height = (window_width > 0 && window_height > 0) ? window_height : 0;
  m_headless_sdl_owned = false;
  m_quit_requested = false;
  const bool player_host = host_mode == EngineHostMode::Player;
  const bool create_os_window = hostCreatesOsWindow(headless);
  const bool mount_editor_shell = hostMountsEditorShell(host_mode, headless);
  m_play_paused = false;

  m_memory_system.initialize();

  ClassDB::initialize();

  // m_config_manager = eastl::make_shared<ConfigManager>();
  // m_config_manager->initialize(config_file_path);

  m_logger_system = eastl::make_shared<LogSystem>();
  m_job_system = eastl::make_shared<JobSystem>();
  m_job_system->initialize();
  m_frame_timing = eastl::make_unique<FrameTimingService>();
  // Player: Console Messages flush to the editor over Play IPC.
  ConsoleRing::instance().setForwardEnabled(player_host);

  // FileSystem must be live before any system that touches disk (asset
  // loading, shader compilation, configs, ...).
  m_file_system = eastl::make_shared<FileSystem>();
  FileSystemInitInfo fs_init{};
  fs_init.project_root = project_root;
  m_file_system->initialize(fs_init);

  if (startupCoverShouldMount(host_mode, headless)) {
    m_window_system = eastl::make_shared<WindowSystem>();
    const eastl::string wordmark = formatApplicationBarWordmark(
        projectDisplayNameFromRoot(project_root));
    WindowCreateInfo window_create_info;
    window_create_info.title = wordmark.c_str();
    m_window_system->initialize(window_create_info);
    startupCoverBegin(m_window_system.get(), wordmark);
    startupCoverSetPhase(StartupCoverPhase::preparingEditor);
    if (abortStartupCoverBoot()) {
      return;
    }
  }

  // CoreCLR host: after logger + FileSystem only. Failure is non-fatal and
  // must not wait on Vulkan/Slint (see docs/agents/testing.md).
  // Player always starts the host so scene instantiate can mount Behaviours.
  // Editor starts only with BLUNDER_DOTNET_SCRIPTS (debug); product Play uses Player.
  tryStartDotNetHost(*this, player_host);
  if (abortStartupCoverBoot()) {
    return;
  }

  m_asset_registry = eastl::make_shared<AssetRegistry>();
  m_asset_registry->initialize(m_file_system.get());

  m_asset_manager = eastl::make_shared<AssetManager>();
  AssetManagerInitInfo asset_init_info;
  asset_init_info.file_system = m_file_system.get();
  m_asset_manager->initialize(asset_init_info);

  m_mesh_loader = eastl::make_unique<MeshLoader>();
  MeshLoader::InitInfo mesh_loader_init{};
  mesh_loader_init.job_system = m_job_system.get();
  mesh_loader_init.asset_manager = m_asset_manager.get();
  // Player: slightly higher GPU upload budget so near-camera / hero meshes
  // become interactive sooner after the window opens.
  if (player_host) {
    mesh_loader_init.gpu_budget = MeshLoader::kDefaultGpuMeshBudget * 2u;
  }
  m_mesh_loader->initialize(mesh_loader_init);

  m_asset_compiler = eastl::make_shared<AssetCompilerService>();
  m_asset_compiler->initialize(m_file_system.get(), m_asset_manager.get(),
                                 m_asset_registry.get());
  // Wire Pull Fast Path �?cookAsset before warm-up so load-time cook requests
  // work once systems start serving descriptors.
  m_asset_manager->setAssetCompiler(m_asset_compiler);
  startupCoverSetPhase(StartupCoverPhase::cookingAssets);
  if (abortStartupCoverBoot()) {
    return;
  }
  // Cook stays off the thread that owns the window. The cover pumps
  // messages here so maximize and close are not stuck inside the cook.
  std::atomic<bool> cook_abort{false};
  std::atomic<bool> cook_done{false};
  m_asset_compiler->setCookHeartbeat([&cook_abort]() {
    return !cook_abort.load(std::memory_order_acquire);
  });
  std::thread cook_thread([this, player_host, &cook_done]() {
    if (player_host) {
      m_asset_compiler->cookIfStaleForPlayer();
    } else {
      m_asset_compiler->cookIfStale();
    }
    cook_done.store(true, std::memory_order_release);
  });
  while (!cook_done.load(std::memory_order_acquire)) {
    if (!startupCoverPump()) {
      cook_abort.store(true, std::memory_order_release);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
  }
  cook_thread.join();
  m_asset_compiler->setCookHeartbeat({});
  if (m_window_system && m_window_system->shouldClose()) {
    requestQuit();
    return;
  }

  startupCoverSetPhase(StartupCoverPhase::preparingEditor);
  if (abortStartupCoverBoot()) {
    return;
  }

  m_asset_import = eastl::make_shared<AssetImportService>();

  m_scene_system = eastl::make_shared<SceneSystem>();
  SceneSystemInitInfo scene_init_info{};
  scene_init_info.asset_manager = m_asset_manager.get();
  scene_init_info.mesh_loader = m_mesh_loader.get();
  m_scene_system->initialize(scene_init_info);

  // Player: resolve the Play entry scene before Vulkan/UI so load is confirmed
  // even if later render init is incomplete on this skeleton. Mount Behaviours
  // after load when DotNetHost + game assembly are already running (host starts
  // before SceneSystem, so tryStartDotNetHost cannot mount this instance).
  if (player_host && !play_scene.empty()) {
    const eastl::shared_ptr<SceneInstance> instance =
        m_scene_system->loadScene(play_scene);
    if (instance) {
      m_scene_system->setActiveInstance(instance.get());
      LOG_INFO(
          "[RuntimeGlobalContext] Player entry scene '{}' loaded "
          "(entities={})",
          instance->getSourcePath().c_str(), instance->getEntityCount());
      if (m_dotnet_host && m_dotnet_host->isRunning()) {
        mountSceneBehaviours(*instance, *m_dotnet_host, nullptr);
      }
    } else {
      LOG_ERROR("[RuntimeGlobalContext] Player failed to load entry scene '{}'",
                play_scene.c_str());
    }
  }

  m_editor_selection = eastl::make_shared<EditorSelectionSystem>();
  m_hierarchy = eastl::make_shared<HierarchySystem>();
  m_editor_scene_edit = eastl::make_shared<EditorSceneEditSystem>();
  m_editor_scene_edit->initialize(m_file_system.get(), m_asset_manager.get(),
                                    m_scene_system.get());
  m_document_history = eastl::make_shared<DocumentHistory>();
  m_document_history->setSelectionRestorer(
      [](const SelectionSnapshot& snapshot) {
        if (!g_runtime_global_context.m_editor_selection) {
          return;
        }
        if (isValid(snapshot.primary)) {
          g_runtime_global_context.m_editor_selection->setSelection(
              snapshot.primary);
        } else {
          g_runtime_global_context.m_editor_selection->clearSelection();
        }
      });
  m_document_history->setAfterMutationObserver(
      [](const IEditorCommand& command) {
        maybeSendPlayAuthorshipPatch(command);
      });
  m_global_history = eastl::make_shared<DocumentHistory>();
  if (authorshipSystemEnabled(host_mode)) {
    m_authorship = eastl::make_shared<AuthorshipSystem>();
    m_authorship->initialize(m_scene_system.get(), m_document_history.get(),
                             m_file_system.get(), m_editor_selection.get(),
                             m_editor_scene_edit.get());
  }
  m_viewport_pick = eastl::make_shared<ViewportPickSystem>();

  m_thumbnail_generator = eastl::make_shared<ThumbnailGenerator>();
  ThumbnailGeneratorInit thumbnail_init{};
  thumbnail_init.file_system = m_file_system.get();
  thumbnail_init.asset_manager = m_asset_manager.get();
  m_thumbnail_generator->initialize(thumbnail_init);

  m_content_browser = eastl::make_shared<ContentBrowserSystem>();
  ContentBrowserInit browser_init{};
  browser_init.file_system = m_file_system.get();
  browser_init.asset_manager = m_asset_manager.get();
  browser_init.thumbnail_generator = m_thumbnail_generator.get();
  browser_init.asset_compiler = m_asset_compiler.get();
  browser_init.asset_registry = m_asset_registry.get();
  m_content_browser->initialize(browser_init);
  AssetImportServiceInit import_init{};
  import_init.file_system = m_file_system.get();
  import_init.asset_registry = m_asset_registry.get();
  import_init.content_browser = m_content_browser.get();
  import_init.asset_compiler = m_asset_compiler.get();
  m_asset_import->initialize(import_init);
  m_asset_compiler->setAssetImportService(m_asset_import.get());
  // Registry scan on project open (Intermediate Upgrade is a no-op per ADR 0019).
  m_asset_import->upgradeLegacyMeshIntermediates();
  m_content_browser->setReimportTarget(m_asset_import.get());
  if (!player_host) {
    m_content_browser->startFileWatch();
  }
  if (abortStartupCoverBoot()) {
    return;
  }

  m_physics_manager = eastl::make_shared<PhysicsManager>();
  AudioSystem::instance().initialize(false);

  // m_world_manager = eastl::make_shared<WorldManager>();
  // m_world_manager->initialize();

  if (create_os_window && !m_window_system) {
    m_window_system = eastl::make_shared<WindowSystem>();
    WindowCreateInfo window_create_info;
    if (player_host) {
      window_create_info.title = "Blunder Player";
    }
    if (m_locked_render_width > 0 && m_locked_render_height > 0) {
      window_create_info.width = m_locked_render_width;
      window_create_info.height = m_locked_render_height;
    }
    if (m_has_startup_window_pos) {
      window_create_info.has_position = true;
      window_create_info.pos_x = m_startup_window_pos_x;
      window_create_info.pos_y = m_startup_window_pos_y;
    }
    m_window_system->initialize(window_create_info);
    if (m_locked_render_width > 0 && m_locked_render_height > 0) {
      m_window_system->setLockedClientSize(m_locked_render_width,
                                           m_locked_render_height);
    }
  } else if (!create_os_window && !SDL_WasInit(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
      LOG_FATAL("[RuntimeGlobalContext] Headless SDL_Init failed: {}",
                SDL_GetError());
    }
    m_headless_sdl_owned = true;
  }

  m_render_system = eastl::make_shared<RenderSystem>();
  RenderSystemInitInfo render_init_info;
  render_init_info.asset_manager = m_asset_manager.get();
  render_init_info.window_system = m_window_system.get();
  // Validation is off by default so the editor can use the shared Vulkan device
  // and zero-copy viewport (Skia cannot adopt an external device with the
  // validation layer loaded). Set BLUNDER_VK_VALIDATION=1 to enable it.
  render_init_info.enable_validation = false;
  if (const char* validation_env = std::getenv("BLUNDER_VK_VALIDATION")) {
    if (validation_env[0] == '1' || validation_env[0] == 't' ||
        validation_env[0] == 'T') {
      render_init_info.enable_validation = true;
    } else if (validation_env[0] == '0' || validation_env[0] == 'f' ||
               validation_env[0] == 'F') {
      render_init_info.enable_validation = false;
    }
  }

  if (!mount_editor_shell) {
    if (player_host) {
      if (m_window_system) {
        LOG_INFO(
            "[RuntimeGlobalContext] Player host mode — HUD-only Slint root");
        m_slint_system = eastl::make_shared<SlintSystem>();
        m_viewport_sink =
            eastl::make_unique<SlintViewportSink>(m_slint_system.get());
        m_viewport_bridge = eastl::make_unique<UIViewportBridge>();
        render_init_info.viewport_layout_source = m_slint_system.get();
        render_init_info.viewport_bridge = m_viewport_bridge.get();
        render_init_info.viewport_sink = m_viewport_sink.get();
        m_render_system->initializeBackend(render_init_info);
        SlintSystemInitInfo slint_init_info;
        slint_init_info.window_system = m_window_system.get();
        slint_init_info.player_hud_mode = true;
        const SharedVulkanHandles shared_vk =
            m_render_system->getSharedVulkanHandles();
        if (shared_vk.valid) {
          slint_init_info.shared_vk_instance = shared_vk.instance;
          slint_init_info.shared_vk_physical_device = shared_vk.physical_device;
          slint_init_info.shared_vk_device = shared_vk.device;
          slint_init_info.shared_vk_queue_family = shared_vk.graphics_queue_family;
        }
        m_slint_system->initialize(slint_init_info);
        m_render_system->initialize(render_init_info);
      } else {
        LOG_INFO(
            "[RuntimeGlobalContext] Headless Player — skipping window and HUD");
        m_render_system->initializeBackend(render_init_info);
        m_render_system->initialize(render_init_info);
      }
    } else {
      LOG_INFO(
          "[RuntimeGlobalContext] Headless Editor — skipping window, Slint, "
          "UiHost, viewport sink/bridge");
      m_render_system->initializeBackend(render_init_info);
      m_render_system->initialize(render_init_info);
    }
    wireMeshPreviewThumbnails(*this);
    if (hostMountsPlaySession(host_mode)) {
      m_play_session = eastl::make_unique<PlaySessionController>();
      m_animation_preview = eastl::make_unique<AnimationPreviewController>();
      m_animation_sync_cine_preview =
          eastl::make_unique<AnimationSyncCinePreviewController>();
      m_placement_preview = eastl::make_unique<PlacementPreviewController>();
    }
  } else {
    startupCoverSetPhase(StartupCoverPhase::startingEditor);
    if (abortStartupCoverBoot()) {
      return;
    }
    m_ui_host = eastl::make_shared<UiHost>();

    // Vulkan-unified UI: the engine creates its Vulkan device first and shares it
    // with Slint's Skia renderer (instead of Slint creating a separate device).
    // Construct the Slint system now so the render system can reference it, but
    // initialize it only after the shared device exists.
    m_slint_system = eastl::make_shared<SlintSystem>();

    m_viewport_sink =
        eastl::make_unique<SlintViewportSink>(m_slint_system.get());
    m_viewport_bridge = eastl::make_unique<UIViewportBridge>();

    render_init_info.viewport_layout_source = m_slint_system.get();
    render_init_info.preview_settings_source = m_ui_host.get();
    render_init_info.viewport_bridge = m_viewport_bridge.get();
    render_init_info.viewport_sink = m_viewport_sink.get();

    // 1) Create the engine Vulkan device/allocator/sync up front.
    m_render_system->initializeBackend(render_init_info);
    if (abortStartupCoverBoot()) {
      return;
    }

    // 2) Initialize Slint with the engine's Vulkan handles so its Skia renderer
    //    composites on the shared device (enables a zero-copy 3D viewport).
    SlintSystemInitInfo slint_init_info;
    slint_init_info.window_system = m_window_system.get();
    slint_init_info.ui_host = m_ui_host;
    const SharedVulkanHandles shared_vk = m_render_system->getSharedVulkanHandles();
    if (shared_vk.valid) {
      slint_init_info.shared_vk_instance = shared_vk.instance;
      slint_init_info.shared_vk_physical_device = shared_vk.physical_device;
      slint_init_info.shared_vk_device = shared_vk.device;
      slint_init_info.shared_vk_queue_family = shared_vk.graphics_queue_family;
    }
    m_slint_system->initialize(slint_init_info);
    m_ui_host->setPresentation(m_slint_system.get());
    m_slint_system->presentStartupShell();
    if (abortStartupCoverBoot()) {
      return;
    }

    // 3) Finish render system init (offscreen target, pipelines, overlays, ...).
    m_render_system->initialize(render_init_info);
    if (abortStartupCoverBoot()) {
      return;
    }
    wireMeshPreviewThumbnails(*this);

    EditorServiceHandles ui_handles{};
    ui_handles.selection = m_editor_selection;
    ui_handles.hierarchy = m_hierarchy;
    ui_handles.scene = m_scene_system;
    ui_handles.content_browser = m_content_browser;
    ui_handles.editor_scene_edit = m_editor_scene_edit;
    ui_handles.render_system = m_render_system;
    ui_handles.asset_compiler = m_asset_compiler;
    ui_handles.asset_import = m_asset_import;
    m_ui_host->bindEditorServices(ui_handles);
    if (abortStartupCoverBoot()) {
      return;
    }

    m_play_session = eastl::make_unique<PlaySessionController>();
    m_animation_preview = eastl::make_unique<AnimationPreviewController>();
    m_animation_sync_cine_preview =
        eastl::make_unique<AnimationSyncCinePreviewController>();
    m_placement_preview = eastl::make_unique<PlacementPreviewController>();
  }

  m_input_system = eastl::make_shared<InputSystem>();
  m_input_system->initialize();

  m_layer_stack = eastl::make_shared<LayerStack>();
  if (Layer* viewport_input = new ViewportInputLayer(m_render_system)) {
    m_layer_stack->pushOverlay(viewport_input);
    viewport_input->onAttach();
  }

  // m_particle_manager = eastl::make_shared<ParticleManager>();
  // m_particle_manager->initialize();
}

void RuntimeGlobalContext::shutdownSystems() {
  engineOpenProgressDismiss();
  startupCoverDismiss();
  // Tear down Play session before UI/render so the child Player exits first.
  if (m_play_session) {
    m_play_session->stop();
    m_play_session.reset();
  }
  m_animation_preview.reset();
  m_animation_sync_cine_preview.reset();
  m_placement_preview.reset();

  // Tear down CoreCLR before other systems that scripts may have touched.
  if (m_dotnet_host) {
    m_dotnet_host->shutdown();
    m_dotnet_host.reset();
  }

  m_layer_stack.reset();

  if (m_viewport_bridge) {
    m_viewport_bridge->shutdown();
    m_viewport_bridge.reset();
  }

  m_viewport_sink.reset();

  if (m_ui_host) {
    m_ui_host->shutdown();
  }

  if (m_slint_system) {
    m_slint_system->shutdown();
    m_slint_system.reset();
  }

  if (m_ui_host) {
    m_ui_host.reset();
  }

  // GPU consumers that allocate through the render VMA must shut down before
  // the render system / VulkanAllocator (otherwise VMA asserts on leftover blocks).
  if (m_content_browser) {
    m_content_browser->shutdown();
    m_content_browser.reset();
  }

  if (m_thumbnail_generator) {
    m_thumbnail_generator->setSceneThumbnailService(nullptr);
    m_thumbnail_generator->setMeshPreviewService(nullptr);
    m_thumbnail_generator->shutdown();
    m_thumbnail_generator.reset();
  }

  if (m_scene_thumbnail_service) {
    m_scene_thumbnail_service->shutdown();
    m_scene_thumbnail_service.reset();
  }

  if (m_mesh_preview_service) {
    m_mesh_preview_service->shutdown();
    m_mesh_preview_service.reset();
  }
  if (m_mesh_preview_backend) {
    m_mesh_preview_backend->shutdown();
    m_mesh_preview_backend.reset();
  }

  if (m_render_system) {
    if (m_frame_timing) {
      m_frame_timing->detachGpu();
    }
    m_render_system->shutdown();
    m_render_system.reset();
  }
  m_frame_timing.reset();

  if (m_input_system) {
    m_input_system->shutdown();
    m_input_system.reset();
  }

  // Tear down SDL audio streams before WindowSystem::shutdown() calls SDL_Quit().
  AudioSystem::instance().shutdown();
  m_window_system.reset();

  if (m_headless_sdl_owned) {
    SDL_Quit();
    m_headless_sdl_owned = false;
  }
  m_headless = false;
  m_locked_render_width = 0;
  m_locked_render_height = 0;
  m_quit_requested = false;

  // m_world_manager->clear();
  // m_world_manager.reset();

  if (m_physics_manager) {
    m_physics_manager->clear();
    m_physics_manager.reset();
  }

  if (m_asset_import) {
    m_asset_import->shutdown();
    m_asset_import.reset();
  }

  if (m_asset_manager) {
    m_asset_manager->setAssetCompiler({});
  }

  if (m_asset_compiler) {
    m_asset_compiler->shutdown();
    m_asset_compiler.reset();
  }

  m_viewport_pick.reset();
  m_authorship.reset();
  m_global_history.reset();
  m_document_history.reset();
  m_editor_scene_edit.reset();
  m_hierarchy.reset();
  m_editor_selection.reset();

  if (m_scene_system) {
    m_scene_system->shutdown();
    m_scene_system.reset();
  }

  if (m_mesh_loader) {
    m_mesh_loader->shutdown();
    m_mesh_loader.reset();
  }

  if (m_asset_manager) {
    m_asset_manager->shutdown();
    m_asset_manager.reset();
  }

  if (m_asset_registry) {
    m_asset_registry->shutdown();
    m_asset_registry.reset();
  }

  if (m_file_system) {
    m_file_system->shutdown();
    m_file_system.reset();
  }

  if (m_job_system) {
    m_job_system->shutdown();
    m_job_system.reset();
  }

  m_logger_system.reset();

  ClassDB::shutdown();

  m_memory_system.shutdown();

  // m_config_manager.reset();

  // m_particle_manager.reset();
}

void RuntimeGlobalContext::closeAttachmentPreviewCards() {
  if (m_slint_system) {
    m_slint_system->closeAttachmentPreviewCards();
  }
}
}  // namespace Blunder
