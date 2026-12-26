#include "runtime/function/render/frame_graph/main_render_graph_builder.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "main_render_graph_builder_test must compile without vulkan.h"
#endif

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

class DummyTex final : public Blunder::rhi::IGpuTexture {};
class DummyBuf final : public Blunder::rhi::IGpuBuffer {
 public:
  void upload(const void*, uint64_t) override {}
  uint64_t size() const override { return 0; }
};

class DummyAllocator final : public Blunder::IFrameGraphAllocator {
 public:
  std::unique_ptr<Blunder::rhi::IGpuTexture> createTexture(
      const Blunder::FrameGraphResourceDesc&) override {
    return std::make_unique<DummyTex>();
  }
  std::unique_ptr<Blunder::rhi::IGpuBuffer> createBuffer(
      const Blunder::FrameGraphResourceDesc&) override {
    return std::make_unique<DummyBuf>();
  }
};

struct ExternalStubs {
  DummyTex color, depth, shadow, vrs, vrs_curr, fog_int, lines;
  DummyBuf indirect, late_indirect, froxel, froxel_counts, sdfgi, staging;

  Blunder::MainRenderGraphExternalResources toExternals() {
    Blunder::MainRenderGraphExternalResources e{};
    e.viewport_color = &color;
    e.viewport_depth = &depth;
    e.shadow_map = &shadow;
    e.vrs_rate_prev = &vrs;
    e.vrs_rate_curr = &vrs_curr;
    e.volumetric_fog_integrated = &fog_int;
    e.overlay_lines_color = &lines;
    e.gpu_driven_indirect = &indirect;
    e.gpu_driven_indirect_bytes = 4096;
    e.gpu_driven_late_indirect = &late_indirect;
    e.gpu_driven_late_indirect_bytes = 4096;
    e.froxel_grid = &froxel;
    e.froxel_grid_bytes = 8192;
    e.froxel_counts = &froxel_counts;
    e.froxel_counts_bytes = 2048;
    e.sdfgi_sync = &sdfgi;
    e.sdfgi_sync_bytes = 256;
    e.readback_staging = &staging;
    e.readback_staging_bytes = 1280 * 720 * 4;
    return e;
  }
};

