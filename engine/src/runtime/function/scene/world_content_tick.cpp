#include "runtime/function/scene/world_content_tick.h"

#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/path3d_math.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/world_content_component.h"

#include <glm/gtc/quaternion.hpp>

namespace Blunder {

namespace {

void tickLabel(Label3DComponent& label, float dt) {
  if (!label.visible) {
    return;
  }
  label.age += dt;
  if (label.age >= label.duration) {
    label.visible = false;
    label.text.clear();
  }
}

Vec3 labelColor(const eastl::string& text) {
  if (text.find("HEART") != eastl::string::npos) {
    return Vec3(1.0f, 0.35f, 0.45f);
  }
  if (text.find("MISSING") != eastl::string::npos) {
    return Vec3(0.95f, 0.75f, 0.2f);
  }
  if (text.find("FIRE") != eastl::string::npos) {
    return Vec3(1.0f, 0.85f, 0.2f);
  }
  return Vec3(0.95f, 0.95f, 0.9f);
}

}  // namespace

void tickWorldContent(SceneInstance& scene, float delta_time, bool paused) {
  if (!paused && delta_time > 0.0f) {
    scene.forEachPathFollow([&](EntityId id, PathFollowComponent& follow) {
      if (!isValid(follow.path_id)) {
        return;
      }
      const Path3DComponent* path = scene.getPath3D(follow.path_id);
      if (path == nullptr || path->length <= 1e-4f) {
        return;
      }
      follow.progress += follow.speed * delta_time;
      Vec3 tangent{1.0f, 0.0f, 0.0f};
      const Vec3 local =
          sampleBakedPath(path->samples, path->length, follow.progress, &tangent);
      const Mat4 path_world = scene.getWorldMatrix(follow.path_id);
      const Vec3 world = Vec3(path_world * Vec4(local, 1.0f));
      Vec3 scale{1.0f};
      Vec3 unused;
      Quat unused_rot;
      if (!scene.getTransform(id, unused, unused_rot, scale)) {
        return;
      }
      const Vec3 world_tangent = Vec3(path_world * Vec4(tangent, 0.0f));
      scene.setTransform(id, world, lookAlongXY(world_tangent), scale);
    });

    scene.forEachLabel3D([&](EntityId, Label3DComponent& label) {
      tickLabel(label, delta_time);
    });
  }

  scene.forEachLabel3D([&](EntityId id, const Label3DComponent& label) {
    if (!label.visible || label.text.empty()) {
      return;
    }
    const Vec3 pos =
        Vec3(scene.getWorldMatrix(id)[3]) + Vec3(0.0f, 0.0f, label.height);
    const Vec3 rgb = labelColor(label.text);
    DebugDraw::wireBox(pos, Vec3(0.35f, 0.12f, 0.28f), Vec4(rgb, 1.0f));
    DebugDraw::cross(pos, 0.18f, Vec4(rgb, 1.0f));
  });
}

void drawLine3Ds(SceneInstance& scene) {
  bool any = false;
  scene.forEachLine3D([&](EntityId id, int slot, const Line3DComponent& line) {
    if (!line.visible || line.points.size() < 2) {
      return;
    }
    bool lit = line.lit;
    if (slot == 0) {
      if (const LeashComponent* leash = scene.getLeash(id)) {
        lit = leash->lit;
      }
    }
    const Vec4 color = line.color;
    const float width_m =
        (line.width > 0.001f && line.width < 1.0f) ? line.width : 0.03f;
    for (size_t i = 0; i + 1 < line.points.size(); ++i) {
      const Vec3& a = line.points[i];
      const Vec3& b = line.points[i + 1];
      if (glm::length(a - b) <= 1e-4f) {
        continue;
      }
      if (lit) {
        DebugDraw::litRibbonSegment(a, b, color, width_m);
      } else {
        DebugDraw::ribbonSegment(a, b, color, width_m);
      }
      any = true;
    }
  });
  if (any) {
    DebugDraw::markGameplayOverlay();
  }
}

}  // namespace Blunder
