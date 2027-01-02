#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/core/object/skeleton_spring_bone_modifier.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/project/play_pose_preview.h"
#include "runtime/project/play_session_controller.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/vector.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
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

void expect_eq_u64(const char* label, uint64_t actual, uint64_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %llu got %llu\n", label,
                 static_cast<unsigned long long>(expected),
                 static_cast<unsigned long long>(actual));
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

void expect_vec3_near(const char* label, const glm::vec3& actual,
                      const glm::vec3& expected, float eps = 1e-4f) {
  if (std::fabs(actual.x - expected.x) > eps ||
      std::fabs(actual.y - expected.y) > eps ||
      std::fabs(actual.z - expected.z) > eps) {
    std::fprintf(stderr,
                 "FAIL %s: expected (%.4f, %.4f, %.4f) got (%.4f, %.4f, %.4f)\n",
                 label, expected.x, expected.y, expected.z, actual.x, actual.y,
                 actual.z);
    ++g_failures;
  }
}

eastl::shared_ptr<Blunder::MaterialAsset> makeMaterial(
    const char* path, cgltf_alpha_mode alpha_mode = cgltf_alpha_mode_opaque,
    float alpha = 1.0f) {
  using namespace Blunder;
  Asset::Meta meta{};
  meta.virtual_path = path;
  return eastl::make_shared<MaterialAsset>(
      eastl::move(meta), glm::vec4(1.0f, 1.0f, 1.0f, alpha), AssetHandle{},
      nullptr, nullptr, nullptr, nullptr, glm::vec3(0.15f), glm::vec3(1.0f),
      glm::vec3(0.4f), 32.0f, 1.0f, 1.0f, alpha_mode);
}

eastl::shared_ptr<Blunder::MeshAsset> makeMesh(
    const char* path, eastl::shared_ptr<Blunder::MaterialAsset> mat = nullptr) {
  using namespace Blunder;
  MeshVertex v0{};
  MeshVertex v1{};
  MeshVertex v2{};
  v0.position = glm::vec3(0.0f);
  v1.position = glm::vec3(1.0f, 0.0f, 0.0f);
  v2.position = glm::vec3(0.0f, 1.0f, 0.0f);
  Asset::Meta meta{};
  meta.virtual_path = path;
  return eastl::make_shared<MeshAsset>(
      eastl::move(meta), eastl::vector<MeshVertex>{v0, v1, v2},
      eastl::vector<uint32_t>{0, 1, 2}, AssetHandle{}, eastl::move(mat));
}

Blunder::GpuMesh* registerStub(Blunder::RenderSystem& render,
                               const eastl::shared_ptr<Blunder::MeshAsset>& mesh,
                               bool with_meshlets = true) {
  return render.registerGpuMeshForHeadlessTest(
      mesh.get(), Blunder::GpuMesh::createNullBackendStub(3u, with_meshlets));
}

