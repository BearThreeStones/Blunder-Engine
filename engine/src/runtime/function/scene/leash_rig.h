#pragma once

#include "EASTL/sort.h"
#include "EASTL/vector.h"

#include "runtime/core/math/coordinate_system.h"
#include "runtime/function/scene/leash_component.h"
#include "runtime/function/scene/terrain_speed.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Blunder {

struct LeashPivotSample final {
  EntityId id{k_invalid_entity_id};
  Vec3 position{0.0f};
};

struct LeashForces final {
  Vec3 handler_delta{0.0f};
  Vec3 dog_delta{0.0f};
};

inline constexpr float kLeashStaminaMax = 10.0f;
inline constexpr float kLeashStaminaDrainTaut = 0.5f;
inline constexpr float kLeashStaminaRecoverMove = 0.5f;
inline constexpr float kLeashStaminaRecoverStill = 1.5f;
/// Yank speed that marks the kid fallen is a script input. See LeashMove::yank_fall.
/// Pulls the dog back; it does not drag it. The script supplies the power.
inline constexpr float kLeashLimitSlack = 0.25f;
inline constexpr float kLeashUnclearCross = 0.05f;
inline constexpr float kLeashStuckDot = -0.96f;
inline constexpr float kLeashSubstep = 0.2f;
inline constexpr int kLeashMaxSubsteps = 20;
inline constexpr float kLeashVisualStep = 0.1f;

/// Horizontal pair in engine Z-up (Godot leash uses XZ because Y is up).
inline Vec2 leashGround(const Vec3& p) { return Vec2(p.x, p.y); }

/// Keep XY for wrap; keep the character's Z so the ribbon is not buried at a
/// world-space 0.5 m slab while Chocomel/Pinda stand on raised snow (~1.8 m).
inline Vec3 leashAtHeight(const Vec3& p, float height) {
  (void)height;
  return Vec3(p.x, p.y, p.z);
}

inline float leashCross2(const Vec2& a, const Vec2& b) {
  return a.x * b.y - a.y * b.x;
}

inline float leashPolylineLength(const eastl::vector<Vec3>& points) {
  float length = 0.0f;
  for (size_t i = 1; i < points.size(); ++i) {
    length += glm::length(points[i] - points[i - 1]);
  }
  return length;
}

inline LeashRelation calculateLeashRelation(const Vec2& point, const Vec2& start,
                                            const Vec2& end) {
  LeashRelation relation{};
  const Vec2 segment = end - start;
  const float seg_len = glm::length(segment);
  const Vec2 from_start = point - start;
  const Vec2 from_end = point - end;
  if (seg_len < 1e-6f || glm::length(from_start) < 1e-6f ||
      glm::length(from_end) < 1e-6f) {
    relation.side = LeashSide::Unclear;
    return relation;
  }
  const Vec2 seg_n = segment / seg_len;
  const Vec2 start_n = from_start / glm::length(from_start);
  const Vec2 end_n = from_end / glm::length(from_end);
  const float side = leashCross2(seg_n, start_n);
  if (std::fabs(side) < kLeashUnclearCross) {
    relation.side = LeashSide::Unclear;
  } else if (side > 0.0f) {
    relation.side = LeashSide::Right;
  } else {
    relation.side = LeashSide::Left;
  }
  relation.inside = glm::dot(seg_n, start_n) > 0.0f && glm::dot(seg_n, end_n) < 0.0f;
  return relation;
}

inline void resetLeashPolyline(LeashComponent& leash, const Vec3& handler,
                               const Vec3& dog) {
  leash.points.clear();
  leash.points.push_back(handler);
  leash.points.push_back(dog);
  leash.snapped.clear();
  leash.snapped.push_back(k_invalid_entity_id);
  leash.relations.clear();
  leash.relations.push_back({});
}

inline void ensureLeashPolyline(LeashComponent& leash, const Vec3& handler,
                                const Vec3& dog) {
  if (leash.points.size() < 2 || leash.snapped.size() != leash.points.size() - 1 ||
      leash.relations.size() != leash.points.size() - 1) {
    resetLeashPolyline(leash, handler, dog);
  }
}

inline const LeashPivotSample* findLeashPivot(
    const eastl::vector<LeashPivotSample>& pivots, EntityId id) {
  for (const LeashPivotSample& pivot : pivots) {
    if (pivot.id == id) {
      return &pivot;
    }
  }
  return nullptr;
}

