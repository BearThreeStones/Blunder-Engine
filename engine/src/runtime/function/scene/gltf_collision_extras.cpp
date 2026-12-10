#include "runtime/function/scene/gltf_collision_extras.h"

#include "runtime/core/math/coordinate_system.h"

#include "EASTL/vector.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace Blunder {
namespace {

const char* skipWs(const char* p, const char* end) {
  while (p < end && std::isspace(static_cast<unsigned char>(*p))) {
    ++p;
  }
  return p;
}

const char* findBounded(const char* begin, const char* end, const char* needle) {
  if (begin == nullptr || end == nullptr || needle == nullptr || begin >= end) {
    return nullptr;
  }
  const size_t n = std::strlen(needle);
  if (n == 0 || static_cast<size_t>(end - begin) < n) {
    return nullptr;
  }
  for (const char* p = begin; p + n <= end; ++p) {
    if (std::memcmp(p, needle, n) == 0) {
      return p;
    }
  }
  return nullptr;
}

const char* findCharBounded(const char* begin, const char* end, char ch) {
  if (begin == nullptr || end == nullptr || begin >= end) {
    return nullptr;
  }
  for (const char* p = begin; p < end; ++p) {
    if (*p == ch) {
      return p;
    }
  }
  return nullptr;
}

bool findJsonObjectBounds(const char* open_brace, const char* end,
                          const char** out_end) {
  if (open_brace == nullptr || open_brace >= end || *open_brace != '{') {
    return false;
  }
  int depth = 0;
  bool in_string = false;
  bool escaped = false;
  for (const char* p = open_brace; p < end; ++p) {
    const char c = *p;
    if (in_string) {
      if (escaped) {
        escaped = false;
      } else if (c == '\\') {
        escaped = true;
      } else if (c == '"') {
        in_string = false;
      }
      continue;
    }
    if (c == '"') {
      in_string = true;
    } else if (c == '{') {
      ++depth;
    } else if (c == '}') {
      --depth;
      if (depth == 0) {
        *out_end = p + 1;
        return true;
      }
    }
  }
  return false;
}

bool parseFloat(const char* p, const char* end, float& out, const char** after) {
  if (p >= end) {
    return false;
  }
  char* num_end = nullptr;
  const float value = std::strtof(p, &num_end);
  if (num_end == p || num_end > end) {
    return false;
  }
  out = value;
  *after = num_end;
  return true;
}

bool parseFloatKey(const char* object_start, const char* object_end, const char* key,
                   float& out) {
  const char* key_pos = findBounded(object_start, object_end, key);
  if (key_pos == nullptr) {
    return false;
  }
  const char* colon = findCharBounded(key_pos + std::strlen(key), object_end, ':');
  if (colon == nullptr) {
    return false;
  }
  const char* p = skipWs(colon + 1, object_end);
  const char* after = nullptr;
  return parseFloat(p, object_end, out, &after);
}

bool parseIntKey(const char* object_start, const char* object_end, const char* key,
                 int& out) {
  const char* key_pos = findBounded(object_start, object_end, key);
  if (key_pos == nullptr) {
    return false;
  }
  const char* colon = findCharBounded(key_pos + std::strlen(key), object_end, ':');
  if (colon == nullptr) {
    return false;
  }
  const char* p = skipWs(colon + 1, object_end);
  if (p >= object_end) {
    return false;
  }
  char* num_end = nullptr;
  const long value = std::strtol(p, &num_end, 10);
  if (num_end == p || num_end > object_end) {
    return false;
  }
  out = static_cast<int>(value);
  return true;
}

bool parseStringKeyEquals(const char* object_start, const char* object_end,
                          const char* key, const char* expected) {
  const char* key_pos = findBounded(object_start, object_end, key);
  if (key_pos == nullptr) {
    return false;
  }
  const char* colon = findCharBounded(key_pos + std::strlen(key), object_end, ':');
  if (colon == nullptr) {
    return false;
  }
  const char* q1 = findCharBounded(colon + 1, object_end, '"');
  if (q1 == nullptr) {
    return false;
  }
  const char* q2 = findCharBounded(q1 + 1, object_end, '"');
  if (q2 == nullptr) {
    return false;
  }
  const size_t expected_len = std::strlen(expected);
  return static_cast<size_t>(q2 - (q1 + 1)) == expected_len &&
         std::memcmp(q1 + 1, expected, expected_len) == 0;
}

bool parseVec3Array(const char* object_start, const char* object_end, const char* key,
                    Vec3& out) {
  const char* key_pos = findBounded(object_start, object_end, key);
  if (key_pos == nullptr) {
    return false;
  }
  const char* p = findCharBounded(key_pos, object_end, '[');
  if (p == nullptr) {
    return false;
  }
  ++p;
  p = skipWs(p, object_end);
  const char* after = nullptr;
  if (!parseFloat(p, object_end, out.x, &after)) {
    return false;
  }
  p = skipWs(after, object_end);
  if (p < object_end && *p == ',') {
    ++p;
  }
  p = skipWs(p, object_end);
  if (!parseFloat(p, object_end, out.y, &after)) {
    return false;
  }
  p = skipWs(after, object_end);
  if (p < object_end && *p == ',') {
    ++p;
  }
  p = skipWs(p, object_end);
  if (!parseFloat(p, object_end, out.z, &after)) {
    return false;
  }
  return true;
}

bool parsePrimitiveCollisionInfo(const char* info_start, const char* info_end,
                                 ColliderComponent& out) {
  if (!parseStringKeyEquals(info_start, info_end, "\"type\"", "PRIMITIVE")) {
    return false;
  }
  int shape_code = -1;
  if (!parseIntKey(info_start, info_end, "\"shape\"", shape_code)) {
    return false;
  }

  ColliderComponent collider{};
  collider.body_kind = ColliderBodyKind::Static;
  collider.layer = 1u;
  collider.mask = 0xFFFFFFFFu;

  float radius = 0.5f;
  float height = 2.0f;
  Vec3 size(1.0f, 1.0f, 1.0f);
  (void)parseFloatKey(info_start, info_end, "\"radius\"", radius);
  (void)parseFloatKey(info_start, info_end, "\"height\"", height);
  (void)parseVec3Array(info_start, info_end, "\"size\"", size);

  switch (shape_code) {
    case 0:  // SphereShape3D
      collider.shape = ColliderShapeKind::Sphere;
      collider.sphere_radius = std::fabs(radius);
      break;
    case 1:  // BoxShape3D (Blender collision_info.size is Z-up [sx, sy, sz])
      collider.shape = ColliderShapeKind::Box;
      collider.box_half_extents =
          Vec3(std::fabs(size.x) * 0.5f, std::fabs(size.y) * 0.5f,
               std::fabs(size.z) * 0.5f);
      break;
    case 2:  // CapsuleShape3D
      collider.shape = ColliderShapeKind::Capsule;
      collider.capsule_radius = std::fabs(radius);
      collider.capsule_height = std::fabs(height);
      break;
    case 3:  // CylinderShape3D -> native vertical Cylinder collider
      collider.shape = ColliderShapeKind::Cylinder;
      collider.cylinder_radius = std::fabs(radius);
      collider.cylinder_height = std::fabs(height);
      break;
    default:
      return false;
  }

  sanitizeColliderComponent(collider);
  out = eastl::move(collider);
  return true;
}

}  // namespace

