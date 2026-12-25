#include "runtime/function/render/frame_graph/frame_graph.h"
#if defined(VK_VERSION_1_0) || defined(VULKAN_H_)
#error "frame_graph_test must compile without vulkan.h"
#endif
#include "runtime/function/render/rhi/i_gpu_buffer.h"
#include "runtime/function/render/rhi/i_gpu_texture.h"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

class DummyGpuTexture final : public Blunder::rhi::IGpuTexture {};

class DummyGpuBuffer final : public Blunder::rhi::IGpuBuffer {
 public:
  void upload(const void*, uint64_t) override {}
  uint64_t size() const override { return 0; }
};

class DummyRecorder final : public Blunder::IFrameGraphRecorder {
 public:
  enum Kind : uint8_t { Barrier = 0, Callback = 1 };

  struct Event {
    Kind kind{Barrier};
    Blunder::FrameGraphBarrier barrier{};
    int callback_id{0};
  };

  std::vector<Event> events;
  std::vector<Blunder::FrameGraphBarrier> barriers;

  void pipelineBarrier(const Blunder::FrameGraphBarrier& barrier) override {
    barriers.push_back(barrier);
    Event event;
    event.kind = Barrier;
    event.barrier = barrier;
    events.push_back(event);
  }

  void noteCallback(int id) {
    Event event;
    event.kind = Callback;
    event.callback_id = id;
    events.push_back(event);
  }
};

Blunder::FrameGraphExecuteResult runExecute(Blunder::FrameGraph& graph) {
  DummyRecorder recorder;
  return graph.execute(recorder);
}

bool planOk(Blunder::FrameGraph& graph) {
  const Blunder::FrameGraphPlanBarriersResult planned = graph.planBarriers();
  return planned.ok &&
         planned.reason == Blunder::FrameGraphPlanBarriersReason::Ok;
}

class DummyAllocator final : public Blunder::IFrameGraphAllocator {
 public:
  int texture_creates{0};
  int buffer_creates{0};
  int fail_texture_at{0};
  int fail_buffer_at{0};
  Blunder::FrameGraphResourceDesc last_texture_desc{};
  Blunder::FrameGraphResourceDesc last_buffer_desc{};

  std::unique_ptr<Blunder::rhi::IGpuTexture> createTexture(
      const Blunder::FrameGraphResourceDesc& desc) override {
    last_texture_desc = desc;
    ++texture_creates;
    if (fail_texture_at != 0 && texture_creates == fail_texture_at) {
      return nullptr;
    }
    return std::make_unique<DummyGpuTexture>();
  }

  std::unique_ptr<Blunder::rhi::IGpuBuffer> createBuffer(
      const Blunder::FrameGraphResourceDesc& desc) override {
    last_buffer_desc = desc;
    ++buffer_creates;
    if (fail_buffer_at != 0 && buffer_creates == fail_buffer_at) {
      return nullptr;
    }
    return std::make_unique<DummyGpuBuffer>();
  }
};

bool allocateOk(Blunder::FrameGraph& graph) {
  DummyAllocator allocator;
  const Blunder::FrameGraphAllocateResult result = graph.allocate(allocator);
  return result.ok &&
         result.reason == Blunder::FrameGraphAllocateReason::Ok;
}

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

int liveIndex(const Blunder::FrameGraph& graph,
              Blunder::FrameGraphPassHandle pass) {
  const std::vector<Blunder::FrameGraphPassHandle>& live = graph.livePasses();
  for (int i = 0; i < static_cast<int>(live.size()); ++i) {
    if (live[static_cast<std::size_t>(i)].index == pass.index) {
      return i;
    }
  }
  return -1;
}

Blunder::FrameGraphResourceDesc legalColorDesc() {
  Blunder::FrameGraphResourceDesc desc;
  desc.format = Blunder::FrameGraphFormat::R8G8B8A8_UNORM;
  desc.width = 8;
  desc.height = 8;
  desc.sample_count = 1;
  desc.mip_count = 1;
  return desc;
}

Blunder::FrameGraphResourceDesc legalDepthDesc() {
  Blunder::FrameGraphResourceDesc desc = legalColorDesc();
  desc.format = Blunder::FrameGraphFormat::D32_SFLOAT;
  return desc;
}

Blunder::FrameGraphResourceDesc legalBufferDesc(uint64_t bytes) {
  Blunder::FrameGraphResourceDesc desc;
  desc.size = bytes;
  return desc;
}

bool descEqual(const Blunder::FrameGraphResourceDesc& a,
               const Blunder::FrameGraphResourceDesc& b) {
  return a.format == b.format && a.width == b.width && a.height == b.height &&
         a.sample_count == b.sample_count && a.mip_count == b.mip_count &&
         a.size == b.size;
}

void testTwoPassTransientThenSink() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.read(sink, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(sink);

  expect_true("two-pass desc before compile",
              descEqual(graph.resourceDesc(color), legalColorDesc()));
  expect_true("two-pass kind transient before compile",
              graph.resourceKind(color) ==
                  Blunder::FrameGraphResourceKind::Transient);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("two-pass compile ok", result.ok);
  expect_true("two-pass reason ok",
              result.reason == Blunder::FrameGraphCompileReason::Ok);
  expect_true("two-pass live order",
              graph.livePasses().size() == 2 &&
                  graph.livePasses()[0].index == writer.index &&
                  graph.livePasses()[1].index == sink.index);
  const Blunder::FrameGraphLifetime life = graph.lifetime(color);
  expect_true("two-pass resource live", graph.isResourceLive(color));
  expect_true("two-pass lifetime covers both",
              life.first == 0 && life.last == 1);
  expect_true("two-pass kind transient",
              graph.resourceKind(color) ==
                  Blunder::FrameGraphResourceKind::Transient);
}

void testUnreachablePostProcessDropped() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphHandle bloom =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "bloom");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.read(sink, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(sink);
  const Blunder::FrameGraphPassHandle post = builder.addPass("bloom");
  builder.write(post, bloom, Blunder::FrameGraphUsage::ColorAttachment);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("dce compile ok", result.ok);
  expect_true("dce live order omits post",
              graph.livePasses().size() == 2 &&
                  graph.livePasses()[0].index == writer.index &&
                  graph.livePasses()[1].index == sink.index);
  expect_true("dce color live", graph.isResourceLive(color));
  expect_true("dce bloom not live", !graph.isResourceLive(bloom));
  expect_true("dce bloom desc kept",
              descEqual(graph.resourceDesc(bloom), legalColorDesc()));
}

void testImportedExternalStaysExternal() {
  DummyGpuTexture dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &dummy, "viewport");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("forward");
  builder.write(sink, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  expect_true("external desc before compile",
              descEqual(graph.resourceDesc(viewport), legalColorDesc()));
  expect_true("external texture before compile",
              graph.resolvedTexture(viewport) == &dummy);
  expect_true("external kind before compile",
              graph.resourceKind(viewport) ==
                  Blunder::FrameGraphResourceKind::External);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("external compile ok", result.ok);
  expect_true("external stays external",
              graph.resourceKind(viewport) ==
                  Blunder::FrameGraphResourceKind::External);
  expect_true("external live", graph.isResourceLive(viewport));
  expect_true("external not transient",
              graph.resourceKind(viewport) !=
                  Blunder::FrameGraphResourceKind::Transient);
  expect_true("external texture after compile",
              graph.resolvedTexture(viewport) == &dummy);
}

void testBufferWriteThenRead() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle buf =
      builder.createTransient(Blunder::FrameGraphResourceShape::Buffer, legalBufferDesc(256),
                              "buf");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, buf, Blunder::FrameGraphUsage::Storage);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.read(sink, buf, Blunder::FrameGraphUsage::Storage);
  builder.markSink(sink);

  expect_true("buffer size before compile",
              graph.resourceDesc(buf).size == 256);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("buffer compile ok", result.ok);
  expect_true("buffer live order",
              graph.livePasses().size() == 2 &&
                  graph.livePasses()[0].index == writer.index &&
                  graph.livePasses()[1].index == sink.index);
  const Blunder::FrameGraphLifetime life = graph.lifetime(buf);
  expect_true("buffer lifetime covers both",
              graph.isResourceLive(buf) && life.first == 0 && life.last == 1);
  expect_true("buffer shape",
              graph.resourceShape(buf) ==
                  Blunder::FrameGraphResourceShape::Buffer);
}

void testPingPongIsNotCycle() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle a =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(), "a");
  const Blunder::FrameGraphHandle b =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(), "b");
  const Blunder::FrameGraphPassHandle pass_a = builder.addPass("a");
  builder.write(pass_a, a, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(pass_a, b, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle pass_b = builder.addPass("b");
  builder.write(pass_b, b, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(pass_b, a, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(pass_b);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("ping-pong compile ok", result.ok);
  expect_true("ping-pong reason ok",
              result.reason == Blunder::FrameGraphCompileReason::Ok);
  expect_true("ping-pong live order",
              graph.livePasses().size() == 2 &&
                  graph.livePasses()[0].index == pass_a.index &&
                  graph.livePasses()[1].index == pass_b.index);
}

void testDanglingAccessFails() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.read(sink, Blunder::FrameGraphHandle{99},
               Blunder::FrameGraphUsage::Sampled);
  builder.markSink(sink);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("dangling not ok", !result.ok);
  expect_true("dangling reason",
              result.reason == Blunder::FrameGraphCompileReason::DanglingAccess);
  expect_true("dangling empty live", graph.livePasses().empty());
}

void testUnreachableCycleIsNotFailure() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphHandle a =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(), "a");
  const Blunder::FrameGraphHandle b =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(), "b");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.read(sink, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(sink);
  const Blunder::FrameGraphPassHandle dead_a = builder.addPass("dead_a");
  builder.write(dead_a, a, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(dead_a, b, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle dead_b = builder.addPass("dead_b");
  builder.write(dead_b, b, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(dead_b, a, Blunder::FrameGraphUsage::Sampled);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("dead-cycle compile ok", result.ok);
  expect_true("dead-cycle live omits cycle",
              graph.livePasses().size() == 2 &&
                  graph.livePasses()[0].index == writer.index &&
                  graph.livePasses()[1].index == sink.index);
}

void testEmptyGraphFails() {
  Blunder::FrameGraph graph;
  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("empty not ok", !result.ok);
  expect_true("empty reason",
              result.reason == Blunder::FrameGraphCompileReason::NoSink);
  expect_true("empty live", graph.livePasses().empty());
}

void testDanglingWriteFails() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("dangling-write not ok", !result.ok);
  expect_true("dangling-write reason",
              result.reason == Blunder::FrameGraphCompileReason::DanglingAccess);
  expect_true("dangling-write empty live", graph.livePasses().empty());
}

void testZeroSinksFails() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("no-sink not ok", !result.ok);
  expect_true("no-sink reason",
              result.reason == Blunder::FrameGraphCompileReason::NoSink);
  expect_true("no-sink empty live", graph.livePasses().empty());
}

void testColorAttachmentWriteChain() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("waw compile ok", result.ok);
  expect_true("waw live order",
              graph.livePasses().size() == 2 &&
                  graph.livePasses()[0].index == clear.index &&
                  graph.livePasses()[1].index == forward.index);
  const Blunder::FrameGraphLifetime life = graph.lifetime(color);
  expect_true("waw resource live", graph.isResourceLive(color));
  expect_true("waw lifetime covers both",
              life.first == 0 && life.last == 1);
}

void testWarReaderBeforeLaterWrite() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphPassHandle producer = builder.addPass("producer");
  builder.write(producer, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle ssao = builder.addPass("ssao");
  builder.read(ssao, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle taa = builder.addPass("taa");
  builder.write(taa, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(taa);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("war compile ok", result.ok);
  expect_true("war live order",
              graph.livePasses().size() == 3 &&
                  graph.livePasses()[0].index == producer.index &&
                  graph.livePasses()[1].index == ssao.index &&
                  graph.livePasses()[2].index == taa.index);
}

void testTwoReadersBeforeWrite() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphPassHandle reader_a = builder.addPass("a");
  builder.read(reader_a, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle reader_b = builder.addPass("b");
  builder.read(reader_b, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(writer);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  const int index_a = liveIndex(graph, reader_a);
  const int index_b = liveIndex(graph, reader_b);
  const int index_w = liveIndex(graph, writer);
  expect_true("two-readers compile ok", result.ok);
  expect_true("two-readers all live",
              graph.livePasses().size() == 3 && index_a >= 0 &&
                  index_b >= 0 && index_w >= 0);
  expect_true("two-readers before write",
              index_a < index_w && index_b < index_w);
}

void testSamePassAccessIsNotCycle() {
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                                "color");
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.read(sink, color, Blunder::FrameGraphUsage::Sampled);
    builder.markSink(sink);

    const Blunder::FrameGraphCompileResult result = graph.compile();
    expect_true("same-pass rw compile ok", result.ok);
    expect_true("same-pass rw not cycle",
                result.reason == Blunder::FrameGraphCompileReason::Ok);
  }
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                                "color");
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(sink);

    const Blunder::FrameGraphCompileResult result = graph.compile();
    expect_true("same-pass ww compile ok", result.ok);
    expect_true("same-pass ww not cycle",
                result.reason == Blunder::FrameGraphCompileReason::Ok);
  }
}

void testInvalidPassFails() {
  const Blunder::FrameGraphPassHandle bad{99};
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                                "color");
    builder.read(bad, color, Blunder::FrameGraphUsage::Sampled);

    const Blunder::FrameGraphCompileResult result = graph.compile();
    expect_true("invalid-read not ok", !result.ok);
    expect_true("invalid-read reason",
                result.reason == Blunder::FrameGraphCompileReason::InvalidPass);
    expect_true("invalid-read empty live", graph.livePasses().empty());
  }
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                                "color");
    builder.write(bad, color, Blunder::FrameGraphUsage::ColorAttachment);

    const Blunder::FrameGraphCompileResult result = graph.compile();
    expect_true("invalid-write not ok", !result.ok);
    expect_true("invalid-write reason",
                result.reason == Blunder::FrameGraphCompileReason::InvalidPass);
    expect_true("invalid-write empty live", graph.livePasses().empty());
  }
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    builder.markSink(bad);

    const Blunder::FrameGraphCompileResult result = graph.compile();
    expect_true("invalid-sink not ok", !result.ok);
    expect_true("invalid-sink reason",
                result.reason == Blunder::FrameGraphCompileReason::InvalidPass);
    expect_true("invalid-sink empty live", graph.livePasses().empty());
  }
}

void testFailureReasonPriority() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphPassHandle bad{99};
  const Blunder::FrameGraphPassHandle pass = builder.addPass("pass");
  builder.write(bad, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);
  builder.write(pass, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("priority not ok", !result.ok);
  expect_true("priority invalid-pass first",
              result.reason == Blunder::FrameGraphCompileReason::InvalidPass);
  expect_true("priority empty live", graph.livePasses().empty());
}

void testDanglingBeatsNoSink() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphPassHandle pass = builder.addPass("pass");
  builder.write(pass, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("dangling-vs-nosink not ok", !result.ok);
  expect_true("dangling-vs-nosink reason",
              result.reason == Blunder::FrameGraphCompileReason::DanglingAccess);
  expect_true("dangling-vs-nosink empty live", graph.livePasses().empty());
}

void testLiveCallbacksRunInOrderAndDceSkipped() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphHandle bloom =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "bloom");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  const Blunder::FrameGraphPassHandle post = builder.addPass("bloom");
  builder.write(post, bloom, Blunder::FrameGraphUsage::ColorAttachment);

  int order[4] = {0, 0, 0, 0};
  int next = 0;
  int bloom_runs = 0;
  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder&) { order[next++] = 1; });
  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) { order[next++] = 2; });
  builder.setExecute(post, [&](Blunder::IFrameGraphRecorder&) { ++bloom_runs; });

  const Blunder::FrameGraphCompileResult compiled = graph.compile();
  expect_true("exec-dce compile ok", compiled.ok);
  expect_true("exec-dce allocate ok", allocateOk(graph));
  expect_true("exec-dce plan ok", planOk(graph));
  const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
  expect_true("exec-dce execute ok", executed.ok);
  expect_true("exec-dce reason ok",
              executed.reason == Blunder::FrameGraphExecuteReason::Ok);
  expect_true("exec-dce live order ran",
              next == 2 && order[0] == 1 && order[1] == 2);
  expect_true("exec-dce culled never ran", bloom_runs == 0);
}

void testLivePassNoCallbackIsEmptyRun() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.read(sink, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(sink);

  int writer_runs = 0;
  builder.setExecute(writer, [&](Blunder::IFrameGraphRecorder&) { ++writer_runs; });

  DummyRecorder dummy;
  expect_true("empty-run compile ok", graph.compile().ok);
  expect_true("empty-run allocate ok", allocateOk(graph));
  expect_true("empty-run plan ok", planOk(graph));
  const Blunder::FrameGraphExecuteResult executed = graph.execute(dummy);
  expect_true("empty-run execute ok", executed.ok);
  expect_true("empty-run writer ran", writer_runs == 1);
  expect_true("empty-run live still two", graph.livePasses().size() == 2);
  bool sink_barrier = false;
  for (const Blunder::FrameGraphBarrier& row : dummy.barriers) {
    if (row.before.index == sink.index) {
      sink_barrier = true;
    }
  }
  expect_true("empty-run sink barriers recorded", sink_barrier);
}

void testExecuteNotCompiled() {
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                                "color");
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(sink);
    int runs = 0;
    builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });

    const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
    expect_true("before-compile not ok", !executed.ok);
    expect_true("before-compile notcompiled",
                executed.reason ==
                    Blunder::FrameGraphExecuteReason::NotCompiled);
    expect_true("before-compile no callback", runs == 0);
    expect_true("before-compile did not compile", graph.livePasses().empty());
  }
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                                "color");
    const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
    builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
    int runs = 0;
    builder.setExecute(writer, [&](Blunder::IFrameGraphRecorder&) { ++runs; });

    const Blunder::FrameGraphCompileResult compiled = graph.compile();
    expect_true("failed-compile nosink",
                !compiled.ok &&
                    compiled.reason == Blunder::FrameGraphCompileReason::NoSink);
    const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
    expect_true("after-fail not ok", !executed.ok);
    expect_true("after-fail notcompiled",
                executed.reason ==
                    Blunder::FrameGraphExecuteReason::NotCompiled);
    expect_true("after-fail no callback", runs == 0);
    expect_true("after-fail still empty live", graph.livePasses().empty());
  }
}

