#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/function/editor/placement_preview_controller.h"
#include "runtime/function/global/engine_host_mode.h"
#include "runtime/function/global/global_context.h"
#include "runtime/project/play_pose_preview.h"
#include "runtime/project/play_session_controller.h"

#include <algorithm>
#include <cmath>
#include <cgltf.h>
#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "EASTL/algorithm.h"
#include "EASTL/unordered_map.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/core/object/object.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/gpu_driven/gpu_driven_types.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"
#include "runtime/function/scene/cpu_skinning.h"
#include "runtime/function/scene/gpu_skinning.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"

namespace Blunder {

namespace {

struct ResolvedMaterialTextures {
  VulkanTexture* base_color{nullptr};
  VulkanTexture* metallic_roughness{nullptr};
  VulkanTexture* normal{nullptr};
  VulkanTexture* occlusion{nullptr};
};

struct BoneAttachedMeshEntry {
  EntityId mesh_entity_id{k_invalid_entity_id};
  EntityId host_entity_id{k_invalid_entity_id};
  int bone_index{-1};
  glm::mat4 rel_from_bone{1.0f};
  uint64_t last_pose_revision{~uint64_t{0}};
  uint64_t last_epoch{0};
  glm::mat4 last_host_world{0.0f};
};

struct SceneRenderSyncCache final : public ISceneRenderSyncCache {
  eastl::vector<EntityId> skinned_ids;
  eastl::vector<BoneAttachedMeshEntry> bone_attached_meshes;
  eastl::unordered_map<uint64_t, uint64_t> uploaded_cpu_skin_pose_revision;
  eastl::unordered_map<uint64_t, ResolvedMaterialTextures>
      rebuild_material_cache;
  eastl::vector<MeshVertex> skinned_vertices_scratch;
  eastl::vector<SkinnedMeshVertex> gpu_skinned_vertices_scratch;
  eastl::vector<glm::mat4> bone_palette_scratch;
  eastl::vector<eastl::string> changed_overlay_names_scratch;
  eastl::vector<RenderPosePatch> pose_patch_batch_scratch;
  uint64_t bone_sync_epoch{1};

