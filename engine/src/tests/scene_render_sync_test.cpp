#include "runtime/core/log/log_system.h"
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

  g_runtime_global_context.m_logger_system.reset();

  if (g_failures == 0) {
    std::printf("scene_render_sync_test: all passed\n");
    return 0;
  }
  std::fprintf(stderr, "scene_render_sync_test: %d failure(s)\n", g_failures);
  return 1;
}
