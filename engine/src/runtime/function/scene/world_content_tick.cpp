#include "runtime/function/scene/world_content_tick.h"

#include <algorithm>
#include <cmath>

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
  scene.forEachLeash([&](EntityId id, const LeashComponent& leash) {
    if (!scene.isActiveInHierarchy(id) || !leash.enabled ||
        leash.primary_group.empty()) {
      return;
    }
    if (const Line3DComponent* existing = scene.getLine3D(id, 0);
        existing != nullptr && existing->visible &&
        existing->points.size() >= 2) {
      return;
    }

    EntityId primary_id = k_invalid_entity_id;
    EntityId secondary_id = k_invalid_entity_id;
    const bool use_anchor =
        leash.start_secured && !leash.secured_anchor_entity.empty();
    const size_t entity_count = scene.getEntityCount();
    for (size_t i = 0; i < entity_count; ++i) {
      const EntityId candidate_id = scene.getEntityIdAtIndex(i);
      if (!scene.isActiveInHierarchy(candidate_id)) {
        continue;
      }
      const Entity* entity = scene.getEntity(candidate_id);
      if (entity == nullptr) {
        continue;
      }
      if (!isValid(primary_id) && entity->isInGroup(leash.primary_group)) {
        primary_id = candidate_id;
      }
      if (!isValid(secondary_id)) {
        if (use_anchor) {
          if (entity->getName() == leash.secured_anchor_entity) {
            secondary_id = candidate_id;
          }
        } else if (!leash.handler_group.empty() &&
                   entity->isInGroup(leash.handler_group)) {
          secondary_id = candidate_id;
        }
      }
      if (isValid(primary_id) && isValid(secondary_id)) {
        break;
      }
    }
    if (!isValid(primary_id) || !isValid(secondary_id)) {
      return;
    }

    const Vec3 primary_world = Vec3(scene.getWorldMatrix(primary_id)[3]);
    const Vec3 secondary_world = Vec3(scene.getWorldMatrix(secondary_id)[3]);
    const Vec3 start = primary_world + Vec3(0.0f, 0.0f, leash.fixed_height);
    const Vec3 end =
        use_anchor ? (secondary_world + Vec3(0.0f, 0.0f, 0.06f))
                   : (secondary_world + Vec3(0.0f, 0.0f, leash.fixed_height));
    const float span = glm::length(end - start);
    if (span <= 1e-4f) {
      return;
    }

    const Vec4 color(leash.color, 1.0f);
    const float width_m =
        (leash.ribbon_width > 0.001f && leash.ribbon_width < 1.0f)
            ? leash.ribbon_width
            : 0.03f;
    constexpr int k_segments = 6;
    const float sag = std::min(0.05f, span * 0.035f);
    const float min_z = std::min(start.z, end.z);
    Vec3 prev = start;
    for (int s = 1; s <= k_segments; ++s) {
      const float t = static_cast<float>(s) / static_cast<float>(k_segments);
      Vec3 cur = glm::mix(start, end, t);
      cur.z = std::max(cur.z - 4.0f * t * (1.0f - t) * sag, min_z * 0.5f + 0.02f);
      if (leash.lit) {
        DebugDraw::litRibbonSegment(prev, cur, color, width_m);
      } else {
        DebugDraw::ribbonSegment(prev, cur, color, width_m);
      }
      prev = cur;
    }
    any = true;
  });

  if (any) {
    DebugDraw::markGameplayOverlay();
  }
}

}  // namespace Blunder
