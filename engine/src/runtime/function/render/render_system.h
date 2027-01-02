#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <functional>

#include "EASTL/array.h"
#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"
#include <glm/vec3.hpp>

#include <cgltf.h>

#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"
#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"
#include "runtime/function/render/gpu_driven/gpu_driven_types.h"
#include "runtime/function/render/gizmo/transform_gizmo_types.h"
#include "runtime/function/render/render_draw_table.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_math.h"

#include "runtime/function/render/vulkan/vulkan_sync.h"

#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class Event;
class AssetManager;
class DeferredRenderPath;
class ForwardRenderPath;
class GpuDrivenRenderer;
class IEditorViewportCamera;
class JobSystem;
class OverlaySystem;
class PlaySessionController;
class SceneInstance;
class SsaOPass;
class DofPass;
class SdfgiCascadePass;
class VolumetricFogPass;
class GpuMesh;
class MeshShadowSystem;
class RenderDocCapture;
class RenderGraphHotReloadManager;
class ShadowMapTarget;
class MaterialAsset;
class MeshAsset;
class Texture2DAsset;
class TextureLoader;
class MeshLoader;
class VulkanBuffer;
class VulkanPipeline;
class VulkanTexture;
class VulkanSync;
class WindowSystem;
class SlintSystem;
class UiHost;
class UIViewportBridge;
class IViewportSink;

namespace rhi {
class IGraphicsPipeline;
class IOffscreenRenderTarget;
class IRenderBackend;
}  // namespace rhi

namespace vulkan_backend {
class VulkanCustomPassRuntime;
class VulkanFrameGraphExecutor;
class VulkanGraphicsPipeline;
class VulkanTransientPool;
}

struct Vertex;
struct ForwardOpaqueDraw;
struct ForwardFrameState;

/// Per-RenderSystem cache owned by RenderSystem and populated by
/// scene_render_bridge to avoid process-global static state across instances.
struct ISceneRenderSyncCache {
  virtual ~ISceneRenderSyncCache() = default;
  virtual void reset() = 0;
};

struct RenderSystemInitInfo {
  AssetManager* asset_manager{nullptr};
  WindowSystem* window_system{nullptr};
  bool enable_validation{true};
  /// Used for editor-camera viewport rect queries (layout from Slint).
  SlintSystem* viewport_layout_source{nullptr};
  /// Live Blinn-Phong / SSAO preview parameters (C++ SSOT via UiHost).
  UiHost* preview_settings_source{nullptr};
  UIViewportBridge* viewport_bridge{nullptr};
  IViewportSink* viewport_sink{nullptr};
};

/// Raw engine Vulkan handles for the Slint shared-device renderer. Handles are
/// reinterpret_cast'd to uint64_t so the UI layer (and the Slint C FFI) need not
/// depend on Vulkan headers. `valid` is false on the D3D12 skeleton backend.
struct SharedVulkanHandles {
  uint64_t instance{0};
  uint64_t physical_device{0};
  uint64_t device{0};
  uint32_t graphics_queue_family{0};
  bool valid{false};
};

/// Runtime renderer.
///
/// The engine no longer owns a window swapchain. Slint's Skia renderer is in
/// charge of presenting to the HWND. Each frame this system:
///   1. assembles a forward draw list and records the viewport Scene plus
///      overlay/copy Passes through Frame graph execute (Copy is the Sink),
///   2. submits the command buffer signaling a timeline value and polls
///      previous slots asynchronously (no blocking stall), and
///   3. pushes the latest completed RGBA8 pixels into the viewport presenter.
class BLUNDER_CORE_API RenderSystem final {
 public:
  RenderSystem();
  ~RenderSystem();
  RenderSystem(const RenderSystem&) = delete;
  RenderSystem& operator=(const RenderSystem&) = delete;

  void initialize(const RenderSystemInitInfo& info);
  void shutdown();

  /// Creates only the GPU backend (Vulkan device/allocator/sync). Lets the
  /// engine's Vulkan device exist before the Slint renderer is created, so the
  /// UI can adopt it (shared-device / zero-copy viewport). Idempotent; a later
  /// initialize() reuses the backend created here.
  void initializeBackend(const RenderSystemInitInfo& info);

