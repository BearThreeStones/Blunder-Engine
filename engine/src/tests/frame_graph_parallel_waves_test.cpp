#include "runtime/function/render/frame_graph/frame_graph.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph_parallel_waves_test must compile without vulkan.h"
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

class DummyBuf final : public Blunder::rhi::IGpuBuffer {
 public:
  void upload(const void*, uint64_t) override {}
  uint64_t size() const override { return 0; }
};

class DummyTex final : public Blunder::rhi::IGpuTexture {};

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

struct BarrierLog {
  uint32_t resource{0};
  uint32_t after{0};
  uint32_t before{0};
  Blunder::FrameGraphQfotKind qfot{Blunder::FrameGraphQfotKind::None};
  bool aliasing{false};

  bool operator==(const BarrierLog& rhs) const {
    return resource == rhs.resource && after == rhs.after &&
           before == rhs.before && qfot == rhs.qfot && aliasing == rhs.aliasing;
  }
};

class LoggingRecorder final : public Blunder::IFrameGraphRecorder {
 public:
  std::vector<BarrierLog> barriers;

  void pipelineBarrier(const Blunder::FrameGraphBarrier& b) override {
    barriers.push_back(
        BarrierLog{b.resource.index, b.after.index, b.before.index, b.qfot,
                   b.aliasing});
  }
};

Blunder::FrameGraphResourceDesc makeTexDesc(uint32_t w = 64, uint32_t h = 64) {
  Blunder::FrameGraphResourceDesc desc{};
  desc.format = Blunder::FrameGraphFormat::R8G8B8A8_UNORM;
  desc.width = w;
  desc.height = h;
  desc.depth = 1;
  desc.sample_count = 1;
  desc.mip_count = 1;
  desc.array_layers = 1;
  return desc;
}

Blunder::FrameGraphResourceDesc makeBufDesc(uint64_t bytes = 256) {
  return Blunder::FrameGraphBufferDesc{bytes}.toResourceDesc();
}

bool passesMatch(const Blunder::FrameGraphWave& wave,
                 const std::vector<Blunder::FrameGraphPassHandle>& expected) {
  if (wave.passes.size() != expected.size()) {
    return false;
  }
  for (std::size_t i = 0; i < expected.size(); ++i) {
    if (wave.passes[i].index != expected[i].index) {
      return false;
    }
  }
  return true;
}

void verifySubPassesConcatWaves(const char* label,
                                const Blunder::FrameGraph& g) {
  for (const auto& sub : g.submissions()) {
    std::vector<uint32_t> concat;
    for (const auto& wave : sub.waves) {
      for (const auto p : wave.passes) {
        concat.push_back(p.index);
      }
    }
    bool ok = (concat.size() == sub.passes.size());
    for (std::size_t i = 0; ok && i < concat.size(); ++i) {
      if (concat[i] != sub.passes[i].index) {
        ok = false;
      }
    }
    expect_true(label, ok);
  }
}

void verifyNoIntraWaveBarriers(const char* label,
                               const Blunder::FrameGraph& g) {
  for (const auto& b : g.barriers()) {
    if (b.qfot == Blunder::FrameGraphQfotKind::Release || !b.after.valid()) {
      continue;
    }
    const uint32_t sub_a = g.passSubmissionIndex(b.after);
    const uint32_t sub_b = g.passSubmissionIndex(b.before);
    const uint32_t wave_a = g.passWaveIndex(b.after);
    const uint32_t wave_b = g.passWaveIndex(b.before);
    const bool ok = (sub_a < sub_b) || (sub_a == sub_b && wave_a < wave_b);
    expect_true(label, ok);
  }
}

}  // namespace

