#include "runtime/core/log/log_system.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/gpu_driven/gpu_driven_renderer.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/pick/pick_instance_buffer.h"
#include "runtime/function/render/render_draw_table.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/shadow/mesh_shadow_system.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_pipeline.h"
#include "runtime/function/scene/cpu_skinning.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/function/scene/transform_hierarchy.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

int g_failures = 0;

void expectTrue(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", label);
    ++g_failures;
  }
}

bool memEqual(const void* a, const void* b, size_t bytes) {
  return std::memcmp(a, b, bytes) == 0;
}

template <typename T>
bool vecEqualBits(const eastl::vector<T>& a, const eastl::vector<T>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  if (a.empty()) {
    return true;
  }
  return memEqual(a.data(), b.data(), a.size() * sizeof(T));
}

bool forwardDrawEqualBits(const Blunder::ForwardOpaqueDraw& a,
                          const Blunder::ForwardOpaqueDraw& b,
                          bool compare_buffer_ptrs = true) {
  const bool vb_ok = compare_buffer_ptrs
                         ? (a.vertex_buffer == b.vertex_buffer)
                         : ((a.vertex_buffer != nullptr) ==
                            (b.vertex_buffer != nullptr));
  const bool ib_ok = compare_buffer_ptrs
                         ? (a.index_buffer == b.index_buffer)
                         : ((a.index_buffer != nullptr) ==
                            (b.index_buffer != nullptr));
  if (a.slot_index != b.slot_index || !vb_ok || !ib_ok ||
      a.index_count != b.index_count || a.material != b.material ||
      a.base_color_texture != b.base_color_texture ||
      a.metallic_roughness_texture != b.metallic_roughness_texture ||
      a.normal_texture != b.normal_texture ||
      a.occlusion_texture != b.occlusion_texture ||
      !memEqual(&a.alpha_cutoff, &b.alpha_cutoff, sizeof(float)) ||
      a.alpha_mode != b.alpha_mode || a.double_sided != b.double_sided ||
      a.entity_id != b.entity_id) {
    return false;
  }
  if (!memEqual(&a.model, &b.model, sizeof(glm::mat4)) ||
      !memEqual(&a.normal_matrix, &b.normal_matrix, sizeof(glm::mat4))) {
    return false;
  }
  return vecEqualBits(a.gpu_bone_palette, b.gpu_bone_palette);
}

bool forwardDrawVecEqualBits(
    const eastl::vector<Blunder::ForwardOpaqueDraw>& a,
    const eastl::vector<Blunder::ForwardOpaqueDraw>& b,
    bool compare_buffer_ptrs = true) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (!forwardDrawEqualBits(a[i], b[i], compare_buffer_ptrs)) {
      return false;
    }
  }
  return true;
}

Blunder::Quat makeDeterministicQuat(std::mt19937& rng) {
  std::uniform_real_distribution<float> angle_dist(-3.1415926f, 3.1415926f);
  std::uniform_real_distribution<float> axis_dist(-1.0f, 1.0f);
  glm::vec3 axis(axis_dist(rng), axis_dist(rng), axis_dist(rng));
  const float len = glm::length(axis);
  if (len < 1e-4f) {
    axis = glm::vec3(0.0f, 1.0f, 0.0f);
  } else {
    axis /= len;
  }
  return glm::angleAxis(angle_dist(rng), axis);
}

Blunder::Vec3 makeDeterministicVec3(std::mt19937& rng, float lo, float hi) {
  std::uniform_real_distribution<float> dist(lo, hi);
  return Blunder::Vec3(dist(rng), dist(rng), dist(rng));
}

eastl::shared_ptr<Blunder::MaterialAsset> makeMaterial(
    const char* path, cgltf_alpha_mode mode = cgltf_alpha_mode_opaque) {
  using namespace Blunder;
  Asset::Meta meta{};
  meta.virtual_path = path;
  auto mat = eastl::make_shared<MaterialAsset>(eastl::move(meta));
  mat->setAlphaMode(mode);
  if (mode == cgltf_alpha_mode_blend) {
    mat->setBaseColorFactor(glm::vec4(1.0f, 1.0f, 1.0f, 0.5f));
  }
  return mat;
}

eastl::shared_ptr<Blunder::MeshAsset> makeMesh(
    const char* path, eastl::shared_ptr<Blunder::MaterialAsset> mat,
    const Blunder::Vec3& min_b = Blunder::Vec3(-0.5f, -0.5f, -0.5f),
    const Blunder::Vec3& max_b = Blunder::Vec3(0.5f, 0.5f, 0.5f)) {
  using namespace Blunder;
  MeshVertex v0{};
  MeshVertex v1{};
  MeshVertex v2{};
  v0.position = min_b;
  v1.position = Vec3(max_b.x, min_b.y, min_b.z);
  v2.position = max_b;
  Asset::Meta meta{};
  meta.virtual_path = path;
  return eastl::make_shared<MeshAsset>(
      eastl::move(meta), eastl::vector<MeshVertex>{v0, v1, v2},
      eastl::vector<uint32_t>{0u, 1u, 2u}, AssetHandle{}, eastl::move(mat));
}

struct WorkerMode {
  int workers;  // -1 => nullptr
  const char* name;
};

constexpr WorkerMode kWorkerModes[] = {
    {-1, "nullptr"},
    {0, "0w"},
    {1, "1w"},
    {2, "2w"},
    {4, "4w"},
    {8, "8w"},
};

class ScopedJobSystem {
 public:
  explicit ScopedJobSystem(int workers) : m_has_pool(workers >= 0) {
    if (m_has_pool) {
      m_pool.initialize(static_cast<uint32_t>(workers));
    }
  }
  ~ScopedJobSystem() {
    if (m_has_pool) {
      m_pool.shutdown();
    }
  }
  Blunder::JobSystem* get() { return m_has_pool ? &m_pool : nullptr; }

 private:
  bool m_has_pool{false};
  Blunder::JobSystem m_pool;
};

// Minimal headless IPickGpuSink capturing uploaded shadow buffer bytes.
class FakePickGpuSink final : public Blunder::IPickGpuSink {
 public:
  uint64_t createBuffer(size_t byte_size) override {
    const uint64_t handle = m_next_handle++;
    m_buffers[handle].assign(byte_size, 0u);
    return handle;
  }
  void destroyBuffer(uint64_t handle) override { m_buffers.erase(handle); }
  void uploadRanges(uint64_t handle, const Blunder::PickGpuUploadRange* ranges,
                    size_t count) override {
    auto it = m_buffers.find(handle);
    if (it == m_buffers.end()) {
      ++violations;
      return;
    }
    std::vector<uint8_t>& buf = it->second;
    for (size_t i = 0; i < count; ++i) {
      if (ranges[i].offset + ranges[i].size > buf.size()) {
        ++violations;
        continue;
      }
      if (ranges[i].size > 0 && ranges[i].data != nullptr) {
        std::memcpy(buf.data() + ranges[i].offset, ranges[i].data,
                    ranges[i].size);
      }
    }
    last_uploaded_handle = handle;
  }
  bool isTimelineReached(uint64_t timeline_value) const override {
    return timeline_value <= completed_timeline;
  }
  void waitTimeline(uint64_t timeline_value) override {
    if (timeline_value > completed_timeline) {
      completed_timeline = timeline_value;
    }
  }
  const std::vector<uint8_t>* bufferBytes(uint64_t handle) const {
    auto it = m_buffers.find(handle);
    return it == m_buffers.end() ? nullptr : &it->second;
  }

  uint64_t m_next_handle{1u};
  uint64_t completed_timeline{0u};
  uint64_t last_uploaded_handle{0u};
  uint32_t violations{0u};
  std::unordered_map<uint64_t, std::vector<uint8_t>> m_buffers;
};

// ============================================================================
// Suite 1: TransformHierarchy & SceneInstance equivalence
// ============================================================================

struct TransformSnapshot {
  eastl::vector<Blunder::Mat4> worlds;
  eastl::vector<Blunder::EntityId> changed_meshes;
  eastl::vector<Blunder::EntityId> mesh_world_log;
  eastl::vector<Blunder::EntityId> changed_colliders;
  uint64_t mesh_world_gen{0};
};

