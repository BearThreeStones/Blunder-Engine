#include "function/physics/physics_world.h"

#include "function/physics/physics_collision.h"
#include "function/physics/physics_shapecast_trace.h"
#include "core/debug/physics_frame_trace.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <utility>
#include <vector>

namespace Blunder {
namespace {

Fixed defaultGravityZ() {
  return -(Fixed::from_int(981) / Fixed::from_int(100));
}

Fixed absFixed(Fixed value) { return value.raw() < 0 ? -value : value; }

FixedVec3 cross(FixedVec3 a, FixedVec3 b) {
  return FixedVec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

FixedVec3 rotateVec(FixedQuat q, FixedVec3 v) {
  const FixedVec3 u(q.x, q.y, q.z);
  const Fixed s = q.w;
  const Fixed two = Fixed::from_int(2);
  return u * (two * dot(u, v)) + v * (s * s - dot(u, u)) + cross(u, v) * (two * s);
}

FixedVec3 capsuleWorldAxis(const PhysicsTransform& pose) {
  return rotateVec(pose.rotation, FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1)));
}

struct RigidBodyState {
  MotionType motion_type = MotionType::Dynamic;
  PhysicsTransform pose{};
  PhysicsTransform kinematic_target{};
  bool has_kinematic_target = false;
  FixedVec3 linear_velocity{};
  Fixed mass = Fixed::from_int(1);
  FixedVec3 accumulated_force{};
  FixedVec3 accumulated_impulse{};
  bool alive = false;
  uint32_t generation = 0;
  bool is_sleeping = false;
  uint32_t sleep_counter = 0;
  bool kinematic_moved = false;
  FixedVec3 kinematic_delta{};
};

struct ColliderState {
  RigidBodyHandle body{};
  ColliderShape shape = ColliderShape::Box;
  PhysicsMaterial material{};
  FixedVec3 box_half_extents{};
  Fixed sphere_radius = Fixed::zero();
  Fixed capsule_radius = Fixed::zero();
  Fixed capsule_half_height = Fixed::zero();
  Fixed cylinder_radius = Fixed::zero();
  Fixed cylinder_half_height = Fixed::zero();
  std::vector<PhysicsTriangle> triangles;
  TriangleBvh bvh;
  FixedAabb world_aabb{};
  bool has_world_aabb = false;
  uint32_t layer = kDefaultColliderLayer;
  uint32_t mask = kDefaultColliderMask;
  bool query_only = false;
  uint64_t user_data = 0;
  bool alive = false;
  uint32_t generation = 0;
};

struct ContactConstraint {
  uint32_t body_a = UINT32_MAX;
  uint32_t body_b = UINT32_MAX;
  FixedVec3 normal{};
  Fixed penetration = Fixed::zero();
  Fixed friction = Fixed::zero();
  Fixed restitution = Fixed::zero();
};

constexpr int kSolverIterations = 10;
constexpr uint32_t kSleepFrames = 20;
constexpr int kSleepVelocityThresholdRaw = Fixed::kOne / 5;  // 0.2 m/s

RigidBodyState* findBody(std::vector<RigidBodyState>& bodies, RigidBodyHandle handle) {
  if (!handle.isValid() || handle.index >= bodies.size()) {
    return nullptr;
  }
  RigidBodyState& body = bodies[handle.index];
  if (!body.alive || body.generation != handle.generation) {
    return nullptr;
  }
  return &body;
}

const RigidBodyState* findBody(const std::vector<RigidBodyState>& bodies, RigidBodyHandle handle) {
  if (!handle.isValid() || handle.index >= bodies.size()) {
    return nullptr;
  }
  const RigidBodyState& body = bodies[handle.index];
  if (!body.alive || body.generation != handle.generation) {
    return nullptr;
  }
  return &body;
}

ColliderState* findCollider(std::vector<ColliderState>& colliders, ColliderHandle handle) {
  if (!handle.isValid() || handle.index >= colliders.size()) {
    return nullptr;
  }
  ColliderState& collider = colliders[handle.index];
  if (!collider.alive || collider.generation != handle.generation) {
    return nullptr;
  }
  return &collider;
}

const ColliderState* findCollider(const std::vector<ColliderState>& colliders, ColliderHandle handle) {
  if (!handle.isValid() || handle.index >= colliders.size()) {
    return nullptr;
  }
  const ColliderState& collider = colliders[handle.index];
  if (!collider.alive || collider.generation != handle.generation) {
    return nullptr;
  }
  return &collider;
}

ColliderHandle insertCollider(std::vector<ColliderState>& colliders, ColliderState collider) {
  collider.alive = true;
  if (colliders.size() < colliders.capacity()) {
    for (uint32_t i = 0; i < colliders.size(); ++i) {
      if (!colliders[i].alive) {
        collider.generation = colliders[i].generation + 1;
        colliders[i] = std::move(collider);
        return ColliderHandle{i, colliders[i].generation};
      }
    }
  }
  const uint32_t index = static_cast<uint32_t>(colliders.size());
  colliders.push_back(std::move(collider));
  return ColliderHandle{index, colliders[index].generation};
}

ColliderWorldShape buildWorldShape(const RigidBodyState& body, const ColliderState& collider) {
  ColliderWorldShape shape{};
  shape.shape = collider.shape;
  shape.pose = body.pose;
  shape.box_half_extents = collider.box_half_extents;
  shape.sphere_radius = collider.sphere_radius;
  shape.capsule_radius = collider.capsule_radius;
  shape.capsule_half_height = collider.capsule_half_height;
  shape.cylinder_radius = collider.cylinder_radius;
  shape.cylinder_half_height = collider.cylinder_half_height;
  if (!collider.triangles.empty()) {
    shape.triangles = collider.triangles.data();
    shape.triangle_count = static_cast<uint32_t>(collider.triangles.size());
    shape.bvh = &collider.bvh;
  }
  return shape;
}

void updateColliderWorldAabb(const std::vector<RigidBodyState>& bodies, ColliderState& collider) {
  if (!collider.alive) {
    collider.has_world_aabb = false;
    return;
  }
  const RigidBodyState* body = findBody(bodies, collider.body);
  if (body == nullptr) {
    collider.has_world_aabb = false;
    return;
  }
  collider.world_aabb = shapeWorldAabb(buildWorldShape(*body, collider));
  collider.has_world_aabb = true;
}

void refreshNonStaticColliderAabbs(const std::vector<RigidBodyState>& bodies,
                                   std::vector<ColliderState>& colliders) {
  for (ColliderState& collider : colliders) {
    if (!collider.alive) {
      continue;
    }
    const RigidBodyState* body = findBody(bodies, collider.body);
    if (body == nullptr || body->motion_type == MotionType::Static) {
      continue;
    }
    collider.world_aabb = shapeWorldAabb(buildWorldShape(*body, collider));
    collider.has_world_aabb = true;
  }
}

bool shouldSkipPair(const RigidBodyState& a, const RigidBodyState& b) {
  if (a.motion_type == MotionType::Static && b.motion_type == MotionType::Static) {
    return true;
  }
  if (a.motion_type == MotionType::Dynamic && a.is_sleeping && b.motion_type == MotionType::Dynamic && b.is_sleeping) {
    return true;
  }
  return false;
}

Fixed getInvMass(const RigidBodyState& body, bool allow_sleeping = false) {
  if (body.motion_type != MotionType::Dynamic) {
    return Fixed::zero();
  }
  if (body.is_sleeping && !allow_sleeping) {
    return Fixed::zero();
  }
  if (body.mass.raw() == 0) {
    return Fixed::zero();
  }
  return Fixed::from_int(1) / body.mass;
}

void wakeBody(RigidBodyState& body) {
  if (body.motion_type != MotionType::Dynamic) {
    return;
  }
  body.is_sleeping = false;
  body.sleep_counter = 0;
}

void detectContacts(const std::vector<RigidBodyState>& bodies, const std::vector<ColliderState>& colliders,
                    std::vector<ContactConstraint>& out_contacts) {
  out_contacts.clear();

  std::vector<uint32_t> non_static_indices;
  std::vector<uint8_t> is_non_static(colliders.size(), 0u);
  for (uint32_t i = 0; i < colliders.size(); ++i) {
    const ColliderState& collider = colliders[i];
    if (!collider.alive || collider.query_only) {
      continue;
    }
    const RigidBodyState* body = findBody(bodies, collider.body);
    if (body != nullptr && body->motion_type != MotionType::Static) {
      non_static_indices.push_back(i);
      is_non_static[i] = 1u;
    }
  }
  if (non_static_indices.empty()) {
    return;
  }

  auto testPair = [&](uint32_t i, uint32_t j) {
    const ColliderState& collider_a = colliders[i];
    const ColliderState& collider_b = colliders[j];
    if (!collider_b.alive || collider_b.query_only) {
      return;
    }
    if (collider_a.body == collider_b.body) {
      return;
    }
    if ((collider_a.layer & collider_b.mask) == 0 || (collider_b.layer & collider_a.mask) == 0) {
      return;
    }
    if (collider_a.has_world_aabb && collider_b.has_world_aabb &&
        !aabbOverlaps(collider_a.world_aabb, collider_b.world_aabb)) {
      return;
    }

    const RigidBodyState* body_a = findBody(bodies, collider_a.body);
    const RigidBodyState* body_b = findBody(bodies, collider_b.body);
    if (body_a == nullptr || body_b == nullptr) {
      return;
    }
    if (shouldSkipPair(*body_a, *body_b)) {
      return;
    }

    const ColliderWorldShape shape_a = buildWorldShape(*body_a, collider_a);
    const ColliderWorldShape shape_b = buildWorldShape(*body_b, collider_b);
    const ContactManifold manifold = collide(shape_a, shape_b);
    if (!manifold.valid) {
      return;
    }

    ContactConstraint contact{};
    contact.body_a = collider_a.body.index;
    contact.body_b = collider_b.body.index;
    contact.normal = manifold.normal;
    contact.penetration = manifold.penetration;
    contact.friction = collider_a.material.friction;
    if (collider_b.material.friction.raw() > contact.friction.raw()) {
      contact.friction = collider_b.material.friction;
    }
    contact.restitution = collider_a.material.restitution;
    if (collider_b.material.restitution.raw() > contact.restitution.raw()) {
      contact.restitution = collider_b.material.restitution;
    }
    out_contacts.push_back(contact);
  };

  for (uint32_t i = 0; i < colliders.size(); ++i) {
    if (!colliders[i].alive || colliders[i].query_only) {
      continue;
    }
    if (is_non_static[i]) {
      for (uint32_t j = i + 1; j < colliders.size(); ++j) {
        testPair(i, j);
      }
    } else {
      auto it = std::upper_bound(non_static_indices.begin(), non_static_indices.end(), i);
      for (; it != non_static_indices.end(); ++it) {
        testPair(i, *it);
      }
    }
  }
}

void wakeDynamicsNearKinematic(std::vector<RigidBodyState>& bodies, const std::vector<ContactConstraint>& contacts) {
  for (const ContactConstraint& contact : contacts) {
    RigidBodyState& body_a = bodies[contact.body_a];
    RigidBodyState& body_b = bodies[contact.body_b];
    if (body_a.motion_type == MotionType::Kinematic && body_a.kinematic_moved &&
        body_b.motion_type == MotionType::Dynamic) {
      wakeBody(body_b);
    }
    if (body_b.motion_type == MotionType::Kinematic && body_b.kinematic_moved &&
        body_a.motion_type == MotionType::Dynamic) {
      wakeBody(body_a);
    }
  }
}

void carryDynamicsOnKinematic(std::vector<RigidBodyState>& bodies,
                              const std::vector<ContactConstraint>& contacts, Fixed dt) {
  for (const ContactConstraint& contact : contacts) {
    RigidBodyState& body_a = bodies[contact.body_a];
    RigidBodyState& body_b = bodies[contact.body_b];

    if (body_a.motion_type == MotionType::Kinematic && body_a.kinematic_moved &&
        body_b.motion_type == MotionType::Dynamic) {
      wakeBody(body_b);
      body_b.pose.position = body_b.pose.position + body_a.kinematic_delta;
      body_b.linear_velocity = body_b.linear_velocity + body_a.kinematic_delta / dt;
    }
    if (body_b.motion_type == MotionType::Kinematic && body_b.kinematic_moved &&
        body_a.motion_type == MotionType::Dynamic) {
      wakeBody(body_a);
      body_a.pose.position = body_a.pose.position + body_b.kinematic_delta;
      body_a.linear_velocity = body_a.linear_velocity + body_b.kinematic_delta / dt;
    }
  }
}

bool shouldWakeDynamicFromContact(const RigidBodyState& self, const RigidBodyState& other,
                                  const ContactConstraint& contact) {
  if (self.motion_type != MotionType::Dynamic) {
    return false;
  }
  if (other.motion_type == MotionType::Static || other.motion_type == MotionType::Kinematic) {
    return false;
  }

  const FixedVec3 relative_velocity = other.linear_velocity - self.linear_velocity;
  const Fixed normal_velocity = dot(relative_velocity, contact.normal);
  const Fixed wake_threshold = Fixed::from_raw(kSleepVelocityThresholdRaw);
  if (normal_velocity.raw() < -wake_threshold.raw()) {
    return true;
  }

  if (self.is_sleeping) {
    const Fixed other_speed_sq = dot(other.linear_velocity, other.linear_velocity);
    if (other_speed_sq.raw() > wake_threshold.raw() * wake_threshold.raw()) {
      return true;
    }
  }
  return false;
}

void wakeContactParticipants(std::vector<RigidBodyState>& bodies,
                             const std::vector<ContactConstraint>& contacts) {
  for (const ContactConstraint& contact : contacts) {
    RigidBodyState& body_a = bodies[contact.body_a];
    RigidBodyState& body_b = bodies[contact.body_b];
    if (shouldWakeDynamicFromContact(body_a, body_b, contact)) {
      wakeBody(body_a);
    }
    if (shouldWakeDynamicFromContact(body_b, body_a, contact)) {
      wakeBody(body_b);
    }
  }
}

void solveContacts(std::vector<RigidBodyState>& bodies, const std::vector<ContactConstraint>& contacts, Fixed dt) {
  const Fixed slop = Fixed::from_int(1) / Fixed::from_int(100);
  const Fixed percent = Fixed::from_int(2) / Fixed::from_int(10);

  wakeContactParticipants(bodies, contacts);
  wakeDynamicsNearKinematic(bodies, contacts);

  for (int iteration = 0; iteration < kSolverIterations; ++iteration) {
    for (const ContactConstraint& contact : contacts) {
      RigidBodyState& body_a = bodies[contact.body_a];
      RigidBodyState& body_b = bodies[contact.body_b];

      const Fixed inv_mass_a = getInvMass(body_a);
      const Fixed inv_mass_b = getInvMass(body_b);
      const Fixed total_inv_mass = inv_mass_a + inv_mass_b;

      if (contact.penetration.raw() > slop.raw() && total_inv_mass.raw() > 0) {
        const Fixed correction_mag =
            (contact.penetration - slop) * percent / total_inv_mass;
        const FixedVec3 correction = contact.normal * correction_mag;
        if (inv_mass_a.raw() > 0) {
          body_a.pose.position = body_a.pose.position - correction * inv_mass_a;
        }
        if (inv_mass_b.raw() > 0) {
          body_b.pose.position = body_b.pose.position + correction * inv_mass_b;
        }
      }

      FixedVec3 relative_velocity = body_b.linear_velocity - body_a.linear_velocity;
      const Fixed normal_velocity = dot(relative_velocity, contact.normal);
      if (normal_velocity.raw() < 0 && total_inv_mass.raw() > 0) {
        const Fixed impulse_scalar =
            -(Fixed::from_int(1) + contact.restitution) * normal_velocity / total_inv_mass;
        const FixedVec3 impulse = contact.normal * impulse_scalar;
        if (inv_mass_a.raw() > 0) {
          body_a.linear_velocity = body_a.linear_velocity - impulse * inv_mass_a;
        }
        if (inv_mass_b.raw() > 0) {
          body_b.linear_velocity = body_b.linear_velocity + impulse * inv_mass_b;
        }

        relative_velocity = body_b.linear_velocity - body_a.linear_velocity;
        const Fixed tangent_velocity = dot(relative_velocity, contact.normal);
        FixedVec3 tangent = relative_velocity - contact.normal * tangent_velocity;
        const Fixed tangent_len_sq = dot(tangent, tangent);
        if (tangent_len_sq.raw() > 0 && contact.friction.raw() > 0) {
          const Fixed tangent_len = sqrt(tangent_len_sq);
          const FixedVec3 tangent_dir = tangent / tangent_len;
          Fixed friction_impulse = -dot(relative_velocity, tangent_dir) / total_inv_mass;
          const Fixed max_friction = absFixed(impulse_scalar) * contact.friction;
          if (absFixed(friction_impulse).raw() > max_friction.raw()) {
            friction_impulse = friction_impulse.raw() > 0 ? max_friction : -max_friction;
          }
          const FixedVec3 friction_vec = tangent_dir * friction_impulse;
          if (inv_mass_a.raw() > 0) {
            body_a.linear_velocity = body_a.linear_velocity - friction_vec * inv_mass_a;
          }
          if (inv_mass_b.raw() > 0) {
            body_b.linear_velocity = body_b.linear_velocity + friction_vec * inv_mass_b;
          }
        }
      }

    }
  }

  (void)dt;
}

void updateSleep(std::vector<RigidBodyState>& bodies) {
  for (RigidBodyState& body : bodies) {
    if (!body.alive || body.motion_type != MotionType::Dynamic) {
      continue;
    }

    const Fixed speed_sq = dot(body.linear_velocity, body.linear_velocity);
    const Fixed threshold = Fixed::from_raw(kSleepVelocityThresholdRaw);
    if (speed_sq.raw() <= threshold.raw() * threshold.raw()) {
      ++body.sleep_counter;
      if (body.sleep_counter >= kSleepFrames) {
        body.is_sleeping = true;
        body.linear_velocity = FixedVec3{};
      }
    } else {
      body.sleep_counter = 0;
      body.is_sleeping = false;
    }
  }
}

}  // namespace