inline LeashRelation* findLeashRelation(eastl::vector<LeashRelation>& relations,
                                        EntityId pivot) {
  for (LeashRelation& relation : relations) {
    if (relation.pivot == pivot) {
      return &relation;
    }
  }
  return nullptr;
}

inline void syncSnappedPivotPositions(
    LeashComponent& leash, const eastl::vector<LeashPivotSample>& pivots) {
  for (size_t i = 1; i < leash.snapped.size(); ++i) {
    const EntityId id = leash.snapped[i];
    if (!isValid(id) || i >= leash.points.size()) {
      continue;
    }
    if (const LeashPivotSample* pivot = findLeashPivot(pivots, id)) {
      leash.points[i] = leashAtHeight(pivot->position, leash.fixed_height);
    }
  }
}

inline bool shouldUnsnapLeash(const LeashComponent& leash, size_t segment_index,
                              LeashSide stored_side) {
  if (segment_index == 0 || segment_index + 1 >= leash.points.size()) {
    return false;
  }
  const Vec3 first3 = leash.points[segment_index] - leash.points[segment_index - 1];
  const Vec3 second3 = leash.points[segment_index + 1] - leash.points[segment_index];
  const Vec2 first = leashGround(first3);
  const Vec2 second = leashGround(second3);
  const float second_len = glm::length(second);
  if (second_len < 1e-6f) {
    return true;
  }
  const float first_len = glm::length(first);
  if (first_len < 1e-6f) {
    return false;
  }
  const float turn = leashCross2(first, second);
  const float turn_sign = turn > 0.0f ? 1.0f : (turn < 0.0f ? -1.0f : 0.0f);
  const float dot = glm::dot(first / first_len, second / second_len);
  if (dot < kLeashStuckDot) {
    return true;
  }
  if ((stored_side == LeashSide::Left && turn_sign > 0.0f) ||
      (stored_side == LeashSide::Right && turn_sign < 0.0f)) {
    return true;
  }
  return false;
}

inline bool checkSnapLeash(const LeashComponent& leash, const LeashRelation& next,
                           const LeashRelation* previous, size_t segment_index,
                           const Vec3& pivot_pos) {
  if (!next.inside || previous == nullptr) {
    return false;
  }
  if (next.side == LeashSide::Unclear || previous->side == LeashSide::Unclear) {
    return false;
  }
  if (next.side == previous->side) {
    return false;
  }
  if (segment_index + 1 >= leash.points.size()) {
    return false;
  }
  const float seg_prev =
      glm::length(leash.points[segment_index] - leash.points[segment_index + 1]);
  const float seg1 = glm::length(leash.points[segment_index] - pivot_pos);
  const float seg2 = glm::length(leash.points[segment_index + 1] - pivot_pos);
  const float wrapped = 0.5f * (seg1 + seg2);
  if (wrapped > seg_prev * 2.0f) {
    return false;
  }
  if (wrapped > seg_prev) {
    return false;
  }
  return true;
}

struct LeashPendingSnap final {
  Vec3 position{0.0f};
  size_t segment_index{0};
  EntityId pivot{k_invalid_entity_id};
};

inline void sortPendingSnaps(eastl::vector<LeashPendingSnap>& pending,
                             const eastl::vector<Vec3>& points) {
  eastl::sort(pending.begin(), pending.end(),
              [&](const LeashPendingSnap& a, const LeashPendingSnap& b) {
                if (a.segment_index == b.segment_index) {
                  if (a.segment_index >= points.size()) {
                    return false;
                  }
                  const Vec3 start = points[a.segment_index];
                  return glm::length(a.position - start) > glm::length(b.position - start);
                }
                return a.segment_index > b.segment_index;
              });
}

inline void insertLeashSnap(LeashComponent& leash, const LeashPendingSnap& snap) {
  const size_t insert_at = snap.segment_index + 1;
  if (insert_at > leash.points.size() || snap.segment_index >= leash.relations.size() ||
      snap.segment_index >= leash.snapped.size()) {
    return;
  }
  leash.points.insert(leash.points.begin() + static_cast<std::ptrdiff_t>(insert_at),
                      snap.position);
  eastl::vector<LeashRelation> copied = leash.relations[snap.segment_index];
  leash.relations.insert(
      leash.relations.begin() + static_cast<std::ptrdiff_t>(insert_at),
      eastl::move(copied));
  leash.snapped.insert(
      leash.snapped.begin() + static_cast<std::ptrdiff_t>(insert_at), snap.pivot);
}

