#include "runtime/function/scene/february_world_content.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#include <glm/gtc/quaternion.hpp>

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/resource/asset/asset_descriptor.h"
#include "runtime/function/render/overlay/debug_draw.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/dogwalk_world_content_data.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/game_shell.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/path3d_math.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/world_content_component.h"

namespace Blunder {
namespace {

bool findNamedOrGroup(const SceneInstance& scene, const char* name,
                      EntityId& out_id, Vec3& out_pos) {
  const EntityId by_name = scene.findEntityByName(name);
  if (isValid(by_name) && scene.isActiveInHierarchy(by_name)) {
    out_id = by_name;
    out_pos = Vec3(scene.getWorldMatrix(by_name)[3]);
    return true;
  }
  bool found = false;
  scene.forEachEntity([&](EntityId id, const Entity&) {
    if (found || !scene.isActiveInHierarchy(id) || !scene.isInGroup(id, name)) {
      return;
    }
    out_id = id;
    out_pos = Vec3(scene.getWorldMatrix(id)[3]);
    found = true;
  });
  return found;
}

void bindStubClip(AnimationPlayer& player, const char* name, float duration) {
  const eastl::string guid = eastl::string("dogwalk-clip:") + name;
  player.setClipGuid(name, guid);
  AnimationClipData clip;
  clip.name = name;
  clip.duration = duration;
  player.injectClipData(guid, eastl::move(clip));
}

void buildBirdTree(AnimationTree& tree) {
  tree.addBlendSpacePoint("Idle Loops", "LOOP-bird-eat", 0.0f);
  tree.addBlendSpacePoint("Idle Loops", "LOOP-bird-look", 0.2f);
  tree.addBlendSpacePoint("Idle Loops", "LOOP-bird-sing", 0.4f);
  tree.addBlendSpacePoint("Idle Loops", "LOOP-bird-spin", 0.6f);
  tree.addBlendSpacePoint("Idle Loops", "LOOP-bird-stroll01", 0.8f);
  tree.addBlendSpacePoint("Idle Loops", "LOOP-bird-stroll02", 1.0f);
  tree.addBlendSpacePoint("Fly Away", "ACTN-bird-fly01", 0.0f);
  tree.addBlendSpacePoint("Fly Away", "ACTN-bird-fly02", 1.0f);
  tree.setStateBlendSpace("Idle Loops", "Idle Loops");
  tree.setStateBlendSpace("Fly Away", "Fly Away");
  tree.setActive(true);
  tree.start("Idle Loops");
}

void buildGateTree(AnimationTree& tree) {
  const char* states[] = {
      "default",         "inspect spot 1", "lift plank", "lifted pose",
      "unlocking gate",  "open gate",      "opened"};
  for (const char* name : states) {
    tree.addBlendSpacePoint(name, name, 0.0f);
    tree.setStateBlendSpace(name, name);
  }
  tree.setActive(true);
  tree.start("default");
}

uint32_t hashName(const char* name) {
  uint32_t h = 2166136261u;
  if (name == nullptr) {
    return h;
  }
  for (const char* p = name; *p != '\0'; ++p) {
    h ^= static_cast<uint8_t>(*p);
    h *= 16777619u;
  }
  return h;
}

void showLabel(Label3DComponent& label, const char* text, float duration) {
  label.text = text ? text : "";
  label.visible = !label.text.empty();
  label.age = 0.0f;
  label.duration = duration;
}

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
  if (text.find("CLOUD") != eastl::string::npos) {
    return Vec3(0.7f, 0.75f, 0.85f);
  }
  return Vec3(0.95f, 0.95f, 0.9f);
}

}  // namespace