void testDirtySetupThenRecompileAndTwice() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(),
                              "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);
  int runs = 0;
  builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });

  expect_true("dirty compile ok", graph.compile().ok);
  expect_true("dirty allocate ok", allocateOk(graph));
  expect_true("dirty plan ok", planOk(graph));
  expect_true("dirty first execute ok", runExecute(graph).ok);
  expect_true("dirty first run", runs == 1);

  builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });
  const Blunder::FrameGraphExecuteResult dirty = runExecute(graph);
  expect_true("dirty execute not ok", !dirty.ok);
  expect_true("dirty reason notcompiled",
              dirty.reason == Blunder::FrameGraphExecuteReason::NotCompiled);
  expect_true("dirty no extra run", runs == 1);
  expect_true("dirty cleared live", graph.livePasses().empty());

  expect_true("dirty recompile ok", graph.compile().ok);
  expect_true("dirty realloc ok", allocateOk(graph));
  expect_true("dirty replan ok", planOk(graph));
  expect_true("dirty re-execute ok", runExecute(graph).ok);
  expect_true("dirty after recompile ran", runs == 2);
  expect_true("dirty second execute ok", runExecute(graph).ok);
  expect_true("dirty twice ran", runs == 3);

  builder.addPass("extra");
  {
    const Blunder::FrameGraphExecuteResult dirty_add = runExecute(graph);
    expect_true("addpass-dirty not ok", !dirty_add.ok);
    expect_true("addpass-dirty notcompiled",
                dirty_add.reason ==
                    Blunder::FrameGraphExecuteReason::NotCompiled);
    expect_true("addpass-dirty no extra run", runs == 3);
  }
  expect_true("addpass-dirty recompile ok", graph.compile().ok);
  builder.createTransient(Blunder::FrameGraphResourceShape::Texture, legalColorDesc(), "later");
  {
    const Blunder::FrameGraphExecuteResult dirty_create = runExecute(graph);
    expect_true("create-dirty not ok", !dirty_create.ok);
    expect_true("create-dirty notcompiled",
                dirty_create.reason ==
                    Blunder::FrameGraphExecuteReason::NotCompiled);
    expect_true("create-dirty no extra run", runs == 3);
  }
  expect_true("create-dirty recompile ok", graph.compile().ok);
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  {
    const Blunder::FrameGraphExecuteResult dirty_write = runExecute(graph);
    expect_true("write-dirty not ok", !dirty_write.ok);
    expect_true("write-dirty notcompiled",
                dirty_write.reason ==
                    Blunder::FrameGraphExecuteReason::NotCompiled);
    expect_true("write-dirty no extra run", runs == 3);
  }
}

void testInvalidSetExecuteFailsCompile() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphPassHandle bad{99};
  builder.setExecute(bad, [](Blunder::IFrameGraphRecorder&) {});

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("invalid-setexecute not ok", !result.ok);
  expect_true("invalid-setexecute reason",
              result.reason == Blunder::FrameGraphCompileReason::InvalidPass);
  expect_true("invalid-setexecute empty live", graph.livePasses().empty());
}

void expectInvalidDesc(const char* label, const Blunder::FrameGraphResourceDesc& desc,
                       Blunder::FrameGraphResourceShape shape) {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  builder.createTransient(shape, desc, "bad");
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true(label, !result.ok &&
                         result.reason ==
                             Blunder::FrameGraphCompileReason::InvalidDesc &&
                         graph.livePasses().empty());
}

void testUnusedIllegalDescFails() {
  {
    Blunder::FrameGraphResourceDesc desc = legalColorDesc();
    desc.format = Blunder::FrameGraphFormat::Undefined;
    expectInvalidDesc("illegal undefined format", desc,
                      Blunder::FrameGraphResourceShape::Texture);
  }
  {
    Blunder::FrameGraphResourceDesc desc = legalColorDesc();
    desc.width = 0;
    expectInvalidDesc("illegal zero width", desc,
                      Blunder::FrameGraphResourceShape::Texture);
  }
  {
    Blunder::FrameGraphResourceDesc desc = legalColorDesc();
    desc.height = 0;
    expectInvalidDesc("illegal zero height", desc,
                      Blunder::FrameGraphResourceShape::Texture);
  }
  {
    Blunder::FrameGraphResourceDesc desc = legalColorDesc();
    desc.sample_count = 0;
    expectInvalidDesc("illegal zero samples", desc,
                      Blunder::FrameGraphResourceShape::Texture);
  }
  {
    Blunder::FrameGraphResourceDesc desc = legalColorDesc();
    desc.depth = 0;
    expectInvalidDesc("illegal zero depth", desc,
                      Blunder::FrameGraphResourceShape::Texture);
  }
  {
    Blunder::FrameGraphResourceDesc desc = legalColorDesc();
    desc.mip_count = 0;
    expectInvalidDesc("illegal zero mips", desc,
                      Blunder::FrameGraphResourceShape::Texture);
  }
  {
    Blunder::FrameGraphResourceDesc desc = legalColorDesc();
    desc.array_layers = 0;
    expectInvalidDesc("illegal zero array layers", desc,
                      Blunder::FrameGraphResourceShape::Texture);
  }
  expectInvalidDesc("illegal zero buffer size", legalBufferDesc(0),
                    Blunder::FrameGraphResourceShape::Buffer);
  expect_true("never-created desc is default",
              descEqual(Blunder::FrameGraph().resourceDesc(
                            Blunder::FrameGraphHandle{99}),
                        Blunder::FrameGraphResourceDesc{}));
}

void testInvalidPassBeatsInvalidDesc() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphPassHandle bad{99};
  builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                             Blunder::FrameGraphResourceDesc{}, "illegal");
  builder.write(bad, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("pass-beats-desc not ok", !result.ok);
  expect_true("pass-beats-desc reason",
              result.reason == Blunder::FrameGraphCompileReason::InvalidPass);
  expect_true("pass-beats-desc empty live", graph.livePasses().empty());
}

void testInvalidDescBeatsDanglingAccess() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                             Blunder::FrameGraphResourceDesc{}, "illegal");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("desc-beats-dangling not ok", !result.ok);
  expect_true("desc-beats-dangling reason",
              result.reason == Blunder::FrameGraphCompileReason::InvalidDesc);
  expect_true("desc-beats-dangling empty live", graph.livePasses().empty());
}

void testExecuteAfterInvalidDesc() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                             Blunder::FrameGraphResourceDesc{}, "illegal");
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);
  int runs = 0;
  builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });

  const Blunder::FrameGraphCompileResult compiled = graph.compile();
  expect_true("invaliddesc compile reason",
              !compiled.ok &&
                  compiled.reason ==
                      Blunder::FrameGraphCompileReason::InvalidDesc);
  const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
  expect_true("invaliddesc execute not ok", !executed.ok);
  expect_true("invaliddesc execute notcompiled",
              executed.reason == Blunder::FrameGraphExecuteReason::NotCompiled);
  expect_true("invaliddesc no callback", runs == 0);
}

void testImportedBufferResolve() {
  DummyGpuBuffer dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle buf =
      builder.importExternal(legalBufferDesc(256), &dummy, "buf");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, buf, Blunder::FrameGraphUsage::Storage);
  builder.markSink(sink);

  expect_true("import-buffer pointer", graph.resolvedBuffer(buf) == &dummy);
  expect_true("import-buffer size", graph.resourceDesc(buf).size == 256);
  expect_true("import-buffer compile ok", graph.compile().ok);
  const Blunder::FrameGraphExecuteResult before_alloc = runExecute(graph);
  expect_true("import-buffer notallocated",
              !before_alloc.ok &&
                  before_alloc.reason ==
                      Blunder::FrameGraphExecuteReason::NotAllocated);
  expect_true("import-buffer allocate", allocateOk(graph));
  expect_true("import-buffer plan", planOk(graph));
  expect_true("import-buffer execute", runExecute(graph).ok);
  expect_true("import-buffer stays external",
              graph.resourceKind(buf) ==
                  Blunder::FrameGraphResourceKind::External);
}

void testUnusedNullImportFails() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  Blunder::rhi::IGpuTexture* none = nullptr;
  const Blunder::FrameGraphHandle unused =
      builder.importExternal(legalColorDesc(), none, "unused");
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);
  int runs = 0;
  builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });

  expect_true("null-import resolved null",
              graph.resolvedTexture(unused) == nullptr);
  const Blunder::FrameGraphCompileResult compiled = graph.compile();
  expect_true("null-import not ok", !compiled.ok);
  expect_true("null-import reason",
              compiled.reason == Blunder::FrameGraphCompileReason::InvalidImport);
  expect_true("null-import empty live", graph.livePasses().empty());
  const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
  expect_true("null-import execute not ok", !executed.ok);
  expect_true("null-import execute notcompiled",
              executed.reason == Blunder::FrameGraphExecuteReason::NotCompiled);
  expect_true("null-import no callback", runs == 0);
}

void testUnusedNullBufferImportFails() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  Blunder::rhi::IGpuBuffer* none = nullptr;
  const Blunder::FrameGraphHandle unused =
      builder.importExternal(legalBufferDesc(256), none, "unused");
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  expect_true("null-buffer-import resolved null",
              graph.resolvedBuffer(unused) == nullptr);
  const Blunder::FrameGraphCompileResult compiled = graph.compile();
  expect_true("null-buffer-import not ok", !compiled.ok);
  expect_true("null-buffer-import reason",
              compiled.reason == Blunder::FrameGraphCompileReason::InvalidImport);
  expect_true("null-buffer-import empty live", graph.livePasses().empty());
}

void testImportedIllegalDescFails() {
  DummyGpuTexture dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  builder.importExternal(Blunder::FrameGraphResourceDesc{}, &dummy, "bad");
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("imported-illegal-desc",
              !result.ok &&
                  result.reason == Blunder::FrameGraphCompileReason::InvalidDesc &&
                  graph.livePasses().empty());
}

void testLateNullImportDirtiesExecute() {
  DummyGpuTexture dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &dummy, "viewport");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);
  int runs = 0;
  builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });

  expect_true("late-import compile", graph.compile().ok);
  expect_true("late-import allocate", allocateOk(graph));
  expect_true("late-import plan", planOk(graph));
  expect_true("late-import execute", runExecute(graph).ok);
  Blunder::rhi::IGpuTexture* none = nullptr;
  builder.importExternal(legalColorDesc(), none, "late-null");
  const Blunder::FrameGraphExecuteResult dirty = runExecute(graph);
  expect_true("late-null-import dirty",
              !dirty.ok &&
                  dirty.reason == Blunder::FrameGraphExecuteReason::NotCompiled &&
                  runs == 1);
}

void testLiveExternalClearThenForward() {
  DummyGpuTexture dummy;
  DummyGpuTexture unused_dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &dummy, "viewport");
  const Blunder::FrameGraphHandle unused =
      builder.importExternal(legalColorDesc(), &unused_dummy, "unused");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  int next = 0;
  int order[2] = {0, 0};
  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder&) {
    expect_true("clear resolves", graph.resolvedTexture(viewport) == &dummy);
    order[next++] = 1;
  });
  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) {
    expect_true("forward resolves", graph.resolvedTexture(viewport) == &dummy);
    order[next++] = 2;
  });

  expect_true("live-external compile", graph.compile().ok);
  expect_true("live-external order",
              liveIndex(graph, clear) == 0 && liveIndex(graph, forward) == 1);
  expect_true("live-external unused dce", !graph.isResourceLive(unused));
  expect_true("live-external allocate", allocateOk(graph));
  expect_true("live-external plan", planOk(graph));
  expect_true("live-external execute", runExecute(graph).ok);
  expect_true("live-external ran", next == 2 && order[0] == 1 && order[1] == 2);
  expect_true("live-external kept", graph.resolvedTexture(viewport) == &dummy);
}

void testInvalidPassBeatsInvalidImport() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphPassHandle bad{99};
  builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                             Blunder::FrameGraphResourceDesc{}, "illegal");
  Blunder::rhi::IGpuTexture* none = nullptr;
  builder.importExternal(legalColorDesc(), none, "null");
  builder.write(bad, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("pass-beats-import not ok", !result.ok);
  expect_true("pass-beats-import reason",
              result.reason == Blunder::FrameGraphCompileReason::InvalidPass);
  expect_true("pass-beats-import empty live", graph.livePasses().empty());
}

void testInvalidDescBeatsInvalidImport() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                             Blunder::FrameGraphResourceDesc{}, "illegal");
  Blunder::rhi::IGpuTexture* none = nullptr;
  builder.importExternal(legalColorDesc(), none, "null");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("desc-beats-import not ok", !result.ok);
  expect_true("desc-beats-import reason",
              result.reason == Blunder::FrameGraphCompileReason::InvalidDesc);
  expect_true("desc-beats-import empty live", graph.livePasses().empty());
}

void testInvalidImportBeatsDanglingAccess() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  Blunder::rhi::IGpuTexture* none = nullptr;
  builder.importExternal(legalColorDesc(), none, "null");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, Blunder::FrameGraphHandle{99},
                Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  const Blunder::FrameGraphCompileResult result = graph.compile();
  expect_true("import-beats-dangling not ok", !result.ok);
  expect_true("import-beats-dangling reason",
              result.reason == Blunder::FrameGraphCompileReason::InvalidImport);
  expect_true("import-beats-dangling empty live", graph.livePasses().empty());
}

void testResolveMissAndDceKeepsPointer() {
  DummyGpuTexture dummy;
  DummyGpuBuffer dummy_buf;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphHandle unused =
      builder.importExternal(legalColorDesc(), &dummy, "unused");
  const Blunder::FrameGraphHandle unused_buf =
      builder.importExternal(legalBufferDesc(256), &dummy_buf, "unused_buf");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  const Blunder::FrameGraphHandle bloom =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "bloom");
  const Blunder::FrameGraphPassHandle post = builder.addPass("bloom");
  builder.write(post, bloom, Blunder::FrameGraphUsage::ColorAttachment);

  int order[4] = {0, 0, 0, 0};
  int next = 0;
  int bloom_runs = 0;
  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder&) { order[next++] = 1; });
  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) { order[next++] = 2; });
  builder.setExecute(post, [&](Blunder::IFrameGraphRecorder&) { ++bloom_runs; });

  expect_true("miss never-created texture",
              graph.resolvedTexture(Blunder::FrameGraphHandle{99}) == nullptr);
  expect_true("miss never-created buffer",
              graph.resolvedBuffer(Blunder::FrameGraphHandle{99}) == nullptr);
  expect_true("miss transient texture", graph.resolvedTexture(color) == nullptr);
  expect_true("miss texture as buffer", graph.resolvedBuffer(unused) == nullptr);
  expect_true("miss buffer as texture",
              graph.resolvedTexture(unused_buf) == nullptr);
  expect_true("miss empty handle",
              graph.resolvedTexture(Blunder::FrameGraphHandle{}) == nullptr);

  const Blunder::FrameGraphCompileResult compiled = graph.compile();
  expect_true("resolve-dce compile ok", compiled.ok);
  expect_true("dce unused external not live", !graph.isResourceLive(unused));
  expect_true("dce unused pointer kept", graph.resolvedTexture(unused) == &dummy);
  expect_true("dce unused buffer pointer kept",
              graph.resolvedBuffer(unused_buf) == &dummy_buf);
  expect_true("resolve-dce allocate ok", allocateOk(graph));
  expect_true("resolve-dce live texture",
              graph.resolvedTexture(color) != nullptr);
  expect_true("resolve-dce plan ok", planOk(graph));
  const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
  expect_true("resolve-dce execute ok", executed.ok);
  expect_true("resolve-dce live order ran",
              next == 2 && order[0] == 1 && order[1] == 2);
  expect_true("resolve-dce culled never ran", bloom_runs == 0);
  expect_true("miss dummy buffer never imported as texture",
              graph.resolvedBuffer(color) == nullptr);
}

void testLiveTransientTextureAllocate() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  DummyAllocator allocator;
  expect_true("live-tex compile", graph.compile().ok);
  expect_true("live-tex unresolved before allocate",
              graph.resolvedTexture(color) == nullptr);
  const Blunder::FrameGraphAllocateResult allocated = graph.allocate(allocator);
  expect_true("live-tex allocate ok",
              allocated.ok &&
                  allocated.reason == Blunder::FrameGraphAllocateReason::Ok);
  expect_true("live-tex one create", allocator.texture_creates == 1);
  expect_true("live-tex desc forwarded",
              descEqual(allocator.last_texture_desc, legalColorDesc()));
  expect_true("live-tex resolve", graph.resolvedTexture(color) != nullptr);
  expect_true("live-tex stays transient",
              graph.resourceKind(color) ==
                  Blunder::FrameGraphResourceKind::Transient);
}

void testLiveTransientBufferAllocate() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle buf =
      builder.createTransient(Blunder::FrameGraphResourceShape::Buffer,
                              legalBufferDesc(256), "buf");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, buf, Blunder::FrameGraphUsage::Storage);
  builder.markSink(sink);

  DummyAllocator allocator;
  expect_true("live-buf compile", graph.compile().ok);
  expect_true("live-buf unresolved before allocate",
              graph.resolvedBuffer(buf) == nullptr);
  expect_true("live-buf allocate", graph.allocate(allocator).ok);
  expect_true("live-buf one create", allocator.buffer_creates == 1);
  expect_true("live-buf desc forwarded",
              allocator.last_buffer_desc.size == 256);
  expect_true("live-buf resolve", graph.resolvedBuffer(buf) != nullptr);
  expect_true("live-buf size 256", graph.resourceDesc(buf).size == 256);
}

void testAllocateNotCompiledAndNotAllocatedAndAllocFailed() {
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "color");
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(sink);
    DummyAllocator allocator;
    const Blunder::FrameGraphAllocateResult allocated = graph.allocate(allocator);
    expect_true("alloc-before-compile not ok", !allocated.ok);
    expect_true("alloc-before-compile notcompiled",
                allocated.reason ==
                    Blunder::FrameGraphAllocateReason::NotCompiled);
    expect_true("alloc-before-compile no create",
                allocator.texture_creates == 0 && allocator.buffer_creates == 0);
  }
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "color");
    const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
    builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
    DummyAllocator allocator;
    expect_true("alloc-after-fail nosink", !graph.compile().ok);
    const Blunder::FrameGraphAllocateResult allocated = graph.allocate(allocator);
    expect_true("alloc-after-fail notcompiled",
                !allocated.ok &&
                    allocated.reason ==
                        Blunder::FrameGraphAllocateReason::NotCompiled);
    expect_true("alloc-after-fail no create", allocator.texture_creates == 0);
  }
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "color");
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(sink);
    int runs = 0;
    builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });
    expect_true("notalloc compile", graph.compile().ok);
    const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
    expect_true("notalloc execute",
                !executed.ok &&
                    executed.reason ==
                        Blunder::FrameGraphExecuteReason::NotAllocated);
    expect_true("notalloc no callback", runs == 0);
  }
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle a =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "a");
    const Blunder::FrameGraphHandle b =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "b");
    const Blunder::FrameGraphPassHandle sink_a = builder.addPass("sink-a");
    builder.write(sink_a, a, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(sink_a);
    const Blunder::FrameGraphPassHandle sink_b = builder.addPass("sink-b");
    builder.write(sink_b, b, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(sink_b);
    int runs = 0;
    builder.setExecute(sink_a, [&](Blunder::IFrameGraphRecorder&) { ++runs; });
    builder.setExecute(sink_b, [&](Blunder::IFrameGraphRecorder&) { ++runs; });
    DummyAllocator allocator;
    allocator.fail_texture_at = 2;
    expect_true("allocfail compile", graph.compile().ok);
    const Blunder::FrameGraphAllocateResult allocated = graph.allocate(allocator);
    expect_true("allocfail not ok", !allocated.ok);
    expect_true("allocfail reason",
                allocated.reason == Blunder::FrameGraphAllocateReason::AllocFailed);
    expect_true("allocfail two creates", allocator.texture_creates == 2);
    expect_true("allocfail both null",
                graph.resolvedTexture(a) == nullptr &&
                    graph.resolvedTexture(b) == nullptr);
    const Blunder::FrameGraphExecuteResult executed = runExecute(graph);
    expect_true("allocfail execute notallocated",
                !executed.ok &&
                    executed.reason ==
                        Blunder::FrameGraphExecuteReason::NotAllocated &&
                    runs == 0);
  }
}

