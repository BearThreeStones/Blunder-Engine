#include "runtime/function/render/mesh_loader.h"
#include "runtime/function/scene/scene_instance.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/core/boot_work_heartbeat.h"
#include "runtime/core/log/log_system.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/animation_tree_asset.h"
#include "runtime/core/object/skeleton.h"
#include "runtime/core/object/skeleton_attach_modifier.h"
#include "runtime/core/object/skeleton_look_at_modifier.h"
#include "runtime/core/object/skeleton_spring_bone_modifier.h"
#include "runtime/core/object/skeleton_paper_mouth_modifier.h"
#include "runtime/core/object/missing_skeleton_modifier.h"
#include "runtime/core/object/skeleton_modifier.h"
#include "runtime/function/editor/animation_clip_resolve.h"
#include "runtime/function/editor/inspector_skeleton_modifier_ops.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/physics/physics_manager.h"
#include "runtime/function/scene/scene_serializer.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"

#include "EASTL/algorithm.h"
#include "EASTL/sort.h"

#include <atomic>
#include <cstddef>
#include <cstring>

namespace Blunder {

namespace {

uint64_t nextSceneInstanceUid() {
  static std::atomic<uint64_t> s_next_uid{1u};
  return s_next_uid.fetch_add(1u, std::memory_order_relaxed);
}

const eastl::vector<eastl::string>& emptyGroups() {
  static const eastl::vector<eastl::string> k_empty;
  return k_empty;
}

bool entityHasAnimationTreeTopology(const SceneEntityDefinition& definition) {
  return definition.has_animation_tree ||
         !definition.animation_tree_asset_guid.empty() ||
         !definition.animation_tree_blend_spaces.empty() ||
         !definition.animation_tree_states.empty() ||
         !definition.animation_tree_current_state.empty() ||
         !definition.animation_tree_base_blend_space_node.empty() ||
         !definition.animation_tree_add2_clip.empty() ||
         !definition.animation_tree_oneshot_clip.empty() ||
         definition.animation_tree_active ||
         definition.animation_tree_add2_weight != 0.0f;
}

void applyAnimationTreeTopology(AnimationTree& tree,
                                const SceneEntityDefinition& definition) {
  if (!definition.animation_tree_asset_guid.empty()) {
    tree.setAssetGuid(definition.animation_tree_asset_guid);
    // Asset body is applied by the host/resolver; scene stores allowlisted
    // overrides only (scalars / Add2 weight / travel / active).
    AnimationTreeInstanceOverrides overrides;
    for (const SceneEntityDefinition::AnimationTreeBlendSpaceDef& space :
         definition.animation_tree_blend_spaces) {
      overrides.blend_space_scalars.push_back(
          {space.node_name, space.scalar});
    }
    if (definition.animation_tree_add2_weight != 0.0f) {
      overrides.has_add2_weight = true;
      overrides.add2_weight = definition.animation_tree_add2_weight;
    }
    overrides.current_state = definition.animation_tree_current_state;
    if (definition.animation_tree_active) {
      overrides.has_active = true;
      overrides.active = true;
    }
    applyAnimationTreeInstanceOverrides(tree, overrides);
    return;
  }

  for (const SceneEntityDefinition::AnimationTreeBlendSpaceDef& space :
       definition.animation_tree_blend_spaces) {
    for (const SceneEntityDefinition::AnimationTreeBlendSpacePointDef& point :
         space.points) {
      tree.addBlendSpacePoint(space.node_name, point.clip_name, point.scalar);
    }
    tree.setBlendSpaceScalar(space.node_name, space.scalar);
  }
  for (const SceneEntityDefinition::AnimationTreeStateDef& state :
       definition.animation_tree_states) {
    if (state.kind == "blendSpace1D") {
      tree.setStateBlendSpace(state.name, state.blend_space_node);
    } else if (state.kind == "blendSpace2D") {
      tree.setStateBlendSpace2D(state.name, state.blend_space_node);
    } else {
      tree.setStateClip(state.name, state.clip_name);
    }
  }
  if (!definition.animation_tree_base_blend_space_node.empty()) {
    tree.setBaseBlendSpaceNode(definition.animation_tree_base_blend_space_node);
  }
  if (!definition.animation_tree_add2_clip.empty()) {
    tree.setAdd2ClipName(definition.animation_tree_add2_clip);
    tree.setAdd2Weight(definition.animation_tree_add2_weight);
  }
  if (!definition.animation_tree_oneshot_clip.empty()) {
    tree.setOneShotSlotClip(definition.animation_tree_oneshot_clip);
  }
  if (!definition.animation_tree_current_state.empty()) {
    tree.travel(definition.animation_tree_current_state);
  }
  if (definition.animation_tree_active) {
    tree.setActive(true);
  }
}

void captureAnimationTreeTopology(const AnimationTree& tree,
                                  SceneEntityDefinition& definition) {
  definition.has_animation_tree = true;
  definition.animation_tree_asset_guid = tree.getAssetGuid();
  definition.animation_tree_active = tree.isActive();
  definition.animation_tree_current_state = tree.getCurrentStateName();
  definition.animation_tree_base_blend_space_node =
      tree.getBaseBlendSpaceNode();
  definition.animation_tree_add2_clip = tree.getAdd2ClipName();
  definition.animation_tree_add2_weight = tree.getAdd2Weight();
  definition.animation_tree_oneshot_clip = tree.getOneShotSlotClip();

  // When referencing an Asset, persist allowlisted overrides only.
  if (!definition.animation_tree_asset_guid.empty()) {
    struct OverrideExportContext {
      SceneEntityDefinition* definition;
    };
    OverrideExportContext ctx{&definition};
    tree.visitBlendSpaces(
        [](const eastl::string& node_name,
           const eastl::vector<BlendSpace1DPoint>& /*points*/, float scalar,
           void* userdata) {
          auto* export_ctx = static_cast<OverrideExportContext*>(userdata);
          SceneEntityDefinition::AnimationTreeBlendSpaceDef space;
          space.node_name = node_name;
          space.scalar = scalar;
          export_ctx->definition->animation_tree_blend_spaces.push_back(
              eastl::move(space));
        },
        &ctx);
    return;
  }
  struct BlendExportContext {
    SceneEntityDefinition* definition;
  };
  BlendExportContext blend_ctx{&definition};
  tree.visitBlendSpaces(
      [](const eastl::string& node_name,
         const eastl::vector<BlendSpace1DPoint>& points, float scalar,
         void* userdata) {
        auto* ctx = static_cast<BlendExportContext*>(userdata);
        SceneEntityDefinition::AnimationTreeBlendSpaceDef space;
        space.node_name = node_name;
        space.scalar = scalar;
        for (const BlendSpace1DPoint& point : points) {
          SceneEntityDefinition::AnimationTreeBlendSpacePointDef point_def;
          point_def.clip_name = point.clip_name;
          point_def.scalar = point.scalar;
          space.points.push_back(eastl::move(point_def));
        }
        ctx->definition->animation_tree_blend_spaces.push_back(
            eastl::move(space));
      },
      &blend_ctx);

  struct StateExportContext {
    SceneEntityDefinition* definition;
  };
  StateExportContext state_ctx{&definition};
  tree.visitStates(
      [](const eastl::string& state_name, AnimationStatePlaybackKind kind,
         const eastl::string& clip_name, const eastl::string& blend_space_node,
         void* userdata) {
        auto* ctx = static_cast<StateExportContext*>(userdata);
        SceneEntityDefinition::AnimationTreeStateDef state_def;
        state_def.name = state_name;
        if (kind == AnimationStatePlaybackKind::BlendSpace1D) {
          state_def.kind = "blendSpace1D";
          state_def.blend_space_node = blend_space_node;
        } else if (kind == AnimationStatePlaybackKind::BlendSpace2D) {
          state_def.kind = "blendSpace2D";
          state_def.blend_space_node = blend_space_node;
        } else {
          state_def.kind = "clip";
          state_def.clip_name = clip_name;
        }
        ctx->definition->animation_tree_states.push_back(
            eastl::move(state_def));
      },
      &state_ctx);
}

/// Rebuilds one chain slot from its definition. Attach children are wired in a
/// later pass because the child entity may not exist yet.
void applySkeletonModifierDefinition(Object& object,
                                     const SceneSkeletonModifierDef& def) {
  eastl::unique_ptr<SkeletonModifier> created = makeSkeletonModifierFromDef(def);
  if (created == nullptr) {
    return;
  }
  object.addSkeletonModifier(eastl::move(created));
}

void captureSkeletonModifiers(const SceneInstance& scene, const Object& object,
                              SceneEntityDefinition& definition) {
  const size_t count = object.getSkeletonModifierCount();
  definition.skeleton_modifiers.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const SkeletonModifier* modifier = object.getSkeletonModifierAt(i);
    if (modifier == nullptr) {
      continue;
    }
    SceneSkeletonModifierDef def;
    def.type = modifier->getTypeName();
    def.enabled = modifier->isEnabled();

    if (modifier->isMissing()) {
      const auto* missing =
          static_cast<const MissingSkeletonModifier*>(modifier);
      def.extra_fields = missing->extraFields();
      definition.skeleton_modifiers.push_back(eastl::move(def));
      continue;
    }

    if (def.type == "PaperMouth") {
      const auto* mouth =
          static_cast<const SkeletonPaperMouthModifier*>(modifier);
      def.bone_name = mouth->getBoneName();
      def.open_amount = mouth->getOpenAmount();
      def.attach_driven = mouth->isAttachDriven();
    } else if (def.type == "SkeletonLookAtModifier") {
      const auto* look_at =
          static_cast<const SkeletonLookAtModifier*>(modifier);
      def.bone_name = look_at->getBoneName();
      def.target = look_at->getTarget();
    } else if (def.type == "SkeletonAttachModifier") {
      const auto* attach =
          static_cast<const SkeletonAttachModifier*>(modifier);
      def.bone_name = attach->getBoneName();
      // ObjectId is a session handle: persist the child by entity name.
      if (const Object* child = ObjectDB::get(attach->getChildObjectId())) {
        const Entity* child_entity = scene.getEntity(child->getEntityId());
        def.child_entity_name = child_entity != nullptr
                                    ? child_entity->getName()
                                    : child->getName();
      }
    } else if (def.type == "SpringBone") {
      const auto* spring =
          static_cast<const SkeletonSpringBoneModifier*>(modifier);
      def.bone_name = spring->getRootBoneName();
      def.end_bone_name = spring->getEndBoneName();
      def.stiffness = spring->getStiffness();
      def.drag = spring->getDrag();
      def.gravity = spring->getGravity();
      def.end_bone_length = spring->getEndBoneLength();
    }

    definition.skeleton_modifiers.push_back(eastl::move(def));
  }
}

}  // namespace

SceneInstance::~SceneInstance() {
  if (g_runtime_global_context.m_physics_manager) {
    g_runtime_global_context.m_physics_manager->unbind(this);
  }
  if (ObjectDB::getEntityStore() == this) {
    ObjectDB::setEntityStore(nullptr);
  }
  clear();
}

