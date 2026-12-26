#include "runtime/function/render/frame_graph/main_render_graph_builder.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph core must remain device-free and must not include vulkan.h"
#endif

#include <utility>

namespace Blunder {
namespace {

FrameGraphResourceDesc makeTextureDesc(uint32_t width, uint32_t height,
                                       FrameGraphFormat format) {
  FrameGraphResourceDesc desc{};
  desc.format = format;
  desc.width = width;
  desc.height = height;
  desc.depth = 1;
  desc.sample_count = 1;
  desc.mip_count = 1;
  desc.array_layers = 1;
  return desc;
}

FrameGraphBufferDesc makeBufferDesc(uint64_t size) {
  FrameGraphBufferDesc desc{};
  desc.size = size;
  return desc;
}

void bindCallback(GraphBuilder& builder, FrameGraphPassHandle pass,
                  MainRenderGraphCallbacks::PassFn fn,
                  const MainRenderGraphHandles& handles) {
  if (!fn) {
    return;
  }
  builder.setExecute(pass, [cb = std::move(fn), handles](
                               IFrameGraphRecorder& recorder) {
    cb(recorder, handles);
  });
}

}  // namespace

MainRenderGraphHandles MainRenderGraphBuilder::build(
    FrameGraph& graph, const MainRenderGraphConfig& config,
    const MainRenderGraphExternalResources& externals,
    const MainRenderGraphCallbacks& callbacks) {
  graph.reset();
  GraphBuilder builder(graph);
  MainRenderGraphHandles h{};

  const bool use_deferred = config.use_deferred;
  const bool use_hdr_for_fog =
      use_deferred && config.use_hdr_for_fog && config.enable_volumetric_fog;
  const bool use_vrs =
      use_deferred && !use_hdr_for_fog && config.enable_vrs &&
      !config.enable_froxel_heatmap;
  const bool use_late_occlusion =
      config.enable_gpu_driven && config.enable_late_occlusion;

  const FrameGraphResourceDesc color_desc =
      makeTextureDesc(config.width, config.height, config.color_format);
  const FrameGraphResourceDesc depth_desc =
      makeTextureDesc(config.width, config.height, config.depth_format);

  h.viewport_color =
      builder.importExternal(color_desc, externals.viewport_color,
                             "viewport.color");
  h.viewport_depth =
      builder.importExternal(depth_desc, externals.viewport_depth,
                             "viewport.depth");

  if (config.enable_shadows && externals.shadow_map != nullptr) {
    const FrameGraphResourceDesc shadow_desc = makeTextureDesc(
        config.shadow_width, config.shadow_height, FrameGraphFormat::D32_SFLOAT);
    h.shadow_map =
        builder.importExternal(shadow_desc, externals.shadow_map, "shadow.map");
  }

  if (config.enable_gpu_driven && externals.gpu_driven_indirect != nullptr &&
      externals.gpu_driven_indirect_bytes > 0) {
    h.gpu_driven_indirect = builder.importExternal(
        makeBufferDesc(externals.gpu_driven_indirect_bytes).toResourceDesc(),
        externals.gpu_driven_indirect, "gpu_driven.indirect");
  }
  if (use_late_occlusion && externals.gpu_driven_late_indirect != nullptr &&
      externals.gpu_driven_late_indirect_bytes > 0) {
    h.gpu_driven_late_indirect = builder.importExternal(
        makeBufferDesc(externals.gpu_driven_late_indirect_bytes)
            .toResourceDesc(),
        externals.gpu_driven_late_indirect, "gpu_driven.late_indirect");
  }
  if (use_deferred && externals.froxel_grid != nullptr &&
      externals.froxel_grid_bytes > 0) {
    h.froxel_grid = builder.importExternal(
        makeBufferDesc(externals.froxel_grid_bytes).toResourceDesc(),
        externals.froxel_grid, "froxel.grid", /*concurrent_queues=*/true);
  }
  if (use_deferred && externals.froxel_counts != nullptr &&
      externals.froxel_counts_bytes > 0) {
    h.froxel_counts = builder.importExternal(
        makeBufferDesc(externals.froxel_counts_bytes).toResourceDesc(),
        externals.froxel_counts, "froxel.counts", /*concurrent_queues=*/true);
  }
  if ((config.enable_sdfgi_update || config.enable_sdfgi_slice_debug) &&
      externals.sdfgi_sync != nullptr && externals.sdfgi_sync_bytes > 0) {
    h.sdfgi_sync = builder.importExternal(
        makeBufferDesc(externals.sdfgi_sync_bytes).toResourceDesc(),
        externals.sdfgi_sync, "sdfgi.sync", /*concurrent_queues=*/true);
  }
  if (use_vrs && externals.vrs_rate_prev != nullptr) {
    const FrameGraphResourceDesc vrs_desc = makeTextureDesc(
        config.vrs_rate_width, config.vrs_rate_height,
        FrameGraphFormat::R8_UINT);
    h.vrs_rate_prev = builder.importExternal(vrs_desc, externals.vrs_rate_prev,
                                             "vrs.rate_prev",
                                             /*concurrent_queues=*/true);
  }
  if (use_vrs && externals.vrs_rate_curr != nullptr) {
    const FrameGraphResourceDesc vrs_desc = makeTextureDesc(
        config.vrs_rate_width, config.vrs_rate_height,
        FrameGraphFormat::R8_UINT);
    h.vrs_rate_curr = builder.importExternal(vrs_desc, externals.vrs_rate_curr,
                                             "vrs.rate_curr",
                                             /*concurrent_queues=*/true);
  }
  if (config.enable_volumetric_fog &&
      externals.volumetric_fog_integrated != nullptr) {
    FrameGraphResourceDesc fog_desc = makeTextureDesc(
        config.fog_grid_x > 0u ? config.fog_grid_x : 1u,
        config.fog_grid_y > 0u ? config.fog_grid_y : 1u,
        FrameGraphFormat::R16G16B16A16_SFLOAT);
    fog_desc.depth = config.fog_grid_z > 0u ? config.fog_grid_z : 1u;
    h.volumetric_fog_integrated = builder.importExternal(
        fog_desc, externals.volumetric_fog_integrated,
        "volumetric_fog.integrated", /*concurrent_queues=*/true);
  }
  if (config.enable_overlay_lines && externals.overlay_lines_color != nullptr) {
    h.overlay_lines = builder.importExternal(
        color_desc, externals.overlay_lines_color, "overlay.lines");
  }
  if (config.surface_output ==
          MainRenderSurfaceOutput::CpuReadbackTransferSrc &&
      externals.readback_staging != nullptr &&
      externals.readback_staging_bytes > 0) {
    h.readback_staging = builder.importExternal(
        makeBufferDesc(externals.readback_staging_bytes).toResourceDesc(),
        externals.readback_staging, "viewport.readback_staging");
  }

  if (use_deferred) {
    h.gbuffer_albedo_ao = builder.createTransient(
        FrameGraphResourceShape::Texture,
        makeTextureDesc(config.width, config.height,
                        FrameGraphFormat::R8G8B8A8_UNORM),
        "gbuffer.albedo_ao");
    h.gbuffer_normal_mr = builder.createTransient(
        FrameGraphResourceShape::Texture,
        makeTextureDesc(config.width, config.height,
                        FrameGraphFormat::R8G8B8A8_UNORM),
        "gbuffer.normal_mr");
    h.gbuffer_receiver = builder.createTransient(
        FrameGraphResourceShape::Texture,
        makeTextureDesc(config.width, config.height,
                        config.gbuffer_receiver_format),
        "gbuffer.receiver");
    if (use_hdr_for_fog) {
      h.hdr_scene = builder.createTransient(
          FrameGraphResourceShape::Texture,
          makeTextureDesc(config.width, config.height,
                          FrameGraphFormat::R16G16B16A16_SFLOAT),
          "hdr.scene");
    }
  }
  if (config.enable_ssao) {
    h.ssao_ao = builder.createTransient(
        FrameGraphResourceShape::Texture,
        makeTextureDesc(config.width, config.height, FrameGraphFormat::R8_UNORM),
        "ssao.ao");
    h.ssao_snapshot = builder.createTransient(
        FrameGraphResourceShape::Texture, color_desc, "ssao.snapshot");
  }
  if (config.enable_dof) {
    h.dof_snapshot = builder.createTransient(
        FrameGraphResourceShape::Texture, color_desc, "dof.snapshot");
  }
  if (config.enable_volumetric_fog && !use_hdr_for_fog) {
    h.fog_snapshot = builder.createTransient(
        FrameGraphResourceShape::Texture, color_desc, "fog.snapshot");
  }
  const bool run_overlay_aa =
      config.enable_overlay_lines && config.enable_overlay_aa &&
      h.overlay_lines.valid();
  if (run_overlay_aa) {
    h.overlay_aa_snapshot = builder.createTransient(
        FrameGraphResourceShape::Texture, color_desc, "overlay_aa.snapshot");
  }

  // Pass construction (declaration order defines tie-breaks & resource edges).
  if (config.enable_gpu_driven) {
    h.pass_cull = builder.addPass("viewport.cull");
    if (h.gpu_driven_indirect.valid()) {
      builder.write(h.pass_cull, h.gpu_driven_indirect,
                    FrameGraphUsage::Storage);
    } else {
      builder.markSink(h.pass_cull);
    }
  }

  if (config.enable_shadows && h.shadow_map.valid()) {
    h.pass_shadow = builder.addPass("viewport.shadow");
    if (h.gpu_driven_indirect.valid()) {
      builder.read(h.pass_shadow, h.gpu_driven_indirect,
                   FrameGraphUsage::IndirectArgs);
    }
    builder.write(h.pass_shadow, h.shadow_map,
                  FrameGraphUsage::DepthAttachment);
  }

  if (config.enable_sdfgi_update) {
    h.pass_sdfgi_update = builder.addPass("viewport.sdfgi_update",
                                          FrameGraphQueueKind::AsyncCompute);
    if (h.sdfgi_sync.valid()) {
      builder.write(h.pass_sdfgi_update, h.sdfgi_sync,
                    FrameGraphUsage::TransferDst);
    }
    if (!h.sdfgi_sync.valid() ||
        (!use_deferred && !config.enable_sdfgi_slice_debug)) {
      builder.markSink(h.pass_sdfgi_update);
    }
  }

  if (use_deferred) {
    h.pass_gbuffer = builder.addPass("viewport.gbuffer");
    if (h.gpu_driven_indirect.valid()) {
      builder.read(h.pass_gbuffer, h.gpu_driven_indirect,
                   FrameGraphUsage::IndirectArgs);
    }
    builder.write(h.pass_gbuffer, h.gbuffer_albedo_ao,
                  FrameGraphUsage::ColorAttachment);
    builder.write(h.pass_gbuffer, h.gbuffer_normal_mr,
                  FrameGraphUsage::ColorAttachment);
    builder.write(h.pass_gbuffer, h.gbuffer_receiver,
                  FrameGraphUsage::ColorAttachment);
    builder.write(h.pass_gbuffer, h.viewport_depth,
                  FrameGraphUsage::DepthAttachment);

    if (use_late_occlusion && h.gpu_driven_late_indirect.valid()) {
      h.pass_gbuffer_late_hiz = builder.addPass("viewport.gbuffer_late_hiz");
      builder.read(h.pass_gbuffer_late_hiz, h.viewport_depth,
                   FrameGraphUsage::Sampled);
      builder.write(h.pass_gbuffer_late_hiz, h.gpu_driven_late_indirect,
                    FrameGraphUsage::Storage);

      h.pass_gbuffer_late = builder.addPass("viewport.gbuffer_late");
      builder.read(h.pass_gbuffer_late, h.gpu_driven_late_indirect,
                   FrameGraphUsage::IndirectArgs);
      builder.write(h.pass_gbuffer_late, h.gbuffer_albedo_ao,
                    FrameGraphUsage::ColorAttachment);
      builder.write(h.pass_gbuffer_late, h.gbuffer_normal_mr,
                    FrameGraphUsage::ColorAttachment);
      builder.write(h.pass_gbuffer_late, h.gbuffer_receiver,
                    FrameGraphUsage::ColorAttachment);
      builder.write(h.pass_gbuffer_late, h.viewport_depth,
                    FrameGraphUsage::DepthAttachment);
    }

    if (config.enable_vsm_page_mark || config.enable_gpu_driven) {
      h.pass_depth_post = builder.addPass("viewport.depth_post");
      builder.read(h.pass_depth_post, h.viewport_depth,
                   FrameGraphUsage::Sampled);
      builder.markSink(h.pass_depth_post);
      // Serialized: mutates shared GpuDrivenRenderer Hi-Z / MeshShadowSystem
      // page-mark state while reading viewport.depth.
      builder.setAllowParallelRecord(h.pass_depth_post, false);
    }

    h.pass_froxel_fill = builder.addPass("viewport.froxel_fill",
                                         FrameGraphQueueKind::AsyncCompute);
    if (h.froxel_grid.valid()) {
      builder.write(h.pass_froxel_fill, h.froxel_grid,
                    FrameGraphUsage::Storage);
    }
    if (h.froxel_counts.valid()) {
      builder.write(h.pass_froxel_fill, h.froxel_counts,
                    FrameGraphUsage::Storage);
    }
    if (!h.froxel_grid.valid() && !h.froxel_counts.valid()) {
      builder.markSink(h.pass_froxel_fill);
    }

    h.pass_lighting = builder.addPass("viewport.lighting");
    builder.read(h.pass_lighting, h.gbuffer_albedo_ao,
                 FrameGraphUsage::Sampled);
    builder.read(h.pass_lighting, h.gbuffer_normal_mr,
                 FrameGraphUsage::Sampled);
    builder.read(h.pass_lighting, h.gbuffer_receiver, FrameGraphUsage::Sampled);
    builder.read(h.pass_lighting, h.viewport_depth, FrameGraphUsage::Sampled);
    if (h.shadow_map.valid()) {
      builder.read(h.pass_lighting, h.shadow_map, FrameGraphUsage::Sampled);
    }
    if (h.froxel_grid.valid()) {
      builder.read(h.pass_lighting, h.froxel_grid, FrameGraphUsage::Storage);
    }
    if (h.froxel_counts.valid()) {
      builder.read(h.pass_lighting, h.froxel_counts, FrameGraphUsage::Storage);
    }
    if (config.enable_sdfgi_update && h.sdfgi_sync.valid()) {
      builder.read(h.pass_lighting, h.sdfgi_sync, FrameGraphUsage::Storage);
    }
    if (use_vrs && h.vrs_rate_prev.valid()) {
      builder.read(h.pass_lighting, h.vrs_rate_prev,
                   FrameGraphUsage::ShadingRate);
    }
    builder.write(h.pass_lighting,
                  use_hdr_for_fog ? h.hdr_scene : h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
    // Serialized: reads shared GpuDrivenRenderer / MeshShadowSystem state and
    // updates DeferredRenderPath lighting uniforms & descriptor cache.
    builder.setAllowParallelRecord(h.pass_lighting, false);

    if (use_vrs) {
      h.pass_vrs_sobel = builder.addPass("viewport.vrs_sobel",
                                         FrameGraphQueueKind::AsyncCompute);
      builder.read(h.pass_vrs_sobel, h.viewport_color,
                   FrameGraphUsage::Sampled);
      if (h.vrs_rate_curr.valid()) {
        builder.write(h.pass_vrs_sobel, h.vrs_rate_curr,
                      FrameGraphUsage::Storage);
      } else {
        builder.markSink(h.pass_vrs_sobel);
      }
      if (config.enable_vrs_rate_mask) {
        h.pass_vrs_rate_mask = builder.addPass("viewport.vrs_rate_mask");
        if (h.vrs_rate_curr.valid()) {
          builder.read(h.pass_vrs_rate_mask, h.vrs_rate_curr,
                       FrameGraphUsage::Sampled);
        }
        builder.write(h.pass_vrs_rate_mask, h.viewport_color,
                      FrameGraphUsage::ColorAttachment);
      }
    }

    if (use_hdr_for_fog) {
      if (config.enable_hdr_ribbons) {
        h.pass_hdr_ribbons = builder.addPass("viewport.hdr_ribbons");
        builder.read(h.pass_hdr_ribbons, h.viewport_depth,
                     FrameGraphUsage::DepthAttachment);
        builder.write(h.pass_hdr_ribbons, h.hdr_scene,
                      FrameGraphUsage::ColorAttachment);
      }
      h.pass_volumetric_fog_compute = builder.addPass(
          "viewport.volumetric_fog_compute", FrameGraphQueueKind::AsyncCompute);
      if (h.volumetric_fog_integrated.valid()) {
        builder.write(h.pass_volumetric_fog_compute,
                      h.volumetric_fog_integrated, FrameGraphUsage::Storage);
      } else {
        builder.markSink(h.pass_volumetric_fog_compute);
      }
      h.pass_volumetric_fog = builder.addPass("viewport.volumetric_fog");
      if (h.volumetric_fog_integrated.valid()) {
        builder.read(h.pass_volumetric_fog, h.volumetric_fog_integrated,
                     FrameGraphUsage::Sampled);
      }
      builder.read(h.pass_volumetric_fog, h.viewport_depth,
                   FrameGraphUsage::Sampled);
      builder.read(h.pass_volumetric_fog, h.hdr_scene,
                   FrameGraphUsage::Sampled);
      builder.write(h.pass_volumetric_fog, h.viewport_color,
                    FrameGraphUsage::ColorAttachment);
    }

    if (config.enable_post_lighting) {
      h.pass_post_lighting = builder.addPass("viewport.post_lighting");
      builder.read(h.pass_post_lighting, h.viewport_depth,
                   FrameGraphUsage::DepthAttachment);
      builder.write(h.pass_post_lighting, h.viewport_color,
                    FrameGraphUsage::ColorAttachment);
    }
  } else {
    h.pass_forward_scene = builder.addPass("viewport.scene");
    if (h.shadow_map.valid()) {
      builder.read(h.pass_forward_scene, h.shadow_map,
                   FrameGraphUsage::Sampled);
    }
    if (h.gpu_driven_indirect.valid()) {
      builder.read(h.pass_forward_scene, h.gpu_driven_indirect,
                   FrameGraphUsage::IndirectArgs);
    }
    builder.write(h.pass_forward_scene, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
    builder.write(h.pass_forward_scene, h.viewport_depth,
                  FrameGraphUsage::DepthAttachment);

    if (use_late_occlusion && h.gpu_driven_late_indirect.valid()) {
      h.pass_forward_late_hiz = builder.addPass("viewport.scene_late_hiz");
      builder.read(h.pass_forward_late_hiz, h.viewport_depth,
                   FrameGraphUsage::Sampled);
      builder.write(h.pass_forward_late_hiz, h.gpu_driven_late_indirect,
                    FrameGraphUsage::Storage);

      h.pass_forward_late = builder.addPass("viewport.scene_late");
      if (h.shadow_map.valid()) {
        builder.read(h.pass_forward_late, h.shadow_map,
                     FrameGraphUsage::Sampled);
      }
      builder.read(h.pass_forward_late, h.gpu_driven_late_indirect,
                   FrameGraphUsage::IndirectArgs);
      builder.write(h.pass_forward_late, h.viewport_color,
                    FrameGraphUsage::ColorAttachment);
      builder.write(h.pass_forward_late, h.viewport_depth,
                    FrameGraphUsage::DepthAttachment);
    }

    if (config.enable_gpu_driven) {
      h.pass_depth_post = builder.addPass("viewport.depth_post");
      builder.read(h.pass_depth_post, h.viewport_depth,
                   FrameGraphUsage::Sampled);
      builder.markSink(h.pass_depth_post);
      // Serialized: mutates shared GpuDrivenRenderer Hi-Z caches while reading
      // viewport.depth.
      builder.setAllowParallelRecord(h.pass_depth_post, false);
    }
  }

  // Overlays execute after HDR volumetric_fog + post_lighting so viewport.color
  // is initialized before LOAD and fog cannot overwrite selection outlines.
  if (config.enable_outline) {
    h.pass_outline = builder.addPass("viewport.outline");
    builder.read(h.pass_outline, h.viewport_depth, FrameGraphUsage::Sampled);
    builder.write(h.pass_outline, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
  }

  if (config.enable_overlay_lines && h.overlay_lines.valid()) {
    h.pass_overlay_lines = builder.addPass("viewport.overlay_lines");
    builder.read(h.pass_overlay_lines, h.viewport_depth,
                 FrameGraphUsage::DepthAttachment);
    builder.write(h.pass_overlay_lines, h.overlay_lines,
                  FrameGraphUsage::ColorAttachment);
    if (run_overlay_aa) {
      h.pass_overlay_aa_snapshot =
          builder.addPass("viewport.overlay_aa_snapshot");
      builder.read(h.pass_overlay_aa_snapshot, h.viewport_color,
                   FrameGraphUsage::TransferSrc);
      builder.write(h.pass_overlay_aa_snapshot, h.overlay_aa_snapshot,
                    FrameGraphUsage::TransferDst);

      h.pass_overlay_aa = builder.addPass("viewport.overlay_aa");
      builder.read(h.pass_overlay_aa, h.overlay_lines,
                   FrameGraphUsage::Sampled);
      builder.read(h.pass_overlay_aa, h.overlay_aa_snapshot,
                   FrameGraphUsage::Sampled);
      builder.read(h.pass_overlay_aa, h.viewport_depth,
                   FrameGraphUsage::DepthAttachment);
      builder.write(h.pass_overlay_aa, h.viewport_color,
                    FrameGraphUsage::ColorAttachment);
    } else {
      builder.markSink(h.pass_overlay_lines);
    }
  }

  if (config.enable_volumetric_fog && !use_hdr_for_fog) {
    h.pass_fog_snapshot = builder.addPass("viewport.fog_snapshot");
    builder.read(h.pass_fog_snapshot, h.viewport_color,
                 FrameGraphUsage::TransferSrc);
    builder.write(h.pass_fog_snapshot, h.fog_snapshot,
                  FrameGraphUsage::TransferDst);

    h.pass_volumetric_fog_compute = builder.addPass(
        "viewport.volumetric_fog_compute", FrameGraphQueueKind::AsyncCompute);
    if (h.volumetric_fog_integrated.valid()) {
      builder.write(h.pass_volumetric_fog_compute, h.volumetric_fog_integrated,
                    FrameGraphUsage::Storage);
    } else {
      builder.markSink(h.pass_volumetric_fog_compute);
    }

    h.pass_volumetric_fog = builder.addPass("viewport.volumetric_fog");
    if (h.volumetric_fog_integrated.valid()) {
      builder.read(h.pass_volumetric_fog, h.volumetric_fog_integrated,
                   FrameGraphUsage::Sampled);
    }
    builder.read(h.pass_volumetric_fog, h.viewport_depth,
                 FrameGraphUsage::Sampled);
    builder.read(h.pass_volumetric_fog, h.fog_snapshot,
                 FrameGraphUsage::Sampled);
    builder.write(h.pass_volumetric_fog, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
  }

  if (config.enable_ssao) {
    h.pass_ssao_generate = builder.addPass("viewport.ssao_generate");
    builder.read(h.pass_ssao_generate, h.viewport_depth,
                 FrameGraphUsage::Sampled);
    builder.write(h.pass_ssao_generate, h.ssao_ao,
                  FrameGraphUsage::ColorAttachment);

    h.pass_ssao_snapshot = builder.addPass("viewport.ssao_snapshot");
    builder.read(h.pass_ssao_snapshot, h.viewport_color,
                 FrameGraphUsage::TransferSrc);
    builder.write(h.pass_ssao_snapshot, h.ssao_snapshot,
                  FrameGraphUsage::TransferDst);

    h.pass_ssao_composite = builder.addPass("viewport.ssao_composite");
    builder.read(h.pass_ssao_composite, h.ssao_snapshot,
                 FrameGraphUsage::Sampled);
    builder.read(h.pass_ssao_composite, h.ssao_ao, FrameGraphUsage::Sampled);
    builder.write(h.pass_ssao_composite, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
  }

  if (config.enable_dof) {
    h.pass_dof_snapshot = builder.addPass("viewport.dof_snapshot");
    builder.read(h.pass_dof_snapshot, h.viewport_color,
                 FrameGraphUsage::TransferSrc);
    builder.write(h.pass_dof_snapshot, h.dof_snapshot,
                  FrameGraphUsage::TransferDst);

    h.pass_dof = builder.addPass("viewport.dof");
    builder.read(h.pass_dof, h.dof_snapshot, FrameGraphUsage::Sampled);
    builder.read(h.pass_dof, h.viewport_depth, FrameGraphUsage::Sampled);
    builder.write(h.pass_dof, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
  }

  if (config.enable_sdfgi_slice_debug) {
    h.pass_sdfgi_slice_debug = builder.addPass("viewport.sdfgi_slice_debug");
    if (h.sdfgi_sync.valid()) {
      builder.read(h.pass_sdfgi_slice_debug, h.sdfgi_sync,
                   FrameGraphUsage::Storage);
    }
    builder.write(h.pass_sdfgi_slice_debug, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
  }

  if (config.enable_debug_draw) {
    h.pass_debug_draw = builder.addPass("viewport.debug_draw");
    builder.read(h.pass_debug_draw, h.viewport_depth,
                 FrameGraphUsage::DepthAttachment);
    builder.write(h.pass_debug_draw, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
  }

  if (config.enable_screen_overlays) {
    h.pass_screen = builder.addPass("viewport.screen");
    builder.read(h.pass_screen, h.viewport_depth,
                 FrameGraphUsage::DepthAttachment);
    builder.write(h.pass_screen, h.viewport_color,
                  FrameGraphUsage::ColorAttachment);
  }

  h.pass_copy = builder.addPass("viewport.copy");
  if (config.surface_output ==
      MainRenderSurfaceOutput::CpuReadbackTransferSrc) {
    builder.read(h.pass_copy, h.viewport_color, FrameGraphUsage::TransferSrc);
    if (h.readback_staging.valid()) {
      builder.write(h.pass_copy, h.readback_staging,
                    FrameGraphUsage::TransferDst);
    }
  } else {
    builder.read(h.pass_copy, h.viewport_color, FrameGraphUsage::Sampled);
  }
  if (use_vrs && h.vrs_rate_curr.valid()) {
    builder.read(h.pass_copy, h.vrs_rate_curr, FrameGraphUsage::ShadingRate);
  }
  builder.markSink(h.pass_copy);

  if (h.pass_cull.valid()) bindCallback(builder, h.pass_cull, callbacks.on_cull, h);
  if (h.pass_shadow.valid()) bindCallback(builder, h.pass_shadow, callbacks.on_shadow, h);
  if (h.pass_sdfgi_update.valid()) bindCallback(builder, h.pass_sdfgi_update, callbacks.on_sdfgi_update, h);
  if (h.pass_gbuffer.valid()) bindCallback(builder, h.pass_gbuffer, callbacks.on_gbuffer, h);
  if (h.pass_gbuffer_late_hiz.valid()) bindCallback(builder, h.pass_gbuffer_late_hiz, callbacks.on_gbuffer_late_hiz, h);
  if (h.pass_gbuffer_late.valid()) bindCallback(builder, h.pass_gbuffer_late, callbacks.on_gbuffer_late, h);
  if (h.pass_depth_post.valid()) bindCallback(builder, h.pass_depth_post, callbacks.on_depth_post, h);
  if (h.pass_froxel_fill.valid()) bindCallback(builder, h.pass_froxel_fill, callbacks.on_froxel_fill, h);
  if (h.pass_lighting.valid()) bindCallback(builder, h.pass_lighting, callbacks.on_lighting, h);
  if (h.pass_vrs_sobel.valid()) bindCallback(builder, h.pass_vrs_sobel, callbacks.on_vrs_sobel, h);
  if (h.pass_vrs_rate_mask.valid()) bindCallback(builder, h.pass_vrs_rate_mask, callbacks.on_vrs_rate_mask, h);
  if (h.pass_hdr_ribbons.valid()) bindCallback(builder, h.pass_hdr_ribbons, callbacks.on_hdr_ribbons, h);
  if (h.pass_fog_snapshot.valid()) bindCallback(builder, h.pass_fog_snapshot, callbacks.on_fog_snapshot, h);
  if (h.pass_volumetric_fog_compute.valid()) bindCallback(builder, h.pass_volumetric_fog_compute, callbacks.on_volumetric_fog_compute, h);
  if (h.pass_volumetric_fog.valid()) bindCallback(builder, h.pass_volumetric_fog, callbacks.on_volumetric_fog, h);
  if (h.pass_post_lighting.valid()) bindCallback(builder, h.pass_post_lighting, callbacks.on_post_lighting, h);
  if (h.pass_forward_scene.valid()) bindCallback(builder, h.pass_forward_scene, callbacks.on_forward_scene, h);
  if (h.pass_forward_late_hiz.valid()) bindCallback(builder, h.pass_forward_late_hiz, callbacks.on_forward_late_hiz, h);
  if (h.pass_forward_late.valid()) bindCallback(builder, h.pass_forward_late, callbacks.on_forward_late, h);
  if (h.pass_outline.valid()) bindCallback(builder, h.pass_outline, callbacks.on_outline, h);
  if (h.pass_overlay_lines.valid()) bindCallback(builder, h.pass_overlay_lines, callbacks.on_overlay_lines, h);
  if (h.pass_overlay_aa_snapshot.valid()) bindCallback(builder, h.pass_overlay_aa_snapshot, callbacks.on_overlay_aa_snapshot, h);
  if (h.pass_overlay_aa.valid()) bindCallback(builder, h.pass_overlay_aa, callbacks.on_overlay_aa, h);
  if (h.pass_ssao_generate.valid()) bindCallback(builder, h.pass_ssao_generate, callbacks.on_ssao_generate, h);
  if (h.pass_ssao_snapshot.valid()) bindCallback(builder, h.pass_ssao_snapshot, callbacks.on_ssao_snapshot, h);
  if (h.pass_ssao_composite.valid()) bindCallback(builder, h.pass_ssao_composite, callbacks.on_ssao_composite, h);
  if (h.pass_dof_snapshot.valid()) bindCallback(builder, h.pass_dof_snapshot, callbacks.on_dof_snapshot, h);
  if (h.pass_dof.valid()) bindCallback(builder, h.pass_dof, callbacks.on_dof, h);
  if (h.pass_sdfgi_slice_debug.valid()) bindCallback(builder, h.pass_sdfgi_slice_debug, callbacks.on_sdfgi_slice_debug, h);
  if (h.pass_debug_draw.valid()) bindCallback(builder, h.pass_debug_draw, callbacks.on_debug_draw, h);
  if (h.pass_screen.valid()) bindCallback(builder, h.pass_screen, callbacks.on_screen, h);
  if (h.pass_copy.valid()) bindCallback(builder, h.pass_copy, callbacks.on_copy, h);

  return h;
}

}  // namespace Blunder