void testDceTransientNotCreatedExternalUntouched() {
  DummyGpuTexture dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle bloom =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "bloom");
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &dummy, "viewport");
  const Blunder::FrameGraphPassHandle post = builder.addPass("bloom");
  builder.write(post, bloom, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.write(sink, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  DummyAllocator allocator;
  expect_true("dce-alloc compile", graph.compile().ok);
  expect_true("dce-alloc bloom dead", !graph.isResourceLive(bloom));
  expect_true("dce-alloc color live", graph.isResourceLive(color));
  expect_true("dce-alloc allocate", graph.allocate(allocator).ok);
  expect_true("dce-alloc one texture create", allocator.texture_creates == 1);
  expect_true("dce-alloc no buffer create", allocator.buffer_creates == 0);
  expect_true("dce-alloc bloom null", graph.resolvedTexture(bloom) == nullptr);
  expect_true("dce-alloc color owned", graph.resolvedTexture(color) != nullptr);
  expect_true("dce-alloc external kept",
              graph.resolvedTexture(viewport) == &dummy);
}

void testStickyAllocateAndSetupDirtyClearForward() {
  DummyGpuTexture dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &dummy, "viewport");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.write(forward, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  int order[4] = {0, 0, 0, 0};
  int next = 0;
  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder&) { order[next++] = 1; });
  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) { order[next++] = 2; });

  DummyAllocator allocator;
  expect_true("sticky compile", graph.compile().ok);
  expect_true("sticky first allocate", graph.allocate(allocator).ok);
  expect_true("sticky first create", allocator.texture_creates == 1);
  Blunder::rhi::IGpuTexture* first = graph.resolvedTexture(color);
  expect_true("sticky first pointer", first != nullptr);
  expect_true("sticky second allocate", graph.allocate(allocator).ok);
  expect_true("sticky create unchanged", allocator.texture_creates == 1);
  expect_true("sticky same pointer", graph.resolvedTexture(color) == first);
  expect_true("sticky external kept",
              graph.resolvedTexture(viewport) == &dummy);

  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder&) { order[next++] = 1; });
  expect_true("sticky-dirty transient null",
              graph.resolvedTexture(color) == nullptr);
  expect_true("sticky-dirty external kept",
              graph.resolvedTexture(viewport) == &dummy);
  DummyAllocator after_dirty;
  const Blunder::FrameGraphAllocateResult dirty_alloc =
      graph.allocate(after_dirty);
  expect_true("sticky-dirty allocate notcompiled",
              !dirty_alloc.ok &&
                  dirty_alloc.reason ==
                      Blunder::FrameGraphAllocateReason::NotCompiled &&
                  after_dirty.texture_creates == 0 &&
                  after_dirty.buffer_creates == 0);
  const Blunder::FrameGraphExecuteResult dirty = runExecute(graph);
  expect_true("sticky-dirty execute notcompiled",
              !dirty.ok &&
                  dirty.reason == Blunder::FrameGraphExecuteReason::NotCompiled &&
                  next == 0);

  expect_true("sticky recompile", graph.compile().ok);
  DummyAllocator realloc;
  expect_true("sticky realloc", graph.allocate(realloc).ok);
  expect_true("sticky realloc create", realloc.texture_creates == 1);
  expect_true("sticky realloc resolve",
              graph.resolvedTexture(color) != nullptr);
  expect_true("sticky plan", planOk(graph));
  expect_true("sticky execute", runExecute(graph).ok);
  expect_true("sticky clear then forward",
              next == 2 && order[0] == 1 && order[1] == 2);
}

void testTwoLiveTransientsAllocate() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle a =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "a");
  const Blunder::FrameGraphHandle b =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "b");
  const Blunder::FrameGraphPassHandle sink_a = builder.addPass("sink-a");
  builder.write(sink_a, a, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink_a);
  const Blunder::FrameGraphPassHandle sink_b = builder.addPass("sink-b");
  builder.write(sink_b, b, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink_b);
  DummyAllocator allocator;
  expect_true("two-live compile", graph.compile().ok);
  expect_true("two-live allocate", graph.allocate(allocator).ok);
  expect_true("two-live creates", allocator.texture_creates == 2);
  expect_true("two-live distinct",
              graph.resolvedTexture(a) != nullptr &&
                  graph.resolvedTexture(b) != nullptr &&
                  graph.resolvedTexture(a) != graph.resolvedTexture(b));
}

void testAllocFailedBufferRollback() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle a =
      builder.createTransient(Blunder::FrameGraphResourceShape::Buffer,
                              legalBufferDesc(256), "a");
  const Blunder::FrameGraphHandle b =
      builder.createTransient(Blunder::FrameGraphResourceShape::Buffer,
                              legalBufferDesc(256), "b");
  const Blunder::FrameGraphPassHandle sink_a = builder.addPass("sa");
  builder.write(sink_a, a, Blunder::FrameGraphUsage::Storage);
  builder.markSink(sink_a);
  const Blunder::FrameGraphPassHandle sink_b = builder.addPass("sb");
  builder.write(sink_b, b, Blunder::FrameGraphUsage::Storage);
  builder.markSink(sink_b);
  DummyAllocator allocator;
  allocator.fail_buffer_at = 2;
  expect_true("buf-allocfail compile", graph.compile().ok);
  const Blunder::FrameGraphAllocateResult allocated = graph.allocate(allocator);
  expect_true("buf-allocfail reason",
              !allocated.ok &&
                  allocated.reason ==
                      Blunder::FrameGraphAllocateReason::AllocFailed);
  expect_true("buf-allocfail both null",
              graph.resolvedBuffer(a) == nullptr &&
                  graph.resolvedBuffer(b) == nullptr);
  expect_true("buf-allocfail execute",
              runExecute(graph).reason ==
                  Blunder::FrameGraphExecuteReason::NotAllocated);
}

bool stateWriteColor(const Blunder::FrameGraphResourceState& state) {
  return !state.undefined &&
         state.access == Blunder::FrameGraphAccessKind::Write &&
         state.usage == Blunder::FrameGraphUsage::ColorAttachment;
}

bool stateReadSampled(const Blunder::FrameGraphResourceState& state) {
  return !state.undefined &&
         state.access == Blunder::FrameGraphAccessKind::Read &&
         state.usage == Blunder::FrameGraphUsage::Sampled;
}

bool stateWriteStorage(const Blunder::FrameGraphResourceState& state) {
  return !state.undefined &&
         state.access == Blunder::FrameGraphAccessKind::Write &&
         state.usage == Blunder::FrameGraphUsage::Storage;
}

bool stateReadStorage(const Blunder::FrameGraphResourceState& state) {
  return !state.undefined &&
         state.access == Blunder::FrameGraphAccessKind::Read &&
         state.usage == Blunder::FrameGraphUsage::Storage;
}

bool barrierEqual(const Blunder::FrameGraphBarrier& a,
                  const Blunder::FrameGraphBarrier& b) {
  return a.resource.index == b.resource.index &&
         a.from.undefined == b.from.undefined && a.from.access == b.from.access &&
         a.from.usage == b.from.usage && a.to.undefined == b.to.undefined &&
         a.to.access == b.to.access && a.to.usage == b.to.usage &&
         a.after.index == b.after.index && a.before.index == b.before.index &&
         a.aliasing == b.aliasing &&
         a.aliasing_src_stages == b.aliasing_src_stages &&
         a.aliasing_src_access == b.aliasing_src_access;
}

void testClearForwardColorWawPlan() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);

  expect_true("waw compile", graph.compile().ok);
  expect_true("waw barriers empty before plan", graph.barriers().empty());
  const Blunder::FrameGraphPlanBarriersResult planned = graph.planBarriers();
  expect_true("waw plan ok",
              planned.ok &&
                  planned.reason == Blunder::FrameGraphPlanBarriersReason::Ok);

  bool found_waw = false;
  int first_use_at = -1;
  int waw_at = -1;
  const std::vector<Blunder::FrameGraphBarrier>& rows = graph.barriers();
  for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
    const Blunder::FrameGraphBarrier& row = rows[static_cast<std::size_t>(i)];
    if (row.resource.index != color.index) {
      continue;
    }
    if (row.from.undefined && stateWriteColor(row.to) && !row.after.valid() &&
        row.before.index == clear.index) {
      first_use_at = i;
    }
    if (stateWriteColor(row.from) && stateWriteColor(row.to) &&
        row.after.index == clear.index && row.before.index == forward.index) {
      found_waw = true;
      waw_at = i;
    }
  }
  expect_true("waw row present", found_waw);
  expect_true("waw sort first-use then WAW",
              first_use_at >= 0 && waw_at >= 0 && first_use_at < waw_at);
}

void testTransientFirstUseExternalNoUndefinedDceSilent() {
  DummyGpuTexture dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphHandle dead =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "dead");
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &dummy, "viewport");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.write(forward, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  const Blunder::FrameGraphPassHandle bloom = builder.addPass("bloom");
  builder.write(bloom, dead, Blunder::FrameGraphUsage::ColorAttachment);

  expect_true("first-use compile", graph.compile().ok);
  expect_true("first-use plan", graph.planBarriers().ok);
  expect_true("first-use dead not live", !graph.isResourceLive(dead));

  bool found_first = false;
  bool external_undefined = false;
  bool dead_row = false;
  for (const Blunder::FrameGraphBarrier& row : graph.barriers()) {
    if (row.resource.index == color.index && row.from.undefined &&
        stateWriteColor(row.to) && !row.after.valid() &&
        row.before.index == clear.index) {
      found_first = true;
    }
    if (row.resource.index == viewport.index && row.from.undefined) {
      external_undefined = true;
    }
    if (row.resource.index == dead.index) {
      dead_row = true;
    }
  }
  expect_true("first-use undefined row", found_first);
  expect_true("external no undefined row", !external_undefined);
  expect_true("dce transient no rows", !dead_row);
}

void testColorThenSampledRawSkipReadRead() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle reader_a = builder.addPass("read-a");
  builder.read(reader_a, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(reader_a);
  const Blunder::FrameGraphPassHandle reader_b = builder.addPass("read-b");
  builder.read(reader_b, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(reader_b);

  expect_true("raw compile", graph.compile().ok);
  expect_true("raw live writer then readers",
              liveIndex(graph, writer) == 0 && liveIndex(graph, reader_a) >= 0 &&
                  liveIndex(graph, reader_b) >= 0 &&
                  liveIndex(graph, writer) < liveIndex(graph, reader_a) &&
                  liveIndex(graph, writer) < liveIndex(graph, reader_b));
  expect_true("raw plan", graph.planBarriers().ok);

  const int a_live = liveIndex(graph, reader_a);
  const int b_live = liveIndex(graph, reader_b);
  const Blunder::FrameGraphPassHandle first_reader =
      a_live < b_live ? reader_a : reader_b;
  const Blunder::FrameGraphPassHandle second_reader =
      a_live < b_live ? reader_b : reader_a;

  bool found_raw = false;
  bool found_read_read = false;
  for (const Blunder::FrameGraphBarrier& row : graph.barriers()) {
    if (row.resource.index != color.index) {
      continue;
    }
    if (stateWriteColor(row.from) && stateReadSampled(row.to) &&
        row.after.index == writer.index &&
        row.before.index == first_reader.index) {
      found_raw = true;
    }
    if (stateReadSampled(row.from) && stateReadSampled(row.to) &&
        row.after.index == first_reader.index &&
        row.before.index == second_reader.index) {
      found_read_read = true;
    }
  }
  expect_true("raw color to sampled", found_raw);
  expect_true("no sampled read-read", !found_read_read);
}

void testTransientBufferStorageRaw() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle buf =
      builder.createTransient(Blunder::FrameGraphResourceShape::Buffer,
                              legalBufferDesc(256), "buf");
  const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
  builder.write(writer, buf, Blunder::FrameGraphUsage::Storage);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.read(sink, buf, Blunder::FrameGraphUsage::Storage);
  builder.markSink(sink);

  expect_true("buf-raw compile", graph.compile().ok);
  expect_true("buf-raw plan", graph.planBarriers().ok);
  expect_true("buf-raw desc size", graph.resourceDesc(buf).size == 256);

  bool found_raw = false;
  for (const Blunder::FrameGraphBarrier& row : graph.barriers()) {
    if (row.resource.index == buf.index && stateWriteStorage(row.from) &&
        stateReadStorage(row.to) && row.after.index == writer.index &&
        row.before.index == sink.index) {
      found_raw = true;
    }
  }
  expect_true("buf-raw storage row", found_raw);
}

void testSamePassLeavingIsLastAccess() {
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle pingpong = builder.addPass("pingpong");
  builder.write(pingpong, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(pingpong, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  expect_true("same-pass compile", graph.compile().ok);
  expect_true("same-pass plan", graph.planBarriers().ok);

  bool found_intra = false;
  bool found_leave_read = false;
  bool found_leave_write = false;
  for (const Blunder::FrameGraphBarrier& row : graph.barriers()) {
    if (row.resource.index != color.index) {
      continue;
    }
    if (row.after.index == pingpong.index && row.before.index == pingpong.index) {
      found_intra = true;
    }
    if (stateReadSampled(row.from) && stateWriteColor(row.to) &&
        row.after.index == pingpong.index && row.before.index == sink.index) {
      found_leave_read = true;
    }
    if (stateWriteColor(row.from) && stateWriteColor(row.to) &&
        row.after.index == pingpong.index && row.before.index == sink.index) {
      found_leave_write = true;
    }
  }
  expect_true("same-pass no intra row", !found_intra);
  expect_true("same-pass leave is last Read", found_leave_read);
  expect_true("same-pass leave is not first Write", !found_leave_write);
}

void testEmptyPlanExternalSinkOk() {
  DummyGpuTexture dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &dummy, "viewport");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("forward");
  builder.write(sink, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);

  expect_true("empty-plan compile", graph.compile().ok);
  const Blunder::FrameGraphPlanBarriersResult planned = graph.planBarriers();
  expect_true("empty-plan ok",
              planned.ok &&
                  planned.reason == Blunder::FrameGraphPlanBarriersReason::Ok);
  expect_true("empty-plan empty list", graph.barriers().empty());
}

void testPlanBarriersNotCompiledStickyExecuteWithoutPlan() {
  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "color");
    const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
    builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
    const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
    builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(forward);
    const Blunder::FrameGraphPlanBarriersResult planned = graph.planBarriers();
    expect_true("plan valid graph not compiled",
                !planned.ok &&
                    planned.reason ==
                        Blunder::FrameGraphPlanBarriersReason::NotCompiled);
    expect_true("plan valid graph empty", graph.barriers().empty());
    expect_true("plan valid graph live empty", graph.livePasses().empty());
  }

  {
    Blunder::FrameGraph graph;
    const Blunder::FrameGraphPlanBarriersResult planned = graph.planBarriers();
    expect_true("plan never compiled",
                !planned.ok &&
                    planned.reason ==
                        Blunder::FrameGraphPlanBarriersReason::NotCompiled);
    expect_true("plan never compiled empty", graph.barriers().empty());
  }

  {
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    Blunder::FrameGraphResourceDesc bad;
    builder.createTransient(Blunder::FrameGraphResourceShape::Texture, bad,
                            "bad");
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.markSink(sink);
    expect_true("plan after invaliddesc compile",
                graph.compile().reason ==
                    Blunder::FrameGraphCompileReason::InvalidDesc);
    const Blunder::FrameGraphPlanBarriersResult planned = graph.planBarriers();
    expect_true("plan after fail notcompiled",
                !planned.ok &&
                    planned.reason ==
                        Blunder::FrameGraphPlanBarriersReason::NotCompiled);
    expect_true("plan after fail empty", graph.barriers().empty());
  }

  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  int ran = 0;
  builder.setExecute(clear, [&ran](Blunder::IFrameGraphRecorder&) { ++ran; });
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  builder.setExecute(forward, [&ran](Blunder::IFrameGraphRecorder&) { ++ran; });

  expect_true("sticky compile", graph.compile().ok);
  expect_true("sticky allocate", allocateOk(graph));
  DummyRecorder no_plan;
  const Blunder::FrameGraphExecuteResult without_plan = graph.execute(no_plan);
  expect_true("execute without plan not ok", !without_plan.ok);
  expect_true("execute without plan NotPlanned",
              without_plan.reason ==
                  Blunder::FrameGraphExecuteReason::NotPlanned);
  expect_true("execute without plan empty dummy", no_plan.barriers.empty());
  expect_true("execute without plan no callback", ran == 0);

  const Blunder::FrameGraphPlanBarriersResult first = graph.planBarriers();
  expect_true("sticky first plan", first.ok);
  const std::vector<Blunder::FrameGraphBarrier> snapshot = graph.barriers();
  expect_true("sticky snapshot nonempty", !snapshot.empty());
  const Blunder::FrameGraphPlanBarriersResult second = graph.planBarriers();
  expect_true("sticky second plan", second.ok);
  expect_true("sticky same size", graph.barriers().size() == snapshot.size());
  bool same = graph.barriers().size() == snapshot.size();
  for (std::size_t i = 0; i < snapshot.size(); ++i) {
    if (!barrierEqual(graph.barriers()[i], snapshot[i])) {
      same = false;
    }
  }
  expect_true("sticky list unchanged", same);

  expect_true("sticky recompile", graph.compile().ok);
  expect_true("sticky recompile size", graph.barriers().size() == snapshot.size());
  bool after_recompile = graph.barriers().size() == snapshot.size();
  for (std::size_t i = 0; i < snapshot.size(); ++i) {
    if (!barrierEqual(graph.barriers()[i], snapshot[i])) {
      after_recompile = false;
    }
  }
  expect_true("sticky recompile list unchanged", after_recompile);
  expect_true("sticky recompile plan", graph.planBarriers().ok);

  builder.setExecute(forward, [&ran](Blunder::IFrameGraphRecorder&) { ran += 10; });
  expect_true("setup clears barriers", graph.barriers().empty());
  expect_true("setup plan notcompiled",
              graph.planBarriers().reason ==
                  Blunder::FrameGraphPlanBarriersReason::NotCompiled);
  expect_true("setup recompile", graph.compile().ok);
  expect_true("setup reallocate", allocateOk(graph));
  expect_true("setup replan", graph.planBarriers().ok);
  expect_true("setup restored size",
              graph.barriers().size() == snapshot.size());
  bool restored = graph.barriers().size() == snapshot.size();
  for (std::size_t i = 0; i < snapshot.size(); ++i) {
    if (i >= graph.barriers().size() ||
        !barrierEqual(graph.barriers()[i], snapshot[i])) {
      restored = false;
    }
  }
  expect_true("setup restored table", restored);
}

bool isFirstUseWriteColor(const Blunder::FrameGraphBarrier& row,
                          Blunder::FrameGraphHandle color,
                          Blunder::FrameGraphPassHandle clear) {
  return row.resource.index == color.index && row.from.undefined &&
         stateWriteColor(row.to) && !row.after.valid() &&
         row.before.index == clear.index;
}

