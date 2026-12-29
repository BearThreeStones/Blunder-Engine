#include "runtime/function/render/render_system.h"
#include "runtime/function/render/render_system_internal.h"

#include <limits>

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/blinn_phong_editor_settings.h"
#include "runtime/function/render/clustered/froxel_grid.h"
#include "runtime/function/render/deferred/deferred_render_path.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"
#include "runtime/function/render/frame_graph/main_render_graph_builder.h"
#include "runtime/function/render/frame_graph/render_graph_compiler.h"
#include "runtime/function/render/frame_graph/render_graph_hot_reload.h"
#include "runtime/function/render/vulkan_backend/vulkan_custom_pass_runtime.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/gpu_driven/gpu_driven_renderer.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/headless_camera_math.h"
#include "runtime/function/render/i_editor_viewport_camera.h"
#include "runtime/function/render/mesh_loader.h"
#include "runtime/function/render/viewport_unproject.h"
#include "runtime/function/render/forward/forward_render_path.h"
#include "runtime/function/render/forward/forward_shading.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/render/overlay/editor_overlay_policy.h"
#include "runtime/function/render/overlay/camera_preview_resolve.h"
#include "runtime/function/render/overlay/camera_preview_rt_size.h"
#include "runtime/function/render/player_authorship_input.h"
#include "runtime/function/render/overlay/overlay_system.h"
#include "runtime/function/render/post/ssao_pass.h"
#include "runtime/function/render/post/dof_pass.h"
#include "runtime/function/render/post/volumetric_fog_pass.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_pass.h"
#include "runtime/function/render/volumetric_fog_math.h"
#include "runtime/function/render/scene_thumbnail/scene_still.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/shadow/shadow_map_target.h"
#include "runtime/function/render/slang/shader_resource_layout.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_keycode.h>
#include <slang.h>

#include <algorithm>
#include <optional>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include "EASTL/memory.h"
#include "runtime/core/base/macro.h"
#include "runtime/core/debug/input_present_trace.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/core/event/event.h"
#include "runtime/core/event/key_event.h"
#include "runtime/core/event/mouse_event.h"
#include "runtime/function/render/debug/renderdoc_capture.h"
#include "runtime/function/slint/slint_system.h"
#include "runtime/function/slint/window_pointer_map.h"
#include "runtime/function/ui/ui_host.h"
#include "runtime/function/ui/viewport/i_viewport_sink.h"
#include "runtime/function/ui/viewport/ui_viewport_bridge.h"
#include "runtime/function/ui/viewport/viewport_cpu_frame.h"
#include "runtime/function/ui/viewport/viewport_vulkan_image.h"
#include "runtime/function/editor/align_camera_actions.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/editor/viewport_pick_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/debug/gpu_timestamp_queries.h"
#include "runtime/function/debug/tracy_vk_instrument.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/scene/light_eval.h"
#include <vulkan/vulkan.h>

#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/rhi/i_render_backend.h"
#include "runtime/function/render/rhi/render_backend_factory.h"
#include "runtime/function/render/rhi/rhi_desc.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/function/render/texture_loader.h"
#include "runtime/function/render/vulkan_backend/vulkan_command_list.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_executor.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"
#include "runtime/function/render/vulkan_backend/vulkan_graphics_pipeline.h"
#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_buffer.h"
#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_texture.h"
#include "runtime/function/render/vulkan_backend/vulkan_offscreen_target.h"
#include "runtime/function/render/vulkan_backend/vulkan_render_backend.h"
#include "runtime/function/render/vulkan_backend/vulkan_transient_pool.h"
#include <vk_mem_alloc.h>
#include "runtime/function/slint/slint_system.h"
#include "runtime/platform/window/window_system.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/function/scene/mesh_renderer_component.h"

namespace Blunder {

using render_system_detail::defaultOffscreenExtent;
using render_system_detail::parallelRecordingDisabled;
using render_system_detail::vkAlloc;
using render_system_detail::vkBackend;
using render_system_detail::vkCtx;
using render_system_detail::vkOffscreenRt;
using render_system_detail::vkSync;

namespace {

const uint64_t k_fence_wait_timeout_ns = 1000000000ULL;

constexpr uint32_t k_smoke_texture_size = 64;
bool viewportZeroCopyDisabled() {
  const char* env = std::getenv("BLUNDER_VIEWPORT_ZERO_COPY");
  return env != nullptr && (env[0] == '0' || env[0] == 'f' || env[0] == 'F');
}

bool isViewportPickInputPoint(const RenderView& view, float window_x,
                              float window_y) {
  if (!isWindowPositionInViewport(Vec2(window_x, window_y), view.viewport)) {
    return false;
  }
  if (SlintSystem* slint = g_runtime_global_context.m_slint_system.get()) {
    if (slint->probeCameraPreviewPanelAtWindow(window_x, window_y)) {
      return false;
    }
  }
  return true;
}

/// Editor Viewport uses Deferred (GBuffer + clustered froxels). Set
/// `BLUNDER_EDITOR_DEFERRED=0` to force Forward. Player always constructs
/// Deferred. Camera Preview / Mesh Preview / Thumbnail own deferred paths.
bool editorDeferredEnabled() {
  const char* env = std::getenv("BLUNDER_EDITOR_DEFERRED");
  if (env == nullptr || env[0] == '\0') {
    return true;
  }
  return env[0] == '1' || env[0] == 't' || env[0] == 'T';
}

bool isAlignViewToCameraShortcut(const KeyPressedEvent& key_event) {
  const int key_code = key_event.getKeyCode();
  if (key_code == SDLK_KP_0) {
    return !key_event.isCtrlDown() && !key_event.isAltDown();
  }
  if (key_code == SDLK_0) {
    return key_event.isAltDown() && key_event.isShiftDown() &&
           !key_event.isCtrlDown();
  }
  return false;
}

bool isAlignCameraToViewShortcut(const KeyPressedEvent& key_event) {
  const int key_code = key_event.getKeyCode();
  if (key_code == SDLK_KP_0) {
    return key_event.isCtrlDown() && key_event.isAltDown();
  }
  if (key_code == SDLK_0) {
    return key_event.isCtrlDown() && key_event.isAltDown() &&
           key_event.isShiftDown();
  }
  return false;
}

eastl::vector<uint8_t> buildSmokeCheckerboardPixels(uint32_t width,
                                                    uint32_t height) {
  eastl::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4u);

