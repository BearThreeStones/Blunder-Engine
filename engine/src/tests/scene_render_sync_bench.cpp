#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/pick/pick_instance_buffer.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/cpu_skinning.h"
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
#include <cstdlib>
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
  std::printf("%-32s iters=%3zu  median=%8.4f ms  mean=%8.4f ms  p95=%8.4f ms  min=%8.4f ms  max=%8.4f ms  rebuilds=%u\n",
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

void runHotSystemsBench(const char* mode_label, Blunder::JobSystem* jobs,
                        bool with_gpu_stubs) {
  using namespace Blunder;
  BenchScene bench = buildBenchScene();
  bench.scene.setJobSystem(jobs);
  RenderSystem render;
  render.setJobSystem(jobs);
  if (with_gpu_stubs) {
    for (const auto& mesh : bench.meshes) {
      render.registerGpuMeshForHeadlessTest(
          mesh.get(), GpuMesh::createNullBackendStub(3u, true));
    }
  }

  std::printf("\n--- %s (workers=%d) ---\n", mode_label,
              jobs != nullptr ? static_cast<int>(jobs->dedicatedWorkerCount())
                              : -1);

  syncSceneToRender(&render, &bench.scene);

  // 1. transform_propagate_full (100% dirty).
  {
    constexpr size_t kWarmup = 3;
    constexpr size_t kIters = 15;
    for (size_t w = 0; w < kWarmup; ++w) {
      for (uint32_t k = 0; k < kNumMeshRenderers; ++k) {
        bench.scene.getEntity(bench.mesh_entities[k])
            ->setPosition(Vec3(static_cast<float>(w), static_cast<float>(k), 0.0f));
      }
      bench.scene.markTransformsDirty();
      bench.scene.ensureWorldMatrices();
      (void)bench.scene.consumeChangedMeshWorldIds();
    }
    std::vector<double> samples;
    samples.reserve(kIters);
    for (size_t i = 0; i < kIters; ++i) {
      for (uint32_t k = 0; k < kNumMeshRenderers; ++k) {
        bench.scene.getEntity(bench.mesh_entities[k])
            ->setPosition(Vec3(static_cast<float>(i + 10u), static_cast<float>(k), 0.0f));
      }
      bench.scene.markTransformsDirty();
      const auto t0 = Clock::now();
      bench.scene.ensureWorldMatrices();
      const auto t1 = Clock::now();
      (void)bench.scene.consumeChangedMeshWorldIds();
      samples.push_back(elapsedMs(t0, t1));
    }
    printStats("transform_propagate_full", kIters, computeStats(samples), 0u);
  }

  // 2. transform_propagate_25pct & 3. render_pose_patch_25pct.
  {
    constexpr size_t kWarmup = 3;
    constexpr size_t kIters = 15;
    const uint32_t count = kNumMeshRenderers / 4u;
    const uint32_t stride = 4u;
    float phase = 0.0f;
    for (size_t w = 0; w < kWarmup; ++w) {
      phase += 0.25f;
      for (uint32_t k = 0; k < count; ++k) {
        bench.scene.getEntity(bench.mesh_entities[k * stride])
            ->setPosition(Vec3(phase, static_cast<float>(k), 0.0f));
      }
      bench.scene.markTransformsDirty();
      bench.scene.ensureWorldMatrices();
      syncSceneToRender(&render, &bench.scene);
    }
    std::vector<double> prop_samples;
    std::vector<double> sync_samples;
    prop_samples.reserve(kIters);
    sync_samples.reserve(kIters);
    const uint32_t r0 = render.meshDrawListRebuildCount();
    for (size_t i = 0; i < kIters; ++i) {
      phase += 0.25f;
      for (uint32_t k = 0; k < count; ++k) {
        bench.scene.getEntity(bench.mesh_entities[k * stride])
            ->setPosition(Vec3(phase, static_cast<float>(k), 0.0f));
      }
      bench.scene.markTransformsDirty();
      const auto t0 = Clock::now();
      bench.scene.ensureWorldMatrices();
      const auto t1 = Clock::now();
      syncSceneToRender(&render, &bench.scene);
      const auto t2 = Clock::now();
      prop_samples.push_back(elapsedMs(t0, t1));
      sync_samples.push_back(elapsedMs(t1, t2));
    }
    const uint32_t r1 = render.meshDrawListRebuildCount();
    printStats("transform_propagate_25pct", kIters, computeStats(prop_samples),
               0u);
    printStats("render_pose_patch_25pct", kIters, computeStats(sync_samples),
               r1 - r0);
  }

  // 4. render_build_forward_opaque & render_build_sorted_transparent.
  {
    auto stub_mesh = GpuMesh::createNullBackendStub(3u, false);
    auto op_mat = makeBenchMaterial(500u);
    auto tr_mat = makeBenchMaterial(501u);
    tr_mat->setAlphaMode(cgltf_alpha_mode_blend);
    RenderDrawTable table;
    RenderDrawTextures tex{};
    AABB local_b{Vec3(-1.0f), Vec3(1.0f)};
    constexpr uint32_t kDrawN = 4096u;
    for (uint32_t i = 0; i < kDrawN; ++i) {
      const Mat4 m = composeLocalMatrix(
          Vec3(static_cast<float>(i % 64u), static_cast<float>(i / 64u),
               static_cast<float>(i % 16u)),
          glm::identity<Quat>(), Vec3(1.0f));
      table.addOpaque(stub_mesh.get(), op_mat, tex, m, 0.5f,
                      cgltf_alpha_mode_opaque, false, {},
                      makeEntityId(i + 1u, 1u), &local_b);
      table.addTransparent(stub_mesh.get(), tr_mat, tex, m, 0.5f, false, {},
                           makeEntityId(kDrawN + i + 1u, 1u), &local_b);
    }

    eastl::vector<ForwardOpaqueDraw> op_out;
    eastl::vector<ForwardOpaqueDraw> tr_out;
    eastl::vector<TransparentSortEntry> tr_scratch;
    const glm::vec3 cam(0.0f, 5.0f, -20.0f);
    for (int w = 0; w < 3; ++w) {
      op_out.clear();
      table.buildForwardOpaqueDraws(op_out, jobs);
      tr_out.clear();
      table.buildSortedTransparentDraws(cam, tr_out, tr_scratch, true, jobs);
    }
    std::vector<double> op_samples;
    std::vector<double> tr_samples;
    constexpr size_t kIters = 20;
    for (size_t i = 0; i < kIters; ++i) {
      op_out.clear();
      const auto t0 = Clock::now();
      table.buildForwardOpaqueDraws(op_out, jobs);
      const auto t1 = Clock::now();
      tr_out.clear();
      table.buildSortedTransparentDraws(cam, tr_out, tr_scratch, true, jobs);
      const auto t2 = Clock::now();
      op_samples.push_back(elapsedMs(t0, t1));
      tr_samples.push_back(elapsedMs(t1, t2));
    }
    printStats("render_build_forward_opaque", kIters, computeStats(op_samples),
               0u);
    printStats("render_build_sorted_transparent", kIters,
               computeStats(tr_samples), 0u);
  }

  // 5. pick_rebuild & pick_sync_25pct.
  {
    PickInstanceBuffer pick;
    constexpr size_t kIters = 15;
    for (int w = 0; w < 3; ++w) {
      pick.rebuild(bench.scene, with_gpu_stubs ? &render : nullptr, jobs);
    }
    std::vector<double> rb_samples;
    rb_samples.reserve(kIters);
    for (size_t i = 0; i < kIters; ++i) {
      const auto t0 = Clock::now();
      pick.rebuild(bench.scene, with_gpu_stubs ? &render : nullptr, jobs);
      const auto t1 = Clock::now();
      rb_samples.push_back(elapsedMs(t0, t1));
    }
    printStats("pick_rebuild", kIters, computeStats(rb_samples), 0u);

    const uint32_t count = kNumMeshRenderers / 4u;
    float phase = 10.0f;
    std::vector<double> sync_samples;
    sync_samples.reserve(kIters);
    for (size_t i = 0; i < kIters; ++i) {
      phase += 0.5f;
      for (uint32_t k = 0; k < count; ++k) {
        bench.scene.getEntity(bench.mesh_entities[k * 4u])
            ->setPosition(Vec3(phase, static_cast<float>(k), 0.0f));
      }
      bench.scene.markTransformsDirty();
      bench.scene.ensureWorldMatrices();
      const auto t0 = Clock::now();
      (void)pick.syncIncremental(bench.scene,
                                 with_gpu_stubs ? &render : nullptr, jobs);
      const auto t1 = Clock::now();
      sync_samples.push_back(elapsedMs(t0, t1));
    }
    printStats("pick_sync_25pct", kIters, computeStats(sync_samples), 0u);
  }

  // 6. cpu_skinning_16k_verts.
  {
    constexpr uint32_t kVerts = 16384u;
    constexpr uint32_t kBones = 32u;
    Skeleton skel;
    for (uint32_t b = 0; b < kBones; ++b) {
      char bname[32];
      std::snprintf(bname, sizeof(bname), "B_%u", b);
      skel.addBone(bname, b == 0u ? -1 : static_cast<int>(b - 1u));
      BoneTransform tr{};
      tr.translation = Vec3(0.0f, 0.25f, 0.0f);
      skel.setBoneRestLocal(b, tr);
      tr.rotation = glm::angleAxis(0.05f * static_cast<float>(b),
                                   Vec3(0.0f, 1.0f, 0.0f));
      skel.setBonePoseLocal(b, tr);
    }
    skel.rebuildInverseBindsFromRest();
    skel.rebuildPoseBuffers();

    MeshSkinData skin;
    skin.joint_to_bone.resize(kBones);
    for (uint32_t b = 0; b < kBones; ++b) {
      skin.joint_to_bone[b] = static_cast<int>(b);
    }
    skin.influences.resize(kVerts);
    eastl::vector<MeshVertex> bind_verts(kVerts);
    for (uint32_t i = 0; i < kVerts; ++i) {
      bind_verts[i].position =
          Vec3(static_cast<float>(i % 128u), static_cast<float>(i / 128u), 0.0f);
      bind_verts[i].normal = Vec3(0.0f, 0.0f, 1.0f);
      for (int s = 0; s < 4; ++s) {
        skin.influences[i].joint_indices[s] = static_cast<int>((i + s) % kBones);
        skin.influences[i].weights[s] = 0.25f;
      }
    }
    eastl::vector<MeshVertex> out_verts;
    for (int w = 0; w < 3; ++w) {
      applyCpuSkinning(skel, skin, bind_verts, out_verts, jobs);
    }
    constexpr size_t kIters = 20;
    std::vector<double> samples;
    samples.reserve(kIters);
    for (size_t i = 0; i < kIters; ++i) {
      const auto t0 = Clock::now();
      applyCpuSkinning(skel, skin, bind_verts, out_verts, jobs);
      const auto t1 = Clock::now();
      samples.push_back(elapsedMs(t0, t1));
    }
    printStats("cpu_skinning_16k_verts", kIters, computeStats(samples), 0u);
  }
}

}  // namespace