bool isWawWriteColor(const Blunder::FrameGraphBarrier& row,
                     Blunder::FrameGraphHandle color,
                     Blunder::FrameGraphPassHandle clear,
                     Blunder::FrameGraphPassHandle forward) {
  return row.resource.index == color.index && stateWriteColor(row.from) &&
         stateWriteColor(row.to) && row.after.index == clear.index &&
         row.before.index == forward.index;
}

void testClearForwardExecuteRecordsFirstUseThenWaw() {
  DummyRecorder dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder& rec) {
    expect_true("exec-waw clear same recorder", &rec == &dummy);
    dummy.noteCallback(1);
  });
  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder& rec) {
    expect_true("exec-waw forward same recorder", &rec == &dummy);
    dummy.noteCallback(2);
  });

  expect_true("exec-waw compile", graph.compile().ok);
  expect_true("exec-waw allocate", allocateOk(graph));
  expect_true("exec-waw plan", planOk(graph));
  expect_true("exec-waw execute", graph.execute(dummy).ok);
  expect_true("exec-waw four events", dummy.events.size() == 4);
  expect_true("exec-waw first-use then clear",
              dummy.events.size() >= 4 &&
                  dummy.events[0].kind == DummyRecorder::Barrier &&
                  isFirstUseWriteColor(dummy.events[0].barrier, color, clear) &&
                  dummy.events[1].kind == DummyRecorder::Callback &&
                  dummy.events[1].callback_id == 1);
  expect_true("exec-waw waw then forward",
              dummy.events.size() >= 4 &&
                  dummy.events[2].kind == DummyRecorder::Barrier &&
                  isWawWriteColor(dummy.events[2].barrier, color, clear,
                                  forward) &&
                  dummy.events[3].kind == DummyRecorder::Callback &&
                  dummy.events[3].callback_id == 2);
}

void testEmptyPlanExternalExecute() {
  DummyGpuTexture tex;
  DummyRecorder dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle viewport =
      builder.importExternal(legalColorDesc(), &tex, "viewport");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, viewport, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);
  int runs = 0;
  builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });

  expect_true("empty-exec compile", graph.compile().ok);
  expect_true("empty-exec allocate", allocateOk(graph));
  expect_true("empty-exec plan", planOk(graph));
  expect_true("empty-exec plan empty", graph.barriers().empty());
  expect_true("empty-exec execute", graph.execute(dummy).ok);
  expect_true("empty-exec zero barrier", dummy.barriers.empty());
  expect_true("empty-exec sink ran", runs == 1);
}

void testExecuteRawBeforeReaderSkipReadReadAndBuffer() {
  {
    DummyRecorder dummy;
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "color");
    const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
    builder.write(writer, color, Blunder::FrameGraphUsage::ColorAttachment);
    const Blunder::FrameGraphPassHandle reader_a = builder.addPass("read-a");
    builder.read(reader_a, color, Blunder::FrameGraphUsage::Sampled);
    builder.markSink(reader_a);
    const Blunder::FrameGraphPassHandle reader_b = builder.addPass("read-b");
    builder.read(reader_b, color, Blunder::FrameGraphUsage::Sampled);
    builder.markSink(reader_b);
    builder.setExecute(writer, [&](Blunder::IFrameGraphRecorder&) {
      dummy.noteCallback(1);
    });
    builder.setExecute(reader_a, [&](Blunder::IFrameGraphRecorder&) {
      dummy.noteCallback(2);
    });
    builder.setExecute(reader_b, [&](Blunder::IFrameGraphRecorder&) {
      dummy.noteCallback(3);
    });

    expect_true("exec-raw compile", graph.compile().ok);
    expect_true("exec-raw allocate", allocateOk(graph));
    expect_true("exec-raw plan", planOk(graph));
    expect_true("exec-raw execute", graph.execute(dummy).ok);

    bool raw_before_first_reader = false;
    bool barrier_between_readers = false;
    int last_callback = 0;
    for (const DummyRecorder::Event& event : dummy.events) {
      if (event.kind == DummyRecorder::Callback) {
        last_callback = event.callback_id;
        continue;
      }
      if (event.barrier.resource.index != color.index) {
        continue;
      }
      if (stateWriteColor(event.barrier.from) &&
          stateReadSampled(event.barrier.to) && last_callback == 1) {
        raw_before_first_reader = true;
      }
      if (stateReadSampled(event.barrier.from) &&
          stateReadSampled(event.barrier.to) &&
          (last_callback == 2 || last_callback == 3)) {
        barrier_between_readers = true;
      }
    }
    expect_true("exec-raw before first reader", raw_before_first_reader);
    expect_true("exec-raw no read-read", !barrier_between_readers);
  }
  {
    DummyRecorder dummy;
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle buf =
        builder.createTransient(Blunder::FrameGraphResourceShape::Buffer,
                                legalBufferDesc(256), "buf");
    const Blunder::FrameGraphPassHandle writer = builder.addPass("write");
    builder.write(writer, buf, Blunder::FrameGraphUsage::Storage);
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.read(sink, buf, Blunder::FrameGraphUsage::Storage);
    builder.markSink(sink);
    builder.setExecute(writer, [&](Blunder::IFrameGraphRecorder&) {
      dummy.noteCallback(1);
    });
    builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) {
      dummy.noteCallback(2);
    });
    expect_true("exec-buf compile", graph.compile().ok);
    expect_true("exec-buf allocate", allocateOk(graph));
    expect_true("exec-buf plan", planOk(graph));
    expect_true("exec-buf execute", graph.execute(dummy).ok);
    bool raw_before_reader = false;
    int last_callback = 0;
    for (const DummyRecorder::Event& event : dummy.events) {
      if (event.kind == DummyRecorder::Callback) {
        last_callback = event.callback_id;
        continue;
      }
      if (event.barrier.resource.index == buf.index &&
          stateWriteStorage(event.barrier.from) &&
          stateReadStorage(event.barrier.to) && last_callback == 1) {
        raw_before_reader = true;
      }
    }
    expect_true("exec-buf raw before reader", raw_before_reader);
  }
}

void testGpuExecuteFailurePriorityStickyDirty() {
  {
    DummyRecorder dummy;
    Blunder::FrameGraph graph;
    const Blunder::FrameGraphExecuteResult executed = graph.execute(dummy);
    expect_true("exec-never notcompiled",
                !executed.ok &&
                    executed.reason ==
                        Blunder::FrameGraphExecuteReason::NotCompiled);
    expect_true("exec-never empty dummy", dummy.barriers.empty());
  }
  {
    DummyRecorder dummy;
    Blunder::FrameGraph graph;
    Blunder::GraphBuilder builder(graph);
    const Blunder::FrameGraphHandle color =
        builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                                legalColorDesc(), "color");
    const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
    builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
    builder.markSink(sink);
    int runs = 0;
    builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });
    expect_true("exec-noalloc compile", graph.compile().ok);
    const Blunder::FrameGraphExecuteResult executed = graph.execute(dummy);
    expect_true("exec-noalloc NotAllocated",
                !executed.ok &&
                    executed.reason ==
                        Blunder::FrameGraphExecuteReason::NotAllocated);
    expect_true("exec-noalloc empty dummy", dummy.barriers.empty());
    expect_true("exec-noalloc no callback", runs == 0);
  }
  DummyRecorder first;
  DummyRecorder second;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder&) {});
  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) {});
  expect_true("exec-sticky compile", graph.compile().ok);
  expect_true("exec-sticky allocate", allocateOk(graph));
  expect_true("exec-sticky plan", planOk(graph));
  expect_true("exec-sticky first", graph.execute(first).ok);
  expect_true("exec-sticky second", graph.execute(second).ok);
  expect_true("exec-sticky same barrier count",
              first.barriers.size() == second.barriers.size());
  bool same = first.barriers.size() == second.barriers.size();
  for (std::size_t i = 0; i < first.barriers.size(); ++i) {
    if (i >= second.barriers.size() ||
        !barrierEqual(first.barriers[i], second.barriers[i])) {
      same = false;
    }
  }
  expect_true("exec-sticky same sequence", same);

  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) {});
  DummyRecorder dirty;
  const Blunder::FrameGraphExecuteResult after_setup = graph.execute(dirty);
  expect_true("exec-dirty notcompiled",
              !after_setup.ok &&
                  after_setup.reason ==
                      Blunder::FrameGraphExecuteReason::NotCompiled);
  expect_true("exec-dirty empty dummy", dirty.barriers.empty());
}

void testExecuteNotAllocatedBeatsNotPlanned() {
  DummyRecorder dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle sink = builder.addPass("sink");
  builder.write(sink, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(sink);
  int runs = 0;
  builder.setExecute(sink, [&](Blunder::IFrameGraphRecorder&) { ++runs; });
  expect_true("alloc-beats-plan compile", graph.compile().ok);
  expect_true("alloc-beats-plan plan", planOk(graph));
  const Blunder::FrameGraphExecuteResult executed = graph.execute(dummy);
  expect_true("alloc-beats-plan NotAllocated",
              !executed.ok &&
                  executed.reason ==
                      Blunder::FrameGraphExecuteReason::NotAllocated);
  expect_true("alloc-beats-plan empty dummy", dummy.events.empty());
  expect_true("alloc-beats-plan no callback", runs == 0);
}

void testExecuteSnapshotSurvivesInCallbackMutation() {
  DummyRecorder dummy;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.createTransient(Blunder::FrameGraphResourceShape::Texture,
                              legalColorDesc(), "color");
  const Blunder::FrameGraphPassHandle clear = builder.addPass("clear");
  builder.write(clear, color, Blunder::FrameGraphUsage::ColorAttachment);
  const Blunder::FrameGraphPassHandle forward = builder.addPass("forward");
  builder.write(forward, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.markSink(forward);
  int forward_runs = 0;
  builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) {
    ++forward_runs;
    dummy.noteCallback(2);
  });
  builder.setExecute(clear, [&](Blunder::IFrameGraphRecorder&) {
    dummy.noteCallback(1);
    builder.setExecute(forward, [&](Blunder::IFrameGraphRecorder&) {
      forward_runs += 100;
    });
  });
  expect_true("snap compile", graph.compile().ok);
  expect_true("snap allocate", allocateOk(graph));
  expect_true("snap plan", planOk(graph));
  expect_true("snap execute ok", graph.execute(dummy).ok);
  expect_true("snap forward ran once", forward_runs == 1);
  expect_true("snap callbacks still ordered",
              dummy.events.size() >= 2 &&
                  dummy.events[1].kind == DummyRecorder::Callback &&
                  dummy.events[1].callback_id == 1);
  bool saw_forward = false;
  for (const DummyRecorder::Event& event : dummy.events) {
    if (event.kind == DummyRecorder::Callback && event.callback_id == 2) {
      saw_forward = true;
    }
  }
  expect_true("snap forward callback from copy", saw_forward);
  DummyRecorder after;
  const Blunder::FrameGraphExecuteResult dirty = graph.execute(after);
  expect_true("snap next NotCompiled",
              !dirty.ok &&
                  dirty.reason == Blunder::FrameGraphExecuteReason::NotCompiled);
  expect_true("snap next empty dummy", after.events.empty());
}

