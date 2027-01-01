#pragma once

#include "runtime/core/base/core_export.h"

#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include <slint-platform.h>

#include "EASTL/array.h"
#include "EASTL/functional.h"
#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "editor_window.h"
#include "player_hud_window.h"
#include "project_manager.h"

#include "runtime/platform/window/child_window_registry.h"
#include "runtime/core/object/behaviour_id.h"
#include "runtime/core/reflection/variant.h"
#include "runtime/function/render/blinn_phong_editor_settings.h"
#include "runtime/resource/asset/asset_descriptor.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/fog_component.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/slint/generated/player_hud_window_viewmodel.gen.h"
#include "runtime/function/slint/generated/project_manager_viewmodel.gen.h"
#include "runtime/function/slint/slint_dynamic_hud.h"
#include "runtime/function/slint/slint_hot_refresh.h"
#include "runtime/function/slint/slint_preview.h"
#include "runtime/function/ui/docking/dock_floating_window_host.h"
#include "runtime/function/ui/docking/dock_manager.h"
#include "runtime/function/ui/editor_ui_presentation.h"
#include "runtime/function/editor/inspector_mesh_preview.h"
#include "runtime/function/ui/ui_context.h"
#include "runtime/resource/asset_import/asset_import_service.h"
#include "runtime/resource/content_browser/content_browser_delete.h"

namespace Blunder {

class UiHost;
class RenderGraphEditorController;
class AnimationClipEditorController;
class AnimationTreeEditorController;



class MaterialAsset;

struct ViewportLogicalRect {
  int32_t x{0};
  int32_t y{0};
  uint32_t width{0};
  uint32_t height{0};
};

using BrowserLogicalRect = ViewportLogicalRect;

struct SlintSystemInitInfo {
  WindowSystem* window_system{nullptr};
  eastl::weak_ptr<UiHost> ui_host;
  // Blunder shared-device path: when non-zero, the Slint Skia renderer adopts
  // the engine's Vulkan device (raw VkInstance/VkPhysicalDevice/VkDevice +
  // graphics queue family) instead of creating its own, enabling a zero-copy
  // 3D viewport. Zero means "use the self-owned Vulkan device".
  uint64_t shared_vk_instance{0};
  uint64_t shared_vk_physical_device{0};
  uint64_t shared_vk_device{0};
  uint32_t shared_vk_queue_family{0};
  /// When true, initialize ProjectManagerWindow instead of MainEditorWindow.
  bool project_manager_mode{false};
  /// Windowed Player HUD-only Slint root (not the editor shell).
  bool player_hud_mode{false};
};

namespace UiGenerated {
struct SlintDesignerInspectorPanelViewModel;
}

class BLUNDER_CORE_API SlintSystem final : public IEditorUiPresentation {
 public:
  SlintSystem();
  ~SlintSystem();
  SlintSystem(const SlintSystem&) = delete;
  SlintSystem& operator=(const SlintSystem&) = delete;

  void initialize(const SlintSystemInitInfo& init_info);
  void shutdown();
  /// Force one Shell composite so Startup cover can dismiss on first present.
  void presentStartupShell();

  using ProjectManagerCallback = eastl::function<void()>;
  using ProjectManagerIntCallback = eastl::function<void(int)>;

  bool isProjectManagerMode() const { return m_project_manager_mode; }
  bool projectManagerNeedsRedraw() const;
  void setProjectManagerRows(
      const eastl::vector<slint::SharedString>& names,
      const eastl::vector<slint::SharedString>& paths,
      const eastl::vector<bool>& missing,
      const eastl::vector<slint::SharedString>& last_opened);
  void setProjectManagerStatus(const slint::SharedString& text);
  void setProjectManagerSelectedIndex(int index);
  int projectManagerSelectedIndex() const;
  void setProjectManagerCallbacks(
      ProjectManagerCallback on_open, ProjectManagerCallback on_remove,
      ProjectManagerCallback on_show_create, ProjectManagerCallback on_show_import,
      ProjectManagerCallback on_create_browse,
      ProjectManagerCallback on_create_confirm,
      ProjectManagerCallback on_create_cancel,
      ProjectManagerCallback on_import_browse,
      ProjectManagerCallback on_import_confirm,
      ProjectManagerCallback on_import_cancel,
      ProjectManagerIntCallback on_selection);
  bool projectManagerCreateDialogVisible() const;
  void setProjectManagerCreateDialogVisible(bool visible);
  slint::SharedString projectManagerCreateName() const;
  void setProjectManagerCreateName(const slint::SharedString& name);
  slint::SharedString projectManagerCreatePath() const;
  void setProjectManagerCreatePath(const slint::SharedString& path);
  bool projectManagerCreateFolder() const;
  bool projectManagerImportDialogVisible() const;
  void setProjectManagerImportDialogVisible(bool visible);
  slint::SharedString projectManagerImportPath() const;
  void setProjectManagerImportPath(const slint::SharedString& path);
  WindowSystem* getWindowSystem() const { return m_window_system; }
  ChildWindowRegistry& childWindowRegistry() { return m_child_window_registry; }

  /// Drives Slint's per-frame work: timers/animations + window present.
  /// With the SkiaRenderer backend, this also performs the GPU composite
  /// and Present on the window's HWND.
  void update();

  /// Layout pass: timers, window resize sync, and cache of panel/viewport rects.
  /// Call before rendererTick() so 3D off-screen size matches current UI layout.
  void beginFrame();

  /// Skia composite/present for the editor window.
  void endFrame();

  /// True while a window-edge resize drag is in progress (includes cooldown
  /// frames after the last SDL resize event — Windows often omits events
  /// between drag steps).
  bool isWindowResizeActive() const {
    return m_window_resize_active || m_resize_cooldown_frames > 0;
  }

  /// Skip Vulkan readback and defer expensive layout/sync (window resize / layout cooldown).
  bool isDockLayoutDragActive() const;

  /// True while the user is dragging or about to drag a dock splitter (C++ path).
  bool isSplitterResizeInteractionActive() const;

  bool shouldDeferHeavyFrameWork() const;

  /// False during dock-splitter drags so editor camera / layers do not see mouse events.
  bool shouldRouteMouseToInputLayers(const SDL_Event& event) const;

  /// RMB/MMB viewport orbit owns the pointer; do not dispatch to Slint.
  bool shouldSuppressSlintPointerForViewportCamera(const SDL_Event& event) const;

  /// True only for Win32 border sizing — skip Skia present (OS stretch).
  bool shouldSkipSkiaPresentDuringDefer() const;

