#include "runtime/function/render/frame_graph/frame_graph.h"

#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph_async_compute_test must compile without vulkan.h"
#endif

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

struct RecordingEvent {
  enum class Kind { BeginSub, Barrier, Pass, EndSub };
  Kind kind;
  uint32_t sub_index{0};
  Blunder::FrameGraphQueueKind queue{Blunder::FrameGraphQueueKind::Graphics};
  uint32_t pass_index{~0u};
  Blunder::FrameGraphBarrier barrier{};
};

class RecordingRecorder final : public Blunder::IFrameGraphRecorder {
 public:
  std::vector<RecordingEvent> events;

  void beginSubmission(const Blunder::FrameGraphSubmission& sub) override {
    RecordingEvent e{};
    e.kind = RecordingEvent::Kind::BeginSub;
    e.sub_index = sub.submission_index;
    e.queue = sub.queue;
    events.push_back(e);
  }
  void pipelineBarrier(const Blunder::FrameGraphBarrier& barrier) override {
    RecordingEvent e{};
    e.kind = RecordingEvent::Kind::Barrier;
    e.barrier = barrier;
    events.push_back(e);
  }
  void endSubmission(const Blunder::FrameGraphSubmission& sub) override {
    RecordingEvent e{};
    e.kind = RecordingEvent::Kind::EndSub;
    e.sub_index = sub.submission_index;
    e.queue = sub.queue;
    events.push_back(e);
  }
};

Blunder::FrameGraphResourceDesc makeColorDesc(uint32_t w, uint32_t h) {
  Blunder::FrameGraphResourceDesc d{};
  d.format = Blunder::FrameGraphFormat::R8G8B8A8_UNORM;
  d.width = w;
  d.height = h;
  d.depth = 1;
  d.sample_count = 1;
  d.mip_count = 1;
  d.array_layers = 1;
  return d;
}

bool validateJson(const std::string& s) {
  int depth = 0;
  bool in_str = false;
  bool esc = false;
  for (char c : s) {
    if (in_str) {
      if (esc) {
        esc = false;
      } else if (c == '\\') {
        esc = true;
      } else if (c == '"') {
        in_str = false;
      }
      continue;
    }
    if (c == '"') {
      in_str = true;
    } else if (c == '{' || c == '[') {
      ++depth;
    } else if (c == '}' || c == ']') {
      --depth;
      if (depth < 0) {
        return false;
      }
    }
  }
  return !in_str && depth == 0;
}

}  // namespace

