#pragma once

#include <cstdint>

#include "EASTL/vector.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

struct GpuParticleCollisionBoxComponent final {
  Vec3 half_extents{50.0f, 50.0f, 1.0f};
  Vec3 offset{0.0f};
};

struct GpuParticle final {
  Vec3 position{0.0f};
  Vec3 velocity{0.0f};
  float age{0.0f};
  float lifetime{0.32f};
  float size{0.2f};
  bool alive{false};
};

struct GpuParticleComponent final {
  int amount{60};
  float lifetime{0.32f};
  float collision_base_size{0.1f};
  bool emitting{true};
  float amount_ratio{0.0f};
  Vec3 gravity{0.0f, 0.0f, -9.8f};
  float min_speed{1.0f};
  float max_speed{5.0f};
  eastl::vector<GpuParticle> particles;
};

struct MultiMeshInstance final {
  Vec3 position{0.0f};
  float size{0.35f};
  float age{0.0f};
  float lifetime{0.0f};
  Vec3 color{0.82f, 0.78f, 0.7f};
};

struct MultiMeshComponent final {
  int capacity{1000};
  float life_duration{12.0f};
  float y_offset{0.05f};
  int next{0};
  eastl::vector<MultiMeshInstance> instances;
};

inline void ensureGpuParticleCapacity(GpuParticleComponent& system) {
  if (static_cast<int>(system.particles.size()) < system.amount) {
    system.particles.resize(static_cast<size_t>(system.amount));
  }
}

inline void stampMultiMesh(MultiMeshComponent& mesh, const Vec3& position,
                           float size) {
  if (mesh.capacity <= 0) {
    return;
  }
  if (static_cast<int>(mesh.instances.size()) < mesh.capacity) {
    mesh.instances.resize(static_cast<size_t>(mesh.capacity));
  }
  MultiMeshInstance& inst = mesh.instances[static_cast<size_t>(mesh.next)];
  inst.position = position;
  inst.position.z += mesh.y_offset;
  inst.size = size;
  inst.age = 0.0f;
  inst.lifetime = mesh.life_duration;
  inst.color = Vec3(0.82f, 0.78f, 0.7f);
  mesh.next = (mesh.next + 1) % mesh.capacity;
}

inline bool particleHitsCollisionBox(const Vec3& position, const Vec3& center,
                                     const Vec3& half_extents) {
  return glm::abs(position.x - center.x) <= half_extents.x &&
         glm::abs(position.y - center.y) <= half_extents.y &&
         glm::abs(position.z - center.z) <= half_extents.z;
}

inline float gpuParticleRand(uint32_t& state) {
  state = state * 1664525u + 1013904223u;
  return static_cast<float>((state >> 8) & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

inline void resolveParticleBoxCollision(GpuParticle& particle, const Vec3& center,
                                        const Vec3& half_extents) {
  if (!particle.alive) {
    return;
  }
  if (!particleHitsCollisionBox(particle.position, center, half_extents)) {
    return;
  }
  const float top = center.z + half_extents.z;
  if (particle.position.z < top) {
    particle.position.z = top;
  }
  if (particle.velocity.z < 0.0f) {
    particle.velocity.z = -particle.velocity.z * 0.15f;
  }
  particle.velocity.x *= 0.45f;
  particle.velocity.y *= 0.45f;
}

inline void tickGpuParticles(GpuParticleComponent& system, float delta_time,
                             const Vec3& emit_origin, bool emit,
                             uint32_t& rng) {
  ensureGpuParticleCapacity(system);
  const float dt = delta_time > 0.0f ? delta_time : 0.0f;
  int live = 0;
  for (GpuParticle& particle : system.particles) {
    if (!particle.alive) {
      continue;
    }
    particle.age += dt;
    if (particle.age >= particle.lifetime) {
      particle.alive = false;
      continue;
    }
    particle.velocity += system.gravity * dt;
    particle.position += particle.velocity * dt;
    ++live;
  }
  if (!emit || !system.emitting || dt <= 0.0f) {
    return;
  }
  const int want =
      static_cast<int>(static_cast<float>(system.amount) *
                       glm::clamp(system.amount_ratio <= 0.0f
                                      ? 0.7f
                                      : system.amount_ratio,
                                  0.0f, 1.0f));
  const int spawn = want > live ? (want - live) : 0;
  int spawned = 0;
  for (GpuParticle& particle : system.particles) {
    if (spawned >= spawn) {
      break;
    }
    if (particle.alive) {
      continue;
    }
    const float speed =
        glm::mix(system.min_speed, system.max_speed, gpuParticleRand(rng));
    particle.position = emit_origin;
    particle.position.x += (gpuParticleRand(rng) - 0.5f) * 0.35f;
    particle.position.y += (gpuParticleRand(rng) - 0.5f) * 0.35f;
    particle.position.z += 0.3f;
    particle.velocity = Vec3((gpuParticleRand(rng) - 0.5f) * 1.4f,
                             (gpuParticleRand(rng) - 0.5f) * 1.4f, speed);
    particle.age = 0.0f;
    particle.lifetime = system.lifetime;
    // collision_base_size is the particle radius/half-extent (DebugDraw::cross
    // uses stamp.size * 0.5f), so default 0.1f preserves the 0.2f render size.
    particle.size = system.collision_base_size > 0.0f
                        ? system.collision_base_size * 2.0f
                        : 0.2f;
    particle.alive = true;
    ++spawned;
  }
}

inline void tickMultiMeshAges(MultiMeshComponent& mesh, float delta_time) {
  const float dt = delta_time > 0.0f ? delta_time : 0.0f;
  for (MultiMeshInstance& inst : mesh.instances) {
    if (inst.lifetime <= 0.0f) {
      continue;
    }
    inst.age += dt;
  }
}

}  // namespace Blunder