bool SceneInstance::instantiate(const Scene& scene) {
  clear();

  m_transform_hierarchy.reserve(scene.getEntities().size());
  eastl::vector<EntityId> ids;
  ids.reserve(scene.getEntities().size());

  for (const SceneEntityDefinition& definition : scene.getEntities()) {
    if ((ids.size() & 0xFFu) == 0u && !bootWorkHeartbeatContinue()) {
      return false;
    }
    const EntityId id = createEntity(definition.name, definition.position,
                                     definition.rotation, definition.scale);
    if (!isValid(id)) {
      return false;
    }
    ids.push_back(id);
    if (Entity* entity = getEntity(id)) {
      entity->setActive(definition.active);
      if (!definition.mesh_virtual_path.empty()) {
        entity->setMeshVirtualPath(definition.mesh_virtual_path);
      }
      entity->setGroups(definition.groups);
    }
    // Bind Object + restore Behaviour slots only when the list is non-empty.
    // Peers stay null here; mountSceneBehaviours attaches when DotNetHost runs.
    const bool needs_object =
        !definition.behaviours.empty() || definition.has_skeleton ||
        !definition.animation_player_clips.empty() ||
        !definition.skeleton_modifiers.empty() ||
        entityHasAnimationTreeTopology(definition);
    if (needs_object) {
      const ObjectId object_id = ObjectDB::create();
      Object* object = ObjectDB::get(object_id);
      if (object == nullptr) {
        LOG_ERROR("[SceneInstance] failed to create Object for entity '{}'",
                  definition.name.c_str());
        continue;
      }
      object->setName(definition.name);
      object->setEntityId(id);
      object->setEnabled(definition.active);
      m_bound_objects.emplaceOrReplace(id, object_id);
      if (definition.has_skeleton) {
        object->ensureSkeleton();
      }
      if (!definition.animation_player_clips.empty() ||
          entityHasAnimationTreeTopology(definition)) {
        AnimationPlayer* player = object->ensureAnimationPlayer();
        wireAnimationPlayerAssetResolver(*player);
        for (const SceneEntityDefinition::AnimationClipBinding& binding :
             definition.animation_player_clips) {
          if (binding.name.empty() && binding.guid.empty()) {
            continue;
          }
          player->setClipGuid(binding.name, binding.guid);
          if (!m_default_animation_clip_names.has(id) &&
              !binding.name.empty()) {
            m_default_animation_clip_names.emplaceOrReplace(id, binding.name);
          }
        }
        if (!definition.animation_player_clips.empty()) {
          player->setTimeScale(definition.animation_player_time_scale);
          if (!definition.animation_player_slot0.empty()) {
            player->setSlot(0, definition.animation_player_slot0);
          }
          if (!definition.animation_player_slot1.empty()) {
            player->setSlot(1, definition.animation_player_slot1);
          }
          player->setBlendWeight(definition.animation_player_blend_weight);
        }
      }
      if (entityHasAnimationTreeTopology(definition)) {
        AnimationTree* tree = object->ensureAnimationTree();
        applyAnimationTreeTopology(*tree, definition);
      }
      for (const SceneBehaviourDeclaration& decl : definition.behaviours) {
        if (!object->restoreBehaviour(decl.id, decl.type)) {
          LOG_WARN(
              "[SceneInstance] skipped Behaviour restore id={} type='{}' on '{}'",
              static_cast<unsigned long long>(decl.id), decl.type.c_str(),
              definition.name.c_str());
          continue;
        }
        object->setBehaviourProperties(decl.id, decl.properties);
      }
      for (const SceneSkeletonModifierDef& modifier_def :
           definition.skeleton_modifiers) {
        applySkeletonModifierDefinition(*object, modifier_def);
      }
    }
  }

  // Second pass: Attach children are named entities that may appear after their
  // host, so bind them only once every entity exists.
  for (size_t i = 0; i < scene.getEntities().size(); ++i) {
    const SceneEntityDefinition& definition = scene.getEntities()[i];
    if (definition.skeleton_modifiers.empty()) {
      continue;
    }
    Object* host = findBoundObject(ids[i]);
    if (host == nullptr) {
      continue;
    }
    for (size_t mi = 0; mi < definition.skeleton_modifiers.size(); ++mi) {
      const SceneSkeletonModifierDef& def = definition.skeleton_modifiers[mi];
      if (def.type != "SkeletonAttachModifier" ||
          def.child_entity_name.empty()) {
        continue;
      }
      const auto child_it = m_name_to_id.find(def.child_entity_name);
      if (child_it == m_name_to_id.end()) {
        LOG_WARN("[SceneInstance] Attach child '{}' not found for entity '{}'",
                 def.child_entity_name.c_str(), definition.name.c_str());
        continue;
      }
      // The child needs an Object to receive the bone transform even when it
      // carries no Behaviour / Skeleton of its own.
      Object* child = ensureBoundObject(child_it->second);
      SkeletonModifier* slot = host->getSkeletonModifierAt(mi);
      if (child == nullptr || slot == nullptr ||
          std::strcmp(slot->getTypeName(), "SkeletonAttachModifier") != 0) {
        continue;
      }
      static_cast<SkeletonAttachModifier*>(slot)->setChildObjectId(
          child->getId());
    }
  }

  // Duplicate names exist across Uniques. Global last-wins would parent one
  // mesh under the wrong skeleton. Nearest previous definition with that
  // name keeps each Unique's own subtree.
  const size_t entity_count = scene.getEntities().size();
  eastl::unordered_map<eastl::string, eastl::vector<size_t>> parent_name_indices;
  parent_name_indices.reserve(entity_count);
  for (size_t i = 0; i < entity_count; ++i) {
    parent_name_indices[scene.getEntities()[i].name].push_back(i);
  }

  // Each entity starts unparented and receives at most one parent edge, so
  // edge i -> parent_index closes a directed cycle iff both are already in the
  // same union-find component.
  eastl::vector<uint32_t> dsu_parent(entity_count);
  for (size_t i = 0; i < entity_count; ++i) {
    dsu_parent[i] = static_cast<uint32_t>(i);
  }
  auto dsu_find = [&](size_t x) -> size_t {
    size_t root = x;
    while (dsu_parent[root] != root) {
      root = dsu_parent[root];
    }
    while (dsu_parent[x] != root) {
      const uint32_t next = dsu_parent[x];
      dsu_parent[x] = static_cast<uint32_t>(root);
      x = next;
    }
    return root;
  };

  for (size_t i = 0; i < entity_count; ++i) {
    const SceneEntityDefinition& definition = scene.getEntities()[i];
    if (definition.parent_name.empty()) {
      continue;
    }

    EntityId parent_id = k_invalid_entity_id;
    const auto parent_it = parent_name_indices.find(definition.parent_name);
    if (parent_it != parent_name_indices.end()) {
      const eastl::vector<size_t>& matches = parent_it->second;
      for (size_t k = matches.size(); k > 0; --k) {
        const size_t candidate = matches[k - 1];
        if (candidate < i) {
          parent_id = ids[candidate];
          break;
        }
      }
      if (!isValid(parent_id)) {
        for (size_t candidate : matches) {
          if (candidate != i) {
            parent_id = ids[candidate];
            break;
          }
        }
      }
    }
    if (!isValid(parent_id)) {
      LOG_WARN("[SceneInstance] entity '{}' parent '{}' not found in scene '{}'",
               definition.name.c_str(), definition.parent_name.c_str(),
               m_source_path.c_str());
      continue;
    }

    uint32_t parent_slot = 0u;
    if (!tryResolveSlot(parent_id, parent_slot) ||
        parent_slot >= entity_count ||
        dsu_find(parent_slot) == dsu_find(i)) {
      LOG_ERROR(
          "[SceneInstance] parent cycle detected for entity '{}' -> '{}' in "
          "scene '{}'; leaving unparented",
          definition.name.c_str(), definition.parent_name.c_str(),
          m_source_path.c_str());
      continue;
    }

    uint32_t child_slot = 0u;
    Entity* entity = getEntity(ids[i]);
    if (entity != nullptr && tryResolveSlot(ids[i], child_slot)) {
      dsu_parent[dsu_find(child_slot)] =
          static_cast<uint32_t>(dsu_find(parent_slot));
      entity->setParentId(parent_id);
      linkChild(child_slot, parent_id);
      m_transform_hierarchy.setParentSlot(child_slot, parent_slot);
    }
  }

  if (!validateParentChains()) {
    LOG_ERROR("[SceneInstance] invalid parent chain in scene '{}'",
              m_source_path.c_str());
  }

  m_transform_hierarchy.ensureTopology();
  rebuildHierarchyFlags();
  m_transform_hierarchy.markAllDirty();
  m_world_matrices_dirty = true;
  rebuildWorldMatrices();

  for (size_t i = 0; i < scene.getEntities().size(); ++i) {
    const SceneEntityDefinition& definition = scene.getEntities()[i];
    if (!definition.has_light) {
      continue;
    }
    LightComponent light = definition.light;
    light.linking.clear();
    for (const eastl::string& name : definition.light_linking_names) {
      const EntityId linked_id = findEntityByName(name);
      if (isValid(linked_id)) {
        light.linking.push_back(linked_id);
      }
    }
    setLight(ids[i], eastl::move(light));
  }

  for (size_t i = 0; i < scene.getEntities().size(); ++i) {
    const SceneEntityDefinition& definition = scene.getEntities()[i];
    if (definition.has_fog) {
      FogComponent fog = definition.fog;
      sanitizeFogComponent(fog);
      setFog(ids[i], eastl::move(fog));
    }
    if (definition.has_environment) {
      EnvironmentComponent env = definition.environment;
      sanitizeEnvironmentComponent(env);
      setEnvironment(ids[i], eastl::move(env));
    }
    if (definition.has_camera_follow) {
      CameraFollowComponent follow = definition.camera_follow;
      sanitizeCameraFollowComponent(follow);
      setCameraFollow(ids[i], eastl::move(follow));
    }
    if (definition.has_tether) {
      TetherComponent tether = definition.tether;
      sanitizeTetherComponent(tether);
      setTether(ids[i], eastl::move(tether));
    }
  }

  for (size_t i = 0; i < scene.getEntities().size(); ++i) {
    const SceneEntityDefinition& definition = scene.getEntities()[i];
    if (definition.has_collider) {
      ColliderComponent collider = definition.collider;
      sanitizeColliderComponent(collider);
      setCollider(ids[i], eastl::move(collider));
    }
    if (definition.has_character_controller) {
      CharacterControllerComponent cct = definition.character_controller;
      sanitizeCharacterControllerComponent(cct);
      setCharacterController(ids[i], eastl::move(cct));
    }
  }

  markPhysicsDirty();
  m_instantiate_completed = true;
  return true;
}

void SceneInstance::setSceneDocument(eastl::shared_ptr<SceneDocument> document) {
  m_scene_document = eastl::move(document);
}

const SceneDocument* SceneInstance::sceneDocument() const {
  return m_scene_document.get();
}

SceneInstance::SceneInstance() : m_instance_uid(nextSceneInstanceUid()) {}

