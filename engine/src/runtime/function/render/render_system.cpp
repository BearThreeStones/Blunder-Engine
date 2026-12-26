#include "runtime/function/render/render_system.h"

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
#include "runtime/function/scene/january_world_look.h"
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

namespace {

const uint64_t k_fence_wait_timeout_ns = 1000000000ULL;

constexpr uint32_t k_default_viewport_w = 1024;
constexpr uint32_t k_default_viewport_h = 720;
constexpr uint32_t k_smoke_texture_size = 64;
constexpr float k_shadow_ortho_half_extent = 14.0f;
constexpr float k_shadow_near_plane = 0.1f;
constexpr float k_shadow_far_plane = 60.0f;

GpuTimestampQueries* frameGpuQueries() {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  return timing != nullptr ? timing->gpuQueries() : nullptr;
}

#ifdef TRACY_ENABLE
TracyVkCtx frameTracyVk() {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  return timing != nullptr ? timing->tracyVk() : nullptr;
}
#endif

void publishFrameTimingCounts(const ForwardFrameState& frame_state,
                              uint32_t instance_count, uint32_t batch_count,
                              uint32_t draw_count) {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  if (timing == nullptr) {
    return;
  }
  uint32_t lights = 0;
  if (frame_state.lighting_scene != nullptr) {
    const SceneInstance& scene = *frame_state.lighting_scene;
    const float metres = sceneWorldUnitsPerMetre(scene);
    scene.forEachLight([&](EntityId id, const LightComponent& light) {
      if (!light.enabled || !scene.isActiveInHierarchy(id)) {
        return;
      }
      if (light.type != LightType::point && light.type != LightType::spot) {
        ++lights;
        return;
      }
      float range = light.range;
      if (metres > 0.0f && std::fabs(metres - 1.0f) > 1.0e-6f) {
        range *= metres;
      }
      const Vec3 pos = Vec3(scene.getWorldMatrix(id)[3]);
      if (punctualLightReachesCamera(pos, range, frame_state.camera_position)) {
        ++lights;
      }
    });
  }
  timing->setCounts(instance_count, lights, batch_count, draw_count);
  static int s_light_log = 0;
  if (s_light_log < 4 && instance_count > 10000u) {
    ++s_light_log;
    LOG_INFO("[Lights] hud={} instances={} batches={}", lights, instance_count,
             batch_count);
  }
}

void harvestReadyGpuTimestamps(VulkanSync* sync,
                               GpuDrivenRenderer* gpu_driven) {
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  if (timing == nullptr || sync == nullptr) {
    return;
  }
  for (uint32_t slot = 0; slot < VulkanSync::k_max_frames_in_flight; ++slot) {
    if (sync->slotReached(slot)) {
      timing->harvestGpuSlot(slot);
      if (gpu_driven != nullptr) {
        gpu_driven->harvestHudCounts(slot);
      }
    }
  }
}

void defaultOffscreenExtent(const RenderSystemInitInfo& info, uint32_t& width,
                            uint32_t& height) {
  if (info.window_system == nullptr) {
    const SceneStillExtent cap = captureStillExtent();
    width = cap.width;
    height = cap.height;
    return;
  }
  width = k_default_viewport_w;
  height = k_default_viewport_h;
}

bool viewportZeroCopyDisabled() {
  const char* env = std::getenv("BLUNDER_VIEWPORT_ZERO_COPY");
  return env != nullptr && (env[0] == '0' || env[0] == 'f' || env[0] == 'F');
}

bool viewportZeroCopyForced() {
  const char* env = std::getenv("BLUNDER_VIEWPORT_ZERO_COPY");
  return env != nullptr && env[0] == '1';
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

bool editorShadowsForcedOff() {
  const char* env = std::getenv("BLUNDER_EDITOR_SHADOWS");
  return env != nullptr && (env[0] == '0' || env[0] == 'f' || env[0] == 'F');
}

bool parallelRecordingDisabled() {
  const char* env = std::getenv("BLUNDER_DISABLE_PARALLEL_RECORDING");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
}

bool sdfgiCascadeForcedOn() {
  const char* env = std::getenv("BLUNDER_SDFGI_CASCADE");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
}

bool playFrameAabbRequested() {
  const char* env = std::getenv("BLUNDER_PLAY_FRAME_AABB");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
}

bool playUsesWorldAabbCamera() {
  // Windowed player presents the scene Main Camera. LOOKAT / world AABB is
  // the headless screenshot / frame-pack path only.
  if (!g_runtime_global_context.isHeadless()) {
    return false;
  }
  Vec3 unused_eye;
  Vec3 unused_target;
  if (parseLookatEnv(std::getenv("BLUNDER_PLAY_LOOKAT"), unused_eye,
                     unused_target)) {
    return false;
  }
  return playFrameAabbRequested() ||
         (g_runtime_global_context.hostMode() == EngineHostMode::Player);
}

bool editorOverlayAaEnabled() {
  const char* env = std::getenv("BLUNDER_EDITOR_OVERLAY_AA");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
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

float editorRenderScale() {
  // Player HUD fills the window; do not inherit the Editor's default 0.85
  // downscale (that left a letterboxed present and made resize/readback thrash).
  if (g_runtime_global_context.hostMode() == EngineHostMode::Player) {
    const char* env = std::getenv("BLUNDER_PLAYER_RENDER_SCALE");
    if (env == nullptr || env[0] == '\0') {
      return 1.0f;
    }
    const float scale = static_cast<float>(std::atof(env));
    return std::clamp(scale, 0.25f, 1.0f);
  }
  const char* env = std::getenv("BLUNDER_EDITOR_RENDER_SCALE");
  if (env == nullptr || env[0] == '\0') {
    return 0.85f;
  }
  const float scale = static_cast<float>(std::atof(env));
  return std::clamp(scale, 0.25f, 1.0f);
}

bool matricesNearlyEqual(const glm::mat4& a, const glm::mat4& b) {
  const float* pa = &a[0][0];
  const float* pb = &b[0][0];
  for (int i = 0; i < 16; ++i) {
    const float scale = std::max({1.0f, std::fabs(pa[i]), std::fabs(pb[i])});
    if (std::fabs(pa[i] - pb[i]) > 1e-4f * scale) {
      return false;
    }
  }
  return true;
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

vulkan_backend::VulkanRenderBackend* vkBackend(RenderSystem* self) {
  return static_cast<vulkan_backend::VulkanRenderBackend*>(
      self->getRenderBackend());
}

VulkanContext* vkCtx(RenderSystem* self) {
  return vkBackend(self)->nativeVulkanContext();
}

VulkanAllocator* vkAlloc(RenderSystem* self) {
  return vkBackend(self)->nativeAllocator();
}

VulkanSync* vkSync(RenderSystem* self) {
  return vkBackend(self)->nativeSync();
}

OffscreenRenderTarget* vkOffscreenRt(RenderSystem* self) {
  auto* target = static_cast<vulkan_backend::VulkanOffscreenTarget*>(
      self->getOffscreenTarget());
  return target ? target->nativeTarget() : nullptr;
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

void RenderSystem::initializeD3D12SkeletonPath(
    const RenderSystemInitInfo& info) {
  LOG_WARN(
      "[RenderSystem] D3D12 skeleton backend: scene pipelines are not "
      "implemented in P0");

  rhi::OffscreenTargetDesc offscreen_desc{};
  defaultOffscreenExtent(info, offscreen_desc.width, offscreen_desc.height);
  m_offscreen = m_backend->device().createOffscreenTarget(offscreen_desc);
  initializeTextureLoader();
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
  // Windowed Player HUD: borrowed VkImage bind + first shared present log OK, but
  // Skia never composites into PlayerHudWindow — client stays #383838 even with
  // #54 dirty marks and force_full_refresh. #53 restored zero-copy relying on
  // those marks; tip repro still flat gray. CPU readback presents correctly
  // (BLUNDER_VIEWPORT_ZERO_COPY=0 A/B). Editor Viewport keeps zero-copy.
  // BLUNDER_VIEWPORT_ZERO_COPY=1 opts the Player back in for the copy A/B.
  if (g_runtime_global_context.hostMode() == EngineHostMode::Player &&
      !viewportZeroCopyForced()) {
    return false;
  }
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

void RenderSystem::tickD3D12Skeleton(float delta_time, uint32_t target_width,
                                     uint32_t target_height) {
  (void)delta_time;
  resizeOffscreenIfNeeded(target_width, target_height);
  flushOffscreenResizeToTarget(target_width, target_height);
  applyDeferredOffscreenResize();
  const rhi::Extent2D extent = m_offscreen->extent();
  if (extent.width == 0 || extent.height == 0) {
    return;
  }
  if (m_viewport_sink) {
    eastl::vector<uint8_t> black_pixels(
        static_cast<size_t>(extent.width) * extent.height * 4u, 0u);
    ViewportCpuFrame frame{};
    frame.pixels_rgba = black_pixels.data();
    frame.width = extent.width;
    frame.height = extent.height;
    frame.stride_bytes = extent.width * 4u;
    m_viewport_sink->presentViewportCpuFrame(frame);
  }
}

RenderSystem::ViewportGraphSubmitResult
RenderSystem::recordAndSubmitViewportGraph(
    const ForwardFrameState& frame_state, const ForwardOpaqueDraw* opaque_draws,
    uint32_t opaque_draw_count, const ForwardOpaqueDraw* transparent_draws,
    uint32_t transparent_draw_count, uint32_t frame_index, bool host_is_player,
    std::function<void(VkCommandBuffer)> graphics_prologue,
    std::function<void(VkCommandBuffer)> graphics_epilogue) {
  ViewportGraphSubmitResult submit_out{};
  if (!m_forward_path && !m_deferred_path) {
    return submit_out;
  }
  if (m_gpu_driven_renderer) {
    m_gpu_driven_renderer->setDrawListGeneration(m_gpu_driven_draw_generation);
  }

  OffscreenRenderTarget* offscreen = vkOffscreenRt(this);
  if (offscreen == nullptr) {
    LOG_FATAL("[RenderSystem] viewport graph missing offscreen");
  }
  if (m_shadow_map == nullptr) {
    LOG_FATAL("[RenderSystem] viewport graph missing shadow map");
  }
  if (!m_transient_pool) {
    LOG_FATAL("[RenderSystem] viewport graph missing transient pool");
  }
  if (!m_fg_executor) {
    LOG_FATAL("[RenderSystem] viewport graph missing executor");
  }

  const VkExtent2D color_extent = offscreen->getExtent();
  const VkExtent2D shadow_extent = m_shadow_map->getExtent();
  const uint32_t slot_index = offscreen->getActiveBufferIndex();

  vulkan_backend::VulkanImportedGpuTexture color_import;
  vulkan_backend::VulkanImportedGpuTexture depth_import;
  vulkan_backend::VulkanImportedGpuTexture shadow_import;
  vulkan_backend::VulkanImportedGpuTexture vrs_rate_import;
  vulkan_backend::VulkanImportedGpuTexture vrs_rate_curr_import;
  vulkan_backend::VulkanImportedGpuTexture fog_integrated_import;
  vulkan_backend::VulkanImportedGpuTexture overlay_lines_import;
  vulkan_backend::VulkanImportedGpuBuffer early_indirect_import;
  vulkan_backend::VulkanImportedGpuBuffer late_indirect_import;
  vulkan_backend::VulkanImportedGpuBuffer froxel_grid_import;
  vulkan_backend::VulkanImportedGpuBuffer froxel_counts_import;
  vulkan_backend::VulkanImportedGpuBuffer sdfgi_sync_import;
  vulkan_backend::VulkanImportedGpuBuffer readback_staging_import;

  color_import.bind(offscreen->getImage(), offscreen->getImageView(),
                    offscreen->getFormat(), VK_IMAGE_ASPECT_COLOR_BIT);
  depth_import.bind(offscreen->getDepthImage(), offscreen->getDepthImageView(),
                    VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT);
  shadow_import.bind(m_shadow_map->getDepthImage(),
                     m_shadow_map->getDepthImageView(), VK_FORMAT_D32_SFLOAT,
                     VK_IMAGE_ASPECT_DEPTH_BIT);
  if (color_import.vkImage() == VK_NULL_HANDLE ||
      depth_import.vkImage() == VK_NULL_HANDLE ||
      shadow_import.vkImage() == VK_NULL_HANDLE) {
    LOG_FATAL("[RenderSystem] viewport graph missing VkImage");
  }

  ActiveFog active_fog{};
  if (frame_state.lighting_scene != nullptr) {
    active_fog = pickActiveFog(*frame_state.lighting_scene);
  }
  const bool run_volumetric_fog =
      m_volumetric_fog_pass &&
      shouldApplyVolumetricFog(g_runtime_global_context.hostMode(),
                               isValid(active_fog.entity_id));
  const bool use_deferred = m_deferred_path != nullptr;
  const bool use_hdr_for_fog =
      use_deferred && run_volumetric_fog && m_deferred_path->hasHdrPipeline();
  ForwardFrameState lighting_frame_state = frame_state;
  lighting_frame_state.defer_display_to_fog = use_hdr_for_fog;

  const bool record_gpu =
      m_gpu_driven_renderer != nullptr && m_draw_table.gpuDrivenCount() > 0u;
  const bool enable_late_occlusion =
      record_gpu && m_gpu_driven_renderer->latePassEnabled();
  const bool enable_vsm_page_mark =
      use_deferred && m_mesh_shadows != nullptr && m_mesh_shadows->vsmEnabled();
  const bool run_sdfgi_cascade =
      m_sdfgi_cascade_pass &&
      (m_sdfgi_slice_debug.enabled ||
       (frame_state.world_look_enabled &&
        frame_state.world_environment.sdfgi_enabled) ||
       sdfgiCascadeForcedOn());
  const bool zero_copy_viewport = usesZeroCopyViewport();
  VulkanBuffer* readback_staging =
      (!zero_copy_viewport && m_viewport_bridge)
          ? m_viewport_bridge->stagingBuffer(frame_index)
          : nullptr;

  MainRenderGraphConfig cfg{};
  cfg.width = color_extent.width;
  cfg.height = color_extent.height;
  cfg.shadow_width = shadow_extent.width;
  cfg.shadow_height = shadow_extent.height;
  cfg.color_format = FrameGraphFormat::R8G8B8A8_UNORM;
  cfg.depth_format = FrameGraphFormat::D32_SFLOAT;
  cfg.gbuffer_receiver_format =
      use_deferred ? m_deferred_path->receiverFormat()
                   : FrameGraphFormat::R32_UINT;
  cfg.use_deferred = use_deferred;
  cfg.use_hdr_for_fog = use_hdr_for_fog;
  cfg.enable_shadows = frame_state.shadows_enabled;
  cfg.enable_gpu_driven = record_gpu;
  cfg.enable_late_occlusion = enable_late_occlusion;
  cfg.enable_vsm_page_mark = enable_vsm_page_mark;
  cfg.enable_vrs = use_deferred && !use_hdr_for_fog &&
                   m_deferred_path->vrsAttachmentEnabled();
  cfg.enable_vrs_rate_mask =
      cfg.enable_vrs && !host_is_player && frame_state.shading.vrs_rate_mask;
  cfg.enable_froxel_heatmap = frame_state.shading.froxel_occupancy_heatmap;
  cfg.enable_hdr_ribbons = use_hdr_for_fog && DebugDraw::litRibbonCount() > 0u;
  cfg.enable_post_lighting = use_deferred;
  cfg.enable_outline =
      m_overlay_system != nullptr && m_overlay_system->hasActiveOutline();
  cfg.enable_overlay_lines =
      m_overlay_system != nullptr && m_overlay_system->hasActiveLineOverlays();
  cfg.enable_overlay_aa = cfg.enable_overlay_lines && editorOverlayAaEnabled();
  cfg.enable_volumetric_fog = run_volumetric_fog;
  cfg.enable_ssao =
      m_ssao_pass != nullptr && frame_state.shading.ssao_enabled;
  cfg.enable_dof = m_dof_pass != nullptr && frame_state.dof_enabled &&
                   frame_state.dof_amount > 0.001f;
  cfg.enable_sdfgi_update = run_sdfgi_cascade;
  cfg.enable_sdfgi_slice_debug =
      m_sdfgi_cascade_pass != nullptr && m_sdfgi_slice_debug.enabled;
  cfg.enable_debug_draw =
      m_overlay_system != nullptr && m_overlay_system->hasActiveDebugDraw();
  cfg.enable_screen_overlays = m_overlay_system != nullptr && !host_is_player;
  cfg.surface_output = zero_copy_viewport
                           ? MainRenderSurfaceOutput::ZeroCopyShaderRead
                           : MainRenderSurfaceOutput::CpuReadbackTransferSrc;

  MainRenderGraphExternalResources ext{};
  ext.viewport_color = &color_import;
  ext.viewport_depth = &depth_import;
  ext.shadow_map = &shadow_import;

  if (record_gpu) {
    uint64_t early_bytes = 0u;
    const VkBuffer early_buf =
        m_gpu_driven_renderer->earlyIndirectBuffer(frame_index, &early_bytes);
    if (early_buf != VK_NULL_HANDLE && early_bytes > 0u) {
      early_indirect_import.bind(early_buf, early_bytes);
      ext.gpu_driven_indirect = &early_indirect_import;
      ext.gpu_driven_indirect_bytes = early_bytes;
    }
    if (enable_late_occlusion) {
      uint64_t late_bytes = 0u;
      const VkBuffer late_buf =
          m_gpu_driven_renderer->lateIndirectBuffer(frame_index, &late_bytes);
      if (late_buf != VK_NULL_HANDLE && late_bytes > 0u) {
        late_indirect_import.bind(late_buf, late_bytes);
        ext.gpu_driven_late_indirect = &late_indirect_import;
        ext.gpu_driven_late_indirect_bytes = late_bytes;
      }
    }
  }
  if (use_deferred) {
    // Hoist world 3D LUT reload (vkDeviceWaitIdle) onto the owner thread before
    // any FrameGraph wave recording starts (P0-2).
    m_deferred_path->syncWorldLut(lighting_frame_state);
    uint64_t froxel_bytes = 0u;
    const VkBuffer froxel_buf =
        m_deferred_path->froxelIndexBuffer(frame_index, &froxel_bytes);
    if (froxel_buf != VK_NULL_HANDLE && froxel_bytes > 0u) {
      froxel_grid_import.bind(froxel_buf, froxel_bytes);
      ext.froxel_grid = &froxel_grid_import;
      ext.froxel_grid_bytes = froxel_bytes;
    }
    uint64_t froxel_counts_bytes = 0u;
    const VkBuffer froxel_counts_buf =
        m_deferred_path->froxelCountBuffer(frame_index, &froxel_counts_bytes);
    if (froxel_counts_buf != VK_NULL_HANDLE && froxel_counts_bytes > 0u) {
      froxel_counts_import.bind(froxel_counts_buf, froxel_counts_bytes);
      ext.froxel_counts = &froxel_counts_import;
      ext.froxel_counts_bytes = froxel_counts_bytes;
    }
    if (cfg.enable_vrs && !cfg.enable_froxel_heatmap) {
      const uint32_t prev_slot =
          (slot_index + OffscreenRenderTarget::k_buffer_count - 1u) %
          OffscreenRenderTarget::k_buffer_count;
      const VkImage rate_img = m_deferred_path->vrsRateImage(prev_slot);
      const VkImageView rate_view = m_deferred_path->vrsRateView(prev_slot);
      const VkExtent2D rate_ext = m_deferred_path->vrsRateExtent();
      if (rate_img != VK_NULL_HANDLE && rate_view != VK_NULL_HANDLE) {
        cfg.vrs_rate_width = std::max(1u, rate_ext.width);
        cfg.vrs_rate_height = std::max(1u, rate_ext.height);
        vrs_rate_import.bind(rate_img, rate_view, VK_FORMAT_R8_UINT,
                             VK_IMAGE_ASPECT_COLOR_BIT);
        ext.vrs_rate_prev = &vrs_rate_import;
      }
      const VkImage curr_rate_img = m_deferred_path->vrsRateImage(slot_index);
      const VkImageView curr_rate_view =
          m_deferred_path->vrsRateView(slot_index);
      if (curr_rate_img != VK_NULL_HANDLE && curr_rate_view != VK_NULL_HANDLE) {
        cfg.vrs_rate_width = std::max(1u, rate_ext.width);
        cfg.vrs_rate_height = std::max(1u, rate_ext.height);
        vrs_rate_curr_import.bind(curr_rate_img, curr_rate_view,
                                  VK_FORMAT_R8_UINT, VK_IMAGE_ASPECT_COLOR_BIT);
        ext.vrs_rate_curr = &vrs_rate_curr_import;
      }
    }
  }
  if (run_volumetric_fog) {
    m_volumetric_fog_pass->ensureVolumesForExtent(color_extent.width,
                                                  color_extent.height);
    const VkImage fog_img =
        m_volumetric_fog_pass->integratedVolumeImage(frame_index);
    const VkImageView fog_view =
        m_volumetric_fog_pass->integratedVolumeView(frame_index);
    const FroxelGridSize fog_grid = m_volumetric_fog_pass->froxelGridExtent();
    if (fog_img != VK_NULL_HANDLE && fog_view != VK_NULL_HANDLE &&
        fog_grid.x > 0u && fog_grid.y > 0u && fog_grid.z > 0u) {
      cfg.fog_grid_x = fog_grid.x;
      cfg.fog_grid_y = fog_grid.y;
      cfg.fog_grid_z = fog_grid.z;
      fog_integrated_import.bind(fog_img, fog_view,
                                 VK_FORMAT_R16G16B16A16_SFLOAT,
                                 VK_IMAGE_ASPECT_COLOR_BIT);
      ext.volumetric_fog_integrated = &fog_integrated_import;
    }
  }
  if (m_sdfgi_cascade_pass &&
      (cfg.enable_sdfgi_update || cfg.enable_sdfgi_slice_debug)) {
    if (cfg.enable_sdfgi_update) {
      // Hoist scene geometry sync to owner thread so on_sdfgi_update stays
      // pure AsyncCompute command recording safe for parallel wave fan-out.
      m_sdfgi_cascade_pass->syncSceneGeometry(frame_state.lighting_scene);
    }
    uint64_t sdfgi_bytes = 0u;
    const VkBuffer probe_ubo =
        m_sdfgi_cascade_pass->probeUniformBuffer(&sdfgi_bytes);
    if (probe_ubo != VK_NULL_HANDLE && sdfgi_bytes > 0u) {
      sdfgi_sync_import.bind(probe_ubo, sdfgi_bytes);
      ext.sdfgi_sync = &sdfgi_sync_import;
      ext.sdfgi_sync_bytes = sdfgi_bytes;
    }
  }
  if (cfg.enable_overlay_lines && m_overlay_system != nullptr) {
    const VkImage ol_img = m_overlay_system->overlayLinesColorImage();
    const VkImageView ol_view = m_overlay_system->overlayLinesColorView();
    if (ol_img != VK_NULL_HANDLE && ol_view != VK_NULL_HANDLE) {
      overlay_lines_import.bind(ol_img, ol_view, VK_FORMAT_R8G8B8A8_UNORM,
                                VK_IMAGE_ASPECT_COLOR_BIT);
      ext.overlay_lines_color = &overlay_lines_import;
    }
  }
  if (!zero_copy_viewport && readback_staging != nullptr &&
      readback_staging->getBuffer() != VK_NULL_HANDLE) {
    const uint64_t staging_bytes =
        static_cast<uint64_t>(readback_staging->getSize());
    readback_staging_import.bind(readback_staging->getBuffer(), staging_bytes);
    ext.readback_staging = &readback_staging_import;
    ext.readback_staging_bytes = staging_bytes;
  }

  FrameGraph& viewport_graph =
      m_viewport_graphs[slot_index % VulkanSync::k_max_frames_in_flight];
  auto transient_view = [&](FrameGraphHandle handle) -> VkImageView {
    if (!handle.valid()) {
      return VK_NULL_HANDLE;
    }
    auto* vk_tex = static_cast<vulkan_backend::IVulkanGpuTexture*>(
        viewport_graph.resolvedTexture(handle));
    return vk_tex != nullptr ? vk_tex->vkImageView() : VK_NULL_HANDLE;
  };
  auto transient_id = [&](FrameGraphHandle handle) -> uint64_t {
    if (!handle.valid()) {
      return 0u;
    }
    auto* vk_tex = static_cast<vulkan_backend::IVulkanGpuTexture*>(
        viewport_graph.resolvedTexture(handle));
    return vk_tex != nullptr ? vk_tex->allocationId() : 0u;
  };
  auto transient_image = [&](FrameGraphHandle handle) -> VkImage {
    if (!handle.valid()) {
      return VK_NULL_HANDLE;
    }
    auto* vk_tex = static_cast<vulkan_backend::IVulkanGpuTexture*>(
        viewport_graph.resolvedTexture(handle));
    return vk_tex != nullptr ? vk_tex->vkImage() : VK_NULL_HANDLE;
  };
  auto copy_color_snapshot = [&](VkCommandBuffer cmd, VkImage dst_image) {
    if (dst_image == VK_NULL_HANDLE) {
      return;
    }
    VkImageCopy copy_region{};
    copy_region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy_region.srcSubresource.layerCount = 1;
    copy_region.dstSubresource = copy_region.srcSubresource;
    copy_region.extent = {color_extent.width, color_extent.height, 1};
    vkCmdCopyImage(cmd, offscreen->getImage(),
                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy_region);
  };
  auto active_cmd = [](IFrameGraphRecorder& rec) -> VkCommandBuffer {
    return static_cast<vulkan_backend::VulkanFrameGraphRecorder&>(rec)
        .activeCommandBuffer();
  };
  auto active_async = [](IFrameGraphRecorder& rec) -> bool {
    return static_cast<vulkan_backend::VulkanFrameGraphRecorder&>(rec)
        .isOnDedicatedComputeQueue();
  };

  MainRenderGraphCallbacks cbs{};
  cbs.on_cull = [&](IFrameGraphRecorder& rec, const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    GpuPassScope gpu(frameGpuQueries(), cmd, GpuTimestampZone::internal_cull);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "cull");
    m_gpu_driven_renderer->uploadAndCull(
        cmd, frame_index, m_draw_table.gpuDrivenCompatData(),
        static_cast<uint32_t>(m_draw_table.gpuDrivenCompatCount()), frame_state,
        frame_state.camera_distance < 2000.0f, /*copy_hud_counts=*/true,
        GpuDrivenRenderer::k_viewport_view_slot);
  };
  cbs.on_shadow = [&](IFrameGraphRecorder& rec, const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    PhysicsFrameTimer shadow_timer(&PhysicsFrameTrace::record_shadow_ms);
    GpuPassScope gpu(frameGpuQueries(), cmd, GpuTimestampZone::internal_shadow);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "shadow");
    m_forward_path->recordShadowPass(
        cmd, frame_state, opaque_draws, opaque_draw_count, frame_index,
        SecondaryStream::viewport, frame_index,
        record_gpu ? m_gpu_driven_renderer.get() : nullptr,
        m_draw_table.gpuDrivenCompatData(),
        static_cast<uint32_t>(m_draw_table.gpuDrivenCompatCount()),
        /*frame_graph_managed=*/true);
  };
  cbs.on_sdfgi_update = [&](IFrameGraphRecorder& rec,
                            const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    const bool on_async = active_async(rec);
    const float sdfgi_cell_size =
        frame_state.world_look_enabled &&
                frame_state.world_environment.sdfgi_min_cell_size > 0.0f
            ? frame_state.world_environment.sdfgi_min_cell_size
            : k_sdfgi_default_min_cell_size;
    m_sdfgi_cascade_pass->recordCascadeUpdate(
        cmd, frame_state.camera_position, sdfgi_cell_size, frame_index,
        on_async);
    const SceneInstance* light_scene =
        frame_state.live_scene_lighting ? frame_state.lighting_scene : nullptr;
    const SdfgiLightInjectInputs inject_inputs = buildSdfgiLightInjectInputs(
        light_scene, &frame_state.world_environment,
        frame_state.world_look_enabled, &frame_state.shading.light_direction,
        &frame_state.shading.light_color);
    m_sdfgi_cascade_pass->recordLightInjection(cmd, inject_inputs, false,
                                               on_async);
    m_sdfgi_cascade_pass->recordProbeUpdate(cmd, inject_inputs, on_async);
  };
  cbs.on_gbuffer = [&](IFrameGraphRecorder& rec,
                       const MainRenderGraphHandles& h) {
    VkCommandBuffer cmd = active_cmd(rec);
    GpuPassScope gpu(frameGpuQueries(), cmd,
                     GpuTimestampZone::viewport_gbuffer);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "viewport.gbuffer");
    m_deferred_path->recordGBufferEarly(
        cmd, lighting_frame_state, opaque_draws, opaque_draw_count,
        frame_index, record_gpu ? m_gpu_driven_renderer.get() : nullptr,
        transient_view(h.gbuffer_albedo_ao),
        transient_view(h.gbuffer_normal_mr), transient_view(h.gbuffer_receiver),
        SecondaryStream::viewport, transient_id(h.gbuffer_albedo_ao),
        transient_id(h.gbuffer_normal_mr), transient_id(h.gbuffer_receiver));
  };
  cbs.on_gbuffer_late_hiz = [&](IFrameGraphRecorder& rec,
                                const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    m_gpu_driven_renderer->recordBuildHiZ(
        cmd, frame_index, offscreen->getDepthImageView(slot_index),
        color_extent.width, color_extent.height,
        offscreen->getDepthImage(slot_index));
    m_gpu_driven_renderer->resolveLateOcclusion(
        cmd, frame_index, frame_state.projection * frame_state.view,
        frame_state.camera_position);
  };
  cbs.on_gbuffer_late = [&](IFrameGraphRecorder& rec,
                            const MainRenderGraphHandles& h) {
    VkCommandBuffer cmd = active_cmd(rec);
    m_deferred_path->recordGBufferLate(
        cmd, lighting_frame_state, frame_index, m_gpu_driven_renderer.get(),
        transient_view(h.gbuffer_albedo_ao),
        transient_view(h.gbuffer_normal_mr), transient_view(h.gbuffer_receiver),
        SecondaryStream::viewport, transient_id(h.gbuffer_albedo_ao),
        transient_id(h.gbuffer_normal_mr), transient_id(h.gbuffer_receiver));
  };
  cbs.on_depth_post = [&](IFrameGraphRecorder& rec,
                          const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    if (use_deferred) {
      m_deferred_path->recordDepthPostStage(
          cmd, lighting_frame_state, frame_index,
          record_gpu ? m_gpu_driven_renderer.get() : nullptr);
    } else if (record_gpu) {
      m_gpu_driven_renderer->recordBuildHiZ(
          cmd, frame_index, offscreen->getDepthImageView(slot_index),
          color_extent.width, color_extent.height,
          offscreen->getDepthImage(slot_index));
    }
  };
  cbs.on_froxel_fill = [&](IFrameGraphRecorder& rec,
                           const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    const bool on_async = active_async(rec);
    m_deferred_path->recordFroxelFillStage(
        cmd, lighting_frame_state, frame_index,
        /*use_clustered_froxels=*/true, on_async);
  };
  cbs.on_lighting = [&](IFrameGraphRecorder& rec,
                        const MainRenderGraphHandles& h) {
    VkCommandBuffer cmd = active_cmd(rec);
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    GpuPassScope gpu(frameGpuQueries(), cmd,
                     GpuTimestampZone::viewport_lighting);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "viewport.lighting");
    m_deferred_path->recordLightingStage(
        cmd, lighting_frame_state, opaque_draws, opaque_draw_count,
        frame_index, record_gpu ? m_gpu_driven_renderer.get() : nullptr,
        transient_view(h.gbuffer_albedo_ao),
        transient_view(h.gbuffer_normal_mr), transient_view(h.gbuffer_receiver),
        transient_view(h.hdr_scene), SecondaryStream::viewport,
        transient_id(h.gbuffer_albedo_ao), transient_id(h.gbuffer_normal_mr),
        transient_id(h.gbuffer_receiver), transient_id(h.hdr_scene),
        /*use_clustered_froxels=*/true);
  };
  cbs.on_vrs_sobel = [&](IFrameGraphRecorder& rec,
                         const MainRenderGraphHandles&) {
    m_deferred_path->recordVrsSobelStage(active_cmd(rec), frame_index,
                                         slot_index,
                                         /*frame_graph_managed=*/true);
  };
  cbs.on_vrs_rate_mask = [&](IFrameGraphRecorder& rec,
                             const MainRenderGraphHandles&) {
    m_deferred_path->recordVrsRateMaskStage(active_cmd(rec), frame_index,
                                            slot_index,
                                            /*frame_graph_managed=*/true);
  };
  cbs.on_hdr_ribbons = [&](IFrameGraphRecorder& rec,
                           const MainRenderGraphHandles& h) {
    m_deferred_path->recordHdrLitRibbonsStage(
        active_cmd(rec), lighting_frame_state, frame_index,
        transient_view(h.hdr_scene), transient_id(h.hdr_scene));
  };
  cbs.on_fog_snapshot = [&](IFrameGraphRecorder& rec,
                            const MainRenderGraphHandles& h) {
    copy_color_snapshot(active_cmd(rec), transient_image(h.fog_snapshot));
  };
  cbs.on_volumetric_fog_compute =
      [&, active_fog](IFrameGraphRecorder& rec,
                      const MainRenderGraphHandles& h) {
        VolumetricFogDisplayParams display{};
        if (use_hdr_for_fog) {
          display.hdr_scene_view = transient_view(h.hdr_scene);
          display.world_lut_view = m_deferred_path->worldLutView();
          display.world_lut_sampler = m_deferred_path->worldLutSampler();
          display.look_enabled = lighting_frame_state.world_look_enabled;
          display.tonemap_mode =
              lighting_frame_state.world_look_enabled
                  ? std::clamp(
                        lighting_frame_state.world_environment.tonemap_mode, 0,
                        3)
                  : 0;
          display.lut_strength =
              (lighting_frame_state.world_look_enabled &&
               lighting_frame_state.world_environment.lut_enabled)
                  ? 1.0f
                  : 0.0f;
        }
        m_volumetric_fog_pass->recordComputeStage(
            active_cmd(rec), color_extent.width, color_extent.height,
            lighting_frame_state, active_fog, frame_index,
            use_hdr_for_fog ? &display : nullptr, active_async(rec));
      };
  cbs.on_volumetric_fog = [&, active_fog](IFrameGraphRecorder& rec,
                                          const MainRenderGraphHandles& h) {
    VkCommandBuffer cmd = active_cmd(rec);
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    GpuPassScope gpu(frameGpuQueries(), cmd,
                     GpuTimestampZone::viewport_volumetric_fog);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "viewport.volumetric_fog");
    VolumetricFogDisplayParams display{};
    VkImageView scene_view = VK_NULL_HANDLE;
    uint64_t scene_id = 0u;
    if (use_hdr_for_fog) {
      scene_view = transient_view(h.hdr_scene);
      scene_id = transient_id(h.hdr_scene);
      display.hdr_scene_view = scene_view;
      display.world_lut_view = m_deferred_path->worldLutView();
      display.world_lut_sampler = m_deferred_path->worldLutSampler();
      display.look_enabled = lighting_frame_state.world_look_enabled;
      display.tonemap_mode =
          lighting_frame_state.world_look_enabled
              ? std::clamp(lighting_frame_state.world_environment.tonemap_mode,
                           0, 3)
              : 0;
      display.lut_strength =
          (lighting_frame_state.world_look_enabled &&
           lighting_frame_state.world_environment.lut_enabled)
              ? 1.0f
              : 0.0f;
    } else {
      scene_view = transient_view(h.fog_snapshot);
      scene_id = transient_id(h.fog_snapshot);
    }
    m_volumetric_fog_pass->recordCompositeStage(
        cmd, offscreen, scene_view, lighting_frame_state, active_fog,
        frame_index, use_hdr_for_fog ? &display : nullptr, scene_id);
  };
  cbs.on_post_lighting = [&](IFrameGraphRecorder& rec,
                             const MainRenderGraphHandles&) {
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    m_deferred_path->recordPostLightingStage(
        active_cmd(rec), lighting_frame_state, transparent_draws,
        transparent_draw_count, frame_index, SecondaryStream::viewport,
        /*draw_overlays=*/!host_is_player);
  };
  cbs.on_forward_scene = [&](IFrameGraphRecorder& rec,
                             const MainRenderGraphHandles& h) {
    VkCommandBuffer cmd = active_cmd(rec);
    GpuPassScope gpu(frameGpuQueries(), cmd, GpuTimestampZone::viewport_scene);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "viewport.scene");
    m_forward_path->recordScenePass(
        cmd, frame_state, opaque_draws, opaque_draw_count, transparent_draws,
        transparent_draw_count, frame_index,
        /*draw_overlays=*/!host_is_player, SecondaryStream::viewport,
        frame_index, record_gpu ? m_gpu_driven_renderer.get() : nullptr,
        /*defer_overlay_and_transparent=*/h.pass_forward_late.valid());
  };
  cbs.on_forward_late_hiz = [&](IFrameGraphRecorder& rec,
                                const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    m_gpu_driven_renderer->recordBuildHiZ(
        cmd, frame_index, offscreen->getDepthImageView(slot_index),
        color_extent.width, color_extent.height,
        offscreen->getDepthImage(slot_index));
    m_gpu_driven_renderer->resolveLateOcclusion(
        cmd, frame_index, frame_state.projection * frame_state.view,
        frame_state.camera_position);
  };
  cbs.on_forward_late = [&](IFrameGraphRecorder& rec,
                            const MainRenderGraphHandles&) {
    m_forward_path->recordSceneLatePass(
        active_cmd(rec), frame_state, transparent_draws, transparent_draw_count,
        frame_index, /*draw_overlays=*/!host_is_player,
        SecondaryStream::viewport, frame_index, m_gpu_driven_renderer.get());
  };
  cbs.on_outline = [&](IFrameGraphRecorder& rec,
                       const MainRenderGraphHandles&) {
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    m_overlay_system->draw_outline(active_cmd(rec));
  };
  cbs.on_overlay_lines = [&](IFrameGraphRecorder& rec,
                             const MainRenderGraphHandles&) {
    m_overlay_system->draw_overlay_lines(active_cmd(rec));
  };
  cbs.on_overlay_aa_snapshot = [&](IFrameGraphRecorder& rec,
                                   const MainRenderGraphHandles& h) {
    copy_color_snapshot(active_cmd(rec),
                        transient_image(h.overlay_aa_snapshot));
  };
  cbs.on_overlay_aa = [&](IFrameGraphRecorder& rec,
                          const MainRenderGraphHandles& h) {
    m_overlay_system->draw_overlay_aa_with_snapshot(
        active_cmd(rec), transient_view(h.overlay_aa_snapshot),
        transient_id(h.overlay_aa_snapshot));
  };
  cbs.on_ssao_generate = [&](IFrameGraphRecorder& rec,
                             const MainRenderGraphHandles& h) {
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    m_ssao_pass->recordGenerate(
        active_cmd(rec), offscreen, transient_view(h.ssao_ao),
        frame_state.shading, frame_state.projection, frame_state.near_clip,
        frame_state.far_clip, frame_index, transient_id(h.ssao_ao));
  };
  cbs.on_ssao_snapshot = [&](IFrameGraphRecorder& rec,
                             const MainRenderGraphHandles& h) {
    copy_color_snapshot(active_cmd(rec), transient_image(h.ssao_snapshot));
  };
  cbs.on_ssao_composite = [&](IFrameGraphRecorder& rec,
                              const MainRenderGraphHandles& h) {
    VkCommandBuffer cmd = active_cmd(rec);
    GpuPassScope gpu(frameGpuQueries(), cmd, GpuTimestampZone::viewport_ssao);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "viewport.ssao");
    m_ssao_pass->recordComposite(
        cmd, offscreen, transient_view(h.ssao_snapshot),
        transient_view(h.ssao_ao), frame_index, transient_id(h.ssao_snapshot),
        transient_id(h.ssao_ao));
  };
  cbs.on_dof_snapshot = [&](IFrameGraphRecorder& rec,
                            const MainRenderGraphHandles& h) {
    copy_color_snapshot(active_cmd(rec), transient_image(h.dof_snapshot));
  };
  cbs.on_dof = [&](IFrameGraphRecorder& rec, const MainRenderGraphHandles& h) {
    offscreen->setDepthLayout(VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    m_dof_pass->recordApply(active_cmd(rec), offscreen,
                            transient_view(h.dof_snapshot), frame_state,
                            frame_index, transient_id(h.dof_snapshot));
  };
  cbs.on_sdfgi_slice_debug = [&](IFrameGraphRecorder& rec,
                                 const MainRenderGraphHandles&) {
    m_sdfgi_cascade_pass->recordSliceDebug(
        active_cmd(rec), offscreen, frame_state.camera_position,
        m_sdfgi_slice_debug, frame_index, /*frame_graph_managed=*/true);
  };
  cbs.on_debug_draw = [&](IFrameGraphRecorder& rec,
                          const MainRenderGraphHandles&) {
    if (m_deferred_path) {
      const bool look = frame_state.world_look_enabled;
      const int tm =
          look ? std::clamp(frame_state.world_environment.tonemap_mode, 0, 3)
               : 0;
      const float lut_strength =
          (look && frame_state.world_environment.lut_enabled) ? 1.0f : 0.0f;
      m_overlay_system->setWorldDisplayGrade(
          look, tm, lut_strength,
          reinterpret_cast<uint64_t>(m_deferred_path->worldLutView()),
          reinterpret_cast<uint64_t>(m_deferred_path->worldLutSampler()));
    }
    m_overlay_system->draw_debug_draw(active_cmd(rec));
  };
  cbs.on_screen = [&](IFrameGraphRecorder& rec, const MainRenderGraphHandles&) {
    m_overlay_system->draw_screen_overlays(active_cmd(rec));
  };
  cbs.on_copy = [&](IFrameGraphRecorder& rec, const MainRenderGraphHandles&) {
    VkCommandBuffer cmd = active_cmd(rec);
    GpuPassScope gpu(frameGpuQueries(), cmd, GpuTimestampZone::viewport_copy);
    BLUNDER_TRACY_VK_ZONE(frameTracyVk(), cmd, "viewport.copy");
    if (zero_copy_viewport) {
      offscreen->setCurrentLayout(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    } else {
      if (readback_staging != nullptr) {
        VkBufferImageCopy copy_region{};
        copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy_region.imageSubresource.mipLevel = 0;
        copy_region.imageSubresource.baseArrayLayer = 0;
        copy_region.imageSubresource.layerCount = 1;
        copy_region.imageExtent = {color_extent.width, color_extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, offscreen->getImage(),
                               VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               readback_staging->getBuffer(), 1, &copy_region);
      }
      offscreen->setCurrentLayout(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    }
  };

  const bool parallel_enabled = !parallelRecordingDisabled();
#ifdef TRACY_ENABLE
  const bool tracy_vk_active = (frameTracyVk() != nullptr);
#else
  const bool tracy_vk_active = false;
#endif
  const bool run_parallel = parallel_enabled && !tracy_vk_active;

  std::function<void(VkCommandBuffer)> compute_prologue;
  bool force_compute_ext_wait = false;
  const bool capture_live = m_fg_live_snapshot_store.isCaptureEnabled();
  std::unordered_map<uint32_t, std::string> pass_to_node_id;
  std::string active_asset_name;
  uint64_t active_asset_generation = 0u;
  bool built_from_asset = false;
  m_last_viewport_graph_config = cfg;
  m_has_last_viewport_graph_config = true;
  ++m_viewport_graph_frame_counter;

  {
    PhysicsFrameTimer cmd_timer(&PhysicsFrameTrace::record_cmd_ms);
    const FrameGraphCompileOptions compile_opts{
        vkCtx(this)->hasDedicatedComputeQueue(), run_parallel};
    struct PendingExtInit {
      std::string key;
      VkImage image{VK_NULL_HANDLE};
      VkImageAspectFlags aspect{VK_IMAGE_ASPECT_COLOR_BIT};
      VkImageLayout dst_layout{VK_IMAGE_LAYOUT_UNDEFINED};
      VkAccessFlags dst_access{0u};
      VkPipelineStageFlags dst_stage{VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT};
      bool on_compute{false};
      std::function<VkImageLayout()> get_layout;
      std::function<void(VkImageLayout)> set_layout;
    };
    std::vector<PendingExtInit> pending_ext_inits;
    const bool has_override =
        (!m_active_render_graph_path.empty() || m_active_render_graph_in_memory);
    if (has_override && m_render_graph_hot_reload) {
      {
        RenderGraphBuildInputs val_inputs{};
        val_inputs.populateExternalsFromMain(cfg, ext);
        val_inputs.populateCallbacksFromMain(cbs);
        val_inputs.custom_pass_runtime = m_custom_pass_runtime.get();
        val_inputs.frame_slot = frame_index % VulkanSync::k_max_frames_in_flight;
        val_inputs.use_transient_for_missing_externals = true;
        const bool reloaded = m_render_graph_hot_reload->pollAndReloadIfChanged(
            m_fg_node_registry, val_inputs, compile_opts);
        const uint64_t fb_count = m_render_graph_hot_reload->fallbackCount();
        if (!reloaded && !m_render_graph_hot_reload->lastReloadSucceeded() &&
            fb_count != m_last_logged_rg_fallback_count &&
            !m_render_graph_hot_reload->lastDiagnostics().empty()) {
          m_last_logged_rg_fallback_count = fb_count;
          LOG_WARN("[RenderSystem] render graph reload kept last known-good: {}",
                   m_render_graph_hot_reload->lastDiagnostics()[0]
                       .message.c_str());
        }
      }

      if (m_render_graph_hot_reload->hasActiveAsset()) {
        const RenderGraphAsset* active_asset =
            m_render_graph_hot_reload->activeAsset();
        RenderGraphAsset synced_asset;
        const std::string expected_surface_out =
            zero_copy_viewport ? "ZeroCopyShaderRead"
                               : "CpuReadbackTransferSrc";
        bool needs_copy_sync = false;
        for (const auto& n : active_asset->nodes) {
          if (n.type == "viewport.copy" && n.enabled) {
            const RenderGraphParamValue* sv = n.findParam("surface_output");
            if (sv && sv->type == RenderGraphParamType::String &&
                sv->string_val != expected_surface_out) {
              needs_copy_sync = true;
              break;
            }
          }
        }
        if (needs_copy_sync) {
          synced_asset = *active_asset;
          for (auto& n : synced_asset.nodes) {
            if (n.type == "viewport.copy" && n.enabled) {
              bool updated = false;
              for (auto& kv : n.parameters) {
                if (kv.first == "surface_output") {
                  kv.second =
                      RenderGraphParamValue::makeString(expected_surface_out);
                  updated = true;
                  break;
                }
              }
              if (!updated) {
                n.parameters.emplace_back(
                    "surface_output",
                    RenderGraphParamValue::makeString(expected_surface_out));
              }
            }
          }
          active_asset = &synced_asset;
        }

        RenderGraphBuildInputs live_inputs{};
        live_inputs.populateExternalsFromMain(cfg, ext);
        live_inputs.populateCallbacksFromMain(cbs);
        live_inputs.custom_pass_runtime = m_custom_pass_runtime.get();
        live_inputs.frame_slot = frame_index % VulkanSync::k_max_frames_in_flight;
        live_inputs.reuse_active_custom_passes = true;
        live_inputs.use_transient_for_missing_externals = true;
        live_inputs.staging_generation =
            m_render_graph_hot_reload->activeGeneration();
        const RenderGraphCompileOutput asset_out =
            RenderGraphCompiler::buildAndCompile(viewport_graph, *active_asset,
                                                 m_fg_node_registry, live_inputs,
                                                 compile_opts);
        if (asset_out.ok) {
          std::vector<RenderGraphDiagnostic> ext_diags;
          RenderGraphCompiler::validateFirstCustomExternalAccesses(
              asset_out, live_inputs, compile_opts.dedicated_async_compute,
              ext_diags);

          const uint32_t prev_vrs_slot =
              (slot_index + OffscreenRenderTarget::k_buffer_count - 1u) %
              OffscreenRenderTarget::k_buffer_count;
          const bool has_dedicated_compute =
              vkCtx(this)->hasDedicatedComputeQueue();

          std::vector<const FirstCustomExternalAccess*> sorted_accesses;
          sorted_accesses.reserve(
              asset_out.first_custom_external_accesses.size());
          for (const auto& [k, access] :
               asset_out.first_custom_external_accesses) {
            sorted_accesses.push_back(&access);
          }
          std::sort(sorted_accesses.begin(), sorted_accesses.end(),
                    [](const FirstCustomExternalAccess* a,
                       const FirstCustomExternalAccess* b) {
                      return a->external_key < b->external_key;
                    });

          std::vector<PendingExtInit> candidate_inits;
          for (const FirstCustomExternalAccess* access : sorted_accesses) {
            if (access->shape != FrameGraphResourceShape::Texture) {
              continue;
            }
            const bool on_compute =
                compile_opts.dedicated_async_compute &&
                (access->queue == FrameGraphQueueKind::AsyncCompute);

            PendingExtInit init{};
            init.key = access->external_key;
            init.on_compute = on_compute;
            bool is_depth = false;
            bool actual_concurrent = false;
            bool resolved = false;

            if (access->external_key == "viewport.color") {
              init.image = offscreen->getImage();
              init.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
              init.get_layout = [offscreen]() {
                return offscreen->getCurrentLayout();
              };
              init.set_layout = [offscreen](VkImageLayout l) {
                offscreen->setCurrentLayout(l);
              };
              resolved = (init.image != VK_NULL_HANDLE);
            } else if (access->external_key == "viewport.depth") {
              init.image = offscreen->getDepthImage();
              init.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
              init.get_layout = [offscreen]() {
                return offscreen->getDepthLayout();
              };
              init.set_layout = [offscreen](VkImageLayout l) {
                offscreen->setDepthLayout(l);
              };
              is_depth = true;
              resolved = (init.image != VK_NULL_HANDLE);
            } else if (access->external_key == "shadow.map") {
              init.image = m_shadow_map->getDepthImage();
              init.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
              ShadowMapTarget* shadow_map = m_shadow_map.get();
              init.get_layout = [shadow_map]() {
                return shadow_map->getCurrentLayout();
              };
              init.set_layout = [shadow_map](VkImageLayout l) {
                shadow_map->setCurrentLayout(l);
              };
              is_depth = true;
              resolved = (init.image != VK_NULL_HANDLE);
            } else if (access->external_key == "overlay.lines" &&
                       m_overlay_system != nullptr) {
              init.image = m_overlay_system->overlayLinesColorImage();
              init.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
              OverlaySystem* overlay = m_overlay_system.get();
              init.get_layout = [overlay]() {
                return overlay->overlayLinesColorLayout();
              };
              init.set_layout = [overlay](VkImageLayout l) {
                overlay->setOverlayLinesColorLayout(l);
              };
              resolved = (init.image != VK_NULL_HANDLE);
            } else if (access->external_key == "vrs.rate_prev" &&
                       m_deferred_path != nullptr) {
              init.image = m_deferred_path->vrsRateImage(prev_vrs_slot);
              init.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
              DeferredRenderPath* deferred = m_deferred_path.get();
              init.get_layout = [deferred, prev_vrs_slot]() {
                return deferred->vrsRateLayout(prev_vrs_slot);
              };
              init.set_layout = [deferred, prev_vrs_slot](VkImageLayout l) {
                deferred->setVrsRateLayout(prev_vrs_slot, l);
              };
              actual_concurrent = has_dedicated_compute;
              resolved = (init.image != VK_NULL_HANDLE);
            } else if (access->external_key == "vrs.rate_curr" &&
                       m_deferred_path != nullptr) {
              init.image = m_deferred_path->vrsRateImage(slot_index);
              init.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
              DeferredRenderPath* deferred = m_deferred_path.get();
              init.get_layout = [deferred, slot_index]() {
                return deferred->vrsRateLayout(slot_index);
              };
              init.set_layout = [deferred, slot_index](VkImageLayout l) {
                deferred->setVrsRateLayout(slot_index, l);
              };
              actual_concurrent = has_dedicated_compute;
              resolved = (init.image != VK_NULL_HANDLE);
            } else if (access->external_key == "volumetric_fog.integrated" &&
                       m_volumetric_fog_pass != nullptr) {
              init.image =
                  m_volumetric_fog_pass->integratedVolumeImage(frame_index);
              init.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
              VolumetricFogPass* fog = m_volumetric_fog_pass.get();
              init.get_layout = [fog, frame_index]() {
                return fog->integratedVolumeLayout(frame_index);
              };
              init.set_layout = [fog, frame_index](VkImageLayout l) {
                fog->setIntegratedVolumeLayout(frame_index, l);
              };
              actual_concurrent = has_dedicated_compute;
              resolved = (init.image != VK_NULL_HANDLE);
            }

            if (!resolved) {
              RenderGraphDiagnostic d{};
              d.code = RenderGraphDiagCode::CompileFailed;
              d.severity = RenderGraphDiagSeverity::Error;
              d.node_id = access->node_id;
              d.port_name = access->port_name;
              d.resource_id = access->resource_id;
              d.message =
                  "Cannot emit initial layout transition for unrecognized or "
                  "unavailable external texture '" +
                  access->external_key + "'";
              ext_diags.push_back(std::move(d));
              continue;
            }
            if (on_compute && !actual_concurrent) {
              // Avoid duplicate diagnostic if validateFirstCustomExternalAccesses
              // already flagged this exclusive resource.
              bool already_flagged = false;
              for (const auto& ed : ext_diags) {
                if (ed.resource_id == access->resource_id &&
                    ed.node_id == access->node_id &&
                    ed.port_name == access->port_name) {
                  already_flagged = true;
                  break;
                }
              }
              if (!already_flagged) {
                RenderGraphDiagnostic d{};
                d.code = RenderGraphDiagCode::CompileFailed;
                d.severity = RenderGraphDiagSeverity::Error;
                d.node_id = access->node_id;
                d.port_name = access->port_name;
                d.resource_id = access->resource_id;
                d.message =
                    "First live access to exclusive external texture '" +
                    access->external_key +
                    "' cannot run on AsyncCompute custom pass '" +
                    access->node_id + "'";
                ext_diags.push_back(std::move(d));
              }
              continue;
            }

            if (on_compute &&
                (access->usage == FrameGraphUsage::ColorAttachment ||
                 access->usage == FrameGraphUsage::DepthAttachment ||
                 access->usage == FrameGraphUsage::ShadingRate)) {
              RenderGraphDiagnostic d{};
              d.code = RenderGraphDiagCode::ResourceUsageMismatch;
              d.severity = RenderGraphDiagSeverity::Error;
              d.node_id = access->node_id;
              d.port_name = access->port_name;
              d.resource_id = access->resource_id;
              d.message = "External texture '" + access->external_key +
                          "' usage is incompatible with AsyncCompute queue";
              ext_diags.push_back(std::move(d));
              continue;
            }

            switch (access->usage) {
              case FrameGraphUsage::ColorAttachment:
                init.dst_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                init.dst_access =
                    (access->access == FrameGraphAccessKind::Write)
                        ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
                        : VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
                init.dst_stage =
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
                break;
              case FrameGraphUsage::DepthAttachment:
                init.dst_layout =
                    (access->access == FrameGraphAccessKind::Write)
                        ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                        : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
                init.dst_access =
                    (access->access == FrameGraphAccessKind::Write)
                        ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
                        : VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
                init.dst_stage = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                 VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
                if (access->access != FrameGraphAccessKind::Write) {
                  init.dst_stage |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
                }
                break;
              case FrameGraphUsage::Storage:
                init.dst_layout = VK_IMAGE_LAYOUT_GENERAL;
                init.dst_access =
                    VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
                init.dst_stage =
                    on_compute ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                               : (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                break;
              case FrameGraphUsage::Sampled:
                init.dst_layout =
                    is_depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                             : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                init.dst_access = VK_ACCESS_SHADER_READ_BIT;
                init.dst_stage =
                    on_compute ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
                               : (VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
                break;
              case FrameGraphUsage::TransferSrc:
                init.dst_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                init.dst_access = VK_ACCESS_TRANSFER_READ_BIT;
                init.dst_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
                break;
              case FrameGraphUsage::TransferDst:
                init.dst_layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
                init.dst_access = VK_ACCESS_TRANSFER_WRITE_BIT;
                init.dst_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
                break;
              case FrameGraphUsage::ShadingRate:
                init.dst_layout =
                    VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;
                init.dst_access =
                    VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR;
                init.dst_stage =
                    VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
                break;
              case FrameGraphUsage::IndirectArgs:
                continue;
            }
            candidate_inits.push_back(std::move(init));
          }

          if (ext_diags.empty()) {
            built_from_asset = true;
            m_render_graph_hot_reload->reportRuntimeBuildSucceeded();
            pending_ext_inits = std::move(candidate_inits);
            if (capture_live) {
              active_asset_name = active_asset->name;
              active_asset_generation =
                  m_render_graph_hot_reload->activeGeneration();
              pass_to_node_id.reserve(asset_out.pass_handles.size());
              for (const auto& kv : asset_out.pass_handles) {
                if (kv.second.valid()) {
                  pass_to_node_id[kv.second.index] = kv.first;
                }
              }
            }
          } else {
            LOG_WARN(
                "[RenderSystem] active render graph external initialization "
                "rejected; falling back to MainRenderGraphBuilder ({})",
                ext_diags[0].message.c_str());
            m_render_graph_hot_reload->reportRuntimeBuildFallback(
                std::move(ext_diags));
          }
        } else {
          LOG_WARN(
              "[RenderSystem] active render graph asset compile failed; "
              "falling back to MainRenderGraphBuilder ({})",
              asset_out.diagnostics.empty()
                  ? "unknown"
                  : asset_out.diagnostics[0].message.c_str());
          std::vector<RenderGraphDiagnostic> fb_diags = asset_out.diagnostics;
          if (fb_diags.empty()) {
            RenderGraphDiagnostic d{};
            d.code = RenderGraphDiagCode::CompileFailed;
            d.severity = RenderGraphDiagSeverity::Error;
            d.message = "Active render graph asset compile failed";
            fb_diags.push_back(std::move(d));
          }
          m_render_graph_hot_reload->reportRuntimeBuildFallback(
              std::move(fb_diags));
        }
      }
    }
    if (!pending_ext_inits.empty()) {
      std::vector<PendingExtInit> gfx_inits;
      std::vector<PendingExtInit> comp_inits;
      for (auto& init : pending_ext_inits) {
        if (init.on_compute) {
          comp_inits.push_back(std::move(init));
        } else {
          gfx_inits.push_back(std::move(init));
        }
      }
      auto emit_inits = [](VkCommandBuffer cmd,
                           const std::vector<PendingExtInit>& inits) {
        for (const auto& init : inits) {
          if (init.image == VK_NULL_HANDLE || !init.get_layout ||
              !init.set_layout) {
            continue;
          }
          const VkImageLayout old_layout = init.get_layout();
          if (old_layout == init.dst_layout) {
            continue;
          }
          VkImageMemoryBarrier b{};
          b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
          b.srcAccessMask =
              old_layout == VK_IMAGE_LAYOUT_UNDEFINED
                  ? 0u
                  : (VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
          b.dstAccessMask = init.dst_access;
          b.oldLayout = old_layout;
          b.newLayout = init.dst_layout;
          b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
          b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
          b.image = init.image;
          b.subresourceRange.aspectMask = init.aspect;
          b.subresourceRange.levelCount = 1;
          b.subresourceRange.layerCount = 1;
          const VkPipelineStageFlags src_stage =
              old_layout == VK_IMAGE_LAYOUT_UNDEFINED
                  ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                  : (init.on_compute
                         ? (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                            VK_PIPELINE_STAGE_TRANSFER_BIT)
                         : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
          vkCmdPipelineBarrier(cmd, src_stage, init.dst_stage, 0, 0, nullptr, 0,
                               nullptr, 1, &b);
          init.set_layout(init.dst_layout);
        }
      };
      if (!gfx_inits.empty()) {
        auto prev_prologue = std::move(graphics_prologue);
        graphics_prologue = [prev_prologue = std::move(prev_prologue),
                             gfx_inits = std::move(gfx_inits),
                             emit_inits](VkCommandBuffer cmd) mutable {
          if (prev_prologue) prev_prologue(cmd);
          emit_inits(cmd, gfx_inits);
        };
      }
      if (!comp_inits.empty()) {
        force_compute_ext_wait = true;
        compute_prologue = [comp_inits = std::move(comp_inits),
                            emit_inits](VkCommandBuffer cmd) mutable {
          emit_inits(cmd, comp_inits);
        };
      }
    }
    if (!built_from_asset) {
      viewport_graph.reset();
      MainRenderGraphBuilder::build(viewport_graph, cfg, ext, cbs);
      const FrameGraphCompileResult compiled =
          viewport_graph.compile(compile_opts);
      if (!compiled.ok) {
        LOG_FATAL("[RenderSystem] viewport graph compile failed: {}",
                  static_cast<int>(compiled.reason));
      }
    }
    const FrameGraphAllocateResult allocated =
        m_transient_pool->allocateGraph(viewport_graph, slot_index);
    if (!allocated.ok) {
      LOG_FATAL("[RenderSystem] viewport graph allocate failed: {}",
                static_cast<int>(allocated.reason));
    }
    const FrameGraphPlanBarriersResult planned = viewport_graph.planBarriers();
    if (!planned.ok) {
      LOG_FATAL("[RenderSystem] viewport graph planBarriers failed: {}",
                static_cast<int>(planned.reason));
    }
  }

  vulkan_backend::VulkanFrameGraphExecutor::ExecuteSubmitParams submit_params{};
  submit_params.frame_slot = frame_index % VulkanSync::k_max_frames_in_flight;
  submit_params.async_compute_external_wait_value =
      (cfg.enable_sdfgi_update || force_compute_ext_wait)
          ? m_prev_frame_graphics_timeline
          : 0u;
  submit_params.enable_parallel_recording = run_parallel;
  submit_params.capture_pass_timings = capture_live;
  submit_params.graphics_prologue = std::move(graphics_prologue);
  submit_params.graphics_epilogue = std::move(graphics_epilogue);
  submit_params.compute_prologue = std::move(compute_prologue);

  const vulkan_backend::VulkanFrameGraphExecutor::ExecuteSubmitResult exec_res =
      m_fg_executor->executeAndSubmit(viewport_graph, submit_params);
  if (!exec_res.ok) {
    LOG_FATAL("[RenderSystem] viewport graph executeAndSubmit failed");
  }
  if (capture_live) {
    FrameGraphLiveCaptureMetadata meta{};
    meta.frame_number = m_viewport_graph_frame_counter;
    meta.capture_unix_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count();
    meta.using_custom_asset = built_from_asset;
    meta.active_asset_name = std::move(active_asset_name);
    meta.active_asset_generation = active_asset_generation;
    meta.parallel_recording_enabled = run_parallel;
    meta.parallel_waves_dispatched = exec_res.parallel_waves_dispatched;
    meta.parallel_passes_recorded = exec_res.parallel_passes_recorded;
    meta.command_buffers_submitted = exec_res.command_buffers_submitted;
    if (m_transient_pool) {
      const vulkan_backend::VulkanTransientPoolStats pstats =
          m_transient_pool->stats();
      meta.pool_stats.active_slots = pstats.total_active_slots;
      meta.pool_stats.cached_textures = pstats.total_cached_textures;
      meta.pool_stats.cached_buffers = pstats.total_cached_buffers;
      meta.pool_stats.cache_hits = pstats.total_cache_hits;
      meta.pool_stats.cache_misses = pstats.total_cache_misses;
    }
    meta.pass_to_node_id = std::move(pass_to_node_id);
    meta.pass_cpu_timings = exec_res.pass_timings;
    if (g_runtime_global_context.m_frame_timing != nullptr) {
      const FrameTimingSlot& latest =
          g_runtime_global_context.m_frame_timing->ring().latest();
      if (latest.pass_count > 0u) {
        meta.has_gpu_total = true;
        meta.total_gpu_ms = latest.gpu_ms;
        meta.gpu_zone_timings.reserve(latest.pass_count);
        for (uint32_t pi = 0; pi < latest.pass_count; ++pi) {
          FrameGraphPassGpuTiming gt{};
          gt.zone_name = latest.passes[pi].name;
          gt.gpu_ms = latest.passes[pi].gpu_ms;
          meta.gpu_zone_timings.push_back(std::move(gt));
        }
      }
    }
    auto snap = std::make_shared<FrameGraphLiveSnapshot>(
        buildFrameGraphLiveSnapshot(viewport_graph, meta));
    m_fg_live_snapshot_store.publish(std::move(snap));
  }
  submit_out.ok = true;
  submit_out.final_graphics_timeline = exec_res.final_graphics_timeline;
  submit_out.final_compute_timeline = exec_res.final_compute_timeline;
  return submit_out;
}

void RenderSystem::tickVulkan(float delta_time, uint32_t target_width,
                                uint32_t target_height) {
  InputPresentPhaseTrace phases("render-phases");
  const float render_scale = editorRenderScale();
  if (render_scale < 0.999f) {
    target_width = eastl::max(
        16u, static_cast<uint32_t>(static_cast<float>(target_width) * render_scale));
    target_height = eastl::max(
        16u, static_cast<uint32_t>(static_cast<float>(target_height) * render_scale));
  }

  resizeOffscreenIfNeeded(target_width, target_height);
  flushOffscreenResizeToTarget(target_width, target_height);
  applyDeferredOffscreenResize();
  ensureCameraPreviewOffscreenIfNeeded();
  syncCameraPreviewSkipClear();

  tryPresentCameraPreview();
  phases.mark("resizePreviewMs");

  const rhi::Extent2D offscreen_extent_rhi = m_offscreen->extent();
  const VkExtent2D offscreen_extent{offscreen_extent_rhi.width,
                                    offscreen_extent_rhi.height};
  if (offscreen_extent.width == 0 || offscreen_extent.height == 0) {
    return;
  }
  if (m_defer_viewport_for_texture_residency) {
    m_defer_viewport_for_texture_residency = false;
    requestViewportRedraw();
  }
  if (target_width > 0 && target_height > 0 &&
      (offscreen_extent.width != target_width ||
       offscreen_extent.height != target_height)) {
    return;
  }

  // Player has no editor viewport camera and authorship clicks are off.
  // Skip the per-frame GPU pick rebuild in Player mode.
  const bool authorship_pick =
      playerAuthorshipInputEnabled(g_runtime_global_context.hostMode());

  if (authorship_pick && g_runtime_global_context.m_viewport_pick) {
    g_runtime_global_context.m_viewport_pick->tickDeferredPickRequest();
  }

  if (authorship_pick) {
    pollViewportPickIfActive();
  }
  phases.mark("pickMs");

  VkInstance instance = vkCtx(this)->getInstance();
  if (m_renderdoc_capture) {
    m_renderdoc_capture->beginFrame(instance);
  }

  glm::mat4 view(1.0f);
  glm::mat4 projection(1.0f);
  ProjectionMode projection_mode = ProjectionMode::perspective;
  float projection_transition_t = 0.0f;
  glm::vec3 camera_position(2.0f, 2.0f, 2.0f);
  glm::vec3 camera_forward = glm::normalize(glm::vec3(-1.0f, -1.0f, -1.0f));
  float camera_distance = 6.0f;
  float near_clip = 0.1f;
  float far_clip = 1000.0f;
  float vertical_fov = glm::radians(45.0f);
  float ortho_size = 10.0f;
  bool play_dof_enabled = false;
  float play_dof_near_distance = 5.25f;
  float play_dof_transition = 2.0f;
  float play_dof_amount = 0.55f;
  bool play_dof_far_enabled = false;
  float play_dof_far_distance = 13.0f;
  float play_dof_far_transition = 2.0f;
  const bool player =
      g_runtime_global_context.hostMode() == EngineHostMode::Player;
  if (player) {
    SceneInstance* scene =
        g_runtime_global_context.m_scene_system
            ? g_runtime_global_context.m_scene_system->getActiveInstance()
            : nullptr;
    const float aspect =
        static_cast<float>(offscreen_extent.width) /
        static_cast<float>(eastl::max(1u, offscreen_extent.height));
    ViewportRect play_viewport{};
    play_viewport.origin_x = 0;
    play_viewport.origin_y = 0;
    play_viewport.logical_width = static_cast<float>(offscreen_extent.width);
    play_viewport.logical_height = static_cast<float>(offscreen_extent.height);
    play_viewport.render_width = static_cast<float>(offscreen_extent.width);
    play_viewport.render_height = static_cast<float>(offscreen_extent.height);
    bool used_play_camera = false;
    Vec3 play_lookat_eye;
    Vec3 play_lookat_target;
    const bool has_play_lookat = parseLookatEnv(
        std::getenv("BLUNDER_PLAY_LOOKAT"), play_lookat_eye, play_lookat_target);
    if (has_play_lookat && g_runtime_global_context.isHeadless()) {
      const RenderView rv = computeLookAtRenderView(
          play_lookat_eye, play_lookat_target, play_viewport);
      if (rv.valid) {
        view = rv.view;
        projection = rv.projection;
        projection_mode = rv.projection_mode;
        camera_position = rv.position;
        camera_forward = rv.forward;
        camera_distance = rv.distance;
        near_clip = rv.near_clip;
        far_clip = rv.far_clip;
        vertical_fov = rv.vertical_fov;
        ortho_size = rv.ortho_size;
        invalidateGpuDrivenOcclusion();
        requestViewportRedraw();
        used_play_camera = true;
      }
    }
    if (!used_play_camera && playUsesWorldAabbCamera() && scene != nullptr) {
      if (!scene->hasWorldBounds()) {
        scene->rebuildWorldBoundsFromMeshes();
      }
      if (scene->hasWorldBounds()) {
        const RenderView rv = computeWorldAabbRenderView(
            scene->getWorldBounds(), play_viewport);
        if (rv.valid) {
          view = rv.view;
          projection = rv.projection;
          projection_mode = rv.projection_mode;
          camera_position = rv.position;
          camera_forward = rv.forward;
          camera_distance = rv.distance;
          near_clip = rv.near_clip;
          far_clip = rv.far_clip;
          vertical_fov = rv.vertical_fov;
          ortho_size = rv.ortho_size;
          invalidateGpuDrivenOcclusion();
          requestViewportRedraw();
          used_play_camera = true;
        }
      }
    }
    if (!used_play_camera) {
      ResolvedPlayCamera cam =
          scene ? resolvePlayCameraFromScene(*scene, aspect)
                : ResolvedPlayCamera{};
      if (!cam.ok) {
        pollViewportPresent();
        return;
      }
      {
        static EntityId s_logged_play_camera = k_invalid_entity_id;
        if (s_logged_play_camera != cam.entity_id) {
          s_logged_play_camera = cam.entity_id;
          const Entity* entity = scene->getEntity(cam.entity_id);
          const CameraComponent* cc = scene->getCamera(cam.entity_id);
          LOG_INFO("[RenderSystem] play camera '{}' id={} is_main={}",
                   entity ? entity->getName().c_str() : "?", cam.entity_id,
                   (cc && cc->is_main) ? 1 : 0);
        }
      }
      view = cam.view;
      projection = cam.projection;
      camera_position = cam.position;
      camera_forward = cam.forward;
      near_clip = cam.near_clip;
      far_clip = cam.far_clip;
      vertical_fov = cam.vertical_fov_radians;
      play_dof_enabled = cam.dof_enabled;
      play_dof_near_distance = cam.dof_near_distance;
      play_dof_transition = cam.dof_transition;
      play_dof_amount = cam.dof_amount;
      play_dof_far_enabled = cam.dof_far_enabled;
      play_dof_far_distance = cam.dof_far_distance;
      play_dof_far_transition = cam.dof_far_transition;
    }
  } else if (m_editor_viewport_camera) {
    ViewportRect vp_rect{};
    vp_rect.origin_x = 0;
    vp_rect.origin_y = 0;
    vp_rect.logical_width = static_cast<float>(offscreen_extent.width);
    vp_rect.logical_height = static_cast<float>(offscreen_extent.height);
    vp_rect.render_width = static_cast<float>(offscreen_extent.width);
    vp_rect.render_height = static_cast<float>(offscreen_extent.height);
    vp_rect.window_to_logical_scale = windowToLogicalScale(m_window_system);
    vp_rect.has_window = (m_window_system != nullptr);
    if (m_viewport_layout_source) {
      const ViewportLogicalRect viewport_rect =
          m_viewport_layout_source->getViewportLogicalRect();
      vp_rect.origin_x = viewport_rect.x;
      vp_rect.origin_y = viewport_rect.y;
      if (viewport_rect.width > 0 && viewport_rect.height > 0) {
        vp_rect.logical_width = static_cast<float>(viewport_rect.width);
        vp_rect.logical_height = static_cast<float>(viewport_rect.height);
      }
    }

    SceneInstance* active_scene =
        g_runtime_global_context.m_scene_system != nullptr
            ? g_runtime_global_context.m_scene_system->getActiveInstance()
            : nullptr;
    bool force_redraw = false;
    const RenderView rv = m_editor_viewport_camera->tickViewport(
        delta_time, vp_rect, active_scene, force_redraw);
    if (force_redraw) {
      m_force_viewport_render = true;
    }
    m_current_render_view = rv;

    view = rv.view;
    projection = rv.projection;
    projection_mode = rv.projection_mode;
    projection_transition_t = rv.projection_transition_t;
    camera_position = rv.position;
    camera_forward = rv.forward;
    camera_distance = rv.distance;
    near_clip = rv.near_clip;
    far_clip = rv.far_clip;
    vertical_fov = rv.vertical_fov;
    ortho_size = rv.ortho_size;
  } else if (m_current_render_view.valid) {
    view = m_current_render_view.view;
    projection = m_current_render_view.projection;
    projection_mode = m_current_render_view.projection_mode;
    projection_transition_t = m_current_render_view.projection_transition_t;
    camera_position = m_current_render_view.position;
    camera_forward = m_current_render_view.forward;
    camera_distance = m_current_render_view.distance;
    near_clip = m_current_render_view.near_clip;
    far_clip = m_current_render_view.far_clip;
    vertical_fov = m_current_render_view.vertical_fov;
    ortho_size = m_current_render_view.ortho_size;
  } else {
    view = glm::lookAt(glm::vec3(2.0f, 2.0f, 2.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                       kWorldUp);
    const float aspect = static_cast<float>(offscreen_extent.width) /
                         static_cast<float>(offscreen_extent.height);
    glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 10.0f);
    proj[1][1] *= -1.0f;
    projection = proj;
    far_clip = 10.0f;
  }
  phases.mark("cameraMs");

  ForwardFrameState frame_state{};
  frame_state.view = view;
  frame_state.projection = projection;
  frame_state.camera_position = camera_position;
  frame_state.camera_forward = camera_forward;
  frame_state.camera_distance = camera_distance;
  frame_state.near_clip = near_clip;
  frame_state.far_clip = far_clip;
  frame_state.vertical_fov = vertical_fov;
  frame_state.dof_enabled = play_dof_enabled;
  frame_state.dof_near_distance = play_dof_near_distance;
  frame_state.dof_transition = play_dof_transition;
  frame_state.dof_amount = play_dof_amount;
  frame_state.dof_far_enabled = play_dof_far_enabled;
  frame_state.dof_far_distance = play_dof_far_distance;
  frame_state.dof_far_transition = play_dof_far_transition;
  frame_state.ortho_size = ortho_size;
  frame_state.projection_mode = projection_mode;
  frame_state.projection_transition_t = projection_transition_t;
  frame_state.grid_plane = ForwardGridPlane::xy;
  frame_state.viewport_width = offscreen_extent.width;
  frame_state.viewport_height = offscreen_extent.height;
  if (m_viewport_layout_source != nullptr) {
    auto* slint_layout = static_cast<SlintSystem*>(m_viewport_layout_source);
    slint_layout->syncViewportProjectionMode(
        projection_mode == ProjectionMode::perspective);
  }
  if (m_preview_settings_source != nullptr) {
    const BlinnPhongEditorSettings preview =
        m_preview_settings_source->previewSettings().get();
    frame_state.shading.light_direction = preview.light_direction;
    frame_state.shading.light_color = preview.light_color;
  }
  frame_state.shading.ssao_enabled = false;
  if (m_viewport_layout_source != nullptr) {
    auto* slint_layout = static_cast<SlintSystem*>(m_viewport_layout_source);
    frame_state.shading.froxel_occupancy_heatmap =
        slint_layout->froxelOccupancyHeatmapEnabled();
    frame_state.shading.vrs_rate_mask = slint_layout->vrsRateMaskEnabled();
    if (frame_state.shading.froxel_occupancy_heatmap && !m_deferred_path) {
      static bool s_logged_heatmap_without_deferred = false;
      if (!s_logged_heatmap_without_deferred) {
        s_logged_heatmap_without_deferred = true;
        LOG_WARN(
            "[RenderSystem] Froxel occupancy heatmap is on, but the Viewport "
            "is not on the Deferred path (BLUNDER_EDITOR_DEFERRED=0). Overlay "
            "will not draw.");
      }
    }
  }
  SceneInstance* active_scene = nullptr;
  if (g_runtime_global_context.m_scene_system != nullptr) {
    active_scene = g_runtime_global_context.m_scene_system->getActiveInstance();
  }
  if (active_scene != nullptr) {
    if (const EnvironmentComponent* env = pickEnvironment(*active_scene)) {
      frame_state.world_look_enabled = env->enabled;
      frame_state.world_environment = *env;
      frame_state.paper_look = januaryPaperGlobals();
      frame_state.shading.ssao_enabled = env->enabled && env->ssao_enabled;
      frame_state.shading.ssao_radius = env->ssao_radius;
      frame_state.shading.ssao_strength = env->ssao_strength;
    }
  }
  frame_state.lighting_scene = active_scene;
  frame_state.live_scene_lighting = true;
  frame_state.shadow_caster_id = k_invalid_entity_id;
  glm::vec3 shadow_light_dir = glm::normalize(glm::vec3(0.45f, 0.7f, 0.55f));
  if (active_scene != nullptr) {
    frame_state.shadow_caster_id = pickDirectionalShadowCaster(*active_scene);
    if (isValid(frame_state.shadow_caster_id)) {
      const Vec3 emit =
          lightWorldEmit(active_scene->getWorldMatrix(frame_state.shadow_caster_id));
      // lookAt is -Z forward. Pass emit (sun onto the scene), not shading L,
      // or the ortho camera sits under the floor and the 1024 map stays empty.
      shadow_light_dir = emit;
    }
  }
  const bool host_is_player =
      g_runtime_global_context.hostMode() == EngineHostMode::Player;
  if (active_scene != nullptr) {
    frame_state.local_shadows = pickLocalShadowCasters(*active_scene);
  }
  frame_state.mesh_shadows = m_mesh_shadows.get();
  const bool has_shadow_casters =
      isValid(frame_state.local_shadows.directional) ||
      frame_state.local_shadows.point_count > 0 ||
      frame_state.local_shadows.spot_count > 0;
  frame_state.shadows_enabled =
      has_shadow_casters && (host_is_player || !editorShadowsForcedOff());

  glm::vec3 shadow_focus(0.0f);
  float shadow_ortho_half_extent = k_shadow_ortho_half_extent;
  float shadow_view_distance = 30.0f;
  float shadow_near_plane = k_shadow_near_plane;
  float shadow_far_plane = k_shadow_far_plane;
  if (active_scene != nullptr && active_scene->hasWorldBounds()) {
    const AABB& bounds = active_scene->getWorldBounds();
    shadow_focus = bounds.center();
    const DirectionalShadowPlacement place =
        computeDirectionalShadowPlacementFromAABB(bounds, shadow_light_dir);
    shadow_ortho_half_extent = place.ortho_half_extent;
    shadow_view_distance = place.view_distance;
    shadow_near_plane = place.near_plane;
    shadow_far_plane = place.far_plane;
  }

  computeDirectionalLightMatrices(
      shadow_light_dir, shadow_focus, shadow_ortho_half_extent,
      shadow_near_plane, shadow_far_plane, frame_state.light_view,
      frame_state.light_projection, frame_state.light_view_projection,
      shadow_view_distance);

  const bool viewport_target_changed =
      target_width != m_last_viewport_target_w ||
      target_height != m_last_viewport_target_h;
  const bool camera_changed =
      !matricesNearlyEqual(view, m_last_viewport_view) ||
      !matricesNearlyEqual(projection, m_last_viewport_projection);
  const bool scene_changed =
      m_viewport_render_generation != m_last_rendered_viewport_generation ||
      active_scene != m_last_rendered_scene_instance;
  // Player camera always moves; the packed mesh *set* does not. Treating Player
  // as never-static rebuilt VSM casters and lighting masks every frame.
  frame_state.scene_static = !scene_changed;
  const bool heatmap_changed = frame_state.shading.froxel_occupancy_heatmap !=
                               m_last_rendered_froxel_heatmap;
  const bool vrs_mask_changed =
      frame_state.shading.vrs_rate_mask != m_last_rendered_vrs_rate_mask;
  const bool sdfgi_debug_changed =
      m_sdfgi_slice_debug != m_last_rendered_sdfgi_slice_debug;
  uint32_t packed_instances = 0;
  uint32_t packed_batches = 0;
  uint32_t surviving_cmds = 0;
  if (m_gpu_driven_renderer) {
    packed_instances = m_gpu_driven_renderer->instanceCount();
    packed_batches = m_gpu_driven_renderer->batchCount();
    surviving_cmds = m_gpu_driven_renderer->survivingIndirectCount();
    if (packed_instances == 0) {
      surviving_cmds = 0;
    }
  }
  publishFrameTimingCounts(frame_state, packed_instances, packed_batches,
                           surviving_cmds);
  // Programmatic LOOKAT / AABB snaps change the view without pointer
  // interaction. Skipping that record keeps presenting the origin-grid
  // frame while Unique gizmos sit on the courtyard.
  const bool skip_camera_only_zero_copy = false;
  // Texture residency sets the dirty bit from pumpTextureLoader, which runs
  // before this idle check. Returning here left draws on the fallback slot,
  // and the coverage clip then deleted untextured birch cards.
  const bool textures_dirty = m_mesh_draw_textures_dirty;
  if (textures_dirty) {
    refreshMeshDrawTextures();
    m_mesh_draw_textures_dirty = false;
  }
  if (host_is_player) {
    static uint32_t s_play_draw_log = 0;
    if (s_play_draw_log < 8u || (s_play_draw_log % 240u) == 0u) {
      LOG_INFO("[Play] opaque={} transparent={} gpu_draws={} packed_batches={}",
               static_cast<uint32_t>(m_draw_table.opaqueCount()),
               static_cast<uint32_t>(m_draw_table.transparentCount()),
               static_cast<uint32_t>(m_draw_table.gpuDrivenCount()),
               packed_batches);
    }
    ++s_play_draw_log;
  }
  // Idle editor and idle Play share this. A pose write or a camera move
  // still records. Re-recording se-world while the follow camera and the
  // characters are still is the Debug frame cost.
  uint64_t light_fingerprint = 14695981039346656037ull;
  if (frame_state.lighting_scene != nullptr) {
    frame_state.lighting_scene->forEachLight(
        [&](EntityId id, const LightComponent& light) {
          const uint32_t intensity_bits =
              *reinterpret_cast<const uint32_t*>(&light.intensity);
          const uint32_t fog_energy_bits =
              *reinterpret_cast<const uint32_t*>(&light.volumetric_fog_energy);
          const uint32_t shadow_blur_bits =
              *reinterpret_cast<const uint32_t*>(&light.shadow_blur);
          const uint32_t angular_distance_bits =
              *reinterpret_cast<const uint32_t*>(&light.angular_distance);
          light_fingerprint ^= static_cast<uint64_t>(id) ^
                               (light.enabled ? 1ull : 0ull) ^
                               (static_cast<uint64_t>(light.type) << 32) ^
                               intensity_bits ^
                               (static_cast<uint64_t>(fog_energy_bits) << 16) ^
                               (static_cast<uint64_t>(shadow_blur_bits) << 24) ^
                               (static_cast<uint64_t>(angular_distance_bits) << 40);
          light_fingerprint *= 1099511628211ull;
        });
  }
  const bool lights_changed =
      light_fingerprint != m_recorded_light_fingerprint;
  const bool dof_changed =
      frame_state.dof_enabled != m_last_rendered_dof_enabled ||
      std::fabs(frame_state.dof_amount - m_last_rendered_dof_amount) > 1e-4f ||
      std::fabs(frame_state.dof_near_distance - m_last_rendered_dof_near) > 1e-3f ||
      frame_state.dof_far_enabled != m_last_rendered_dof_far_enabled ||
      std::fabs(frame_state.dof_far_distance - m_last_rendered_dof_far_distance) > 1e-3f ||
      std::fabs(frame_state.dof_far_transition - m_last_rendered_dof_far_transition) > 1e-3f;
  const bool world_still = !textures_dirty && !m_force_viewport_render &&
                           !viewport_target_changed && !camera_changed &&
                           !scene_changed && !heatmap_changed &&
                           !vrs_mask_changed && !sdfgi_debug_changed &&
                           !m_pose_dirty && !lights_changed && !dof_changed;
  if (world_still) {
    m_pose_dirty = false;
    phases.flag("skip", 1);
    harvestReadyGpuTimestamps(vkSync(this), m_gpu_driven_renderer.get());
    pollViewportPresent();
    return;
  }
  m_pose_dirty = false;
  m_recorded_light_fingerprint = light_fingerprint;

  if (authorship_pick && m_overlay_system && active_scene != nullptr) {
    m_overlay_system->rebuildPickInstancesIfNeeded(*active_scene, *this);
  }

  if (skip_camera_only_zero_copy) {
    phases.flag("skip", 2);
    pollViewportPresent();
    return;
  }

  // Two frames in flight and one of the two images is pinned as the Slint-bound
  // texture, so exactly one slot is recordable. Bind whatever the GPU finished
  // before claiming that slot: tryBeginRecordingSlot() gates on the same
  // slotReached() the presenter needs, so without this the recorder always wins
  // the race and overwrites the finished image before it is ever shown. Orbit
  // then submits at the GPU rate while the Viewport shows one frame per drag.
  pollViewportPresent();

  uint64_t bound_vk = 0;
  if (usesZeroCopyViewport() && m_viewport_layout_source != nullptr) {
    bound_vk = static_cast<SlintSystem*>(m_viewport_layout_source)
                   ->boundViewportVkImage();
    if (OffscreenRenderTarget* offscreen = vkOffscreenRt(this)) {
      const uint64_t write_vk = reinterpret_cast<uint64_t>(
          offscreen->getImage(m_current_frame));
      if (bound_vk != 0 && write_vk == bound_vk) {
        const uint32_t other =
            (m_current_frame + 1u) % VulkanSync::k_max_frames_in_flight;
        const uint64_t other_vk =
            reinterpret_cast<uint64_t>(offscreen->getImage(other));
        if (other_vk != bound_vk) {
          m_current_frame = other;
        }
      }
    }
  }

  if (!tryBeginRecordingSlot(m_current_frame)) {
    phases.flag("skip", 3);
    harvestReadyGpuTimestamps(vkSync(this), m_gpu_driven_renderer.get());
    pollViewportPresent();
    if (m_viewport_render_generation != m_last_rendered_viewport_generation) {
      m_force_viewport_render = true;
    }
    return;
  }
  phases.mark("beginSlotMs");

  if (OffscreenRenderTarget* offscreen = vkOffscreenRt(this)) {
    offscreen->setActiveBufferIndex(m_current_frame);
  }

  JobSystem* draw_jobs = resolveJobSystem();
  eastl::vector<ForwardOpaqueDraw>& opaque_draws = m_opaque_forward_scratch;
  opaque_draws.clear();
  m_draw_table.buildForwardOpaqueDraws(opaque_draws, draw_jobs);

  eastl::vector<ForwardOpaqueDraw>& transparent_draws =
      m_transparent_forward_scratch;
  transparent_draws.clear();
  m_draw_table.buildSortedTransparentDraws(frame_state.camera_position,
                                           transparent_draws,
                                           m_transparent_sort_scratch,
                                           /*include_bone_palette=*/true,
                                           draw_jobs);

  phases.mark("drawListMs");
  uint32_t preview_width = 0;
  uint32_t preview_height = 0;
  bool preview_recorded = false;
  ViewportGraphSubmitResult exec_result{};
  {
    PhysicsFrameTimer record_timer(&PhysicsFrameTrace::record_ms);
    auto graphics_prologue = [&](VkCommandBuffer cmd) {
      if (FrameTimingService* timing =
              g_runtime_global_context.m_frame_timing.get()) {
        timing->beginGpuSlot(cmd, m_current_frame);
      }
      if (m_overlay_system) {
        m_overlay_system->begin_sync(frame_state, m_current_frame);
      }
    };
    auto graphics_epilogue = [&](VkCommandBuffer cmd) {
      preview_recorded = recordCameraPreviewPass(
          cmd, frame_state, opaque_draws, transparent_draws, m_current_frame,
          preview_width, preview_height);
      if (FrameTimingService* timing =
              g_runtime_global_context.m_frame_timing.get()) {
        timing->collectTracy(cmd);
      }
    };

    // Editor viewport shading + overlays + Copy Sink (ADR 0067 / 0068 / 0069 / 0080).
    // Camera Preview runs in the Graphics epilogue after the viewport graph.
    exec_result = recordAndSubmitViewportGraph(
        frame_state, opaque_draws.data(),
        static_cast<uint32_t>(opaque_draws.size()), transparent_draws.data(),
        static_cast<uint32_t>(transparent_draws.size()), m_current_frame,
        host_is_player, graphics_prologue, graphics_epilogue);
    if (m_deferred_path && m_viewport_layout_source != nullptr &&
        !host_is_player) {
      static_cast<SlintSystem*>(m_viewport_layout_source)
          ->syncFroxelViewportStats(
              m_deferred_path->froxelDroppedLightAssignments(),
              m_deferred_path->froxelDroppedLightAssignmentsTotal());
    }
  }
  phases.mark("recordMs");

  vkSync(this)->setSlotValue(m_current_frame,
                             exec_result.final_graphics_timeline);
  vkSync(this)->setComputeSlotValue(m_current_frame,
                                    exec_result.final_compute_timeline);
  m_prev_frame_graphics_timeline = exec_result.final_graphics_timeline;
  if (m_transient_pool) {
    m_transient_pool->notifySubmitted(exec_result.final_graphics_timeline,
                                      exec_result.final_compute_timeline);
  }
  if (m_custom_pass_runtime) {
    m_custom_pass_runtime->notifySubmitted(exec_result.final_graphics_timeline,
                                           exec_result.final_compute_timeline);
  }
  phases.mark("submitMs");

  if (preview_recorded) {
    m_camera_preview_readback_pending = true;
    m_camera_preview_readback_slot = m_current_frame;
    m_camera_preview_readback_w = preview_width;
    m_camera_preview_readback_h = preview_height;
  }

  const bool zero_copy_viewport = usesZeroCopyViewport();
  if (zero_copy_viewport) {
    notifyZeroCopySubmitted(m_current_frame, offscreen_extent.width,
                            offscreen_extent.height);
    pollViewportPresent();
  } else if (m_viewport_bridge) {
    m_viewport_bridge->notifyGpuSubmitted(m_current_frame, offscreen_extent.width,
                                          offscreen_extent.height);
    // Async readback: do NOT block on the timeline here. pollAndPresent() polls
    // the slot value to check if any previous frame's staging copy has completed.
    pollViewportPresent();
  }
  phases.mark("presentPollMs");

  if (m_viewport_layout_source != nullptr) {
    static_cast<SlintSystem*>(m_viewport_layout_source)->syncViewportProjectionMode(
        projection_mode == ProjectionMode::perspective);
  }

  if (m_renderdoc_capture) {
    m_renderdoc_capture->endFrame(instance);
  }

  m_last_viewport_view = view;
  m_last_viewport_projection = projection;
  m_last_viewport_target_w = target_width;
  m_last_viewport_target_h = target_height;
  m_last_rendered_viewport_generation = m_viewport_render_generation;
  m_last_rendered_froxel_heatmap = frame_state.shading.froxel_occupancy_heatmap;
  m_last_rendered_vrs_rate_mask = frame_state.shading.vrs_rate_mask;
  m_last_rendered_dof_enabled = frame_state.dof_enabled;
  m_last_rendered_dof_amount = frame_state.dof_amount;
  m_last_rendered_dof_near = frame_state.dof_near_distance;
  m_last_rendered_dof_far_enabled = frame_state.dof_far_enabled;
  m_last_rendered_dof_far_distance = frame_state.dof_far_distance;
  m_last_rendered_dof_far_transition = frame_state.dof_far_transition;
  m_last_rendered_sdfgi_slice_debug = m_sdfgi_slice_debug;
  m_last_rendered_scene_instance = active_scene;
  m_force_viewport_render = false;

  m_current_frame = (m_current_frame + 1) % VulkanSync::k_max_frames_in_flight;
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
