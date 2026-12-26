#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "runtime/function/render/pick/pick_instance_buffer.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/mesh_asset.h"

namespace {

int g_failures = 0;

void expect_true(const char* label, bool condition) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_eq_u32(const char* label, uint32_t actual, uint32_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %u got %u\n", label, expected,
                 actual);
    ++g_failures;
  }
}

void expect_eq_size(const char* label, size_t actual, size_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %zu got %zu\n", label, expected,
                 actual);
    ++g_failures;
  }
}

eastl::shared_ptr<Blunder::MeshAsset> makeBoxMesh(const char* path,
                                                  const glm::vec3& lo,
                                                  const glm::vec3& hi) {
  using namespace Blunder;
  Asset::Meta meta{};
  meta.virtual_path = path;
  MeshVertex v0{};
  MeshVertex v1{};
  v0.position = lo;
  v1.position = hi;
  return eastl::make_shared<MeshAsset>(eastl::move(meta),
                                       eastl::vector<MeshVertex>{v0, v1},
                                       eastl::vector<uint32_t>{});
}

class SimpleFakeSink final : public Blunder::IPickGpuSink {
 public:
  struct Buf {
    std::vector<uint8_t> bytes;
    bool destroyed{false};
  };

  uint64_t createBuffer(size_t byte_size) override {
    const uint64_t id = next_handle++;
    Buf b;
    b.bytes.resize(byte_size, 0u);
    buffers.emplace(id, std::move(b));
    return id;
  }

  void destroyBuffer(uint64_t handle) override {
    auto it = buffers.find(handle);
    if (it != buffers.end() && !it->second.destroyed) {
      it->second.destroyed = true;
    }
  }

  void uploadRanges(uint64_t handle,
                    const Blunder::PickGpuUploadRange* ranges,
                    size_t count) override {
    last_handle = handle;
    auto it = buffers.find(handle);
    if (it == buffers.end() || it->second.destroyed) {
      ++g_failures;
      std::fprintf(stderr, "FAIL upload to invalid/destroyed buffer\n");
      return;
    }
    for (size_t i = 0; i < count; ++i) {
      const auto& r = ranges[i];
      if (r.offset + r.size > it->second.bytes.size()) {
        ++g_failures;
        std::fprintf(stderr, "FAIL upload out of bounds\n");
        return;
      }
      std::memcpy(it->second.bytes.data() + r.offset, r.data, r.size);
    }
  }

  bool isTimelineReached(uint64_t timeline_value) const override {
    return timeline_value <= completed_timeline;
  }

  void waitTimeline(uint64_t timeline_value) override {
    if (completed_timeline < timeline_value) {
      completed_timeline = timeline_value;
    }
  }

  uint64_t next_handle{1};
  uint64_t last_handle{0};
  uint64_t completed_timeline{0};
  std::unordered_map<uint64_t, Buf> buffers;
};

void assertShadowMatchesCpu(const SimpleFakeSink& sink,
                            const Blunder::PickInstanceBuffer& buf,
                            const char* label) {
  auto it = sink.buffers.find(sink.last_handle);
  if (it == sink.buffers.end() || it->second.destroyed) {
    expect_true(label, false);
    return;
  }
  const size_t nbytes =
      buf.gpuInstances().size() * sizeof(Blunder::PickInstanceGpu);
  expect_true(label, it->second.bytes.size() >= nbytes &&
                         std::memcmp(it->second.bytes.data(),
                                     buf.gpuInstances().data(), nbytes) == 0);
}

}  // namespace