struct PhysicsWorld::Impl {
  FixedVec3 gravity = FixedVec3(Fixed::zero(), Fixed::zero(), defaultGravityZ());
  std::vector<RigidBodyState> bodies;
  std::vector<ColliderState> colliders;
  std::vector<ContactConstraint> contacts;
  std::vector<ContactConstraint> pre_kinematic_contacts;
};

PhysicsWorld* PhysicsWorld::create() {
  auto* world = new PhysicsWorld();
  world->m_impl = new Impl();
  return world;
}

void PhysicsWorld::destroy() {
  delete m_impl;
  m_impl = nullptr;
  delete this;
}

void PhysicsWorld::setGravity(FixedVec3 gravity) { m_impl->gravity = gravity; }

FixedVec3 PhysicsWorld::getGravity() const { return m_impl->gravity; }

RigidBodyHandle PhysicsWorld::createRigidBody(MotionType motion_type, PhysicsTransform pose, Fixed mass) {
  RigidBodyState body{};
  body.motion_type = motion_type;
  body.pose = pose;
  body.mass = motion_type == MotionType::Static ? Fixed::zero() : mass;
  body.alive = true;

  if (m_impl->bodies.size() < m_impl->bodies.capacity()) {
    for (uint32_t i = 0; i < m_impl->bodies.size(); ++i) {
      if (!m_impl->bodies[i].alive) {
        body.generation = m_impl->bodies[i].generation + 1;
        m_impl->bodies[i] = body;
        return RigidBodyHandle{i, body.generation};
      }
    }
  }

  const uint32_t index = static_cast<uint32_t>(m_impl->bodies.size());
  m_impl->bodies.push_back(body);
  return RigidBodyHandle{index, body.generation};
}