  /// Engine Vulkan handles for the Slint shared-device renderer. Valid only
  /// after initializeBackend()/initialize() on the Vulkan backend.
  SharedVulkanHandles getSharedVulkanHandles() const;

  void tick(float delta_time, uint32_t target_width, uint32_t target_height);
  void onEvent(Event& event);

  VulkanTexture* ensureTextureUploaded(const Texture2DAsset* texture_asset);
  uint32_t textureUploadInFlightCount() const;
  /// Scene drop: in-flight Texture Loader completions must not write dropped images.
  void dropInFlightTextures();
  /// Scene drop: in-flight Mesh Loader completions must not bind dropped meshes.
  void dropInFlightMeshes();
  /// Poll Mesh Loader and bind streamed CPU meshes. True if a GpuMesh uploaded.
  /// `budget_override` 0 uses MeshLoader::gpuBudget(); ~0u drains the pending queue.
  bool pumpMeshLoader(SceneInstance* scene_instance, uint32_t budget_override = 0);
  /// Finish CPU mesh Jobs and upload every pending GpuMesh. Used so Play's first
  /// presented frames are not 50 ticks of full large-scene GPU-driven packs.
  uint32_t drainGpuMeshUploads(SceneInstance* scene_instance);
  GpuMesh* getOrUploadGpuMesh(const MeshAsset* mesh_asset);
  GpuMesh* getOrUploadGpuMeshByKey(const eastl::string& cache_key,
                                   const void* vertex_bytes,
                                   size_t vertex_byte_size, const uint32_t* indices,
                                   size_t index_count);
  GpuMesh* findUploadedGpuMesh(const eastl::string& cache_key) const;
  GpuMesh* updateOrUploadSkinnedGpuMesh(const eastl::string& base_cache_key,
                                        const void* vertex_bytes,
                                        size_t vertex_byte_size,
                                        const uint32_t* indices,
                                        size_t index_count);
  /// CPU-skinned `#skinned` GPU mesh when present (same vertex layout as bind).
  GpuMesh* gpuMeshForEditorOverlay(const MeshAsset* mesh_asset);

  /// Drop all uploaded GPU meshes (Editor Asset Hot Reload after Mesh Reimport).
  void invalidateAllGpuMeshes() { clearGpuMeshes(); }
  /// Monotonic counter bumped whenever a GpuMesh is inserted into or cleared
  /// from the GPU mesh catalog.
  uint64_t gpuMeshCatalogGeneration() const {
    return m_gpu_mesh_catalog_generation;
  }
  /// Monotonic counter bumped whenever refreshMeshDrawTextures() updates a
  /// resident texture pointer on active mesh draws.
  uint64_t textureResidencyGeneration() const {
    return m_texture_residency_generation;
  }

  /// Headless test seam: register a prebuilt GpuMesh (e.g. createNullBackendStub)
  /// for a MeshAsset without a Vulkan device.
  GpuMesh* registerGpuMeshForHeadlessTest(const MeshAsset* mesh_asset,
                                          eastl::unique_ptr<GpuMesh> gpu_mesh);
  GpuMesh* findUploadedGpuMeshByAssetId(uint64_t asset_id) const;
  GpuMesh* findUploadedSkinnedGpuMeshByAssetId(uint64_t asset_id,
                                               bool gpu_skinned) const;
  void registerUploadedSkinnedGpuMeshAssetId(uint64_t asset_id,
                                             bool gpu_skinned, GpuMesh* mesh);