inline void removeLeashSnap(LeashComponent& leash, size_t index) {
  if (index == 0 || index >= leash.points.size() || index >= leash.snapped.size() ||
      index >= leash.relations.size()) {
    return;
  }
  const EntityId unsnapped = leash.snapped[index];
  eastl::vector<LeashRelation> deleted = leash.relations[index];
  leash.points.erase(leash.points.begin() + static_cast<std::ptrdiff_t>(index));
  leash.snapped.erase(leash.snapped.begin() + static_cast<std::ptrdiff_t>(index));
  leash.relations.erase(leash.relations.begin() + static_cast<std::ptrdiff_t>(index));
  if (index - 1 >= leash.relations.size()) {
    return;
  }
  eastl::vector<LeashRelation>& keep = leash.relations[index - 1];
  for (const LeashRelation& relation : deleted) {
    LeashRelation* existing = findLeashRelation(keep, relation.pivot);
    if (relation.pivot == unsnapped || existing == nullptr) {
      if (existing != nullptr) {
        *existing = relation;
      } else {
        keep.push_back(relation);
      }
    }
  }
}

inline void unsnapLeashPoints(LeashComponent& leash) {
  eastl::vector<size_t> remove;
  for (size_t i = 0; i < leash.snapped.size(); ++i) {
    const EntityId pivot = leash.snapped[i];
    if (!isValid(pivot) || i >= leash.relations.size()) {
      continue;
    }
    const LeashRelation* stored = findLeashRelation(leash.relations[i], pivot);
    const LeashSide side = stored != nullptr ? stored->side : LeashSide::Unclear;
    if (shouldUnsnapLeash(leash, i, side)) {
      remove.push_back(i);
    }
  }
  eastl::sort(remove.begin(), remove.end());
  for (size_t r = remove.size(); r > 0; --r) {
    removeLeashSnap(leash, remove[r - 1]);
  }
}

inline void snapLeashAroundPivots(LeashComponent& leash,
                                  const eastl::vector<LeashPivotSample>& pivots) {
  if (leash.points.size() < 2) {
    return;
  }
  eastl::vector<size_t> end_segments;
  end_segments.push_back(0);
  const size_t last_seg = leash.points.size() - 2;
  if (last_seg != 0) {
    end_segments.push_back(last_seg);
  }

  eastl::vector<LeashPendingSnap> pending;
  for (const LeashPivotSample& pivot : pivots) {
    if (!isValid(pivot.id)) {
      continue;
    }
    for (size_t segment_index : end_segments) {
      if (segment_index >= leash.snapped.size() ||
          segment_index + 1 >= leash.points.size()) {
        continue;
      }
      if (leash.snapped[segment_index] == pivot.id) {
        continue;
      }
      if (segment_index + 1 < leash.snapped.size() &&
          leash.snapped[segment_index + 1] == pivot.id) {
        continue;
      }
      const Vec3 heighted = leashAtHeight(pivot.position, leash.fixed_height);
      LeashRelation next = calculateLeashRelation(
          leashGround(heighted), leashGround(leash.points[segment_index]),
          leashGround(leash.points[segment_index + 1]));
      if (segment_index >= leash.relations.size()) {
        leash.relations.push_back({});
      }
      LeashRelation* previous = findLeashRelation(leash.relations[segment_index], pivot.id);
      if (next.side == LeashSide::Unclear && previous != nullptr) {
        next.side = previous->side;
      }
      if (previous == nullptr) {
        next.pivot = pivot.id;
        leash.relations[segment_index].push_back(next);
        previous = findLeashRelation(leash.relations[segment_index], pivot.id);
      }
      if (checkSnapLeash(leash, next, previous, segment_index, heighted)) {
        LeashPendingSnap snap{};
        snap.position = heighted;
        snap.segment_index = segment_index;
        snap.pivot = pivot.id;
        pending.push_back(snap);
      } else if (previous != nullptr) {
        previous->side = next.side;
        previous->inside = next.inside;
      }
    }
  }
  sortPendingSnaps(pending, leash.points);
  for (const LeashPendingSnap& snap : pending) {
    int interior = 0;
    for (EntityId id : leash.snapped) {
      if (isValid(id)) {
        ++interior;
      }
    }
    if (interior >= 8) {
      break;
    }
    insertLeashSnap(leash, snap);
  }
}