void ensureFebruaryWorldContent(SceneInstance& scene) {
  if (isValid(scene.findEntityByName("FebruaryWorldContent"))) {
    return;
  }
  EntityId choc_id = k_invalid_entity_id;
  Vec3 choc_pos{0.0f};
  if (!findNamedOrGroup(scene, "Chocomel", choc_id, choc_pos)) {
    return;
  }

  const EntityId marker = scene.createEntity(
      "FebruaryWorldContent", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  (void)marker;

  for (uint32_t i = 0; i < k_dogwalk_bird_count; ++i) {
    const DogWalkAuthoredBird& authored = k_dogwalk_birds[i];
    const EntityId id = scene.createEntity(
        authored.name, authored.xform.position, authored.xform.rotation,
        authored.xform.scale);
    scene.addGroup(id, "Bird");
    BirdComponent bird{};
    bird.type = static_cast<uint8_t>(authored.type);
    bird.custom_rotation = authored.custom_rotation != 0;
    bird.rest_position = authored.xform.position;
    bird.rest_rotation = authored.xform.rotation;
    bird.timer = static_cast<float>(hashName(authored.name) % 80) / 100.0f;
    bird.state = BirdAnimState::none;
    scene.setBird(id, eastl::move(bird));
    if (Object* object = scene.ensureBoundObject(id)) {
      if (AnimationPlayer* player = object->ensureAnimationPlayer()) {
        bindStubClip(*player, "LOOP-bird-eat", 2.0f);
        bindStubClip(*player, "LOOP-bird-look", 2.0f);
        bindStubClip(*player, "LOOP-bird-sing", 2.0f);
        bindStubClip(*player, "LOOP-bird-spin", 2.0f);
        bindStubClip(*player, "LOOP-bird-stroll01", 2.0f);
        bindStubClip(*player, "LOOP-bird-stroll02", 2.0f);
        bindStubClip(*player, "ACTN-bird-fly01", 1.2f);
        bindStubClip(*player, "ACTN-bird-fly02", 1.2f);
      }
      if (AnimationTree* tree = object->ensureAnimationTree()) {
        buildBirdTree(*tree);
        tree->setBlendSpaceScalar(
            "Idle Loops", static_cast<float>(hashName(authored.name) % 6) /
                              5.0f);
      }
    }
  }

  const EntityId path_id = scene.createEntity(
      "CarpPath", Vec3(0.0f), glm::identity<Quat>(), Vec3(1.0f));
  Path3DComponent path{};
  path.closed = true;
  bakeClosedBezierPath(k_dogwalk_carp_curve, k_dogwalk_carp_curve_count, 16,
                       path.samples, path.length);
  scene.setPath3D(path_id, eastl::move(path));

  for (uint32_t i = 0; i < k_dogwalk_carp_count; ++i) {
    const DogWalkAuthoredCarp& authored = k_dogwalk_carps[i];
    const EntityId id = scene.createEntity(
        authored.name, authored.xform.position, authored.xform.rotation,
        authored.xform.scale);
    scene.addGroup(id, "Koi");
    PathFollowComponent follow{};
    follow.path_id = path_id;
    follow.progress = static_cast<float>(i) * 4.0f;
    follow.speed = -0.2f;
    scene.setPathFollow(id, follow);
  }

  for (uint32_t i = 0; i < k_dogwalk_collectible_count; ++i) {
    const DogWalkAuthoredCollectible& authored = k_dogwalk_collectibles[i];
    const EntityId id = scene.createEntity(
        authored.name, authored.xform.position, authored.xform.rotation,
        authored.xform.scale);
    scene.addGroup(id, "Collectible");
    CollectibleComponent item{};
    item.item_id = authored.item_id;
    item.rest_position = authored.xform.position;
    item.rest_rotation = authored.xform.rotation;
    scene.setCollectible(id, eastl::move(item));
  }

  const EntityId snowman_id = scene.createEntity(
      "PR-snowman", k_dogwalk_snowman_xform.position,
      k_dogwalk_snowman_xform.rotation, k_dogwalk_snowman_xform.scale);
  scene.addGroup(snowman_id, "Snowman");
  scene.setSnowman(snowman_id, SnowmanComponent{});
  Label3DComponent snowman_label{};
  snowman_label.height = 1.8f;
  scene.setLabel3D(snowman_id, eastl::move(snowman_label));

  const EntityId gate_id = scene.createEntity(
      "PR-fence_gate", k_dogwalk_gate_xform.position,
      k_dogwalk_gate_xform.rotation, k_dogwalk_gate_xform.scale);
  scene.addGroup(gate_id, "Door");
  scene.setGate(gate_id, GateComponent{});
  if (Object* object = scene.ensureBoundObject(gate_id)) {
    if (AnimationPlayer* player = object->ensureAnimationPlayer()) {
      bindStubClip(*player, "default", 1.0f);
      bindStubClip(*player, "inspect spot 1", 1.0f);
      bindStubClip(*player, "lift plank", 1.0f);
      bindStubClip(*player, "lifted pose", 1.0f);
      bindStubClip(*player, "unlocking gate", 1.0f);
      bindStubClip(*player, "open gate", 1.2f);
      bindStubClip(*player, "opened", 1.0f);
    }
    if (AnimationTree* tree = object->ensureAnimationTree()) {
      buildGateTree(*tree);
    }
  }

  for (uint32_t i = 0; i < k_dogwalk_camera_shot_count; ++i) {
    const DogWalkAuthoredCameraShot& authored = k_dogwalk_camera_shots[i];
    const EntityId id = scene.createEntity(
        authored.name, authored.xform.position, authored.xform.rotation,
        authored.xform.scale);
    CameraComponent camera{};
    camera.vertical_fov_degrees = authored.fov_degrees;
    camera.far_clip = authored.far_clip;
    camera.near_clip = 0.1f;
    camera.is_main = false;
    scene.setCamera(id, camera);
    CameraShotComponent shot{};
    shot.ending = authored.ending != 0;
    shot.fov_degrees = authored.fov_degrees;
    shot.far_clip = authored.far_clip;
    scene.setCameraShot(id, shot);
  }

  auto attach_emote = [&](const char* host, const char* label_name) {
    EntityId host_id = k_invalid_entity_id;
    Vec3 host_pos{0.0f};
    if (!findNamedOrGroup(scene, host, host_id, host_pos)) {
      return;
    }
    if (scene.getLabel3D(host_id) != nullptr) {
      return;
    }
    Label3DComponent label{};
    label.height = 1.45f;
    scene.setLabel3D(host_id, eastl::move(label));
    (void)label_name;
  };
  attach_emote("Pinda", "PindaEmote");
  attach_emote("Chocomel", "ChocomelEmote");

  scene.ensureWorldMatrices();
}

void tickFebruaryWorldContent(SceneInstance& scene, float delta_time,
                              bool paused) {
  ensureFebruaryWorldContent(scene);
  if (!isValid(scene.findEntityByName("FebruaryWorldContent"))) {
    return;
  }

  EntityId choc_id = k_invalid_entity_id;
  EntityId pinda_id = k_invalid_entity_id;
  Vec3 choc{0.0f};
  Vec3 pinda{0.0f};
  const bool has_choc = findNamedOrGroup(scene, "Chocomel", choc_id, choc);
  const bool has_pinda = findNamedOrGroup(scene, "Pinda", pinda_id, pinda);
  const Vec3 actor = has_pinda ? pinda : choc;
  const bool has_actor = has_pinda || has_choc;
  if (has_pinda && scene.getLabel3D(pinda_id) == nullptr) {
    scene.setLabel3D(pinda_id, Label3DComponent{});
  }
  if (has_choc && scene.getLabel3D(choc_id) == nullptr) {
    scene.setLabel3D(choc_id, Label3DComponent{});
  }

  if (!paused) {
    scene.forEachBird([&](EntityId id, BirdComponent& bird) {
      Object* object = scene.findBoundObject(id);
      AnimationTree* tree = object != nullptr ? object->getAnimationTree() : nullptr;
      bird.timer -= delta_time;
      const Vec3 pos = Vec3(scene.getWorldMatrix(id)[3]);
      const float dist = has_choc ? glm::length(Vec2(pos.x - choc.x, pos.y - choc.y))
                                  : 100.0f;
      if (bird.state == BirdAnimState::none) {
        if (bird.timer <= 0.0f) {
          bird.state = BirdAnimState::idle;
          bird.visible = true;
          bird.idle_blend = bird.idle_blend;
          bird.timer = 2.0f;
          if (tree != nullptr) {
            tree->start("Idle Loops");
            tree->setBlendSpaceScalar("Idle Loops", bird.idle_blend);
          }
        }
      } else if (bird.state == BirdAnimState::idle) {
        if (dist < 4.0f) {
          bird.state = BirdAnimState::flying;
          bird.fly_blend = dist * 0.1f;
          bird.timer = 1.2f;
          if (tree != nullptr) {
            tree->start("Fly Away");
            tree->setBlendSpaceScalar("Fly Away", bird.fly_blend);
          }
          Vec3 away = pos - choc;
          away.z = 0.0f;
          if (glm::length(away) < 1e-4f) {
            away = Vec3(1.0f, 0.0f, 0.0f);
          } else {
            away = glm::normalize(away);
          }
          Vec3 scale{1.0f};
          Vec3 unused;
          Quat unused_r;
          if (scene.getTransform(id, unused, unused_r, scale)) {
            scene.setTransform(id, pos, lookAlongXY(away), scale);
          }
        } else if (bird.timer <= 0.0f) {
          bird.idle_blend = std::fmod(bird.idle_blend + 0.37f, 1.0f);
          bird.timer = 2.0f;
          if (tree != nullptr) {
            tree->setBlendSpaceScalar("Idle Loops", bird.idle_blend);
          }
        }
      } else if (bird.state == BirdAnimState::flying) {
        Vec3 unused;
        Quat rot;
        Vec3 scale{1.0f};
        if (scene.getTransform(id, unused, rot, scale)) {
          const Vec3 next = pos + Vec3(0.0f, 0.0f, 1.6f) * delta_time;
          scene.setTransform(id, next, rot, scale);
        }
        if (bird.timer <= 0.0f) {
          bird.state = BirdAnimState::waiting;
          bird.visible = false;
          bird.timer = 30.0f;
        }
      } else if (bird.state == BirdAnimState::waiting) {
        if (dist < 15.0f) {
          bird.timer = 30.0f;
        }
        if (bird.timer <= 0.0f) {
          bird.state = BirdAnimState::idle;
          bird.visible = true;
          bird.timer = 2.0f;
          Vec3 scale{1.0f};
          Vec3 unused;
          Quat unused_r;
          if (scene.getTransform(id, unused, unused_r, scale)) {
            scene.setTransform(id, bird.rest_position, bird.rest_rotation, scale);
          }
          if (tree != nullptr) {
            tree->start("Idle Loops");
          }
        }
      }
    });

    const Path3DComponent* path = nullptr;
    const EntityId path_id = scene.findEntityByName("CarpPath");
    if (isValid(path_id)) {
      path = scene.getPath3D(path_id);
    }
    if (path != nullptr && path->length > 1e-4f) {
      scene.forEachPathFollow([&](EntityId id, PathFollowComponent& follow) {
        follow.progress += follow.speed * delta_time;
        Vec3 tangent{1.0f, 0.0f, 0.0f};
        const Vec3 local =
            sampleBakedPath(path->samples, path->length, follow.progress,
                            &tangent);
        Vec3 root_pos{0.0f};
        Quat root_rot = glm::identity<Quat>();
        Vec3 root_scale{1.0f};
        scene.getTransform(id, root_pos, root_rot, root_scale);
        const Mat4 root = scene.getWorldMatrix(id);
        (void)root;
        const Entity* entity = scene.getEntity(id);
        Vec3 carp_root = root_pos;
        Quat carp_rot = root_rot;
        if (entity != nullptr) {
          carp_root = k_dogwalk_carps[0].xform.position;
          carp_rot = k_dogwalk_carps[0].xform.rotation;
          if (std::strcmp(entity->getName().c_str(), "Carp2") == 0 &&
              k_dogwalk_carp_count > 1) {
            carp_root = k_dogwalk_carps[1].xform.position;
            carp_rot = k_dogwalk_carps[1].xform.rotation;
          }
        }
        const Vec3 world = carp_root + carp_rot * local;
        const Vec3 world_t = carp_rot * tangent;
        scene.setTransform(id, world, lookAlongXY(world_t), root_scale);
      });
    }

    const bool script_lap =
        GameShell::instance().flowOwned() &&
        g_runtime_global_context.hostMode() == EngineHostMode::Player &&
        !g_runtime_global_context.skipGameShell();
    if (!script_lap) {
    CollectibleComponent* held = nullptr;
    scene.forEachCollectible([&](EntityId, CollectibleComponent& item) {
      if (item.state == CollectibleState::held) {
        held = &item;
      }
    });
    scene.forEachCollectible([&](EntityId id, CollectibleComponent& item) {
      Vec3 scale{1.0f};
      Vec3 unused;
      Quat unused_r;
      scene.getTransform(id, unused, unused_r, scale);
      if (item.state == CollectibleState::world && has_actor) {
        const float d =
            glm::length(Vec2(item.rest_position.x - actor.x,
                             item.rest_position.y - actor.y));
        if (d < 1.4f && held == nullptr) {
          item.state = CollectibleState::held;
          held = &item;
          if (Label3DComponent* label =
                  has_pinda ? scene.getLabel3D(pinda_id) : nullptr) {
            showLabel(*label, "TREAT", 2.0f);
          }
        }
      }
      if (item.state == CollectibleState::held && has_actor) {
        scene.setTransform(id, actor + Vec3(0.0f, 0.0f, 1.1f),
                           glm::identity<Quat>(), scale);
      } else if (item.state == CollectibleState::world) {
        scene.setTransform(id, item.rest_position, item.rest_rotation, scale);
      }
    });

    const EntityId snowman_id = scene.findEntityByName("PR-snowman");
    SnowmanComponent* snowman =
        isValid(snowman_id) ? scene.getSnowman(snowman_id) : nullptr;
    if (snowman != nullptr && has_actor) {
      const Vec3 snow_pos = Vec3(scene.getWorldMatrix(snowman_id)[3]);
      const float d =
          glm::length(Vec2(snow_pos.x - actor.x, snow_pos.y - actor.y));
      if (held != nullptr && d < 2.2f) {
        held->state = CollectibleState::placed;
        if (held->item_id == 14) {
          snowman->has_hat = true;
        } else if (held->item_id == 12) {
          snowman->has_nose = true;
        } else if (held->item_id == 13) {
          snowman->has_cane = true;
        } else if (held->item_id == 11) {
          snowman->has_arm = true;
        }
        Vec3 scale{1.0f};
        Vec3 unused;
        Quat unused_r;
        const EntityId held_id = scene.findEntityByName(
            held->item_id == 11   ? "PR-branch"
            : held->item_id == 12 ? "PR-tennis_ball"
            : held->item_id == 13 ? "PR-shovel"
                                  : "PR-traffic_cone");
        if (isValid(held_id) &&
            scene.getTransform(held_id, unused, unused_r, scale)) {
          Vec3 place = snow_pos;
          if (held->item_id == 14) {
            place.z += 1.5f;
          } else if (held->item_id == 12) {
            place.z += 1.1f;
          } else if (held->item_id == 13) {
            place += Vec3(0.35f, 0.0f, 0.7f);
          } else {
            place += Vec3(-0.35f, 0.0f, 0.7f);
          }
          scene.setTransform(held_id, place, glm::identity<Quat>(), scale);
        }
        held = nullptr;
        if (snowmanComplete(*snowman)) {
          GameShell::instance().triggerEnding();
          if (Label3DComponent* label = scene.getLabel3D(snowman_id)) {
            showLabel(*label, "FIREWORKS", 4.0f);
          }
        }
      } else if (d < 6.0f && GameShell::instance().screen() ==
                                 GameShellScreen::gameplay) {
        if (Label3DComponent* label = scene.getLabel3D(snowman_id)) {
          if (!snowman->has_hat) {
            showLabel(*label, "MISSING_HAT", 1.5f);
          } else if (!snowman->has_nose) {
            showLabel(*label, "MISSING_NOSE", 1.5f);
          } else if (!snowman->has_cane) {
            showLabel(*label, "MISSING_CANE", 1.5f);
          } else if (!snowman->has_arm) {
            showLabel(*label, "MISSING_ARM", 1.5f);
          }
        }
      }
    }

    const EntityId gate_id = scene.findEntityByName("PR-fence_gate");
    if (isValid(gate_id) && has_actor) {
      GateComponent* gate = scene.getGate(gate_id);
      const Vec3 gate_pos = Vec3(scene.getWorldMatrix(gate_id)[3]);
      const float d =
          glm::length(Vec2(gate_pos.x - actor.x, gate_pos.y - actor.y));
      if (gate != nullptr && !gate->opened && d < 3.0f) {
        gate->opened = true;
        gate->open_t = 0.0f;
        if (Object* object = scene.findBoundObject(gate_id)) {
          if (AnimationTree* tree = object->getAnimationTree()) {
            if (!tree->travel("opened")) {
              tree->start("opened");
            }
          }
        }
      }
      if (gate != nullptr && gate->opened) {
        gate->open_t = glm::clamp(gate->open_t + delta_time, 0.0f, 1.0f);
      }
    }
    }
  }

  scene.forEachLabel3D([&](EntityId, Label3DComponent& label) {
    if (!paused) {
      tickLabel(label, delta_time);
    }
  });

  DebugDraw::markGameplayOverlay();
  scene.forEachBird([&](EntityId id, const BirdComponent& bird) {
    if (!bird.visible) {
      return;
    }
    const Vec3 pos = Vec3(scene.getWorldMatrix(id)[3]);
    const Vec4 color = bird.type == 1   ? Vec4(0.85f, 0.55f, 0.2f, 1.0f)
                       : bird.type == 2 ? Vec4(0.35f, 0.55f, 0.9f, 1.0f)
                                        : Vec4(0.45f, 0.75f, 0.35f, 1.0f);
    DebugDraw::wireBox(pos, Vec3(0.18f, 0.18f, 0.12f), color);
  });
  scene.forEachPathFollow([&](EntityId id, const PathFollowComponent&) {
    const Vec3 pos = Vec3(scene.getWorldMatrix(id)[3]);
    DebugDraw::wireCapsule(pos + Vec3(0.0f, 0.0f, -0.05f),
                           pos + Vec3(0.0f, 0.0f, 0.05f), 0.12f,
                           Vec4(0.95f, 0.45f, 0.2f, 1.0f));
  });
  scene.forEachCollectible([&](EntityId id, const CollectibleComponent& item) {
    const Vec3 pos = Vec3(scene.getWorldMatrix(id)[3]);
    const Vec4 color = item.state == CollectibleState::held
                           ? Vec4(1.0f, 0.9f, 0.2f, 1.0f)
                           : Vec4(0.7f, 0.55f, 0.3f, 1.0f);
    DebugDraw::wireBox(pos, Vec3(0.25f, 0.25f, 0.25f), color);
  });
  if (isValid(scene.findEntityByName("PR-snowman"))) {
    const Vec3 pos =
        Vec3(scene.getWorldMatrix(scene.findEntityByName("PR-snowman"))[3]);
    DebugDraw::wireSphere(pos + Vec3(0.0f, 0.0f, 0.9f), 0.45f,
                          Vec4(0.92f, 0.92f, 0.95f, 1.0f));
  }
  if (isValid(scene.findEntityByName("PR-fence_gate"))) {
    const Vec3 pos =
        Vec3(scene.getWorldMatrix(scene.findEntityByName("PR-fence_gate"))[3]);
    DebugDraw::wireBox(pos + Vec3(0.0f, 0.0f, 1.0f), Vec3(1.6f, 0.2f, 2.0f),
                       Vec4(0.55f, 0.38f, 0.22f, 1.0f));
  }
  scene.forEachLabel3D([&](EntityId id, const Label3DComponent& label) {
    if (!label.visible || label.text.empty()) {
      return;
    }
    const Vec3 pos = Vec3(scene.getWorldMatrix(id)[3]) +
                     Vec3(0.0f, 0.0f, label.height);
    const Vec3 rgb = labelColor(label.text);
    DebugDraw::wireBox(pos, Vec3(0.35f, 0.12f, 0.28f),
                       Vec4(rgb, 1.0f));
    DebugDraw::cross(pos, 0.18f, Vec4(rgb, 1.0f));
  });
}

void applyFebruaryCameraShots(SceneInstance& scene, float delta_time) {
  ensureFebruaryWorldContent(scene);
  EntityId main_id = k_invalid_entity_id;
  scene.forEachCamera([&](EntityId id, const CameraComponent& camera) {
    if (main_id == k_invalid_entity_id && camera.is_main) {
      main_id = id;
    }
  });
  if (!isValid(main_id)) {
    return;
  }

  GameShell& shell = GameShell::instance();
  const char* shot_name = nullptr;
  float blend = 1.0f;
  if (shell.startVisible()) {
    shot_name = "MenuCamera";
  } else if (shell.endingActive()) {
    shot_name = "EndingCamera";
    shell.advanceEnding(delta_time);
    blend = glm::clamp(shell.endingBlend(), 0.0f, 1.0f);
  }
  if (shot_name == nullptr) {
    return;
  }
  const EntityId shot_id = scene.findEntityByName(shot_name);
  if (!isValid(shot_id)) {
    return;
  }
  Vec3 shot_pos{0.0f};
  Quat shot_rot = glm::identity<Quat>();
  Vec3 shot_scale{1.0f};
  if (!scene.getTransform(shot_id, shot_pos, shot_rot, shot_scale)) {
    return;
  }
  Vec3 cam_pos{0.0f};
  Quat cam_rot = glm::identity<Quat>();
  Vec3 cam_scale{1.0f};
  if (!scene.getTransform(main_id, cam_pos, cam_rot, cam_scale)) {
    return;
  }
  const Vec3 pos = glm::mix(cam_pos, shot_pos, blend);
  const Quat rot = glm::slerp(cam_rot, shot_rot, blend);
  scene.setTransform(main_id, pos, rot, cam_scale);
  if (CameraComponent* camera = scene.getCamera(main_id)) {
    const CameraShotComponent* shot = scene.getCameraShot(shot_id);
    const float fov = shot != nullptr ? shot->fov_degrees : 25.0f;
    camera->vertical_fov_degrees =
        glm::mix(camera->vertical_fov_degrees, fov, blend);
    if (shot != nullptr) {
      camera->far_clip = shot->far_clip;
    }
  }
}

}  // namespace Blunder