void SceneInstance::clear() {
  // Destroy Objects bound for Behaviour slots so findByEntityId cannot return
  // stale process-global entries after re-instantiate (EntityId is local).
  eastl::vector<ObjectId> bound_ids(m_bound_objects.components().begin(),
                                    m_bound_objects.components().end());
  m_bound_objects.clear();
  for (ObjectId object_id : bound_ids) {
    ObjectDB::destroy(object_id);
  }
  m_default_animation_clip_names.clear();

  m_scene_document.reset();
  m_entities.clear();
  m_transform_hierarchy.clear();
  m_slot_generations.clear();
  m_slot_alive.clear();
  m_slot_to_live_index.clear();
  m_live_entities.clear();
  m_free_slots.clear();
  m_first_child.clear();
  m_last_child.clear();
  m_next_sibling.clear();
  m_prev_sibling.clear();
  m_active_in_hierarchy.clear();
  m_omitted_from_document.clear();
  m_traversal_scratch.clear();
  m_name_to_id.clear();
  m_next_same_name.clear();
  m_mesh_renderers.clear();
  m_pending_mesh_renderer_count = 0;
  m_cameras.clear();
  m_camera_follows.clear();
  m_tethers.clear();
  m_lights.clear();
  m_fogs.clear();
  m_colliders.clear();
  m_character_controllers.clear();
  m_environments.clear();
  m_light_areas.clear();
  m_gpu_particles.clear();
  m_particle_collision_boxes.clear();
  m_multimeshes.clear();
  m_lines.clear();
  m_paths.clear();
  m_path_follows.clear();
  m_labels.clear();
  m_has_world_bounds = false;
  m_instantiate_completed = false;
  m_world_bounds = AABB{};
  m_world_matrices_dirty = true;
  m_sync_locals_from_entities = false;
  m_last_scene_to_world = Mat4(1.0f);
  m_has_last_scene_to_world = false;
  m_physics_dirty = true;
  m_changed_mesh_world_ids.clear();
  m_mesh_world_change_queued.clear();
  m_changed_mesh_visibility_ids.clear();
  m_mesh_visibility_change_queued.clear();
  m_changed_collider_world_ids.clear();
  // The scene generation bump below forces observers to re-gather, so the
  // non-consuming record restarts at the current mesh world generation.
  m_mesh_world_change_log.clear();
  m_mesh_world_change_log_floor = m_mesh_world_generation;
  m_mesh_state_change_log.clear();
  ++m_mesh_state_generation;
  m_mesh_state_change_log_floor = m_mesh_state_generation;
  bumpSceneGeneration();
  bumpMeshTopologyGeneration();
}

void SceneInstance::setMeshRenderer(EntityId id, MeshRendererComponent renderer) {
  if (!isValidEntity(id)) {
    return;
  }
  const bool new_pending = !renderer.mesh && !renderer.pending_mesh_key.empty();
  if (MeshRendererComponent* existing = m_mesh_renderers.tryGet(id)) {
    const bool old_pending =
        !existing->mesh && !existing->pending_mesh_key.empty();
    if (old_pending && !new_pending && m_pending_mesh_renderer_count > 0u) {
      --m_pending_mesh_renderer_count;
    } else if (!old_pending && new_pending) {
      ++m_pending_mesh_renderer_count;
    }
    *existing = eastl::move(renderer);
  } else {
    m_mesh_renderers.emplaceOrReplace(id, eastl::move(renderer));
    if (new_pending) {
      ++m_pending_mesh_renderer_count;
    }
  }
  bumpSceneGeneration();
  bumpMeshTopologyGeneration();
  recordMeshStateChange(id, MeshStateChangeKind::Upsert);
}

void SceneInstance::clearMeshRenderer(EntityId id) {
  const MeshRendererComponent* removed = m_mesh_renderers.tryGet(id);
  if (removed == nullptr) {
    return;
  }
  if (!removed->mesh && !removed->pending_mesh_key.empty() &&
      m_pending_mesh_renderer_count > 0u) {
    --m_pending_mesh_renderer_count;
  }
  m_mesh_renderers.remove(id);
  bumpSceneGeneration();
  bumpMeshTopologyGeneration();
  recordMeshStateChange(id, MeshStateChangeKind::Remove);
}

bool SceneInstance::hasMeshRenderer(EntityId id) const {
  return m_mesh_renderers.has(id);
}

void SceneInstance::bindStreamedMeshes(MeshLoader& loader) {
  if (m_pending_mesh_renderer_count == 0u) {
    return;
  }
  m_mesh_renderers.forEach([&](EntityId id, MeshRendererComponent& renderer) {
    if (renderer.mesh || renderer.pending_mesh_key.empty()) {
      return;
    }
    if (isOmittedFromDocument(id)) {
      return;
    }
    if (loader.isFailed(renderer.pending_mesh_key)) {
      return;
    }
    eastl::shared_ptr<MeshAsset> mesh = loader.cpuMesh(renderer.pending_mesh_key);
    if (!mesh) {
      return;
    }
    renderer.mesh = mesh;
    if (m_pending_mesh_renderer_count > 0u) {
      --m_pending_mesh_renderer_count;
    }
    bumpSceneGeneration();
    bumpMeshTopologyGeneration();
    renderer.material = mesh->getMaterialAsset();
    if (renderer.material) {
      renderer.alpha_mode = renderer.material->getAlphaMode();
      renderer.alpha_cutoff = renderer.material->getAlphaCutoff();
      renderer.double_sided = renderer.material->isDoubleSided();
    }
    recordMeshStateChange(id, MeshStateChangeKind::Upsert);
  });
}

void SceneInstance::requeuePendingMeshes(MeshLoader& loader) {
  if (m_pending_mesh_renderer_count == 0u) {
    return;
  }
  m_mesh_renderers.forEach(
      [&](EntityId id, const MeshRendererComponent& renderer) {
        if (isOmittedFromDocument(id)) {
          return;
        }
        if (renderer.mesh || renderer.pending_mesh_key.empty()) {
          return;
        }
        loader.requeue(renderer.pending_mesh_key);
      });
}

void SceneInstance::rebindMeshRendererMaterialsFromMeshes() {
  m_mesh_renderers.forEach([&](EntityId id, MeshRendererComponent& renderer) {
    if (!renderer.mesh) {
      return;
    }
    const eastl::shared_ptr<MaterialAsset>& mesh_material =
        renderer.mesh->getMaterialAsset();
    if (!mesh_material) {
      return;
    }
    if (renderer.material == mesh_material) {
      return;
    }
    if (renderer.material && renderer.material->hasBaseColorTexture() &&
        renderer.material.get() != mesh_material.get()) {
      return;
    }
    renderer.material = mesh_material;
    renderer.alpha_mode = mesh_material->getAlphaMode();
    renderer.alpha_cutoff = mesh_material->getAlphaCutoff();
    renderer.double_sided = mesh_material->isDoubleSided();
    bumpSceneGeneration();
    bumpMeshTopologyGeneration();
    recordMeshStateChange(id, MeshStateChangeKind::Upsert);
  });
}

const MeshRendererComponent* SceneInstance::getMeshRenderer(EntityId id) const {
  return m_mesh_renderers.tryGet(id);
}

void SceneInstance::setCamera(EntityId id, CameraComponent camera) {
  if (!isValidEntity(id)) {
    return;
  }
  m_cameras.emplaceOrReplace(id, eastl::move(camera));
}

const CameraComponent* SceneInstance::getCamera(EntityId id) const {
  return m_cameras.tryGet(id);
}

CameraComponent* SceneInstance::getCamera(EntityId id) {
  return m_cameras.tryGet(id);
}

void SceneInstance::clearCamera(EntityId id) {
  m_cameras.remove(id);
}

void SceneInstance::setLight(EntityId id, LightComponent light) {
  if (!isValidEntity(id)) {
    return;
  }
  m_lights.emplaceOrReplace(id, eastl::move(light));
}

const LightComponent* SceneInstance::getLight(EntityId id) const {
  return m_lights.tryGet(id);
}

LightComponent* SceneInstance::getLight(EntityId id) {
  return m_lights.tryGet(id);
}

void SceneInstance::clearLight(EntityId id) {
  m_lights.remove(id);
}

void SceneInstance::setFog(EntityId id, FogComponent fog) {
  if (!isValidEntity(id)) {
    return;
  }
  sanitizeFogComponent(fog);
  m_fogs.emplaceOrReplace(id, eastl::move(fog));
}

const FogComponent* SceneInstance::getFog(EntityId id) const {
  return m_fogs.tryGet(id);
}

void SceneInstance::clearFog(EntityId id) {
  m_fogs.remove(id);
}

void SceneInstance::setCollider(EntityId id, ColliderComponent collider) {
  if (!isValidEntity(id)) {
    return;
  }
  sanitizeColliderComponent(collider);
  m_colliders.emplaceOrReplace(id, eastl::move(collider));
  markPhysicsDirty();
}

const ColliderComponent* SceneInstance::getCollider(EntityId id) const {
  return m_colliders.tryGet(id);
}

void SceneInstance::clearCollider(EntityId id) {
  if (m_colliders.remove(id)) {
    markPhysicsDirty();
  }
}

void SceneInstance::setCharacterController(EntityId id, CharacterControllerComponent cct) {
  if (!isValidEntity(id)) {
    return;
  }
  sanitizeCharacterControllerComponent(cct);
  m_character_controllers.emplaceOrReplace(id, eastl::move(cct));
  markPhysicsDirty();
}

const CharacterControllerComponent* SceneInstance::getCharacterController(EntityId id) const {
  return m_character_controllers.tryGet(id);
}

CharacterControllerComponent* SceneInstance::getCharacterController(EntityId id) {
  return m_character_controllers.tryGet(id);
}

void SceneInstance::setCameraFollow(EntityId id, CameraFollowComponent follow) {
  if (!isValidEntity(id)) {
    return;
  }
  sanitizeCameraFollowComponent(follow);
  m_camera_follows.emplaceOrReplace(id, eastl::move(follow));
}

const CameraFollowComponent* SceneInstance::getCameraFollow(EntityId id) const {
  if (isTombstoned(id)) {
    return nullptr;
  }
  return m_camera_follows.tryGet(id);
}

CameraFollowComponent* SceneInstance::getCameraFollow(EntityId id) {
  if (isTombstoned(id)) {
    return nullptr;
  }
  return m_camera_follows.tryGet(id);
}

void SceneInstance::clearCameraFollow(EntityId id) {
  m_camera_follows.remove(id);
}

void SceneInstance::setTether(EntityId id, TetherComponent tether) {
  if (!isValidEntity(id)) {
    return;
  }
  sanitizeTetherComponent(tether);
  m_tethers.emplaceOrReplace(id, eastl::move(tether));
}

const TetherComponent* SceneInstance::getTether(EntityId id) const {
  if (isTombstoned(id)) {
    return nullptr;
  }
  return m_tethers.tryGet(id);
}

TetherComponent* SceneInstance::getTether(EntityId id) {
  if (isTombstoned(id)) {
    return nullptr;
  }
  return m_tethers.tryGet(id);
}

void SceneInstance::clearTether(EntityId id) {
  m_tethers.remove(id);
}

void SceneInstance::setEnvironment(EntityId id, EnvironmentComponent environment) {
  if (!isValidEntity(id)) {
    return;
  }
  m_environments.emplaceOrReplace(id, eastl::move(environment));
}

const EnvironmentComponent* SceneInstance::getEnvironment(EntityId id) const {
  return m_environments.tryGet(id);
}

void SceneInstance::clearEnvironment(EntityId id) {
  m_environments.remove(id);
}

void SceneInstance::setLightArea(EntityId id, LightAreaComponent area) {
  if (!isValidEntity(id)) {
    return;
  }
  m_light_areas.emplaceOrReplace(id, eastl::move(area));
}

LightAreaComponent* SceneInstance::getLightArea(EntityId id) {
  return m_light_areas.tryGet(id);
}

const LightAreaComponent* SceneInstance::getLightArea(EntityId id) const {
  return m_light_areas.tryGet(id);
}

void SceneInstance::setGpuParticle(EntityId id, GpuParticleComponent particles) {
  if (!isValidEntity(id)) {
    return;
  }
  m_gpu_particles.emplaceOrReplace(id, eastl::move(particles));
}

