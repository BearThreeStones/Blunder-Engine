#include "runtime/function/physics/physics_manager.h"

#include "runtime/function/physics/physics_shapecast_trace.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Blunder {
namespace {

constexpr float kPhysicsDt = 1.0f / 60.0f;
constexpr float kScaleEpsilon = 1e-5f;

Vec3 computeScaledBoxHalfExtents(const Vec3& half_extents, const Vec3& world_scale) {
  return Vec3(std::max(half_extents.x * world_scale.x, 1e-4f),
              std::max(half_extents.y * world_scale.y, 1e-4f),
              std::max(half_extents.z * world_scale.z, 1e-4f));
}

float computeScaledSphereRadius(float radius, const Vec3& world_scale) {
  const float max_scale =
      std::max(world_scale.x, std::max(world_scale.y, world_scale.z));
  return std::max(radius * max_scale, 1e-4f);
}

void computeScaledCapsuleDimensions(float radius, float height,
                                    const Vec3& world_scale,
                                    float& out_radius, float& out_half_height) {
  const float radial_scale = std::max(world_scale.x, world_scale.y);
  out_radius = std::max(radius * radial_scale, 1e-4f);
  const float scaled_height = std::max(height * world_scale.z, out_radius * 2.0f);
  out_half_height = std::max(0.0f, scaled_height * 0.5f - out_radius);
}

eastl::vector<PhysicsTriangle> buildScaledPhysicsTriangles(
    const eastl::vector<ColliderTriangle>& triangles, const Vec3& world_scale,
    bool world_flipped) {
  const Vec3 tri_scale(world_scale.x, world_scale.y,
                       world_flipped ? -world_scale.z : world_scale.z);
  eastl::vector<PhysicsTriangle> tris;
  tris.reserve(triangles.size());
  for (const ColliderTriangle& src : triangles) {
    PhysicsTriangle tri{};
    tri.v0 = physicsVecFromFloat(src.v0 * tri_scale);
    if (world_flipped) {
      tri.v1 = physicsVecFromFloat(src.v2 * tri_scale);
      tri.v2 = physicsVecFromFloat(src.v1 * tri_scale);
    } else {
      tri.v1 = physicsVecFromFloat(src.v1 * tri_scale);
      tri.v2 = physicsVecFromFloat(src.v2 * tri_scale);
    }
    tris.push_back(tri);
  }
  return tris;
}

void updateColliderDimensions(PhysicsWorld& world, ColliderHandle handle,
                              const ColliderComponent& collider,
                              const Vec3& world_scale, bool world_flipped) {
  if (collider.shape == ColliderShapeKind::Box) {
    const Vec3 scaled_extents =
        computeScaledBoxHalfExtents(collider.box_half_extents, world_scale);
    world.updateBoxCollider(handle, physicsVecFromFloat(scaled_extents));
  } else if (collider.shape == ColliderShapeKind::Sphere) {
    const float scaled_radius =
        computeScaledSphereRadius(collider.sphere_radius, world_scale);
    world.updateSphereCollider(handle, fixedFromFloat(scaled_radius));
  } else if (collider.shape == ColliderShapeKind::Capsule) {
    float scaled_radius = 0.0f;
    float half_height = 0.0f;
    computeScaledCapsuleDimensions(collider.capsule_radius,
                                   collider.capsule_height, world_scale,
                                   scaled_radius, half_height);
    world.updateCapsuleCollider(handle, fixedFromFloat(scaled_radius),
                                fixedFromFloat(half_height));
  } else if (!collider.triangles.empty()) {
    const eastl::vector<PhysicsTriangle> tris =
        buildScaledPhysicsTriangles(collider.triangles, world_scale, world_flipped);
    world.updateTriangleMeshCollider(handle, tris.data(),
                                     static_cast<uint32_t>(tris.size()));
  }
}

MotionType motionTypeFromBody(ColliderBodyKind kind) {
  switch (kind) {
    case ColliderBodyKind::Kinematic:
      return MotionType::Kinematic;
    case ColliderBodyKind::Area:
    case ColliderBodyKind::Static:
    default:
      return MotionType::Static;
  }
}

void decomposeWorldPoseAndScale(const Mat4& world, Vec3& out_position,
                                Quat& out_rotation, Vec3& out_scale,
                                bool& out_flipped) {
  out_position = Vec3(world[3]);
  Vec3 axis_x(world[0]);
  Vec3 axis_y(world[1]);
  Vec3 axis_z(world[2]);
  constexpr float k_eps = 1e-6f;
  const float sx = glm::length(axis_x);
  const float sy = glm::length(axis_y);
  const float sz = glm::length(axis_z);
  out_scale = Vec3(sx > k_eps ? sx : 1.0f, sy > k_eps ? sy : 1.0f,
                   sz > k_eps ? sz : 1.0f);
  axis_x = sx > k_eps ? (axis_x / sx) : Vec3(1.0f, 0.0f, 0.0f);
  axis_y = sy > k_eps ? (axis_y / sy) : Vec3(0.0f, 1.0f, 0.0f);
  axis_z = sz > k_eps ? (axis_z / sz) : Vec3(0.0f, 0.0f, 1.0f);
  Mat3 rot(axis_x, axis_y, axis_z);
  out_flipped = glm::determinant(rot) < 0.0f;
  if (out_flipped) {
    axis_z = -axis_z;
    rot = Mat3(axis_x, axis_y, axis_z);
  }
  out_rotation = glm::normalize(glm::quat_cast(rot));
}

Quat rotationFromWorld(const Mat4& world) {
  Vec3 position{};
  Quat rotation = glm::identity<Quat>();
  Vec3 scale(1.0f);
  bool flipped = false;
  decomposeWorldPoseAndScale(world, position, rotation, scale, flipped);
  return rotation;
}

Vec3 translationFromWorld(const Mat4& world) {
  return Vec3(world[3]);
}

}  // namespace

