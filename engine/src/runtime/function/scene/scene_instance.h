#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/sort.h"
#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"

#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/core/object/entity_store.h"
#include "runtime/core/object/object_id.h"
#include "runtime/function/scene/component_pool.h"
#include "runtime/function/scene/transform_hierarchy.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/tether_component.h"
#include "runtime/function/scene/line3d_component.h"
#include "runtime/function/scene/character_controller_component.h"
#include "runtime/function/scene/collider_component.h"
#include "runtime/function/scene/environment_component.h"
#include "runtime/function/scene/fog_component.h"
#include "runtime/function/scene/gpu_particle_component.h"
#include "runtime/function/scene/light_area_component.h"
#include "runtime/function/scene/world_content_component.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/play_camera_resolve.h"
#include "runtime/function/scene/entity_id.h"
#include "runtime/function/scene/scene.h"
#include "runtime/function/scene/scene_document.h"

namespace Blunder {

class JobSystem;
class MeshLoader;
class Object;
class Skeleton;

/// Runtime container for entities spawned from a Scene asset (Stride SceneInstance).
class BLUNDER_CORE_API SceneInstance final : public IEntityStore {
 public:
  SceneInstance();
  ~SceneInstance();

  /// Monotonic process-wide identifier distinguishing SceneInstance lifetimes
  /// even when the allocator reuses the same heap address (ABA guard).
  uint64_t instanceUid() const { return m_instance_uid; }

  /// False when the entity loop aborted (overlay close / heartbeat stop).
  bool instantiate(const Scene& scene);
  /// True only after a full `instantiate` pass. Attach must not run otherwise.
  bool instantiateCompleted() const { return m_instantiate_completed; }
  void clear();

  void setParent(SceneInstance* parent);
  SceneInstance* getParent() const { return m_parent_instance; }

  /// Optional JobSystem override for transform propagation. Setting nullptr
  /// explicitly forces serial execution even when g_runtime_global_context
  /// has a live JobSystem. Call clearJobSystemOverride() to restore default.
  void setJobSystem(JobSystem* job_system) {
    m_job_system_override = job_system;
    m_has_job_system_override = true;
  }
  void clearJobSystemOverride() {
    m_job_system_override = nullptr;
    m_has_job_system_override = false;
  }
  JobSystem* jobSystem() const { return m_job_system_override; }
  JobSystem* resolveJobSystem() const;

  void setRootTransform(const Vec3& position, const Quat& rotation,
                        const Vec3& scale);
  Mat4 getSceneToWorldMatrix() const;

  const eastl::string& getSourcePath() const { return m_source_path; }
  void setSourcePath(eastl::string path) { m_source_path = eastl::move(path); }

  /// Loaded scene text. Tick keeps using these entities; save projects them
  /// back onto this text. Call after `instantiate` (`instantiate` clears it).
  void setSceneDocument(eastl::shared_ptr<SceneDocument> document);
  const SceneDocument* sceneDocument() const;

  /// True iff `id` has a non-zero generation and matches a live slot
  /// (including tombstoned entities, excluding hard-destroyed/stale handles).
  bool isValidEntity(EntityId id) const {
    uint32_t slot = 0u;
    return tryResolveSlot(id, slot);
  }

  EntityId createEntity(eastl::string name, const Vec3& position,
                        const Quat& rotation, const Vec3& scale,
                        EntityId parent_id = k_invalid_entity_id) override;
  /// Hard-destroy: unlinks hierarchy & name chain, releases bound Object &
  /// components, bumps slot generation, and recycles the slot via free-list.
  bool destroyEntity(EntityId id);

  bool getTransform(EntityId id, Vec3& out_position, Quat& out_rotation,
                    Vec3& out_scale) const override;
  bool setTransform(EntityId id, const Vec3& position, const Quat& rotation,
                    const Vec3& scale) override;
  bool setEntityParent(EntityId id, EntityId new_parent_id);

  /// Soft-delete: keep EntityId stable; hide from editable document.
  bool softDeleteEntity(EntityId id);
  bool restoreEntity(EntityId id);
  bool isTombstoned(EntityId id) const;
  /// True if this entity or any ancestor is tombstoned (hidden from document).
  bool isOmittedFromDocument(EntityId id) const;