  for (uint32_t y = 0; y < height; ++y) {
    for (uint32_t x = 0; x < width; ++x) {
      const bool dark_tile = (((x / 8u) + (y / 8u)) & 1u) == 0u;
      const size_t index =
          (static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4u;
      pixels[index + 0] = dark_tile ? 36u : 220u;
      pixels[index + 1] = dark_tile ? 92u : 184u;
      pixels[index + 2] = dark_tile ? 208u : 52u;
      pixels[index + 3] = 255u;
    }
  }

  return pixels;
}

const eastl::string& gpuMeshCacheKey(const MeshAsset& mesh_asset) {
  const eastl::string& cached = mesh_asset.getGpuCacheKey();
  if (!cached.empty()) {
    return cached;
  }
  static const eastl::string k_anonymous_mesh_key(
      "generated://render/anonymous_mesh");
  return k_anonymous_mesh_key;
}

}  // namespace

RenderSystem::RenderSystem() = default;

RenderSystem::~RenderSystem() { shutdown(); }

void RenderSystem::initializeTextureLoader() {
  m_texture_loader = eastl::make_unique<TextureLoader>();
  TextureLoader::InitInfo info;
  info.job_system = g_runtime_global_context.m_job_system.get();
  if (isVulkanBackend()) {
    VulkanContext* context = vkCtx(this);
    VulkanAllocator* allocator = vkAlloc(this);
    if (context != nullptr && allocator != nullptr &&
        context->getDevice() != VK_NULL_HANDLE) {
      info.context = context;
      info.allocator = allocator;
    }
  }
  m_texture_loader->initialize(info);
  if (g_runtime_global_context.m_mesh_loader) {
    g_runtime_global_context.m_mesh_loader->enableGpu(
        info.allocator != nullptr);
  }
}

bool RenderSystem::isVulkanBackend() const {
  return m_backend && m_backend->type() == rhi::RenderBackendType::Vulkan;
}

void RenderSystem::initializeBackend(const RenderSystemInitInfo& info) {
  if (m_backend) {
    return;  // Backend already created (e.g. early, to share device with Slint).
  }

  m_asset_manager = info.asset_manager;
  m_window_system = info.window_system;
  m_viewport_layout_source = info.viewport_layout_source;
  m_preview_settings_source = info.preview_settings_source;
  m_viewport_bridge = info.viewport_bridge;
  m_viewport_sink = info.viewport_sink;

  rhi::RenderBackendInitInfo backend_init{};
  backend_init.device_desc.window_system = info.window_system;
  backend_init.device_desc.enable_validation = info.enable_validation;
  m_backend = rhi::RenderBackendFactory::createFromSettings(backend_init);
}

void RenderSystem::initialize(const RenderSystemInitInfo& info) {
  initializeBackend(info);
  if (!m_backend) {
    LOG_ERROR("[RenderSystem] backend create failed");
    return;
  }

  if (m_backend->type() == rhi::RenderBackendType::D3D12) {
    initializeD3D12SkeletonPath(info);
    return;
  }
  initializeVulkanPath(info);
}

SharedVulkanHandles RenderSystem::getSharedVulkanHandles() const {
  SharedVulkanHandles handles{};
  if (!isVulkanBackend()) {
    return handles;
  }
  VulkanContext* ctx = vkCtx(const_cast<RenderSystem*>(this));
  if (!ctx) {
    return handles;
  }
  handles.instance = reinterpret_cast<uint64_t>(ctx->getInstance());
  handles.physical_device = reinterpret_cast<uint64_t>(ctx->getPhysicalDevice());
  handles.device = reinterpret_cast<uint64_t>(ctx->getDevice());
  handles.graphics_queue_family = ctx->getGraphicsQueueFamily();
  handles.valid = handles.instance != 0 && handles.physical_device != 0 &&
                  handles.device != 0;
  return handles;
}

bool RenderSystem::vrsAttachmentEnabled() const {
  return m_deferred_path != nullptr && m_deferred_path->vrsAttachmentEnabled();
}

bool RenderSystem::fragmentShadingRateExtensionEnabled() const {
  if (!isVulkanBackend()) {
    return false;
  }
  VulkanContext* ctx = vkCtx(const_cast<RenderSystem*>(this));
  return ctx != nullptr && ctx->fragmentShadingRateEnabled();
}

void RenderSystem::vrsTexelSize(uint32_t* width, uint32_t* height) const {
  uint32_t w = 1;
  uint32_t h = 1;
  if (isVulkanBackend()) {
    VulkanContext* ctx = vkCtx(const_cast<RenderSystem*>(this));
    if (ctx != nullptr) {
      const VkExtent2D texel = ctx->fragmentShadingRateTexelSize();
      w = texel.width == 0 ? 1 : texel.width;
      h = texel.height == 0 ? 1 : texel.height;
    }
  }
  if (width != nullptr) {
    *width = w;
  }
  if (height != nullptr) {
    *height = h;
  }
}

eastl::string RenderSystem::physicalDeviceName() const {
  if (!isVulkanBackend()) {
    return {};
  }
  VulkanContext* ctx = vkCtx(const_cast<RenderSystem*>(this));
  if (ctx == nullptr || ctx->physicalDeviceName() == nullptr) {
    return {};
  }
  return eastl::string(ctx->physicalDeviceName());
}

void RenderSystem::initializeVulkanPath(const RenderSystemInitInfo& info) {
  initializeTextureLoader();

  rhi::OffscreenTargetDesc offscreen_desc{};
  defaultOffscreenExtent(info, offscreen_desc.width, offscreen_desc.height);
  m_offscreen = vkBackend(this)->device().createOffscreenTarget(offscreen_desc);

  rhi::GraphicsPipelineDesc mesh_pipeline_desc{};
  mesh_pipeline_desc.shader_path = "engine/shaders/pbr.slang";
  mesh_pipeline_desc.enable_vertex_input = true;
  mesh_pipeline_desc.cull_mode = rhi::CullMode::None;
  mesh_pipeline_desc.enable_depth_test = true;
  mesh_pipeline_desc.enable_depth_write = true;
  fillPbrMeshExpectedBindings(mesh_pipeline_desc.expected_descriptor_bindings,
                              mesh_pipeline_desc.expected_descriptor_sets,
                              &mesh_pipeline_desc.expected_descriptor_binding_count,
                              false,
                              mesh_pipeline_desc.expected_descriptor_kinds);
  m_mesh_pipeline = eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_mesh_pipeline->bind(vkCtx(this), vkBackend(this)->nativeSlangCompiler());
  m_mesh_pipeline->initialize(*m_offscreen, mesh_pipeline_desc);

  rhi::GraphicsPipelineDesc transparent_pipeline_desc = mesh_pipeline_desc;
  transparent_pipeline_desc.enable_blend = true;
  transparent_pipeline_desc.enable_depth_write = false;
  transparent_pipeline_desc.cull_mode = rhi::CullMode::None;
  transparent_pipeline_desc.shared_descriptor_set_layout = reinterpret_cast<uint64_t>(
      m_mesh_pipeline->nativePipeline()->getDescriptorSetLayout());
  m_transparent_pipeline =
      eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_transparent_pipeline->bind(vkCtx(this), vkBackend(this)->nativeSlangCompiler());
  m_transparent_pipeline->initialize(*m_offscreen, transparent_pipeline_desc);

  rhi::GraphicsPipelineDesc skinned_mesh_pipeline_desc = mesh_pipeline_desc;
  skinned_mesh_pipeline_desc.shader_path = "engine/shaders/pbr_skinned.slang";
  skinned_mesh_pipeline_desc.enable_skinned_vertex_input = true;
  fillPbrMeshExpectedBindings(
      skinned_mesh_pipeline_desc.expected_descriptor_bindings,
      skinned_mesh_pipeline_desc.expected_descriptor_sets,
      &skinned_mesh_pipeline_desc.expected_descriptor_binding_count, true,
      skinned_mesh_pipeline_desc.expected_descriptor_kinds);
  m_skinned_mesh_pipeline =
      eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_skinned_mesh_pipeline->bind(vkCtx(this), vkBackend(this)->nativeSlangCompiler());
  m_skinned_mesh_pipeline->initialize(*m_offscreen, skinned_mesh_pipeline_desc);

  rhi::GraphicsPipelineDesc skinned_transparent_pipeline_desc =
      skinned_mesh_pipeline_desc;
  skinned_transparent_pipeline_desc.enable_blend = true;
  skinned_transparent_pipeline_desc.enable_depth_write = false;
  skinned_transparent_pipeline_desc.shared_descriptor_set_layout =
      reinterpret_cast<uint64_t>(
          m_skinned_mesh_pipeline->nativePipeline()->getDescriptorSetLayout());
  m_skinned_transparent_pipeline =
      eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_skinned_transparent_pipeline->bind(vkCtx(this),
                                       vkBackend(this)->nativeSlangCompiler());
  m_skinned_transparent_pipeline->initialize(*m_offscreen,
                                             skinned_transparent_pipeline_desc);

  m_shadow_map = eastl::make_unique<ShadowMapTarget>();
  m_shadow_map->initialize(vkCtx(this), vkAlloc(this));

  m_mesh_shadows = eastl::make_unique<MeshShadowSystem>();
  m_mesh_shadows->initialize(vkCtx(this), vkAlloc(this),
                            vkBackend(this)->nativeSlangCompiler(), true);

  rhi::GraphicsPipelineDesc shadow_pipeline_desc{};
  shadow_pipeline_desc.shader_path = "engine/shaders/shadow_depth.slang";
  shadow_pipeline_desc.enable_vertex_input = true;
  shadow_pipeline_desc.cull_mode = rhi::CullMode::Back;
  shadow_pipeline_desc.enable_depth_test = true;
  shadow_pipeline_desc.enable_depth_write = true;
  shadow_pipeline_desc.depth_compare_op = rhi::CompareOp::Less;
  shadow_pipeline_desc.depth_only_subpass = true;
  fillSequentialExpectedBindings(
      shadow_pipeline_desc.expected_descriptor_bindings,
      &shadow_pipeline_desc.expected_descriptor_binding_count,
      k_shadow_descriptor_binding_count);
  m_shadow_pipeline = eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_shadow_pipeline->bind(vkCtx(this), vkBackend(this)->nativeSlangCompiler());
  m_shadow_pipeline->initializeWithRenderPass(m_shadow_map->getRenderPass(),
                                              shadow_pipeline_desc);

  rhi::GraphicsPipelineDesc skinned_shadow_pipeline_desc{};
  skinned_shadow_pipeline_desc.shader_path =
      "engine/shaders/shadow_depth_skinned.slang";
  skinned_shadow_pipeline_desc.enable_vertex_input = true;
  skinned_shadow_pipeline_desc.enable_skinned_vertex_input = true;
  skinned_shadow_pipeline_desc.cull_mode = rhi::CullMode::Back;
  skinned_shadow_pipeline_desc.enable_depth_test = true;
  skinned_shadow_pipeline_desc.enable_depth_write = true;
  skinned_shadow_pipeline_desc.depth_compare_op = rhi::CompareOp::Less;
  skinned_shadow_pipeline_desc.depth_only_subpass = true;
  fillSkinnedShadowExpectedBindings(
      skinned_shadow_pipeline_desc.expected_descriptor_bindings,
      skinned_shadow_pipeline_desc.expected_descriptor_sets,
      &skinned_shadow_pipeline_desc.expected_descriptor_binding_count,
      skinned_shadow_pipeline_desc.expected_descriptor_kinds);
  m_skinned_shadow_pipeline =
      eastl::make_unique<vulkan_backend::VulkanGraphicsPipeline>();
  m_skinned_shadow_pipeline->bind(vkCtx(this), vkBackend(this)->nativeSlangCompiler());
  m_skinned_shadow_pipeline->initializeWithRenderPass(
      m_shadow_map->getRenderPass(), skinned_shadow_pipeline_desc);

  m_overlay_system = eastl::make_unique<OverlaySystem>();
  m_overlay_system->initialize(vkCtx(this), vkAlloc(this),
                               m_offscreen.get(),
                               vkBackend(this)->nativeSlangCompiler());

  Asset::Meta smoke_meta;
  smoke_meta.virtual_path = "generated://render/smoke_checkerboard";
  Texture2DAsset smoke_asset(smoke_meta, k_smoke_texture_size,
                             k_smoke_texture_size, 4u,
                             buildSmokeCheckerboardPixels(k_smoke_texture_size,
                                                          k_smoke_texture_size));
  m_fallback_texture =
      vkCtx(this)->ensureUploadedTexture(vkAlloc(this), smoke_asset);

  if (m_preview_settings_source != nullptr) {
    m_preview_settings_source->setBlinnPhongMaterialSource(m_inspector_material.get());
    m_preview_settings_source->syncBlinnPhongFromMaterialSource();
  }

  m_forward_path = eastl::make_unique<ForwardRenderPath>();
  ForwardRenderPathInit forward_init{};
  forward_init.vk_context = vkCtx(this);
  forward_init.vk_allocator = vkAlloc(this);
  forward_init.offscreen = m_offscreen.get();
  forward_init.overlay_system = m_overlay_system.get();
  forward_init.opaque_pipeline = m_mesh_pipeline.get();
  forward_init.transparent_pipeline = m_transparent_pipeline.get();
  forward_init.shadow_pipeline = m_shadow_pipeline.get();
  forward_init.skinned_opaque_pipeline = m_skinned_mesh_pipeline.get();
  forward_init.skinned_transparent_pipeline = m_skinned_transparent_pipeline.get();
  forward_init.skinned_shadow_pipeline = m_skinned_shadow_pipeline.get();
  forward_init.shadow_map = m_shadow_map.get();
  forward_init.fallback_texture = m_fallback_texture;
  forward_init.mesh_shadows = m_mesh_shadows.get();
  m_forward_path->initialize(forward_init);

  m_sdfgi_slice_debug = sdfgiSliceDebugSettingsFromEnv();
  m_sdfgi_cascade_pass = eastl::make_unique<SdfgiCascadePass>();
  m_sdfgi_cascade_pass->initialize(vkCtx(this), vkAlloc(this),
                                   vkBackend(this)->nativeSlangCompiler());

  const bool host_is_player =
      g_runtime_global_context.hostMode() == EngineHostMode::Player;
  if (host_is_player || editorDeferredEnabled()) {
    m_deferred_path = eastl::make_unique<DeferredRenderPath>();
    DeferredRenderPathInit deferred_init{};
    deferred_init.vk_context = vkCtx(this);
    deferred_init.vk_allocator = vkAlloc(this);
    deferred_init.slang_compiler = vkBackend(this)->nativeSlangCompiler();
    deferred_init.offscreen = vkOffscreenRt(this);
    deferred_init.forward_path = m_forward_path.get();
    deferred_init.shadow_map = m_shadow_map.get();
    deferred_init.fallback_texture = m_fallback_texture;
    deferred_init.mesh_shadows = m_mesh_shadows.get();
    deferred_init.sdfgi_cascade = m_sdfgi_cascade_pass.get();
    deferred_init.frame_graph_managed = true;
    m_deferred_path->initialize(deferred_init);
    LOG_INFO(
        "[RenderSystem] {} uses the Deferred Render Path "
        "(Placement Preview stays Forward; BLUNDER_EDITOR_DEFERRED=0 forces "
        "only the editor Viewport to Forward)",
        host_is_player ? "Player" : "editor viewport");
  }

  m_transient_pool = eastl::make_unique<vulkan_backend::VulkanTransientPool>();
  m_transient_pool->initialize(vkCtx(this), vkAlloc(this),
                               VulkanSync::k_max_frames_in_flight, 8u);

  m_fg_node_registry = FrameGraphNodeRegistry::createDefault();
  m_custom_pass_runtime =
      eastl::make_unique<vulkan_backend::VulkanCustomPassRuntime>();
  m_custom_pass_runtime->initialize(vkCtx(this),
                                    vkBackend(this)->nativeSlangCompiler(),
                                    VulkanSync::k_max_frames_in_flight);
  m_render_graph_hot_reload = eastl::make_unique<RenderGraphHotReloadManager>();
  if (const char* env_rg = std::getenv("BLUNDER_RENDER_GRAPH");
      env_rg != nullptr && env_rg[0] != '\0') {
    setActiveRenderGraphAsset(eastl::string(env_rg));
  }

  m_fg_executor =
      eastl::make_unique<vulkan_backend::VulkanFrameGraphExecutor>();
  m_fg_executor->initialize(vkCtx(this), vkSync(this),
                            VulkanSync::k_max_frames_in_flight,
                            g_runtime_global_context.m_job_system.get());
  m_prev_frame_graphics_timeline = 0u;

  m_ssao_pass = eastl::make_unique<SsaOPass>();
  m_ssao_pass->initialize(vkCtx(this), vkAlloc(this),
                          vkBackend(this)->nativeSlangCompiler());
  m_ssao_pass->resize(offscreen_desc.width, offscreen_desc.height);

  m_volumetric_fog_pass = eastl::make_unique<VolumetricFogPass>();
  m_volumetric_fog_pass->initialize(vkCtx(this), vkAlloc(this),
                                    vkBackend(this)->nativeSlangCompiler());

  m_dof_pass = eastl::make_unique<DofPass>();
  m_dof_pass->initialize(vkCtx(this), vkAlloc(this),
                         vkBackend(this)->nativeSlangCompiler());
  m_dof_pass->resize(offscreen_desc.width, offscreen_desc.height);

  m_gpu_driven_renderer = eastl::make_unique<GpuDrivenRenderer>();
  m_gpu_driven_renderer->initialize(
      vkCtx(this), vkAlloc(this), vkBackend(this)->nativeSlangCompiler(),
      vkOffscreenRt(this)->getRenderPass(), m_shadow_map->getRenderPass(),
      m_deferred_path ? m_deferred_path->gbufferRenderPass() : VK_NULL_HANDLE);
  m_gpu_driven_renderer->resizeHiZ(offscreen_desc.width, offscreen_desc.height);
  m_gpu_driven_renderer->setMeshShadows(m_mesh_shadows.get());
  if (m_has_job_system_override) {
    m_gpu_driven_renderer->setJobSystem(m_job_system_override);
  }

  LOG_INFO(
      "[RenderSystem] PBR pipelines ready (descriptor layout shared: opaque={}, "
      "transparent={})",
      reinterpret_cast<void*>(m_mesh_pipeline->nativePipeline()->getDescriptorSetLayout()),
      reinterpret_cast<void*>(m_transparent_pipeline->nativePipeline()->getDescriptorSetLayout()));

  if (m_viewport_bridge) {
    m_viewport_bridge->initialize(vkCtx(this), vkAlloc(this), vkSync(this));
    resizeViewportReadback(offscreen_desc.width, offscreen_desc.height);
  }

  // Best-effort RenderDoc hookup. If the engine wasn't launched from
  // RenderDoc, this is a silent no-op; otherwise F11 will capture one frame.
  m_renderdoc_capture = eastl::make_unique<RenderDocCapture>();
  m_renderdoc_capture->initialize();

  if (g_runtime_global_context.m_frame_timing) {
    g_runtime_global_context.m_frame_timing->attachGpu(vkCtx(this));
  }
}

GpuMesh* RenderSystem::getOrUploadGpuMesh(const MeshAsset* mesh_asset) {
  if (mesh_asset == nullptr) {
    return nullptr;
  }
  const uint64_t asset_id = mesh_asset->runtimeId();
  if (auto id_it = m_gpu_mesh_by_asset_id.find(asset_id);
      id_it != m_gpu_mesh_by_asset_id.end()) {
    return id_it->second;
  }
  if (!isVulkanBackend() || !vkAlloc(this)) {
    return nullptr;
  }

  const eastl::string& cache_key = gpuMeshCacheKey(*mesh_asset);
  if (cache_key.empty()) {
    return nullptr;
  }
  if (auto it = m_gpu_meshes.find(cache_key); it != m_gpu_meshes.end()) {
    GpuMesh* ptr = it->second.get();
    m_gpu_mesh_by_asset_id[asset_id] = ptr;
    return ptr;
  }

  auto uploaded_mesh = GpuMesh::create(vkAlloc(this), *mesh_asset);
  if (!uploaded_mesh) {
    LOG_ERROR("[RenderSystem] GpuMesh upload failed for {}", cache_key.c_str());
    return nullptr;
  }
  GpuMesh* uploaded_mesh_ptr = uploaded_mesh.get();
  m_gpu_meshes[cache_key] = eastl::move(uploaded_mesh);
  m_gpu_mesh_by_asset_id[asset_id] = uploaded_mesh_ptr;
  ++m_gpu_mesh_catalog_generation;
  LOG_INFO("[RenderSystem] GpuMesh uploaded {} (indices={}, meshlets={})",
           cache_key.c_str(), uploaded_mesh_ptr->getIndexCount(),
           uploaded_mesh_ptr->getMeshletRecords().size());
  return uploaded_mesh_ptr;
}

GpuMesh* RenderSystem::registerGpuMeshForHeadlessTest(
    const MeshAsset* mesh_asset, eastl::unique_ptr<GpuMesh> gpu_mesh) {
  if (mesh_asset == nullptr || !gpu_mesh) {
    return nullptr;
  }
  const eastl::string& cache_key = gpuMeshCacheKey(*mesh_asset);
  GpuMesh* replaced = nullptr;
  if (auto existing = m_gpu_meshes.find(cache_key);
      existing != m_gpu_meshes.end()) {
    replaced = existing->second.get();
  }
  if (replaced != nullptr) {
    auto purge_map =
        [replaced](eastl::unordered_map<uint64_t, GpuMesh*>& map) {
          for (auto it = map.begin(); it != map.end();) {
            if (it->second == replaced) {
              it = map.erase(it);
            } else {
              ++it;
            }
          }
        };
    purge_map(m_gpu_mesh_by_asset_id);
    purge_map(m_gpu_skinned_mesh_by_asset_id);
    purge_map(m_gpu_cpu_skinned_mesh_by_asset_id);
  }
  GpuMesh* ptr = gpu_mesh.get();
  m_gpu_meshes[cache_key] = eastl::move(gpu_mesh);
  m_gpu_mesh_by_asset_id[mesh_asset->runtimeId()] = ptr;
  ++m_gpu_mesh_catalog_generation;
  invalidateMeshDrawListSync();
  return ptr;
}

GpuMesh* RenderSystem::findUploadedGpuMeshByAssetId(uint64_t asset_id) const {
  const auto it = m_gpu_mesh_by_asset_id.find(asset_id);
  return it != m_gpu_mesh_by_asset_id.end() ? it->second : nullptr;
}

GpuMesh* RenderSystem::findUploadedSkinnedGpuMeshByAssetId(
    uint64_t asset_id, bool gpu_skinned) const {
  const auto& map = gpu_skinned ? m_gpu_skinned_mesh_by_asset_id
                                : m_gpu_cpu_skinned_mesh_by_asset_id;
  const auto it = map.find(asset_id);
  return it != map.end() ? it->second : nullptr;
}

void RenderSystem::registerUploadedSkinnedGpuMeshAssetId(uint64_t asset_id,
                                                         bool gpu_skinned,
                                                         GpuMesh* mesh) {
  if (mesh == nullptr || asset_id == 0u) {
    return;
  }
  auto& map = gpu_skinned ? m_gpu_skinned_mesh_by_asset_id
                          : m_gpu_cpu_skinned_mesh_by_asset_id;
  map[asset_id] = mesh;
}

GpuMesh* RenderSystem::getOrUploadGpuMeshByKey(const eastl::string& cache_key,
                                               const void* vertex_bytes,
                                               size_t vertex_byte_size,
                                               const uint32_t* indices,
                                               size_t index_count) {
  if (cache_key.empty() || vertex_bytes == nullptr || indices == nullptr ||
      vertex_byte_size == 0 || index_count == 0 || !isVulkanBackend() ||
      !vkAlloc(this)) {
    return nullptr;
  }

  if (auto it = m_gpu_meshes.find(cache_key); it != m_gpu_meshes.end()) {
    return it->second.get();
  }

  auto uploaded_mesh = GpuMesh::createFromGeometry(
      vkAlloc(this), vertex_bytes, static_cast<VkDeviceSize>(vertex_byte_size),
      indices, index_count);
  if (!uploaded_mesh) {
    LOG_ERROR("[RenderSystem] GpuMesh upload failed for {}", cache_key.c_str());
    return nullptr;
  }

  GpuMesh* uploaded_mesh_ptr = uploaded_mesh.get();
  m_gpu_meshes[cache_key] = eastl::move(uploaded_mesh);
  ++m_gpu_mesh_catalog_generation;
  LOG_INFO("[RenderSystem] GpuMesh uploaded {} (indices={})", cache_key.c_str(),
           index_count);

  return uploaded_mesh_ptr;
}

GpuMesh* RenderSystem::findUploadedGpuMesh(const eastl::string& cache_key) const {
  if (cache_key.empty()) {
    return nullptr;
  }
  const auto it = m_gpu_meshes.find(cache_key);
  if (it == m_gpu_meshes.end()) {
    return nullptr;
  }
  return it->second.get();
}

GpuMesh* RenderSystem::updateOrUploadSkinnedGpuMesh(
    const eastl::string& base_cache_key, const void* vertex_bytes,
    size_t vertex_byte_size, const uint32_t* indices, size_t index_count) {
  if (base_cache_key.empty() || vertex_bytes == nullptr || indices == nullptr ||
      vertex_byte_size == 0 || index_count == 0 || !isVulkanBackend() ||
      !vkAlloc(this)) {
    return nullptr;
  }

  eastl::string cache_key(base_cache_key);
  cache_key.append("#skinned");

  if (auto it = m_gpu_meshes.find(cache_key); it != m_gpu_meshes.end()) {
    GpuMesh* existing_mesh = it->second.get();
    if (existing_mesh != nullptr &&
        existing_mesh->uploadVertices(vertex_bytes, vertex_byte_size)) {
      return existing_mesh;
    }
  }

  return getOrUploadGpuMeshByKey(cache_key, vertex_bytes, vertex_byte_size, indices,
                               index_count);
}

GpuMesh* RenderSystem::gpuMeshForEditorOverlay(const MeshAsset* mesh_asset) {
  if (mesh_asset == nullptr) {
    return nullptr;
  }
  eastl::string skinned_key = gpuMeshCacheKey(*mesh_asset);
  skinned_key.append("#skinned");
  if (GpuMesh* skinned = findUploadedGpuMesh(skinned_key)) {
    return skinned;
  }
  return getOrUploadGpuMesh(mesh_asset);
}

bool RenderSystem::addOpaqueMeshDraw(
    GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
    VulkanTexture* base_color_texture, VulkanTexture* metallic_roughness_texture,
    VulkanTexture* normal_texture, VulkanTexture* occlusion_texture,
    const glm::mat4& model, float alpha_cutoff, cgltf_alpha_mode alpha_mode,
    bool double_sided, eastl::vector<glm::mat4> gpu_bone_palette,
    EntityId entity_id, const AABB* local_bounds) {
  if (gpu_mesh == nullptr || gpu_mesh->getVertexBuffer() == nullptr ||
      gpu_mesh->getIndexBuffer() == nullptr || gpu_mesh->getIndexCount() == 0) {
    return false;
  }

  RenderDrawSlot existing_slot{};
  const bool had_existing =
      m_draw_table.findSlotOccupantByIndex(entity_id, existing_slot);
  const bool replacing_forward =
      had_existing && (existing_slot.bucket == DrawBucket::Opaque ||
                       existing_slot.bucket == DrawBucket::Transparent);
  if (m_draw_table.opaqueCount() + m_draw_table.transparentCount() >=
          ForwardRenderPath::k_max_opaque_draws &&
      !replacing_forward) {
    LOG_ERROR("[RenderSystem] mesh draw limit reached ({})",
              ForwardRenderPath::k_max_opaque_draws);
    return false;
  }
  if (had_existing && existing_slot.bucket == DrawBucket::GpuDriven) {
    if (m_in_gpu_driven_draw_batch) {
      m_gpu_driven_draw_batch_dirty = true;
    } else {
      bumpGpuDrivenDrawGeneration();
    }
  }

  const RenderDrawTextures tex{base_color_texture, metallic_roughness_texture,
                               normal_texture, occlusion_texture};
  m_draw_table.addOpaque(gpu_mesh, eastl::move(material), tex, model,
                         alpha_cutoff, alpha_mode, double_sided,
                         eastl::move(gpu_bone_palette), entity_id,
                         local_bounds);
  markViewportRenderDirty();
  return true;
}

bool RenderSystem::addTransparentMeshDraw(
    GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
    VulkanTexture* base_color_texture, VulkanTexture* metallic_roughness_texture,
    VulkanTexture* normal_texture, VulkanTexture* occlusion_texture,
    const glm::mat4& model, float alpha_cutoff, bool double_sided,
    eastl::vector<glm::mat4> gpu_bone_palette, EntityId entity_id,
    const AABB* local_bounds) {
  if (gpu_mesh == nullptr || gpu_mesh->getVertexBuffer() == nullptr ||
      gpu_mesh->getIndexBuffer() == nullptr || gpu_mesh->getIndexCount() == 0) {
    return false;
  }

  RenderDrawSlot existing_slot{};
  const bool had_existing =
      m_draw_table.findSlotOccupantByIndex(entity_id, existing_slot);
  const bool replacing_forward =
      had_existing && (existing_slot.bucket == DrawBucket::Opaque ||
                       existing_slot.bucket == DrawBucket::Transparent);
  if (m_draw_table.opaqueCount() + m_draw_table.transparentCount() >=
          ForwardRenderPath::k_max_opaque_draws &&
      !replacing_forward) {
    LOG_ERROR("[RenderSystem] mesh draw limit reached ({})",
              ForwardRenderPath::k_max_opaque_draws);
    return false;
  }
  if (had_existing && existing_slot.bucket == DrawBucket::GpuDriven) {
    if (m_in_gpu_driven_draw_batch) {
      m_gpu_driven_draw_batch_dirty = true;
    } else {
      bumpGpuDrivenDrawGeneration();
    }
  }

  const RenderDrawTextures tex{base_color_texture, metallic_roughness_texture,
                               normal_texture, occlusion_texture};
  m_draw_table.addTransparent(gpu_mesh, eastl::move(material), tex, model,
                              alpha_cutoff, double_sided,
                              eastl::move(gpu_bone_palette), entity_id,
                              local_bounds);
  markViewportRenderDirty();
  return true;
}

bool RenderSystem::addGpuDrivenDraw(
    GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
    VulkanTexture* base_color_texture, VulkanTexture* metallic_roughness_texture,
    VulkanTexture* normal_texture, VulkanTexture* occlusion_texture,
    const glm::mat4& model, float alpha_cutoff, cgltf_alpha_mode alpha_mode,
    bool double_sided, EntityId entity_id, const AABB* local_bounds) {
  if (gpu_mesh == nullptr || !gpu_mesh->hasMeshlets() ||
      gpu_mesh->getMeshletIndexBuffer() == nullptr) {
    return false;
  }
  RenderDrawSlot existing_slot{};
  const bool replacing_gpu_driven =
      m_draw_table.findSlotOccupantByIndex(entity_id, existing_slot) &&
      existing_slot.bucket == DrawBucket::GpuDriven;
  if (m_draw_table.gpuDrivenCount() >= k_max_gpu_driven_instances &&
      !replacing_gpu_driven) {
    LOG_ERROR("[RenderSystem] GPU-driven instance limit reached ({})",
              k_max_gpu_driven_instances);
    return false;
  }

  const RenderDrawTextures tex{base_color_texture, metallic_roughness_texture,
                               normal_texture, occlusion_texture};
  m_draw_table.addGpuDriven(gpu_mesh, eastl::move(material), tex, model,
                            alpha_cutoff, alpha_mode, double_sided, entity_id,
                            local_bounds);
  if (m_in_gpu_driven_draw_batch) {
    m_gpu_driven_draw_batch_dirty = true;
  } else {
    bumpGpuDrivenDrawGeneration();
    markViewportRenderDirty();
  }
  return true;
}

void RenderSystem::markViewportRenderDirty() { ++m_viewport_render_generation; }

void RenderSystem::setEditorViewportCamera(IEditorViewportCamera* camera) {
  if (m_editor_viewport_camera == camera) {
    return;
  }
  if (m_overlay_system != nullptr) {
    m_overlay_system->transform_gizmo().controller().cancelInteraction(
        m_editor_viewport_camera);
    m_overlay_system->camera_gizmo().controller().cancelInteraction(
        m_editor_viewport_camera);
  }
  m_editor_viewport_camera = camera;
  if (m_editor_viewport_camera != nullptr &&
      (m_pending_scene_camera_focus || m_refocus_when_mesh_draws_ready)) {
    m_editor_viewport_camera->requestSceneFocus();
    m_pending_scene_camera_focus = false;
    m_refocus_when_mesh_draws_ready = false;
  }
}

RenderView RenderSystem::activeViewportRenderView() const {
  if (m_editor_viewport_camera != nullptr) {
    return m_editor_viewport_camera->currentRenderView();
  }
  return m_current_render_view;
}

void RenderSystem::pollViewportPickIfActive() {
  if (!m_overlay_system || !m_editor_viewport_camera ||
      !g_runtime_global_context.m_viewport_pick ||
      !g_runtime_global_context.m_scene_system) {
    return;
  }
  SceneInstance* scene =
      g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return;
  }
  m_overlay_system->pollHybridPick(*scene, *this,
                                   *g_runtime_global_context.m_viewport_pick);
}

