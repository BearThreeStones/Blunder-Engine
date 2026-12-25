#pragma once

#include "EASTL/shared_ptr.h"
#include "EASTL/sort.h"
#include "EASTL/string.h"
#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"

#include "runtime/core/math/geometry.h"
#include "runtime/core/math/math_types.h"
#include "runtime/core/object/entity_store.h"
#include "runtime/core/object/object_id.h"
#include "runtime/function/scene/entity.h"
#include "runtime/function/scene/camera_component.h"
#include "runtime/function/scene/camera_follow_component.h"
#include "runtime/function/scene/leash_component.h"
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

class MeshLoader;
class Object;
class Skeleton;

/// Runtime container for entities spawned from a Scene asset (Stride SceneInstance).
class SceneInstance final : public IEntityStore {
 public:
  SceneInstance() = default;
  ~SceneInstance();

  /// False when the entity loop aborted (overlay close / heartbeat stop).
  bool instantiate(const Scene& scene);
  /// True only after a full `instantiate` pass. Attach must not run otherwise.
  bool instantiateCompleted() const { return m_instantiate_completed; }
  void clear();

  void setParent(SceneInstance* parent);
  SceneInstance* getParent() const { return m_parent_instance; }

  void setRootTransform(const Vec3& position, const Quat& rotation,
                      const Vec3& scale);
  Mat4 getSceneToWorldMatrix() const;

  const eastl::string& getSourcePath() const { return m_source_path; }
  void setSourcePath(eastl::string path) { m_source_path = eastl::move(path); }

  /// Loaded scene text. Tick keeps using these entities; save projects them
  /// back onto this text. Call after `instantiate` (`instantiate` clears it).
  void setSceneDocument(eastl::shared_ptr<SceneDocument> document);
  const SceneDocument* sceneDocument() const;