  bool isObjectActive(EntityId id) const;
  void setObjectActive(EntityId id, bool active);
  /// Object Active and every ancestor is Object Active, and not tombstoned.
  bool isActiveInHierarchy(EntityId id) const;

  const Entity* getEntity(EntityId id) const;
  Entity* getEntity(EntityId id);
  EntityId findEntityByName(const eastl::string& name) const;
  template <typename Fn>
  void forEachEntityByName(const eastl::string& name, const Fn& fn) const {
    const auto it = m_name_to_id.find(name);
    if (it == m_name_to_id.end()) {
      return;
    }
    uint32_t slot = 0u;
    if (!tryResolveSlot(it->second, slot)) {
      return;
    }
    const size_t n = m_entities.size();
    size_t steps = 0;
    while (slot != k_invalid_slot && slot < n &&
           slot < m_next_same_name.size() && steps < n) {
      if (m_slot_alive[slot] != 0u) {
        fn(slotToId(slot), m_entities[slot]);
      }
      slot = m_next_same_name[slot];
      ++steps;
    }
  }
  void collectActiveMeshRendererIdsInSubtree(EntityId root_id,
                                             eastl::vector<EntityId>& out_ids,
                                             size_t max_out_size = ~size_t{0}) const;

  /// Live entity count (includes tombstones, excludes hard-destroyed slots).
  size_t getEntityCount() const { return m_live_entities.size(); }
  /// Total allocated slot high-water mark (includes free slots).
  size_t entitySlotCount() const { return m_slot_generations.size(); }
  Mat4 getWorldMatrix(EntityId id) const;
  uint32_t getEntityDepth(EntityId id) const;
  /// Note: `ensureWorldMatrices()` does not guarantee `!isTopologyDirty()`
  /// after a leaf `destroyEntity()`, which leaves the topology rebuild lazy.
  const TransformHierarchy& transformHierarchy() const {
    return m_transform_hierarchy;
  }

  void markTransformsDirty() override {
    m_sync_locals_from_entities = true;
    m_world_matrices_dirty = true;
  }
  bool isWorldMatricesDirty() const { return m_world_matrices_dirty; }
  /// Topology / mesh-bind identity for draw-list reuse. Bumps when mesh
  /// renderers, streamed binds, or visibility change. Camera TRS and mesh
  /// pose changes do not bump: Player follow-cam / idle CCT would otherwise
  /// rebuild every draw every tick. Pose patches use
  /// consumeChangedMeshWorldIds().
  uint64_t sceneGeneration() const { return m_scene_generation; }
  /// Structural mesh-topology generation. Bumped on clear, setMeshRenderer,
  /// clearMeshRenderer, bindStreamedMeshes, rebindMeshRendererMaterialsFromMeshes,
  /// setEntityParent, destroyEntity, softDeleteEntity, and restoreEntity. NOT
  /// bumped by setObjectActive alone so active toggles can use incremental
  /// visibility patching via consumeChangedMeshVisibilityIds().
  uint64_t meshTopologyGeneration() const { return m_mesh_topology_generation; }
  /// Non-consuming monotonic counter bumped whenever a mesh renderer's world
  /// matrix actually changes. Safe for observers (e.g. SDFGI) after
  /// consumeChangedMeshWorldIds() has already drained the per-entity list.
  uint64_t meshWorldGeneration() const { return m_mesh_world_generation; }
  /// Non-consuming query of the second changed-mesh-world record: appends the
  /// mesh renderer ids whose world matrix changed after `since_generation`
  /// (a prior meshWorldGeneration() value) to `out_ids`, possibly with
  /// duplicates. consumeChangedMeshWorldIds() does not clear this record.
  /// Returns false when the record no longer reaches back to
  /// `since_generation` (trimmed or scene cleared); callers must then assume
  /// any mesh may have changed.
  bool collectMeshWorldChangesSince(uint64_t since_generation,
                                    eastl::vector<EntityId>& out_ids) const;
  enum class MeshStateChangeKind : uint8_t {
    Upsert = 0,
    Remove = 1,
  };
  struct MeshStateChange final {
    EntityId id{k_invalid_entity_id};
    uint64_t generation{0};
    MeshStateChangeKind kind{MeshStateChangeKind::Upsert};
  };
  /// Non-consuming monotonic counter bumped whenever a mesh renderer's
  /// structural or effective visibility state changes (add, remove, mesh or
  /// material rebind, visibility toggle, soft-delete, restore, reparent, or
  /// destroy).
  uint64_t meshStateGeneration() const { return m_mesh_state_generation; }
  /// Non-consuming query of structural/visibility mesh state changes after
  /// `since_generation` in chronological order. Preserves dead EntityIds on
  /// Remove entries so observers can evict hard-destroyed entities. Returns
  /// false when trimmed or after clear().
  bool collectMeshStateChangesSince(
      uint64_t since_generation,
      eastl::vector<MeshStateChange>& out_changes) const;
  /// Unique mesh renderer entities whose world matrix changed since last consume.
  eastl::vector<EntityId> consumeChangedMeshWorldIds();
  /// Unique mesh renderer entities whose effective hierarchy visibility flipped
  /// since last consume.
  eastl::vector<EntityId> consumeChangedMeshVisibilityIds();
  /// Unique collider entities whose world matrix changed since last consume.
  eastl::vector<EntityId> consumeChangedColliderWorldIds();
  void markPhysicsDirty() { m_physics_dirty = true; }
  bool consumePhysicsDirty() {
    const bool dirty = m_physics_dirty;
    m_physics_dirty = false;
    return dirty;
  }
  void ensureWorldMatrices() {
    if (m_world_matrices_dirty) {
      rebuildWorldMatrices();
    }
  }