  /// Refreshes the resize cooldown (SDL resize / live-resize expose).
  void notifyWindowResizeActivity();

  /// Records drawable size during Win32 modal resize; must stay cheap.
  void noteWin32SizingTick();

  /// Win32 WM_SIZE (maximize/restore); client_w/h are WM_SIZE lParam client pixels.
  void notifyWin32ClientAreaChanged(uintptr_t wm_size_param = 0, int client_w = 0,
                                    int client_h = 0);

  /// Slint layout commit after WM_EXITSIZEMOVE (no composite).
  void finishLiveResizeModal();

  void clearDeferAfterWindowResize();

  void compositeEditorFrame();

  void setWin32SizeModalActive(bool active) { m_win32_size_modal = active; }

  bool processEvent(const SDL_Event& event);

  /// Pushes a fresh 3D viewport image (RGBA8, top-left origin) into the
  /// `viewport-image` property of the editor window. The pixel data is
  /// copied into a Slint SharedPixelBuffer; the caller does not need to
  /// keep the source buffer alive after the call returns.
  void setViewportImage(const uint8_t* pixels_rgba, uint32_t width,
                        uint32_t height, bool request_composite = true);

  /// Camera Preview panel (Slint chrome + secondary render image).
  bool isCameraPreviewVisible() const { return m_camera_preview_visible; }
  bool isCameraPreviewCollapsed() const { return m_camera_preview_collapsed; }
  float getCameraPreviewContentWidth() const { return m_camera_preview_content_w; }
  float getCameraPreviewContentHeight() const {
    return m_camera_preview_content_h;
  }
  /// Viewport-local logical rect (resolved placement; see camera_preview_panel.slint).
  ViewportLogicalRect getCameraPreviewPanelRect() const {
    return m_camera_preview_panel_rect;
  }
  void setCameraPreviewImage(const uint8_t* pixels_rgba, uint32_t width,
                             uint32_t height);
  void clearCameraPreviewImage();
  bool probeCameraPreviewPanelAtLogical(float logical_x, float logical_y) const;
  bool probeCameraPreviewPanelAtWindow(float window_x, float window_y) const;

  void setViewportImageInternal(const uint8_t* pixels_rgba, uint32_t width,
                                uint32_t height, bool allow_during_dispatch,
                                bool request_composite = true);

  /// Zero-copy path: binds a borrowed engine `VkImage` directly to the viewport
  /// `Image` property (no CPU copy). Only valid when the Slint renderer runs on
  /// the engine's shared Vulkan device (see `viewportUsesSharedDevice()`).
  void setViewportExternalTexture(uint64_t image, uint32_t format,
                                  uint32_t layout, uint32_t width,
                                  uint32_t height,
                                  bool request_composite = true);

  /// Drops any borrowed `VkImage` reference before offscreen targets are
  /// destroyed/resized so Skia can never sample a stale image handle.
  void clearViewportExternalTexture();

  /// True when the Slint Skia renderer composites on the engine's shared Vulkan
  /// device, making zero-copy viewport presentation valid.
  bool viewportUsesSharedDevice() const;

  /// True when a viewport Skia composite (and matching GPU render) is due.
  bool wouldScheduleViewportComposite() const;

  /// True while interactive-tier viewport pacing applies (camera/gizmo input or hold).
  bool isViewportPacingInteractive() const { return m_viewport_pacing_interactive; }

  /// VkImage currently bound into the Slint viewport (0 if none). 3D must not
  /// write this image while Skia may still sample it.
  uint64_t boundViewportVkImage() const { return m_borrowed_viewport_vk_image; }

  /// Updates the Persp/Iso label on the viewport overlay (Slint, not GPU).
  void syncViewportProjectionMode(bool is_perspective);

  /// Viewport-only froxel occupancy heatmap (not persisted).
  bool froxelOccupancyHeatmapEnabled() const;
  void toggleFroxelOccupancyHeatmap();
  void syncFroxelViewportStats(uint32_t dropped_this_frame, uint64_t dropped_total);

  bool isPlayerHudMode() const { return m_player_hud_mode; }
  bool hasDynamicHud() const { return m_dynamic_hud && m_dynamic_hud->isLoaded(); }
  bool frameTimingHudVisible() const;
  void toggleFrameTimingHud();
  void toggleProfilerDock();
  void toggleRenderGraphDock();
  void toggleAnimationTreeDock();
  void ensureAnimationTreeDockOpen();
  void syncFrameTimingUi();
  void syncGameShell();
  void setShellDeltaTime(float delta_time) { m_shell_delta_time = delta_time; }
  bool dismissOpenOptionPopup();

  /// Viewport-only VRS rate-mask overlay (not persisted).
  bool vrsRateMaskEnabled() const;
  void setVrsRateMaskEnabled(bool enabled);

  /// Clears a stale 3D readback (e.g. after viewport resize) before the next render upload.
  void applyPendingViewportInvalidate();

  /// Marks Inspector/Attachment live edits as viewport-interactive so zero-copy
  /// present uses the interactive composite cadence instead of the idle gap.
  void noteViewportLiveAuthoring();

  /// Marks the central viewport logical rect dirty for partial Skia composite.
  void markViewportDirtyRegion();
  /// Marks the frame-timing overlay only, so a still viewport does not
  /// repaint the whole window to refresh the HUD numbers.
  void markFrameTimingHudDirtyRegion();
  bool viewportFrameReady() const { return m_viewport_frame_ready; }
  bool viewportImageDirty() const { return m_viewport_image_dirty; }
  /// Forces the next Skia composite to repaint the full window.
  void markFullSkiaRefresh();
  /// Live document swapped: next zero-copy present must rebind the Viewport
  /// Image even if the VkImage handle is unchanged, and skip the idle composite
  /// throttle. Partial Skia otherwise keeps the previous scene's tile.
  void forceNextViewportImageBind();
  /// True when the last `setViewportExternalTexture` call bound the image.
  bool lastViewportExternalBindOk() const { return m_last_viewport_external_bind_ok; }
  bool consumePendingFullSkiaRefresh();
  bool slintPartialCompositeEnabled() const;

  /// Returns the logical pixel rect of the central 3D viewport rectangle in
  /// the Slint UI. All values are zero until the window has performed its
  /// first layout.
  ViewportLogicalRect getViewportLogicalRect() const;

  /// Returns the logical pixel size of the central 3D viewport rectangle in
  /// the Slint UI. {0, 0} until the window has performed its first layout.
  eastl::array<uint32_t, 2> getViewportLogicalSize() const;