inline void dropMissingSnaps(LeashComponent& leash,
                             const eastl::vector<LeashPivotSample>& pivots) {
  eastl::vector<size_t> remove;
  for (size_t i = 1; i < leash.snapped.size(); ++i) {
    if (isValid(leash.snapped[i]) && findLeashPivot(pivots, leash.snapped[i]) == nullptr) {
      remove.push_back(i);
    }
  }
  for (size_t r = remove.size(); r > 0; --r) {
    removeLeashSnap(leash, remove[r - 1]);
  }
}

/// Godot update_entire_leash: substep the ends, snap/unsnap around pivots.
inline void stepLeashWrap(LeashComponent& leash, const Vec3& handler, const Vec3& dog,
                          const eastl::vector<LeashPivotSample>& pivots) {
  ensureLeashPolyline(leash, handler, dog);
  if (!leash.prev_initialized) {
    resetLeashPolyline(leash, handler, dog);
    leash.prev_handler = handler;
    leash.prev_dog = dog;
    leash.prev_initialized = true;
    leash.path_length = leashPolylineLength(leash.points);
    return;
  }

  const float jump = std::max(glm::length(leash.prev_handler - handler),
                              glm::length(leash.prev_dog - dog));
  if (jump <= 1e-8f) {
    leash.points.front() = handler;
    leash.points.back() = dog;
    syncSnappedPivotPositions(leash, pivots);
    leash.path_length = leashPolylineLength(leash.points);
    return;
  }

  // A teleport must not walk the rope through every pivot. That is how p
  // climbs to the substep cap and the polyline length explodes.
  if (jump > std::max(leash.max_length, 1.0f)) {
    resetLeashPolyline(leash, handler, dog);
    leash.prev_handler = handler;
    leash.prev_dog = dog;
    leash.path_length = leashPolylineLength(leash.points);
    return;
  }

  const int steps = std::min(static_cast<int>(1.0f + jump / kLeashSubstep), kLeashMaxSubsteps);
  for (int step = 0; step < steps; ++step) {
    const float t = static_cast<float>(step + 1) / static_cast<float>(steps);
    leash.points.front() = glm::mix(leash.prev_handler, handler, t);
    leash.points.back() = glm::mix(leash.prev_dog, dog, t);
    dropMissingSnaps(leash, pivots);
    syncSnappedPivotPositions(leash, pivots);
    snapLeashAroundPivots(leash, pivots);
    unsnapLeashPoints(leash);
  }

  leash.points.front() = handler;
  leash.points.back() = dog;
  syncSnappedPivotPositions(leash, pivots);
  leash.prev_handler = handler;
  leash.prev_dog = dog;
  leash.path_length = leashPolylineLength(leash.points);
}

inline Vec3 leashNearestFromHandler(const LeashComponent& leash, const Vec3& dog) {
  if (leash.points.size() <= 2) {
    return Vec3(dog.x, dog.y, 0.0f);
  }
  const Vec3 point = leash.points[1];
  return Vec3(point.x, point.y, 0.0f);
}

inline void buildLeashVisual(LeashComponent& leash) {
  leash.visual_points = leash.points;
  if (leash.visual_points.size() < 2) {
    return;
  }

  eastl::vector<Vec3> dense;
  dense.push_back(leash.visual_points.front());
  for (size_t i = 0; i + 1 < leash.visual_points.size(); ++i) {
    const Vec3 a = leash.visual_points[i];
    const Vec3 b = leash.visual_points[i + 1];
    const float d = glm::length(leashGround(b) - leashGround(a));
    const int n = std::max(static_cast<int>(d / kLeashVisualStep), 1);
    for (int j = 1; j <= n; ++j) {
      const float t = static_cast<float>(j) / static_cast<float>(n);
      dense.push_back(glm::mix(a, b, t));
    }
  }
  leash.visual_points = eastl::move(dense);

  float total = 0.0f;
  eastl::vector<float> segs;
  segs.reserve(leash.visual_points.size());
  for (size_t i = 0; i + 1 < leash.visual_points.size(); ++i) {
    const float d = glm::length(leashGround(leash.visual_points[i + 1]) -
                                leashGround(leash.visual_points[i]));
    segs.push_back(d);
    total += d;
  }
  if (total < 1e-4f || leash.visual_points.size() < 3) {
    return;
  }

  const float wobble_threshold =
      leash.sag_gone > 1e-3f ? leash.sag_gone : leash.max_length * 0.85f;
  // Stay visibly slack until the last part of the rope, then go straight
  // at sag_gone. A fade from length 0 makes 4.5 m of a 5.1 m rope look taut.
  const float along =
      std::clamp(total / std::max(wobble_threshold, 1e-3f), 0.0f, 1.0f);
  const float fade = std::clamp((along - 0.85f) / 0.15f, 0.0f, 1.0f);
  float sag = glm::mix(2.5f, 0.001f, fade);
  sag = std::max(sag, 0.001f);
  const float z0 = leash.visual_points.front().z;
  const float z1 = leash.visual_points.back().z;
  const float a = (z0 - z1 + sag) / (2.0f * sag);
  float length_parameter = 0.0f;
  for (size_t i = 0; i + 2 < leash.visual_points.size(); ++i) {
    length_parameter += segs[i];
    const float t = length_parameter / total;
    const float u = t - a;
    float     z = sag * u * u + z0 - (a * a) * sag;
    leash.visual_points[i + 1].z = z;
  }
}

