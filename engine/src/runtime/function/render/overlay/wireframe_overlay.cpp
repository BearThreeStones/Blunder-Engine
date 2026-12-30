#include "runtime/function/render/overlay/wireframe_overlay.h"

#include <algorithm>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "EASTL/unordered_set.h"

#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/overlay/overlay_resources.h"
#include "runtime/function/render/overlay/overlay_state.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/resource/asset/mesh_asset.h"

namespace Blunder {
namespace {

uint64_t packEdgeKey(uint32_t a, uint32_t b) {
  const uint32_t lo = a < b ? a : b;
  const uint32_t hi = a < b ? b : a;
  return (static_cast<uint64_t>(lo) << 32) | static_cast<uint64_t>(hi);
}

void pushMeshEdgesToStream(
    const MeshAsset& mesh,
    const eastl::vector<std::pair<uint32_t, uint32_t>>& edges,
    const glm::mat4& world, const glm::vec4& color,
    GizmoLineCommandStream& out, uint32_t& emitted, uint32_t max_edges) {
  const auto& verts = mesh.getVertices();
  for (const auto& edge : edges) {
    if (emitted >= max_edges) {
      return;
    }
    if (edge.first >= verts.size() || edge.second >= verts.size()) {
      continue;
    }
    const glm::vec3 a =
        glm::vec3(world * glm::vec4(verts[edge.first].position, 1.0f));
    const glm::vec3 b =
        glm::vec3(world * glm::vec4(verts[edge.second].position, 1.0f));
    out.push(GizmoLineDrawStyle::line, a, b, a, color, 1.0f);
    ++emitted;
  }
}

void collectSubtreeEntities(const SceneInstance& scene, EntityId root,
                            eastl::vector<EntityId>& out_ids) {
  out_ids.clear();
  if (!isValid(root) || !scene.isActiveInHierarchy(root)) {
    return;
  }
  eastl::vector<EntityId> stack;
  stack.push_back(root);
  while (!stack.empty()) {
    const EntityId cur = stack.back();
    stack.pop_back();
    if (!scene.isActiveInHierarchy(cur)) {
      continue;
    }
    out_ids.push_back(cur);
    scene.forEachChild(cur, [&](EntityId child, const Entity&) {
      if (scene.isActiveInHierarchy(child)) {
        stack.push_back(child);
      }
    });
  }
}

}  // namespace

void extractUniqueMeshEdges(
    const MeshAsset& mesh,
    eastl::vector<std::pair<uint32_t, uint32_t>>& out_edges,
    uint32_t max_edges) {
  out_edges.clear();
  if (max_edges == 0u) {
    return;
  }
  const auto& verts = mesh.getVertices();
  const auto& indices = mesh.getIndices();
  const size_t vert_count = verts.size();
  const size_t tri_count = indices.size() / 3u;
  eastl::unordered_set<uint64_t> seen;
  seen.reserve(std::min<size_t>(tri_count * 2u, max_edges));

  auto add_edge = [&](uint32_t a, uint32_t b) {
    if (out_edges.size() >= max_edges || a == b || a >= vert_count ||
        b >= vert_count) {
      return;
    }
    const uint64_t key = packEdgeKey(a, b);
    if (seen.insert(key).second) {
      const uint32_t lo = a < b ? a : b;
      const uint32_t hi = a < b ? b : a;
      out_edges.push_back({lo, hi});
    }
  };

  for (size_t t = 0u; t < tri_count && out_edges.size() < max_edges; ++t) {
    const uint32_t i0 = indices[t * 3u + 0u];
    const uint32_t i1 = indices[t * 3u + 1u];
    const uint32_t i2 = indices[t * 3u + 2u];
    add_edge(i0, i1);
    add_edge(i1, i2);
    add_edge(i2, i0);
  }
}

void buildSelectedWireframeCommands(const SceneInstance& scene,
                                    EntityId selected_root,
                                    GizmoLineCommandStream& out,
                                    uint32_t max_edges) {
  out.clear();
  if (max_edges == 0u || !isValid(selected_root)) {
    return;
  }
  const glm::vec4 wire_color(0.95f, 0.68f, 0.22f, 0.85f);
  eastl::vector<EntityId> entities;
  collectSubtreeEntities(scene, selected_root, entities);

  eastl::vector<std::pair<uint32_t, uint32_t>> edges;
  uint32_t emitted = 0u;
  for (EntityId id : entities) {
    if (emitted >= max_edges) {
      break;
    }
    const MeshRendererComponent* renderer = scene.getMeshRenderer(id);
    if (renderer == nullptr || !renderer->mesh) {
      continue;
    }
    extractUniqueMeshEdges(*renderer->mesh, edges, max_edges - emitted);
    pushMeshEdgesToStream(*renderer->mesh, edges, scene.getWorldMatrix(id),
                          wire_color, out, emitted, max_edges);
  }
}

WireframeOverlay::~WireframeOverlay() { shutdown(); }

void WireframeOverlay::initialize(const OverlayResources& res,
                                  SlangCompiler* compiler) {
  m_batch.initialize(res, compiler, res.scene_render_pass, true);
}

void WireframeOverlay::shutdown() {
  m_edge_cache.clear();
  m_batch.shutdown();
}

void WireframeOverlay::begin_sync(OverlayResources& /*res*/,
                                  const OverlayState& state) {
  enabled_ = m_visible && state.has_selection;
}

void WireframeOverlay::draw(VkCommandBuffer cmd, const OverlayState& state) {
  if (!enabled_ || !g_runtime_global_context.m_scene_system ||
      !g_runtime_global_context.m_editor_selection ||
      !g_runtime_global_context.m_editor_selection->hasSelection()) {
    return;
  }
  const SceneInstance* scene =
      g_runtime_global_context.m_scene_system->getActiveInstance();
  if (scene == nullptr) {
    return;
  }
  const EntityId selected =
      g_runtime_global_context.m_editor_selection->getSelection();
  eastl::vector<EntityId> entities;
  collectSubtreeEntities(*scene, selected, entities);

  constexpr uint32_t k_max_edges = 8192u;
  const glm::vec4 wire_color(0.95f, 0.68f, 0.22f, 0.85f);
  GizmoLineCommandStream& stream = m_batch.stream();
  stream.clear();
  uint32_t emitted = 0u;
  for (EntityId id : entities) {
    if (emitted >= k_max_edges) {
      break;
    }
    const MeshRendererComponent* renderer = scene->getMeshRenderer(id);
    if (renderer == nullptr || !renderer->mesh) {
      continue;
    }
    const uint64_t key = renderer->mesh->runtimeId();
    auto it = m_edge_cache.find(key);
    if (it == m_edge_cache.end()) {
      if (m_edge_cache.size() >= k_max_cached_meshes) {
        m_edge_cache.clear();
      }
      eastl::vector<std::pair<uint32_t, uint32_t>> extracted;
      extractUniqueMeshEdges(*renderer->mesh, extracted, k_max_edges);
      it = m_edge_cache.emplace(key, eastl::move(extracted)).first;
    }
    pushMeshEdgesToStream(*renderer->mesh, it->second,
                          scene->getWorldMatrix(id), wire_color, stream,
                          emitted, k_max_edges);
  }
  m_batch.flush(cmd, state, 1.0f);
}

}  // namespace Blunder