  void reset() override {
    skinned_ids.clear();
    bone_attached_meshes.clear();
    uploaded_cpu_skin_pose_revision.clear();
    rebuild_material_cache.clear();
    changed_overlay_names_scratch.clear();
    pose_patch_batch_scratch.clear();
    ++bone_sync_epoch;
  }
};

SceneRenderSyncCache& ensureSyncCache(RenderSystem* render_system) {
  ISceneRenderSyncCache* existing = render_system->sceneRenderSyncCache();
  if (existing == nullptr) {
    auto created = eastl::make_unique<SceneRenderSyncCache>();
    SceneRenderSyncCache* raw = created.get();
    render_system->setSceneRenderSyncCache(eastl::move(created));
    return *raw;
  }
  return *static_cast<SceneRenderSyncCache*>(existing);
}

VulkanTexture* resolveTexture(
    RenderSystem* render_system,
    const eastl::shared_ptr<Texture2DAsset>& texture_asset,
    VulkanTexture* fallback) {
  if (render_system == nullptr || texture_asset == nullptr) {
    return fallback;
  }
  VulkanTexture* uploaded =
      render_system->ensureTextureUploaded(texture_asset.get());
  return uploaded != nullptr ? uploaded : fallback;
}

const eastl::string& meshGpuCacheKey(const MeshAsset& mesh_asset) {
  const eastl::string& cached = mesh_asset.getGpuCacheKey();
  if (!cached.empty()) {
    return cached;
  }
  static const eastl::string k_anonymous_mesh_key(
      "generated://render/anonymous_mesh");
  return k_anonymous_mesh_key;
}

ResolvedMaterialTextures resolveMaterialTextures(
    RenderSystem* render_system, const eastl::shared_ptr<MaterialAsset>& material,
    VulkanTexture* fallback_texture, SceneRenderSyncCache* cache) {
  if (!material) {
    return ResolvedMaterialTextures{fallback_texture, fallback_texture,
                                    fallback_texture, fallback_texture};
  }
  const uint64_t mat_id = material->runtimeId();
  if (cache != nullptr && mat_id != 0u) {
    const auto it = cache->rebuild_material_cache.find(mat_id);
    if (it != cache->rebuild_material_cache.end()) {
      return it->second;
    }
  }
  ResolvedMaterialTextures resolved{};
  resolved.base_color = resolveTexture(
      render_system, material->getBaseColorTextureAsset(), fallback_texture);
  resolved.metallic_roughness = resolveTexture(
      render_system, material->getMetallicRoughnessTextureAsset(),
      fallback_texture);
  resolved.normal = resolveTexture(
      render_system, material->getNormalTextureAsset(), fallback_texture);
  resolved.occlusion = resolveTexture(
      render_system, material->getOcclusionTextureAsset(), fallback_texture);
  if (cache != nullptr && mat_id != 0u) {
    cache->rebuild_material_cache.emplace(mat_id, resolved);
  }
  return resolved;
}

void submitMeshDraw(RenderSystem* render_system, GpuMesh* gpu_mesh,
                    const MeshRendererComponent& renderer,
                    const glm::mat4& world_matrix,
                    VulkanTexture* fallback_texture,
                    eastl::vector<glm::mat4> gpu_bone_palette,
                    EntityId entity_id, SceneRenderSyncCache* cache) {
  eastl::shared_ptr<MaterialAsset> material = renderer.material;
  if (!material && renderer.mesh) {
    material = renderer.mesh->getMaterialAsset();
  }
  const ResolvedMaterialTextures textures =
      resolveMaterialTextures(render_system, material, fallback_texture, cache);

  const AABB* local_bounds =
      renderer.mesh ? &renderer.mesh->getLocalBounds() : nullptr;

  const bool is_blend = material
                            ? material->usesForwardTransparentPass()
                            : renderer.alpha_mode == cgltf_alpha_mode_blend;
  if (is_blend) {
    render_system->addTransparentMeshDraw(
        gpu_mesh, material, textures.base_color, textures.metallic_roughness,
        textures.normal, textures.occlusion, world_matrix,
        renderer.alpha_cutoff, renderer.double_sided,
        eastl::move(gpu_bone_palette), entity_id, local_bounds);
    return;
  }

  const bool gpu_skinned = !gpu_bone_palette.empty();
  if (!gpu_skinned && gpu_mesh->hasMeshlets() &&
      gpu_mesh->getMeshletIndexBuffer() != nullptr) {
    if (render_system->addGpuDrivenDraw(
            gpu_mesh, material, textures.base_color,
            textures.metallic_roughness, textures.normal, textures.occlusion,
            world_matrix, renderer.alpha_cutoff,
            material ? material->getAlphaMode() : renderer.alpha_mode,
            renderer.double_sided, entity_id, local_bounds)) {
      return;
    }
  }

  render_system->addOpaqueMeshDraw(
      gpu_mesh, material, textures.base_color, textures.metallic_roughness,
      textures.normal, textures.occlusion, world_matrix, renderer.alpha_cutoff,
      material ? material->getAlphaMode() : renderer.alpha_mode,
      renderer.double_sided, eastl::move(gpu_bone_palette), entity_id,
      local_bounds);
}

struct PreparedMeshGpu {
  GpuMesh* gpu_mesh{nullptr};
  eastl::vector<glm::mat4> gpu_bone_palette;
};

PreparedMeshGpu prepareMeshGpu(RenderSystem* render_system,
                               SceneInstance* scene_instance,
                               EntityId entity_id,
                               const MeshRendererComponent& renderer,
                               SceneRenderSyncCache& cache,
                               JobSystem* job_system) {
  PhysicsFrameTimer prepare_timer(&PhysicsFrameTrace::sync_patch_prepare_ms);
  PreparedMeshGpu prepared;
  if (!renderer.mesh) {
    return prepared;
  }
  const MeshAsset& mesh_asset = *renderer.mesh;
  const uint64_t asset_id = mesh_asset.runtimeId();

  static const bool skip_skin = []() {
    const char* env = std::getenv("BLUNDER_SKIP_SKIN");
    return env != nullptr && env[0] != '\0' && env[0] != '0';
  }();
  if (mesh_asset.isSkinned() && !skip_skin) {
    Skeleton* skeleton = nullptr;
    {
      PhysicsFrameTimer skeleton_timer(&PhysicsFrameTrace::sync_patch_skeleton_ms);
      skeleton = scene_instance->findSkeletonForEntity(
          entity_id, mesh_asset.getSkinData().joint_to_bone.size());
    }
    if (skeleton != nullptr) {
      if (shouldUseGpuSkinning(mesh_asset)) {
        {
          PhysicsFrameTimer lookup_timer(&PhysicsFrameTrace::sync_patch_lookup_ms);
          prepared.gpu_mesh =
              render_system->findUploadedSkinnedGpuMeshByAssetId(asset_id, true);
        }
        if (prepared.gpu_mesh == nullptr) {
          eastl::string skinned_key = meshGpuCacheKey(mesh_asset);
          skinned_key.append("#gpu_skinned");
          prepared.gpu_mesh = render_system->findUploadedGpuMesh(skinned_key);
          if (prepared.gpu_mesh == nullptr) {
            PhysicsFrameTimer upload_timer(
                &PhysicsFrameTrace::sync_patch_upload_ms);
            packSkinnedMeshVertices(mesh_asset,
                                    cache.gpu_skinned_vertices_scratch);
            prepared.gpu_mesh = render_system->getOrUploadGpuMeshByKey(
                skinned_key, cache.gpu_skinned_vertices_scratch.data(),
                cache.gpu_skinned_vertices_scratch.size() *
                    sizeof(SkinnedMeshVertex),
                mesh_asset.getIndices().data(), mesh_asset.getIndexCount());
          }
          if (prepared.gpu_mesh != nullptr) {
            render_system->registerUploadedSkinnedGpuMeshAssetId(
                asset_id, true, prepared.gpu_mesh);
          }
        }
        {
          PhysicsFrameTimer palette_timer(
              &PhysicsFrameTrace::sync_patch_palette_ms);
          if (!skeleton->hasValidPoseBuffers()) {
            skeleton->rebuildPoseBuffers();
          }
          buildGpuBonePalette(*skeleton, mesh_asset.getSkinData(),
                              cache.bone_palette_scratch);
          prepared.gpu_bone_palette = cache.bone_palette_scratch;
        }
        PhysicsFrameTrace& gpu_skin_trace = PhysicsFrameTrace::current();
        ++gpu_skin_trace.sync_patch_gpu_skin_n;
        const uint32_t joint_n =
            static_cast<uint32_t>(prepared.gpu_bone_palette.size());
        if (joint_n > gpu_skin_trace.sync_patch_palette_joints_max) {
          gpu_skin_trace.sync_patch_palette_joints_max = joint_n;
        }
      } else {
        GpuMesh* existing_skinned = nullptr;
        {
          PhysicsFrameTimer lookup_timer(&PhysicsFrameTrace::sync_patch_lookup_ms);
          existing_skinned = render_system->findUploadedSkinnedGpuMeshByAssetId(
              asset_id, false);
        }
        const auto uploaded_rev =
            cache.uploaded_cpu_skin_pose_revision.find(asset_id);
        if (existing_skinned != nullptr && skeleton->hasValidPoseBuffers() &&
            uploaded_rev != cache.uploaded_cpu_skin_pose_revision.end() &&
            uploaded_rev->second == skeleton->poseRevision()) {
          prepared.gpu_mesh = existing_skinned;
        } else {
          ++PhysicsFrameTrace::current().sync_patch_cpu_skin_n;
          {
            PhysicsFrameTimer cpu_timer(
                &PhysicsFrameTrace::sync_patch_cpu_skin_ms);
            if (!skeleton->hasValidPoseBuffers()) {
              skeleton->rebuildPoseBuffers();
            }
            applyCpuSkinning(*skeleton, mesh_asset.getSkinData(),
                             mesh_asset.getVertices(),
                             cache.skinned_vertices_scratch, job_system);
          }
          {
            PhysicsFrameTimer upload_timer(
                &PhysicsFrameTrace::sync_patch_upload_ms);
            prepared.gpu_mesh = render_system->updateOrUploadSkinnedGpuMesh(
                meshGpuCacheKey(mesh_asset),
                cache.skinned_vertices_scratch.data(),
                cache.skinned_vertices_scratch.size() * sizeof(MeshVertex),
                mesh_asset.getIndices().data(), mesh_asset.getIndexCount());
          }
          if (prepared.gpu_mesh != nullptr) {
            render_system->registerUploadedSkinnedGpuMeshAssetId(
                asset_id, false, prepared.gpu_mesh);
            cache.uploaded_cpu_skin_pose_revision[asset_id] =
                skeleton->poseRevision();
          }
        }
      }
    }
  }

  if (prepared.gpu_mesh == nullptr) {
    {
      PhysicsFrameTimer lookup_timer(&PhysicsFrameTrace::sync_patch_lookup_ms);
      prepared.gpu_mesh = render_system->findUploadedGpuMeshByAssetId(asset_id);
    }
    if (prepared.gpu_mesh == nullptr && renderer.pending_mesh_key.empty()) {
      PhysicsFrameTimer upload_timer(&PhysicsFrameTrace::sync_patch_upload_ms);
      prepared.gpu_mesh = render_system->getOrUploadGpuMesh(renderer.mesh.get());
    } else if (prepared.gpu_mesh == nullptr) {
      PhysicsFrameTimer lookup_timer(&PhysicsFrameTrace::sync_patch_lookup_ms);
      prepared.gpu_mesh =
          render_system->findUploadedGpuMesh(meshGpuCacheKey(mesh_asset));
    }
  }
  return prepared;
}

glm::mat4 entityLocalMatrix(const SceneInstance& scene, EntityId id) {
  Vec3 pos(0.0f);
  Quat rot = glm::identity<Quat>();
  Vec3 scl(1.0f);
  if (!scene.getTransform(id, pos, rot, scl)) {
    return glm::mat4(1.0f);
  }
  return glm::translate(glm::mat4(1.0f), pos) * glm::mat4_cast(rot) *
         glm::scale(glm::mat4(1.0f), scl);
}

bool tryBuildBoneAttachment(const SceneInstance& scene_instance,
                            EntityId entity_id,
                            BoneAttachedMeshEntry& out_entry,
                            Skeleton*& out_skeleton) {
  out_skeleton = nullptr;
  EntityId chain[24]{};
  int chain_len = 0;
  EntityId cursor = entity_id;
  EntityId host_id = k_invalid_entity_id;
  Skeleton* host_skeleton = nullptr;
  while (isValid(cursor) && chain_len < 24) {
    chain[chain_len++] = cursor;
    if (cursor != entity_id) {
      if (Object* obj = scene_instance.findBoundObject(cursor)) {
        if (Skeleton* skel = obj->getSkeleton();
            skel != nullptr && skel->getBoneCount() > 0) {
          host_id = cursor;
          host_skeleton = skel;
          break;
        }
      }
    }
    const Entity* ent = scene_instance.getEntity(cursor);
    if (ent == nullptr) {
      break;
    }
    cursor = ent->getParentId();
  }
  if (!isValid(host_id) || host_skeleton == nullptr) {
    return false;
  }
  int matched_bone = -1;
  int matched_depth = -1;
  for (int d = 1; d < chain_len; ++d) {
    const Entity* ent = scene_instance.getEntity(chain[d]);
    if (ent == nullptr || ent->getName().empty()) {
      continue;
    }
    const int b = host_skeleton->findBoneIndex(ent->getName());
    if (b >= 0) {
      matched_bone = b;
      matched_depth = d;
      break;
    }
  }
  if (matched_bone < 0) {
    return false;
  }
  glm::mat4 rel(1.0f);
  for (int d = matched_depth - 1; d >= 0; --d) {
    rel = rel * entityLocalMatrix(scene_instance, chain[d]);
  }
  out_entry = BoneAttachedMeshEntry{};
  out_entry.mesh_entity_id = entity_id;
  out_entry.host_entity_id = host_id;
  out_entry.bone_index = matched_bone;
  out_entry.rel_from_bone = rel;
  out_skeleton = host_skeleton;
  return true;
}

bool patchOneDrawPose(RenderSystem* render_system,
                      SceneInstance* scene_instance, EntityId entity_id,
                      const MeshRendererComponent& renderer,
                      const PlayPoseOverlayMap* overlay,
                      SceneRenderSyncCache& cache, JobSystem* job_system) {
  if (!scene_instance->isActiveInHierarchy(entity_id) || !renderer.mesh) {
    return false;
  }
  PreparedMeshGpu prepared = prepareMeshGpu(
      render_system, scene_instance, entity_id, renderer, cache, job_system);
  if (prepared.gpu_mesh == nullptr) {
    return false;
  }
  const glm::mat4 model =
      worldMatrixWithPlayPoseOverlay(*scene_instance, entity_id, overlay);
  return render_system->updateMeshDrawPose(
      entity_id, model, prepared.gpu_mesh,
      eastl::move(prepared.gpu_bone_palette));
}

bool isBoneAttachedEntity(const SceneRenderSyncCache& cache,
                          EntityId entity_id) {
  for (const BoneAttachedMeshEntry& entry : cache.bone_attached_meshes) {
    if (entry.mesh_entity_id == entity_id) {
      return true;
    }
  }
  return false;
}

void invalidateBoneAttachedEntry(SceneRenderSyncCache& cache,
                                 EntityId entity_id) {
  for (BoneAttachedMeshEntry& entry : cache.bone_attached_meshes) {
    if (entry.mesh_entity_id == entity_id) {
      entry.last_epoch = 0;
      break;
    }
  }
}

bool patchSyncedDraws(RenderSystem* render_system,
                      SceneInstance* scene_instance,
                      const PlayPoseOverlayMap* overlay,
                      const eastl::vector<EntityId>& extra_mesh_ids,
                      SceneRenderSyncCache& cache, JobSystem* job_system) {
  if (cache.skinned_ids.empty() && cache.bone_attached_meshes.empty() &&
      extra_mesh_ids.empty()) {
    return false;
  }
  PhysicsFrameTimer patch_timer(&PhysicsFrameTrace::sync_patch_ms);
  PhysicsFrameTrace& patch_trace = PhysicsFrameTrace::current();
  patch_trace.sync_patch_skinned_n +=
      static_cast<uint32_t>(cache.skinned_ids.size());
  patch_trace.sync_patch_extra_n +=
      static_cast<uint32_t>(extra_mesh_ids.size());

  bool any_changed = false;
  for (EntityId entity_id : cache.skinned_ids) {
    const MeshRendererComponent* renderer =
        scene_instance->getMeshRenderer(entity_id);
    if (renderer == nullptr || !renderer->mesh || !renderer->mesh->isSkinned()) {
      continue;
    }
    if (patchOneDrawPose(render_system, scene_instance, entity_id, *renderer,
                         overlay, cache, job_system)) {
      any_changed = true;
    }
  }
  for (BoneAttachedMeshEntry& entry : cache.bone_attached_meshes) {
    if (!scene_instance->isActiveInHierarchy(entry.mesh_entity_id)) {
      continue;
    }
    Object* host_obj = scene_instance->findBoundObject(entry.host_entity_id);
    Skeleton* skeleton = host_obj != nullptr ? host_obj->getSkeleton() : nullptr;
    if (skeleton == nullptr || entry.bone_index < 0 ||
        static_cast<size_t>(entry.bone_index) >= skeleton->getBoneCount()) {
      continue;
    }
    if (!skeleton->hasValidPoseBuffers()) {
      skeleton->rebuildPoseBuffers();
    }
    const glm::mat4 host_world = worldMatrixWithPlayPoseOverlay(
        *scene_instance, entry.host_entity_id, overlay);
    const uint64_t rev = skeleton->poseRevision();
    if (entry.last_epoch == cache.bone_sync_epoch &&
        entry.last_pose_revision == rev &&
        entry.last_host_world == host_world) {
      continue;
    }
    const glm::mat4 bone_global =
        skeleton->getBoneGlobalPoseMatrix(static_cast<size_t>(entry.bone_index));
    const glm::mat4 model = host_world * bone_global * entry.rel_from_bone;
    if (render_system->updateMeshDrawPose(entry.mesh_entity_id, model, nullptr,
                                          {})) {
      any_changed = true;
    }
    entry.last_epoch = cache.bone_sync_epoch;
    entry.last_pose_revision = rev;
    entry.last_host_world = host_world;
  }
  if (extra_mesh_ids.size() >=
          static_cast<size_t>(RenderDrawTable::k_parallel_min_grain) * 2u &&
      job_system != nullptr &&
      job_system->canDispatchParallel(
          static_cast<uint32_t>(extra_mesh_ids.size()),
          RenderDrawTable::k_parallel_min_grain)) {
    cache.pose_patch_batch_scratch.clear();
    if (cache.pose_patch_batch_scratch.capacity() < extra_mesh_ids.size()) {
      cache.pose_patch_batch_scratch.reserve(extra_mesh_ids.size());
    }
    for (EntityId entity_id : extra_mesh_ids) {
      if (!cache.bone_attached_meshes.empty() &&
          isBoneAttachedEntity(cache, entity_id)) {
        continue;
      }
      const MeshRendererComponent* renderer =
          scene_instance->getMeshRenderer(entity_id);
      if (renderer == nullptr || !renderer->mesh ||
          renderer->mesh->isSkinned()) {
        continue;
      }
      if (!scene_instance->isActiveInHierarchy(entity_id)) {
        continue;
      }
      const glm::mat4 model =
          worldMatrixWithPlayPoseOverlay(*scene_instance, entity_id, overlay);
      cache.pose_patch_batch_scratch.push_back(
          RenderPosePatch{entity_id, model});
    }
    if (!cache.pose_patch_batch_scratch.empty() &&
        render_system->updateMeshDrawPosesBatch(
            cache.pose_patch_batch_scratch.data(),
            cache.pose_patch_batch_scratch.size(), job_system)) {
      any_changed = true;
    }
  } else {
    for (EntityId entity_id : extra_mesh_ids) {
      if (!cache.bone_attached_meshes.empty() &&
          isBoneAttachedEntity(cache, entity_id)) {
        continue;
      }
      const MeshRendererComponent* renderer =
          scene_instance->getMeshRenderer(entity_id);
      if (renderer == nullptr || !renderer->mesh ||
          renderer->mesh->isSkinned()) {
        continue;
      }
      if (!scene_instance->isActiveInHierarchy(entity_id)) {
        continue;
      }
      const glm::mat4 model =
          worldMatrixWithPlayPoseOverlay(*scene_instance, entity_id, overlay);
      if (render_system->updateMeshDrawPose(entity_id, model, nullptr, {})) {
        any_changed = true;
      }
    }
  }
  return any_changed;
}

}  // namespace

void submitStandaloneMeshToRender(RenderSystem* render_system,
                                  const eastl::shared_ptr<MeshAsset>& mesh,
                                  const glm::mat4& world_matrix) {
  if (render_system == nullptr || mesh == nullptr) {
    return;
  }

  MeshRendererComponent renderer{};
  renderer.mesh = mesh;
  renderer.material = mesh->getMaterialAsset();
  renderer.world_matrix = world_matrix;
  if (renderer.material) {
    renderer.alpha_mode = renderer.material->getAlphaMode();
    renderer.alpha_cutoff = renderer.material->getAlphaCutoff();
    renderer.double_sided = renderer.material->isDoubleSided();
  }

  GpuMesh* gpu_mesh = render_system->getOrUploadGpuMesh(mesh.get());
  if (gpu_mesh == nullptr) {
    return;
  }

  submitMeshDraw(render_system, gpu_mesh, renderer, world_matrix,
                 render_system->getFallbackTexture(), {}, k_invalid_entity_id,
                 nullptr);
}

void syncSceneToRender(RenderSystem* render_system,
                       SceneInstance* scene_instance, JobSystem* job_system) {
  if (render_system == nullptr) {
    return;
  }
  JobSystem* jobs =
      (job_system != nullptr) ? job_system : render_system->resolveJobSystem();

  // Complete TextureLoader copies before resolveTexture snapshots draws.
  {
    PhysicsFrameTimer tex_timer(&PhysicsFrameTrace::pump_tex_ms);
    render_system->pumpTextureLoader();
  }
  bool gpu_meshes_uploaded = false;
  {
    PhysicsFrameTimer mesh_timer(&PhysicsFrameTrace::pump_mesh_ms);
    gpu_meshes_uploaded = render_system->pumpMeshLoader(scene_instance);
  }
  PhysicsFrameTrace::current().pump_ms =
      PhysicsFrameTrace::current().pump_tex_ms +
      PhysicsFrameTrace::current().pump_mesh_ms;

  PhysicsFrameTimer rest_timer(&PhysicsFrameTrace::sync_rest_ms);
  SceneRenderSyncCache& cache = ensureSyncCache(render_system);

  if (scene_instance == nullptr) {
    const bool had_draws = render_system->opaqueMeshDrawCount() > 0u ||
                           render_system->transparentMeshDrawCount() > 0u ||
                           render_system->gpuDrivenDrawCount() > 0u;
    render_system->clearAllMeshDraws();
    render_system->invalidateMeshDrawListSync();
    cache.reset();
    if (had_draws) {
      render_system->markPickInstancesDirty();
    }
    return;
  }

  // Ensure world matrices and changed-world queues are fresh even if the caller
  // mutated local transforms + markTransformsDirty() without calling tick().
  scene_instance->ensureWorldMatrices();

  const PlayPoseOverlayMap* overlay = nullptr;
  const PlaySessionController* overlay_session = nullptr;
  uint64_t pose_overlay_generation = 0u;
  if (g_runtime_global_context.hostMode() == EngineHostMode::Editor) {
    if (PlaySessionController* session =
            g_runtime_global_context.m_play_session.get()) {
      if ((session->state() == PlaySessionState::Playing ||
           session->state() == PlaySessionState::Paused) &&
          !session->poseOverlay().empty()) {
        overlay = &session->poseOverlay();
        overlay_session = session;
        pose_overlay_generation = session->poseOverlayGeneration();
      }
    }
  }
  const bool pose_overlay = overlay != nullptr;
  PlacementPreviewController* preview =
      g_runtime_global_context.m_placement_preview.get();
  const bool preview_visible = preview != nullptr && preview->isVisible();

  eastl::vector<EntityId> changed_world_ids =
      scene_instance->consumeChangedMeshWorldIds();
  eastl::vector<EntityId> changed_vis_ids =
      scene_instance->consumeChangedMeshVisibilityIds();

  const size_t renderer_count = scene_instance->meshRendererCount();
  const size_t bulk_rebuild_threshold =
      renderer_count > 1024u ? (renderer_count / 2u) : SIZE_MAX;
  const size_t max_dirty = bulk_rebuild_threshold == SIZE_MAX
                               ? SIZE_MAX
                               : (bulk_rebuild_threshold + 1u);

  bool can_reuse =
      render_system->canReuseMeshDrawListTopology(
          scene_instance, scene_instance->meshTopologyGeneration(),
          gpu_meshes_uploaded, scene_instance->isWorldMatricesDirty(),
          pose_overlay, pose_overlay_generation, preview_visible) &&
      changed_vis_ids.size() <= bulk_rebuild_threshold &&
      changed_world_ids.size() <= bulk_rebuild_threshold;

  if (can_reuse && pose_overlay) {
    const bool had_overlay = render_system->syncedHadPoseOverlay();
    const bool same_session =
        render_system->syncedPoseOverlaySession() == overlay_session;
    const uint64_t synced_gen = render_system->syncedPoseOverlayGeneration();
    cache.changed_overlay_names_scratch.clear();
    if (had_overlay && !same_session) {
      can_reuse = false;
    } else if (!had_overlay) {
      if (overlay->size() > bulk_rebuild_threshold) {
        can_reuse = false;
      } else {
        cache.changed_overlay_names_scratch.reserve(overlay->size());
        for (const auto& entry : *overlay) {
          cache.changed_overlay_names_scratch.push_back(entry.first);
        }
      }
    } else if (pose_overlay_generation != synced_gen) {
      if (!overlay_session->collectPoseOverlayChangesSince(
              synced_gen, cache.changed_overlay_names_scratch)) {
        can_reuse = false;
      }
    }

    if (can_reuse && !cache.changed_overlay_names_scratch.empty()) {
      if (cache.changed_overlay_names_scratch.size() > 1u) {
        eastl::sort(cache.changed_overlay_names_scratch.begin(),
                    cache.changed_overlay_names_scratch.end());
        cache.changed_overlay_names_scratch.erase(
            eastl::unique(cache.changed_overlay_names_scratch.begin(),
                          cache.changed_overlay_names_scratch.end()),
            cache.changed_overlay_names_scratch.end());
      }
      const size_t world_ids_before = changed_world_ids.size();
      for (const eastl::string& name : cache.changed_overlay_names_scratch) {
        scene_instance->forEachEntityByName(
            name, [&](EntityId root_id, const Entity&) {
              if (!can_reuse) {
                return;
              }
              scene_instance->collectActiveMeshRendererIdsInSubtree(
                  root_id, changed_world_ids, max_dirty);
              if (changed_world_ids.size() > bulk_rebuild_threshold) {
                can_reuse = false;
              }
            });
        if (!can_reuse) {
          break;
        }
      }
      if (can_reuse && changed_world_ids.size() > world_ids_before &&
          changed_world_ids.size() > 1u) {
        eastl::sort(changed_world_ids.begin(), changed_world_ids.end());
        changed_world_ids.erase(
            eastl::unique(changed_world_ids.begin(), changed_world_ids.end()),
            changed_world_ids.end());
      }
    }
  }

  if (can_reuse) {
    bool pick_dirty = false;
    if (!changed_vis_ids.empty()) {
      cache.rebuild_material_cache.clear();
      VulkanTexture* fallback_texture = render_system->getFallbackTexture();
      render_system->beginGpuDrivenDrawBatch();
      for (EntityId entity_id : changed_vis_ids) {
        if (!cache.bone_attached_meshes.empty()) {
          invalidateBoneAttachedEntry(cache, entity_id);
        }
        const bool active = scene_instance->isActiveInHierarchy(entity_id);
        const bool has_draw = render_system->hasMeshDraw(entity_id);
        if (!active) {
          if (has_draw && render_system->removeMeshDraw(entity_id)) {
            pick_dirty = true;
          }
          continue;
        }
        const MeshRendererComponent* renderer =
            scene_instance->getMeshRenderer(entity_id);
        if (renderer == nullptr || !renderer->mesh) {
          if (has_draw && render_system->removeMeshDraw(entity_id)) {
            pick_dirty = true;
          }
          continue;
        }
        if (has_draw) {
          // Same-frame off->on toggle: ensure world matrix is up to date.
          // Skip skinned meshes (to avoid wiping bone palettes) and
          // bone-attached meshes (patchSyncedDraws restores the bone pose).
          if (!renderer->mesh->isSkinned() &&
              (cache.bone_attached_meshes.empty() ||
               !isBoneAttachedEntity(cache, entity_id))) {
            const glm::mat4 model = worldMatrixWithPlayPoseOverlay(
                *scene_instance, entity_id, overlay);
            if (render_system->updateMeshDrawPose(entity_id, model, nullptr,
                                                  {})) {
              pick_dirty = true;
            }
          }
          continue;
        }
        PreparedMeshGpu prepared = prepareMeshGpu(
            render_system, scene_instance, entity_id, *renderer, cache, jobs);
        if (prepared.gpu_mesh == nullptr) {
          continue;
        }
        const glm::mat4 model =
            worldMatrixWithPlayPoseOverlay(*scene_instance, entity_id, overlay);
        submitMeshDraw(render_system, prepared.gpu_mesh, *renderer, model,
                       fallback_texture, eastl::move(prepared.gpu_bone_palette),
                       entity_id, &cache);
        pick_dirty = true;
      }
      render_system->endGpuDrivenDrawBatch();
    }

    if (patchSyncedDraws(render_system, scene_instance, overlay,
                         changed_world_ids, cache, jobs)) {
      pick_dirty = true;
    }

    if (pose_overlay) {
      render_system->recordSyncedPoseOverlay(overlay_session, true,
                                             pose_overlay_generation);
    }

    if (pick_dirty) {
      render_system->markPickInstancesDirty();
    }
    return;
  }

  // Full single-pass rebuild.
  render_system->markPickInstancesDirty();
  render_system->beginGpuDrivenDrawBatch();
  render_system->clearAllMeshDraws();
  render_system->reserveMeshDraws(renderer_count);
  cache.reset();

  VulkanTexture* fallback_texture = render_system->getFallbackTexture();
  const bool has_bound_objects = scene_instance->boundObjectCount() > 0u;

  scene_instance->forEachMeshRenderer(
      [&](EntityId entity_id, const MeshRendererComponent& renderer) {
        if (!renderer.mesh) {
          return;
        }

        // Classify skinned and bone-attached renderers across all non-omitted
        // entities (even currently inactive ones) so later active toggles work
        // incrementally without forcing a full rebuild.
        bool is_bone_attached = false;
        BoneAttachedMeshEntry bone_entry{};
        Skeleton* host_skeleton = nullptr;
        if (renderer.mesh->isSkinned()) {
          cache.skinned_ids.push_back(entity_id);
        } else if (has_bound_objects) {
          if (tryBuildBoneAttachment(*scene_instance, entity_id, bone_entry,
                                     host_skeleton)) {
            is_bone_attached = true;
          }
        }

        const bool is_active = scene_instance->isActiveInHierarchy(entity_id);
        if (!is_active) {
          if (is_bone_attached) {
            cache.bone_attached_meshes.push_back(bone_entry);
          }
          return;
        }

        PreparedMeshGpu prepared = prepareMeshGpu(
            render_system, scene_instance, entity_id, renderer, cache, jobs);
        if (prepared.gpu_mesh == nullptr) {
          if (is_bone_attached) {
            cache.bone_attached_meshes.push_back(bone_entry);
          }
          return;
        }

        glm::mat4 world_matrix;
        if (is_bone_attached && host_skeleton != nullptr) {
          if (!host_skeleton->hasValidPoseBuffers()) {
            host_skeleton->rebuildPoseBuffers();
          }
          const glm::mat4 host_world = worldMatrixWithPlayPoseOverlay(
              *scene_instance, bone_entry.host_entity_id, overlay);
          const glm::mat4 bone_global = host_skeleton->getBoneGlobalPoseMatrix(
              static_cast<size_t>(bone_entry.bone_index));
          world_matrix = host_world * bone_global * bone_entry.rel_from_bone;
          bone_entry.last_epoch = cache.bone_sync_epoch;
          bone_entry.last_pose_revision = host_skeleton->poseRevision();
          bone_entry.last_host_world = host_world;
          cache.bone_attached_meshes.push_back(bone_entry);
        } else {
          world_matrix = worldMatrixWithPlayPoseOverlay(*scene_instance,
                                                        entity_id, overlay);
        }

        submitMeshDraw(render_system, prepared.gpu_mesh, renderer, world_matrix,
                       fallback_texture, eastl::move(prepared.gpu_bone_palette),
                       entity_id, &cache);
      });

  render_system->endGpuDrivenDrawBatch();
  render_system->recordMeshDrawListSync(
      scene_instance, scene_instance->sceneGeneration(),
      scene_instance->meshTopologyGeneration(), pose_overlay,
      pose_overlay_generation, preview_visible, overlay_session);
}

}  // namespace Blunder