  bool addOpaqueMeshDraw(
      GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
      VulkanTexture* base_color_texture, VulkanTexture* metallic_roughness_texture,
      VulkanTexture* normal_texture, VulkanTexture* occlusion_texture,
      const glm::mat4& model, float alpha_cutoff = 0.5f,
      cgltf_alpha_mode alpha_mode = cgltf_alpha_mode_opaque, bool double_sided = false,
      eastl::vector<glm::mat4> gpu_bone_palette = {},
      EntityId entity_id = k_invalid_entity_id,
      const AABB* local_bounds = nullptr);
  bool addTransparentMeshDraw(
      GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
      VulkanTexture* base_color_texture, VulkanTexture* metallic_roughness_texture,
      VulkanTexture* normal_texture, VulkanTexture* occlusion_texture,
      const glm::mat4& model, float alpha_cutoff = 0.5f, bool double_sided = false,
      eastl::vector<glm::mat4> gpu_bone_palette = {},
      EntityId entity_id = k_invalid_entity_id,
      const AABB* local_bounds = nullptr);
  bool addGpuDrivenDraw(GpuMesh* gpu_mesh, eastl::shared_ptr<MaterialAsset> material,
                        VulkanTexture* base_color_texture,
                        VulkanTexture* metallic_roughness_texture,
                        VulkanTexture* normal_texture,
                        VulkanTexture* occlusion_texture, const glm::mat4& model,
                        float alpha_cutoff, cgltf_alpha_mode alpha_mode,
                        bool double_sided, EntityId entity_id,
                        const AABB* local_bounds = nullptr);
  void clearOpaqueMeshDraws();
  void clearTransparentMeshDraws();
  void clearGpuDrivenDraws();
  void clearAllMeshDraws();
  void reserveMeshDraws(size_t expected_mesh_count);
  void beginGpuDrivenDrawBatch();
  void endGpuDrivenDrawBatch();
  bool hasMeshDraw(EntityId entity_id) const;
  bool removeMeshDraw(EntityId entity_id);
  /// Bump when the GPU-driven draw *set* changes (add/remove/material). Pose
  /// patches update packed instances in place and must not bump, or large-scene
  /// copy/sort/pack runs every walk frame.
  void bumpGpuDrivenDrawGeneration() { ++m_gpu_driven_draw_generation; }
  uint64_t gpuDrivenDrawGeneration() const { return m_gpu_driven_draw_generation; }
  /// Patch model / GPU skin palette on an already-synced draw via O(1) slot
  /// lookup. Returns true iff model, mesh, or bone palette actually changed.
  bool updateMeshDrawPose(EntityId entity_id, const glm::mat4& model,
                          GpuMesh* gpu_mesh,
                          eastl::vector<glm::mat4> gpu_bone_palette);
  /// Batch pose-only update for unskinned entities (delegates to
  /// RenderDrawTable::updatePosesBatch + GpuDrivenRenderer / MeshShadowSystem
  /// batch helpers).
  bool updateMeshDrawPosesBatch(const RenderPosePatch* patches, size_t count,
                                JobSystem* job_system = nullptr);

  /// Optional JobSystem override for parallel draw extraction and batch pose
  /// updates. Setting nullptr forces serial execution even when
  /// g_runtime_global_context has a live JobSystem.
  void setJobSystem(JobSystem* job_system);
  void clearJobSystemOverride();
  JobSystem* jobSystem() const { return m_job_system_override; }
  JobSystem* resolveJobSystem() const;
  void markPickInstancesDirty();
  uint64_t pickInstancesDirtyMarkCount() const {
    return m_pick_dirty_mark_count;
  }
  size_t opaqueMeshDrawCount() const { return m_draw_table.opaqueCount(); }
  size_t transparentMeshDrawCount() const {
    return m_draw_table.transparentCount();
  }
  size_t gpuDrivenDrawCount() const { return m_draw_table.gpuDrivenCount(); }
  const RenderDrawTable& drawTable() const { return m_draw_table; }
  bool findDrawModelForEntity(EntityId entity_id, glm::mat4& out_model) const;
  const GpuMesh* findDrawGpuMeshForEntity(EntityId entity_id) const;
  GpuMesh* findDrawGpuMeshForEntityMutable(EntityId entity_id);
  const MaterialAsset* findDrawMaterialForEntity(EntityId entity_id) const;
  bool findForwardSlotIndexForEntity(EntityId entity_id,
                                     uint32_t& out_slot_index) const;
  ISceneRenderSyncCache* sceneRenderSyncCache() const {
    return m_scene_render_sync_cache.get();
  }
  void setSceneRenderSyncCache(eastl::unique_ptr<ISceneRenderSyncCache> cache);
  /// Poll TextureLoader before draw collection so resolveTexture sees residents.
  /// True if a copy adopted a resident image since the last pump.
  bool pumpTextureLoader();
  /// Re-bind draw texture pointers from materials after residency flips mid-frame.
  void refreshMeshDrawTextures();
  bool canReuseMeshDrawList(const SceneInstance* scene, uint64_t scene_generation,
                            bool gpu_meshes_uploaded, bool world_matrices_dirty,
                            bool pose_overlay, bool placement_preview) const;
  bool canReuseMeshDrawListTopology(const SceneInstance* scene,
                                    uint64_t mesh_topology_generation,
                                    bool gpu_meshes_uploaded,
                                    bool world_matrices_dirty,
                                    bool pose_overlay,
                                    uint64_t pose_overlay_generation,
                                    bool placement_preview) const;
  void recordMeshDrawListSync(SceneInstance* scene, uint64_t scene_generation,
                              bool pose_overlay, bool placement_preview);
  void recordMeshDrawListSync(SceneInstance* scene, uint64_t scene_generation,
                              uint64_t mesh_topology_generation,
                              bool pose_overlay,
                              uint64_t pose_overlay_generation,
                              bool placement_preview,
                              const PlaySessionController* pose_overlay_session =
                                  nullptr);
  bool syncedHadPoseOverlay() const { return m_synced_had_pose_overlay; }
  uint64_t syncedPoseOverlayGeneration() const {
    return m_synced_pose_overlay_generation;
  }
  const PlaySessionController* syncedPoseOverlaySession() const {
    return m_synced_pose_overlay_session;
  }
  void recordSyncedPoseOverlay(
      const PlaySessionController* pose_overlay_session, bool pose_overlay,
      uint64_t pose_overlay_generation);
  void invalidateMeshDrawListSync();
  uint32_t meshDrawListRebuildCount() const {
    return m_mesh_draw_list_rebuild_count;
  }
  void markMeshDrawTexturesDirty() { m_mesh_draw_textures_dirty = true; }
  VulkanTexture* getFallbackTexture() const { return m_fallback_texture; }