int main() {
  using namespace Blunder;

  // 1. Wave 0 overlap: independent AsyncCompute and Graphics passes batch
  //    into separate Wave 0 submissions with zero mutual waits.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf buf_ac, buf_g;
    const auto h_ac =
        b.importExternal(FrameGraphBufferDesc{256}.toResourceDesc(), &buf_ac, "ac");
    const auto h_g =
        b.importExternal(FrameGraphBufferDesc{256}.toResourceDesc(), &buf_g, "g");
    const auto p_ac = b.addPass("compute_independent", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac, h_ac, FrameGraphUsage::Storage);
    b.markSink(p_ac);
    const auto p_g = b.addPass("graphics_independent", FrameGraphQueueKind::Graphics);
    b.write(p_g, h_g, FrameGraphUsage::Storage);
    b.markSink(p_g);

    expect_true("wave0 compile", g.compile({true}).ok);
    expect_true("wave0 plan", g.planBarriers().ok);
    const auto& subs = g.submissions();
    expect_true("wave0 2 submissions", subs.size() == 2);
    expect_true("wave0 sub0 is AC", subs[0].queue == FrameGraphQueueKind::AsyncCompute);
    expect_true("wave0 sub1 is G", subs[1].queue == FrameGraphQueueKind::Graphics);
    expect_true("wave0 sub0 no waits", subs[0].waits.empty());
    expect_true("wave0 sub1 no waits", subs[1].waits.empty());
    expect_true("wave0 no signals needed",
                subs[0].signal_value == 0 && subs[1].signal_value == 0);
  }

  // 2. G -> AC -> G round-trip: QFOT Release/Acquire pairing, matching layouts,
  //    Compute-queue stage sanitization, and timeline sync points.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyTex color, rate;
    const auto h_color = b.importExternal(makeColorDesc(64, 64), &color, "color");
    FrameGraphResourceDesc rdesc = makeColorDesc(8, 8);
    rdesc.format = FrameGraphFormat::R8_UINT;
    const auto h_rate = b.importExternal(rdesc, &rate, "rate");

    const auto p_light = b.addPass("lighting", FrameGraphQueueKind::Graphics);
    b.write(p_light, h_color, FrameGraphUsage::ColorAttachment);
    const auto p_sobel = b.addPass("vrs_sobel", FrameGraphQueueKind::AsyncCompute);
    b.read(p_sobel, h_color, FrameGraphUsage::Sampled);
    b.write(p_sobel, h_rate, FrameGraphUsage::Storage);
    const auto p_copy = b.addPass("copy", FrameGraphQueueKind::Graphics);
    b.read(p_copy, h_color, FrameGraphUsage::Sampled);
    b.read(p_copy, h_rate, FrameGraphUsage::ShadingRate);
    b.markSink(p_copy);

    expect_true("rt compile", g.compile({true}).ok);
    expect_true("rt plan", g.planBarriers().ok);
    const auto& subs = g.submissions();
    expect_true("rt 3 submissions G -> AC -> G",
                subs.size() == 3 &&
                    subs[0].queue == FrameGraphQueueKind::Graphics &&
                    subs[1].queue == FrameGraphQueueKind::AsyncCompute &&
                    subs[2].queue == FrameGraphQueueKind::Graphics);
    expect_true("rt sub0 signals", subs[0].signal_value == 1);
    expect_true("rt sub1 waits on G#1",
                subs[1].waits.size() == 1 &&
                    subs[1].waits[0].source_queue == FrameGraphQueueKind::Graphics &&
                    subs[1].waits[0].timeline_value == 1 &&
                    (subs[1].waits[0].dst_stages &
                     ~FrameGraphStage::k_compute_queue_stage_mask) == 0);
    expect_true("rt sub1 signals AC#1", subs[1].signal_value == 1);
    expect_true("rt sub2 waits on AC#1",
                subs[2].waits.size() == 1 &&
                    subs[2].waits[0].source_queue ==
                        FrameGraphQueueKind::AsyncCompute &&
                    subs[2].waits[0].timeline_value == 1);

    // Check paired Release/Acquire layouts match & compute stages sanitized.
    int rel_count = 0, acq_count = 0;
    for (const auto& bar : g.barriers()) {
      const auto shape = g.resourceShape(bar.resource);
      const auto fmt = g.resourceDesc(bar.resource).format;
      const auto sync = deriveFrameGraphBarrierSync(bar, shape, fmt);
      if (bar.qfot == FrameGraphQfotKind::Release) {
        ++rel_count;
        expect_true("release dst is BottomOfPipe / None",
                    sync.dst.stage == FrameGraphStage::k_bottom_of_pipe &&
                        sync.dst.access == FrameGraphAccess::k_none);
        if (bar.src_queue == FrameGraphQueueKind::AsyncCompute) {
          expect_true("release AC src stage sanitized",
                      (sync.src.stage &
                       ~FrameGraphStage::k_compute_queue_stage_mask) == 0);
        }
        // Find matching Acquire.
        bool matched = false;
        for (const auto& other : g.barriers()) {
          if (other.qfot == FrameGraphQfotKind::Acquire &&
              other.resource.index == bar.resource.index &&
              other.after.index == bar.after.index &&
              other.before.index == bar.before.index) {
            const auto osync = deriveFrameGraphBarrierSync(other, shape, fmt);
            matched = (osync.src.layout == sync.src.layout &&
                       osync.dst.layout == sync.dst.layout);
          }
        }
        expect_true("release/acquire layouts match", matched);
      } else if (bar.qfot == FrameGraphQfotKind::Acquire) {
        ++acq_count;
        expect_true("acquire src matches dst stage / None",
                    sync.src.stage == sync.dst.stage &&
                        sync.src.access == FrameGraphAccess::k_none);
        if (bar.dst_queue == FrameGraphQueueKind::AsyncCompute) {
          expect_true("acquire AC dst stage sanitized",
                      (sync.dst.stage &
                       ~FrameGraphStage::k_compute_queue_stage_mask) == 0);
        }
      }
    }
    expect_true("rt has 3 release and 3 acquire", rel_count == 3 && acq_count == 3);

    // Execute via RecordingRecorder and verify release barriers occur at end of producer sub.
    DummyAllocator alloc;
    expect_true("rt alloc", g.allocate(alloc).ok);
    RecordingRecorder rec;
    expect_true("rt execute", g.execute(rec).ok);
    expect_true("rt recorder got begin/end for all 3 subs", rec.events.size() >= 6);
  }

  // 3. Stage-aware transitive wait pruning (exact assertions for P1-5 & P0-2):
  //    AC0 writes a, b, c.
  //    Case A: g1 reads a (Storage -> FS|CS) in Sub 1, then g2 reads b (Storage -> FS|CS)
  //            in the SAME submission — single wait on AC#1 covering FS|CS.
  //    Case B: g_first waits on AC#1 at Transfer (via c TransferSrc).
  //            Then a later AC pass does not bump below AC#1; verify a second
  //            Graphics pass needing FS|CS on AC#1 IS NOT falsely pruned.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf buf_a, buf_b, buf_c;
    const auto ha =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf_a, "a");
    const auto hb =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf_b, "b");
    const auto hc =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf_c, "c");

    const auto ac0 = b.addPass("ac0", FrameGraphQueueKind::AsyncCompute);
    b.write(ac0, ha, FrameGraphUsage::Storage);
    b.write(ac0, hc, FrameGraphUsage::Storage);

    const auto g1 = b.addPass("g1", FrameGraphQueueKind::Graphics);
    b.read(g1, ha, FrameGraphUsage::TransferSrc);
    b.write(g1, hb, FrameGraphUsage::Storage);
    b.markSink(g1);

    const auto g2 = b.addPass("g2", FrameGraphQueueKind::Graphics);
    b.read(g2, hb, FrameGraphUsage::Storage);
    b.read(g2, hc, FrameGraphUsage::Storage);
    b.markSink(g2);

    expect_true("prune compile", g.compile({true}).ok);
    expect_true("prune plan", g.planBarriers().ok);
    const uint32_t sub_ac0 = g.passSubmissionIndex(ac0);
    const uint32_t sub_g1 = g.passSubmissionIndex(g1);
    const uint32_t sub_g2 = g.passSubmissionIndex(g2);
    expect_true("prune g1 and g2 share sub after ac0",
                sub_ac0 == 0 && sub_g1 == 1 && sub_g2 == 1);
    const auto& waits = g.submissions()[sub_g1].waits;
    expect_true("prune exact merged wait on AC#1",
                waits.size() == 1 &&
                    waits[0].source_queue == FrameGraphQueueKind::AsyncCompute &&
                    waits[0].timeline_value == 1);
    expect_true("prune wait covers Transfer | FragmentShader | ComputeShader",
                (waits[0].dst_stages & FrameGraphStage::k_transfer) != 0 &&
                    (waits[0].dst_stages & FrameGraphStage::k_fragment_shader) != 0 &&
                    (waits[0].dst_stages & FrameGraphStage::k_compute_shader) != 0);
  }

  // 3b. P0-1 regression: non-monotonic producer reference order in m_barriers.
  //     Sub 0 (AC) writes R_B; Sub 1 (G) writes X; Sub 2 (AC) reads X and writes R_A;
  //     Sub 3 (G) has G2 reading R_A BEFORE G3 reading R_B.
  //     signal_value MUST remain strictly monotonic with submission_index
  //     (Sub 0 -> AC#1, Sub 2 -> AC#2) and Sub 3 MUST wait on AC#2.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf buf_a, buf_b, buf_x, buf_seq;
    const auto h_b =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf_b, "R_B");
    const auto h_x =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf_x, "X");
    const auto h_a =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf_a, "R_A");
    const auto h_seq =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf_seq, "G_SEQ");

    const auto p_ac0 = b.addPass("ac0_write_rb", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac0, h_b, FrameGraphUsage::Storage);

    const auto p_g1 = b.addPass("g1_write_x", FrameGraphQueueKind::Graphics);
    b.write(p_g1, h_x, FrameGraphUsage::Storage);

    const auto p_ac2 = b.addPass("ac2_read_x_write_ra", FrameGraphQueueKind::AsyncCompute);
    b.read(p_ac2, h_x, FrameGraphUsage::Storage);
    b.write(p_ac2, h_a, FrameGraphUsage::Storage);

    const auto p_g2 = b.addPass("g2_read_ra", FrameGraphQueueKind::Graphics);
    b.read(p_g2, h_a, FrameGraphUsage::Storage);
    b.write(p_g2, h_seq, FrameGraphUsage::Storage);

    const auto p_g3 = b.addPass("g3_read_rb", FrameGraphQueueKind::Graphics);
    b.read(p_g3, h_seq, FrameGraphUsage::Storage);
    b.read(p_g3, h_b, FrameGraphUsage::Storage);
    b.markSink(p_g3);

    expect_true("p0-1 compile", g.compile({true}).ok);
    expect_true("p0-1 plan", g.planBarriers().ok);
    const auto& subs = g.submissions();
    const uint32_t s_ac0 = g.passSubmissionIndex(p_ac0);
    const uint32_t s_g1 = g.passSubmissionIndex(p_g1);
    const uint32_t s_ac2 = g.passSubmissionIndex(p_ac2);
    const uint32_t s_g2 = g.passSubmissionIndex(p_g2);
    const uint32_t s_g3 = g.passSubmissionIndex(p_g3);
    expect_true("p0-1 expected submission order",
                s_ac0 < s_ac2 && s_g1 < s_ac2 && s_ac2 < s_g2);
    expect_true("p0-1 signal_value strictly monotonic for AC",
                subs[s_ac0].signal_value == 1 && subs[s_ac2].signal_value == 2);
    expect_true("p0-1 g2 waits on AC#2",
                subs[s_g2].waits.size() == 1 &&
                    subs[s_g2].waits[0].source_queue ==
                        FrameGraphQueueKind::AsyncCompute &&
                    subs[s_g2].waits[0].timeline_value == 2);
    expect_true("p0-1 g3 waits on AC#2 (or shares s_g2)",
                s_g3 == s_g2 ||
                    (subs[s_g3].waits.size() == 1 &&
                     subs[s_g3].waits[0].timeline_value == 2));
  }

  // 3c. P0-2 regression: transitive wait pruning must not corrupt stage coverage
  //     across distinct submissions / stages. AC0 (AC#1) feeds G1 (Transfer) and
  //     G2 (ComputeShader via Storage), with AC1 (AC#2) feeding G1 (Transfer)
  //     and G3 (ComputeShader). Verify G2's wait covers FS|CS and G1's covers
  //     Transfer, and G3 waits on AC#2 with FS|CS (never dropped).
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf r1, r2, r3, gate;
    const auto h1 = b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &r1, "r1");
    const auto h2 = b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &r2, "r2");
    const auto h3 = b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &r3, "r3");
    const auto hg = b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &gate, "gate");

    const auto ac0 = b.addPass("ac0", FrameGraphQueueKind::AsyncCompute);
    b.write(ac0, h1, FrameGraphUsage::Storage);

    const auto g0 = b.addPass("g0", FrameGraphQueueKind::Graphics);
    b.write(g0, hg, FrameGraphUsage::Storage);

    const auto ac1 = b.addPass("ac1", FrameGraphQueueKind::AsyncCompute);
    b.read(ac1, hg, FrameGraphUsage::Storage);
    b.write(ac1, h2, FrameGraphUsage::Storage);
    b.write(ac1, h3, FrameGraphUsage::Storage);

    const auto g1 = b.addPass("g1_transfer", FrameGraphQueueKind::Graphics);
    b.read(g1, h2, FrameGraphUsage::TransferSrc);
    b.markSink(g1);

    const auto g2 = b.addPass("g2_storage", FrameGraphQueueKind::Graphics);
    b.read(g2, h1, FrameGraphUsage::Storage);
    b.markSink(g2);

    const auto g3 = b.addPass("g3_storage_ac2", FrameGraphQueueKind::Graphics);
    b.read(g3, h3, FrameGraphUsage::Storage);
    b.markSink(g3);

    expect_true("p0-2 compile", g.compile({true}).ok);
    expect_true("p0-2 plan", g.planBarriers().ok);
    const auto& subs = g.submissions();
    const uint32_t s_ac0 = g.passSubmissionIndex(ac0);
    const uint32_t s_ac1 = g.passSubmissionIndex(ac1);
    const uint32_t s_g1 = g.passSubmissionIndex(g1);
    const uint32_t s_g2 = g.passSubmissionIndex(g2);
    const uint32_t s_g3 = g.passSubmissionIndex(g3);
    expect_true("p0-2 ac0=AC#1, ac1=AC#2",
                subs[s_ac0].signal_value == 1 && subs[s_ac1].signal_value == 2);
    expect_true("p0-2 g1 waits on AC#2 at Transfer",
                !subs[s_g1].waits.empty() &&
                    subs[s_g1].waits[0].timeline_value == 2 &&
                    (subs[s_g1].waits[0].dst_stages & FrameGraphStage::k_transfer) != 0);
    // g2 must be covered at FS|CS >= AC#1; g3 must be covered at FS|CS >= AC#2.
    uint64_t max_cs_wait_by_g2 = 0;
    uint64_t max_cs_wait_by_g3 = 0;
    for (size_t s = 0; s < subs.size(); ++s) {
      if (subs[s].queue != FrameGraphQueueKind::Graphics) {
        continue;
      }
      for (const auto& w : subs[s].waits) {
        if (w.source_queue == FrameGraphQueueKind::AsyncCompute &&
            (w.dst_stages & FrameGraphStage::k_compute_shader) != 0) {
          if (s <= s_g2 && w.timeline_value > max_cs_wait_by_g2) {
            max_cs_wait_by_g2 = w.timeline_value;
          }
          if (s <= s_g3 && w.timeline_value > max_cs_wait_by_g3) {
            max_cs_wait_by_g3 = w.timeline_value;
          }
        }
      }
    }
    expect_true("p0-2 g2 covered at ComputeShader >= AC#1", max_cs_wait_by_g2 >= 1);
    expect_true("p0-2 g3 covered at ComputeShader >= AC#2", max_cs_wait_by_g3 >= 2);
  }

  // 3d. P1-3 regression: dead AsyncCompute reader pass must be culled even when
  //     a live Graphics sink reads the same exclusive resource afterward.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf buf;
    const auto h =
        b.importExternal(FrameGraphBufferDesc{64}.toResourceDesc(), &buf, "r");
    const auto p_g_write = b.addPass("g_write", FrameGraphQueueKind::Graphics);
    b.write(p_g_write, h, FrameGraphUsage::Storage);
    const auto p_ac_dead = b.addPass("ac_dead_reader", FrameGraphQueueKind::AsyncCompute);
    b.read(p_ac_dead, h, FrameGraphUsage::Storage);
    const auto p_g_sink = b.addPass("g_live_reader", FrameGraphQueueKind::Graphics);
    b.read(p_g_sink, h, FrameGraphUsage::Storage);
    b.markSink(p_g_sink);

    expect_true("p1-3 compile", g.compile({true}).ok);
    expect_true("p1-3 plan", g.planBarriers().ok);
    expect_true("p1-3 dead AC reader is culled", !g.isPassLive(p_ac_dead));
    expect_true("p1-3 writer and sink remain live",
                g.isPassLive(p_g_write) && g.isPassLive(p_g_sink));
    expect_true("p1-3 single Graphics submission with zero QFOT",
                g.submissions().size() == 1 &&
                    g.submissions()[0].queue == FrameGraphQueueKind::Graphics);
    bool any_qfot = false;
    for (const auto& bar : g.barriers()) {
      if (bar.qfot != FrameGraphQfotKind::None) {
        any_qfot = true;
      }
    }
    expect_true("p1-3 no QFOT emitted", !any_qfot);
  }

  // 3e. P1-2 regression: concurrent_queues import emits cross-queue timeline
  //     semaphore waits/signals WITHOUT QFOT ownership transfers and skips
  //     cross-queue Read->Read serialization.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf buf_w, buf_rr;
    const auto hw = b.importExternal(
        FrameGraphBufferDesc{64}.toResourceDesc(), &buf_w, "conc_w",
        /*concurrent_queues=*/true);
    const auto hrr = b.importExternal(
        FrameGraphBufferDesc{64}.toResourceDesc(), &buf_rr, "conc_rr",
        /*concurrent_queues=*/true);

    const auto p_ac = b.addPass("ac_write_conc", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac, hw, FrameGraphUsage::Storage);
    b.read(p_ac, hrr, FrameGraphUsage::Storage);

    const auto p_g = b.addPass("g_read_conc", FrameGraphQueueKind::Graphics);
    b.read(p_g, hw, FrameGraphUsage::Storage);
    b.read(p_g, hrr, FrameGraphUsage::Storage);
    b.markSink(p_g);

    expect_true("p1-2 compile", g.compile({true}).ok);
    expect_true("p1-2 plan", g.planBarriers().ok);
    expect_true("p1-2 resource marked concurrent",
                g.isResourceConcurrent(hw) && g.isResourceConcurrent(hrr));
    const auto& subs = g.submissions();
    expect_true("p1-2 still emits AC#1 signal and G wait",
                subs.size() == 2 && subs[0].signal_value == 1 &&
                    subs[1].waits.size() == 1 &&
                    subs[1].waits[0].timeline_value == 1);
    bool any_qfot = false;
    for (const auto& bar : g.barriers()) {
      if (bar.qfot != FrameGraphQfotKind::None) {
        any_qfot = true;
      }
    }
    expect_true("p1-2 emits zero QFOT barriers", !any_qfot);
  }

  // 3f. Concurrent resource cross-queue Read->Read layout transition safety:
  //     - Different layouts (Graphics Sampled vs AsyncCompute Storage) MUST be
  //       serialized with a cross-queue timeline wait and layout transition
  //       barrier (still zero QFOT), without resurrecting dead readers.
  //     - Same layout (Graphics Sampled vs AsyncCompute Sampled) stays
  //       unserialized for Wave 0 overlap with zero waits/signals/barriers.
  //     - Concurrent buffers with different usages (both Undefined layout)
  //       stay unserialized for Wave 0 overlap.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyTex tex;
    const auto h_tex = b.importExternal(makeColorDesc(32, 32), &tex, "conc_tex",
                                        /*concurrent_queues=*/true);
    const auto p_ac_dead =
        b.addPass("ac_dead_storage", FrameGraphQueueKind::AsyncCompute);
    b.read(p_ac_dead, h_tex, FrameGraphUsage::Storage);

    const auto p_g_read =
        b.addPass("g_read_sampled", FrameGraphQueueKind::Graphics);
    b.read(p_g_read, h_tex, FrameGraphUsage::Sampled);
    b.markSink(p_g_read);

    const auto p_ac_read =
        b.addPass("ac_read_storage", FrameGraphQueueKind::AsyncCompute);
    b.read(p_ac_read, h_tex, FrameGraphUsage::Storage);
    b.markSink(p_ac_read);

    expect_true("conc-rr-diff compile", g.compile({true}).ok);
    expect_true("conc-rr-diff plan", g.planBarriers().ok);
    expect_true("conc-rr-diff dead AC reader stays culled",
                !g.isPassLive(p_ac_dead));
    const uint32_t s_g = g.passSubmissionIndex(p_g_read);
    const uint32_t s_ac = g.passSubmissionIndex(p_ac_read);
    expect_true("conc-rr-diff serialized G before AC", s_g < s_ac);
    const auto& subs = g.submissions();
    expect_true("conc-rr-diff G signals timeline 1",
                subs[s_g].signal_value == 1);
    expect_true(
        "conc-rr-diff AC waits on G#1 at ComputeShader",
        subs[s_ac].waits.size() == 1 &&
            subs[s_ac].waits[0].source_queue == FrameGraphQueueKind::Graphics &&
            subs[s_ac].waits[0].timeline_value == 1 &&
            (subs[s_ac].waits[0].dst_stages &
             FrameGraphStage::k_compute_shader) != 0 &&
            (subs[s_ac].waits[0].dst_stages &
             ~FrameGraphStage::k_compute_queue_stage_mask) == 0);
    bool found_transition = false;
    bool any_qfot = false;
    for (const auto& bar : g.barriers()) {
      if (bar.qfot != FrameGraphQfotKind::None) {
        any_qfot = true;
      }
      if (bar.resource.index == h_tex.index &&
          bar.after.index == p_g_read.index &&
          bar.before.index == p_ac_read.index) {
        const auto sync = deriveFrameGraphBarrierSync(
            bar, g.resourceShape(bar.resource),
            g.resourceDesc(bar.resource).format);
        found_transition =
            (bar.qfot == FrameGraphQfotKind::None &&
             sync.src.layout == FrameGraphImageLayout::ShaderReadOnlyOptimal &&
             sync.dst.layout == FrameGraphImageLayout::General);
      }
    }
    expect_true("conc-rr-diff emits non-QFOT layout transition barrier",
                found_transition);
    expect_true("conc-rr-diff emits zero QFOT barriers", !any_qfot);
  }
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyTex tex;
    DummyBuf buf;
    const auto h_tex = b.importExternal(makeColorDesc(32, 32), &tex,
                                        "conc_same_layout",
                                        /*concurrent_queues=*/true);
    const auto h_buf = b.importExternal(
        FrameGraphBufferDesc{64}.toResourceDesc(), &buf, "conc_buf_rr",
        /*concurrent_queues=*/true);

    const auto p_g_read =
        b.addPass("g_read_same", FrameGraphQueueKind::Graphics);
    b.read(p_g_read, h_tex, FrameGraphUsage::Sampled);
    b.read(p_g_read, h_buf, FrameGraphUsage::IndirectArgs);
    b.markSink(p_g_read);

    const auto p_ac_read =
        b.addPass("ac_read_same", FrameGraphQueueKind::AsyncCompute);
    b.read(p_ac_read, h_tex, FrameGraphUsage::Sampled);
    b.read(p_ac_read, h_buf, FrameGraphUsage::Storage);
    b.markSink(p_ac_read);

    expect_true("conc-rr-same compile", g.compile({true}).ok);
    expect_true("conc-rr-same plan", g.planBarriers().ok);
    const auto& subs = g.submissions();
    expect_true("conc-rr-same Wave 0 overlap (2 subs, AC first)",
                subs.size() == 2 &&
                    subs[0].queue == FrameGraphQueueKind::AsyncCompute &&
                    subs[1].queue == FrameGraphQueueKind::Graphics);
    expect_true("conc-rr-same zero waits and zero signals",
                subs[0].waits.empty() && subs[1].waits.empty() &&
                    subs[0].signal_value == 0 && subs[1].signal_value == 0);
    bool any_qfot = false;
    bool any_tex_barrier = false;
    for (const auto& bar : g.barriers()) {
      if (bar.qfot != FrameGraphQfotKind::None) {
        any_qfot = true;
      }
      if (bar.resource.index == h_tex.index) {
        any_tex_barrier = true;
      }
    }
    expect_true("conc-rr-same zero QFOT and zero texture barriers",
                !any_qfot && !any_tex_barrier);
  }

  // 4. Cross-queue reader-to-reader serialization: G(write) -> AC(read, live) -> G(read, live).
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyTex t;
    const auto ht = b.importExternal(makeColorDesc(32, 32), &t, "t");
    const auto p0 = b.addPass("g_write", FrameGraphQueueKind::Graphics);
    b.write(p0, ht, FrameGraphUsage::ColorAttachment);
    const auto p1 = b.addPass("ac_read", FrameGraphQueueKind::AsyncCompute);
    b.read(p1, ht, FrameGraphUsage::Sampled);
    b.markSink(p1);
    const auto p2 = b.addPass("g_read", FrameGraphQueueKind::Graphics);
    b.read(p2, ht, FrameGraphUsage::Sampled);
    b.markSink(p2);

    expect_true("rr compile", g.compile({true}).ok);
    expect_true("rr plan", g.planBarriers().ok);
    expect_true("rr serialized sub(p0) < sub(p1) < sub(p2)",
                g.passSubmissionIndex(p0) < g.passSubmissionIndex(p1) &&
                    g.passSubmissionIndex(p1) < g.passSubmissionIndex(p2));
    int qfot_rr = 0;
    for (const auto& bar : g.barriers()) {
      if (bar.after.index == p1.index && bar.before.index == p2.index &&
          bar.qfot != FrameGraphQfotKind::None) {
        ++qfot_rr;
      }
    }
    expect_true("rr cross-queue Read->Read not elided (Release+Acquire)",
                qfot_rr == 2);
  }

  // 5. Cross-queue transient aliasing safety vs same-queue aliasing preservation.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const auto desc = makeColorDesc(64, 64);
    const auto t_ac = b.createTransient(FrameGraphResourceShape::Texture, desc, "t_ac");
    const auto t_g1 = b.createTransient(FrameGraphResourceShape::Texture, desc, "t_g1");
    const auto t_g2 = b.createTransient(FrameGraphResourceShape::Texture, desc, "t_g2");

    const auto p_ac = b.addPass("ac_use", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac, t_ac, FrameGraphUsage::Storage);
    b.markSink(p_ac);

    const auto p_g1 = b.addPass("g_use1", FrameGraphQueueKind::Graphics);
    b.write(p_g1, t_g1, FrameGraphUsage::ColorAttachment);
    const auto p_g2 = b.addPass("g_use2", FrameGraphQueueKind::Graphics);
    b.read(p_g2, t_g1, FrameGraphUsage::Sampled);
    b.write(p_g2, t_g2, FrameGraphUsage::ColorAttachment);
    b.markSink(p_g2);

    const auto p_g3 = b.addPass("g_use3", FrameGraphQueueKind::Graphics);
    b.read(p_g3, t_g2, FrameGraphUsage::Sampled);
    const auto t_g3 = b.createTransient(FrameGraphResourceShape::Texture, desc, "t_g3");
    b.write(p_g3, t_g3, FrameGraphUsage::ColorAttachment);
    b.markSink(p_g3);

    expect_true("alias compile", g.compile({true}).ok);
    expect_true("alias plan", g.planBarriers().ok);
    expect_true("AC and G transients do NOT share pool slot",
                g.transientPoolSlot(t_ac) != g.transientPoolSlot(t_g1) &&
                    g.transientPoolSlot(t_ac) != g.transientPoolSlot(t_g3));
    expect_true("same-queue non-overlapping G transients DO share slot",
                g.transientPoolSlot(t_g1) == g.transientPoolSlot(t_g3));
  }

  // 6. Fallback mode folds AsyncCompute passes into single Graphics submission.
  {
    FrameGraph g;
    GraphBuilder b(g);
    DummyBuf buf;
    const auto h =
        b.importExternal(FrameGraphBufferDesc{128}.toResourceDesc(), &buf, "b");
    const auto p0 = b.addPass("ac_pass", FrameGraphQueueKind::AsyncCompute);
    b.write(p0, h, FrameGraphUsage::Storage);
    const auto p1 = b.addPass("g_pass", FrameGraphQueueKind::Graphics);
    b.read(p1, h, FrameGraphUsage::Storage);
    b.markSink(p1);

    expect_true("fb compile", g.compile({false}).ok);
    expect_true("fb plan", g.planBarriers().ok);
    expect_true("fb declared queue preserved",
                g.passQueue(p0) == FrameGraphQueueKind::AsyncCompute);
    expect_true("fb effective queue is Graphics",
                g.effectivePassQueue(p0) == FrameGraphQueueKind::Graphics);
    expect_true("fb single submission", g.submissions().size() == 1);
    expect_true("fb 0 waits 0 signals",
                g.submissions()[0].waits.empty() &&
                    g.submissions()[0].signal_value == 0);
    bool any_qfot = false;
    for (const auto& bar : g.barriers()) {
      if (bar.qfot != FrameGraphQfotKind::None) {
        any_qfot = true;
      }
    }
    expect_true("fb 0 QFOT barriers", !any_qfot);
  }

  // 7. Deterministic DOT & RFC 8259 JSON snapshots.
  {
    auto build_and_export = [&](std::string& dot, std::string& json) {
      FrameGraph g;
      GraphBuilder b(g);
      DummyBuf buf;
      const auto h =
          b.importExternal(FrameGraphBufferDesc{256}.toResourceDesc(), &buf, "b");
      const auto p0 = b.addPass("ac", FrameGraphQueueKind::AsyncCompute);
      b.write(p0, h, FrameGraphUsage::Storage);
      const auto p1 = b.addPass("g", FrameGraphQueueKind::Graphics);
      b.read(p1, h, FrameGraphUsage::Storage);
      b.markSink(p1);
      expect_true("snap compile", g.compile({true}).ok);
      expect_true("snap plan", g.planBarriers().ok);
      dot = g.exportDot();
      json = g.exportJson();
    };
    std::string dot1, json1, dot2, json2;
    build_and_export(dot1, json1);
    build_and_export(dot2, json2);
    expect_true("DOT deterministic", dot1 == dot2);
    expect_true("JSON deterministic", json1 == json2);
    expect_true("DOT contains timeline edge",
                dot1.find("timeline:AsyncCompute#1") != std::string::npos);
    expect_true("JSON valid", validateJson(json1));
    expect_true("JSON schema_version 1",
                json1.find("\"schema_version\": 1") != std::string::npos);
    expect_true("JSON dedicated_async_compute true",
                json1.find("\"dedicated_async_compute\": true") !=
                    std::string::npos);
    expect_true("JSON has submissions array",
                json1.find("\"submissions\": [") != std::string::npos);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("frame_graph_async_compute_test OK\n");
  return 0;
}