  /// Logical viewport size scaled for offscreen render target pixels (HiDPI).
  eastl::array<uint32_t, 2> getViewportRenderTargetSize() const;

  /// Reads the inspector Blinn-Phong properties. Returns defaults if the window
  /// is not ready.
  BlinnPhongEditorSettings getBlinnPhongEditorSettings() const;

  // IEditorUiPresentation
  BlinnPhongEditorSettings pullPreviewSettingsFromSlint() const override;
  void pushPreviewSettingsToSlint(const BlinnPhongEditorSettings& settings) override;
  void syncHierarchy() override;
  void syncActiveSceneIndicator();
  void syncInspectorFromSelection() override;
  void setAssetInspectorSelection(const eastl::string& mesh_descriptor_path) override;
  void clearAssetInspectorSelection() override;
  void syncInspectorAssetMode();
  void onInspectorActivated();
  void commitMeshExpandHierarchy(bool expand_hierarchy);
  void commitMeshMaterialUnlit(bool unlit);
  void commitMeshMaterialDoubleSided(bool double_sided);
  void applyMeshMaterialScalar(int field, float a, float b, float c, float d,
                               bool commit);
  void applyInspectorColorHex(int target, const slint::SharedString& hex);
  void applyPreviewColorHex(int entity_id, int kind, int index,
                            const slint::SharedString& hex);
  void commitMeshMaterialReset();
  void commitMeshSlotPick(int slot);
  void commitMeshSlotClear(int slot);
  void commitMeshSlotDrop(int slot, const eastl::string& dropped_path = {});
  void commitAnimationClipDrop(int drop_target, const eastl::string& dropped_path);
  void pushMeshMaterialInspectorFields();
  void commitMeshMaterialPatch(MeshAssetDescriptor after, const char* label);
  eastl::string guidFromBrowserTexture(bool from_drop) const;
  void commitMeshSlotGuid(int slot, const eastl::string& guid, bool clear);
  void tickInspectorMeshPreview();
  void pushInspectorMeshPreviewToSlint();
  void clearInspectorMeshPreviewImage();
  void syncInspectorBehavioursFromSelection();
  /// Clears the cached behaviour-catalog refresh root and refreshes the
  /// Inspector behaviour panel so newly rebuilt scripts appear immediately.
  void invalidateBehaviourCatalog();
  void syncInspectorSkeletonModifiersFromSelection();
  void syncContentBrowser() override;
  void syncBrowserInlineRename() override;
  void flushBrowserInlineRenameToSlint();
  void applyInspectorTransform() override;
  void applyAnimationPreviewParams() override;
  void fireAnimationSyncPreview() override;
  void syncAnimationWindowFromPreview();
  void syncAnimationWindowPlaybackClock();
  /// Push Clip anatomy rows when the ruler clip, filter, or fold changed.
  void syncAnimationWindowClipAnatomy(bool force);
  /// Copy Animation Window properties onto a floated Animation panel without
  /// rebuilding dock layout (layout sync only runs on size / docking dirty).
  void pushFloatingAnimationWindowFromMain();
  void applyAnimationPreviewClipChoice(const slint::SharedString& name);
  void applyInspectorAddBehaviour(const eastl::string& clr_type);
  void applyInspectorCamera(bool commit);
  void applyInspectorCameraFollow(bool commit);
  void applyInspectorLight(bool commit);
  void applyInspectorFog(bool commit);
  void applyInspectorEnvironment(bool commit);
  void applyInspectorTether(bool commit);
  void applyInspectorCollider(bool commit);
  void applyInspectorCharacterController(bool commit);
  void applyInspectorGroups();
  void applyInspectorAddUniqueAttachment(const eastl::string& kind_name);
  void applyInspectorRemoveUniqueAttachment(const eastl::string& kind_name);
  void applyHierarchyCreateRequested(int parent_entity_id, const eastl::string& kind_name);
  void applyHierarchyDeleteRequested(int entity_id);
  void applyHierarchyContextSelect(int entity_id);
  void tryHierarchyRowContextSelect(float logical_x, float logical_y);
  void patchHierarchySelectionHighlight(EntityId selected);
  void closeAttachmentPreviewCards();