FixedVec3 physicsVecFromFloat(const Vec3& value) {
  return FixedVec3(fixedFromFloat(value.x), fixedFromFloat(value.y), fixedFromFloat(value.z));
}

Vec3 floatVecFromPhysics(FixedVec3 value) {
  return Vec3(floatFromFixed(value.x), floatFromFixed(value.y), floatFromFixed(value.z));
}

PhysicsTransform physicsPoseFromWorld(const Mat4& world) {
  PhysicsTransform pose{};
  Vec3 position{};
  Quat rotation = glm::identity<Quat>();
  Vec3 scale(1.0f);
  bool flipped = false;
  decomposeWorldPoseAndScale(world, position, rotation, scale, flipped);
  pose.position = physicsVecFromFloat(position);
  pose.rotation = FixedQuat(fixedFromFloat(rotation.x), fixedFromFloat(rotation.y),
                            fixedFromFloat(rotation.z), fixedFromFloat(rotation.w));
  return pose;
}

PhysicsManager::~PhysicsManager() { clear(); }

void PhysicsManager::destroyBinding(WorldBinding& binding) {
  if (binding.world != nullptr) {
    binding.world->destroy();
    binding.world = nullptr;
  }
  binding.bodies.clear();
  binding.colliders.clear();
  binding.collider_scales.clear();
  binding.accumulator = 0.0f;
}

void PhysicsManager::clear() {
  for (auto& entry : m_worlds) {
    destroyBinding(entry.second);
  }
  m_worlds.clear();
}

void PhysicsManager::unbind(const SceneInstance* scene) {
  if (scene == nullptr) {
    return;
  }
  const auto it = m_worlds.find(scene);
  if (it == m_worlds.end()) {
    return;
  }
  destroyBinding(it->second);
  m_worlds.erase(it);
}

void PhysicsManager::fillHit(SceneInstance& scene, const PhysicsQueryHit& kernel,
                             PhysicsSceneHit& out_hit) {
  out_hit = {};
  if (!kernel.hit) {
    return;
  }
  out_hit.hit = true;
  out_hit.distance = floatFromFixed(kernel.distance);
  out_hit.point = floatVecFromPhysics(kernel.point);
  out_hit.normal = floatVecFromPhysics(kernel.normal);
  out_hit.is_area = kernel.is_area;
  out_hit.entity_id = static_cast<EntityId>(kernel.user_data);
  if (isValid(out_hit.entity_id)) {
    out_hit.groups = scene.getGroups(out_hit.entity_id);
    if (Object* object = scene.ensureBoundObject(out_hit.entity_id)) {
      out_hit.object_id = static_cast<uint64_t>(object->getId());
    }
  }
}

