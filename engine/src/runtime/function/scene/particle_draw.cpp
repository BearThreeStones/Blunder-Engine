#include "runtime/function/scene/particle_draw.h"

namespace Blunder {
namespace {

eastl::vector<ParticleStamp> g_stamps;

}  // namespace

void ParticleDraw::reset() { g_stamps.clear(); }

void ParticleDraw::stamp(const ParticleStamp& stamp) { g_stamps.push_back(stamp); }

const eastl::vector<ParticleStamp>& ParticleDraw::stamps() { return g_stamps; }

uint32_t ParticleDraw::count() {
  return static_cast<uint32_t>(g_stamps.size());
}

}  // namespace Blunder