bool RenderSystem::usesZeroCopyViewport() const {
  if (viewportZeroCopyDisabled() || m_viewport_layout_source == nullptr ||
      !m_viewport_layout_source->viewportUsesSharedDevice()) {
    return false;
  }
  // Zero-copy is now enabled for Player HUD as well (BLUNDER_VIEWPORT_ZERO_COPY=0
  // falls back to CPU readback). Previously PlayerHudWindow stayed #383838
  // because setViewportExternalTexture() updated ui.viewport_image_ready directly
  // without updating m_player_hud_vm.viewport_image_ready, so the next ViewModel
  // sync() reset it back to false.
  return true;
}

void RenderSystem::resetZeroCopyPresentState() {
  for (ZeroCopyPresentSlot& slot : m_zero_copy_slots) {
    slot = {};
  }
  m_zero_copy_last_presented_generation = 0;
  m_zero_copy_next_generation = 1;
}

void RenderSystem::notifyZeroCopySubmitted(const uint32_t slot,
                                           const uint32_t width,
                                           const uint32_t height) {
  if (slot >= VulkanSync::k_max_frames_in_flight) {
    return;
  }
  ZeroCopyPresentSlot& present_slot = m_zero_copy_slots[slot];
  present_slot.width = width;
  present_slot.height = height;
  present_slot.pending_gpu = true;
  present_slot.completed_generation = m_zero_copy_next_generation++;
  present_slot.submit_ns = SDL_GetTicksNS();
}

