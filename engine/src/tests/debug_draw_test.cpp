#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/render/overlay/axes_overlay.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/render/overlay/debug_draw_geometry.h"
#include "runtime/function/render/overlay/editor_overlay_policy.h"
#include "runtime/function/render/overlay/origins_overlay.h"
#include "runtime/function/render/overlay/overlay_state.h"
#include "runtime/function/render/overlay/wireframe_overlay.h"
#include "runtime/function/scene/gltf_unit_scale.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/mesh_asset.h"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdio>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

}  // namespace

int main() {
  using namespace Blunder;

  DebugDraw::reset();
  const Vec4 red(1.0f, 0.0f, 0.0f, 1.0f);
  DebugDraw::line(Vec3(0.0f), Vec3(1.0f, 0.0f, 0.0f), red);
  DebugDraw::wireBox(Vec3(0.0f), Vec3(1.0f), red);
  DebugDraw::wireSphere(Vec3(0.0f), 1.0f, red);
  expect_true("three primitives queued", DebugDraw::commandCount() == 3u);

  OverlayState state{};
  state.camera_position = Vec3(0.0f, -4.0f, 0.0f);
  state.viewport_width = 1920;
  state.viewport_height = 1080;
  state.vertical_fov = 0.785398163f;
  state.is_perspective = true;

  GizmoLineCommandStream stream;
  DebugDraw::expandLines(stream, state);
  expect_true("line + box expand to more than 3 segments", stream.size() > 3u);
  expect_true("box contributes 12 edges among expanded lines",
              stream.size() >= 1u + 12u);
  expect_true("x-ray path is two draws not per-segment",
              debugDrawGpuDrawCalls(stream.size()) == 2u);
  expect_true("empty expand issues no draws", debugDrawGpuDrawCalls(0u) == 0u);

  DebugDraw::endFrame(0.016f);
  expect_true("duration 0 drops after endFrame", DebugDraw::commandCount() == 0u);

  DebugDraw::line(Vec3(0.0f), Vec3(1.0f, 0.0f, 0.0f), red, 1.0f);
  expect_true("persist command stays this frame", DebugDraw::commandCount() == 1u);
  DebugDraw::endFrame(0.4f);
  expect_true("persist survives partial duration", DebugDraw::commandCount() == 1u);
  DebugDraw::endFrame(0.7f);
  expect_true("persist expires after duration", DebugDraw::commandCount() == 0u);

  const int near_steps = debugDrawCircleSteps(
      2.0f, 1.0f, 1080.0f, 0.785398163f, 10.0f, true);
  const int far_steps = debugDrawCircleSteps(
      2.0f, 80.0f, 1080.0f, 0.785398163f, 10.0f, true);
  expect_true("nearby sphere uses more segments than distant",
              near_steps > far_steps);
  expect_true("steps stay in adaptive range",
              near_steps >= k_debug_draw_min_circle_steps &&
                  far_steps <= k_debug_draw_max_circle_steps);

  expect_true("editor always shows debug draw",
              debugDrawVisible(EngineHostMode::Editor, false));
  expect_true("player defaults off",
              !debugDrawVisible(EngineHostMode::Player, false));
  expect_true("player InGame switch enables draw",
              debugDrawVisible(EngineHostMode::Player, true));

  expect_true("metre world is 1:1", gltfMetreQuantityInWorld(1.0f, false) == 1.0f);
  expect_true("centimetre world scales metres like light range",
              std::fabs(gltfMetreQuantityInWorld(1.0f, true) - 125.0f) < 0.01f);

  DebugDraw::reset();
  expect_true("ingame defaults off after reset", !DebugDraw::inGameEnabled());
  const int abi_rc = blunder_debug_draw_line(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                             1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f);
  expect_true("c-abi line ok", abi_rc == BLUNDER_ENGINE_OK);
  expect_true("c-abi line enqueues world units when no scene",
              DebugDraw::commandCount() == 1u);

  expect_true("c-abi version >= 23", BLUNDER_ENGINE_C_ABI_VERSION >= 23);

  // World Axes overlay command stream
  {
    GizmoLineCommandStream axes_stream;
    OverlayState axes_state{};
    axes_state.is_perspective = true;
    axes_state.camera_distance = 10.0f;
    buildWorldAxesCommands(axes_state, axes_stream);
    expect_true("world axes emits 6 lines (+XYZ and -XYZ)",
                axes_stream.size() == 6u);
    expect_true("world axes +X scales with camera distance",
                std::fabs(axes_stream.commands()[0].p1.x - 6.0f) < 1e-4f);
    axes_state.camera_distance = 0.5f;
    buildWorldAxesCommands(axes_state, axes_stream);
    expect_true("world axes clamps min length to 2.0",
                std::fabs(axes_stream.commands()[0].p1.x - 2.0f) < 1e-4f);
    axes_state.camera_distance = 5000.0f;
    buildWorldAxesCommands(axes_state, axes_stream);
    expect_true("world axes clamps max length to 500.0",
                std::fabs(axes_stream.commands()[0].p1.x - 500.0f) < 1e-4f);
  }

  // Origins + Wireframe overlay command streams
  {
    SceneInstance scene;
    Asset::Meta meta;
    meta.virtual_path = "assets/Meshes/quad.mesh.yaml";
    eastl::vector<MeshVertex> verts(4);
    verts[0].position = Vec3(0.0f, 0.0f, 0.0f);
    verts[1].position = Vec3(1.0f, 0.0f, 0.0f);
    verts[2].position = Vec3(1.0f, 1.0f, 0.0f);
    verts[3].position = Vec3(0.0f, 1.0f, 0.0f);
    eastl::vector<uint32_t> indices = {0u, 1u, 2u, 0u, 2u, 3u};
    auto quad = eastl::make_shared<MeshAsset>(meta, verts, indices,
                                              AssetHandle{}, nullptr);

    eastl::vector<std::pair<uint32_t, uint32_t>> edges;
    extractUniqueMeshEdges(*quad, edges);
    expect_true("quad unique edge dedup yields 5 edges", edges.size() == 5u);
    extractUniqueMeshEdges(*quad, edges, 3u);
    expect_true("edge cap honored", edges.size() == 3u);

    const EntityId root = scene.createEntity(
        "RootMesh", Vec3(1.0f, 2.0f, 3.0f), glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = quad;
    scene.setMeshRenderer(root, mr);
    const EntityId child = scene.createEntity(
        "ChildMesh", Vec3(0.0f, 0.0f, 2.0f), glm::identity<Quat>(), Vec3(1.0f),
        root);
    scene.setMeshRenderer(child, mr);
    const EntityId cam_id = scene.createEntity(
        "Cam", Vec3(0.0f, -5.0f, 2.0f), glm::identity<Quat>(), Vec3(1.0f));
    scene.setCamera(cam_id, CameraComponent{});
    const EntityId light_id = scene.createEntity(
        "Sun", Vec3(0.0f, 0.0f, 8.0f), glm::identity<Quat>(), Vec3(1.0f));
    scene.setLight(light_id, LightComponent{});
    (void)scene.createEntity("EmptyNode", Vec3(0.0f), glm::identity<Quat>(),
                             Vec3(1.0f));
    scene.ensureWorldMatrices();

    GizmoLineCommandStream origins_stream;
    buildSceneOriginCommands(scene, root, origins_stream);
    expect_true("origins collects mesh+child+cam+light (skips empty)",
                origins_stream.size() == 4u);
    buildSceneOriginCommands(scene, root, origins_stream, 2u);
    expect_true("origins cap honored", origins_stream.size() == 2u);

    GizmoLineCommandStream wire_stream;
    buildSelectedWireframeCommands(scene, root, wire_stream);
    expect_true("wireframe traverses selected root and child (5+5=10 edges)",
                wire_stream.size() == 10u);
    buildSelectedWireframeCommands(scene, root, wire_stream, 7u);
    expect_true("wireframe edge cap honored", wire_stream.size() == 7u);
  }

  DebugDraw::reset();
  if (g_failures != 0) {
    std::fprintf(stderr, "%d test(s) failed\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "debug_draw_test: all passed\n");
  return 0;
}
