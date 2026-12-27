#include "function/physics/physics_character.h"

#include "function/physics/physics_shapecast_trace.h"

namespace Blunder {
namespace {

FixedVec3 worldUp() { return FixedVec3(Fixed::zero(), Fixed::zero(), Fixed::from_int(1)); }

Fixed walkableDot() { return Fixed::from_int(7) / Fixed::from_int(10); }

FixedVec3 crossVec(FixedVec3 a, FixedVec3 b) {
  return FixedVec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

FixedVec3 slideAlong(FixedVec3 remaining, FixedVec3 normal) {
  const Fixed n = dot(remaining, normal);
  if (n.raw() >= 0) {
    return remaining;
  }
  return remaining - normal * n;
}

bool shapecastCharacter(const PhysicsWorld& world, const PhysicsCharacterMove& move,
                        PhysicsTransform pose, FixedVec3 dir, Fixed length,
                        PhysicsQueryHit& out_hit) {
  if (move.shape == PhysicsSweepShape::Sphere) {
    return world.shapecast(PhysicsSweepShape::Sphere, pose, FixedVec3{}, move.radius,
                           Fixed::zero(), Fixed::zero(), dir, length, move.mask, false,
                           out_hit);
  }
  return world.shapecast(PhysicsSweepShape::Capsule, pose, FixedVec3{}, Fixed::zero(),
                         move.radius, move.half_height, dir, length, move.mask, false,
                         out_hit);
}

}  // namespace

PhysicsCharacterResult moveAndSlide(const PhysicsWorld& world, const PhysicsCharacterMove& move) {
  PhysicsCharacterResult result{};
  result.pose = move.pose;

  FixedVec3 remaining = move.displacement;
  const Fixed remaining_len_sq_start = dot(remaining, remaining);
  if (remaining_len_sq_start.raw() == 0) {
    remaining = FixedVec3{};
    ShapecastTrace::recordIdleMove();
  }

  FixedVec3 prev_normal{};
  bool has_prev_normal = false;
  // Allow up to 8 iterations so sliding between two curved/tilted surfaces
  // (where successive hits on the same surface refine the normal slightly)
  // still gets an iteration to apply the free remaining vector.
  for (int iter = 0; iter < 8; ++iter) {
    const Fixed len_sq = dot(remaining, remaining);
    if (len_sq.raw() == 0) {
      break;
    }
    const Fixed length = sqrt(len_sq);
    const FixedVec3 dir = remaining / length;
    PhysicsQueryHit hit{};
    ShapecastTrace::setKind(ShapecastTrace::Kind::Move);
    const bool blocked = shapecastCharacter(world, move, result.pose, dir, length, hit);
    if (!blocked) {
      result.pose.position = result.pose.position + remaining;
      break;
    }

    Fixed travel = hit.distance - move.skin;
    if (travel.raw() < 0) {
      travel = Fixed::zero();
    }
    result.pose.position = result.pose.position + dir * travel;
    remaining = remaining - dir * travel;

    // Two distinct walls met with zero travel and sliding along the second
    // pushes back into the first: project onto their crease line so the
    // character slides out cleanly instead of ping-ponging between them.
    FixedVec3 slid = slideAlong(remaining, hit.normal);
    if (travel.raw() == 0 && has_prev_normal &&
        dot(slid, prev_normal).raw() < 0 &&
        dot(hit.normal, prev_normal).raw() < (Fixed::from_int(99) / Fixed::from_int(100)).raw()) {
      const FixedVec3 crease = crossVec(prev_normal, hit.normal);
      const Fixed crease_len_sq = dot(crease, crease);
      if (crease_len_sq.raw() > 0) {
        const FixedVec3 crease_dir = crease / sqrt(crease_len_sq);
        slid = crease_dir * dot(remaining, crease_dir);
      }
    }
    remaining = slid;
    prev_normal = hit.normal;
    has_prev_normal = true;

    const Fixed up_dot = dot(hit.normal, worldUp());
    if (up_dot.raw() >= walkableDot().raw()) {
      result.on_floor = true;
    } else if (up_dot.raw() <= -walkableDot().raw()) {
      result.on_ceiling = true;
    } else {
      result.on_wall = true;
    }
  }

  if (move.snap_length.raw() > 0) {
    if (remaining_len_sq_start.raw() == 0 && move.was_on_floor) {
      result.on_floor = true;
    } else {
      PhysicsQueryHit floor{};
      const FixedVec3 down(Fixed::zero(), Fixed::zero(), Fixed::from_int(-1));
      ShapecastTrace::setKind(ShapecastTrace::Kind::Snap);
      if (shapecastCharacter(world, move, result.pose, down, move.snap_length, floor)) {
        const Fixed up_dot = dot(floor.normal, worldUp());
        if (up_dot.raw() >= walkableDot().raw()) {
          Fixed travel = floor.distance - move.skin;
          if (travel.raw() < 0) {
            travel = Fixed::zero();
          }
          result.pose.position = result.pose.position + down * travel;
          result.on_floor = true;
        }
      }
    }
  }

  return result;
}

}  // namespace Blunder