bool gltfNodeHasCollisionExtras(const cgltf_node* node) {
  if (node == nullptr || node->extras.data == nullptr || node->extras.data[0] == '\0') {
    return false;
  }
  return std::strstr(node->extras.data, "\"collision_info\"") != nullptr;
}

bool parseCollisionExtrasJson(const char* json, size_t length, ColliderComponent& out) {
  if (json == nullptr || length == 0) {
    return false;
  }
  const char* end = json + length;
  const char* info = findBounded(json, end, "\"collision_info\"");
  if (info == nullptr) {
    return false;
  }
  const char* info_open = findCharBounded(info + 16, end, '{');
  if (info_open == nullptr) {
    return false;
  }
  const char* info_end = nullptr;
  if (!findJsonObjectBounds(info_open, end, &info_end)) {
    return false;
  }

  if (parsePrimitiveCollisionInfo(info_open, info_end, out)) {
    return true;
  }

  const char* tris_key = findBounded(info_open, info_end, "\"triangles\"");
  if (tris_key == nullptr) {
    return false;
  }
  const char* array_start = findCharBounded(tris_key, info_end, '[');
  if (array_start == nullptr) {
    return false;
  }
  int depth = 0;
  const char* array_end = array_start;
  do {
    if (*array_end == '[') {
      ++depth;
    } else if (*array_end == ']') {
      --depth;
    }
    ++array_end;
  } while (array_end < info_end && depth > 0);
  if (depth != 0) {
    return false;
  }

  ColliderComponent collider{};
  collider.shape = ColliderShapeKind::TriangleMesh;
  collider.body_kind = ColliderBodyKind::Static;
  collider.layer = 1u;
  collider.mask = 0xFFFFFFFFu;

  const char* p = array_start + 1;
  while (p < array_end - 1) {
    p = skipWs(p, array_end);
    if (p >= array_end - 1 || *p == ']') {
      break;
    }
    if (*p != '{') {
      ++p;
      continue;
    }
    const char* obj_start = p;
    int obj_depth = 0;
    do {
      if (*p == '{') {
        ++obj_depth;
      } else if (*p == '}') {
        --obj_depth;
      }
      ++p;
    } while (p < array_end && obj_depth > 0);
    ColliderTriangle tri{};
    if (!parseVec3Array(obj_start, p, "\"v0\"", tri.v0) ||
        !parseVec3Array(obj_start, p, "\"v1\"", tri.v1) ||
        !parseVec3Array(obj_start, p, "\"v2\"", tri.v2)) {
      continue;
    }
    collider.triangles.push_back(tri);
  }

  if (collider.triangles.empty()) {
    return false;
  }
  sanitizeColliderComponent(collider);
  out = eastl::move(collider);
  return true;
}