void RenderSystem::pollZeroCopyAndPresent() {
  if (!usesZeroCopyViewport() || !m_viewport_sink || !isVulkanBackend()) {
    return;
  }

  OffscreenRenderTarget* offscreen = vkOffscreenRt(this);
  if (offscreen == nullptr) {
    return;
  }

  uint32_t best_slot = UINT32_MAX;
  uint64_t best_generation = 0;
  uint32_t best_width = 0;
  uint32_t best_height = 0;

  for (uint32_t slot = 0; slot < VulkanSync::k_max_frames_in_flight; ++slot) {
    ZeroCopyPresentSlot& present_slot = m_zero_copy_slots[slot];
    if (!present_slot.pending_gpu || present_slot.width == 0 ||
        present_slot.height == 0) {
      continue;
    }

    if (!vkSync(this)->slotReached(slot)) {
      continue;
    }

    if (present_slot.completed_generation <=
        m_zero_copy_last_presented_generation) {
      present_slot.pending_gpu = false;
      continue;
    }

    if (present_slot.completed_generation > best_generation) {
      best_generation = present_slot.completed_generation;
      best_slot = slot;
      best_width = present_slot.width;
      best_height = present_slot.height;
    }
  }

  if (best_slot == UINT32_MAX) {
    return;
  }

  ViewportVulkanImage vk_image{};
  vk_image.image = reinterpret_cast<uint64_t>(offscreen->getImage(best_slot));
  vk_image.format = static_cast<uint32_t>(VK_FORMAT_R8G8B8A8_UNORM);
  vk_image.layout =
      static_cast<uint32_t>(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  vk_image.width = best_width;
  vk_image.height = best_height;
  m_viewport_sink->presentViewportVulkanImage(vk_image);
  if (m_viewport_layout_source != nullptr &&
      !static_cast<SlintSystem*>(m_viewport_layout_source)
           ->lastViewportExternalBindOk()) {
    // Dispatch-depth skip (or a failed bind) must not consume pending_gpu.
    // Otherwise the completed Sponza slot is never rebound into the Viewport.
    return;
  }

  if (inputPresentTraceEnabled()) {
    const uint64_t submit_ns = m_zero_copy_slots[best_slot].submit_ns;
    const double gpu_ms =
        submit_ns != 0 ? static_cast<double>(SDL_GetTicksNS() - submit_ns) / 1.0e6
                       : 0.0;
    char data[160];
    std::snprintf(data, sizeof(data),
                  "{\"gen\":%llu,\"slot\":%u,\"gpuMs\":%.2f,\"w\":%u,\"h\":%u}",
                  static_cast<unsigned long long>(best_generation), best_slot,
                  gpu_ms, best_width, best_height);
    traceInputPresent("viewport-bind", data);
  }

  m_zero_copy_last_presented_generation = best_generation;
  for (ZeroCopyPresentSlot& present_slot : m_zero_copy_slots) {
    if (present_slot.pending_gpu &&
        present_slot.completed_generation <= best_generation) {
      present_slot.pending_gpu = false;
    }
  }
}

bool RenderSystem::tryBeginRecordingSlot(const uint32_t slot) {
  if (!isVulkanBackend() || slot >= VulkanSync::k_max_frames_in_flight) {
    return false;
  }
  if (!vkSync(this)->slotReached(slot)) {
    return false;
  }
  const VkResult wait_result =
      vkSync(this)->waitSlot(slot, k_fence_wait_timeout_ns);
  if (wait_result != VK_SUCCESS) {
    return false;
  }
  if (FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get()) {
    timing->harvestGpuSlot(slot);
  }
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->harvestHudCounts(slot);
  }
  vkCtx(this)->onInFlightFenceRetired(slot);
  const uint64_t completed_gfx =
      std::max(vkSync(this)->slotValue(slot), vkSync(this)->completedValue());
  const uint64_t completed_comp =
      std::max(vkSync(this)->computeSlotValue(slot),
               vkSync(this)->completedComputeValue());
  if (m_transient_pool) {
    m_transient_pool->beginFrame(slot, completed_gfx, completed_comp);
  }
  if (m_custom_pass_runtime) {
    m_custom_pass_runtime->beginFrame(slot, completed_gfx, completed_comp);
  }
  if (m_fg_executor) {
    m_fg_executor->beginFrame(slot);
  }
  m_viewport_graphs[slot].reset();
  SecondaryCommandBufferPool& secondary_pool =
      vkCtx(this)->secondaryCommandBuffers();
  secondary_pool.resetFrame(SecondaryStream::viewport, slot);
  secondary_pool.resetFrame(SecondaryStream::camera_preview, slot);
  return true;
}

void RenderSystem::pollViewportPresent() {
  if (!m_viewport_sink) {
    return;
  }
  if (usesZeroCopyViewport()) {
    pollZeroCopyAndPresent();
  } else if (m_viewport_bridge) {
    m_viewport_bridge->pollAndPresent(m_viewport_sink);
  }
}

void RenderSystem::clearOpaqueMeshDraws() {
  m_draw_table.clearOpaque();
}

void RenderSystem::clearTransparentMeshDraws() {
  m_draw_table.clearTransparent();
}

void RenderSystem::clearGpuDrivenDraws() {
  m_draw_table.clearGpuDriven();
  if (m_in_gpu_driven_draw_batch) {
    m_gpu_driven_draw_batch_dirty = true;
  } else {
    bumpGpuDrivenDrawGeneration();
  }
}

void RenderSystem::clearAllMeshDraws() {
  const bool had_draws = m_draw_table.clearAll();
  if (m_in_gpu_driven_draw_batch) {
    if (had_draws) {
      m_gpu_driven_draw_batch_dirty = true;
    }
  } else {
    bumpGpuDrivenDrawGeneration();
    if (had_draws) {
      markViewportRenderDirty();
    }
  }
}

void RenderSystem::reserveMeshDraws(size_t expected_mesh_count) {
  m_draw_table.reserve(expected_mesh_count);
}

void RenderSystem::beginGpuDrivenDrawBatch() {
  m_in_gpu_driven_draw_batch = true;
  m_gpu_driven_draw_batch_dirty = false;
}

void RenderSystem::endGpuDrivenDrawBatch() {
  m_in_gpu_driven_draw_batch = false;
  if (m_gpu_driven_draw_batch_dirty) {
    m_gpu_driven_draw_batch_dirty = false;
    bumpGpuDrivenDrawGeneration();
    markViewportRenderDirty();
  }
}

bool RenderSystem::hasMeshDraw(EntityId entity_id) const {
  return m_draw_table.has(entity_id);
}

bool RenderSystem::removeMeshDraw(EntityId entity_id) {
  RenderDrawSlot slot{};
  if (!m_draw_table.findSlot(entity_id, slot)) {
    return false;
  }
  const bool was_gpu_driven = (slot.bucket == DrawBucket::GpuDriven);
  if (!m_draw_table.remove(entity_id)) {
    return false;
  }
  if (was_gpu_driven) {
    if (m_in_gpu_driven_draw_batch) {
      m_gpu_driven_draw_batch_dirty = true;
    } else {
      bumpGpuDrivenDrawGeneration();
      markViewportRenderDirty();
    }
  } else {
    markViewportRenderDirty();
  }
  return true;
}

void RenderSystem::markPickInstancesDirty() {
  ++m_pick_dirty_mark_count;
  if (m_overlay_system) {
    m_overlay_system->markPickInstancesDirty();
  }
}

bool RenderSystem::findDrawModelForEntity(EntityId entity_id,
                                          glm::mat4& out_model) const {
  return m_draw_table.findModel(entity_id, out_model);
}

const GpuMesh* RenderSystem::findDrawGpuMeshForEntity(EntityId entity_id) const {
  return m_draw_table.findGpuMesh(entity_id);
}

GpuMesh* RenderSystem::findDrawGpuMeshForEntityMutable(EntityId entity_id) {
  return m_draw_table.findGpuMeshMutable(entity_id);
}

const MaterialAsset* RenderSystem::findDrawMaterialForEntity(
    EntityId entity_id) const {
  return m_draw_table.findMaterial(entity_id);
}

bool RenderSystem::findForwardSlotIndexForEntity(EntityId entity_id,
                                                 uint32_t& out_slot_index) const {
  return m_draw_table.findForwardSlotIndex(entity_id, out_slot_index);
}

void RenderSystem::setSceneRenderSyncCache(
    eastl::unique_ptr<ISceneRenderSyncCache> cache) {
  m_scene_render_sync_cache = eastl::move(cache);
}

void RenderSystem::setJobSystem(JobSystem* job_system) {
  m_job_system_override = job_system;
  m_has_job_system_override = true;
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->setJobSystem(job_system);
  }
}

void RenderSystem::clearJobSystemOverride() {
  m_job_system_override = nullptr;
  m_has_job_system_override = false;
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->clearJobSystemOverride();
  }
}

JobSystem* RenderSystem::resolveJobSystem() const {
  if (m_has_job_system_override) {
    return m_job_system_override;
  }
  return g_runtime_global_context.m_job_system.get();
}

bool RenderSystem::updateMeshDrawPose(EntityId entity_id, const glm::mat4& model,
                                      GpuMesh* gpu_mesh,
                                      eastl::vector<glm::mat4> gpu_bone_palette) {
  if (!m_draw_table.has(entity_id)) {
    return false;
  }
  PhysicsFrameTrace& trace = PhysicsFrameTrace::current();
  ++trace.sync_patch_scan_n;
  PhysicsFrameTimer write_timer(&PhysicsFrameTrace::sync_patch_write_ms);
  bool was_gpu_driven = false;
  if (!m_draw_table.updatePose(entity_id, model, gpu_mesh,
                               eastl::move(gpu_bone_palette), was_gpu_driven)) {
    return false;
  }
  m_pose_dirty = true;
  if (was_gpu_driven) {
    if (m_gpu_driven_renderer) {
      m_gpu_driven_renderer->patchInstanceWorld(entity_id, model);
    }
    if (m_mesh_shadows) {
      m_mesh_shadows->patchCasterWorld(entity_id, model);
    }
  }
  return true;
}

bool RenderSystem::updateMeshDrawPosesBatch(const RenderPosePatch* patches,
                                            size_t count,
                                            JobSystem* job_system) {
  if (patches == nullptr || count == 0u) {
    return false;
  }
  PhysicsFrameTrace& trace = PhysicsFrameTrace::current();
  PhysicsFrameTimer write_timer(&PhysicsFrameTrace::sync_patch_write_ms);
  JobSystem* jobs =
      (job_system != nullptr) ? job_system : resolveJobSystem();
  uint32_t resolved_count = 0u;
  const bool any_changed = m_draw_table.updatePosesBatch(
      patches, count, m_changed_gpu_driven_pose_scratch, jobs,
      &resolved_count);
  trace.sync_patch_scan_n += resolved_count;
  if (!any_changed) {
    return false;
  }
  m_pose_dirty = true;
  if (!m_changed_gpu_driven_pose_scratch.empty()) {
    if (m_gpu_driven_renderer) {
      m_gpu_driven_renderer->patchInstanceWorldsBatch(
          m_changed_gpu_driven_pose_scratch.data(),
          m_changed_gpu_driven_pose_scratch.size(), jobs);
    }
    if (m_mesh_shadows) {
      m_mesh_shadows->patchCasterWorldsBatch(
          m_changed_gpu_driven_pose_scratch.data(),
          m_changed_gpu_driven_pose_scratch.size());
    }
  }
  return true;
}

void RenderSystem::clearGpuMeshes() {
  if (m_overlay_system) {
    m_overlay_system->hybridPick().cancelInFlight();
    m_overlay_system->pickInstancesMutable().clear();
    m_overlay_system->markPickInstancesDirty();
  }
  clearAllMeshDraws();
  for (auto& [key, mesh] : m_gpu_meshes) {
    if (mesh) {
      mesh->destroy();
      mesh.reset();
    }
  }
  m_gpu_meshes.clear();
  m_gpu_mesh_by_asset_id.clear();
  m_gpu_skinned_mesh_by_asset_id.clear();
  m_gpu_cpu_skinned_mesh_by_asset_id.clear();
  ++m_gpu_mesh_catalog_generation;
  if (m_scene_render_sync_cache) {
    m_scene_render_sync_cache->reset();
  }
  invalidateMeshDrawListSync();
}

void RenderSystem::resizeViewportReadback(uint32_t width, uint32_t height) {
  if (m_viewport_bridge) {
    m_viewport_bridge->resizeReadback(width, height);
  }
  resetZeroCopyPresentState();
}

void RenderSystem::shutdownCameraPreviewResources() {
  if (isVulkanBackend() && vkCtx(this)) {
    vkDeviceWaitIdle(vkCtx(this)->getDevice());
  }
  if (m_camera_preview_deferred) {
    m_camera_preview_deferred->shutdown();
    m_camera_preview_deferred.reset();
  }
  for (uint32_t i = 0; i < VulkanSync::k_max_frames_in_flight; ++i) {
    if (m_camera_preview_staging_map[i] && m_camera_preview_staging[i] &&
        vkAlloc(this)) {
      vmaUnmapMemory(vkAlloc(this)->getAllocator(),
                     m_camera_preview_staging[i]->getAllocation());
      m_camera_preview_staging_map[i] = nullptr;
    }
    if (m_camera_preview_staging[i]) {
      m_camera_preview_staging[i]->destroy();
      m_camera_preview_staging[i].reset();
    }
  }
  m_camera_preview_staging_w = 0;
  m_camera_preview_staging_h = 0;
  if (m_camera_preview_offscreen) {
    if (auto* vk_target = static_cast<vulkan_backend::VulkanOffscreenTarget*>(
            m_camera_preview_offscreen.get())) {
      vk_target->shutdown();
    }
    m_camera_preview_offscreen.reset();
  }
  m_camera_preview_readback_pending = false;
}

void RenderSystem::ensureCameraPreviewOffscreen(uint32_t width, uint32_t height) {
  if (!isVulkanBackend() || width == 0 || height == 0) {
    return;
  }
  auto ensure_deferred = [this]() {
    if (m_camera_preview_deferred || !m_camera_preview_offscreen ||
        !m_forward_path) {
      return;
    }
    auto* vk_target = static_cast<vulkan_backend::VulkanOffscreenTarget*>(
        m_camera_preview_offscreen.get());
    OffscreenRenderTarget* native = vk_target ? vk_target->nativeTarget() : nullptr;
    if (native == nullptr) {
      return;
    }
    m_camera_preview_deferred = eastl::make_unique<DeferredRenderPath>();
    DeferredRenderPathInit deferred_init{};
    deferred_init.vk_context = vkCtx(this);
    deferred_init.vk_allocator = vkAlloc(this);
    deferred_init.slang_compiler = vkBackend(this)->nativeSlangCompiler();
    deferred_init.offscreen = native;
    deferred_init.forward_path = m_forward_path.get();
    deferred_init.shadow_map = m_shadow_map.get();
    deferred_init.fallback_texture = m_fallback_texture;
    deferred_init.mesh_shadows = nullptr;
    m_camera_preview_deferred->initialize(deferred_init);
  };

  if (!m_camera_preview_offscreen) {
    rhi::OffscreenTargetDesc desc{};
    desc.width = width;
    desc.height = height;
    m_camera_preview_offscreen =
        vkBackend(this)->device().createOffscreenTarget(desc);
    resizeCameraPreviewReadback(width, height);
    ensure_deferred();
    requestViewportRedraw();
    return;
  }
  const rhi::Extent2D current = m_camera_preview_offscreen->extent();
  if (current.width == width && current.height == height) {
    ensure_deferred();
    return;
  }
  vkDeviceWaitIdle(vkCtx(this)->getDevice());
  if (m_camera_preview_deferred) {
    m_camera_preview_deferred->dropGpuTargets();
  }
  m_camera_preview_offscreen->resize(width, height);
  if (m_camera_preview_deferred) {
    m_camera_preview_deferred->resize(width, height);
  }
  resizeCameraPreviewReadback(width, height);
  ensure_deferred();
  requestViewportRedraw();
}