void PhysicsManager::attachCollider(WorldBinding& binding, SceneInstance& scene,
                                    EntityId entity_id) {
  const ColliderComponent* collider = scene.getCollider(entity_id);
  if (collider == nullptr || scene.isOmittedFromDocument(entity_id) ||
      !scene.isActiveInHierarchy(entity_id)) {
    return;
  }
  if (collider->shape == ColliderShapeKind::TriangleMesh &&
      collider->body_kind != ColliderBodyKind::Static &&
      collider->body_kind != ColliderBodyKind::Area) {
    return;
  }
  if (collider->shape == ColliderShapeKind::TriangleMesh && collider->triangles.empty()) {
    return;
  }

  const Mat4 world = scene.getWorldMatrix(entity_id);
  Vec3 world_position{};
  Quat world_rotation = glm::identity<Quat>();
  Vec3 world_scale(1.0f);
  bool world_flipped = false;
  decomposeWorldPoseAndScale(world, world_position, world_rotation, world_scale,
                             world_flipped);
  PhysicsTransform pose{};
  pose.position = physicsVecFromFloat(world_position);
  pose.rotation = FixedQuat(fixedFromFloat(world_rotation.x),
                            fixedFromFloat(world_rotation.y),
                            fixedFromFloat(world_rotation.z),
                            fixedFromFloat(world_rotation.w));
  const MotionType motion = motionTypeFromBody(collider->body_kind);
  const RigidBodyHandle body = binding.world->createRigidBody(motion, pose, Fixed::from_int(1));
  ColliderHandle handle{};
  if (collider->shape == ColliderShapeKind::Box) {
    const Vec3 scaled_extents =
        computeScaledBoxHalfExtents(collider->box_half_extents, world_scale);
    handle = binding.world->attachBoxCollider(body, physicsVecFromFloat(scaled_extents));
  } else if (collider->shape == ColliderShapeKind::Sphere) {
    const float scaled_radius =
        computeScaledSphereRadius(collider->sphere_radius, world_scale);
    handle = binding.world->attachSphereCollider(body, fixedFromFloat(scaled_radius));
  } else if (collider->shape == ColliderShapeKind::Capsule) {
    float scaled_radius = 0.0f;
    float half_height = 0.0f;
    computeScaledCapsuleDimensions(collider->capsule_radius,
                                   collider->capsule_height, world_scale,
                                   scaled_radius, half_height);
    handle = binding.world->attachCapsuleCollider(body, fixedFromFloat(scaled_radius),
                                                  fixedFromFloat(half_height));
  } else if (collider->shape == ColliderShapeKind::Cylinder) {
    const float radial_scale = std::max(world_scale.x, world_scale.y);
    const float scaled_radius = std::max(collider->cylinder_radius * radial_scale, 1e-4f);
    const float scaled_half_height = std::max(collider->cylinder_height * world_scale.z * 0.5f, 5e-5f);
    handle = binding.world->attachCylinderCollider(body, fixedFromFloat(scaled_radius),
                                                   fixedFromFloat(scaled_half_height));
  } else {
    const eastl::vector<PhysicsTriangle> tris =
        buildScaledPhysicsTriangles(collider->triangles, world_scale, world_flipped);
    handle = binding.world->attachTriangleMeshCollider(body, tris.data(),
                                                       static_cast<uint32_t>(tris.size()));
  }
  if (!handle.isValid()) {
    binding.world->destroyRigidBody(body);
    return;
  }
  binding.world->setColliderLayer(handle, collider->layer);
  binding.world->setColliderMask(handle, collider->mask);
  binding.world->setColliderQueryOnly(handle, collider->body_kind == ColliderBodyKind::Area);
  binding.world->setColliderUserData(handle, static_cast<uint64_t>(entity_id));
  binding.bodies[entity_id] = body;
  binding.colliders[entity_id] = handle;
  binding.collider_scales[entity_id] = ColliderScaleState{world_scale, world_flipped};
}

void PhysicsManager::rebuild(SceneInstance& scene) {
  ShapecastTrace::recordRebuild();
  scene.ensureWorldMatrices();
  (void)scene.consumePhysicsDirty();
  (void)scene.consumeChangedColliderWorldIds();
  WorldBinding& binding = m_worlds[&scene];
  destroyBinding(binding);
  binding.world = PhysicsWorld::create();
  scene.forEachCollider([&](EntityId entity_id, const ColliderComponent&) {
    attachCollider(binding, scene, entity_id);
  });
}

PhysicsWorld* PhysicsManager::worldFor(const SceneInstance* scene) const {
  if (scene == nullptr) {
    return nullptr;
  }
  const auto it = m_worlds.find(scene);
  if (it == m_worlds.end()) {
    return nullptr;
  }
  return it->second.world;
}

