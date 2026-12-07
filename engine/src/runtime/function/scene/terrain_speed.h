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

/// Godot terrain_detector.tscn: origin +3 up, target -5, layer 5 (mask 16), areas only.
/// Walk speeds live in the DogWalk script. This header only probes terrain.
inline constexpr float kTerrainRayLift = 3.0f;
inline constexpr float kTerrainRayLength = 5.0f;
inline constexpr uint32_t kTerrainAreaLayerMask = 16u;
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

/// Rates for one step. The game script chooses them.
struct ChocomelMoveRates final {
  float accel{0.0f};
  float turn_angle{1.2f};
  float turn_full{1.0f};
  float walk_match{1.0f};
  float run_factor{0.7f};
  float trot_factor{0.25f};
  float move_gate{0.2f};
  bool plain{false};
  bool ice{false};
  int pose{0};
};

/// Yaw rate of the body. Not a walk-sheet number.
inline constexpr float kChocomelRotationStep = 1.5f;
inline constexpr float kChocomelRotationAccel = 15.0f;

/// Ice lerps the velocity vector. Ground snaps direction and lerps speed.
inline Vec2 integrateChocomelHorizontal(Vec2 current, Vec2 target, float accel, bool ice,
                                        float dt) {
  if (dt <= 0.0f) {
    return current;
  }
  const float alpha = std::min(std::max(accel, 0.0f) * dt, 1.0f);
  if (ice) {
    return current + (target - current) * alpha;
  }
  const float prev_len = glm::length(current);
  const float target_len = glm::length(target);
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
  float cap{0.0f};
  float turn_scale{1.0f};
  float gait{0.0f};
  float walk_scale{1.0f};
  float move_gate{0.2f};
  int pose{0};
};

inline Vec2 chocomelRotate(Vec2 value, float radians) {
  const float c = std::cos(radians);
  const float s = std::sin(radians);
  return Vec2(c * value.x - s * value.y, s * value.x + c * value.y);
}

inline float chocomelSignedAngle(Vec2 from, Vec2 to) {
  return std::atan2(from.x * to.y - from.y * to.x, glm::dot(from, to));
}

/// 1 on a straight line. `turn_full` when the stick is a full turn.
inline float chocomelTurnScale(float signed_radians, float turn_angle, float turn_full) {
  if (turn_angle <= 1e-4f) {
    return 1.0f;
  }
  const float t = std::clamp(std::fabs(signed_radians) / turn_angle, 0.0f, 1.0f);
  return 1.0f + (turn_full - 1.0f) * t;
}

/// 0 walk, 0.5 trot, 1 run. `run_factor` is the fraction of the cap where run starts.
inline float chocomelGaitBlend(float speed, float cap, float run_factor, float trot_factor) {
  if (cap <= 1e-5f) {
    return 0.0f;
  }
  const float factor = std::clamp(speed / cap, 0.0f, 1.0f);
  if (factor >= run_factor) {
    return 1.0f;
  }
  if (factor >= trot_factor) {
    return 0.5f;
  }
  return 0.0f;
}

inline float chocomelWalkTimeScale(float speed, float gait, bool moving, float walk_match) {
  if (moving && gait <= 0.0f && speed > 1e-4f && walk_match > 1e-4f) {
    return speed / walk_match;
  }
  return 1.0f;
}

/// `plan` approaches `cap`. `moved` is what the body does after the turn scale.
inline ChocomelMoveStep stepChocomelMove(Vec2 plan, Vec2 heading, Vec2 stick, float cap,
                                         float dt, const ChocomelMoveRates& rates) {
  ChocomelMoveStep step{};
  step.cap = cap;
  step.pose = rates.pose;
  step.move_gate = rates.move_gate;
  step.heading = glm::length(heading) > 1e-5f ? glm::normalize(heading) : Vec2(1.0f, 0.0f);
  const float stick_len = glm::length(stick);
  const Vec2 stick_dir = stick_len > 1e-5f ? stick / stick_len : step.heading;
  float angle = 0.0f;
  if (glm::length(plan) < rates.move_gate && stick_len > 1e-5f) {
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
  step.turn_scale = chocomelTurnScale(angle, rates.turn_angle, rates.turn_full);
  const Vec2 target = stick_dir * (stick_len * cap);
  step.plan = integrateChocomelHorizontal(plan, target, rates.accel, rates.ice, dt);
  const float plan_len = glm::length(step.plan);
  step.speed = plan_len * step.turn_scale;
  if (plan_len > 1e-5f) {
    step.moved = (step.plan / plan_len) * step.speed;
  }
  const bool moving = step.speed >= rates.move_gate;
  step.gait = moving ? chocomelGaitBlend(step.speed, cap, rates.run_factor, rates.trot_factor)
                     : 0.0f;
  step.walk_scale =
      chocomelWalkTimeScale(step.speed, step.gait, moving && rates.plain, rates.walk_match);
  return step;
}

}  // namespace Blunder