  void setEditorViewportCamera(IEditorViewportCamera* camera);
  IEditorViewportCamera* editorViewportCamera() const {
    return m_editor_viewport_camera;
  }
  RenderView activeViewportRenderView() const;
  void submitExternalRenderView(const RenderView& view) {
    m_current_render_view = view;
  }
  uint64_t getViewportRenderGeneration() const {
    return m_viewport_render_generation;
  }
  EntityId pickEntityAtWindowPosition(float window_x, float window_y);
  eastl::vector<EntityId> pickAllEntitiesAtWindowPosition(float window_x,
                                                         float window_y);

  /// Frames the active scene once the viewport has a valid size (see tick).
  void requestSceneCameraFocus();
  /// Drop previous-frame GPU-driven Hi-Z after an editor camera snap / look-at
  /// so a courtyard close-up cannot false-occlude the zoomed-out mesh.
  void invalidateGpuDrivenOcclusion();

  /// Live document changed: force a Viewport record (idle skip would keep the
  /// previous offscreen) and snap the editor camera to the new scene bounds.
  void notifyActiveSceneChanged();

  void setTransformGizmoMode(TransformGizmoMode mode);
  TransformGizmoMode getTransformGizmoMode() const;
  void toggleTransformGizmoSpace();
  bool isTransformGizmoSpaceGlobal() const;
  bool isTransformGizmoDragging() const;
  bool isTranslateModalSessionActive() const;
  bool areSceneGizmosVisible() const;
  void toggleSceneGizmosVisible();
  bool areCollisionGizmosVisible() const;
  void toggleCollisionGizmosVisible();
  /// Forces the next viewport offscreen pass (gizmo mode/space, overlays, etc.).
  void requestViewportRedraw();
  rhi::IRenderBackend* getRenderBackend() const { return m_backend.get(); }
  rhi::IOffscreenRenderTarget* getOffscreenTarget() const {
    return m_offscreen.get();
  }
  /// CPU readback of the current Play-rule / viewport color target.
  bool readbackOffscreenRgba(eastl::vector<uint8_t>& out_rgba, uint32_t& out_width,
                             uint32_t& out_height);
  bool isVulkanBackend() const;
  OverlaySystem* getOverlaySystem() const { return m_overlay_system.get(); }
  bool viewportUsesDeferredPath() const { return m_deferred_path != nullptr; }
  bool vrsAttachmentEnabled() const;
  bool fragmentShadingRateExtensionEnabled() const;
  void vrsTexelSize(uint32_t* width, uint32_t* height) const;
  eastl::string physicalDeviceName() const;