/// Script inputs for one leash force step.
struct LeashMove final {
  float kid_walk{0.0f};
  float pull_start{0.0f};
  float pull_full{0.0f};
  float pull_cap{0.0f};
  float spring_power{0.0f};
  float slide_cap{0.0f};
  float pull_back_past{0.0f};
  float yank_fall{0.0f};
  float catch_up_distance{0.0f};
  float catch_up_ramp{0.0f};
};

inline void updateLeashPullState(LeashComponent& leash, float dt,
                                 float dog_speed_along, const LeashMove& move) {
  const float dragging = leashDraggingDistance(leash);
  const bool was_limit = leash.leash_limit_reached;
  leash.leash_limit_reached = leash.path_length >= dragging - kLeashLimitSlack;
  leash.leash_limit_just_reached = leash.leash_limit_reached && !was_limit;

  float factor = 0.0f;
  const float span = move.pull_full - move.pull_start;
  if (span > 1e-4f) {
    factor = (leash.path_length - move.pull_start) / span;
  }
  leash.pull_factor = std::clamp(factor, 0.0f, 1.0f);

  if (leash.leash_limit_just_reached && dog_speed_along >= move.yank_fall) {
    leash.fallen = true;
  } else if (leash.pull_factor >= 1.0f) {
    leash.stamina = std::max(leash.stamina - kLeashStaminaDrainTaut * dt, 0.0f);
  } else if (leash.pull_factor <= 0.0f) {
    const float recover =
        glm::length(leashGround(leash.prev_handler - leash.points.front())) > 0.05f
            ? kLeashStaminaRecoverMove
            : kLeashStaminaRecoverStill;
    leash.stamina = std::min(leash.stamina + recover * dt, kLeashStaminaMax);
  }

  leash.dragging = leash.fallen && leash.path_length > leash.max_length;
}