void testOverlayHandshakeNoColorAttachmentBeforeOverlay() {
  DummyGpuTexture dummy;
  DummyRecorder rec;
  DummyAllocator allocator;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.importExternal(legalColorDesc(), &dummy, "viewport.color");
  const Blunder::FrameGraphPassHandle scene = builder.addPass("scene");
  builder.write(scene, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(scene, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle overlay = builder.addPass("overlay");
  builder.read(overlay, color, Blunder::FrameGraphUsage::Sampled);
  builder.write(overlay, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(overlay, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle copy = builder.addPass("copy");
  builder.read(copy, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(copy);
  builder.setExecute(scene, [&](Blunder::IFrameGraphRecorder&) {
    rec.noteCallback(1);
  });
  builder.setExecute(overlay, [&](Blunder::IFrameGraphRecorder&) {
    rec.noteCallback(2);
  });
  builder.setExecute(copy, [&](Blunder::IFrameGraphRecorder&) {
    rec.noteCallback(3);
  });
  expect_true("handshake compile", graph.compile().ok);
  expect_true("handshake allocate none",
              graph.allocate(allocator).ok && allocator.texture_creates == 0);
  expect_true("handshake plan", planOk(graph));
  expect_true("handshake execute", graph.execute(rec).ok);
  expect_true("handshake live scene overlay copy",
              graph.livePasses().size() == 3 &&
                  graph.livePasses()[0].index == scene.index &&
                  graph.livePasses()[1].index == overlay.index &&
                  graph.livePasses()[2].index == copy.index);
  bool saw_overlay = false;
  bool color_attachment_before_overlay = false;
  for (const DummyRecorder::Event& event : rec.events) {
    if (event.kind == DummyRecorder::Barrier &&
        event.barrier.before.index == overlay.index &&
        event.barrier.to.usage == Blunder::FrameGraphUsage::ColorAttachment) {
      color_attachment_before_overlay = true;
    }
    if (event.kind == DummyRecorder::Callback && event.callback_id == 2) {
      saw_overlay = true;
    }
  }
  expect_true("handshake overlay ran", saw_overlay);
  expect_true("handshake no ColorAttachment before overlay",
              !color_attachment_before_overlay);
}

void testOmittedOverlayNotLiveCopyIsSink() {
  DummyGpuTexture dummy;
  DummyAllocator allocator;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.importExternal(legalColorDesc(), &dummy, "viewport.color");
  const Blunder::FrameGraphPassHandle scene = builder.addPass("scene");
  builder.write(scene, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(scene, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle copy = builder.addPass("copy");
  builder.read(copy, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(copy);
  expect_true("omit compile", graph.compile().ok);
  expect_true("omit allocate none",
              graph.allocate(allocator).ok && allocator.texture_creates == 0);
  expect_true("omit live scene then copy",
              graph.livePasses().size() == 2 &&
                  graph.livePasses()[0].index == scene.index &&
                  graph.livePasses()[1].index == copy.index);
}

void testUnreachableOverlayCallbackDoesNotRun() {
  DummyGpuTexture dummy;
  DummyRecorder rec;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.importExternal(legalColorDesc(), &dummy, "viewport.color");
  const Blunder::FrameGraphPassHandle scene = builder.addPass("scene");
  builder.write(scene, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(scene, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle overlay = builder.addPass("overlay");
  const Blunder::FrameGraphPassHandle copy = builder.addPass("copy");
  builder.read(copy, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(copy);
  int overlay_runs = 0;
  builder.setExecute(overlay, [&](Blunder::IFrameGraphRecorder&) {
    ++overlay_runs;
    rec.noteCallback(99);
  });
  builder.setExecute(copy, [&](Blunder::IFrameGraphRecorder&) {
    rec.noteCallback(3);
  });
  expect_true("dce overlay compile", graph.compile().ok);
  expect_true("dce overlay allocate", allocateOk(graph));
  expect_true("dce overlay plan", planOk(graph));
  expect_true("dce overlay execute", graph.execute(rec).ok);
  expect_true("dce overlay not live", liveIndex(graph, overlay) == -1);
  expect_true("dce overlay callback skipped", overlay_runs == 0);
}

void testDeferredDepthHandshakeNoDepthAttachmentToSampledBeforeLighting() {
  DummyGpuTexture color_tex;
  DummyGpuTexture depth_tex;
  DummyGpuTexture shadow_tex;
  DummyRecorder rec;
  DummyAllocator allocator;
  Blunder::FrameGraph graph;
  Blunder::GraphBuilder builder(graph);
  const Blunder::FrameGraphHandle color =
      builder.importExternal(legalColorDesc(), &color_tex, "viewport.color");
  const Blunder::FrameGraphHandle depth =
      builder.importExternal(legalDepthDesc(), &depth_tex, "viewport.depth");
  const Blunder::FrameGraphHandle shadow =
      builder.importExternal(legalDepthDesc(), &shadow_tex, "shadow.map");
  const Blunder::FrameGraphPassHandle gbuffer = builder.addPass("viewport.gbuffer");
  builder.write(gbuffer, depth, Blunder::FrameGraphUsage::DepthAttachment);
  builder.read(gbuffer, depth, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle lighting =
      builder.addPass("viewport.lighting");
  builder.read(lighting, depth, Blunder::FrameGraphUsage::Sampled);
  builder.read(lighting, shadow, Blunder::FrameGraphUsage::Sampled);
  builder.write(lighting, color, Blunder::FrameGraphUsage::ColorAttachment);
  builder.read(lighting, color, Blunder::FrameGraphUsage::Sampled);
  const Blunder::FrameGraphPassHandle copy = builder.addPass("viewport.copy");
  builder.read(copy, color, Blunder::FrameGraphUsage::Sampled);
  builder.markSink(copy);
  builder.setExecute(gbuffer, [&](Blunder::IFrameGraphRecorder&) {
    rec.noteCallback(1);
  });
  builder.setExecute(lighting, [&](Blunder::IFrameGraphRecorder&) {
    rec.noteCallback(2);
  });
  builder.setExecute(copy, [&](Blunder::IFrameGraphRecorder&) {
    rec.noteCallback(3);
  });
  expect_true("deferred handshake compile", graph.compile().ok);
  expect_true("deferred handshake allocate none",
              graph.allocate(allocator).ok && allocator.texture_creates == 0);
  expect_true("deferred handshake plan", planOk(graph));
  expect_true("deferred handshake execute", graph.execute(rec).ok);
  expect_true("deferred live gbuffer lighting copy",
              graph.livePasses().size() == 3 &&
                  graph.livePasses()[0].index == gbuffer.index &&
                  graph.livePasses()[1].index == lighting.index &&
                  graph.livePasses()[2].index == copy.index);
  bool saw_lighting = false;
  bool depth_attachment_to_sampled_before_lighting = false;
  for (const DummyRecorder::Event& event : rec.events) {
    if (event.kind == DummyRecorder::Barrier &&
        event.barrier.before.index == lighting.index &&
        event.barrier.from.usage == Blunder::FrameGraphUsage::DepthAttachment &&
        event.barrier.to.usage == Blunder::FrameGraphUsage::Sampled) {
      depth_attachment_to_sampled_before_lighting = true;
    }
    if (event.kind == DummyRecorder::Callback && event.callback_id == 2) {
      saw_lighting = true;
    }
  }
  expect_true("deferred lighting ran", saw_lighting);
  expect_true("deferred no DepthAttachment to Sampled before lighting",
              !depth_attachment_to_sampled_before_lighting);
}

class TrackingGpuTexture final : public Blunder::rhi::IGpuTexture {
 public:
  explicit TrackingGpuTexture(int* live_count) : m_live_count(live_count) {
    ++(*m_live_count);
  }
  ~TrackingGpuTexture() override { --(*m_live_count); }

 private:
  int* m_live_count{nullptr};
};

class TrackingAllocator final : public Blunder::IFrameGraphAllocator {
 public:
  explicit TrackingAllocator(int* live_textures)
      : m_live_textures(live_textures) {}

  std::unique_ptr<Blunder::rhi::IGpuTexture> createTexture(
      const Blunder::FrameGraphResourceDesc&) override {
    ++texture_creates;
    return std::make_unique<TrackingGpuTexture>(m_live_textures);
  }

  std::unique_ptr<Blunder::rhi::IGpuBuffer> createBuffer(
      const Blunder::FrameGraphResourceDesc&) override {
    ++buffer_creates;
    return std::make_unique<DummyGpuBuffer>();
  }

  int texture_creates{0};
  int buffer_creates{0};

 private:
  int* m_live_textures{nullptr};
};

bool hasBarrier(const std::vector<Blunder::FrameGraphBarrier>& barriers,
                Blunder::FrameGraphHandle resource,
                Blunder::FrameGraphPassHandle before,
                Blunder::FrameGraphUsage from_usage,
                Blunder::FrameGraphUsage to_usage,
                const Blunder::FrameGraphBarrier** out = nullptr) {
  for (const Blunder::FrameGraphBarrier& b : barriers) {
    if (b.resource.index == resource.index &&
        b.before.index == before.index && b.from.usage == from_usage &&
        b.to.usage == to_usage) {
      if (out != nullptr) {
        *out = &b;
      }
      return true;
    }
  }
  return false;
}

class JsonValidator final {
 public:
  explicit JsonValidator(const std::string& input) : m_s(input) {}

  bool validate() {
    skipWs();
    if (!parseValue()) {
      return false;
    }
    skipWs();
    return m_pos == m_s.size();
  }

 private:
  void skipWs() {
    while (m_pos < m_s.size()) {
      const char c = m_s[m_pos];
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
        ++m_pos;
      } else {
        break;
      }
    }
  }

  bool consumeLiteral(const char* lit) {
    const size_t len = std::strlen(lit);
    if (m_s.size() - m_pos < len) {
      return false;
    }
    if (m_s.compare(m_pos, len, lit) != 0) {
      return false;
    }
    m_pos += len;
    return true;
  }

  bool parseHex4() {
    if (m_s.size() - m_pos < 4) {
      return false;
    }
    for (int i = 0; i < 4; ++i) {
      if (!std::isxdigit(static_cast<unsigned char>(m_s[m_pos + i]))) {
        return false;
      }
    }
    m_pos += 4;
    return true;
  }

  bool parseString() {
    if (m_pos >= m_s.size() || m_s[m_pos] != '"') {
      return false;
    }
    ++m_pos;
    while (m_pos < m_s.size()) {
      const unsigned char ch = static_cast<unsigned char>(m_s[m_pos++]);
      if (ch == '"') {
        return true;
      }
      if (ch < 0x20) {
        return false;
      }
      if (ch == '\\') {
        if (m_pos >= m_s.size()) {
          return false;
        }
        const char esc = m_s[m_pos++];
        if (esc == '"' || esc == '\\' || esc == '/' || esc == 'b' ||
            esc == 'f' || esc == 'n' || esc == 'r' || esc == 't') {
          continue;
        }
        if (esc == 'u') {
          if (!parseHex4()) {
            return false;
          }
          continue;
        }
        return false;
      }
    }
    return false;
  }

  bool parseNumber() {
    if (m_pos < m_s.size() && m_s[m_pos] == '-') {
      ++m_pos;
    }
    if (m_pos >= m_s.size()) {
      return false;
    }
    if (m_s[m_pos] == '0') {
      ++m_pos;
    } else if (std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) {
      while (m_pos < m_s.size() &&
             std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) {
        ++m_pos;
      }
    } else {
      return false;
    }
    if (m_pos < m_s.size() && m_s[m_pos] == '.') {
      ++m_pos;
      if (m_pos >= m_s.size() ||
          !std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) {
        return false;
      }
      while (m_pos < m_s.size() &&
             std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) {
        ++m_pos;
      }
    }
    if (m_pos < m_s.size() && (m_s[m_pos] == 'e' || m_s[m_pos] == 'E')) {
      ++m_pos;
      if (m_pos < m_s.size() && (m_s[m_pos] == '+' || m_s[m_pos] == '-')) {
        ++m_pos;
      }
      if (m_pos >= m_s.size() ||
          !std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) {
        return false;
      }
      while (m_pos < m_s.size() &&
             std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) {
        ++m_pos;
      }
    }
    return true;
  }

  bool parseArray() {
    ++m_pos;
    skipWs();
    if (m_pos < m_s.size() && m_s[m_pos] == ']') {
      ++m_pos;
      return true;
    }
    while (true) {
      skipWs();
      if (!parseValue()) {
        return false;
      }
      skipWs();
      if (m_pos >= m_s.size()) {
        return false;
      }
      if (m_s[m_pos] == ']') {
        ++m_pos;
        return true;
      }
      if (m_s[m_pos] != ',') {
        return false;
      }
      ++m_pos;
    }
  }

  bool parseObject() {
    ++m_pos;
    skipWs();
    if (m_pos < m_s.size() && m_s[m_pos] == '}') {
      ++m_pos;
      return true;
    }
    while (true) {
      skipWs();
      if (!parseString()) {
        return false;
      }
      skipWs();
      if (m_pos >= m_s.size() || m_s[m_pos] != ':') {
        return false;
      }
      ++m_pos;
      skipWs();
      if (!parseValue()) {
        return false;
      }
      skipWs();
      if (m_pos >= m_s.size()) {
        return false;
      }
      if (m_s[m_pos] == '}') {
        ++m_pos;
        return true;
      }
      if (m_s[m_pos] != ',') {
        return false;
      }
      ++m_pos;
    }
  }

  bool parseValue() {
    if (m_pos >= m_s.size()) {
      return false;
    }
    const char c = m_s[m_pos];
    if (c == '"') return parseString();
    if (c == '{') return parseObject();
    if (c == '[') return parseArray();
    if (c == 't') return consumeLiteral("true");
    if (c == 'f') return consumeLiteral("false");
    if (c == 'n') return consumeLiteral("null");
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
      return parseNumber();
    }
    return false;
  }

  const std::string& m_s;
  size_t m_pos{0};
};

void testAllFormatsAndNewUsagesBarrierDerivation() {
  using namespace Blunder;
  const FrameGraphFormat all_formats[] = {
      FrameGraphFormat::Undefined,
      FrameGraphFormat::R8G8B8A8_UNORM,
      FrameGraphFormat::D32_SFLOAT,
      FrameGraphFormat::R8_UNORM,
      FrameGraphFormat::R8_UINT,
      FrameGraphFormat::R16_SFLOAT,
      FrameGraphFormat::R32_SFLOAT,
      FrameGraphFormat::R32_UINT,
      FrameGraphFormat::R8G8B8A8_SRGB,
      FrameGraphFormat::R16G16B16A16_SFLOAT,
      FrameGraphFormat::D24_UNORM_S8_UINT,
  };
  for (FrameGraphFormat fmt : all_formats) {
    const bool expected_depth = fmt == FrameGraphFormat::D32_SFLOAT ||
                                fmt == FrameGraphFormat::D24_UNORM_S8_UINT;
    expect_true("isDepthFormat exact match",
                isDepthFormat(fmt) == expected_depth);
    expect_true("format name non-empty",
                frameGraphFormatName(fmt)[0] != '\0');

    FrameGraph g;
    GraphBuilder b(g);
    FrameGraphResourceDesc desc = legalColorDesc();
    desc.format = fmt;
    const FrameGraphHandle tex =
        b.createTransient(FrameGraphResourceShape::Texture, desc, "tex");
    const FrameGraphPassHandle p = b.addPass("p");
    b.write(p, tex,
            expected_depth ? FrameGraphUsage::DepthAttachment
                           : FrameGraphUsage::ColorAttachment);
    b.markSink(p);
    const FrameGraphCompileResult res = g.compile();
    if (fmt == FrameGraphFormat::Undefined) {
      expect_true("Undefined format InvalidDesc",
                  !res.ok && res.reason == FrameGraphCompileReason::InvalidDesc);
    } else {
      expect_true("defined format compiles Ok", res.ok);
    }
  }

  FrameGraph graph;
  GraphBuilder builder(graph);
  const FrameGraphHandle tex_xfer = builder.createTransient(
      FrameGraphResourceShape::Texture, legalColorDesc(), "xfer");
  FrameGraphResourceDesc vrs_desc = legalColorDesc();
  vrs_desc.format = FrameGraphFormat::R8_UINT;
  const FrameGraphHandle tex_vrs = builder.createTransient(
      FrameGraphResourceShape::Texture, vrs_desc, "vrs");
  const FrameGraphHandle buf_ind =
      builder.createTransientBuffer(FrameGraphBufferDesc{128, 16, 0}, "ind");

  const FrameGraphPassHandle p0 = builder.addPass("p0");
  builder.write(p0, tex_xfer, FrameGraphUsage::TransferDst);
  builder.write(p0, buf_ind, FrameGraphUsage::Storage);
  builder.write(p0, tex_vrs, FrameGraphUsage::Storage);

  const FrameGraphHandle chain1 = builder.createTransient(
      FrameGraphResourceShape::Texture, legalColorDesc(), "chain1");
  const FrameGraphHandle chain2 = builder.createTransient(
      FrameGraphResourceShape::Texture, legalColorDesc(), "chain2");

  const FrameGraphPassHandle p1 = builder.addPass("p1");
  builder.read(p1, tex_xfer, FrameGraphUsage::TransferSrc);
  builder.read(p1, buf_ind, FrameGraphUsage::IndirectArgs);
  builder.read(p1, tex_vrs, FrameGraphUsage::ShadingRate);
  builder.write(p1, chain1, FrameGraphUsage::ColorAttachment);

  const FrameGraphPassHandle p2 = builder.addPass("p2");
  builder.read(p2, chain1, FrameGraphUsage::Sampled);
  builder.read(p2, tex_xfer, FrameGraphUsage::Sampled);
  builder.read(p2, buf_ind, FrameGraphUsage::IndirectArgs);
  builder.write(p2, chain2, FrameGraphUsage::ColorAttachment);

  const FrameGraphPassHandle p3 = builder.addPass("p3");
  builder.read(p3, chain2, FrameGraphUsage::Sampled);
  builder.read(p3, tex_xfer, FrameGraphUsage::TransferSrc);
  builder.markSink(p3);

  expect_true("new-usages compile", graph.compile().ok);
  expect_true("new-usages plan", planOk(graph));
  const auto& barriers = graph.barriers();

  const FrameGraphBarrier* b_xfer = nullptr;
  expect_true("TransferDst->TransferSrc planned",
              hasBarrier(barriers, tex_xfer, p1, FrameGraphUsage::TransferDst,
                         FrameGraphUsage::TransferSrc, &b_xfer));
  if (b_xfer != nullptr) {
    const FrameGraphBarrierSync s =
        deriveFrameGraphBarrierSync(*b_xfer, FrameGraphResourceShape::Texture);
    expect_true("TransferDst->TransferSrc sync",
                !s.is_buffer &&
                    s.src.layout == FrameGraphImageLayout::TransferDstOptimal &&
                    s.src.access == FrameGraphAccess::k_transfer_write &&
                    s.src.stage == FrameGraphStage::k_transfer &&
                    s.dst.layout == FrameGraphImageLayout::TransferSrcOptimal &&
                    s.dst.access == FrameGraphAccess::k_transfer_read &&
                    s.dst.stage == FrameGraphStage::k_transfer);
  }

  const FrameGraphBarrier* b_ind = nullptr;
  expect_true("Storage->IndirectArgs planned",
              hasBarrier(barriers, buf_ind, p1, FrameGraphUsage::Storage,
                         FrameGraphUsage::IndirectArgs, &b_ind));
  if (b_ind != nullptr) {
    const FrameGraphBarrierSync s =
        deriveFrameGraphBarrierSync(*b_ind, FrameGraphResourceShape::Buffer);
    expect_true(
        "Storage->IndirectArgs sync",
        s.is_buffer && s.src.layout == FrameGraphImageLayout::Undefined &&
            s.dst.layout == FrameGraphImageLayout::Undefined &&
            s.src.access == FrameGraphAccess::k_shader_write &&
            s.dst.access == FrameGraphAccess::k_indirect_command_read &&
            s.dst.stage == FrameGraphStage::k_draw_indirect);
  }

  const FrameGraphBarrier* b_vrs = nullptr;
  expect_true("Storage->ShadingRate planned",
              hasBarrier(barriers, tex_vrs, p1, FrameGraphUsage::Storage,
                         FrameGraphUsage::ShadingRate, &b_vrs));
  if (b_vrs != nullptr) {
    const FrameGraphBarrierSync s =
        deriveFrameGraphBarrierSync(*b_vrs, FrameGraphResourceShape::Texture);
    expect_true(
        "Storage->ShadingRate sync",
        !s.is_buffer &&
            s.dst.layout ==
                FrameGraphImageLayout::FragmentShadingRateAttachmentOptimal &&
            s.dst.access ==
                FrameGraphAccess::k_fragment_shading_rate_attachment_read &&
            s.dst.stage ==
                FrameGraphStage::k_fragment_shading_rate_attachment);
  }

  expect_true("Sampled->TransferSrc read-read NOT omitted",
              hasBarrier(barriers, tex_xfer, p3, FrameGraphUsage::Sampled,
                         FrameGraphUsage::TransferSrc));
  expect_true("IndirectArgs->IndirectArgs read-read omitted",
              !hasBarrier(barriers, buf_ind, p2, FrameGraphUsage::IndirectArgs,
                          FrameGraphUsage::IndirectArgs));
}

void testResetPreservesCapacityAndDeterminism() {
  using namespace Blunder;
  DummyGpuTexture ext_tex;
  int live_textures = 0;
  TrackingAllocator alloc(&live_textures);

  FrameGraph graph;
  auto build_frame = [&]() {
    GraphBuilder b(graph);
    const FrameGraphHandle ext = b.importExternal(legalColorDesc(), &ext_tex,
                                                  "ext");
    const FrameGraphHandle t = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "t");
    const FrameGraphHandle buf =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "buf");
    const FrameGraphPassHandle p0 = b.addPass("p0");
    b.write(p0, t, FrameGraphUsage::ColorAttachment);
    b.write(p0, buf, FrameGraphUsage::Storage);
    const FrameGraphPassHandle p1 = b.addPass("p1");
    b.read(p1, t, FrameGraphUsage::Sampled);
    b.read(p1, buf, FrameGraphUsage::IndirectArgs);
    b.write(p1, ext, FrameGraphUsage::ColorAttachment);
    b.markSink(p1);
    const FrameGraphPassHandle dead = b.addPass("dead");
    b.write(dead, t, FrameGraphUsage::ColorAttachment);
  };

  build_frame();
  expect_true("reset-test compile 0", graph.compile().ok);
  expect_true("reset-test alloc 0", graph.allocate(alloc).ok);
  expect_true("reset-test live textures == 1", live_textures == 1);
  expect_true("reset-test plan 0", planOk(graph));
  const FrameGraphCapacityStats cap0 = graph.capacityStats();
  const std::string dot0 = graph.exportDot();
  const std::string json0 = graph.exportJson();

  graph.reset();
  expect_true("reset destroys owned transient", live_textures == 0);
  expect_true("reset clears counts",
              graph.passCount() == 0 && graph.resourceCount() == 0 &&
                  graph.livePasses().empty() && graph.barriers().empty() &&
                  graph.transientPoolSlots().empty());
  const FrameGraphCapacityStats cap_after_reset = graph.capacityStats();
  expect_true("reset preserves capacities",
              cap_after_reset.resources_capacity >= cap0.resources_capacity &&
                  cap_after_reset.passes_capacity >= cap0.passes_capacity &&
                  cap_after_reset.accesses_capacity >= cap0.accesses_capacity &&
                  cap_after_reset.live_passes_capacity >=
                      cap0.live_passes_capacity &&
                  cap_after_reset.barriers_capacity >= cap0.barriers_capacity &&
                  cap_after_reset.transient_slots_capacity >=
                      cap0.transient_slots_capacity);
  expect_true("reset compile empty NoSink",
              graph.compile().reason == FrameGraphCompileReason::NoSink);
  expect_true("reset allocate NotCompiled",
              graph.allocate(alloc).reason ==
                  FrameGraphAllocateReason::NotCompiled);
  expect_true("reset plan NotCompiled",
              graph.planBarriers().reason ==
                  FrameGraphPlanBarriersReason::NotCompiled);
  expect_true("reset execute NotCompiled",
              runExecute(graph).reason ==
                  FrameGraphExecuteReason::NotCompiled);

  for (int round = 1; round <= 3; ++round) {
    graph.reset();
    build_frame();
    expect_true("reset rebuild compile", graph.compile().ok);
    expect_true("reset rebuild plan", planOk(graph));
    const FrameGraphCapacityStats cap_r = graph.capacityStats();
    expect_true("reset steady capacities",
                cap_r.resources_capacity == cap0.resources_capacity &&
                    cap_r.passes_capacity == cap0.passes_capacity &&
                    cap_r.accesses_capacity == cap0.accesses_capacity &&
                    cap_r.live_passes_capacity == cap0.live_passes_capacity &&
                    cap_r.barriers_capacity == cap0.barriers_capacity &&
                    cap_r.transient_slots_capacity ==
                        cap0.transient_slots_capacity);
    expect_true("reset dot deterministic", graph.exportDot() == dot0);
    expect_true("reset json deterministic", graph.exportJson() == json0);
  }

  // InvalidPass must not leak across reset().
  graph.reset();
  {
    GraphBuilder b(graph);
    b.markSink(FrameGraphPassHandle{99});
  }
  expect_true("invalid pass triggers error",
              graph.compile().reason == FrameGraphCompileReason::InvalidPass);
  graph.reset();
  build_frame();
  expect_true("reset clears InvalidPass", graph.compile().ok);
}

void testTransientPoolSlotReuseAndIsolation() {
  using namespace Blunder;
  DummyGpuTexture ext_tex;

  // X=[0,1], Y=[1,2], Z=[2,3]: X & Y overlap at 1 -> isolated;
  // X & Z satisfy 1 < 2 -> shared!
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle x = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "X");
    const FrameGraphHandle y = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "Y");
    const FrameGraphHandle z = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "Z");
    const FrameGraphHandle dead = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "dead");
    const FrameGraphHandle ext =
        b.importExternal(legalColorDesc(), &ext_tex, "ext");

    const FrameGraphPassHandle p0 = b.addPass("p0");
    b.write(p0, x, FrameGraphUsage::ColorAttachment);
    const FrameGraphPassHandle p1 = b.addPass("p1");
    b.read(p1, x, FrameGraphUsage::Sampled);
    b.write(p1, y, FrameGraphUsage::ColorAttachment);
    const FrameGraphPassHandle p2 = b.addPass("p2");
    b.read(p2, y, FrameGraphUsage::Sampled);
    b.write(p2, z, FrameGraphUsage::TransferDst);
    const FrameGraphPassHandle p3 = b.addPass("p3");
    b.read(p3, z, FrameGraphUsage::TransferSrc);
    b.write(p3, ext, FrameGraphUsage::ColorAttachment);
    b.markSink(p3);
    const FrameGraphPassHandle dead_p = b.addPass("dead_p");
    b.write(dead_p, dead, FrameGraphUsage::ColorAttachment);

    expect_true("pool-overlap compile", g.compile().ok);
    expect_true("pool-overlap plan", planOk(g));
    expect_true("pool slot count == 2", g.transientPoolSlotCount() == 2);
    expect_true("X and Y isolated",
                g.transientPoolSlot(x) != g.transientPoolSlot(y));
    expect_true("X and Z shared",
                g.transientPoolSlot(x) == g.transientPoolSlot(z));
    expect_true("dead excluded",
                g.transientPoolSlot(dead) == k_invalid_pool_slot);
    expect_true("ext excluded",
                g.transientPoolSlot(ext) == k_invalid_pool_slot);
    expect_true("invalid handle excluded",
                g.transientPoolSlot(FrameGraphHandle{}) == k_invalid_pool_slot);

    const auto& slot_x = g.transientPoolSlots()[g.transientPoolSlot(x)];
    const uint32_t expected_mask =
        (1u << static_cast<uint32_t>(FrameGraphUsage::ColorAttachment)) |
        (1u << static_cast<uint32_t>(FrameGraphUsage::Sampled)) |
        (1u << static_cast<uint32_t>(FrameGraphUsage::TransferDst)) |
        (1u << static_cast<uint32_t>(FrameGraphUsage::TransferSrc));
    expect_true("combined_usage_mask ORs all slot usages",
                slot_x.combined_usage_mask == expected_mask);

    // Z reuses X's slot; X's last access was Sampled Read in p1.
    bool saw_z_alias = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == z.index && bar.before.index == p2.index &&
          bar.aliasing) {
        saw_z_alias = bar.from.undefined && bar.after.index == p1.index &&
                      bar.from.access == FrameGraphAccessKind::Read &&
                      bar.from.usage == FrameGraphUsage::Sampled;
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Texture);
        expect_true("WAR alias clears src access",
                    sync.src.layout == FrameGraphImageLayout::Undefined &&
                        sync.src.access == FrameGraphAccess::k_none &&
                        sync.src.stage ==
                            (FrameGraphStage::k_fragment_shader |
                             FrameGraphStage::k_compute_shader));
      }
    }
    expect_true("Z aliasing barrier emitted", saw_z_alias);
  }

  // Strictly adjacent single-pass: A=[0,0], B=[1,1] -> shared slot + WAW alias
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle a = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "A");
    const FrameGraphHandle c = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "B");
    const FrameGraphPassHandle p0 = b.addPass("p0");
    b.write(p0, a, FrameGraphUsage::ColorAttachment);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("p1");
    b.write(p1, c, FrameGraphUsage::ColorAttachment);
    b.markSink(p1);
    expect_true("adj compile", g.compile().ok);
    expect_true("adj plan", planOk(g));
    expect_true("adj shared slot",
                g.transientPoolSlotCount() == 1 &&
                    g.transientPoolSlot(a) == g.transientPoolSlot(c));
    bool saw_alias = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == c.index && bar.before.index == p1.index) {
        saw_alias = bar.aliasing && bar.from.undefined &&
                    bar.after.index == p0.index &&
                    bar.from.access == FrameGraphAccessKind::Write &&
                    bar.from.usage == FrameGraphUsage::ColorAttachment;
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Texture);
        expect_true(
            "WAW alias preserves src write access & stage",
            sync.src.layout == FrameGraphImageLayout::Undefined &&
                sync.src.access == FrameGraphAccess::k_color_attachment_write &&
                sync.src.stage == FrameGraphStage::k_color_attachment_output);
      }
    }
    expect_true("adj aliasing barrier emitted", saw_alias);
  }

  // Descriptor mismatches isolate into distinct slots.
  {
    FrameGraph g;
    GraphBuilder b(g);
    std::vector<FrameGraphHandle> handles;
    auto add_tex = [&](FrameGraphResourceDesc d, const char* name) {
      handles.push_back(
          b.createTransient(FrameGraphResourceShape::Texture, d, name));
    };
    FrameGraphResourceDesc base = legalColorDesc();
    add_tex(base, "base");
    FrameGraphResourceDesc srgb = base;
    srgb.format = FrameGraphFormat::R8G8B8A8_SRGB;
    add_tex(srgb, "srgb");
    FrameGraphResourceDesc hdr = base;
    hdr.format = FrameGraphFormat::R16G16B16A16_SFLOAT;
    add_tex(hdr, "hdr");
    FrameGraphResourceDesc w = base;
    w.width = 16;
    add_tex(w, "w");
    FrameGraphResourceDesc mips = base;
    mips.mip_count = 2;
    add_tex(mips, "mips");
    FrameGraphResourceDesc msaa = base;
    msaa.sample_count = 4;
    add_tex(msaa, "msaa");
    FrameGraphResourceDesc d3 = base;
    d3.depth = 2;
    add_tex(d3, "d3");
    FrameGraphResourceDesc arr = base;
    arr.array_layers = 2;
    add_tex(arr, "arr");
    handles.push_back(
        b.createTransientBuffer(FrameGraphBufferDesc{64, 4, 0}, "b64"));
    handles.push_back(
        b.createTransientBuffer(FrameGraphBufferDesc{128, 4, 0}, "b128"));
    handles.push_back(
        b.createTransientBuffer(FrameGraphBufferDesc{64, 8, 0}, "b64_s8"));

    for (size_t i = 0; i < handles.size(); ++i) {
      const FrameGraphPassHandle p = b.addPass("p");
      const bool is_buf =
          g.resourceShape(handles[i]) == FrameGraphResourceShape::Buffer;
      b.write(p, handles[i],
              is_buf ? FrameGraphUsage::Storage
                     : FrameGraphUsage::ColorAttachment);
      b.markSink(p);
    }
    expect_true("mismatch compile", g.compile().ok);
    expect_true("all mismatched descriptors get distinct slots",
                g.transientPoolSlotCount() == handles.size());
  }
}