GpuParticleComponent* SceneInstance::getGpuParticle(EntityId id) {
  return m_gpu_particles.tryGet(id);
}

const GpuParticleComponent* SceneInstance::getGpuParticle(EntityId id) const {
  return m_gpu_particles.tryGet(id);
}

void SceneInstance::setGpuParticleCollisionBox(
    EntityId id, GpuParticleCollisionBoxComponent box) {
  if (!isValidEntity(id)) {
    return;
  }
  m_particle_collision_boxes.emplaceOrReplace(id, eastl::move(box));
}

const GpuParticleCollisionBoxComponent* SceneInstance::getGpuParticleCollisionBox(
    EntityId id) const {
  return m_particle_collision_boxes.tryGet(id);
}

void SceneInstance::setMultiMesh(EntityId id, MultiMeshComponent mesh) {
  if (!isValidEntity(id)) {
    return;
  }
  m_multimeshes.emplaceOrReplace(id, eastl::move(mesh));
}

MultiMeshComponent* SceneInstance::getMultiMesh(EntityId id) {
  return m_multimeshes.tryGet(id);
}

const MultiMeshComponent* SceneInstance::getMultiMesh(EntityId id) const {
  return m_multimeshes.tryGet(id);
}

void SceneInstance::setLine3D(EntityId id, int slot, Line3DComponent line) {
  if (!isValidEntity(id) || slot < 0 || slot > 7) {
    return;
  }
  if (line.width < 1e-3f) {
    line.width = 1e-3f;
  }
  eastl::vector<Line3DSlot>* slots = m_lines.tryGet(id);
  if (slots == nullptr) {
    slots = m_lines.emplaceOrReplace(id);
  }
  if (slots->size() <= static_cast<size_t>(slot)) {
    slots->resize(static_cast<size_t>(slot) + 1u);
  }
  (*slots)[static_cast<size_t>(slot)].used = true;
  (*slots)[static_cast<size_t>(slot)].line = eastl::move(line);
}

Line3DComponent* SceneInstance::getLine3D(EntityId id, int slot) {
  eastl::vector<Line3DSlot>* slots = m_lines.tryGet(id);
  if (slots == nullptr || slot < 0 ||
      static_cast<size_t>(slot) >= slots->size() ||
      !(*slots)[static_cast<size_t>(slot)].used) {
    return nullptr;
  }
  return &(*slots)[static_cast<size_t>(slot)].line;
}

const Line3DComponent* SceneInstance::getLine3D(EntityId id, int slot) const {
  const eastl::vector<Line3DSlot>* slots = m_lines.tryGet(id);
  if (slots == nullptr || slot < 0 ||
      static_cast<size_t>(slot) >= slots->size() ||
      !(*slots)[static_cast<size_t>(slot)].used) {
    return nullptr;
  }
  return &(*slots)[static_cast<size_t>(slot)].line;
}

void SceneInstance::setPath3D(EntityId id, Path3DComponent path) {
  if (!isValidEntity(id)) {
    return;
  }
  m_paths.emplaceOrReplace(id, eastl::move(path));
}

const Path3DComponent* SceneInstance::getPath3D(EntityId id) const {
  return m_paths.tryGet(id);
}

void SceneInstance::setPathFollow(EntityId id, PathFollowComponent follow) {
  if (!isValidEntity(id)) {
    return;
  }
  m_path_follows.emplaceOrReplace(id, eastl::move(follow));
}

PathFollowComponent* SceneInstance::getPathFollow(EntityId id) {
  return m_path_follows.tryGet(id);
}

void SceneInstance::setLabel3D(EntityId id, Label3DComponent label) {
  if (!isValidEntity(id)) {
    return;
  }
  m_labels.emplaceOrReplace(id, eastl::move(label));
}

Label3DComponent* SceneInstance::getLabel3D(EntityId id) {
  return m_labels.tryGet(id);
}

void SceneInstance::clearCharacterController(EntityId id) {
  if (m_character_controllers.remove(id)) {
    markPhysicsDirty();
  }
}

const eastl::vector<eastl::string>& SceneInstance::getGroups(EntityId id) const {
  const Entity* entity = getEntity(id);
  if (entity == nullptr) {
    return emptyGroups();
  }
  return entity->getGroups();
}

void SceneInstance::setGroups(EntityId id, eastl::vector<eastl::string> groups) {
  Entity* entity = getEntity(id);
  if (entity == nullptr) {
    return;
  }
  entity->setGroups(eastl::move(groups));
}

void SceneInstance::addGroup(EntityId id, const eastl::string& name) {
  Entity* entity = getEntity(id);
  if (entity == nullptr) {
    return;
  }
  entity->addGroup(name);
}

void SceneInstance::removeGroup(EntityId id, const eastl::string& name) {
  Entity* entity = getEntity(id);
  if (entity == nullptr) {
    return;
  }
  entity->removeGroup(name);
}

bool SceneInstance::isInGroup(EntityId id, const eastl::string& name) const {
  const Entity* entity = getEntity(id);
  return entity != nullptr && entity->isInGroup(name);
}

void SceneInstance::findBoundObjectsInGroup(const eastl::string& name,
                                           eastl::vector<Object*>& out_objects) {
  out_objects.clear();
  if (name.empty()) {
    return;
  }
  forEachEntity([&](EntityId entity_id, const Entity& entity) {
    if (entity.isTombstoned() || !entity.isInGroup(name)) {
      return;
    }
    if (Object* object = ensureBoundObject(entity_id)) {
      out_objects.push_back(object);
    }
  });
}

void SceneInstance::setWorldBounds(const AABB& bounds) {
  m_world_bounds = bounds;
  m_has_world_bounds = true;
}

bool SceneInstance::rebuildWorldBoundsFromMeshes() {
  AABB merged{};
  bool any = false;
  forEachMeshRenderer([&](EntityId entity_id, const MeshRendererComponent& renderer) {
    if (!renderer.mesh || !isActiveInHierarchy(entity_id)) {
      return;
    }
    const AABB& local = renderer.mesh->getLocalBounds();
    const Mat4 world = getWorldMatrix(entity_id);
    for (int corner = 0; corner < 8; ++corner) {
      const Vec3 local_corner((corner & 1) ? local.max.x : local.min.x,
                              (corner & 2) ? local.max.y : local.min.y,
                              (corner & 4) ? local.max.z : local.min.z);
      const Vec3 world_corner = Vec3(world * Vec4(local_corner, 1.0f));
      if (!any) {
        merged.min = merged.max = world_corner;
        any = true;
      } else {
        merged.expandToInclude(world_corner);
      }
    }
  });
  if (!any) {
    return false;
  }
  setWorldBounds(merged);
  return true;
}

void SceneInstance::setParent(SceneInstance* parent) {
  m_parent_instance = parent;
  m_transform_hierarchy.markAllDirty();
  m_world_matrices_dirty = true;
}

void SceneInstance::setRootTransform(const Vec3& position, const Quat& rotation,
                                     const Vec3& scale) {
  m_root_position = position;
  m_root_rotation = rotation;
  m_root_scale = scale;
  m_transform_hierarchy.markAllDirty();
  m_world_matrices_dirty = true;
}

bool SceneInstance::isSceneToWorldIdentity() const {
  if (m_root_position != Vec3(0.0f) ||
      m_root_rotation != glm::identity<Quat>() ||
      m_root_scale != Vec3(1.0f, 1.0f, 1.0f)) {
    return false;
  }
  return m_parent_instance == nullptr ||
         m_parent_instance->isSceneToWorldIdentity();
}

Mat4 SceneInstance::getSceneToWorldMatrix() const {
  const Mat4 local_root =
      composeLocalMatrix(m_root_position, m_root_rotation, m_root_scale);
  if (m_parent_instance == nullptr) {
    return local_root;
  }
  return multiplyMat4Simd(m_parent_instance->getSceneToWorldMatrix(),
                          local_root);
}

EntityId SceneInstance::createEntity(eastl::string name, const Vec3& position,
                                     const Quat& rotation, const Vec3& scale,
                                     EntityId parent_id) {
  uint32_t parent_slot = 0u;
  const bool valid_parent =
      isValid(parent_id) && tryResolveSlot(parent_id, parent_slot);

  Entity entity;
  entity.setName(eastl::move(name));
  entity.setPosition(position);
  entity.setRotation(rotation);
  entity.setScale(scale);
  entity.setParentId(valid_parent ? parent_id : k_invalid_entity_id);

  uint32_t slot = 0u;
  if (!m_free_slots.empty()) {
    slot = m_free_slots.back();
    m_free_slots.pop_back();
    m_entities[slot] = eastl::move(entity);
    m_transform_hierarchy.createSlot(
        slot, position, rotation, scale,
        valid_parent ? parent_slot : TransformHierarchy::k_invalid_slot,
        /*enabled=*/true);
    m_slot_alive[slot] = 1u;
    m_first_child[slot] = k_invalid_slot;
    m_last_child[slot] = k_invalid_slot;
    m_next_sibling[slot] = k_invalid_slot;
    m_prev_sibling[slot] = k_invalid_slot;
    m_next_same_name[slot] = k_invalid_slot;
    m_mesh_world_change_queued[slot] = 0u;
    m_mesh_visibility_change_queued[slot] = 0u;
  } else {
    if (m_slot_generations.size() >
        static_cast<size_t>(k_max_entity_slot_index)) {
      LOG_ERROR("[SceneInstance] Entity slot capacity (%u) exhausted",
                k_max_entity_slot_index + 1u);
      return k_invalid_entity_id;
    }
    slot = static_cast<uint32_t>(m_entities.size());
    m_entities.push_back(eastl::move(entity));
    m_transform_hierarchy.createSlot(
        slot, position, rotation, scale,
        valid_parent ? parent_slot : TransformHierarchy::k_invalid_slot,
        /*enabled=*/true);
    m_slot_generations.push_back(1u);
    m_slot_alive.push_back(1u);
    m_slot_to_live_index.push_back(k_invalid_slot);
    m_first_child.push_back(k_invalid_slot);
    m_last_child.push_back(k_invalid_slot);
    m_next_sibling.push_back(k_invalid_slot);
    m_prev_sibling.push_back(k_invalid_slot);
    m_next_same_name.push_back(k_invalid_slot);
    m_mesh_world_change_queued.push_back(0u);
    m_mesh_visibility_change_queued.push_back(0u);
    m_omitted_from_document.push_back(0u);
    m_active_in_hierarchy.push_back(0u);
  }

  const EntityId id = slotToId(slot);
  m_slot_to_live_index[slot] = static_cast<uint32_t>(m_live_entities.size());
  m_live_entities.push_back(id);

  if (!m_entities[slot].getName().empty()) {
    const auto inserted = m_name_to_id.emplace(m_entities[slot].getName(), id);
    if (!inserted.second) {
      uint32_t head_slot = 0u;
      if (tryResolveSlot(inserted.first->second, head_slot)) {
        m_next_same_name[slot] = m_next_same_name[head_slot];
        m_next_same_name[head_slot] = slot;
      } else {
        inserted.first->second = id;
      }
    }
  }

  uint8_t parent_active = 1u;
  uint8_t parent_omitted = 0u;
  if (valid_parent) {
    parent_active = m_active_in_hierarchy[parent_slot];
    parent_omitted = m_omitted_from_document[parent_slot];
    linkChild(slot, parent_id);
  }
  m_omitted_from_document[slot] = parent_omitted;
  m_active_in_hierarchy[slot] =
      (parent_omitted == 0u && parent_active != 0u &&
       m_entities[slot].isActive())
          ? 1u
          : 0u;
  m_world_matrices_dirty = true;
  return id;
}