int main() {
  using namespace Blunder;

  // T1: Diamond DAG fan-out + join.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf out_buf;
    const auto r0 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "b0");
    const auto r1 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "b1");
    const auto r2 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "b2");
    const auto r3 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "b3");
    const auto out = b.importExternal(makeBufDesc(), &out_buf, "out");

    const auto p0 = b.addPass("p0");
    b.write(p0, r0, FrameGraphUsage::Storage);
    const auto p1 = b.addPass("p1");
    b.write(p1, r1, FrameGraphUsage::Storage);
    const auto p2 = b.addPass("p2");
    b.write(p2, r2, FrameGraphUsage::Storage);
    const auto p3 = b.addPass("p3");
    b.write(p3, r3, FrameGraphUsage::Storage);
    const auto p4 = b.addPass("p4");
    b.read(p4, r0, FrameGraphUsage::Storage);
    b.read(p4, r1, FrameGraphUsage::Storage);
    b.read(p4, r2, FrameGraphUsage::Storage);
    b.read(p4, r3, FrameGraphUsage::Storage);
    b.write(p4, out, FrameGraphUsage::TransferDst);
    b.markSink(p4);

    expect_true("T1 compile", g.compile({false, true}).ok);
    expect_true("T1 plan", g.planBarriers().ok);
    expect_true("T1 1 submission", g.submissions().size() == 1);
    const auto& waves = g.submissions()[0].waves;
    expect_true("T1 2 waves", waves.size() == 2);
    expect_true("T1 wave0 parallel {p0..p3}",
                waves[0].allow_parallel &&
                    passesMatch(waves[0], {p0, p1, p2, p3}));
    expect_true("T1 wave1 serial {p4}",
                !waves[1].allow_parallel && passesMatch(waves[1], {p4}));
    verifySubPassesConcatWaves("T1 concat", g);
    verifyNoIntraWaveBarriers("T1 no intra-wave barrier", g);
  }

  // T2: Hazard splitting (RAW, WAR, WAW).
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf ext;
    const auto r = b.importExternal(makeBufDesc(), &ext, "r");
    const auto p0 = b.addPass("write0");
    b.write(p0, r, FrameGraphUsage::Storage);
    const auto p1 = b.addPass("read1");
    b.read(p1, r, FrameGraphUsage::Storage);
    const auto p2 = b.addPass("war2");
    b.write(p2, r, FrameGraphUsage::Storage);
    const auto p3 = b.addPass("waw3");
    b.write(p3, r, FrameGraphUsage::Storage);
    b.markSink(p3);

    expect_true("T2 compile", g.compile({false, true}).ok);
    expect_true("T2 plan", g.planBarriers().ok);
    expect_true("T2 4 serial waves", g.submissions()[0].waves.size() == 4);
    expect_true("T2 strictly ordered",
                g.passWaveIndex(p0) < g.passWaveIndex(p1) &&
                    g.passWaveIndex(p1) < g.passWaveIndex(p2) &&
                    g.passWaveIndex(p2) < g.passWaveIndex(p3));
    verifyNoIntraWaveBarriers("T2 no intra-wave barrier", g);
  }

  // T3: Same-usage vs different-usage Read->Read + dead reader not resurrected.
  {
    // Same usage stays parallel.
    FrameGraph g_same;
    GraphBuilder bs(g_same);
    DummyTex tex;
    const auto t = bs.importExternal(makeTexDesc(), &tex, "tex");
    const auto w = bs.addPass("w");
    bs.write(w, t, FrameGraphUsage::ColorAttachment);
    const auto r1 = bs.addPass("r1");
    bs.read(r1, t, FrameGraphUsage::Sampled);
    bs.markSink(r1);
    const auto r2 = bs.addPass("r2");
    bs.read(r2, t, FrameGraphUsage::Sampled);
    bs.markSink(r2);

    expect_true("T3a compile", g_same.compile({false, true}).ok);
    expect_true("T3a plan", g_same.planBarriers().ok);
    expect_true("T3a r1 & r2 same parallel wave",
                g_same.passWaveIndex(r1) == g_same.passWaveIndex(r2) &&
                    g_same.submissions()[0].waves[g_same.passWaveIndex(r1)]
                        .allow_parallel);
    verifyNoIntraWaveBarriers("T3a no intra-wave barrier", g_same);

    // Different usage splits waves; dead reader remains culled.
    FrameGraph g_diff;
    GraphBuilder bd(g_diff);
    const auto td = bd.importExternal(makeTexDesc(), &tex, "tex_d");
    const auto wd = bd.addPass("wd");
    bd.write(wd, td, FrameGraphUsage::ColorAttachment);
    const auto dead_r = bd.addPass("dead_reader");
    bd.read(dead_r, td, FrameGraphUsage::TransferSrc);
    const auto rd1 = bd.addPass("rd1");
    bd.read(rd1, td, FrameGraphUsage::Sampled);
    bd.markSink(rd1);
    const auto rd2 = bd.addPass("rd2");
    bd.read(rd2, td, FrameGraphUsage::TransferSrc);
    bd.markSink(rd2);

    expect_true("T3b compile", g_diff.compile({false, true}).ok);
    expect_true("T3b plan", g_diff.planBarriers().ok);
    expect_true("T3b dead reader culled", !g_diff.isPassLive(dead_r));
    expect_true("T3b rd1 and rd2 split",
                g_diff.passWaveIndex(rd1) < g_diff.passWaveIndex(rd2));
    verifyNoIntraWaveBarriers("T3b no intra-wave barrier", g_diff);
  }

  // T4: Transient aliasing safety (enable_parallel_waves true vs false).
  {
    // Wave-first mode: p0..p3 parallel with 4 distinct slots; tmp4 in wave 1
    // gets its own or reuses safely (here p4 also reads tmp0..3 so tmp4 cannot
    // overlap p4's read wave, add p5 in wave 2 to test reuse).
    FrameGraph gp;
    GraphBuilder bp(gp);
    DummyBuf ext_sink;
    const auto ext_p = bp.importExternal(makeBufDesc(), &ext_sink, "ext");
    std::vector<FrameGraphHandle> tmps;
    for (int i = 0; i < 4; ++i) {
      const auto t = bp.createTransient(FrameGraphResourceShape::Buffer,
                                        makeBufDesc(512), "t");
      const auto p = bp.addPass("p");
      bp.write(p, t, FrameGraphUsage::Storage);
      tmps.push_back(t);
    }
    const auto p_join = bp.addPass("join");
    for (const auto t : tmps) {
      bp.read(p_join, t, FrameGraphUsage::Storage);
    }
    bp.write(p_join, ext_p, FrameGraphUsage::TransferDst);
    const auto t_reuse = bp.createTransient(FrameGraphResourceShape::Buffer,
                                            makeBufDesc(512), "t_reuse");
    const auto p_after = bp.addPass("after");
    bp.read(p_after, ext_p, FrameGraphUsage::TransferSrc);
    bp.write(p_after, t_reuse, FrameGraphUsage::Storage);
    bp.markSink(p_after);

    expect_true("T4a compile", gp.compile({false, true}).ok);
    expect_true("T4a plan", gp.planBarriers().ok);
    expect_true("T4a 4 distinct wave0 slots",
                gp.transientPoolSlot(tmps[0]) != gp.transientPoolSlot(tmps[1]) &&
                    gp.transientPoolSlot(tmps[0]) != gp.transientPoolSlot(tmps[2]) &&
                    gp.transientPoolSlot(tmps[0]) != gp.transientPoolSlot(tmps[3]) &&
                    gp.transientPoolSlot(tmps[1]) != gp.transientPoolSlot(tmps[2]) &&
                    gp.transientPoolSlot(tmps[1]) != gp.transientPoolSlot(tmps[3]) &&
                    gp.transientPoolSlot(tmps[2]) != gp.transientPoolSlot(tmps[3]));
    expect_true("T4a wave2 reuses wave0 slot",
                gp.transientPoolSlot(t_reuse) == gp.transientPoolSlot(tmps[0]));
    expect_true("T4a total slots == 4", gp.transientPoolSlotCount() == 4u);
    verifyNoIntraWaveBarriers("T4a no intra-wave barrier", gp);

    // Default Slice 1-3 mode: 4 independent sinks alias into 1 slot and
    // post-aliasing grouping splits them into singleton serial waves.
    FrameGraph gs;
    GraphBuilder bs(gs);
    std::vector<FrameGraphHandle> sinks_t;
    std::vector<FrameGraphPassHandle> sinks_p;
    for (int i = 0; i < 4; ++i) {
      const auto t = bs.createTransient(FrameGraphResourceShape::Buffer,
                                        makeBufDesc(512), "s");
      const auto p = bs.addPass("sp");
      bs.write(p, t, FrameGraphUsage::Storage);
      bs.markSink(p);
      sinks_t.push_back(t);
      sinks_p.push_back(p);
    }
    expect_true("T4b compile", gs.compile({false, false}).ok);
    expect_true("T4b plan", gs.planBarriers().ok);
    expect_true("T4b default mode aliases to 1 slot",
                gs.transientPoolSlotCount() == 1u);
    expect_true("T4b post-aliasing splits into 4 serial waves",
                gs.submissions()[0].waves.size() == 4u);
    for (const auto& wave : gs.submissions()[0].waves) {
      expect_true("T4b wave serial", !wave.allow_parallel);
    }
    verifySubPassesConcatWaves("T4b concat", gs);
    verifyNoIntraWaveBarriers("T4b no intra-wave barrier", gs);
  }

  // T5: Per-pass opt-out (setAllowParallelRecord).
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf ext;
    const auto out = b.importExternal(makeBufDesc(), &ext, "out");
    const auto t0 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "t0");
    const auto t1 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "t1");
    const auto t2 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "t2");
    const auto p0 = b.addPass("p0");
    b.write(p0, t0, FrameGraphUsage::Storage);
    const auto p1 = b.addPass("p1_serial");
    b.write(p1, t1, FrameGraphUsage::Storage);
    b.setAllowParallelRecord(p1, false);
    const auto p2 = b.addPass("p2");
    b.write(p2, t2, FrameGraphUsage::Storage);
    const auto join = b.addPass("join");
    b.read(join, t0, FrameGraphUsage::Storage);
    b.read(join, t1, FrameGraphUsage::Storage);
    b.read(join, t2, FrameGraphUsage::Storage);
    b.write(join, out, FrameGraphUsage::TransferDst);
    b.markSink(join);

    expect_true("T5 compile", g.compile({false, true}).ok);
    expect_true("T5 plan", g.planBarriers().ok);
    expect_true("T5 passAllowsParallelRecord",
                g.passAllowsParallelRecord(p0) &&
                    !g.passAllowsParallelRecord(p1) &&
                    g.passAllowsParallelRecord(p2));
    const auto& waves = g.submissions()[0].waves;
    expect_true("T5 3 waves", waves.size() == 3u);
    expect_true("T5 wave0 = {p0, p2} parallel",
                waves[0].allow_parallel && passesMatch(waves[0], {p0, p2}));
    expect_true("T5 wave1 = {p1} serial",
                !waves[1].allow_parallel && passesMatch(waves[1], {p1}));
    expect_true("T5 wave2 = {join} serial",
                !waves[2].allow_parallel && passesMatch(waves[2], {join}));
    verifySubPassesConcatWaves("T5 concat", g);
  }

  // T6: AsyncCompute + Graphics multi-queue waves & QFOT.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf ext;
    const auto out = b.importExternal(makeBufDesc(), &ext, "out");
    const auto ac_b0 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "ac0");
    const auto ac_b1 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "ac1");
    const auto ac_b2 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "ac2");
    const auto g_b0 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "g0");
    const auto g_b1 = b.createTransient(FrameGraphResourceShape::Buffer, makeBufDesc(), "g1");

    const auto p_ac0 = b.addPass("ac0", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac0, ac_b0, FrameGraphUsage::Storage);
    const auto p_ac1 = b.addPass("ac1", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac1, ac_b1, FrameGraphUsage::Storage);
    const auto p_ac2 = b.addPass("ac2", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac2, ac_b2, FrameGraphUsage::Storage);

    const auto p_g0 = b.addPass("g0", FrameGraphQueueKind::Graphics);
    b.write(p_g0, g_b0, FrameGraphUsage::Storage);
    const auto p_g1 = b.addPass("g1", FrameGraphQueueKind::Graphics);
    b.write(p_g1, g_b1, FrameGraphUsage::Storage);

    const auto p_join = b.addPass("g_join", FrameGraphQueueKind::Graphics);
    b.read(p_join, ac_b0, FrameGraphUsage::Storage);
    b.read(p_join, ac_b1, FrameGraphUsage::Storage);
    b.read(p_join, ac_b2, FrameGraphUsage::Storage);
    b.read(p_join, g_b0, FrameGraphUsage::Storage);
    b.read(p_join, g_b1, FrameGraphUsage::Storage);
    b.write(p_join, out, FrameGraphUsage::TransferDst);
    b.markSink(p_join);

    expect_true("T6 compile", g.compile({true, true}).ok);
    expect_true("T6 plan", g.planBarriers().ok);
    const auto& subs = g.submissions();
    expect_true("T6 3 submissions", subs.size() == 3u);
    expect_true("T6 sub0 AC parallel {ac0,ac1,ac2}",
                subs[0].queue == FrameGraphQueueKind::AsyncCompute &&
                    subs[0].waves.size() == 1u &&
                    subs[0].waves[0].allow_parallel &&
                    subs[0].release_barriers.size() == 3u);
    expect_true("T6 sub1 G parallel {g0,g1}",
                subs[1].queue == FrameGraphQueueKind::Graphics &&
                    subs[1].waves.size() == 1u &&
                    subs[1].waves[0].allow_parallel && subs[1].waits.empty());
    expect_true("T6 sub2 G join waits AC#1",
                subs[2].queue == FrameGraphQueueKind::Graphics &&
                    subs[2].waves.size() == 1u && !subs[2].waits.empty() &&
                    subs[2].waits[0].source_queue ==
                        FrameGraphQueueKind::AsyncCompute &&
                    subs[2].waits[0].timeline_value == 1u);
    verifySubPassesConcatWaves("T6 concat", g);
    verifyNoIntraWaveBarriers("T6 no intra-wave barrier", g);

    // T7: Wave-by-wave barrier emission matches executeSubmission().
    DummyAllocator alloc;
    FrameGraphTransientPool pool(alloc);
    expect_true("T7 alloc", g.allocate(pool).ok);
    LoggingRecorder rec_sub;
    LoggingRecorder rec_wave;
    for (uint32_t si = 0; si < static_cast<uint32_t>(subs.size()); ++si) {
      expect_true("T7 executeSubmission", g.executeSubmission(si, rec_sub).ok);
      for (uint32_t wi = 0; wi < static_cast<uint32_t>(subs[si].waves.size());
           ++wi) {
        g.emitWaveBarriers(si, wi, rec_wave);
        for (const auto p : subs[si].waves[wi].passes) {
          expect_true("T7 executePass", g.executePass(p, rec_wave).ok);
        }
      }
      g.emitSubmissionReleaseBarriers(si, rec_wave);
    }
    expect_true("T7 barrier sequence identical",
                rec_sub.barriers == rec_wave.barriers);

    // T8: Deterministic DOT & JSON + reset() capacity stability.
    const std::string dot0 = g.exportDot();
    const std::string json0 = g.exportJson();
    expect_true("T8 dot has wave=", dot0.find("wave=") != std::string::npos);
    expect_true("T8 json has enable_parallel_waves",
                json0.find("\"enable_parallel_waves\": true") !=
                    std::string::npos);
    expect_true("T8 json has waves array",
                json0.find("\"waves\":[") != std::string::npos);
    expect_true("T8 dot deterministic", g.exportDot() == dot0);
    expect_true("T8 json deterministic", g.exportJson() == json0);

    const auto cap0 = g.capacityStats();
    expect_true("T8 pass_wave_capacity > 0", cap0.pass_wave_capacity > 0u);
    g.reset();
    const auto cap1 = g.capacityStats();
    expect_true("T8 reset keeps pass_wave_capacity",
                cap1.pass_wave_capacity == cap0.pass_wave_capacity);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("frame_graph_parallel_waves_test OK\n");
  return 0;
}
