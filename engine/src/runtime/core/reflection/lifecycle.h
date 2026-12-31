#pragma once

#include "runtime/core/base/core_export.h"

#include "runtime/core/object/object.h"

namespace Blunder {

using LifecycleTickFn = void (*)(void* script_peer, float delta_time);
using LifecycleReadyFn = void (*)(void* script_peer);
using LifecycleDestroyFn = void (*)(void* script_peer);

// Dispatches Ready/Tick/Destroy hooks once per non-null Behaviour Script Peer
// in list order. Ready is gated by BehaviourSlot::ready_invoked (reset on peer
// set/clear). Destroy atomically takes script_peer before invoking so callbacks
// cannot double-fire on re-entrancy.
class BLUNDER_CORE_API LifecycleDispatch {
 public:
  static void clear();
  static void setTickHook(const char* class_name, LifecycleTickFn fn);
  static void setReadyHook(const char* class_name, LifecycleReadyFn fn);
  static void setDestroyHook(const char* class_name, LifecycleDestroyFn fn);
  static void invokeTick(Object* object, float delta_time);
  static void invokeReady(Object* object);
  static void invokeDestroy(Object* object);
  static void invokeDestroyBehaviour(Object* object, BehaviourId id);
};

}  // namespace Blunder