  EntityId getEntityIdAtIndex(size_t index) const;

  template <typename Fn>
  void forEachEntity(const Fn& fn) const {
    for (EntityId id : m_live_entities) {
      fn(id, m_entities[entitySlotIndex(id)]);
    }
  }

  template <typename Fn>
  void forEachChild(EntityId parent_id, const Fn& fn) const {
    if (!isValid(parent_id)) {
      for (EntityId id : m_live_entities) {
        const Entity& entity = m_entities[entitySlotIndex(id)];
        if (!isValid(entity.getParentId())) {
          fn(id, entity);
        }
      }
      return;
    }
    uint32_t parent_slot = 0u;
    if (!tryResolveSlot(parent_id, parent_slot) ||
        parent_slot >= m_first_child.size()) {
      return;
    }
    const size_t n = m_entities.size();
    size_t sibling_steps = 0;
    for (uint32_t child_slot = m_first_child[parent_slot];
         child_slot != k_invalid_slot;
         child_slot = m_next_sibling[child_slot]) {
      if (++sibling_steps > n || child_slot >= n) {
        break;
      }
      fn(slotToId(child_slot), m_entities[child_slot]);
    }
  }

  bool exportToScene(Scene& out_scene) const;

  void setMeshRenderer(EntityId id, MeshRendererComponent renderer);
  void clearMeshRenderer(EntityId id);
  bool hasMeshRenderer(EntityId id) const;
  size_t meshRendererCount() const { return m_mesh_renderers.size(); }
  uint32_t pendingMeshRendererCount() const {
    return m_pending_mesh_renderer_count;
  }
  const MeshRendererComponent* getMeshRenderer(EntityId id) const;
  /// Bind pending Mesh Loader keys once those unique meshes are CPU-resident.
  void bindStreamedMeshes(MeshLoader& loader);
  /// After dropScene, restamp or re-submit unique keys still pending on this instance.
  void requeuePendingMeshes(MeshLoader& loader);
  /// Copy MeshAsset materials onto MeshRenderers after deferred hydrate.
  /// Skips renderers that already hold a textured override.
  void rebindMeshRendererMaterialsFromMeshes();
  template <typename Fn>
  void forEachMeshRenderer(const Fn& fn) const {
    m_mesh_renderers.forEach(
        [&](EntityId id, const MeshRendererComponent& renderer) {
          if (isOmittedFromDocument(id)) {
            return;
          }
          fn(id, renderer);
        });
  }