void test_soft_delete_and_restore() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;
  auto mesh = makeMesh("tests/dod/sd_box.mesh");
  registerStub(render, mesh, true);

  const EntityId parent = scene.createEntity(
      "Parent", Vec3(1.0f, 2.0f, 3.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId child = scene.createEntity(
      "Child", Vec3(0.0f, 0.0f, 4.0f), glm::identity<Quat>(), Vec3(1.0f),
      parent);
  MeshRendererComponent mr_p{};
  mr_p.mesh = mesh;
  scene.setMeshRenderer(parent, eastl::move(mr_p));
  MeshRendererComponent mr_c{};
  mr_c.mesh = mesh;
  scene.setMeshRenderer(child, eastl::move(mr_c));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_size("sd: initial gpu draws", render.gpuDrivenDrawCount(), 2u);

  const uint64_t pick_before_del = render.pickInstancesDirtyMarkCount();
  expect_true("sd: softDeleteEntity succeeds", scene.softDeleteEntity(parent));
  expect_true("sd: parent omitted", scene.isOmittedFromDocument(parent));
  expect_true("sd: child omitted", scene.isOmittedFromDocument(child));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_size("sd: draws after soft-delete", render.gpuDrivenDrawCount(), 0u);
  expect_true("sd: pick dirty bumped on soft-delete",
              render.pickInstancesDirtyMarkCount() > pick_before_del);

  const uint64_t pick_before_res = render.pickInstancesDirtyMarkCount();
  expect_true("sd: restoreEntity succeeds", scene.restoreEntity(parent));
  expect_true("sd: parent not omitted", !scene.isOmittedFromDocument(parent));
  expect_true("sd: child not omitted", !scene.isOmittedFromDocument(child));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_size("sd: draws after restore", render.gpuDrivenDrawCount(), 2u);
  expect_true("sd: pick dirty bumped on restore",
              render.pickInstancesDirtyMarkCount() > pick_before_res);
}

void test_active_toggles_and_forward_slots() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;
  auto mesh_gpu = makeMesh("tests/dod/active_gpu.mesh");
  auto mesh_fwd = makeMesh("tests/dod/active_fwd.mesh");
  auto mat_trans =
      makeMaterial("tests/dod/active_trans.mat", cgltf_alpha_mode_blend, 0.5f);
  registerStub(render, mesh_gpu, true);
  registerStub(render, mesh_fwd, false);

  const EntityId root = scene.createEntity(
      "ActiveRoot", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId child_gpu = scene.createEntity(
      "ChildGpu", Vec3(1.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f),
      root);
  const EntityId op0 = scene.createEntity(
      "Op0", Vec3(2.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId op1 = scene.createEntity(
      "Op1", Vec3(3.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId tr0 = scene.createEntity(
      "Tr0", Vec3(4.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId non_mesh_root = scene.createEntity(
      "EmptyRoot", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  (void)scene.createEntity("EmptyChild", Vec3(0.0f), glm::identity<Quat>(),
                           Vec3(1.0f), non_mesh_root);

  MeshRendererComponent mr{};
  mr.mesh = mesh_gpu;
  scene.setMeshRenderer(child_gpu, mr);
  mr.mesh = mesh_fwd;
  scene.setMeshRenderer(op0, mr);
  scene.setMeshRenderer(op1, mr);
  MeshRendererComponent tr_mr{};
  tr_mr.mesh = mesh_fwd;
  tr_mr.material = mat_trans;
  scene.setMeshRenderer(tr0, tr_mr);

  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  const uint32_t base_rebuilds = render.meshDrawListRebuildCount();
  expect_eq_size("act: init gpu", render.gpuDrivenDrawCount(), 1u);
  expect_eq_size("act: init opaque", render.opaqueMeshDrawCount(), 2u);
  expect_eq_size("act: init transparent", render.transparentMeshDrawCount(), 1u);

  // Non-mesh subtree toggle: 0 rebuilds, 0 pick dirty marks.
  const uint64_t pick0 = render.pickInstancesDirtyMarkCount();
  scene.setObjectActive(non_mesh_root, false);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("act: non-mesh no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_eq_u64("act: non-mesh no pick dirty",
                render.pickInstancesDirtyMarkCount(), pick0);

  // Parent active=false: incremental removal, 0 rebuilds, pick dirty +1, gen +1.
  const uint64_t gen_before = render.gpuDrivenDrawGeneration();
  const uint64_t pick1 = render.pickInstancesDirtyMarkCount();
  scene.setObjectActive(root, false);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("act: parent off no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_eq_size("act: parent off gpu count", render.gpuDrivenDrawCount(), 0u);
  expect_true("act: parent off bumps gpu gen",
              render.gpuDrivenDrawGeneration() > gen_before);
  expect_eq_u64("act: parent off pick dirty +1",
                render.pickInstancesDirtyMarkCount(), pick1 + 1u);

  // Move child while parent inactive: no pick dirty while hidden.
  const uint64_t pick_hidden = render.pickInstancesDirtyMarkCount();
  scene.setTransform(child_gpu, Vec3(10.0f, 20.0f, 30.0f),
                     glm::identity<Quat>(), Vec3(1.0f));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_u64("act: move hidden child no pick dirty",
                render.pickInstancesDirtyMarkCount(), pick_hidden);

  // Reactivate parent: child re-added with NEW world matrix, 0 rebuilds.
  scene.setObjectActive(root, true);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("act: parent on no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_eq_size("act: parent on gpu count", render.gpuDrivenDrawCount(), 1u);
  glm::mat4 model(1.0f);
  expect_true("act: child draw present",
              render.findDrawModelForEntity(child_gpu, model));
  expect_vec3_near("act: child new pos after reactivate", glm::vec3(model[3]),
                   glm::vec3(10.0f, 20.0f, 30.0f));

  // Same-frame off->on toggle.
  scene.setObjectActive(child_gpu, false);
  scene.setTransform(child_gpu, Vec3(5.0f, 6.0f, 7.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  scene.setObjectActive(child_gpu, true);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("act: double toggle no rebuild",
                render.meshDrawListRebuildCount(), base_rebuilds);
  expect_true("act: double toggle draw present",
              render.findDrawModelForEntity(child_gpu, model));
  expect_vec3_near("act: double toggle pos", glm::vec3(model[3]),
                   glm::vec3(5.0f, 6.0f, 7.0f));

  // Forward opaque swap-and-pop keeps slot_index dense 0..N-1.
  scene.setObjectActive(op0, false);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("act: op0 off no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_eq_size("act: opaque count after op0 off",
                 render.opaqueMeshDrawCount(), 1u);
  uint32_t op1_slot = 999u;
  uint32_t tr0_slot = 999u;
  expect_true("act: op1 slot found",
              render.findForwardSlotIndexForEntity(op1, op1_slot));
  expect_true("act: tr0 slot found",
              render.findForwardSlotIndexForEntity(tr0, tr0_slot));
  expect_eq_u32("act: op1 slot dense 0", op1_slot, 0u);
  expect_eq_u32("act: tr0 slot dense 1", tr0_slot, 1u);
}

void test_reparenting_and_child_links() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;
  auto mesh = makeMesh("tests/dod/reparent.mesh");
  registerStub(render, mesh, true);

  const EntityId parent_a = scene.createEntity(
      "ParentA", Vec3(10.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId parent_b = scene.createEntity(
      "ParentB", Vec3(0.0f, 20.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId child = scene.createEntity(
      "Child", Vec3(1.0f, 2.0f, 3.0f), glm::identity<Quat>(), Vec3(1.0f),
      parent_a);
  MeshRendererComponent mr{};
  mr.mesh = mesh;
  scene.setMeshRenderer(child, mr);
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);

  scene.setObjectActive(parent_b, false);
  expect_true("reparent to inactive B", scene.setEntityParent(child, parent_b));
  expect_true("reparented child inactive", !scene.isActiveInHierarchy(child));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_size("reparent: hidden under inactive B",
                 render.gpuDrivenDrawCount(), 0u);

  // Moving old parent A must NOT move child anymore.
  scene.setTransform(parent_a, Vec3(100.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  scene.setObjectActive(parent_b, true);
  scene.setTransform(parent_b, Vec3(0.0f, 50.0f, 0.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_size("reparent: visible after B active",
                 render.gpuDrivenDrawCount(), 1u);
  glm::mat4 model(1.0f);
  expect_true("reparent: draw found",
              render.findDrawModelForEntity(child, model));
  expect_vec3_near("reparent: follows B, not A", glm::vec3(model[3]),
                   glm::vec3(1.0f, 52.0f, 3.0f));
}

void test_direct_entity_mutation_and_asset_swaps() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;
  auto mesh_a = makeMesh("tests/dod/swap_a.mesh");
  auto mesh_b = makeMesh("tests/dod/swap_b.mesh");
  auto mat_a = makeMaterial("tests/dod/swap_a.mat");
  auto mat_b = makeMaterial("tests/dod/swap_b.mat");
  GpuMesh* stub_a = registerStub(render, mesh_a, true);
  GpuMesh* stub_b = registerStub(render, mesh_b, true);

  const EntityId e = scene.createEntity(
      "SwapEntity", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  MeshRendererComponent mr{};
  mr.mesh = mesh_a;
  mr.material = mat_a;
  scene.setMeshRenderer(e, mr);
  syncSceneToRender(&render, &scene);
  expect_true("swap: initial mesh A",
              render.findDrawGpuMeshForEntity(e) == stub_a);
  expect_true("swap: initial mat A",
              render.findDrawMaterialForEntity(e) == mat_a.get());

  // Direct entity mutation + markTransformsDirty WITHOUT calling scene.tick().
  scene.getEntity(e)->setPosition(Vec3(7.0f, 8.0f, 9.0f));
  scene.markTransformsDirty();
  syncSceneToRender(&render, &scene);
  glm::mat4 model(1.0f);
  expect_true("direct: draw found", render.findDrawModelForEntity(e, model));
  expect_vec3_near("direct: updated without tick", glm::vec3(model[3]),
                   glm::vec3(7.0f, 8.0f, 9.0f));

  // Mesh & material swap.
  mr.mesh = mesh_b;
  mr.material = mat_b;
  scene.setMeshRenderer(e, mr);
  syncSceneToRender(&render, &scene);
  expect_true("swap: mesh B", render.findDrawGpuMeshForEntity(e) == stub_b);
  expect_true("swap: mat B", render.findDrawMaterialForEntity(e) == mat_b.get());

  // clearMeshRenderer removes draw.
  scene.clearMeshRenderer(e);
  syncSceneToRender(&render, &scene);
  expect_eq_size("swap: cleared draw count", render.gpuDrivenDrawCount(), 0u);

  // invalidateAllGpuMeshes clears asset-id cache and sync cache.
  scene.setMeshRenderer(e, mr);
  syncSceneToRender(&render, &scene);
  expect_eq_size("swap: re-added draw", render.gpuDrivenDrawCount(), 1u);
  render.invalidateAllGpuMeshes();
  expect_true("swap: asset id cache cleared",
              render.findUploadedGpuMeshByAssetId(mesh_b->runtimeId()) == nullptr);
  syncSceneToRender(&render, &scene);
  expect_eq_size("swap: no gpu mesh after invalidate",
                 render.gpuDrivenDrawCount(), 0u);
}

void test_multi_render_system_isolation_and_inactive_bone_attach() {
  using namespace Blunder;
  SceneInstance scene_a;
  SceneInstance scene_b;
  RenderSystem render_a;
  RenderSystem render_b;
  auto mesh = makeMesh("tests/dod/bone_attach.mesh");
  registerStub(render_a, mesh, true);
  registerStub(render_b, mesh, true);

  auto setup_rig = [&](SceneInstance& scene, const Vec3& host_pos,
                       bool child_active) {
    const EntityId host = scene.createEntity(
        "Host", host_pos, glm::identity<Quat>(), Vec3(1.0f));
    const EntityId bone_node = scene.createEntity(
        "Tip", Vec3(0.0f, 1.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f), host);
    const EntityId prop = scene.createEntity(
        "Prop", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), bone_node);
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(prop, mr);
    if (!child_active) {
      scene.setObjectActive(prop, false);
    }
    Object* host_obj = scene.ensureBoundObject(host);
    Skeleton* skel = host_obj->ensureSkeleton();
    const int root_idx = skel->addBone("Root", -1);
    const int tip_idx = skel->addBone("Tip", root_idx);
    BoneTransform rest{};
    rest.translation = Vec3(0.0f, 1.0f, 0.0f);
    skel->setBoneRestLocal(static_cast<size_t>(tip_idx), rest);
    skel->resetPoseToRest();
    SkeletonSpringBoneModifier* spring = host_obj->addSkeletonSpringBoneModifier();
    spring->setRootBoneName("Root");
    spring->setEndBoneName("Tip");
    spring->setStiffness(0.0f);
    spring->setDrag(0.0f);
    spring->setGravity(Vec3(0.0f, 0.0f, -30.0f));
    scene.tick(0.0f);
    return std::pair<EntityId, Skeleton*>{prop, skel};
  };

  auto [prop_a, skel_a] = setup_rig(scene_a, Vec3(1.0f, 0.0f, 0.0f), false);
  auto [prop_b, skel_b] = setup_rig(scene_b, Vec3(10.0f, 0.0f, 0.0f), true);

  syncSceneToRender(&render_a, &scene_a);
  syncSceneToRender(&render_b, &scene_b);
  expect_eq_size("iso: A starts hidden", render_a.gpuDrivenDrawCount(), 0u);
  expect_eq_size("iso: B starts visible", render_b.gpuDrivenDrawCount(), 1u);

  const uint32_t rebuilds_a = render_a.meshDrawListRebuildCount();
  scene_a.setObjectActive(prop_a, true);
  // Advance spring on A only.
  SkeletonSpringBoneModifier* spring_a =
      static_cast<SkeletonSpringBoneModifier*>(
          scene_a.findBoundObject(scene_a.findEntityByName("Host"))
              ->getSkeletonModifierAt(0));
  spring_a->setDeltaTime(1.0f / 30.0f);
  for (int i = 0; i < 15; ++i) {
    spring_a->apply(*skel_a);
  }
  skel_a->rebuildPoseBuffers();

  syncSceneToRender(&render_a, &scene_a);
  syncSceneToRender(&render_b, &scene_b);
  expect_eq_u32("iso: A activate no rebuild",
                render_a.meshDrawListRebuildCount(), rebuilds_a);
  glm::mat4 model_a(1.0f);
  glm::mat4 model_b(1.0f);
  expect_true("iso: A draw present", render_a.findDrawModelForEntity(prop_a, model_a));
  expect_true("iso: B draw present", render_b.findDrawModelForEntity(prop_b, model_b));
  expect_true("iso: A sagged under gravity", model_a[3].z < -0.02f);
  expect_true("iso: B stayed at rest", std::fabs(model_b[3].z) < 0.001f);
  expect_true("iso: B unaffected X", std::fabs(model_b[3].x - 10.0f) < 0.001f);
}

void test_11500_entity_parity_and_5pct_cliff() {
  using namespace Blunder;
  constexpr uint32_t kCount = 11500;
  constexpr uint32_t kUniqueMeshes = 64;
  SceneInstance scene;
  RenderSystem render;

  eastl::vector<eastl::shared_ptr<MeshAsset>> meshes;
  meshes.reserve(kUniqueMeshes);
  for (uint32_t i = 0; i < kUniqueMeshes; ++i) {
    char path[64];
    std::snprintf(path, sizeof(path), "tests/dod/parity_%03u.mesh", i);
    auto m = makeMesh(path);
    registerStub(render, m, true);
    meshes.push_back(eastl::move(m));
  }

  eastl::vector<EntityId> entities;
  entities.reserve(kCount);
  for (uint32_t i = 0; i < kCount; ++i) {
    char name[32];
    std::snprintf(name, sizeof(name), "E_%05u", i);
    const EntityId id = scene.createEntity(
        name, Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = meshes[i % kUniqueMeshes];
    scene.setMeshRenderer(id, eastl::move(mr));
    entities.push_back(id);
  }
  const EntityId cam = scene.createEntity(
      "Cam", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);

  expect_eq_size("parity: 11500 gpu draws", render.gpuDrivenDrawCount(), kCount);
  const uint32_t base_rebuilds = render.meshDrawListRebuildCount();
  const uint64_t base_gen = render.gpuDrivenDrawGeneration();
  const uint64_t base_pick = render.pickInstancesDirtyMarkCount();

  // Steady state: 0 rebuilds, 0 gen bump, 0 pick dirty.
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("parity: steady no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_eq_u64("parity: steady no gen bump", render.gpuDrivenDrawGeneration(),
                base_gen);
  expect_eq_u64("parity: steady no pick dirty",
                render.pickInstancesDirtyMarkCount(), base_pick);

  // Camera-only move & identical TRS: 0 rebuilds, 0 pick dirty.
  scene.setTransform(cam, Vec3(5.0f, 6.0f, 7.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  scene.setTransform(entities[0], Vec3(0.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("parity: cam/noop no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_eq_u64("parity: cam/noop no pick dirty",
                render.pickInstancesDirtyMarkCount(), base_pick);

  // 5% dirty (575 entities > old 512 cliff): 0 rebuilds, pick dirty +1, exact matrices.
  constexpr uint32_t kDirtyCount = 575;
  for (uint32_t k = 0; k < kDirtyCount; ++k) {
    const uint32_t idx = k * 20u;
    scene.setTransform(entities[idx],
                       Vec3(static_cast<float>(idx), 99.0f, -3.5f),
                       glm::identity<Quat>(), Vec3(1.0f));
  }
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("parity: 5pct dirty no rebuild",
                render.meshDrawListRebuildCount(), base_rebuilds);
  expect_eq_u64("parity: 5pct dirty no gen bump",
                render.gpuDrivenDrawGeneration(), base_gen);
  expect_eq_u64("parity: 5pct dirty pick dirty +1",
                render.pickInstancesDirtyMarkCount(), base_pick + 1u);

  for (uint32_t k = 0; k < kDirtyCount; ++k) {
    const uint32_t idx = k * 20u;
    glm::mat4 model(1.0f);
    expect_true("parity: dirty draw exists",
                render.findDrawModelForEntity(entities[idx], model));
    if (g_failures > 10) {
      break;
    }
    expect_vec3_near("parity: dirty matrix", glm::vec3(model[3]),
                     glm::vec3(static_cast<float>(idx), 99.0f, -3.5f));
  }
  glm::mat4 untouched(1.0f);
  expect_true("parity: untouched draw exists",
              render.findDrawModelForEntity(entities[1], untouched));
  expect_vec3_near("parity: untouched matrix", glm::vec3(untouched[3]),
                   glm::vec3(1.0f, 0.0f, 0.0f));

  // Verify null scene clears draws cleanly.
  syncSceneToRender(&render, nullptr);
  expect_eq_size("parity: null scene clears draws", render.gpuDrivenDrawCount(),
                 0u);
}

void test_opaque_reactivation_with_transparent_slots() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;
  auto mesh_fwd = makeMesh("tests/dod/react_fwd.mesh");
  auto mesh_gpu = makeMesh("tests/dod/react_gpu.mesh");
  auto mat_trans =
      makeMaterial("tests/dod/react_trans.mat", cgltf_alpha_mode_blend, 0.5f);
  registerStub(render, mesh_fwd, false);
  registerStub(render, mesh_gpu, true);

  const EntityId op0 = scene.createEntity(
      "Op0", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId op1 = scene.createEntity(
      "Op1", Vec3(1.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId tr0 = scene.createEntity(
      "Tr0", Vec3(2.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId tr1 = scene.createEntity(
      "Tr1", Vec3(3.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId g0 = scene.createEntity(
      "Gpu0", Vec3(4.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));

  MeshRendererComponent op_mr{};
  op_mr.mesh = mesh_fwd;
  scene.setMeshRenderer(op0, op_mr);
  scene.setMeshRenderer(op1, op_mr);

  MeshRendererComponent tr_mr{};
  tr_mr.mesh = mesh_fwd;
  tr_mr.material = mat_trans;
  scene.setMeshRenderer(tr0, tr_mr);
  scene.setMeshRenderer(tr1, tr_mr);

  MeshRendererComponent gpu_mr{};
  gpu_mr.mesh = mesh_gpu;
  scene.setMeshRenderer(g0, gpu_mr);

  auto verify_dense_unique_slots = [&](const char* label,
                                       const eastl::vector<EntityId>& ids) {
    eastl::vector<uint8_t> seen(ids.size(), 0u);
    for (EntityId id : ids) {
      uint32_t slot = UINT32_MAX;
      expect_true(label, render.findForwardSlotIndexForEntity(id, slot));
      expect_true(label, slot < ids.size());
      if (slot < ids.size()) {
        expect_true(label, seen[slot] == 0u);
        seen[slot] = 1u;
      }
    }
  };

  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  const uint32_t base_rebuilds = render.meshDrawListRebuildCount();
  verify_dense_unique_slots("react: init slots", {op0, op1, tr0, tr1});

  // Hide op0 while transparent draws exist.
  const uint64_t vp_gen0 = render.getViewportRenderGeneration();
  scene.setObjectActive(op0, false);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("react: op0 off no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_true("react: op0 off bumps viewport gen",
              render.getViewportRenderGeneration() > vp_gen0);
  verify_dense_unique_slots("react: after op0 off", {op1, tr0, tr1});

  // Reactivate op0 while transparent draws exist -> no slot_index collision.
  const uint64_t vp_gen1 = render.getViewportRenderGeneration();
  scene.setObjectActive(op0, true);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("react: op0 on no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_true("react: op0 on bumps viewport gen",
              render.getViewportRenderGeneration() > vp_gen1);
  verify_dense_unique_slots("react: after op0 on", {op0, op1, tr0, tr1});

  // Incremental GPU-driven visibility remove/add also bumps viewport gen.
  const uint64_t vp_gen2 = render.getViewportRenderGeneration();
  scene.setObjectActive(g0, false);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("react: g0 off no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_true("react: g0 off bumps viewport gen",
              render.getViewportRenderGeneration() > vp_gen2);

  const uint64_t vp_gen3 = render.getViewportRenderGeneration();
  scene.setObjectActive(g0, true);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("react: g0 on no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_true("react: g0 on bumps viewport gen",
              render.getViewportRenderGeneration() > vp_gen3);
}

void test_bone_attached_visibility_and_host_move() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;
  auto mesh = makeMesh("tests/dod/bone_reg.mesh");
  registerStub(render, mesh, true);

  const Vec3 initial_host_pos(2.0f, 3.0f, 0.0f);
  const EntityId host = scene.createEntity(
      "Host", initial_host_pos, glm::identity<Quat>(), Vec3(1.0f));
  const EntityId bone_node = scene.createEntity(
      "Tip", Vec3(0.0f, 1.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f), host);
  const EntityId prop = scene.createEntity(
      "Prop", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), bone_node);
  MeshRendererComponent mr{};
  mr.mesh = mesh;
  scene.setMeshRenderer(prop, mr);

  Object* host_obj = scene.ensureBoundObject(host);
  Skeleton* skel = host_obj->ensureSkeleton();
  const int root_idx = skel->addBone("Root", -1);
  const int tip_idx = skel->addBone("Tip", root_idx);
  BoneTransform rest{};
  rest.translation = Vec3(0.0f, 1.0f, 0.0f);
  skel->setBoneRestLocal(static_cast<size_t>(tip_idx), rest);
  skel->resetPoseToRest();
  SkeletonSpringBoneModifier* spring = host_obj->addSkeletonSpringBoneModifier();
  spring->setRootBoneName("Root");
  spring->setEndBoneName("Tip");
  spring->setStiffness(0.0f);
  spring->setDrag(0.0f);
  spring->setGravity(Vec3(0.0f, 0.0f, -30.0f));
  spring->setDeltaTime(1.0f / 30.0f);
  for (int i = 0; i < 15; ++i) {
    spring->apply(*skel);
  }
  skel->rebuildPoseBuffers();

  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  const uint32_t base_rebuilds = render.meshDrawListRebuildCount();
  const uint64_t stable_rev = skel->poseRevision();

  glm::mat4 sagged_model(1.0f);
  expect_true("bone_reg: initial draw present",
              render.findDrawModelForEntity(prop, sagged_model));
  const glm::vec3 sagged_pos = glm::vec3(sagged_model[3]);
  expect_true("bone_reg: initially sagged", sagged_pos.z < -0.02f);

  // (A) off -> on across frames with UNCHANGED poseRevision().
  scene.setObjectActive(prop, false);
  syncSceneToRender(&render, &scene);
  expect_eq_size("bone_reg: hidden after off", render.gpuDrivenDrawCount(), 0u);
  expect_eq_u64("bone_reg: poseRevision unchanged", skel->poseRevision(),
                stable_rev);

  scene.setObjectActive(prop, true);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("bone_reg: off->on no rebuild",
                render.meshDrawListRebuildCount(), base_rebuilds);
  glm::mat4 after_toggle(1.0f);
  expect_true("bone_reg: draw restored",
              render.findDrawModelForEntity(prop, after_toggle));
  expect_vec3_near("bone_reg: off->on kept animated pose",
                   glm::vec3(after_toggle[3]), sagged_pos);

  // (B) same-frame off -> on with unchanged poseRevision().
  scene.setObjectActive(prop, false);
  scene.setObjectActive(prop, true);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("bone_reg: same-frame no rebuild",
                render.meshDrawListRebuildCount(), base_rebuilds);
  glm::mat4 after_same_frame(1.0f);
  expect_true("bone_reg: same-frame draw present",
              render.findDrawModelForEntity(prop, after_same_frame));
  expect_vec3_near("bone_reg: same-frame kept animated pose",
                   glm::vec3(after_same_frame[3]), sagged_pos);

  // (C) host transform move must NOT overwrite bone-attached pose with rest pose.
  const Vec3 new_host_pos(12.0f, -5.0f, 4.0f);
  scene.setTransform(host, new_host_pos, glm::identity<Quat>(), Vec3(1.0f));
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_u32("bone_reg: host move no rebuild",
                render.meshDrawListRebuildCount(), base_rebuilds);
  glm::mat4 after_host_move(1.0f);
  expect_true("bone_reg: host move draw present",
              render.findDrawModelForEntity(prop, after_host_move));
  expect_vec3_near("bone_reg: host move preserved bone offset",
                   glm::vec3(after_host_move[3]),
                   sagged_pos + (new_host_pos - initial_host_pos));
}

void test_swap_and_pop_and_invalidate_clears_draws() {
  using namespace Blunder;
  // 1) GpuDriven swap-and-pop removeMeshDraw (slot 0 != last).
  {
    SceneInstance scene;
    RenderSystem render;
    auto mesh = makeMesh("tests/dod/sap_gpu.mesh");
    registerStub(render, mesh, true);

    const EntityId g0 = scene.createEntity(
        "G0", Vec3(1.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId g1 = scene.createEntity(
        "G1", Vec3(2.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId g2 = scene.createEntity(
        "G2", Vec3(3.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(g0, mr);
    scene.setMeshRenderer(g1, mr);
    scene.setMeshRenderer(g2, mr);
    scene.tick(0.0f);
    syncSceneToRender(&render, &scene);
    expect_eq_size("sap_gpu: init count", render.gpuDrivenDrawCount(), 3u);

    const uint64_t vp_before = render.getViewportRenderGeneration();
    expect_true("sap_gpu: removeMeshDraw(g0)", render.removeMeshDraw(g0));
    expect_true("sap_gpu: removeMeshDraw bumps viewport gen",
                render.getViewportRenderGeneration() > vp_before);
    expect_eq_size("sap_gpu: count after remove", render.gpuDrivenDrawCount(),
                   2u);
    expect_true("sap_gpu: g0 gone", !render.hasMeshDraw(g0));
    glm::mat4 m1(1.0f);
    glm::mat4 m2(1.0f);
    expect_true("sap_gpu: g1 present", render.findDrawModelForEntity(g1, m1));
    expect_true("sap_gpu: g2 present", render.findDrawModelForEntity(g2, m2));
    expect_vec3_near("sap_gpu: g1 pos intact", glm::vec3(m1[3]),
                     glm::vec3(2.0f, 0.0f, 0.0f));
    expect_vec3_near("sap_gpu: g2 pos intact", glm::vec3(m2[3]),
                     glm::vec3(3.0f, 0.0f, 0.0f));
  }

  // 2) SceneInstance::clearMeshRenderer swap-and-pop with >= 2 renderers.
  {
    SceneInstance scene;
    RenderSystem render;
    auto mesh = makeMesh("tests/dod/sap_scene.mesh");
    registerStub(render, mesh, true);

    const EntityId e0 = scene.createEntity(
        "E0", Vec3(10.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId e1 = scene.createEntity(
        "E1", Vec3(20.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId e2 = scene.createEntity(
        "E2", Vec3(30.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(e0, mr);
    scene.setMeshRenderer(e1, mr);
    scene.setMeshRenderer(e2, mr);
    scene.tick(0.0f);
    syncSceneToRender(&render, &scene);
    expect_eq_size("sap_scene: init count", render.gpuDrivenDrawCount(), 3u);

    scene.clearMeshRenderer(e0);
    expect_true("sap_scene: e0 renderer cleared",
                scene.getMeshRenderer(e0) == nullptr);
    expect_true("sap_scene: e1 renderer intact",
                scene.getMeshRenderer(e1) != nullptr);
    expect_true("sap_scene: e2 renderer intact",
                scene.getMeshRenderer(e2) != nullptr);
    syncSceneToRender(&render, &scene);
    expect_eq_size("sap_scene: count after clear e0",
                   render.gpuDrivenDrawCount(), 2u);
    glm::mat4 m1(1.0f);
    glm::mat4 m2(1.0f);
    expect_true("sap_scene: e0 draw gone", !render.hasMeshDraw(e0));
    expect_true("sap_scene: e1 draw intact",
                render.findDrawModelForEntity(e1, m1));
    expect_true("sap_scene: e2 draw intact",
                render.findDrawModelForEntity(e2, m2));
    expect_vec3_near("sap_scene: e1 pos", glm::vec3(m1[3]),
                     glm::vec3(20.0f, 0.0f, 0.0f));
    expect_vec3_near("sap_scene: e2 pos", glm::vec3(m2[3]),
                     glm::vec3(30.0f, 0.0f, 0.0f));
  }

  // 3) invalidateAllGpuMeshes() clears all draw lists immediately.
  {
    SceneInstance scene;
    RenderSystem render;
    auto mesh_gpu = makeMesh("tests/dod/inv_gpu.mesh");
    auto mesh_fwd = makeMesh("tests/dod/inv_fwd.mesh");
    auto mat_trans =
        makeMaterial("tests/dod/inv_trans.mat", cgltf_alpha_mode_blend, 0.5f);
    registerStub(render, mesh_gpu, true);
    registerStub(render, mesh_fwd, false);

    const EntityId g = scene.createEntity(
        "InvG", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId op = scene.createEntity(
        "InvOp", Vec3(1.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId tr = scene.createEntity(
        "InvTr", Vec3(2.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));

    MeshRendererComponent mr_g{};
    mr_g.mesh = mesh_gpu;
    scene.setMeshRenderer(g, mr_g);
    MeshRendererComponent mr_op{};
    mr_op.mesh = mesh_fwd;
    scene.setMeshRenderer(op, mr_op);
    MeshRendererComponent mr_tr{};
    mr_tr.mesh = mesh_fwd;
    mr_tr.material = mat_trans;
    scene.setMeshRenderer(tr, mr_tr);

    scene.tick(0.0f);
    syncSceneToRender(&render, &scene);
    expect_eq_size("inv: gpu before", render.gpuDrivenDrawCount(), 1u);
    expect_eq_size("inv: opaque before", render.opaqueMeshDrawCount(), 1u);
    expect_eq_size("inv: transparent before",
                   render.transparentMeshDrawCount(), 1u);

    const uint64_t vp_before = render.getViewportRenderGeneration();
    render.invalidateAllGpuMeshes();
    expect_eq_size("inv: gpu cleared", render.gpuDrivenDrawCount(), 0u);
    expect_eq_size("inv: opaque cleared", render.opaqueMeshDrawCount(), 0u);
    expect_eq_size("inv: transparent cleared",
                   render.transparentMeshDrawCount(), 0u);
    expect_true("inv: g slot cleared", !render.hasMeshDraw(g));
    expect_true("inv: op slot cleared", !render.hasMeshDraw(op));
    expect_true("inv: tr slot cleared", !render.hasMeshDraw(tr));
    expect_true("inv: bumps viewport gen",
                render.getViewportRenderGeneration() > vp_before);
  }
}

void test_transparent_slot_invariance() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;
  auto mesh = makeMesh("tests/dod/trans_inv.mesh");
  auto mat =
      makeMaterial("tests/dod/trans_inv.mat", cgltf_alpha_mode_blend, 0.5f);
  registerStub(render, mesh, false);

  const EntityId a = scene.createEntity(
      "TrA", Vec3(1.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId b = scene.createEntity(
      "TrB", Vec3(2.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  MeshRendererComponent mr{};
  mr.mesh = mesh;
  mr.material = mat;
  scene.setMeshRenderer(a, mr);
  scene.setMeshRenderer(b, mr);
  scene.tick(0.0f);
  syncSceneToRender(&render, &scene);
  expect_eq_size("trans: 2 draws", render.transparentMeshDrawCount(), 2u);

  const glm::mat4 moved_b =
      glm::translate(glm::mat4(1.0f), glm::vec3(12.0f, 34.0f, 56.0f));
  expect_true("trans: updateMeshDrawPose b changed",
              render.updateMeshDrawPose(b, moved_b, nullptr, {}));
  expect_true("trans: updateMeshDrawPose b same returns false",
              !render.updateMeshDrawPose(b, moved_b, nullptr, {}));
  glm::mat4 out_b(1.0f);
  expect_true("trans: b model readable", render.findDrawModelForEntity(b, out_b));
  expect_vec3_near("trans: b model updated", glm::vec3(out_b[3]),
                   glm::vec3(12.0f, 34.0f, 56.0f));
}

void test_cyclic_parent_hierarchy_flags_terminate() {
  using namespace Blunder;
  // 2-node cycle (A <-> B) with a hanging child (Leaf -> A), plus a 3-node
  // cycle (C0 -> C1 -> C2 -> C0).
  Scene cyclic;
  auto& defs = cyclic.getEntities();
  auto push_def = [&](const char* name, const char* parent,
                      const Vec3& pos = Vec3(0.0f)) {
    SceneEntityDefinition d;
    d.name = name;
    d.parent_name = parent;
    d.position = pos;
    d.active = true;
    defs.push_back(eastl::move(d));
  };
  push_def("A", "B");
  push_def("B", "A");
  push_def("Leaf", "A", Vec3(1.0f, 0.0f, 0.0f));
  push_def("C0", "C1");
  push_def("C1", "C2");
  push_def("C2", "C0");

  SceneInstance scene;
  expect_true("cycle: instantiate succeeds", scene.instantiate(cyclic));

  const EntityId a = scene.findEntityByName("A");
  const EntityId b = scene.findEntityByName("B");
  const EntityId leaf = scene.findEntityByName("Leaf");
  const EntityId c0 = scene.findEntityByName("C0");
  const EntityId c1 = scene.findEntityByName("C1");
  const EntityId c2 = scene.findEntityByName("C2");
  expect_true("cycle: entities exist",
              isValid(a) && isValid(b) && isValid(leaf) && isValid(c0) &&
                  isValid(c1) && isValid(c2));

  // Initial flags must be active and non-omitted (not trapped at 0).
  expect_true("cycle: A active init", scene.isActiveInHierarchy(a));
  expect_true("cycle: B active init", scene.isActiveInHierarchy(b));
  expect_true("cycle: Leaf active init", scene.isActiveInHierarchy(leaf));
  expect_true("cycle: C0 active init", scene.isActiveInHierarchy(c0));
  expect_true("cycle: C1 active init", scene.isActiveInHierarchy(c1));
  expect_true("cycle: C2 active init", scene.isActiveInHierarchy(c2));
  expect_true("cycle: A not omitted init", !scene.isOmittedFromDocument(a));
  expect_true("cycle: Leaf not omitted init", !scene.isOmittedFromDocument(leaf));

  // setObjectActive must terminate and propagate to Leaf.
  scene.setObjectActive(a, false);
  expect_true("cycle: A inactive after off", !scene.isActiveInHierarchy(a));
  expect_true("cycle: Leaf inactive after A off",
              !scene.isActiveInHierarchy(leaf));
  scene.setObjectActive(a, true);
  expect_true("cycle: A active after on", scene.isActiveInHierarchy(a));
  expect_true("cycle: Leaf active after A on", scene.isActiveInHierarchy(leaf));

  // softDeleteEntity and restoreEntity must terminate and not leave flags stuck.
  expect_true("cycle: softDelete A", scene.softDeleteEntity(a));
  expect_true("cycle: A omitted after delete", scene.isOmittedFromDocument(a));
  expect_true("cycle: Leaf omitted after delete",
              scene.isOmittedFromDocument(leaf));
  expect_true("cycle: A inactive after delete", !scene.isActiveInHierarchy(a));
  expect_true("cycle: restore A", scene.restoreEntity(a));
  expect_true("cycle: A restored", !scene.isOmittedFromDocument(a));
  expect_true("cycle: Leaf restored", !scene.isOmittedFromDocument(leaf));
  expect_true("cycle: A active after restore", scene.isActiveInHierarchy(a));
  expect_true("cycle: Leaf active after restore",
              scene.isActiveInHierarchy(leaf));

  // Reparenting B under its own descendant A must remain rejected.
  expect_true("cycle: setEntityParent rejects cycle",
              !scene.setEntityParent(b, a));
  expect_true("cycle: setTransform terminates",
              scene.setTransform(a, Vec3(2.0f, 0.0f, 0.0f),
                                 glm::identity<Quat>(), Vec3(1.0f)));
  PlayPoseOverlayMap overlay;
  const Mat4 world_a = worldMatrixWithPlayPoseOverlay(scene, a, &overlay);
  expect_vec3_near("cycle: worldMatrixWithPlayPoseOverlay terminates",
                   glm::vec3(world_a[3]), glm::vec3(2.0f, 0.0f, 0.0f));
  expect_true("cycle: findSkeletonForEntity terminates",
              scene.findSkeletonForEntity(a) == nullptr);

  // Duplicate entity names: nearest previous definition rule stays intact.
  Scene dup_scene;
  auto& dup_defs = dup_scene.getEntities();
  auto push_dup = [&](const char* name, const char* parent, const Vec3& pos) {
    SceneEntityDefinition d;
    d.name = name;
    d.parent_name = parent;
    d.position = pos;
    d.active = true;
    dup_defs.push_back(eastl::move(d));
  };
  push_dup("DupRoot", "", Vec3(10.0f, 0.0f, 0.0f));
  push_dup("Child1", "DupRoot", Vec3(1.0f, 0.0f, 0.0f));
  push_dup("DupRoot", "", Vec3(20.0f, 0.0f, 0.0f));
  push_dup("Child2", "DupRoot", Vec3(2.0f, 0.0f, 0.0f));
  SceneInstance dup_inst;
  expect_true("cycle/dup: instantiate succeeds", dup_inst.instantiate(dup_scene));
  dup_inst.ensureWorldMatrices();
  const EntityId ch1 = dup_inst.findEntityByName("Child1");
  const EntityId ch2 = dup_inst.findEntityByName("Child2");
  expect_vec3_near("cycle/dup: Child1 under first DupRoot",
                   glm::vec3(dup_inst.getWorldMatrix(ch1)[3]),
                   glm::vec3(11.0f, 0.0f, 0.0f));
  expect_vec3_near("cycle/dup: Child2 under second DupRoot",
                   glm::vec3(dup_inst.getWorldMatrix(ch2)[3]),
                   glm::vec3(22.0f, 0.0f, 0.0f));
}

void test_play_pose_overlay_incremental_patch() {
  using namespace Blunder;
  struct FakePlayIpc {
    bool running{false};
    bool connected{false};
    bool ready{false};
    std::vector<PlayIpcPosesRecord> pending_poses;
    std::vector<PlayIpcReloadRecord> pending_reloads;
  } fake;

  PlaySessionHooks hooks;
  hooks.resolve_player = []() {
    return std::filesystem::path("engine_player.exe");
  };
  hooks.allocate_endpoint = []() {
    PlayIpcEndpoint ep;
    ep.ok = true;
    ep.host = "127.0.0.1";
    ep.port = 4243;
    return ep;
  };
  hooks.spawn = [&](const PlaySpawnArgs&) {
    fake.running = true;
    return true;
  };
  hooks.is_process_running = [&]() { return fake.running; };
  hooks.terminate_process = [&]() { fake.running = false; };
  hooks.ipc_connect = [&](const PlayIpcEndpoint&) {
    fake.connected = true;
    return true;
  };
  hooks.ipc_wait_ready = [&](int) {
    fake.ready = fake.connected;
    return fake.ready;
  };
  hooks.ipc_send = [](PlayIpcCommand) { return true; };
  hooks.ipc_close = [&]() {
    fake.connected = false;
    fake.ready = false;
  };
  hooks.ipc_poll_poses = [&]() {
    std::vector<PlayIpcPosesRecord> out;
    out.swap(fake.pending_poses);
    return out;
  };
  hooks.ipc_poll_reloads = [&]() {
    std::vector<PlayIpcReloadRecord> out;
    out.swap(fake.pending_reloads);
    return out;
  };

  SceneInstance scene;
  RenderSystem render;
  auto mesh = makeMesh("tests/dod/overlay_box.mesh");
  registerStub(render, mesh, true);

  const EntityId mover = scene.createEntity(
      "Mover", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId mover_child = scene.createEntity(
      "MoverChild", Vec3(0.0f, 0.0f, 2.0f), glm::identity<Quat>(), Vec3(1.0f),
      mover);
  const EntityId static_box = scene.createEntity(
      "StaticBox", Vec3(-5.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId late_mover = scene.createEntity(
      "LateMover", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId dup0 = scene.createEntity(
      "Dup", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId dup1 = scene.createEntity(
      "Dup", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));

  const Vec3 host_authored(2.0f, 3.0f, 0.0f);
  const EntityId rig_host = scene.createEntity(
      "RigHost", host_authored, glm::identity<Quat>(), Vec3(1.0f));
  const EntityId tip = scene.createEntity(
      "Tip", Vec3(0.0f, 1.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f),
      rig_host);
  const EntityId rig_prop = scene.createEntity(
      "RigProp", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), tip);

  Object* host_obj = scene.ensureBoundObject(rig_host);
  Skeleton* skel = host_obj->ensureSkeleton();
  const int root_idx = skel->addBone("Root", -1);
  const int tip_idx = skel->addBone("Tip", root_idx);
  BoneTransform rest{};
  rest.translation = Vec3(0.0f, 1.0f, 0.0f);
  skel->setBoneRestLocal(static_cast<size_t>(tip_idx), rest);
  skel->resetPoseToRest();
  SkeletonSpringBoneModifier* spring = host_obj->addSkeletonSpringBoneModifier();
  spring->setRootBoneName("Root");
  spring->setEndBoneName("Tip");
  spring->setStiffness(0.0f);
  spring->setDrag(0.0f);
  spring->setGravity(Vec3(0.0f, 0.0f, -30.0f));
  spring->setDeltaTime(1.0f / 30.0f);
  for (int i = 0; i < 15; ++i) {
    spring->apply(*skel);
  }
  skel->rebuildPoseBuffers();

  MeshRendererComponent mr{};
  mr.mesh = mesh;
  scene.setMeshRenderer(mover, mr);
  scene.setMeshRenderer(mover_child, mr);
  scene.setMeshRenderer(static_box, mr);
  scene.setMeshRenderer(late_mover, mr);
  scene.setMeshRenderer(dup0, mr);
  scene.setMeshRenderer(dup1, mr);
  scene.setMeshRenderer(rig_prop, mr);
  scene.tick(0.0f);

  g_runtime_global_context.m_play_session =
      eastl::make_unique<PlaySessionController>(std::move(hooks));
  PlaySessionController& ctrl = *g_runtime_global_context.m_play_session;

  syncSceneToRender(&render, &scene);
  glm::mat4 initial_prop(1.0f);
  expect_true("overlay: initial rig_prop draw",
              render.findDrawModelForEntity(rig_prop, initial_prop));
  const glm::vec3 initial_prop_pos(initial_prop[3]);
  expect_true("overlay: rig_prop initially sagged", initial_prop_pos.z < -0.02f);

  PlaySessionRequest req;
  req.project_root = "/virtual/fake";
  req.scene = "scene.scene.asset";
  req.headless = true;
  expect_true("overlay: play starts", ctrl.play(req));
  ctrl.poll();
  expect_true("overlay: playing", ctrl.state() == PlaySessionState::Playing);

  auto make_pose = [](const char* name, float x, float y, float z) {
    PlayIpcPoseEntity e;
    e.name = name;
    e.t[0] = x;
    e.t[1] = y;
    e.t[2] = z;
    e.r[3] = 1.0f;
    e.s[0] = 1.0f;
    e.s[1] = 1.0f;
    e.s[2] = 1.0f;
    return e;
  };

  // Transition from empty overlay -> non-empty overlay.
  {
    PlayIpcPosesRecord rec;
    rec.entities.push_back(make_pose("Mover", 10.0f, 0.0f, 0.0f));
    fake.pending_poses.push_back(rec);
    ctrl.poll();
    syncSceneToRender(&render, &scene);
  }
  const uint32_t base_rebuilds = render.meshDrawListRebuildCount();
  glm::mat4 m(1.0f);
  expect_true("overlay: init Mover draw",
              render.findDrawModelForEntity(mover, m));
  expect_vec3_near("overlay: init Mover pos", glm::vec3(m[3]),
                   glm::vec3(10.0f, 0.0f, 0.0f));
  expect_true("overlay: init MoverChild draw",
              render.findDrawModelForEntity(mover_child, m));
  expect_vec3_near("overlay: init MoverChild pos", glm::vec3(m[3]),
                   glm::vec3(10.0f, 0.0f, 2.0f));
  expect_true("overlay: init StaticBox draw",
              render.findDrawModelForEntity(static_box, m));
  expect_vec3_near("overlay: init StaticBox pos", glm::vec3(m[3]),
                   glm::vec3(-5.0f, 0.0f, 0.0f));

  // Unchanged steady frame: no rebuild, no pick dirty bump.
  const uint64_t pick_before_steady = render.pickInstancesDirtyMarkCount();
  syncSceneToRender(&render, &scene);
  expect_eq_u32("overlay: steady no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_eq_u64("overlay: steady no pick dirty",
                render.pickInstancesDirtyMarkCount(), pick_before_steady);

  // Diff updating Mover, RigHost, adding LateMover, and moving both Dup entities.
  {
    PlayIpcPosesRecord rec;
    rec.entities.push_back(make_pose("Mover", 25.0f, 3.0f, 0.0f));
    rec.entities.push_back(make_pose("RigHost", 5.0f, 0.0f, 0.0f));
    rec.entities.push_back(make_pose("LateMover", 7.0f, 8.0f, 9.0f));
    rec.entities.push_back(make_pose("Dup", 4.0f, 0.0f, 0.0f));
    fake.pending_poses.push_back(rec);
    ctrl.poll();
    syncSceneToRender(&render, &scene);
  }
  expect_eq_u32("overlay: diff no rebuild", render.meshDrawListRebuildCount(),
                base_rebuilds);
  expect_true("overlay: diff Mover", render.findDrawModelForEntity(mover, m));
  expect_vec3_near("overlay: diff Mover pos", glm::vec3(m[3]),
                   glm::vec3(25.0f, 3.0f, 0.0f));
  expect_true("overlay: diff MoverChild",
              render.findDrawModelForEntity(mover_child, m));
  expect_vec3_near("overlay: diff MoverChild pos", glm::vec3(m[3]),
                   glm::vec3(25.0f, 3.0f, 2.0f));
  expect_true("overlay: diff LateMover",
              render.findDrawModelForEntity(late_mover, m));
  expect_vec3_near("overlay: diff LateMover pos", glm::vec3(m[3]),
                   glm::vec3(7.0f, 8.0f, 9.0f));
  expect_true("overlay: diff dup0", render.findDrawModelForEntity(dup0, m));
  expect_vec3_near("overlay: diff dup0 pos", glm::vec3(m[3]),
                   glm::vec3(4.0f, 0.0f, 0.0f));
  expect_true("overlay: diff dup1", render.findDrawModelForEntity(dup1, m));
  expect_vec3_near("overlay: diff dup1 pos", glm::vec3(m[3]),
                   glm::vec3(4.0f, 0.0f, 0.0f));
  expect_true("overlay: diff rig_prop",
              render.findDrawModelForEntity(rig_prop, m));
  expect_vec3_near("overlay: diff rig_prop kept bone sag", glm::vec3(m[3]),
                   initial_prop_pos + (glm::vec3(5.0f, 0.0f, 0.0f) -
                                       host_authored));
  expect_true("overlay: diff StaticBox untouched",
              render.findDrawModelForEntity(static_box, m));
  expect_vec3_near("overlay: diff StaticBox pos", glm::vec3(m[3]),
                   glm::vec3(-5.0f, 0.0f, 0.0f));

  // Multiple separate poll() calls before one syncSceneToRender().
  {
    PlayIpcPosesRecord r1;
    r1.entities.push_back(make_pose("Mover", 30.0f, 0.0f, 0.0f));
    fake.pending_poses.push_back(r1);
    ctrl.poll();
    PlayIpcPosesRecord r2;
    r2.entities.push_back(make_pose("LateMover", 11.0f, 0.0f, 0.0f));
    fake.pending_poses.push_back(r2);
    ctrl.poll();
    syncSceneToRender(&render, &scene);
  }
  expect_eq_u32("overlay: multi-poll no rebuild",
                render.meshDrawListRebuildCount(), base_rebuilds);
  expect_true("overlay: multi-poll Mover",
              render.findDrawModelForEntity(mover, m));
  expect_vec3_near("overlay: multi-poll Mover pos", glm::vec3(m[3]),
                   glm::vec3(30.0f, 0.0f, 0.0f));
  expect_true("overlay: multi-poll LateMover",
              render.findDrawModelForEntity(late_mover, m));
  expect_vec3_near("overlay: multi-poll LateMover pos", glm::vec3(m[3]),
                   glm::vec3(11.0f, 0.0f, 0.0f));

  // Identical TRS re-send must not bump poseOverlayGeneration().
  const uint64_t gen_before_dup = ctrl.poseOverlayGeneration();
  {
    PlayIpcPosesRecord same;
    same.entities.push_back(make_pose("Mover", 30.0f, 0.0f, 0.0f));
    fake.pending_poses.push_back(same);
    ctrl.poll();
  }
  expect_eq_u64("overlay: identical TRS keeps gen",
                ctrl.poseOverlayGeneration(), gen_before_dup);

  // Reload clears overlay AND new poses arrive before next sync -> full rebuild.
  {
    PlayIpcReloadRecord reload_ok;
    reload_ok.ok = true;
    fake.pending_reloads.push_back(reload_ok);
    PlayIpcPosesRecord post_reload;
    post_reload.entities.push_back(make_pose("Mover", 1.0f, 0.0f, 0.0f));
    fake.pending_poses.push_back(post_reload);
    ctrl.poll();
    syncSceneToRender(&render, &scene);
  }
  expect_true("overlay: reload+pose rebuilds",
              render.meshDrawListRebuildCount() > base_rebuilds);
  expect_true("overlay: reload+pose Mover",
              render.findDrawModelForEntity(mover, m));
  expect_vec3_near("overlay: reload+pose Mover pos", glm::vec3(m[3]),
                   glm::vec3(1.0f, 0.0f, 0.0f));
  expect_true("overlay: reload+pose LateMover reverted",
              render.findDrawModelForEntity(late_mover, m));
  expect_vec3_near("overlay: reload+pose LateMover pos", glm::vec3(m[3]),
                   glm::vec3(0.0f, 0.0f, 0.0f));

  // Stop clears overlay -> rebuild reverts all draws to authored poses.
  const uint32_t rebuilds_before_stop = render.meshDrawListRebuildCount();
  expect_true("overlay: stop ok", ctrl.stop());
  syncSceneToRender(&render, &scene);
  expect_true("overlay: stop rebuilds",
              render.meshDrawListRebuildCount() > rebuilds_before_stop);
  expect_true("overlay: stop Mover reverted",
              render.findDrawModelForEntity(mover, m));
  expect_vec3_near("overlay: stop Mover pos", glm::vec3(m[3]),
                   glm::vec3(0.0f, 0.0f, 0.0f));
  expect_true("overlay: stop MoverChild reverted",
              render.findDrawModelForEntity(mover_child, m));
  expect_vec3_near("overlay: stop MoverChild pos", glm::vec3(m[3]),
                   glm::vec3(0.0f, 0.0f, 2.0f));

  g_runtime_global_context.m_play_session.reset();
}

}  // namespace

int main() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  test_soft_delete_and_restore();
  test_active_toggles_and_forward_slots();
  test_reparenting_and_child_links();
  test_direct_entity_mutation_and_asset_swaps();
  test_multi_render_system_isolation_and_inactive_bone_attach();
  test_11500_entity_parity_and_5pct_cliff();
  test_transparent_slot_invariance();
  test_opaque_reactivation_with_transparent_slots();
  test_bone_attached_visibility_and_host_move();
  test_swap_and_pop_and_invalidate_clears_draws();
  test_cyclic_parent_hierarchy_flags_terminate();
  test_play_pose_overlay_incremental_patch();

  g_runtime_global_context.m_logger_system.reset();
  if (g_failures == 0) {
    std::printf("scene_render_sync_dod_test: all passed\n");
    return 0;
  }
  std::fprintf(stderr, "scene_render_sync_dod_test: %d failure(s)\n",
               g_failures);
  return 1;
}
