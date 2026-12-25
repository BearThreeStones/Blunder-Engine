#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

struct TimingStats {
  double mean_ms{0.0};
  double median_ms{0.0};
  double p95_ms{0.0};
  double min_ms{0.0};
  double max_ms{0.0};
};

TimingStats computeStats(std::vector<double>& samples) {
  TimingStats out;
  if (samples.empty()) {
    return out;
  }
  std::sort(samples.begin(), samples.end());
  const double sum = std::accumulate(samples.begin(), samples.end(), 0.0);
  out.mean_ms = sum / static_cast<double>(samples.size());
  out.min_ms = samples.front();
  out.max_ms = samples.back();
  const size_t n = samples.size();
  if (n % 2 == 1) {
    out.median_ms = samples[n / 2];
  } else {
    out.median_ms = 0.5 * (samples[n / 2 - 1] + samples[n / 2]);
  }
  const size_t p95_idx = static_cast<size_t>(
      static_cast<double>(n - 1) * 0.95 + 0.5);
  out.p95_ms = samples[std::min(p95_idx, n - 1)];
  return out;
}

double elapsedMs(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration<double, std::milli>(end - start).count();
}

void printStats(const char* name, size_t iters, const TimingStats& stats,
                uint32_t rebuild_delta) {
  std::printf("%-30s iters=%3zu  median=%8.4f ms  mean=%8.4f ms  p95=%8.4f ms  min=%8.4f ms  max=%8.4f ms  rebuilds=%u\n",
              name, iters, stats.median_ms, stats.mean_ms, stats.p95_ms,
              stats.min_ms, stats.max_ms, rebuild_delta);
}

eastl::shared_ptr<Blunder::MaterialAsset> makeBenchMaterial(uint32_t index) {
  using namespace Blunder;
  Asset::Meta meta{};
  char path[64];
  std::snprintf(path, sizeof(path), "assets/bench/mat_%03u.mat", index);
  meta.virtual_path = path;
  return eastl::make_shared<MaterialAsset>(eastl::move(meta));
}

eastl::shared_ptr<Blunder::MeshAsset> makeBenchMesh(
    uint32_t index, eastl::shared_ptr<Blunder::MaterialAsset> mat) {
  using namespace Blunder;
  MeshVertex v0{};
  MeshVertex v1{};
  MeshVertex v2{};
  v0.position = glm::vec3(0.0f, 0.0f, 0.0f);
  v1.position = glm::vec3(1.0f, 0.0f, 0.0f);
  v2.position = glm::vec3(0.0f, 1.0f, 0.0f);
  Asset::Meta meta{};
  char path[64];
  std::snprintf(path, sizeof(path), "assets/bench/mesh_%03u.mesh", index);
  meta.virtual_path = path;
  return eastl::make_shared<MeshAsset>(
      eastl::move(meta), eastl::vector<MeshVertex>{v0, v1, v2},
      eastl::vector<uint32_t>{0, 1, 2}, AssetHandle{}, eastl::move(mat));
}

struct BenchScene {
  Blunder::SceneInstance scene;
  eastl::vector<eastl::shared_ptr<Blunder::MaterialAsset>> materials;
  eastl::vector<eastl::shared_ptr<Blunder::MeshAsset>> meshes;
  eastl::vector<Blunder::EntityId> mesh_entities;
};

constexpr uint32_t kNumMeshRenderers = 11500;
constexpr uint32_t kNumUniqueMeshes = 256;
constexpr uint32_t kNumUniqueMaterials = 128;
constexpr uint32_t kNumRoots = 50;
constexpr uint32_t kSubGroupsPerRoot = 10;

