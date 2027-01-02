#include "runtime/function/render/scene_thumbnail/scene_thumbnail_render.h"

#include "EASTL/shared_ptr.h"
#include "EASTL/vector.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/render/scene_thumbnail/capture.h"
#include "runtime/function/render/mesh_preview/mesh_preview_draw_builder.h"
#include "runtime/function/render/mesh_preview/mesh_preview_studio_lights.h"
#include "runtime/function/render/mesh_preview/mesh_preview_offscreen_backend.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/resource/asset/scene_asset.h"
#include "runtime/resource/asset_manager/asset_manager.h"
#include "runtime/platform/file_system/file_system.h"

namespace Blunder {
namespace {

eastl::shared_ptr<SceneInstance> instantiateScene(
    AssetManager* asset_manager, const eastl::string& virtual_path,
    eastl::vector<eastl::shared_ptr<SceneInstance>>& keep_alive) {
  const eastl::shared_ptr<SceneAsset> scene_asset =
      asset_manager->loadScene(virtual_path);
  if (!scene_asset) {
    return nullptr;
  }

  auto instance = eastl::make_shared<SceneInstance>();
  instance->setSourcePath(virtual_path);
  if (!instance->instantiate(scene_asset->getScene()) ||
      !instance->instantiateCompleted()) {
    return nullptr;
  }
  completeSceneDocumentInstantiate(asset_manager, *instance,
                                   scene_asset->getScene());

  keep_alive.push_back(instance);
  return instance;
}

bool meshAssetPathAlreadyFinal(const eastl::string& path) {
  auto ends = [](const eastl::string& value, const char* suffix, size_t n) {
    return value.size() >= n &&
           value.compare(value.size() - n, n, suffix) == 0;
  };
  return ends(path, ".mesh.yaml", 10) || ends(path, ".mesh.asset", 11);
}

void collectDrawsFromInstance(AssetManager& asset_manager,
                              SceneInstance& instance,
                              eastl::vector<MeshPreviewSubmeshDraw>& out) {
  instance.tick(0.0f);
  instance.forEachMeshRenderer([&](EntityId entity_id,
                                   const MeshRendererComponent& renderer) {
    if (!renderer.mesh) {
      return;
    }
    eastl::string path = renderer.mesh->getVirtualPath();
    const Mat4 world = instance.getWorldMatrix(entity_id);
    // Flattened Mesh Assets already carry engine-space geometry. Re-opening
    // each instance's source glTF (~10k instances scene draws) stalled capture ~107s
    // and still hit ForwardRenderPath::k_max_opaque_draws=256.
    if (path.empty() || meshAssetPathAlreadyFinal(path)) {
      MeshPreviewSubmeshDraw draw{};
      draw.mesh = renderer.mesh;
      draw.material = renderer.material ? renderer.material
                                        : renderer.mesh->getMaterialAsset();
      draw.model = world;
      draw.entity_id = entity_id;
      out.push_back(eastl::move(draw));
      return;
    }
    eastl::vector<MeshPreviewSubmeshDraw> parts =
        collectMeshPreviewSubmeshes(asset_manager, path);
    if (parts.empty()) {
      MeshPreviewSubmeshDraw draw{};
      draw.mesh = renderer.mesh;
      draw.material = renderer.material ? renderer.material
                                        : renderer.mesh->getMaterialAsset();
      draw.model = world;
      draw.entity_id = entity_id;
      out.push_back(eastl::move(draw));
      return;
    }
    for (MeshPreviewSubmeshDraw& part : parts) {
      part.model = world * part.model;
      part.entity_id = entity_id;
      out.push_back(eastl::move(part));
    }
  });
}

}  // namespace

MeshPreviewCameraFrame meshPreviewFrameFromPlayCamera(
    const Vec3& position, const Vec3& forward, float vertical_fov_radians) {
  MeshPreviewCameraFrame frame{};
  if (!(vertical_fov_radians > 0.0f)) {
    return frame;
  }
  Vec3 dir = forward;
  if (glm::dot(dir, dir) < 1e-8f) {
    dir = Vec3(0.0f, 1.0f, 0.0f);
  } else {
    dir = glm::normalize(dir);
  }
  frame.eye = position;
  frame.target = position + dir;
  frame.up = Vec3(0.0f, 0.0f, 1.0f);
  frame.vertical_fov_rad = vertical_fov_radians;
  frame.ok = true;
  return frame;
}

void SceneThumbnailRenderService::initialize(
    AssetManager* asset_manager, FileSystem* file_system,
    ISceneStillGpuBackend* backend) {
  m_asset_manager = asset_manager;
  m_file_system = file_system;
  m_backend = backend;
  m_is_initialized = backend != nullptr;
}

void SceneThumbnailRenderService::shutdown() {
  m_asset_manager = nullptr;
  m_file_system = nullptr;
  m_backend = nullptr;
  m_is_initialized = false;
}

SceneThumbnailRenderResult SceneThumbnailRenderService::renderSceneAsset(
    const SceneThumbnailRenderRequest& request) {
  SceneStillRequest still{};
  still.scene_virtual_path = request.scene_virtual_path;
  still.width = request.width;
  still.height = request.height;
  still.require_mesh = true;
  return renderSceneStill(still);
}

SceneThumbnailRenderResult SceneThumbnailRenderService::renderSceneStill(
    const SceneStillRequest& request) {
  SceneThumbnailRenderResult result{};
  result.width = request.width;
  result.height = request.height;
  if (!m_is_initialized) {
    result.error = "SceneThumbnailRenderService not initialized";
    return result;
  }
  if (request.width == 0 || request.height == 0) {
    result.error = "Invalid scene thumbnail request";
    return result;
  }

  eastl::vector<eastl::shared_ptr<SceneInstance>> keep_alive;
  SceneInstance* root = request.live_instance;
  if (root == nullptr) {
    if (m_asset_manager == nullptr || request.scene_virtual_path.empty()) {
      result.error = "Failed to load scene asset";
      result.failure_code = k_request_capture_scene_unreadable;
      return result;
    }
    const eastl::shared_ptr<SceneInstance> loaded = instantiateScene(
        m_asset_manager, request.scene_virtual_path, keep_alive);
    if (!loaded) {
      result.error = "Failed to load scene asset";
      result.failure_code = k_request_capture_scene_unreadable;
      return result;
    }
    root = loaded.get();
  }

  root->tick(0.0f);
  MeshPreviewCameraFrame framing{};
  if (request.override_framing) {
    framing = request.framing_override;
  } else {
    const float aspect = static_cast<float>(request.width) /
                         static_cast<float>(request.height);
    const ResolvedPlayCamera camera = resolvePlayCameraFromScene(*root, aspect);
    if (!camera.ok) {
      result.error = "No camera in scene";
      result.failure_code = k_request_capture_no_camera;
      return result;
    }
    framing = meshPreviewFrameFromPlayCamera(
        camera.position, camera.forward, camera.vertical_fov_radians);
  }
  if (!framing.ok) {
    result.error = "Invalid camera framing";
    return result;
  }
  result.framing = framing;

  eastl::vector<MeshPreviewSubmeshDraw> draws;
  if (m_asset_manager != nullptr) {
    if (request.live_instance != nullptr) {
      collectDrawsFromInstance(*m_asset_manager, *root, draws);
    } else {
      for (eastl::shared_ptr<SceneInstance>& instance : keep_alive) {
        if (instance) {
          collectDrawsFromInstance(*m_asset_manager, *instance, draws);
        }
      }
    }
  }
  if (request.require_mesh && draws.empty()) {
    result.error = "No mesh renderers in scene";
    return result;
  }

  if (draws.empty()) {
    if (m_backend->renderSubmeshDraws(draws, framing, defaultMeshPreviewStudioLights(),
                                       request.width, request.height, result.rgba,
                                       root)) {
      result.ok = true;
      result.textures_pending = m_backend->lastMaterialTexturesPending();
      return result;
    }
    result.rgba.assign(static_cast<size_t>(request.width) *
                           static_cast<size_t>(request.height) * 4u,
                       0);
    for (size_t i = 0; i < result.rgba.size(); i += 4) {
      result.rgba[i] = 18;
      result.rgba[i + 1] = 22;
      result.rgba[i + 2] = 28;
      result.rgba[i + 3] = 255;
    }
    result.ok = true;
    return result;
  }

  const MeshPreviewStudioLights lights = defaultMeshPreviewStudioLights();

  if (!m_backend->renderSubmeshDraws(draws, framing, lights, request.width,
                                     request.height, result.rgba, root)) {
    result.error = "GPU scene thumbnail render failed";
    result.rgba.clear();
    return result;
  }

  result.ok = true;
  result.textures_pending = m_backend->lastMaterialTexturesPending();
  return result;
}

}  // namespace Blunder
