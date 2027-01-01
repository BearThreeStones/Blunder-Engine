#include <cmath>
#include <cstdio>

#include "runtime/function/render/overlay/camera_preview_resolve.h"
#include "runtime/function/scene/entity_id.h"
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

}  // namespace

int main() {
  using namespace Blunder;

  {
    SceneInstance scene;
    const eastl::vector<EntityId> selection{};
    const CameraPreviewTargetResult result =
        resolveCameraPreviewTarget(scene, k_invalid_entity_id, selection);
    expect_true("empty selection -> !ok", !result.ok);
  }

  {
    SceneInstance scene;
    const EntityId cam_id = scene.createEntity("Cam", {}, {}, {});
    CameraComponent cam{};
    scene.setCamera(cam_id, cam);

    const eastl::vector<EntityId> selection{cam_id};
    const CameraPreviewTargetResult result =
        resolveCameraPreviewTarget(scene, cam_id, selection);
    expect_true("primary has camera -> ok", result.ok);
    expect_eq_entity("primary has camera id", result.entity_id, cam_id);
  }

  {
    SceneInstance scene;
    const EntityId mesh_id = scene.createEntity("Mesh", {}, {}, {});
    const EntityId cam_id = scene.createEntity("Cam", {}, {}, {});
    CameraComponent cam{};
    scene.setCamera(cam_id, cam);

    const eastl::vector<EntityId> selection{mesh_id, cam_id};
    const CameraPreviewTargetResult result =
        resolveCameraPreviewTarget(scene, mesh_id, selection);
    expect_true("primary mesh second camera -> ok", result.ok);
    expect_eq_entity("primary mesh second camera id", result.entity_id, cam_id);
  }

  {
    SceneInstance scene;
    const EntityId mesh_a = scene.createEntity("MeshA", {}, {}, {});
    const EntityId mesh_b = scene.createEntity("MeshB", {}, {}, {});

    const eastl::vector<EntityId> selection{mesh_a, mesh_b};
    const CameraPreviewTargetResult result =
        resolveCameraPreviewTarget(scene, mesh_a, selection);
    expect_true("no cameras in selection -> !ok", !result.ok);
  }

  {
    SceneInstance scene;
    const EntityId cam_id = scene.createEntity("Cam", {}, {}, {});
    CameraComponent cam{};
    scene.setCamera(cam_id, cam);
    scene.softDeleteEntity(cam_id);

    const eastl::vector<EntityId> selection{cam_id};
    const CameraPreviewTargetResult result =
        resolveCameraPreviewTarget(scene, cam_id, selection);
    expect_true("tombstoned camera skipped -> !ok", !result.ok);
  }

  {
    SceneInstance scene;
    const EntityId mesh_id = scene.createEntity("Mesh", {}, {}, {});
    const ResolvedPlayCamera result =
        buildCameraPreviewMatrices(scene, mesh_id, 16.0f / 9.0f);
    expect_true("no camera component -> !ok", !result.ok);
  }

  {
    SceneInstance scene;
    const EntityId cam_id =
        scene.createEntity("Cam", {1.0f, 2.0f, 3.0f}, {}, {});
    CameraComponent cam{};
    cam.vertical_fov_degrees = 60.0f;
    cam.near_clip = 0.5f;
    cam.far_clip = 500.0f;
    scene.setCamera(cam_id, cam);
    scene.tick(0.0f);

    constexpr float aspect = 2.0f;
    const ResolvedPlayCamera result =
        buildCameraPreviewMatrices(scene, cam_id, aspect);
    expect_true("camera matrices -> ok", result.ok);
    expect_eq_entity("camera matrices entity id", result.entity_id, cam_id);
    expect_near("camera position x", result.position.x, 1.0f);
    expect_near("camera position y", result.position.y, 2.0f);
    expect_near("camera position z", result.position.z, 3.0f);
    expect_near("vertical fov radians", result.vertical_fov_radians,
                glm::radians(60.0f));
    expect_near("near clip", result.near_clip, 0.5f);
    expect_near("far clip", result.far_clip, 500.0f);
    expect_true("projection y flip", result.projection[1][1] < 0.0f);
    Mat4 expected_proj =
        glm::perspectiveZO(glm::radians(60.0f), aspect, 0.5f, 500.0f);
    expected_proj[1][1] *= -1.0f;
    expect_near("projection y scale", result.projection[1][1],
                expected_proj[1][1]);
    expect_near("projection uses perspectiveZO", result.projection[2][2],
                expected_proj[2][2]);
  }

  {
    SceneInstance scene;
    const EntityId cam_id =
        scene.createEntity("LookDown", {0.0f, 0.0f, 2.0f}, {}, {});
    CameraComponent cam{};
    scene.setCamera(cam_id, cam);
    scene.tick(0.0f);
    const ResolvedPlayCamera result =
        buildCameraPreviewMatrices(scene, cam_id, 16.0f / 9.0f);
    expect_true("preview look-down -> ok", result.ok);
    expect_near("preview look-down forward z", result.forward.z, -1.0f);
    const Vec4 origin_clip =
        result.projection * result.view * Vec4(0.0f, 0.0f, 0.0f, 1.0f);
    const Vec3 origin_ndc = Vec3(origin_clip) / origin_clip.w;
    expect_true("preview origin vulkan depth",
                origin_ndc.z > 0.0f && origin_ndc.z < 1.0f);
  }

  {
    SceneInstance scene;
    const EntityId cam_id =
        scene.createEntity("FollowCam", {0.0f, -8.0f, 2.0f}, {}, {});
    CameraComponent cam{};
    cam.vertical_fov_degrees = 42.0f;
    cam.near_clip = 0.1f;
    cam.far_clip = 100.0f;
    scene.setCamera(cam_id, cam);

    const EntityId primary =
        scene.createEntity("Hero", {-2.0f, 0.0f, 0.0f}, {}, {});
    scene.addGroup(primary, "HeroGroup");
    const EntityId secondary =
        scene.createEntity("Buddy", {2.0f, 0.0f, 0.0f}, {}, {});
    scene.addGroup(secondary, "BuddyGroup");

    CameraFollowComponent follow{};
    follow.enabled = true;
    follow.near_arm_length = 8.0f;
    follow.far_arm_length = 12.0f;
    follow.near_pitch_degrees = 40.0f;
    follow.far_pitch_degrees = 52.0f;
    follow.near_fov = 42.0f;
    follow.far_fov = 38.0f;
    follow.look_height = 0.5f;
    follow.zoom_out_threshold = 2.0f;
    follow.max_tether_length = 6.0f;
    follow.close_share = 0.4f;
    follow.far_share = 1.2f;
    follow.mode = "follow";
    follow.primary_group = "HeroGroup";
    follow.secondary_group = "BuddyGroup";
    scene.setCameraFollow(cam_id, follow);
    scene.tick(0.0f);

    // Distance = 4.0 -> zoom = (4 - 2) / (6 - 2) = 0.5
    // share = 0.4 + 0.8 * 0.5 = 0.8 -> look = lerp((2,0,0), (-2,0,0), 0.8) = (-1.2, 0, 0)
    // arm = 10.0, pitch = 46 deg, fov = 40 deg, aim = (-1.2, 0, 0.5)
    const ResolvedPlayCamera result =
        buildCameraPreviewMatrices(scene, cam_id, 16.0f / 9.0f);
    expect_true("follow preview -> ok", result.ok);
    const float pitch_rad = glm::radians(46.0f);
    expect_near("follow preview eye x", result.position.x, -1.2f);
    expect_near("follow preview eye y", result.position.y,
                -10.0f * std::cos(pitch_rad));
    expect_near("follow preview eye z", result.position.z,
                0.5f + 10.0f * std::sin(pitch_rad));
    expect_near("follow preview fov", result.vertical_fov_radians,
                glm::radians(40.0f));
    const Vec4 aim_clip =
        result.projection * result.view * Vec4(-1.2f, 0.0f, 0.5f, 1.0f);
    const Vec3 aim_ndc = Vec3(aim_clip) / aim_clip.w;
    expect_near("follow preview aim centered x", aim_ndc.x, 0.0f);
    expect_near("follow preview aim centered y", aim_ndc.y, 0.0f);
    expect_true("follow preview aim in depth range",
                aim_ndc.z > 0.0f && aim_ndc.z < 1.0f);

    // Disabling CameraFollowComponent falls back to authored transform/FOV.
    follow.enabled = false;
    scene.setCameraFollow(cam_id, follow);
    const ResolvedPlayCamera disabled_result =
        buildCameraPreviewMatrices(scene, cam_id, 16.0f / 9.0f);
    expect_true("disabled follow fallback -> ok", disabled_result.ok);
    expect_near("disabled follow eye x", disabled_result.position.x, 0.0f);
    expect_near("disabled follow eye y", disabled_result.position.y, -8.0f);
    expect_near("disabled follow eye z", disabled_result.position.z, 2.0f);
    expect_near("disabled follow fov", disabled_result.vertical_fov_radians,
                glm::radians(42.0f));

    // Missing primary group falls back to authored transform.
    follow.enabled = true;
    follow.primary_group = "NonExistentGroup";
    scene.setCameraFollow(cam_id, follow);
    const ResolvedPlayCamera missing_result =
        buildCameraPreviewMatrices(scene, cam_id, 16.0f / 9.0f);
    expect_true("missing group fallback -> ok", missing_result.ok);
    expect_near("missing group eye y", missing_result.position.y, -8.0f);
    expect_near("missing group eye z", missing_result.position.z, 2.0f);
  }

  {
    SceneInstance scene;
    const EntityId cam_id = scene.createEntity("Cam", {}, {}, {});
    CameraComponent cam{};
    scene.setCamera(cam_id, cam);
    scene.softDeleteEntity(cam_id);

    const ResolvedPlayCamera result =
        buildCameraPreviewMatrices(scene, cam_id, 16.0f / 9.0f);
    expect_true("tombstoned camera matrices -> !ok", !result.ok);
  }

  {
    // Editor initial camera look-at: empty scene returns false (AABB fallback).
    SceneInstance empty_scene;
    Vec3 eye(0.0f);
    Vec3 target(0.0f);
    expect_true("initial look-at empty scene -> false",
                !resolveEditorInitialCameraLookAt(empty_scene, 16.0f / 9.0f,
                                                  eye, target));

    // Static main camera: uses authored eye and projects target along forward.
    SceneInstance static_scene;
    const Quat pitch_down =
        glm::angleAxis(glm::radians(45.0f), Vec3(1.0f, 0.0f, 0.0f));
    const EntityId cam_id =
        static_scene.createEntity("MainCam", {0.0f, -10.0f, 8.0f}, pitch_down,
                                  {1.0f, 1.0f, 1.0f});
    CameraComponent cam{};
    cam.is_main = true;
    static_scene.setCamera(cam_id, cam);
    static_scene.tick(0.0f);
    expect_true("initial look-at static main camera -> true",
                resolveEditorInitialCameraLookAt(static_scene, 16.0f / 9.0f,
                                                 eye, target));
    expect_near("initial look-at static eye y", eye.y, -10.0f);
    expect_near("initial look-at static eye z", eye.z, 8.0f);
    expect_true("initial look-at static target in front (+Y)",
                target.y > eye.y);
    expect_near("initial look-at static target on ground plane", target.z, 0.0f);

    // Follow-rig main camera: resolves live follow eye and aim target.
    SceneInstance follow_scene;
    const EntityId follow_cam =
        follow_scene.createEntity("Main Camera", {0.0f, -8.0f, 2.0f}, {}, {});
    CameraComponent fcam{};
    fcam.is_main = true;
    follow_scene.setCamera(follow_cam, fcam);
    const EntityId primary =
        follow_scene.createEntity("Hero", {-2.0f, 0.0f, 0.0f}, {}, {});
    follow_scene.addGroup(primary, "HeroGroup");
    const EntityId secondary =
        follow_scene.createEntity("Buddy", {2.0f, 0.0f, 0.0f}, {}, {});
    follow_scene.addGroup(secondary, "BuddyGroup");
    CameraFollowComponent follow{};
    follow.enabled = true;
    follow.near_arm_length = 8.0f;
    follow.far_arm_length = 12.0f;
    follow.near_pitch_degrees = 40.0f;
    follow.far_pitch_degrees = 52.0f;
    follow.look_height = 0.5f;
    follow.zoom_out_threshold = 2.0f;
    follow.max_tether_length = 6.0f;
    follow.close_share = 0.4f;
    follow.far_share = 1.2f;
    follow.primary_group = "HeroGroup";
    follow.secondary_group = "BuddyGroup";
    follow_scene.setCameraFollow(follow_cam, follow);
    follow_scene.tick(0.0f);
    expect_true("initial look-at follow camera -> true",
                resolveEditorInitialCameraLookAt(follow_scene, 16.0f / 9.0f,
                                                 eye, target));
    expect_near("initial look-at follow aim x", target.x, -1.2f);
    expect_near("initial look-at follow aim z", target.z, 0.5f);
    expect_true("initial look-at follow eye behind aim (-Y)", eye.y < target.y);
    expect_true("initial look-at follow eye above aim (+Z)", eye.z > target.z);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("camera_preview_resolve_test: all passed\n");
  return 0;
}