BenchScene buildBenchScene() {
  using namespace Blunder;
  BenchScene b;
  b.materials.reserve(kNumUniqueMaterials);
  for (uint32_t i = 0; i < kNumUniqueMaterials; ++i) {
    b.materials.push_back(makeBenchMaterial(i));
  }
  b.meshes.reserve(kNumUniqueMeshes);
  for (uint32_t i = 0; i < kNumUniqueMeshes; ++i) {
    b.meshes.push_back(makeBenchMesh(i, b.materials[i % kNumUniqueMaterials]));
  }

  eastl::vector<EntityId> sub_groups;
  sub_groups.reserve(kNumRoots * kSubGroupsPerRoot);

  // 3-level hierarchy: root -> sub_group -> leaf mesh entity
  // (plus a 4th level for every 10th mesh entity to exercise deeper chains).
  for (uint32_t r = 0; r < kNumRoots; ++r) {
    char rname[32];
    std::snprintf(rname, sizeof(rname), "Root_%03u", r);
    const EntityId root_id = b.scene.createEntity(
        rname, Vec3(static_cast<float>(r) * 10.0f, 0.0f, 0.0f),
        glm::identity<Quat>(), Vec3(1.0f));
    for (uint32_t g = 0; g < kSubGroupsPerRoot; ++g) {
      char gname[32];
      std::snprintf(gname, sizeof(gname), "Group_%03u_%02u", r, g);
      const EntityId group_id = b.scene.createEntity(
          gname, Vec3(0.0f, static_cast<float>(g) * 5.0f, 0.0f),
          glm::identity<Quat>(), Vec3(1.0f), root_id);
      sub_groups.push_back(group_id);
    }
  }

  b.mesh_entities.reserve(kNumMeshRenderers);
  EntityId prev_mesh_parent = k_invalid_entity_id;
  for (uint32_t i = 0; i < kNumMeshRenderers; ++i) {
    EntityId parent_id = sub_groups[i % sub_groups.size()];
    if ((i % 10u) == 9u && isValid(prev_mesh_parent)) {
      parent_id = prev_mesh_parent;
    }
    char name[32];
    std::snprintf(name, sizeof(name), "Mesh_%05u", i);
    const Vec3 pos(static_cast<float>(i % 100u),
                   static_cast<float>((i / 100u) % 100u),
                   static_cast<float>(i / 10000u));
    const EntityId id = b.scene.createEntity(name, pos, glm::identity<Quat>(),
                                             Vec3(1.0f), parent_id);
    MeshRendererComponent mr{};
    const uint32_t mesh_idx = (i * 37u + 13u) % kNumUniqueMeshes;
    mr.mesh = b.meshes[mesh_idx];
    mr.material = b.materials[(i * 19u + 7u) % kNumUniqueMaterials];
    b.scene.setMeshRenderer(id, eastl::move(mr));
    b.mesh_entities.push_back(id);
    if ((i % 10u) == 8u) {
      prev_mesh_parent = id;
    }
  }

  // Add a few bone-attached style non-mesh nodes so the scene isn't purely flat.
  for (uint32_t c = 0; c < 4; ++c) {
    char name[32];
    std::snprintf(name, sizeof(name), "CamNode_%u", c);
    (void)b.scene.createEntity(name, Vec3(0.0f, 0.0f, static_cast<float>(c)),
                               glm::identity<Quat>(), Vec3(1.0f));
  }

  b.scene.tick(0.0f);
  (void)b.scene.consumeChangedMeshWorldIds();
  return b;
}

}  // namespace

