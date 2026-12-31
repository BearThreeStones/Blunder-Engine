#include "runtime/function/render/render_system.h"

#include <vulkan/vulkan.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "runtime/core/base/macro.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/debug/gpu_timestamp_queries.h"
#include "runtime/function/debug/tracy_vk_instrument.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/deferred/deferred_render_path.h"
#include "runtime/function/render/forward/forward_frame_state.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/forward/forward_render_path.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"
#include "runtime/function/render/frame_graph/main_render_graph_builder.h"
#include "runtime/function/render/frame_graph/render_graph_compiler.h"
#include "runtime/function/render/frame_graph/render_graph_hot_reload.h"
#include "runtime/function/render/gpu_driven/gpu_driven_renderer.h"
#include "runtime/function/render/offscreen_render_target.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/render/overlay/overlay_system.h"
#include "runtime/function/render/post/dof_pass.h"
#include "runtime/function/render/post/ssao_pass.h"
#include "runtime/function/render/post/volumetric_fog_pass.h"
#include "runtime/function/render/render_system_internal.h"
#include "runtime/function/render/sdfgi/sdfgi_cascade_pass.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/shadow/shadow_map_target.h"
#include "runtime/function/render/volumetric_fog_math.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan_backend/vulkan_custom_pass_runtime.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_executor.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"
#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_buffer.h"
#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_texture.h"
#include "runtime/function/render/vulkan_backend/vulkan_transient_pool.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/ui/viewport/ui_viewport_bridge.h"

namespace Blunder {

namespace {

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

bool sdfgiCascadeForcedOn() {
  const char* env = std::getenv("BLUNDER_SDFGI_CASCADE");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
}

bool editorOverlayAaEnabled() {
  const char* env = std::getenv("BLUNDER_EDITOR_OVERLAY_AA");
  return env != nullptr && (env[0] == '1' || env[0] == 't' || env[0] == 'T');
}

}  // namespace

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

  OffscreenRenderTarget* offscreen = render_system_detail::vkOffscreenRt(this);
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
       (frame_state.environment_enabled &&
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
        frame_state.environment_enabled &&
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
        frame_state.environment_enabled, &frame_state.shading.light_direction,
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
          display.look_enabled = lighting_frame_state.environment_enabled;
          display.tonemap_mode =
              lighting_frame_state.environment_enabled
                  ? std::clamp(
                        lighting_frame_state.world_environment.tonemap_mode, 0,
                        3)
                  : 0;
          display.lut_strength =
              (lighting_frame_state.environment_enabled &&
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
      display.look_enabled = lighting_frame_state.environment_enabled;
      display.tonemap_mode =
          lighting_frame_state.environment_enabled
              ? std::clamp(lighting_frame_state.world_environment.tonemap_mode,
                           0, 3)
              : 0;
      display.lut_strength =
          (lighting_frame_state.environment_enabled &&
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
      const bool environment_enabled = frame_state.environment_enabled;
      const int tm =
          environment_enabled
              ? std::clamp(frame_state.world_environment.tonemap_mode, 0, 3)
              : 0;
      const float lut_strength =
          (environment_enabled && frame_state.world_environment.lut_enabled)
              ? 1.0f
              : 0.0f;
      m_overlay_system->setWorldDisplayGrade(
          environment_enabled, tm, lut_strength,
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

  const bool parallel_enabled =
      !render_system_detail::parallelRecordingDisabled();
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
        render_system_detail::vkCtx(this)->hasDedicatedComputeQueue(),
        run_parallel};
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
              render_system_detail::vkCtx(this)->hasDedicatedComputeQueue();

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

}  // namespace Blunder