void PhysicsWorld::destroyRigidBody(RigidBodyHandle body_handle) {
  RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  if (body == nullptr) {
    return;
  }

  for (ColliderState& collider : m_impl->colliders) {
    if (collider.alive && collider.body == body_handle) {
      collider.alive = false;
      ++collider.generation;
    }
  }

  body->alive = false;
  ++body->generation;
}

PhysicsTransform PhysicsWorld::getPose(RigidBodyHandle body_handle) const {
  const RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  return body->pose;
}

void PhysicsWorld::setPose(RigidBodyHandle body_handle, PhysicsTransform pose) {
  RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  body->pose = pose;
  wakeBody(*body);
  for (ColliderState& collider : m_impl->colliders) {
    if (collider.alive && collider.body == body_handle) {
      updateColliderWorldAabb(m_impl->bodies, collider);
    }
  }
}

FixedVec3 PhysicsWorld::getLinearVelocity(RigidBodyHandle body_handle) const {
  const RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  return body->linear_velocity;
}

Fixed PhysicsWorld::getMass(RigidBodyHandle body_handle) const {
  const RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  return body->mass;
}

void PhysicsWorld::applyForce(RigidBodyHandle body_handle, FixedVec3 force) {
  RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  if (body->motion_type != MotionType::Dynamic) {
    return;
  }
  wakeBody(*body);
  body->accumulated_force = body->accumulated_force + force;
}

