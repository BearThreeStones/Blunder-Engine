#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/transform_hierarchy.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_eq_u32(const char* label, uint32_t actual, uint32_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %u got %u\n", label, expected,
                 actual);
    ++g_failures;
  }
}

void expect_eq_size(const char* label, size_t actual, size_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %zu got %zu\n", label, expected,
                 actual);
    ++g_failures;
  }
}

Blunder::Mat4 reference_local(const Blunder::Vec3& p, const Blunder::Quat& q,
                              const Blunder::Vec3& s) {
  return glm::translate(Blunder::Mat4(1.0f), p) * glm::mat4_cast(q) *
         glm::scale(Blunder::Mat4(1.0f), s);
}

bool mat4_near(const Blunder::Mat4& a, const Blunder::Mat4& b, float eps) {
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      if (std::fabs(a[c][r] - b[c][r]) > eps) {
        return false;
      }
    }
  }
  return true;
}

void expect_mat4_near(const char* label, const Blunder::Mat4& actual,
                      const Blunder::Mat4& expected, float eps = 1e-4f) {
  if (!mat4_near(actual, expected, eps)) {
    std::fprintf(stderr,
                 "FAIL %s: mat4 mismatch\n"
                 "  actual[3]=(%.5f, %.5f, %.5f, %.5f) expected[3]=(%.5f, %.5f, %.5f, %.5f)\n",
                 label, actual[3][0], actual[3][1], actual[3][2], actual[3][3],
                 expected[3][0], expected[3][1], expected[3][2],
                 expected[3][3]);
    ++g_failures;
  }
}

Blunder::Mat4 reference_world(const Blunder::SceneInstance& scene,
                              Blunder::EntityId id) {
  using namespace Blunder;
  eastl::vector<EntityId> chain;
  EntityId cur = id;
  const size_t max_steps = scene.getEntityCount();
  while (isValid(cur) && chain.size() <= max_steps) {
    const Entity* e = scene.getEntity(cur);
    if (e == nullptr) {
      break;
    }
    chain.push_back(cur);
    cur = e->getParentId();
  }
  const Mat4 s2w = scene.getSceneToWorldMatrix();
  Mat4 world = s2w;
  for (size_t i = chain.size(); i > 0u; --i) {
    const Entity* e = scene.getEntity(chain[i - 1u]);
    if (!e->isEnabled()) {
      world = s2w;
      continue;
    }
    world = world * reference_local(e->getPosition(), e->getRotation(),
                                    e->getScale());
  }
  return world;
}

void verify_csr_invariants(const char* label,
                           const Blunder::SceneInstance& scene) {
  using namespace Blunder;
  const TransformHierarchy& h = scene.transformHierarchy();
  expect_true(label, !h.isTopologyDirty());

  const uint32_t slot_count = static_cast<uint32_t>(h.slotCount());
  const auto& sorted = h.depthSortedSlots();
  const auto& offsets = h.depthOffsets();

  size_t live_count = 0u;
  for (uint32_t s = 0u; s < slot_count; ++s) {
    if (h.isAlive(s)) {
      ++live_count;
    }
  }
  expect_eq_size("csr live count", sorted.size(), live_count);
  expect_eq_size("scene live count matches csr", scene.getEntityCount(),
                 live_count);

  if (live_count == 0u) {
    expect_true("csr empty offsets", offsets.empty());
    return;
  }

  expect_eq_size("csr offsets len", offsets.size(),
                 static_cast<size_t>(h.maxDepth()) + 2u);
  expect_eq_u32("csr offsets[0]==0", offsets[0], 0u);
  expect_eq_u32("csr offsets.back()==live", offsets.back(),
                static_cast<uint32_t>(live_count));

  eastl::vector<uint8_t> seen(slot_count, 0u);
  for (uint32_t d = 0u; d <= h.maxDepth(); ++d) {
    expect_true("csr monotonic offsets", offsets[d] <= offsets[d + 1u]);
    for (uint32_t i = offsets[d]; i < offsets[d + 1u]; ++i) {
      const uint32_t s = sorted[i];
      expect_true("csr slot in range", s < slot_count);
      expect_true("csr slot alive", h.isAlive(s));
      expect_true("csr slot unique", seen[s] == 0u);
      seen[s] = 1u;
      expect_eq_u32("csr slot depth matches bucket", h.depth(s), d);
      const uint32_t p = h.parentSlot(s);
      if (p != TransformHierarchy::k_invalid_slot && p < slot_count &&
          h.isAlive(p)) {
        expect_eq_u32("csr child depth == parent+1", h.depth(s),
                      h.depth(p) + 1u);
      } else {
        expect_eq_u32("csr root depth == 0", d, 0u);
      }
    }
  }
}

void verify_all_worlds_match_reference(const char* label,
                                       const Blunder::SceneInstance& scene,
                                       float eps = 1e-4f) {
  scene.forEachEntity([&](Blunder::EntityId id, const Blunder::Entity&) {
    expect_mat4_near(label, scene.getWorldMatrix(id),
                     reference_world(scene, id), eps);
  });
}

uint32_t xorshift32(uint32_t& state) {
  state ^= state << 13u;
  state ^= state >> 17u;
  state ^= state << 5u;
  return state;
}