void populateHierarchyScene(
    Blunder::SceneInstance& scene,
    eastl::shared_ptr<Blunder::MeshAsset> mesh,
    eastl::shared_ptr<Blunder::MaterialAsset> mat, uint32_t mode,
    uint32_t count, eastl::vector<Blunder::EntityId>& out_ids,
    uint32_t seed) {
  using namespace Blunder;
  std::mt19937 rng(seed);
  out_ids.clear();
  out_ids.reserve(count);

  if (mode == 0u) {
    // Wide flat forest (all depth 0).
    for (uint32_t i = 0; i < count; ++i) {
      const Vec3 pos = makeDeterministicVec3(rng, -100.0f, 100.0f);
      const Quat rot = makeDeterministicQuat(rng);
      const Vec3 scl = makeDeterministicVec3(rng, 0.25f, 3.0f);
      const EntityId id = scene.createEntity("Flat", pos, rot, scl);
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      mr.material = mat;
      scene.setMeshRenderer(id, eastl::move(mr));
      if ((i % 4u) == 0u) {
        scene.setCollider(id, ColliderComponent{});
      }
      out_ids.push_back(id);
    }
  } else if (mode == 1u) {
    // Deep chain.
    EntityId parent = k_invalid_entity_id;
    for (uint32_t i = 0; i < count; ++i) {
      const Vec3 pos = makeDeterministicVec3(rng, -2.0f, 2.0f);
      const Quat rot = makeDeterministicQuat(rng);
      const Vec3 scl(1.0f + 0.001f * static_cast<float>(i % 7u));
      const EntityId id = scene.createEntity("Chain", pos, rot, scl, parent);
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      mr.material = mat;
      scene.setMeshRenderer(id, eastl::move(mr));
      out_ids.push_back(id);
      parent = id;
    }
  } else {
    // Wide-and-deep unbalanced tree: roots -> groups -> leaves -> 4th level +
    // skewed subtrees up to depth 32.
    const uint32_t roots = std::min(50u, count);
    eastl::vector<EntityId> groups;
    for (uint32_t r = 0; r < roots && out_ids.size() < count; ++r) {
      const EntityId root_id = scene.createEntity(
          "Root", makeDeterministicVec3(rng, -50.0f, 50.0f),
          makeDeterministicQuat(rng), makeDeterministicVec3(rng, 0.5f, 2.0f));
      out_ids.push_back(root_id);
      const uint32_t group_n = 10u;
      for (uint32_t g = 0; g < group_n && out_ids.size() < count; ++g) {
        const EntityId g_id = scene.createEntity(
            "Group", makeDeterministicVec3(rng, -10.0f, 10.0f),
            makeDeterministicQuat(rng), Vec3(1.0f), root_id);
        groups.push_back(g_id);
        out_ids.push_back(g_id);
      }
    }
    EntityId skew_parent = groups.empty() ? k_invalid_entity_id : groups[0];
    uint32_t i = 0;
    while (out_ids.size() < count) {
      EntityId parent_id =
          groups.empty() ? k_invalid_entity_id : groups[i % groups.size()];
      if ((i % 10u) == 9u && out_ids.size() > 1u) {
        parent_id = out_ids.back();
      } else if ((i % 300u) == 150u && isValid(skew_parent)) {
        parent_id = skew_parent;
      }
      const EntityId id = scene.createEntity(
          "Node", makeDeterministicVec3(rng, -20.0f, 20.0f),
          makeDeterministicQuat(rng), makeDeterministicVec3(rng, 0.5f, 2.0f),
          parent_id);
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      mr.material = mat;
      scene.setMeshRenderer(id, eastl::move(mr));
      if ((i % 5u) == 0u) {
        scene.setCollider(id, ColliderComponent{});
      }
      out_ids.push_back(id);
      if ((i % 300u) == 150u) {
        skew_parent = id;
      }
      ++i;
    }
  }
}

TransformSnapshot runTransformScenario(
    Blunder::JobSystem* jobs,
    eastl::shared_ptr<Blunder::MeshAsset> mesh,
    eastl::shared_ptr<Blunder::MaterialAsset> mat, uint32_t topo_mode,
    uint32_t count, uint32_t dirty_pct, bool non_identity_root,
    bool with_mutations) {
  using namespace Blunder;
  SceneInstance scene;
  scene.setJobSystem(jobs);
  if (non_identity_root) {
    std::mt19937 root_rng(999u);
    scene.setRootTransform(Vec3(12.5f, -7.25f, 3.0f),
                           makeDeterministicQuat(root_rng),
                           Vec3(1.5f, 0.75f, 2.0f));
  }

  eastl::vector<EntityId> ids;
  populateHierarchyScene(scene, mesh, mat, topo_mode, count, ids, 1337u);
  scene.ensureWorldMatrices();
  (void)scene.consumeChangedMeshWorldIds();
  (void)scene.consumeChangedColliderWorldIds();
  const uint64_t gen_before = scene.meshWorldGeneration();

  std::mt19937 rng(4242u);
  if (dirty_pct > 0u && !ids.empty()) {
    const uint32_t dirty_n =
        std::max(1u, static_cast<uint32_t>((ids.size() * dirty_pct) / 100u));
    const uint32_t stride =
        std::max(1u, static_cast<uint32_t>(ids.size() / dirty_n));
    for (uint32_t k = 0; k < dirty_n; ++k) {
      const size_t idx = (static_cast<size_t>(k) * stride) % ids.size();
      if (Entity* ent = scene.getEntity(ids[idx])) {
        ent->setPosition(makeDeterministicVec3(rng, -40.0f, 40.0f));
        ent->setRotation(makeDeterministicQuat(rng));
        ent->setScale(makeDeterministicVec3(rng, 0.25f, 2.5f));
        if (with_mutations && (k % 17u) == 0u) {
          ent->setEnabled((k % 34u) != 0u);
        }
      }
    }
    scene.markTransformsDirty();
  }

  if (with_mutations && ids.size() > 64u) {
    // Reparent several nodes shallower & deeper.
    scene.setEntityParent(ids[10], k_invalid_entity_id);
    scene.setEntityParent(ids[20], ids[5]);
    scene.setEntityParent(ids[30], ids[1]);
    // Soft-delete & restore.
    scene.softDeleteEntity(ids[40]);
    scene.softDeleteEntity(ids[41]);
    scene.restoreEntity(ids[41]);
    // Hard destroy + slot reuse (generation bump).
    const EntityId destroyed_id = ids[50];
    scene.destroyEntity(destroyed_id);
    const EntityId recycled = scene.createEntity(
        "Recycled", Vec3(3.0f, 4.0f, 5.0f), glm::identity<Quat>(), Vec3(1.0f),
        ids[2]);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(recycled, eastl::move(mr));
    ids[50] = recycled;
  }

  scene.ensureWorldMatrices();

  TransformSnapshot snap;
  snap.worlds.reserve(ids.size());
  for (EntityId id : ids) {
    snap.worlds.push_back(scene.getWorldMatrix(id));
  }
  snap.changed_meshes = scene.consumeChangedMeshWorldIds();
  snap.changed_colliders = scene.consumeChangedColliderWorldIds();
  snap.mesh_world_gen = scene.meshWorldGeneration();
  (void)scene.collectMeshWorldChangesSince(gen_before, snap.mesh_world_log);
  return snap;
}

void testTransformHierarchyEquivalence() {
  using namespace Blunder;
  auto mat = makeMaterial("assets/test/th.mat");
  auto mesh = makeMesh("assets/test/th.mesh", mat);

  // Boundary sizes on wide flat forest.
  const uint32_t boundary_sizes[] = {0u, 1u, 255u, 256u, 257u, 10000u};
  for (uint32_t n : boundary_sizes) {
    const TransformSnapshot ref =
        runTransformScenario(nullptr, mesh, mat, 0u, n, 100u, false, false);
    for (const WorkerMode& wm : kWorkerModes) {
      if (wm.workers < 0) {
        continue;
      }
      ScopedJobSystem js(wm.workers);
      const TransformSnapshot got =
          runTransformScenario(js.get(), mesh, mat, 0u, n, 100u, false, false);
      expectTrue("TH flat worlds bitwise equal",
                 vecEqualBits(ref.worlds, got.worlds));
      expectTrue("TH flat changed meshes exact order",
                 vecEqualBits(ref.changed_meshes, got.changed_meshes));
      expectTrue("TH flat world log exact order",
                 vecEqualBits(ref.mesh_world_log, got.mesh_world_log));
      expectTrue("TH flat colliders exact order",
                 vecEqualBits(ref.changed_colliders, got.changed_colliders));
      expectTrue("TH flat gen equal",
                 ref.mesh_world_gen == got.mesh_world_gen);
    }
  }

  // Deep chain (512 levels).
  {
    const TransformSnapshot ref =
        runTransformScenario(nullptr, mesh, mat, 1u, 512u, 25u, true, false);
    for (const WorkerMode& wm : kWorkerModes) {
      if (wm.workers < 0) {
        continue;
      }
      ScopedJobSystem js(wm.workers);
      const TransformSnapshot got =
          runTransformScenario(js.get(), mesh, mat, 1u, 512u, 25u, true, false);
      expectTrue("TH deep chain worlds bitwise equal",
                 vecEqualBits(ref.worlds, got.worlds));
      expectTrue("TH deep chain gen equal",
                 ref.mesh_world_gen == got.mesh_world_gen);
    }
  }

  // Wide-and-deep unbalanced tree with partial dirty percentages + mutations.
  const uint32_t dirty_pcts[] = {1u, 5u, 25u, 50u, 100u};
  for (uint32_t pct : dirty_pcts) {
    const bool mutate = (pct == 25u);
    const TransformSnapshot ref = runTransformScenario(
        nullptr, mesh, mat, 2u, 10550u, pct, mutate, mutate);
    for (const WorkerMode& wm : kWorkerModes) {
      if (wm.workers < 0) {
        continue;
      }
      ScopedJobSystem js(wm.workers);
      const TransformSnapshot got = runTransformScenario(
          js.get(), mesh, mat, 2u, 10550u, pct, mutate, mutate);
      expectTrue("TH tree worlds bitwise equal",
                 vecEqualBits(ref.worlds, got.worlds));
      expectTrue("TH tree changed meshes exact order",
                 vecEqualBits(ref.changed_meshes, got.changed_meshes));
      expectTrue("TH tree world log exact order",
                 vecEqualBits(ref.mesh_world_log, got.mesh_world_log));
      expectTrue("TH tree colliders exact order",
                 vecEqualBits(ref.changed_colliders, got.changed_colliders));
      expectTrue("TH tree gen equal",
                 ref.mesh_world_gen == got.mesh_world_gen);
    }
  }

  // Uninitialized JobSystem and explicit nullptr override when global pool exists.
  {
    auto global_pool = eastl::make_unique<JobSystem>();
    global_pool->initialize(4u);
    g_runtime_global_context.m_job_system = eastl::move(global_pool);

    JobSystem uninit_js;
    const TransformSnapshot ref =
        runTransformScenario(nullptr, mesh, mat, 0u, 1024u, 100u, true, false);
    const TransformSnapshot uninit =
        runTransformScenario(&uninit_js, mesh, mat, 0u, 1024u, 100u, true, false);
    expectTrue("TH uninit JobSystem matches serial",
               vecEqualBits(ref.worlds, uninit.worlds));

    SceneInstance override_scene;
    override_scene.setJobSystem(nullptr);
    expectTrue("SceneInstance nullptr override respected",
               override_scene.resolveJobSystem() == nullptr);
    override_scene.clearJobSystemOverride();
    expectTrue("SceneInstance clear override restores global",
               override_scene.resolveJobSystem() ==
                   g_runtime_global_context.m_job_system.get());

    g_runtime_global_context.m_job_system->shutdown();
    g_runtime_global_context.m_job_system.reset();
  }
}