void testTransientPoolPhysicalAliasingAndCrossFrameReuse() {
  using namespace Blunder;
  DummyAllocator alloc;
  FrameGraphTransientPool pool(alloc);
  FrameGraph graph;

  auto build_two_adj = [&](FrameGraphHandle& a, FrameGraphHandle& c) {
    GraphBuilder b(graph);
    a = b.createTransient(FrameGraphResourceShape::Texture, legalColorDesc(),
                          "A");
    c = b.createTransient(FrameGraphResourceShape::Texture, legalColorDesc(),
                          "B");
    const FrameGraphPassHandle p0 = b.addPass("p0");
    b.write(p0, a, FrameGraphUsage::ColorAttachment);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("p1");
    b.write(p1, c, FrameGraphUsage::ColorAttachment);
    b.markSink(p1);
  };

  FrameGraphHandle a{}, c{};
  build_two_adj(a, c);
  expect_true("pool-phys compile", graph.compile().ok);
  expect_true("pool-phys alloc", graph.allocate(pool).ok);
  expect_true("pool-phys single texture created", alloc.texture_creates == 1);
  expect_true("pool-phys shared pointer",
              graph.resolvedTexture(a) != nullptr &&
                  graph.resolvedTexture(a) == graph.resolvedTexture(c));

  // Cross-frame reuse
  pool.beginFrame();
  graph.reset();
  build_two_adj(a, c);
  expect_true("pool-phys frame2 compile", graph.compile().ok);
  expect_true("pool-phys frame2 alloc", graph.allocate(pool).ok);
  expect_true("pool-phys frame2 zero new creates", alloc.texture_creates == 1);
  expect_true("pool-phys cache hits >= 1", pool.stats().cache_hits >= 1);

  // trim / clear
  pool.beginFrame();
  pool.trim(2);
  expect_true("pool-phys trim(2) keeps recent entry",
              pool.stats().cached_textures == 1);
  pool.beginFrame();
  pool.trim(2);
  expect_true("pool-phys trim(2) reclaims idle entry",
              pool.stats().cached_textures == 0);

  graph.reset();
  build_two_adj(a, c);
  expect_true("pool-phys frame3 compile", graph.compile().ok);
  expect_true("pool-phys frame3 alloc", graph.allocate(pool).ok);
  expect_true("pool-phys clear removes all",
              pool.stats().cached_textures == 1);
  graph.reset();
  pool.clear();
  expect_true("pool-phys after clear empty",
              pool.stats().cached_textures == 0 &&
                  pool.stats().cached_buffers == 0 &&
                  pool.stats().cache_hits == 0 &&
                  pool.stats().cache_misses == 0);

  // Partial allocation failure rollback
  int callback_calls = 0;
  uint32_t seen_mask = 0;
  FrameGraphTransientPool::BackendCallbacks cbs;
  cbs.create_texture = [&](const FrameGraphResourceDesc&, uint32_t mask)
      -> std::unique_ptr<rhi::IGpuTexture> {
    ++callback_calls;
    seen_mask = mask;
    if (callback_calls == 2) {
      return nullptr;
    }
    return std::make_unique<DummyGpuTexture>();
  };
  FrameGraphTransientPool fail_pool(cbs);
  FrameGraph fail_graph;
  GraphBuilder fb(fail_graph);
  const FrameGraphHandle t0 = fb.createTransient(
      FrameGraphResourceShape::Texture, legalColorDesc(), "t0");
  FrameGraphResourceDesc d1 = legalColorDesc();
  d1.width = 16;
  const FrameGraphHandle t1 =
      fb.createTransient(FrameGraphResourceShape::Texture, d1, "t1");
  const FrameGraphPassHandle fp = fb.addPass("fp");
  fb.write(fp, t0, FrameGraphUsage::ColorAttachment);
  fb.write(fp, t1, FrameGraphUsage::ColorAttachment);
  fb.markSink(fp);
  expect_true("pool-fail compile", fail_graph.compile().ok);
  const FrameGraphAllocateResult fail_res = fail_graph.allocate(fail_pool);
  expect_true("pool-fail returns AllocFailed",
              !fail_res.ok &&
                  fail_res.reason == FrameGraphAllocateReason::AllocFailed);
  expect_true("pool-fail callback received usage mask",
              seen_mask ==
                  (1u << static_cast<uint32_t>(
                       FrameGraphUsage::ColorAttachment)));
  expect_true("pool-fail released borrowed slot",
              fail_pool.stats().active_slots == 0);
  expect_true("pool-fail graph not allocated",
              runExecute(fail_graph).reason ==
                  FrameGraphExecuteReason::NotAllocated);
}

void testBufferDescAndQueueKindDefaults() {
  using namespace Blunder;
  FrameGraph g;
  GraphBuilder b(g);
  const FrameGraphHandle buf =
      b.createTransientBuffer(FrameGraphBufferDesc{512, 32, 7}, "indirect");
  const FrameGraphPassHandle p0 = b.addPass("default_gfx");
  const FrameGraphPassHandle p1 =
      b.addPass("compute_pass", FrameGraphQueueKind::AsyncCompute);
  b.write(p0, buf, FrameGraphUsage::Storage);
  b.read(p1, buf, FrameGraphUsage::IndirectArgs);
  b.markSink(p1);

  expect_true("default queue is Graphics",
              g.passQueue(p0) == FrameGraphQueueKind::Graphics);
  expect_true("explicit AsyncCompute queue",
              g.passQueue(p1) == FrameGraphQueueKind::AsyncCompute);
  b.setQueue(p0, FrameGraphQueueKind::AsyncCompute);
  expect_true("setQueue updated",
              g.passQueue(p0) == FrameGraphQueueKind::AsyncCompute);

  const FrameGraphResourceDesc got = g.resourceDesc(buf);
  expect_true("buffer desc preserved",
              got.size == 512 && got.buffer_stride == 32 &&
                  got.usage_flags == 7);
  expect_true("buffer-desc compile", g.compile().ok);
  expect_true("buffer-desc plan", planOk(g));
  expect_true("buffer-desc barrier planned",
              hasBarrier(g.barriers(), buf, p1, FrameGraphUsage::Storage,
                         FrameGraphUsage::IndirectArgs));

  // Illegal size == 0
  g.reset();
  {
    GraphBuilder b2(g);
    const FrameGraphHandle bad =
        b2.createTransientBuffer(FrameGraphBufferDesc{0, 16, 0}, "bad");
    const FrameGraphPassHandle p = b2.addPass("p");
    b2.write(p, bad, FrameGraphUsage::Storage);
    b2.markSink(p);
  }
  expect_true("zero buffer size InvalidDesc",
              g.compile().reason == FrameGraphCompileReason::InvalidDesc);

  // setQueue on invalid pass -> InvalidPass
  g.reset();
  {
    GraphBuilder b3(g);
    b3.setQueue(FrameGraphPassHandle{42}, FrameGraphQueueKind::AsyncCompute);
    const FrameGraphPassHandle okp = b3.addPass("ok");
    b3.markSink(okp);
  }
  expect_true("setQueue invalid pass fails",
              g.compile().reason == FrameGraphCompileReason::InvalidPass);
}

void testExportDotAndJsonDeterminismAndEscaping() {
  using namespace Blunder;
  // Uncompiled export must remain valid and safe.
  {
    FrameGraph empty;
    const std::string dot = empty.exportDot();
    const std::string json = empty.exportJson();
    expect_true("uncompiled dot header",
                dot.find("digraph FrameGraph") != std::string::npos);
    JsonValidator v(json);
    expect_true("uncompiled json valid", v.validate());
    expect_true("uncompiled json compiled:false",
                json.find("\"compiled\": false") != std::string::npos);
  }

  DummyGpuTexture ext_tex;
  FrameGraph g;
  auto build = [&]() {
    GraphBuilder b(g);
    const char* tricky = "a\"b\\c\nd\te\x01" "f";
    const FrameGraphHandle a = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), tricky);
    const FrameGraphHandle z = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "res_z");
    const FrameGraphHandle dead_res =
        b.createTransientBuffer(FrameGraphBufferDesc{64, 4, 0}, "dead_buf");
    const FrameGraphHandle ext =
        b.importExternal(legalColorDesc(), &ext_tex, "ext_target");

    const FrameGraphPassHandle p0 = b.addPass("gfx_pass",
                                              FrameGraphQueueKind::Graphics);
    b.write(p0, a, FrameGraphUsage::ColorAttachment);
    const FrameGraphPassHandle p1 =
        b.addPass(tricky, FrameGraphQueueKind::AsyncCompute);
    b.write(p1, z, FrameGraphUsage::Storage);
    b.read(p1, a, FrameGraphUsage::Sampled);
    b.write(p1, ext, FrameGraphUsage::ColorAttachment);
    b.markSink(p1);
    const FrameGraphPassHandle culled = b.addPass("culled_pass");
    b.write(culled, dead_res, FrameGraphUsage::Storage);
  };

  build();
  expect_true("export compile", g.compile().ok);
  expect_true("export plan", planOk(g));
  const std::string dot1 = g.exportDot();
  const std::string dot2 = g.exportDot();
  const std::string json1 = g.exportJson();
  const std::string json2 = g.exportJson();
  expect_true("dot repeatable", dot1 == dot2);
  expect_true("json repeatable", json1 == json2);

  g.reset();
  build();
  expect_true("export recompile", g.compile().ok);
  expect_true("export replan", planOk(g));
  expect_true("dot deterministic across reset", g.exportDot() == dot1);
  expect_true("json deterministic across reset", g.exportJson() == json1);

  expect_true("dot header",
              dot1.find("digraph FrameGraph") != std::string::npos);
  expect_true("dot active", dot1.find("[active |") != std::string::npos);
  expect_true("dot culled", dot1.find("[culled |") != std::string::npos);
  expect_true("dot queue", dot1.find("AsyncCompute") != std::string::npos);
  expect_true("dot slot", dot1.find("slot=") != std::string::npos);
  expect_true("dot external", dot1.find("external") != std::string::npos);
  expect_true("dot write edge", dot1.find("write:") != std::string::npos);
  expect_true("dot read edge", dot1.find("read:") != std::string::npos);
  expect_true("dot escapes quote/backslash/newline",
              dot1.find("a\\\"b\\\\c\\nd\\te\\x01f") != std::string::npos);
  expect_true("dot has no raw 0x01 control char",
              dot1.find('\x01') == std::string::npos);

  JsonValidator validator(json1);
  expect_true("export json strict RFC8259 valid", validator.validate());
  expect_true("json schema_version",
              json1.find("\"schema_version\": 1") != std::string::npos);
  expect_true("json compiled:true",
              json1.find("\"compiled\": true") != std::string::npos);
  expect_true("json passes", json1.find("\"passes\":") != std::string::npos);
  expect_true("json culled", json1.find("\"culled\":true") != std::string::npos);
  expect_true("json queue", json1.find("\"AsyncCompute\"") != std::string::npos);
  expect_true("json resources",
              json1.find("\"resources\":") != std::string::npos);
  expect_true("json lifetime",
              json1.find("\"lifetime\":") != std::string::npos);
  expect_true("json pool_slot",
              json1.find("\"pool_slot\":") != std::string::npos);
  expect_true("json transient_pool",
              json1.find("\"transient_pool\":") != std::string::npos);
  expect_true("json barriers",
              json1.find("\"barriers\":") != std::string::npos);
  expect_true("json escapes control char \\u0001",
              json1.find("a\\\"b\\\\c\\nd\\te\\u0001f") != std::string::npos);
}

