#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

#include "runtime/function/editor/render_graph_editor_controller.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/frame_graph/frame_graph_live_snapshot.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph_live_snapshot_test must remain device-free and must not include vulkan.h"
#endif

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void testDeviceFreeSnapshotFromCompiledGraph() {
  using namespace Blunder;
  FrameGraph fg;
  GraphBuilder b(fg);

  FrameGraphResourceDesc tex_desc{};
  tex_desc.format = FrameGraphFormat::R16G16B16A16_SFLOAT;
  tex_desc.width = 640;
  tex_desc.height = 360;
  tex_desc.mip_count = 1;
  tex_desc.array_layers = 1;
  tex_desc.sample_count = 1;

  FrameGraphResourceDesc out_desc{};
  out_desc.format = FrameGraphFormat::R8G8B8A8_UNORM;
  out_desc.width = 640;
  out_desc.height = 360;
  out_desc.mip_count = 1;
  out_desc.array_layers = 1;
  out_desc.sample_count = 1;

  const FrameGraphHandle t_a =
      b.createTransient(FrameGraphResourceShape::Texture, tex_desc, "t_a");
  const FrameGraphHandle t_b =
      b.createTransient(FrameGraphResourceShape::Texture, tex_desc, "t_b");
  const FrameGraphHandle t_c =
      b.createTransient(FrameGraphResourceShape::Texture, tex_desc, "t_c");
  const FrameGraphHandle t_d =
      b.createTransient(FrameGraphResourceShape::Texture, tex_desc, "t_d");
  const FrameGraphHandle t_e =
      b.createTransient(FrameGraphResourceShape::Texture, tex_desc, "t_e");
  const FrameGraphHandle t_out =
      b.createTransient(FrameGraphResourceShape::Texture, out_desc, "t_out");

  // Producer A -> Consumer B (Compute) -> Consumer C (Graphics) -> Post D -> Final E -> Copy Sink.
  // t_c (Graphics-only) dies at p_d, so t_e (Graphics-only, same desc) aliases t_c's slot.
  const FrameGraphPassHandle p_a = b.addPass("viewport.gbuffer");
  b.write(p_a, t_a, FrameGraphUsage::ColorAttachment);

  const FrameGraphPassHandle p_b =
      b.addPass("viewport.froxel_fill", FrameGraphQueueKind::AsyncCompute);
  b.read(p_b, t_a, FrameGraphUsage::Sampled);
  b.write(p_b, t_b, FrameGraphUsage::Storage);

  const FrameGraphPassHandle p_c = b.addPass("viewport.lighting");
  b.read(p_c, t_b, FrameGraphUsage::Sampled);
  b.write(p_c, t_c, FrameGraphUsage::ColorAttachment);

  const FrameGraphPassHandle p_d = b.addPass("viewport.post_lighting");
  b.read(p_d, t_c, FrameGraphUsage::Sampled);
  b.write(p_d, t_d, FrameGraphUsage::ColorAttachment);

  const FrameGraphPassHandle p_e = b.addPass("viewport.dof");
  b.read(p_e, t_d, FrameGraphUsage::Sampled);
  b.write(p_e, t_e, FrameGraphUsage::ColorAttachment);

  const FrameGraphPassHandle p_copy = b.addPass("viewport.copy");
  b.read(p_copy, t_e, FrameGraphUsage::TransferSrc);
  b.write(p_copy, t_out, FrameGraphUsage::TransferDst);
  b.markSink(p_copy);

  const FrameGraphHandle t_culled =
      b.createTransient(FrameGraphResourceShape::Texture, out_desc, "t_culled");
  const FrameGraphPassHandle p_culled = b.addPass("viewport.culled_pass");
  b.write(p_culled, t_culled, FrameGraphUsage::ColorAttachment);

  FrameGraphCompileOptions opts{};
  opts.dedicated_async_compute = true;
  opts.enable_parallel_waves = true;
  expect_true("compile ok", fg.compile(opts).ok);
  expect_true("planBarriers ok", fg.planBarriers().ok);

  FrameGraphLiveCaptureMetadata meta{};
  meta.frame_number = 42u;
  meta.capture_unix_ms = 123456789;
  meta.using_custom_asset = true;
  meta.active_asset_name = "test_graph";
  meta.active_asset_generation = 7u;
  meta.parallel_recording_enabled = true;
  meta.command_buffers_submitted = 4u;
  meta.pass_to_node_id[p_a.index] = "node_gbuffer";
  meta.pass_to_node_id[p_b.index] = "node_froxel";
  meta.pass_cpu_timings.push_back(
      FrameGraphPassCpuTiming{p_a.index, 0u, 0u, 0.42, false});
  meta.pass_cpu_timings.push_back(
      FrameGraphPassCpuTiming{p_b.index, 1u, 0u, 0.15, true});
  meta.gpu_zone_timings.push_back(
      FrameGraphPassGpuTiming{"viewport.gbuffer", 1.25});
  meta.gpu_zone_timings.push_back(FrameGraphPassGpuTiming{"froxel", 0.35});
  meta.has_gpu_total = true;
  meta.total_gpu_ms = 1.60;

  const FrameGraphLiveSnapshot snap = buildFrameGraphLiveSnapshot(fg, meta);
  expect_true("frame_number preserved", snap.frame_number == 42u);
  expect_true("custom asset metadata",
              snap.using_custom_asset && snap.active_asset_name == "test_graph" &&
                  snap.active_asset_generation == 7u);
  expect_true("dedicated async compute", snap.dedicated_async_compute);
  expect_true("parallel waves enabled", snap.parallel_waves_enabled);
  expect_true("live_pass_count == 6", snap.live_pass_count == 6u);
  expect_true("culled_pass_count == 1", snap.culled_pass_count == 1u);
  expect_true("total_cpu_record_ms",
              std::fabs(snap.total_cpu_record_ms - 0.57) < 1e-4);
  expect_true("has_gpu_total", snap.has_gpu_total &&
                                   std::fabs(snap.total_gpu_ms - 1.60) < 1e-4);
  expect_true("cross_queue_waits > 0", snap.cross_queue_waits > 0u);
  expect_true("qfot_barriers > 0", snap.qfot_barriers > 0u);
  expect_true("graphics_submissions >= 2", snap.graphics_submissions >= 2u);
  expect_true("compute_submissions >= 1", snap.compute_submissions >= 1u);

  // Verify QFOT release barriers are attributed strictly to source submissions
  // (never double-counted onto acquiring submissions).
  uint32_t sum_qfot_rel = 0u;
  uint32_t sum_qfot_acq = 0u;
  for (const auto& se : snap.submissions) {
    sum_qfot_rel += se.qfot_release_count;
    sum_qfot_acq += se.qfot_acquire_count;
  }
  uint32_t expected_rel = 0u;
  uint32_t expected_acq = 0u;
  for (const auto& bar : fg.barriers()) {
    if (bar.qfot == FrameGraphQfotKind::Release) ++expected_rel;
    if (bar.qfot == FrameGraphQfotKind::Acquire) ++expected_acq;
  }
  expect_true("qfot release count not double-counted",
              sum_qfot_rel == expected_rel && expected_rel > 0u);
  expect_true("qfot acquire count matches barriers",
              sum_qfot_acq == expected_acq && expected_acq > 0u);
  // Per-submission attribution check: submission 0 (GFX producing t_a) releases t_a
  // to AsyncCompute; submission 1 (AC producing t_b) acquires t_a and releases t_b.
  if (snap.submissions.size() >= 3u) {
    expect_true("sub0 gfx releases t_a (1 rel, 0 acq)",
                snap.submissions[0].queue == FrameGraphQueueKind::Graphics &&
                    snap.submissions[0].qfot_release_count == 1u &&
                    snap.submissions[0].qfot_acquire_count == 0u);
    expect_true("sub1 ac acquires t_a and releases t_b (1 rel, 1 acq)",
                snap.submissions[1].queue == FrameGraphQueueKind::AsyncCompute &&
                    snap.submissions[1].qfot_release_count == 1u &&
                    snap.submissions[1].qfot_acquire_count == 1u);
    expect_true("sub2 gfx acquires t_b (0 rel, 1 acq)",
                snap.submissions[2].queue == FrameGraphQueueKind::Graphics &&
                    snap.submissions[2].qfot_release_count == 0u &&
                    snap.submissions[2].qfot_acquire_count == 1u);
  }
  expect_true("aliasing reduced bytes",
              snap.transient_slot_count > 0u &&
                  snap.aliased_transient_bytes > 0u &&
                  snap.aliased_transient_bytes < snap.unaliased_transient_bytes);

  bool saw_gbuffer = false;
  bool saw_froxel = false;
  bool saw_lighting_no_gpu = false;
  bool saw_copy_sink = false;
  for (const auto& pe : snap.passes) {
    if (pe.name == "viewport.gbuffer") {
      saw_gbuffer = true;
      expect_true("gbuffer node_id mapped", pe.node_id == "node_gbuffer");
      expect_true("gbuffer gpu matched",
                  pe.has_gpu_time && std::fabs(pe.gpu_ms - 1.25) < 1e-4);
      expect_true("gbuffer cpu matched",
                  std::fabs(pe.cpu_record_ms - 0.42) < 1e-4);
      expect_true("gbuffer writes recorded", !pe.written_resources.empty());
    } else if (pe.name == "viewport.froxel_fill") {
      saw_froxel = true;
      expect_true("froxel node_id mapped", pe.node_id == "node_froxel");
      expect_true("froxel effective queue AC",
                  pe.effective_queue == FrameGraphQueueKind::AsyncCompute);
      expect_true("froxel gpu matched",
                  pe.has_gpu_time && std::fabs(pe.gpu_ms - 0.35) < 1e-4);
      expect_true("froxel reads and writes",
                  !pe.read_resources.empty() && !pe.written_resources.empty());
    } else if (pe.name == "viewport.lighting") {
      saw_lighting_no_gpu = true;
      expect_true("unmatched pass has_gpu_time == false",
                  !pe.has_gpu_time && pe.gpu_ms == 0.0);
    } else if (pe.name == "viewport.copy") {
      saw_copy_sink = true;
      expect_true("copy marked sink", pe.sink);
    }
  }
  expect_true("all live passes present",
              saw_gbuffer && saw_froxel && saw_lighting_no_gpu && saw_copy_sink);

  // Check VRAM estimator math.
  const uint64_t expected_hdr = 640ull * 360ull * 8ull;
  expect_true("estimateFrameGraphResourceBytes texture",
              estimateFrameGraphResourceBytes(FrameGraphResourceShape::Texture,
                                              tex_desc) == expected_hdr);
  FrameGraphResourceDesc mip_desc = tex_desc;
  mip_desc.mip_count = 4u;
  expect_true("estimateFrameGraphResourceBytes mip chain",
              estimateFrameGraphResourceBytes(FrameGraphResourceShape::Texture,
                                              mip_desc) == (expected_hdr * 4ull) / 3ull);
  FrameGraphResourceDesc buf_desc{};
  buf_desc.size = 65536ull;
  expect_true("estimateFrameGraphResourceBytes buffer",
              estimateFrameGraphResourceBytes(FrameGraphResourceShape::Buffer,
                                              buf_desc) == 65536ull);
}