void RenderSystem::resizeCameraPreviewReadback(uint32_t width, uint32_t height) {
  if (!isVulkanBackend() || !vkAlloc(this) || width == 0 || height == 0) {
    return;
  }
  for (uint32_t i = 0; i < VulkanSync::k_max_frames_in_flight; ++i) {
    if (m_camera_preview_staging_map[i] && m_camera_preview_staging[i]) {
      vmaUnmapMemory(vkAlloc(this)->getAllocator(),
                     m_camera_preview_staging[i]->getAllocation());
      m_camera_preview_staging_map[i] = nullptr;
    }
    if (m_camera_preview_staging[i]) {
      m_camera_preview_staging[i]->destroy();
      m_camera_preview_staging[i].reset();
    }
  }
  const VkDeviceSize bytes = static_cast<VkDeviceSize>(width) * height * 4u;
  for (uint32_t i = 0; i < VulkanSync::k_max_frames_in_flight; ++i) {
    m_camera_preview_staging[i] = eastl::make_unique<VulkanBuffer>();
    m_camera_preview_staging[i]->create(
        vkAlloc(this), bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VMA_MEMORY_USAGE_GPU_TO_CPU);
    const VkResult map_result = vmaMapMemory(
        vkAlloc(this)->getAllocator(),
        m_camera_preview_staging[i]->getAllocation(),
        &m_camera_preview_staging_map[i]);
    if (map_result != VK_SUCCESS) {
      m_camera_preview_staging_map[i] = nullptr;
      m_camera_preview_readback_pending = false;
    }
  }
  m_camera_preview_staging_w = width;
  m_camera_preview_staging_h = height;
}

void RenderSystem::clearCameraPreviewPresentation() {
  if (m_viewport_layout_source && !m_camera_preview_image_cleared) {
    static_cast<SlintSystem*>(m_viewport_layout_source)->clearCameraPreviewImage();
    m_camera_preview_image_cleared = true;
  }
  m_camera_preview_readback_pending = false;
}

void RenderSystem::ensureCameraPreviewOffscreenIfNeeded() {
  if (!editorOverlaysEnabled(g_runtime_global_context.hostMode()) ||
      !m_viewport_layout_source || !isVulkanBackend()) {
    return;
  }
  const auto* slint = static_cast<const SlintSystem*>(m_viewport_layout_source);
  if (slint->isCameraPreviewCollapsed()) {
    return;
  }
  if (!g_runtime_global_context.m_scene_system ||
      !g_runtime_global_context.m_editor_selection) {
    return;
  }
  SceneInstance* scene = g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return;
  }
  const EditorSelectionSystem& selection = *g_runtime_global_context.m_editor_selection;
  const eastl::vector<EntityId> selected = selection.getSelectedIds();
  const CameraPreviewTargetResult target = resolveCameraPreviewTarget(
      *scene, selection.getPrimarySelection(), selected);
  if (!target.ok) {
    return;
  }
  const CameraPreviewRtSize rt_size = computeCameraPreviewRtSize(
      slint->getCameraPreviewContentWidth(), slint->getCameraPreviewContentHeight());
  if (!rt_size.ok) {
    return;
  }
  ensureCameraPreviewOffscreen(rt_size.width, rt_size.height);
}

void RenderSystem::syncCameraPreviewSkipClear() {
  if (!editorOverlaysEnabled(g_runtime_global_context.hostMode()) ||
      !m_viewport_layout_source) {
    return;
  }
  auto* slint = static_cast<SlintSystem*>(m_viewport_layout_source);
  if (slint->isCameraPreviewCollapsed()) {
    clearCameraPreviewPresentation();
    return;
  }
  if (!g_runtime_global_context.m_scene_system ||
      !g_runtime_global_context.m_editor_selection) {
    clearCameraPreviewPresentation();
    return;
  }
  SceneInstance* scene = g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    clearCameraPreviewPresentation();
    return;
  }
  const EditorSelectionSystem& selection = *g_runtime_global_context.m_editor_selection;
  const eastl::vector<EntityId> selected = selection.getSelectedIds();
  const CameraPreviewTargetResult target = resolveCameraPreviewTarget(
      *scene, selection.getPrimarySelection(), selected);
  if (!target.ok) {
    clearCameraPreviewPresentation();
    return;
  }
  const CameraPreviewRtSize rt_size = computeCameraPreviewRtSize(
      slint->getCameraPreviewContentWidth(), slint->getCameraPreviewContentHeight());
  if (!rt_size.ok) {
    clearCameraPreviewPresentation();
    return;
  }
  const float aspect =
      static_cast<float>(rt_size.width) /
      static_cast<float>(eastl::max(1u, rt_size.height));
  const ResolvedPlayCamera cam =
      buildCameraPreviewMatrices(*scene, target.entity_id, aspect);
  if (!cam.ok) {
    clearCameraPreviewPresentation();
  }
}

bool RenderSystem::recordCameraPreviewPass(
    VkCommandBuffer command_buffer, const ForwardFrameState& main_frame_state,
    const eastl::vector<ForwardOpaqueDraw>& opaque_draws,
    const eastl::vector<ForwardOpaqueDraw>& /*transparent_draws*/,
    const uint32_t frame_index, uint32_t& out_width, uint32_t& out_height) {
  out_width = 0;
  out_height = 0;
  if (!editorOverlaysEnabled(g_runtime_global_context.hostMode()) ||
      !m_viewport_layout_source || !m_forward_path) {
    return false;
  }

  auto* slint = static_cast<SlintSystem*>(m_viewport_layout_source);
  if (slint->isCameraPreviewCollapsed()) {
    clearCameraPreviewPresentation();
    return false;
  }

  SceneInstance* scene = g_runtime_global_context.m_scene_system
                             ? g_runtime_global_context.m_scene_system->getActiveInstance()
                             : nullptr;
  if (scene == nullptr || !g_runtime_global_context.m_editor_selection) {
    clearCameraPreviewPresentation();
    return false;
  }

  const EditorSelectionSystem& selection = *g_runtime_global_context.m_editor_selection;
  const eastl::vector<EntityId> selected = selection.getSelectedIds();
  const CameraPreviewTargetResult target = resolveCameraPreviewTarget(
      *scene, selection.getPrimarySelection(), selected);
  if (!target.ok) {
    clearCameraPreviewPresentation();
    return false;
  }

  const CameraPreviewRtSize rt_size = computeCameraPreviewRtSize(
      slint->getCameraPreviewContentWidth(), slint->getCameraPreviewContentHeight());
  if (!rt_size.ok) {
    clearCameraPreviewPresentation();
    return false;
  }

  const uint32_t preview_frame =
      frame_index % VulkanSync::k_max_frames_in_flight;
  if (!m_camera_preview_offscreen || !m_camera_preview_staging[preview_frame] ||
      !m_camera_preview_staging_map[preview_frame]) {
    clearCameraPreviewPresentation();
    return false;
  }

  const float aspect =
      static_cast<float>(rt_size.width) /
      static_cast<float>(eastl::max(1u, rt_size.height));
  const ResolvedPlayCamera cam =
      buildCameraPreviewMatrices(*scene, target.entity_id, aspect);
  if (!cam.ok) {
    clearCameraPreviewPresentation();
    return false;
  }
  m_camera_preview_image_cleared = false;

  ForwardFrameState preview_state = main_frame_state;
  preview_state.view = cam.view;
  preview_state.projection = cam.projection;
  preview_state.camera_position = cam.position;
  preview_state.camera_forward = cam.forward;
  preview_state.near_clip = cam.near_clip;
  preview_state.far_clip = cam.far_clip;
  preview_state.vertical_fov = cam.vertical_fov_radians;
  preview_state.projection_mode = ProjectionMode::perspective;
  preview_state.shadows_enabled = false;
  preview_state.mesh_shadows = nullptr;
  preview_state.defer_display_to_fog = false;
  preview_state.dof_enabled = false;
  preview_state.dof_far_enabled = false;
  preview_state.viewport_width = rt_size.width;
  preview_state.viewport_height = rt_size.height;
  preview_state.shading.froxel_occupancy_heatmap = false;
  preview_state.shading.vrs_rate_mask = false;

  eastl::vector<ForwardOpaqueDraw> preview_transparent_draws;
  m_draw_table.buildSortedTransparentDraws(cam.position,
                                           preview_transparent_draws,
                                           m_transparent_sort_scratch,
                                           /*include_bone_palette=*/false,
                                           resolveJobSystem());

  if (!m_camera_preview_deferred) {
    clearCameraPreviewPresentation();
    return false;
  }

  auto* preview_rt = static_cast<vulkan_backend::VulkanOffscreenTarget*>(
      m_camera_preview_offscreen.get());
  if (preview_rt != nullptr) {
    preview_rt->setActiveBufferIndex(frame_index %
                                    OffscreenRenderTarget::k_buffer_count);
  }
  m_camera_preview_deferred->recordGBufferPass(
      command_buffer, preview_state, opaque_draws.data(),
      static_cast<uint32_t>(opaque_draws.size()), preview_frame,
      m_gpu_driven_renderer.get(), m_draw_table.gpuDrivenCompatData(),
      static_cast<uint32_t>(m_draw_table.gpuDrivenCompatCount()),
      SecondaryStream::camera_preview);
  m_camera_preview_deferred->recordLightingPass(
      command_buffer, preview_state, opaque_draws.data(),
      static_cast<uint32_t>(opaque_draws.size()),
      preview_transparent_draws.data(),
      static_cast<uint32_t>(preview_transparent_draws.size()), preview_frame,
      m_gpu_driven_renderer.get(), SecondaryStream::camera_preview,
      /*draw_overlays=*/false);

  vulkan_backend::VulkanCommandList command_list;
  command_list.bind(vkCtx(this), command_buffer);
  m_camera_preview_offscreen->transitionToCopySource(command_list);

  OffscreenRenderTarget* native_rt = preview_rt ? preview_rt->nativeTarget() : nullptr;
  if (native_rt != nullptr) {
    VkBufferImageCopy copy_region{};
    copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy_region.imageSubresource.mipLevel = 0;
    copy_region.imageSubresource.baseArrayLayer = 0;
    copy_region.imageSubresource.layerCount = 1;
    copy_region.imageExtent = {rt_size.width, rt_size.height, 1};
    vkCmdCopyImageToBuffer(command_buffer, native_rt->getImage(),
                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           m_camera_preview_staging[preview_frame]->getBuffer(),
                           1, &copy_region);
    VkBufferMemoryBarrier readback_barrier{};
    readback_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    readback_barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    readback_barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    readback_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    readback_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    readback_barrier.buffer = m_camera_preview_staging[preview_frame]->getBuffer();
    readback_barrier.offset = 0;
    readback_barrier.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1,
                         &readback_barrier, 0, nullptr);
  }
  m_camera_preview_offscreen->transitionToShaderRead(command_list);

  out_width = rt_size.width;
  out_height = rt_size.height;
  return true;
}

void RenderSystem::tryPresentCameraPreview() {
  if (!m_camera_preview_readback_pending || !m_viewport_layout_source ||
      m_camera_preview_readback_w == 0 || m_camera_preview_readback_h == 0) {
    return;
  }
  const uint32_t slot =
      m_camera_preview_readback_slot % VulkanSync::k_max_frames_in_flight;
  if (!m_camera_preview_staging[slot] || !m_camera_preview_staging_map[slot]) {
    m_camera_preview_readback_pending = false;
    return;
  }
  auto* slint = static_cast<SlintSystem*>(m_viewport_layout_source);
  if (slint->isCameraPreviewCollapsed()) {
    clearCameraPreviewPresentation();
    return;
  }
  if (!vkSync(this)->slotReached(m_camera_preview_readback_slot)) {
    return;
  }
  if (vkAlloc(this)) {
    vmaInvalidateAllocation(vkAlloc(this)->getAllocator(),
                            m_camera_preview_staging[slot]->getAllocation(), 0,
                            VK_WHOLE_SIZE);
  }
  static_cast<SlintSystem*>(m_viewport_layout_source)
      ->setCameraPreviewImage(
          static_cast<const uint8_t*>(m_camera_preview_staging_map[slot]),
          m_camera_preview_readback_w, m_camera_preview_readback_h);
  m_camera_preview_readback_pending = false;
}

VulkanTexture* RenderSystem::ensureTextureUploaded(
    const Texture2DAsset* texture_asset) {
  if (texture_asset == nullptr || !isVulkanBackend() || !vkAlloc(this) ||
      !vkCtx(this)) {
    return nullptr;
  }
  const eastl::string& key = texture_asset->getGpuCacheKey();
  if (!key.empty()) {
    if (VulkanTexture* resident = vkCtx(this)->findUploadedTexture(key)) {
      return resident;
    }
  }
  if (texture_asset->getPixelData() != nullptr &&
      texture_asset->getPixelByteSize() > 0 && texture_asset->getWidth() > 0 &&
      texture_asset->getHeight() > 0) {
    return vkCtx(this)->ensureUploadedTexture(vkAlloc(this), *texture_asset);
  }
  if (m_texture_loader) {
    return m_texture_loader->request(texture_asset);
  }
  return vkCtx(this)->ensureUploadedTexture(vkAlloc(this), *texture_asset);
}

uint32_t RenderSystem::textureUploadInFlightCount() const {
  if (!m_texture_loader) {
    return 0u;
  }
  return m_texture_loader->inFlightCount();
}

void RenderSystem::dropInFlightTextures() {
  if (m_texture_loader) {
    m_texture_loader->dropScene();
  }
}

void RenderSystem::dropInFlightMeshes() {
  if (g_runtime_global_context.m_mesh_loader) {
    g_runtime_global_context.m_mesh_loader->dropScene();
  }
}

bool RenderSystem::pumpMeshLoader(SceneInstance* scene_instance,
                                  uint32_t budget_override) {
  MeshLoader* loader = g_runtime_global_context.m_mesh_loader.get();
  if (loader == nullptr) {
    return false;
  }
  loader->tick();
  if (scene_instance != nullptr) {
    scene_instance->bindStreamedMeshes(*loader);
  }
  if (!loader->isGpuEnabled() || !isVulkanBackend() || vkAlloc(this) == nullptr) {
    return false;
  }
  uint32_t uploaded = 0;
  const uint32_t budget =
      budget_override == 0u ? loader->gpuBudget() : budget_override;
  const eastl::vector<eastl::string> pending = loader->gpuPendingKeys();
  for (const eastl::string& key : pending) {
    const eastl::shared_ptr<MeshAsset> mesh = loader->cpuMesh(key);
    if (!mesh) {
      continue;
    }
    const eastl::string cache_key = gpuMeshCacheKey(*mesh);
    if (findUploadedGpuMesh(cache_key) != nullptr) {
      loader->markGpuUploaded(key);
      continue;
    }
    if (uploaded >= budget) {
      break;
    }
    if (getOrUploadGpuMesh(mesh.get()) != nullptr) {
      loader->markGpuUploaded(key);
      ++uploaded;
    } else {
      loader->markGpuFailed(key);
    }
  }
  if (uploaded > 0u) {
    // The first Play sync can run before meshlets exist. Those draws miss the
    // GPU-driven list, fill the 256 opaque slots, and the forest is dropped.
    // A later GPU upload used to only invalidate the packed identity, so the
    // draw list was never rebuilt and Play stayed on that sparse set.
    invalidateMeshDrawListSync();
    if (m_gpu_driven_renderer) {
      m_gpu_driven_renderer->invalidatePackedIdentity();
    }
    requestViewportRedraw();
  }
  return uploaded > 0u;
}