// ============================================================================
// Suite 2: RenderDrawTable extraction & updatePosesBatch equivalence
// ============================================================================

void populateDrawTable(Blunder::RenderDrawTable& table, uint32_t opaque_n,
                       uint32_t trans_n, uint32_t gpu_n,
                       Blunder::GpuMesh* valid_mesh,
                       const eastl::shared_ptr<Blunder::MaterialAsset>& op_mat,
                       const eastl::shared_ptr<Blunder::MaterialAsset>& tr_mat,
                       eastl::vector<Blunder::EntityId>& out_opaque_ids,
                       eastl::vector<Blunder::EntityId>& out_trans_ids,
                       eastl::vector<Blunder::EntityId>& out_gpu_ids) {
  using namespace Blunder;
  std::mt19937 rng(777u);
  AABB local_bounds{Vec3(-1.0f), Vec3(1.0f)};
  RenderDrawTextures tex{};
  uint32_t next_slot = 1u;

  out_opaque_ids.clear();
  for (uint32_t i = 0; i < opaque_n; ++i) {
    const EntityId id = makeEntityId(next_slot++, 1u);
    const Vec3 pos = makeDeterministicVec3(rng, -50.0f, 50.0f);
    const Quat rot = makeDeterministicQuat(rng);
    const Vec3 scl = makeDeterministicVec3(rng, 0.5f, 3.0f);
    const Mat4 model = composeLocalMatrix(pos, rot, scl);
    // Inject invalid/null-mesh draws every 37th entry to test compaction order.
    GpuMesh* mesh_ptr = ((i % 37u) == 11u) ? nullptr : valid_mesh;
    eastl::vector<glm::mat4> palette;
    if ((i % 29u) == 0u) {
      palette.push_back(glm::mat4(1.0f));
    }
    table.addOpaque(mesh_ptr, op_mat, tex, model, 0.5f,
                    cgltf_alpha_mode_opaque, (i % 3u) == 0u,
                    eastl::move(palette), id, &local_bounds);
    out_opaque_ids.push_back(id);
  }

  out_trans_ids.clear();
  for (uint32_t i = 0; i < trans_n; ++i) {
    const EntityId id = makeEntityId(next_slot++, 1u);
    // Force tied depths every 5th element to test deterministic tie-breaking.
    const float z = static_cast<float>((i % 5u == 0u) ? 10 : (i % 20u)) * 2.0f;
    const Vec3 pos(static_cast<float>(i % 13u), 0.0f, z);
    const Quat rot = makeDeterministicQuat(rng);
    const Vec3 scl(1.0f + 0.1f * static_cast<float>(i % 4u));
    const Mat4 model = composeLocalMatrix(pos, rot, scl);
    GpuMesh* mesh_ptr = ((i % 41u) == 7u) ? nullptr : valid_mesh;
    table.addTransparent(mesh_ptr, tr_mat, tex, model, 0.5f, false, {}, id,
                         &local_bounds);
    out_trans_ids.push_back(id);
  }

  out_gpu_ids.clear();
  for (uint32_t i = 0; i < gpu_n; ++i) {
    const EntityId id = makeEntityId(next_slot++, 1u);
    const Vec3 pos = makeDeterministicVec3(rng, -50.0f, 50.0f);
    const Quat rot = makeDeterministicQuat(rng);
    const Vec3 scl = makeDeterministicVec3(rng, 0.5f, 3.0f);
    const Mat4 model = composeLocalMatrix(pos, rot, scl);
    table.addGpuDriven(valid_mesh, op_mat, tex, model, 0.5f,
                       cgltf_alpha_mode_opaque, false, id, &local_bounds);
    out_gpu_ids.push_back(id);
  }
}

