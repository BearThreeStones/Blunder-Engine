#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_document.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/string.h"
#include "EASTL/vector.h"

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

eastl::shared_ptr<Blunder::MeshAsset> makeTestMesh(const char* path) {
  using namespace Blunder;
  MeshVertex v0{};
  MeshVertex v1{};
  MeshVertex v2{};
  v0.position = glm::vec3(0.0f);
  v1.position = glm::vec3(1.0f, 0.0f, 0.0f);
  v2.position = glm::vec3(0.0f, 1.0f, 0.0f);
  Asset::Meta meta{};
  meta.virtual_path = path;
  return eastl::make_shared<MeshAsset>(
      eastl::move(meta), eastl::vector<MeshVertex>{v0, v1, v2},
      eastl::vector<uint32_t>{0, 1, 2}, AssetHandle{}, nullptr);
}

void test_slot_recycling_and_stale_rejection() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId a =
      scene.createEntity("A", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId b =
      scene.createEntity("B", Vec3(2, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId c =
      scene.createEntity("C", Vec3(3, 0, 0), glm::identity<Quat>(), Vec3(1));

  expect_eq_size("live count 3", scene.getEntityCount(), 3u);
  expect_eq_size("slot count 3", scene.entitySlotCount(), 3u);
  expect_eq_u32("a slot 0", entitySlotIndex(a), 0u);
  expect_eq_u32("b slot 1", entitySlotIndex(b), 1u);
  expect_eq_u32("c slot 2", entitySlotIndex(c), 2u);
  expect_eq_u32("a gen 1", entityGeneration(a), 1u);
  expect_true("isValidEntity rejects 0",
              !scene.isValidEntity(k_invalid_entity_id));
  expect_true("isValidEntity rejects synthetic gen-0 handle",
              !scene.isValidEntity(EntityId{1u}));
  expect_true("isValidEntity rejects out-of-range slot",
              !scene.isValidEntity(makeEntityId(99u, 1u)));
  expect_true("isActiveInHierarchy(invalid) keeps root true",
              scene.isActiveInHierarchy(k_invalid_entity_id));
  expect_true("isActiveInHierarchy(stale) is false",
              !scene.isActiveInHierarchy(makeEntityId(99u, 1u)));

  expect_true("destroy B", scene.destroyEntity(b));
  expect_true("double destroy B false", !scene.destroyEntity(b));
  expect_eq_size("live count 2 after destroy", scene.getEntityCount(), 2u);
  expect_eq_size("slot count stays 3", scene.entitySlotCount(), 3u);
  expect_true("B no longer valid", !scene.isValidEntity(b));
  expect_true("getEntity(B) null", scene.getEntity(b) == nullptr);
  expect_true("isActiveInHierarchy(B) false", !scene.isActiveInHierarchy(b));

  Vec3 pos{};
  Quat rot{};
  Vec3 scl{};
  expect_true("getTransform(B) false", !scene.getTransform(b, pos, rot, scl));
  expect_true("setTransform(B) false",
              !scene.setTransform(b, Vec3(9), glm::identity<Quat>(), Vec3(1)));
  expect_true("setEntityParent(B, A) false", !scene.setEntityParent(b, a));
  expect_true("setEntityParent(A, B) false", !scene.setEntityParent(a, b));
  expect_true("softDeleteEntity(B) false", !scene.softDeleteEntity(b));
  expect_true("restoreEntity(B) false", !scene.restoreEntity(b));

  // New entity D recycles B's slot with generation 2.
  const EntityId d =
      scene.createEntity("D", Vec3(4, 0, 0), glm::identity<Quat>(), Vec3(1));
  expect_eq_u32("D reuses B slot", entitySlotIndex(d), entitySlotIndex(b));
  expect_eq_u32("D bumps generation to 2", entityGeneration(d), 2u);
  expect_true("D != B", d != b);
  expect_true("D valid", scene.isValidEntity(d));
  expect_true("stale B still rejected after reuse", !scene.isValidEntity(b));
  expect_true("stale B cannot read D", scene.getEntity(b) == nullptr);
  expect_true("stale B cannot overwrite D",
              !scene.setTransform(b, Vec3(99), glm::identity<Quat>(), Vec3(1)));
  expect_true("D transform untouched", scene.getTransform(d, pos, rot, scl) &&
                                           pos.x == 4.0f);
  expect_eq_size("live count 3 after recycle", scene.getEntityCount(), 3u);
  expect_eq_size("slot count still 3 after recycle", scene.entitySlotCount(),
                 3u);

  // Creating entity with stale parent_id leaves it unparented at root.
  const EntityId e = scene.createEntity("E", Vec3(0), glm::identity<Quat>(),
                                        Vec3(1), b);
  expect_true("stale parent ignored on createEntity",
              scene.getEntity(e)->getParentId() == k_invalid_entity_id);
}

void test_bit31_aliasing_rejected() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId live =
      scene.createEntity("Live", Vec3(1, 2, 3), glm::identity<Quat>(), Vec3(1));
  MeshRendererComponent mr;
  mr.pending_mesh_key = "pending/bit31.mesh";
  scene.setMeshRenderer(live, mr);
  scene.setCamera(live, CameraComponent{});
  Object* bound = scene.ensureBoundObject(live);
  expect_true("live bound object created", bound != nullptr);
  const ObjectId bound_id = bound->getId();
  expect_eq_u32("pending mesh count 1", scene.pendingMeshRendererCount(), 1u);

  const EntityId aliased = live | k_entity_reserved_bit_mask;
  const EntityId all_ones = static_cast<EntityId>(-1);
  expect_true("aliased handle rejected by isValidEntity",
              !scene.isValidEntity(aliased));
  expect_true("all-ones handle rejected by isValidEntity",
              !scene.isValidEntity(all_ones));
  expect_true("aliased getEntity null", scene.getEntity(aliased) == nullptr);
  expect_true("aliased setTransform false",
              !scene.setTransform(aliased, Vec3(9), glm::identity<Quat>(),
                                  Vec3(1)));
  scene.setCamera(aliased, CameraComponent{});
  scene.setObjectActive(aliased, false);
  expect_true("aliased setObjectActive had no effect",
              scene.isObjectActive(live));
  expect_true("aliased softDeleteEntity false",
              !scene.softDeleteEntity(aliased));
  expect_true("aliased setEntityParent false",
              !scene.setEntityParent(aliased, k_invalid_entity_id));
  expect_true("aliased destroyEntity false", !scene.destroyEntity(aliased));
  expect_true("all-ones destroyEntity false", !scene.destroyEntity(all_ones));

  // Verify the real live entity, components, pending count, and ObjectDB are intact.
  expect_true("live still valid", scene.isValidEntity(live));
  Vec3 pos{};
  Quat rot{};
  Vec3 scl{};
  expect_true("live transform untouched",
              scene.getTransform(live, pos, rot, scl) && pos.x == 1.0f &&
                  pos.y == 2.0f && pos.z == 3.0f);
  expect_true("live camera still accessible", scene.getCamera(live) != nullptr);
  expect_true("live mesh renderer still accessible",
              scene.hasMeshRenderer(live));
  expect_eq_u32("pending mesh count still 1",
                scene.pendingMeshRendererCount(), 1u);
  expect_true("bound object still alive", ObjectDB::get(bound_id) != nullptr);
}

void test_generation_wrap_around() {
  using namespace Blunder;
  SceneInstance scene;
  EntityId prev =
      scene.createEntity("Wrap", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const uint32_t slot = entitySlotIndex(prev);
  expect_eq_u32("initial gen 1", entityGeneration(prev), 1u);

  bool saw_max_gen = false;
  bool wrapped_to_one = false;
  for (uint32_t i = 0; i < k_max_entity_generation + 5u; ++i) {
    const uint32_t prev_gen = entityGeneration(prev);
    expect_true("destroy succeeds during wrap", scene.destroyEntity(prev));
    const EntityId next =
        scene.createEntity("Wrap", Vec3(0), glm::identity<Quat>(), Vec3(1));
    expect_eq_u32("slot recycled consistently", entitySlotIndex(next), slot);
    const uint32_t next_gen = entityGeneration(next);
    expect_true("generation never 0", next_gen != 0u);
    expect_true("handle always positive signed int32",
                static_cast<int32_t>(next) > 0);
    expect_true("previous handle rejected", !scene.isValidEntity(prev));
    if (prev_gen == k_max_entity_generation) {
      saw_max_gen = true;
      if (next_gen == 1u) {
        wrapped_to_one = true;
      }
    }
    prev = next;
  }
  expect_true("reached max generation 2047", saw_max_gen);
  expect_true("wrapped 2047 -> 1", wrapped_to_one);
}

void test_all_components_and_bound_object_cleanup() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId victim =
      scene.createEntity("Victim", Vec3(0), glm::identity<Quat>(), Vec3(1));

  MeshRendererComponent mr;
  mr.pending_mesh_key = "pending/key.mesh";
  scene.setMeshRenderer(victim, mr);
  expect_eq_u32("pending mesh count incremented",
                scene.pendingMeshRendererCount(), 1u);
  scene.setCamera(victim, CameraComponent{});
  scene.setCameraFollow(victim, CameraFollowComponent{});
  scene.setTether(victim, TetherComponent{});
  scene.setLight(victim, LightComponent{});
  scene.setFog(victim, FogComponent{});
  scene.setCollider(victim, ColliderComponent{});
  scene.setCharacterController(victim, CharacterControllerComponent{});
  scene.setEnvironment(victim, EnvironmentComponent{});
  scene.setLightArea(victim, LightAreaComponent{});
  scene.setGpuParticle(victim, GpuParticleComponent{});
  scene.setGpuParticleCollisionBox(victim, GpuParticleCollisionBoxComponent{});
  scene.setMultiMesh(victim, MultiMeshComponent{});
  scene.setLine3D(victim, 2, Line3DComponent{});
  scene.setPath3D(victim, Path3DComponent{});
  scene.setPathFollow(victim, PathFollowComponent{});
  scene.setLabel3D(victim, Label3DComponent{});
  Object* bound = scene.ensureBoundObject(victim);
  expect_true("bound object created", bound != nullptr);
  const ObjectId bound_id = bound->getId();
  expect_eq_size("boundObjectCount 1", scene.boundObjectCount(), 1u);

  expect_true("destroy victim", scene.destroyEntity(victim));
  expect_eq_u32("pending mesh count decremented",
                scene.pendingMeshRendererCount(), 0u);
  expect_eq_size("boundObjectCount 0", scene.boundObjectCount(), 0u);
  expect_true("ObjectDB destroyed bound object", ObjectDB::get(bound_id) == nullptr);
  expect_true("mesh renderer removed", !scene.hasMeshRenderer(victim));

  // Reusing slot yields a clean entity with zero leaked components.
  const EntityId fresh =
      scene.createEntity("Fresh", Vec3(0), glm::identity<Quat>(), Vec3(1));
  expect_eq_u32("reused victim slot", entitySlotIndex(fresh),
                entitySlotIndex(victim));
  expect_true("fresh has no MeshRenderer", !scene.hasMeshRenderer(fresh));
  expect_true("fresh has no Camera", scene.getCamera(fresh) == nullptr);
  expect_true("fresh has no CameraFollow",
              scene.getCameraFollow(fresh) == nullptr);
  expect_true("fresh has no Tether", scene.getTether(fresh) == nullptr);
  expect_true("fresh has no Light", scene.getLight(fresh) == nullptr);
  expect_true("fresh has no Fog", scene.getFog(fresh) == nullptr);
  expect_true("fresh has no Collider", scene.getCollider(fresh) == nullptr);
  expect_true("fresh has no CharacterController",
              scene.getCharacterController(fresh) == nullptr);
  expect_true("fresh has no Environment",
              scene.getEnvironment(fresh) == nullptr);
  expect_true("fresh has no LightArea", scene.getLightArea(fresh) == nullptr);
  expect_true("fresh has no GpuParticle",
              scene.getGpuParticle(fresh) == nullptr);
  expect_true("fresh has no GpuParticleCollisionBox",
              scene.getGpuParticleCollisionBox(fresh) == nullptr);
  expect_true("fresh has no MultiMesh", scene.getMultiMesh(fresh) == nullptr);
  expect_true("fresh has no Line3D", scene.getLine3D(fresh, 2) == nullptr);
  expect_true("fresh has no Path3D", scene.getPath3D(fresh) == nullptr);
  expect_true("fresh has no PathFollow", scene.getPathFollow(fresh) == nullptr);
  expect_true("fresh has no Label3D", scene.getLabel3D(fresh) == nullptr);
  expect_true("fresh has no BoundObject", scene.findBoundObject(fresh) == nullptr);

  // Attach fresh components; stale victim handle cannot read or clear them.
  scene.setCamera(fresh, CameraComponent{});
  scene.setLight(fresh, LightComponent{});
  scene.setCollider(fresh, ColliderComponent{});
  scene.clearCamera(victim);
  scene.clearLight(victim);
  scene.clearCollider(victim);
  expect_true("stale clearCamera did not affect fresh",
              scene.getCamera(fresh) != nullptr);
  expect_true("stale clearLight did not affect fresh",
              scene.getLight(fresh) != nullptr);
  expect_true("stale clearCollider did not affect fresh",
              scene.getCollider(fresh) != nullptr);
  expect_true("stale getCamera rejected", scene.getCamera(victim) == nullptr);
  expect_true("stale getLight rejected", scene.getLight(victim) == nullptr);
  expect_true("stale getCollider rejected",
              scene.getCollider(victim) == nullptr);
}

void test_hierarchy_and_name_chain_unlink() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId parent =
      scene.createEntity("Parent", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId c1 = scene.createEntity("C1", Vec3(1, 0, 0),
                                         glm::identity<Quat>(), Vec3(1), parent);
  const EntityId c2 = scene.createEntity("C2", Vec3(2, 0, 0),
                                         glm::identity<Quat>(), Vec3(1), parent);
  const EntityId c3 = scene.createEntity("C3", Vec3(3, 0, 0),
                                         glm::identity<Quat>(), Vec3(1), parent);
  const EntityId grand = scene.createEntity("Grand", Vec3(0, 1, 0),
                                            glm::identity<Quat>(), Vec3(1), c1);

  // Destroy middle child c2.
  expect_true("destroy middle child c2", scene.destroyEntity(c2));
  size_t child_count = 0;
  scene.forEachChild(parent, [&](EntityId, const Entity&) { ++child_count; });
  expect_eq_size("parent has 2 remaining children", child_count, 2u);

  // Destroy parent: c1 and c3 detach to root, grand stays under c1.
  expect_true("destroy parent", scene.destroyEntity(parent));
  expect_true("c1 detached to root",
              scene.getEntity(c1)->getParentId() == k_invalid_entity_id);
  expect_true("c3 detached to root",
              scene.getEntity(c3)->getParentId() == k_invalid_entity_id);
  expect_true("grand stays under c1",
              scene.getEntity(grand)->getParentId() == c1);
  size_t stale_parent_children = 0;
  scene.forEachChild(parent,
                     [&](EntityId, const Entity&) { ++stale_parent_children; });
  expect_eq_size("stale parent yields no children", stale_parent_children, 0u);

  // Duplicate name chain unlink: head -> middle -> tail.
  const EntityId n1 =
      scene.createEntity("Dup", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId n2 =
      scene.createEntity("Dup", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId n3 =
      scene.createEntity("Dup", Vec3(0), glm::identity<Quat>(), Vec3(1));
  auto count_dup = [&]() {
    size_t k = 0;
    scene.forEachEntityByName("Dup", [&](EntityId, const Entity&) { ++k; });
    return k;
  };
  expect_eq_size("3 Dup initially", count_dup(), 3u);
  expect_true("destroy middle Dup", scene.destroyEntity(n2));
  expect_eq_size("2 Dup after middle destroy", count_dup(), 2u);
  expect_true("destroy head Dup", scene.destroyEntity(n1));
  expect_eq_size("1 Dup after head destroy", count_dup(), 1u);
  expect_true("remaining Dup findable", scene.findEntityByName("Dup") == n3);
  expect_true("destroy tail Dup", scene.destroyEntity(n3));
  expect_eq_size("0 Dup after tail destroy", count_dup(), 0u);
  expect_true("findEntityByName returns invalid",
              scene.findEntityByName("Dup") == k_invalid_entity_id);

  // Destroy tombstoned entity directly.
  const EntityId tomb =
      scene.createEntity("Tomb", Vec3(0), glm::identity<Quat>(), Vec3(1));
  expect_true("softDelete tomb", scene.softDeleteEntity(tomb));
  expect_true("destroy tombstoned entity", scene.destroyEntity(tomb));
  expect_true("tombstone gone after destroy", !scene.isValidEntity(tomb));

  // Destroying an inactive/tombstoned parent reactivates its active child on detach.
  const EntityId dead_parent =
      scene.createEntity("DeadParent", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId child_of_dead = scene.createEntity(
      "ChildOfDead", Vec3(0), glm::identity<Quat>(), Vec3(1), dead_parent);
  scene.setObjectActive(dead_parent, false);
  expect_true("dead_parent inactive", !scene.isObjectActive(dead_parent));
  expect_true("child inactive under inactive parent",
              !scene.isActiveInHierarchy(child_of_dead));
  expect_true("destroy inactive parent", scene.destroyEntity(dead_parent));
  expect_true("child detached to root",
              scene.getEntity(child_of_dead)->getParentId() ==
                  k_invalid_entity_id);
  expect_true("child active after inactive parent destroyed",
              scene.isActiveInHierarchy(child_of_dead));
}

void test_leaf_destroy_skips_rebuilds() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId leaf =
      scene.createEntity("Leaf", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId meshed =
      scene.createEntity("Meshed", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId lighted =
      scene.createEntity("Lighted", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId collided =
      scene.createEntity("Collided", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId parent =
      scene.createEntity("Parent", Vec3(0), glm::identity<Quat>(), Vec3(1));
  (void)scene.createEntity("Child", Vec3(0), glm::identity<Quat>(), Vec3(1),
                           parent);

  MeshRendererComponent mr;
  mr.mesh = makeTestMesh("tests/gen/leaf_mesh.mesh");
  scene.setMeshRenderer(meshed, mr);
  scene.setLight(lighted, LightComponent{});
  scene.setCollider(collided, ColliderComponent{});
  scene.ensureWorldMatrices();
  (void)scene.consumePhysicsDirty();

  const uint64_t sg0 = scene.sceneGeneration();
  const uint64_t tg0 = scene.meshTopologyGeneration();
  expect_true("destroy leaf", scene.destroyEntity(leaf));
  expect_true("leaf destroy keeps sceneGeneration",
              scene.sceneGeneration() == sg0);
  expect_true("leaf destroy keeps meshTopologyGeneration",
              scene.meshTopologyGeneration() == tg0);
  expect_true("leaf destroy keeps physics clean", !scene.consumePhysicsDirty());

  expect_true("destroy lighted", scene.destroyEntity(lighted));
  expect_true("light destroy bumps sceneGeneration",
              scene.sceneGeneration() > sg0);
  expect_true("light destroy keeps meshTopologyGeneration",
              scene.meshTopologyGeneration() == tg0);
  expect_true("light destroy keeps physics clean",
              !scene.consumePhysicsDirty());

  const uint64_t sg1 = scene.sceneGeneration();
  expect_true("destroy collided", scene.destroyEntity(collided));
  expect_true("collider destroy marks physics dirty",
              scene.consumePhysicsDirty());
  expect_true("collider destroy keeps meshTopologyGeneration",
              scene.meshTopologyGeneration() == tg0);
  expect_true("collider destroy keeps sceneGeneration",
              scene.sceneGeneration() == sg1);

  expect_true("destroy meshed", scene.destroyEntity(meshed));
  expect_true("mesh destroy bumps sceneGeneration",
              scene.sceneGeneration() > sg1);
  expect_true("mesh destroy bumps meshTopologyGeneration",
              scene.meshTopologyGeneration() > tg0);
  expect_true("mesh destroy keeps physics clean", !scene.consumePhysicsDirty());

  const uint64_t sg2 = scene.sceneGeneration();
  const uint64_t tg2 = scene.meshTopologyGeneration();
  expect_true("destroy parent with child", scene.destroyEntity(parent));
  expect_true("parent destroy bumps sceneGeneration",
              scene.sceneGeneration() > sg2);
  expect_true("parent destroy bumps meshTopologyGeneration",
              scene.meshTopologyGeneration() > tg2);
  expect_true("parent destroy marks physics dirty",
              scene.consumePhysicsDirty());
}

void test_dirty_queue_filters_destroyed_ids() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId e =
      scene.createEntity("Mover", Vec3(0), glm::identity<Quat>(), Vec3(1));
  MeshRendererComponent mr;
  mr.mesh = makeTestMesh("tests/gen/mover.mesh");
  scene.setMeshRenderer(e, mr);
  scene.setCollider(e, ColliderComponent{});
  scene.ensureWorldMatrices();
  (void)scene.consumePhysicsDirty();
  (void)scene.consumeChangedMeshWorldIds();
  (void)scene.consumeChangedMeshVisibilityIds();
  (void)scene.consumeChangedColliderWorldIds();
  const uint64_t world_gen_before = scene.meshWorldGeneration();

  scene.setTransform(e, Vec3(5, 0, 0), glm::identity<Quat>(), Vec3(1));
  scene.setObjectActive(e, false);
  expect_true("destroy mover before consume", scene.destroyEntity(e));

  const EntityId replacement =
      scene.createEntity("Repl", Vec3(0), glm::identity<Quat>(), Vec3(1));
  expect_eq_u32("replacement reused mover slot", entitySlotIndex(replacement),
                entitySlotIndex(e));

  expect_eq_size("stale world dirty filtered",
                 scene.consumeChangedMeshWorldIds().size(), 0u);
  expect_eq_size("stale vis dirty filtered",
                 scene.consumeChangedMeshVisibilityIds().size(), 0u);
  expect_eq_size("stale collider dirty filtered",
                 scene.consumeChangedColliderWorldIds().size(), 0u);

  eastl::vector<EntityId> log_ids;
  if (scene.collectMeshWorldChangesSince(world_gen_before, log_ids)) {
    expect_eq_size("change log filtered stale id", log_ids.size(), 0u);
  }

  // Same-frame dirty -> destroy -> recycle -> dirty emits only the recycled v2 id.
  MeshRendererComponent mr2;
  mr2.mesh = makeTestMesh("tests/gen/mover2.mesh");
  scene.setMeshRenderer(replacement, mr2);
  scene.setCollider(replacement, ColliderComponent{});
  scene.ensureWorldMatrices();
  (void)scene.consumeChangedMeshWorldIds();
  (void)scene.consumeChangedMeshVisibilityIds();
  (void)scene.consumeChangedColliderWorldIds();

  scene.setTransform(replacement, Vec3(1, 2, 3), glm::identity<Quat>(),
                     Vec3(1));
  scene.setObjectActive(replacement, false);
  expect_true("destroy replacement before consume",
              scene.destroyEntity(replacement));

  const EntityId v3 =
      scene.createEntity("V3", Vec3(0), glm::identity<Quat>(), Vec3(1));
  scene.setMeshRenderer(v3, mr2);
  scene.setCollider(v3, ColliderComponent{});
  scene.ensureWorldMatrices();
  (void)scene.consumePhysicsDirty();
  scene.setTransform(v3, Vec3(4, 5, 6), glm::identity<Quat>(), Vec3(1));
  scene.setObjectActive(v3, false);
  scene.ensureWorldMatrices();

  const eastl::vector<EntityId> world_ids = scene.consumeChangedMeshWorldIds();
  const eastl::vector<EntityId> vis_ids =
      scene.consumeChangedMeshVisibilityIds();
  const eastl::vector<EntityId> col_ids = scene.consumeChangedColliderWorldIds();
  expect_eq_size("same-frame recycle world count 1", world_ids.size(), 1u);
  expect_true("same-frame recycle world is v3",
              world_ids.size() == 1u && world_ids[0] == v3);
  expect_eq_size("same-frame recycle vis count 1", vis_ids.size(), 1u);
  expect_true("same-frame recycle vis is v3",
              vis_ids.size() == 1u && vis_ids[0] == v3);
  expect_eq_size("same-frame recycle collider count 1", col_ids.size(), 1u);
  expect_true("same-frame recycle collider is v3",
              col_ids.size() == 1u && col_ids[0] == v3);

  // Repeated dirty -> destroy without draining across generation wrap must not
  // emit duplicate live IDs after wrapping back to an earlier generation.
  EntityId cycle = v3;
  for (uint32_t i = 0; i < k_max_entity_generation + 5u; ++i) {
    scene.setMeshRenderer(cycle, mr2);
    scene.setCollider(cycle, ColliderComponent{});
    scene.ensureWorldMatrices();
    (void)scene.consumePhysicsDirty();
    scene.setTransform(cycle, Vec3(static_cast<float>(i + 1u), 0, 0),
                       glm::identity<Quat>(), Vec3(1));
    scene.setObjectActive(cycle, false);
    scene.ensureWorldMatrices();
    expect_true("wrap destroy ok", scene.destroyEntity(cycle));
    cycle = scene.createEntity("WrapCycle", Vec3(0), glm::identity<Quat>(),
                               Vec3(1));
  }
  scene.setMeshRenderer(cycle, mr2);
  scene.setCollider(cycle, ColliderComponent{});
  scene.ensureWorldMatrices();
  (void)scene.consumePhysicsDirty();
  scene.setTransform(cycle, Vec3(99, 0, 0), glm::identity<Quat>(), Vec3(1));
  scene.setObjectActive(cycle, false);
  scene.ensureWorldMatrices();

  const eastl::vector<EntityId> wrapped_world =
      scene.consumeChangedMeshWorldIds();
  const eastl::vector<EntityId> wrapped_vis =
      scene.consumeChangedMeshVisibilityIds();
  const eastl::vector<EntityId> wrapped_col =
      scene.consumeChangedColliderWorldIds();
  expect_eq_size("wrap without drain world count 1", wrapped_world.size(), 1u);
  expect_true("wrap world id matches live cycle",
              wrapped_world.size() == 1u && wrapped_world[0] == cycle);
  expect_eq_size("wrap without drain vis count 1", wrapped_vis.size(), 1u);
  expect_true("wrap vis id matches live cycle",
              wrapped_vis.size() == 1u && wrapped_vis[0] == cycle);
  expect_eq_size("wrap without drain collider count 1", wrapped_col.size(), 1u);
  expect_true("wrap collider id matches live cycle",
              wrapped_col.size() == 1u && wrapped_col[0] == cycle);
}

void test_export_order_after_hard_delete() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId first =
      scene.createEntity("First", Vec3(0), glm::identity<Quat>(), Vec3(1));
  const EntityId g1 =
      scene.createEntity("Group", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId g2 =
      scene.createEntity("Group", Vec3(2, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId child = scene.createEntity(
      "ChildOfSecond", Vec3(0, 1, 0), glm::identity<Quat>(), Vec3(1), g2);

  // Destroying slot 0 shifts remaining entries left while preserving order.
  expect_true("destroy first entity", scene.destroyEntity(first));
  expect_eq_size("live count 3 after destroy first", scene.getEntityCount(),
                 3u);
  expect_true("live order preserved (g1, g2, child)",
              scene.getEntityIdAtIndex(0u) == g1 &&
                  scene.getEntityIdAtIndex(1u) == g2 &&
                  scene.getEntityIdAtIndex(2u) == child);

  Scene exported;
  expect_true("exportToScene ok", scene.exportToScene(exported));
  const auto& defs = exported.getEntities();
  expect_eq_size("exported 3 entities", defs.size(), 3u);
  expect_true("exported slot order preserved (Group, Group, ChildOfSecond)",
              defs.size() == 3u && defs[0].name == "Group" &&
                  defs[0].position.x == 1.0f && defs[1].name == "Group" &&
                  defs[1].position.x == 2.0f &&
                  defs[2].name == "ChildOfSecond" &&
                  defs[2].parent_name == "Group");
}

void test_hard_delete_preserves_live_order_and_group_target() {
  using namespace Blunder;
  SceneInstance scene;
  const EntityId front_unrelated = scene.createEntity(
      "FrontUnrelated", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId mid_unrelated = scene.createEntity(
      "MidUnrelated", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId target_a = scene.createEntity(
      "TargetA", Vec3(2, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId between_unrelated = scene.createEntity(
      "BetweenUnrelated", Vec3(3, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId target_b = scene.createEntity(
      "TargetB", Vec3(4, 0, 0), glm::identity<Quat>(), Vec3(1));
  const EntityId target_c = scene.createEntity(
      "TargetC", Vec3(5, 0, 0), glm::identity<Quat>(), Vec3(1));

  scene.addGroup(target_a, "actors");
  scene.addGroup(target_b, "actors");
  scene.addGroup(target_c, "actors");

  auto snapshot_live = [&]() {
    eastl::vector<EntityId> ids;
    const size_t count = scene.getEntityCount();
    ids.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      ids.push_back(scene.getEntityIdAtIndex(i));
    }
    return ids;
  };
  auto expect_live_eq = [&](const char* label,
                            const eastl::vector<EntityId>& actual,
                            const eastl::vector<EntityId>& expected) {
    bool same = actual.size() == expected.size();
    for (size_t i = 0; same && i < actual.size(); ++i) {
      same = actual[i] == expected[i];
    }
    expect_true(label, same);
  };
  auto find_first_in_group = [&](const char* group) {
    const size_t count = scene.getEntityCount();
    for (size_t i = 0; i < count; ++i) {
      const EntityId id = scene.getEntityIdAtIndex(i);
      const Entity* entity = scene.getEntity(id);
      if (entity != nullptr && entity->isInGroup(group)) {
        return id;
      }
    }
    return k_invalid_entity_id;
  };

  const eastl::vector<EntityId> initial = snapshot_live();
  expect_live_eq("initial live order", initial,
                 {front_unrelated, mid_unrelated, target_a, between_unrelated,
                  target_b, target_c});
  expect_true("initial first group member is target_a",
              find_first_in_group("actors") == target_a);

  // Hard-destroy non-final front unrelated entity.
  expect_true("destroy front unrelated", scene.destroyEntity(front_unrelated));
  expect_eq_size("live count 5 after front delete", scene.getEntityCount(), 5u);
  expect_true("front unrelated invalid after delete",
              !scene.isValidEntity(front_unrelated));
  expect_live_eq("order preserved after front delete", snapshot_live(),
                 {mid_unrelated, target_a, between_unrelated, target_b,
                  target_c});
  expect_true("first group member unchanged after front delete",
              find_first_in_group("actors") == target_a);

  // Hard-destroy non-final middle unrelated entity.
  expect_true("destroy between unrelated",
              scene.destroyEntity(between_unrelated));
  expect_eq_size("live count 4 after middle delete", scene.getEntityCount(),
                 4u);
  expect_true("between unrelated invalid after delete",
              !scene.isValidEntity(between_unrelated));
  expect_live_eq("order preserved after middle delete", snapshot_live(),
                 {mid_unrelated, target_a, target_b, target_c});
  expect_true("first group member unchanged after middle delete",
              find_first_in_group("actors") == target_a);

  Scene exported;
  expect_true("exportToScene after unrelated deletes ok",
              scene.exportToScene(exported));
  const auto& defs = exported.getEntities();
  expect_eq_size("exported 4 entities after unrelated deletes", defs.size(),
                 4u);
  expect_true("exported slot order preserved after unrelated deletes",
              defs.size() == 4u && defs[0].name == "MidUnrelated" &&
                  defs[1].name == "TargetA" && defs[2].name == "TargetB" &&
                  defs[3].name == "TargetC");

  // Recycle freed slots: appended at the end, leaving group order intact.
  const EntityId recycled_a = scene.createEntity(
      "RecycledA", Vec3(6, 0, 0), glm::identity<Quat>(), Vec3(1));
  scene.addGroup(recycled_a, "actors");
  expect_eq_u32("recycled_a reused between_unrelated slot",
                entitySlotIndex(recycled_a),
                entitySlotIndex(between_unrelated));
  expect_eq_u32("recycled_a gen bumped to 2", entityGeneration(recycled_a),
                2u);
  expect_true("stale front_unrelated still invalid",
              !scene.isValidEntity(front_unrelated));
  expect_true("stale between_unrelated still invalid",
              !scene.isValidEntity(between_unrelated));
  expect_live_eq("recycled_a appended at end", snapshot_live(),
                 {mid_unrelated, target_a, target_b, target_c, recycled_a});
  expect_true("first group member still target_a after recycle",
              find_first_in_group("actors") == target_a);

  // Destroy a middle entity after recycling, verifying shifted live indices.
  expect_true("destroy middle target_b", scene.destroyEntity(target_b));
  expect_true("target_b invalid after delete", !scene.isValidEntity(target_b));
  expect_live_eq("order preserved after deleting target_b", snapshot_live(),
                 {mid_unrelated, target_a, target_c, recycled_a});

  // Recycle again and destroy recycled_a while it sits in the middle.
  const EntityId recycled_b = scene.createEntity(
      "RecycledB", Vec3(7, 0, 0), glm::identity<Quat>(), Vec3(1));
  expect_live_eq("recycled_b appended at end", snapshot_live(),
                 {mid_unrelated, target_a, target_c, recycled_a, recycled_b});
  expect_true("destroy recycled_a in middle", scene.destroyEntity(recycled_a));
  expect_true("recycled_a invalid after delete",
              !scene.isValidEntity(recycled_a));
  expect_live_eq("order preserved after deleting recycled_a", snapshot_live(),
                 {mid_unrelated, target_a, target_c, recycled_b});
  expect_true("stale between_unrelated still rejected",
              scene.getEntity(between_unrelated) == nullptr);
  expect_true("first group member still target_a",
              find_first_in_group("actors") == target_a);

  Scene exported_after_recycle;
  expect_true("exportToScene after recycle ok",
              scene.exportToScene(exported_after_recycle));
  const auto& defs2 = exported_after_recycle.getEntities();
  expect_eq_size("exported 4 entities after recycle", defs2.size(), 4u);
  // Slot order is MidUnrelated(1), TargetA(2), RecycledB(4), TargetC(5),
  // distinct from live order (MidUnrelated, TargetA, TargetC, RecycledB).
  expect_true("exported slot order preserved after recycle",
              defs2.size() == 4u && defs2[0].name == "MidUnrelated" &&
                  defs2[1].name == "TargetA" && defs2[2].name == "RecycledB" &&
                  defs2[3].name == "TargetC");
}

void test_tombstone_and_serialization_compat() {
  using namespace Blunder;
  const eastl::string json = R"({
  "guid": "22222222-3333-4444-8555-666666666666",
  "entities": [
    { "name": "Alpha", "position": [1, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1] },
    { "name": "Beta",  "position": [2, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1] }
  ]
})";
  auto doc = eastl::make_shared<SceneDocument>();
  expect_true("doc open", doc->open(json));
  Scene parsed;
  expect_true("deserialize", SceneSerializer::deserialize(json, parsed));

  SceneInstance scene;
  expect_true("instantiate", scene.instantiate(parsed));
  scene.setSceneDocument(doc);
  const EntityId alpha = scene.getEntityIdAtIndex(0u);
  const EntityId beta = scene.getEntityIdAtIndex(1u);
  expect_eq_u32("alpha slot 0 gen 1", entitySlotIndex(alpha), 0u);
  expect_eq_u32("alpha gen 1", entityGeneration(alpha), 1u);

  // Soft-delete preserves live count, generation, and slot index.
  expect_true("softDelete alpha", scene.softDeleteEntity(alpha));
  expect_eq_size("count unchanged on tombstone", scene.getEntityCount(), 2u);
  expect_true("tombstone still isValidEntity", scene.isValidEntity(alpha));
  expect_true("restore alpha", scene.restoreEntity(alpha));

  // Hard-destroy + recreate keeps count==2, but slot order/gen changed so
  // writeInstance must fall back from span-patch to full export cleanly.
  expect_true("destroy alpha", scene.destroyEntity(alpha));
  const EntityId gamma =
      scene.createEntity("Gamma", Vec3(9, 0, 0), glm::identity<Quat>(), Vec3(1));
  expect_eq_u32("gamma reused slot 0", entitySlotIndex(gamma), 0u);
  expect_eq_u32("gamma gen 2", entityGeneration(gamma), 2u);
  expect_eq_size("count is 2 again", scene.getEntityCount(), 2u);
  expect_true("beta still valid", scene.isValidEntity(beta));

  eastl::string out_json;
  expect_true("writeInstance fallback ok",
              SceneSerializer::writeInstance(
                  scene, "22222222-3333-4444-8555-666666666666", out_json));
  Scene reparsed;
  expect_true("re-deserialize ok",
              SceneSerializer::deserialize(out_json, reparsed));
  expect_eq_size("reparsed count 2", reparsed.getEntities().size(), 2u);
  bool saw_gamma = false;
  bool saw_beta = false;
  bool saw_alpha = false;
  for (const auto& def : reparsed.getEntities()) {
    if (def.name == "Gamma") saw_gamma = true;
    if (def.name == "Beta") saw_beta = true;
    if (def.name == "Alpha") saw_alpha = true;
  }
  expect_true("saved has Gamma", saw_gamma);
  expect_true("saved has Beta", saw_beta);
  expect_true("saved omits destroyed Alpha", !saw_alpha);
}

void test_render_system_generational_draw_slot() {
  using namespace Blunder;
  RenderSystem render;
  auto mesh = makeTestMesh("tests/gen/draw_slot.mesh");
  GpuMesh* gpu_mesh = render.registerGpuMeshForHeadlessTest(
      mesh.get(), GpuMesh::createNullBackendStub(3u, true));
  expect_true("registered stub gpu mesh", gpu_mesh != nullptr);

  // Slot 0 with gen 1 has numeric value 0x00100000 (1,048,576).
  const EntityId v1 = makeEntityId(0u, 1u);
  const EntityId v2 = makeEntityId(0u, 2u);
  const glm::mat4 m1 = glm::mat4(1.0f);
  glm::mat4 m2 = glm::mat4(1.0f);
  m2[3][0] = 7.0f;

  expect_true("addGpuDrivenDraw v1",
              render.addGpuDrivenDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                      nullptr, nullptr, m1, 0.5f,
                                      cgltf_alpha_mode_opaque, false, v1));
  expect_true("hasMeshDraw(v1)", render.hasMeshDraw(v1));
  expect_true("hasMeshDraw(v2) false", !render.hasMeshDraw(v2));

  glm::mat4 out_model{};
  expect_true("findDrawModelForEntity(v1)",
              render.findDrawModelForEntity(v1, out_model));
  expect_true("findDrawModelForEntity(v2) false",
              !render.findDrawModelForEntity(v2, out_model));
  expect_true("findDrawGpuMeshForEntity(v2) null",
              render.findDrawGpuMeshForEntity(v2) == nullptr);
  expect_true("updateMeshDrawPose(v2) false",
              !render.updateMeshDrawPose(v2, m2, gpu_mesh, {}));
  expect_true("removeMeshDraw(v2) false", !render.removeMeshDraw(v2));
  expect_true("v1 draw still intact after stale ops", render.hasMeshDraw(v1));
  expect_true("updateMeshDrawPose(v1) true",
              render.updateMeshDrawPose(v1, m2, gpu_mesh, {}));
  expect_true("removeMeshDraw(v1) true", render.removeMeshDraw(v1));
  expect_true("hasMeshDraw(v1) false after remove", !render.hasMeshDraw(v1));

  // Same-slot replacement across buckets without calling removeMeshDraw first.
  expect_true("addGpuDrivenDraw v1 collide",
              render.addGpuDrivenDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                      nullptr, nullptr, m1, 0.5f,
                                      cgltf_alpha_mode_opaque, false, v1));
  expect_true("addGpuDrivenDraw v2 replaces v1",
              render.addGpuDrivenDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                      nullptr, nullptr, m2, 0.5f,
                                      cgltf_alpha_mode_opaque, false, v2));
  expect_true("v1 evicted by v2 gpu-driven", !render.hasMeshDraw(v1));
  expect_true("v2 present in gpu-driven", render.hasMeshDraw(v2));
  expect_eq_size("gpu-driven draw count 1 after replace",
                 render.gpuDrivenDrawCount(), 1u);

  // Cross-bucket replacement: GpuDriven -> Opaque -> Transparent.
  const uint64_t gd_gen_before_opaque = render.gpuDrivenDrawGeneration();
  expect_true("addOpaqueMeshDraw v1 replaces v2 gpu-driven",
              render.addOpaqueMeshDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                       nullptr, nullptr, m1, 0.5f,
                                       cgltf_alpha_mode_opaque, false, {}, v1));
  expect_true("P1-2: opaque replacing stale gpu-driven bumps generation",
              render.gpuDrivenDrawGeneration() == gd_gen_before_opaque + 1u);
  expect_eq_size("gpu-driven draw count 0 after opaque replace",
                 render.gpuDrivenDrawCount(), 0u);
  expect_eq_size("opaque draw count 1", render.opaqueMeshDrawCount(), 1u);
  expect_true("v2 evicted by v1 opaque", !render.hasMeshDraw(v2));
  expect_true("v1 present in opaque", render.hasMeshDraw(v1));

  // Cross-bucket replacement: GpuDriven -> Transparent bumps generation too.
  expect_true("addGpuDrivenDraw v2 for transparent replace",
              render.addGpuDrivenDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                      nullptr, nullptr, m2, 0.5f,
                                      cgltf_alpha_mode_opaque, false, v2));
  const uint64_t gd_gen_before_trans = render.gpuDrivenDrawGeneration();
  expect_true("addTransparentMeshDraw v1 replaces v2 gpu-driven",
              render.addTransparentMeshDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                            nullptr, nullptr, m1, 0.5f, false,
                                            {}, v1));
  expect_true("P1-2: transparent replacing stale gpu-driven bumps generation",
              render.gpuDrivenDrawGeneration() == gd_gen_before_trans + 1u);
  expect_eq_size("gpu-driven draw count 0 after transparent replace",
                 render.gpuDrivenDrawCount(), 0u);
  expect_eq_size("transparent draw count 1",
                 render.transparentMeshDrawCount(), 1u);
  expect_true("v2 evicted by v1 transparent", !render.hasMeshDraw(v2));
  expect_true("v1 present in transparent", render.hasMeshDraw(v1));
  expect_true("removeMeshDraw(v1) transparent", render.removeMeshDraw(v1));
  expect_eq_size("transparent draw count 0 after remove",
                 render.transparentMeshDrawCount(), 0u);

  // P1-2 capacity test: replacing a stale-generation occupant at
  // ForwardRenderPath::k_max_opaque_draws (256) must succeed while a brand-new
  // slot is rejected.
  constexpr uint32_t k_max_opaque_draws = 256u;
  for (uint32_t s = 0; s < k_max_opaque_draws; ++s) {
    const EntityId id = makeEntityId(s, 1u);
    expect_true("fill opaque bucket",
                render.addOpaqueMeshDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                         nullptr, nullptr, m1, 0.5f,
                                         cgltf_alpha_mode_opaque, false, {},
                                         id));
  }
  expect_eq_size("opaque bucket full", render.opaqueMeshDrawCount(),
                 k_max_opaque_draws);
  const EntityId extra_slot = makeEntityId(k_max_opaque_draws, 1u);
  expect_true("brand-new slot rejected at capacity",
              !render.addOpaqueMeshDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                        nullptr, nullptr, m1, 0.5f,
                                        cgltf_alpha_mode_opaque, false, {},
                                        extra_slot));
  const EntityId slot0_v2 = makeEntityId(0u, 2u);
  expect_true("P1-2: new gen replacing stale occupant succeeds at capacity",
              render.addOpaqueMeshDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                       nullptr, nullptr, m2, 0.5f,
                                       cgltf_alpha_mode_opaque, false, {},
                                       slot0_v2));
  expect_eq_size("opaque count stays at limit", render.opaqueMeshDrawCount(),
                 k_max_opaque_draws);
  expect_true("slot0_v2 present", render.hasMeshDraw(slot0_v2));
  expect_true("slot0_v1 evicted", !render.hasMeshDraw(makeEntityId(0u, 1u)));
  render.clearAllMeshDraws();

  // P1-2 capacity test for GpuDriven bucket.
  render.beginGpuDrivenDrawBatch();
  for (uint32_t s = 0; s < k_max_gpu_driven_instances; ++s) {
    const EntityId id = makeEntityId(s, 1u);
    if (!render.addGpuDrivenDraw(gpu_mesh, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, m1, 0.5f, cgltf_alpha_mode_opaque,
                                 false, id)) {
      expect_true("fill gpu-driven bucket", false);
      break;
    }
  }
  render.endGpuDrivenDrawBatch();
  expect_eq_size("gpu-driven bucket full", render.gpuDrivenDrawCount(),
                 k_max_gpu_driven_instances);
  const EntityId gd_extra = makeEntityId(k_max_gpu_driven_instances, 1u);
  expect_true("brand-new gpu-driven slot rejected at capacity",
              !render.addGpuDrivenDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                       nullptr, nullptr, m1, 0.5f,
                                       cgltf_alpha_mode_opaque, false,
                                       gd_extra));
  const EntityId gd_slot0_v2 = makeEntityId(0u, 2u);
  expect_true("P1-2: new gen replacing stale gpu-driven succeeds at capacity",
              render.addGpuDrivenDraw(gpu_mesh, nullptr, nullptr, nullptr,
                                      nullptr, nullptr, m2, 0.5f,
                                      cgltf_alpha_mode_opaque, false,
                                      gd_slot0_v2));
  expect_eq_size("gpu-driven count stays at limit", render.gpuDrivenDrawCount(),
                 k_max_gpu_driven_instances);
  expect_true("gd_slot0_v2 present", render.hasMeshDraw(gd_slot0_v2));
  expect_true("gd_slot0_v1 evicted", !render.hasMeshDraw(makeEntityId(0u, 1u)));
  render.clearAllMeshDraws();
}

}  // namespace

int main() {
  if (!Blunder::g_runtime_global_context.m_logger_system) {
    Blunder::g_runtime_global_context.m_logger_system =
        eastl::make_shared<Blunder::LogSystem>();
  }
  test_slot_recycling_and_stale_rejection();
  test_bit31_aliasing_rejected();
  test_generation_wrap_around();
  test_all_components_and_bound_object_cleanup();
  test_hierarchy_and_name_chain_unlink();
  test_leaf_destroy_skips_rebuilds();
  test_dirty_queue_filters_destroyed_ids();
  test_export_order_after_hard_delete();
  test_hard_delete_preserves_live_order_and_group_target();
  test_tombstone_and_serialization_compat();
  test_render_system_generational_draw_slot();
  Blunder::g_runtime_global_context.m_logger_system.reset();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "scene_generational_entity_test: all passed\n");
  return 0;
}