  void setSdfgiSliceDebug(const SdfgiSliceDebugSettings& settings);
  const SdfgiSliceDebugSettings& sdfgiSliceDebug() const {
    return m_sdfgi_slice_debug;
  }
  SdfgiCascadePass* sdfgiCascadePass() const {
    return m_sdfgi_cascade_pass.get();
  }

  /// Opt-in .rendergraph asset override for the main viewport graph.
  /// When unset or cleared, RenderSystem executes MainRenderGraphBuilder verbatim.
  bool setActiveRenderGraphAsset(const eastl::string& path);
  bool setActiveRenderGraphAssetFromText(const eastl::string& text,
                                         const eastl::string& base_dir = {});
  void clearActiveRenderGraphAsset();
  const eastl::string& activeRenderGraphPath() const {
    return m_active_render_graph_path;
  }
  bool isRenderGraphAssetOverrideActive() const {
    return !m_active_render_graph_path.empty() || m_active_render_graph_in_memory;
  }
  MainRenderGraphConfig currentViewportGraphConfig() const;
  FrameGraphLiveSnapshotStore& frameGraphLiveSnapshots() {
    return m_fg_live_snapshot_store;
  }
  const FrameGraphLiveSnapshotStore& frameGraphLiveSnapshots() const {
    return m_fg_live_snapshot_store;
  }
  const FrameGraphNodeRegistry& frameGraphNodeRegistry() const {
    return m_fg_node_registry;
  }
  const RenderGraphHotReloadManager* renderGraphHotReload() const {
    return m_render_graph_hot_reload.get();
  }

 private:
  void initializeVulkanPath(const RenderSystemInitInfo& info);
  void initializeD3D12SkeletonPath(const RenderSystemInitInfo& info);
  void initializeTextureLoader();
  void tickVulkan(float delta_time, uint32_t target_width,
                  uint32_t target_height);
  void buildViewportDrawLists(
      const glm::vec3& camera_position,
      eastl::vector<ForwardOpaqueDraw>& opaque_draws,
      eastl::vector<ForwardOpaqueDraw>& transparent_draws);
  struct ViewportGraphSubmitResult {
    bool ok{false};
    uint64_t final_graphics_timeline{0};
    uint64_t final_compute_timeline{0};
  };
  ViewportGraphSubmitResult recordAndSubmitViewportGraph(
      const ForwardFrameState& frame_state,
      const ForwardOpaqueDraw* opaque_draws, uint32_t opaque_draw_count,
      const ForwardOpaqueDraw* transparent_draws,
      uint32_t transparent_draw_count, uint32_t frame_index,
      bool host_is_player,
      std::function<void(VkCommandBuffer)> graphics_prologue,
      std::function<void(VkCommandBuffer)> graphics_epilogue);
  void tickD3D12Skeleton(float delta_time, uint32_t target_width,
                         uint32_t target_height);

  void resizeOffscreenIfNeeded(uint32_t width, uint32_t height);
  void applyDeferredOffscreenResize();
  /// Applies pending offscreen resize immediately when Slint target size is stable.
  void flushOffscreenResizeToTarget(uint32_t target_width, uint32_t target_height);
  void resizeViewportReadback(uint32_t width, uint32_t height);
  void clearGpuMeshes();

  AssetManager* m_asset_manager{nullptr};
  WindowSystem* m_window_system{nullptr};
  SlintSystem* m_viewport_layout_source{nullptr};
  UiHost* m_preview_settings_source{nullptr};
  UIViewportBridge* m_viewport_bridge{nullptr};
  IViewportSink* m_viewport_sink{nullptr};
  eastl::unique_ptr<rhi::IRenderBackend> m_backend;
  eastl::unique_ptr<vulkan_backend::VulkanTransientPool> m_transient_pool;
  eastl::unique_ptr<vulkan_backend::VulkanFrameGraphExecutor> m_fg_executor;
  FrameGraphNodeRegistry m_fg_node_registry;
  eastl::unique_ptr<vulkan_backend::VulkanCustomPassRuntime>
      m_custom_pass_runtime;
  eastl::unique_ptr<RenderGraphHotReloadManager> m_render_graph_hot_reload;
  eastl::string m_active_render_graph_path;
  bool m_active_render_graph_in_memory{false};
  uint64_t m_last_logged_rg_fallback_count{0};
  uint64_t m_prev_frame_graphics_timeline{0};
  uint64_t m_viewport_graph_frame_counter{0};
  MainRenderGraphConfig m_last_viewport_graph_config{};
  bool m_has_last_viewport_graph_config{false};
  FrameGraphLiveSnapshotStore m_fg_live_snapshot_store;
  FrameGraph m_viewport_graphs[VulkanSync::k_max_frames_in_flight];