void test_deep_hierarchy(uint32_t depth_count) {
  using namespace Blunder;
  SceneInstance scene;
  eastl::vector<EntityId> chain;
  chain.reserve(depth_count);

  EntityId parent = k_invalid_entity_id;
  for (uint32_t i = 0u; i < depth_count; ++i) {
    char name[32];
    std::snprintf(name, sizeof(name), "N%u", i);
    const Quat rot =
        glm::angleAxis(0.01f, glm::normalize(Vec3(0.0f, 0.0f, 1.0f)));
    const EntityId id =
        scene.createEntity(name, Vec3(1.0f, 0.25f, -0.5f), rot, Vec3(1.0f),
                           parent);
    chain.push_back(id);
    parent = id;
  }

  scene.ensureWorldMatrices();
  expect_true("deep clean", !scene.isWorldMatricesDirty());
  expect_eq_u32("deep maxDepth", scene.transformHierarchy().maxDepth(),
                depth_count - 1u);
  expect_eq_u32("deep leaf depth", scene.getEntityDepth(chain.back()),
                depth_count - 1u);
  verify_csr_invariants("deep csr", scene);
  verify_all_worlds_match_reference("deep world", scene, 2e-3f);

  // Move the root on a clean scene and verify full chain updates immediately.
  scene.setTransform(chain[0], Vec3(10.0f, -5.0f, 3.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  expect_true("deep stays clean after setTransform",
              !scene.isWorldMatricesDirty());
  expect_true("deep hierarchy not dirty",
              !scene.transformHierarchy().isAnyDirty());
  verify_all_worlds_match_reference("deep after root move", scene, 2e-3f);
}

void test_dynamic_reparenting() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId r0 =
      scene.createEntity("R0", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
  EntityId cur = r0;
  for (int i = 1; i <= 5; ++i) {
    char name[16];
    std::snprintf(name, sizeof(name), "C%d", i);
    cur = scene.createEntity(name, Vec3(0, 1, 0), glm::identity<Quat>(),
                             Vec3(1), cur);
  }
  const EntityId leaf5 = cur;
  const EntityId moved =
      scene.createEntity("Moved", Vec3(2, 3, 4), glm::identity<Quat>(),
                         Vec3(1));
  const EntityId moved_child =
      scene.createEntity("MovedChild", Vec3(0, 0, 5), glm::identity<Quat>(),
                         Vec3(1), moved);

  scene.ensureWorldMatrices();
  expect_eq_u32("moved initial depth 0", scene.getEntityDepth(moved), 0u);
  expect_eq_u32("moved_child initial depth 1",
                scene.getEntityDepth(moved_child), 1u);

  // Depth 0 -> depth 6 (under leaf5 at depth 5).
  expect_true("reparent deeper", scene.setEntityParent(moved, leaf5));
  expect_eq_u32("moved depth before ensure", scene.getEntityDepth(moved), 6u);
  expect_eq_u32("moved_child depth before ensure",
                scene.getEntityDepth(moved_child), 7u);
  scene.ensureWorldMatrices();
  expect_eq_u32("moved depth 6", scene.getEntityDepth(moved), 6u);
  expect_eq_u32("moved_child depth 7", scene.getEntityDepth(moved_child), 7u);
  verify_csr_invariants("reparent deeper csr", scene);
  verify_all_worlds_match_reference("reparent deeper world", scene);

  // Dirty a node at depth 7, then reparent its subtree shallower to depth 0.
  // Regression test for stale m_dirty_min_depth skipping depth 0!
  scene.getEntity(moved)->setPosition(Vec3(-7.0f, 8.0f, -9.0f));
  scene.markTransformsDirty();
  expect_true("reparent shallower",
              scene.setEntityParent(moved, k_invalid_entity_id));
  scene.ensureWorldMatrices();
  expect_eq_u32("moved depth 0", scene.getEntityDepth(moved), 0u);
  expect_eq_u32("moved_child depth 1", scene.getEntityDepth(moved_child), 1u);
  verify_csr_invariants("reparent shallower csr", scene);
  verify_all_worlds_match_reference("reparent shallower world", scene);

  // Reparent back to depth 1.
  expect_true("reparent mid", scene.setEntityParent(moved, r0));
  scene.ensureWorldMatrices();
  expect_eq_u32("moved depth 1", scene.getEntityDepth(moved), 1u);
  expect_eq_u32("moved_child depth 2", scene.getEntityDepth(moved_child), 2u);
  verify_csr_invariants("reparent mid csr", scene);
  verify_all_worlds_match_reference("reparent mid world", scene);
}

void test_destroy_detach_and_slot_reuse() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId root =
      scene.createEntity("Root", Vec3(10, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId mid = scene.createEntity("Mid", Vec3(0, 5, 0),
                                          glm::identity<Quat>(), Vec3(1), root);
  const EntityId child = scene.createEntity("Child", Vec3(0, 0, 2),
                                            glm::identity<Quat>(), Vec3(1), mid);
  const EntityId grand = scene.createEntity(
      "Grand", Vec3(1, 1, 1), glm::identity<Quat>(), Vec3(1), child);
  const EntityId leaf = scene.createEntity("Leaf", Vec3(3, 0, 0),
                                           glm::identity<Quat>(), Vec3(1), root);

  scene.ensureWorldMatrices();
  expect_true("clean before leaf destroy", !scene.isWorldMatricesDirty());
  expect_true("destroy leaf", scene.destroyEntity(leaf));
  expect_true("leaf destroy keeps clean", !scene.isWorldMatricesDirty());
  expect_true("stale leaf rejected", !scene.isValidEntity(leaf));

  // Destroy mid -> child detached to depth 0, grand shifts to depth 1.
  expect_true("destroy mid", scene.destroyEntity(mid));
  expect_true("mid destroy marks dirty", scene.isWorldMatricesDirty());
  scene.ensureWorldMatrices();
  expect_eq_u32("child depth 0 after detach", scene.getEntityDepth(child), 0u);
  expect_eq_u32("grand depth 1 after detach", scene.getEntityDepth(grand), 1u);
  verify_csr_invariants("after detach csr", scene);
  verify_all_worlds_match_reference("after detach world", scene);

  // Reuse mid's slot under grand (depth 2).
  const EntityId reused = scene.createEntity(
      "Reused", Vec3(4, 5, 6), glm::identity<Quat>(), Vec3(1), grand);
  expect_eq_u32("reused slot matches mid", entitySlotIndex(reused),
                entitySlotIndex(mid));
  expect_true("stale mid still invalid", !scene.isValidEntity(mid));
  scene.ensureWorldMatrices();
  expect_eq_u32("reused depth 2", scene.getEntityDepth(reused), 2u);
  verify_csr_invariants("after reuse csr", scene);
  verify_all_worlds_match_reference("after reuse world", scene);
}

void test_soft_delete_and_restore() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId root =
      scene.createEntity("Root", Vec3(5, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId child = scene.createEntity("Child", Vec3(0, 7, 0),
                                            glm::identity<Quat>(), Vec3(1), root);
  MeshRendererComponent mr{};
  scene.setMeshRenderer(root, mr);
  scene.setMeshRenderer(child, mr);
  scene.ensureWorldMatrices();
  (void)scene.consumeChangedMeshWorldIds();

  expect_true("softDelete root", scene.softDeleteEntity(root));
  scene.ensureWorldMatrices();
  expect_mat4_near("tombstoned root == s2w", scene.getWorldMatrix(root),
                   scene.getSceneToWorldMatrix());
  expect_mat4_near("child under tombstoned root", scene.getWorldMatrix(child),
                   reference_world(scene, child));
  const eastl::vector<EntityId> omitted_changes =
      scene.consumeChangedMeshWorldIds();
  expect_eq_size("omitted entities excluded from mesh change queue",
                 omitted_changes.size(), 0u);

  expect_true("restore root", scene.restoreEntity(root));
  scene.ensureWorldMatrices();
  verify_csr_invariants("restore csr", scene);
  verify_all_worlds_match_reference("restore world", scene);
  const eastl::vector<EntityId> restored_changes =
      scene.consumeChangedMeshWorldIds();
  expect_true("restore emits mesh world changes", !restored_changes.empty());
}

void test_incremental_vs_full_equivalence() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId a = scene.createEntity(
      "A", Vec3(1, 2, 3),
      glm::angleAxis(0.4f, glm::normalize(Vec3(0, 1, 0))), Vec3(2, 1, 0.5f));
  const EntityId b = scene.createEntity(
      "B", Vec3(-2, 4, 1),
      glm::angleAxis(0.9f, glm::normalize(Vec3(1, 0, 1))), Vec3(1, 3, 1), a);
  const EntityId c = scene.createEntity(
      "C", Vec3(0, 0, -5),
      glm::angleAxis(-0.6f, glm::normalize(Vec3(0, 0, 1))), Vec3(0.5f, 2, 3),
      b);
  const EntityId d = scene.createEntity("D", Vec3(9, 8, 7),
                                        glm::identity<Quat>(), Vec3(1));

  scene.ensureWorldMatrices();
  verify_all_worlds_match_reference("inc initial", scene);

  // Mix setTransform, direct Entity* + markTransformsDirty, reparent, and root.
  scene.setTransform(b, Vec3(3, -1, 2),
                     glm::angleAxis(1.2f, glm::normalize(Vec3(0, 1, 1))),
                     Vec3(1.5f, 0.75f, 2.0f));
  scene.getEntity(a)->setPosition(Vec3(-4, 5, -6));
  scene.markTransformsDirty();
  scene.ensureWorldMatrices();
  verify_all_worlds_match_reference("inc after direct edit", scene);

  scene.setEntityParent(d, c);
  scene.ensureWorldMatrices();
  verify_all_worlds_match_reference("inc after reparent", scene);

  scene.setRootTransform(
      Vec3(10, -20, 30),
      glm::angleAxis(0.7f, glm::normalize(Vec3(1, 1, 0))),
      Vec3(1.2f, 0.8f, 1.5f));
  scene.ensureWorldMatrices();
  verify_all_worlds_match_reference("inc after root transform", scene);
}

void test_cycle_detection() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId a =
      scene.createEntity("A", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId b = scene.createEntity("B", Vec3(2, 0, 0),
                                        glm::identity<Quat>(), Vec3(1), a);
  const EntityId c = scene.createEntity("C", Vec3(3, 0, 0),
                                        glm::identity<Quat>(), Vec3(1), b);

  expect_true("self parent rejected", !scene.setEntityParent(a, a));
  expect_true("cycle parent rejected", !scene.setEntityParent(a, c));
  expect_eq_u32("a remains root", scene.getEntity(a)->getParentId(),
                k_invalid_entity_id);
  expect_eq_u32("c remains under b", scene.getEntity(c)->getParentId(), b);

  // Cyclic Scene instantiate: A -> B -> C -> A.
  Scene asset;
  SceneEntityDefinition da;
  da.name = "A";
  da.parent_name = "C";
  SceneEntityDefinition db;
  db.name = "B";
  db.parent_name = "A";
  SceneEntityDefinition dc;
  dc.name = "C";
  dc.parent_name = "B";
  asset.getEntities().push_back(da);
  asset.getEntities().push_back(db);
  asset.getEntities().push_back(dc);

  SceneInstance cyclic_scene;
  expect_true("cyclic instantiate terminates", cyclic_scene.instantiate(asset));
  verify_csr_invariants("cyclic instantiate csr", cyclic_scene);
  verify_all_worlds_match_reference("cyclic instantiate world", cyclic_scene);
}

void test_non_uniform_scale_rotation_translation() {
  using namespace Blunder;
  const Vec3 p(3.25f, -7.5f, 11.125f);
  const Quat q = glm::normalize(glm::angleAxis(
      1.37f, glm::normalize(Vec3(0.3f, -0.8f, 0.5f))));
  const Vec3 s(-2.5f, 0.4f, 3.75f);  // Includes mirror scale.
  expect_mat4_near("composeLocalMatrix parity", composeLocalMatrix(p, q, s),
                   reference_local(p, q, s), 1e-5f);

  const Mat4 m1 = composeLocalMatrix(
      Vec3(1.0f, 2.0f, -3.0f),
      glm::angleAxis(0.55f, glm::normalize(Vec3(1.0f, 0.2f, -0.4f))),
      Vec3(2.0f, -1.5f, 0.5f));
  const Mat4 m2 = composeLocalMatrix(p, q, s);
  expect_mat4_near("multiplyMat4Simd parity", multiplyMat4Simd(m1, m2), m1 * m2,
                   1e-5f);

  SceneInstance scene;
  scene.setRootTransform(
      Vec3(-3.0f, 2.0f, 4.0f),
      glm::angleAxis(-0.42f, glm::normalize(Vec3(0.0f, 1.0f, 1.0f))),
      Vec3(0.5f, 2.0f, -1.0f));
  const EntityId a = scene.createEntity("A", p, q, s);
  scene.createEntity(
      "B", Vec3(1.5f, -2.5f, 3.5f),
      glm::angleAxis(2.1f, glm::normalize(Vec3(-1.0f, 0.5f, 0.25f))),
      Vec3(4.0f, 0.25f, -0.75f), a);
  scene.ensureWorldMatrices();
  verify_all_worlds_match_reference("non-uniform TRS world", scene, 1e-4f);
}

void test_change_queues() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId root =
      scene.createEntity("Root", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId child = scene.createEntity("Child", Vec3(1, 0, 0),
                                            glm::identity<Quat>(), Vec3(1), root);
  const EntityId other =
      scene.createEntity("Other", Vec3(9, 0, 0), glm::identity<Quat>(), Vec3(1));

  MeshRendererComponent mr{};
  ColliderComponent col{};
  scene.setMeshRenderer(root, mr);
  scene.setMeshRenderer(child, mr);
  scene.setCollider(child, col);
  scene.setMeshRenderer(other, mr);

  scene.ensureWorldMatrices();
  (void)scene.consumePhysicsDirty();
  (void)scene.consumeChangedMeshWorldIds();
  (void)scene.consumeChangedColliderWorldIds();
  const uint64_t gen0 = scene.meshWorldGeneration();

  // No-op setTransform emits nothing.
  scene.setTransform(root, Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
  expect_eq_size("noop mesh changes 0",
                 scene.consumeChangedMeshWorldIds().size(), 0u);
  expect_eq_size("noop collider changes 0",
                 scene.consumeChangedColliderWorldIds().size(), 0u);
  expect_true("noop gen unchanged", scene.meshWorldGeneration() == gen0);

  // Clean setTransform updates both mesh & collider queues immediately.
  scene.setTransform(root, Vec3(5, 0, 0), glm::identity<Quat>(), Vec3(1));
  const auto mesh_q = scene.consumeChangedMeshWorldIds();
  const auto col_q = scene.consumeChangedColliderWorldIds();
  expect_eq_size("setTransform mesh changes 2", mesh_q.size(), 2u);
  expect_eq_size("setTransform collider changes 1", col_q.size(), 1u);
  expect_eq_u32("collider change is child", col_q[0], child);
  expect_true("meshWorldGeneration bumped",
              scene.meshWorldGeneration() > gen0);

  eastl::vector<EntityId> since_ids;
  expect_true("collectMeshWorldChangesSince ok",
              scene.collectMeshWorldChangesSince(gen0, since_ids));
  expect_eq_size("since_ids has 2 entries", since_ids.size(), 2u);

  // Direct Entity* mutation + markTransformsDirty updates both queues too.
  scene.getEntity(child)->setPosition(Vec3(2, 3, 4));
  scene.markTransformsDirty();
  scene.ensureWorldMatrices();
  const auto mesh_q2 = scene.consumeChangedMeshWorldIds();
  const auto col_q2 = scene.consumeChangedColliderWorldIds();
  expect_eq_size("direct edit mesh changes 1", mesh_q2.size(), 1u);
  expect_eq_u32("direct edit mesh id == child", mesh_q2[0], child);
  expect_eq_size("direct edit collider changes 1", col_q2.size(), 1u);
  expect_eq_u32("direct edit collider id == child", col_q2[0], child);

  // Destroy removes queued handle cleanly.
  scene.setTransform(other, Vec3(10, 0, 0), glm::identity<Quat>(), Vec3(1));
  expect_true("destroy other", scene.destroyEntity(other));
  const auto mesh_q3 = scene.consumeChangedMeshWorldIds();
  expect_eq_size("destroyed entity filtered from queue", mesh_q3.size(), 0u);
}

void test_sibling_order_preservation() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId root =
      scene.createEntity("Root", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId c1 =
      scene.createEntity("C1", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1),
                         root);
  const EntityId c2 =
      scene.createEntity("C2", Vec3(2, 0, 0), glm::identity<Quat>(), Vec3(1),
                         root);
  const EntityId c3 =
      scene.createEntity("C3", Vec3(3, 0, 0), glm::identity<Quat>(), Vec3(1),
                         root);
  const EntityId c4 =
      scene.createEntity("C4", Vec3(4, 0, 0), glm::identity<Quat>(), Vec3(1));

  auto collect_children = [&]() {
    eastl::vector<eastl::string> names;
    scene.forEachChild(root, [&](EntityId, const Entity& e) {
      names.push_back(e.getName());
    });
    return names;
  };

  auto n0 = collect_children();
  expect_eq_size("initial 3 children", n0.size(), 3u);
  expect_true("order C1,C2,C3",
              n0[0] == "C1" && n0[1] == "C2" && n0[2] == "C3");

  // Destroy middle sibling C2 -> C1, C3.
  expect_true("destroy c2", scene.destroyEntity(c2));
  auto n1 = collect_children();
  expect_eq_size("2 children after destroy", n1.size(), 2u);
  expect_true("order C1,C3", n1[0] == "C1" && n1[1] == "C3");

  // Reparent C4 under root -> appends at tail: C1, C3, C4.
  expect_true("reparent c4", scene.setEntityParent(c4, root));
  auto n2 = collect_children();
  expect_eq_size("3 children after reparent", n2.size(), 3u);
  expect_true("order C1,C3,C4",
              n2[0] == "C1" && n2[1] == "C3" && n2[2] == "C4");

  // Soft-delete and restore C3 preserves order.
  expect_true("softDelete c3", scene.softDeleteEntity(c3));
  expect_true("restore c3", scene.restoreEntity(c3));
  auto n3 = collect_children();
  expect_eq_size("3 children after restore", n3.size(), 3u);
  expect_true("order still C1,C3,C4",
              n3[0] == "C1" && n3[1] == "C3" && n3[2] == "C4");
  (void)c1;
}

void test_large_scale_determinism() {
  using namespace Blunder;
  constexpr size_t kEntityCount = 8000u;
  constexpr uint32_t kDepthCount = 6u;
  SceneInstance scene;
  eastl::vector<EntityId> ids;
  ids.reserve(kEntityCount);

  uint32_t rng = 0x12345678u;
  auto rand_range = [&](float lo, float hi) {
    const float t = static_cast<float>(xorshift32(rng) & 0xFFFFu) / 65535.0f;
    return lo + (hi - lo) * t;
  };

  for (size_t i = 0u; i < kEntityCount; ++i) {
    EntityId parent = k_invalid_entity_id;
    if (i > 0u && (i % 10u) != 0u) {
      const size_t parent_idx =
          (i - 1u) >= (kDepthCount * 10u)
              ? (i - 1u - (xorshift32(rng) % kDepthCount))
              : (i - 1u);
      parent = ids[parent_idx];
    }
    const Vec3 pos(rand_range(-5.0f, 5.0f), rand_range(-5.0f, 5.0f),
                   rand_range(-5.0f, 5.0f));
    const Quat rot = glm::angleAxis(
        rand_range(-0.5f, 0.5f),
        glm::normalize(Vec3(rand_range(-1.0f, 1.0f), rand_range(-1.0f, 1.0f),
                            rand_range(-1.0f, 1.0f) + 0.01f)));
    const Vec3 scl(rand_range(0.8f, 1.2f), rand_range(0.8f, 1.2f),
                   rand_range(0.8f, 1.2f));
    char name[24];
    std::snprintf(name, sizeof(name), "E%zu", i);
    ids.push_back(scene.createEntity(name, pos, rot, scl, parent));
  }

  scene.ensureWorldMatrices();
  verify_csr_invariants("large initial csr", scene);
  verify_all_worlds_match_reference("large initial world", scene, 2e-3f);

  // Partial destroy + slot reuse.
  for (size_t i = 50u; i < 450u; i += 2u) {
    scene.destroyEntity(ids[i]);
    ids[i] = k_invalid_entity_id;
  }
  for (size_t i = 50u; i < 450u; i += 2u) {
    const EntityId parent = ids[i % 20u];
    char name[24];
    std::snprintf(name, sizeof(name), "R%zu", i);
    ids[i] = scene.createEntity(name, Vec3(1.0f, -1.0f, 0.5f),
                                glm::identity<Quat>(), Vec3(1.0f), parent);
  }
  scene.ensureWorldMatrices();
  verify_csr_invariants("large reuse csr", scene);

  // 20 incremental dirty rounds, 100 moving entities per round.
  for (int round = 0; round < 20; ++round) {
    for (int m = 0; m < 100; ++m) {
      const size_t idx = xorshift32(rng) % ids.size();
      const EntityId id = ids[idx];
      if (!scene.isValidEntity(id)) {
        continue;
      }
      scene.getEntity(id)->setPosition(
          Vec3(rand_range(-10.0f, 10.0f), rand_range(-10.0f, 10.0f),
               rand_range(-10.0f, 10.0f)));
    }
    scene.markTransformsDirty();
    scene.ensureWorldMatrices();
  }
  verify_csr_invariants("large post-rounds csr", scene);
  verify_all_worlds_match_reference("large post-rounds world", scene, 2e-3f);
}

void test_parent_scene_root_transform_and_incremental() {
  using namespace Blunder;
  SceneInstance parent_scene;
  SceneInstance child_scene;
  child_scene.setParent(&parent_scene);

  const EntityId e = child_scene.createEntity(
      "ChildEntity", Vec3(1.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  const EntityId other = child_scene.createEntity(
      "OtherEntity", Vec3(5.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  MeshRendererComponent mr{};
  child_scene.setMeshRenderer(e, mr);
  child_scene.setMeshRenderer(other, mr);
  child_scene.ensureWorldMatrices();
  (void)child_scene.consumeChangedMeshWorldIds();

  expect_mat4_near("child initial world T(1,0,0)", child_scene.getWorldMatrix(e),
                   reference_local(Vec3(1.0f, 0.0f, 0.0f),
                                   glm::identity<Quat>(), Vec3(1.0f)));

  // H1 regression: moving parent SceneInstance then markTransformsDirty() +
  // ensureWorldMatrices() must update child world matrices.
  parent_scene.setRootTransform(Vec3(100.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                                Vec3(1.0f, 1.0f, 1.0f));
  child_scene.markTransformsDirty();
  child_scene.ensureWorldMatrices();
  expect_mat4_near("child world after parent root move T(101,0,0)",
                   child_scene.getWorldMatrix(e),
                   reference_local(Vec3(101.0f, 0.0f, 0.0f),
                                   glm::identity<Quat>(), Vec3(1.0f)));
  expect_mat4_near("other world after parent root move T(105,0,0)",
                   child_scene.getWorldMatrix(other),
                   reference_local(Vec3(105.0f, 0.0f, 0.0f),
                                   glm::identity<Quat>(), Vec3(1.0f)));
  expect_eq_size("parent root move notifies both meshes",
                 child_scene.consumeChangedMeshWorldIds().size(), 2u);

  // Incremental propagation preserved when scene_to_world is unchanged.
  child_scene.getEntity(e)->setPosition(Vec3(2.0f, 0.0f, 0.0f));
  child_scene.markTransformsDirty();
  child_scene.ensureWorldMatrices();
  const auto inc_changes = child_scene.consumeChangedMeshWorldIds();
  expect_eq_size("unchanged s2w incremental notifies only moved mesh",
                 inc_changes.size(), 1u);
  expect_eq_u32("unchanged s2w moved mesh id == e", inc_changes[0], e);
  expect_mat4_near("child world after incremental move T(102,0,0)",
                   child_scene.getWorldMatrix(e),
                   reference_local(Vec3(102.0f, 0.0f, 0.0f),
                                   glm::identity<Quat>(), Vec3(1.0f)));

  // clear() resets cached scene_to_world so re-populated entities propagate.
  child_scene.clear();
  const EntityId e2 = child_scene.createEntity(
      "Rebuilt", Vec3(3.0f, 0.0f, 0.0f), glm::identity<Quat>(), Vec3(1.0f));
  child_scene.ensureWorldMatrices();
  expect_mat4_near("post-clear world uses parent s2w T(103,0,0)",
                   child_scene.getWorldMatrix(e2),
                   reference_local(Vec3(103.0f, 0.0f, 0.0f),
                                   glm::identity<Quat>(), Vec3(1.0f)));
}

void test_set_transform_dirty_and_root_transform() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId root =
      scene.createEntity("Root", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId child = scene.createEntity(
      "Child", Vec3(0, 2, 0), glm::identity<Quat>(), Vec3(1), root);
  const EntityId grand = scene.createEntity(
      "Grand", Vec3(0, 0, 3), glm::identity<Quat>(), Vec3(1), child);
  MeshRendererComponent mr{};
  ColliderComponent col{};
  scene.setMeshRenderer(root, mr);
  scene.setMeshRenderer(child, mr);
  scene.setMeshRenderer(grand, mr);
  scene.setCollider(child, col);
  scene.setCollider(grand, col);

  scene.ensureWorldMatrices();
  (void)scene.consumePhysicsDirty();
  (void)scene.consumeChangedMeshWorldIds();
  (void)scene.consumeChangedColliderWorldIds();

  // Direct edit to ancestor + markTransformsDirty, then setTransform(child)
  // before ensureWorldMatrices().
  scene.getEntity(root)->setPosition(Vec3(10, 0, 0));
  scene.markTransformsDirty();
  expect_true("setTransform on dirty scene succeeds",
              scene.setTransform(child, Vec3(0, 20, 0), glm::identity<Quat>(),
                                 Vec3(1)));
  expect_mat4_near("dirty setTransform child world immediate",
                   scene.getWorldMatrix(child),
                   reference_world(scene, child));
  expect_mat4_near("dirty setTransform grand world immediate",
                   scene.getWorldMatrix(grand),
                   reference_world(scene, grand));

  const auto mesh_before = scene.consumeChangedMeshWorldIds();
  const auto col_before = scene.consumeChangedColliderWorldIds();
  expect_eq_size("dirty setTransform mesh changes == 2 (child, grand)",
                 mesh_before.size(), 2u);
  expect_eq_size("dirty setTransform collider changes == 2 (child, grand)",
                 col_before.size(), 2u);

  // Subsequent ensureWorldMatrices() updates root and must NOT duplicate
  // notifications for child/grand whose world matrices already match.
  scene.ensureWorldMatrices();
  const auto mesh_after = scene.consumeChangedMeshWorldIds();
  const auto col_after = scene.consumeChangedColliderWorldIds();
  expect_eq_size("ensure after dirty setTransform notifies only root",
                 mesh_after.size(), 1u);
  expect_eq_u32("ensure after dirty setTransform root id", mesh_after[0], root);
  expect_eq_size("ensure after dirty setTransform no duplicate collider",
                 col_after.size(), 0u);
  verify_all_worlds_match_reference("after dirty setTransform ensure", scene);

  // localEquals mismatch path: direct Entity* edit followed by setTransform to
  // the exact same position Entity already holds (but hierarchy still has old).
  scene.getEntity(child)->setPosition(Vec3(5, 6, 7));
  scene.markTransformsDirty();
  expect_true("setTransform localEquals mismatch succeeds",
              scene.setTransform(child, Vec3(5, 6, 7), glm::identity<Quat>(),
                                 Vec3(1)));
  expect_mat4_near("localEquals mismatch child world immediate",
                   scene.getWorldMatrix(child),
                   reference_world(scene, child));
  scene.ensureWorldMatrices();
  verify_all_worlds_match_reference("localEquals mismatch after ensure", scene);

  // Clean scene with non-identity root transform: setTransform on root.
  scene.setRootTransform(
      Vec3(-4.0f, 8.0f, 12.0f),
      glm::angleAxis(0.5f, glm::normalize(Vec3(0.0f, 0.0f, 1.0f))),
      Vec3(2.0f, 0.5f, 1.5f));
  scene.ensureWorldMatrices();
  expect_true("setTransform root with non-identity s2w",
              scene.setTransform(root, Vec3(3.0f, -2.0f, 1.0f),
                                 glm::identity<Quat>(), Vec3(1.0f)));
  expect_true("scene remains clean after root setTransform",
              !scene.isWorldMatricesDirty());
  verify_all_worlds_match_reference("root setTransform non-identity s2w",
                                    scene);
}

void test_transform_hierarchy_direct() {
  using namespace Blunder;
  const Quat id = glm::identity<Quat>();
  const Vec3 one(1.0f);
  const Mat4 mat_id(1.0f);
  auto noop = [](uint32_t, const Mat4&, const Mat4&) {};

  // reserve() and sparse createSlot().
  {
    TransformHierarchy h;
    h.reserve(16u);
    h.createSlot(TransformHierarchy::k_invalid_slot, Vec3(0), id, one,
                 TransformHierarchy::k_invalid_slot);
    expect_eq_size("createSlot k_invalid_slot ignored", h.slotCount(), 0u);

    h.createSlot(0u, Vec3(1, 0, 0), id, one,
                 TransformHierarchy::k_invalid_slot);
    h.createSlot(5u, Vec3(0, 2, 0), id, one, 0u);
    expect_eq_size("sparse slotCount == 6", h.slotCount(), 6u);
    expect_true("sparse gap slot 3 not alive", !h.isAlive(3u));
    expect_true("sparse slot 5 alive", h.isAlive(5u));

    // setParentSlot no-op preserves clean topology after propagate.
    h.propagate(mat_id, true, noop);
    expect_true("sparse topology clean", !h.isTopologyDirty());
    h.setParentSlot(5u, 0u);
    expect_true("unchanged setParentSlot keeps topology clean",
                !h.isTopologyDirty());
    expect_true("unchanged setParentSlot keeps dirty false", !h.isAnyDirty());
    expect_mat4_near("sparse slot 5 world", h.worldMatrix(5u),
                     reference_local(Vec3(1, 2, 0), id, one));

    h.clear();
    expect_eq_size("clear empties slots", h.slotCount(), 0u);
    expect_true("clear resets topology dirty", !h.isTopologyDirty());
    expect_true("clear resets any dirty", !h.isAnyDirty());
  }

  // H2: destroySlot of a parent with undetached child + grandchild, then slot
  // reuse must NOT re-adopt the child.
  {
    TransformHierarchy h;
    h.createSlot(0u, Vec3(10, 0, 0), id, one,
                 TransformHierarchy::k_invalid_slot);
    h.createSlot(1u, Vec3(1, 0, 0), id, one, 0u);
    h.createSlot(2u, Vec3(0, 3, 0), id, one, 1u);
    h.propagate(mat_id, true, noop);
    expect_mat4_near("h2 initial child world", h.worldMatrix(1u),
                     reference_local(Vec3(11, 0, 0), id, one));
    expect_mat4_near("h2 initial grand world", h.worldMatrix(2u),
                     reference_local(Vec3(11, 3, 0), id, one));

    h.destroySlot(0u);
    h.propagate(mat_id, true, noop);
    expect_eq_u32("h2 dangling parent cleared", h.parentSlot(1u),
                  TransformHierarchy::k_invalid_slot);
    expect_eq_u32("h2 detached child depth 0", h.depth(1u), 0u);
    expect_eq_u32("h2 grandchild depth 1", h.depth(2u), 1u);
    expect_mat4_near("h2 detached child world updated", h.worldMatrix(1u),
                     reference_local(Vec3(1, 0, 0), id, one));
    expect_mat4_near("h2 grandchild world updated", h.worldMatrix(2u),
                     reference_local(Vec3(1, 3, 0), id, one));

    // Reuse slot 0: must not re-adopt slot 1.
    h.createSlot(0u, Vec3(50, 0, 0), id, one,
                 TransformHierarchy::k_invalid_slot);
    h.propagate(mat_id, true, noop);
    expect_eq_u32("h2 reused slot does not re-adopt", h.parentSlot(1u),
                  TransformHierarchy::k_invalid_slot);
    expect_mat4_near("h2 child stays at T(1,0,0)", h.worldMatrix(1u),
                     reference_local(Vec3(1, 0, 0), id, one));
    expect_mat4_near("h2 new slot 0 at T(50,0,0)", h.worldMatrix(0u),
                     reference_local(Vec3(50, 0, 0), id, one));
  }

  // Direct cycle-breaking branch in rebuildDepthBuckets() and
  // m_depths[parent_slot] < d guard in propagate().
  {
    TransformHierarchy h;
    h.createSlot(0u, Vec3(1, 0, 0), id, one,
                 TransformHierarchy::k_invalid_slot);
    h.createSlot(1u, Vec3(2, 0, 0), id, one, 0u);
    h.createSlot(2u, Vec3(3, 0, 0), id, one, 1u);
    h.setParentSlot(0u, 2u);  // Creates cycle: 0 -> 2 -> 1 -> 0.
    h.propagate(mat_id, true, noop);
    expect_true("cycle topology resolved", !h.isTopologyDirty());
    expect_true("cycle anyDirty cleared", !h.isAnyDirty());
    expect_eq_u32("cycle slot 1 broken to depth 0", h.depth(1u), 0u);
    expect_eq_u32("cycle slot 2 depth 1", h.depth(2u), 1u);
    expect_eq_u32("cycle slot 0 depth 2", h.depth(0u), 2u);
    // Starting from slot 0 walks 0 -> 2 -> 1 -> 0 (back-edge), breaking at
    // slot 1 (depth 0). Slot 1 has parent_slot == 0 (depth 2 >= 0), so
    // propagate treats slot 1 as root for this pass without crashing/looping.
    expect_mat4_near("cycle slot 1 treated as root", h.worldMatrix(1u),
                     reference_local(Vec3(2, 0, 0), id, one));
    expect_mat4_near("cycle slot 2 world", h.worldMatrix(2u),
                     reference_local(Vec3(5, 0, 0), id, one));
    expect_mat4_near("cycle slot 0 world", h.worldMatrix(0u),
                     reference_local(Vec3(6, 0, 0), id, one));
  }

  // propagate() after destroying the last live slot.
  {
    TransformHierarchy h;
    h.createSlot(0u, Vec3(4, 5, 6), id, one,
                 TransformHierarchy::k_invalid_slot);
    h.markAllDirty();
    h.destroySlot(0u);
    h.propagate(mat_id, true, noop);
    expect_true("empty propagate clears topology dirty", !h.isTopologyDirty());
    expect_true("empty propagate clears any dirty", !h.isAnyDirty());
    expect_true("empty propagate clears all dirty", !h.isAllDirty());
    expect_true("empty propagate clears offsets", h.depthOffsets().empty());
    expect_true("empty propagate clears sorted", h.depthSortedSlots().empty());
  }
}

void test_compose_local_edge_inputs() {
  using namespace Blunder;
  const Vec3 p(2.0f, -3.0f, 4.0f);
  const Quat norm_q = glm::normalize(
      glm::angleAxis(0.8f, glm::normalize(Vec3(0.2f, 0.7f, -0.5f))));

  // Zero scale.
  expect_mat4_near("composeLocalMatrix zero scale",
                   composeLocalMatrix(p, norm_q, Vec3(0.0f)),
                   reference_local(p, norm_q, Vec3(0.0f)), 1e-5f);

  // Unnormalized quaternion.
  const Quat unnorm_q(1.2f, -0.5f, 0.7f, 0.3f);
  expect_mat4_near("composeLocalMatrix unnormalized quat",
                   composeLocalMatrix(p, unnorm_q, Vec3(1.5f, -2.0f, 0.5f)),
                   reference_local(p, unnorm_q, Vec3(1.5f, -2.0f, 0.5f)),
                   1e-5f);

  // Zero-length quaternion.
  const Quat zero_q(0.0f, 0.0f, 0.0f, 0.0f);
  expect_mat4_near("composeLocalMatrix zero-length quat",
                   composeLocalMatrix(p, zero_q, Vec3(2.0f, 3.0f, 4.0f)),
                   reference_local(p, zero_q, Vec3(2.0f, 3.0f, 4.0f)), 1e-5f);
}

void test_instantiate_edge_cases() {
  using namespace Blunder;

  // Empty Scene.
  {
    Scene empty;
    SceneInstance inst;
    expect_true("empty instantiate succeeds", inst.instantiate(empty));
    inst.ensureWorldMatrices();
    expect_eq_size("empty instantiate entity count 0", inst.getEntityCount(),
                   0u);
    verify_csr_invariants("empty instantiate csr", inst);
  }

  // Child appearing before parent + active non-identity root transform.
  {
    Scene asset;
    SceneEntityDefinition grand;
    grand.name = "Grand";
    grand.parent_name = "Child";
    grand.position = Vec3(0.0f, 0.0f, 3.0f);

    SceneEntityDefinition child;
    child.name = "Child";
    child.parent_name = "Root";
    child.position = Vec3(0.0f, 2.0f, 0.0f);

    SceneEntityDefinition root;
    root.name = "Root";
    root.position = Vec3(1.0f, 0.0f, 0.0f);

    asset.getEntities().push_back(grand);
    asset.getEntities().push_back(child);
    asset.getEntities().push_back(root);

    SceneInstance inst;
    inst.setRootTransform(
        Vec3(10.0f, -5.0f, 2.0f),
        glm::angleAxis(0.35f, glm::normalize(Vec3(0.0f, 0.0f, 1.0f))),
        Vec3(2.0f, 1.0f, 0.5f));
    expect_true("reverse-order instantiate succeeds", inst.instantiate(asset));
    inst.ensureWorldMatrices();
    verify_csr_invariants("reverse-order instantiate csr", inst);
    verify_all_worlds_match_reference("reverse-order instantiate world", inst);

    const EntityId root_id = inst.findEntityByName("Root");
    const EntityId child_id = inst.findEntityByName("Child");
    const EntityId grand_id = inst.findEntityByName("Grand");
    expect_eq_u32("reverse-order root depth 0", inst.getEntityDepth(root_id),
                  0u);
    expect_eq_u32("reverse-order child depth 1", inst.getEntityDepth(child_id),
                  1u);
    expect_eq_u32("reverse-order grand depth 2", inst.getEntityDepth(grand_id),
                  2u);
  }
}

void test_leaf_destroy_nested_tombstone_and_direct_enable() {
  using namespace Blunder;

  // Leaf destroy leaves topology dirty lazily; exercise setTransform,
  // getEntityDepth, and markTransformsDirty + ensureWorldMatrices.
  {
    SceneInstance scene;
    const EntityId root = scene.createEntity(
        "Root", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
    const EntityId child = scene.createEntity(
        "Child", Vec3(0, 2, 0), glm::identity<Quat>(), Vec3(1), root);
    const EntityId leaf = scene.createEntity(
        "Leaf", Vec3(0, 0, 3), glm::identity<Quat>(), Vec3(1), child);
    scene.ensureWorldMatrices();
    expect_true("destroy leaf ok", scene.destroyEntity(leaf));
    expect_true("leaf destroy keeps world clean",
                !scene.isWorldMatricesDirty());
    expect_true("leaf destroy marks topology dirty",
                scene.transformHierarchy().isTopologyDirty());

    // Fallback parent walk in getEntityDepth() while topology is dirty.
    expect_eq_u32("root depth while topo dirty", scene.getEntityDepth(root),
                  0u);
    expect_eq_u32("child depth while topo dirty", scene.getEntityDepth(child),
                  1u);

    expect_true("setTransform after leaf destroy",
                scene.setTransform(child, Vec3(0, 5, 0), glm::identity<Quat>(),
                                   Vec3(1)));
    verify_all_worlds_match_reference("world after leaf destroy setTransform",
                                      scene);

    scene.markTransformsDirty();
    scene.ensureWorldMatrices();
    verify_csr_invariants("csr after leaf destroy markDirty+ensure", scene);
    verify_all_worlds_match_reference("world after leaf destroy ensure", scene);
  }

  // Nested softDeleteEntity / restoreEntity.
  {
    SceneInstance scene;
    const EntityId root = scene.createEntity(
        "Root", Vec3(10, 0, 0), glm::identity<Quat>(), Vec3(1));
    const EntityId mid = scene.createEntity(
        "Mid", Vec3(0, 5, 0), glm::identity<Quat>(), Vec3(1), root);
    const EntityId leaf = scene.createEntity(
        "Leaf", Vec3(0, 0, 2), glm::identity<Quat>(), Vec3(1), mid);
    scene.ensureWorldMatrices();

    expect_true("softDelete mid", scene.softDeleteEntity(mid));
    expect_true("softDelete root", scene.softDeleteEntity(root));
    scene.ensureWorldMatrices();
    expect_mat4_near("nested tombstone root == s2w", scene.getWorldMatrix(root),
                     scene.getSceneToWorldMatrix());
    expect_mat4_near("nested tombstone mid == s2w", scene.getWorldMatrix(mid),
                     scene.getSceneToWorldMatrix());
    expect_mat4_near("nested tombstone leaf", scene.getWorldMatrix(leaf),
                     reference_world(scene, leaf));

    expect_true("restore root first", scene.restoreEntity(root));
    scene.ensureWorldMatrices();
    expect_mat4_near("root restored, mid still tombstoned",
                     scene.getWorldMatrix(mid), scene.getSceneToWorldMatrix());
    expect_mat4_near("leaf still relative to s2w via tombstoned mid",
                     scene.getWorldMatrix(leaf), reference_world(scene, leaf));

    expect_true("restore mid second", scene.restoreEntity(mid));
    scene.ensureWorldMatrices();
    verify_all_worlds_match_reference("both restored", scene);
  }

  // Direct Entity::setEnabled() + markTransformsDirty().
  {
    SceneInstance scene;
    const EntityId root = scene.createEntity(
        "Root", Vec3(4, 5, 6), glm::identity<Quat>(), Vec3(1));
    const EntityId child = scene.createEntity(
        "Child", Vec3(1, 2, 3), glm::identity<Quat>(), Vec3(1), root);
    scene.ensureWorldMatrices();
    expect_mat4_near("enabled child world", scene.getWorldMatrix(child),
                     reference_world(scene, child));

    scene.getEntity(root)->setEnabled(false);
    scene.markTransformsDirty();
    scene.ensureWorldMatrices();
    expect_mat4_near("disabled root == s2w", scene.getWorldMatrix(root),
                     scene.getSceneToWorldMatrix());
    expect_mat4_near("child under directly disabled root",
                     scene.getWorldMatrix(child),
                     reference_world(scene, child));

    scene.getEntity(root)->setEnabled(true);
    scene.markTransformsDirty();
    scene.ensureWorldMatrices();
    verify_all_worlds_match_reference("re-enabled root via direct setEnabled",
                                      scene);
  }
}

}  // namespace

int main() {
  using namespace Blunder;
  const bool created_logger = !g_runtime_global_context.m_logger_system;
  if (created_logger) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  test_deep_hierarchy(128u);
  test_deep_hierarchy(512u);
  test_dynamic_reparenting();
  test_destroy_detach_and_slot_reuse();
  test_soft_delete_and_restore();
  test_incremental_vs_full_equivalence();
  test_cycle_detection();
  test_non_uniform_scale_rotation_translation();
  test_change_queues();
  test_sibling_order_preservation();
  test_large_scale_determinism();
  test_parent_scene_root_transform_and_incremental();
  test_set_transform_dirty_and_root_transform();
  test_transform_hierarchy_direct();
  test_compose_local_edge_inputs();
  test_instantiate_edge_cases();
  test_leaf_destroy_nested_tombstone_and_direct_enable();

  if (created_logger) {
    g_runtime_global_context.m_logger_system.reset();
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "scene_transform_hierarchy_soa_test: %d failures\n",
                 g_failures);
    return 1;
  }
  std::printf("scene_transform_hierarchy_soa_test: ALL PASSED\n");
  return 0;
}
