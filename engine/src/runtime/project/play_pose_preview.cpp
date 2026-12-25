#include "runtime/project/play_pose_preview.h"

#include "EASTL/vector.h"

#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/resource/asset/mesh_asset.h"

#include <cstring>
#include <glm/gtc/matrix_transform.hpp>

namespace Blunder {
namespace {

Mat4 localMatrixFromPose(const PlayPoseLocalTrs& pose) {
  const Vec3 position(pose.t[0], pose.t[1], pose.t[2]);
  const Quat rotation(pose.r[3], pose.r[0], pose.r[1], pose.r[2]);
  const Vec3 scale(pose.s[0], pose.s[1], pose.s[2]);
  const Mat4 translation = glm::translate(Mat4(1.0f), position);
  const Mat4 rotation_m = glm::mat4_cast(rotation);
  const Mat4 scale_m = glm::scale(Mat4(1.0f), scale);
  return translation * rotation_m * scale_m;
}

Mat4 localMatrixForOverlay(const Entity& entity,
                           const PlayPoseOverlayMap* overlay) {
  if (overlay != nullptr && !entity.getName().empty()) {
    const auto it = overlay->find(entity.getName());
    if (it != overlay->end()) {
      return localMatrixFromPose(it->second);
    }
  }
  return entity.getLocalMatrix();
}

PlayPoseLocalTrs poseFromEntity(const Entity& entity) {
  PlayPoseLocalTrs pose;
  const Vec3& t = entity.getPosition();
  pose.t[0] = t.x;
  pose.t[1] = t.y;
  pose.t[2] = t.z;
  const Quat& r = entity.getRotation();
  pose.r[0] = r.x;
  pose.r[1] = r.y;
  pose.r[2] = r.z;
  pose.r[3] = r.w;
  const Vec3& s = entity.getScale();
  pose.s[0] = s.x;
  pose.s[1] = s.y;
  pose.s[2] = s.z;
  return pose;
}

bool poseTrsEqual(const PlayPoseLocalTrs& a, const PlayPoseLocalTrs& b) {
  return std::memcmp(&a, &b, sizeof(PlayPoseLocalTrs)) == 0;
}

bool playPoseIpcInteresting(const SceneInstance& scene, EntityId id) {
  if (scene.getCamera(id) != nullptr ||
      scene.getCharacterController(id) != nullptr) {
    return true;
  }
  const MeshRendererComponent* renderer = scene.getMeshRenderer(id);
  return renderer != nullptr && renderer->mesh && renderer->mesh->isSkinned();
}

void fillPlayIpcPoseEntity(PlayIpcPoseEntity& out, const Entity& entity,
                           const PlayPoseLocalTrs& pose) {
  out.name = entity.getName().c_str();
  out.t[0] = pose.t[0];
  out.t[1] = pose.t[1];
  out.t[2] = pose.t[2];
  out.r[0] = pose.r[0];
  out.r[1] = pose.r[1];
  out.r[2] = pose.r[2];
  out.r[3] = pose.r[3];
  out.s[0] = pose.s[0];
  out.s[1] = pose.s[1];
  out.s[2] = pose.s[2];
}

struct ChangedPlayPoseCache {
  const SceneInstance* scene{nullptr};
  eastl::unordered_map<eastl::string, PlayPoseLocalTrs> last;
};

ChangedPlayPoseCache& changedPlayPoseCache() {
  static ChangedPlayPoseCache cache;
  return cache;
}

}  // namespace

void collectPlayPoses(const SceneInstance& scene, PlayIpcPosesRecord& out) {
  out.entities.clear();
  scene.forEachEntity([&](EntityId id, const Entity& entity) {
    (void)id;
    if (entity.getName().empty() || entity.isTombstoned()) {
      return;
    }
    PlayIpcPoseEntity rec;
    fillPlayIpcPoseEntity(rec, entity, poseFromEntity(entity));
    out.entities.push_back(rec);
  });
}

void collectChangedPlayPoses(const SceneInstance& scene, PlayIpcPosesRecord& out) {
  out.entities.clear();
  ChangedPlayPoseCache& cache = changedPlayPoseCache();
  if (cache.scene != &scene) {
    cache.last.clear();
    cache.scene = &scene;
  }
  scene.forEachEntity([&](EntityId id, const Entity& entity) {
    if (entity.getName().empty() || entity.isTombstoned()) {
      return;
    }
    const PlayPoseLocalTrs pose = poseFromEntity(entity);
    const eastl::string name(entity.getName());
    const auto it = cache.last.find(name);
    const bool seen = it != cache.last.end();
    if (seen && poseTrsEqual(it->second, pose)) {
      return;
    }
    cache.last[name] = pose;
    if (!seen && !playPoseIpcInteresting(scene, id)) {
      return;
    }
    PlayIpcPoseEntity rec;
    fillPlayIpcPoseEntity(rec, entity, pose);
    out.entities.push_back(rec);
  });
}

void collectPlayPosesFromActiveScene(const SceneSystem* scenes,
                                     PlayIpcPosesRecord& out) {
  out.entities.clear();
  if (scenes == nullptr) {
    return;
  }
  const SceneInstance* instance = scenes->getActiveInstance();
  if (instance == nullptr) {
    return;
  }
  collectChangedPlayPoses(*instance, out);
}

Mat4 worldMatrixWithPlayPoseOverlay(const SceneInstance& scene, EntityId id,
                                    const PlayPoseOverlayMap* overlay) {
  if (overlay == nullptr || overlay->empty()) {
    return scene.getWorldMatrix(id);
  }
  if (!isValid(id) || scene.getEntity(id) == nullptr) {
    return Mat4(1.0f);
  }

  eastl::vector<EntityId> chain;
  const size_t max_depth = scene.getEntityCount();
  EntityId cursor = id;
  while (isValid(cursor)) {
    chain.push_back(cursor);
    if (chain.size() > max_depth) {
      break;
    }
    const Entity* entity = scene.getEntity(cursor);
    if (entity == nullptr) {
      break;
    }
    cursor = entity->getParentId();
  }

  Mat4 world = scene.getSceneToWorldMatrix();
  for (size_t i = chain.size(); i > 0; --i) {
    const Entity* entity = scene.getEntity(chain[i - 1]);
    if (entity == nullptr) {
      continue;
    }
    if (!entity->isEnabled()) {
      continue;
    }
    world = world * localMatrixForOverlay(*entity, overlay);
  }
  return world;
}

bool applyNamedPlayPose(const PlayPoseOverlayMap& overlay, const eastl::string& name,
                        Vec3& position, Quat& rotation, Vec3& scale) {
  if (name.empty()) {
    return false;
  }
  const auto it = overlay.find(name);
  if (it == overlay.end()) {
    return false;
  }
  position = Vec3(it->second.t[0], it->second.t[1], it->second.t[2]);
  rotation = Quat(it->second.r[3], it->second.r[0], it->second.r[1], it->second.r[2]);
  scale = Vec3(it->second.s[0], it->second.s[1], it->second.s[2]);
  return true;
}

}  // namespace Blunder