void testTransientBufferReuseAndAliasing() {
  using namespace Blunder;
  DummyAllocator alloc;
  FrameGraphTransientPool pool(alloc);
  FrameGraph graph;

  // WAW: A=[0,0], B=[1,1] share buffer slot and emit aliasing write barrier.
  auto build_waw = [&](FrameGraphHandle& a, FrameGraphHandle& c) {
    GraphBuilder b(graph);
    a = b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 1}, "bufA");
    c = b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 1}, "bufB");
    const FrameGraphPassHandle p0 = b.addPass("p0");
    b.write(p0, a, FrameGraphUsage::Storage);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("p1");
    b.write(p1, c, FrameGraphUsage::Storage);
    b.markSink(p1);
  };

  FrameGraphHandle a{}, c{};
  build_waw(a, c);
  expect_true("buf-alias waw compile", graph.compile().ok);
  expect_true("buf-alias waw plan", planOk(graph));
  expect_true("buf-alias waw shared slot",
              graph.transientPoolSlotCount() == 1 &&
                  graph.transientPoolSlot(a) == graph.transientPoolSlot(c));
  expect_true("buf-alias waw alloc", graph.allocate(pool).ok);
  expect_true("buf-alias waw single buffer created", alloc.buffer_creates == 1);
  expect_true("buf-alias waw same IGpuBuffer*",
              graph.resolvedBuffer(a) != nullptr &&
                  graph.resolvedBuffer(a) == graph.resolvedBuffer(c));

  bool saw_waw_alias = false;
  for (const FrameGraphBarrier& bar : graph.barriers()) {
    if (bar.resource.index == c.index && bar.aliasing) {
      const FrameGraphBarrierSync sync =
          deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Buffer);
      saw_waw_alias =
          bar.from.undefined &&
          sync.is_buffer &&
          sync.src.layout == FrameGraphImageLayout::Undefined &&
          sync.dst.layout == FrameGraphImageLayout::Undefined &&
          sync.src.access == FrameGraphAccess::k_shader_write &&
          sync.dst.access == FrameGraphAccess::k_shader_write;
    }
  }
  expect_true("buf-alias waw barrier preserves shader write", saw_waw_alias);

  // Cross-frame reuse of pooled buffer.
  pool.beginFrame();
  graph.reset();
  build_waw(a, c);
  expect_true("buf-alias frame2 compile", graph.compile().ok);
  expect_true("buf-alias frame2 alloc", graph.allocate(pool).ok);
  expect_true("buf-alias frame2 zero new creates", alloc.buffer_creates == 1);
  expect_true("buf-alias frame2 cache hit", pool.stats().cache_hits >= 1);
  graph.reset();
  pool.clear();

  // WAR: bufX=[0,1] ending with IndirectArgs Read, bufY=[2,3] reusing slot.
  {
    DummyGpuTexture ext_tex;
    GraphBuilder b(graph);
    const FrameGraphHandle ext =
        b.importExternal(legalColorDesc(), &ext_tex, "ext");
    const FrameGraphHandle bx =
        b.createTransientBuffer(FrameGraphBufferDesc{128, 16, 0}, "bufX");
    const FrameGraphHandle by =
        b.createTransientBuffer(FrameGraphBufferDesc{128, 16, 0}, "bufY");
    const FrameGraphHandle bridge = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "bridge");

    const FrameGraphPassHandle p0 = b.addPass("p0");
    b.write(p0, bx, FrameGraphUsage::Storage);
    const FrameGraphPassHandle p1 = b.addPass("p1");
    b.read(p1, bx, FrameGraphUsage::IndirectArgs);
    b.write(p1, bridge, FrameGraphUsage::ColorAttachment);
    const FrameGraphPassHandle p2 = b.addPass("p2");
    b.read(p2, bridge, FrameGraphUsage::Sampled);
    b.write(p2, by, FrameGraphUsage::Storage);
    const FrameGraphPassHandle p3 = b.addPass("p3");
    b.read(p3, by, FrameGraphUsage::Storage);
    b.write(p3, ext, FrameGraphUsage::ColorAttachment);
    b.markSink(p3);

    expect_true("buf-alias war compile", graph.compile().ok);
    expect_true("buf-alias war plan", planOk(graph));
    expect_true("buf-alias war shared slot",
                graph.transientPoolSlot(bx) == graph.transientPoolSlot(by));
    bool saw_war_alias = false;
    for (const FrameGraphBarrier& bar : graph.barriers()) {
      if (bar.resource.index == by.index && bar.before.index == p2.index &&
          bar.aliasing) {
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Buffer);
        saw_war_alias =
            bar.from.undefined && sync.is_buffer &&
            bar.after.index == p1.index &&
            sync.src.access == FrameGraphAccess::k_none &&
            sync.src.stage == FrameGraphStage::k_draw_indirect;
      }
    }
    expect_true("buf-alias war clears src access", saw_war_alias);
  }

  // Buffer allocation failure rollback.
  int buf_calls = 0;
  FrameGraphTransientPool::BackendCallbacks cbs;
  cbs.create_buffer = [&](const FrameGraphResourceDesc&, uint32_t)
      -> std::unique_ptr<rhi::IGpuBuffer> {
    ++buf_calls;
    if (buf_calls == 2) {
      return nullptr;
    }
    return std::make_unique<DummyGpuBuffer>();
  };
  FrameGraphTransientPool fail_pool(cbs);
  FrameGraph fail_graph;
  GraphBuilder fb(fail_graph);
  const FrameGraphHandle b0 =
      fb.createTransientBuffer(FrameGraphBufferDesc{64, 4, 0}, "b0");
  const FrameGraphHandle b1 =
      fb.createTransientBuffer(FrameGraphBufferDesc{128, 4, 0}, "b1");
  const FrameGraphPassHandle fp = fb.addPass("fp");
  fb.write(fp, b0, FrameGraphUsage::Storage);
  fb.write(fp, b1, FrameGraphUsage::Storage);
  fb.markSink(fp);
  expect_true("buf-pool-fail compile", fail_graph.compile().ok);
  const FrameGraphAllocateResult res = fail_graph.allocate(fail_pool);
  expect_true("buf-pool-fail AllocFailed",
              !res.ok && res.reason == FrameGraphAllocateReason::AllocFailed);
  expect_true("buf-pool-fail active_slots == 0",
              fail_pool.stats().active_slots == 0);
  expect_true("buf-pool-fail graph not allocated",
              runExecute(fail_graph).reason ==
                  FrameGraphExecuteReason::NotAllocated);
}

void testSamePassWriteReadAliasingPreservesWriteAccess() {
  using namespace Blunder;
  // Compute pass: write(Storage) + read(Storage) in p0, then bufB reuses slot.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle bufA =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufA");
    const FrameGraphHandle bufB =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufB");
    const FrameGraphPassHandle p0 =
        b.addPass("compute_rw", FrameGraphQueueKind::AsyncCompute);
    b.write(p0, bufA, FrameGraphUsage::Storage);
    b.read(p0, bufA, FrameGraphUsage::Storage);
    b.markSink(p0);
    const FrameGraphPassHandle p1 =
        b.addPass("compute_next", FrameGraphQueueKind::AsyncCompute);
    b.write(p1, bufB, FrameGraphUsage::Storage);
    b.markSink(p1);

    expect_true("same-pass-rw-alias buf compile", g.compile().ok);
    expect_true("same-pass-rw-alias buf plan", planOk(g));
    expect_true("same-pass-rw-alias buf shared slot",
                g.transientPoolSlot(bufA) == g.transientPoolSlot(bufB));
    bool ok = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == bufB.index && bar.aliasing) {
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Buffer);
        ok = bar.after.index == p0.index &&
             sync.src.access == FrameGraphAccess::k_shader_write &&
             sync.src.stage == (FrameGraphStage::k_fragment_shader |
                                FrameGraphStage::k_compute_shader);
      }
    }
    expect_true("same-pass-rw-alias buf keeps shader write", ok);
  }

  // Texture pass: write(ColorAttachment) + read(Sampled) in p0, then texB reuses.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle texA = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "texA");
    const FrameGraphHandle texB = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "texB");
    const FrameGraphPassHandle p0 = b.addPass("rw_color");
    b.write(p0, texA, FrameGraphUsage::ColorAttachment);
    b.read(p0, texA, FrameGraphUsage::Sampled);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("next_color");
    b.write(p1, texB, FrameGraphUsage::ColorAttachment);
    b.markSink(p1);

    expect_true("same-pass-rw-alias tex compile", g.compile().ok);
    expect_true("same-pass-rw-alias tex plan", planOk(g));
    bool ok = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == texB.index && bar.aliasing) {
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Texture);
        ok = bar.after.index == p0.index &&
             sync.src.access == FrameGraphAccess::k_color_attachment_write &&
             sync.src.stage == (FrameGraphStage::k_color_attachment_output |
                                FrameGraphStage::k_fragment_shader |
                                FrameGraphStage::k_compute_shader);
      }
    }
    expect_true("same-pass-rw-alias tex keeps color write and sampled stage",
                ok);
  }

  // Case 1A: write(Storage) + read(IndirectArgs) in p0, then bufB reuses slot.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle bufA =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufA");
    const FrameGraphHandle bufB =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufB");
    const FrameGraphPassHandle p0 = b.addPass("write_then_indirect");
    b.write(p0, bufA, FrameGraphUsage::Storage);
    b.read(p0, bufA, FrameGraphUsage::IndirectArgs);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("reuse_slot");
    b.write(p1, bufB, FrameGraphUsage::Storage);
    b.markSink(p1);

    expect_true("alias write+indirect compile", g.compile().ok);
    expect_true("alias write+indirect plan", planOk(g));
    expect_true("alias write+indirect shared slot",
                g.transientPoolSlot(bufA) == g.transientPoolSlot(bufB));
    bool ok = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == bufB.index && bar.aliasing) {
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Buffer);
        ok = sync.is_buffer && bar.from.undefined &&
             bar.after.index == p0.index &&
             sync.src.stage == (FrameGraphStage::k_compute_shader |
                                FrameGraphStage::k_fragment_shader |
                                FrameGraphStage::k_draw_indirect) &&
             sync.src.access == FrameGraphAccess::k_shader_write;
      }
    }
    expect_true("alias write+indirect keeps trailing DrawIndirect stage", ok);

    const std::string json = g.exportJson();
    JsonValidator v(json);
    expect_true("alias write+indirect json valid", v.validate());
    expect_true(
        "alias write+indirect json has DrawIndirect stage and write-only mask",
        json.find("\"stage\":\"DrawIndirect|FragmentShader|ComputeShader\"") !=
                std::string::npos &&
            json.find("\"access_mask\":\"ShaderWrite\"") != std::string::npos &&
            json.find("IndirectCommandRead") == std::string::npos);
  }

  // Case 1B: read(IndirectArgs) + write(Storage) in p0, then bufB reuses slot.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle bufA =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufA");
    const FrameGraphHandle bufB =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufB");
    const FrameGraphPassHandle p0 = b.addPass("indirect_then_write");
    b.read(p0, bufA, FrameGraphUsage::IndirectArgs);
    b.write(p0, bufA, FrameGraphUsage::Storage);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("reuse_slot");
    b.write(p1, bufB, FrameGraphUsage::Storage);
    b.markSink(p1);

    expect_true("alias indirect+write compile", g.compile().ok);
    expect_true("alias indirect+write plan", planOk(g));
    expect_true("alias indirect+write shared slot",
                g.transientPoolSlot(bufA) == g.transientPoolSlot(bufB));
    bool ok = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == bufB.index && bar.aliasing) {
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Buffer);
        ok = bar.after.index == p0.index &&
             sync.src.stage == (FrameGraphStage::k_compute_shader |
                                FrameGraphStage::k_fragment_shader |
                                FrameGraphStage::k_draw_indirect) &&
             sync.src.access == FrameGraphAccess::k_shader_write;
      }
    }
    expect_true("alias indirect+write merges all stages", ok);
  }

  // Case 1C: terminal pass read-only with multiple usages (Storage + IndirectArgs).
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle bufA =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufA");
    const FrameGraphHandle bufB =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufB");
    const FrameGraphHandle bridge = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "bridge");
    const FrameGraphPassHandle p_init = b.addPass("init_buf");
    b.write(p_init, bufA, FrameGraphUsage::Storage);
    const FrameGraphPassHandle p0 = b.addPass("multi_read");
    b.read(p0, bufA, FrameGraphUsage::Storage);
    b.read(p0, bufA, FrameGraphUsage::IndirectArgs);
    b.write(p0, bridge, FrameGraphUsage::ColorAttachment);
    const FrameGraphPassHandle p1 = b.addPass("reuse_slot");
    b.read(p1, bridge, FrameGraphUsage::Sampled);
    b.write(p1, bufB, FrameGraphUsage::Storage);
    b.markSink(p1);

    expect_true("alias multi-read compile", g.compile().ok);
    expect_true("alias multi-read plan", planOk(g));
    expect_true("alias multi-read shared slot",
                g.transientPoolSlot(bufA) == g.transientPoolSlot(bufB));
    bool ok = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == bufB.index && bar.aliasing) {
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Buffer);
        ok = bar.after.index == p0.index &&
             sync.src.stage == (FrameGraphStage::k_compute_shader |
                                FrameGraphStage::k_fragment_shader |
                                FrameGraphStage::k_draw_indirect) &&
             sync.src.access == FrameGraphAccess::k_none;
      }
    }
    expect_true("alias multi-read merges stages with zero access", ok);
  }

  // Case 1D: multiple distinct writes + trailing read in terminal pass.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle bufA =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufA");
    const FrameGraphHandle bufB =
        b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "bufB");
    const FrameGraphPassHandle p0 = b.addPass("multi_write_then_indirect");
    b.write(p0, bufA, FrameGraphUsage::TransferDst);
    b.write(p0, bufA, FrameGraphUsage::Storage);
    b.read(p0, bufA, FrameGraphUsage::IndirectArgs);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("reuse_slot");
    b.write(p1, bufB, FrameGraphUsage::Storage);
    b.markSink(p1);

    expect_true("alias multi-write compile", g.compile().ok);
    expect_true("alias multi-write plan", planOk(g));
    expect_true("alias multi-write shared slot",
                g.transientPoolSlot(bufA) == g.transientPoolSlot(bufB));
    bool ok = false;
    for (const FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == bufB.index && bar.aliasing) {
        const FrameGraphBarrierSync sync =
            deriveFrameGraphBarrierSync(bar, FrameGraphResourceShape::Buffer);
        ok = bar.after.index == p0.index &&
             sync.src.stage == (FrameGraphStage::k_transfer |
                                FrameGraphStage::k_compute_shader |
                                FrameGraphStage::k_fragment_shader |
                                FrameGraphStage::k_draw_indirect) &&
             sync.src.access == (FrameGraphAccess::k_transfer_write |
                                 FrameGraphAccess::k_shader_write);
      }
    }
    expect_true("alias multi-write merges stages and all write bits", ok);
  }

  // Direct aliasing derivation checks with mismatched AccessKind vs Usage.
  {
    FrameGraphBarrier b_read_tdst{};
    b_read_tdst.aliasing = true;
    b_read_tdst.from.undefined = true;
    b_read_tdst.from.access = FrameGraphAccessKind::Read;
    b_read_tdst.from.usage = FrameGraphUsage::TransferDst;
    b_read_tdst.to.usage = FrameGraphUsage::ColorAttachment;
    b_read_tdst.to.access = FrameGraphAccessKind::Write;
    const FrameGraphBarrierSync s1 = deriveFrameGraphBarrierSync(
        b_read_tdst, FrameGraphResourceShape::Texture);
    expect_true("alias Read(TransferDst) preserves transfer write",
                s1.src.access == FrameGraphAccess::k_transfer_write);

    FrameGraphBarrier b_write_tsrc{};
    b_write_tsrc.aliasing = true;
    b_write_tsrc.from.undefined = true;
    b_write_tsrc.from.access = FrameGraphAccessKind::Write;
    b_write_tsrc.from.usage = FrameGraphUsage::TransferSrc;
    b_write_tsrc.to.usage = FrameGraphUsage::ColorAttachment;
    b_write_tsrc.to.access = FrameGraphAccessKind::Write;
    const FrameGraphBarrierSync s2 = deriveFrameGraphBarrierSync(
        b_write_tsrc, FrameGraphResourceShape::Texture);
    expect_true("alias Write(TransferSrc) clears read-only src access",
                s2.src.access == FrameGraphAccess::k_none);

    FrameGraphBarrier b_extra{};
    b_extra.aliasing = true;
    b_extra.from.undefined = true;
    b_extra.from.access = FrameGraphAccessKind::Write;
    b_extra.from.usage = FrameGraphUsage::Storage;
    b_extra.to.usage = FrameGraphUsage::Storage;
    b_extra.to.access = FrameGraphAccessKind::Write;
    b_extra.aliasing_src_stages = FrameGraphStage::k_draw_indirect;
    b_extra.aliasing_src_access = FrameGraphAccess::k_indirect_command_read |
                                  FrameGraphAccess::k_transfer_write;
    const FrameGraphBarrierSync s3 =
        deriveFrameGraphBarrierSync(b_extra, FrameGraphResourceShape::Buffer);
    expect_true("alias extra fields merge stage and filter read access bits",
                s3.src.stage == (FrameGraphStage::k_fragment_shader |
                                 FrameGraphStage::k_compute_shader |
                                 FrameGraphStage::k_draw_indirect) &&
                    s3.src.access == (FrameGraphAccess::k_shader_write |
                                      FrameGraphAccess::k_transfer_write));
  }
}

void testPoolBeginFrameInvalidatesOldGraphAndAllowsNewFrameReuse() {
  using namespace Blunder;
  DummyAllocator alloc;
  FrameGraphTransientPool pool(alloc);

  FrameGraph g1;
  int g1_runs = 0;
  FrameGraphHandle t1{};
  FrameGraphHandle b1{};
  {
    GraphBuilder b(g1);
    t1 = b.createTransient(FrameGraphResourceShape::Texture, legalColorDesc(),
                           "t1");
    b1 = b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "b1");
    const FrameGraphPassHandle p = b.addPass("g1_pass");
    b.write(p, t1, FrameGraphUsage::ColorAttachment);
    b.write(p, b1, FrameGraphUsage::Storage);
    b.markSink(p);
    b.setExecute(p, [&](IFrameGraphRecorder&) { ++g1_runs; });
  }
  expect_true("pool-epoch g1 compile", g1.compile().ok);
  expect_true("pool-epoch g1 alloc", g1.allocate(pool).ok);
  expect_true("pool-epoch g1 plan", planOk(g1));
  rhi::IGpuTexture* old_tex = g1.resolvedTexture(t1);
  rhi::IGpuBuffer* old_buf = g1.resolvedBuffer(b1);
  expect_true("pool-epoch g1 created 1 tex and 1 buf",
              old_tex != nullptr && old_buf != nullptr &&
                  alloc.texture_creates == 1 && alloc.buffer_creates == 1);
  DummyRecorder rec1;
  const FrameGraphExecuteResult exec1 = g1.execute(rec1);
  expect_true("pool-epoch g1 execute ok", exec1.ok && g1_runs == 1);

  pool.beginFrame();
  expect_true("pool-epoch beginFrame clears g1 borrowed pointers",
              g1.resolvedTexture(t1) == nullptr &&
                  g1.resolvedBuffer(b1) == nullptr);
  DummyRecorder rec_stale;
  const FrameGraphExecuteResult stale_exec = g1.execute(rec_stale);
  expect_true("pool-epoch stale g1 execute rejected NotAllocated",
              !stale_exec.ok &&
                  stale_exec.reason == FrameGraphExecuteReason::NotAllocated &&
                  rec_stale.events.empty() && g1_runs == 1);
  expect_true("pool-epoch beginFrame keeps cached resources",
              pool.stats().active_slots == 0 &&
                  pool.stats().cached_textures == 1 &&
                  pool.stats().cached_buffers == 1);

  FrameGraph g2;
  int g2_runs = 0;
  FrameGraphHandle t2{};
  FrameGraphHandle b2{};
  {
    GraphBuilder b(g2);
    t2 = b.createTransient(FrameGraphResourceShape::Texture, legalColorDesc(),
                           "t2");
    b2 = b.createTransientBuffer(FrameGraphBufferDesc{256, 16, 0}, "b2");
    const FrameGraphPassHandle p = b.addPass("g2_pass");
    b.write(p, t2, FrameGraphUsage::ColorAttachment);
    b.write(p, b2, FrameGraphUsage::Storage);
    b.markSink(p);
    b.setExecute(p, [&](IFrameGraphRecorder&) { ++g2_runs; });
  }
  expect_true("pool-epoch g2 compile", g2.compile().ok);
  expect_true("pool-epoch g2 alloc", g2.allocate(pool).ok);
  expect_true("pool-epoch g2 plan", planOk(g2));
  expect_true("pool-epoch g2 reuses cached slots with zero creates",
              alloc.texture_creates == 1 && alloc.buffer_creates == 1 &&
                  pool.stats().cache_hits == 2 &&
                  g2.resolvedTexture(t2) == old_tex &&
                  g2.resolvedBuffer(b2) == old_buf);
  DummyRecorder rec2;
  const FrameGraphExecuteResult exec2 = g2.execute(rec2);
  expect_true("pool-epoch g2 execute ok", exec2.ok && g2_runs == 1);

  DummyRecorder rec_stale2;
  expect_true("pool-epoch g1 still NotAllocated while g2 active",
              g1.execute(rec_stale2).reason ==
                      FrameGraphExecuteReason::NotAllocated &&
                  g1_runs == 1);
  g1.reset();
  DummyRecorder rec2_again;
  expect_true("pool-epoch g1.reset does not disturb g2",
              pool.stats().active_slots == 2 && g2.execute(rec2_again).ok &&
                  g2_runs == 2);

  // beginFrame() followed by trim(0) leaves no dangling pointers in g2.
  pool.beginFrame();
  pool.trim(0);
  expect_true("pool-epoch trim(0) clears caches and keeps g2 detached",
              pool.stats().cached_textures == 0 &&
                  pool.stats().cached_buffers == 0 &&
                  g2.resolvedTexture(t2) == nullptr &&
                  g2.resolvedBuffer(b2) == nullptr);
  DummyRecorder rec_trimmed;
  expect_true("pool-epoch g2 execute after trim rejected NotAllocated",
              g2.execute(rec_trimmed).reason ==
                      FrameGraphExecuteReason::NotAllocated &&
                  rec_trimmed.events.empty() && g2_runs == 2);

  // Detached compiled graph can be re-allocated and executed in the new frame.
  expect_true("pool-epoch g2 re-alloc ok", g2.allocate(pool).ok);
  DummyRecorder rec3;
  expect_true("pool-epoch g2 execute after re-alloc ok",
              g2.execute(rec3).ok && g2_runs == 3);
}

