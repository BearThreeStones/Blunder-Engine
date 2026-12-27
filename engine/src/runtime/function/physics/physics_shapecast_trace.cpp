#include "function/physics/physics_shapecast_trace.h"

namespace Blunder {
namespace ShapecastTrace {

Tick& current() {
  static Tick tick;
  return tick;
}

int& shapecastDepth() {
  static thread_local int depth = 0;
  return depth;
}

Kind& currentKind() {
  static thread_local Kind kind = Kind::Unknown;
  return kind;
}

}  // namespace ShapecastTrace
}  // namespace Blunder