bool SceneInstance::destroyEntity(EntityId id) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot)) {
    return false;
  }

  unlinkChild(slot);

  const size_t max_steps = m_entities.size();
  eastl::vector<uint32_t> detached_children;
  uint32_t child_slot = m_first_child[slot];
  size_t steps = 0u;
  while (child_slot != k_invalid_slot && child_slot < max_steps &&
         steps < max_steps) {
    const uint32_t next_child = m_next_sibling[child_slot];
    m_prev_sibling[child_slot] = k_invalid_slot;
    m_next_sibling[child_slot] = k_invalid_slot;
    m_entities[child_slot].setParentId(k_invalid_entity_id);
    detached_children.push_back(child_slot);
    child_slot = next_child;
    ++steps;
  }
  m_first_child[slot] = k_invalid_slot;
  m_last_child[slot] = k_invalid_slot;
  for (uint32_t detached_slot : detached_children) {
    m_transform_hierarchy.setParentSlot(detached_slot,
                                        TransformHierarchy::k_invalid_slot);
    updateSubtreeHierarchyFlags(detached_slot,
                                /*queue_visibility_changes=*/false);
    const EntityId detached_id = slotToId(detached_slot);
    if (hasMeshRenderer(detached_id)) {
      recordMeshStateChange(detached_id, MeshStateChangeKind::Upsert);
    }
  }

  unlinkEntityName(slot);

  const bool had_children = !detached_children.empty();
  const bool had_mesh = m_mesh_renderers.has(id);
  const bool had_physics =
      m_colliders.has(id) || m_character_controllers.has(id);
  const bool had_light = m_lights.has(id);

  releaseBoundObject(id);
  m_default_animation_clip_names.remove(id);

  if (const MeshRendererComponent* mr = m_mesh_renderers.tryGet(id)) {
    if (!mr->mesh && !mr->pending_mesh_key.empty() &&
        m_pending_mesh_renderer_count > 0u) {
      --m_pending_mesh_renderer_count;
    }
  }
  m_mesh_renderers.remove(id);
  m_cameras.remove(id);
  m_camera_follows.remove(id);
  m_tethers.remove(id);
  m_lights.remove(id);
  m_fogs.remove(id);
  m_colliders.remove(id);
  m_character_controllers.remove(id);
  m_environments.remove(id);
  m_light_areas.remove(id);
  m_gpu_particles.remove(id);
  m_particle_collision_boxes.remove(id);
  m_multimeshes.remove(id);
  m_lines.remove(id);
  m_paths.remove(id);
  m_path_follows.remove(id);
  m_labels.remove(id);

  if (slot < m_mesh_world_change_queued.size() &&
      m_mesh_world_change_queued[slot] != 0u) {
    for (size_t i = 0u; i < m_changed_mesh_world_ids.size(); ++i) {
      if (m_changed_mesh_world_ids[i] == id) {
        m_changed_mesh_world_ids[i] = m_changed_mesh_world_ids.back();
        m_changed_mesh_world_ids.pop_back();
        break;
      }
    }
    m_mesh_world_change_queued[slot] = 0u;
  }
  if (slot < m_mesh_visibility_change_queued.size() &&
      m_mesh_visibility_change_queued[slot] != 0u) {
    for (size_t i = 0u; i < m_changed_mesh_visibility_ids.size(); ++i) {
      if (m_changed_mesh_visibility_ids[i] == id) {
        m_changed_mesh_visibility_ids[i] =
            m_changed_mesh_visibility_ids.back();
        m_changed_mesh_visibility_ids.pop_back();
        break;
      }
    }
    m_mesh_visibility_change_queued[slot] = 0u;
  }
  if (!m_changed_collider_world_ids.empty()) {
    size_t i = 0u;
    while (i < m_changed_collider_world_ids.size()) {
      if (m_changed_collider_world_ids[i] == id) {
        m_changed_collider_world_ids[i] = m_changed_collider_world_ids.back();
        m_changed_collider_world_ids.pop_back();
      } else {
        ++i;
      }
    }
  }

  const uint32_t live_idx = m_slot_to_live_index[slot];
  if (live_idx != k_invalid_slot && live_idx < m_live_entities.size()) {
    m_live_entities.erase(m_live_entities.begin() + live_idx);
    for (size_t i = live_idx; i < m_live_entities.size(); ++i) {
      m_slot_to_live_index[entitySlotIndex(m_live_entities[i])] =
          static_cast<uint32_t>(i);
    }
  }
  m_slot_to_live_index[slot] = k_invalid_slot;

  m_entities[slot] = Entity{};
  m_transform_hierarchy.destroySlot(slot);
  m_active_in_hierarchy[slot] = 0u;
  m_omitted_from_document[slot] = 0u;
  m_slot_alive[slot] = 0u;
  m_slot_generations[slot] =
      static_cast<uint16_t>(nextEntityGeneration(m_slot_generations[slot]));
  m_free_slots.push_back(slot);

  if (had_children) {
    m_world_matrices_dirty = true;
  }
  if (had_mesh || had_light || had_children) {
    bumpSceneGeneration();
  }
  if (had_mesh || had_children) {
    bumpMeshTopologyGeneration();
  }
  if (had_mesh) {
    recordMeshStateChange(id, MeshStateChangeKind::Remove);
  }
  if (had_physics || had_children) {
    markPhysicsDirty();
  }
  return true;
}

bool SceneInstance::getTransform(EntityId id, Vec3& out_position,
                                 Quat& out_rotation, Vec3& out_scale) const {
  const Entity* entity = getEntity(id);
  if (entity == nullptr) {
    return false;
  }
  out_position = entity->getPosition();
  out_rotation = entity->getRotation();
  out_scale = entity->getScale();
  return true;
}

bool SceneInstance::setTransform(EntityId id, const Vec3& position,
                                 const Quat& rotation, const Vec3& scale) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot)) {
    return false;
  }
  Entity& entity = m_entities[slot];
  if (entity.getPosition() == position && entity.getRotation() == rotation &&
      entity.getScale() == scale &&
      m_transform_hierarchy.localEquals(slot, position, rotation, scale)) {
    return true;
  }
  const bool clean = !m_world_matrices_dirty && !m_sync_locals_from_entities;
  if (m_sync_locals_from_entities) {
    syncLocalsFromEntities();
  }
  entity.setPosition(position);
  entity.setRotation(rotation);
  entity.setScale(scale);
  if (clean) {
    m_transform_hierarchy.setLocalTransformImmediate(slot, position, rotation,
                                                     scale);
    updateWorldMatricesForEntityAndDescendants(slot, /*clear_dirty=*/true);
  } else {
    m_transform_hierarchy.setLocalTransform(slot, position, rotation, scale);
    updateWorldMatricesForEntityAndDescendants(slot, /*clear_dirty=*/false);
  }
  if (g_runtime_global_context.m_physics_manager &&
      g_runtime_global_context.m_physics_manager->worldFor(this) != nullptr) {
    g_runtime_global_context.m_physics_manager->syncChangedColliders(*this);
  }
  return true;
}

bool SceneInstance::setEntityParent(EntityId id, EntityId new_parent_id) {
  uint32_t entity_slot = 0u;
  if (!tryResolveSlot(id, entity_slot)) {
    return false;
  }
  Entity& entity = m_entities[entity_slot];
  uint32_t new_parent_slot = TransformHierarchy::k_invalid_slot;
  if (isValid(new_parent_id)) {
    if (!tryResolveSlot(new_parent_id, new_parent_slot)) {
      return false;
    }
    uint32_t cursor_slot = new_parent_slot;
    size_t depth = 0u;
    const size_t max_depth = m_live_entities.size();
    while (cursor_slot != TransformHierarchy::k_invalid_slot) {
      if (cursor_slot == entity_slot || depth > max_depth) {
        return false;
      }
      if (cursor_slot >= m_transform_hierarchy.slotCount() ||
          !m_transform_hierarchy.isAlive(cursor_slot)) {
        break;
      }
      cursor_slot = m_transform_hierarchy.parentSlot(cursor_slot);
      ++depth;
    }
  }
  if (entity.getParentId() == new_parent_id) {
    return true;
  }
  unlinkChild(entity_slot);
  entity.setParentId(new_parent_id);
  linkChild(entity_slot, new_parent_id);
  m_transform_hierarchy.setParentSlot(entity_slot, new_parent_slot);
  updateSubtreeHierarchyFlags(entity_slot, /*queue_visibility_changes=*/false);
  if (hasMeshRenderer(id)) {
    recordMeshStateChange(id, MeshStateChangeKind::Upsert);
  }
  m_world_matrices_dirty = true;
  bumpSceneGeneration();
  bumpMeshTopologyGeneration();
  markPhysicsDirty();
  return true;
}

bool SceneInstance::softDeleteEntity(EntityId id) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot)) {
    return false;
  }
  Entity& entity = m_entities[slot];
  if (entity.isTombstoned()) {
    return false;
  }
  entity.setTombstoned(true);
  entity.setEnabled(false);
  m_transform_hierarchy.setEnabled(slot, false);
  updateSubtreeHierarchyFlags(slot, /*queue_visibility_changes=*/false);
  m_world_matrices_dirty = true;
  bumpSceneGeneration();
  bumpMeshTopologyGeneration();
  markPhysicsDirty();
  return true;
}

bool SceneInstance::restoreEntity(EntityId id) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot)) {
    return false;
  }
  Entity& entity = m_entities[slot];
  if (!entity.isTombstoned()) {
    return false;
  }
  entity.setTombstoned(false);
  entity.setEnabled(true);
  m_transform_hierarchy.setEnabled(slot, true);
  updateSubtreeHierarchyFlags(slot, /*queue_visibility_changes=*/false);
  m_world_matrices_dirty = true;
  bumpSceneGeneration();
  bumpMeshTopologyGeneration();
  markPhysicsDirty();
  return true;
}

bool SceneInstance::isObjectActive(EntityId id) const {
  const Entity* entity = getEntity(id);
  return entity != nullptr && entity->isActive();
}

void SceneInstance::setObjectActive(EntityId id, bool active) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot)) {
    return;
  }
  Entity& entity = m_entities[slot];
  if (entity.isActive() == active) {
    return;
  }
  entity.setActive(active);
  updateSubtreeHierarchyFlags(slot, /*queue_visibility_changes=*/true);
  bumpSceneGeneration();
  if (Object* object = findBoundObject(id)) {
    object->setEnabled(active);
  }
  markPhysicsDirty();
}

bool SceneInstance::isActiveInHierarchy(EntityId id) const {
  if (!isValid(id)) {
    return true;
  }
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot) || slot >= m_active_in_hierarchy.size()) {
    return false;
  }
  return m_active_in_hierarchy[slot] != 0u;
}

bool SceneInstance::isTombstoned(EntityId id) const {
  const Entity* entity = getEntity(id);
  return entity != nullptr && entity->isTombstoned();
}

bool SceneInstance::isOmittedFromDocument(EntityId id) const {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot) || slot >= m_omitted_from_document.size()) {
    return false;
  }
  return m_omitted_from_document[slot] != 0u;
}

const Entity* SceneInstance::getEntity(EntityId id) const {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot)) {
    return nullptr;
  }
  return &m_entities[slot];
}

Entity* SceneInstance::getEntity(EntityId id) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot)) {
    return nullptr;
  }
  return &m_entities[slot];
}