void testWaveDispatchedParallelSerialFallback() {
  using namespace Blunder;
  FrameGraph fg;
  GraphBuilder b(fg);
  FrameGraphResourceDesc desc{};
  desc.format = FrameGraphFormat::R8G8B8A8_UNORM;
  desc.width = 64;
  desc.height = 64;
  desc.mip_count = 1;
  desc.array_layers = 1;
  desc.sample_count = 1;
  const FrameGraphHandle t0 =
      b.createTransient(FrameGraphResourceShape::Texture, desc, "t0");
  const FrameGraphHandle t1 =
      b.createTransient(FrameGraphResourceShape::Texture, desc, "t1");
  const FrameGraphHandle t2 =
      b.createTransient(FrameGraphResourceShape::Texture, desc, "t2");
  const FrameGraphPassHandle p0 = b.addPass("p0");
  b.write(p0, t0, FrameGraphUsage::ColorAttachment);
  b.markSink(p0);
  const FrameGraphPassHandle p1 = b.addPass("p1");
  b.write(p1, t1, FrameGraphUsage::ColorAttachment);
  b.markSink(p1);
  const FrameGraphPassHandle p2 = b.addPass("p2");
  b.write(p2, t2, FrameGraphUsage::ColorAttachment);
  b.markSink(p2);

  FrameGraphCompileOptions opts{};
  opts.enable_parallel_waves = true;
  expect_true("fallback compile ok", fg.compile(opts).ok);
  expect_true("fallback planBarriers ok", fg.planBarriers().ok);

  // Case A: parallel_recording_enabled=true, parallel_waves_dispatched=0, empty timings.
  FrameGraphLiveCaptureMetadata meta{};
  meta.parallel_recording_enabled = true;
  meta.parallel_waves_dispatched = 0u;
  const FrameGraphLiveSnapshot s_empty = buildFrameGraphLiveSnapshot(fg, meta);
  bool any_par = false;
  for (const auto& w : s_empty.waves) {
    if (w.dispatched_parallel) any_par = true;
  }
  expect_true("wave dispatched_parallel false when parallel_waves_dispatched == 0",
              !any_par);

  // Case B: timings present with recorded_in_parallel == false.
  meta.parallel_waves_dispatched = 1u;
  meta.pass_cpu_timings.push_back({p0.index, 0u, 0u, 0.1, false});
  meta.pass_cpu_timings.push_back({p1.index, 0u, 0u, 0.2, false});
  const FrameGraphLiveSnapshot s_serial = buildFrameGraphLiveSnapshot(fg, meta);
  any_par = false;
  for (const auto& w : s_serial.waves) {
    if (w.dispatched_parallel) any_par = true;
  }
  expect_true("wave dispatched_parallel false when timings are all serial",
              !any_par);
}