  struct AttachmentPreviewCardState {
    EntityId entity_id{k_invalid_entity_id};
    int kind{0};
    int index{0};
    bool pinned{false};
    float x{80.0f};
    float y{120.0f};
  };
  void handleHierarchyIconPressed(int entity_id, float mouse_x, float row_width);
  void handlePreviewPinToggled(int entity_id, int kind, int index);
  void handlePreviewClose(int entity_id, int kind, int index);
  void pruneUnpinnedPreviewCards(EntityId selected);
  void pruneGonePreviewCards();
  void rebuildHierarchyAfterAttachmentChange();
  void syncAttachmentPreviewCards();
  void applyPreviewTransform(int entity_id, int kind, int index, float pos_x,
                             float pos_y, float pos_z, float rot_x, float rot_y,
                             float rot_z, float scale_x, float scale_y,
                             float scale_z);
  void applyPreviewCamera(int entity_id, int kind, int index, float fov,
                          float near_clip, float far_clip, bool is_main, bool commit);
  void applyPreviewLight(int entity_id, int kind, int index, int light_type,
                         float color_r, float color_g, float color_b,
                         float intensity, bool enabled, float range, bool commit);
  void applyPreviewFog(int entity_id, int kind, int index, bool enabled, bool volumetric,
                       float density, float height_falloff, float view_distance,
                       float albedo_r, float albedo_g, float albedo_b, float scattering_g,
                       bool commit);
  void applyPreviewCollider(int entity_id, int kind, int index, int shape, int body,
                            float layer, float mask, float box_x, float box_y, float box_z,
                            float sphere_radius, float capsule_radius, float capsule_height,
                            bool commit);
  void applyPreviewCharacterController(int entity_id, int kind, int index, float radius,
                                       float height, float slope_limit, float step_height,
                                       float snap, float skin, float mask, bool commit);
  void applyPreviewUniqueRemove(int entity_id, int kind, int index);
  void applyPreviewTreeCanvas(int entity_id);
  void applyPreviewBehaviourRemove(int entity_id, int kind, int index);
  void applyPreviewBehaviourProp(int entity_id, int kind, int index, int behaviour_id,
                                 const eastl::string& key, const eastl::string& text,
                                 float number, bool bool_value, bool commit);
  void applyPreviewModifierRemove(int entity_id, int kind, int index);
  void applyPreviewModifierEnabled(int entity_id, int kind, int index, bool enabled);
  void applyPreviewModifierField(int entity_id, int kind, int index,
                                 const eastl::string& key, const eastl::string& text,
                                 float number, bool bool_value, bool commit);
  void applyInspectorAddClipRow();
  void applyInspectorOpenClipPicker(int target_index);
  void applyInspectorPickClipChoice(const eastl::string& guid,
                                    const eastl::string& stem,
                                    const eastl::string& display);
  void applyInspectorRemoveClipRow(int entry_index);
  void syncInspectorCameraFromSelection();
  void syncInspectorCameraFollowFromSelection();
  void syncInspectorTetherFromSelection();
  void syncInspectorLightFromSelection();
  void syncInspectorFogFromSelection();
  void syncInspectorEnvironmentFromSelection();
  void syncInspectorColliderFromSelection();
  void syncInspectorCharacterControllerFromSelection();
  void syncInspectorGroupsFromSelection();
  void syncInspectorAnimationPlayerFromSelection();
  void syncInspectorUniqueAttachmentsFromSelection();
  void applyInspectorAnimationClipCommit(int entry_index, const eastl::string& clip_name,
                                         const eastl::string& clip_guid);
  void applyInspectorRemoveBehaviour(BehaviourId behaviour_id);
  void applyInspectorReorderBehaviours(size_t from_index, size_t to_index);
  void applyInspectorBehaviourPropertyCommit(BehaviourId behaviour_id,
                                             const eastl::string& key,
                                             const eastl::string& kind,
                                             const eastl::string& text_value,
                                             float number_value, bool bool_value,
                                             bool commit);
  void applyInspectorAddSkeletonModifier(const eastl::string& type_name);
  void applyInspectorRemoveSkeletonModifier(size_t modifier_index);
  void applyInspectorReorderSkeletonModifiers(size_t from_index, size_t to_index);
  void applyInspectorSkeletonModifierEnabledCommit(size_t modifier_index, bool enabled);
  void applyInspectorSkeletonModifierFieldCommit(size_t modifier_index,
                                                 const eastl::string& key,
                                                 const eastl::string& text_value,
                                                 float number_value, bool bool_value,
                                                 bool commit);
  void refreshEditorScenePanels() override;
  void syncAnimationTreeCanvas() override;
  void syncTransformToolbarFromEngine();
  void syncCameraPreviewFromEngine();
  void syncCameraPreviewFromSlint();
  void setBlinnPhongMaterialSource(const MaterialAsset* material) override;
  void syncBlinnPhongFromMaterialSource() override;
  void tickContentBrowserTreePointerPoll() override;

  void showPlayDirtySceneDialog(bool reload_copy) override;
  void hidePlayDirtySceneDialog() override;
  void showOpenDirtySceneDialog() override;
  void hideOpenDirtySceneDialog() override;
  void selectBrowserGridPath(const eastl::string& virtual_path) override;
  void requestBrowserDelete(const eastl::string& extra_path);
  void requestBrowserInlineRename();

  void showDetectionReimportDialog(int asset_count) override;
  void hideDetectionReimportDialog() override;

  BrowserLogicalRect getBrowserLogicalRect() const;
  BrowserLogicalRect getHierarchyLogicalRect() const;
  bool isContentBrowserDragActive() const;

  /// Select/expand a content-browser tree folder from window mouse coordinates.
  /// Returns true when a folder row was hit and state was updated.
  bool trySelectContentBrowserTreeFolder(float window_x, float window_y);

  void clearContentBrowserSlintClickFlag();

  /// Clears per-frame content-browser input state; call once before pumpEvents.
  void beginContentBrowserInputFrame();

  /// Toolbar Refresh. Applied on the same reload path as the file watcher.
  void requestContentBrowserButtonRefresh();
  bool consumeContentBrowserButtonRefresh();


  /// Persp/Iso via Win32/SDL cursor poll when SDL button events are starved.
  void tickProjectionTogglePointerPoll();

  bool trySelectHierarchyEntity(float window_x, float window_y);
  void tickHierarchyPointerPoll();

  void clearHierarchySlintClickFlag();

  void queueFileDialogImports(const eastl::vector<eastl::string>& paths);

  struct PiercingMenuItem {
    EntityId entity_id{k_invalid_entity_id};
    eastl::string name;
  };

  void showPiercingMenu(const eastl::vector<PiercingMenuItem>& items, float window_x,
                        float window_y, bool add_mode);
  void hidePiercingMenu();
  bool isPiercingMenuVisible() const;

  /// Hit-tests the Persp/Iso strip and toggles projection (engine mouse path).
  bool tryToggleProjectionAtWindow(float window_x, float window_y);

  /// Toggles Persp/Iso (keyboard / poll / SDL fallback when Slint did not apply).
  void requestViewportProjectionToggle(const char* source);

  class SlintWindowAdapter final : public slint::platform::WindowAdapter {
   public:
    SlintWindowAdapter(WindowSystem* window_system, uint64_t vk_instance = 0,
                       uint64_t vk_physical_device = 0, uint64_t vk_device = 0,
                       uint32_t vk_queue_family = 0, SDL_Window* child_window = nullptr);
    ~SlintWindowAdapter() override;

    slint::platform::AbstractRenderer& renderer() override;
    slint::PhysicalSize size() override;
    void set_visible(bool visible) override;
    void request_redraw() override;
    void update_window_properties(const WindowProperties& properties) override;

    /// Lazily creates the SkiaRenderer once the window is shown for the
    /// first time, then composites and presents the Slint scene to the
    /// HWND. Called from SlintSystem::update().
    void renderIfNeeded();

    /// Reads SDL drawable size; defers Slint dispatch until commitWindowSize().
    void pollDrawableSize();

    /// Re-reads logical + physical size from SDL (used at commit time).
    void refreshTargetSizesFromWindow();

    /// Dispatches Slint resize/scale and syncs committed sizes (for compositeFrame).
    void applyWindowLayoutNow(int override_logical_w = 0, int override_logical_h = 0);

    /// Dispatches Slint resize + rebuilds Skia after size is stable (or when forced).
    void commitWindowSize(bool force = false);

    /// Skia composite/present only (assumes commitWindowSize ran in beginFrame).
    void compositeFrame();

    void markSkiaDirtyRegion(float x, float y, float width, float height);
    void forceSkiaFullRefresh();

    void suppressPresentFrames(uint32_t frame_count);
    void clearPresentSuppress() { m_present_suppress_frames = 0; }