void testRenderDrawTableEquivalence() {
  using namespace Blunder;
  auto op_mat = makeMaterial("assets/test/op.mat", cgltf_alpha_mode_opaque);
  auto tr_mat = makeMaterial("assets/test/tr.mat", cgltf_alpha_mode_blend);
  auto stub_mesh = GpuMesh::createNullBackendStub(3u, true);

  const uint32_t counts[] = {0u, 1u, 255u, 256u, 257u, 4096u};
  for (uint32_t n : counts) {
    RenderDrawTable ref_table;
    eastl::vector<EntityId> op_ids, tr_ids, gpu_ids;
    populateDrawTable(ref_table, n, n, n, stub_mesh.get(), op_mat, tr_mat,
                      op_ids, tr_ids, gpu_ids);

    eastl::vector<ForwardOpaqueDraw> ref_op;
    ref_table.buildForwardOpaqueDraws(ref_op, nullptr);

    eastl::vector<ForwardOpaqueDraw> ref_tr;
    eastl::vector<TransparentSortEntry> ref_scratch;
    const glm::vec3 cam(0.0f, 2.0f, -10.0f);
    ref_table.buildSortedTransparentDraws(cam, ref_tr, ref_scratch, true,
                                          nullptr);

    // Prepare batch pose patches with duplicates (last-wins), stale generation,
    // and mixed unchanged/changed matrices across all three buckets.
    (void)ref_table.gpuDrivenCompatData();  // materialize compat for in-place check
    eastl::vector<RenderPosePatch> patches;
    std::mt19937 rng(2025u);
    for (uint32_t i = 0; i < n; ++i) {
      if ((i % 2u) == 0u) {
        const Mat4 m = composeLocalMatrix(makeDeterministicVec3(rng, -80.0f, 80.0f),
                                          makeDeterministicQuat(rng),
                                          makeDeterministicVec3(rng, 0.2f, 4.0f));
        patches.push_back(RenderPosePatch{op_ids[i], m});
        patches.push_back(RenderPosePatch{tr_ids[i], m});
        patches.push_back(RenderPosePatch{gpu_ids[i], m});
      } else if ((i % 7u) == 0u) {
        Mat4 unchanged(1.0f);
        if (ref_table.findModel(op_ids[i], unchanged)) {
          patches.push_back(RenderPosePatch{op_ids[i], unchanged});
        }
      }
    }
    if (n > 10u) {
      // Duplicate entity patch (last-wins).
      const Mat4 last_wins =
          glm::translate(glm::mat4(1.0f), glm::vec3(99.0f, 88.0f, 77.0f));
      patches.push_back(RenderPosePatch{op_ids[0], last_wins});
      patches.push_back(RenderPosePatch{gpu_ids[0], last_wins});
      // Stale generation handle must be ignored.
      const EntityId stale =
          makeEntityId(entitySlotIndex(gpu_ids[1]), 5u);
      patches.push_back(RenderPosePatch{stale, last_wins});
    }

    eastl::vector<RenderPosePatch> ref_changed_gpu;
    const bool ref_any = ref_table.updatePosesBatch(
        patches.data(), patches.size(), ref_changed_gpu, nullptr);

    if (n > 10u) {
      Mat4 check_m(1.0f);
      const Mat4 last_wins =
          glm::translate(glm::mat4(1.0f), glm::vec3(99.0f, 88.0f, 77.0f));
      expectTrue("RDT last-wins opaque",
                 ref_table.findModel(op_ids[0], check_m) &&
                     memEqual(&check_m, &last_wins, sizeof(Mat4)));
      expectTrue("RDT last-wins gpu-driven",
                 ref_table.findModel(gpu_ids[0], check_m) &&
                     memEqual(&check_m, &last_wins, sizeof(Mat4)));
      expectTrue("RDT stale generation ignored",
                 ref_table.findModel(gpu_ids[1], check_m) &&
                     !memEqual(&check_m, &last_wins, sizeof(Mat4)));
      expectTrue("RDT cleared palette on unskinned patch",
                 ref_table.opaqueBucket().bone_palettes[0].empty());
    }

    for (const WorkerMode& wm : kWorkerModes) {
      if (wm.workers < 0) {
        continue;
      }
      ScopedJobSystem js(wm.workers);
      RenderDrawTable got_table;
      eastl::vector<EntityId> g_op_ids, g_tr_ids, g_gpu_ids;
      populateDrawTable(got_table, n, n, n, stub_mesh.get(), op_mat, tr_mat,
                        g_op_ids, g_tr_ids, g_gpu_ids);

      eastl::vector<ForwardOpaqueDraw> got_op;
      got_table.buildForwardOpaqueDraws(got_op, js.get());
      expectTrue("RDT buildForwardOpaqueDraws bitwise equal",
                 forwardDrawVecEqualBits(ref_op, got_op));

      eastl::vector<ForwardOpaqueDraw> got_tr;
      eastl::vector<TransparentSortEntry> got_scratch;
      got_table.buildSortedTransparentDraws(cam, got_tr, got_scratch, true,
                                            js.get());
      expectTrue("RDT buildSortedTransparentDraws bitwise equal",
                 forwardDrawVecEqualBits(ref_tr, got_tr));

      (void)got_table.gpuDrivenCompatData();
      eastl::vector<RenderPosePatch> got_changed_gpu;
      const bool got_any = got_table.updatePosesBatch(
          patches.data(), patches.size(), got_changed_gpu, js.get());

      expectTrue("RDT updatePosesBatch any_changed equal", ref_any == got_any);
      expectTrue("RDT updatePosesBatch changed_gpu equal",
                 vecEqualBits(ref_changed_gpu, got_changed_gpu));
      expectTrue("RDT opaque models bitwise equal",
                 vecEqualBits(ref_table.opaqueBucket().models,
                              got_table.opaqueBucket().models));
      expectTrue("RDT opaque bounds bitwise equal",
                 vecEqualBits(ref_table.opaqueBucket().world_bounds,
                              got_table.opaqueBucket().world_bounds));
      expectTrue("RDT transparent models bitwise equal",
                 vecEqualBits(ref_table.transparentBucket().models,
                              got_table.transparentBucket().models));
      expectTrue("RDT transparent bounds bitwise equal",
                 vecEqualBits(ref_table.transparentBucket().world_bounds,
                              got_table.transparentBucket().world_bounds));
      expectTrue("RDT gpu-driven models bitwise equal",
                 vecEqualBits(ref_table.gpuDrivenBucket().models,
                              got_table.gpuDrivenBucket().models));
      expectTrue("RDT gpu-driven bounds bitwise equal",
                 vecEqualBits(ref_table.gpuDrivenBucket().world_bounds,
                              got_table.gpuDrivenBucket().world_bounds));
      const GpuDrivenDraw* ref_c = ref_table.gpuDrivenCompatData();
      const GpuDrivenDraw* got_c = got_table.gpuDrivenCompatData();
      bool compat_ok = true;
      for (size_t i = 0; i < got_table.gpuDrivenCount(); ++i) {
        if (!memEqual(&ref_c[i].model, &got_c[i].model, sizeof(glm::mat4))) {
          compat_ok = false;
          break;
        }
      }
      expectTrue("RDT gpuDrivenCompatData models bitwise equal", compat_ok);
    }
  }

  // Transparent sort strict-weak-ordering safety and cross-worker determinism
  // when draws contain NaN translations.
  {
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    RenderDrawTable nan_table;
    RenderDrawTextures tex{};
    AABB local_bounds{Vec3(-1.0f), Vec3(1.0f)};
    constexpr uint32_t kNanCount = 512u;
    for (uint32_t i = 0u; i < kNanCount; ++i) {
      const EntityId id = makeEntityId(i + 1u, 1u);
      Vec3 pos(static_cast<float>(i % 17u), 0.0f, static_cast<float>(i % 23u));
      if ((i % 19u) == 0u) {
        pos.x = qnan;
      } else if ((i % 31u) == 0u) {
        pos.z = qnan;
      }
      const Mat4 model = glm::translate(glm::mat4(1.0f), pos);
      nan_table.addTransparent(stub_mesh.get(), tr_mat, tex, model, 0.5f, false,
                               {}, id, &local_bounds);
    }
    const glm::vec3 cam(0.0f, 0.0f, -5.0f);
    eastl::vector<ForwardOpaqueDraw> ref_nan;
    eastl::vector<TransparentSortEntry> ref_scratch;
    nan_table.buildSortedTransparentDraws(cam, ref_nan, ref_scratch, false,
                                          nullptr);
    expectTrue("RDT NaN transparent sort count preserved",
               ref_nan.size() == kNanCount);
    // All finite draws must precede all NaN draws.
    bool seen_nan = false;
    bool order_ok = true;
    for (const ForwardOpaqueDraw& d : ref_nan) {
      const glm::vec3 delta = glm::vec3(d.model[3]) - cam;
      const bool is_nan = std::isnan(glm::dot(delta, delta));
      if (is_nan) {
        seen_nan = true;
      } else if (seen_nan) {
        order_ok = false;
        break;
      }
    }
    expectTrue("RDT NaN transparent draws sorted deterministically last",
               seen_nan && order_ok);

    for (const WorkerMode& wm : kWorkerModes) {
      if (wm.workers < 0) {
        continue;
      }
      ScopedJobSystem js(wm.workers);
      eastl::vector<ForwardOpaqueDraw> got_nan;
      eastl::vector<TransparentSortEntry> got_scratch;
      nan_table.buildSortedTransparentDraws(cam, got_nan, got_scratch, false,
                                            js.get());
      expectTrue("RDT NaN transparent sort bitwise equal",
                 forwardDrawVecEqualBits(ref_nan, got_nan));
    }
  }
}

// ============================================================================
// Suite 3: syncSceneToRender end-to-end incremental pose patch equivalence
// ============================================================================

void testSyncSceneToRenderIncrementalEquivalence() {
  using namespace Blunder;
  constexpr uint32_t kTotal = 2000u;
  auto op_mat = makeMaterial("assets/test/sync_op.mat", cgltf_alpha_mode_opaque);
  auto tr_mat = makeMaterial("assets/test/sync_tr.mat", cgltf_alpha_mode_blend);
  auto gpu_mesh_asset = makeMesh("assets/test/sync_gpu.mesh", op_mat);
  auto op_mesh_asset = makeMesh("assets/test/sync_op.mesh", op_mat);
  auto tr_mesh_asset = makeMesh("assets/test/sync_tr.mesh", tr_mat);

  auto runSync = [&](JobSystem* jobs,
                     eastl::vector<glm::mat4>& out_op_models,
                     eastl::vector<AABB>& out_op_bounds,
                     eastl::vector<glm::mat4>& out_tr_models,
                     eastl::vector<AABB>& out_tr_bounds,
                     eastl::vector<glm::mat4>& out_gpu_models,
                     eastl::vector<AABB>& out_gpu_bounds) {
    SceneInstance scene;
    scene.setJobSystem(jobs);
    RenderSystem render;
    render.setJobSystem(jobs);
    render.registerGpuMeshForHeadlessTest(
        gpu_mesh_asset.get(), GpuMesh::createNullBackendStub(3u, true));
    render.registerGpuMeshForHeadlessTest(
        op_mesh_asset.get(), GpuMesh::createNullBackendStub(3u, false));
    render.registerGpuMeshForHeadlessTest(
        tr_mesh_asset.get(), GpuMesh::createNullBackendStub(3u, false));

    eastl::vector<EntityId> ids;
    ids.reserve(kTotal);
    for (uint32_t i = 0; i < kTotal; ++i) {
      const EntityId id = scene.createEntity(
          "SyncEntity", Vec3(static_cast<float>(i), 0.0f, 0.0f),
          glm::identity<Quat>(), Vec3(1.0f));
      MeshRendererComponent mr{};
      if ((i % 3u) == 0u) {
        mr.mesh = gpu_mesh_asset;
        mr.material = op_mat;
      } else if ((i % 3u) == 1u) {
        mr.mesh = op_mesh_asset;
        mr.material = op_mat;
      } else {
        mr.mesh = tr_mesh_asset;
        mr.material = tr_mat;
      }
      scene.setMeshRenderer(id, eastl::move(mr));
      ids.push_back(id);
    }

    syncSceneToRender(&render, &scene);
    const uint32_t rebuilds_after_init = render.meshDrawListRebuildCount();

    // Mutate 500 entities (above parallel threshold).
    std::mt19937 rng(5150u);
    for (uint32_t i = 0; i < 500u; ++i) {
      Entity* e = scene.getEntity(ids[i * 4u]);
      e->setPosition(makeDeterministicVec3(rng, -50.0f, 50.0f));
      e->setRotation(makeDeterministicQuat(rng));
      e->setScale(makeDeterministicVec3(rng, 0.5f, 2.0f));
    }
    scene.markTransformsDirty();
    syncSceneToRender(&render, &scene);
    expectTrue("syncSceneToRender 500 dirty zero rebuilds",
               render.meshDrawListRebuildCount() == rebuilds_after_init);

    // Mutate 10 entities (below parallel threshold).
    for (uint32_t i = 0; i < 10u; ++i) {
      scene.setTransform(ids[i * 100u + 1u],
                         makeDeterministicVec3(rng, -20.0f, 20.0f),
                         makeDeterministicQuat(rng), Vec3(1.25f));
    }
    syncSceneToRender(&render, &scene);
    expectTrue("syncSceneToRender 10 dirty zero rebuilds",
               render.meshDrawListRebuildCount() == rebuilds_after_init);

    out_op_models = render.drawTable().opaqueBucket().models;
    out_op_bounds = render.drawTable().opaqueBucket().world_bounds;
    out_tr_models = render.drawTable().transparentBucket().models;
    out_tr_bounds = render.drawTable().transparentBucket().world_bounds;
    out_gpu_models = render.drawTable().gpuDrivenBucket().models;
    out_gpu_bounds = render.drawTable().gpuDrivenBucket().world_bounds;
  };

  eastl::vector<glm::mat4> ref_op_m, ref_tr_m, ref_gpu_m;
  eastl::vector<AABB> ref_op_b, ref_tr_b, ref_gpu_b;
  runSync(nullptr, ref_op_m, ref_op_b, ref_tr_m, ref_tr_b, ref_gpu_m, ref_gpu_b);

  const int workers_list[] = {0, 1, 4, 8};
  for (int w : workers_list) {
    ScopedJobSystem js(w);
    eastl::vector<glm::mat4> op_m, tr_m, gpu_m;
    eastl::vector<AABB> op_b, tr_b, gpu_b;
    runSync(js.get(), op_m, op_b, tr_m, tr_b, gpu_m, gpu_b);
    expectTrue("syncSceneToRender opaque models equal",
               vecEqualBits(ref_op_m, op_m));
    expectTrue("syncSceneToRender opaque bounds equal",
               vecEqualBits(ref_op_b, op_b));
    expectTrue("syncSceneToRender transparent models equal",
               vecEqualBits(ref_tr_m, tr_m));
    expectTrue("syncSceneToRender transparent bounds equal",
               vecEqualBits(ref_tr_b, tr_b));
    expectTrue("syncSceneToRender gpu models equal",
               vecEqualBits(ref_gpu_m, gpu_m));
    expectTrue("syncSceneToRender gpu bounds equal",
               vecEqualBits(ref_gpu_b, gpu_b));
  }
}