PhysicsWorld* PhysicsManager::ensureWorld(SceneInstance& scene) {
  auto it = m_worlds.find(&scene);
  if (it == m_worlds.end() || it->second.world == nullptr || scene.consumePhysicsDirty()) {
    rebuild(scene);
  } else {
    scene.ensureWorldMatrices();
    syncChangedColliders(scene);
  }
  return worldFor(&scene);
}

void PhysicsManager::syncEntityPose(SceneInstance& scene, EntityId entity_id) {
  auto it = m_worlds.find(&scene);
  if (it == m_worlds.end() || it->second.world == nullptr) {
    return;
  }
  WorldBinding& binding = it->second;
  const auto body_it = binding.bodies.find(entity_id);
  if (body_it == binding.bodies.end()) {
    return;
  }
  const Mat4 world = scene.getWorldMatrix(entity_id);
  Vec3 world_position{};
  Quat world_rotation = glm::identity<Quat>();
  Vec3 world_scale(1.0f);
  bool world_flipped = false;
  decomposeWorldPoseAndScale(world, world_position, world_rotation, world_scale,
                             world_flipped);
  PhysicsTransform pose{};
  pose.position = physicsVecFromFloat(world_position);
  pose.rotation = FixedQuat(fixedFromFloat(world_rotation.x),
                            fixedFromFloat(world_rotation.y),
                            fixedFromFloat(world_rotation.z),
                            fixedFromFloat(world_rotation.w));
  binding.world->setPose(body_it->second, pose);

  const auto scale_it = binding.collider_scales.find(entity_id);
  const bool scale_changed =
      scale_it == binding.collider_scales.end() ||
      scale_it->second.flipped != world_flipped ||
      std::fabs(scale_it->second.scale.x - world_scale.x) > kScaleEpsilon ||
      std::fabs(scale_it->second.scale.y - world_scale.y) > kScaleEpsilon ||
      std::fabs(scale_it->second.scale.z - world_scale.z) > kScaleEpsilon;
  if (!scale_changed) {
    return;
  }

  const auto collider_it = binding.colliders.find(entity_id);
  const ColliderComponent* collider = scene.getCollider(entity_id);
  if (collider_it == binding.colliders.end() || collider == nullptr) {
    return;
  }
  updateColliderDimensions(*binding.world, collider_it->second, *collider,
                           world_scale, world_flipped);
  binding.collider_scales[entity_id] = ColliderScaleState{world_scale, world_flipped};
}

void PhysicsManager::syncChangedColliders(SceneInstance& scene) {
  auto it = m_worlds.find(&scene);
  if (it == m_worlds.end() || it->second.world == nullptr) {
    return;
  }
  const eastl::vector<EntityId> changed = scene.consumeChangedColliderWorldIds();
  for (EntityId entity_id : changed) {
    syncEntityPose(scene, entity_id);
  }
}

void PhysicsManager::tick(float dt, bool play_host, bool paused) {
  for (auto& entry : m_worlds) {
    WorldBinding& binding = entry.second;
    if (binding.world == nullptr) {
      continue;
    }
    SceneInstance* scene = const_cast<SceneInstance*>(entry.first);
    if (scene == nullptr) {
      continue;
    }
    {
      PhysicsFrameTimer collider_sync(&PhysicsFrameTrace::collider_sync_ms);
      scene->ensureWorldMatrices();
      syncChangedColliders(*scene);
      scene->forEachCollider([&](EntityId entity_id,
                                 const ColliderComponent& collider) {
        // Static and Area poses are written at rebuild and when world matrices
        // change (setTransform / parent moves). Re-uploading thousands of
        // unchanged se-world colliders each Player tick is hundreds of ms in Debug.
        if (collider.body_kind == ColliderBodyKind::Static ||
            collider.body_kind == ColliderBodyKind::Area) {
          return;
        }
        syncEntityPose(*scene, entity_id);
      });
    }
    if (!play_host || paused) {
      continue;
    }
    binding.accumulator += dt;
    const Fixed step_dt = Fixed::from_int(1) / Fixed::from_int(60);
    while (binding.accumulator >= kPhysicsDt) {
      binding.world->step(step_dt);
      binding.accumulator -= kPhysicsDt;
    }
  }
}

