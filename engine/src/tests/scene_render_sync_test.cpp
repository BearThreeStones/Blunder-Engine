#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/core/object/skeleton_spring_bone_modifier.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/resource/asset/mesh_asset.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/vector.h"

#include <cstdint>
#include <cstdio>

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

eastl::shared_ptr<Blunder::MeshAsset> makeUnitMesh() {
  using namespace Blunder;
  MeshVertex v0{};
  MeshVertex v1{};
  v0.position = glm::vec3(0.0f, 0.0f, 0.0f);
  v1.position = glm::vec3(1.0f, 1.0f, 1.0f);
  return eastl::make_shared<MeshAsset>(
      Asset::Meta{}, eastl::vector<MeshVertex>{v0, v1}, eastl::vector<uint32_t>{});
}

}  // namespace

int main() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  {
    SceneInstance scene;
    const EntityId root =
        scene.createEntity("Box", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent renderer{};
    renderer.mesh = makeUnitMesh();
    scene.setMeshRenderer(root, eastl::move(renderer));
    scene.tick(0.0f);
    expect_true("tick cleared world-matrix dirty", !scene.isWorldMatricesDirty());
    const uint64_t still_generation = scene.sceneGeneration();
    expect_true("instantiate/tick bumped scene generation", still_generation > 0);

    scene.setTransform(root, Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    expect_true("identical TRS does not dirty matrices",
                !scene.isWorldMatricesDirty());
    expect_eq_u64("identical TRS does not bump generation",
                  scene.sceneGeneration(), still_generation);

    RenderSystem render;
    syncSceneToRender(&render, &scene);
    const uint32_t first_rebuild = render.meshDrawListRebuildCount();
    expect_true("first sync rebuilds draw list", first_rebuild >= 1u);

    syncSceneToRender(&render, &scene);
    expect_eq_u32("still scene skips draw-list rebuild",
                  render.meshDrawListRebuildCount(), first_rebuild);
    expect_true(
        "pose overlay does not force draw-list rebuild",
        render.canReuseMeshDrawList(&scene, scene.sceneGeneration(), false,
                                    false, true, false));
    expect_true(
        "streamed GpuMesh upload must not reuse the sparse draw list",
        !render.canReuseMeshDrawList(&scene, scene.sceneGeneration(), true,
                                     false, false, false));

    const EntityId cam = scene.createEntity(
        "Cam", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const uint64_t gen_before_cam = scene.sceneGeneration();
    scene.setTransform(cam, Vec3(4.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    scene.tick(0.0f);
    expect_true("camera-only TRS does not bump mesh generation",
                scene.sceneGeneration() == gen_before_cam);
    syncSceneToRender(&render, &scene);
    expect_eq_u32("camera-only TRS skips draw-list rebuild",
                  render.meshDrawListRebuildCount(), first_rebuild);

    scene.setTransform(root, Vec3(2.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    scene.tick(0.0f);
    expect_true("tick after move left matrices clean",
                !scene.isWorldMatricesDirty());
    expect_eq_u64("mesh pose change does not bump generation",
                  scene.sceneGeneration(), still_generation);
    syncSceneToRender(&render, &scene);
    expect_eq_u32("moved mesh patches draw pose without rebuild",
                  render.meshDrawListRebuildCount(), first_rebuild);

    const EntityId rig = scene.createEntity(
        "Rig", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    for (int i = 0; i < 80; ++i) {
      char name[32];
      std::snprintf(name, sizeof(name), "Part%d", i);
      const EntityId part = scene.createEntity(
          name, Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), rig);
      MeshRendererComponent part_renderer{};
      part_renderer.mesh = makeUnitMesh();
      scene.setMeshRenderer(part, eastl::move(part_renderer));
    }
    scene.tick(0.0f);
    syncSceneToRender(&render, &scene);
    const uint32_t after_rig = render.meshDrawListRebuildCount();
    expect_true("adding rig mesh renderers rebuilds draw list",
                after_rig > first_rebuild);

    scene.setTransform(rig, Vec3(3.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    scene.tick(0.0f);
    syncSceneToRender(&render, &scene);
    expect_eq_u32("walking-scale dirty children patch without rebuild",
                  render.meshDrawListRebuildCount(), after_rig);
    const uint32_t after_move = render.meshDrawListRebuildCount();

    const EntityId extra = scene.createEntity(
        "Extra", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent extra_renderer{};
    extra_renderer.mesh = makeUnitMesh();
    scene.setMeshRenderer(extra, eastl::move(extra_renderer));
    scene.tick(0.0f);
    syncSceneToRender(&render, &scene);
    expect_true("added mesh renderer rebuilds draw list",
                render.meshDrawListRebuildCount() > after_move);
  }

  {
    SceneInstance scene;
    const EntityId body = scene.createEntity(
        "Body", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId hat = scene.createEntity(
        "Hat", Vec3(0.0f, 0.0f, 1.0f), glm::identity<Quat>(), Vec3(1.0f), body);
    const EntityId face = scene.createEntity(
        "Face", Vec3(0.0f, 1.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f), body);
    MeshRendererComponent hat_renderer{};
    hat_renderer.mesh = makeUnitMesh();
    scene.setMeshRenderer(hat, eastl::move(hat_renderer));
    MeshRendererComponent face_renderer{};
    face_renderer.mesh = makeUnitMesh();
    scene.setMeshRenderer(face, eastl::move(face_renderer));
    scene.tick(0.0f);
    expect_true("hat/face setup left matrices clean",
                !scene.isWorldMatricesDirty());
    (void)scene.consumeChangedMeshWorldIds();

    scene.setTransform(body, Vec3(4.0f, 5.0f, 6.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    expect_true("setTransform does not dirty whole world",
                !scene.isWorldMatricesDirty());
    const Mat4 body_world = scene.getWorldMatrix(body);
    const Mat4 hat_world = scene.getWorldMatrix(hat);
    const Mat4 face_world = scene.getWorldMatrix(face);
    expect_true("body world ready before return",
                body_world[3][0] == 4.0f && body_world[3][1] == 5.0f &&
                    body_world[3][2] == 6.0f);
    expect_true("hat stays on body before tick",
                hat_world[3][0] == 4.0f && hat_world[3][1] == 5.0f &&
                    hat_world[3][2] == 7.0f);
    expect_true("face stays on body before tick",
                face_world[3][0] == 4.0f && face_world[3][1] == 6.0f &&
                    face_world[3][2] == 6.0f);
    const eastl::vector<EntityId> changed = scene.consumeChangedMeshWorldIds();
    bool hat_noted = false;
    bool face_noted = false;
    for (EntityId changed_id : changed) {
      hat_noted = hat_noted || changed_id == hat;
      face_noted = face_noted || changed_id == face;
    }
    expect_true("hat mesh id queued for pose patch", hat_noted);
    expect_true("face mesh id queued for pose patch", face_noted);

    // Non-consuming mesh-world change log must still report hat & face after
    // consumeChangedMeshWorldIds() drained the consuming list.
    eastl::vector<EntityId> log_ids;
    expect_true("collectMeshWorldChangesSince succeeds after consume",
                scene.collectMeshWorldChangesSince(0u, log_ids));
    bool log_hat = false;
    bool log_face = false;
    for (EntityId id : log_ids) {
      log_hat = log_hat || id == hat;
      log_face = log_face || id == face;
    }
    expect_true("non-consuming log retains hat after consume", log_hat);
    expect_true("non-consuming log retains face after consume", log_face);
  }

  {
    // Skeleton driven solely by SkeletonSpringBoneModifier (no AnimationPlayer
    // or AnimationTree) must sync cleanly via bone-attached child meshes, and
    // blunder_object_get_bone_world_rest_transform must preserve the rest pose
    // while blunder_object_get_bone_world_transform reflects the live pose.
    SceneInstance scene;
    const EntityId host = scene.createEntity(
        "SpringHost", Vec3(1.0f, 2.0f, 3.0f), glm::identity<Quat>(), Vec3(1.0f));
    const EntityId bone_node = scene.createEntity(
        "LogoTip", Vec3(0.0f, 1.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f),
        host);
    const EntityId attached_mesh = scene.createEntity(
        "LogoMesh", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f), bone_node);
    MeshRendererComponent renderer{};
    renderer.mesh = makeUnitMesh();
    scene.setMeshRenderer(attached_mesh, eastl::move(renderer));

    Object* host_obj = scene.ensureBoundObject(host);
    expect_true("spring host bound object exists", host_obj != nullptr);
    if (host_obj != nullptr) {
      expect_true("spring host has no AnimationPlayer",
                  !host_obj->hasAnimationPlayer());
      expect_true("spring host has no AnimationTree",
                  !host_obj->hasAnimationTree());
      Skeleton* skel = host_obj->ensureSkeleton();
      const int root_idx = skel->addBone("Logo", -1);
      const int tip_idx = skel->addBone("LogoTip", root_idx);
      BoneTransform tip_rest{};
      tip_rest.translation = Vec3(0.0f, 1.0f, 0.0f);
      skel->setBoneRestLocal(static_cast<size_t>(tip_idx), tip_rest);
      skel->resetPoseToRest();

      SkeletonSpringBoneModifier* spring =
          host_obj->addSkeletonSpringBoneModifier();
      spring->setRootBoneName("Logo");
      spring->setEndBoneName("LogoTip");
      spring->setStiffness(0.0f);
      spring->setDrag(0.0f);
      spring->setGravity(Vec3(0.0f, 0.0f, -30.0f));

      scene.tick(0.0f);
      RenderSystem render;
      syncSceneToRender(&render, &scene);
      const uint32_t initial_rebuilds = render.meshDrawListRebuildCount();

      spring->setDeltaTime(1.0f / 30.0f);
      for (int i = 0; i < 20; ++i) {
        spring->apply(*skel);
      }
      skel->rebuildPoseBuffers();
      syncSceneToRender(&render, &scene);
      expect_eq_u32("spring bone pose update patches without rebuild",
                    render.meshDrawListRebuildCount(), initial_rebuilds);

      const Mat4 host_world = scene.getWorldMatrix(host);
      const Mat4 rest_world =
          host_world * skel->getBoneGlobalRestMatrix(static_cast<size_t>(tip_idx));
      const Mat4 live_world =
          host_world * skel->getBoneGlobalPoseMatrix(static_cast<size_t>(tip_idx));
      expect_true("rest bone z stays at host z",
                  rest_world[3].z > 2.99f && rest_world[3].z < 3.01f);
      expect_true("live bone z sagged under spring gravity",
                  live_world[3].z < rest_world[3].z - 0.02f);
    }
  }

  g_runtime_global_context.m_logger_system.reset();

  if (g_failures == 0) {
    std::printf("scene_render_sync_test: all passed\n");
    return 0;
  }
  std::fprintf(stderr, "scene_render_sync_test: %d failure(s)\n", g_failures);
  return 1;
}