    bool needsRedraw() const { return m_needs_redraw; }

    /// True once the SkiaRenderer was created on the engine's shared Vulkan
    /// device (zero-copy viewport eligible).
    bool usesSharedDevice() const { return m_uses_shared_device; }

    /// Owning SlintSystem (set after construction) for self drag-state queries.
    void setOwner(SlintSystem* owner) { m_owner = owner; }

    SDL_WindowID windowId() const;
    SDL_Window* boundWindow() const;
    bool isChildWindow() const { return m_child_window != nullptr; }

   private:
    void ensureRenderer();

    SlintSystem* m_owner{nullptr};
    WindowSystem* m_window_system{nullptr};
    SDL_Window* m_child_window{nullptr};
    // Engine-owned Vulkan handles for the shared-device renderer (0 = self-owned).
    uint64_t m_vk_instance{0};
    uint64_t m_vk_physical_device{0};
    uint64_t m_vk_device{0};
    uint32_t m_vk_queue_family{0};
    bool m_uses_shared_device{false};
    std::unique_ptr<slint::platform::SkiaRenderer> m_renderer;
    bool m_visible{false};
    bool m_needs_redraw{true};
    slint::PhysicalSize m_target_size{{0u, 0u}};
    slint::PhysicalSize m_target_logical_size{{0u, 0u}};
    slint::PhysicalSize m_committed_size{{0u, 0u}};
    slint::PhysicalSize m_committed_logical_size{{0u, 0u}};
    slint::PhysicalSize m_renderer_size{{0u, 0u}};
    uint32_t m_size_stable_frames{0};
    /// Skip Skia present for N frames after resize (swapchain settle).
    uint32_t m_present_suppress_frames{0};
  };

  void setPendingSlintChildWindow(SDL_Window* window);
  void unregisterSlintChildAdapter(SDL_Window* window);
  SlintWindowAdapter* slintAdapterForWindow(SDL_WindowID window_id) const;
  void renderSlintAdapter(SlintWindowAdapter* adapter);
  bool processSlintAdapterEvent(SlintWindowAdapter* adapter, const SDL_Event& event);

  class SlintPlatform final : public slint::platform::Platform {
   public:
    SlintPlatform(WindowSystem* window_system, uint64_t vk_instance = 0,
                  uint64_t vk_physical_device = 0, uint64_t vk_device = 0,
                  uint32_t vk_queue_family = 0);
    std::unique_ptr<slint::platform::WindowAdapter> create_window_adapter()
        override;

    void setPendingChildWindow(SDL_Window* window) { m_pending_child_window = window; }
    void armOffscreen(std::unique_ptr<slint::platform::WindowAdapter>* pending) {
      m_offscreen_pending = pending;
    }
    void unregisterChildAdapter(SDL_Window* window);
    SlintWindowAdapter* adapterForWindowId(SDL_WindowID window_id) const;

    SlintWindowAdapter* getWindowAdapter() const { return m_window_adapter; }
    void clearWindowAdapterIf(const SlintWindowAdapter* adapter) {
      if (m_window_adapter == adapter) {
        m_window_adapter = nullptr;
      }
    }

   private:
    WindowSystem* m_window_system{nullptr};
    SlintWindowAdapter* m_window_adapter{nullptr};
    SDL_Window* m_pending_child_window{nullptr};
    std::unique_ptr<slint::platform::WindowAdapter>* m_offscreen_pending{nullptr};
    eastl::vector<SlintWindowAdapter*> m_child_adapters;
    uint64_t m_vk_instance{0};
    uint64_t m_vk_physical_device{0};
    uint64_t m_vk_device{0};
    uint32_t m_vk_queue_family{0};
  };

  static slint::SharedString mapKeycode(SDL_Keycode keycode);
  static slint::PointerEventButton mapPointerButton(Uint8 button);
  static bool isSpecialKey(SDL_Keycode keycode);

 private:
  /// Resolves editor services through the UiHost weak_ptr (UiContext-guarded).
  /// Returns nullopt while the engine is shutting down or UiHost is gone.
  std::optional<UiContext::LockedServices> lockServices() const;

  bool isEditorCameraInteracting() const;

  void cacheLayoutRects();
  void cacheViewportLogicalRectOnly();
  void seedDockingWorkspace();
  // Loads extensions/panel.slint beside the executable. Missing or broken files are skipped.
  void loadExternalPanel();
  void bindEditorWindowCallbacks();
  void applyHotRefreshFollowup(const std::filesystem::path& file);
  void rebindProjectManagerCallbacks();
  void tickSlintPreview();
  void focusSlintPreviewDock();
  bool slintPreviewDockIsActive();

 public:
  void publishExternalPanelImage();
  void armOffscreenWindowAdapter(std::unique_ptr<slint::platform::WindowAdapter>& pending);
  void clearOffscreenWindowAdapter();
  void publishSlintPreviewToFloating(
      const std::shared_ptr<slint::Model<slint::SharedString>>& files, int selected_index,
      const slint::Image& image, bool has_image, bool push_image,
      const slint::SharedString& error_text, const slint::SharedString& status_text,
      const std::shared_ptr<slint::Model<SlintDesignRow>>& hierarchy, int node,
      const slint::SharedString& node_label,
      const std::shared_ptr<slint::Model<SlintLengthRow>>& lengths,
      const std::shared_ptr<slint::Model<slint::SharedString>>& library, bool dirty,
      bool switch_ask, const UiGenerated::SlintDesignerInspectorPanelViewModel& inspector_vm,
      std::uint64_t generation);