bool PhysicsManager::raycast(SceneInstance& scene, const Vec3& origin, const Vec3& direction,
                             float max_distance, uint32_t mask, bool collide_with_areas,
                             PhysicsSceneHit& out_hit) {
  PhysicsWorld* world = ensureWorld(scene);
  out_hit = {};
  if (world == nullptr) {
    return false;
  }
  PhysicsQueryHit kernel{};
  const bool ok =
      world->raycast(physicsVecFromFloat(origin), physicsVecFromFloat(direction),
                     fixedFromFloat(max_distance), mask, collide_with_areas, kernel);
  fillHit(scene, kernel, out_hit);
  return ok;
}

bool PhysicsManager::shapecast(SceneInstance& scene, PhysicsSweepShape sweep_shape,
                               const Vec3& origin, const Quat& rotation,
                               const Vec3& box_half_extents, float sphere_radius,
                               float capsule_radius, float capsule_half_height,
                               const Vec3& direction, float max_distance, uint32_t mask,
                               bool collide_with_areas, PhysicsSceneHit& out_hit) {
  PhysicsWorld* world = ensureWorld(scene);
  out_hit = {};
  if (world == nullptr) {
    return false;
  }
  PhysicsTransform pose{};
  pose.position = physicsVecFromFloat(origin);
  pose.rotation = FixedQuat(fixedFromFloat(rotation.x), fixedFromFloat(rotation.y),
                            fixedFromFloat(rotation.z), fixedFromFloat(rotation.w));
  PhysicsQueryHit kernel{};
  const bool ok = world->shapecast(
      sweep_shape, pose, physicsVecFromFloat(box_half_extents), fixedFromFloat(sphere_radius),
      fixedFromFloat(capsule_radius), fixedFromFloat(capsule_half_height),
      physicsVecFromFloat(direction), fixedFromFloat(max_distance), mask, collide_with_areas,
      kernel);
  fillHit(scene, kernel, out_hit);
  return ok;
}

bool PhysicsManager::moveAndSlide(SceneInstance& scene, EntityId entity_id,
                                  const Vec3& displacement) {
  CharacterControllerComponent* controller = scene.getCharacterController(entity_id);
  if (controller == nullptr) {
    return false;
  }
  PhysicsWorld* world = ensureWorld(scene);
  if (world == nullptr) {
    return false;
  }
  const Mat4 world_matrix = scene.getWorldMatrix(entity_id);
  const Quat rotation = rotationFromWorld(world_matrix);
  const Vec3 entity_pos = translationFromWorld(world_matrix);
  const Vec3 offset_world = rotation * controller->shape_offset;

  PhysicsCharacterMove move{};
  move.pose.position = physicsVecFromFloat(entity_pos + offset_world);
  move.pose.rotation = FixedQuat(fixedFromFloat(rotation.x), fixedFromFloat(rotation.y),
                                 fixedFromFloat(rotation.z), fixedFromFloat(rotation.w));
  move.displacement = physicsVecFromFloat(displacement);
  move.shape = controller->shape == CharacterControllerShapeKind::Sphere
                   ? PhysicsSweepShape::Sphere
                   : PhysicsSweepShape::Capsule;
  move.radius = fixedFromFloat(controller->radius);
  move.half_height = fixedFromFloat(characterControllerHalfHeight(*controller));
  move.snap_length = fixedFromFloat(controller->snap_length);
  move.skin = fixedFromFloat(controller->skin);
  move.mask = controller->mask;
  move.was_on_floor = controller->on_floor;
  const PhysicsCharacterResult result = Blunder::moveAndSlide(*world, move);
  controller->on_floor = result.on_floor;
  controller->on_wall = result.on_wall;
  controller->on_ceiling = result.on_ceiling;
  Entity* entity = scene.getEntity(entity_id);
  if (entity == nullptr) {
    return false;
  }
  const Vec3 world_pos = floatVecFromPhysics(result.pose.position) - offset_world;
  // CCT Unique pose follows entity local +Z; write world translation back as local
  // when the entity is unparented (DogWalk fixture). Parented: convert via parent world.
  Vec3 local = world_pos;
  const EntityId parent_id = entity->getParentId();
  if (isValid(parent_id)) {
    const Mat4 parent_world = scene.getWorldMatrix(parent_id);
    const Mat4 inv = glm::inverse(parent_world);
    local = Vec3(inv * Vec4(world_pos, 1.0f));
  }
  scene.setTransform(entity_id, local, entity->getRotation(), entity->getScale());
  syncChangedColliders(scene);
  syncEntityPose(scene, entity_id);
  return true;
}

}  // namespace Blunder