  eastl::unique_ptr<rhi::IOffscreenRenderTarget> m_offscreen;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_mesh_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_transparent_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_skinned_mesh_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_skinned_transparent_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_shadow_pipeline;
  eastl::unique_ptr<vulkan_backend::VulkanGraphicsPipeline> m_skinned_shadow_pipeline;
  eastl::unique_ptr<OverlaySystem> m_overlay_system;
  eastl::unique_ptr<ShadowMapTarget> m_shadow_map;
  eastl::unique_ptr<MeshShadowSystem> m_mesh_shadows;
  IEditorViewportCamera* m_editor_viewport_camera{nullptr};
  RenderView m_current_render_view{};
  eastl::unique_ptr<RenderDocCapture> m_renderdoc_capture;
  eastl::unique_ptr<ForwardRenderPath> m_forward_path;
  /// Editor Viewport unless `BLUNDER_EDITOR_DEFERRED=0`. Player always.
  /// Camera Preview / Mesh Preview / Thumbnail own separate paths.
  eastl::unique_ptr<DeferredRenderPath> m_deferred_path;
  eastl::unique_ptr<SsaOPass> m_ssao_pass;
  eastl::unique_ptr<VolumetricFogPass> m_volumetric_fog_pass;
  eastl::unique_ptr<DofPass> m_dof_pass;
  eastl::unique_ptr<SdfgiCascadePass> m_sdfgi_cascade_pass;
  eastl::unique_ptr<GpuDrivenRenderer> m_gpu_driven_renderer;
  eastl::unique_ptr<TextureLoader> m_texture_loader;

  eastl::unordered_map<eastl::string, eastl::unique_ptr<GpuMesh>> m_gpu_meshes;
  eastl::unordered_map<uint64_t, GpuMesh*> m_gpu_mesh_by_asset_id;
  eastl::unordered_map<uint64_t, GpuMesh*> m_gpu_skinned_mesh_by_asset_id;
  eastl::unordered_map<uint64_t, GpuMesh*> m_gpu_cpu_skinned_mesh_by_asset_id;
  VulkanTexture* m_fallback_texture{nullptr};
  RenderDrawTable m_draw_table;
  uint64_t m_gpu_mesh_catalog_generation{0};
  uint64_t m_texture_residency_generation{0};
  eastl::vector<TransparentSortEntry> m_transparent_sort_scratch;
  eastl::vector<ForwardOpaqueDraw> m_opaque_forward_scratch;
  eastl::vector<ForwardOpaqueDraw> m_transparent_forward_scratch;
  eastl::vector<RenderPosePatch> m_changed_gpu_driven_pose_scratch;
  JobSystem* m_job_system_override{nullptr};
  bool m_has_job_system_override{false};
  bool m_in_gpu_driven_draw_batch{false};
  bool m_gpu_driven_draw_batch_dirty{false};
  uint64_t m_gpu_driven_draw_generation{0};
  uint64_t m_pick_dirty_mark_count{0};
  eastl::unique_ptr<ISceneRenderSyncCache> m_scene_render_sync_cache;
  eastl::shared_ptr<MaterialAsset> m_inspector_material;
  uint32_t m_current_frame{0};
  bool m_pending_scene_camera_focus{false};
  bool m_refocus_when_mesh_draws_ready{false};

  uint32_t m_deferred_rt_width{0};
  uint32_t m_deferred_rt_height{0};
  uint32_t m_deferred_rt_stable_frames{0};

