#include <cmath>
#include <cstdio>

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/scene/play_camera_resolve.h"
#include "runtime/function/scene/scene_instance.h"

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_eq_entity(const char* label, Blunder::EntityId actual,
                      Blunder::EntityId expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s (got %u want %u)\n", label, actual, expected);
    ++g_failures;
  }
}

void expect_near(const char* label, float actual, float expected) {
  if (std::fabs(actual - expected) > 1e-4f) {
    std::fprintf(stderr, "FAIL %s (got %f want %f)\n", label, actual, expected);
    ++g_failures;
  }
}

bool mat4_finite(const Blunder::Mat4& m) {
  for (int column = 0; column < 4; ++column) {
    for (int row = 0; row < 4; ++row) {
      if (!std::isfinite(m[column][row])) {
        return false;
      }
    }
  }
  return true;
}

Blunder::Vec3 project_ndc(const Blunder::Mat4& view, const Blunder::Mat4& projection,
                          const Blunder::Vec3& world) {
  const Blunder::Vec4 clip = projection * view * Blunder::Vec4(world, 1.0f);
  return Blunder::Vec3(clip) / clip.w;
}

}  // namespace

int main() {
  using namespace Blunder;

  {
    const ResolvedPlayCamera result = resolvePlayCamera(nullptr, 0, 16.0f / 9.0f);
    expect_true("empty cameras -> !ok", !result.ok);
  }

  {
    PlayCameraResolveInput input{};
    input.entity_id = 42;
    input.world = Mat4(1.0f);
    input.world[3] = Vec4(1.0f, 2.0f, 3.0f, 1.0f);
    const ResolvedPlayCamera result = resolvePlayCamera(&input, 1, 16.0f / 9.0f);
    expect_true("one camera -> ok", result.ok);
    expect_eq_entity("one camera entity id", result.entity_id, 42);
  }

  {
    PlayCameraResolveInput cameras[2]{};
    cameras[0].entity_id = 1;
    cameras[1].entity_id = 2;
    cameras[1].camera.is_main = true;
    const ResolvedPlayCamera result = resolvePlayCamera(cameras, 2, 16.0f / 9.0f);
    expect_true("main camera -> ok", result.ok);
    expect_eq_entity("prefers is_main camera", result.entity_id, 2);
  }

  {
    PlayCameraResolveInput cameras[2]{};
    cameras[0].entity_id = 10;
    cameras[1].entity_id = 11;
    const ResolvedPlayCamera result = resolvePlayCamera(cameras, 2, 16.0f / 9.0f);
    expect_true("no main -> ok", result.ok);
    expect_eq_entity("no main picks first", result.entity_id, 10);
  }

  {
    PlayCameraResolveInput input{};
    input.entity_id = 7;
    input.camera.vertical_fov_degrees = 60.0f;
    input.camera.near_clip = 0.5f;
    input.camera.far_clip = 500.0f;
    const ResolvedPlayCamera result = resolvePlayCamera(&input, 1, 2.0f);
    expect_true("clip/fov -> ok", result.ok);
    expect_near("vertical fov radians", result.vertical_fov_radians,
                glm::radians(60.0f));
    expect_near("near clip", result.near_clip, 0.5f);
    expect_near("far clip", result.far_clip, 500.0f);
  }

  {
    SceneInstance scene;
    const EntityId no_cam = scene.createEntity("Empty", {}, {}, {});
    const EntityId cam_low = scene.createEntity("CamLow", {}, {}, {});
    const EntityId cam_high = scene.createEntity("CamHigh", {}, {}, {});
    (void)no_cam;

    CameraComponent low_cam{};
    CameraComponent high_cam{};
    high_cam.is_main = true;
    scene.setCamera(cam_high, high_cam);
    scene.setCamera(cam_low, low_cam);

    const ResolvedPlayCamera main_result =
        resolvePlayCameraFromScene(scene, 16.0f / 9.0f);
    expect_true("scene main -> ok", main_result.ok);
    expect_eq_entity("scene prefers is_main", main_result.entity_id, cam_high);
  }

  {
    SceneInstance scene;
    scene.createEntity("Empty", {}, {}, {});
    const EntityId cam_low = scene.createEntity("CamLow", {}, {}, {});
    const EntityId cam_high = scene.createEntity("CamHigh", {}, {}, {});

    CameraComponent cam{};
    scene.setCamera(cam_high, cam);
    scene.setCamera(cam_low, cam);

    const ResolvedPlayCamera first_result =
        resolvePlayCameraFromScene(scene, 16.0f / 9.0f);
    expect_true("scene no main -> ok", first_result.ok);
    expect_eq_entity("scene no main picks lowest entity id", first_result.entity_id,
                     cam_low);
  }

  {
    SceneInstance scene;
    EntityId ids[5]{};
    for (int i = 0; i < 5; ++i) {
      char name[16];
      std::snprintf(name, sizeof(name), "Cam%d", i);
      ids[i] = scene.createEntity(name, {}, {}, {});
    }
    CameraComponent cam{};
    scene.setCamera(ids[4], cam);
    scene.setCamera(ids[1], cam);
    scene.setCamera(ids[3], cam);
    scene.setCamera(ids[0], cam);
    scene.setCamera(ids[2], cam);
    const ResolvedPlayCamera result =
        resolvePlayCameraFromScene(scene, 16.0f / 9.0f);
    expect_true("scrambled insert -> ok", result.ok);
    expect_eq_entity("scrambled insert picks lowest entity index", result.entity_id,
                     ids[0]);
  }

  {
    PlayCameraResolveInput input{};
    input.entity_id = 9;
    input.world = Mat4(1.0f);
    input.world[3] = Vec4(0.0f, 0.0f, 2.0f, 1.0f);
    input.camera.near_clip = 0.1f;
    input.camera.far_clip = 1000.0f;
    const ResolvedPlayCamera result = resolvePlayCamera(&input, 1, 16.0f / 9.0f);
    expect_true("look-down camera -> ok", result.ok);
    expect_true("look-down view is finite", mat4_finite(result.view));
    expect_true("look-down projection is finite", mat4_finite(result.projection));
    expect_near("look-down forward x", result.forward.x, 0.0f);
    expect_near("look-down forward y", result.forward.y, 0.0f);
    expect_near("look-down forward z", result.forward.z, -1.0f);
    const Vec3 origin_ndc =
        project_ndc(result.view, result.projection, Vec3(0.0f));
    expect_true("origin in front of look-down camera",
                std::isfinite(origin_ndc.x) && std::isfinite(origin_ndc.y) &&
                    std::isfinite(origin_ndc.z));
    expect_true("origin ndc x in frustum", std::fabs(origin_ndc.x) < 1.0f);
    expect_true("origin ndc y in frustum", std::fabs(origin_ndc.y) < 1.0f);
    expect_true("origin uses vulkan 0-1 depth",
                origin_ndc.z > 0.0f && origin_ndc.z < 1.0f);
    Mat4 expected_proj = glm::perspectiveZO(
        result.vertical_fov_radians, 16.0f / 9.0f, 0.1f, 1000.0f);
    expected_proj[1][1] *= -1.0f;
    expect_near("look-down projection matches perspectiveZO",
                result.projection[2][2], expected_proj[2][2]);
  }

  {
    SceneInstance scene;
    const EntityId main_cam = scene.createEntity("Main Camera", {}, {}, {});
    CameraComponent main{};
    main.is_main = true;
    scene.setCamera(main_cam, main);
    const EntityId other = scene.createEntity("Cam", {}, {}, {});
    CameraComponent other_cam{};
    scene.setCamera(other, other_cam);
    scene.setObjectActive(main_cam, false);
    const ResolvedPlayCamera result =
        resolvePlayCameraFromScene(scene, 16.0f / 9.0f);
    expect_true("inactive main skipped", result.ok);
    expect_eq_entity("picks remaining camera", result.entity_id, other);
  }

  {
    SceneInstance scene;
    const EntityId main_cam = scene.createEntity("Main Camera", {}, {}, {});
    CameraComponent main{};
    main.is_main = true;
    scene.setCamera(main_cam, main);
    scene.setObjectActive(main_cam, false);
    const ResolvedPlayCamera result =
        resolvePlayCameraFromScene(scene, 16.0f / 9.0f);
    expect_true("all inactive cameras not ok", !result.ok);
  }

  {
    SceneInstance scene;
    const EntityId parent = scene.createEntity("P", {}, {}, {});
    const EntityId main_cam =
        scene.createEntity("Main Camera", {}, {}, {}, parent);
    CameraComponent main{};
    main.is_main = true;
    scene.setCamera(main_cam, main);
    scene.setObjectActive(parent, false);
    const ResolvedPlayCamera result =
        resolvePlayCameraFromScene(scene, 16.0f / 9.0f);
    expect_true("inactive parent skips main", !result.ok);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("play_camera_resolve_test: all passed\n");
  return 0;
}