void PhysicsWorld::applyImpulse(RigidBodyHandle body_handle, FixedVec3 impulse) {
  RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  if (body->motion_type != MotionType::Dynamic) {
    return;
  }
  wakeBody(*body);
  body->accumulated_impulse = body->accumulated_impulse + impulse;
}

void PhysicsWorld::clearForces(RigidBodyHandle body_handle) {
  RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  body->accumulated_force = FixedVec3{};
  body->accumulated_impulse = FixedVec3{};
}

void PhysicsWorld::setKinematicTarget(RigidBodyHandle body_handle, PhysicsTransform target) {
  RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  assert(body->motion_type == MotionType::Kinematic);
  body->kinematic_target = target;
  body->has_kinematic_target = true;
}

ColliderHandle PhysicsWorld::attachBoxCollider(RigidBodyHandle body_handle, FixedVec3 half_extents,
                                               PhysicsMaterial material) {
  assert(findBody(m_impl->bodies, body_handle) != nullptr);

  ColliderState collider{};
  collider.body = body_handle;
  collider.shape = ColliderShape::Box;
  collider.material = material;
  collider.box_half_extents = half_extents;
  collider.alive = true;
  updateColliderWorldAabb(m_impl->bodies, collider);
  return insertCollider(m_impl->colliders, std::move(collider));
}