 private:
  friend class SlintPreview;
  friend class SlintHotRefresh;
  friend struct SlintHotRefreshImpl;
  void noteDockLayoutSettled();
  void syncDockingWorkspace();
  void enlargeProfilerDock();
  void enlargeRenderGraphDock();
  void bindRenderGraphCallbacks(MainEditorWindow& component);
  void syncRenderGraphPanel(bool force = false);
  bool renderGraphDockIsActive() const;
  bool handleRenderGraphShortcut(const SDL_Event& event);
  bool isPointerOverDockSplitter(float logical_x, float logical_y) const;
  bool isPointerOverRenderGraphPanel(float logical_x, float logical_y) const;
  void ensureAnimationTreeController();
  void enlargeAnimationTreeDock();
  void notifyViewportAfterAnimationTreeEdit();
  void bindAnimationTreePanelCallbacks(MainEditorWindow& component);
  void syncAnimationTreePanel(bool force = false);
  bool handleAnimationTreeShortcut(const SDL_Event& event);
  void ensureAnimationClipController();
  void notifyViewportAfterAnimationClipEdit();
  void bindAnimationWindowEditorCallbacks(MainEditorWindow& component);
  void bindFloatingAnimationWindowEditorCallbacks(
      DockFloatingWindowHost::Callbacks& callbacks);
  void syncAnimationWindowEditorPanel(bool force = false);
  void fillFloatingAnimationEditorSnapshot(MainEditorWindow& main,
                                           NativeFloatPanelSnapshot& snapshot);
  bool handleAnimationWindowShortcut(const SDL_Event& event,
                                     bool from_floating = false);
  void processPendingRenderGraphDialogs();
  void openRenderGraphOpenDialog();
  void openRenderGraphSaveAsDialog();
  void openRenderGraphShaderDialog(const std::string& node_id);
  void applyAnimationPreviewLiveTimeScale();
  void commitAnimationPreviewTimeScale();
  void applyAnimationPreviewSeek(float seconds);
  void syncNativeFloatingWindows(const DockLayoutModel& model);
  void wireNativeFloatingCallbacks();
  void tickAutoHideHover();
  void tickGlobalDockPointerPoll();
  void hideNativeFloatForActiveTabDrag();
  void restoreHiddenNativeFloatAfterTabDrag();
  void updateNativeFloatResizeCursor(SlintWindowAdapter* adapter, float logical_x,
                                     float logical_y);
  void clearNativeFloatResizeCursor();
  void pollAutoHidePointerHover();
  void handleAutoHideOutsideClick(float logical_x, float logical_y);
  void cancelAutoHideHoverTimer();
  void refreshBrowserRectCache();
  void processPendingAssetImports();
  void showImportMeshDialogForPendingPaths();
  void completePendingMeshImport();
  void openImportFileDialog();
  /// Schedules SDL_ShowOpenFileDialog on the main thread (outside Slint dispatch).
  void queueOpenImportFileDialog();
  void finalizeAssetImport(const eastl::vector<ImportResult>& results);
  void applyBrowserGridSelection(const eastl::string& path, bool ctrl,
                                 bool shift);
  void applyBrowserGridSort(int column);
  void clearBrowserGridSelection();
  bool isBrowserGridPathSelected(const eastl::string& path) const;
  /// Updates only `BrowserGridRow.selected` flags — avoids rebuilding thumbs.
  void refreshBrowserGridSelectionVisuals();
  void deleteSelectedBrowserAssets();
  void commitBrowserInlineRename(const eastl::string& new_name);
  void cancelBrowserInlineRename();
  void syncHistoryPanel();
  void syncConsolePanel();
  void jumpHistory(int stack, int index);
  void applyPendingBrowserDelete();
  void finishPendingBrowserDeleteAfterDirty(bool save_first);
  void showBrowserDeleteDialog();
  void hideBrowserDeleteDialog();
  BrowserDeleteServices browserDeleteServices(
      const UiContext::LockedServices& services) const;
  void onPiercingMenuEntitySelected(EntityId entity_id);
  /// Polls SDL/Win32 size and applies Slint layout (dispatch_resize + committed).
  /// Optional override from SDL_EVENT_WINDOW_RESIZED (logical px).
  void syncWindowChromeSize(int override_logical_w = 0, int override_logical_h = 0);
  /// Applies one coalesced pointer move (dock splitter drags flood SDL_AppEvent).
  void flushPendingPointerMove();
  void processCoalescedSdlMouseMotion();
  void finishContentBrowserDrag(float logical_x, float logical_y);
  void finishContentBrowserDragAtCursor();
  void updateContentBrowserDragSession(float logical_x, float logical_y);
  void updateContentBrowserDragSessionAtCursor();
  void cancelContentBrowserDrag();
  void applyContentBrowserDragCursor(int kind);
  void clearContentBrowserDragCursor();
  bool isPointerOverViewport(float logical_x, float logical_y) const;

  bool probeProjectionButtonAtLogical(float logical_x, float logical_y) const;
  bool probeProjectionButtonAtWindow(float window_x, float window_y) const;
  /// Applies camera + label to match Slint `viewport-is-perspective` (no toggle).
  bool applyViewportProjection(bool is_perspective, const char* source);