int main() {
  using namespace Blunder;

  // 1. Original baseline assertions.
  {
    SceneInstance scene;
    const EntityId root =
        scene.createEntity("Box", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));

    MeshVertex v0{};
    MeshVertex v1{};
    v0.position = glm::vec3(0.0f, 0.0f, 0.0f);
    v1.position = glm::vec3(1.0f, 1.0f, 1.0f);

    MeshRendererComponent renderer{};
    renderer.mesh = eastl::make_shared<MeshAsset>(
        Asset::Meta{}, eastl::vector<MeshVertex>{v0, v1},
        eastl::vector<uint32_t>{});
    scene.setMeshRenderer(root, eastl::move(renderer));

    PickInstanceBuffer buffer;
    buffer.rebuild(scene, nullptr);

    expect_eq_u32("gpu instance count",
                  static_cast<uint32_t>(buffer.gpuInstances().size()), 1u);
    expect_true("no gpu draws without RenderSystem",
                buffer.pickDraws().empty());

    const PickInstanceGpu& row = buffer.gpuInstances().front();
    expect_eq_u32("entity_id", row.entity_id, static_cast<uint32_t>(root));
    expect_eq_u32("parent_id", row.parent_id,
                  static_cast<uint32_t>(k_invalid_entity_id));
    expect_true("pickable flag", (row.flags & k_pick_instance_pickable) != 0u);
    expect_true("aabb min x", row.aabb_min[0] >= 0.0f && row.aabb_min[0] <= 0.01f);
    expect_true("aabb max x", row.aabb_max[0] >= 0.99f && row.aabb_max[0] <= 1.01f);
  }

  // 2. Inactive entity exclusion, incremental add/update/swap-remove,
  //    stale-generation rejection, coalescing, and partial vs full upload.
  {
    SceneInstance scene;
    const auto mesh = makeBoxMesh("unit.mesh", glm::vec3(0.0f), glm::vec3(1.0f));
    const EntityId a =
        scene.createEntity("A", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId b =
        scene.createEntity("B", Vec3(5.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                           Vec3(1.0f));
    const EntityId c =
        scene.createEntity("C", Vec3(10.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                           Vec3(1.0f));
    const EntityId hidden =
        scene.createEntity("Hidden", Vec3(20.0f, 0.0f, 0.0f),
                           glm::identity<Quat>(), Vec3(1.0f));

    for (EntityId id : {a, b, c, hidden}) {
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      scene.setMeshRenderer(id, eastl::move(mr));
    }
    scene.setObjectActive(hidden, false);

    PickInstanceBuffer buf;
    SimpleFakeSink sink;
    expect_true("initial sync is FullRebuild",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::FullRebuild);
    expect_eq_u32("hidden excluded from rebuild", buf.gpuInstanceCount(), 3u);
    expect_true("has A", buf.hasEntity(a));
    expect_true("has B", buf.hasEntity(b));
    expect_true("has C", buf.hasEntity(c));
    expect_true("!has Hidden", !buf.hasEntity(hidden));

    buf.syncGpuWithSink(sink);
    expect_true("initial upload is full", buf.uploadStats().full_uploads == 1u);
    assertShadowMatchesCpu(sink, buf, "initial shadow matches CPU");

    // Transform update on B -> incremental patch with single 48B upload.
    scene.setTransform(b, Vec3(7.0f, 2.0f, -3.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    expect_true("transform sync is IncrementalPatch",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::IncrementalPatch);
    buf.syncGpuWithSink(sink);
    expect_true("partial upload count == 1",
                buf.uploadStats().partial_uploads == 1u);
    expect_eq_size("single row upload bytes",
                   buf.uploadStats().last_uploaded_bytes,
                   sizeof(PickInstanceGpu));
    assertShadowMatchesCpu(sink, buf, "patched shadow matches CPU");

    // Swap-remove A (index 0) and destroy -> C moves into index 0, stale A rejected.
    scene.destroyEntity(a);
    const EntityId a_new =
        scene.createEntity("A_reborn", Vec3(1.0f, 0.0f, 0.0f),
                           glm::identity<Quat>(), Vec3(1.0f));
    expect_true("slot reused with bumped generation",
                entitySlotIndex(a_new) == entitySlotIndex(a) && a_new != a);
    {
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      scene.setMeshRenderer(a_new, eastl::move(mr));
    }
    expect_true("destroy+reborn sync is IncrementalPatch",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::IncrementalPatch);
    expect_true("old a absent", !buf.hasEntity(a));
    expect_true("new a present", buf.hasEntity(a_new));
    expect_true("stale removeEntity(old a) returns false",
                !buf.removeEntity(a));
    expect_true("stale patchEntityTransform(old a) returns false",
                !buf.patchEntityTransform(a, glm::mat4(1.0f)));
    expect_eq_u32("count stays 3", buf.gpuInstanceCount(), 3u);
    buf.syncGpuWithSink(sink);
    assertShadowMatchesCpu(sink, buf, "post-reuse shadow matches CPU");

    // Dirty-range coalescing sanity.
    bool force_full = false;
    eastl::vector<PickDirtyRange> raw = {
        {10, 11}, {15, 16}, {25, 27}, {26, 28}, {99, 120}, {150, 160}};
    const auto merged =
        PickInstanceBuffer::coalesceDirtyRanges(raw, 100u, force_full);
    expect_true("coalesce not forced full", !force_full);
    expect_eq_size("coalesced span count", merged.size(), 3u);
    expect_eq_u32("span0 begin", merged[0].begin, 10u);
    expect_eq_u32("span0 end", merged[0].end, 16u);
    expect_eq_u32("span1 begin", merged[1].begin, 25u);
    expect_eq_u32("span1 end", merged[1].end, 28u);
    expect_eq_u32("span2 clamped end", merged[2].end, 100u);

    buf.shutdownGpuWithSink(sink);
  }

  if (g_failures == 0) {
    std::printf("pick_instance_buffer_test: all passed\n");
    return 0;
  }
  std::fprintf(stderr, "pick_instance_buffer_test: %d failure(s)\n", g_failures);
  return 1;
}