// ============================================================================
// Suite 4: PickInstanceBuffer rebuild & syncIncremental equivalence
// ============================================================================

void testPickInstanceBufferEquivalence() {
  using namespace Blunder;
  auto op_mat = makeMaterial("assets/test/pick.mat");
  auto mesh = makeMesh("assets/test/pick.mesh", op_mat, Vec3(-1.0f, -2.0f, -0.5f),
                       Vec3(2.0f, 1.5f, 3.0f));

  const uint32_t sizes[] = {0u, 1u, 255u, 256u, 257u, 511u, 512u, 513u, 5000u};
  for (uint32_t n : sizes) {
    SceneInstance scene;
    RenderSystem render;
    render.registerGpuMeshForHeadlessTest(
        mesh.get(), GpuMesh::createNullBackendStub(3u, true));
    eastl::vector<EntityId> ids;
    ids.reserve(n);
    std::mt19937 rng(31415u + n);
    for (uint32_t i = 0; i < n; ++i) {
      const Vec3 scl(
          ((i % 7u) == 0u ? -1.5f : 1.0f) + 0.1f * static_cast<float>(i % 5u),
          ((i % 11u) == 0u ? -0.75f : 2.0f),
          0.5f + 0.25f * static_cast<float>(i % 3u));
      const EntityId id = scene.createEntity(
          "PickObj", makeDeterministicVec3(rng, -50.0f, 50.0f),
          makeDeterministicQuat(rng), scl);
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      mr.material = op_mat;
      scene.setMeshRenderer(id, eastl::move(mr));
      ids.push_back(id);
    }
    scene.ensureWorldMatrices();

    PickInstanceBuffer ref_pick;
    FakePickGpuSink ref_sink;
    ref_pick.rebuild(scene, &render, nullptr);
    ref_pick.syncGpuWithSink(ref_sink);

    for (const WorkerMode& wm : kWorkerModes) {
      if (wm.workers < 0) {
        continue;
      }
      ScopedJobSystem js(wm.workers);
      PickInstanceBuffer got_pick;
      FakePickGpuSink got_sink;
      got_pick.rebuild(scene, &render, js.get());
      got_pick.syncGpuWithSink(got_sink);

      expectTrue("Pick rebuild gpuInstances bitwise equal",
                 vecEqualBits(ref_pick.gpuInstances(), got_pick.gpuInstances()));
      expectTrue("Pick rebuild worldBounds bitwise equal",
                 vecEqualBits(ref_pick.worldBounds(), got_pick.worldBounds()));
      expectTrue("Pick rebuild worldMatrices bitwise equal",
                 vecEqualBits(ref_pick.worldMatrices(), got_pick.worldMatrices()));
      expectTrue("Pick rebuild entityIds bitwise equal",
                 vecEqualBits(ref_pick.entityIds(), got_pick.entityIds()));
      expectTrue("Pick rebuild generation equal",
                 ref_pick.generation() == got_pick.generation());
      if (n > 0u) {
        const auto* rb = ref_sink.bufferBytes(ref_sink.last_uploaded_handle);
        const auto* gb = got_sink.bufferBytes(got_sink.last_uploaded_handle);
        expectTrue("Pick rebuild GPU shadow bytes equal",
                   rb != nullptr && gb != nullptr && rb->size() == gb->size() &&
                       memEqual(rb->data(), gb->data(), rb->size()));
      }
      expectTrue("Pick rebuild zero sink violations", got_sink.violations == 0u);
    }

    // Also test incremental sync (25% dirty transforms + state upsert/remove)
    // using a paired scene & pick buffer for exact delta comparison.
    if (n == 5000u) {
      for (const WorkerMode& wm : kWorkerModes) {
        if (wm.workers < 0) {
          continue;
        }
        ScopedJobSystem js(wm.workers);
        SceneInstance s_serial, s_par;
        s_serial.setJobSystem(nullptr);
        s_par.setJobSystem(js.get());
        RenderSystem r_serial, r_par;
        r_serial.registerGpuMeshForHeadlessTest(
            mesh.get(), GpuMesh::createNullBackendStub(3u, true));
        r_par.registerGpuMeshForHeadlessTest(
            mesh.get(), GpuMesh::createNullBackendStub(3u, true));
        eastl::vector<EntityId> s_ids, p_ids;
        std::mt19937 pair_rng(8080u);
        for (uint32_t i = 0; i < 2000u; ++i) {
          const Vec3 pos = makeDeterministicVec3(pair_rng, -30.0f, 30.0f);
          const Quat rot = makeDeterministicQuat(pair_rng);
          const Vec3 scl = makeDeterministicVec3(pair_rng, 0.5f, 2.0f);
          const EntityId sid = s_serial.createEntity("P", pos, rot, scl);
          const EntityId pid = s_par.createEntity("P", pos, rot, scl);
          MeshRendererComponent m1{};
          m1.mesh = mesh;
          m1.material = op_mat;
          s_serial.setMeshRenderer(sid, m1);
          s_par.setMeshRenderer(pid, m1);
          s_ids.push_back(sid);
          p_ids.push_back(pid);
        }
        s_serial.ensureWorldMatrices();
        s_par.ensureWorldMatrices();

        PickInstanceBuffer pb_s, pb_p;
        FakePickGpuSink sk_s, sk_p;
        pb_s.rebuild(s_serial, &r_serial, nullptr);
        pb_p.rebuild(s_par, &r_par, js.get());
        pb_s.syncGpuWithSink(sk_s);
        pb_p.syncGpuWithSink(sk_p);

        // Mutate 25% (500 entities) + remove + add (slot reuse).
        for (uint32_t k = 0; k < 500u; ++k) {
          const Vec3 np = makeDeterministicVec3(pair_rng, -60.0f, 60.0f);
          const Quat nr = makeDeterministicQuat(pair_rng);
          s_serial.getEntity(s_ids[k * 4u])->setPosition(np);
          s_serial.getEntity(s_ids[k * 4u])->setRotation(nr);
          s_par.getEntity(p_ids[k * 4u])->setPosition(np);
          s_par.getEntity(p_ids[k * 4u])->setRotation(nr);
        }
        s_serial.markTransformsDirty();
        s_par.markTransformsDirty();
        s_serial.destroyEntity(s_ids[1]);
        s_par.destroyEntity(p_ids[1]);
        const EntityId s_new = s_serial.createEntity(
            "Reused", Vec3(5.0f), glm::identity<Quat>(), Vec3(1.0f));
        const EntityId p_new = s_par.createEntity(
            "Reused", Vec3(5.0f), glm::identity<Quat>(), Vec3(1.0f));
        MeshRendererComponent nm{};
        nm.mesh = mesh;
        nm.material = op_mat;
        s_serial.setMeshRenderer(s_new, nm);
        s_par.setMeshRenderer(p_new, nm);

        const PickSyncMode ms = pb_s.syncIncremental(s_serial, &r_serial, nullptr);
        const PickSyncMode mp = pb_p.syncIncremental(s_par, &r_par, js.get());
        pb_s.syncGpuWithSink(sk_s);
        pb_p.syncGpuWithSink(sk_p);

        expectTrue("Pick incremental sync mode equal", ms == mp);
        expectTrue("Pick incremental gpuInstances equal",
                   vecEqualBits(pb_s.gpuInstances(), pb_p.gpuInstances()));
        expectTrue("Pick incremental worldBounds equal",
                   vecEqualBits(pb_s.worldBounds(), pb_p.worldBounds()));
        expectTrue("Pick incremental generation equal",
                   pb_s.generation() == pb_p.generation());
        const auto* sb = sk_s.bufferBytes(sk_s.last_uploaded_handle);
        const auto* pb = sk_p.bufferBytes(sk_p.last_uploaded_handle);
        expectTrue("Pick incremental GPU shadow bytes equal",
                   sb != nullptr && pb != nullptr && sb->size() == pb->size() &&
                       memEqual(sb->data(), pb->data(), sb->size()));
      }
    }
  }
}

