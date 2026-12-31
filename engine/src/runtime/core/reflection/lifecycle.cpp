#include "runtime/core/reflection/lifecycle.h"

#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"

#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/core/object/object_db.h"

namespace Blunder {
namespace {

struct Hooks {
  LifecycleTickFn tick{nullptr};
  LifecycleReadyFn ready{nullptr};
  LifecycleDestroyFn destroy{nullptr};
};

eastl::unordered_map<eastl::string, Hooks>& hooks() {
  static eastl::unordered_map<eastl::string, Hooks> s_hooks;
  return s_hooks;
}

}  // namespace

void LifecycleDispatch::clear() { hooks().clear(); }

void LifecycleDispatch::setTickHook(const char* class_name,
                                    LifecycleTickFn fn) {
  if (class_name == nullptr) {
    return;
  }
  hooks()[class_name].tick = fn;
}

void LifecycleDispatch::setReadyHook(const char* class_name,
                                     LifecycleReadyFn fn) {
  if (class_name == nullptr) {
    return;
  }
  hooks()[class_name].ready = fn;
}

void LifecycleDispatch::setDestroyHook(const char* class_name,
                                       LifecycleDestroyFn fn) {
  if (class_name == nullptr) {
    return;
  }
  hooks()[class_name].destroy = fn;
}

void LifecycleDispatch::invokeTick(Object* object, float delta_time) {
  if (object == nullptr) {
    return;
  }
  // Pilot: all Objects use the "Object" type hook table.
  const auto it = hooks().find("Object");
  if (it == hooks().end() || it->second.tick == nullptr) {
    return;
  }
  const size_t n = object->getBehaviourCount();
  for (size_t i = 0; i < n; ++i) {
    const BehaviourId id = object->getBehaviourIdAt(i);
    void* peer = object->getBehaviourScriptPeer(id);
    if (peer == nullptr) {
      continue;
    }
    const char* type_name = object->getBehaviourTypeName(id);
    const auto tick_t0 = std::chrono::steady_clock::now();
    it->second.tick(peer, delta_time);
    BehaviourFrameTrace::current().addCall(
        type_name, std::chrono::duration<double, std::milli>(
                       std::chrono::steady_clock::now() - tick_t0)
                       .count());
  }
}

void LifecycleDispatch::invokeReady(Object* object) {
  if (object == nullptr) {
    return;
  }
  const auto it = hooks().find("Object");
  if (it == hooks().end() || it->second.ready == nullptr) {
    return;
  }
  const size_t n = object->getBehaviourCount();
  for (size_t i = 0; i < n; ++i) {
    const BehaviourId id = object->getBehaviourIdAt(i);
    void* peer = object->getBehaviourScriptPeer(id);
    if (peer == nullptr) {
      continue;
    }
    if (object->isBehaviourReadyInvoked(id)) {
      continue;
    }
    it->second.ready(peer);
    object->markBehaviourReadyInvoked(id);
  }
}

void LifecycleDispatch::invokeDestroyBehaviour(Object* object, BehaviourId id) {
  if (object == nullptr || !isValidBehaviourId(id)) {
    return;
  }
  void* peer = object->takeBehaviourScriptPeer(id);
  if (peer == nullptr) {
    return;
  }
  const auto it = hooks().find("Object");
  if (it == hooks().end() || it->second.destroy == nullptr) {
    return;
  }
  it->second.destroy(peer);
}

void LifecycleDispatch::invokeDestroy(Object* object) {
  if (object == nullptr) {
    return;
  }
  const ObjectId object_id = object->getId();
  const size_t n = object->getBehaviourCount();
  if (n == 0) {
    return;
  }
  eastl::vector<BehaviourId> ids;
  ids.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    ids.push_back(object->getBehaviourIdAt(i));
  }
  for (BehaviourId id : ids) {
    Object* live = isValid(object_id) ? ObjectDB::get(object_id) : object;
    if (live == nullptr) {
      break;
    }
    invokeDestroyBehaviour(live, id);
  }
}

}  // namespace Blunder