void testSnapshotStoreThreadSafety() {
  using namespace Blunder;
  FrameGraphLiveSnapshotStore store;
  store.setCaptureEnabled(true);
  expect_true("capture enabled flag", store.isCaptureEnabled());

  constexpr uint64_t k_iterations = 2000;
  std::atomic<bool> done{false};
  std::atomic<bool> bad_read{false};

  std::thread writer([&]() {
    for (uint64_t i = 1; i <= k_iterations; ++i) {
      auto s = std::make_shared<FrameGraphLiveSnapshot>();
      s->frame_number = i;
      s->live_pass_count = static_cast<uint32_t>(i % 17u);
      s->total_cpu_record_ms = static_cast<double>(i) * 0.01;
      store.publish(std::move(s));
    }
    done.store(true, std::memory_order_release);
  });

  std::vector<std::thread> readers;
  readers.reserve(4);
  for (int t = 0; t < 4; ++t) {
    readers.emplace_back([&]() {
      uint64_t last_seq = 0;
      uint64_t last_frame = 0;
      while (!done.load(std::memory_order_acquire)) {
        uint64_t seq = 0;
        auto s = store.latest(&seq);
        if (!s) continue;
        if (seq < last_seq || s->frame_number < last_frame) {
          bad_read.store(true, std::memory_order_release);
        }
        if (s->frame_number > last_frame && seq == last_seq) {
          // Sequence must strictly advance with any newly visible snapshot.
          bad_read.store(true, std::memory_order_release);
        }
        if (s->frame_number != seq) {
          // Single writer publishes frame_number == sequence monotonically.
          bad_read.store(true, std::memory_order_release);
        }
        if (s->live_pass_count != static_cast<uint32_t>(s->frame_number % 17u)) {
          bad_read.store(true, std::memory_order_release);
        }
        last_seq = seq;
        last_frame = s->frame_number;
      }
    });
  }

  writer.join();
  for (auto& r : readers) r.join();

  expect_true("thread-safe store zero races", !bad_read.load());
  uint64_t final_seq = 0;
  auto final_snap = store.latest(&final_seq);
  expect_true("final snapshot matches last write",
              final_snap && final_snap->frame_number == k_iterations &&
                  final_seq == k_iterations);

  store.clear();
  uint64_t cleared_seq = 0;
  expect_true("clear resets snapshot and advances sequence",
              store.latest(&cleared_seq) == nullptr &&
                  cleared_seq == final_seq + 1u);
}

