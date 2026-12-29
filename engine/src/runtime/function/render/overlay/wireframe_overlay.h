#pragma once

#include <cstdint>
#include <utility>

#include <vulkan/vulkan.h>

#include "EASTL/unordered_map.h"
#include "EASTL/vector.h"

#include "runtime/core/base/core_export.h"
#include "runtime/function/render/overlay/gizmo_line_batch.h"
#include "runtime/function/render/overlay/gizmo_line_command.h"
#include "runtime/function/render/overlay/overlay_base.h"
#include "runtime/function/scene/entity_id.h"

namespace Blunder {

class MeshAsset;
class SceneInstance;
class SlangCompiler;
struct OverlayResources;
struct OverlayState;

/// Extract unique undirected edge vertex-index pairs from a triangle mesh.
BLUNDER_CORE_API void extractUniqueMeshEdges(
    const MeshAsset& mesh,
    eastl::vector<std::pair<uint32_t, uint32_t>>& out_edges,
    uint32_t max_edges = 8192u);

/// Pure command-stream builder for selected entity hierarchy wireframes.
BLUNDER_CORE_API void buildSelectedWireframeCommands(
    const SceneInstance& scene, EntityId selected_root,
    GizmoLineCommandStream& out, uint32_t max_edges = 8192u);

/// Overlay for drawing depth-tested wireframes over the selected entity subtree.
class WireframeOverlay final : public Overlay {
 public:
  WireframeOverlay() = default;
  ~WireframeOverlay() override;

  void initialize(const OverlayResources& res, SlangCompiler* compiler);
  void shutdown();

  void setVisible(bool visible) { m_visible = visible; }
  bool visible() const { return m_visible; }

  void begin_sync(OverlayResources& res, const OverlayState& state) override;
  void draw(VkCommandBuffer cmd, const OverlayState& state) override;

 private:
  static constexpr size_t k_max_cached_meshes = 256u;

  GizmoLineBatch m_batch;
  eastl::unordered_map<uint64_t, eastl::vector<std::pair<uint32_t, uint32_t>>>
      m_edge_cache;
  bool m_visible{false};
};

}  // namespace Blunder
