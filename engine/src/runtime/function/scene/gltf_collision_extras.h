#pragma once

#include "runtime/core/base/core_export.h"

#include "runtime/function/scene/collider_component.h"

#include <cgltf.h>

#include <cstddef>

namespace Blunder {

/// Returns true when `node` carries a `collision_info` entry in its glTF extras.
BLUNDER_CORE_API bool gltfNodeHasCollisionExtras(const cgltf_node* node);

/// Parse glTF extras JSON for blender-studio / Godot `collision_info`.
/// Supports:
/// - `type: "PRIMITIVE"` (`shape`: 0=Sphere, 1=Box, 2=Capsule, 3=Cylinder→Capsule)
/// - explicit `triangles` list (Static trimesh)
/// Returns true only when a usable collider shape is parsed.
BLUNDER_CORE_API bool parseCollisionExtrasJson(const char* json, size_t length, ColliderComponent& out);

/// Extract triangle list from a glTF mesh primitive (POSITION + indices).
/// Vertices are remapped glTF Y-up → engine Z-up. Returns false when empty/unreadable.
BLUNDER_CORE_API bool extractColliderTrianglesFromPrimitive(const cgltf_primitive& primitive,
                                           eastl::vector<ColliderTriangle>& out_triangles);

/// Build a Static triangleMesh Collider from all triangle primitives on a mesh.
/// Returns false when no usable triangles (caller should skip / omit collision).
BLUNDER_CORE_API bool buildStaticTrimeshColliderFromMesh(const cgltf_mesh* mesh, ColliderComponent& out);

/// Build a ColliderComponent from a glTF node: tries `collision_info` extras
/// (PRIMITIVE or explicit triangle list) first, then falls back to Static
/// trimesh extraction from `node->mesh` when present.
BLUNDER_CORE_API bool buildColliderFromGltfNode(const cgltf_node* node, ColliderComponent& out);

}  // namespace Blunder