ColliderHandle PhysicsWorld::attachSphereCollider(RigidBodyHandle body_handle, Fixed radius,
                                                  PhysicsMaterial material) {
  assert(findBody(m_impl->bodies, body_handle) != nullptr);

  ColliderState collider{};
  collider.body = body_handle;
  collider.shape = ColliderShape::Sphere;
  collider.material = material;
  collider.sphere_radius = radius;
  collider.alive = true;
  updateColliderWorldAabb(m_impl->bodies, collider);
  return insertCollider(m_impl->colliders, std::move(collider));
}

ColliderHandle PhysicsWorld::attachCapsuleCollider(RigidBodyHandle body_handle, Fixed radius, Fixed half_height,
                                                   PhysicsMaterial material) {
  assert(findBody(m_impl->bodies, body_handle) != nullptr);

  ColliderState collider{};
  collider.body = body_handle;
  collider.shape = ColliderShape::Capsule;
  collider.material = material;
  collider.capsule_radius = radius;
  collider.capsule_half_height = half_height;
  collider.alive = true;
  updateColliderWorldAabb(m_impl->bodies, collider);
  return insertCollider(m_impl->colliders, std::move(collider));
}

ColliderHandle PhysicsWorld::attachCylinderCollider(RigidBodyHandle body_handle, Fixed radius, Fixed half_height,
                                                    PhysicsMaterial material) {
  assert(findBody(m_impl->bodies, body_handle) != nullptr);

  ColliderState collider{};
  collider.body = body_handle;
  collider.shape = ColliderShape::Cylinder;
  collider.material = material;
  collider.cylinder_radius = radius;
  collider.cylinder_half_height = half_height;
  collider.alive = true;
  updateColliderWorldAabb(m_impl->bodies, collider);
  return insertCollider(m_impl->colliders, std::move(collider));
}

ColliderHandle PhysicsWorld::attachTriangleMeshCollider(RigidBodyHandle body_handle,
                                                        const PhysicsTriangle* triangles,
                                                        uint32_t triangle_count, PhysicsMaterial material) {
  const RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  if (body == nullptr || body->motion_type != MotionType::Static) {
    return ColliderHandle{};
  }
  if (triangles == nullptr || triangle_count == 0) {
    return ColliderHandle{};
  }

  ColliderState collider{};
  collider.body = body_handle;
  collider.shape = ColliderShape::TriangleMesh;
  collider.material = material;
  collider.triangles.assign(triangles, triangles + triangle_count);
  buildTriangleBvh(collider.triangles.data(), static_cast<uint32_t>(collider.triangles.size()),
                   collider.bvh);
  collider.alive = true;
  updateColliderWorldAabb(m_impl->bodies, collider);
  return insertCollider(m_impl->colliders, std::move(collider));
}

void PhysicsWorld::updateBoxCollider(ColliderHandle collider_handle, FixedVec3 half_extents) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider == nullptr || collider->shape != ColliderShape::Box) {
    return;
  }
  collider->box_half_extents = half_extents;
  updateColliderWorldAabb(m_impl->bodies, *collider);
}

void PhysicsWorld::updateSphereCollider(ColliderHandle collider_handle, Fixed radius) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider == nullptr || collider->shape != ColliderShape::Sphere) {
    return;
  }
  collider->sphere_radius = radius;
  updateColliderWorldAabb(m_impl->bodies, *collider);
}

void PhysicsWorld::updateCapsuleCollider(ColliderHandle collider_handle, Fixed radius,
                                         Fixed half_height) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider == nullptr || collider->shape != ColliderShape::Capsule) {
    return;
  }
  collider->capsule_radius = radius;
  collider->capsule_half_height = half_height;
  updateColliderWorldAabb(m_impl->bodies, *collider);
}

void PhysicsWorld::updateTriangleMeshCollider(ColliderHandle collider_handle,
                                              const PhysicsTriangle* triangles,
                                              uint32_t triangle_count) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider == nullptr || collider->shape != ColliderShape::TriangleMesh ||
      triangles == nullptr || triangle_count == 0) {
    return;
  }
  collider->triangles.assign(triangles, triangles + triangle_count);
  buildTriangleBvh(collider->triangles.data(), static_cast<uint32_t>(collider->triangles.size()),
                   collider->bvh);
  updateColliderWorldAabb(m_impl->bodies, *collider);
}

void PhysicsWorld::destroyCollider(ColliderHandle collider_handle) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider == nullptr) {
    return;
  }
  collider->alive = false;
  ++collider->generation;
}

PhysicsMaterial PhysicsWorld::getColliderMaterial(ColliderHandle collider_handle) const {
  const ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  assert(collider != nullptr);
  return collider->material;
}