EntityId SceneInstance::findEntityByName(const eastl::string& name) const {
  const auto it = m_name_to_id.find(name);
  if (it == m_name_to_id.end()) {
    return k_invalid_entity_id;
  }
  return isValidEntity(it->second) ? it->second : k_invalid_entity_id;
}

EntityId SceneInstance::getEntityIdAtIndex(size_t index) const {
  if (index >= m_live_entities.size()) {
    return k_invalid_entity_id;
  }
  return m_live_entities[index];
}

bool SceneInstance::exportToScene(Scene& out_scene) const {
  out_scene.getEntities().clear();

  eastl::vector<EntityId> ordered_ids = m_live_entities;
  eastl::sort(ordered_ids.begin(), ordered_ids.end(),
              [](EntityId a, EntityId b) {
                return entitySlotIndex(a) < entitySlotIndex(b);
              });

  for (EntityId entity_id : ordered_ids) {
    if (isOmittedFromDocument(entity_id)) {
      continue;
    }
    const Entity& entity = m_entities[entitySlotIndex(entity_id)];
    SceneEntityDefinition definition;
    definition.name = entity.getName();
    definition.position = entity.getPosition();
    definition.rotation = entity.getRotation();
    definition.scale = entity.getScale();
    definition.active = entity.isActive();
    definition.mesh_virtual_path = entity.getMeshVirtualPath();

    const EntityId parent_id = entity.getParentId();
    if (isValid(parent_id)) {
      const Entity* parent = getEntity(parent_id);
      if (parent != nullptr && !parent->isTombstoned()) {
        definition.parent_name = parent->getName();
      }
    }

    Object* bound = findBoundObject(entity_id);
    if (bound != nullptr) {
      if (bound->hasSkeleton()) {
        definition.has_skeleton = true;
      }
      const size_t behaviour_count = bound->getBehaviourCount();
      definition.behaviours.reserve(behaviour_count);
      for (size_t bi = 0; bi < behaviour_count; ++bi) {
        const BehaviourId behaviour_id = bound->getBehaviourIdAt(bi);
        const char* type_name = bound->getBehaviourTypeName(behaviour_id);
        SceneBehaviourDeclaration decl;
        decl.id = behaviour_id;
        decl.type = type_name != nullptr ? type_name : "";
        if (const eastl::vector<SceneBehaviourProperty>* properties =
                bound->getBehaviourProperties(behaviour_id);
            properties != nullptr) {
          decl.properties = *properties;
        }
        definition.behaviours.push_back(eastl::move(decl));
      }

      definition.has_skeleton = bound->hasSkeleton();
      if (AnimationPlayer* player = bound->getAnimationPlayer()) {
        struct ClipExportContext {
          SceneEntityDefinition* definition;
        };
        ClipExportContext ctx{&definition};
        definition.animation_player_clips.clear();
        player->visitClipBindings(
            [](const eastl::string& name, const eastl::string& guid,
               void* userdata) {
              auto* export_ctx = static_cast<ClipExportContext*>(userdata);
              SceneEntityDefinition::AnimationClipBinding binding;
              binding.name = name;
              binding.guid = guid;
              export_ctx->definition->animation_player_clips.push_back(
                  eastl::move(binding));
            },
            &ctx);
        definition.animation_player_time_scale = player->getTimeScale();
        definition.animation_player_slot0 = player->getSlotClipName(0);
        definition.animation_player_slot1 = player->getSlotClipName(1);
        definition.animation_player_blend_weight = player->getBlendWeight();
      }
      if (AnimationTree* tree = bound->getAnimationTree()) {
        captureAnimationTreeTopology(*tree, definition);
      }
      captureSkeletonModifiers(*this, *bound, definition);
    }

    if (const CameraComponent* camera = getCamera(entity_id)) {
      definition.has_camera = true;
      definition.camera = *camera;
    }

    if (const LightComponent* light = getLight(entity_id)) {
      definition.has_light = true;
      definition.light = *light;
      definition.light.linking.clear();
      definition.light_linking_names.clear();
      for (EntityId linked_id : light->linking) {
        if (isOmittedFromDocument(linked_id)) {
          continue;
        }
        const Entity* linked = getEntity(linked_id);
        if (linked == nullptr || linked->getName().empty()) {
          continue;
        }
        definition.light_linking_names.push_back(linked->getName());
      }
    }

    if (const FogComponent* fog = getFog(entity_id)) {
      definition.has_fog = true;
      definition.fog = *fog;
    }

    if (const EnvironmentComponent* env = getEnvironment(entity_id)) {
      definition.has_environment = true;
      definition.environment = *env;
    }

    if (const CameraFollowComponent* follow = getCameraFollow(entity_id)) {
      definition.has_camera_follow = true;
      definition.camera_follow = *follow;
    }
    if (const TetherComponent* tether = getTether(entity_id)) {
      definition.has_tether = true;
      definition.tether = *tether;
    }

    if (const ColliderComponent* collider = getCollider(entity_id)) {
      definition.has_collider = true;
      definition.collider = *collider;
    }

    if (const CharacterControllerComponent* cct = getCharacterController(entity_id)) {
      definition.has_character_controller = true;
      definition.character_controller = *cct;
    }

    if (const Entity* entity = getEntity(entity_id)) {
      definition.groups = entity->getGroups();
    }

    out_scene.getEntities().push_back(eastl::move(definition));
  }

  return true;
}

Mat4 SceneInstance::getWorldMatrix(EntityId id) const {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot) || slot >= m_transform_hierarchy.slotCount()) {
    return Mat4(1.0f);
  }
  return m_transform_hierarchy.worldMatrix(slot);
}

uint32_t SceneInstance::getEntityDepth(EntityId id) const {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot) || slot >= m_transform_hierarchy.slotCount()) {
    return 0u;
  }
  if (!m_transform_hierarchy.isTopologyDirty()) {
    return m_transform_hierarchy.depth(slot);
  }
  uint32_t depth = 0u;
  uint32_t cursor = m_transform_hierarchy.parentSlot(slot);
  const size_t max_steps = m_live_entities.size();
  while (cursor != TransformHierarchy::k_invalid_slot &&
         cursor < m_transform_hierarchy.slotCount() &&
         m_transform_hierarchy.isAlive(cursor) && depth < max_steps) {
    ++depth;
    cursor = m_transform_hierarchy.parentSlot(cursor);
  }
  return depth;
}

void SceneInstance::tick(float delta_time) {
  (void)delta_time;
  if (m_world_matrices_dirty) {
    rebuildWorldMatrices();
  }
}

eastl::string SceneInstance::getDefaultAnimationClipName(
    EntityId entity_id) const {
  const eastl::string* clip = m_default_animation_clip_names.tryGet(entity_id);
  if (clip == nullptr) {
    return eastl::string();
  }
  return *clip;
}

Object* SceneInstance::findBoundObject(EntityId entity_id) const {
  const ObjectId* object_id = m_bound_objects.tryGet(entity_id);
  if (object_id == nullptr) {
    return nullptr;
  }
  Object* object = ObjectDB::get(*object_id);
  if (object == nullptr || object->getEntityId() != entity_id) {
    return nullptr;
  }
  return object;
}

Object* SceneInstance::ensureBoundObject(EntityId entity_id) {
  if (Object* existing = findBoundObject(entity_id)) {
    return existing;
  }
  Entity* entity = getEntity(entity_id);
  if (entity == nullptr || entity->isTombstoned()) {
    return nullptr;
  }

  const ObjectId object_id = ObjectDB::create();
  Object* object = ObjectDB::get(object_id);
  if (object == nullptr) {
    LOG_ERROR("[SceneInstance] failed to create Object for entity '{}'",
              entity->getName().c_str());
    return nullptr;
  }
  object->setName(entity->getName());
  object->setEntityId(entity_id);
  object->setEnabled(entity->isActive());
  m_bound_objects.emplaceOrReplace(entity_id, object_id);
  return object;
}

void SceneInstance::releaseBoundObject(EntityId entity_id) {
  const ObjectId* bound = m_bound_objects.tryGet(entity_id);
  if (bound == nullptr) {
    return;
  }
  const ObjectId object_id = *bound;

  const auto detach_bound_descendants =
      [&](const auto& detach_self, ObjectId parent_id) -> void {
    Object* parent = ObjectDB::get(parent_id);
    if (parent == nullptr) {
      return;
    }

    eastl::vector<ObjectId> child_ids;
    child_ids.reserve(parent->getChildCount());
    for (size_t index = 0; index < parent->getChildCount(); ++index) {
      child_ids.push_back(parent->getChildId(index));
    }

    for (ObjectId child_id : child_ids) {
      Object* child = ObjectDB::get(child_id);
      if (child == nullptr) {
        continue;
      }
      const ObjectId* tracked_child =
          m_bound_objects.tryGet(child->getEntityId());
      if (tracked_child != nullptr && *tracked_child == child_id) {
        child->setParent(nullptr);
        continue;
      }
      detach_self(detach_self, child_id);
    }
  };
  detach_bound_descendants(detach_bound_descendants, object_id);

  m_bound_objects.remove(entity_id);
  ObjectDB::destroy(object_id);
}

Skeleton* SceneInstance::findSkeletonForEntity(EntityId entity_id,
                                               size_t required_bones) const {
  Skeleton* empty_fallback = nullptr;
  Skeleton* first_with_bones = nullptr;
  Skeleton* first_matching = nullptr;
  Skeleton* anim_host = nullptr;
  Skeleton* matching_anim_host = nullptr;
  EntityId current = entity_id;
  size_t depth = 0;
  const size_t max_depth = m_live_entities.size();
  while (isValid(current)) {
    if (++depth > max_depth) {
      break;
    }
    if (Object* object = findBoundObject(current)) {
      if (Skeleton* skeleton = object->getSkeleton()) {
        if (skeleton->getBoneCount() > 0) {
          if (first_with_bones == nullptr) {
            first_with_bones = skeleton;
          }
          const bool matches = required_bones == 0 ||
                               skeleton->getBoneCount() >= required_bones;
          if (matches && first_matching == nullptr) {
            first_matching = skeleton;
          }
          if (object->hasAnimationTree() || object->hasAnimationPlayer()) {
            if (anim_host == nullptr) {
              anim_host = skeleton;
            }
            if (matches && matching_anim_host == nullptr) {
              matching_anim_host = skeleton;
            }
          }
        } else if (empty_fallback == nullptr) {
          empty_fallback = skeleton;
        }
      }
    }
    const Entity* entity = getEntity(current);
    if (entity == nullptr) {
      break;
    }
    current = entity->getParentId();
  }
  if (matching_anim_host != nullptr) {
    return matching_anim_host;
  }
  if (first_matching != nullptr) {
    return first_matching;
  }
  if (anim_host != nullptr) {
    return anim_host;
  }
  if (first_with_bones != nullptr) {
    return first_with_bones;
  }
  return empty_fallback;
}

bool SceneInstance::validateParentChains() const {
  const size_t max_depth = m_live_entities.size();
  for (EntityId start_id : m_live_entities) {
    EntityId current = m_entities[entitySlotIndex(start_id)].getParentId();
    size_t depth = 0;
    while (isValid(current)) {
      if (current == start_id) {
        return false;
      }
      uint32_t parent_slot = 0u;
      if (!tryResolveSlot(current, parent_slot)) {
        return false;
      }
      current = m_entities[parent_slot].getParentId();
      ++depth;
      if (depth > max_depth) {
        return false;
      }
    }
  }
  return true;
}