uint32_t RenderSystem::drainGpuMeshUploads(SceneInstance* scene_instance) {
  MeshLoader* loader = g_runtime_global_context.m_mesh_loader.get();
  if (loader == nullptr) {
    return 0u;
  }
  JobSystem* jobs = g_runtime_global_context.m_job_system.get();
  uint32_t total = 0u;
  for (uint32_t pass = 0; pass < 64u; ++pass) {
    if (jobs != nullptr && jobs->isInitialized() && loader->inFlightCount() > 0u) {
      jobs->wait();
    }
    const uint32_t before = loader->gpuEnqueueCount();
    pumpMeshLoader(scene_instance, ~0u);
    const uint32_t after = loader->gpuEnqueueCount();
    if (after > before) {
      total += after - before;
    }
    if (loader->gpuPendingKeys().empty() && loader->inFlightCount() == 0u) {
      break;
    }
    if (after == before && loader->inFlightCount() == 0u) {
      break;
    }
  }
  // Drain uploads without the per-tick `gpu_meshes_uploaded` flag that forces
  // a draw-list rebuild. Invalidate so the next sync picks up the resident set
  // instead of reusing a sparse list from an earlier 8-mesh pump.
  invalidateMeshDrawListSync();
  bumpGpuDrivenDrawGeneration();
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->invalidatePackedIdentity();
  }
  requestViewportRedraw();
  return total;
}

void RenderSystem::resizeOffscreenIfNeeded(uint32_t width, uint32_t height) {
  if (width == 0 || height == 0 || !m_offscreen) {
    return;
  }
  const rhi::Extent2D current = m_offscreen->extent();
  if (current.width == width && current.height == height) {
    m_deferred_rt_width = 0;
    m_deferred_rt_height = 0;
    return;
  }

  if (m_deferred_rt_width != width || m_deferred_rt_height != height) {
    m_deferred_rt_stable_frames = 0;
  }
  m_deferred_rt_width = width;
  m_deferred_rt_height = height;
}

void RenderSystem::applyDeferredOffscreenResize() {
  if (!m_offscreen || m_deferred_rt_width == 0 || m_deferred_rt_height == 0) {
    return;
  }

  const rhi::Extent2D current = m_offscreen->extent();
  if (current.width == m_deferred_rt_width &&
      current.height == m_deferred_rt_height) {
    m_deferred_rt_width = 0;
    m_deferred_rt_height = 0;
    return;
  }

  if (++m_deferred_rt_stable_frames < 2u) {
    return;
  }

  const uint32_t width = m_deferred_rt_width;
  const uint32_t height = m_deferred_rt_height;
  m_deferred_rt_width = 0;
  m_deferred_rt_height = 0;
  m_deferred_rt_stable_frames = 0;

  if (isVulkanBackend()) {
    vkDeviceWaitIdle(vkCtx(this)->getDevice());
    resetZeroCopyPresentState();
    if (m_viewport_layout_source != nullptr) {
      static_cast<SlintSystem*>(m_viewport_layout_source)
          ->clearViewportExternalTexture();
    }
    resizeViewportReadback(width, height);
  }
  for (uint32_t i = 0; i < VulkanSync::k_max_frames_in_flight; ++i) {
    m_viewport_graphs[i].reset();
  }
  m_prev_frame_graphics_timeline = 0u;
  if (m_deferred_path) {
    m_deferred_path->dropGpuTargets();
  }
  if (m_ssao_pass) {
    m_ssao_pass->dropFramebuffers();
  }
  if (m_dof_pass) {
    m_dof_pass->dropFramebuffers();
  }
  if (m_volumetric_fog_pass) {
    m_volumetric_fog_pass->dropFramebuffers();
  }
  if (m_sdfgi_cascade_pass) {
    m_sdfgi_cascade_pass->dropFramebuffers();
  }
  if (m_transient_pool) {
    m_transient_pool->onResize(/*wait_idle_done=*/true);
  }
  if (m_custom_pass_runtime) {
    m_custom_pass_runtime->onResize(/*wait_idle_done=*/true);
  }
  m_offscreen->resize(width, height);
  if (isVulkanBackend()) {
    if (auto* vk_target =
            static_cast<vulkan_backend::VulkanOffscreenTarget*>(m_offscreen.get())) {
      vk_target->setActiveBufferIndex(0);
    }
    if (m_ssao_pass) {
      m_ssao_pass->resize(width, height);
    }
    if (m_dof_pass) {
      m_dof_pass->resize(width, height);
    }
    if (m_gpu_driven_renderer) {
      m_gpu_driven_renderer->resizeHiZ(width, height);
    }
    if (m_deferred_path) {
      m_deferred_path->resize(width, height);
    }
  }
  if (m_overlay_system) {
    m_overlay_system->resize(width, height);
  }
  markViewportRenderDirty();
  m_force_viewport_render = true;
}

void RenderSystem::flushOffscreenResizeToTarget(uint32_t target_width,
                                                uint32_t target_height) {
  if (!m_offscreen || target_width == 0 || target_height == 0) {
    return;
  }
  const rhi::Extent2D current = m_offscreen->extent();
  if (current.width == target_width && current.height == target_height) {
    return;
  }
  if (m_viewport_layout_source != nullptr &&
      static_cast<SlintSystem*>(m_viewport_layout_source)
          ->shouldDeferHeavyFrameWork()) {
    return;
  }
  m_deferred_rt_width = target_width;
  m_deferred_rt_height = target_height;
  m_deferred_rt_stable_frames = 1u;
  applyDeferredOffscreenResize();
}

bool RenderSystem::readbackOffscreenRgba(eastl::vector<uint8_t>& out_rgba,
                                         uint32_t& out_width,
                                         uint32_t& out_height) {
  out_rgba.clear();
  out_width = 0;
  out_height = 0;
  if (!isVulkanBackend() || !m_offscreen || !vkBackend(this)) {
    return false;
  }
  VulkanContext* context = vkCtx(this);
  VulkanAllocator* allocator = vkAlloc(this);
  if (context == nullptr || allocator == nullptr) {
    return false;
  }
  const rhi::Extent2D extent = m_offscreen->extent();
  if (extent.width == 0 || extent.height == 0) {
    return false;
  }
  const VkDeviceSize bytes =
      static_cast<VkDeviceSize>(extent.width) * extent.height * 4u;
  if (!m_play_frame_staging || m_play_frame_staging_w != extent.width ||
      m_play_frame_staging_h != extent.height) {
    if (m_play_frame_staging) {
      m_play_frame_staging->destroy();
    } else {
      m_play_frame_staging = eastl::make_unique<VulkanBuffer>();
    }
    m_play_frame_staging->create(allocator, bytes,
                                 VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 VMA_MEMORY_USAGE_GPU_TO_CPU);
    m_play_frame_staging_w = extent.width;
    m_play_frame_staging_h = extent.height;
  }

  VkCommandBuffer command_buffer = context->beginImmediateCommands();
  vulkan_backend::VulkanCommandList command_list;
  command_list.bind(context, command_buffer);
  m_offscreen->transitionToCopySource(command_list);
  OffscreenRenderTarget* native = vkOffscreenRt(this);
  if (native == nullptr) {
    context->endImmediateCommands(command_buffer);
    return false;
  }
  VkBufferImageCopy copy_region{};
  copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  copy_region.imageSubresource.mipLevel = 0;
  copy_region.imageSubresource.baseArrayLayer = 0;
  copy_region.imageSubresource.layerCount = 1;
  copy_region.imageExtent = {extent.width, extent.height, 1};
  vkCmdCopyImageToBuffer(command_buffer, native->getImage(),
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         m_play_frame_staging->getBuffer(), 1, &copy_region);
  m_offscreen->transitionToShaderRead(command_list);
  context->endImmediateCommands(command_buffer);

  vmaInvalidateAllocation(allocator->getAllocator(),
                          m_play_frame_staging->getAllocation(), 0, bytes);
  void* mapped = nullptr;
  if (vmaMapMemory(allocator->getAllocator(),
                   m_play_frame_staging->getAllocation(),
                   &mapped) != VK_SUCCESS ||
      mapped == nullptr) {
    return false;
  }
  out_rgba.resize(static_cast<size_t>(bytes));
  std::memcpy(out_rgba.data(), mapped, static_cast<size_t>(bytes));
  vmaUnmapMemory(allocator->getAllocator(),
                 m_play_frame_staging->getAllocation());
  out_width = extent.width;
  out_height = extent.height;
  return true;
}

void RenderSystem::shutdown() {
  if (!m_backend) {
    return;
  }

  if (m_texture_loader) {
    m_texture_loader->stopAndWaitCpu();
  }

  if (isVulkanBackend()) {
    vkDeviceWaitIdle(vkCtx(this)->getDevice());
    for (uint32_t i = 0; i < VulkanSync::k_max_frames_in_flight; ++i) {
      m_viewport_graphs[i].reset();
    }
    resetZeroCopyPresentState();
    if (m_play_frame_staging) {
      m_play_frame_staging->destroy();
      m_play_frame_staging.reset();
    }
    m_play_frame_staging_w = 0;
    m_play_frame_staging_h = 0;
  }

  if (m_texture_loader) {
    m_texture_loader->shutdown();
    m_texture_loader.reset();
  }

  if (m_renderdoc_capture) {
    m_renderdoc_capture->shutdown();
    m_renderdoc_capture.reset();
  }

  m_fallback_texture = nullptr;

  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->shutdown();
    m_gpu_driven_renderer.reset();
  }

  if (m_ssao_pass) {
    m_ssao_pass->shutdown();
    m_ssao_pass.reset();
  }

  if (m_volumetric_fog_pass) {
    m_volumetric_fog_pass->shutdown();
    m_volumetric_fog_pass.reset();
  }

  if (m_dof_pass) {
    m_dof_pass->shutdown();
    m_dof_pass.reset();
  }

  if (m_deferred_path) {
    m_deferred_path->shutdown();
    m_deferred_path.reset();
  }

  if (m_sdfgi_cascade_pass) {
    m_sdfgi_cascade_pass->shutdown();
    m_sdfgi_cascade_pass.reset();
  }

  if (m_forward_path) {
    m_forward_path->shutdown();
    m_forward_path.reset();
  }

  if (m_mesh_shadows) {
    m_mesh_shadows->shutdown();
    m_mesh_shadows.reset();
  }

  clearOpaqueMeshDraws();
  clearTransparentMeshDraws();
  clearGpuDrivenDraws();
  clearGpuMeshes();
  m_inspector_material.reset();
  m_fallback_texture = nullptr;

  if (m_offscreen) {
    if (auto* vk_target =
            static_cast<vulkan_backend::VulkanOffscreenTarget*>(m_offscreen.get())) {
      vk_target->shutdown();
    }
    m_offscreen.reset();
  }

  shutdownCameraPreviewResources();

  if (m_overlay_system) {
    m_overlay_system->shutdown();
    m_overlay_system.reset();
  }

  if (m_mesh_pipeline) {
    m_mesh_pipeline->shutdown();
    m_mesh_pipeline.reset();
  }

  if (m_transparent_pipeline) {
    m_transparent_pipeline->shutdown();
    m_transparent_pipeline.reset();
  }

  if (m_shadow_pipeline) {
    m_shadow_pipeline->shutdown();
    m_shadow_pipeline.reset();
  }

  if (m_skinned_mesh_pipeline) {
    m_skinned_mesh_pipeline->shutdown();
    m_skinned_mesh_pipeline.reset();
  }
  if (m_skinned_transparent_pipeline) {
    m_skinned_transparent_pipeline->shutdown();
    m_skinned_transparent_pipeline.reset();
  }
  if (m_skinned_shadow_pipeline) {
    m_skinned_shadow_pipeline->shutdown();
    m_skinned_shadow_pipeline.reset();
  }

  if (m_shadow_map) {
    m_shadow_map->shutdown();
    m_shadow_map.reset();
  }

  setEditorViewportCamera(nullptr);
  m_current_render_view = {};

  if (m_fg_executor) {
    m_fg_executor->shutdown();
    m_fg_executor.reset();
  }
  m_prev_frame_graphics_timeline = 0u;
  m_fg_live_snapshot_store.setCaptureEnabled(false);
  m_fg_live_snapshot_store.clear();
  if (m_render_graph_hot_reload) {
    m_render_graph_hot_reload->stopWatching();
    m_render_graph_hot_reload.reset();
  }
  m_active_render_graph_path.clear();
  m_active_render_graph_in_memory = false;
  if (m_custom_pass_runtime) {
    m_custom_pass_runtime->shutdown();
    m_custom_pass_runtime.reset();
  }
  if (m_transient_pool) {
    m_transient_pool->shutdown();
    m_transient_pool.reset();
  }
  m_backend.reset();
  m_viewport_bridge = nullptr;
  m_viewport_sink = nullptr;

  m_window_system = nullptr;
  m_asset_manager = nullptr;
  m_current_frame = 0;
}

void RenderSystem::requestSceneCameraFocus() {
  if (m_editor_viewport_camera != nullptr) {
    m_editor_viewport_camera->requestSceneFocus();
    m_pending_scene_camera_focus = false;
    m_refocus_when_mesh_draws_ready = false;
    return;
  }
  m_pending_scene_camera_focus = true;
  m_refocus_when_mesh_draws_ready = true;
}

void RenderSystem::invalidateGpuDrivenOcclusion() {
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->invalidateSceneOcclusion();
  }
}

