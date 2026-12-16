#include "runtime/core/object/entity_store.h"
#include "runtime/core/object/object_db.h"

#include <cmath>
#include <cstdio>

#include "EASTL/vector.h"

#include <glm/gtc/quaternion.hpp>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

class FakeEntityStore final : public Blunder::IEntityStore {
 public:
  Blunder::EntityId createEntity(eastl::string name,
                                 const Blunder::Vec3& position,
                                 const Blunder::Quat& rotation,
                                 const Blunder::Vec3& scale,
                                 Blunder::EntityId parent_id) override {
    Entry entry;
    entry.name = eastl::move(name);
    entry.position = position;
    entry.rotation = rotation;
    entry.scale = scale;
    entry.parent_id = parent_id;
    m_entries.push_back(entry);
    return static_cast<Blunder::EntityId>(m_entries.size());
  }

  bool getTransform(Blunder::EntityId id, Blunder::Vec3& out_position,
                    Blunder::Quat& out_rotation,
                    Blunder::Vec3& out_scale) const override {
    if (!Blunder::isValid(id) ||
        id > static_cast<Blunder::EntityId>(m_entries.size())) {
      return false;
    }
    const Entry& entry = m_entries[id - 1u];
    out_position = entry.position;
    out_rotation = entry.rotation;
    out_scale = entry.scale;
    return true;
  }

  bool setTransform(Blunder::EntityId id, const Blunder::Vec3& position,
                    const Blunder::Quat& rotation,
                    const Blunder::Vec3& scale) override {
    if (!Blunder::isValid(id) ||
        id > static_cast<Blunder::EntityId>(m_entries.size())) {
      return false;
    }
    Entry& entry = m_entries[id - 1u];
    entry.position = position;
    entry.rotation = rotation;
    entry.scale = scale;
    ++dirty_count;
    return true;
  }

  void markTransformsDirty() override { ++dirty_count; }

  int dirty_count{0};

 private:
  struct Entry {
    eastl::string name;
    Blunder::Vec3 position{0.0f};
    Blunder::Quat rotation{glm::identity<Blunder::Quat>()};
    Blunder::Vec3 scale{1.0f, 1.0f, 1.0f};
    Blunder::EntityId parent_id{Blunder::k_invalid_entity_id};
  };
  eastl::vector<Entry> m_entries;
};

}  // namespace

