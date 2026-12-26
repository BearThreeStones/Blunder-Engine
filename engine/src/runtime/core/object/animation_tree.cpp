#include "runtime/core/object/animation_tree.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>

#include "runtime/core/debug/physics_frame_trace.h"
#include "runtime/core/object/animation_method_dispatch.h"
#include "runtime/core/object/animation_pipeline.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_sampler.h"
#include "runtime/core/object/skeleton.h"

namespace Blunder {

namespace {

struct ModifierDeltaGuard {
  float& slot;
  ModifierDeltaGuard(float& slot_in, float value) : slot(slot_in) {
    slot = value;
  }
  ~ModifierDeltaGuard() { slot = 0.0f; }
};

struct BlendSpaceNeighbor {
  const BlendSpace1DPoint* left{nullptr};
  const BlendSpace1DPoint* right{nullptr};
  float blend_weight{0.0f};
};

BlendSpaceNeighbor findBlendSpaceNeighbors(
    const eastl::vector<BlendSpace1DPoint>& points, float scalar) {
  BlendSpaceNeighbor result;
  if (points.empty()) {
    return result;
  }

  const BlendSpace1DPoint* left = nullptr;
  const BlendSpace1DPoint* right = nullptr;
  float left_scalar = -FLT_MAX;
  float right_scalar = FLT_MAX;

  for (const BlendSpace1DPoint& point : points) {
    if (point.scalar <= scalar && point.scalar >= left_scalar) {
      left = &point;
      left_scalar = point.scalar;
    }
    if (point.scalar >= scalar && point.scalar <= right_scalar) {
      right = &point;
      right_scalar = point.scalar;
    }
  }

  if (left == nullptr) {
    left = right = &points[0];
    for (const BlendSpace1DPoint& point : points) {
      if (point.scalar < left->scalar) {
        left = right = &point;
      }
    }
    result.left = left;
    result.right = right;
    result.blend_weight = 0.0f;
    return result;
  }
  if (right == nullptr) {
    left = right = &points[0];
    for (const BlendSpace1DPoint& point : points) {
      if (point.scalar > left->scalar) {
        left = right = &point;
      }
    }
    result.left = left;
    result.right = right;
    result.blend_weight = 0.0f;
    return result;
  }

  result.left = left;
  result.right = right;
  if (left == right) {
    result.blend_weight = 0.0f;
  } else {
    const float span = right->scalar - left->scalar;
    result.blend_weight =
        span > 0.0f ? (scalar - left->scalar) / span : 0.0f;
  }
  return result;
}

struct BlendSpace2DTriangle {
  int i0{0};
  int i1{0};
  int i2{0};
};

struct BlendSpace2DBlend {
  int i0{0};
  int i1{0};
  int i2{0};
  float w0{1.0f};
  float w1{0.0f};
  float w2{0.0f};
  int point_count{1};
};

float orient2d(float ax, float ay, float bx, float by, float cx, float cy) {
  return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

bool barycentricWeights(float px, float py, float ax, float ay, float bx,
                        float by, float cx, float cy, float& w0, float& w1,
                        float& w2) {
  const float area = orient2d(ax, ay, bx, by, cx, cy);
  if (std::fabs(area) <= 1.0e-8f) {
    return false;
  }
  w0 = orient2d(px, py, bx, by, cx, cy) / area;
  w1 = orient2d(ax, ay, px, py, cx, cy) / area;
  w2 = orient2d(ax, ay, bx, by, px, py) / area;
  constexpr float kEps = -1.0e-4f;
  return w0 >= kEps && w1 >= kEps && w2 >= kEps;
}

bool inCircumcircle(float px, float py, float ax, float ay, float bx, float by,
                    float cx, float cy) {
  const float adx = ax - px;
  const float ady = ay - py;
  const float bdx = bx - px;
  const float bdy = by - py;
  const float cdx = cx - px;
  const float cdy = cy - py;

  const float abdet = adx * bdy - bdx * ady;
  const float bcdet = bdx * cdy - cdx * bdy;
  const float cadet = cdx * ady - adx * cdy;
  const float alift = adx * adx + ady * ady;
  const float blift = bdx * bdx + bdy * bdy;
  const float clift = cdx * cdx + cdy * cdy;

  const float det = alift * bcdet + blift * cadet + clift * abdet;
  const float orient = orient2d(ax, ay, bx, by, cx, cy);
  return orient * det > 0.0f;
}

eastl::vector<BlendSpace2DTriangle> buildDelaunayTriangles(
    const eastl::vector<BlendSpace2DPoint>& points) {
  eastl::vector<BlendSpace2DTriangle> triangles;
  if (points.size() < 3) {
    return triangles;
  }

  float min_x = points[0].x;
  float max_x = points[0].x;
  float min_y = points[0].y;
  float max_y = points[0].y;
  for (const BlendSpace2DPoint& point : points) {
    min_x = std::min(min_x, point.x);
    max_x = std::max(max_x, point.x);
    min_y = std::min(min_y, point.y);
    max_y = std::max(max_y, point.y);
  }

  const float dx = std::max(max_x - min_x, 1.0f);
  const float dy = std::max(max_y - min_y, 1.0f);
  const float delta = std::max(dx, dy) * 10.0f;
  const float mid_x = 0.5f * (min_x + max_x);
  const float mid_y = 0.5f * (min_y + max_y);

  eastl::vector<BlendSpace2DPoint> verts = points;
  const int s0 = static_cast<int>(verts.size());
  verts.push_back({eastl::string(), mid_x - 2.0f * delta, mid_y - delta});
  verts.push_back({eastl::string(), mid_x + 2.0f * delta, mid_y - delta});
  verts.push_back({eastl::string(), mid_x, mid_y + 2.0f * delta});
  triangles.push_back({s0, s0 + 1, s0 + 2});

  for (int pi = 0; pi < static_cast<int>(points.size()); ++pi) {
    const float px = points[static_cast<size_t>(pi)].x;
    const float py = points[static_cast<size_t>(pi)].y;

    eastl::vector<BlendSpace2DTriangle> bad;
    for (const BlendSpace2DTriangle& tri : triangles) {
      if (inCircumcircle(px, py, verts[static_cast<size_t>(tri.i0)].x,
                         verts[static_cast<size_t>(tri.i0)].y,
                         verts[static_cast<size_t>(tri.i1)].x,
                         verts[static_cast<size_t>(tri.i1)].y,
                         verts[static_cast<size_t>(tri.i2)].x,
                         verts[static_cast<size_t>(tri.i2)].y)) {
        bad.push_back(tri);
      }
    }

    struct Edge {
      int a;
      int b;
    };
    eastl::vector<Edge> polygon;
    auto pushUniqueEdge = [&polygon](int a, int b) {
      for (size_t i = 0; i < polygon.size(); ++i) {
        if ((polygon[i].a == a && polygon[i].b == b) ||
            (polygon[i].a == b && polygon[i].b == a)) {
          polygon.erase(polygon.begin() + static_cast<ptrdiff_t>(i));
          return;
        }
      }
      polygon.push_back({a, b});
    };

    for (const BlendSpace2DTriangle& tri : bad) {
      pushUniqueEdge(tri.i0, tri.i1);
      pushUniqueEdge(tri.i1, tri.i2);
      pushUniqueEdge(tri.i2, tri.i0);
    }

    eastl::vector<BlendSpace2DTriangle> next;
    next.reserve(triangles.size());
    for (const BlendSpace2DTriangle& tri : triangles) {
      bool is_bad = false;
      for (const BlendSpace2DTriangle& bad_tri : bad) {
        if (tri.i0 == bad_tri.i0 && tri.i1 == bad_tri.i1 &&
            tri.i2 == bad_tri.i2) {
          is_bad = true;
          break;
        }
      }
      if (!is_bad) {
        next.push_back(tri);
      }
    }
    for (const Edge& edge : polygon) {
      next.push_back({edge.a, edge.b, pi});
    }
    triangles.swap(next);
  }

  eastl::vector<BlendSpace2DTriangle> filtered;
  for (const BlendSpace2DTriangle& tri : triangles) {
    if (tri.i0 >= s0 || tri.i1 >= s0 || tri.i2 >= s0) {
      continue;
    }
    if (std::fabs(orient2d(points[static_cast<size_t>(tri.i0)].x,
                           points[static_cast<size_t>(tri.i0)].y,
                           points[static_cast<size_t>(tri.i1)].x,
                           points[static_cast<size_t>(tri.i1)].y,
                           points[static_cast<size_t>(tri.i2)].x,
                           points[static_cast<size_t>(tri.i2)].y)) <=
        1.0e-8f) {
      continue;
    }
    filtered.push_back(tri);
  }
  return filtered;
}

BlendSpace2DBlend resolveBlendSpace2D(const eastl::vector<BlendSpace2DPoint>& points,
                                      float x, float y) {
  BlendSpace2DBlend result;
  if (points.empty()) {
    result.point_count = 0;
    return result;
  }
  if (points.size() == 1) {
    result.i0 = 0;
    result.w0 = 1.0f;
    result.point_count = 1;
    return result;
  }
  if (points.size() == 2) {
    const float ax = points[0].x;
    const float ay = points[0].y;
    const float bx = points[1].x;
    const float by = points[1].y;
    const float abx = bx - ax;
    const float aby = by - ay;
    const float denom = abx * abx + aby * aby;
    float t = 0.0f;
    if (denom > 1.0e-8f) {
      t = ((x - ax) * abx + (y - ay) * aby) / denom;
      if (t < 0.0f) {
        t = 0.0f;
      } else if (t > 1.0f) {
        t = 1.0f;
      }
    }
    result.i0 = 0;
    result.i1 = 1;
    result.w0 = 1.0f - t;
    result.w1 = t;
    result.point_count = 2;
    return result;
  }

  const eastl::vector<BlendSpace2DTriangle> triangles =
      buildDelaunayTriangles(points);
  for (const BlendSpace2DTriangle& tri : triangles) {
    float w0 = 0.0f;
    float w1 = 0.0f;
    float w2 = 0.0f;
    if (barycentricWeights(x, y, points[static_cast<size_t>(tri.i0)].x,
                           points[static_cast<size_t>(tri.i0)].y,
                           points[static_cast<size_t>(tri.i1)].x,
                           points[static_cast<size_t>(tri.i1)].y,
                           points[static_cast<size_t>(tri.i2)].x,
                           points[static_cast<size_t>(tri.i2)].y, w0, w1,
                           w2)) {
      result.i0 = tri.i0;
      result.i1 = tri.i1;
      result.i2 = tri.i2;
      result.w0 = w0;
      result.w1 = w1;
      result.w2 = w2;
      result.point_count = 3;
      return result;
    }
  }

  // Outside triangulation: nearest authored point (stable tie-break by index).
  int nearest = 0;
  float best_dist2 = FLT_MAX;
  for (int i = 0; i < static_cast<int>(points.size()); ++i) {
    const float dx = points[static_cast<size_t>(i)].x - x;
    const float dy = points[static_cast<size_t>(i)].y - y;
    const float dist2 = dx * dx + dy * dy;
    if (dist2 < best_dist2) {
      best_dist2 = dist2;
      nearest = i;
    }
  }
  result.i0 = nearest;
  result.w0 = 1.0f;
  result.point_count = 1;
  return result;
}

int dominantBlendSpace2DIndex(const BlendSpace2DBlend& blend) {
  if (blend.point_count <= 1) {
    return blend.i0;
  }
  if (blend.point_count == 2) {
    return blend.w1 > blend.w0 ? blend.i1 : blend.i0;
  }

  struct Candidate {
    int index;
    float weight;
  };
  Candidate c[3] = {{blend.i0, blend.w0}, {blend.i1, blend.w1}, {blend.i2, blend.w2}};
  Candidate best = c[0];
  for (int i = 1; i < 3; ++i) {
    if (c[i].weight > best.weight + 1.0e-5f ||
        (std::fabs(c[i].weight - best.weight) <= 1.0e-5f &&
         c[i].index < best.index)) {
      best = c[i];
    }
  }
  return best.index;
}

}  // namespace

void AnimationTree::bindAnimationPlayer(AnimationPlayer* player) {
  if (m_animation_player != nullptr) {
    m_animation_player->bindAnimationTree(nullptr);
  }
  m_animation_player = player;
  if (m_animation_player != nullptr) {
    m_animation_player->bindAnimationTree(this);
  }
  syncPlayerSamplingBlock();
}

void AnimationTree::bindSamplingSkeleton(Skeleton* skeleton) {
  m_sampling_skeleton = skeleton;
}

void AnimationTree::bindSkeletonModifierChain(SkeletonModifierChainFn fn,
                                              void* userdata) {
  m_skeleton_modifier_chain_fn = fn;
  m_skeleton_modifier_chain_userdata = userdata;
}

bool AnimationTree::setActive(bool active) {
  m_active = active;
  syncPlayerSamplingBlock();
  if (m_active) {
    refreshBoundSkeleton();
  } else if (m_animation_player != nullptr) {
    m_animation_player->resampleBoundSkeleton();
  }
  return true;
}

bool AnimationTree::setSampleClipName(const eastl::string& name) {
  if (name.empty()) {
    m_sample_clip_name.clear();
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(name, guid)) {
    return false;
  }
  m_sample_clip_name = name;
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

bool AnimationTree::setAdd2ClipName(const eastl::string& name) {
  if (name.empty()) {
    m_add2_clip_name.clear();
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(name, guid)) {
    return false;
  }
  m_add2_clip_name = name;
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

void AnimationTree::setAdd2Weight(float weight) {
  if (m_add2_weight == weight) {
    return;
  }
  m_add2_weight = weight;
  if (m_active) {
    refreshBoundSkeleton();
  }
}

namespace {

const eastl::string& emptyString() {
  static const eastl::string k_empty;
  return k_empty;
}

float clampUnit(float value) {
  if (!std::isfinite(value) || value <= 0.0f) {
    return 0.0f;
  }
  if (value >= 1.0f) {
    return 1.0f;
  }
  return value;
}

eastl::vector<eastl::string> sortedBoneNames(
    const eastl::hash_set<eastl::string>& bones) {
  eastl::vector<eastl::string> names;
  names.reserve(bones.size());
  for (const eastl::string& bone : bones) {
    names.push_back(bone);
  }
  std::sort(names.begin(), names.end());
  return names;
}

}  // namespace

void AnimationTree::setAdd2BoneFilterEnabled(bool enabled) {
  m_add2_bone_filter_enabled = enabled;
  if (m_active) {
    refreshBoundSkeleton();
  }
}

bool AnimationTree::addAdd2BoneFilterBone(const eastl::string& bone) {
  if (bone.empty()) {
    return false;
  }
  m_add2_bone_filter.insert(bone);
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

bool AnimationTree::removeAdd2BoneFilterBone(const eastl::string& bone) {
  const size_t erased = m_add2_bone_filter.erase(bone);
  if (erased > 0 && m_active) {
    refreshBoundSkeleton();
  }
  return erased > 0;
}

void AnimationTree::clearAdd2BoneFilter() {
  if (m_add2_bone_filter.empty()) {
    return;
  }
  m_add2_bone_filter.clear();
  if (m_active) {
    refreshBoundSkeleton();
  }
}

bool AnimationTree::add2BoneFilterContains(const eastl::string& bone) const {
  return m_add2_bone_filter.find(bone) != m_add2_bone_filter.end();
}

bool AnimationTree::addBlendSpacePoint(const eastl::string& node_name,
                                     const eastl::string& clip_name,
                                     float scalar) {
  if (node_name.empty() || clip_name.empty()) {
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(clip_name, guid)) {
    return false;
  }
  m_blend_spaces[node_name].push_back({clip_name, scalar});
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

void AnimationTree::clearBlendSpacePoints(const eastl::string& node_name) {
  m_blend_spaces.erase(node_name);
  if (m_active) {
    refreshBoundSkeleton();
  }
}

void AnimationTree::setBlendSpaceScalar(const eastl::string& node_name,
                                        float scalar) {
  const auto it = m_blend_space_scalars.find(node_name);
  if (it != m_blend_space_scalars.end()) {
    if (it->second == scalar) {
      return;
    }
    it->second = scalar;
  } else {
    m_blend_space_scalars[node_name] = scalar;
  }
  if (m_active) {
    refreshBoundSkeleton();
  }
}

float AnimationTree::getBlendSpaceScalar(
    const eastl::string& node_name) const {
  const auto it = m_blend_space_scalars.find(node_name);
  if (it == m_blend_space_scalars.end()) {
    return 0.0f;
  }
  return it->second;
}

bool AnimationTree::setBaseBlendSpaceNode(const eastl::string& node_name) {
  if (node_name.empty()) {
    m_base_blend_space_node.clear();
    return false;
  }
  const auto it = m_blend_spaces.find(node_name);
  if (it == m_blend_spaces.end() || it->second.empty()) {
    return false;
  }
  m_base_blend_space_node = node_name;
  m_base_blend_space_2d_node.clear();
  m_base_blend2_node.clear();
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

bool AnimationTree::addBlendSpace2DPoint(const eastl::string& node_name,
                                         const eastl::string& clip_name,
                                         float x, float y) {
  if (node_name.empty() || clip_name.empty()) {
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(clip_name, guid)) {
    return false;
  }
  m_blend_spaces_2d[node_name].push_back({clip_name, x, y});
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

void AnimationTree::clearBlendSpace2DPoints(const eastl::string& node_name) {
  m_blend_spaces_2d.erase(node_name);
  if (m_active) {
    refreshBoundSkeleton();
  }
}

void AnimationTree::setBlendSpace2DParam(const eastl::string& node_name, float x,
                                         float y) {
  const auto it = m_blend_space_2d_params.find(node_name);
  if (it != m_blend_space_2d_params.end()) {
    if (it->second.x == x && it->second.y == y) {
      return;
    }
    it->second = {x, y};
  } else {
    m_blend_space_2d_params[node_name] = {x, y};
  }
  if (m_active) {
    refreshBoundSkeleton();
  }
}

BlendSpace2DParam AnimationTree::getBlendSpace2DParam(
    const eastl::string& node_name) const {
  const auto it = m_blend_space_2d_params.find(node_name);
  if (it == m_blend_space_2d_params.end()) {
    return {};
  }
  return it->second;
}

bool AnimationTree::setBaseBlendSpace2DNode(const eastl::string& node_name) {
  if (node_name.empty()) {
    m_base_blend_space_2d_node.clear();
    return false;
  }
  const auto it = m_blend_spaces_2d.find(node_name);
  if (it == m_blend_spaces_2d.end() || it->second.empty()) {
    return false;
  }
  m_base_blend_space_2d_node = node_name;
  m_base_blend_space_node.clear();
  m_base_blend2_node.clear();
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

bool AnimationTree::setBlend2Clips(const eastl::string& node_name,
                                   const eastl::string& clip_a,
                                   const eastl::string& clip_b) {
  if (node_name.empty() || clip_a.empty() || clip_b.empty()) {
    return false;
  }
  eastl::string guid_a;
  eastl::string guid_b;
  if (!resolveClipGuid(clip_a, guid_a) || !resolveClipGuid(clip_b, guid_b)) {
    return false;
  }
  Blend2Node& node = m_blend2_nodes[node_name];
  node.clip_a = clip_a;
  node.clip_b = clip_b;
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

void AnimationTree::setBlend2Amount(const eastl::string& node_name,
                                    float amount) {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return;
  }
  const float clamped = clampUnit(amount);
  if (it->second.amount == clamped) {
    return;
  }
  it->second.amount = clamped;
  if (m_active) {
    refreshBoundSkeleton();
  }
}

float AnimationTree::getBlend2Amount(const eastl::string& node_name) const {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return 0.0f;
  }
  return it->second.amount;
}

const eastl::string& AnimationTree::getBlend2ClipA(
    const eastl::string& node_name) const {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return emptyString();
  }
  return it->second.clip_a;
}

const eastl::string& AnimationTree::getBlend2ClipB(
    const eastl::string& node_name) const {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return emptyString();
  }
  return it->second.clip_b;
}

bool AnimationTree::setBaseBlend2Node(const eastl::string& node_name) {
  if (node_name.empty()) {
    m_base_blend2_node.clear();
    return false;
  }
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end() || it->second.clip_a.empty() ||
      it->second.clip_b.empty()) {
    return false;
  }
  m_base_blend2_node = node_name;
  m_base_blend_space_node.clear();
  m_base_blend_space_2d_node.clear();
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

void AnimationTree::setBlend2BoneFilterEnabled(const eastl::string& node_name,
                                               bool enabled) {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return;
  }
  it->second.bone_filter_enabled = enabled;
  if (m_active) {
    refreshBoundSkeleton();
  }
}

bool AnimationTree::getBlend2BoneFilterEnabled(
    const eastl::string& node_name) const {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return false;
  }
  return it->second.bone_filter_enabled;
}

bool AnimationTree::addBlend2BoneFilterBone(const eastl::string& node_name,
                                            const eastl::string& bone) {
  if (bone.empty()) {
    return false;
  }
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return false;
  }
  it->second.bone_filter.insert(bone);
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

bool AnimationTree::removeBlend2BoneFilterBone(const eastl::string& node_name,
                                               const eastl::string& bone) {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return false;
  }
  const size_t erased = it->second.bone_filter.erase(bone);
  if (erased > 0 && m_active) {
    refreshBoundSkeleton();
  }
  return erased > 0;
}

void AnimationTree::clearBlend2BoneFilter(const eastl::string& node_name) {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end() || it->second.bone_filter.empty()) {
    return;
  }
  it->second.bone_filter.clear();
  if (m_active) {
    refreshBoundSkeleton();
  }
}

bool AnimationTree::blend2BoneFilterContains(const eastl::string& node_name,
                                             const eastl::string& bone) const {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return false;
  }
  return it->second.bone_filter.find(bone) != it->second.bone_filter.end();
}

void AnimationTree::setTimeSeekRequest(float seconds) {
  if (!(seconds >= 0.0f)) {
    m_time_seek_request = -1.0f;
    return;
  }
  m_time_seek_request = seconds;
}

bool AnimationTree::consumeTimeSeek() {
  if (!(m_time_seek_request >= 0.0f)) {
    return false;
  }
  const float prev = getDominantBasePlaybackPosition();
  const float seek_to = m_time_seek_request;
  m_time_seek_request = -1.0f;
  if (m_oneshot_active) {
    m_oneshot_time = seek_to;
  } else if (m_clip_play_active) {
    m_clip_play_time = seek_to;
  } else {
    m_sample_time = seek_to;
  }
  if (m_time_seek_explicit_elapse) {
    dispatchDominantMethodKeysCrossed(prev, seek_to);
  }
  resetMethodDispatchClock(seek_to);
  return true;
}

bool AnimationTree::setStateClip(const eastl::string& state_name,
                               const eastl::string& clip_name) {
  if (state_name.empty() || clip_name.empty()) {
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(clip_name, guid)) {
    return false;
  }
  AnimationStateDefinition state;
  state.kind = AnimationStatePlaybackKind::Clip;
  state.clip_name = clip_name;
  m_states[state_name] = state;
  return true;
}

bool AnimationTree::setStateBlendSpace(const eastl::string& state_name,
                                       const eastl::string& blend_space_node) {
  if (state_name.empty() || blend_space_node.empty()) {
    return false;
  }
  const auto it = m_blend_spaces.find(blend_space_node);
  if (it == m_blend_spaces.end() || it->second.empty()) {
    return false;
  }
  AnimationStateDefinition state;
  state.kind = AnimationStatePlaybackKind::BlendSpace1D;
  state.blend_space_node = blend_space_node;
  m_states[state_name] = state;
  return true;
}

bool AnimationTree::setStateBlendSpace2D(const eastl::string& state_name,
                                         const eastl::string& blend_space_node) {
  if (state_name.empty() || blend_space_node.empty()) {
    return false;
  }
  const auto it = m_blend_spaces_2d.find(blend_space_node);
  if (it == m_blend_spaces_2d.end() || it->second.empty()) {
    return false;
  }
  AnimationStateDefinition state;
  state.kind = AnimationStatePlaybackKind::BlendSpace2D;
  state.blend_space_node = blend_space_node;
  m_states[state_name] = state;
  return true;
}

bool AnimationTree::setStateBlend2(const eastl::string& state_name,
                                   const eastl::string& blend2_node) {
  if (state_name.empty() || blend2_node.empty()) {
    return false;
  }
  const auto it = m_blend2_nodes.find(blend2_node);
  if (it == m_blend2_nodes.end() || it->second.clip_a.empty() ||
      it->second.clip_b.empty()) {
    return false;
  }
  AnimationStateDefinition state;
  state.kind = AnimationStatePlaybackKind::Blend2;
  state.blend_space_node = blend2_node;
  m_states[state_name] = state;
  return true;
}

bool AnimationTree::applyStatePlayback(const AnimationStateDefinition& state) {
  if (state.kind == AnimationStatePlaybackKind::BlendSpace1D) {
    m_base_blend_space_node = state.blend_space_node;
    m_base_blend_space_2d_node.clear();
    m_base_blend2_node.clear();
    m_sample_clip_name.clear();
    return true;
  }
  if (state.kind == AnimationStatePlaybackKind::BlendSpace2D) {
    m_base_blend_space_2d_node = state.blend_space_node;
    m_base_blend_space_node.clear();
    m_base_blend2_node.clear();
    m_sample_clip_name.clear();
    return true;
  }
  if (state.kind == AnimationStatePlaybackKind::Blend2) {
    m_base_blend2_node = state.blend_space_node;
    m_base_blend_space_node.clear();
    m_base_blend_space_2d_node.clear();
    m_sample_clip_name.clear();
    return true;
  }
  m_base_blend_space_node.clear();
  m_base_blend_space_2d_node.clear();
  m_base_blend2_node.clear();
  m_sample_clip_name = state.clip_name;
  return true;
}

namespace {

struct BlendSpaceNeighborIndexed {
  int left_index{-1};
  int right_index{-1};
  const BlendSpace1DPoint* left{nullptr};
  const BlendSpace1DPoint* right{nullptr};
  float blend_weight{0.0f};
};

BlendSpaceNeighborIndexed findBlendSpaceNeighborsIndexed(
    const eastl::vector<BlendSpace1DPoint>& points, float scalar) {
  BlendSpaceNeighborIndexed result;
  if (points.empty()) {
    return result;
  }

  int left_idx = -1;
  int right_idx = -1;
  float left_scalar = -FLT_MAX;
  float right_scalar = FLT_MAX;

  for (int i = 0; i < static_cast<int>(points.size()); ++i) {
    const BlendSpace1DPoint& point = points[static_cast<size_t>(i)];
    if (point.scalar <= scalar && point.scalar >= left_scalar) {
      left_idx = i;
      left_scalar = point.scalar;
    }
    if (point.scalar >= scalar && point.scalar <= right_scalar) {
      right_idx = i;
      right_scalar = point.scalar;
    }
  }

  if (left_idx < 0) {
    left_idx = 0;
    for (int i = 1; i < static_cast<int>(points.size()); ++i) {
      if (points[static_cast<size_t>(i)].scalar <
          points[static_cast<size_t>(left_idx)].scalar) {
        left_idx = i;
      }
    }
    right_idx = left_idx;
    result.left_index = left_idx;
    result.right_index = right_idx;
    result.left = &points[static_cast<size_t>(left_idx)];
    result.right = result.left;
    result.blend_weight = 0.0f;
    return result;
  }
  if (right_idx < 0) {
    left_idx = 0;
    for (int i = 1; i < static_cast<int>(points.size()); ++i) {
      if (points[static_cast<size_t>(i)].scalar >
          points[static_cast<size_t>(left_idx)].scalar) {
        left_idx = i;
      }
    }
    right_idx = left_idx;
    result.left_index = left_idx;
    result.right_index = right_idx;
    result.left = &points[static_cast<size_t>(left_idx)];
    result.right = result.left;
    result.blend_weight = 0.0f;
    return result;
  }

  result.left_index = left_idx;
  result.right_index = right_idx;
  result.left = &points[static_cast<size_t>(left_idx)];
  result.right = &points[static_cast<size_t>(right_idx)];
  if (left_idx == right_idx) {
    result.blend_weight = 0.0f;
  } else {
    const float span = result.right->scalar - result.left->scalar;
    result.blend_weight =
        span > 0.0f ? (scalar - result.left->scalar) / span : 0.0f;
  }
  return result;
}

TransitionConditionSource parseConditionSource(const eastl::string& value) {
  if (value == "blendSpace1DScalar") {
    return TransitionConditionSource::BlendSpace1DScalar;
  }
  if (value == "blendSpace2DX") {
    return TransitionConditionSource::BlendSpace2DX;
  }
  if (value == "blendSpace2DY") {
    return TransitionConditionSource::BlendSpace2DY;
  }
  if (value == "add2Weight") {
    return TransitionConditionSource::Add2Weight;
  }
  return TransitionConditionSource::TreeParam;
}

const char* formatConditionSource(TransitionConditionSource source) {
  switch (source) {
    case TransitionConditionSource::BlendSpace1DScalar:
      return "blendSpace1DScalar";
    case TransitionConditionSource::BlendSpace2DX:
      return "blendSpace2DX";
    case TransitionConditionSource::BlendSpace2DY:
      return "blendSpace2DY";
    case TransitionConditionSource::Add2Weight:
      return "add2Weight";
    case TransitionConditionSource::TreeParam:
    default:
      return "treeParam";
  }
}

TransitionCompareOp parseCompareOp(const eastl::string& value) {
  if (value == "ne") {
    return TransitionCompareOp::Ne;
  }
  if (value == "lt") {
    return TransitionCompareOp::Lt;
  }
  if (value == "le") {
    return TransitionCompareOp::Le;
  }
  if (value == "gt") {
    return TransitionCompareOp::Gt;
  }
  if (value == "ge") {
    return TransitionCompareOp::Ge;
  }
  return TransitionCompareOp::Eq;
}

const char* formatCompareOp(TransitionCompareOp op) {
  switch (op) {
    case TransitionCompareOp::Ne:
      return "ne";
    case TransitionCompareOp::Lt:
      return "lt";
    case TransitionCompareOp::Le:
      return "le";
    case TransitionCompareOp::Gt:
      return "gt";
    case TransitionCompareOp::Ge:
      return "ge";
    case TransitionCompareOp::Eq:
    default:
      return "eq";
  }
}

bool evalCompareFloat(float lhs, TransitionCompareOp op, float rhs) {
  switch (op) {
    case TransitionCompareOp::Eq:
      return lhs == rhs;
    case TransitionCompareOp::Ne:
      return lhs != rhs;
    case TransitionCompareOp::Lt:
      return lhs < rhs;
    case TransitionCompareOp::Le:
      return lhs <= rhs;
    case TransitionCompareOp::Gt:
      return lhs > rhs;
    case TransitionCompareOp::Ge:
      return lhs >= rhs;
  }
  return false;
}

bool evalCompareInt(int lhs, TransitionCompareOp op, int rhs) {
  switch (op) {
    case TransitionCompareOp::Eq:
      return lhs == rhs;
    case TransitionCompareOp::Ne:
      return lhs != rhs;
    case TransitionCompareOp::Lt:
      return lhs < rhs;
    case TransitionCompareOp::Le:
      return lhs <= rhs;
    case TransitionCompareOp::Gt:
      return lhs > rhs;
    case TransitionCompareOp::Ge:
      return lhs >= rhs;
  }
  return false;
}

}  // namespace

void AnimationTree::clearCrossfade() {
  m_crossfade.active = false;
  m_crossfade.from_state_name.clear();
  m_crossfade.from_state_def = AnimationStateDefinition{};
  m_crossfade.from_sample_time = 0.0f;
  m_crossfade.use_captured_pose = false;
  m_crossfade.captured_from_pose.clear();
  m_crossfade.to_state_name.clear();
  m_crossfade.duration = 0.0f;
  m_crossfade.elapsed = 0.0f;
}

float AnimationTree::getCrossfadeProgress() const {
  if (!m_crossfade.active || !std::isfinite(m_crossfade.duration) ||
      m_crossfade.duration <= 0.0f) {
    return 0.0f;
  }
  return clampUnit(m_crossfade.elapsed / m_crossfade.duration);
}

bool AnimationTree::getStateDefinition(const eastl::string& state_name,
                                       AnimationStateDefinition& out_def) const {
  const auto it = m_states.find(state_name);
  if (it == m_states.end()) {
    return false;
  }
  out_def = it->second;
  return true;
}

bool AnimationTree::beginStateTransition(const eastl::string& state_name,
                                         float fade_duration,
                                         bool reset_target_time) {
  const auto target_it = m_states.find(state_name);
  if (target_it == m_states.end()) {
    return false;
  }

  if (!std::isfinite(fade_duration) || fade_duration <= 0.0f ||
      m_current_state_name.empty()) {
    clearCrossfade();
    if (!applyStatePlayback(target_it->second)) {
      return false;
    }
    m_clip_play_active = false;
    m_clip_play_clip_name.clear();
    m_clip_play_time = 0.0f;
    m_current_state_name = state_name;
    if (reset_target_time) {
      m_sample_time = 0.0f;
      resetMethodDispatchClock(0.0f);
    }
    m_loop_end_crossed_this_step = false;
    if (m_active) {
      refreshBoundSkeleton();
    }
    return true;
  }

  StateCrossfade next_cf;
  next_cf.active = true;
  next_cf.from_state_name = m_current_state_name;
  next_cf.to_state_name = state_name;
  next_cf.duration = fade_duration;
  next_cf.elapsed = 0.0f;

  if (m_crossfade.active) {
    eastl::vector<BoneTransform> snapshot;
    if (m_sampling_skeleton != nullptr) {
      sampleStateMachineBaseOntoSkeleton(*m_sampling_skeleton);
      captureSkeletonPoseLocal(*m_sampling_skeleton, snapshot);
    }
    if (!snapshot.empty()) {
      next_cf.use_captured_pose = true;
      next_cf.captured_from_pose = eastl::move(snapshot);
    } else {
      next_cf.use_captured_pose = false;
      const auto cur_it = m_states.find(m_current_state_name);
      if (cur_it != m_states.end()) {
        next_cf.from_state_def = cur_it->second;
      }
      next_cf.from_sample_time = m_sample_time;
    }
  } else {
    next_cf.use_captured_pose = false;
    const auto cur_it = m_states.find(m_current_state_name);
    if (cur_it != m_states.end()) {
      next_cf.from_state_def = cur_it->second;
    }
    next_cf.from_sample_time = m_sample_time;
  }

  if (!applyStatePlayback(target_it->second)) {
    return false;
  }
  m_crossfade = eastl::move(next_cf);
  m_clip_play_active = false;
  m_clip_play_clip_name.clear();
  m_clip_play_time = 0.0f;
  m_current_state_name = state_name;
  m_sample_time = 0.0f;
  resetMethodDispatchClock(0.0f);
  m_loop_end_crossed_this_step = false;
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

bool AnimationTree::travel(const eastl::string& state_name) {
  return beginStateTransition(state_name, 0.0f, false);
}

bool AnimationTree::travel(const eastl::string& state_name,
                           float fade_duration) {
  return beginStateTransition(state_name, fade_duration, true);
}

bool AnimationTree::start(const eastl::string& state_name) {
  clearCrossfade();
  return beginStateTransition(state_name, 0.0f, true);
}

bool AnimationTree::setStartState(const eastl::string& state_name) {
  if (state_name.empty()) {
    m_start_state_name.clear();
    return true;
  }
  if (m_states.find(state_name) == m_states.end()) {
    return false;
  }
  m_start_state_name = state_name;
  return true;
}

bool AnimationTree::startDefaultState() {
  if (m_start_state_name.empty()) {
    return false;
  }
  return start(m_start_state_name);
}

void AnimationTree::setTreeParamBool(const eastl::string& name, bool value) {
  if (name.empty()) {
    return;
  }
  TreeParam& param = m_tree_params[name];
  param.kind = TreeParamKind::Bool;
  param.bool_value = value;
}

bool AnimationTree::getTreeParamBool(const eastl::string& name) const {
  const auto it = m_tree_params.find(name);
  if (it == m_tree_params.end() || it->second.kind != TreeParamKind::Bool) {
    return false;
  }
  return it->second.bool_value;
}

void AnimationTree::setTreeParamFloat(const eastl::string& name, float value) {
  if (name.empty()) {
    return;
  }
  TreeParam& param = m_tree_params[name];
  param.kind = TreeParamKind::Float;
  param.float_value = value;
}

float AnimationTree::getTreeParamFloat(const eastl::string& name) const {
  const auto it = m_tree_params.find(name);
  if (it == m_tree_params.end() || it->second.kind != TreeParamKind::Float) {
    return 0.0f;
  }
  return it->second.float_value;
}

void AnimationTree::setTreeParamInt(const eastl::string& name, int value) {
  if (name.empty()) {
    return;
  }
  TreeParam& param = m_tree_params[name];
  param.kind = TreeParamKind::Int;
  param.int_value = value;
}

int AnimationTree::getTreeParamInt(const eastl::string& name) const {
  const auto it = m_tree_params.find(name);
  if (it == m_tree_params.end() || it->second.kind != TreeParamKind::Int) {
    return 0;
  }
  return it->second.int_value;
}

void AnimationTree::setTreeParamTrigger(const eastl::string& name, bool fired) {
  if (name.empty()) {
    return;
  }
  TreeParam& param = m_tree_params[name];
  param.kind = TreeParamKind::Trigger;
  param.bool_value = fired;
}

void AnimationTree::fireTreeParamTrigger(const eastl::string& name) {
  setTreeParamTrigger(name, true);
}

void AnimationTree::resetTreeParamTrigger(const eastl::string& name) {
  setTreeParamTrigger(name, false);
}

bool AnimationTree::getTreeParamTrigger(const eastl::string& name) const {
  const auto it = m_tree_params.find(name);
  if (it == m_tree_params.end() || it->second.kind != TreeParamKind::Trigger) {
    return false;
  }
  return it->second.bool_value;
}

void AnimationTree::visitTreeParams(TreeParamVisitor visitor,
                                    void* userdata) const {
  if (visitor == nullptr) {
    return;
  }
  for (const auto& entry : m_tree_params) {
    visitor(entry.first, entry.second.kind, entry.second.bool_value,
            entry.second.float_value, entry.second.int_value, userdata);
  }
}

void AnimationTree::visitBlend2Nodes(Blend2Visitor visitor,
                                     void* userdata) const {
  if (visitor == nullptr) {
    return;
  }
  for (const auto& entry : m_blend2_nodes) {
    visitor(entry.first, entry.second.clip_a, entry.second.clip_b,
            entry.second.amount, userdata);
  }
}

eastl::vector<BlendSpaceSampleWeight> AnimationTree::computeBlendSpace1DWeights(
    const eastl::string& node_name) const {
  eastl::vector<BlendSpaceSampleWeight> out;
  const auto space_it = m_blend_spaces.find(node_name);
  if (space_it == m_blend_spaces.end() || space_it->second.empty()) {
    return out;
  }
  const float scalar = getBlendSpaceScalar(node_name);
  const BlendSpaceNeighborIndexed neighbors =
      findBlendSpaceNeighborsIndexed(space_it->second, scalar);
  if (neighbors.left == nullptr || neighbors.right == nullptr) {
    return out;
  }
  if (neighbors.left_index == neighbors.right_index) {
    BlendSpaceSampleWeight entry;
    entry.point_index = static_cast<size_t>(neighbors.left_index);
    entry.clip_name = neighbors.left->clip_name;
    entry.weight = 1.0f;
    out.push_back(eastl::move(entry));
    return out;
  }
  const float wr = clampUnit(neighbors.blend_weight);
  const float wl = 1.0f - wr;
  if (wl > 0.0f) {
    BlendSpaceSampleWeight entry;
    entry.point_index = static_cast<size_t>(neighbors.left_index);
    entry.clip_name = neighbors.left->clip_name;
    entry.weight = wl;
    out.push_back(eastl::move(entry));
  }
  if (wr > 0.0f) {
    BlendSpaceSampleWeight entry;
    entry.point_index = static_cast<size_t>(neighbors.right_index);
    entry.clip_name = neighbors.right->clip_name;
    entry.weight = wr;
    out.push_back(eastl::move(entry));
  }
  return out;
}

eastl::vector<BlendSpaceSampleWeight> AnimationTree::computeBlendSpace2DWeights(
    const eastl::string& node_name) const {
  eastl::vector<BlendSpaceSampleWeight> out;
  const auto space_it = m_blend_spaces_2d.find(node_name);
  if (space_it == m_blend_spaces_2d.end() || space_it->second.empty()) {
    return out;
  }
  const BlendSpace2DParam param = getBlendSpace2DParam(node_name);
  const BlendSpace2DBlend blend =
      resolveBlendSpace2D(space_it->second, param.x, param.y);
  if (blend.point_count <= 0) {
    return out;
  }
  auto push_raw = [&](int idx, float w) {
    if (idx < 0 || static_cast<size_t>(idx) >= space_it->second.size()) {
      return;
    }
    const float clamped = w > 0.0f ? w : 0.0f;
    BlendSpaceSampleWeight entry;
    entry.point_index = static_cast<size_t>(idx);
    entry.clip_name = space_it->second[static_cast<size_t>(idx)].clip_name;
    entry.weight = clamped;
    out.push_back(eastl::move(entry));
  };
  if (blend.point_count == 1) {
    push_raw(blend.i0, 1.0f);
  } else if (blend.point_count == 2) {
    push_raw(blend.i0, blend.w0);
    push_raw(blend.i1, blend.w1);
  } else {
    push_raw(blend.i0, blend.w0);
    push_raw(blend.i1, blend.w1);
    push_raw(blend.i2, blend.w2);
  }
  float sum = 0.0f;
  for (const BlendSpaceSampleWeight& entry : out) {
    sum += entry.weight;
  }
  if (sum > 1.0e-8f) {
    for (BlendSpaceSampleWeight& entry : out) {
      entry.weight /= sum;
    }
  } else if (!out.empty()) {
    out[0].weight = 1.0f;
    for (size_t i = 1; i < out.size(); ++i) {
      out[i].weight = 0.0f;
    }
  }
  return out;
}

bool AnimationTree::addTransition(const StateMachineTransition& transition) {
  if (transition.from_state.empty() || transition.to_state.empty()) {
    return false;
  }
  if (m_states.find(transition.from_state) == m_states.end() ||
      m_states.find(transition.to_state) == m_states.end()) {
    return false;
  }

  StateMachineTransition normalized = transition;
  if (!std::isfinite(normalized.fade_duration) ||
      normalized.fade_duration < 0.0f) {
    normalized.fade_duration = 0.0f;
  }
  if (normalized.conditions.empty() &&
      (!normalized.param_name.empty() ||
       normalized.source == TransitionConditionSource::Add2Weight)) {
    StateMachineTransitionCondition cond;
    cond.source = normalized.source;
    cond.param_name = normalized.param_name;
    cond.is_bool_predicate = normalized.is_bool_predicate;
    cond.op = normalized.op;
    cond.float_operand = normalized.float_operand;
    cond.bool_operand = normalized.bool_operand;
    normalized.conditions.push_back(eastl::move(cond));
  } else if (!normalized.conditions.empty()) {
    const StateMachineTransitionCondition& first = normalized.conditions[0];
    normalized.source = first.source;
    normalized.param_name = first.param_name;
    normalized.is_bool_predicate = first.is_bool_predicate;
    normalized.op = first.op;
    normalized.float_operand = first.float_operand;
    normalized.bool_operand = first.bool_operand;
  }

  if (normalized.conditions.empty() && !normalized.at_end) {
    return false;
  }
  for (const StateMachineTransitionCondition& cond : normalized.conditions) {
    if (cond.source != TransitionConditionSource::Add2Weight &&
        cond.param_name.empty()) {
      return false;
    }
  }

  m_transitions.push_back(eastl::move(normalized));
  return true;
}

void AnimationTree::clearTransitions() { m_transitions.clear(); }

void AnimationTree::visitTransitions(TransitionVisitor visitor,
                                     void* userdata) const {
  if (visitor == nullptr) {
    return;
  }
  for (const StateMachineTransition& edge : m_transitions) {
    visitor(edge, userdata);
  }
}

void AnimationTree::setCanvasNodePosition(const eastl::string& node_id, float x,
                                          float y) {
  if (node_id.empty()) {
    return;
  }
  m_canvas_layout[node_id] = BlendSpace2DParam{x, y};
}

bool AnimationTree::getCanvasNodePosition(const eastl::string& node_id,
                                          float& out_x, float& out_y) const {
  const auto it = m_canvas_layout.find(node_id);
  if (it == m_canvas_layout.end()) {
    return false;
  }
  out_x = it->second.x;
  out_y = it->second.y;
  return true;
}

void AnimationTree::visitCanvasLayout(CanvasLayoutVisitor visitor,
                                      void* userdata) const {
  if (visitor == nullptr) {
    return;
  }
  for (const auto& entry : m_canvas_layout) {
    visitor(entry.first, entry.second.x, entry.second.y, userdata);
  }
}

bool AnimationTree::resolveConditionFloat(
    const StateMachineTransitionCondition& cond, float& out_value) const {
  switch (cond.source) {
    case TransitionConditionSource::TreeParam: {
      const auto it = m_tree_params.find(cond.param_name);
      if (it == m_tree_params.end()) {
        out_value = 0.0f;
        return true;
      }
      if (it->second.kind == TreeParamKind::Int) {
        out_value = static_cast<float>(it->second.int_value);
        return true;
      }
      if (it->second.kind != TreeParamKind::Float) {
        out_value = 0.0f;
        return true;
      }
      out_value = it->second.float_value;
      return true;
    }
    case TransitionConditionSource::BlendSpace1DScalar:
      out_value = getBlendSpaceScalar(cond.param_name);
      return true;
    case TransitionConditionSource::BlendSpace2DX:
      out_value = getBlendSpace2DParam(cond.param_name).x;
      return true;
    case TransitionConditionSource::BlendSpace2DY:
      out_value = getBlendSpace2DParam(cond.param_name).y;
      return true;
    case TransitionConditionSource::Add2Weight:
      out_value = m_add2_weight;
      return true;
  }
  return false;
}

bool AnimationTree::evaluateSingleCondition(
    const StateMachineTransitionCondition& cond) const {
  if (cond.source == TransitionConditionSource::TreeParam) {
    const auto it = m_tree_params.find(cond.param_name);
    if (it != m_tree_params.end()) {
      const TreeParam& param = it->second;
      if (param.kind == TreeParamKind::Trigger) {
        return param.bool_value == cond.bool_operand;
      }
      if (param.kind == TreeParamKind::Bool) {
        if (!cond.is_bool_predicate) {
          return false;
        }
        return param.bool_value == cond.bool_operand;
      }
      if (param.kind == TreeParamKind::Int) {
        if (cond.is_bool_predicate) {
          return false;
        }
        if (cond.is_int_predicate) {
          return evalCompareInt(param.int_value, cond.op, cond.int_operand);
        }
        return evalCompareFloat(static_cast<float>(param.int_value), cond.op,
                                cond.float_operand);
      }
      if (cond.is_bool_predicate) {
        return false;
      }
      return evalCompareFloat(param.float_value, cond.op, cond.float_operand);
    }

    if (cond.is_bool_predicate) {
      return false == cond.bool_operand;
    }
    if (cond.is_int_predicate) {
      return evalCompareInt(0, cond.op, cond.int_operand);
    }
    return evalCompareFloat(0.0f, cond.op, cond.float_operand);
  }

  if (cond.is_bool_predicate) {
    return false;
  }
  float value = 0.0f;
  if (!resolveConditionFloat(cond, value)) {
    return false;
  }
  return evalCompareFloat(value, cond.op, cond.float_operand);
}

bool AnimationTree::isCurrentStateAtEnd() const {
  const AnimationClipData* clip = resolveBaseLayerDominantClip();
  if (clip == nullptr) {
    return false;
  }
  const float len = clip->duration;
  if (len <= 0.0f) {
    return true;
  }
  if (m_animation_player != nullptr && m_animation_player->isLooping()) {
    return m_loop_end_crossed_this_step;
  }
  return m_sample_time >= len;
}

bool AnimationTree::evaluateTransitionCondition(
    const StateMachineTransition& edge) const {
  if (edge.at_end && !isCurrentStateAtEnd()) {
    return false;
  }
  if (!edge.at_end && edge.conditions.empty()) {
    return false;
  }
  for (const StateMachineTransitionCondition& cond : edge.conditions) {
    if (!evaluateSingleCondition(cond)) {
      return false;
    }
  }
  return true;
}

bool AnimationTree::evaluateTransitions() {
  if (!m_active || m_current_state_name.empty() || m_transitions.empty()) {
    return false;
  }

  const StateMachineTransition* best = nullptr;
  size_t best_index = 0;
  for (size_t i = 0; i < m_transitions.size(); ++i) {
    const StateMachineTransition& edge = m_transitions[i];
    if (edge.from_state != m_current_state_name) {
      continue;
    }
    if (!evaluateTransitionCondition(edge)) {
      continue;
    }
    if (best == nullptr || edge.priority > best->priority ||
        (edge.priority == best->priority && i < best_index)) {
      best = &edge;
      best_index = i;
    }
  }

  if (best == nullptr) {
    return false;
  }
  const StateMachineTransition winning = *best;
  if (!beginStateTransition(winning.to_state, winning.fade_duration, true)) {
    return false;
  }
  for (const StateMachineTransitionCondition& cond : winning.conditions) {
    if (cond.source != TransitionConditionSource::TreeParam) {
      continue;
    }
    const auto it = m_tree_params.find(cond.param_name);
    if (it != m_tree_params.end() && it->second.kind == TreeParamKind::Trigger) {
      it->second.bool_value = false;
    }
  }
  return true;
}

bool AnimationTree::requestOneShot(const eastl::string& clip_name) {
  if (clip_name.empty()) {
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(clip_name, guid)) {
    return false;
  }
  m_oneshot_clip_name = clip_name;
  m_oneshot_time = 0.0f;
  m_oneshot_active = true;
  resetMethodDispatchClock(0.0f);
  if (m_active) {
    refreshBoundSkeleton();
  }
  return true;
}

void AnimationTree::clearOneShot() {
  m_oneshot_active = false;
  m_oneshot_clip_name.clear();
  m_oneshot_time = 0.0f;
  if (m_active) {
    refreshBoundSkeleton();
  }
}

bool AnimationTree::clipPlay(const eastl::string& clip_name) {
  if (!m_active || clip_name.empty()) {
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(clip_name, guid)) {
    return false;
  }
  m_clip_play_clip_name = clip_name;
  m_clip_play_time = 0.0f;
  m_clip_play_active = true;
  clearCrossfade();
  resetMethodDispatchClock(0.0f);
  refreshBoundSkeleton();
  return true;
}

void AnimationTree::clearClipPlay() {
  m_clip_play_active = false;
  m_clip_play_clip_name.clear();
  m_clip_play_time = 0.0f;
  if (m_active) {
    refreshBoundSkeleton();
  }
}

float AnimationTree::rulerPosition() const {
  return getDominantBasePlaybackPosition();
}

float AnimationTree::rulerLength() const {
  return getDominantBaseClipLength();
}

eastl::string AnimationTree::rulerClipName() const {
  if (m_oneshot_active && !m_oneshot_clip_name.empty()) {
    return m_oneshot_clip_name;
  }

  if (m_clip_play_active && !m_clip_play_clip_name.empty()) {
    return m_clip_play_clip_name;
  }

  if (!m_base_blend_space_2d_node.empty()) {
    const auto space_it = m_blend_spaces_2d.find(m_base_blend_space_2d_node);
    if (space_it != m_blend_spaces_2d.end() && !space_it->second.empty()) {
      const BlendSpace2DParam param =
          getBlendSpace2DParam(m_base_blend_space_2d_node);
      const BlendSpace2DBlend blend =
          resolveBlendSpace2D(space_it->second, param.x, param.y);
      if (blend.point_count > 0) {
        const int dominant = dominantBlendSpace2DIndex(blend);
        if (dominant >= 0 &&
            static_cast<size_t>(dominant) < space_it->second.size()) {
          return space_it->second[static_cast<size_t>(dominant)].clip_name;
        }
      }
    }
  }

  if (!m_base_blend_space_node.empty()) {
    const auto space_it = m_blend_spaces.find(m_base_blend_space_node);
    if (space_it != m_blend_spaces.end() && !space_it->second.empty()) {
      const float scalar = getBlendSpaceScalar(m_base_blend_space_node);
      const BlendSpaceNeighbor neighbors =
          findBlendSpaceNeighbors(space_it->second, scalar);
      if (neighbors.left != nullptr) {
        const BlendSpace1DPoint* dominant = neighbors.left;
        if (neighbors.right != nullptr && neighbors.left != neighbors.right &&
            neighbors.blend_weight > 0.5f) {
          dominant = neighbors.right;
        }
        return dominant->clip_name;
      }
    }
  }

  if (!m_base_blend2_node.empty()) {
    const auto it = m_blend2_nodes.find(m_base_blend2_node);
    if (it != m_blend2_nodes.end()) {
      return it->second.amount > 0.5f ? it->second.clip_b : it->second.clip_a;
    }
  }

  return m_sample_clip_name;
}

void AnimationTree::seekRuler(float seconds) {
  const float length = rulerLength();
  float clamped = seconds;
  if (clamped < 0.0f) {
    clamped = 0.0f;
  }
  if (length > 0.0f && clamped > length) {
    clamped = length;
  }
  if (m_oneshot_active) {
    m_oneshot_time = clamped;
  } else if (m_clip_play_active) {
    m_clip_play_time = clamped;
  } else {
    m_sample_time = clamped;
  }
  resetMethodDispatchClock(clamped);
  if (m_active) {
    refreshBoundSkeleton();
  }
}

bool AnimationTree::setOneShotSlotClip(const eastl::string& clip_name) {
  if (clip_name.empty()) {
    m_oneshot_slot_clip.clear();
    return false;
  }
  eastl::string guid;
  if (!resolveClipGuid(clip_name, guid)) {
    return false;
  }
  m_oneshot_slot_clip = clip_name;
  return true;
}

void AnimationTree::visitBlendSpaces(BlendSpaceVisitor visitor,
                                     void* userdata) const {
  if (visitor == nullptr) {
    return;
  }
  for (const auto& entry : m_blend_spaces) {
    const float scalar = getBlendSpaceScalar(entry.first);
    visitor(entry.first, entry.second, scalar, userdata);
  }
}

void AnimationTree::visitBlendSpaces2D(BlendSpace2DVisitor visitor,
                                       void* userdata) const {
  if (visitor == nullptr) {
    return;
  }
  for (const auto& entry : m_blend_spaces_2d) {
    const BlendSpace2DParam param = getBlendSpace2DParam(entry.first);
    visitor(entry.first, entry.second, param.x, param.y, userdata);
  }
}

void AnimationTree::visitStates(StateVisitor visitor, void* userdata) const {
  if (visitor == nullptr) {
    return;
  }
  for (const auto& entry : m_states) {
    const AnimationStateDefinition& state = entry.second;
    visitor(entry.first, state.kind, state.clip_name, state.blend_space_node,
            userdata);
  }
}

void AnimationTree::clearAuthoredTopology() {
  m_blend_spaces.clear();
  m_blend_space_scalars.clear();
  m_blend_space_1d_ranges.clear();
  m_blend_spaces_2d.clear();
  m_blend_space_2d_params.clear();
  m_blend_space_2d_ranges.clear();
  m_base_blend_space_node.clear();
  m_base_blend_space_2d_node.clear();
  m_blend2_nodes.clear();
  m_base_blend2_node.clear();
  m_states.clear();
  m_current_state_name.clear();
  m_start_state_name.clear();
  clearCrossfade();
  m_loop_end_crossed_this_step = false;
  m_tree_params.clear();
  m_transitions.clear();
  m_canvas_layout.clear();
  m_sample_clip_name.clear();
  m_add2_clip_name.clear();
  m_add2_weight = 0.0f;
  m_add2_time = 0.0f;
  m_add2_bone_filter_enabled = false;
  m_add2_bone_filter.clear();
  m_time_seek_request = -1.0f;
  m_time_seek_explicit_elapse = false;
  m_oneshot_slot_clip.clear();
  m_oneshot_active = false;
  m_oneshot_clip_name.clear();
  m_oneshot_time = 0.0f;
  m_clip_play_active = false;
  m_clip_play_clip_name.clear();
  m_clip_play_time = 0.0f;
}

bool AnimationTree::validateTopologyData(
    const AnimationTreeTopologyData& topology) const {
  AnimationTree scratch;
  scratch.m_animation_player = m_animation_player;
  return scratch.applyTopologyData(topology);
}

bool AnimationTree::applyTopologyData(const AnimationTreeTopologyData& topology) {
  clearAuthoredTopology();

  for (const AnimationTreeTopologyData::BlendSpace1DDef& space :
       topology.blend_spaces_1d) {
    for (const AnimationTreeTopologyData::BlendSpace1DPointDef& point :
         space.points) {
      if (!addBlendSpacePoint(space.node_name, point.clip_name, point.scalar)) {
        return false;
      }
    }
    setBlendSpaceScalar(space.node_name, space.scalar);
    m_blend_space_1d_ranges[space.node_name] =
        BlendSpace1DRange{space.min_scalar, space.max_scalar};
  }

  for (const AnimationTreeTopologyData::BlendSpace2DDef& space :
       topology.blend_spaces_2d) {
    for (const AnimationTreeTopologyData::BlendSpace2DPointDef& point :
         space.points) {
      if (!addBlendSpace2DPoint(space.node_name, point.clip_name, point.x,
                                point.y)) {
        return false;
      }
    }
    setBlendSpace2DParam(space.node_name, space.x, space.y);
    m_blend_space_2d_ranges[space.node_name] =
        BlendSpace2DRange{space.min_x, space.max_x, space.min_y, space.max_y};
  }

  for (const AnimationTreeTopologyData::Blend2Def& node : topology.blend2_nodes) {
    if (!setBlend2Clips(node.node_name, node.clip_a, node.clip_b)) {
      return false;
    }
    setBlend2Amount(node.node_name, node.amount);
    for (const eastl::string& bone : node.bone_filter) {
      if (!addBlend2BoneFilterBone(node.node_name, bone)) {
        return false;
      }
    }
    setBlend2BoneFilterEnabled(node.node_name, node.bone_filter_enabled);
  }

  for (const AnimationTreeTopologyData::StateDef& state : topology.states) {
    if (state.kind == "blendSpace1D") {
      if (!setStateBlendSpace(state.name, state.blend_space_node)) {
        return false;
      }
    } else if (state.kind == "blendSpace2D") {
      if (!setStateBlendSpace2D(state.name, state.blend_space_node)) {
        return false;
      }
    } else if (state.kind == "blend2") {
      if (!setStateBlend2(state.name, state.blend_space_node)) {
        return false;
      }
    } else {
      if (!setStateClip(state.name, state.clip_name)) {
        return false;
      }
    }
  }

  if (!topology.base_blend2_node.empty()) {
    if (!setBaseBlend2Node(topology.base_blend2_node)) {
      return false;
    }
  } else if (!topology.base_blend_space_2d_node.empty()) {
    if (!setBaseBlendSpace2DNode(topology.base_blend_space_2d_node)) {
      return false;
    }
  } else if (!topology.base_blend_space_node.empty()) {
    if (!setBaseBlendSpaceNode(topology.base_blend_space_node)) {
      return false;
    }
  }

  if (!topology.add2_clip.empty()) {
    if (!setAdd2ClipName(topology.add2_clip)) {
      return false;
    }
  }
  for (const eastl::string& bone : topology.add2_bone_filter) {
    if (!addAdd2BoneFilterBone(bone)) {
      return false;
    }
  }
  setAdd2BoneFilterEnabled(topology.add2_bone_filter_enabled);
  setTimeSeekExplicitElapse(topology.time_seek_explicit_elapse);
  if (!topology.oneshot_clip.empty()) {
    if (!setOneShotSlotClip(topology.oneshot_clip)) {
      return false;
    }
  }

  for (const AnimationTreeTopologyData::TreeParamDef& param :
       topology.tree_params) {
    if (param.kind == "bool") {
      setTreeParamBool(param.name, param.bool_default);
    } else if (param.kind == "int") {
      setTreeParamInt(param.name, param.int_default);
    } else if (param.kind == "trigger") {
      setTreeParamTrigger(param.name, false);
    } else {
      setTreeParamFloat(param.name, param.float_default);
    }
  }

  for (const AnimationTreeTopologyData::TransitionDef& def :
       topology.transitions) {
    StateMachineTransition edge;
    edge.from_state = def.from_state;
    edge.to_state = def.to_state;
    edge.param_name = def.param_name;
    edge.is_bool_predicate = def.is_bool_predicate;
    edge.float_operand = def.float_operand;
    edge.bool_operand = def.bool_operand;
    edge.priority = def.priority;
    edge.fade_duration = def.fade_duration;
    edge.at_end = def.at_end;
    edge.source = parseConditionSource(def.source);
    edge.op = parseCompareOp(def.op);
    if (!def.conditions.empty()) {
      for (const AnimationTreeTopologyData::TransitionConditionDef& cdef :
           def.conditions) {
        StateMachineTransitionCondition cond;
        cond.source = parseConditionSource(cdef.source);
        cond.param_name = cdef.param_name;
        cond.is_bool_predicate = cdef.is_bool_predicate;
        cond.is_int_predicate = cdef.is_int_predicate;
        cond.op = parseCompareOp(cdef.op);
        cond.float_operand = cdef.float_operand;
        cond.bool_operand = cdef.bool_operand;
        cond.int_operand = cdef.int_operand;
        edge.conditions.push_back(eastl::move(cond));
      }
      const StateMachineTransitionCondition& first = edge.conditions[0];
      edge.source = first.source;
      edge.param_name = first.param_name;
      edge.is_bool_predicate = first.is_bool_predicate;
      edge.op = first.op;
      edge.float_operand = first.float_operand;
      edge.bool_operand = first.bool_operand;
    }
    if (!addTransition(edge)) {
      return false;
    }
  }

  if (!topology.start_state.empty()) {
    if (!setStartState(topology.start_state)) {
      return false;
    }
  }

  for (const AnimationTreeTopologyData::CanvasLayoutNodeDef& node :
       topology.canvas_layout) {
    setCanvasNodePosition(node.node_id, node.x, node.y);
  }

  return true;
}

void AnimationTree::exportTopologyData(
    AnimationTreeTopologyData& out_topology) const {
  out_topology = AnimationTreeTopologyData{};
  out_topology.base_blend_space_node = m_base_blend_space_node;
  out_topology.base_blend_space_2d_node = m_base_blend_space_2d_node;
  out_topology.base_blend2_node = m_base_blend2_node;
  out_topology.start_state = m_start_state_name;
  out_topology.add2_clip = m_add2_clip_name;
  out_topology.add2_bone_filter_enabled = m_add2_bone_filter_enabled;
  out_topology.add2_bone_filter = sortedBoneNames(m_add2_bone_filter);
  out_topology.time_seek_explicit_elapse = m_time_seek_explicit_elapse;
  out_topology.oneshot_clip = m_oneshot_slot_clip;

  for (const auto& entry : m_blend2_nodes) {
    AnimationTreeTopologyData::Blend2Def node;
    node.node_name = entry.first;
    node.clip_a = entry.second.clip_a;
    node.clip_b = entry.second.clip_b;
    node.amount = entry.second.amount;
    node.bone_filter_enabled = entry.second.bone_filter_enabled;
    node.bone_filter = sortedBoneNames(entry.second.bone_filter);
    out_topology.blend2_nodes.push_back(eastl::move(node));
  }

  visitBlendSpaces(
      [](const eastl::string& node_name,
         const eastl::vector<BlendSpace1DPoint>& points, float scalar,
         void* userdata) {
        auto* out = static_cast<AnimationTreeTopologyData*>(userdata);
        AnimationTreeTopologyData::BlendSpace1DDef space;
        space.node_name = node_name;
        space.scalar = scalar;
        for (const BlendSpace1DPoint& point : points) {
          AnimationTreeTopologyData::BlendSpace1DPointDef point_def;
          point_def.clip_name = point.clip_name;
          point_def.scalar = point.scalar;
          space.points.push_back(eastl::move(point_def));
        }
        out->blend_spaces_1d.push_back(eastl::move(space));
      },
      &out_topology);
  for (AnimationTreeTopologyData::BlendSpace1DDef& space :
       out_topology.blend_spaces_1d) {
    const auto rit = m_blend_space_1d_ranges.find(space.node_name);
    if (rit != m_blend_space_1d_ranges.end()) {
      space.min_scalar = rit->second.min_scalar;
      space.max_scalar = rit->second.max_scalar;
    }
  }

  visitBlendSpaces2D(
      [](const eastl::string& node_name,
         const eastl::vector<BlendSpace2DPoint>& points, float x, float y,
         void* userdata) {
        auto* out = static_cast<AnimationTreeTopologyData*>(userdata);
        AnimationTreeTopologyData::BlendSpace2DDef space;
        space.node_name = node_name;
        space.x = x;
        space.y = y;
        for (const BlendSpace2DPoint& point : points) {
          AnimationTreeTopologyData::BlendSpace2DPointDef point_def;
          point_def.clip_name = point.clip_name;
          point_def.x = point.x;
          point_def.y = point.y;
          space.points.push_back(eastl::move(point_def));
        }
        out->blend_spaces_2d.push_back(eastl::move(space));
      },
      &out_topology);
  for (AnimationTreeTopologyData::BlendSpace2DDef& space :
       out_topology.blend_spaces_2d) {
    const auto rit = m_blend_space_2d_ranges.find(space.node_name);
    if (rit != m_blend_space_2d_ranges.end()) {
      space.min_x = rit->second.min_x;
      space.max_x = rit->second.max_x;
      space.min_y = rit->second.min_y;
      space.max_y = rit->second.max_y;
    }
  }

  visitStates(
      [](const eastl::string& state_name, AnimationStatePlaybackKind kind,
         const eastl::string& clip_name, const eastl::string& blend_space_node,
         void* userdata) {
        auto* out = static_cast<AnimationTreeTopologyData*>(userdata);
        AnimationTreeTopologyData::StateDef state;
        state.name = state_name;
        if (kind == AnimationStatePlaybackKind::BlendSpace1D) {
          state.kind = "blendSpace1D";
          state.blend_space_node = blend_space_node;
        } else if (kind == AnimationStatePlaybackKind::BlendSpace2D) {
          state.kind = "blendSpace2D";
          state.blend_space_node = blend_space_node;
        } else if (kind == AnimationStatePlaybackKind::Blend2) {
          state.kind = "blend2";
          state.blend_space_node = blend_space_node;
        } else {
          state.kind = "clip";
          state.clip_name = clip_name;
        }
        out->states.push_back(eastl::move(state));
      },
      &out_topology);

  for (const auto& entry : m_tree_params) {
    AnimationTreeTopologyData::TreeParamDef param;
    param.name = entry.first;
    if (entry.second.kind == TreeParamKind::Bool) {
      param.kind = "bool";
      param.bool_default = entry.second.bool_value;
    } else if (entry.second.kind == TreeParamKind::Int) {
      param.kind = "int";
      param.int_default = entry.second.int_value;
    } else if (entry.second.kind == TreeParamKind::Trigger) {
      param.kind = "trigger";
      param.bool_default = false;
    } else {
      param.kind = "float";
      param.float_default = entry.second.float_value;
    }
    out_topology.tree_params.push_back(eastl::move(param));
  }

  visitTransitions(
      [](const StateMachineTransition& edge, void* userdata) {
        auto* out = static_cast<AnimationTreeTopologyData*>(userdata);
        AnimationTreeTopologyData::TransitionDef def;
        def.from_state = edge.from_state;
        def.to_state = edge.to_state;
        def.param_name = edge.param_name;
        def.is_bool_predicate = edge.is_bool_predicate;
        def.float_operand = edge.float_operand;
        def.bool_operand = edge.bool_operand;
        def.priority = edge.priority;
        def.fade_duration = edge.fade_duration;
        def.at_end = edge.at_end;
        def.source = formatConditionSource(edge.source);
        def.op = formatCompareOp(edge.op);
        for (const StateMachineTransitionCondition& cond : edge.conditions) {
          AnimationTreeTopologyData::TransitionConditionDef cdef;
          cdef.source = formatConditionSource(cond.source);
          cdef.param_name = cond.param_name;
          cdef.is_bool_predicate = cond.is_bool_predicate;
          cdef.is_int_predicate = cond.is_int_predicate;
          cdef.op = formatCompareOp(cond.op);
          cdef.float_operand = cond.float_operand;
          cdef.bool_operand = cond.bool_operand;
          cdef.int_operand = cond.int_operand;
          def.conditions.push_back(eastl::move(cdef));
        }
        out->transitions.push_back(eastl::move(def));
      },
      &out_topology);

  visitCanvasLayout(
      [](const eastl::string& node_id, float x, float y, void* userdata) {
        auto* out = static_cast<AnimationTreeTopologyData*>(userdata);
        AnimationTreeTopologyData::CanvasLayoutNodeDef node;
        node.node_id = node_id;
        node.x = x;
        node.y = y;
        out->canvas_layout.push_back(eastl::move(node));
      },
      &out_topology);
}

void AnimationTree::applyInstanceOverrides(
    const AnimationTreeInstanceOverrides& overrides) {
  for (const AnimationTreeInstanceOverrides::ScalarOverride& entry :
       overrides.blend_space_scalars) {
    setBlendSpaceScalar(entry.node_name, entry.value);
  }
  for (const AnimationTreeInstanceOverrides::Param2DOverride& entry :
       overrides.blend_space_2d_params) {
    setBlendSpace2DParam(entry.node_name, entry.x, entry.y);
  }
  for (const AnimationTreeInstanceOverrides::Blend2AmountOverride& entry :
       overrides.blend2_amounts) {
    setBlend2Amount(entry.node_name, entry.amount);
  }
  if (overrides.has_add2_weight) {
    setAdd2Weight(overrides.add2_weight);
  }
  if (!overrides.current_state.empty()) {
    travel(overrides.current_state);
  }
  if (overrides.has_active) {
    setActive(overrides.active);
  }
}

void AnimationTree::advance(float delta_seconds) {
  if (!std::isfinite(delta_seconds) || delta_seconds <= 0.0f) {
    return;
  }

  if (consumeTimeSeek()) {
    m_loop_end_crossed_this_step = false;
    if (m_active) {
      refreshBoundSkeleton();
    }
    return;
  }

  float scaled_delta = 0.0f;
  float prev_clock = 0.0f;
  bool was_oneshot = false;
  eastl::string ended_oneshot_clip_name;
  float ended_oneshot_duration = 0.0f;
  bool post_advance_transitioned = false;
  const AnimationClipData* exiting_base_clip = nullptr;
  float exiting_end_time = 0.0f;
  {
    BehaviourFrameTimer eval_timer(&BehaviourFrameTrace::anim_eval_ms);
    float time_scale = 1.0f;
    if (m_animation_player != nullptr) {
      time_scale = m_animation_player->getTimeScale();
    }
    scaled_delta = delta_seconds * time_scale;
    if (!std::isfinite(scaled_delta) || scaled_delta <= 0.0f) {
      return;
    }

    bool transitioned_this_step = false;
    if (m_active && !m_clip_play_active) {
      transitioned_this_step = evaluateTransitions();
    }

    prev_clock = getDominantBasePlaybackPosition();
    was_oneshot = m_oneshot_active;
    if (was_oneshot) {
      ended_oneshot_clip_name = m_oneshot_clip_name;
      if (const AnimationClipData* oneshot_clip =
              resolveClipForName(ended_oneshot_clip_name)) {
        ended_oneshot_duration = oneshot_clip->duration;
      }
    }

    const bool is_looping =
        m_animation_player != nullptr && m_animation_player->isLooping();
    const float base_length = getBaseLayerClipLength();

    m_sample_time += scaled_delta;
    if (m_clip_play_active) {
      m_clip_play_time += scaled_delta;
    }

    if (m_crossfade.active) {
      m_crossfade.elapsed += scaled_delta;
      if (!m_crossfade.use_captured_pose) {
        m_crossfade.from_sample_time += scaled_delta;
        if (is_looping) {
          const float from_length =
              getStateClipLength(m_crossfade.from_state_def);
          if (from_length > 0.0f) {
            m_crossfade.from_sample_time =
                std::fmod(m_crossfade.from_sample_time, from_length);
            if (m_crossfade.from_sample_time < 0.0f) {
              m_crossfade.from_sample_time += from_length;
            }
          }
        }
      }
      if (m_crossfade.elapsed >= m_crossfade.duration) {
        clearCrossfade();
      }
    }

    m_loop_end_crossed_this_step = false;
    if (is_looping && base_length > 0.0f) {
      if (m_sample_time >= base_length) {
        m_loop_end_crossed_this_step = true;
      }
      m_sample_time = std::fmod(m_sample_time, base_length);
      if (m_sample_time < 0.0f) {
        m_sample_time += base_length;
      }
    }

    if (m_oneshot_active) {
      m_oneshot_time += scaled_delta;
      const AnimationClipData* clip = resolveClipForName(m_oneshot_clip_name);
      if (clip == nullptr || m_oneshot_time >= clip->duration) {
        m_oneshot_active = false;
        m_oneshot_clip_name.clear();
        m_oneshot_time = 0.0f;
      }
    }

    if (m_active && !m_clip_play_active && !transitioned_this_step &&
        isCurrentStateAtEnd()) {
      if (!was_oneshot) {
        exiting_base_clip = resolveBaseLayerDominantClip();
        exiting_end_time = is_looping ? base_length : m_sample_time;
      }
      post_advance_transitioned = evaluateTransitions();
    }
    m_loop_end_crossed_this_step = false;
  }
  ModifierDeltaGuard delta_guard(m_skeleton_modifier_delta_seconds, scaled_delta);

  const float new_clock = getDominantBasePlaybackPosition();
  const bool oneshot_ended = was_oneshot && !m_oneshot_active;

  if (was_oneshot && m_oneshot_active) {
    dispatchDominantMethodKeysCrossed(prev_clock, new_clock);
    resetMethodDispatchClock(new_clock);
  } else if (oneshot_ended && !ended_oneshot_clip_name.empty() &&
             ended_oneshot_duration > 0.0f &&
             m_animation_player != nullptr &&
             isValid(m_animation_player->getOwnerObjectId())) {
    if (const AnimationClipData* oneshot_clip =
            resolveClipForName(ended_oneshot_clip_name)) {
      const bool looping =
          m_animation_player != nullptr && m_animation_player->isLooping();
      dispatchAnimationMethodKeysCrossed(m_animation_player->getOwnerObjectId(),
                                         *oneshot_clip, prev_clock,
                                         ended_oneshot_duration, looping);
    }
    resetMethodDispatchClock(new_clock);
  } else if (!was_oneshot) {
    if (post_advance_transitioned) {
      if (exiting_base_clip != nullptr && m_animation_player != nullptr &&
          isValid(m_animation_player->getOwnerObjectId())) {
        dispatchAnimationMethodKeysCrossed(
            m_animation_player->getOwnerObjectId(), *exiting_base_clip,
            prev_clock, exiting_end_time, false);
      }
    } else {
      dispatchDominantMethodKeysCrossed(prev_clock, new_clock);
    }
    resetMethodDispatchClock(new_clock);
  } else {
    resetMethodDispatchClock(new_clock);
  }

  if (m_active) {
    refreshBoundSkeleton();
  }
}

void AnimationTree::resetMethodDispatchClock(float clock) {
  m_method_prev_clock = clock;
}

void AnimationTree::dispatchDominantMethodKeysCrossed(float prev_time,
                                                    float new_time) {
  BehaviourFrameTimer eval_timer(&BehaviourFrameTrace::anim_eval_ms);
  if (m_animation_player == nullptr) {
    return;
  }
  const ObjectId owner_id = m_animation_player->getOwnerObjectId();
  if (!isValid(owner_id)) {
    return;
  }

  const AnimationClipData* clip = resolveDominantBaseClip();
  if (clip == nullptr) {
    return;
  }

  const bool looping =
      m_animation_player != nullptr && m_animation_player->isLooping();
  dispatchAnimationMethodKeysCrossed(owner_id, *clip, prev_time, new_time,
                                     looping);
}

const AnimationClipData* AnimationTree::resolveBaseLayerDominantClip() const {
  if (!m_base_blend_space_2d_node.empty()) {
    const BlendSpace2DParam param =
        getBlendSpace2DParam(m_base_blend_space_2d_node);
    return resolveDominantBlendSpace2DClip(m_base_blend_space_2d_node, param.x,
                                           param.y);
  }

  if (!m_base_blend_space_node.empty()) {
    const auto space_it = m_blend_spaces.find(m_base_blend_space_node);
    if (space_it != m_blend_spaces.end() && !space_it->second.empty()) {
      const float scalar = getBlendSpaceScalar(m_base_blend_space_node);
      const BlendSpaceNeighbor neighbors =
          findBlendSpaceNeighbors(space_it->second, scalar);
      if (neighbors.left != nullptr) {
        const BlendSpace1DPoint* dominant = neighbors.left;
        if (neighbors.right != nullptr && neighbors.left != neighbors.right &&
            neighbors.blend_weight > 0.5f) {
          dominant = neighbors.right;
        }
        return resolveClipForName(dominant->clip_name);
      }
    }
  }

  if (!m_base_blend2_node.empty()) {
    return resolveDominantBlend2Clip(m_base_blend2_node);
  }

  if (!m_sample_clip_name.empty()) {
    return resolveClipForName(m_sample_clip_name);
  }

  return nullptr;
}

float AnimationTree::getStateClipLength(
    const AnimationStateDefinition& state) const {
  if (state.kind == AnimationStatePlaybackKind::BlendSpace2D) {
    const BlendSpace2DParam param =
        getBlendSpace2DParam(state.blend_space_node);
    if (const AnimationClipData* clip = resolveDominantBlendSpace2DClip(
            state.blend_space_node, param.x, param.y)) {
      return clip->duration;
    }
    return 0.0f;
  }
  if (state.kind == AnimationStatePlaybackKind::BlendSpace1D) {
    const auto space_it = m_blend_spaces.find(state.blend_space_node);
    if (space_it != m_blend_spaces.end() && !space_it->second.empty()) {
      const float scalar = getBlendSpaceScalar(state.blend_space_node);
      const BlendSpaceNeighbor neighbors =
          findBlendSpaceNeighbors(space_it->second, scalar);
      if (neighbors.left != nullptr) {
        const BlendSpace1DPoint* dominant = neighbors.left;
        if (neighbors.right != nullptr && neighbors.left != neighbors.right &&
            neighbors.blend_weight > 0.5f) {
          dominant = neighbors.right;
        }
        if (const AnimationClipData* clip =
                resolveClipForName(dominant->clip_name)) {
          return clip->duration;
        }
      }
    }
    return 0.0f;
  }
  if (state.kind == AnimationStatePlaybackKind::Blend2) {
    if (const AnimationClipData* clip =
            resolveDominantBlend2Clip(state.blend_space_node)) {
      return clip->duration;
    }
    return 0.0f;
  }
  if (!state.clip_name.empty()) {
    if (const AnimationClipData* clip = resolveClipForName(state.clip_name)) {
      return clip->duration;
    }
  }
  return 0.0f;
}

const AnimationClipData* AnimationTree::resolveDominantBaseClip() const {
  if (m_oneshot_active && !m_oneshot_clip_name.empty()) {
    return resolveClipForName(m_oneshot_clip_name);
  }

  if (m_clip_play_active && !m_clip_play_clip_name.empty()) {
    return resolveClipForName(m_clip_play_clip_name);
  }

  return resolveBaseLayerDominantClip();
}

const AnimationClipData* AnimationTree::resolveDominantBlend2Clip(
    const eastl::string& node_name) const {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return nullptr;
  }
  const eastl::string& clip_name =
      it->second.amount > 0.5f ? it->second.clip_b : it->second.clip_a;
  if (clip_name.empty()) {
    return nullptr;
  }
  return resolveClipForName(clip_name);
}

bool AnimationTree::sampleBlend2OntoSkeletonAt(
    Skeleton& skeleton, const eastl::string& node_name, float sample_time) {
  const auto it = m_blend2_nodes.find(node_name);
  if (it == m_blend2_nodes.end()) {
    return false;
  }
  const AnimationClipData* clip_a = resolveClipForName(it->second.clip_a);
  const AnimationClipData* clip_b = resolveClipForName(it->second.clip_b);
  if (clip_a == nullptr || clip_b == nullptr) {
    return false;
  }
  AnimationBoneFilter filter;
  filter.enabled = it->second.bone_filter_enabled;
  filter.bones = &it->second.bone_filter;
  blendClipsOntoSkeleton(skeleton, *clip_a, sample_time, *clip_b, sample_time,
                         it->second.amount,
                         it->second.bone_filter_enabled ? &filter : nullptr);
  return true;
}

const AnimationClipData* AnimationTree::resolveDominantBlendSpace2DClip(
    const eastl::string& node_name, float x, float y) const {
  const auto space_it = m_blend_spaces_2d.find(node_name);
  if (space_it == m_blend_spaces_2d.end() || space_it->second.empty()) {
    return nullptr;
  }
  const BlendSpace2DBlend blend = resolveBlendSpace2D(space_it->second, x, y);
  if (blend.point_count <= 0) {
    return nullptr;
  }
  const int dominant = dominantBlendSpace2DIndex(blend);
  return resolveClipForName(
      space_it->second[static_cast<size_t>(dominant)].clip_name);
}

bool AnimationTree::sampleBlendSpace1DOntoSkeletonAt(
    Skeleton& skeleton, const eastl::string& node_name, float scalar,
    float sample_time) {
  const auto space_it = m_blend_spaces.find(node_name);
  if (space_it == m_blend_spaces.end() || space_it->second.empty()) {
    return false;
  }

  const BlendSpaceNeighbor neighbors =
      findBlendSpaceNeighbors(space_it->second, scalar);
  if (neighbors.left == nullptr || neighbors.right == nullptr) {
    return false;
  }

  const AnimationClipData* left_clip =
      resolveClipForName(neighbors.left->clip_name);
  if (left_clip == nullptr) {
    return false;
  }

  if (neighbors.left == neighbors.right) {
    sampleClipOntoSkeleton(skeleton, *left_clip, sample_time);
    return true;
  }

  const AnimationClipData* right_clip =
      resolveClipForName(neighbors.right->clip_name);
  if (right_clip == nullptr) {
    return false;
  }

  blendClipsOntoSkeleton(skeleton, *left_clip, sample_time, *right_clip,
                         sample_time, neighbors.blend_weight);
  return true;
}

bool AnimationTree::sampleBlendSpace2DOntoSkeletonAt(
    Skeleton& skeleton, const eastl::string& node_name, float x, float y,
    float sample_time) {
  const auto space_it = m_blend_spaces_2d.find(node_name);
  if (space_it == m_blend_spaces_2d.end() || space_it->second.empty()) {
    return false;
  }

  const BlendSpace2DBlend blend = resolveBlendSpace2D(space_it->second, x, y);
  if (blend.point_count <= 0) {
    return false;
  }

  const AnimationClipData* clip0 = resolveClipForName(
      space_it->second[static_cast<size_t>(blend.i0)].clip_name);
  if (clip0 == nullptr) {
    return false;
  }

  if (blend.point_count == 1) {
    sampleClipOntoSkeleton(skeleton, *clip0, sample_time);
    return true;
  }

  const AnimationClipData* clip1 = resolveClipForName(
      space_it->second[static_cast<size_t>(blend.i1)].clip_name);
  if (clip1 == nullptr) {
    return false;
  }

  if (blend.point_count == 2) {
    blendClipsOntoSkeleton(skeleton, *clip0, sample_time, *clip1, sample_time,
                           blend.w1);
    return true;
  }

  const AnimationClipData* clip2 = resolveClipForName(
      space_it->second[static_cast<size_t>(blend.i2)].clip_name);
  if (clip2 == nullptr) {
    return false;
  }

  blendThreeClipsOntoSkeleton(skeleton, *clip0, sample_time, blend.w0, *clip1,
                              sample_time, blend.w1, *clip2, sample_time,
                              blend.w2);
  return true;
}

void AnimationTree::sampleStateOntoSkeleton(
    Skeleton& skeleton, const AnimationStateDefinition& state,
    float sample_time) {
  if (state.kind == AnimationStatePlaybackKind::BlendSpace2D) {
    const BlendSpace2DParam param =
        getBlendSpace2DParam(state.blend_space_node);
    if (!sampleBlendSpace2DOntoSkeletonAt(skeleton, state.blend_space_node,
                                          param.x, param.y, sample_time)) {
      skeleton.resetPoseToRest();
    }
    return;
  }
  if (state.kind == AnimationStatePlaybackKind::BlendSpace1D) {
    const float scalar = getBlendSpaceScalar(state.blend_space_node);
    if (!sampleBlendSpace1DOntoSkeletonAt(skeleton, state.blend_space_node,
                                          scalar, sample_time)) {
      skeleton.resetPoseToRest();
    }
    return;
  }
  if (state.kind == AnimationStatePlaybackKind::Blend2) {
    if (!sampleBlend2OntoSkeletonAt(skeleton, state.blend_space_node,
                                    sample_time)) {
      skeleton.resetPoseToRest();
    }
    return;
  }
  if (!state.clip_name.empty()) {
    if (const AnimationClipData* clip = resolveClipForName(state.clip_name)) {
      sampleClipOntoSkeleton(skeleton, *clip, sample_time);
      return;
    }
  }
  skeleton.resetPoseToRest();
}

void AnimationTree::sampleStateMachineBaseOntoSkeleton(Skeleton& skeleton) {
  if (m_crossfade.active) {
    const float alpha = getCrossfadeProgress();
    eastl::vector<BoneTransform> pose_from;
    if (m_crossfade.use_captured_pose) {
      pose_from = m_crossfade.captured_from_pose;
    } else {
      sampleStateOntoSkeleton(skeleton, m_crossfade.from_state_def,
                              m_crossfade.from_sample_time);
      captureSkeletonPoseLocal(skeleton, pose_from);
    }

    eastl::vector<BoneTransform> pose_to;
    const auto to_it = m_states.find(m_current_state_name);
    if (to_it != m_states.end()) {
      sampleStateOntoSkeleton(skeleton, to_it->second, m_sample_time);
      captureSkeletonPoseLocal(skeleton, pose_to);
    } else {
      skeleton.resetPoseToRest();
      captureSkeletonPoseLocal(skeleton, pose_to);
    }

    blendPoseBuffersOntoSkeleton(skeleton, pose_from, pose_to, alpha);
    return;
  }

  if (!m_base_blend_space_2d_node.empty()) {
    const BlendSpace2DParam param =
        getBlendSpace2DParam(m_base_blend_space_2d_node);
    if (sampleBlendSpace2DOntoSkeletonAt(skeleton, m_base_blend_space_2d_node,
                                         param.x, param.y, m_sample_time)) {
      return;
    }
  }

  if (!m_base_blend_space_node.empty()) {
    const float scalar = getBlendSpaceScalar(m_base_blend_space_node);
    if (sampleBlendSpace1DOntoSkeletonAt(skeleton, m_base_blend_space_node,
                                         scalar, m_sample_time)) {
      return;
    }
  }

  if (!m_base_blend2_node.empty()) {
    if (sampleBlend2OntoSkeletonAt(skeleton, m_base_blend2_node,
                                   m_sample_time)) {
      return;
    }
  }

  if (m_sample_clip_name.empty()) {
    return;
  }
  const AnimationClipData* clip = resolveClipForName(m_sample_clip_name);
  if (clip == nullptr) {
    return;
  }
  sampleClipOntoSkeleton(skeleton, *clip, m_sample_time);
}

void AnimationTree::sampleBaseOntoSkeleton(Skeleton& skeleton) {
  if (m_oneshot_active && !m_oneshot_clip_name.empty()) {
    if (const AnimationClipData* clip =
            resolveClipForName(m_oneshot_clip_name)) {
      sampleClipOntoSkeleton(skeleton, *clip, m_oneshot_time);
      return;
    }
  }

  if (m_clip_play_active && !m_clip_play_clip_name.empty()) {
    if (const AnimationClipData* clip =
            resolveClipForName(m_clip_play_clip_name)) {
      sampleClipOntoSkeleton(skeleton, *clip, m_clip_play_time);
      return;
    }
  }

  sampleStateMachineBaseOntoSkeleton(skeleton);
}

void AnimationTree::samplePoseOntoSkeleton(Skeleton& skeleton) {
  BehaviourFrameTimer sample_timer(&BehaviourFrameTrace::anim_sample_ms);
  const bool has_base = m_clip_play_active || m_oneshot_active ||
                        !m_base_blend_space_node.empty() ||
                        !m_base_blend_space_2d_node.empty() ||
                        !m_base_blend2_node.empty() ||
                        !m_sample_clip_name.empty();
  if (!has_base) {
    return;
  }

  sampleBaseOntoSkeleton(skeleton);

  if (m_add2_weight > 0.0f && !m_add2_clip_name.empty()) {
    if (const AnimationClipData* add2_clip =
            resolveClipForName(m_add2_clip_name)) {
      AnimationBoneFilter filter;
      filter.enabled = m_add2_bone_filter_enabled;
      filter.bones = &m_add2_bone_filter;
      applyAdditiveClipOntoSkeleton(
          skeleton, *add2_clip, m_add2_time, m_add2_weight,
          m_add2_bone_filter_enabled ? &filter : nullptr);
    }
  }
}

void AnimationTree::sampleOntoSkeleton(Skeleton& skeleton) {
  if (!m_active) {
    return;
  }

  consumeTimeSeek();
  samplePoseOntoSkeleton(skeleton);
}

void AnimationTree::refreshBoundSkeleton() {
  if (m_sampling_skeleton != nullptr && m_active) {
    samplePoseOntoSkeleton(*m_sampling_skeleton);
    animationPipelineFinalize(*m_sampling_skeleton, m_skeleton_modifier_chain_fn,
                              m_skeleton_modifier_chain_userdata);
    syncPlayerPlaybackClock();
    notifyPlayerPoseApplied();
  }
}

void AnimationTree::sampleBoundSkeleton() {
  if (m_sampling_skeleton != nullptr && m_active) {
    sampleOntoSkeleton(*m_sampling_skeleton);
    animationPipelineFinalize(*m_sampling_skeleton, m_skeleton_modifier_chain_fn,
                              m_skeleton_modifier_chain_userdata);
    syncPlayerPlaybackClock();
    notifyPlayerPoseApplied();
  }
}

void AnimationTree::syncPlayerPlaybackClock() {
  if (m_animation_player == nullptr || !m_active) {
    return;
  }
  m_animation_player->syncTreePlaybackClock(getDominantBasePlaybackPosition(),
                                            getDominantBaseClipLength());
}

void AnimationTree::notifyPlayerPoseApplied() {
  if (m_animation_player == nullptr || !m_active) {
    return;
  }
  m_animation_player->notifyPoseAppliedFromTree();
}

float AnimationTree::getDominantBasePlaybackPosition() const {
  if (m_oneshot_active) {
    return m_oneshot_time;
  }
  if (m_clip_play_active) {
    return m_clip_play_time;
  }
  return m_sample_time;
}

float AnimationTree::getDominantBaseClipLength() const {
  if (m_oneshot_active && !m_oneshot_clip_name.empty()) {
    if (const AnimationClipData* clip =
            resolveClipForName(m_oneshot_clip_name)) {
      return clip->duration;
    }
    return 0.0f;
  }

  if (m_clip_play_active && !m_clip_play_clip_name.empty()) {
    if (const AnimationClipData* clip =
            resolveClipForName(m_clip_play_clip_name)) {
      return clip->duration;
    }
    return 0.0f;
  }

  return getBaseLayerClipLength();
}

float AnimationTree::getBaseLayerClipLength() const {
  if (!m_base_blend_space_2d_node.empty()) {
    const BlendSpace2DParam param =
        getBlendSpace2DParam(m_base_blend_space_2d_node);
    if (const AnimationClipData* clip = resolveDominantBlendSpace2DClip(
            m_base_blend_space_2d_node, param.x, param.y)) {
      return clip->duration;
    }
  }

  if (!m_base_blend_space_node.empty()) {
    const auto space_it = m_blend_spaces.find(m_base_blend_space_node);
    if (space_it != m_blend_spaces.end() && !space_it->second.empty()) {
      const float scalar = getBlendSpaceScalar(m_base_blend_space_node);
      const BlendSpaceNeighbor neighbors =
          findBlendSpaceNeighbors(space_it->second, scalar);
      if (neighbors.left != nullptr) {
        const BlendSpace1DPoint* dominant = neighbors.left;
        if (neighbors.right != nullptr && neighbors.left != neighbors.right &&
            neighbors.blend_weight > 0.5f) {
          dominant = neighbors.right;
        }
        if (const AnimationClipData* clip =
                resolveClipForName(dominant->clip_name)) {
          return clip->duration;
        }
      }
    }
  }

  if (!m_base_blend2_node.empty()) {
    if (const AnimationClipData* clip =
            resolveDominantBlend2Clip(m_base_blend2_node)) {
      return clip->duration;
    }
  }

  if (!m_sample_clip_name.empty()) {
    if (const AnimationClipData* clip =
            resolveClipForName(m_sample_clip_name)) {
      return clip->duration;
    }
  }

  return 0.0f;
}

void AnimationTree::syncPlayerSamplingBlock() {
  if (m_animation_player != nullptr) {
    m_animation_player->setTreeBlocksSampling(m_active);
  }
}

bool AnimationTree::resolveClipGuid(const eastl::string& name,
                                    eastl::string& out_guid) const {
  if (m_animation_player == nullptr) {
    return false;
  }
  return m_animation_player->getClipGuid(name, out_guid);
}

const AnimationClipData* AnimationTree::resolveClipForName(
    const eastl::string& name) const {
  if (m_animation_player == nullptr) {
    return nullptr;
  }
  return m_animation_player->resolveClipForName(name);
}

}  // namespace Blunder
