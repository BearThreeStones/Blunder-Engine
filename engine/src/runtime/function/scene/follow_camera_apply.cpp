#include "runtime/function/scene/follow_camera_apply.h"

#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/follow_camera_debug.h"
#include "runtime/function/scene/follow_camera_rig.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/walk_drive.h"

namespace Blunder {

namespace {

bool resolveFollowTarget(const SceneInstance& scene, EntityId entity_id,
                         const eastl::string& group, Vec3& out_position) {
  if (isValid(entity_id) && scene.getEntity(entity_id) != nullptr &&
      scene.isActiveInHierarchy(entity_id)) {
    out_position = Vec3(scene.getWorldMatrix(entity_id)[3]);
    return true;
  }
  if (group.empty()) {
    return false;
  }
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) || !scene.isInGroup(id, group)) {
      return;
    }
    out_position = Vec3(scene.getWorldMatrix(id)[3]);
    found = true;
  });
  return found;
}

}  // namespace

void ensureFollowCamera(SceneInstance& scene) {
  bool any = false;
  scene.forEachCameraFollow([&](EntityId, const CameraFollowComponent&) { any = true; });
  if (any) {
    return;
  }

  EntityId cam = scene.findEntityByName("Main Camera");
  if (!isValid(cam) || scene.getCamera(cam) == nullptr) {
    cam = k_invalid_entity_id;
    scene.forEachCamera([&](EntityId id, const CameraComponent& camera) {
      if (!isValid(cam) && camera.is_main) {
        cam = id;
      }
    });
  }
  if (!isValid(cam) || scene.getCamera(cam) == nullptr) {
    return;
  }

  CameraFollowComponent follow{};
  follow.primary_group = "Chocomel";
  follow.secondary_group = "Pinda";
  follow.max_leash_length = 6.0f;
  follow.zoom_out_threshold = 2.0f;
  follow.close_share = 0.4f;
  follow.far_share = 1.2f;
  follow.dof_enabled = true;
  follow.magnet.enabled = false;
  scene.setCameraFollow(cam, follow);
}

void tickFollowCameras(SceneInstance& scene, float delta_time) {
  if (GameShell::instance().startVisible()) {
    return;
  }
  scene.ensureWorldMatrices();
  scene.forEachCameraFollow([&](EntityId id, CameraFollowComponent& follow) {
    if (!follow.enabled) {
      return;
    }
    const WalkDrive drive = currentWalkDrive();
    if (drive.active && follow.primary_group == "Chocomel" &&
        follow.secondary_group == "Pinda") {
      if (drive.camera_leash_max > 0.0f) {
        follow.max_leash_length = drive.camera_leash_max;
      }
      if (drive.camera_zoom_near > 0.0f) {
        follow.zoom_out_threshold = drive.camera_zoom_near;
      }
      follow.close_share = drive.camera_close;
      follow.far_share = drive.camera_far;
      follow.magnet.enabled = false;
    }

    Vec3 primary{0.0f};
    Vec3 secondary{0.0f};
    const bool has_primary =
        resolveFollowTarget(scene, follow.primary_entity, follow.primary_group, primary);
    if (!has_primary) {
      return;
    }
    const bool has_secondary = resolveFollowTarget(
        scene, follow.secondary_entity, follow.secondary_group, secondary);

    const FollowCameraPose pose =
        stepFollowCamera(follow, primary, has_secondary, secondary, delta_time);

    Vec3 scale{1.0f, 1.0f, 1.0f};
    Vec3 unused_position;
    Quat unused_rotation;
    if (scene.getTransform(id, unused_position, unused_rotation, scale)) {
      scene.setTransform(id, pose.eye, pose.rotation, scale);
    }

    if (CameraComponent* camera = scene.getCamera(id)) {
      camera->vertical_fov_degrees = pose.fov_degrees;
      if (follow.dof_enabled) {
        camera->dof_enabled = true;
        camera->dof_near_distance = pose.dof_near_distance;
        camera->dof_transition = follow.dof_transition;
        camera->dof_amount = follow.dof_amount;
      }
    }
  });
}

void debugDrawFollowCameras(SceneInstance& scene) {
  scene.ensureWorldMatrices();
  scene.forEachCameraFollow([&](EntityId id, CameraFollowComponent& follow) {
    if (!follow.enabled) {
      return;
    }

    Vec3 primary{0.0f};
    Vec3 secondary{0.0f};
    const bool has_primary =
        resolveFollowTarget(scene, follow.primary_entity, follow.primary_group, primary);
    const bool has_secondary = resolveFollowTarget(
        scene, follow.secondary_entity, follow.secondary_group, secondary);
    const Vec3 camera = Vec3(scene.getWorldMatrix(id)[3]);
    const float leash =
        has_primary ? followCameraDebugLeashRadius(follow, primary, has_secondary,
                                                   secondary)
                    : 0.0f;
    submitFollowCameraDebugDraw(has_primary ? primary : camera, camera, leash,
                                has_primary, follow.magnet);
  });
}

}  // namespace Blunder