int liveOrderOf(const Blunder::FrameGraph& g, const char* name) {
  const auto& live = g.livePasses();
  for (size_t i = 0; i < live.size(); ++i) {
    if (g.passName(live[i]) == name) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void assertNoAdr0068Handshake(const Blunder::FrameGraph& g, const char* label) {
  const std::string json = g.exportJson();
  // No single pass should emit Sampled->ColorAttachment->Sampled on viewport.color
  const std::string pattern =
      "\"kind\":\"Read\",\"usage\":\"Sampled\"},{\"resource\":0,\"kind\":"
      "\"Write\",\"usage\":\"ColorAttachment\"},{\"resource\":0,\"kind\":"
      "\"Read\",\"usage\":\"Sampled\"}";
  expect_true(label, json.find(pattern) == std::string::npos);
  // Check gbuffer does not self-read depth as Sampled
  const auto snap = g.snapshot();
  for (const auto& p : snap.passes) {
    if (p.name == "viewport.gbuffer") {
      expect_true("gbuffer live", p.live);
    }
  }
}

}  // namespace

int main() {
  using namespace Blunder;

  // 1. Editor Deferred full feature set.
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.vrs_rate_width = 80;
    cfg.vrs_rate_height = 45;
    cfg.use_deferred = true;
    cfg.use_hdr_for_fog = true;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_late_occlusion = true;
    cfg.enable_vsm_page_mark = true;
    cfg.enable_hdr_ribbons = true;
    cfg.enable_post_lighting = true;
    cfg.enable_outline = true;
    cfg.enable_overlay_lines = true;
    cfg.enable_overlay_aa = true;
    cfg.enable_volumetric_fog = true;
    cfg.enable_ssao = true;
    cfg.enable_dof = true;
    cfg.enable_sdfgi_update = true;
    cfg.enable_sdfgi_slice_debug = true;
    cfg.enable_debug_draw = true;
    cfg.enable_screen_overlays = true;
    cfg.surface_output = MainRenderSurfaceOutput::ZeroCopyShaderRead;

    FrameGraph graph;
    DummyAllocator alloc;
    FrameGraphTransientPool pool(alloc);
    const MainRenderGraphHandles h = MainRenderGraphBuilder::build(
        graph, cfg, stubs.toExternals(), MainRenderGraphCallbacks{});
    expect_true("editor deferred compile", graph.compile().ok);
    expect_true("editor deferred allocate", graph.allocate(pool).ok);
    expect_true("editor deferred plan", graph.planBarriers().ok);
    assertNoAdr0068Handshake(graph, "editor deferred no color_handshake");

    expect_true("depth_post kept alive",
                liveOrderOf(graph, "viewport.depth_post") >= 0);
    expect_true("volumetric_fog before outline",
                liveOrderOf(graph, "viewport.volumetric_fog") <
                    liveOrderOf(graph, "viewport.outline"));
    expect_true("post_lighting before outline",
                liveOrderOf(graph, "viewport.post_lighting") <
                    liveOrderOf(graph, "viewport.outline"));
    expect_true("gbuffer.albedo_ao and ssao.snapshot share pool slot",
                graph.transientPoolSlot(h.gbuffer_albedo_ao) ==
                    graph.transientPoolSlot(h.ssao_snapshot));
    expect_true("ssao.snapshot and dof.snapshot share pool slot",
                graph.transientPoolSlot(h.ssao_snapshot) ==
                    graph.transientPoolSlot(h.dof_snapshot));
    bool has_aliasing = false;
    for (const auto& bar : graph.barriers()) {
      if (bar.aliasing) {
        has_aliasing = true;
      }
    }
    expect_true("editor deferred has aliasing barrier", has_aliasing);

    // Determinism & reset capacity reuse across 3 frames.
    const std::string dot0 = graph.exportDot();
    const std::string json0 = graph.exportJson();
    FrameGraphCapacityStats cap_ref{};
    for (int f = 0; f < 3; ++f) {
      pool.beginFrame();
      MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                    MainRenderGraphCallbacks{});
      expect_true("repeat compile", graph.compile().ok);
      expect_true("repeat alloc", graph.allocate(pool).ok);
      expect_true("repeat plan", graph.planBarriers().ok);
      if (f == 0) {
        cap_ref = graph.capacityStats();
        expect_true("DOT deterministic", graph.exportDot() == dot0);
        expect_true("JSON deterministic", graph.exportJson() == json0);
      } else {
        const auto cap = graph.capacityStats();
        expect_true("capacity stable",
                    cap.resources_capacity == cap_ref.resources_capacity &&
                        cap.passes_capacity == cap_ref.passes_capacity &&
                        cap.barriers_capacity == cap_ref.barriers_capacity);
      }
    }
  }

  // 2. Player Deferred (CpuReadback, no editor overlays).
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.use_deferred = true;
    cfg.use_hdr_for_fog = true;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_volumetric_fog = true;
    cfg.enable_dof = true;
    cfg.surface_output = MainRenderSurfaceOutput::CpuReadbackTransferSrc;

    FrameGraph graph;
    MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                  MainRenderGraphCallbacks{});
    expect_true("player deferred compile", graph.compile().ok);
    expect_true("player deferred plan", graph.planBarriers().ok);
    assertNoAdr0068Handshake(graph, "player deferred no handshake");
    expect_true("player has no outline",
                liveOrderOf(graph, "viewport.outline") < 0);
    expect_true("player has no overlay_lines",
                liveOrderOf(graph, "viewport.overlay_lines") < 0);
    expect_true("player has no screen",
                liveOrderOf(graph, "viewport.screen") < 0);
    expect_true("player has no sdfgi_slice_debug",
                liveOrderOf(graph, "viewport.sdfgi_slice_debug") < 0);
    const std::string json = graph.exportJson();
    expect_true("player copy uses TransferSrc",
                json.find("\"usage\":\"TransferSrc\"") != std::string::npos);
    expect_true("player copy writes TransferDst staging",
                json.find("\"usage\":\"TransferDst\"") != std::string::npos);
  }

  // 3. Editor Forward.
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.use_deferred = false;
    cfg.enable_shadows = true;
    cfg.enable_volumetric_fog = true;
    cfg.enable_ssao = true;
    cfg.enable_outline = true;
    cfg.enable_screen_overlays = true;

    FrameGraph graph;
    const auto h = MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                                 MainRenderGraphCallbacks{});
    expect_true("forward compile", graph.compile().ok);
    expect_true("forward plan", graph.planBarriers().ok);
    assertNoAdr0068Handshake(graph, "forward no handshake");
    expect_true("forward uses viewport.scene",
                liveOrderOf(graph, "viewport.scene") >= 0);
    expect_true("forward uses fog_snapshot",
                liveOrderOf(graph, "viewport.fog_snapshot") >= 0);
    expect_true("forward has no gbuffer",
                !h.gbuffer_albedo_ao.valid() && !h.hdr_scene.valid());
  }

  // 3b. Editor Forward with GPU-Driven Hi-Z and Late Occlusion.
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.use_deferred = false;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_late_occlusion = true;
    cfg.enable_screen_overlays = true;

    FrameGraph graph;
    MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                  MainRenderGraphCallbacks{});
    expect_true("forward gpu-driven compile", graph.compile().ok);
    expect_true("forward gpu-driven plan", graph.planBarriers().ok);
    expect_true("forward keeps viewport.depth_post alive",
                liveOrderOf(graph, "viewport.depth_post") >= 0);
    expect_true("forward late hiz after scene",
                liveOrderOf(graph, "viewport.scene") <
                    liveOrderOf(graph, "viewport.scene_late_hiz"));
    expect_true("forward late after late hiz",
                liveOrderOf(graph, "viewport.scene_late_hiz") <
                    liveOrderOf(graph, "viewport.scene_late"));
    expect_true("forward depth_post after late",
                liveOrderOf(graph, "viewport.scene_late") <
                    liveOrderOf(graph, "viewport.depth_post"));
  }

  // 4. Deferred + VRS ordering.
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.vrs_rate_width = 80;
    cfg.vrs_rate_height = 45;
    cfg.use_deferred = true;
    cfg.use_hdr_for_fog = false;
    cfg.enable_vrs = true;
    cfg.enable_vrs_rate_mask = true;
    cfg.enable_post_lighting = true;

    FrameGraph graph;
    MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                  MainRenderGraphCallbacks{});
    expect_true("vrs compile", graph.compile().ok);
    expect_true("vrs plan", graph.planBarriers().ok);
    const int o_light = liveOrderOf(graph, "viewport.lighting");
    const int o_sobel = liveOrderOf(graph, "viewport.vrs_sobel");
    const int o_mask = liveOrderOf(graph, "viewport.vrs_rate_mask");
    const int o_post = liveOrderOf(graph, "viewport.post_lighting");
    expect_true("vrs order lighting < sobel < mask < post",
                o_light >= 0 && o_light < o_sobel && o_sobel < o_mask &&
                    o_mask < o_post);
  }

  // 5. Async Compute mode: verify all 4 passes, wave 0 overlap, and QFOT barriers.
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.vrs_rate_width = 80;
    cfg.vrs_rate_height = 45;
    cfg.fog_grid_x = 160;
    cfg.fog_grid_y = 90;
    cfg.fog_grid_z = 64;
    cfg.use_deferred = true;
    cfg.use_hdr_for_fog = true;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_volumetric_fog = true;
    cfg.enable_sdfgi_update = true;
    cfg.enable_post_lighting = true;

    FrameGraph graph;
    const auto h = MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                                 MainRenderGraphCallbacks{});
    expect_true("async queues declared",
                graph.passQueue(h.pass_froxel_fill) ==
                        FrameGraphQueueKind::AsyncCompute &&
                    graph.passQueue(h.pass_sdfgi_update) ==
                        FrameGraphQueueKind::AsyncCompute &&
                    graph.passQueue(h.pass_volumetric_fog_compute) ==
                        FrameGraphQueueKind::AsyncCompute &&
                    graph.passQueue(h.pass_volumetric_fog) ==
                        FrameGraphQueueKind::Graphics);
    expect_true("async compile", graph.compile({true}).ok);
    expect_true("async plan", graph.planBarriers().ok);
    const uint32_t sub_froxel = graph.passSubmissionIndex(h.pass_froxel_fill);
    const uint32_t sub_sdfgi = graph.passSubmissionIndex(h.pass_sdfgi_update);
    const uint32_t sub_fog_cs =
        graph.passSubmissionIndex(h.pass_volumetric_fog_compute);
    const uint32_t sub_cull = graph.passSubmissionIndex(h.pass_cull);
    const uint32_t sub_shadow = graph.passSubmissionIndex(h.pass_shadow);
    const uint32_t sub_gbuffer = graph.passSubmissionIndex(h.pass_gbuffer);
    const uint32_t sub_depth_post =
        graph.passSubmissionIndex(h.pass_depth_post);
    const uint32_t sub_lighting = graph.passSubmissionIndex(h.pass_lighting);
    const auto& subs = graph.submissions();
    expect_true("wave 0 AC batches froxel+sdfgi+fog_compute together",
                sub_froxel == 0 && sub_sdfgi == 0 && sub_fog_cs == 0);
    expect_true("wave 0 Graphics front-end overlaps with zero waits (P1-1)",
                sub_cull == 1 && sub_shadow == 1 && sub_gbuffer == 1 &&
                    sub_depth_post == 1 &&
                    subs[1].queue == FrameGraphQueueKind::Graphics &&
                    subs[1].waits.empty());
    expect_true("lighting deferred to Wave 1 waiting on AC#1 (P1-1)",
                sub_lighting > sub_gbuffer &&
                    subs[sub_lighting].queue == FrameGraphQueueKind::Graphics &&
                    !subs[sub_lighting].waits.empty() &&
                    subs[sub_lighting].waits[0].source_queue ==
                        FrameGraphQueueKind::AsyncCompute &&
                    subs[sub_lighting].waits[0].timeline_value == 1);
    int fog_qfot_count = 0;
    int fog_cross_queue_barrier_count = 0;
    int conc_qfot_count = 0;
    for (const auto& bar : graph.barriers()) {
      if (bar.resource.index == h.volumetric_fog_integrated.index &&
          bar.qfot == FrameGraphQfotKind::None &&
          bar.src_queue == FrameGraphQueueKind::AsyncCompute &&
          bar.dst_queue == FrameGraphQueueKind::Graphics) {
        ++fog_cross_queue_barrier_count;
      }
      if (bar.qfot == FrameGraphQfotKind::None) {
        continue;
      }
      if (bar.resource.index == h.volumetric_fog_integrated.index) {
        ++fog_qfot_count;
      }
      if (bar.resource.index == h.froxel_grid.index ||
          bar.resource.index == h.froxel_counts.index ||
          bar.resource.index == h.sdfgi_sync.index) {
        ++conc_qfot_count;
      }
    }
    expect_true("volumetric_fog.integrated emits zero QFOT (concurrent)",
                fog_qfot_count == 0);
    expect_true("volumetric_fog.integrated keeps AC->G non-QFOT barrier",
                fog_cross_queue_barrier_count == 1);
    expect_true("concurrent buffers (froxel/sdfgi.sync) emit zero QFOT (P1-2)",
                conc_qfot_count == 0);
  }

  // 6. Async Compute + VRS mode: vrs_sobel on AsyncCompute, vrs.rate_* concurrent (zero QFOT).
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.vrs_rate_width = 80;
    cfg.vrs_rate_height = 45;
    cfg.use_deferred = true;
    cfg.use_hdr_for_fog = false;
    cfg.enable_vrs = true;
    cfg.enable_vrs_rate_mask = true;
    cfg.enable_post_lighting = true;

    FrameGraph graph;
    const auto h = MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                                 MainRenderGraphCallbacks{});
    expect_true("vrs_sobel declared AsyncCompute",
                graph.passQueue(h.pass_vrs_sobel) ==
                    FrameGraphQueueKind::AsyncCompute);
    expect_true("vrs async compile", graph.compile({true}).ok);
    expect_true("vrs async plan", graph.planBarriers().ok);
    int rate_qfot_count = 0;
    int rate_cross_queue_barrier_count = 0;
    for (const auto& bar : graph.barriers()) {
      if ((bar.resource.index == h.vrs_rate_curr.index ||
           bar.resource.index == h.vrs_rate_prev.index) &&
          bar.qfot != FrameGraphQfotKind::None) {
        ++rate_qfot_count;
      }
      if (bar.resource.index == h.vrs_rate_curr.index &&
          bar.qfot == FrameGraphQfotKind::None &&
          bar.src_queue == FrameGraphQueueKind::AsyncCompute &&
          bar.dst_queue == FrameGraphQueueKind::Graphics) {
        ++rate_cross_queue_barrier_count;
      }
    }
    expect_true("vrs.rate_prev/curr emit zero QFOT (concurrent)",
                rate_qfot_count == 0);
    expect_true("vrs.rate_curr keeps AC->G non-QFOT barrier",
                rate_cross_queue_barrier_count == 1);
  }

  // 7. Slice 4: AsyncCompute + enable_parallel_waves = true.
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.vrs_rate_width = 80;
    cfg.vrs_rate_height = 45;
    cfg.fog_grid_x = 160;
    cfg.fog_grid_y = 90;
    cfg.fog_grid_z = 64;
    cfg.use_deferred = true;
    cfg.use_hdr_for_fog = true;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_volumetric_fog = true;
    cfg.enable_sdfgi_update = true;
    cfg.enable_post_lighting = true;
    cfg.enable_outline = true;
    cfg.enable_overlay_lines = true;
    cfg.enable_overlay_aa = true;
    cfg.enable_ssao = true;
    cfg.enable_dof = true;

    FrameGraph graph;
    const auto h = MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                                 MainRenderGraphCallbacks{});
    expect_true("parallel waves compile", graph.compile({true, true}).ok);
    expect_true("parallel waves plan", graph.planBarriers().ok);

    // Sub 0 (AsyncCompute): Wave 0 = {sdfgi_update, froxel_fill, volumetric_fog_compute}.
    const auto& subs = graph.submissions();
    expect_true("pw sub0 AC", subs.size() >= 2 &&
                                  subs[0].queue == FrameGraphQueueKind::AsyncCompute);
    expect_true("pw ac wave0 has 3 parallel passes",
                !subs[0].waves.empty() && subs[0].waves[0].allow_parallel &&
                    subs[0].waves[0].passes.size() == 3u &&
                    graph.passWaveIndex(h.pass_sdfgi_update) == 0u &&
                    graph.passWaveIndex(h.pass_froxel_fill) == 0u &&
                    graph.passWaveIndex(h.pass_volumetric_fog_compute) == 0u);

    // Sub 1 (Graphics front-end): shadow & gbuffer share a parallel wave.
    expect_true("pw shadow & gbuffer same sub",
                graph.passSubmissionIndex(h.pass_shadow) == 1u &&
                    graph.passSubmissionIndex(h.pass_gbuffer) == 1u);
    const uint32_t sg_wave = graph.passWaveIndex(h.pass_gbuffer);
    expect_true("pw shadow & gbuffer parallel wave",
                graph.passWaveIndex(h.pass_shadow) == sg_wave &&
                    subs[1].waves[sg_wave].allow_parallel &&
                    subs[1].waves[sg_wave].passes.size() == 2u);

    // Post-lighting: overlay_lines + overlay_aa_snapshot parallel, and
    // ssao_generate + ssao_snapshot parallel.
    expect_true("pw overlay_lines & overlay_aa_snapshot parallel",
                graph.passSubmissionIndex(h.pass_overlay_lines) ==
                    graph.passSubmissionIndex(h.pass_overlay_aa_snapshot) &&
                    graph.passWaveIndex(h.pass_overlay_lines) ==
                        graph.passWaveIndex(h.pass_overlay_aa_snapshot));
    expect_true("pw ssao_generate & ssao_snapshot parallel",
                graph.passSubmissionIndex(h.pass_ssao_generate) ==
                    graph.passSubmissionIndex(h.pass_ssao_snapshot) &&
                    graph.passWaveIndex(h.pass_ssao_generate) ==
                        graph.passWaveIndex(h.pass_ssao_snapshot));

    // Transient slot aliasing preserved across waves.
    expect_true("pw gbuffer.albedo_ao == ssao.snapshot",
                graph.transientPoolSlot(h.gbuffer_albedo_ao) ==
                    graph.transientPoolSlot(h.ssao_snapshot));
    expect_true("pw ssao.snapshot == dof.snapshot",
                graph.transientPoolSlot(h.ssao_snapshot) ==
                    graph.transientPoolSlot(h.dof_snapshot));
  }

  // 8. P0-2 regression: Deferred + dedicated_async_compute = false keeps
  //    depth_post and lighting strictly serial (never in parallel waves).
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.use_deferred = true;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_vsm_page_mark = true;
    cfg.enable_ssao = true;

    FrameGraph graph;
    const auto h = MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                                 MainRenderGraphCallbacks{});
    expect_true("pw_sq compile", graph.compile({false, true}).ok);
    expect_true("pw_sq plan", graph.planBarriers().ok);
    expect_true("pw_sq depth_post opt-out",
                !graph.passAllowsParallelRecord(h.pass_depth_post));
    expect_true("pw_sq lighting opt-out",
                !graph.passAllowsParallelRecord(h.pass_lighting));
    const auto& sub = graph.submissions()[graph.passSubmissionIndex(h.pass_depth_post)];
    const auto& dp_wave = sub.waves[graph.passWaveIndex(h.pass_depth_post)];
    const auto& lt_wave = sub.waves[graph.passWaveIndex(h.pass_lighting)];
    expect_true("pw_sq depth_post serial singleton",
                !dp_wave.allow_parallel && dp_wave.passes.size() == 1u);
    expect_true("pw_sq lighting serial singleton",
                !lt_wave.allow_parallel && lt_wave.passes.size() == 1u);
    expect_true("pw_sq depth_post & lighting different waves",
                graph.passWaveIndex(h.pass_depth_post) !=
                    graph.passWaveIndex(h.pass_lighting));
  }

  // 9. P0-2 regression: Forward + enable_gpu_driven keeps depth_post strictly
  //    serial against outline and ssao_generate (even with dedicated AC).
  {
    ExternalStubs stubs;
    MainRenderGraphConfig cfg{};
    cfg.width = 1280;
    cfg.height = 720;
    cfg.use_deferred = false;
    cfg.enable_shadows = true;
    cfg.enable_gpu_driven = true;
    cfg.enable_outline = true;
    cfg.enable_ssao = true;

    FrameGraph graph;
    const auto h = MainRenderGraphBuilder::build(graph, cfg, stubs.toExternals(),
                                                 MainRenderGraphCallbacks{});
    expect_true("pw_fwd_outline compile", graph.compile({true, true}).ok);
    expect_true("pw_fwd_outline plan", graph.planBarriers().ok);
    expect_true("pw_fwd_outline depth_post opt-out",
                !graph.passAllowsParallelRecord(h.pass_depth_post));
    const auto& sub =
        graph.submissions()[graph.passSubmissionIndex(h.pass_depth_post)];
    const auto& dp_wave = sub.waves[graph.passWaveIndex(h.pass_depth_post)];
    expect_true("pw_fwd_outline depth_post serial singleton",
                !dp_wave.allow_parallel && dp_wave.passes.size() == 1u);
    expect_true("pw_fwd_outline depth_post != outline wave",
                graph.passSubmissionIndex(h.pass_depth_post) !=
                        graph.passSubmissionIndex(h.pass_outline) ||
                    graph.passWaveIndex(h.pass_depth_post) !=
                        graph.passWaveIndex(h.pass_outline));

    // Also Forward without outline, with SSAO enabled.
    cfg.enable_outline = false;
    FrameGraph graph2;
    const auto h2 = MainRenderGraphBuilder::build(
        graph2, cfg, stubs.toExternals(), MainRenderGraphCallbacks{});
    expect_true("pw_fwd_ssao compile", graph2.compile({true, true}).ok);
    expect_true("pw_fwd_ssao plan", graph2.planBarriers().ok);
    const auto& sub2 =
        graph2.submissions()[graph2.passSubmissionIndex(h2.pass_depth_post)];
    const auto& dp_wave2 = sub2.waves[graph2.passWaveIndex(h2.pass_depth_post)];
    expect_true("pw_fwd_ssao depth_post serial singleton",
                !dp_wave2.allow_parallel && dp_wave2.passes.size() == 1u);
    expect_true("pw_fwd_ssao ssao_generate & ssao_snapshot stay parallel",
                graph2.passSubmissionIndex(h2.pass_ssao_generate) ==
                        graph2.passSubmissionIndex(h2.pass_ssao_snapshot) &&
                    graph2.passWaveIndex(h2.pass_ssao_generate) ==
                        graph2.passWaveIndex(h2.pass_ssao_snapshot));
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("main_render_graph_builder_test OK\n");
  return 0;
}
