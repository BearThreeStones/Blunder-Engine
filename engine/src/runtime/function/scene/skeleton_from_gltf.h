#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include "runtime/core/math/math_types.h"
#include "runtime/function/scene/entity_id.h"

struct cgltf_data;
struct cgltf_node;
struct cgltf_skin;

namespace Blunder {

class AssetManager;
class SceneInstance;
class Skeleton;

BLUNDER_CORE_API void decomposeCgltfNodeLocal(const cgltf_node* node, Vec3& out_position,
                             Quat& out_rotation, Vec3& out_scale);

BLUNDER_CORE_API eastl::string gltfNodeDisplayName(const cgltf_node* node);

BLUNDER_CORE_API void populateSkeletonFromSkin(cgltf_skin* skin, Skeleton& skeleton);

/// Fills a Skeleton from the entity mesh Intermediate glTF. Skips rebuild when
/// the skeleton already contains the first skin joint and at least `joints_count`
/// bones. Returns true when named bones are present. Does not spawn glTF child
/// entities.
BLUNDER_CORE_API bool hydrateSkeletonFromEntityMesh(AssetManager* asset_manager,
                                   SceneInstance& scene, EntityId entity_id,
                                   Skeleton& skeleton);

/// After mesh attach: fill empty Skeletons on Objects that have a Skeleton
/// (even without AnimationPlayer or AnimationTree). Returns false if any
/// animated object's hydrate failed.
BLUNDER_CORE_API bool hydrateEmptySkeletonsFromEntityMeshes(AssetManager* asset_manager,
                                           SceneInstance& scene);

}  // namespace Blunder
