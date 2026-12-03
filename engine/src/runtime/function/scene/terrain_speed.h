#pragma once

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"

#include <cmath>
#include <cstdint>
#include <cstring>

namespace Blunder {

/// Godot TerrainDetector groups: Ice is checked before Snow.
enum class TerrainKind : uint8_t {
  None = 0,
  Snow = 1,
  Ice = 2,
};

/// Godot `player.gd` Chocomel / Pinda numbers. Do not invent another curve.
inline constexpr float kChocomelSpeed = 5.5f;
inline constexpr float kChocomelSpeedPulling = 3.0f;
inline constexpr float kChocomelSpeedPushing = 2.0f;
inline constexpr float kChocomelAccel = 4.8f;
inline constexpr float kChocomelAccelIce = 1.0f;
/// Full turn (signed angle at least this many radians) multiplies speed by 0.75.
inline constexpr float kChocomelTurnAngle = 1.2f;
inline constexpr float kChocomelTurnFull = 0.75f;
inline constexpr float kChocomelRotationStep = 1.5f;
inline constexpr float kChocomelRotationAccel = 15.0f;
/// Walk playback of 1 matches this many meters per second. Run and trot stay at 1.
inline constexpr float kChocomelWalkMatch = 0.85f;
/// MovementSpeedSlicer: 20 slices, run at slice >= 14 (0.70 of the cap = 3.85 at 5.5).
inline constexpr float kChocomelRunFactor = 14.0f / 20.0f;
inline constexpr float kChocomelTrotFactor = 5.0f / 20.0f;
inline constexpr float kChocomelMoveGate = 0.2f;
inline constexpr float kChocomelPushReach = 1.0f;
inline constexpr float kChocomelPushDot = 0.8f;
inline constexpr float kChocomelKidNotWalking = 2.1f;
inline constexpr float kPindaWalkGround = 3.0f;
inline constexpr float kPindaWalkSnow = 2.0f;
inline constexpr float kPindaWalkIce = 0.0f;
inline constexpr float kPindaPullCapGround = 4.0f;
inline constexpr float kPindaPullCapSnow = 1.5f;
inline constexpr float kPindaPullCapIce = 10.0f;
/// Godot terrain_detector.tscn: origin +3 up, target -5, areas only.
inline constexpr float kTerrainRayLift = 3.0f;
inline constexpr float kTerrainRayLength = 5.0f;
inline constexpr const char* kTerrainIceGroup = "TerrainIce";
inline constexpr const char* kTerrainSnowGroup = "TerrainSnow";

inline TerrainKind terrainKindFromGroupName(const char* name) {
  if (name == nullptr) {
    return TerrainKind::None;
  }
  if (std::strcmp(name, kTerrainIceGroup) == 0) {
    return TerrainKind::Ice;
  }
  if (std::strcmp(name, kTerrainSnowGroup) == 0) {
    return TerrainKind::Snow;
  }
  return TerrainKind::None;
}

inline TerrainKind terrainKindFromGroups(const eastl::vector<eastl::string>& groups) {
  bool snow = false;
  for (const eastl::string& group : groups) {
    if (group == kTerrainIceGroup) {
      return TerrainKind::Ice;
    }
    if (group == kTerrainSnowGroup) {
      snow = true;
    }
  }
  return snow ? TerrainKind::Snow : TerrainKind::None;
}

inline float pindaWalkSpeed(TerrainKind terrain) {
  switch (terrain) {
    case TerrainKind::Snow:
      return kPindaWalkSnow;
    case TerrainKind::Ice:
      return kPindaWalkIce;
    case TerrainKind::None:
    default:
      return kPindaWalkGround;
  }
}

inline float pindaPullCap(TerrainKind terrain) {
  switch (terrain) {
    case TerrainKind::Snow:
      return kPindaPullCapSnow;
    case TerrainKind::Ice:
      return kPindaPullCapIce;
    case TerrainKind::None:
    default:
      return kPindaPullCapGround;
  }
}

/// Godot chocomel.gd movement_logic: ice lerps velocity; otherwise lerp speed.
inline Vec2 integrateChocomelHorizontal(Vec2 current, Vec2 target, TerrainKind terrain,
                                        float dt) {
  if (dt <= 0.0f) {
    return current;
  }
  if (terrain == TerrainKind::Ice) {
    const float alpha = std::min(kChocomelAccelIce * dt, 1.0f);
    return current + (target - current) * alpha;
  }
  const float prev_len = glm::length(current);
  const float target_len = glm::length(target);
  const float alpha = std::min(kChocomelAccel * dt, 1.0f);
  const float new_len = prev_len + (target_len - prev_len) * alpha;
  if (target_len > 1e-5f) {
    return (target / target_len) * new_len;
  }
  if (prev_len > 1e-5f) {
    return (current / prev_len) * new_len;
  }
  return Vec2(0.0f);
}

struct ChocomelMoveStep final {
  Vec2 plan{0.0f};
  Vec2 heading{1.0f, 0.0f};
  Vec2 moved{0.0f};
  float speed{0.0f};
  float cap{kChocomelSpeed};
  float turn_scale{1.0f};
  float gait{0.0f};
  float walk_scale{1.0f};
};

inline Vec2 chocomelRotate(Vec2 value, float radians) {
  const float c = std::cos(radians);
  const float s = std::sin(radians);
  return Vec2(c * value.x - s * value.y, s * value.x + c * value.y);
}

inline float chocomelSignedAngle(Vec2 from, Vec2 to) {
  return std::atan2(from.x * to.y - from.y * to.x, glm::dot(from, to));
}

/// 1 on a straight line, 0.75 when the stick is a full turn (about 4.1 of 5.5).
inline float chocomelTurnScale(float signed_radians) {
  const float t =
      std::clamp(std::fabs(signed_radians) / kChocomelTurnAngle, 0.0f, 1.0f);
  return 1.0f + (kChocomelTurnFull - 1.0f) * t;
}

/// Pushing the kid caps at 2. Pulling the kid caps at 3. Otherwise 5.5.
inline float chocomelSpeedCap(float leash_length, float leash_max, float locking,
                              float kid_distance, Vec2 stick, Vec2 to_kid,
                              float kid_speed) {
  const float stick_len = glm::length(stick);
  const bool moving = stick_len * kChocomelSpeed >= kChocomelMoveGate;
  float toward = 0.0f;
  if (kid_distance > 1e-4f && stick_len > 1e-4f) {
    toward = glm::dot(to_kid / kid_distance, stick / stick_len);
  }
  if (moving && kid_distance < kChocomelPushReach && toward > kChocomelPushDot) {
    return kChocomelSpeedPushing;
  }
  if (moving && leash_length > leash_max - locking &&
      kid_speed <= kChocomelKidNotWalking) {
    return kChocomelSpeedPulling;
  }
  return kChocomelSpeed;
}

/// 0 walk, 0.5 trot, 1 run. Run begins at 70% of the current cap.
inline float chocomelGaitBlend(float speed, float cap) {
  if (cap <= 1e-5f) {
    return 0.0f;
  }
  const float factor = std::clamp(speed / cap, 0.0f, 1.0f);
  if (factor >= kChocomelRunFactor) {
    return 1.0f;
  }
  if (factor >= kChocomelTrotFactor) {
    return 0.5f;
  }
  return 0.0f;
}

inline float chocomelWalkTimeScale(float speed, float gait, bool moving) {
  if (moving && gait <= 0.0f && speed > 1e-4f) {
    return speed / kChocomelWalkMatch;
  }
  return 1.0f;
}

/// `plan` approaches the cap. `moved` is what the body does after the turn scale.
inline ChocomelMoveStep stepChocomelMove(Vec2 plan, Vec2 heading, Vec2 stick, float cap,
                                         float dt, TerrainKind terrain) {
  ChocomelMoveStep step{};
  step.cap = cap;
  step.heading = glm::length(heading) > 1e-5f ? glm::normalize(heading) : Vec2(1.0f, 0.0f);
  const float stick_len = glm::length(stick);
  const Vec2 stick_dir = stick_len > 1e-5f ? stick / stick_len : step.heading;
  float angle = 0.0f;
  if (glm::length(plan) < kChocomelMoveGate && stick_len > 1e-5f) {
    step.heading = stick_dir;
  } else if (stick_len > 1e-5f) {
    angle = chocomelSignedAngle(step.heading, stick_dir);
    const float clamped = std::clamp(angle, -kChocomelRotationStep, kChocomelRotationStep);
    const Vec2 aimed = chocomelRotate(step.heading, clamped);
    const float alpha = std::min(kChocomelRotationAccel * std::max(dt, 0.0f), 1.0f);
    const Vec2 mixed = step.heading + (aimed - step.heading) * alpha;
    if (glm::length(mixed) > 1e-5f) {
      step.heading = glm::normalize(mixed);
    }
  }
  step.turn_scale = chocomelTurnScale(angle);
  const Vec2 target = stick_dir * (stick_len * cap);
  step.plan = integrateChocomelHorizontal(plan, target, terrain, dt);
  const float plan_len = glm::length(step.plan);
  step.speed = plan_len * step.turn_scale;
  if (plan_len > 1e-5f) {
    step.moved = (step.plan / plan_len) * step.speed;
  }
  const bool moving = step.speed >= kChocomelMoveGate;
  const bool plain_move = std::fabs(cap - kChocomelSpeed) < 1e-3f;
  step.gait = moving ? chocomelGaitBlend(step.speed, cap) : 0.0f;
  step.walk_scale = chocomelWalkTimeScale(step.speed, step.gait, moving && plain_move);
  return step;
}

}  // namespace Blunder
