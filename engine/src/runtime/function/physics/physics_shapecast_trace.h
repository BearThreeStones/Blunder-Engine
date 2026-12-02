#pragma once

/// Debug counters for MoveAndSlide shapecasts. Gated by BLUNDER_DEBUG_INPUT_PRESENT.
/// Does not change query geometry. No BVH / rebuild path is added here.

#include "../../core/debug/input_present_trace.h"

#include <chrono>
#include <cstdint>
#include <cstdio>

namespace Blunder {
namespace ShapecastTrace {

enum class Kind : int { Unknown = 0, Move = 1, Snap = 2 };

struct CastSample {
  double ms = 0;
  int shape = 0;
  int kind = 0;
  int hit = 0;
  int colliders = 0;
  int trimesh = 0;
  int collider_tris = 0;
  int inflated_calls = 0;
  int collide_fallback = 0;
  int max_mesh_tris = 0;
};

struct Tick {
  int casts = 0;
  int move_casts = 0;
  int snap_casts = 0;
  int sphere_casts = 0;
  int capsule_casts = 0;
  int hits = 0;
  int idle_moves = 0;
  int rebuilds = 0;
  uint64_t colliders = 0;
  uint64_t trimesh = 0;
  uint64_t collider_tris = 0;
  uint64_t inflated_tri_visits = 0;
  uint64_t collide_tri_visits = 0;
  uint64_t raycast_shape_tri_visits = 0;
  int inflated_calls = 0;
  int collide_fallbacks = 0;
  int max_mesh_tris = 0;
  double total_ms = 0;
  double max_cast_ms = 0;
  int sample_n = 0;
  CastSample samples[8]{};
};

inline Tick& current() {
  static Tick tick;
  return tick;
}

inline int& shapecastDepth() {
  static thread_local int depth = 0;
  return depth;
}

inline Kind& currentKind() {
  static thread_local Kind kind = Kind::Unknown;
  return kind;
}

struct ShapecastScope {
  ShapecastScope() { ++shapecastDepth(); }
  ~ShapecastScope() { --shapecastDepth(); }
};

inline bool enabled() { return inputPresentTraceEnabled(); }

inline void beginBehaviourTick() { current() = Tick{}; }

inline void setKind(Kind kind) { currentKind() = kind; }

inline void recordIdleMove() { ++current().idle_moves; }

inline void recordRebuild() {
  if (!enabled()) {
    return;
  }
  ++current().rebuilds;
}

inline void recordInflatedMesh(uint32_t triangle_count) {
  if (!enabled() || shapecastDepth() <= 0) {
    return;
  }
  Tick& tick = current();
  tick.inflated_tri_visits += triangle_count;
  ++tick.inflated_calls;
}

inline void recordCollideMesh(uint32_t triangle_count) {
  if (!enabled() || shapecastDepth() <= 0) {
    return;
  }
  current().collide_tri_visits += triangle_count;
}

inline void recordRaycastShapeMesh(uint32_t triangle_count) {
  if (!enabled() || shapecastDepth() <= 0) {
    return;
  }
  current().raycast_shape_tri_visits += triangle_count;
}

inline void recordCast(int shape, bool hit, double ms, int colliders, int trimesh,
                       int collider_tris, int inflated_calls, int collide_fallback,
                       int max_mesh_tris) {
  if (!enabled()) {
    return;
  }
  Tick& tick = current();
  ++tick.casts;
  if (currentKind() == Kind::Snap) {
    ++tick.snap_casts;
  } else if (currentKind() == Kind::Move) {
    ++tick.move_casts;
  }
  if (shape == 1) {
    ++tick.sphere_casts;
  } else if (shape == 2) {
    ++tick.capsule_casts;
  }
  if (hit) {
    ++tick.hits;
  }
  tick.colliders += static_cast<uint64_t>(colliders);
  tick.trimesh += static_cast<uint64_t>(trimesh);
  tick.collider_tris += static_cast<uint64_t>(collider_tris);
  tick.collide_fallbacks += collide_fallback;
  tick.total_ms += ms;
  if (ms > tick.max_cast_ms) {
    tick.max_cast_ms = ms;
  }
  if (max_mesh_tris > tick.max_mesh_tris) {
    tick.max_mesh_tris = max_mesh_tris;
  }
  if (tick.sample_n < 8) {
    CastSample& sample = tick.samples[tick.sample_n++];
    sample.ms = ms;
    sample.shape = shape;
    sample.kind = static_cast<int>(currentKind());
    sample.hit = hit ? 1 : 0;
    sample.colliders = colliders;
    sample.trimesh = trimesh;
    sample.collider_tris = collider_tris;
    sample.inflated_calls = inflated_calls;
    sample.collide_fallback = collide_fallback;
    sample.max_mesh_tris = max_mesh_tris;
  }
}

inline void emitBehaviourTick() {
  if (!enabled()) {
    return;
  }
  const Tick& tick = current();
  const double mean =
      tick.casts > 0 ? tick.total_ms / static_cast<double>(tick.casts) : 0.0;
  char buf[768];
  std::snprintf(
      buf, sizeof(buf),
      "{\"casts\":%d,\"move\":%d,\"snap\":%d,\"sphere\":%d,\"capsule\":%d,"
      "\"hits\":%d,\"idleMoves\":%d,\"rebuilds\":%d,"
      "\"colliders\":%llu,\"trimesh\":%llu,\"colliderTris\":%llu,"
      "\"inflatedTri\":%llu,\"collideTri\":%llu,\"raycastShapeTri\":%llu,"
      "\"inflatedCalls\":%d,\"collideFb\":%d,\"maxMeshTris\":%d,"
      "\"totalMs\":%.3f,\"meanMs\":%.3f,\"maxMs\":%.3f,"
      "\"s0ms\":%.3f,\"s0shape\":%d,\"s0kind\":%d,\"s0hit\":%d,"
      "\"s0col\":%d,\"s0triMesh\":%d,\"s0tris\":%d,\"s0inf\":%d,\"s0fb\":%d,"
      "\"s1ms\":%.3f,\"s1shape\":%d,\"s1kind\":%d,\"s1hit\":%d,"
      "\"s1col\":%d,\"s1triMesh\":%d,\"s1tris\":%d,\"s1inf\":%d,\"s1fb\":%d}",
      tick.casts, tick.move_casts, tick.snap_casts, tick.sphere_casts,
      tick.capsule_casts, tick.hits, tick.idle_moves, tick.rebuilds,
      static_cast<unsigned long long>(tick.colliders),
      static_cast<unsigned long long>(tick.trimesh),
      static_cast<unsigned long long>(tick.collider_tris),
      static_cast<unsigned long long>(tick.inflated_tri_visits),
      static_cast<unsigned long long>(tick.collide_tri_visits),
      static_cast<unsigned long long>(tick.raycast_shape_tri_visits),
      tick.inflated_calls, tick.collide_fallbacks, tick.max_mesh_tris, tick.total_ms,
      mean, tick.max_cast_ms,
      tick.sample_n > 0 ? tick.samples[0].ms : 0.0,
      tick.sample_n > 0 ? tick.samples[0].shape : 0,
      tick.sample_n > 0 ? tick.samples[0].kind : 0,
      tick.sample_n > 0 ? tick.samples[0].hit : 0,
      tick.sample_n > 0 ? tick.samples[0].colliders : 0,
      tick.sample_n > 0 ? tick.samples[0].trimesh : 0,
      tick.sample_n > 0 ? tick.samples[0].collider_tris : 0,
      tick.sample_n > 0 ? tick.samples[0].inflated_calls : 0,
      tick.sample_n > 0 ? tick.samples[0].collide_fallback : 0,
      tick.sample_n > 1 ? tick.samples[1].ms : 0.0,
      tick.sample_n > 1 ? tick.samples[1].shape : 0,
      tick.sample_n > 1 ? tick.samples[1].kind : 0,
      tick.sample_n > 1 ? tick.samples[1].hit : 0,
      tick.sample_n > 1 ? tick.samples[1].colliders : 0,
      tick.sample_n > 1 ? tick.samples[1].trimesh : 0,
      tick.sample_n > 1 ? tick.samples[1].collider_tris : 0,
      tick.sample_n > 1 ? tick.samples[1].inflated_calls : 0,
      tick.sample_n > 1 ? tick.samples[1].collide_fallback : 0);
  traceInputPresent("shapecast-tick", buf);
}

}  // namespace ShapecastTrace
}  // namespace Blunder