bool extractColliderTrianglesFromPrimitive(const cgltf_primitive& primitive,
                                           eastl::vector<ColliderTriangle>& out_triangles) {
  if (primitive.type != cgltf_primitive_type_triangles) {
    return false;
  }
  const cgltf_accessor* position_accessor = nullptr;
  for (cgltf_size i = 0; i < primitive.attributes_count; ++i) {
    if (primitive.attributes[i].type == cgltf_attribute_type_position) {
      position_accessor = primitive.attributes[i].data;
      break;
    }
  }
  if (position_accessor == nullptr || position_accessor->count == 0) {
    return false;
  }

  eastl::vector<Vec3> positions(static_cast<size_t>(position_accessor->count));
  for (cgltf_size vertex_index = 0; vertex_index < position_accessor->count; ++vertex_index) {
    float position[3] = {0.0f, 0.0f, 0.0f};
    if (!cgltf_accessor_read_float(position_accessor, vertex_index, position, 3)) {
      return false;
    }
    positions[static_cast<size_t>(vertex_index)] =
        transformPointGltfToEngine(Vec3(position[0], position[1], position[2]));
  }

  eastl::vector<uint32_t> indices;
  if (primitive.indices != nullptr) {
    indices.resize(static_cast<size_t>(primitive.indices->count));
    for (cgltf_size index = 0; index < primitive.indices->count; ++index) {
      const cgltf_size value = cgltf_accessor_read_index(primitive.indices, index);
      if (value > std::numeric_limits<uint32_t>::max() ||
          value >= positions.size()) {
        return false;
      }
      indices[static_cast<size_t>(index)] = static_cast<uint32_t>(value);
    }
  } else {
    indices.resize(positions.size());
    for (size_t index = 0; index < positions.size(); ++index) {
      indices[index] = static_cast<uint32_t>(index);
    }
  }

  if (indices.size() < 3 || (indices.size() % 3u) != 0u) {
    return false;
  }

  const size_t before = out_triangles.size();
  out_triangles.reserve(before + indices.size() / 3u);
  for (size_t i = 0; i + 2 < indices.size(); i += 3) {
    ColliderTriangle tri{};
    tri.v0 = positions[indices[i]];
    tri.v1 = positions[indices[i + 1]];
    tri.v2 = positions[indices[i + 2]];
    out_triangles.push_back(tri);
  }
  return out_triangles.size() > before;
}

bool buildStaticTrimeshColliderFromMesh(const cgltf_mesh* mesh, ColliderComponent& out) {
  if (mesh == nullptr || mesh->primitives_count == 0) {
    return false;
  }
  ColliderComponent collider{};
  collider.shape = ColliderShapeKind::TriangleMesh;
  collider.body_kind = ColliderBodyKind::Static;
  collider.layer = 1u;
  collider.mask = 0xFFFFFFFFu;
  for (cgltf_size prim_index = 0; prim_index < mesh->primitives_count; ++prim_index) {
    extractColliderTrianglesFromPrimitive(mesh->primitives[prim_index], collider.triangles);
  }
  if (collider.triangles.empty()) {
    return false;
  }
  sanitizeColliderComponent(collider);
  out = eastl::move(collider);
  return true;
}

bool buildColliderFromGltfNode(const cgltf_node* node, ColliderComponent& out) {
  if (node == nullptr) {
    return false;
  }
  if (node->extras.data != nullptr && node->extras.data[0] != '\0') {
    if (parseCollisionExtrasJson(node->extras.data, std::strlen(node->extras.data),
                                 out)) {
      return true;
    }
  }
  if (node->mesh != nullptr) {
    return buildStaticTrimeshColliderFromMesh(node->mesh, out);
  }
  return false;
}

}  // namespace Blunder