// ============================================================================
// Suite 5: applyCpuSkinning equivalence
// ============================================================================

void testCpuSkinningEquivalence() {
  using namespace Blunder;
  constexpr uint32_t kBones = 32u;

  auto buildSkeleton = [&](bool build_pose_buffers) {
    Skeleton skel;
    std::mt19937 rng(12345u);
    for (uint32_t b = 0; b < kBones; ++b) {
      char name[32];
      std::snprintf(name, sizeof(name), "Bone_%u", b);
      const int parent = (b == 0u) ? -1 : static_cast<int>(b - 1u);
      skel.addBone(name, parent);
      BoneTransform rest{};
      rest.translation = Vec3(0.0f, 0.25f, 0.0f);
      rest.rotation = glm::identity<Quat>();
      rest.scale = Vec3(1.0f);
      skel.setBoneRestLocal(b, rest);
      BoneTransform pose = rest;
      pose.translation += makeDeterministicVec3(rng, -0.1f, 0.1f);
      pose.rotation = makeDeterministicQuat(rng);
      skel.setBonePoseLocal(b, pose);
    }
    skel.rebuildInverseBindsFromRest();
    if (build_pose_buffers) {
      skel.rebuildPoseBuffers();
    }
    return skel;
  };

  const Skeleton skel_pipeline = buildSkeleton(true);
  const Skeleton skel_fallback = buildSkeleton(false);

  const uint32_t vert_counts[] = {0u, 1u, 511u, 512u, 513u, 16384u};
  for (int path = 0; path < 2; ++path) {
    const Skeleton& skel = (path == 0) ? skel_pipeline : skel_fallback;
    for (uint32_t vc : vert_counts) {
      MeshSkinData skin_data;
      skin_data.joint_to_bone.resize(kBones);
      for (uint32_t b = 0; b < kBones; ++b) {
        skin_data.joint_to_bone[b] = static_cast<int>(b);
      }
      eastl::vector<MeshVertex> bind_verts(vc);
      skin_data.influences.resize(vc);
      std::mt19937 rng(98765u + vc);
      std::uniform_int_distribution<int> bone_dist(0, static_cast<int>(kBones) - 1);
      std::uniform_real_distribution<float> w_dist(0.0f, 1.0f);

      for (uint32_t i = 0; i < vc; ++i) {
        bind_verts[i].position = makeDeterministicVec3(rng, -2.0f, 2.0f);
        bind_verts[i].normal = glm::normalize(makeDeterministicVec3(rng, -1.0f, 1.0f) + Vec3(0.0f, 1.0f, 0.0f));
        bind_verts[i].uv = Vec2(static_cast<float>(i % 100u) * 0.01f, 0.5f);
        bind_verts[i].tangent = Vec4(1.0f, 0.0f, 0.0f, 1.0f);

        MeshSkinInfluence inf{};
        if ((i % 31u) == 0u) {
          // Zero-weight bind vertex.
          inf.joint_indices[0] = 0;
          inf.weights[0] = 0.0f;
        } else if ((i % 17u) == 0u) {
          // Unnormalized weights.
          for (int s = 0; s < 4; ++s) {
            inf.joint_indices[s] = bone_dist(rng);
            inf.weights[s] = w_dist(rng) * 0.6f;
          }
        } else {
          for (int s = 0; s < 4; ++s) {
            inf.joint_indices[s] = bone_dist(rng);
            inf.weights[s] = 0.25f;
          }
        }
        skin_data.influences[i] = inf;
      }

      eastl::vector<MeshVertex> ref_out;
      applyCpuSkinning(skel, skin_data, bind_verts, ref_out, nullptr);

      for (const WorkerMode& wm : kWorkerModes) {
        if (wm.workers < 0) {
          continue;
        }
        ScopedJobSystem js(wm.workers);
        eastl::vector<MeshVertex> got_out;
        applyCpuSkinning(skel, skin_data, bind_verts, got_out, js.get());
        expectTrue("applyCpuSkinning bitwise equal",
                   vecEqualBits(ref_out, got_out));
      }
    }
  }
}

// ============================================================================
// Suite 6: Multi-frame concurrent churn & stress test
// ============================================================================