void SceneInstance::linkChild(uint32_t child_slot, EntityId parent_id) {
  if (!isValid(parent_id) || child_slot >= m_slot_alive.size() ||
      m_slot_alive[child_slot] == 0u) {
    return;
  }
  uint32_t parent_slot = 0u;
  if (!tryResolveSlot(parent_id, parent_slot) || parent_slot == child_slot) {
    return;
  }
  if (m_prev_sibling[child_slot] != k_invalid_slot ||
      m_next_sibling[child_slot] != k_invalid_slot ||
      m_first_child[parent_slot] == child_slot ||
      m_last_child[parent_slot] == child_slot) {
    LOG_ERROR("[SceneInstance] linkChild called for already-linked child %u",
              child_slot);
    return;
  }
  const uint32_t old_tail = m_last_child[parent_slot];
  m_prev_sibling[child_slot] = old_tail;
  m_next_sibling[child_slot] = k_invalid_slot;
  if (old_tail != k_invalid_slot) {
    m_next_sibling[old_tail] = child_slot;
  } else {
    m_first_child[parent_slot] = child_slot;
  }
  m_last_child[parent_slot] = child_slot;
}

void SceneInstance::unlinkChild(uint32_t child_slot) {
  if (child_slot >= m_entities.size()) {
    return;
  }
  const EntityId parent_id = m_entities[child_slot].getParentId();
  const uint32_t prev = m_prev_sibling[child_slot];
  const uint32_t next = m_next_sibling[child_slot];
  if (prev != k_invalid_slot) {
    m_next_sibling[prev] = next;
  } else if (isValid(parent_id)) {
    uint32_t parent_slot = 0u;
    if (tryResolveSlot(parent_id, parent_slot) &&
        parent_slot < m_first_child.size() &&
        m_first_child[parent_slot] == child_slot) {
      m_first_child[parent_slot] = next;
    }
  }
  if (next != k_invalid_slot) {
    m_prev_sibling[next] = prev;
  } else if (isValid(parent_id)) {
    uint32_t parent_slot = 0u;
    if (tryResolveSlot(parent_id, parent_slot) &&
        parent_slot < m_last_child.size() &&
        m_last_child[parent_slot] == child_slot) {
      m_last_child[parent_slot] = prev;
    }
  }
  m_prev_sibling[child_slot] = k_invalid_slot;
  m_next_sibling[child_slot] = k_invalid_slot;
}

void SceneInstance::unlinkEntityName(uint32_t slot) {
  const eastl::string& name = m_entities[slot].getName();
  if (name.empty()) {
    m_next_same_name[slot] = k_invalid_slot;
    return;
  }
  const auto it = m_name_to_id.find(name);
  if (it == m_name_to_id.end()) {
    m_next_same_name[slot] = k_invalid_slot;
    return;
  }
  uint32_t cur_slot = 0u;
  if (!tryResolveSlot(it->second, cur_slot)) {
    m_name_to_id.erase(it);
    m_next_same_name[slot] = k_invalid_slot;
    return;
  }
  if (cur_slot == slot) {
    const uint32_t next_slot = m_next_same_name[slot];
    if (next_slot != k_invalid_slot && next_slot < m_slot_alive.size() &&
        m_slot_alive[next_slot] != 0u) {
      it->second = slotToId(next_slot);
    } else {
      m_name_to_id.erase(it);
    }
    m_next_same_name[slot] = k_invalid_slot;
    return;
  }
  uint32_t prev_slot = cur_slot;
  size_t steps = 0u;
  const size_t max_steps = m_entities.size();
  while (prev_slot != k_invalid_slot && prev_slot < m_next_same_name.size() &&
         steps < max_steps) {
    const uint32_t next_slot = m_next_same_name[prev_slot];
    if (next_slot == slot) {
      m_next_same_name[prev_slot] = m_next_same_name[slot];
      break;
    }
    prev_slot = next_slot;
    ++steps;
  }
  m_next_same_name[slot] = k_invalid_slot;
}

void SceneInstance::queueMeshWorldChange(EntityId id) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot) || slot >= m_mesh_world_change_queued.size()) {
    return;
  }
  if (m_mesh_world_change_queued[slot] != 0u) {
    return;
  }
  m_mesh_world_change_queued[slot] = 1u;
  m_changed_mesh_world_ids.push_back(id);
}

void SceneInstance::queueMeshVisibilityChange(EntityId id) {
  uint32_t slot = 0u;
  if (!tryResolveSlot(id, slot) ||
      slot >= m_mesh_visibility_change_queued.size()) {
    return;
  }
  if (m_mesh_visibility_change_queued[slot] != 0u) {
    return;
  }
  m_mesh_visibility_change_queued[slot] = 1u;
  m_changed_mesh_visibility_ids.push_back(id);
}

void SceneInstance::collectActiveMeshRendererIdsInSubtree(
    EntityId root_id, eastl::vector<EntityId>& out_ids,
    size_t max_out_size) const {
  uint32_t root_slot = 0u;
  if (!tryResolveSlot(root_id, root_slot)) {
    return;
  }
  const size_t n = m_entities.size();
  if (m_active_in_hierarchy[root_slot] == 0u) {
    return;
  }
  m_traversal_scratch.clear();
  m_traversal_scratch.push_back(root_slot);
  size_t visited_steps = 0;
  while (!m_traversal_scratch.empty()) {
    if (++visited_steps > n) {
      LOG_ERROR(
          "[SceneInstance] Cycle detected in "
          "collectActiveMeshRendererIdsInSubtree");
      break;
    }
    const size_t slot = m_traversal_scratch.back();
    m_traversal_scratch.pop_back();
    if (m_slot_alive[slot] == 0u || m_active_in_hierarchy[slot] == 0u) {
      continue;
    }
    const EntityId id = slotToId(slot);
    if (hasMeshRenderer(id)) {
      out_ids.push_back(id);
      if (out_ids.size() >= max_out_size) {
        break;
      }
    }
    size_t sibling_steps = 0;
    for (uint32_t child_idx = m_first_child[slot]; child_idx != k_invalid_slot;
         child_idx = m_next_sibling[child_idx]) {
      if (++sibling_steps > n || child_idx >= n) {
        LOG_ERROR(
            "[SceneInstance] Malformed child/sibling link in "
            "collectActiveMeshRendererIdsInSubtree");
        break;
      }
      if (child_idx != root_slot && m_active_in_hierarchy[child_idx] != 0u) {
        m_traversal_scratch.push_back(child_idx);
      }
    }
  }
}

void SceneInstance::updateSubtreeHierarchyFlags(uint32_t root_slot,
                                                bool queue_visibility_changes) {
  const size_t n = m_entities.size();
  if (root_slot >= n || m_slot_alive[root_slot] == 0u) {
    return;
  }
  m_traversal_scratch.clear();
  m_traversal_scratch.push_back(root_slot);
  size_t visited_steps = 0;
  while (!m_traversal_scratch.empty()) {
    if (++visited_steps > n) {
      LOG_ERROR("[SceneInstance] Cycle detected in updateSubtreeHierarchyFlags");
      break;
    }
    const size_t slot = m_traversal_scratch.back();
    m_traversal_scratch.pop_back();
    if (m_slot_alive[slot] == 0u) {
      continue;
    }
    const Entity& entity = m_entities[slot];
    uint8_t parent_active = 1u;
    uint8_t parent_omitted = 0u;
    const EntityId parent_id = entity.getParentId();
    uint32_t parent_slot = 0u;
    if (tryResolveSlot(parent_id, parent_slot)) {
      parent_active = m_active_in_hierarchy[parent_slot];
      parent_omitted = m_omitted_from_document[parent_slot];
    }
    const uint8_t old_active = m_active_in_hierarchy[slot];
    const uint8_t old_omitted = m_omitted_from_document[slot];
    const uint8_t new_omitted =
        (parent_omitted != 0u || entity.isTombstoned()) ? 1u : 0u;
    const uint8_t new_active =
        (new_omitted == 0u && parent_active != 0u && entity.isActive()) ? 1u
                                                                        : 0u;
    if (slot != root_slot && new_active == old_active &&
        new_omitted == old_omitted) {
      continue;
    }
    m_active_in_hierarchy[slot] = new_active;
    m_omitted_from_document[slot] = new_omitted;
    if (new_active != old_active || new_omitted != old_omitted) {
      const EntityId id = slotToId(slot);
      if (hasMeshRenderer(id)) {
        if (queue_visibility_changes && new_active != old_active) {
          queueMeshVisibilityChange(id);
        }
        recordMeshStateChange(id, (new_active == 0u || new_omitted != 0u)
                                      ? MeshStateChangeKind::Remove
                                      : MeshStateChangeKind::Upsert);
      }
    }
    size_t sibling_steps = 0;
    for (uint32_t child_idx = m_first_child[slot]; child_idx != k_invalid_slot;
         child_idx = m_next_sibling[child_idx]) {
      if (++sibling_steps > n || child_idx >= n) {
        LOG_ERROR(
            "[SceneInstance] Malformed child/sibling link in "
            "updateSubtreeHierarchyFlags");
        break;
      }
      if (child_idx != root_slot) {
        m_traversal_scratch.push_back(child_idx);
      }
    }
  }
}

void SceneInstance::rebuildHierarchyFlags() {
  const size_t n = m_entities.size();
  m_active_in_hierarchy.assign(n, 0u);
  m_omitted_from_document.assign(n, 0u);
  m_transform_hierarchy.ensureTopology();
  const eastl::vector<uint32_t>& sorted_slots =
      m_transform_hierarchy.depthSortedSlots();
  for (uint32_t slot : sorted_slots) {
    if (slot >= n || m_slot_alive[slot] == 0u) {
      continue;
    }
    const Entity& entity = m_entities[slot];
    uint8_t parent_active = 1u;
    uint8_t parent_omitted = 0u;
    const uint32_t parent_slot = m_transform_hierarchy.parentSlot(slot);
    if (parent_slot != TransformHierarchy::k_invalid_slot &&
        parent_slot < n && m_slot_alive[parent_slot] != 0u &&
        m_transform_hierarchy.depth(parent_slot) <
            m_transform_hierarchy.depth(slot)) {
      parent_active = m_active_in_hierarchy[parent_slot];
      parent_omitted = m_omitted_from_document[parent_slot];
    }
    const uint8_t omitted =
        (parent_omitted != 0u || entity.isTombstoned()) ? 1u : 0u;
    const uint8_t active =
        (omitted == 0u && parent_active != 0u && entity.isActive()) ? 1u : 0u;
    m_omitted_from_document[slot] = omitted;
    m_active_in_hierarchy[slot] = active;
  }
}

eastl::vector<EntityId> SceneInstance::consumeChangedMeshWorldIds() {
  eastl::vector<EntityId> changed;
  if (m_changed_mesh_world_ids.empty()) {
    return changed;
  }
  changed.reserve(m_changed_mesh_world_ids.size());
  for (EntityId id : m_changed_mesh_world_ids) {
    uint32_t slot = 0u;
    if (tryResolveSlot(id, slot)) {
      if (slot < m_mesh_world_change_queued.size()) {
        m_mesh_world_change_queued[slot] = 0u;
      }
      changed.push_back(id);
    }
  }
  m_changed_mesh_world_ids.clear();
  return changed;
}