int main() {
  using namespace Blunder;

  ObjectDB::clear();

  expect_true("invalid id is invalid", !isValid(k_invalid_object_id));

  const ObjectId id = ObjectDB::create();
  expect_true("create returns valid id", isValid(id));

  Object* obj = ObjectDB::get(id);
  expect_true("get resolves object", obj != nullptr);
  if (obj != nullptr) {
    expect_true("object id matches", obj->getId() == id);
    obj->setName("Root");
    expect_true("name set", obj->getName() == "Root");
    expect_true("enabled by default", obj->isEnabled());
  }

  const ObjectId child_id = ObjectDB::create();
  Object* child = ObjectDB::get(child_id);
  Object* parent = ObjectDB::get(id);
  expect_true("child exists", child != nullptr && parent != nullptr);
  if (child != nullptr && parent != nullptr) {
    child->setParent(parent);
    expect_true("child parent id", child->getParentId() == id);
    expect_true("parent has child", parent->getChildCount() == 1u);
    expect_true("parent child id", parent->getChildId(0) == child_id);
  }

  if (obj != nullptr) {
    int peer_token = 42;
    expect_true("no behaviours by default", obj->getBehaviourCount() == 0);
    BehaviourId bid = obj->addBehaviour("TestPeer");
    expect_true("behaviour added", isValidBehaviourId(bid));
    expect_true("no peer by default",
                obj->getBehaviourScriptPeer(bid) == nullptr);
    obj->setBehaviourScriptPeer(bid, &peer_token);
    expect_true("peer set",
                obj->getBehaviourScriptPeer(bid) == &peer_token);
    obj->setBehaviourScriptPeer(bid, nullptr);
    expect_true("peer cleared",
                obj->getBehaviourScriptPeer(bid) == nullptr);
  }

  FakeEntityStore store;
  ObjectDB::setEntityStore(&store);
  Object* lazy = ObjectDB::get(ObjectDB::create());
  expect_true("lazy object", lazy != nullptr);
  if (lazy != nullptr) {
    expect_true("no entity before write", !lazy->hasEntity());
    lazy->setPosition(Vec3(1.0f, 2.0f, 3.0f));
    expect_true("entity after position write", lazy->hasEntity());
    expect_true("position round-trip",
                lazy->getPosition() == Vec3(1.0f, 2.0f, 3.0f));
    expect_true("store marked dirty", store.dirty_count >= 1);

    const Quat yaw =
        glm::angleAxis(glm::radians(45.0f), Vec3(0.0f, 0.0f, 1.0f));
    lazy->setRotation(yaw);
    lazy->setPosition(Vec3(4.0f, 5.0f, 6.0f));
    expect_true("position after rotation write",
                lazy->getPosition() == Vec3(4.0f, 5.0f, 6.0f));
    const Quat got = lazy->getRotation();
    expect_true("rotation survives position write",
                std::fabs(got.x - yaw.x) < 1e-5f &&
                    std::fabs(got.y - yaw.y) < 1e-5f &&
                    std::fabs(got.z - yaw.z) < 1e-5f &&
                    std::fabs(got.w - yaw.w) < 1e-5f);

    lazy->setRotation(Quat(0.0f, 0.0f, 0.0f, 0.0f));
    const Quat identity = glm::identity<Quat>();
    const Quat after_zero = lazy->getRotation();
    expect_true("zero quat becomes identity",
                std::fabs(after_zero.x - identity.x) < 1e-5f &&
                    std::fabs(after_zero.y - identity.y) < 1e-5f &&
                    std::fabs(after_zero.z - identity.z) < 1e-5f &&
                    std::fabs(after_zero.w - identity.w) < 1e-5f);
  }

  ObjectDB::destroy(child_id);
  expect_true("destroyed child gone", ObjectDB::get(child_id) == nullptr);
  if (parent != nullptr) {
    expect_true("parent child list cleared", parent->getChildCount() == 0u);
  }

  ObjectDB::destroy(id);
  expect_true("destroyed parent gone", ObjectDB::get(id) == nullptr);

  ObjectDB::clear();

  {
    const int seed_count = 32;
    const int grow_count = 256;
    for (int i = 0; i < seed_count; ++i) {
      ObjectDB::create();
    }
    struct GrowWalk {
      int visited{0};
      int created{0};
    } grow;
    ObjectDB::forEach(
        [](Object* object, void* user) {
          auto* state = static_cast<GrowWalk*>(user);
          if (object == nullptr) {
            return;
          }
          ++state->visited;
          (void)object->hasEntity();
          (void)object->getId();
          if (state->visited != 1) {
            return;
          }
          for (int i = 0; i < grow_count; ++i) {
            ObjectDB::create();
            ++state->created;
          }
        },
        &grow);
    expect_true("forEach visits seed after create-during-walk",
                grow.visited == seed_count);
    expect_true("forEach grew db during walk", grow.created == grow_count);
  }

  ObjectDB::clear();

  {
    ObjectId keep = ObjectDB::create();
    ObjectId drop = ObjectDB::create();
    struct DestroyWalk {
      int visited{0};
      ObjectId drop{k_invalid_object_id};
    } walk;
    walk.drop = drop;
    ObjectDB::forEach(
        [](Object* object, void* user) {
          auto* state = static_cast<DestroyWalk*>(user);
          if (object == nullptr) {
            return;
          }
          ++state->visited;
          (void)object->hasEntity();
          if (state->visited == 1) {
            ObjectDB::destroy(state->drop);
          }
        },
        &walk);
    expect_true("forEach skips object destroyed during walk", walk.visited == 1);
    expect_true("destroyed id gone after walk", ObjectDB::get(drop) == nullptr);
    expect_true("kept id survives walk destroy", ObjectDB::get(keep) != nullptr);
  }

  ObjectDB::clear();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