void testControllerLivePollThrottlingAndPause() {
  using namespace Blunder;
  FrameGraphLiveSnapshotStore store;
  RenderGraphEditorController controller;
  controller.setLivePollIntervalMs(250);

  auto s1 = std::make_shared<FrameGraphLiveSnapshot>();
  s1->frame_number = 1;
  store.publish(s1);

  expect_true("first poll adopts", controller.pollLiveSnapshot(store, 1000));
  expect_true("adopted frame 1",
              controller.liveSnapshot() &&
                  controller.liveSnapshot()->frame_number == 1);

  auto s2 = std::make_shared<FrameGraphLiveSnapshot>();
  s2->frame_number = 2;
  store.publish(s2);

  expect_true("poll inside interval throttled",
              !controller.pollLiveSnapshot(store, 1100));
  expect_true("still frame 1", controller.liveSnapshot()->frame_number == 1);

  expect_true("poll after interval adopts",
              controller.pollLiveSnapshot(store, 1260));
  expect_true("adopted frame 2", controller.liveSnapshot()->frame_number == 2);

  auto s3 = std::make_shared<FrameGraphLiveSnapshot>();
  s3->frame_number = 3;
  store.publish(s3);

  controller.setLiveInspectorPaused(true);
  expect_true("paused suppresses poll",
              !controller.pollLiveSnapshot(store, 2000));
  expect_true("still frame 2 while paused",
              controller.liveSnapshot()->frame_number == 2);

  expect_true("force capture overrides pause and throttle",
              controller.pollLiveSnapshot(store, 2001, true));
  expect_true("adopted frame 3 on force",
              controller.liveSnapshot()->frame_number == 3);
}

}  // namespace

int main() {
  testDeviceFreeSnapshotFromCompiledGraph();
  testWaveDispatchedParallelSerialFallback();
  testSnapshotStoreThreadSafety();
  testControllerLivePollThrottlingAndPause();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("frame_graph_live_snapshot_test OK\n");
  return 0;
}