/// Godot CATCHING_UP walk + taut pull. Drag snaps to max length.
/// Dog restrain keeps the polyline from exceeding max after GetMove.
/// `move` is the script's speeds for this step.
inline LeashForces stepLeashForces(LeashComponent& leash, const Vec3& handler,
                                   const Vec3& dog, const Vec3& dog_motion,
                                   const Vec3& command_motion, float dt,
                                   const LeashMove& move) {
  LeashForces forces{};
  if (dt <= 0.0f || leash.points.size() < 2) {
    return forces;
  }

  const Vec3 nearest = leashNearestFromHandler(leash, dog);
  Vec3 aim = nearest - Vec3(handler.x, handler.y, 0.0f);
  aim.z = 0.0f;
  float dir_len = glm::length(aim);
  const Vec3 to_dog(dog.x - handler.x, dog.y - handler.y, 0.0f);
  const float to_dog_len = glm::length(to_dog);
  // A pivot sitting on the kid makes the first segment ~0, so the kid never
  // walks or gets pulled while the rest of the rope is already long.
  if (dir_len < 0.05f && to_dog_len > 0.05f) {
    aim = to_dog;
    dir_len = to_dog_len;
  }
  Vec3 dir = Vec3(0.0f);
  if (dir_len > 1e-5f) {
    dir = aim / dir_len;
  }

  const Vec3 flat_motion(dog_motion.x, dog_motion.y, 0.0f);
  const Vec3 flat_command(command_motion.x, command_motion.y, 0.0f);
  const float dog_speed_along =
      dir_len > 1e-5f ? glm::dot(flat_motion, dir) / dt : 0.0f;
  const float command_along =
      dir_len > 1e-5f ? glm::dot(flat_command, dir) / dt : 0.0f;
  updateLeashPullState(leash, dt, dog_speed_along, move);

  // The first segment is short once the rope is wrapped. Catch-up and the
  // pull follow the whole path, or the kid stands still while L climbs.
  // A straight rope uses the live end gap. stepLeashForces can be called
  // with a new handler before path_length is rebuilt. A wrap uses the
  // polyline, which is longer than the first segment.
  // A straight rope uses the live end gap. stepLeashForces can be called
  // with a new handler before path_length is rebuilt. A wrap uses the
  // polyline, which is longer than the first segment.
  const float rope_span = leash.points.size() > 2
                              ? std::max(dir_len, leash.path_length)
                              : dir_len;
  float kid_speed = 0.0f;
  if (dir_len > 1e-5f && move.catch_up_ramp > 1e-4f) {
    const float slowdown = std::clamp(
        (rope_span - move.catch_up_distance) / move.catch_up_ramp, 0.0f, 1.0f);
    kid_speed = move.kid_walk * slowdown;
  }

  if (leash.pull_factor > 0.0f && dir_len > 1e-5f) {
    const float pull_speed = std::min(std::max(command_along, 0.0f) * leash.pull_factor,
                                      std::max(move.pull_cap, 0.0f));
    kid_speed = std::max(kid_speed, pull_speed);
  }
  if (kid_speed > 0.0f && dir_len > 1e-5f) {
    forces.handler_delta += dir * std::min(kid_speed * dt, rope_span);
  }

  const float overshoot = leash.path_length - leash.max_length;
  if (leash.dragging && overshoot > 0.0f && dir_len > 1e-5f) {
    // Fallen drag moves the kid. The whole overshoot in one frame is what
    // sent the kid to 20 m/s and the rope to tens of metres.
    const float step = std::min(overshoot, std::max(move.pull_cap, 1.0f) * dt);
    forces.handler_delta += dir * step;
  }

  if (move.slide_cap > 0.0f) {
    const float len = glm::length(Vec2(forces.handler_delta.x, forces.handler_delta.y));
    const float cap = move.slide_cap * dt;
    if (len > cap && len > 1e-6f) {
      forces.handler_delta *= cap / len;
    }
  }

  if (move.pull_back_past > 0.0f && leash.path_length > move.pull_back_past &&
      dir_len > 1e-5f) {
    forces.handler_delta += dir * (leash.path_length - move.pull_back_past);
  }

  if (leash.points.size() >= 2) {
    const Vec3 anchor = leash.points[leash.points.size() - 2];
    Vec3 to_anchor(anchor.x - dog.x, anchor.y - dog.y, 0.0f);
    const float anchor_len = glm::length(to_anchor);
    const Vec3 motion(dog_motion.x, dog_motion.y, 0.0f);
    if (anchor_len > 1e-5f) {
      const float band = leash.max_length - leash.locking_threshold;
      const float span = std::max(leash.locking_threshold, 1e-4f);
      const float slowdown =
          std::clamp((leash.path_length - band) / span, 0.0f, 1.0f);
      const float excess = std::max(leash.path_length - band, 0.0f);
      // Closing is positive when this frame moved the dog toward the anchor.
      // A straight run inside the max must not be braked: that held the dog
      // around 3 m/s at 25-30 FPS. spring_power is tuned at 60 Hz.
      const float closing = glm::dot(motion, to_anchor);
      const bool away = closing < -0.15f * std::max(dt, 1.0e-3f);
      const bool toward_anchor = closing > 0.15f * std::max(dt, 1.0e-3f);
      float use_excess = 0.0f;
      float use_slowdown = 0.0f;
      // Hold only on the real overshoot. A wrapped rope under the band must
      // not reel the dog in: that dropped speed to 0 and shortened L to ~1.4.
      if (away && leash.path_length > leash.max_length + 0.35f) {
        use_excess = excess;
        use_slowdown = slowdown;
      } else if (toward_anchor && excess > 0.0f) {
        use_excess = excess;
        use_slowdown = slowdown;
      }
      const float spring_scale = std::clamp(dt * 60.0f, 0.0f, 4.0f);
      forces.dog_delta += (to_anchor / anchor_len) *
                          (use_slowdown * use_excess * move.spring_power * spring_scale);
    }
  }
  return forces;
}

inline LeashForces stepLeashForces(LeashComponent& leash, const Vec3& handler,
                                   const Vec3& dog, const Vec3& dog_motion, float dt,
                                   const LeashMove& move) {
  return stepLeashForces(leash, handler, dog, dog_motion, dog_motion, dt, move);
}

}  // namespace Blunder
