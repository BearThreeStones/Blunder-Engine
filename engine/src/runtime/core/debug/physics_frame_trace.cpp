#include "core/debug/physics_frame_trace.h"

namespace Blunder {

PhysicsFrameTrace& PhysicsFrameTrace::current() {
  static PhysicsFrameTrace instance;
  return instance;
}

BehaviourFrameTrace& BehaviourFrameTrace::current() {
  static BehaviourFrameTrace instance;
  return instance;
}

}  // namespace Blunder
