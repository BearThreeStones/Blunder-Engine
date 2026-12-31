#include "runtime/core/object/object_db.h"

#include <cstddef>

#include "EASTL/unique_ptr.h"
#include "EASTL/vector.h"

#include "runtime/core/object/entity_store.h"
#include "runtime/core/reflection/lifecycle.h"

namespace Blunder {
namespace {

struct Slot {
  eastl::unique_ptr<Object> object;
  uint32_t generation{1};
  bool occupied{false};
  bool destroying{false};
};

eastl::vector<Slot>& slots() {
  static eastl::vector<Slot> s_slots;
  return s_slots;
}

IEntityStore*& entityStore() {
  static IEntityStore* s_store = nullptr;
  return s_store;
}

eastl::vector<ObjectId> snapshotOccupiedIds() {
  eastl::vector<Slot>& s = slots();
  eastl::vector<ObjectId> ids;
  ids.reserve(s.size());
  for (Slot& slot : s) {
    if (slot.occupied && slot.object != nullptr) {
      ids.push_back(slot.object->getId());
    }
  }
  return ids;
}

}  // namespace

void ObjectDB::clear() {
  const eastl::vector<ObjectId> ids = snapshotOccupiedIds();
  for (ObjectId id : ids) {
    const uint32_t index = objectIdIndex(id);
    eastl::vector<Slot>& s = slots();
    if (index >= s.size()) {
      continue;
    }
    Slot& slot = s[index];
    if (!slot.occupied || slot.generation != objectIdGeneration(id) ||
        slot.object == nullptr || slot.destroying) {
      continue;
    }
    slot.destroying = true;
    LifecycleDispatch::invokeDestroy(slot.object.get());
  }
  slots().clear();
  entityStore() = nullptr;
}

ObjectId ObjectDB::create() {
  eastl::vector<Slot>& s = slots();
  uint32_t index = 0;
  for (; index < s.size(); ++index) {
    if (!s[index].occupied) {
      break;
    }
  }
  if (index == s.size()) {
    s.push_back(Slot{});
  }

  Slot& slot = s[index];
  slot.object = eastl::make_unique<Object>();
  slot.occupied = true;
  if (slot.generation == 0) {
    slot.generation = 1;
  }
  const ObjectId id = makeObjectId(index, slot.generation);
  slot.object->m_id = id;
  return id;
}

Object* ObjectDB::get(ObjectId id) {
  if (!isValid(id)) {
    return nullptr;
  }
  const uint32_t index = objectIdIndex(id);
  eastl::vector<Slot>& s = slots();
  if (index >= s.size()) {
    return nullptr;
  }
  Slot& slot = s[index];
  if (!slot.occupied || slot.generation != objectIdGeneration(id) ||
      slot.object == nullptr) {
    return nullptr;
  }
  return slot.object.get();
}

Object* ObjectDB::findByEntityId(EntityId entity_id) {
  if (!isValid(entity_id)) {
    return nullptr;
  }
  eastl::vector<Slot>& s = slots();
  for (Slot& slot : s) {
    if (slot.occupied && slot.object != nullptr &&
        slot.object->getEntityId() == entity_id) {
      return slot.object.get();
    }
  }
  return nullptr;
}

void ObjectDB::destroy(ObjectId id) {
  if (!isValid(id)) {
    return;
  }
  const uint32_t index = objectIdIndex(id);
  eastl::vector<Slot>& s = slots();
  if (index >= s.size()) {
    return;
  }
  {
    Slot& slot = s[index];
    if (!slot.occupied || slot.generation != objectIdGeneration(id) ||
        slot.object == nullptr || slot.destroying) {
      return;
    }
    slot.destroying = true;
    LifecycleDispatch::invokeDestroy(slot.object.get());
  }

  Object* object = slots()[index].object.get();
  if (object == nullptr) {
    return;
  }

  if (isValid(object->m_parent_id)) {
    Object* parent = get(object->m_parent_id);
    if (parent != nullptr) {
      auto& children = parent->m_children;
      for (size_t i = 0; i < children.size(); ++i) {
        if (children[i] == id) {
          children.erase(children.begin() + static_cast<ptrdiff_t>(i));
          break;
        }
      }
    }
    object->m_parent_id = k_invalid_object_id;
  }

  eastl::vector<ObjectId> children = object->m_children;
  object->m_children.clear();
  for (ObjectId child_id : children) {
    destroy(child_id);
  }

  object = slots()[index].object.get();
  if (object != nullptr) {
    object->m_entity_id = k_invalid_entity_id;
  }

  Slot& slot = slots()[index];
  slot.object.reset();
  slot.occupied = false;
  slot.destroying = false;
  ++slot.generation;
  if (slot.generation == 0) {
    slot.generation = 1;
  }
}

void ObjectDB::forEach(ObjectVisitorFn fn) {
  if (fn == nullptr) {
    return;
  }
  const eastl::vector<ObjectId> ids = snapshotOccupiedIds();
  for (ObjectId id : ids) {
    Object* object = get(id);
    if (object != nullptr) {
      fn(object);
    }
  }
}

void ObjectDB::forEach(ObjectVisitorUserFn fn, void* user) {
  if (fn == nullptr) {
    return;
  }
  const eastl::vector<ObjectId> ids = snapshotOccupiedIds();
  for (ObjectId id : ids) {
    Object* object = get(id);
    if (object != nullptr) {
      fn(object, user);
    }
  }
}

void ObjectDB::setEntityStore(IEntityStore* store) { entityStore() = store; }

IEntityStore* ObjectDB::getEntityStore() { return entityStore(); }

}  // namespace Blunder