void testMultiFrameConcurrentChurn() {
  using namespace Blunder;
  auto op_mat = makeMaterial("assets/test/churn_op.mat", cgltf_alpha_mode_opaque);
  auto tr_mat = makeMaterial("assets/test/churn_tr.mat", cgltf_alpha_mode_blend);
  auto gpu_mesh = makeMesh("assets/test/churn_gpu.mesh", op_mat);
  auto op_fwd_mesh = makeMesh("assets/test/churn_op_fwd.mesh", op_mat);
  auto tr_mesh = makeMesh("assets/test/churn_tr.mesh", tr_mat);

  // ForwardRenderPath::k_max_opaque_draws (256) caps opaqueCount +
  // transparentCount per RenderSystem. Run both forward buckets at 256 draws
  // in separate churn configurations so both buildForwardOpaqueDraws and
  // buildSortedTransparentDraws execute their parallel paths every frame
  // without tripping the draw limit.
  const int worker_counts[] = {1, 4, 8};
  for (int bucket_mode = 0; bucket_mode < 2; ++bucket_mode) {
    const bool use_transparent = (bucket_mode == 1);
    for (int workers : worker_counts) {
    ScopedJobSystem js(workers);
    SceneInstance serial_scene;
    SceneInstance par_scene;
    serial_scene.setJobSystem(nullptr);
    par_scene.setJobSystem(js.get());

    RenderSystem serial_render;
    RenderSystem par_render;
    serial_render.setJobSystem(nullptr);
    par_render.setJobSystem(js.get());
    serial_render.registerGpuMeshForHeadlessTest(
        gpu_mesh.get(), GpuMesh::createNullBackendStub(3u, true));
    serial_render.registerGpuMeshForHeadlessTest(
        op_fwd_mesh.get(), GpuMesh::createNullBackendStub(3u, false));
    serial_render.registerGpuMeshForHeadlessTest(
        tr_mesh.get(), GpuMesh::createNullBackendStub(3u, false));
    par_render.registerGpuMeshForHeadlessTest(
        gpu_mesh.get(), GpuMesh::createNullBackendStub(3u, true));
    par_render.registerGpuMeshForHeadlessTest(
        op_fwd_mesh.get(), GpuMesh::createNullBackendStub(3u, false));
    par_render.registerGpuMeshForHeadlessTest(
        tr_mesh.get(), GpuMesh::createNullBackendStub(3u, false));

    PickInstanceBuffer serial_pick;
    PickInstanceBuffer par_pick;
    FakePickGpuSink serial_sink;
    FakePickGpuSink par_sink;

    constexpr uint32_t kForwardCount =
        RenderDrawTable::k_parallel_min_grain * 2u;  // 256 (hits parallel path)
    constexpr uint32_t kInitial = kForwardCount + 960u;
    eastl::vector<EntityId> s_ids;
    eastl::vector<EntityId> p_ids;
    s_ids.reserve(kInitial);
    p_ids.reserve(kInitial);
    std::mt19937 rng(6060u + static_cast<uint32_t>(workers) +
                     static_cast<uint32_t>(bucket_mode) * 100u);

    for (uint32_t i = 0; i < kInitial; ++i) {
      const Vec3 pos = makeDeterministicVec3(rng, -40.0f, 40.0f);
      const Quat rot = makeDeterministicQuat(rng);
      const Vec3 scl = makeDeterministicVec3(rng, 0.5f, 2.0f);
      const EntityId sid = serial_scene.createEntity("C", pos, rot, scl);
      const EntityId pid = par_scene.createEntity("C", pos, rot, scl);
      MeshRendererComponent mr{};
      if (i < kForwardCount) {
        mr.mesh = use_transparent ? tr_mesh : op_fwd_mesh;
        mr.material = use_transparent ? tr_mat : op_mat;
      } else {
        mr.mesh = gpu_mesh;
        mr.material = op_mat;
      }
      serial_scene.setMeshRenderer(sid, mr);
      par_scene.setMeshRenderer(pid, mr);
      s_ids.push_back(sid);
      p_ids.push_back(pid);
    }

    eastl::vector<ForwardOpaqueDraw> s_op, p_op, s_tr, p_tr;
    eastl::vector<TransparentSortEntry> s_scratch, p_scratch;

    std::atomic<uint32_t> bg_done{0u};
    std::atomic<bool> bg_release{false};
    struct BgTask {
      std::atomic<bool>* release;
      std::atomic<uint32_t>* done;
    } bg_task{&bg_release, &bg_done};
    uint32_t bg_submitted = 0u;

    for (uint32_t frame = 0; frame < 30u; ++frame) {
      // Keep background jobs in flight on every 5th frame.
      if ((frame % 5u) == 0u) {
        bg_release.store(false, std::memory_order_release);
        js.get()->submit(
            [](void* raw) {
              BgTask* t = static_cast<BgTask*>(raw);
              while (!t->release->load(std::memory_order_acquire)) {
                std::this_thread::yield();
              }
              t->done->fetch_add(1u, std::memory_order_release);
            },
            &bg_task);
        ++bg_submitted;
      }

      // Bulk transform dirty update.
      for (uint32_t k = 0; k < 320u; ++k) {
        const size_t idx = (frame * 7u + k * 3u) % s_ids.size();
        const Vec3 pos = makeDeterministicVec3(rng, -50.0f, 50.0f);
        const Quat rot = makeDeterministicQuat(rng);
        serial_scene.getEntity(s_ids[idx])->setPosition(pos);
        serial_scene.getEntity(s_ids[idx])->setRotation(rot);
        par_scene.getEntity(p_ids[idx])->setPosition(pos);
        par_scene.getEntity(p_ids[idx])->setRotation(rot);
      }
      serial_scene.markTransformsDirty();
      par_scene.markTransformsDirty();

      // Single immediate setTransform.
      const size_t single_idx = (frame * 13u) % s_ids.size();
      const Vec3 sp = makeDeterministicVec3(rng, -10.0f, 10.0f);
      const Quat sr = makeDeterministicQuat(rng);
      serial_scene.setTransform(s_ids[single_idx], sp, sr, Vec3(1.25f));
      par_scene.setTransform(p_ids[single_idx], sp, sr, Vec3(1.25f));

      // Reparent.
      const size_t child_idx = (frame * 11u + 2u) % s_ids.size();
      const size_t parent_idx = (frame * 17u + 1u) % s_ids.size();
      serial_scene.setEntityParent(s_ids[child_idx], s_ids[parent_idx]);
      par_scene.setEntityParent(p_ids[child_idx], p_ids[parent_idx]);

      // Toggle active (on GPU-driven bucket so forward bucket stays at 256
      // and exercises parallel draw building on every frame).
      const size_t act_idx =
          kForwardCount + ((frame * 19u + 3u) % (s_ids.size() - kForwardCount));
      const bool active = (frame % 2u) == 0u;
      serial_scene.setObjectActive(s_ids[act_idx], active);
      par_scene.setObjectActive(p_ids[act_idx], active);

      // Destroy + spawn (slot reuse).
      const size_t dead_idx = (frame * 23u + 5u) % s_ids.size();
      serial_scene.destroyEntity(s_ids[dead_idx]);
      par_scene.destroyEntity(p_ids[dead_idx]);
      const Vec3 np = makeDeterministicVec3(rng, -20.0f, 20.0f);
      const Quat nr = makeDeterministicQuat(rng);
      const EntityId sn = serial_scene.createEntity("R", np, nr, Vec3(1.0f));
      const EntityId pn = par_scene.createEntity("R", np, nr, Vec3(1.0f));
      MeshRendererComponent mr{};
      if (dead_idx < kForwardCount) {
        mr.mesh = use_transparent ? tr_mesh : op_fwd_mesh;
        mr.material = use_transparent ? tr_mat : op_mat;
      } else {
        mr.mesh = gpu_mesh;
        mr.material = op_mat;
      }
      serial_scene.setMeshRenderer(sn, mr);
      par_scene.setMeshRenderer(pn, mr);
      s_ids[dead_idx] = sn;
      p_ids[dead_idx] = pn;

      serial_scene.tick(0.016f);
      par_scene.tick(0.016f);
      expectTrue("churn serial clean", !serial_scene.isWorldMatricesDirty());
      expectTrue("churn parallel clean", !par_scene.isWorldMatricesDirty());

      syncSceneToRender(&serial_render, &serial_scene);
      syncSceneToRender(&par_render, &par_scene);

      serial_pick.syncIncremental(serial_scene, &serial_render, nullptr);
      par_pick.syncIncremental(par_scene, &par_render, js.get());
      serial_pick.syncGpuWithSink(serial_sink);
      par_pick.syncGpuWithSink(par_sink);

      s_op.clear();
      p_op.clear();
      serial_render.drawTable().buildForwardOpaqueDraws(s_op, nullptr);
      par_render.drawTable().buildForwardOpaqueDraws(p_op, js.get());

      s_tr.clear();
      p_tr.clear();
      const glm::vec3 cam(static_cast<float>(frame), 3.0f, -15.0f);
      serial_render.drawTable().buildSortedTransparentDraws(
          cam, s_tr, s_scratch, true, nullptr);
      par_render.drawTable().buildSortedTransparentDraws(
          cam, p_tr, p_scratch, true, js.get());

      if (frame == 0u) {
        const size_t fwd_count = use_transparent
                                     ? par_render.transparentMeshDrawCount()
                                     : par_render.opaqueMeshDrawCount();
        expectTrue("churn forward bucket hits parallel threshold",
                   fwd_count == kForwardCount);
      }

      bool worlds_ok = true;
      for (size_t i = 0; i < s_ids.size(); ++i) {
        const Mat4 sw = serial_scene.getWorldMatrix(s_ids[i]);
        const Mat4 pw = par_scene.getWorldMatrix(p_ids[i]);
        if (!memEqual(&sw, &pw, sizeof(Mat4))) {
          worlds_ok = false;
          break;
        }
      }
      expectTrue("churn worlds bitwise equal", worlds_ok);
      expectTrue("churn opaque draws bitwise equal",
                 forwardDrawVecEqualBits(s_op, p_op,
                                         /*compare_buffer_ptrs=*/false));
      expectTrue("churn transparent draws bitwise equal",
                 forwardDrawVecEqualBits(s_tr, p_tr,
                                         /*compare_buffer_ptrs=*/false));
      expectTrue("churn gpu-driven models equal",
                 vecEqualBits(serial_render.drawTable().gpuDrivenBucket().models,
                              par_render.drawTable().gpuDrivenBucket().models));
      expectTrue("churn pick gpuInstances equal",
                 vecEqualBits(serial_pick.gpuInstances(),
                              par_pick.gpuInstances()));
      const auto* sb = serial_sink.bufferBytes(serial_sink.last_uploaded_handle);
      const auto* pb = par_sink.bufferBytes(par_sink.last_uploaded_handle);
      expectTrue("churn pick GPU shadow bytes equal",
                 sb != nullptr && pb != nullptr && sb->size() == pb->size() &&
                     memEqual(sb->data(), pb->data(), sb->size()));
      expectTrue("churn zero pick GPU violations",
                 serial_sink.violations == 0u && par_sink.violations == 0u);

      if ((frame % 5u) == 0u) {
        bg_release.store(true, std::memory_order_release);
        js.get()->wait();
      }
    }

    expectTrue("churn background jobs completed",
               bg_done.load(std::memory_order_acquire) == bg_submitted);
    }
  }
}

// ============================================================================
// Suite 7: GpuDrivenRenderer & MeshShadowSystem batch equivalence (Hot Sys 4)
// ============================================================================