ColliderShape PhysicsWorld::getColliderShape(ColliderHandle collider_handle) const {
  const ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  assert(collider != nullptr);
  return collider->shape;
}

bool PhysicsWorld::isColliderValid(ColliderHandle collider_handle) const {
  return findCollider(m_impl->colliders, collider_handle) != nullptr;
}

bool PhysicsWorld::isBodySleeping(RigidBodyHandle body_handle) const {
  const RigidBodyState* body = findBody(m_impl->bodies, body_handle);
  assert(body != nullptr);
  return body->is_sleeping;
}

void PhysicsWorld::setColliderLayer(ColliderHandle collider_handle, uint32_t layer) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider != nullptr) {
    collider->layer = layer;
  }
}

void PhysicsWorld::setColliderMask(ColliderHandle collider_handle, uint32_t mask) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider != nullptr) {
    collider->mask = mask;
  }
}

void PhysicsWorld::setColliderQueryOnly(ColliderHandle collider_handle, bool query_only) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider != nullptr) {
    collider->query_only = query_only;
  }
}

void PhysicsWorld::setColliderUserData(ColliderHandle collider_handle, uint64_t user_data) {
  ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  if (collider != nullptr) {
    collider->user_data = user_data;
  }
}

uint32_t PhysicsWorld::getColliderLayer(ColliderHandle collider_handle) const {
  const ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  assert(collider != nullptr);
  return collider->layer;
}

uint32_t PhysicsWorld::getColliderMask(ColliderHandle collider_handle) const {
  const ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  assert(collider != nullptr);
  return collider->mask;
}

bool PhysicsWorld::isColliderQueryOnly(ColliderHandle collider_handle) const {
  const ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  assert(collider != nullptr);
  return collider->query_only;
}

uint64_t PhysicsWorld::getColliderUserData(ColliderHandle collider_handle) const {
  const ColliderState* collider = findCollider(m_impl->colliders, collider_handle);
  assert(collider != nullptr);
  return collider->user_data;
}

bool queryCandidate(const ColliderState& collider, uint32_t mask, bool collide_with_areas) {
  if (!collider.alive) {
    return false;
  }
  if ((collider.layer & mask) == 0) {
    return false;
  }
  if (collider.query_only && !collide_with_areas) {
    return false;
  }
  return true;
}

void fillHit(const ColliderState& collider, ColliderHandle handle, Fixed distance, FixedVec3 point,
             FixedVec3 normal, PhysicsQueryHit& out_hit) {
  out_hit.hit = true;
  out_hit.distance = distance;
  out_hit.point = point;
  out_hit.normal = normal;
  out_hit.collider = handle;
  out_hit.body = collider.body;
  out_hit.user_data = collider.user_data;
  out_hit.is_area = collider.query_only;
}

bool PhysicsWorld::raycast(FixedVec3 origin, FixedVec3 direction, Fixed max_distance, uint32_t mask,
                           bool collide_with_areas, PhysicsQueryHit& out_hit) const {
  out_hit = {};
  PhysicsQueryHit best{};
  const Fixed dir_len_sq = dot(direction, direction);
  FixedAabb ray_bounds{};
  bool have_ray_bounds = false;
  if (dir_len_sq.raw() != 0 && max_distance.raw() > 0) {
    const FixedVec3 dir = direction / sqrt(dir_len_sq);
    const FixedVec3 end = origin + dir * max_distance;
    ray_bounds = aabbUnion(FixedAabb{origin, origin}, FixedAabb{end, end});
    have_ray_bounds = true;
  }
  for (uint32_t i = 0; i < m_impl->colliders.size(); ++i) {
    const ColliderState& collider = m_impl->colliders[i];
    if (!queryCandidate(collider, mask, collide_with_areas)) {
      continue;
    }
    if (have_ray_bounds && collider.has_world_aabb &&
        !aabbOverlaps(ray_bounds, collider.world_aabb)) {
      continue;
    }
    const RigidBodyState* body = findBody(m_impl->bodies, collider.body);
    if (body == nullptr) {
      continue;
    }
    const ColliderWorldShape shape = buildWorldShape(*body, collider);
    Fixed t = Fixed::zero();
    FixedVec3 point{};
    FixedVec3 normal{};
    if (!raycastShape(shape, origin, direction, max_distance, t, point, normal)) {
      continue;
    }
    if (!best.hit || t.raw() < best.distance.raw()) {
      fillHit(collider, ColliderHandle{i, collider.generation}, t, point, normal, best);
    }
  }
  out_hit = best;
  return out_hit.hit;
}