int main(int argc, char** argv) {
  using namespace Blunder;
  bool with_gpu_stubs = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--with-gpu-stubs") == 0) {
      with_gpu_stubs = true;
    }
  }

  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  BenchScene bench = buildBenchScene();
  RenderSystem render;
  if (with_gpu_stubs) {
    for (const auto& mesh : bench.meshes) {
      render.registerGpuMeshForHeadlessTest(
          mesh.get(), GpuMesh::createNullBackendStub(3u, true));
    }
  }

  size_t verified_renderers = 0;
  bench.scene.forEachMeshRenderer(
      [&](EntityId, const MeshRendererComponent&) { ++verified_renderers; });

  std::printf("scene_render_sync_bench\n");
  std::printf("entities=%zu  mesh_renderers=%zu  unique_meshes=%u  unique_materials=%u  gpu_stubs=%d\n",
              bench.scene.getEntityCount(), verified_renderers,
              kNumUniqueMeshes, kNumUniqueMaterials, with_gpu_stubs ? 1 : 0);

  // Initial sync to populate caches.
  syncSceneToRender(&render, &bench.scene);

  // 1. Full rebuild / first-sync frame.
  {
    constexpr size_t kWarmup = 3;
    constexpr size_t kIters = 15;
    for (size_t w = 0; w < kWarmup; ++w) {
      render.invalidateMeshDrawListSync();
      syncSceneToRender(&render, &bench.scene);
    }
    const uint32_t r0 = render.meshDrawListRebuildCount();
    std::vector<double> samples;
    samples.reserve(kIters);
    for (size_t i = 0; i < kIters; ++i) {
      render.invalidateMeshDrawListSync();
      const auto t0 = Clock::now();
      syncSceneToRender(&render, &bench.scene);
      const auto t1 = Clock::now();
      samples.push_back(elapsedMs(t0, t1));
    }
    const uint32_t r1 = render.meshDrawListRebuildCount();
    printStats("full_rebuild", kIters, computeStats(samples), r1 - r0);
  }

  // 2. Steady-state no-change frame.
  {
    constexpr size_t kWarmup = 20;
    constexpr size_t kIters = 100;
    for (size_t w = 0; w < kWarmup; ++w) {
      bench.scene.tick(0.0f);
      syncSceneToRender(&render, &bench.scene);
    }
    const uint32_t r0 = render.meshDrawListRebuildCount();
    std::vector<double> samples;
    samples.reserve(kIters);
    for (size_t i = 0; i < kIters; ++i) {
      const auto t0 = Clock::now();
      bench.scene.tick(0.0f);
      syncSceneToRender(&render, &bench.scene);
      const auto t1 = Clock::now();
      samples.push_back(elapsedMs(t0, t1));
    }
    const uint32_t r1 = render.meshDrawListRebuildCount();
    printStats("steady_state", kIters, computeStats(samples), r1 - r0);
  }

  auto runTransformDirty = [&](const char* label, const char* sync_label,
                               uint32_t pct, size_t warmup, size_t iters) {
    const uint32_t count = (kNumMeshRenderers * pct) / 100u;
    const uint32_t stride = kNumMeshRenderers / count;
    float phase = 0.0f;
    for (size_t w = 0; w < warmup; ++w) {
      phase += 0.25f;
      for (uint32_t k = 0; k < count; ++k) {
        const EntityId id = bench.mesh_entities[(k * stride) % kNumMeshRenderers];
        bench.scene.setTransform(
            id, Vec3(phase, static_cast<float>(k), 0.0f),
            glm::identity<Quat>(), Vec3(1.0f));
      }
      bench.scene.tick(0.0f);
      syncSceneToRender(&render, &bench.scene);
    }
    const uint32_t r0 = render.meshDrawListRebuildCount();
    std::vector<double> total_samples;
    std::vector<double> sync_samples;
    total_samples.reserve(iters);
    sync_samples.reserve(iters);
    for (size_t i = 0; i < iters; ++i) {
      phase += 0.25f;
      const auto t0 = Clock::now();
      for (uint32_t k = 0; k < count; ++k) {
        const EntityId id = bench.mesh_entities[(k * stride) % kNumMeshRenderers];
        bench.scene.setTransform(
            id, Vec3(phase, static_cast<float>(k), 0.0f),
            glm::identity<Quat>(), Vec3(1.0f));
      }
      bench.scene.tick(0.0f);
      const auto t_sync = Clock::now();
      syncSceneToRender(&render, &bench.scene);
      const auto t1 = Clock::now();
      total_samples.push_back(elapsedMs(t0, t1));
      sync_samples.push_back(elapsedMs(t_sync, t1));
    }
    const uint32_t r1 = render.meshDrawListRebuildCount();
    printStats(label, iters, computeStats(total_samples), r1 - r0);
    printStats(sync_label, iters, computeStats(sync_samples), r1 - r0);
  };

  // 3. Partial-dirty transform (1% and 5%).
  runTransformDirty("transform_dirty_1pct_total", "transform_dirty_1pct_sync",
                    1, 3, 20);
  runTransformDirty("transform_dirty_5pct_total", "transform_dirty_5pct_sync",
                    5, 3, 15);

  auto runActiveToggleDirty = [&](const char* label, const char* sync_label,
                                  uint32_t pct, size_t warmup, size_t iters) {
    const uint32_t count = (kNumMeshRenderers * pct) / 100u;
    const uint32_t stride = kNumMeshRenderers / count;
    bool active_state = true;
    for (size_t w = 0; w < warmup; ++w) {
      active_state = !active_state;
      for (uint32_t k = 0; k < count; ++k) {
        const EntityId id = bench.mesh_entities[(k * stride) % kNumMeshRenderers];
        bench.scene.setObjectActive(id, active_state);
      }
      bench.scene.tick(0.0f);
      syncSceneToRender(&render, &bench.scene);
    }
    const uint32_t r0 = render.meshDrawListRebuildCount();
    std::vector<double> total_samples;
    std::vector<double> sync_samples;
    total_samples.reserve(iters);
    sync_samples.reserve(iters);
    for (size_t i = 0; i < iters; ++i) {
      active_state = !active_state;
      const auto t0 = Clock::now();
      for (uint32_t k = 0; k < count; ++k) {
        const EntityId id = bench.mesh_entities[(k * stride) % kNumMeshRenderers];
        bench.scene.setObjectActive(id, active_state);
      }
      bench.scene.tick(0.0f);
      const auto t_sync = Clock::now();
      syncSceneToRender(&render, &bench.scene);
      const auto t1 = Clock::now();
      total_samples.push_back(elapsedMs(t0, t1));
      sync_samples.push_back(elapsedMs(t_sync, t1));
    }
    const uint32_t r1 = render.meshDrawListRebuildCount();
    printStats(label, iters, computeStats(total_samples), r1 - r0);
    printStats(sync_label, iters, computeStats(sync_samples), r1 - r0);
  };

  // 4. Partial-dirty active toggle (1% and 5%).
  runActiveToggleDirty("active_toggle_1pct_total", "active_toggle_1pct_sync",
                       1, 3, 20);
  runActiveToggleDirty("active_toggle_5pct_total", "active_toggle_5pct_sync",
                       5, 3, 15);

  g_runtime_global_context.m_logger_system.reset();
  return 0;
}