  EntityId createEntity(eastl::string name, const Vec3& position,
                        const Quat& rotation, const Vec3& scale,
                        EntityId parent_id = k_invalid_entity_id) override;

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
    const size_t n = m_entities.size();
    size_t steps = 0;
    for (size_t idx = idToIndex(it->second);
         idx < n && idx < m_next_same_name.size() && steps < n; ++steps) {
      fn(indexToId(idx), m_entities[idx]);
      const uint32_t next = m_next_same_name[idx];
      if (next == k_invalid_slot) {
        break;
      }
      idx = next;
    }
  }
  void collectActiveMeshRendererIdsInSubtree(EntityId root_id,
                                             eastl::vector<EntityId>& out_ids,
                                             size_t max_out_size = ~size_t{0}) const;

  size_t getEntityCount() const { return m_entities.size(); }
  Mat4 getWorldMatrix(EntityId id) const;

  void markTransformsDirty() override { m_world_matrices_dirty = true; }
  bool isWorldMatricesDirty() const { return m_world_matrices_dirty; }
  /// Topology / mesh-bind identity for draw-list reuse. Bumps when mesh
  /// renderers, streamed binds, or visibility change. Camera TRS and mesh
  /// pose changes do not bump: Player follow-cam / idle CCT would otherwise
  /// rebuild every draw every tick. Pose patches use
  /// consumeChangedMeshWorldIds().
  uint64_t sceneGeneration() const { return m_scene_generation; }
  /// Structural mesh-topology generation. Bumped on clear, setMeshRenderer,
  /// clearMeshRenderer, bindStreamedMeshes, rebindMeshRendererMaterialsFromMeshes,
  /// setEntityParent, softDeleteEntity, and restoreEntity. NOT bumped by
  /// setObjectActive alone so active toggles can use incremental visibility
  /// patching via consumeChangedMeshVisibilityIds().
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
    for (size_t i = 0; i < m_entities.size(); ++i) {
      fn(indexToId(i), m_entities[i]);
    }
  }

  template <typename Fn>
  void forEachChild(EntityId parent_id, const Fn& fn) const {
    if (!isValid(parent_id)) {
      for (size_t i = 0; i < m_entities.size(); ++i) {
        if (!isValid(m_entities[i].getParentId())) {
          fn(indexToId(i), m_entities[i]);
        }
      }
      return;
    }
    const size_t parent_index = idToIndex(parent_id);
    if (parent_index >= m_first_child.size()) {
      return;
    }
    const size_t n = m_entities.size();
    size_t sibling_steps = 0;
    for (uint32_t child_idx = m_first_child[parent_index];
         child_idx != k_invalid_slot; child_idx = m_next_sibling[child_idx]) {
      if (++sibling_steps > n || child_idx >= n) {
        break;
      }
      fn(indexToId(child_idx), m_entities[child_idx]);
    }
  }

  bool exportToScene(Scene& out_scene) const;

  void setMeshRenderer(EntityId id, MeshRendererComponent renderer);
  void clearMeshRenderer(EntityId id);
  bool hasMeshRenderer(EntityId id) const;
  size_t meshRendererCount() const { return m_mesh_renderer_entities.size(); }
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
    const size_t count = m_mesh_renderer_entities.size();
    for (size_t i = 0; i < count; ++i) {
      const EntityId id = m_mesh_renderer_entities[i];
      if (isOmittedFromDocument(id)) {
        continue;
      }
      fn(id, m_mesh_renderer_data[i]);
    }
  }

  void setCamera(EntityId id, CameraComponent camera);
  const CameraComponent* getCamera(EntityId id) const;
  CameraComponent* getCamera(EntityId id);
  void clearCamera(EntityId id);
  template <typename Fn>
  void forEachCamera(const Fn& fn) const {
    for (const auto& entry : m_cameras) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setCameraFollow(EntityId id, CameraFollowComponent follow);
  const CameraFollowComponent* getCameraFollow(EntityId id) const;
  CameraFollowComponent* getCameraFollow(EntityId id);
  void clearCameraFollow(EntityId id);
  template <typename Fn>
  void forEachCameraFollow(const Fn& fn) const {
    for (const auto& entry : m_camera_follows) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setLeash(EntityId id, LeashComponent leash);
  const LeashComponent* getLeash(EntityId id) const;
  LeashComponent* getLeash(EntityId id);
  void clearLeash(EntityId id);
  template <typename Fn>
  void forEachLeash(const Fn& fn) const {
    for (const auto& entry : m_leashes) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setLight(EntityId id, LightComponent light);
  const LightComponent* getLight(EntityId id) const;
  LightComponent* getLight(EntityId id);
  void clearLight(EntityId id);
  template <typename Fn>
  void forEachLight(const Fn& fn) const {
    for (const auto& entry : m_lights) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setFog(EntityId id, FogComponent fog);
  const FogComponent* getFog(EntityId id) const;
  void clearFog(EntityId id);
  template <typename Fn>
  void forEachFog(const Fn& fn) const {
    for (const auto& entry : m_fogs) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setCollider(EntityId id, ColliderComponent collider);
  const ColliderComponent* getCollider(EntityId id) const;
  void clearCollider(EntityId id);
  template <typename Fn>
  void forEachCollider(const Fn& fn) const {
    for (const auto& entry : m_colliders) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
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
    for (const auto& entry : m_environments) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setLightArea(EntityId id, LightAreaComponent area);
  LightAreaComponent* getLightArea(EntityId id);
  const LightAreaComponent* getLightArea(EntityId id) const;
  template <typename Fn>
  void forEachLightArea(const Fn& fn) {
    for (auto& entry : m_light_areas) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }
  template <typename Fn>
  void forEachLightArea(const Fn& fn) const {
    for (const auto& entry : m_light_areas) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setGpuParticle(EntityId id, GpuParticleComponent particles);
  GpuParticleComponent* getGpuParticle(EntityId id);
  const GpuParticleComponent* getGpuParticle(EntityId id) const;
  template <typename Fn>
  void forEachGpuParticle(const Fn& fn) {
    for (auto& entry : m_gpu_particles) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setGpuParticleCollisionBox(EntityId id,
                                  GpuParticleCollisionBoxComponent box);
  const GpuParticleCollisionBoxComponent* getGpuParticleCollisionBox(
      EntityId id) const;
  template <typename Fn>
  void forEachGpuParticleCollisionBox(const Fn& fn) const {
    for (const auto& entry : m_particle_collision_boxes) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setMultiMesh(EntityId id, MultiMeshComponent mesh);
  MultiMeshComponent* getMultiMesh(EntityId id);
  const MultiMeshComponent* getMultiMesh(EntityId id) const;
  template <typename Fn>
  void forEachMultiMesh(const Fn& fn) {
    for (auto& entry : m_multimeshes) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  /// Slot is an index on this entity (0..7). Path3D and PathFollow are separate.
  void setLine3D(EntityId id, int slot, Line3DComponent line);
  Line3DComponent* getLine3D(EntityId id, int slot);
  const Line3DComponent* getLine3D(EntityId id, int slot) const;
  template <typename Fn>
  void forEachLine3D(const Fn& fn) {
    for (auto& entry : m_lines) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      for (size_t slot = 0; slot < entry.second.size(); ++slot) {
        if (!entry.second[slot].used) {
          continue;
        }
        fn(entry.first, static_cast<int>(slot), entry.second[slot].line);
      }
    }
  }
  template <typename Fn>
  void forEachLine3D(const Fn& fn) const {
    for (const auto& entry : m_lines) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      for (size_t slot = 0; slot < entry.second.size(); ++slot) {
        if (!entry.second[slot].used) {
          continue;
        }
        fn(entry.first, static_cast<int>(slot), entry.second[slot].line);
      }
    }
  }

  void setPath3D(EntityId id, Path3DComponent path);
  const Path3DComponent* getPath3D(EntityId id) const;
  void setPathFollow(EntityId id, PathFollowComponent follow);
  PathFollowComponent* getPathFollow(EntityId id);
  template <typename Fn>
  void forEachPathFollow(const Fn& fn) {
    for (auto& entry : m_path_follows) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  void setLabel3D(EntityId id, Label3DComponent label);
  Label3DComponent* getLabel3D(EntityId id);
  template <typename Fn>
  void forEachLabel3D(const Fn& fn) {
    for (auto& entry : m_labels) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
  }

  template <typename Fn>
  void forEachCharacterController(const Fn& fn) const {
    for (const auto& entry : m_character_controllers) {
      if (isTombstoned(entry.first)) {
        continue;
      }
      fn(entry.first, entry.second);
    }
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

  size_t boundObjectCount() const { return m_bound_object_ids_by_entity.size(); }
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

  EntityId indexToId(size_t index) const;
  size_t idToIndex(EntityId id) const;
  bool validateParentChains() const;
  void linkChild(size_t child_index, EntityId parent_id);
  void unlinkChild(size_t child_index);
  void rebuildHierarchyFlags();
  void updateSubtreeHierarchyFlags(size_t root_index,
                                   bool queue_visibility_changes);
  void queueMeshWorldChange(EntityId id);
  void queueMeshVisibilityChange(EntityId id);
  void rebuildWorldMatrices();
  void updateWorldMatricesForEntityAndDescendants(EntityId id);
  void noteChangedWorld(size_t index, const Mat4& previous, const Mat4& next);
  Mat4 composeWorldFromLocals(EntityId id) const;

  eastl::string m_source_path;
  eastl::shared_ptr<SceneDocument> m_scene_document;
  SceneInstance* m_parent_instance{nullptr};
  Vec3 m_root_position{0.0f};
  Quat m_root_rotation{glm::identity<Quat>()};
  Vec3 m_root_scale{1.0f, 1.0f, 1.0f};

  eastl::vector<Entity> m_entities;
  eastl::vector<Mat4> m_world_matrices;
  // Persistent intrusive hierarchy links (indexed by entity index = id - 1).
  eastl::vector<uint32_t> m_first_child;
  eastl::vector<uint32_t> m_last_child;
  eastl::vector<uint32_t> m_next_sibling;
  eastl::vector<uint32_t> m_prev_sibling;
  // Cached flat hierarchy flags (indexed by entity index = id - 1).
  eastl::vector<uint8_t> m_active_in_hierarchy;
  eastl::vector<uint8_t> m_omitted_from_document;
  mutable eastl::vector<size_t> m_traversal_scratch;
  eastl::unordered_map<eastl::string, EntityId> m_name_to_id;
  // Intrusive chain of entities sharing the same name (indexed by entity index).
  // m_name_to_id keeps the first entity for findEntityByName() semantics.
  eastl::vector<uint32_t> m_next_same_name;
  // Dense sparse-set storage for MeshRendererComponent.
  eastl::vector<EntityId> m_mesh_renderer_entities;
  eastl::vector<MeshRendererComponent> m_mesh_renderer_data;
  eastl::vector<uint32_t> m_mesh_renderer_slot_by_entity;
  uint32_t m_pending_mesh_renderer_count{0};
  eastl::unordered_map<EntityId, CameraComponent> m_cameras;
  eastl::unordered_map<EntityId, CameraFollowComponent> m_camera_follows;
  eastl::unordered_map<EntityId, LeashComponent> m_leashes;
  eastl::unordered_map<EntityId, LightComponent> m_lights;
  eastl::unordered_map<EntityId, FogComponent> m_fogs;
  eastl::unordered_map<EntityId, ColliderComponent> m_colliders;
  eastl::unordered_map<EntityId, CharacterControllerComponent> m_character_controllers;
  eastl::unordered_map<EntityId, EnvironmentComponent> m_environments;
  eastl::unordered_map<EntityId, LightAreaComponent> m_light_areas;
  eastl::unordered_map<EntityId, GpuParticleComponent> m_gpu_particles;
  eastl::unordered_map<EntityId, GpuParticleCollisionBoxComponent>
      m_particle_collision_boxes;
  eastl::unordered_map<EntityId, MultiMeshComponent> m_multimeshes;
  struct Line3DSlot final {
    bool used{false};
    Line3DComponent line{};
  };
  eastl::unordered_map<EntityId, eastl::vector<Line3DSlot>> m_lines;
  eastl::unordered_map<EntityId, Path3DComponent> m_paths;
  eastl::unordered_map<EntityId, PathFollowComponent> m_path_follows;
  eastl::unordered_map<EntityId, Label3DComponent> m_labels;
  /// Objects created for Behaviour-bearing entities; destroyed on clear().
  eastl::vector<ObjectId> m_bound_object_ids;
  eastl::unordered_map<EntityId, ObjectId> m_bound_object_ids_by_entity;
  eastl::unordered_map<EntityId, eastl::string> m_default_animation_clip_names;
  AABB m_world_bounds{};
  bool m_has_world_bounds{false};
  bool m_world_matrices_dirty{true};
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

  void bumpSceneGeneration() { ++m_scene_generation; }
  void bumpMeshTopologyGeneration() { ++m_mesh_topology_generation; }
};

/// Prefer Main camera; else first camera in ascending EntityId order (stable).
/// Walks `m_cameras`, not every entity. EntityId is slot index + 1, so sorting
/// by id matches `idToIndex` / `forEachEntity` order.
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
                return a.entity_id < b.entity_id;
              });
  return resolvePlayCamera(cams.data(), cams.size(), aspect,
                           getDebugCameraOverrideEntityId());
}

}  // namespace Blunder