bool PhysicsWorld::shapecast(PhysicsSweepShape sweep_shape, PhysicsTransform pose, FixedVec3 box_half_extents,
                             Fixed sphere_radius, Fixed capsule_radius, Fixed capsule_half_height,
                             FixedVec3 direction, Fixed max_distance, uint32_t mask, bool collide_with_areas,
                             PhysicsQueryHit& out_hit) const {
  PhysicsFrameSample sample(&PhysicsFrameTrace::shapecast_ms, &PhysicsFrameTrace::shapecasts);
  out_hit = {};
  ShapecastTrace::ShapecastScope shapecast_scope;
  const auto shapecast_t0 = std::chrono::steady_clock::now();
  auto finish_cast = [&](bool hit, int colliders, int trimesh, int collider_tris,
                         int inflated_calls, int collide_fallback, int max_mesh_tris) {
    const double ms = std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - shapecast_t0)
                          .count();
    int shape = 0;
    if (sweep_shape == PhysicsSweepShape::Sphere) {
      shape = 1;
    } else if (sweep_shape == PhysicsSweepShape::Capsule) {
      shape = 2;
    } else if (sweep_shape == PhysicsSweepShape::Box) {
      shape = 3;
    }
    ShapecastTrace::recordCast(shape, hit, ms, colliders, trimesh, collider_tris,
                               inflated_calls, collide_fallback, max_mesh_tris);
  };
  if (sweep_shape == PhysicsSweepShape::TriangleMesh || sweep_shape == PhysicsSweepShape::Ray) {
    finish_cast(false, 0, 0, 0, 0, 0, 0);
    return false;
  }
  const Fixed dir_len_sq = dot(direction, direction);
  if (dir_len_sq.raw() == 0 || max_distance.raw() <= 0) {
    finish_cast(false, 0, 0, 0, 0, 0, 0);
    return false;
  }
  const FixedVec3 dir = direction / sqrt(dir_len_sq);

  ColliderWorldShape query{};
  query.pose = pose;
  if (sweep_shape == PhysicsSweepShape::Box) {
    query.shape = ColliderShape::Box;
    query.box_half_extents = box_half_extents;
  } else if (sweep_shape == PhysicsSweepShape::Sphere) {
    query.shape = ColliderShape::Sphere;
    query.sphere_radius = sphere_radius;
  } else {
    query.shape = ColliderShape::Capsule;
    query.capsule_radius = capsule_radius;
    query.capsule_half_height = capsule_half_height;
  }

  PhysicsQueryHit best{};
  int colliders_tested = 0;
  int trimesh_tested = 0;
  int collider_tris = 0;
  int inflated_calls = 0;
  int collide_fallback = 0;
  int max_mesh_tris = 0;
  const FixedAabb query_start = shapeWorldAabb(query);
  ColliderWorldShape query_end = query;
  query_end.pose.position = pose.position + dir * max_distance;
  const FixedAabb query_bounds = aabbUnion(query_start, shapeWorldAabb(query_end));
  for (uint32_t i = 0; i < m_impl->colliders.size(); ++i) {
    const ColliderState& collider = m_impl->colliders[i];
    if (!queryCandidate(collider, mask, collide_with_areas)) {
      continue;
    }
    if (collider.has_world_aabb &&
        !aabbOverlaps(query_bounds, collider.world_aabb)) {
      continue;
    }
    const RigidBodyState* body = findBody(m_impl->bodies, collider.body);
    if (body == nullptr) {
      continue;
    }
    ++colliders_tested;
    const ColliderWorldShape world_shape = buildWorldShape(*body, collider);
    if (world_shape.shape == ColliderShape::TriangleMesh) {
      if (!aabbOverlaps(query_bounds, shapeWorldAabb(world_shape))) {
        continue;
      }
      ++trimesh_tested;
      const int mesh_tris = static_cast<int>(world_shape.triangle_count);
      collider_tris += mesh_tris;
      if (mesh_tris > max_mesh_tris) {
        max_mesh_tris = mesh_tris;
      }
    }

    Fixed t = Fixed::zero();
    FixedVec3 point{};
    FixedVec3 normal{};
    bool hit = false;
    bool swept_mesh = false;
    bool escaping_overlap = false;

    if (world_shape.shape == ColliderShape::TriangleMesh &&
        sweep_shape == PhysicsSweepShape::Capsule) {
      hit = raycastInflatedTriangleMeshCapsule(world_shape, pose, capsule_radius,
                                               capsule_half_height, dir, max_distance, t, point,
                                               normal);
      ++inflated_calls;
      swept_mesh = true;
    } else if (world_shape.shape == ColliderShape::TriangleMesh &&
               sweep_shape == PhysicsSweepShape::Sphere) {
      hit = raycastInflatedTriangleMesh(world_shape, pose.position, dir, max_distance,
                                        sphere_radius, t, point, normal);
      ++inflated_calls;
      swept_mesh = true;
    } else if (world_shape.shape != ColliderShape::TriangleMesh) {
      Fixed inflated = sphere_radius;
      if (sweep_shape == PhysicsSweepShape::Box) {
        inflated = box_half_extents.x;
        if (box_half_extents.y.raw() > inflated.raw()) {
          inflated = box_half_extents.y;
        }
        if (box_half_extents.z.raw() > inflated.raw()) {
          inflated = box_half_extents.z;
        }
      } else if (sweep_shape == PhysicsSweepShape::Capsule) {
        inflated = capsule_radius;
      }

      ColliderWorldShape expanded = world_shape;
      if (sweep_shape == PhysicsSweepShape::Capsule) {
        const FixedVec3 axis = capsuleWorldAxis(pose);
        if (expanded.shape == ColliderShape::Sphere) {
          expanded.shape = ColliderShape::Capsule;
          expanded.capsule_radius = expanded.sphere_radius + capsule_radius;
          expanded.capsule_half_height = capsule_half_height;
          expanded.pose.rotation = pose.rotation;
        } else if (expanded.shape == ColliderShape::Capsule) {
          expanded.capsule_radius = expanded.capsule_radius + capsule_radius;
          expanded.capsule_half_height = expanded.capsule_half_height + capsule_half_height;
        } else if (expanded.shape == ColliderShape::Cylinder) {
          expanded.cylinder_radius = expanded.cylinder_radius + capsule_radius;
          expanded.cylinder_half_height =
              expanded.cylinder_half_height + capsule_radius + absFixed(axis.z) * capsule_half_height;
        } else if (expanded.shape == ColliderShape::Box) {
          expanded.box_half_extents = FixedVec3(
              expanded.box_half_extents.x + inflated + absFixed(axis.x) * capsule_half_height,
              expanded.box_half_extents.y + inflated + absFixed(axis.y) * capsule_half_height,
              expanded.box_half_extents.z + inflated + absFixed(axis.z) * capsule_half_height);
        }
      } else if (expanded.shape == ColliderShape::Sphere) {
        expanded.sphere_radius = expanded.sphere_radius + inflated;
      } else if (expanded.shape == ColliderShape::Capsule) {
        expanded.capsule_radius = expanded.capsule_radius + inflated;
      } else if (expanded.shape == ColliderShape::Cylinder) {
        expanded.cylinder_radius = expanded.cylinder_radius + inflated;
        expanded.cylinder_half_height = expanded.cylinder_half_height + inflated;
      } else if (expanded.shape == ColliderShape::Box) {
        expanded.box_half_extents = FixedVec3(expanded.box_half_extents.x + inflated,
                                              expanded.box_half_extents.y + inflated,
                                              expanded.box_half_extents.z + inflated);
      }

      hit = raycastShapeSweep(expanded, pose.position, dir, max_distance, t, point, normal,
                              escaping_overlap);
    }
    if (!hit && !swept_mesh && !escaping_overlap) {
      ColliderWorldShape moved = query;
      moved.pose.position = pose.position + dir * max_distance;
      const ContactManifold manifold = collide(moved, world_shape);
      ++collide_fallback;
      if (manifold.valid) {
        const FixedVec3 fallback_normal = manifold.normal * Fixed::from_int(-1);
        // Only treat the endpoint overlap fallback as blocking when the sweep
        // actually moves into the contact normal; otherwise moveAndSlide gets
        // t = max_distance (< skin -> travel = 0) and slideAlong becomes a
        // no-op, freezing the character permanently against tilted primitives.
        constexpr int64_t kFallbackDotEpsilonRaw = int64_t{1} << 20;
        if (dot(dir, fallback_normal).raw() < -kFallbackDotEpsilonRaw) {
          t = max_distance;
          point = manifold.point_on_a;
          normal = fallback_normal;
          hit = true;
        }
      }
    }
    if (!hit) {
      continue;
    }
    if (!best.hit || t.raw() < best.distance.raw()) {
      fillHit(collider, ColliderHandle{i, collider.generation}, t, point, normal, best);
    }
  }
  out_hit = best;
  finish_cast(out_hit.hit, colliders_tested, trimesh_tested, collider_tris, inflated_calls,
              collide_fallback, max_mesh_tris);
  return out_hit.hit;
}