void testPoolBackendSwitchAndLifecycleSafety() {
  using namespace Blunder;
  // #2: setAllocator resets callbacks; setCallbacks resets allocator.
  {
    DummyAllocator alloc;
    int cb_tex_calls = 0;
    int cb_buf_calls = 0;
    FrameGraphTransientPool::BackendCallbacks cbs;
    cbs.create_texture = [&](const FrameGraphResourceDesc&, uint32_t)
        -> std::unique_ptr<rhi::IGpuTexture> {
      ++cb_tex_calls;
      return std::make_unique<DummyGpuTexture>();
    };
    FrameGraphTransientPool pool(cbs);
    pool.setAllocator(alloc);
    expect_true("setAllocator overrides callbacks for tex",
                pool.acquireTexture(legalColorDesc(), 0) != nullptr &&
                    alloc.texture_creates == 1 && cb_tex_calls == 0);

    FrameGraphTransientPool::BackendCallbacks cbs2;
    cbs2.create_texture = [&](const FrameGraphResourceDesc&, uint32_t)
        -> std::unique_ptr<rhi::IGpuTexture> {
      ++cb_tex_calls;
      return std::make_unique<DummyGpuTexture>();
    };
    pool.setCallbacks(cbs2);
    expect_true("setCallbacks clears allocator for unset buffer cb",
                pool.acquireBuffer(legalBufferDesc(64), 0) == nullptr &&
                    alloc.buffer_creates == 0);
    (void)cb_buf_calls;
    pool.clear();
  }

  // #3: Same-frame reset releases pool slots; pool.clear() detaches graph.
  {
    DummyAllocator alloc;
    FrameGraphTransientPool pool(alloc);
    FrameGraph g;
    auto build = [&]() {
      GraphBuilder b(g);
      const FrameGraphHandle t = b.createTransient(
          FrameGraphResourceShape::Texture, legalColorDesc(), "t");
      const FrameGraphPassHandle p = b.addPass("p");
      b.write(p, t, FrameGraphUsage::ColorAttachment);
      b.markSink(p);
    };
    build();
    expect_true("lifecycle compile 1", g.compile().ok);
    expect_true("lifecycle alloc 1", g.allocate(pool).ok);
    expect_true("lifecycle active == 1", pool.stats().active_slots == 1);
    g.reset();
    expect_true("same-frame reset releases slot",
                pool.stats().active_slots == 0);
    pool.trim(0);
    expect_true("trim(0) reclaims released slot",
                pool.stats().cached_textures == 0);

    // Cross-frame beginFrame() then reset must not clobber newer frame slot.
    build();
    expect_true("lifecycle compile 2", g.compile().ok);
    expect_true("lifecycle alloc 2", g.allocate(pool).ok);
    pool.beginFrame();
    FrameGraph g2;
    {
      GraphBuilder b2(g2);
      const FrameGraphHandle t = b2.createTransient(
          FrameGraphResourceShape::Texture, legalColorDesc(), "t2");
      const FrameGraphPassHandle p = b2.addPass("p2");
      b2.write(p, t, FrameGraphUsage::ColorAttachment);
      b2.markSink(p);
    }
    expect_true("lifecycle g2 compile", g2.compile().ok);
    expect_true("lifecycle g2 alloc", g2.allocate(pool).ok);
    expect_true("lifecycle g2 active == 1", pool.stats().active_slots == 1);
    g.reset();
    expect_true("stale g.reset does not release g2 slot",
                pool.stats().active_slots == 1);

    // pool.clear() before g2.reset() detaches g2 safely.
    pool.clear();
    expect_true("pool.clear detaches g2",
                runExecute(g2).reason ==
                    FrameGraphExecuteReason::NotAllocated);
    g2.reset();
  }

  // #4: Shape/usage incompatibility rejected at compile().
  {
    auto check_bad = [](const char* label, FrameGraphResourceShape shape,
                        FrameGraphUsage usage) {
      FrameGraph g;
      GraphBuilder b(g);
      const FrameGraphHandle res =
          shape == FrameGraphResourceShape::Texture
              ? b.createTransient(shape, legalColorDesc(), "bad")
              : b.createTransientBuffer(FrameGraphBufferDesc{64, 4, 0}, "bad");
      const FrameGraphPassHandle p = b.addPass("p");
      b.read(p, res, usage);
      b.markSink(p);
      const FrameGraphCompileResult r = g.compile();
      expect_true(label,
                  !r.ok && r.reason == FrameGraphCompileReason::InvalidDesc);
    };
    check_bad("IndirectArgs on Texture rejected",
              FrameGraphResourceShape::Texture, FrameGraphUsage::IndirectArgs);
    check_bad("ColorAttachment on Buffer rejected",
              FrameGraphResourceShape::Buffer,
              FrameGraphUsage::ColorAttachment);
    check_bad("DepthAttachment on Buffer rejected",
              FrameGraphResourceShape::Buffer,
              FrameGraphUsage::DepthAttachment);
    check_bad("ShadingRate on Buffer rejected",
              FrameGraphResourceShape::Buffer, FrameGraphUsage::ShadingRate);
  }
}

void testSnapshotAndQueryApis() {
  using namespace Blunder;
  FrameGraph g;
  const FrameGraphSnapshot empty_snap = g.snapshot();
  expect_true("empty snapshot state",
              !empty_snap.compiled && !empty_snap.barriers_planned &&
                  empty_snap.passes.empty() && empty_snap.resources.empty());

  GraphBuilder b(g);
  const FrameGraphHandle t = b.createTransient(
      FrameGraphResourceShape::Texture, legalColorDesc(), "color_rt");
  const FrameGraphHandle dead_res = b.createTransient(
      FrameGraphResourceShape::Texture, legalColorDesc(), "dead_rt");
  const FrameGraphHandle unnamed_res = b.createTransient(
      FrameGraphResourceShape::Texture, legalColorDesc(), nullptr);
  const FrameGraphPassHandle p_live = b.addPass("live_pass");
  b.write(p_live, t, FrameGraphUsage::ColorAttachment);
  b.markSink(p_live);
  const FrameGraphPassHandle p_dead =
      b.addPass("dead_pass", FrameGraphQueueKind::AsyncCompute);
  b.write(p_dead, dead_res, FrameGraphUsage::Storage);
  b.read(p_dead, unnamed_res, FrameGraphUsage::Sampled);

  expect_true("passName valid", g.passName(p_live) == "live_pass");
  expect_true("passName invalid empty",
              g.passName(FrameGraphPassHandle{99}).empty());
  expect_true("resourceName valid", g.resourceName(t) == "color_rt");
  expect_true("resourceName unnamed empty", g.resourceName(unnamed_res).empty());
  expect_true("resourceName invalid empty",
              g.resourceName(FrameGraphHandle{99}).empty());
  expect_true("isPassLive false before compile", !g.isPassLive(p_live));

  expect_true("snapshot test compile", g.compile().ok);
  expect_true("isPassLive live true", g.isPassLive(p_live));
  expect_true("isPassLive dead false", !g.isPassLive(p_dead));
  expect_true("isPassLive invalid false",
              !g.isPassLive(FrameGraphPassHandle{99}));

  const FrameGraphSnapshot mid_snap = g.snapshot();
  expect_true("mid snapshot compiled without barriers",
              mid_snap.compiled && !mid_snap.barriers_planned &&
                  mid_snap.barriers.empty() &&
                  mid_snap.passes.size() == 2 &&
                  mid_snap.live_pass_order.size() == 1 &&
                  mid_snap.live_pass_order[0] == p_live.index &&
                  mid_snap.resources.size() == 3 &&
                  mid_snap.transient_slots.size() == 1);
  expect_true("mid snapshot pass metadata",
              mid_snap.passes[p_live.index].live &&
                  mid_snap.passes[p_live.index].live_order == 0 &&
                  mid_snap.passes[p_live.index].sink &&
                  mid_snap.passes[p_live.index].name == "live_pass" &&
                  !mid_snap.passes[p_dead.index].live &&
                  mid_snap.passes[p_dead.index].queue ==
                      FrameGraphQueueKind::AsyncCompute);

  expect_true("snapshot test plan", planOk(g));
  const FrameGraphSnapshot full_snap = g.snapshot();
  expect_true("full snapshot has planned barriers",
              full_snap.compiled && full_snap.barriers_planned &&
                  full_snap.barriers.size() == g.barriers().size() &&
                  !full_snap.barriers.empty());
}

void testExportEdgeCases() {
  using namespace Blunder;
  // Invalid / dangling handles in exportDot & exportJson.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphPassHandle p = b.addPass("bad_refs");
    b.write(p, FrameGraphHandle{99}, FrameGraphUsage::ColorAttachment);
    b.read(p, FrameGraphHandle{}, FrameGraphUsage::Sampled);
    b.markSink(p);

    const std::string dot = g.exportDot();
    const std::string json = g.exportJson();
    expect_true("dangling export dot omits bad edges",
                dot.find("-> r99") == std::string::npos &&
                    dot.find("r4294967295") == std::string::npos);
    JsonValidator v(json);
    expect_true("dangling export json valid", v.validate());
    expect_true("dangling export json default handle is null",
                json.find("\"resource\":null") != std::string::npos &&
                    json.find("4294967295") == std::string::npos);
  }

  // Compiled but NOT planBarriers().
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle t = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "t");
    const FrameGraphPassHandle p = b.addPass("p");
    b.write(p, t, FrameGraphUsage::ColorAttachment);
    b.markSink(p);
    expect_true("unplanned export compile", g.compile().ok);
    const std::string json = g.exportJson();
    JsonValidator v(json);
    expect_true("unplanned export json valid", v.validate());
    expect_true("unplanned export barriers_planned:false and empty",
                json.find("\"compiled\": true") != std::string::npos &&
                    json.find("\"barriers_planned\": false") !=
                        std::string::npos &&
                    json.find("\"barriers\": []") != std::string::npos);
  }

  // Export containing aliasing:true barrier.
  {
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphHandle a = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "A");
    const FrameGraphHandle c = b.createTransient(
        FrameGraphResourceShape::Texture, legalColorDesc(), "B");
    const FrameGraphPassHandle p0 = b.addPass("p0");
    b.write(p0, a, FrameGraphUsage::ColorAttachment);
    b.markSink(p0);
    const FrameGraphPassHandle p1 = b.addPass("p1");
    b.write(p1, c, FrameGraphUsage::ColorAttachment);
    b.markSink(p1);
    expect_true("alias export compile", g.compile().ok);
    expect_true("alias export plan", planOk(g));
    const std::string json = g.exportJson();
    JsonValidator v(json);
    expect_true("alias export json valid", v.validate());
    expect_true("alias export contains aliasing:true",
                json.find("\"aliasing\":true") != std::string::npos);
  }
}

}  // namespace

int main() {
  testTwoPassTransientThenSink();
  testUnreachablePostProcessDropped();
  testImportedExternalStaysExternal();
  testBufferWriteThenRead();
  testPingPongIsNotCycle();
  testUnreachableCycleIsNotFailure();
  testDanglingAccessFails();
  testDanglingWriteFails();
  testEmptyGraphFails();
  testZeroSinksFails();
  testColorAttachmentWriteChain();
  testWarReaderBeforeLaterWrite();
  testTwoReadersBeforeWrite();
  testSamePassAccessIsNotCycle();
  testInvalidPassFails();
  testFailureReasonPriority();
  testDanglingBeatsNoSink();
  testLiveCallbacksRunInOrderAndDceSkipped();
  testLivePassNoCallbackIsEmptyRun();
  testExecuteNotCompiled();
  testDirtySetupThenRecompileAndTwice();
  testInvalidSetExecuteFailsCompile();
  testUnusedIllegalDescFails();
  testInvalidPassBeatsInvalidDesc();
  testInvalidDescBeatsDanglingAccess();
  testExecuteAfterInvalidDesc();
  testImportedBufferResolve();
  testUnusedNullImportFails();
  testUnusedNullBufferImportFails();
  testImportedIllegalDescFails();
  testLateNullImportDirtiesExecute();
  testLiveExternalClearThenForward();
  testInvalidPassBeatsInvalidImport();
  testInvalidDescBeatsInvalidImport();
  testInvalidImportBeatsDanglingAccess();
  testResolveMissAndDceKeepsPointer();
  testLiveTransientTextureAllocate();
  testLiveTransientBufferAllocate();
  testAllocateNotCompiledAndNotAllocatedAndAllocFailed();
  testDceTransientNotCreatedExternalUntouched();
  testStickyAllocateAndSetupDirtyClearForward();
  testTwoLiveTransientsAllocate();
  testAllocFailedBufferRollback();
  testClearForwardColorWawPlan();
  testTransientFirstUseExternalNoUndefinedDceSilent();
  testColorThenSampledRawSkipReadRead();
  testTransientBufferStorageRaw();
  testSamePassLeavingIsLastAccess();
  testEmptyPlanExternalSinkOk();
  testPlanBarriersNotCompiledStickyExecuteWithoutPlan();
  testClearForwardExecuteRecordsFirstUseThenWaw();
  testEmptyPlanExternalExecute();
  testExecuteRawBeforeReaderSkipReadReadAndBuffer();
  testGpuExecuteFailurePriorityStickyDirty();
  testExecuteNotAllocatedBeatsNotPlanned();
  testExecuteSnapshotSurvivesInCallbackMutation();
  testOverlayHandshakeNoColorAttachmentBeforeOverlay();
  testOmittedOverlayNotLiveCopyIsSink();
  testUnreachableOverlayCallbackDoesNotRun();
  testDeferredDepthHandshakeNoDepthAttachmentToSampledBeforeLighting();
  testAllFormatsAndNewUsagesBarrierDerivation();
  testResetPreservesCapacityAndDeterminism();
  testTransientPoolSlotReuseAndIsolation();
  testTransientPoolPhysicalAliasingAndCrossFrameReuse();
  testBufferDescAndQueueKindDefaults();
  testExportDotAndJsonDeterminismAndEscaping();
  testTransientBufferReuseAndAliasing();
  testSamePassWriteReadAliasingPreservesWriteAccess();
  testPoolBeginFrameInvalidatesOldGraphAndAllowsNewFrameReuse();
  testPoolBackendSwitchAndLifecycleSafety();
  testSnapshotAndQueryApis();
  testExportEdgeCases();
  {
    using namespace Blunder;

    expect_true(
        "R16_UINT format name",
        std::strcmp(frameGraphFormatName(FrameGraphFormat::R16_UINT),
                    "R16_UINT") == 0);
    expect_true("R16_UINT is not depth",
                !isDepthFormat(FrameGraphFormat::R16_UINT));

    FrameGraphResourceState sampled_read{};
    sampled_read.undefined = false;
    sampled_read.access = FrameGraphAccessKind::Read;
    sampled_read.usage = FrameGraphUsage::Sampled;

    const FrameGraphSyncState legacy_state = deriveFrameGraphSyncState(
        sampled_read, FrameGraphResourceShape::Texture);
    expect_true("2-arg deriveFrameGraphSyncState stays ShaderReadOnlyOptimal",
                legacy_state.layout ==
                    FrameGraphImageLayout::ShaderReadOnlyOptimal);

    const FrameGraphSyncState d32_state = deriveFrameGraphSyncState(
        sampled_read, FrameGraphResourceShape::Texture,
        FrameGraphFormat::D32_SFLOAT);
    expect_true("3-arg D32_SFLOAT Sampled Read -> DepthStencilReadOnlyOptimal",
                d32_state.layout ==
                        FrameGraphImageLayout::DepthStencilReadOnlyOptimal &&
                    d32_state.access == FrameGraphAccess::k_shader_read &&
                    d32_state.stage == (FrameGraphStage::k_fragment_shader |
                                        FrameGraphStage::k_compute_shader));

    const FrameGraphSyncState d24_state = deriveFrameGraphSyncState(
        sampled_read, FrameGraphResourceShape::Texture,
        FrameGraphFormat::D24_UNORM_S8_UINT);
    expect_true(
        "3-arg D24_UNORM_S8_UINT Sampled Read -> DepthStencilReadOnlyOptimal",
        d24_state.layout ==
            FrameGraphImageLayout::DepthStencilReadOnlyOptimal);

    const FrameGraphSyncState rgba_state = deriveFrameGraphSyncState(
        sampled_read, FrameGraphResourceShape::Texture,
        FrameGraphFormat::R8G8B8A8_UNORM);
    expect_true("3-arg RGBA8 Sampled Read -> ShaderReadOnlyOptimal",
                rgba_state.layout ==
                    FrameGraphImageLayout::ShaderReadOnlyOptimal);

    FrameGraphBarrier depth_bar{};
    depth_bar.from.access = FrameGraphAccessKind::Write;
    depth_bar.from.usage = FrameGraphUsage::DepthAttachment;
    depth_bar.to = sampled_read;
    const FrameGraphBarrierSync depth_sync = deriveFrameGraphBarrierSync(
        depth_bar, FrameGraphResourceShape::Texture,
        FrameGraphFormat::D32_SFLOAT);
    expect_true(
        "3-arg barrier sync depth Write -> Sampled Read",
        depth_sync.src.layout ==
                FrameGraphImageLayout::DepthStencilAttachmentOptimal &&
            depth_sync.dst.layout ==
                FrameGraphImageLayout::DepthStencilReadOnlyOptimal);

    FrameGraph g;
    GraphBuilder b(g);
    DummyGpuTexture ext_depth;
    FrameGraphResourceDesc desc{};
    desc.format = FrameGraphFormat::D32_SFLOAT;
    desc.width = 64;
    desc.height = 64;
    desc.sample_count = 1;
    desc.mip_count = 1;
    const auto d = b.importExternal(desc, &ext_depth, "d");
    const auto p0 = b.addPass("depth_w");
    b.write(p0, d, FrameGraphUsage::DepthAttachment);
    const auto p1 = b.addPass("depth_r");
    b.read(p1, d, FrameGraphUsage::Sampled);
    b.markSink(p1);
    expect_true("depth json compile ok", g.compile().ok);
    expect_true("depth json plan ok", g.planBarriers().ok);
    const std::string json = g.exportJson();
    expect_true("exportJson emits DepthStencilReadOnlyOptimal for D32_SFLOAT",
                json.find("DepthStencilReadOnlyOptimal") != std::string::npos);
  }
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