  eastl::weak_ptr<UiHost> m_ui_host;
  WindowSystem* m_window_system{nullptr};
  SlintWindowAdapter* m_window_adapter{nullptr};
  std::optional<slint::ComponentHandle<MainEditorWindow>> m_window_component;
  SlintPreview m_slint_preview;
  SlintHotRefresh m_slint_hot_refresh;
  slint::Image m_external_panel_image;
  bool m_external_panel_has_image{false};
  std::string m_external_panel_error;
  std::unique_ptr<SlintDynamicHud> m_dynamic_hud;
  std::optional<slint::ComponentHandle<::BlunderPlayerHud::PlayerHudWindow>>
      m_player_hud_component;
  mutable UiGenerated::PlayerHudWindowViewModel m_player_hud_vm{};
  mutable UiGenerated::PlayerHudWindowBinding m_player_hud_binding{};
  std::optional<slint::ComponentHandle<::BlunderPm::ProjectManagerWindow>>
      m_project_manager_component;
  mutable UiGenerated::ProjectManagerWindowViewModel m_project_manager_vm{};
  mutable UiGenerated::ProjectManagerWindowBinding m_project_manager_binding{};
  ProjectManagerCallback m_pm_on_open;
  ProjectManagerCallback m_pm_on_remove;
  ProjectManagerCallback m_pm_on_show_create;
  ProjectManagerCallback m_pm_on_show_import;
  ProjectManagerCallback m_pm_on_create_browse;
  ProjectManagerCallback m_pm_on_create_confirm;
  ProjectManagerCallback m_pm_on_create_cancel;
  ProjectManagerCallback m_pm_on_import_browse;
  ProjectManagerCallback m_pm_on_import_confirm;
  ProjectManagerCallback m_pm_on_import_cancel;
  ProjectManagerIntCallback m_pm_on_selection;
  bool m_pm_callbacks_set{false};
  bool m_project_manager_mode{false};
  bool m_player_hud_mode{false};
  int m_profiler_selected_index{-1};
  ViewportLogicalRect m_cached_viewport_logical_rect{};
  BrowserLogicalRect m_cached_browser_logical_rect{};
  BrowserLogicalRect m_cached_hierarchy_logical_rect{};
  ViewportLogicalRect m_cached_rg_logical_rect{};
  bool m_docking_has_render_graph{false};
  struct CachedDockSplitterRect {
    float x{0.0f};
    float y{0.0f};
    float width{0.0f};
    float height{0.0f};
    bool vertical{false};
  };
  eastl::vector<CachedDockSplitterRect> m_cached_splitter_logical_rects;
  int m_slint_dispatch_depth{0};
  const MaterialAsset* m_blinn_phong_material_source{nullptr};
  DockManager m_dock_manager;
  DockFloatingWindowHost m_floating_host;
  ChildWindowRegistry m_child_window_registry;
  bool m_docking_visible{true};
  bool m_docking_model_dirty{true};
  float m_docking_host_w{0.0f};
  float m_preview_canvas_w{0.0f};
  float m_preview_canvas_h{0.0f};
  float m_docking_host_h{0.0f};
  bool m_docking_has_viewport{false};
  DockRect m_docking_viewport_local_rect{};
  eastl::string m_drop_highlight_path;
  bool m_viewport_drop_active{false};
  bool m_browser_drag_cursor_active{false};
  int m_browser_drag_cursor_kind{-1};
  eastl::vector<eastl::string> m_pending_os_drop_files;
  bool m_os_drop_targets_browser{false};
  eastl::vector<eastl::string> m_pending_mesh_import_paths;
  eastl::vector<eastl::string> m_pending_file_dialog_paths;
  bool m_pending_file_dialog_is_import{false};
  eastl::vector<eastl::string> m_browser_selected_grid_paths;
  eastl::string m_browser_selection_anchor_path;
  BrowserDeleteSet m_pending_browser_delete;
  bool m_pending_browser_delete_after_dirty{false};
  eastl::string m_synced_inline_rename_path;
  bool m_defer_inline_rename_sync{false};
  size_t m_history_panel_doc_count{static_cast<size_t>(-1)};
  size_t m_history_panel_doc_cursor{static_cast<size_t>(-1)};
  size_t m_history_panel_global_count{static_cast<size_t>(-1)};
  size_t m_history_panel_global_cursor{static_cast<size_t>(-1)};
  bool m_history_panel_filter_scene{false};
  bool m_history_panel_filter_global{false};
  uint64_t m_console_panel_generation{static_cast<uint64_t>(-1)};
  bool m_console_panel_collapse{false};
  bool m_console_panel_filter_log{true};
  bool m_console_panel_filter_warning{true};
  bool m_console_panel_filter_error{true};
  eastl::string m_console_panel_search;
  std::unique_ptr<RenderGraphEditorController> m_rg_controller;
  uint64_t m_rg_last_synced_revision{0};
  uint64_t m_rg_last_synced_live_revision{0};
  uint64_t m_rg_last_synced_live_seq{0};
  uint64_t m_rg_last_synced_hr_gen{static_cast<uint64_t>(-1)};
  uint64_t m_rg_last_synced_hr_fb{static_cast<uint64_t>(-1)};
  int m_rg_last_synced_hr_state{-1};
  std::string m_rg_last_synced_hr_error;
  bool m_rg_last_dock_open{false};
  bool m_rg_panel_focused{false};
  bool m_rg_palette_dirty{true};
  bool m_rg_capture_once_pending{false};
  uint64_t m_rg_capture_once_base_seq{0};
  std::string m_rg_palette_search;
  std::string m_rg_palette_category{"All"};
  enum class RgDialogKind : uint8_t {
    None = 0,
    OpenGraph = 1,
    SaveGraphAs = 2,
    BrowseShader = 3,
  };
  struct RgDialogSharedState {
    std::mutex mutex;
    bool alive{true};
    RgDialogKind completed_kind{RgDialogKind::None};
    std::string completed_path;
    std::string completed_shader_node_id;
    bool has_completed{false};
  };
  RgDialogKind m_rg_pending_dialog_kind{RgDialogKind::None};
  std::string m_rg_pending_shader_node_id;
  std::shared_ptr<RgDialogSharedState> m_rg_dialog_state{
      std::make_shared<RgDialogSharedState>()};
  std::unique_ptr<AnimationTreeEditorController> m_anim_tree_controller;
  uint64_t m_anim_tree_last_doc_rev{0};
  uint64_t m_anim_tree_last_ctrl_rev{0};
  uint64_t m_anim_tree_last_live_rev{0};
  bool m_anim_tree_last_dock_open{false};
  bool m_anim_tree_canvas_focused{false};
  bool m_scene_indicator_initialized{false};
  eastl::string m_synced_scene_path;
  bool m_synced_scene_dirty{false};
  eastl::string m_synced_project_display_name;
  Uint32 m_open_import_dialog_event{0};
  bool m_tree_folder_handled_by_slint{false};
  bool m_hierarchy_handled_by_slint{false};
  bool m_piercing_menu_add_mode{false};
  bool m_left_mouse_down_prev{false};
  bool m_applying_inspector_sync{false};
  enum class InspectorRotationEditMode : uint8_t { euler = 0, quaternion = 1 };
  enum class InspectorMultiEditMode : uint8_t { absolute = 0, delta = 1 };
  InspectorRotationEditMode m_inspector_rotation_mode{
      InspectorRotationEditMode::euler};
  InspectorMultiEditMode m_inspector_multi_edit_mode{
      InspectorMultiEditMode::absolute};
  bool m_inspector_scale_link{true};
  /// -1 = none; else field id while keyboard draft / scrub is active.
  int m_inspector_focused_field{-1};
  /// Last Transform field that triggered an edit (Absolute multi applies only this axis).
  int m_inspector_last_edited_field{-1};
  bool m_inspector_camera_edit_open{false};
  CameraComponent m_inspector_camera_edit_before{};
  bool m_inspector_camera_follow_edit_open{false};
  CameraFollowComponent m_inspector_camera_follow_edit_before{};
  bool m_inspector_tether_edit_open{false};
  TetherComponent m_inspector_tether_edit_before{};
  bool m_inspector_light_edit_open{false};
  LightComponent m_inspector_light_edit_before{};
  bool m_inspector_fog_edit_open{false};
  FogComponent m_inspector_fog_edit_before{};
  bool m_inspector_environment_edit_open{false};
  EnvironmentComponent m_inspector_environment_edit_before{};
  bool m_inspector_collider_edit_open{false};
  ColliderComponent m_inspector_collider_edit_before{};
  bool m_inspector_cct_edit_open{false};
  CharacterControllerComponent m_inspector_cct_edit_before{};
  bool m_inspector_mesh_material_edit_open{false};
  MeshAssetDescriptor m_inspector_mesh_material_edit_before{};
  bool m_inspector_behaviour_edit_open{false};
  BehaviourId m_inspector_behaviour_edit_id{k_invalid_behaviour_id};
  eastl::string m_inspector_behaviour_edit_key;
  Variant m_inspector_behaviour_edit_before;
  bool m_inspector_modifier_edit_open{false};
  size_t m_inspector_modifier_edit_index{0};
  eastl::string m_inspector_modifier_edit_key;
  SceneSkeletonModifierDef m_inspector_modifier_edit_before{};
  bool m_inspector_asset_mode{false};
  eastl::string m_inspector_asset_virtual_path;
  bool m_force_window_commit{false};
  bool m_window_resize_active{false};
  uint32_t m_resize_events_pumped{0};
  uint32_t m_resize_cooldown_frames{0};
  uint32_t m_layout_cooldown_frames{0};
  uint32_t m_last_viewport_w{0};
  uint32_t m_last_viewport_h{0};
  bool m_win32_size_modal{false};
  bool m_pending_dock_layout_present{false};
  bool m_splitter_resize_active{false};
  DockId m_hidden_native_float_during_drag{k_invalid_dock_id};
  DockId m_auto_hide_hover_widget_id{k_invalid_dock_id};
  bool m_auto_hide_hover_expand{false};
  uint64_t m_auto_hide_hover_deadline_ms{0};
  static constexpr uint32_t k_auto_hide_hover_delay_ms = 300;
  bool m_viewport_image_dirty{false};
  bool m_viewport_image_stale{true};
  bool m_pending_viewport_invalidate{false};
  uint32_t m_viewport_upload_width{0};
  uint32_t m_viewport_upload_height{0};
  /// Zero-copy: avoid re-binding Slint Image when only VkImage contents changed.
  bool m_borrowed_viewport_image_bound{false};
  uint64_t m_borrowed_viewport_vk_image{0};
  bool m_force_viewport_image_bind{false};
  bool m_last_viewport_external_bind_ok{false};
  struct BorrowedViewportImageCacheEntry {
    uint64_t vk_image{0};
    uint32_t width{0};
    uint32_t height{0};
    slint::Image image;
  };
  /// Cache Slint images for the two in-flight offscreen VkImages (double buffer).
  eastl::array<BorrowedViewportImageCacheEntry, 2> m_borrowed_viewport_cache{};
  slint::Image borrowedViewportImageForHandle(uint64_t image, uint32_t format,
                                              uint32_t layout, uint32_t width,
                                              uint32_t height);
  void clearBorrowedViewportImageCache();
  void logViewportPresentPathOnce(bool zero_copy_present) const;
  bool m_viewport_frame_ready{false};
  bool m_pending_full_skia_refresh{false};
  bool m_cached_viewport_is_perspective{true};
  /// Monotonic frame counter, incremented at the start of each beginFrame().
  uint64_t m_frame_counter{0};
  /// Frame number when SDL MOUSE_BUTTON_DOWN last toggled projection.
  /// tickProjectionTogglePointerPoll skips if m_projection_toggle_sdl_frame == m_frame_counter.
  uint64_t m_projection_toggle_sdl_frame{0};
  /// Cleared at beginFrame; blocks double-toggle when SDL + poll fire same frame.
  bool m_projection_toggle_consumed_this_frame{false};
  bool shouldPresentSkiaFrame() const;
  void updateViewportPacingTier();
  uint64_t editorViewportInteractiveRequestNs() const;
  uint64_t editorViewportIdleRequestNs() const;
  uint64_t editorViewportInteractiveHoldNs() const;
  uint64_t viewportCompositeMinGapNs() const;
  bool wouldRequestViewportCompositePeek(bool request_composite) const;
  bool shouldRequestViewportComposite(bool request_composite);
  bool m_viewport_pacing_interactive{false};
  uint64_t m_last_viewport_interaction_ns{0};
  uint64_t m_last_viewport_composite_request_ns{0};
  bool m_pending_pointer_move{false};
  float m_pending_pointer_x{0.0f};
  float m_pending_pointer_y{0.0f};
  uint32_t m_coalesced_pointer_moves{0};
  bool m_pending_cpp_drag_motion{false};
  float m_pending_cpp_drag_x{0.0f};
  float m_pending_cpp_drag_y{0.0f};
  uint32_t m_layout_resync_frames{0};
  bool m_pending_win32_chrome_sync{false};
  bool m_pending_content_browser_sync{false};
  bool m_content_browser_button_refresh{false};
  float m_design_pointer_x{0.0f};
  float m_last_mouse_window_x{-1.0f};
  float m_last_mouse_window_y{-1.0f};
  bool m_pending_sdl_mouse_motion{false};
  uint32_t m_sdl_motion_events_coalesced{0};
  uint32_t m_maximize_layout_frames{0};
  static constexpr uint32_t k_resize_cooldown_frames = 4;
  static constexpr uint32_t k_maximize_layout_frames = 12;
  static constexpr uint32_t k_layout_cooldown_frames = 6;
  static constexpr uint32_t k_layout_resync_frames = 16;