void PhysicsWorld::step(Fixed dt) {
  PhysicsFrameSample sample(&PhysicsFrameTrace::step_ms, &PhysicsFrameTrace::steps);
  for (RigidBodyState& body : m_impl->bodies) {
    if (!body.alive) {
      continue;
    }

    body.kinematic_moved = false;
    body.kinematic_delta = FixedVec3{};

    if (body.motion_type == MotionType::Static) {
      body.linear_velocity = FixedVec3{};
      continue;
    }

    if (body.motion_type != MotionType::Dynamic || body.is_sleeping) {
      continue;
    }

    FixedVec3 total_force = body.accumulated_force;
    if (body.mass.raw() != 0) {
      total_force = total_force + m_impl->gravity * body.mass;
    }

    const Fixed inv_mass = body.mass.raw() != 0 ? Fixed::from_int(1) / body.mass : Fixed::zero();
    const FixedVec3 acceleration = total_force * inv_mass;
    body.linear_velocity = body.linear_velocity + acceleration * dt;

    if (body.accumulated_impulse.x.raw() != 0 || body.accumulated_impulse.y.raw() != 0 ||
        body.accumulated_impulse.z.raw() != 0) {
      body.linear_velocity = body.linear_velocity + body.accumulated_impulse * inv_mass;
    }

    body.pose.position = body.pose.position + body.linear_velocity * dt;

    body.accumulated_force = FixedVec3{};
    body.accumulated_impulse = FixedVec3{};
  }

  refreshNonStaticColliderAabbs(m_impl->bodies, m_impl->colliders);
  detectContacts(m_impl->bodies, m_impl->colliders, m_impl->pre_kinematic_contacts);

  for (RigidBodyState& body : m_impl->bodies) {
    if (!body.alive || body.motion_type != MotionType::Kinematic) {
      continue;
    }

    if (body.has_kinematic_target) {
      const FixedVec3 delta_position = body.kinematic_target.position - body.pose.position;
      body.linear_velocity = delta_position / dt;
      body.pose = body.kinematic_target;
      body.has_kinematic_target = false;
      body.kinematic_delta = delta_position;
      body.kinematic_moved =
          delta_position.x.raw() != 0 || delta_position.y.raw() != 0 || delta_position.z.raw() != 0;
    }
  }

  carryDynamicsOnKinematic(m_impl->bodies, m_impl->pre_kinematic_contacts, dt);
  refreshNonStaticColliderAabbs(m_impl->bodies, m_impl->colliders);
  detectContacts(m_impl->bodies, m_impl->colliders, m_impl->contacts);
  solveContacts(m_impl->bodies, m_impl->contacts, dt);
  refreshNonStaticColliderAabbs(m_impl->bodies, m_impl->colliders);
  updateSleep(m_impl->bodies);
}

}  // namespace Blunder