int main(int argc, char** argv) {
  using namespace Blunder;
  bool with_gpu_stubs = false;
  bool compare_workers = false;
  int explicit_workers = -1;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--with-gpu-stubs") == 0) {
      with_gpu_stubs = true;
    } else if (std::strcmp(argv[i], "--compare-workers") == 0) {
      compare_workers = true;
    } else if (std::strcmp(argv[i], "--workers") == 0 && i + 1 < argc) {
      explicit_workers = std::atoi(argv[++i]);
    }
  }

  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  std::printf("scene_render_sync_bench\n");
  std::printf("entities=%u  unique_meshes=%u  unique_materials=%u  gpu_stubs=%d\n",
              kNumMeshRenderers, kNumUniqueMeshes, kNumUniqueMaterials,
              with_gpu_stubs ? 1 : 0);

  if (compare_workers) {
    runHotSystemsBench("serial", nullptr, with_gpu_stubs);
    JobSystem pool;
    const uint32_t workers =
        (explicit_workers >= 0) ? static_cast<uint32_t>(explicit_workers)
                                : JobSystem::defaultDedicatedWorkerCount();
    pool.initialize(workers);
    runHotSystemsBench("parallel", &pool, with_gpu_stubs);
    pool.shutdown();
  } else if (explicit_workers >= 0) {
    JobSystem pool;
    pool.initialize(static_cast<uint32_t>(explicit_workers));
    runHotSystemsBench("explicit", &pool, with_gpu_stubs);
    pool.shutdown();
  } else {
    runHotSystemsBench("serial", nullptr, with_gpu_stubs);
  }

  g_runtime_global_context.m_logger_system.reset();
  return 0;
}