  void setCamera(EntityId id, CameraComponent camera);
  const CameraComponent* getCamera(EntityId id) const;
  CameraComponent* getCamera(EntityId id);
  void clearCamera(EntityId id);
  template <typename Fn>
  void forEachCamera(const Fn& fn) const {
    m_cameras.forEach([&](EntityId id, const CameraComponent& camera) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, camera);
    });
  }

  void setCameraFollow(EntityId id, CameraFollowComponent follow);
  const CameraFollowComponent* getCameraFollow(EntityId id) const;
  CameraFollowComponent* getCameraFollow(EntityId id);
  void clearCameraFollow(EntityId id);
  template <typename Fn>
  void forEachCameraFollow(const Fn& fn) const {
    m_camera_follows.forEach(
        [&](EntityId id, const CameraFollowComponent& follow) {
          if (isTombstoned(id)) {
            return;
          }
          fn(id, follow);
        });
  }

  void setTether(EntityId id, TetherComponent tether);
  const TetherComponent* getTether(EntityId id) const;
  TetherComponent* getTether(EntityId id);
  void clearTether(EntityId id);
  template <typename Fn>
  void forEachTether(const Fn& fn) const {
    m_tethers.forEach([&](EntityId id, const TetherComponent& tether) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, tether);
    });
  }

  void setLight(EntityId id, LightComponent light);
  const LightComponent* getLight(EntityId id) const;
  LightComponent* getLight(EntityId id);
  void clearLight(EntityId id);
  template <typename Fn>
  void forEachLight(const Fn& fn) const {
    m_lights.forEach([&](EntityId id, const LightComponent& light) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, light);
    });
  }

  void setFog(EntityId id, FogComponent fog);
  const FogComponent* getFog(EntityId id) const;
  void clearFog(EntityId id);
  template <typename Fn>
  void forEachFog(const Fn& fn) const {
    m_fogs.forEach([&](EntityId id, const FogComponent& fog) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, fog);
    });
  }

  void setCollider(EntityId id, ColliderComponent collider);
  const ColliderComponent* getCollider(EntityId id) const;
  void clearCollider(EntityId id);
  template <typename Fn>
  void forEachCollider(const Fn& fn) const {
    m_colliders.forEach([&](EntityId id, const ColliderComponent& collider) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, collider);
    });
  }

  void setCharacterController(EntityId id, CharacterControllerComponent cct);
  const CharacterControllerComponent* getCharacterController(EntityId id) const;
  CharacterControllerComponent* getCharacterController(EntityId id);
  void clearCharacterController(EntityId id);

  void setEnvironment(EntityId id, EnvironmentComponent environment);
  const EnvironmentComponent* getEnvironment(EntityId id) const;
  void clearEnvironment(EntityId id);
  template <typename Fn>
  void forEachEnvironment(const Fn& fn) const {
    m_environments.forEach(
        [&](EntityId id, const EnvironmentComponent& env) {
          if (isTombstoned(id)) {
            return;
          }
          fn(id, env);
        });
  }

  void setLightArea(EntityId id, LightAreaComponent area);
  LightAreaComponent* getLightArea(EntityId id);
  const LightAreaComponent* getLightArea(EntityId id) const;
  template <typename Fn>
  void forEachLightArea(const Fn& fn) {
    m_light_areas.forEach([&](EntityId id, LightAreaComponent& area) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, area);
    });
  }
  template <typename Fn>
  void forEachLightArea(const Fn& fn) const {
    m_light_areas.forEach([&](EntityId id, const LightAreaComponent& area) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, area);
    });
  }

  void setGpuParticle(EntityId id, GpuParticleComponent particles);
  GpuParticleComponent* getGpuParticle(EntityId id);
  const GpuParticleComponent* getGpuParticle(EntityId id) const;
  template <typename Fn>
  void forEachGpuParticle(const Fn& fn) {
    m_gpu_particles.forEach([&](EntityId id, GpuParticleComponent& particles) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, particles);
    });
  }

  void setGpuParticleCollisionBox(EntityId id,
                                  GpuParticleCollisionBoxComponent box);
  const GpuParticleCollisionBoxComponent* getGpuParticleCollisionBox(
      EntityId id) const;
  template <typename Fn>
  void forEachGpuParticleCollisionBox(const Fn& fn) const {
    m_particle_collision_boxes.forEach(
        [&](EntityId id, const GpuParticleCollisionBoxComponent& box) {
          if (isTombstoned(id)) {
            return;
          }
          fn(id, box);
        });
  }

  void setMultiMesh(EntityId id, MultiMeshComponent mesh);
  MultiMeshComponent* getMultiMesh(EntityId id);
  const MultiMeshComponent* getMultiMesh(EntityId id) const;
  template <typename Fn>
  void forEachMultiMesh(const Fn& fn) {
    m_multimeshes.forEach([&](EntityId id, MultiMeshComponent& mesh) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, mesh);
    });
  }

  /// Slot is an index on this entity (0..7). Path3D and PathFollow are separate.
  void setLine3D(EntityId id, int slot, Line3DComponent line);
  Line3DComponent* getLine3D(EntityId id, int slot);
  const Line3DComponent* getLine3D(EntityId id, int slot) const;
  template <typename Fn>
  void forEachLine3D(const Fn& fn) {
    m_lines.forEach([&](EntityId id, eastl::vector<Line3DSlot>& slots) {
      if (isTombstoned(id)) {
        return;
      }
      for (size_t slot = 0; slot < slots.size(); ++slot) {
        if (!slots[slot].used) {
          continue;
        }
        fn(id, static_cast<int>(slot), slots[slot].line);
      }
    });
  }
  template <typename Fn>
  void forEachLine3D(const Fn& fn) const {
    m_lines.forEach([&](EntityId id, const eastl::vector<Line3DSlot>& slots) {
      if (isTombstoned(id)) {
        return;
      }
      for (size_t slot = 0; slot < slots.size(); ++slot) {
        if (!slots[slot].used) {
          continue;
        }
        fn(id, static_cast<int>(slot), slots[slot].line);
      }
    });
  }

  void setPath3D(EntityId id, Path3DComponent path);
  const Path3DComponent* getPath3D(EntityId id) const;
  void setPathFollow(EntityId id, PathFollowComponent follow);
  PathFollowComponent* getPathFollow(EntityId id);
  template <typename Fn>
  void forEachPathFollow(const Fn& fn) {
    m_path_follows.forEach([&](EntityId id, PathFollowComponent& follow) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, follow);
    });
  }

  void setLabel3D(EntityId id, Label3DComponent label);
  Label3DComponent* getLabel3D(EntityId id);
  template <typename Fn>
  void forEachLabel3D(const Fn& fn) {
    m_labels.forEach([&](EntityId id, Label3DComponent& label) {
      if (isTombstoned(id)) {
        return;
      }
      fn(id, label);
    });
  }

  template <typename Fn>
  void forEachCharacterController(const Fn& fn) const {
    m_character_controllers.forEach(
        [&](EntityId id, const CharacterControllerComponent& cct) {
          if (isTombstoned(id)) {
            return;
          }
          fn(id, cct);
        });
  }

  const eastl::vector<eastl::string>& getGroups(EntityId id) const;
  void setGroups(EntityId id, eastl::vector<eastl::string> groups);
  void addGroup(EntityId id, const eastl::string& name);
  void removeGroup(EntityId id, const eastl::string& name);
  bool isInGroup(EntityId id, const eastl::string& name) const;
  void findBoundObjectsInGroup(const eastl::string& name,
                               eastl::vector<Object*>& out_objects);

  bool hasWorldBounds() const { return m_has_world_bounds; }
  const AABB& getWorldBounds() const { return m_world_bounds; }
  void setWorldBounds(const AABB& bounds);
  /// Authored .scene.asset loads do not go through glTF import, so world
  /// bounds stay unset and AABB camera snap never frames centimetre Sponza.
  /// Build the AABB from MeshRenderer local bounds * world matrix.
  bool rebuildWorldBoundsFromMeshes();

  void tick(float delta_time);

  size_t boundObjectCount() const { return m_bound_objects.size(); }
  Object* findBoundObject(EntityId entity_id) const;
  Object* ensureBoundObject(EntityId entity_id);
  void releaseBoundObject(EntityId entity_id);
  eastl::string getDefaultAnimationClipName(EntityId entity_id) const;
  /// Walks entity parents for a bound Object with a Skeleton. Prefers a host
  /// that owns AnimationTree / AnimationPlayer over a nearer rest Skeleton.
  /// When `required_bones` > 0, skips hosts with fewer bones than the mesh
  /// joint list so a child mesh does not bind a shorter skeleton.
  Skeleton* findSkeletonForEntity(EntityId entity_id,
                                  size_t required_bones = 0) const;

 private:
  static constexpr uint32_t k_invalid_slot = ~0u;

  bool tryResolveSlot(EntityId id, uint32_t& out_slot) const {
    if (!isValid(id) || (id & k_entity_reserved_bit_mask) != 0u) {
      return false;
    }
    const uint32_t slot = entitySlotIndex(id);
    if (slot >= m_slot_generations.size() || m_slot_alive[slot] == 0u) {
      return false;
    }
    if (slotToId(slot) != id) {
      return false;
    }
    out_slot = slot;
    return true;
  }

  EntityId slotToId(size_t slot) const {
    return makeEntityId(static_cast<uint32_t>(slot), m_slot_generations[slot]);
  }

  bool validateParentChains() const;
  void linkChild(uint32_t child_slot, EntityId parent_id);
  void unlinkChild(uint32_t child_slot);
  void unlinkEntityName(uint32_t slot);
  void rebuildHierarchyFlags();
  void updateSubtreeHierarchyFlags(uint32_t root_slot,
                                   bool queue_visibility_changes);
  void queueMeshWorldChange(EntityId id);
  void queueMeshVisibilityChange(EntityId id);
  void recordMeshStateChange(EntityId id, MeshStateChangeKind kind);
  void syncLocalsFromEntities();
  bool isSceneToWorldIdentity() const;
  void rebuildWorldMatrices();
  void updateWorldMatricesForEntityAndDescendants(uint32_t root_slot,
                                                  bool clear_dirty);
  void noteChangedWorld(size_t slot, const Mat4& previous, const Mat4& next);
  Mat4 composeWorldFromLocals(uint32_t slot) const;

  uint64_t m_instance_uid{0};
  eastl::string m_source_path;
  eastl::shared_ptr<SceneDocument> m_scene_document;
  SceneInstance* m_parent_instance{nullptr};
  JobSystem* m_job_system_override{nullptr};
  bool m_has_job_system_override{false};
  Vec3 m_root_position{0.0f};
  Quat m_root_rotation{glm::identity<Quat>()};
  Vec3 m_root_scale{1.0f, 1.0f, 1.0f};
  Mat4 m_last_scene_to_world{1.0f};
  bool m_has_last_scene_to_world{false};

  // Per-slot SoA storage (indexed by entitySlotIndex(id)).
  eastl::vector<Entity> m_entities;
  TransformHierarchy m_transform_hierarchy;
  eastl::vector<uint16_t> m_slot_generations;  // 1..2047 (never 0)
  eastl::vector<uint8_t> m_slot_alive;         // 1 = occupied, 0 = free
  eastl::vector<uint32_t> m_slot_to_live_index;
  eastl::vector<EntityId> m_live_entities;     // Dense live EntityIds
  eastl::vector<uint32_t> m_free_slots;        // Recycled slot stack
  // Persistent intrusive hierarchy links (indexed by slot).
  eastl::vector<uint32_t> m_first_child;
  eastl::vector<uint32_t> m_last_child;
  eastl::vector<uint32_t> m_next_sibling;
  eastl::vector<uint32_t> m_prev_sibling;
  // Cached flat hierarchy flags (indexed by slot).
  eastl::vector<uint8_t> m_active_in_hierarchy;
  eastl::vector<uint8_t> m_omitted_from_document;
  mutable eastl::vector<size_t> m_traversal_scratch;
  eastl::unordered_map<eastl::string, EntityId> m_name_to_id;
  // Intrusive chain of entities sharing the same name (indexed by slot).
  // m_name_to_id keeps the first entity for findEntityByName() semantics.
  eastl::vector<uint32_t> m_next_same_name;
  // Sparse-set component pools (zero EntityId hash maps).
  ComponentPool<MeshRendererComponent> m_mesh_renderers;
  uint32_t m_pending_mesh_renderer_count{0};
  ComponentPool<CameraComponent> m_cameras;
  ComponentPool<CameraFollowComponent> m_camera_follows;
  ComponentPool<TetherComponent> m_tethers;
  ComponentPool<LightComponent> m_lights;
  ComponentPool<FogComponent> m_fogs;
  ComponentPool<ColliderComponent> m_colliders;
  ComponentPool<CharacterControllerComponent> m_character_controllers;
  ComponentPool<EnvironmentComponent> m_environments;
  ComponentPool<LightAreaComponent> m_light_areas;
  ComponentPool<GpuParticleComponent> m_gpu_particles;
  ComponentPool<GpuParticleCollisionBoxComponent> m_particle_collision_boxes;
  ComponentPool<MultiMeshComponent> m_multimeshes;
  struct Line3DSlot final {
    bool used{false};
    Line3DComponent line{};
  };
  ComponentPool<eastl::vector<Line3DSlot>> m_lines;
  ComponentPool<Path3DComponent> m_paths;
  ComponentPool<PathFollowComponent> m_path_follows;
  ComponentPool<Label3DComponent> m_labels;
  /// Objects created for Behaviour-bearing entities; destroyed on clear().
  ComponentPool<ObjectId> m_bound_objects;
  ComponentPool<eastl::string> m_default_animation_clip_names;
  AABB m_world_bounds{};
  bool m_has_world_bounds{false};
  bool m_world_matrices_dirty{true};
  bool m_sync_locals_from_entities{false};
  bool m_instantiate_completed{false};
  bool m_physics_dirty{true};
  uint64_t m_scene_generation{0};
  uint64_t m_mesh_topology_generation{0};
  uint64_t m_mesh_world_generation{0};
  eastl::vector<EntityId> m_changed_mesh_world_ids;
  eastl::vector<uint8_t> m_mesh_world_change_queued;
  eastl::vector<EntityId> m_changed_mesh_visibility_ids;
  eastl::vector<uint8_t> m_mesh_visibility_change_queued;
  eastl::vector<EntityId> m_changed_collider_world_ids;
  /// Second, non-consuming record of mesh-renderer world changes (each entry
  /// tagged with the meshWorldGeneration() it produced). Not cleared by
  /// consumeChangedMeshWorldIds(); trimmed oldest-first past
  /// k_mesh_world_change_log_cap.
  struct MeshWorldChange final {
    EntityId id{k_invalid_entity_id};
    uint64_t generation{0};
  };
  static constexpr size_t k_mesh_world_change_log_cap = 8192u;
  eastl::vector<MeshWorldChange> m_mesh_world_change_log;
  /// Generations <= this value have been trimmed from the change log.
  uint64_t m_mesh_world_change_log_floor{0};
  static constexpr size_t k_mesh_state_change_log_cap = 8192u;
  uint64_t m_mesh_state_generation{0};
  uint64_t m_mesh_state_change_log_floor{0};
  eastl::vector<MeshStateChange> m_mesh_state_change_log;

  void bumpSceneGeneration() { ++m_scene_generation; }
  void bumpMeshTopologyGeneration() { ++m_mesh_topology_generation; }
};

/// Prefer Main camera; else first camera in ascending slot order (stable).
/// Walks `m_cameras`, not every entity. Sorting by `entitySlotIndex` preserves
/// deterministic slot-order preference across recycled slots.
inline ResolvedPlayCamera resolvePlayCameraFromScene(const SceneInstance& scene,
                                                     float aspect) {
  eastl::vector<PlayCameraResolveInput> cams;
  scene.forEachCamera([&](EntityId id, const CameraComponent& cam) {
    if (!scene.isActiveInHierarchy(id)) {
      return;
    }
    PlayCameraResolveInput in;
    in.entity_id = id;
    in.world = scene.getWorldMatrix(id);
    in.camera = cam;
    cams.push_back(in);
  });
  eastl::sort(cams.begin(), cams.end(),
              [](const PlayCameraResolveInput& a, const PlayCameraResolveInput& b) {
                return entitySlotIndex(a.entity_id) <
                       entitySlotIndex(b.entity_id);
              });
  return resolvePlayCamera(cams.data(), cams.size(), aspect,
                           getDebugCameraOverrideEntityId());
}

}  // namespace Blunder