  glm::mat4 m_last_viewport_view{1.0f};
  glm::mat4 m_last_viewport_projection{1.0f};
  uint32_t m_last_viewport_target_w{0};
  uint32_t m_last_viewport_target_h{0};
  uint32_t m_viewport_render_generation{0};
  uint32_t m_last_rendered_viewport_generation{0};
  bool m_last_rendered_froxel_heatmap{false};
  bool m_last_rendered_vrs_rate_mask{false};
  bool m_last_rendered_dof_enabled{false};
  float m_last_rendered_dof_amount{0.0f};
  float m_last_rendered_dof_near{0.0f};
  bool m_last_rendered_dof_far_enabled{false};
  float m_last_rendered_dof_far_distance{13.0f};
  float m_last_rendered_dof_far_transition{2.0f};
  SdfgiSliceDebugSettings m_sdfgi_slice_debug{};
  SdfgiSliceDebugSettings m_last_rendered_sdfgi_slice_debug{};
  bool m_force_viewport_render{true};
  bool m_pose_dirty{false};
  uint64_t m_recorded_light_fingerprint{0};
  SceneInstance* m_last_rendered_scene_instance{nullptr};
  bool m_defer_viewport_for_texture_residency{false};
  bool m_mesh_draw_textures_dirty{false};
  bool m_mesh_draw_list_synced{false};
  SceneInstance* m_synced_scene_instance{nullptr};
  uint64_t m_synced_scene_generation{0};
  uint64_t m_synced_mesh_topology_generation{0};
  uint64_t m_synced_pose_overlay_generation{0};
  const PlaySessionController* m_synced_pose_overlay_session{nullptr};
  bool m_synced_had_pose_overlay{false};
  bool m_synced_had_preview{false};
  uint32_t m_mesh_draw_list_rebuild_count{0};

  struct ZeroCopyPresentSlot {
    uint32_t width{0};
    uint32_t height{0};
    bool pending_gpu{false};
    uint64_t completed_generation{0};
    uint64_t submit_ns{0};
  };
  eastl::array<ZeroCopyPresentSlot, VulkanSync::k_max_frames_in_flight>
      m_zero_copy_slots{};
  uint64_t m_zero_copy_last_presented_generation{0};
  uint64_t m_zero_copy_next_generation{1};

  bool usesZeroCopyViewport() const;
  void resetZeroCopyPresentState();
  void notifyZeroCopySubmitted(uint32_t slot, uint32_t width, uint32_t height);
  void pollZeroCopyAndPresent();
  bool tryBeginRecordingSlot(uint32_t slot);
  void pollViewportPresent();

  void markViewportRenderDirty();
  void pollViewportPickIfActive();

  void shutdownCameraPreviewResources();
  void ensureCameraPreviewOffscreen(uint32_t width, uint32_t height);
  void ensureCameraPreviewOffscreenIfNeeded();
  void resizeCameraPreviewReadback(uint32_t width, uint32_t height);
  void clearCameraPreviewPresentation();
  void syncCameraPreviewSkipClear();
  bool recordCameraPreviewPass(
      VkCommandBuffer command_buffer, const ForwardFrameState& main_frame_state,
      const eastl::vector<ForwardOpaqueDraw>& opaque_draws,
      const eastl::vector<ForwardOpaqueDraw>& transparent_draws,
      uint32_t frame_index, uint32_t& out_width, uint32_t& out_height);
  void tryPresentCameraPreview();

  eastl::unique_ptr<rhi::IOffscreenRenderTarget> m_camera_preview_offscreen;
  eastl::unique_ptr<DeferredRenderPath> m_camera_preview_deferred;
  eastl::array<eastl::unique_ptr<VulkanBuffer>, VulkanSync::k_max_frames_in_flight>
      m_camera_preview_staging;
  eastl::array<void*, VulkanSync::k_max_frames_in_flight>
      m_camera_preview_staging_map{};
  uint32_t m_camera_preview_staging_w{0};
  uint32_t m_camera_preview_staging_h{0};
  bool m_camera_preview_readback_pending{false};
  uint32_t m_camera_preview_readback_slot{0};
  uint32_t m_camera_preview_readback_w{0};
  uint32_t m_camera_preview_readback_h{0};
  bool m_camera_preview_image_cleared{true};

  eastl::unique_ptr<VulkanBuffer> m_play_frame_staging;
  uint32_t m_play_frame_staging_w{0};
  uint32_t m_play_frame_staging_h{0};
};

}  // namespace Blunder