bool RenderSystem::setActiveRenderGraphAsset(const eastl::string& path) {
  if (!m_render_graph_hot_reload) {
    return false;
  }
  if (path.empty()) {
    clearActiveRenderGraphAsset();
    return true;
  }
  if (m_fg_node_registry.size() == 0u) {
    m_fg_node_registry = FrameGraphNodeRegistry::createDefault();
  }
  RenderGraphBuildInputs val_inputs{};
  if (m_offscreen) {
    const rhi::Extent2D ext = m_offscreen->extent();
    val_inputs.width = ext.width > 0u ? ext.width : 1u;
    val_inputs.height = ext.height > 0u ? ext.height : 1u;
  }
  val_inputs.custom_pass_runtime = m_custom_pass_runtime.get();
  val_inputs.use_transient_for_missing_externals = true;
  const FrameGraphCompileOptions compile_opts{
      isVulkanBackend() && vkCtx(this) && vkCtx(this)->hasDedicatedComputeQueue(),
      !parallelRecordingDisabled()};
  const bool ok = m_render_graph_hot_reload->watchFile(
      pathFromUtf8(std::string_view(path.data(), path.size())),
      m_fg_node_registry, val_inputs, compile_opts);
  // Keep the path armed so subsequent edits recover even if the initial file
  // had syntax/validation errors.
  m_active_render_graph_path = path;
  m_active_render_graph_in_memory = false;
  m_last_logged_rg_fallback_count = 0u;
  if (!ok && !m_render_graph_hot_reload->lastDiagnostics().empty()) {
    m_last_logged_rg_fallback_count =
        m_render_graph_hot_reload->fallbackCount();
    LOG_WARN("[RenderSystem] failed to load render graph '{}': {}",
             path.c_str(),
             m_render_graph_hot_reload->lastDiagnostics()[0].message.c_str());
  }
  requestViewportRedraw();
  return ok;
}

bool RenderSystem::setActiveRenderGraphAssetFromText(
    const eastl::string& text, const eastl::string& base_dir) {
  if (!m_render_graph_hot_reload) {
    return false;
  }
  if (m_fg_node_registry.size() == 0u) {
    m_fg_node_registry = FrameGraphNodeRegistry::createDefault();
  }
  RenderGraphBuildInputs val_inputs{};
  if (m_offscreen) {
    const rhi::Extent2D ext = m_offscreen->extent();
    val_inputs.width = ext.width > 0u ? ext.width : 1u;
    val_inputs.height = ext.height > 0u ? ext.height : 1u;
  }
  val_inputs.custom_pass_runtime = m_custom_pass_runtime.get();
  val_inputs.use_transient_for_missing_externals = true;
  const FrameGraphCompileOptions compile_opts{
      isVulkanBackend() && vkCtx(this) && vkCtx(this)->hasDedicatedComputeQueue(),
      !parallelRecordingDisabled()};
  std::filesystem::path base_path;
  if (!base_dir.empty()) {
    base_path =
        pathFromUtf8(std::string_view(base_dir.data(), base_dir.size()));
  }
  const bool ok = m_render_graph_hot_reload->loadFromTextWithBaseDir(
      std::string_view(text.data(), text.size()), base_path,
      m_fg_node_registry, val_inputs, compile_opts);
  m_active_render_graph_path.clear();
  m_active_render_graph_in_memory = m_render_graph_hot_reload->hasActiveAsset();
  m_last_logged_rg_fallback_count = 0u;
  if (!ok && !m_render_graph_hot_reload->lastDiagnostics().empty()) {
    m_last_logged_rg_fallback_count =
        m_render_graph_hot_reload->fallbackCount();
    LOG_WARN("[RenderSystem] failed to apply in-memory render graph: {}",
             m_render_graph_hot_reload->lastDiagnostics()[0].message.c_str());
  }
  requestViewportRedraw();
  return ok;
}

MainRenderGraphConfig RenderSystem::currentViewportGraphConfig() const {
  if (m_has_last_viewport_graph_config) {
    return m_last_viewport_graph_config;
  }
  MainRenderGraphConfig cfg{};
  cfg.use_deferred = viewportUsesDeferredPath();
  if (m_offscreen) {
    const rhi::Extent2D ext = m_offscreen->extent();
    cfg.width = ext.width > 0u ? ext.width : 1280u;
    cfg.height = ext.height > 0u ? ext.height : 720u;
  } else {
    cfg.width = 1280u;
    cfg.height = 720u;
  }
  return cfg;
}

void RenderSystem::clearActiveRenderGraphAsset() {
  m_active_render_graph_path.clear();
  m_active_render_graph_in_memory = false;
  m_last_logged_rg_fallback_count = 0u;
  if (m_render_graph_hot_reload) {
    m_render_graph_hot_reload->reset();
  }
  if (m_custom_pass_runtime) {
    m_custom_pass_runtime->commitPreparedPasses(0u);
  }
  requestViewportRedraw();
}

void RenderSystem::notifyActiveSceneChanged() {
  if (m_overlay_system) {
    m_overlay_system->hybridPick().cancelInFlight();
    m_overlay_system->pickInstancesMutable().clear();
    m_overlay_system->markPickInstancesDirty();
  }
  invalidateMeshDrawListSync();
  requestViewportRedraw();
  requestSceneCameraFocus();
  if (m_volumetric_fog_pass) {
    m_volumetric_fog_pass->invalidateHistory();
  }
  if (m_sdfgi_cascade_pass) {
    m_sdfgi_cascade_pass->invalidateScene();
  }
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->invalidateSceneOcclusion();
  }
  if (m_viewport_layout_source != nullptr) {
    static_cast<SlintSystem*>(m_viewport_layout_source)
        ->forceNextViewportImageBind();
  }
}

bool RenderSystem::pumpTextureLoader() {
  if (!m_texture_loader) {
    return false;
  }
  m_texture_loader->tick();
  if (!m_texture_loader->consumeResidencyChanged()) {
    return false;
  }
  bumpGpuDrivenDrawGeneration();
  m_defer_viewport_for_texture_residency = true;
  m_mesh_draw_textures_dirty = true;
  // Bust packed identity so Editor scene_static rehashes bindless indices.
  // Avoid full HiZ invalidate — residency churn would otherwise drop survivors
  // to clear-color gray for a frame (and more under CPU present).
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->invalidatePackedIdentity();
  }
  return true;
}

bool RenderSystem::canReuseMeshDrawList(const SceneInstance* scene,
                                        uint64_t scene_generation,
                                        bool gpu_meshes_uploaded,
                                        bool world_matrices_dirty,
                                        bool pose_overlay,
                                        bool placement_preview) const {
  (void)pose_overlay;
  if (!m_mesh_draw_list_synced || gpu_meshes_uploaded || world_matrices_dirty) {
    return false;
  }
  if (scene != m_synced_scene_instance ||
      scene_generation != m_synced_scene_generation) {
    return false;
  }
  if (placement_preview || m_synced_had_preview) {
    return false;
  }
  return true;
}

bool RenderSystem::canReuseMeshDrawListTopology(
    const SceneInstance* scene, uint64_t mesh_topology_generation,
    bool gpu_meshes_uploaded, bool world_matrices_dirty, bool pose_overlay,
    uint64_t pose_overlay_generation, bool placement_preview) const {
  (void)pose_overlay_generation;
  if (!m_mesh_draw_list_synced || gpu_meshes_uploaded || world_matrices_dirty) {
    return false;
  }
  if (scene != m_synced_scene_instance ||
      mesh_topology_generation != m_synced_mesh_topology_generation) {
    return false;
  }
  if (placement_preview || m_synced_had_preview) {
    return false;
  }
  // Leaving overlay mode must rebuild so overlaid draws revert to authored
  // poses. Entering or updating a non-empty overlay is patched incrementally
  // by syncSceneToRender().
  if (!pose_overlay && m_synced_had_pose_overlay) {
    return false;
  }
  return true;
}

void RenderSystem::recordMeshDrawListSync(SceneInstance* scene,
                                          uint64_t scene_generation,
                                          bool pose_overlay,
                                          bool placement_preview) {
  recordMeshDrawListSync(scene, scene_generation,
                         scene != nullptr ? scene->meshTopologyGeneration() : 0u,
                         pose_overlay, 0u, placement_preview, nullptr);
}

void RenderSystem::recordMeshDrawListSync(
    SceneInstance* scene, uint64_t scene_generation,
    uint64_t mesh_topology_generation, bool pose_overlay,
    uint64_t pose_overlay_generation, bool placement_preview,
    const PlaySessionController* pose_overlay_session) {
  m_mesh_draw_list_synced = true;
  m_synced_scene_instance = scene;
  m_synced_scene_generation = scene_generation;
  m_synced_mesh_topology_generation = mesh_topology_generation;
  m_synced_pose_overlay_session =
      pose_overlay ? pose_overlay_session : nullptr;
  m_synced_had_pose_overlay = pose_overlay;
  m_synced_pose_overlay_generation = pose_overlay ? pose_overlay_generation : 0u;
  m_synced_had_preview = placement_preview;
  ++m_mesh_draw_list_rebuild_count;
  m_mesh_draw_textures_dirty = true;
}

void RenderSystem::recordSyncedPoseOverlay(
    const PlaySessionController* pose_overlay_session, bool pose_overlay,
    uint64_t pose_overlay_generation) {
  m_synced_pose_overlay_session =
      pose_overlay ? pose_overlay_session : nullptr;
  m_synced_had_pose_overlay = pose_overlay;
  m_synced_pose_overlay_generation = pose_overlay ? pose_overlay_generation : 0u;
}

void RenderSystem::invalidateMeshDrawListSync() {
  m_mesh_draw_list_synced = false;
  m_synced_scene_instance = nullptr;
  m_synced_mesh_topology_generation = 0;
  m_synced_pose_overlay_session = nullptr;
  m_synced_had_pose_overlay = false;
  m_synced_pose_overlay_generation = 0;
  m_synced_had_preview = false;
}

void RenderSystem::refreshMeshDrawTextures() {
  VulkanTexture* fallback = m_fallback_texture;
  uint32_t albedo_assets = 0;
  uint32_t albedo_bound = 0;
  uint32_t chocomel_miss = 0;
  auto resolve_slot =
      [&](const eastl::shared_ptr<Texture2DAsset>& asset, VulkanTexture*& slot,
          bool is_albedo) -> bool {
        if (!asset) {
          return false;
        }
        if (is_albedo) {
          ++albedo_assets;
        }
        VulkanTexture* uploaded = ensureTextureUploaded(asset.get());
        // Never demote a resident draw pointer back to fallback while decode is
        // still pending — that re-flashes slot-0 / baseColorFactor mid-stream.
        VulkanTexture* next = uploaded;
        if (next == nullptr) {
          if (slot != nullptr && slot != fallback) {
            next = slot;
          } else {
            next = fallback;
          }
        }
        if (is_albedo) {
          if (next != nullptr && next != fallback) {
            ++albedo_bound;
          } else {
            const eastl::string& key = asset->getVirtualPath();
            if (key.find("chocomel") != eastl::string::npos ||
                key.find("Chocomel") != eastl::string::npos) {
              ++chocomel_miss;
            }
          }
        }
        if (next != slot) {
          slot = next;
          return true;
        }
        return false;
      };
  const bool changed = m_draw_table.refreshTextures(
      [&](const eastl::shared_ptr<MaterialAsset>& material,
          RenderDrawTextures& tex) {
        bool row_changed = false;
        row_changed |= resolve_slot(material->getBaseColorTextureAsset(),
                                    tex.base_color, true);
        row_changed |=
            resolve_slot(material->getMetallicRoughnessTextureAsset(),
                         tex.metallic_roughness, false);
        row_changed |= resolve_slot(material->getNormalTextureAsset(),
                                    tex.normal, false);
        row_changed |= resolve_slot(material->getOcclusionTextureAsset(),
                                    tex.occlusion, false);
        return row_changed;
      });
  if (changed) {
    ++m_texture_residency_generation;
    bumpGpuDrivenDrawGeneration();
    if (m_gpu_driven_renderer) {
      m_gpu_driven_renderer->invalidatePackedIdentity();
    }
  }
  static uint32_t s_refresh_log = 0;
  if ((++s_refresh_log % 60u) == 1u) {
    LOG_INFO(
        "[RenderSystem] draw textures albedo_assets={} bound={} "
        "chocomel_miss={} opaque={} gpu_driven={} changed={}",
        albedo_assets, albedo_bound, chocomel_miss,
        static_cast<uint32_t>(m_draw_table.opaqueCount()),
        static_cast<uint32_t>(m_draw_table.gpuDrivenCount()), changed ? 1 : 0);
  }
}

void RenderSystem::tick(float delta_time, uint32_t target_width,
                        uint32_t target_height) {
  pumpTextureLoader();
  if (g_runtime_global_context.m_mesh_loader) {
    if (g_runtime_global_context.m_mesh_loader->consumeResidencyChanged()) {
      requestViewportRedraw();
    }
  }
  if (!m_backend || !m_offscreen) {
    DebugDraw::endFrame(delta_time);
    return;
  }
  if (m_backend->type() == rhi::RenderBackendType::D3D12) {
    tickD3D12Skeleton(delta_time, target_width, target_height);
    DebugDraw::endFrame(delta_time);
    return;
  }
  tickVulkan(delta_time, target_width, target_height);
  DebugDraw::endFrame(delta_time);
}

void RenderSystem::setSdfgiSliceDebug(const SdfgiSliceDebugSettings& settings) {
  SdfgiSliceDebugSettings clamped = settings;
  clamped.cascade_index = clampSdfgiCascadeIndex(clamped.cascade_index);
  clamped.slice_position = clampSdfgiSlicePosition(clamped.slice_position);
  if (m_sdfgi_slice_debug != clamped) {
    m_sdfgi_slice_debug = clamped;
    requestViewportRedraw();
  }
}