eastl::vector<EntityId> SceneInstance::consumeChangedMeshVisibilityIds() {
  eastl::vector<EntityId> changed;
  if (m_changed_mesh_visibility_ids.empty()) {
    return changed;
  }
  changed.reserve(m_changed_mesh_visibility_ids.size());
  for (EntityId id : m_changed_mesh_visibility_ids) {
    uint32_t slot = 0u;
    if (tryResolveSlot(id, slot)) {
      if (slot < m_mesh_visibility_change_queued.size()) {
        m_mesh_visibility_change_queued[slot] = 0u;
      }
      changed.push_back(id);
    }
  }
  m_changed_mesh_visibility_ids.clear();
  return changed;
}

eastl::vector<EntityId> SceneInstance::consumeChangedColliderWorldIds() {
  eastl::vector<EntityId> changed;
  if (m_changed_collider_world_ids.empty()) {
    return changed;
  }
  changed.reserve(m_changed_collider_world_ids.size());
  for (EntityId id : m_changed_collider_world_ids) {
    if (isValidEntity(id)) {
      changed.push_back(id);
    }
  }
  m_changed_collider_world_ids.clear();
  if (changed.size() > 1) {
    eastl::sort(changed.begin(), changed.end());
    changed.erase(eastl::unique(changed.begin(), changed.end()), changed.end());
  }
  return changed;
}

void SceneInstance::noteChangedWorld(size_t slot, const Mat4& previous,
                                     const Mat4& next) {
  if (slot >= m_slot_alive.size() || m_slot_alive[slot] == 0u) {
    return;
  }
  const float* previous_cells = &previous[0][0];
  const float* next_cells = &next[0][0];
  bool same = true;
  for (int cell = 0; cell < 16; ++cell) {
    if (previous_cells[cell] != next_cells[cell]) {
      same = false;
      break;
    }
  }
  if (same) {
    return;
  }
  const EntityId id = slotToId(slot);
  if (isOmittedFromDocument(id)) {
    return;
  }
  if (hasMeshRenderer(id)) {
    queueMeshWorldChange(id);
    ++m_mesh_world_generation;
    if (m_mesh_world_change_log.size() >= k_mesh_world_change_log_cap) {
      const size_t drop = m_mesh_world_change_log.size() / 2u;
      m_mesh_world_change_log_floor =
          m_mesh_world_change_log[drop - 1u].generation;
      m_mesh_world_change_log.erase(m_mesh_world_change_log.begin(),
                                    m_mesh_world_change_log.begin() + drop);
    }
    m_mesh_world_change_log.push_back(
        MeshWorldChange{id, m_mesh_world_generation});
  }
  if (!m_physics_dirty && m_colliders.has(id)) {
    m_changed_collider_world_ids.push_back(id);
  }
}

bool SceneInstance::collectMeshWorldChangesSince(
    uint64_t since_generation, eastl::vector<EntityId>& out_ids) const {
  if (since_generation < m_mesh_world_change_log_floor ||
      since_generation > m_mesh_world_generation) {
    return false;
  }
  // Entries are appended in strictly increasing generation order.
  auto first = eastl::upper_bound(
      m_mesh_world_change_log.begin(), m_mesh_world_change_log.end(),
      since_generation,
      [](uint64_t generation, const MeshWorldChange& change) {
        return generation < change.generation;
      });
  for (auto it = first; it != m_mesh_world_change_log.end(); ++it) {
    if (isValidEntity(it->id)) {
      out_ids.push_back(it->id);
    }
  }
  return true;
}

void SceneInstance::recordMeshStateChange(EntityId id,
                                          MeshStateChangeKind kind) {
  if (!isValid(id)) {
    return;
  }
  ++m_mesh_state_generation;
  if (m_mesh_state_change_log.size() >= k_mesh_state_change_log_cap) {
    const size_t drop = m_mesh_state_change_log.size() / 2u;
    m_mesh_state_change_log_floor =
        m_mesh_state_change_log[drop - 1u].generation;
    m_mesh_state_change_log.erase(m_mesh_state_change_log.begin(),
                                  m_mesh_state_change_log.begin() + drop);
  }
  m_mesh_state_change_log.push_back(
      MeshStateChange{id, m_mesh_state_generation, kind});
}

bool SceneInstance::collectMeshStateChangesSince(
    uint64_t since_generation,
    eastl::vector<MeshStateChange>& out_changes) const {
  if (since_generation < m_mesh_state_change_log_floor ||
      since_generation > m_mesh_state_generation) {
    return false;
  }
  auto first = eastl::upper_bound(
      m_mesh_state_change_log.begin(), m_mesh_state_change_log.end(),
      since_generation,
      [](uint64_t generation, const MeshStateChange& change) {
        return generation < change.generation;
      });
  out_changes.insert(out_changes.end(), first, m_mesh_state_change_log.end());
  return true;
}

void SceneInstance::syncLocalsFromEntities() {
  for (EntityId id : m_live_entities) {
    const uint32_t slot = entitySlotIndex(id);
    if (slot >= m_transform_hierarchy.slotCount()) {
      continue;
    }
    const Entity& entity = m_entities[slot];
    if (!m_transform_hierarchy.localEquals(slot, entity.getPosition(),
                                           entity.getRotation(),
                                           entity.getScale())) {
      m_transform_hierarchy.setLocalTransform(slot, entity.getPosition(),
                                              entity.getRotation(),
                                              entity.getScale());
    }
    if (m_transform_hierarchy.isEnabled(slot) != entity.isEnabled()) {
      m_transform_hierarchy.setEnabled(slot, entity.isEnabled());
    }
  }
  m_sync_locals_from_entities = false;
}

Mat4 SceneInstance::composeWorldFromLocals(uint32_t slot) const {
  const size_t slot_count = m_transform_hierarchy.slotCount();
  m_traversal_scratch.clear();
  uint32_t current = slot;
  const size_t max_steps = m_live_entities.size();
  while (current != TransformHierarchy::k_invalid_slot &&
         current < slot_count && m_transform_hierarchy.isAlive(current)) {
    m_traversal_scratch.push_back(current);
    current = m_transform_hierarchy.parentSlot(current);
    if (m_traversal_scratch.size() > max_steps) {
      break;
    }
  }
  const Mat4 scene_to_world = getSceneToWorldMatrix();
  const bool s2w_identity = isSceneToWorldIdentity();
  Mat4 world = scene_to_world;
  for (size_t i = m_traversal_scratch.size(); i > 0u; --i) {
    const uint32_t s = static_cast<uint32_t>(m_traversal_scratch[i - 1u]);
    if (!m_transform_hierarchy.isEnabled(s)) {
      world = scene_to_world;
      continue;
    }
    const Mat4 local = composeLocalMatrix(
        m_transform_hierarchy.localPosition(s),
        m_transform_hierarchy.localRotation(s),
        m_transform_hierarchy.localScale(s));
    if (i == m_traversal_scratch.size() && s2w_identity) {
      world = local;
    } else {
      world = multiplyMat4Simd(world, local);
    }
  }
  return world;
}

void SceneInstance::updateWorldMatricesForEntityAndDescendants(
    uint32_t root_slot, bool clear_dirty) {
  const size_t n = m_entities.size();
  if (root_slot >= n || root_slot >= m_transform_hierarchy.slotCount() ||
      m_slot_alive[root_slot] == 0u) {
    return;
  }

  const Mat4 scene_to_world = getSceneToWorldMatrix();
  const bool s2w_identity = isSceneToWorldIdentity();
  auto write_slot = [&](uint32_t slot, const Mat4& parent_world) {
    Mat4 previous;
    const Mat4& next = m_transform_hierarchy.updateSlotWorldFromParent(
        slot, parent_world, scene_to_world, s2w_identity, previous);
    if (clear_dirty) {
      m_transform_hierarchy.clearSlotDirty(slot);
    }
    noteChangedWorld(slot, previous, next);
  };

  Mat4 parent_world = scene_to_world;
  const uint32_t parent_slot = m_transform_hierarchy.parentSlot(root_slot);
  if (parent_slot != TransformHierarchy::k_invalid_slot &&
      parent_slot < m_transform_hierarchy.slotCount() &&
      m_transform_hierarchy.isAlive(parent_slot)) {
    if (m_world_matrices_dirty) {
      parent_world = composeWorldFromLocals(parent_slot);
    } else {
      parent_world = m_transform_hierarchy.worldMatrix(parent_slot);
    }
  }

  // Persistent intrusive child links give O(subtree) traversal with zero
  // per-call O(N) graph construction or heap allocations.
  m_traversal_scratch.clear();
  m_traversal_scratch.push_back(root_slot);
  size_t visited_steps = 0;
  while (!m_traversal_scratch.empty()) {
    if (++visited_steps > n) {
      LOG_ERROR(
          "[SceneInstance] Cycle detected in "
          "updateWorldMatricesForEntityAndDescendants");
      break;
    }
    const uint32_t slot = static_cast<uint32_t>(m_traversal_scratch.back());
    m_traversal_scratch.pop_back();
    if (m_slot_alive[slot] == 0u) {
      continue;
    }
    if (slot == root_slot) {
      write_slot(slot, parent_world);
    } else {
      const uint32_t node_parent_slot = m_transform_hierarchy.parentSlot(slot);
      if (node_parent_slot != TransformHierarchy::k_invalid_slot &&
          node_parent_slot < m_transform_hierarchy.slotCount() &&
          m_transform_hierarchy.isAlive(node_parent_slot)) {
        write_slot(slot, m_transform_hierarchy.worldMatrix(node_parent_slot));
      } else {
        write_slot(slot, scene_to_world);
      }
    }
    size_t sibling_steps = 0;
    for (uint32_t child_idx = m_first_child[slot]; child_idx != k_invalid_slot;
         child_idx = m_next_sibling[child_idx]) {
      if (++sibling_steps > n || child_idx >= n) {
        LOG_ERROR(
            "[SceneInstance] Malformed child/sibling link in "
            "updateWorldMatricesForEntityAndDescendants");
        break;
      }
      if (child_idx != root_slot) {
        m_traversal_scratch.push_back(child_idx);
      }
    }
  }
}

JobSystem* SceneInstance::resolveJobSystem() const {
  if (m_has_job_system_override) {
    return m_job_system_override;
  }
  return g_runtime_global_context.m_job_system.get();
}

void SceneInstance::rebuildWorldMatrices() {
  PhysicsFrameSample sample(&PhysicsFrameTrace::rebuild_ms,
                            &PhysicsFrameTrace::rebuilds);
  if (m_sync_locals_from_entities) {
    syncLocalsFromEntities();
  }
  const Mat4 scene_to_world = getSceneToWorldMatrix();
  const bool s2w_identity = isSceneToWorldIdentity();
  bool scene_to_world_changed = !m_has_last_scene_to_world;
  if (!scene_to_world_changed) {
    for (int c = 0; c < 4 && !scene_to_world_changed; ++c) {
      for (int r = 0; r < 4; ++r) {
        if (scene_to_world[c][r] != m_last_scene_to_world[c][r]) {
          scene_to_world_changed = true;
          break;
        }
      }
    }
  }
  if (scene_to_world_changed) {
    m_transform_hierarchy.markAllDirty();
    m_last_scene_to_world = scene_to_world;
    m_has_last_scene_to_world = true;
  }
  m_transform_hierarchy.propagate(
      scene_to_world, s2w_identity,
      [&](uint32_t slot, const Mat4& previous, const Mat4& next) {
        noteChangedWorld(slot, previous, next);
      },
      resolveJobSystem());
  m_world_matrices_dirty = false;
}

}  // namespace Blunder