  bool m_camera_preview_visible{false};
  bool m_camera_preview_collapsed{false};
  float m_camera_preview_content_w{320.f};
  float m_camera_preview_content_h{180.f};
  ViewportLogicalRect m_camera_preview_panel_rect{};
  uint32_t m_camera_preview_image_w{0};
  uint32_t m_camera_preview_image_h{0};

  InspectorMeshPreview m_inspector_mesh_preview;
  std::optional<slint::SharedPixelBuffer<slint::Rgba8Pixel>>
      m_inspector_mesh_preview_pixel_buffer;
  bool m_inspector_mesh_preview_slint_image_bound{false};
  uint32_t m_inspector_mesh_preview_image_w{0};
  uint32_t m_inspector_mesh_preview_image_h{0};

  eastl::vector<AttachmentPreviewCardState> m_preview_cards;
  bool m_applying_preview_sync{false};
  float m_anim_timescale_before{1.0f};
  bool m_anim_timescale_dragging{false};
  uint32_t m_anim_anatomy_revision{0};
  bool m_anim_anatomy_synced{false};
  std::unique_ptr<AnimationClipEditorController> m_anim_clip_controller;
  uint64_t m_anim_clip_last_doc_rev{0};
  uint64_t m_anim_clip_last_ctrl_rev{0};
  bool m_anim_window_focused{false};
  float m_shell_delta_time{0.0f};
  bool m_prev_settings_visible{false};
};

}  // namespace Blunder
