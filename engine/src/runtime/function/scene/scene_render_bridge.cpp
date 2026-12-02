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
#include <filesystem>

#include "EASTL/hash_map.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/function/render/gpu_driven/gpu_driven_types.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/overlay/overlay_system.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/cpu_skinning.h"
#include "runtime/function/scene/gpu_skinning.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset/texture2d_asset.h"
#include "runtime/function/render/vulkan/vulkan_texture.h"

namespace Blunder {

namespace {

VulkanTexture* resolveTexture(RenderSystem* render_system,
                            const eastl::shared_ptr<Texture2DAsset>& texture_asset,
                            VulkanTexture* fallback) {
  if (render_system == nullptr || texture_asset == nullptr) {
    return fallback;
  }
  VulkanTexture* uploaded = render_system->ensureTextureUploaded(texture_asset.get());
  return uploaded != nullptr ? uploaded : fallback;
}

eastl::string meshGpuCacheKey(const MeshAsset& mesh_asset) {
  eastl::string cache_key = mesh_asset.getVirtualPath();
  if (cache_key.empty()) {
    const std::filesystem::path& absolute_path = mesh_asset.getAbsolutePath();
    if (!absolute_path.empty()) {
      cache_key = eastl::string(absolute_path.generic_string().c_str());
    } else {
      cache_key = "generated://render/anonymous_mesh";
    }
  }
  return cache_key;
}

void submitMeshDraw(RenderSystem* render_system, GpuMesh* gpu_mesh,
                    const MeshRendererComponent& draw_renderer,
                    VulkanTexture* fallback_texture,
                    eastl::vector<glm::mat4> gpu_bone_palette,
                    EntityId entity_id) {
  eastl::shared_ptr<MaterialAsset> material = draw_renderer.material;
  if (!material && draw_renderer.mesh) {
    material = draw_renderer.mesh->getMaterialAsset();
  }
  VulkanTexture* base_color_texture = fallback_texture;
  VulkanTexture* metallic_roughness_texture = fallback_texture;
  VulkanTexture* normal_texture = fallback_texture;
  VulkanTexture* occlusion_texture = fallback_texture;

  if (material) {
    base_color_texture = resolveTexture(render_system,
                                          material->getBaseColorTextureAsset(),
                                          fallback_texture);
    metallic_roughness_texture = resolveTexture(
        render_system, material->getMetallicRoughnessTextureAsset(),
        fallback_texture);
    normal_texture =
        resolveTexture(render_system, material->getNormalTextureAsset(),
                       fallback_texture);
    occlusion_texture = resolveTexture(render_system,
                                       material->getOcclusionTextureAsset(),
                                       fallback_texture);
  }

  const bool is_blend =
      material ? material->usesForwardTransparentPass()
               : draw_renderer.alpha_mode == cgltf_alpha_mode_blend;
  if (is_blend) {
    render_system->addTransparentMeshDraw(
        gpu_mesh, material, base_color_texture, metallic_roughness_texture,
        normal_texture, occlusion_texture, draw_renderer.world_matrix,
        draw_renderer.alpha_cutoff, draw_renderer.double_sided,
        eastl::move(gpu_bone_palette), entity_id);
    return;
  }

  const bool gpu_skinned = !gpu_bone_palette.empty();
  if (!gpu_skinned && gpu_mesh->hasMeshlets() &&
      gpu_mesh->getMeshletIndexBuffer() != nullptr) {
    if (render_system->addGpuDrivenDraw(
            gpu_mesh, material, base_color_texture, metallic_roughness_texture,
            normal_texture, occlusion_texture, draw_renderer.world_matrix,
            draw_renderer.alpha_cutoff,
            material ? material->getAlphaMode() : draw_renderer.alpha_mode,
            draw_renderer.double_sided, entity_id)) {
      return;
    }
  }

  render_system->addOpaqueMeshDraw(
      gpu_mesh, material, base_color_texture, metallic_roughness_texture,
      normal_texture, occlusion_texture, draw_renderer.world_matrix,
      draw_renderer.alpha_cutoff,
      material ? material->getAlphaMode() : draw_renderer.alpha_mode,
      draw_renderer.double_sided, eastl::move(gpu_bone_palette), entity_id);
}

struct PreparedMeshGpu {
  GpuMesh* gpu_mesh{nullptr};
  eastl::vector<glm::mat4> gpu_bone_palette;
};

PreparedMeshGpu prepareMeshGpu(
    RenderSystem* render_system, SceneInstance* scene_instance,
    EntityId entity_id, const MeshRendererComponent& renderer,
    eastl::vector<MeshVertex>& skinned_vertices_scratch,
    eastl::vector<SkinnedMeshVertex>& gpu_skinned_vertices_scratch,
    eastl::vector<glm::mat4>& bone_palette_scratch) {
  PhysicsFrameTimer prepare_timer(&PhysicsFrameTrace::sync_patch_prepare_ms);
  PreparedMeshGpu prepared;
  if (!renderer.mesh) {
    return prepared;
  }
  eastl::string cache_key;
  {
    PhysicsFrameTimer key_timer(&PhysicsFrameTrace::sync_patch_key_ms);
    cache_key = meshGpuCacheKey(*renderer.mesh);
  }
  static const bool skip_skin = []() {
    const char* env = std::getenv("BLUNDER_SKIP_SKIN");
    return env != nullptr && env[0] != '\0' && env[0] != '0';
  }();
  if (renderer.mesh->isSkinned() && !skip_skin) {
    Skeleton* skeleton = nullptr;
    {
      PhysicsFrameTimer skeleton_timer(&PhysicsFrameTrace::sync_patch_skeleton_ms);
      skeleton = scene_instance->findSkeletonForEntity(
          entity_id, renderer.mesh->getSkinData().joint_to_bone.size());
    }
    if (skeleton != nullptr) {
      if (shouldUseGpuSkinning(*renderer.mesh)) {
        eastl::string skinned_key;
        {
          PhysicsFrameTimer key_timer(&PhysicsFrameTrace::sync_patch_key_ms);
          skinned_key = cache_key + "#gpu_skinned";
        }
        {
          PhysicsFrameTimer lookup_timer(&PhysicsFrameTrace::sync_patch_lookup_ms);
          prepared.gpu_mesh = render_system->findUploadedGpuMesh(skinned_key);
        }
        if (prepared.gpu_mesh == nullptr) {
          PhysicsFrameTimer upload_timer(&PhysicsFrameTrace::sync_patch_upload_ms);
          packSkinnedMeshVertices(*renderer.mesh, gpu_skinned_vertices_scratch);
          prepared.gpu_mesh = render_system->getOrUploadGpuMeshByKey(
              skinned_key, gpu_skinned_vertices_scratch.data(),
              gpu_skinned_vertices_scratch.size() * sizeof(SkinnedMeshVertex),
              renderer.mesh->getIndices().data(),
              renderer.mesh->getIndexCount());
        }
        {
          PhysicsFrameTimer palette_timer(&PhysicsFrameTrace::sync_patch_palette_ms);
          if (!skeleton->hasValidPoseBuffers()) {
            skeleton->rebuildPoseBuffers();
          }
          buildGpuBonePalette(*skeleton, renderer.mesh->getSkinData(),
                              bone_palette_scratch);
          prepared.gpu_bone_palette = bone_palette_scratch;
          static int s_logged_gpu_palettes = 0;
          if (s_logged_gpu_palettes < 12 && !bone_palette_scratch.empty()) {
            float max_off = 0.0f;
            for (const glm::mat4& joint : bone_palette_scratch) {
              const glm::mat4 delta = joint - glm::mat4(1.0f);
              for (int column = 0; column < 4; ++column) {
                for (int row = 0; row < 4; ++row) {
                  max_off = std::max(max_off, std::fabs(delta[column][row]));
                }
              }
            }
            if (s_logged_gpu_palettes < 4 ||
                bone_palette_scratch.size() >= 300) {
              ++s_logged_gpu_palettes;
              LOG_INFO("[GpuSkin] palette joints={} max_off_identity={:.5f}",
                       bone_palette_scratch.size(), max_off);
            }
          }
        }
        PhysicsFrameTrace& gpu_skin_trace = PhysicsFrameTrace::current();
        ++gpu_skin_trace.sync_patch_gpu_skin_n;
        const uint32_t joint_n =
            static_cast<uint32_t>(prepared.gpu_bone_palette.size());
        if (joint_n > gpu_skin_trace.sync_patch_palette_joints_max) {
          gpu_skin_trace.sync_patch_palette_joints_max = joint_n;
        }
      } else {
        eastl::string skinned_key = cache_key + "#skinned";
        GpuMesh* existing_skinned = nullptr;
        {
          PhysicsFrameTimer lookup_timer(&PhysicsFrameTrace::sync_patch_lookup_ms);
          existing_skinned = render_system->findUploadedGpuMesh(skinned_key);
        }
        static eastl::hash_map<eastl::string, uint64_t> s_uploaded_pose_revision;
        const auto uploaded_rev = s_uploaded_pose_revision.find(skinned_key);
        if (existing_skinned != nullptr && skeleton->hasValidPoseBuffers() &&
            uploaded_rev != s_uploaded_pose_revision.end() &&
            uploaded_rev->second == skeleton->poseRevision()) {
          prepared.gpu_mesh = existing_skinned;
        } else {
          ++PhysicsFrameTrace::current().sync_patch_cpu_skin_n;
          {
            PhysicsFrameTimer cpu_timer(&PhysicsFrameTrace::sync_patch_cpu_skin_ms);
            if (!skeleton->hasValidPoseBuffers()) {
              skeleton->rebuildPoseBuffers();
            }
            applyCpuSkinning(*skeleton, renderer.mesh->getSkinData(),
                             renderer.mesh->getVertices(),
                             skinned_vertices_scratch);
          }
          {
            static int s_logged_cpu_skin = 0;
            const size_t joint_n = renderer.mesh->getSkinData().joint_to_bone.size();
            if (s_logged_cpu_skin < 8 && (joint_n >= 300 || s_logged_cpu_skin < 3)) {
              ++s_logged_cpu_skin;
              float max_off = 0.0f;
              if (skeleton->hasValidPoseBuffers()) {
                const eastl::vector<Mat4>& palette = skeleton->getMatrixPalette();
                for (const Mat4& joint : palette) {
                  const Mat4 delta = joint - Mat4(1.0f);
                  for (int column = 0; column < 4; ++column) {
                    for (int row = 0; row < 4; ++row) {
                      max_off = std::max(max_off, std::fabs(delta[column][row]));
                    }
                  }
                }
              }
              LOG_INFO("[CpuSkin] joints={} bones={} verts={} max_off_identity={:.5f}",
                       joint_n, skeleton->getBoneCount(),
                       skinned_vertices_scratch.size(), max_off);
            }
          }
          {
            PhysicsFrameTimer upload_timer(&PhysicsFrameTrace::sync_patch_upload_ms);
            prepared.gpu_mesh = render_system->updateOrUploadSkinnedGpuMesh(
                cache_key, skinned_vertices_scratch.data(),
                skinned_vertices_scratch.size() * sizeof(MeshVertex),
                renderer.mesh->getIndices().data(),
                renderer.mesh->getIndexCount());
          }
          if (prepared.gpu_mesh != nullptr) {
            s_uploaded_pose_revision[skinned_key] = skeleton->poseRevision();
          }
        }
      }
    }
  }

  if (prepared.gpu_mesh == nullptr) {
    eastl::string uploaded_key;
    {
      PhysicsFrameTimer key_timer(&PhysicsFrameTrace::sync_patch_key_ms);
      uploaded_key = meshGpuCacheKey(*renderer.mesh);
    }
    {
      PhysicsFrameTimer lookup_timer(&PhysicsFrameTrace::sync_patch_lookup_ms);
      prepared.gpu_mesh = render_system->findUploadedGpuMesh(uploaded_key);
    }
    if (prepared.gpu_mesh == nullptr && renderer.pending_mesh_key.empty()) {
      PhysicsFrameTimer upload_timer(&PhysicsFrameTrace::sync_patch_upload_ms);
      prepared.gpu_mesh = render_system->getOrUploadGpuMesh(renderer.mesh.get());
    }
  }
  return prepared;
}

void patchOneDrawPose(RenderSystem* render_system, SceneInstance* scene_instance,
                      EntityId entity_id, const MeshRendererComponent& renderer,
                      const PlayPoseOverlayMap* overlay,
                      eastl::vector<MeshVertex>& skinned_vertices_scratch,
                      eastl::vector<SkinnedMeshVertex>& gpu_skinned_vertices_scratch,
                      eastl::vector<glm::mat4>& bone_palette_scratch) {
  if (!scene_instance->isActiveInHierarchy(entity_id) || !renderer.mesh) {
    return;
  }
  PreparedMeshGpu prepared = prepareMeshGpu(
      render_system, scene_instance, entity_id, renderer,
      skinned_vertices_scratch, gpu_skinned_vertices_scratch,
      bone_palette_scratch);
  if (prepared.gpu_mesh == nullptr) {
    return;
  }
  const glm::mat4 model =
      worldMatrixWithPlayPoseOverlay(*scene_instance, entity_id, overlay);
  render_system->updateMeshDrawPose(entity_id, model, prepared.gpu_mesh,
                                    eastl::move(prepared.gpu_bone_palette));
}

void patchSyncedSkinnedDraws(RenderSystem* render_system,
                             SceneInstance* scene_instance,
                             const PlayPoseOverlayMap* overlay,
                             const eastl::vector<EntityId>& extra_mesh_ids) {
  PhysicsFrameTimer patch_timer(&PhysicsFrameTrace::sync_patch_ms);
  static SceneInstance* cached_scene = nullptr;
  static uint64_t cached_generation = ~uint64_t{0};
  static eastl::vector<EntityId> skinned_ids;
  const uint64_t generation = scene_instance->sceneGeneration();
  if (cached_scene != scene_instance || cached_generation != generation) {
    skinned_ids.clear();
    scene_instance->forEachMeshRenderer(
        [&](EntityId entity_id, const MeshRendererComponent& renderer) {
          if (renderer.mesh && renderer.mesh->isSkinned()) {
            skinned_ids.push_back(entity_id);
          }
        });
    cached_scene = scene_instance;
    cached_generation = generation;
  }

  eastl::vector<MeshVertex> skinned_vertices_scratch;
  eastl::vector<SkinnedMeshVertex> gpu_skinned_vertices_scratch;
  eastl::vector<glm::mat4> bone_palette_scratch;
  PhysicsFrameTrace& patch_trace = PhysicsFrameTrace::current();
  patch_trace.sync_patch_skinned_n += static_cast<uint32_t>(skinned_ids.size());
  patch_trace.sync_patch_extra_n += static_cast<uint32_t>(extra_mesh_ids.size());
  for (EntityId entity_id : skinned_ids) {
    const MeshRendererComponent* renderer =
        scene_instance->getMeshRenderer(entity_id);
    if (renderer == nullptr || !renderer->mesh || !renderer->mesh->isSkinned()) {
      continue;
    }
    patchOneDrawPose(render_system, scene_instance, entity_id, *renderer,
                     overlay, skinned_vertices_scratch,
                     gpu_skinned_vertices_scratch, bone_palette_scratch);
  }
  for (EntityId entity_id : extra_mesh_ids) {
    const MeshRendererComponent* renderer =
        scene_instance->getMeshRenderer(entity_id);
    if (renderer == nullptr || !renderer->mesh || renderer->mesh->isSkinned()) {
      continue;
    }
    if (!scene_instance->isActiveInHierarchy(entity_id)) {
      continue;
    }
    const glm::mat4 model =
        worldMatrixWithPlayPoseOverlay(*scene_instance, entity_id, overlay);
    render_system->updateMeshDrawPose(entity_id, model, nullptr, {});
  }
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

  submitMeshDraw(render_system, gpu_mesh, renderer,
                 render_system->getFallbackTexture(), {}, k_invalid_entity_id);
}

void syncSceneToRender(RenderSystem* render_system, SceneInstance* scene_instance) {
  if (render_system == nullptr) {
    return;
  }

  // Complete TextureLoader copies before resolveTexture snapshots draws.
  // Otherwise the same-frame pack keeps fallback pointers until the next sync.
  {
    PhysicsFrameTimer tex_timer(&PhysicsFrameTrace::pump_tex_ms);
    render_system->pumpTextureLoader();
  }
  bool gpu_meshes_uploaded = false;
  {
    PhysicsFrameTimer mesh_timer(&PhysicsFrameTrace::pump_mesh_ms);
    gpu_meshes_uploaded = render_system->pumpMeshLoader(scene_instance);
  }
  PhysicsFrameTrace::current().pump_ms = PhysicsFrameTrace::current().pump_tex_ms +
                                         PhysicsFrameTrace::current().pump_mesh_ms;

  PhysicsFrameTimer rest_timer(&PhysicsFrameTrace::sync_rest_ms);
  if (scene_instance == nullptr) {
    render_system->clearOpaqueMeshDraws();
    render_system->clearTransparentMeshDraws();
    render_system->clearGpuDrivenDraws();
    render_system->invalidateMeshDrawListSync();
    return;
  }

  const PlayPoseOverlayMap* overlay = nullptr;
  if (g_runtime_global_context.hostMode() == EngineHostMode::Editor) {
    if (PlaySessionController* session =
            g_runtime_global_context.m_play_session.get()) {
      if ((session->state() == PlaySessionState::Playing ||
           session->state() == PlaySessionState::Paused) &&
          !session->poseOverlay().empty()) {
        overlay = &session->poseOverlay();
      }
    }
  }
  const bool pose_overlay = overlay != nullptr;
  PlacementPreviewController* preview =
      g_runtime_global_context.m_placement_preview.get();
  const bool preview_visible = preview != nullptr && preview->isVisible();

  eastl::vector<EntityId> changed_mesh_ids =
      scene_instance->consumeChangedMeshWorldIds();
  // Walking Chocomel+Pinda dirties every GEO child world matrix (88 + 32 nodes,
  // plus primitives). Old cap 64 forced a full se-world resubmit (~70 ms).
  // Still rebuild when thousands of static meshes move; a character rig must not.
  // Play pose overlay is applied on the patch path; it must not force a rebuild.
  constexpr size_t k_pose_patch_limit = 512;
  if (render_system->canReuseMeshDrawList(
          scene_instance, scene_instance->sceneGeneration(), gpu_meshes_uploaded,
          scene_instance->isWorldMatricesDirty(), pose_overlay,
          preview_visible) &&
      changed_mesh_ids.size() <= k_pose_patch_limit) {
    patchSyncedSkinnedDraws(render_system, scene_instance, overlay,
                            changed_mesh_ids);
    return;
  }

  if (OverlaySystem* pick_overlay = render_system->getOverlaySystem()) {
    pick_overlay->markPickInstancesDirty();
  }

  render_system->clearOpaqueMeshDraws();
  render_system->clearTransparentMeshDraws();
  render_system->clearGpuDrivenDraws();

  VulkanTexture* fallback_texture = render_system->getFallbackTexture();
  eastl::vector<MeshVertex> skinned_vertices_scratch;
  eastl::vector<SkinnedMeshVertex> gpu_skinned_vertices_scratch;
  eastl::vector<glm::mat4> bone_palette_scratch;

  scene_instance->forEachMeshRenderer(
      [&](EntityId entity_id, const MeshRendererComponent& renderer) {
        if (!scene_instance->isActiveInHierarchy(entity_id)) {
          return;
        }
        if (!renderer.mesh) {
          return;
        }

        MeshRendererComponent draw_renderer = renderer;
        draw_renderer.world_matrix =
            worldMatrixWithPlayPoseOverlay(*scene_instance, entity_id, overlay);

        PreparedMeshGpu prepared = prepareMeshGpu(
            render_system, scene_instance, entity_id, renderer,
            skinned_vertices_scratch, gpu_skinned_vertices_scratch,
            bone_palette_scratch);
        if (prepared.gpu_mesh == nullptr) {
          return;
        }

        submitMeshDraw(render_system, prepared.gpu_mesh, draw_renderer,
                       fallback_texture, eastl::move(prepared.gpu_bone_palette),
                       entity_id);
      });

  render_system->recordMeshDrawListSync(scene_instance,
                                        scene_instance->sceneGeneration(),
                                        pose_overlay, preview_visible);
}

}  // namespace Blunder