void testGpuDrivenAndShadowBatchEquivalence() {
  using namespace Blunder;
  const uint32_t counts[] = {0u, 1u, 255u, 256u, 257u, 2048u};

  for (uint32_t n : counts) {
    eastl::vector<GpuDrivenDraw> initial(n);
    std::mt19937 rng(9001u + n);
    for (uint32_t i = 0u; i < n; ++i) {
      initial[i].entity_id = makeEntityId(i + 1u, 1u);
      initial[i].model = composeLocalMatrix(
          makeDeterministicVec3(rng, -40.0f, 40.0f),
          makeDeterministicQuat(rng),
          makeDeterministicVec3(rng, 0.25f, 3.0f));
    }

    eastl::vector<RenderPosePatch> patches;
    for (uint32_t i = 0u; i < n; ++i) {
      if ((i % 2u) == 0u) {
        patches.push_back(RenderPosePatch{
            initial[i].entity_id,
            composeLocalMatrix(makeDeterministicVec3(rng, -80.0f, 80.0f),
                               makeDeterministicQuat(rng),
                               makeDeterministicVec3(rng, 0.5f, 2.5f))});
      }
    }
    const Mat4 last_wins =
        glm::translate(glm::mat4(1.0f), glm::vec3(11.0f, 22.0f, 33.0f));
    const Mat4 bad_model =
        glm::translate(glm::mat4(1.0f), glm::vec3(-99.0f, -88.0f, -77.0f));
    const uint32_t oob_slot = n + 50u;
    const uint32_t oob_mapped_slot = n + 10u;
    if (n > 10u) {
      // Duplicate entity_id (last-wins).
      patches.push_back(RenderPosePatch{initial[0].entity_id, last_wins});
      // Stale generation.
      patches.push_back(RenderPosePatch{
          makeEntityId(entitySlotIndex(initial[1].entity_id), 9u), bad_model});
      // Invalid entity.
      patches.push_back(RenderPosePatch{k_invalid_entity_id, bad_model});
      // Out-of-range slot index.
      patches.push_back(
          RenderPosePatch{makeEntityId(oob_slot, 1u), bad_model});
      // Slot mapped to out-of-range instance index.
      patches.push_back(
          RenderPosePatch{makeEntityId(oob_mapped_slot, 1u), bad_model});
    }

    // Reference serial patchInstanceWorldsBatch.
    GpuDrivenRenderer ref_gpu;
    ref_gpu.seedInstancesForHeadlessTest(initial.data(), n);
    if (n > 10u) {
      ref_gpu.setPackedIndexForHeadlessTest(oob_mapped_slot, n + 5u);
    }
    const uint64_t initial_fp = ref_gpu.packedFingerprint();
    ref_gpu.patchInstanceWorldsBatch(patches.data(), patches.size(), nullptr);

    if (n > 10u) {
      expectTrue("GPU batch last-wins applied",
                 memEqual(&ref_gpu.packedDraws()[0].model, &last_wins,
                          sizeof(Mat4)) &&
                     memEqual(&ref_gpu.sortedDraws()[0].model, &last_wins,
                              sizeof(Mat4)) &&
                     memEqual(&ref_gpu.instanceCpu()[0].world, &last_wins,
                              sizeof(Mat4)));
      expectTrue("GPU batch stale gen rejected",
                 memEqual(&ref_gpu.packedDraws()[1].model, &initial[1].model,
                          sizeof(Mat4)));
      expectTrue("GPU batch fingerprint changed",
                 ref_gpu.packedFingerprint() != initial_fp);
      expectTrue("GPU batch uploaded fingerprints cleared",
                 ref_gpu.uploadedFingerprint(0u) == 0u &&
                     ref_gpu.uploadedFingerprint(1u) == 0u);
    }

    // Reference serial updateInstanceTransforms (with count > n clamp check).
    eastl::vector<GpuDrivenDraw> updated = initial;
    for (uint32_t i = 0u; i < n; ++i) {
      updated[i].model = composeLocalMatrix(
          makeDeterministicVec3(rng, -60.0f, 60.0f),
          makeDeterministicQuat(rng),
          makeDeterministicVec3(rng, 0.3f, 2.0f));
    }
    eastl::vector<GpuDrivenDraw> over_updated = updated;
    if (n > 0u) {
      GpuDrivenDraw extra{};
      extra.entity_id = makeEntityId(n + 99u, 1u);
      over_updated.push_back(extra);
    }
    GpuDrivenRenderer ref_xf;
    ref_xf.seedInstancesForHeadlessTest(initial.data(), n);
    ref_xf.updateInstanceTransformsForHeadlessTest(
        over_updated.data(), static_cast<uint32_t>(over_updated.size()),
        nullptr);

    for (const WorkerMode& wm : kWorkerModes) {
      if (wm.workers < 0) {
        continue;
      }
      ScopedJobSystem js(wm.workers);

      GpuDrivenRenderer got_gpu;
      got_gpu.seedInstancesForHeadlessTest(initial.data(), n);
      if (n > 10u) {
        got_gpu.setPackedIndexForHeadlessTest(oob_mapped_slot, n + 5u);
      }
      got_gpu.patchInstanceWorldsBatch(patches.data(), patches.size(),
                                       js.get());

      bool packed_ok = (ref_gpu.packedDraws().size() == got_gpu.packedDraws().size());
      for (size_t i = 0u; packed_ok && i < got_gpu.packedDraws().size(); ++i) {
        packed_ok =
            memEqual(&ref_gpu.packedDraws()[i].model,
                     &got_gpu.packedDraws()[i].model, sizeof(Mat4)) &&
            memEqual(&ref_gpu.sortedDraws()[i].model,
                     &got_gpu.sortedDraws()[i].model, sizeof(Mat4));
      }
      expectTrue("GPU batch packed/sorted models bitwise equal", packed_ok);
      expectTrue("GPU batch instanceCpu bitwise equal",
                 vecEqualBits(ref_gpu.instanceCpu(), got_gpu.instanceCpu()));
      expectTrue("GPU batch fingerprint bitwise equal",
                 ref_gpu.packedFingerprint() == got_gpu.packedFingerprint());
      expectTrue("GPU batch uploadedFingerprint equal",
                 ref_gpu.uploadedFingerprint(0u) ==
                         got_gpu.uploadedFingerprint(0u) &&
                     ref_gpu.uploadedFingerprint(1u) ==
                         got_gpu.uploadedFingerprint(1u));

      GpuDrivenRenderer got_xf;
      got_xf.seedInstancesForHeadlessTest(initial.data(), n);
      got_xf.updateInstanceTransformsForHeadlessTest(
          over_updated.data(), static_cast<uint32_t>(over_updated.size()),
          js.get());
      bool xf_ok = (ref_xf.packedDraws().size() == got_xf.packedDraws().size());
      for (size_t i = 0u; xf_ok && i < got_xf.packedDraws().size(); ++i) {
        xf_ok = memEqual(&ref_xf.packedDraws()[i].model,
                         &got_xf.packedDraws()[i].model, sizeof(Mat4));
      }
      expectTrue("GPU updateInstanceTransforms packed models equal", xf_ok);
      expectTrue("GPU updateInstanceTransforms instanceCpu bitwise equal",
                 vecEqualBits(ref_xf.instanceCpu(), got_xf.instanceCpu()));
    }

    // MeshShadowSystem::patchCasterWorldsBatch tests.
    MeshShadowSystem shadow;
    shadow.seedCastersForHeadlessTest(initial.data(), n);
    if (n > 10u) {
      shadow.setCasterIndexForHeadlessTest(oob_mapped_slot, n + 5u);
      // Invalid-only batch must leave dirty flag false.
      const RenderPosePatch invalid_only[] = {
          RenderPosePatch{k_invalid_entity_id, bad_model},
          RenderPosePatch{
              makeEntityId(entitySlotIndex(initial[1].entity_id), 9u),
              bad_model},
          RenderPosePatch{makeEntityId(oob_slot, 1u), bad_model},
          RenderPosePatch{makeEntityId(oob_mapped_slot, 1u), bad_model}};
      shadow.patchCasterWorldsBatch(invalid_only, 4u);
      expectTrue("Shadow batch invalid-only stays clean",
                 !shadow.casterInstancesDirty());
    }
    shadow.patchCasterWorldsBatch(patches.data(), patches.size());
    if (n == 0u) {
      expectTrue("Shadow batch empty stays clean",
                 !shadow.casterInstancesDirty());
    } else if (n > 10u) {
      expectTrue("Shadow batch dirty set on valid patch",
                 shadow.casterInstancesDirty());
      expectTrue("Shadow batch last-wins applied",
                 memEqual(&shadow.instanceCpu()[0].world, &last_wins,
                          sizeof(Mat4)));
      expectTrue("Shadow batch stale gen rejected",
                 memEqual(&shadow.instanceCpu()[1].world, &initial[1].model,
                          sizeof(Mat4)));
      for (uint32_t i = 2u; i < n; ++i) {
        if ((i % 2u) == 1u) {
          if (!memEqual(&shadow.instanceCpu()[i].world, &initial[i].model,
                        sizeof(Mat4))) {
            expectTrue("Shadow batch untouched caster unchanged", false);
            break;
          }
        }
      }
    }
  }

  // Verify GpuDrivenRenderer JobSystem override resolution contract (P1-2).
  {
    auto global_pool = eastl::make_unique<JobSystem>();
    global_pool->initialize(2u);
    g_runtime_global_context.m_job_system = eastl::move(global_pool);

    JobSystem local_pool;
    local_pool.initialize(1u);

    GpuDrivenRenderer renderer;
    expectTrue("GpuDrivenRenderer default resolves global",
               renderer.resolveJobSystem() ==
                   g_runtime_global_context.m_job_system.get());
    renderer.setJobSystem(nullptr);
    expectTrue("GpuDrivenRenderer nullptr override respected",
               renderer.resolveJobSystem() == nullptr);
    renderer.setJobSystem(&local_pool);
    expectTrue("GpuDrivenRenderer custom override respected",
               renderer.resolveJobSystem() == &local_pool);
    renderer.clearJobSystemOverride();
    expectTrue("GpuDrivenRenderer clear override restores global",
               renderer.resolveJobSystem() ==
                   g_runtime_global_context.m_job_system.get());

    local_pool.shutdown();
    g_runtime_global_context.m_job_system->shutdown();
    g_runtime_global_context.m_job_system.reset();
  }
}

}  // namespace

int main() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  testTransformHierarchyEquivalence();
  testRenderDrawTableEquivalence();
  testSyncSceneToRenderIncrementalEquivalence();
  testPickInstanceBufferEquivalence();
  testCpuSkinningEquivalence();
  testMultiFrameConcurrentChurn();
  testGpuDrivenAndShadowBatchEquivalence();

  g_runtime_global_context.m_logger_system.reset();

  if (g_failures != 0) {
    std::fprintf(stderr, "ecs_jobified_hot_systems_test: %d failure(s)\n",
                 g_failures);
    return 1;
  }
  std::printf("ecs_jobified_hot_systems_test: all checks passed\n");
  return 0;
}