void RenderSystem::onEvent(Event& event) {
  if (event.getEventType() == EventType::KeyPressed) {
    auto& key_event = static_cast<KeyPressedEvent&>(event);
    if (!key_event.isRepeat()) {
      const SDL_Keycode key = key_event.getKeyCode();
      if (m_renderdoc_capture && m_renderdoc_capture->isAttached() &&
          key == SDLK_F11) {
        m_renderdoc_capture->triggerCapture();
      } else if (key == SDLK_F9) {
        SdfgiSliceDebugSettings next = m_sdfgi_slice_debug;
        next.enabled = !next.enabled;
        setSdfgiSliceDebug(next);
        LOG_INFO(
            "[SdfgiCascade] slice debug: enabled={} cascade={} axis={} "
            "pos={:.2f} mode={}",
            next.enabled ? "on" : "off", next.cascade_index,
            sdfgiSliceAxisName(next.axis), next.slice_position,
            sdfgiSliceModeName(next.mode));
        event.handled = true;
        return;
      } else if (m_sdfgi_slice_debug.enabled &&
                 (key == SDLK_F10 || key == SDLK_F8 ||
                  key == SDLK_LEFTBRACKET || key == SDLK_RIGHTBRACKET ||
                  key == SDLK_BACKSLASH)) {
        SdfgiSliceDebugSettings next = m_sdfgi_slice_debug;
        if (key == SDLK_F10) {
          next.cascade_index = (next.cascade_index + 1u) % k_sdfgi_cascade_count;
        } else if (key == SDLK_F8) {
          next.mode = static_cast<SdfgiSliceVisualMode>(
              (static_cast<uint32_t>(next.mode) + 1u) % 4u);
        } else if (key == SDLK_LEFTBRACKET) {
          next.slice_position =
              clampSdfgiSlicePosition(next.slice_position - 1.0f / 16.0f);
        } else if (key == SDLK_RIGHTBRACKET) {
          next.slice_position =
              clampSdfgiSlicePosition(next.slice_position + 1.0f / 16.0f);
        } else if (key == SDLK_BACKSLASH) {
          next.axis = static_cast<SdfgiSliceAxis>(
              (static_cast<uint32_t>(next.axis) + 1u) % 3u);
        }
        setSdfgiSliceDebug(next);
        LOG_INFO(
            "[SdfgiCascade] slice debug: enabled=on cascade={} axis={} "
            "pos={:.2f} mode={}",
            next.cascade_index, sdfgiSliceAxisName(next.axis),
            next.slice_position, sdfgiSliceModeName(next.mode));
        event.handled = true;
        return;
      }
    }
  }

  const bool overlays =
      editorOverlaysEnabled(g_runtime_global_context.hostMode());
  const bool authorship =
      playerAuthorshipInputEnabled(g_runtime_global_context.hostMode());

  if (overlays && m_overlay_system && m_editor_viewport_camera) {
    auto& transform_ctrl = m_overlay_system->transform_gizmo().controller();
    auto& camera_ctrl = m_overlay_system->camera_gizmo().controller();
    const bool scene_gizmos = m_overlay_system->sceneGizmosVisible();
    const EventType type = event.getEventType();
    const bool mouse_event =
        type == EventType::MouseMoved || type == EventType::MouseButtonPressed ||
        type == EventType::MouseButtonReleased;
    if (scene_gizmos || transform_ctrl.isDragging() || !mouse_event) {
      transform_ctrl.onEvent(event, *m_editor_viewport_camera);
      if (event.handled) {
        return;
      }
    }
    if (scene_gizmos || camera_ctrl.isDragging()) {
      camera_ctrl.onEvent(event, *m_editor_viewport_camera);
      if (event.handled) {
        return;
      }
    }
  }

  if (overlays && m_overlay_system && m_editor_viewport_camera &&
      event.getEventType() == EventType::MouseMoved && !event.handled) {
    auto& mouse_event = static_cast<MouseMovedEvent&>(event);
    const RenderView render_view = m_editor_viewport_camera->currentRenderView();
    {
      auto& gizmo_ctrl = m_overlay_system->transform_gizmo().controller();
      const Vec2 pos(mouse_event.getX(), mouse_event.getY());
      bool hover_changed = false;
      if (m_overlay_system->sceneGizmosVisible() &&
          gizmo_ctrl.getMode() != TransformGizmoMode::none &&
          !gizmo_ctrl.isDragging()) {
        if (isWindowPositionInViewport(pos, render_view.viewport)) {
          hover_changed = gizmo_ctrl.updateHoverFromPointer(pos, render_view);
        } else if (gizmo_ctrl.hasHover()) {
          gizmo_ctrl.clearHover();
          hover_changed = true;
        }
      } else if (gizmo_ctrl.hasHover()) {
        gizmo_ctrl.clearHover();
        hover_changed = true;
      }
      if (hover_changed) {
        requestViewportRedraw();
      }
    }
    {
      auto& nav_gizmo = m_overlay_system->navigate_gizmo();
      const Vec2 pos(mouse_event.getX(), mouse_event.getY());
      bool nav_hover_changed = false;
      if (isWindowPositionInViewport(pos, render_view.viewport)) {
        nav_hover_changed = nav_gizmo.updateHoverFromPointer(pos, render_view);
      } else if (nav_gizmo.hasHover()) {
        nav_gizmo.clearHover();
        nav_hover_changed = true;
      }
      if (nav_hover_changed) {
        requestViewportRedraw();
      }
    }
  }

  if (overlays && m_overlay_system && m_editor_viewport_camera &&
      event.getEventType() == EventType::MouseButtonPressed) {
    auto& mouse_event = static_cast<MouseButtonPressedEvent&>(event);
    if (mouse_event.getMouseButton() == SDL_BUTTON_LEFT &&
        mouse_event.hasMousePosition()) {
      const Vec2 click_pos(mouse_event.getX(), mouse_event.getY());
      if (m_overlay_system->navigate_gizmo().tryHandleMouseClick(
              click_pos, *m_editor_viewport_camera)) {
        event.handled = true;
        return;
      }
      const RenderView render_view = m_editor_viewport_camera->currentRenderView();
      if (m_overlay_system->tryHandleCameraOrLightGizmoClick(click_pos,
                                                             render_view)) {
        event.handled = true;
        return;
      }
    }
  }

  if (authorship && !event.handled && m_editor_viewport_camera &&
      event.getEventType() == EventType::MouseButtonPressed) {
    auto& mouse_event = static_cast<MouseButtonPressedEvent&>(event);
    const RenderView render_view = m_editor_viewport_camera->currentRenderView();
    if (mouse_event.hasMousePosition() &&
        isViewportPickInputPoint(render_view, mouse_event.getX(),
                                 mouse_event.getY()) &&
        g_runtime_global_context.m_viewport_pick) {
      if (mouse_event.getMouseButton() == SDL_BUTTON_RIGHT ||
          mouse_event.getMouseButton() == SDL_BUTTON_MIDDLE) {
        g_runtime_global_context.m_viewport_pick->onCameraInteractionStarted();
      }
    }
  }

  if (authorship && !event.handled && m_editor_viewport_camera &&
      event.getEventType() == EventType::MouseMoved) {
    auto& mouse_event = static_cast<MouseMovedEvent&>(event);
    const RenderView render_view = m_editor_viewport_camera->currentRenderView();
    if (g_runtime_global_context.m_viewport_pick &&
        isViewportPickInputPoint(render_view, mouse_event.getX(),
                                 mouse_event.getY())) {
      g_runtime_global_context.m_viewport_pick->onViewportPointerMoved(
          mouse_event.getX(), mouse_event.getY());
    }
  }

  if (authorship && !event.handled && m_editor_viewport_camera &&
      event.getEventType() == EventType::MouseButtonPressed) {
    auto& mouse_event = static_cast<MouseButtonPressedEvent&>(event);
    const RenderView render_view = m_editor_viewport_camera->currentRenderView();
    if (mouse_event.getMouseButton() == SDL_BUTTON_RIGHT &&
        mouse_event.hasMousePosition() &&
        isViewportPickInputPoint(render_view, mouse_event.getX(),
                                 mouse_event.getY()) &&
        g_runtime_global_context.m_viewport_pick) {
      const uint16_t modifiers =
          static_cast<uint16_t>(SDL_GetModState() & 0xFFFFu);
      if (keyModifiersCtrl(modifiers)) {
        g_runtime_global_context.m_viewport_pick->onPiercingMenuRequest(
            mouse_event.getX(), mouse_event.getY(), modifiers);
        event.handled = true;
        return;
      }
    }
  }

  if (authorship && !event.handled && m_editor_viewport_camera &&
      event.getEventType() == EventType::MouseButtonPressed) {
    auto& mouse_event = static_cast<MouseButtonPressedEvent&>(event);
    const RenderView render_view = m_editor_viewport_camera->currentRenderView();
    if (mouse_event.getMouseButton() == SDL_BUTTON_LEFT &&
        mouse_event.hasMousePosition() &&
        isViewportPickInputPoint(render_view, mouse_event.getX(),
                                 mouse_event.getY()) &&
        g_runtime_global_context.m_viewport_pick) {
      g_runtime_global_context.m_viewport_pick->onViewportLeftPressed(
          mouse_event.getX(), mouse_event.getY());
    }
  }

  if (authorship && !event.handled && m_editor_viewport_camera &&
      event.getEventType() == EventType::MouseButtonReleased) {
    auto& mouse_event = static_cast<MouseButtonReleasedEvent&>(event);
    const RenderView render_view = m_editor_viewport_camera->currentRenderView();
    if (mouse_event.getMouseButton() == SDL_BUTTON_LEFT &&
        mouse_event.hasMousePosition() &&
        g_runtime_global_context.m_viewport_pick) {
      const uint16_t modifiers =
          static_cast<uint16_t>(SDL_GetModState() & 0xFFFFu);
      if (isViewportPickInputPoint(render_view, mouse_event.getX(),
                                   mouse_event.getY())) {
        g_runtime_global_context.m_viewport_pick->onViewportLeftReleased(
            mouse_event.getX(), mouse_event.getY(), modifiers);
        event.handled = true;
        return;
      }
    }
  }

  if (overlays && m_editor_viewport_camera && !isTranslateModalSessionActive() &&
      !event.handled && event.getEventType() == EventType::KeyPressed) {
    auto& key_event = static_cast<KeyPressedEvent&>(event);
    if (!key_event.isRepeat()) {
      const bool align_view = isAlignViewToCameraShortcut(key_event);
      const bool align_camera = isAlignCameraToViewShortcut(key_event);
      if (align_view || align_camera) {
        SceneInstance* scene =
            g_runtime_global_context.m_scene_system != nullptr
                ? g_runtime_global_context.m_scene_system->getActiveInstance()
                : nullptr;
        eastl::vector<EntityId> selected_ids;
        if (g_runtime_global_context.m_editor_selection) {
          selected_ids =
              g_runtime_global_context.m_editor_selection->getSelectedIds();
        }
        bool applied = false;
        const eastl::span<const EntityId> selection_span(
            selected_ids.data(), selected_ids.size());
        if (align_camera) {
          applied =
              alignCameraToView(scene, *m_editor_viewport_camera, selection_span);
        } else if (align_view && scene != nullptr) {
          applied =
              alignViewToCamera(*m_editor_viewport_camera, *scene, selection_span);
        }
        if (applied) {
          requestViewportRedraw();
          if (g_runtime_global_context.m_slint_system) {
            g_runtime_global_context.m_slint_system->syncInspectorFromSelection();
          }
          event.handled = true;
          return;
        }
      }
    }
  }

  if (authorship && m_editor_viewport_camera) {
    m_editor_viewport_camera->onEvent(event);
  }
}

EntityId RenderSystem::pickEntityAtWindowPosition(const float window_x,
                                                  const float window_y) {
  if (!m_overlay_system || !m_editor_viewport_camera) {
    return k_invalid_entity_id;
  }
  if (!g_runtime_global_context.m_scene_system) {
    return k_invalid_entity_id;
  }
  SceneInstance* scene = g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return k_invalid_entity_id;
  }
  const RenderView render_view = m_editor_viewport_camera->currentRenderView();
  return m_overlay_system->pickAtWindowPosition(window_x, window_y, render_view,
                                                *scene, *this);
}

eastl::vector<EntityId> RenderSystem::pickAllEntitiesAtWindowPosition(
    const float window_x, const float window_y) {
  eastl::vector<EntityId> hits;
  if (!m_overlay_system || !m_editor_viewport_camera) {
    return hits;
  }
  if (!g_runtime_global_context.m_scene_system) {
    return hits;
  }
  SceneInstance* scene = g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return hits;
  }
  const RenderView render_view = m_editor_viewport_camera->currentRenderView();
  return m_overlay_system->pickAllAtWindowPosition(window_x, window_y,
                                                   render_view, *scene, *this);
}

void RenderSystem::requestViewportRedraw() {
  markViewportRenderDirty();
  m_force_viewport_render = true;
}

void RenderSystem::setTransformGizmoMode(const TransformGizmoMode mode) {
  if (m_overlay_system) {
    m_overlay_system->transform_gizmo().controller().setMode(mode);
    requestViewportRedraw();
    if (g_runtime_global_context.m_slint_system) {
      g_runtime_global_context.m_slint_system->syncTransformToolbarFromEngine();
    }
  }
}

TransformGizmoMode RenderSystem::getTransformGizmoMode() const {
  if (m_overlay_system) {
    return m_overlay_system->transform_gizmo().controller().getMode();
  }
  return TransformGizmoMode::none;
}

void RenderSystem::toggleTransformGizmoSpace() {
  if (m_overlay_system) {
    m_overlay_system->transform_gizmo().controller().toggleSpace();
    requestViewportRedraw();
  }
}

bool RenderSystem::isTransformGizmoSpaceGlobal() const {
  if (m_overlay_system) {
    return m_overlay_system->transform_gizmo().controller().getSpace() ==
           GizmoSpace::global;
  }
  return true;
}

bool RenderSystem::isTransformGizmoDragging() const {
  if (m_overlay_system) {
    return m_overlay_system->transform_gizmo().controller().isDragging();
  }
  return false;
}

bool RenderSystem::isTranslateModalSessionActive() const {
  if (m_overlay_system) {
    return m_overlay_system->transform_gizmo()
        .controller()
        .isTranslateModalSessionActive();
  }
  return false;
}

bool RenderSystem::areSceneGizmosVisible() const {
  if (m_overlay_system) {
    return m_overlay_system->sceneGizmosVisible();
  }
  return true;
}

void RenderSystem::toggleSceneGizmosVisible() {
  if (!m_overlay_system) {
    return;
  }
  m_overlay_system->setSceneGizmosVisible(!m_overlay_system->sceneGizmosVisible());
  requestViewportRedraw();
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->syncTransformToolbarFromEngine();
  }
}

bool RenderSystem::areCollisionGizmosVisible() const {
  if (m_overlay_system) {
    return m_overlay_system->collisionGizmosVisible();
  }
  return false;
}

void RenderSystem::toggleCollisionGizmosVisible() {
  if (!m_overlay_system) {
    return;
  }
  m_overlay_system->setCollisionGizmosVisible(
      !m_overlay_system->collisionGizmosVisible());
  requestViewportRedraw();
  if (g_runtime_global_context.m_slint_system) {
    g_runtime_global_context.m_slint_system->syncTransformToolbarFromEngine();
  }
}

}  // namespace Blunder
