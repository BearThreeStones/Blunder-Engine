#include "runtime/function/editor/animation_tree_editor_controller.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "runtime/core/object/animation_tree.h"

namespace Blunder {
namespace {

bool parseFiniteFloat(const eastl::string& s, float& out) {
  const size_t b = s.find_first_not_of(" \t\r\n");
  if (b == eastl::string::npos) {
    return false;
  }
  const size_t e = s.find_last_not_of(" \t\r\n");
  const eastl::string trimmed = s.substr(b, e - b + 1);
  char* end_ptr = nullptr;
  const double val = std::strtod(trimmed.c_str(), &end_ptr);
  if (end_ptr == trimmed.c_str() || *end_ptr != '\0' || !std::isfinite(val)) {
    return false;
  }
  out = static_cast<float>(val);
  return true;
}

class ScopedDocTransaction {
 public:
  ScopedDocTransaction(AnimationTreeCanvasDocument& doc,
                       const eastl::string& label)
      : m_doc(doc) {
    m_doc.beginTransaction(label);
  }
  ~ScopedDocTransaction() {
    if (!m_finished) {
      m_doc.cancelTransaction();
    }
  }
  bool commit() {
    m_finished = true;
    return m_doc.endTransaction();
  }
  void cancel() {
    if (!m_finished) {
      m_finished = true;
      m_doc.cancelTransaction();
    }
  }

 private:
  AnimationTreeCanvasDocument& m_doc;
  bool m_finished{false};
};

float clampUnit(float v) {
  if (!std::isfinite(v) || v <= 0.0f) {
    return 0.0f;
  }
  return v >= 1.0f ? 1.0f : v;
}

float normalizeMod(float value, float period) {
  if (period <= 0.0f || !std::isfinite(value)) {
    return 0.0f;
  }
  float m = std::fmod(value, period);
  if (m < 0.0f) {
    m += period;
  }
  return m;
}

eastl::string fmtFloat(float v, int decimals = 2) {
  char buf[48];
  char fmt[16];
  std::snprintf(fmt, sizeof(fmt), "%%.%df", decimals);
  std::snprintf(buf, sizeof(buf), fmt, static_cast<double>(v));
  return eastl::string(buf);
}

eastl::string trimWhitespace(const eastl::string& s) {
  size_t b = 0;
  size_t e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) {
    ++b;
  }
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) {
    --e;
  }
  return s.substr(b, e - b);
}

eastl::vector<eastl::string> parseCsvList(const eastl::string& csv) {
  eastl::vector<eastl::string> out;
  size_t start = 0;
  while (start <= csv.size()) {
    const size_t comma = csv.find(',', start);
    const size_t end = (comma == eastl::string::npos) ? csv.size() : comma;
    const eastl::string item = trimWhitespace(csv.substr(start, end - start));
    if (!item.empty()) {
      out.push_back(item);
    }
    if (comma == eastl::string::npos) {
      break;
    }
    start = comma + 1;
  }
  return out;
}

eastl::string joinCsvList(const eastl::vector<eastl::string>& items) {
  eastl::string out;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) {
      out += ", ";
    }
    out += items[i];
  }
  return out;
}

bool parsePointIndex(const eastl::string& node_id, int& out_index) {
  if (node_id.size() <= 3 || node_id.compare(0, 3, "pt:") != 0) {
    return false;
  }
  char* end_ptr = nullptr;
  const long val = std::strtol(node_id.c_str() + 3, &end_ptr, 10);
  if (end_ptr == nullptr || *end_ptr != '\0' || val < 0) {
    return false;
  }
  out_index = static_cast<int>(val);
  return true;
}

eastl::string makePointNodeId(size_t index) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "pt:%zu", index);
  return eastl::string(buf);
}

const char* compareOpSymbol(const eastl::string& op) {
  if (op == "eq") return "==";
  if (op == "ne") return "!=";
  if (op == "lt") return "<";
  if (op == "le") return "<=";
  if (op == "gt") return ">";
  if (op == "ge") return ">=";
  return op.c_str();
}

eastl::string formatConditionSummary(
    const AnimationTreeTopologyData::TransitionConditionDef& cond,
    const AnimationTreeTopologyData& topology) {
  eastl::string lhs = !cond.param_name.empty() ? cond.param_name : cond.source;
  if (cond.source == "treeParam" && !cond.param_name.empty()) {
    for (const auto& p : topology.tree_params) {
      if (p.name == cond.param_name && p.kind == "trigger") {
        return lhs + " (trigger)";
      }
    }
  }
  eastl::string rhs;
  if (cond.is_bool_predicate) {
    rhs = cond.bool_operand ? "true" : "false";
  } else if (cond.is_int_predicate) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d", cond.int_operand);
    rhs = buf;
  } else {
    rhs = fmtFloat(cond.float_operand, 2);
  }
  return lhs + " " + compareOpSymbol(cond.op) + " " + rhs;
}

eastl::string formatTransitionLabel(
    const AnimationTreeTopologyData::TransitionDef& edge,
    const AnimationTreeTopologyData& topology) {
  eastl::string label;
  if (!edge.conditions.empty()) {
    for (size_t i = 0; i < edge.conditions.size(); ++i) {
      if (i > 0) {
        label += " && ";
      }
      label += formatConditionSummary(edge.conditions[i], topology);
    }
  } else if (!edge.param_name.empty() || edge.source == "add2Weight") {
    AnimationTreeTopologyData::TransitionConditionDef flat;
    flat.source = edge.source;
    flat.param_name = edge.param_name;
    flat.is_bool_predicate = edge.is_bool_predicate;
    flat.op = edge.op;
    flat.float_operand = edge.float_operand;
    flat.bool_operand = edge.bool_operand;
    label = formatConditionSummary(flat, topology);
  }
  if (edge.at_end) {
    if (!label.empty()) {
      label += " ";
    }
    label += "[AtEnd]";
  }
  if (label.empty()) {
    label = "auto";
  }
  return label;
}

eastl::string formatFadeBadge(float fade_duration) {
  if (fade_duration <= 0.0f) {
    return "cut";
  }
  return fmtFloat(fade_duration, 2) + "s";
}

bool weightsEqual(const eastl::vector<AnimationTreeLiveSampleWeight>& a,
                  const eastl::vector<AnimationTreeLiveSampleWeight>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].point_index != b[i].point_index ||
        a[i].clip_name != b[i].clip_name ||
        std::fabs(a[i].weight - b[i].weight) > 1.0e-4f) {
      return false;
    }
  }
  return true;
}

bool liveSnapshotsEqual(const AnimationTreeLiveSnapshot& a,
                        const AnimationTreeLiveSnapshot& b) {
  if (a.valid != b.valid) return false;
  if (!a.valid) return true;
  if (a.tree_active != b.tree_active || a.entity_id != b.entity_id ||
      a.entity_name != b.entity_name || a.asset_guid != b.asset_guid ||
      a.active_state != b.active_state ||
      a.active_state_kind != b.active_state_kind ||
      a.active_state_target != b.active_state_target ||
      std::fabs(a.state_time - b.state_time) > 1.0e-3f ||
      std::fabs(a.state_duration - b.state_duration) > 1.0e-3f) {
    return false;
  }
  if (a.crossfade.in_crossfade != b.crossfade.in_crossfade ||
      a.crossfade.from_state != b.crossfade.from_state ||
      a.crossfade.to_state != b.crossfade.to_state ||
      a.crossfade.from_captured_pose != b.crossfade.from_captured_pose ||
      std::fabs(a.crossfade.fade_progress - b.crossfade.fade_progress) >
          1.0e-3f) {
    return false;
  }
  if (a.oneshot.active != b.oneshot.active ||
      a.oneshot.clip_name != b.oneshot.clip_name ||
      std::fabs(a.oneshot.normalized_progress -
                b.oneshot.normalized_progress) > 1.0e-3f) {
    return false;
  }
  if (a.add2.clip_name != b.add2.clip_name ||
      a.add2.bone_filter_enabled != b.add2.bone_filter_enabled ||
      std::fabs(a.add2.weight - b.add2.weight) > 1.0e-3f) {
    return false;
  }
  if (a.blend_spaces_1d.size() != b.blend_spaces_1d.size()) return false;
  for (size_t i = 0; i < a.blend_spaces_1d.size(); ++i) {
    if (a.blend_spaces_1d[i].node_name != b.blend_spaces_1d[i].node_name ||
        std::fabs(a.blend_spaces_1d[i].cursor - b.blend_spaces_1d[i].cursor) >
            1.0e-3f ||
        !weightsEqual(a.blend_spaces_1d[i].active_weights,
                      b.blend_spaces_1d[i].active_weights)) {
      return false;
    }
  }
  if (a.blend_spaces_2d.size() != b.blend_spaces_2d.size()) return false;
  for (size_t i = 0; i < a.blend_spaces_2d.size(); ++i) {
    if (a.blend_spaces_2d[i].node_name != b.blend_spaces_2d[i].node_name ||
        std::fabs(a.blend_spaces_2d[i].cursor_x -
                  b.blend_spaces_2d[i].cursor_x) > 1.0e-3f ||
        std::fabs(a.blend_spaces_2d[i].cursor_y -
                  b.blend_spaces_2d[i].cursor_y) > 1.0e-3f ||
        !weightsEqual(a.blend_spaces_2d[i].active_weights,
                      b.blend_spaces_2d[i].active_weights)) {
      return false;
    }
  }
  if (a.blend2_nodes.size() != b.blend2_nodes.size()) return false;
  for (size_t i = 0; i < a.blend2_nodes.size(); ++i) {
    if (a.blend2_nodes[i].node_name != b.blend2_nodes[i].node_name ||
        a.blend2_nodes[i].clip_a != b.blend2_nodes[i].clip_a ||
        a.blend2_nodes[i].clip_b != b.blend2_nodes[i].clip_b ||
        std::fabs(a.blend2_nodes[i].amount - b.blend2_nodes[i].amount) >
            1.0e-3f) {
      return false;
    }
  }
  if (a.params.size() != b.params.size()) return false;
  for (size_t i = 0; i < a.params.size(); ++i) {
    if (a.params[i].name != b.params[i].name ||
        a.params[i].kind != b.params[i].kind ||
        a.params[i].bool_value != b.params[i].bool_value ||
        a.params[i].int_value != b.params[i].int_value ||
        std::fabs(a.params[i].float_value - b.params[i].float_value) >
            1.0e-3f) {
      return false;
    }
  }
  return true;
}

const AnimationTreeTopologyData::BlendSpace1DDef* findBs1D(
    const AnimationTreeTopologyData& topo, const eastl::string& name) {
  for (const auto& s : topo.blend_spaces_1d) {
    if (s.node_name == name) return &s;
  }
  return nullptr;
}

const AnimationTreeTopologyData::BlendSpace2DDef* findBs2D(
    const AnimationTreeTopologyData& topo, const eastl::string& name) {
  for (const auto& s : topo.blend_spaces_2d) {
    if (s.node_name == name) return &s;
  }
  return nullptr;
}

const AnimationTreeTopologyData::Blend2Def* findBlend2(
    const AnimationTreeTopologyData& topo, const eastl::string& name) {
  for (const auto& b : topo.blend2_nodes) {
    if (b.node_name == name) return &b;
  }
  return nullptr;
}

const AnimationTreeTopologyData::StateDef* findState(
    const AnimationTreeTopologyData& topo, const eastl::string& name) {
  for (const auto& s : topo.states) {
    if (s.name == name) return &s;
  }
  return nullptr;
}

const AnimationTreeTopologyData::TreeParamDef* findParam(
    const AnimationTreeTopologyData& topo, const eastl::string& name) {
  for (const auto& p : topo.tree_params) {
    if (p.name == name) return &p;
  }
  return nullptr;
}

const AnimationTreeLiveBlendSpace1D* findLiveBs1D(
    const AnimationTreeLiveSnapshot& snap, const eastl::string& name) {
  if (!snap.valid) return nullptr;
  for (const auto& s : snap.blend_spaces_1d) {
    if (s.node_name == name) return &s;
  }
  return nullptr;
}

const AnimationTreeLiveBlendSpace2D* findLiveBs2D(
    const AnimationTreeLiveSnapshot& snap, const eastl::string& name) {
  if (!snap.valid) return nullptr;
  for (const auto& s : snap.blend_spaces_2d) {
    if (s.node_name == name) return &s;
  }
  return nullptr;
}

const AnimationTreeLiveBlend2* findLiveBlend2(
    const AnimationTreeLiveSnapshot& snap, const eastl::string& name) {
  if (!snap.valid) return nullptr;
  for (const auto& b : snap.blend2_nodes) {
    if (b.node_name == name) return &b;
  }
  return nullptr;
}

float findLiveWeight(const eastl::vector<AnimationTreeLiveSampleWeight>& ws,
                     size_t pt_idx) {
  for (const auto& w : ws) {
    if (w.point_index == pt_idx) {
      return w.weight;
    }
  }
  return 0.0f;
}

bool isBaseNodeId(const AnimationTreeTopologyData& topo,
                  const eastl::string& node_id) {
  return (!topo.base_blend_space_node.empty() &&
          topo.base_blend_space_node == node_id) ||
         (!topo.base_blend_space_2d_node.empty() &&
          topo.base_blend_space_2d_node == node_id) ||
         (!topo.base_blend2_node.empty() && topo.base_blend2_node == node_id);
}

eastl::string buildBezierSvgPath(float x0, float y0, float c1x, float c1y,
                                 float c2x, float c2y, float x3, float y3,
                                 float ox, float oy) {
  char buf[256];
  std::snprintf(buf, sizeof(buf),
                "M %.2f %.2f C %.2f %.2f %.2f %.2f %.2f %.2f",
                static_cast<double>(x0 - ox), static_cast<double>(y0 - oy),
                static_cast<double>(c1x - ox), static_cast<double>(c1y - oy),
                static_cast<double>(c2x - ox), static_cast<double>(c2y - oy),
                static_cast<double>(x3 - ox), static_cast<double>(y3 - oy));
  return eastl::string(buf);
}

eastl::string buildArrowHeadSvg(float tip_x, float tip_y, float dir_x,
                                float dir_y, float size, float ox, float oy) {
  const float len = std::sqrt(dir_x * dir_x + dir_y * dir_y);
  const float nx = len > 1.0e-4f ? dir_x / len : 1.0f;
  const float ny = len > 1.0e-4f ? dir_y / len : 0.0f;
  const float px = -ny;
  const float py = nx;
  const float back_x = tip_x - nx * size;
  const float back_y = tip_y - ny * size;
  const float half_w = size * 0.55f;
  char buf[192];
  std::snprintf(buf, sizeof(buf),
                "M %.2f %.2f L %.2f %.2f L %.2f %.2f Z",
                static_cast<double>(tip_x - ox),
                static_cast<double>(tip_y - oy),
                static_cast<double>(back_x + px * half_w - ox),
                static_cast<double>(back_y + py * half_w - oy),
                static_cast<double>(back_x - px * half_w - ox),
                static_cast<double>(back_y - py * half_w - oy));
  return eastl::string(buf);
}

}  // namespace

AnimationTreeEditorController::AnimationTreeEditorController(
    AnimationTreeCanvasDocument* doc)
    : m_doc(doc) {}

void AnimationTreeEditorController::setDocument(
    AnimationTreeCanvasDocument* doc) {
  m_doc = doc;
  m_drag_active = false;
  m_wire_active = false;
  m_selection = AnimationTreeSelection{AnimationTreeSelectionKind::Root, {}, -1};
  reconcileSelection();
  bumpRevision();
}

void AnimationTreeEditorController::bumpRevision() { ++m_revision; }

void AnimationTreeEditorController::setViewportSize(float width, float height) {
  const float w = std::max(1.0f, width);
  const float h = std::max(1.0f, height);
  if (std::fabs(m_view.viewport_width - w) > 0.5f ||
      std::fabs(m_view.viewport_height - h) > 0.5f) {
    m_view.viewport_width = w;
    m_view.viewport_height = h;
    bumpRevision();
  }
}

void AnimationTreeEditorController::panByScreenDelta(float dx, float dy) {
  if (std::fabs(dx) < 1.0e-4f && std::fabs(dy) < 1.0e-4f) {
    return;
  }
  m_view.pan_x += dx;
  m_view.pan_y += dy;
  bumpRevision();
}

void AnimationTreeEditorController::worldToScreen(float wx, float wy,
                                                  float& out_sx,
                                                  float& out_sy) const {
  out_sx = wx * m_view.zoom + m_view.pan_x;
  out_sy = wy * m_view.zoom + m_view.pan_y;
}

void AnimationTreeEditorController::screenToWorld(float sx, float sy,
                                                  float& out_wx,
                                                  float& out_wy) const {
  const float z = m_view.zoom > 1.0e-4f ? m_view.zoom : 1.0f;
  out_wx = (sx - m_view.pan_x) / z;
  out_wy = (sy - m_view.pan_y) / z;
}

void AnimationTreeEditorController::zoomAtCursor(float wheel_delta,
                                                 float cursor_sx,
                                                 float cursor_sy) {
  if (std::fabs(wheel_delta) < 1.0e-5f) {
    return;
  }
  float wx = 0.0f;
  float wy = 0.0f;
  screenToWorld(cursor_sx, cursor_sy, wx, wy);

  // Normalize button-like +/-1.0 wheel steps vs pixel/120 trackpad deltas.
  float factor = 1.0f;
  if (std::fabs(wheel_delta) >= 20.0f) {
    const float steps = std::clamp(wheel_delta / 120.0f, -3.0f, 3.0f);
    factor = std::pow(1.0f + k_zoom_wheel_step, steps);
  } else {
    factor = wheel_delta > 0.0f ? (1.0f + k_zoom_wheel_step)
                                : (1.0f / (1.0f + k_zoom_wheel_step));
  }

  const float new_zoom = std::clamp(m_view.zoom * factor, k_min_zoom, k_max_zoom);
  m_view.zoom = new_zoom;
  m_view.pan_x = cursor_sx - wx * new_zoom;
  m_view.pan_y = cursor_sy - wy * new_zoom;
  bumpRevision();
}

void AnimationTreeEditorController::fitToView() {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    resetView();
    return;
  }
  const AnimationTreeCanvasLayout layout = buildCanvasLayout();
  float min_wx = 0.0f;
  float min_wy = 0.0f;
  float max_wx = 320.0f;
  float max_wy = 200.0f;
  bool have_bounds = false;

  const auto include_box = [&](float x0, float y0, float x1, float y1) {
    if (!have_bounds) {
      min_wx = x0;
      min_wy = y0;
      max_wx = x1;
      max_wy = y1;
      have_bounds = true;
    } else {
      min_wx = std::min(min_wx, x0);
      min_wy = std::min(min_wy, y0);
      max_wx = std::max(max_wx, x1);
      max_wy = std::max(max_wy, y1);
    }
  };

  if (layout.sub_graph_kind == AnimationTreeSubGraphKind::BlendSpace1D) {
    include_box(k_bs1d_domain_x0 - 40.0f, k_bs1d_domain_y0 - 40.0f,
                k_bs1d_domain_x1 + 40.0f, k_bs1d_domain_y1 + 40.0f);
  } else if (layout.sub_graph_kind == AnimationTreeSubGraphKind::BlendSpace2D) {
    include_box(k_bs2d_domain_x0 - 40.0f, k_bs2d_domain_y0 - 40.0f,
                k_bs2d_domain_x1 + 40.0f, k_bs2d_domain_y1 + 40.0f);
  }

  for (const auto& node : layout.nodes) {
    const float w = (node.kind == AnimationTreeVisualNodeKind::BlendPoint1D ||
                     node.kind == AnimationTreeVisualNodeKind::BlendPoint2D)
                        ? k_point_node_width
                        : k_node_width;
    const float h = (node.kind == AnimationTreeVisualNodeKind::BlendPoint1D ||
                     node.kind == AnimationTreeVisualNodeKind::BlendPoint2D)
                        ? k_point_node_height
                        : k_node_height;
    include_box(node.world_x, node.world_y, node.world_x + w, node.world_y + h);
  }

  if (!have_bounds) {
    resetView();
    return;
  }

  constexpr float k_pad = 48.0f;
  const float box_w = std::max(100.0f, max_wx - min_wx);
  const float box_h = std::max(80.0f, max_wy - min_wy);
  const float avail_w = std::max(120.0f, m_view.viewport_width - k_pad * 2.0f);
  const float avail_h = std::max(100.0f, m_view.viewport_height - k_pad * 2.0f);

  const float fit_zoom =
      std::clamp(std::min(avail_w / box_w, avail_h / box_h), k_min_zoom, 1.35f);
  const float center_wx = (min_wx + max_wx) * 0.5f;
  const float center_wy = (min_wy + max_wy) * 0.5f;
  m_view.zoom = fit_zoom;
  m_view.pan_x = m_view.viewport_width * 0.5f - center_wx * fit_zoom;
  m_view.pan_y = m_view.viewport_height * 0.5f - center_wy * fit_zoom;
  bumpRevision();
}

void AnimationTreeEditorController::resetView() {
  m_view.zoom = 1.0f;
  m_view.pan_x = k_default_pan_x;
  m_view.pan_y = k_default_pan_y;
  bumpRevision();
}

AnimationTreeGridMetrics AnimationTreeEditorController::buildGridMetrics()
    const {
  AnimationTreeGridMetrics m;
  float minor_w = 24.0f;
  while (minor_w * m_view.zoom < 12.0f && minor_w < 1024.0f) {
    minor_w *= 2.0f;
  }
  const float major_w = minor_w * 5.0f;
  m.minor_step_world = minor_w;
  m.major_step_world = major_w;
  m.minor_step_screen = minor_w * m_view.zoom;
  m.major_step_screen = major_w * m_view.zoom;
  m.offset_x = normalizeMod(m_view.pan_x, m.minor_step_screen);
  m.offset_y = normalizeMod(m_view.pan_y, m.minor_step_screen);

  const float vp_w = std::max(1.0f, m_view.viewport_width);
  const float vp_h = std::max(1.0f, m_view.viewport_height);
  char seg[96];

  for (float x = m.offset_x; x <= vp_w; x += m.minor_step_screen) {
    std::snprintf(seg, sizeof(seg), "M %.1f 0 L %.1f %.1f ",
                  static_cast<double>(x), static_cast<double>(x),
                  static_cast<double>(vp_h));
    m.minor_svg_commands += seg;
  }
  for (float y = m.offset_y; y <= vp_h; y += m.minor_step_screen) {
    std::snprintf(seg, sizeof(seg), "M 0 %.1f L %.1f %.1f ",
                  static_cast<double>(y), static_cast<double>(vp_w),
                  static_cast<double>(y));
    m.minor_svg_commands += seg;
  }

  const float maj_ox = normalizeMod(m_view.pan_x, m.major_step_screen);
  const float maj_oy = normalizeMod(m_view.pan_y, m.major_step_screen);
  for (float x = maj_ox; x <= vp_w; x += m.major_step_screen) {
    std::snprintf(seg, sizeof(seg), "M %.1f 0 L %.1f %.1f ",
                  static_cast<double>(x), static_cast<double>(x),
                  static_cast<double>(vp_h));
    m.major_svg_commands += seg;
  }
  for (float y = maj_oy; y <= vp_h; y += m.major_step_screen) {
    std::snprintf(seg, sizeof(seg), "M 0 %.1f L %.1f %.1f ",
                  static_cast<double>(y), static_cast<double>(vp_w),
                  static_cast<double>(y));
    m.major_svg_commands += seg;
  }
  return m;
}

bool AnimationTreeEditorController::lookupWorldPosition(
    const eastl::string& node_id, float& out_wx, float& out_wy) const {
  if (m_doc == nullptr) {
    return false;
  }
  for (const auto& entry : m_doc->topology().canvas_layout) {
    if (entry.node_id == node_id) {
      out_wx = entry.x;
      out_wy = entry.y;
      return true;
    }
  }
  return false;
}

eastl::string AnimationTreeEditorController::makeUniqueName(
    const char* prefix) const {
  if (m_doc == nullptr) {
    return eastl::string(prefix) + "_1";
  }
  const auto& topo = m_doc->topology();
  auto exists = [&](const eastl::string& candidate) {
    if (candidate == "StateMachine" || candidate == "Output" ||
        candidate == "OneShot" || candidate == "Add2" ||
        candidate == "TimeSeek") {
      return true;
    }
    return findState(topo, candidate) != nullptr ||
           findBs1D(topo, candidate) != nullptr ||
           findBs2D(topo, candidate) != nullptr ||
           findBlend2(topo, candidate) != nullptr ||
           findParam(topo, candidate) != nullptr;
  };
  char buf[96];
  for (int i = 1; i < 10000; ++i) {
    std::snprintf(buf, sizeof(buf), "%s_%d", prefix, i);
    eastl::string candidate(buf);
    if (!exists(candidate)) {
      return candidate;
    }
  }
  return eastl::string(prefix) + "_new";
}

void AnimationTreeEditorController::emitEdgeGeometry(
    AnimationTreeProjectedEdge& edge, float x0, float y0, float x3, float y3,
    float bow_offset) const {
  const float dx = x3 - x0;
  const float dy = y3 - y0;
  const float dist = std::sqrt(dx * dx + dy * dy);
  const float ctrl_len = std::clamp(std::fabs(dx) * 0.45f, 44.0f, 160.0f) *
                         std::clamp(m_view.zoom, 0.5f, 1.5f);

  // Unit perpendicular for bowing opposite / parallel transitions cleanly.
  float perp_x = 0.0f;
  float perp_y = -1.0f;
  if (dist > 1.0e-3f) {
    perp_x = -dy / dist;
    perp_y = dx / dist;
  }

  const float c1x = x0 + ctrl_len + perp_x * bow_offset;
  const float c1y = y0 + perp_y * bow_offset;
  const float c2x = x3 - ctrl_len + perp_x * bow_offset;
  const float c2y = y3 + perp_y * bow_offset;

  // Approximate cubic Bezier midpoint at t = 0.5.
  edge.mid_x = 0.125f * x0 + 0.375f * c1x + 0.375f * c2x + 0.125f * x3;
  edge.mid_y = 0.125f * y0 + 0.375f * c1y + 0.375f * c2y + 0.125f * y3;

  const float arrow_size = std::clamp(9.0f * m_view.zoom, 6.0f, 12.0f);
  const float pad = arrow_size + 10.0f;
  const float min_x = std::min({x0, c1x, c2x, x3}) - pad;
  const float min_y = std::min({y0, c1y, c2y, y3}) - pad;
  const float max_x = std::max({x0, c1x, c2x, x3}) + pad;
  const float max_y = std::max({y0, c1y, c2y, y3}) + pad;

  edge.bbox_x = min_x;
  edge.bbox_y = min_y;
  edge.bbox_w = std::max(1.0f, max_x - min_x);
  edge.bbox_h = std::max(1.0f, max_y - min_y);
  edge.svg_commands =
      buildBezierSvgPath(x0, y0, c1x, c1y, c2x, c2y, x3, y3, min_x, min_y);
  edge.arrow_svg_commands = buildArrowHeadSvg(
      x3, y3, x3 - c2x, y3 - c2y, arrow_size, min_x, min_y);
}

void AnimationTreeEditorController::projectRootPipeline(
    AnimationTreeCanvasLayout& out) const {
  const auto& topo = m_doc->topology();
  const float nw = k_node_width * m_view.zoom;
  const float nh = k_node_height * m_view.zoom;

  auto push_node = [&](const eastl::string& id, const eastl::string& title,
                       const eastl::string& subtitle, const char* badge,
                       AnimationTreeVisualNodeKind kind, float def_wx,
                       float def_wy, bool can_drill, bool deletable,
                       bool renamable, AnimationTreeSelectionKind sel_kind) {
    AnimationTreeProjectedNode n;
    n.node_id = id;
    n.display_title = title;
    n.subtitle = subtitle;
    n.kind_badge = badge;
    n.kind = kind;
    n.can_drill_down = can_drill;
    n.deletable = deletable;
    n.renamable = renamable;
    n.selected =
        (m_selection.kind == sel_kind &&
         (sel_kind == AnimationTreeSelectionKind::StateMachine ||
          sel_kind == AnimationTreeSelectionKind::OneShot ||
          sel_kind == AnimationTreeSelectionKind::Add2 ||
          sel_kind == AnimationTreeSelectionKind::TimeSeek ||
          m_selection.primary_id == id));
    n.world_x = def_wx;
    n.world_y = def_wy;
    (void)lookupWorldPosition(id, n.world_x, n.world_y);
    worldToScreen(n.world_x, n.world_y, n.screen_x, n.screen_y);
    n.screen_w = nw;
    n.screen_h = nh;
    out.nodes.push_back(n);
    return out.nodes.size() - 1;
  };

  auto push_port = [&](size_t node_idx, const char* port_name, bool is_output,
                       AnimationTreePortType type, float y_frac) {
    const auto& n = out.nodes[node_idx];
    AnimationTreeProjectedPort p;
    p.node_id = n.node_id;
    p.port_name = port_name;
    p.is_output = is_output;
    p.port_type = type;
    p.screen_x = is_output ? (n.screen_x + n.screen_w) : n.screen_x;
    p.screen_y = n.screen_y + n.screen_h * y_frac;
    if (m_wire_active) {
      AnimationTreePortRef ref{p.node_id, p.port_name, p.is_output, p.port_type};
      p.is_wire_source = (ref == m_wire_source);
      p.is_compatible_target = !p.is_wire_source && canConnectPorts(m_wire_source, ref);
    }
    out.ports.push_back(p);
  };

  float col0_y = 40.0f;
  // StateMachine node is always present in RootPipeline.
  {
    char sub[128];
    std::snprintf(sub, sizeof(sub), "%zu states \xC2\xB7 start: %s",
                  topo.states.size(),
                  topo.start_state.empty() ? "-" : topo.start_state.c_str());
    const size_t idx = push_node(
        "StateMachine", "StateMachine", sub, "SM",
        AnimationTreeVisualNodeKind::StateMachine, 40.0f, col0_y, true, false,
        false, AnimationTreeSelectionKind::StateMachine);
    if (m_live_snapshot.valid && !m_live_snapshot.active_state.empty()) {
      out.nodes[idx].live_active = true;
      out.nodes[idx].live_progress = m_live_snapshot.state_normalized_progress;
      out.nodes[idx].live_badge = m_live_snapshot.active_state;
    }
    push_port(idx, "Pose", true, AnimationTreePortType::Pose, 0.5f);
    col0_y += 110.0f;
  }

  for (const auto& bs1 : topo.blend_spaces_1d) {
    eastl::string sub = "range [" + fmtFloat(bs1.min_scalar, 1) + ", " +
                        fmtFloat(bs1.max_scalar, 1) + "]";
    if (isBaseNodeId(topo, bs1.node_name)) {
      sub += " \xC2\xB7 BASE";
    }
    const size_t idx = push_node(
        bs1.node_name, bs1.node_name, sub, "BS1D",
        AnimationTreeVisualNodeKind::BlendSpace1D, 40.0f, col0_y, true, true,
        true, AnimationTreeSelectionKind::BlendSpace1D);
    if (const auto* live = findLiveBs1D(m_live_snapshot, bs1.node_name)) {
      out.nodes[idx].live_active = true;
      out.nodes[idx].live_badge = "x=" + fmtFloat(live->cursor, 2);
    }
    push_port(idx, "Pose", true, AnimationTreePortType::Pose, 0.5f);
    col0_y += 110.0f;
  }

  for (const auto& bs2 : topo.blend_spaces_2d) {
    eastl::string sub = "X[" + fmtFloat(bs2.min_x, 1) + "," +
                        fmtFloat(bs2.max_x, 1) + "] Y[" +
                        fmtFloat(bs2.min_y, 1) + "," +
                        fmtFloat(bs2.max_y, 1) + "]";
    if (isBaseNodeId(topo, bs2.node_name)) {
      sub += " \xC2\xB7 BASE";
    }
    const size_t idx = push_node(
        bs2.node_name, bs2.node_name, sub, "BS2D",
        AnimationTreeVisualNodeKind::BlendSpace2D, 40.0f, col0_y, true, true,
        true, AnimationTreeSelectionKind::BlendSpace2D);
    if (const auto* live = findLiveBs2D(m_live_snapshot, bs2.node_name)) {
      out.nodes[idx].live_active = true;
      out.nodes[idx].live_badge = "(" + fmtFloat(live->cursor_x, 2) + ", " +
                                  fmtFloat(live->cursor_y, 2) + ")";
    }
    push_port(idx, "Pose", true, AnimationTreePortType::Pose, 0.5f);
    col0_y += 110.0f;
  }

  for (const auto& b2 : topo.blend2_nodes) {
    eastl::string sub = b2.clip_a + " / " + b2.clip_b;
    if (isBaseNodeId(topo, b2.node_name)) {
      sub += " \xC2\xB7 BASE";
    }
    const size_t idx = push_node(
        b2.node_name, b2.node_name, sub, "B2",
        AnimationTreeVisualNodeKind::Blend2, 40.0f, col0_y, true, true, true,
        AnimationTreeSelectionKind::Blend2);
    if (const auto* live = findLiveBlend2(m_live_snapshot, b2.node_name)) {
      out.nodes[idx].live_active = true;
      out.nodes[idx].live_progress = clampUnit(live->amount);
      out.nodes[idx].live_badge = "amt=" + fmtFloat(live->amount, 2);
    }
    push_port(idx, "ClipA", false, AnimationTreePortType::Clip, 0.35f);
    push_port(idx, "ClipB", false, AnimationTreePortType::Clip, 0.70f);
    push_port(idx, "Pose", true, AnimationTreePortType::Pose, 0.5f);
    col0_y += 110.0f;
  }

  eastl::vector<eastl::string> chain;
  eastl::string base_node_id = "StateMachine";
  if (!topo.base_blend2_node.empty()) {
    base_node_id = topo.base_blend2_node;
  } else if (!topo.base_blend_space_2d_node.empty()) {
    base_node_id = topo.base_blend_space_2d_node;
  } else if (!topo.base_blend_space_node.empty()) {
    base_node_id = topo.base_blend_space_node;
  }
  chain.push_back(base_node_id);

  if (!topo.oneshot_clip.empty()) {
    const size_t idx = push_node(
        "OneShot", "OneShot", topo.oneshot_clip, "1S",
        AnimationTreeVisualNodeKind::OneShot, 310.0f, 40.0f, false, true, false,
        AnimationTreeSelectionKind::OneShot);
    if (m_live_snapshot.valid && m_live_snapshot.oneshot.active) {
      out.nodes[idx].live_pulse = true;
      out.nodes[idx].live_progress = m_live_snapshot.oneshot.normalized_progress;
      out.nodes[idx].live_badge = m_live_snapshot.oneshot.clip_name;
    }
    push_port(idx, "Base", false, AnimationTreePortType::Pose, 0.5f);
    push_port(idx, "Pose", true, AnimationTreePortType::Pose, 0.5f);
    chain.push_back("OneShot");
  }

  if (!topo.add2_clip.empty()) {
    const size_t idx = push_node(
        "Add2", "Add2", topo.add2_clip, "ADD2",
        AnimationTreeVisualNodeKind::Add2, 540.0f, 40.0f, false, true, false,
        AnimationTreeSelectionKind::Add2);
    if (m_live_snapshot.valid && m_live_snapshot.add2.weight > 0.001f) {
      out.nodes[idx].live_active = true;
      out.nodes[idx].live_progress = clampUnit(m_live_snapshot.add2.weight);
      out.nodes[idx].live_badge = "w=" + fmtFloat(m_live_snapshot.add2.weight, 2);
    }
    push_port(idx, "Base", false, AnimationTreePortType::Pose, 0.5f);
    push_port(idx, "Pose", true, AnimationTreePortType::Pose, 0.5f);
    chain.push_back("Add2");
  }

  if (topo.time_seek_explicit_elapse) {
    const size_t idx = push_node(
        "TimeSeek", "TimeSeek", "explicit elapse", "SEEK",
        AnimationTreeVisualNodeKind::TimeSeek, 760.0f, 40.0f, false, true,
        false, AnimationTreeSelectionKind::TimeSeek);
    push_port(idx, "Base", false, AnimationTreePortType::Pose, 0.5f);
    push_port(idx, "Pose", true, AnimationTreePortType::Pose, 0.5f);
    chain.push_back("TimeSeek");
  }

  {
    const size_t idx = push_node(
        "Output", "Output", "Pose Sink", "OUT",
        AnimationTreeVisualNodeKind::Output, 960.0f, 40.0f, false, false, false,
        AnimationTreeSelectionKind::None);
    push_port(idx, "Pose", false, AnimationTreePortType::Pose, 0.5f);
    chain.push_back("Output");
  }

  auto find_port_pos = [&](const eastl::string& node_id, const char* port_name,
                           bool is_output, float& out_x, float& out_y) {
    for (auto& p : out.ports) {
      if (p.node_id == node_id && p.port_name == port_name &&
          p.is_output == is_output) {
        out_x = p.screen_x;
        out_y = p.screen_y;
        p.connected = true;
        return true;
      }
    }
    return false;
  };

  for (size_t i = 0; i + 1 < chain.size(); ++i) {
    const eastl::string& from_id = chain[i];
    const eastl::string& to_id = chain[i + 1];
    const char* to_port = (to_id == "Output") ? "Pose" : "Base";
    float x0 = 0.0f, y0 = 0.0f, x3 = 0.0f, y3 = 0.0f;
    if (!find_port_pos(from_id, "Pose", true, x0, y0) ||
        !find_port_pos(to_id, to_port, false, x3, y3)) {
      continue;
    }
    AnimationTreeProjectedEdge e;
    e.edge_index = -1;
    e.from_node_id = from_id;
    e.from_port = "Pose";
    e.to_node_id = to_id;
    e.to_port = to_port;
    e.label = (i == 0) ? "Base" : "";
    e.is_transition = false;
    e.deletable = (i == 0 && from_id != "StateMachine");
    emitEdgeGeometry(e, x0, y0, x3, y3, 0.0f);
    out.edges.push_back(e);
  }
}

void AnimationTreeEditorController::projectStateMachine(
    AnimationTreeCanvasLayout& out) const {
  const auto& topo = m_doc->topology();
  const float nw = k_node_width * m_view.zoom;
  const float nh = k_node_height * m_view.zoom;

  const size_t cols = 3;
  for (size_t i = 0; i < topo.states.size(); ++i) {
    const auto& st = topo.states[i];
    AnimationTreeProjectedNode n;
    n.node_id = st.name;
    n.display_title = st.name;
    n.kind = AnimationTreeVisualNodeKind::State;
    n.is_start_state = (st.name == topo.start_state);
    n.selected = (m_selection.kind == AnimationTreeSelectionKind::State &&
                  m_selection.primary_id == st.name);
    n.deletable = true;
    n.renamable = true;
    if (st.kind == "clip") {
      n.subtitle = st.clip_name.empty() ? "(no clip)" : st.clip_name;
      n.kind_badge = "CLIP";
      n.can_drill_down = false;
    } else if (st.kind == "blendSpace1D") {
      n.subtitle = st.blend_space_node;
      n.kind_badge = "BS1D";
      n.can_drill_down = !st.blend_space_node.empty();
    } else if (st.kind == "blendSpace2D") {
      n.subtitle = st.blend_space_node;
      n.kind_badge = "BS2D";
      n.can_drill_down = !st.blend_space_node.empty();
    } else if (st.kind == "blend2") {
      n.subtitle = st.blend_space_node;
      n.kind_badge = "B2";
      n.can_drill_down = !st.blend_space_node.empty();
    } else {
      n.subtitle = st.clip_name;
      n.kind_badge = "STATE";
    }

    n.world_x = 40.0f + static_cast<float>(i % cols) * 280.0f;
    n.world_y = 40.0f + static_cast<float>(i / cols) * 140.0f;
    (void)lookupWorldPosition(st.name, n.world_x, n.world_y);
    worldToScreen(n.world_x, n.world_y, n.screen_x, n.screen_y);
    n.screen_w = nw;
    n.screen_h = nh;

    if (m_live_snapshot.valid) {
      if (m_live_snapshot.active_state == st.name) {
        n.live_active = true;
        n.live_progress = m_live_snapshot.state_normalized_progress;
        n.live_badge = fmtFloat(m_live_snapshot.state_time, 2) + "s / " +
                       fmtFloat(m_live_snapshot.state_duration, 2) + "s";
      }
      if (m_live_snapshot.crossfade.in_crossfade &&
          m_live_snapshot.crossfade.to_state == st.name) {
        n.live_pulse = true;
      }
    }
    out.nodes.push_back(n);

    AnimationTreeProjectedPort pin;
    pin.node_id = st.name;
    pin.port_name = "In";
    pin.is_output = false;
    pin.port_type = AnimationTreePortType::Transition;
    pin.screen_x = n.screen_x;
    pin.screen_y = n.screen_y + n.screen_h * 0.5f;
    if (m_wire_active) {
      AnimationTreePortRef ref{pin.node_id, pin.port_name, false,
                               AnimationTreePortType::Transition};
      pin.is_wire_source = (ref == m_wire_source);
      pin.is_compatible_target =
          !pin.is_wire_source && canConnectPorts(m_wire_source, ref);
    }
    out.ports.push_back(pin);

    AnimationTreeProjectedPort pout;
    pout.node_id = st.name;
    pout.port_name = "Out";
    pout.is_output = true;
    pout.port_type = AnimationTreePortType::Transition;
    pout.screen_x = n.screen_x + n.screen_w;
    pout.screen_y = n.screen_y + n.screen_h * 0.5f;
    if (m_wire_active) {
      AnimationTreePortRef ref{pout.node_id, pout.port_name, true,
                               AnimationTreePortType::Transition};
      pout.is_wire_source = (ref == m_wire_source);
      pout.is_compatible_target =
          !pout.is_wire_source && canConnectPorts(m_wire_source, ref);
    }
    out.ports.push_back(pout);
  }

  auto find_state_port = [&](const eastl::string& state_name, bool is_output,
                             float& out_x, float& out_y) {
    for (auto& p : out.ports) {
      if (p.node_id == state_name && p.is_output == is_output) {
        out_x = p.screen_x;
        out_y = p.screen_y;
        p.connected = true;
        return true;
      }
    }
    return false;
  };

  for (size_t i = 0; i < topo.transitions.size(); ++i) {
    const auto& tr = topo.transitions[i];
    float x0 = 0.0f, y0 = 0.0f, x3 = 0.0f, y3 = 0.0f;
    if (!find_state_port(tr.from_state, true, x0, y0) ||
        !find_state_port(tr.to_state, false, x3, y3)) {
      continue;
    }

    bool has_opposite = false;
    int parallel_idx = 0;
    for (size_t j = 0; j < topo.transitions.size(); ++j) {
      const auto& other = topo.transitions[j];
      if (other.from_state == tr.to_state && other.to_state == tr.from_state) {
        has_opposite = true;
      }
      if (j < i && other.from_state == tr.from_state &&
          other.to_state == tr.to_state) {
        ++parallel_idx;
      }
    }

    float bow = 0.0f;
    if (has_opposite) {
      bow += 28.0f * m_view.zoom;
    }
    if (parallel_idx > 0) {
      bow += static_cast<float>(parallel_idx) * 26.0f * m_view.zoom;
    }
    if (tr.from_state == tr.to_state) {
      bow -= 64.0f * m_view.zoom;
    }

    AnimationTreeProjectedEdge e;
    e.edge_index = static_cast<int>(i);
    e.from_node_id = tr.from_state;
    e.from_port = "Out";
    e.to_node_id = tr.to_state;
    e.to_port = "In";
    e.label = formatTransitionLabel(tr, topo);
    e.fade_badge = formatFadeBadge(tr.fade_duration);
    e.priority = tr.priority;
    e.is_transition = true;
    e.selected = (m_selection.kind == AnimationTreeSelectionKind::Transition &&
                  m_selection.index == static_cast<int>(i));
    e.deletable = true;

    if (m_live_snapshot.valid && m_live_snapshot.crossfade.in_crossfade &&
        m_live_snapshot.crossfade.from_state == tr.from_state &&
        m_live_snapshot.crossfade.to_state == tr.to_state) {
      e.live_active_crossfade = true;
      e.live_crossfade_progress = m_live_snapshot.crossfade.fade_progress;
      e.live_from_captured_pose = m_live_snapshot.crossfade.from_captured_pose;
    }

    emitEdgeGeometry(e, x0, y0, x3, y3, bow);
    out.edges.push_back(e);
  }
}

void AnimationTreeEditorController::projectBlendSpace1D(
    AnimationTreeCanvasLayout& out, const eastl::string& space_name) const {
  const auto* space = findBs1D(m_doc->topology(), space_name);
  if (space == nullptr) {
    return;
  }

  const float min_s = space->min_scalar;
  const float max_s = (space->max_scalar > min_s) ? space->max_scalar : min_s + 1.0f;
  const float span = max_s - min_s;
  const float domain_w = k_bs1d_domain_x1 - k_bs1d_domain_x0;
  const float domain_h = k_bs1d_domain_y1 - k_bs1d_domain_y0;

  auto& ov = out.blend_space_overlay;
  ov.visible = true;
  ov.is_2d = false;
  ov.node_name = space->node_name;
  ov.min_x = min_s;
  ov.max_x = max_s;
  worldToScreen(k_bs1d_domain_x0, k_bs1d_domain_y0, ov.domain_screen_x,
                ov.domain_screen_y);
  ov.domain_screen_w = domain_w * m_view.zoom;
  ov.domain_screen_h = domain_h * m_view.zoom;

  const auto* live = findLiveBs1D(m_live_snapshot, space->node_name);
  if (live != nullptr) {
    const float t = std::clamp((live->cursor - min_s) / span, 0.0f, 1.0f);
    ov.has_live_cursor = true;
    ov.live_cursor_val_x = live->cursor;
    const float cwx = k_bs1d_domain_x0 + t * domain_w;
    worldToScreen(cwx, (k_bs1d_domain_y0 + k_bs1d_domain_y1) * 0.5f,
                  ov.live_cursor_screen_x, ov.live_cursor_screen_y);
  }

  const float pw = k_point_node_width * m_view.zoom;
  const float ph = k_point_node_height * m_view.zoom;
  for (size_t i = 0; i < space->points.size(); ++i) {
    const auto& pt = space->points[i];
    const float t = std::clamp((pt.scalar - min_s) / span, 0.0f, 1.0f);
    AnimationTreeProjectedNode n;
    n.node_id = makePointNodeId(i);
    n.display_title = pt.clip_name.empty() ? "(clip)" : pt.clip_name;
    n.subtitle = fmtFloat(pt.scalar, 2);
    n.kind_badge = "PT";
    n.kind = AnimationTreeVisualNodeKind::BlendPoint1D;
    n.point_index = static_cast<int>(i);
    n.selected =
        (m_selection.kind == AnimationTreeSelectionKind::BlendPoint1D &&
         m_selection.primary_id == space->node_name &&
         m_selection.index == static_cast<int>(i));
    n.can_drill_down = false;
    n.deletable = true;
    n.renamable = false;
    n.world_x = k_bs1d_domain_x0 + t * domain_w - k_point_node_width * 0.5f;
    n.world_y = 170.0f - k_point_node_height * 0.5f;
    worldToScreen(n.world_x, n.world_y, n.screen_x, n.screen_y);
    n.screen_w = pw;
    n.screen_h = ph;
    if (live != nullptr) {
      const float w = findLiveWeight(live->active_weights, i);
      if (w > 0.001f) {
        n.live_active = true;
        n.live_progress = clampUnit(w);
        n.live_badge = "w=" + fmtFloat(w, 2);
      }
    }
    out.nodes.push_back(n);
  }
}

void AnimationTreeEditorController::projectBlendSpace2D(
    AnimationTreeCanvasLayout& out, const eastl::string& space_name) const {
  const auto* space = findBs2D(m_doc->topology(), space_name);
  if (space == nullptr) {
    return;
  }

  const float min_x = space->min_x;
  const float max_x = (space->max_x > min_x) ? space->max_x : min_x + 1.0f;
  const float min_y = space->min_y;
  const float max_y = (space->max_y > min_y) ? space->max_y : min_y + 1.0f;
  const float span_x = max_x - min_x;
  const float span_y = max_y - min_y;
  const float domain_w = k_bs2d_domain_x1 - k_bs2d_domain_x0;
  const float domain_h = k_bs2d_domain_y1 - k_bs2d_domain_y0;

  auto& ov = out.blend_space_overlay;
  ov.visible = true;
  ov.is_2d = true;
  ov.node_name = space->node_name;
  ov.min_x = min_x;
  ov.max_x = max_x;
  ov.min_y = min_y;
  ov.max_y = max_y;
  worldToScreen(k_bs2d_domain_x0, k_bs2d_domain_y0, ov.domain_screen_x,
                ov.domain_screen_y);
  ov.domain_screen_w = domain_w * m_view.zoom;
  ov.domain_screen_h = domain_h * m_view.zoom;

  const auto* live = findLiveBs2D(m_live_snapshot, space->node_name);
  if (live != nullptr) {
    const float tx = std::clamp((live->cursor_x - min_x) / span_x, 0.0f, 1.0f);
    const float ty = std::clamp((live->cursor_y - min_y) / span_y, 0.0f, 1.0f);
    ov.has_live_cursor = true;
    ov.live_cursor_val_x = live->cursor_x;
    ov.live_cursor_val_y = live->cursor_y;
    const float cwx = k_bs2d_domain_x0 + tx * domain_w;
    // +Y in BlendSpace parameter space maps upward on screen.
    const float cwy = k_bs2d_domain_y0 + (1.0f - ty) * domain_h;
    worldToScreen(cwx, cwy, ov.live_cursor_screen_x, ov.live_cursor_screen_y);
  }

  const float pw = k_point_node_width * m_view.zoom;
  const float ph = k_point_node_height * m_view.zoom;
  for (size_t i = 0; i < space->points.size(); ++i) {
    const auto& pt = space->points[i];
    const float tx = std::clamp((pt.x - min_x) / span_x, 0.0f, 1.0f);
    const float ty = std::clamp((pt.y - min_y) / span_y, 0.0f, 1.0f);
    AnimationTreeProjectedNode n;
    n.node_id = makePointNodeId(i);
    n.display_title = pt.clip_name.empty() ? "(clip)" : pt.clip_name;
    n.subtitle = "(" + fmtFloat(pt.x, 2) + ", " + fmtFloat(pt.y, 2) + ")";
    n.kind_badge = "PT";
    n.kind = AnimationTreeVisualNodeKind::BlendPoint2D;
    n.point_index = static_cast<int>(i);
    n.selected =
        (m_selection.kind == AnimationTreeSelectionKind::BlendPoint2D &&
         m_selection.primary_id == space->node_name &&
         m_selection.index == static_cast<int>(i));
    n.can_drill_down = false;
    n.deletable = true;
    n.renamable = false;
    n.world_x = k_bs2d_domain_x0 + tx * domain_w - k_point_node_width * 0.5f;
    n.world_y =
        k_bs2d_domain_y0 + (1.0f - ty) * domain_h - k_point_node_height * 0.5f;
    worldToScreen(n.world_x, n.world_y, n.screen_x, n.screen_y);
    n.screen_w = pw;
    n.screen_h = ph;
    if (live != nullptr) {
      const float w = findLiveWeight(live->active_weights, i);
      if (w > 0.001f) {
        n.live_active = true;
        n.live_progress = clampUnit(w);
        n.live_badge = "w=" + fmtFloat(w, 2);
      }
    }
    out.nodes.push_back(n);
  }
}

void AnimationTreeEditorController::projectBlend2(
    AnimationTreeCanvasLayout& out, const eastl::string& node_name) const {
  const auto* b2 = findBlend2(m_doc->topology(), node_name);
  if (b2 == nullptr) {
    return;
  }
  const float nw = k_node_width * m_view.zoom;
  const float nh = k_node_height * m_view.zoom;

  auto push_node = [&](const eastl::string& id, const eastl::string& title,
                       const eastl::string& sub, const char* badge,
                       AnimationTreeVisualNodeKind kind, float wx, float wy,
                       bool selected) {
    AnimationTreeProjectedNode n;
    n.node_id = id;
    n.display_title = title;
    n.subtitle = sub;
    n.kind_badge = badge;
    n.kind = kind;
    n.selected = selected;
    n.can_drill_down = false;
    n.deletable = false;
    n.renamable = false;
    n.world_x = wx;
    n.world_y = wy;
    worldToScreen(wx, wy, n.screen_x, n.screen_y);
    n.screen_w = nw;
    n.screen_h = nh;
    out.nodes.push_back(n);
    return out.nodes.size() - 1;
  };

  const size_t ia = push_node("ClipA", "Clip A",
                              b2->clip_a.empty() ? "(none)" : b2->clip_a,
                              "CLIP", AnimationTreeVisualNodeKind::ClipPlay,
                              40.0f, 40.0f, false);
  const size_t ib = push_node("ClipB", "Clip B",
                              b2->clip_b.empty() ? "(none)" : b2->clip_b,
                              "CLIP", AnimationTreeVisualNodeKind::ClipPlay,
                              40.0f, 160.0f, false);
  const size_t im = push_node(
      b2->node_name, b2->node_name,
      "amount=" + fmtFloat(b2->amount, 2), "B2",
      AnimationTreeVisualNodeKind::Blend2, 320.0f, 100.0f,
      m_selection.kind == AnimationTreeSelectionKind::Blend2 &&
          m_selection.primary_id == b2->node_name);
  const size_t io = push_node("Output", "Output", "Pose Sink", "OUT",
                              AnimationTreeVisualNodeKind::Output, 600.0f,
                              100.0f, false);

  if (const auto* live = findLiveBlend2(m_live_snapshot, b2->node_name)) {
    out.nodes[im].live_active = true;
    out.nodes[im].live_progress = clampUnit(live->amount);
    out.nodes[im].live_badge = "amt=" + fmtFloat(live->amount, 2);
  }

  auto make_port = [&](size_t idx, const char* name, bool is_out,
                       AnimationTreePortType type, float yf) {
    const auto& n = out.nodes[idx];
    AnimationTreeProjectedPort p;
    p.node_id = n.node_id;
    p.port_name = name;
    p.is_output = is_out;
    p.port_type = type;
    p.connected = true;
    p.screen_x = is_out ? (n.screen_x + n.screen_w) : n.screen_x;
    p.screen_y = n.screen_y + n.screen_h * yf;
    out.ports.push_back(p);
    return out.ports.size() - 1;
  };

  const size_t pa_out = make_port(ia, "Clip", true, AnimationTreePortType::Clip, 0.5f);
  const size_t pb_out = make_port(ib, "Clip", true, AnimationTreePortType::Clip, 0.5f);
  const size_t pm_a = make_port(im, "A", false, AnimationTreePortType::Clip, 0.35f);
  const size_t pm_b = make_port(im, "B", false, AnimationTreePortType::Clip, 0.70f);
  const size_t pm_out = make_port(im, "Pose", true, AnimationTreePortType::Pose, 0.5f);
  const size_t po_in = make_port(io, "Pose", false, AnimationTreePortType::Pose, 0.5f);

  auto push_edge = [&](size_t p0, size_t p1, const char* label) {
    AnimationTreeProjectedEdge e;
    e.edge_index = -1;
    e.from_node_id = out.ports[p0].node_id;
    e.from_port = out.ports[p0].port_name;
    e.to_node_id = out.ports[p1].node_id;
    e.to_port = out.ports[p1].port_name;
    e.label = label;
    emitEdgeGeometry(e, out.ports[p0].screen_x, out.ports[p0].screen_y,
                     out.ports[p1].screen_x, out.ports[p1].screen_y, 0.0f);
    out.edges.push_back(e);
  };
  push_edge(pa_out, pm_a, "A");
  push_edge(pb_out, pm_b, "B");
  push_edge(pm_out, po_in, "Pose");
}

AnimationTreeCanvasLayout AnimationTreeEditorController::buildCanvasLayout()
    const {
  AnimationTreeCanvasLayout out;
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return out;
  }

  const auto& crumbs = m_doc->breadcrumbs();
  out.breadcrumbs.reserve(crumbs.size());
  for (size_t i = 0; i < crumbs.size(); ++i) {
    AnimationTreeProjectedBreadcrumb bc;
    bc.index = static_cast<int>(i);
    bc.kind = crumbs[i].kind;
    bc.node_name = crumbs[i].node_name;
    bc.label = crumbs[i].label;
    bc.active = (i + 1 == crumbs.size());
    out.breadcrumbs.push_back(bc);
  }

  const auto cur = m_doc->currentBreadcrumb();
  out.sub_graph_kind = cur.kind;
  out.sub_graph_node_name = cur.node_name;

  switch (cur.kind) {
    case AnimationTreeSubGraphKind::RootPipeline:
      projectRootPipeline(out);
      break;
    case AnimationTreeSubGraphKind::StateMachine:
      projectStateMachine(out);
      break;
    case AnimationTreeSubGraphKind::BlendSpace1D:
      projectBlendSpace1D(out, cur.node_name);
      break;
    case AnimationTreeSubGraphKind::BlendSpace2D:
      projectBlendSpace2D(out, cur.node_name);
      break;
    case AnimationTreeSubGraphKind::Blend2:
      projectBlend2(out, cur.node_name);
      break;
  }
  return out;
}

bool AnimationTreeEditorController::createNewInMemoryDocument(
    const eastl::string& label) {
  if (m_doc == nullptr) {
    return false;
  }
  const char* k_seed_yaml =
      "version: 2\n"
      "start_state: \"\"\n"
      "states: []\n"
      "tree_params: []\n"
      "transitions: []\n";
  // Pass empty descriptor_path / topology_path so Save cannot write an orphan
  // extensionless file into the project root.
  (void)label;
  if (!m_doc->openFromYaml("untitled-in-memory", "", "", k_seed_yaml)) {
    return false;
  }
  m_drag_active = false;
  m_wire_active = false;
  m_selection = AnimationTreeSelection{AnimationTreeSelectionKind::Root, {}, -1};
  resetView();
  bumpRevision();
  return true;
}

void AnimationTreeEditorController::afterDocumentMutation(
    AnimationTree* live_tree) {
  reconcileSelection();
  bumpRevision();
  if (live_tree != nullptr) {
    hotApplyToLiveTree(live_tree);
  }
}

bool AnimationTreeEditorController::undo(AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->undo()) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::redo(AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->redo()) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::save(FileSystem& file_system) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return false;
  }
  if (!m_doc->save(file_system)) {
    return false;
  }
  bumpRevision();
  return true;
}

void AnimationTreeEditorController::selectRoot() {
  AnimationTreeSelection next{AnimationTreeSelectionKind::Root, {}, -1};
  if (m_selection != next) {
    m_selection = next;
    bumpRevision();
  }
}

void AnimationTreeEditorController::selectNode(const eastl::string& node_id) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return;
  }
  const auto cur = m_doc->currentBreadcrumb();
  const auto& topo = m_doc->topology();
  AnimationTreeSelection next{AnimationTreeSelectionKind::Root, {}, -1};

  if (cur.kind == AnimationTreeSubGraphKind::RootPipeline) {
    if (node_id == "StateMachine") {
      next = {AnimationTreeSelectionKind::StateMachine, "StateMachine", -1};
    } else if (node_id == "OneShot") {
      next = {AnimationTreeSelectionKind::OneShot, "OneShot", -1};
    } else if (node_id == "Add2") {
      next = {AnimationTreeSelectionKind::Add2, "Add2", -1};
    } else if (node_id == "TimeSeek") {
      next = {AnimationTreeSelectionKind::TimeSeek, "TimeSeek", -1};
    } else if (findBs1D(topo, node_id) != nullptr) {
      next = {AnimationTreeSelectionKind::BlendSpace1D, node_id, -1};
    } else if (findBs2D(topo, node_id) != nullptr) {
      next = {AnimationTreeSelectionKind::BlendSpace2D, node_id, -1};
    } else if (findBlend2(topo, node_id) != nullptr) {
      next = {AnimationTreeSelectionKind::Blend2, node_id, -1};
    }
  } else if (cur.kind == AnimationTreeSubGraphKind::StateMachine) {
    if (findState(topo, node_id) != nullptr) {
      next = {AnimationTreeSelectionKind::State, node_id, -1};
    }
  } else if (cur.kind == AnimationTreeSubGraphKind::BlendSpace1D) {
    int pt_idx = -1;
    if (parsePointIndex(node_id, pt_idx)) {
      if (const auto* s = findBs1D(topo, cur.node_name);
          s != nullptr && static_cast<size_t>(pt_idx) < s->points.size()) {
        next = {AnimationTreeSelectionKind::BlendPoint1D, cur.node_name, pt_idx};
      }
    }
  } else if (cur.kind == AnimationTreeSubGraphKind::BlendSpace2D) {
    int pt_idx = -1;
    if (parsePointIndex(node_id, pt_idx)) {
      if (const auto* s = findBs2D(topo, cur.node_name);
          s != nullptr && static_cast<size_t>(pt_idx) < s->points.size()) {
        next = {AnimationTreeSelectionKind::BlendPoint2D, cur.node_name, pt_idx};
      }
    }
  } else if (cur.kind == AnimationTreeSubGraphKind::Blend2) {
    if (findBlend2(topo, cur.node_name) != nullptr) {
      next = {AnimationTreeSelectionKind::Blend2, cur.node_name, -1};
    }
  }

  if (m_selection != next) {
    m_selection = next;
    bumpRevision();
  }
}

void AnimationTreeEditorController::selectTransition(int edge_index) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return;
  }
  if (edge_index < 0 ||
      static_cast<size_t>(edge_index) >= m_doc->topology().transitions.size()) {
    return;
  }
  AnimationTreeSelection next{AnimationTreeSelectionKind::Transition, {},
                              edge_index};
  if (m_selection != next) {
    m_selection = next;
    bumpRevision();
  }
}

void AnimationTreeEditorController::selectParameter(
    const eastl::string& param_name) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return;
  }
  if (findParam(m_doc->topology(), param_name) == nullptr) {
    return;
  }
  AnimationTreeSelection next{AnimationTreeSelectionKind::Parameter, param_name,
                              -1};
  if (m_selection != next) {
    m_selection = next;
    bumpRevision();
  }
}

void AnimationTreeEditorController::clearSelection() {
  AnimationTreeSelection next{AnimationTreeSelectionKind::None, {}, -1};
  if (m_selection != next) {
    m_selection = next;
    bumpRevision();
  }
}

void AnimationTreeEditorController::reconcileSelection() {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    m_selection = {AnimationTreeSelectionKind::None, {}, -1};
    return;
  }
  const auto& topo = m_doc->topology();
  bool ok = true;
  switch (m_selection.kind) {
    case AnimationTreeSelectionKind::None:
    case AnimationTreeSelectionKind::Root:
    case AnimationTreeSelectionKind::StateMachine:
      break;
    case AnimationTreeSelectionKind::State:
      ok = findState(topo, m_selection.primary_id) != nullptr;
      break;
    case AnimationTreeSelectionKind::Transition:
      ok = m_selection.index >= 0 &&
           static_cast<size_t>(m_selection.index) < topo.transitions.size();
      break;
    case AnimationTreeSelectionKind::BlendSpace1D:
      ok = findBs1D(topo, m_selection.primary_id) != nullptr;
      break;
    case AnimationTreeSelectionKind::BlendSpace2D:
      ok = findBs2D(topo, m_selection.primary_id) != nullptr;
      break;
    case AnimationTreeSelectionKind::Blend2:
      ok = findBlend2(topo, m_selection.primary_id) != nullptr;
      break;
    case AnimationTreeSelectionKind::OneShot:
      ok = !topo.oneshot_clip.empty();
      break;
    case AnimationTreeSelectionKind::Add2:
      ok = !topo.add2_clip.empty();
      break;
    case AnimationTreeSelectionKind::TimeSeek:
      ok = topo.time_seek_explicit_elapse;
      break;
    case AnimationTreeSelectionKind::BlendPoint1D: {
      const auto* s = findBs1D(topo, m_selection.primary_id);
      ok = s != nullptr && m_selection.index >= 0 &&
           static_cast<size_t>(m_selection.index) < s->points.size();
      break;
    }
    case AnimationTreeSelectionKind::BlendPoint2D: {
      const auto* s = findBs2D(topo, m_selection.primary_id);
      ok = s != nullptr && m_selection.index >= 0 &&
           static_cast<size_t>(m_selection.index) < s->points.size();
      break;
    }
    case AnimationTreeSelectionKind::Parameter:
      ok = findParam(topo, m_selection.primary_id) != nullptr;
      break;
  }
  if (!ok) {
    m_selection = {AnimationTreeSelectionKind::Root, {}, -1};
  }
}

bool AnimationTreeEditorController::beginNodeDrag(
    const eastl::string& node_id) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return false;
  }
  const auto layout = buildCanvasLayout();
  const AnimationTreeProjectedNode* found = nullptr;
  for (const auto& n : layout.nodes) {
    if (n.node_id == node_id) {
      found = &n;
      break;
    }
  }
  if (found == nullptr) {
    return false;
  }

  selectNode(node_id);
  m_drag_active = true;
  m_drag_node_id = node_id;
  m_drag_start_world_x = found->world_x;
  m_drag_start_world_y = found->world_y;
  m_drag_point_index = found->point_index;
  if (found->point_index >= 0) {
    m_drag_start_world_x += k_point_node_width * 0.5f;
    m_drag_start_world_y += k_point_node_height * 0.5f;
  }
  return m_doc->beginDrag(eastl::string("Move ") + node_id);
}

bool AnimationTreeEditorController::updateNodeDragDelta(
    const eastl::string& node_id, float total_screen_dx,
    float total_screen_dy) {
  if (!m_drag_active || m_doc == nullptr || m_drag_node_id != node_id) {
    return false;
  }
  const float z = m_view.zoom > 1.0e-4f ? m_view.zoom : 1.0f;
  const float new_wx = m_drag_start_world_x + total_screen_dx / z;
  const float new_wy = m_drag_start_world_y + total_screen_dy / z;
  const auto cur = m_doc->currentBreadcrumb();

  if (cur.kind == AnimationTreeSubGraphKind::BlendSpace1D &&
      m_drag_point_index >= 0) {
    const auto* s = findBs1D(m_doc->topology(), cur.node_name);
    if (s == nullptr) return false;
    const float max_s = (s->max_scalar > s->min_scalar) ? s->max_scalar
                                                        : s->min_scalar + 1.0f;
    const float t = std::clamp(
        (new_wx - k_bs1d_domain_x0) / (k_bs1d_domain_x1 - k_bs1d_domain_x0),
        0.0f, 1.0f);
    const float val = s->min_scalar + t * (max_s - s->min_scalar);
    if (!m_doc->moveBlendSpace1DPoint(
            cur.node_name, static_cast<size_t>(m_drag_point_index), val)) {
      return false;
    }
    bumpRevision();
    return true;
  }

  if (cur.kind == AnimationTreeSubGraphKind::BlendSpace2D &&
      m_drag_point_index >= 0) {
    const auto* s = findBs2D(m_doc->topology(), cur.node_name);
    if (s == nullptr) return false;
    const float max_x = (s->max_x > s->min_x) ? s->max_x : s->min_x + 1.0f;
    const float max_y = (s->max_y > s->min_y) ? s->max_y : s->min_y + 1.0f;
    const float tx = std::clamp(
        (new_wx - k_bs2d_domain_x0) / (k_bs2d_domain_x1 - k_bs2d_domain_x0),
        0.0f, 1.0f);
    const float ty = std::clamp(
        1.0f -
            (new_wy - k_bs2d_domain_y0) / (k_bs2d_domain_y1 - k_bs2d_domain_y0),
        0.0f, 1.0f);
    const float val_x = s->min_x + tx * (max_x - s->min_x);
    const float val_y = s->min_y + ty * (max_y - s->min_y);
    if (!m_doc->moveBlendSpace2DPoint(
            cur.node_name, static_cast<size_t>(m_drag_point_index), val_x,
            val_y)) {
      return false;
    }
    bumpRevision();
    return true;
  }

  if (!m_doc->setNodePosition(node_id, new_wx, new_wy)) {
    return false;
  }
  bumpRevision();
  return true;
}

bool AnimationTreeEditorController::endNodeDrag(const eastl::string& node_id,
                                                AnimationTree* live_tree) {
  if (!m_drag_active || m_doc == nullptr || m_drag_node_id != node_id) {
    return false;
  }
  m_drag_active = false;
  m_drag_node_id.clear();
  m_drag_point_index = -1;
  const bool committed = m_doc->endDrag();
  if (committed) {
    afterDocumentMutation(live_tree);
  } else {
    bumpRevision();
  }
  return committed;
}

void AnimationTreeEditorController::cancelNodeDrag() {
  if (!m_drag_active) {
    return;
  }
  m_drag_active = false;
  m_drag_node_id.clear();
  m_drag_point_index = -1;
  if (m_doc != nullptr) {
    m_doc->cancelDrag();
  }
  bumpRevision();
}

void AnimationTreeEditorController::beginPortWire(
    const AnimationTreePortRef& source, float screen_x, float screen_y) {
  if (!source.valid()) {
    return;
  }
  m_wire_active = true;
  m_wire_source = source;
  m_wire_start_screen_x = screen_x;
  m_wire_start_screen_y = screen_y;
  m_wire_end_screen_x = screen_x;
  m_wire_end_screen_y = screen_y;
  bumpRevision();
}

void AnimationTreeEditorController::updatePortWirePointer(float screen_x,
                                                          float screen_y) {
  if (!m_wire_active) {
    return;
  }
  m_wire_end_screen_x = screen_x;
  m_wire_end_screen_y = screen_y;
  bumpRevision();
}

bool AnimationTreeEditorController::canConnectPorts(
    const AnimationTreePortRef& a, const AnimationTreePortRef& b,
    eastl::string* out_reason) const {
  if (!a.valid() || !b.valid()) {
    if (out_reason) *out_reason = "Invalid port";
    return false;
  }
  if (a.is_output == b.is_output) {
    if (out_reason) *out_reason = "Connect an output port to an input port";
    return false;
  }
  if (a.port_type != b.port_type) {
    if (out_reason) *out_reason = "Incompatible port types";
    return false;
  }
  if (a.node_id == b.node_id) {
    if (out_reason) *out_reason = "Self-loop connections are disallowed";
    return false;
  }
  return true;
}

bool AnimationTreeEditorController::completePortWire(
    const AnimationTreePortRef& target, eastl::string* out_error,
    AnimationTree* live_tree) {
  if (!m_wire_active || m_doc == nullptr || !m_doc->isOpen()) {
    cancelPortWire();
    return false;
  }
  eastl::string reason;
  if (!canConnectPorts(m_wire_source, target, &reason)) {
    if (out_error) *out_error = reason;
    cancelPortWire();
    return false;
  }

  const AnimationTreePortRef out_port =
      m_wire_source.is_output ? m_wire_source : target;
  const AnimationTreePortRef in_port =
      m_wire_source.is_output ? target : m_wire_source;
  m_wire_active = false;
  m_wire_source = {};

  const auto cur = m_doc->currentBreadcrumb();
  const auto& topo = m_doc->topology();

  if (cur.kind == AnimationTreeSubGraphKind::StateMachine &&
      out_port.port_type == AnimationTreePortType::Transition) {
    AnimationTreeTopologyData::TransitionDef edge;
    edge.from_state = out_port.node_id;
    edge.to_state = in_port.node_id;
    edge.fade_duration = 0.2f;
    edge.priority = 0;
    if (!topo.tree_params.empty()) {
      const auto& p = topo.tree_params.front();
      AnimationTreeTopologyData::TransitionConditionDef cond;
      cond.source = "treeParam";
      cond.param_name = p.name;
      if (p.kind == "bool") {
        cond.is_bool_predicate = true;
        cond.bool_operand = true;
        cond.op = "eq";
      } else if (p.kind == "int") {
        cond.is_int_predicate = true;
        cond.int_operand = 1;
        cond.op = "eq";
      } else if (p.kind == "trigger") {
        cond.is_bool_predicate = true;
        cond.bool_operand = true;
        cond.op = "eq";
      } else {
        cond.float_operand = 0.5f;
        cond.op = "gt";
      }
      edge.conditions.push_back(cond);
    } else {
      edge.at_end = true;
    }

    if (!m_doc->addTransition(edge)) {
      if (out_error) *out_error = "Failed to add transition";
      bumpRevision();
      return false;
    }
    const int new_idx = static_cast<int>(m_doc->topology().transitions.size()) - 1;
    m_selection = {AnimationTreeSelectionKind::Transition, {}, new_idx};
    afterDocumentMutation(live_tree);
    return true;
  }

  if (cur.kind == AnimationTreeSubGraphKind::RootPipeline &&
      out_port.port_type == AnimationTreePortType::Pose) {
    if (in_port.node_id == "Output" || in_port.node_id == "OneShot" ||
        in_port.node_id == "Add2" || in_port.node_id == "TimeSeek") {
      bool ok = false;
      if (findBs1D(topo, out_port.node_id) != nullptr) {
        ok = m_doc->setBaseBlendSpace1D(out_port.node_id);
      } else if (findBs2D(topo, out_port.node_id) != nullptr) {
        ok = m_doc->setBaseBlendSpace2D(out_port.node_id);
      } else if (findBlend2(topo, out_port.node_id) != nullptr) {
        ok = m_doc->setBaseBlend2(out_port.node_id);
      } else if (out_port.node_id == "StateMachine") {
        ok = m_doc->clearBaseNode();
      }
      if (ok) {
        afterDocumentMutation(live_tree);
        return true;
      }
    }
  }

  if (out_error) *out_error = "Unsupported connection in current sub-graph";
  bumpRevision();
  return false;
}

void AnimationTreeEditorController::cancelPortWire() {
  if (!m_wire_active) {
    return;
  }
  m_wire_active = false;
  m_wire_source = {};
  bumpRevision();
}

bool AnimationTreeEditorController::buildPendingWireSvg(
    float& out_x, float& out_y, float& out_w, float& out_h,
    eastl::string& out_cmd) const {
  if (!m_wire_active) {
    return false;
  }
  const float x0 = m_wire_start_screen_x;
  const float y0 = m_wire_start_screen_y;
  const float x3 = m_wire_end_screen_x;
  const float y3 = m_wire_end_screen_y;
  const float ctrl = std::clamp(std::fabs(x3 - x0) * 0.45f, 36.0f, 140.0f);
  const float sign = m_wire_source.is_output ? 1.0f : -1.0f;
  const float c1x = x0 + ctrl * sign;
  const float c1y = y0;
  const float c2x = x3 - ctrl * sign;
  const float c2y = y3;
  constexpr float k_pad = 12.0f;
  out_x = std::min({x0, c1x, c2x, x3}) - k_pad;
  out_y = std::min({y0, c1y, c2y, y3}) - k_pad;
  out_w = std::max(1.0f, std::max({x0, c1x, c2x, x3}) + k_pad - out_x);
  out_h = std::max(1.0f, std::max({y0, c1y, c2y, y3}) + k_pad - out_y);
  out_cmd = buildBezierSvgPath(x0, y0, c1x, c1y, c2x, c2y, x3, y3, out_x, out_y);
  return true;
}

bool AnimationTreeEditorController::disconnectPort(
    const AnimationTreePortRef& port, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->isOpen() || !port.valid()) {
    return false;
  }
  const auto cur = m_doc->currentBreadcrumb();
  if (cur.kind == AnimationTreeSubGraphKind::RootPipeline &&
      port.port_type == AnimationTreePortType::Pose) {
    if (isBaseNodeId(m_doc->topology(), port.node_id) ||
        (!port.is_output && (port.node_id == "Output" ||
                             port.node_id == "OneShot" ||
                             port.node_id == "Add2" ||
                             port.node_id == "TimeSeek"))) {
      if (m_doc->clearBaseNode()) {
        afterDocumentMutation(live_tree);
        return true;
      }
    }
    return false;
  }
  if (cur.kind == AnimationTreeSubGraphKind::StateMachine &&
      port.port_type == AnimationTreePortType::Transition) {
    const auto& trs = m_doc->topology().transitions;
    for (size_t i = trs.size(); i > 0; --i) {
      const auto& t = trs[i - 1];
      if ((port.is_output && t.from_state == port.node_id) ||
          (!port.is_output && t.to_state == port.node_id)) {
        if (m_doc->removeTransition(i - 1)) {
          afterDocumentMutation(live_tree);
          return true;
        }
      }
    }
  }
  return false;
}

bool AnimationTreeEditorController::createNodeInCurrentGraph(
    const eastl::string& kind, float world_x, float world_y,
    eastl::string* out_created_id, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return false;
  }
  const auto cur = m_doc->currentBreadcrumb();
  const auto& topo = m_doc->topology();

  if (cur.kind == AnimationTreeSubGraphKind::RootPipeline) {
    if (kind == "BlendSpace1D") {
      const eastl::string name = makeUniqueName("Blend1D");
      ScopedDocTransaction tx(*m_doc, "Add BlendSpace1D");
      if (!m_doc->addBlendSpace1D(name)) return false;
      m_doc->setNodePosition(name, world_x, world_y);
      tx.commit();
      m_selection = {AnimationTreeSelectionKind::BlendSpace1D, name, -1};
      if (out_created_id) *out_created_id = name;
      afterDocumentMutation(live_tree);
      return true;
    }
    if (kind == "BlendSpace2D") {
      const eastl::string name = makeUniqueName("Blend2D");
      ScopedDocTransaction tx(*m_doc, "Add BlendSpace2D");
      if (!m_doc->addBlendSpace2D(name)) return false;
      m_doc->setNodePosition(name, world_x, world_y);
      tx.commit();
      m_selection = {AnimationTreeSelectionKind::BlendSpace2D, name, -1};
      if (out_created_id) *out_created_id = name;
      afterDocumentMutation(live_tree);
      return true;
    }
    if (kind == "Blend2") {
      const eastl::string name = makeUniqueName("Blend2");
      ScopedDocTransaction tx(*m_doc, "Add Blend2");
      if (!m_doc->addBlend2(name, "clip_a", "clip_b", 0.5f)) return false;
      m_doc->setNodePosition(name, world_x, world_y);
      tx.commit();
      m_selection = {AnimationTreeSelectionKind::Blend2, name, -1};
      if (out_created_id) *out_created_id = name;
      afterDocumentMutation(live_tree);
      return true;
    }
    if (kind == "OneShot") {
      if (!topo.oneshot_clip.empty()) {
        return false;
      }
      ScopedDocTransaction tx(*m_doc, "Add OneShot");
      if (!m_doc->setOneShotClip("oneshot")) return false;
      m_doc->setNodePosition("OneShot", world_x, world_y);
      tx.commit();
      m_selection = {AnimationTreeSelectionKind::OneShot, "OneShot", -1};
      if (out_created_id) *out_created_id = "OneShot";
      afterDocumentMutation(live_tree);
      return true;
    }
    if (kind == "Add2") {
      if (!topo.add2_clip.empty()) {
        return false;
      }
      ScopedDocTransaction tx(*m_doc, "Add Add2");
      if (!m_doc->setAdd2Clip("additive")) return false;
      m_doc->setNodePosition("Add2", world_x, world_y);
      tx.commit();
      m_selection = {AnimationTreeSelectionKind::Add2, "Add2", -1};
      if (out_created_id) *out_created_id = "Add2";
      afterDocumentMutation(live_tree);
      return true;
    }
    if (kind == "TimeSeek") {
      if (topo.time_seek_explicit_elapse) {
        return false;
      }
      ScopedDocTransaction tx(*m_doc, "Add TimeSeek");
      if (!m_doc->setTimeSeekExplicitElapse(true)) return false;
      m_doc->setNodePosition("TimeSeek", world_x, world_y);
      tx.commit();
      m_selection = {AnimationTreeSelectionKind::TimeSeek, "TimeSeek", -1};
      if (out_created_id) *out_created_id = "TimeSeek";
      afterDocumentMutation(live_tree);
      return true;
    }
    return false;
  }

  if (cur.kind == AnimationTreeSubGraphKind::StateMachine) {
    const eastl::string state_name = makeUniqueName("State");
    eastl::string state_kind = "clip";
    eastl::string target = "clip";
    ScopedDocTransaction tx(*m_doc, "Add State");
    if (kind == "StateBlend1D" || kind == "BlendSpace1D") {
      state_kind = "blendSpace1D";
      if (!topo.blend_spaces_1d.empty()) {
        target = topo.blend_spaces_1d.front().node_name;
      } else {
        target = makeUniqueName("Blend1D");
        m_doc->addBlendSpace1D(target);
      }
    } else if (kind == "StateBlend2D" || kind == "BlendSpace2D") {
      state_kind = "blendSpace2D";
      if (!topo.blend_spaces_2d.empty()) {
        target = topo.blend_spaces_2d.front().node_name;
      } else {
        target = makeUniqueName("Blend2D");
        m_doc->addBlendSpace2D(target);
      }
    } else if (kind == "StateBlend2" || kind == "Blend2") {
      state_kind = "blend2";
      if (!topo.blend2_nodes.empty()) {
        target = topo.blend2_nodes.front().node_name;
      } else {
        target = makeUniqueName("Blend2");
        m_doc->addBlend2(target, "clip_a", "clip_b", 0.5f);
      }
    }
    if (!m_doc->addState(state_name, state_kind, target)) return false;
    m_doc->setNodePosition(state_name, world_x, world_y);
    if (m_doc->topology().states.size() == 1) {
      m_doc->setStartState(state_name);
    }
    tx.commit();
    m_selection = {AnimationTreeSelectionKind::State, state_name, -1};
    if (out_created_id) *out_created_id = state_name;
    afterDocumentMutation(live_tree);
    return true;
  }

  if (cur.kind == AnimationTreeSubGraphKind::BlendSpace1D &&
      kind == "BlendPoint") {
    const auto* s = findBs1D(topo, cur.node_name);
    if (s == nullptr) return false;
    const float max_s = (s->max_scalar > s->min_scalar) ? s->max_scalar
                                                        : s->min_scalar + 1.0f;
    const float t = std::clamp(
        (world_x - k_bs1d_domain_x0) / (k_bs1d_domain_x1 - k_bs1d_domain_x0),
        0.0f, 1.0f);
    const float scalar = s->min_scalar + t * (max_s - s->min_scalar);
    if (!m_doc->addBlendSpace1DPoint(cur.node_name, "clip", scalar)) {
      return false;
    }
    const int new_idx = static_cast<int>(findBs1D(m_doc->topology(), cur.node_name)->points.size()) - 1;
    m_selection = {AnimationTreeSelectionKind::BlendPoint1D, cur.node_name,
                   new_idx};
    if (out_created_id) *out_created_id = makePointNodeId(static_cast<size_t>(new_idx));
    afterDocumentMutation(live_tree);
    return true;
  }

  if (cur.kind == AnimationTreeSubGraphKind::BlendSpace2D &&
      kind == "BlendPoint") {
    const auto* s = findBs2D(topo, cur.node_name);
    if (s == nullptr) return false;
    const float max_x = (s->max_x > s->min_x) ? s->max_x : s->min_x + 1.0f;
    const float max_y = (s->max_y > s->min_y) ? s->max_y : s->min_y + 1.0f;
    const float tx = std::clamp(
        (world_x - k_bs2d_domain_x0) / (k_bs2d_domain_x1 - k_bs2d_domain_x0),
        0.0f, 1.0f);
    const float ty = std::clamp(
        1.0f - (world_y - k_bs2d_domain_y0) /
                   (k_bs2d_domain_y1 - k_bs2d_domain_y0),
        0.0f, 1.0f);
    const float x = s->min_x + tx * (max_x - s->min_x);
    const float y = s->min_y + ty * (max_y - s->min_y);
    if (!m_doc->addBlendSpace2DPoint(cur.node_name, "clip", x, y)) {
      return false;
    }
    const int new_idx = static_cast<int>(findBs2D(m_doc->topology(), cur.node_name)->points.size()) - 1;
    m_selection = {AnimationTreeSelectionKind::BlendPoint2D, cur.node_name,
                   new_idx};
    if (out_created_id) *out_created_id = makePointNodeId(static_cast<size_t>(new_idx));
    afterDocumentMutation(live_tree);
    return true;
  }

  return false;
}

bool AnimationTreeEditorController::deleteSelected(AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return false;
  }
  switch (m_selection.kind) {
    case AnimationTreeSelectionKind::Transition:
      if (m_selection.index < 0) {
        return false;
      }
      return deleteTransition(static_cast<size_t>(m_selection.index), live_tree);
    case AnimationTreeSelectionKind::State:
    case AnimationTreeSelectionKind::BlendSpace1D:
    case AnimationTreeSelectionKind::BlendSpace2D:
    case AnimationTreeSelectionKind::Blend2:
    case AnimationTreeSelectionKind::OneShot:
    case AnimationTreeSelectionKind::Add2:
    case AnimationTreeSelectionKind::TimeSeek:
      return deleteNode(m_selection.primary_id, live_tree);
    case AnimationTreeSelectionKind::BlendPoint1D:
      if (m_selection.index >= 0 &&
          m_doc->removeBlendSpace1DPoint(
              m_selection.primary_id, static_cast<size_t>(m_selection.index))) {
        afterDocumentMutation(live_tree);
        return true;
      }
      return false;
    case AnimationTreeSelectionKind::BlendPoint2D:
      if (m_selection.index >= 0 &&
          m_doc->removeBlendSpace2DPoint(
              m_selection.primary_id, static_cast<size_t>(m_selection.index))) {
        afterDocumentMutation(live_tree);
        return true;
      }
      return false;
    case AnimationTreeSelectionKind::Parameter:
      return inspectorRemoveParam(m_selection.primary_id, live_tree);
    default:
      return false;
  }
}

bool AnimationTreeEditorController::deleteNode(const eastl::string& node_id,
                                               AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return false;
  }
  const auto cur = m_doc->currentBreadcrumb();
  const auto& topo = m_doc->topology();
  bool ok = false;

  if (cur.kind == AnimationTreeSubGraphKind::BlendSpace1D) {
    int pt_idx = -1;
    if (parsePointIndex(node_id, pt_idx)) {
      ok = m_doc->removeBlendSpace1DPoint(cur.node_name,
                                          static_cast<size_t>(pt_idx));
    }
  } else if (cur.kind == AnimationTreeSubGraphKind::BlendSpace2D) {
    int pt_idx = -1;
    if (parsePointIndex(node_id, pt_idx)) {
      ok = m_doc->removeBlendSpace2DPoint(cur.node_name,
                                          static_cast<size_t>(pt_idx));
    }
  } else if (cur.kind == AnimationTreeSubGraphKind::StateMachine) {
    ok = m_doc->removeState(node_id);
  } else if (cur.kind == AnimationTreeSubGraphKind::RootPipeline) {
    if (node_id == "OneShot") {
      ok = m_doc->clearOneShotClip();
    } else if (node_id == "Add2") {
      ok = m_doc->clearAdd2Clip();
    } else if (node_id == "TimeSeek") {
      ok = m_doc->setTimeSeekExplicitElapse(false);
    } else if (findBs1D(topo, node_id) != nullptr) {
      ok = m_doc->removeBlendSpace1D(node_id);
    } else if (findBs2D(topo, node_id) != nullptr) {
      ok = m_doc->removeBlendSpace2D(node_id);
    } else if (findBlend2(topo, node_id) != nullptr) {
      ok = m_doc->removeBlend2(node_id);
    }
  }

  if (ok) {
    afterDocumentMutation(live_tree);
  }
  return ok;
}

bool AnimationTreeEditorController::deleteSelectedEdge(
    AnimationTree* live_tree) {
  if (m_selection.kind != AnimationTreeSelectionKind::Transition ||
      m_selection.index < 0) {
    return false;
  }
  return deleteTransition(static_cast<size_t>(m_selection.index), live_tree);
}

bool AnimationTreeEditorController::deleteTransition(size_t index,
                                                     AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->removeTransition(index)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::renameSelectedNode(
    const eastl::string& new_name, AnimationTree* live_tree) {
  if (m_selection.kind == AnimationTreeSelectionKind::Parameter) {
    return inspectorRenameParam(m_selection.primary_id, new_name, live_tree);
  }
  if (m_selection.primary_id.empty()) {
    return false;
  }
  return renameNode(m_selection.primary_id, new_name, live_tree);
}

bool AnimationTreeEditorController::renameNode(const eastl::string& old_name,
                                               const eastl::string& new_name,
                                               AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->isOpen() || old_name.empty() ||
      new_name.empty() || old_name == new_name) {
    return false;
  }
  const auto cur = m_doc->currentBreadcrumb();
  const auto& topo = m_doc->topology();
  bool ok = false;
  if (cur.kind == AnimationTreeSubGraphKind::StateMachine) {
    ok = m_doc->renameState(old_name, new_name);
  } else if (findBs1D(topo, old_name) != nullptr) {
    ok = m_doc->renameBlendSpace1D(old_name, new_name);
  } else if (findBs2D(topo, old_name) != nullptr) {
    ok = m_doc->renameBlendSpace2D(old_name, new_name);
  } else if (findBlend2(topo, old_name) != nullptr) {
    ok = m_doc->renameBlend2(old_name, new_name);
  }
  if (ok) {
    if (m_selection.primary_id == old_name) {
      m_selection.primary_id = new_name;
    }
    afterDocumentMutation(live_tree);
  }
  return ok;
}

bool AnimationTreeEditorController::setSelectedStateAsStart(
    AnimationTree* live_tree) {
  if (m_selection.kind != AnimationTreeSelectionKind::State) {
    return false;
  }
  return setStartState(m_selection.primary_id, live_tree);
}

bool AnimationTreeEditorController::setStartState(
    const eastl::string& state_name, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setStartState(state_name)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::onNodeDoubleClicked(
    const eastl::string& node_id) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return false;
  }
  const auto cur = m_doc->currentBreadcrumb();
  const auto& topo = m_doc->topology();
  bool entered = false;

  if (cur.kind == AnimationTreeSubGraphKind::RootPipeline) {
    if (node_id == "StateMachine") {
      entered = m_doc->enterSubGraph(AnimationTreeSubGraphKind::StateMachine);
    } else if (findBs1D(topo, node_id) != nullptr) {
      entered =
          m_doc->enterSubGraph(AnimationTreeSubGraphKind::BlendSpace1D, node_id);
    } else if (findBs2D(topo, node_id) != nullptr) {
      entered =
          m_doc->enterSubGraph(AnimationTreeSubGraphKind::BlendSpace2D, node_id);
    } else if (findBlend2(topo, node_id) != nullptr) {
      entered = m_doc->enterSubGraph(AnimationTreeSubGraphKind::Blend2, node_id);
    }
  } else if (cur.kind == AnimationTreeSubGraphKind::StateMachine) {
    if (const auto* st = findState(topo, node_id)) {
      if (st->kind == "blendSpace1D" && !st->blend_space_node.empty()) {
        entered = m_doc->enterSubGraph(AnimationTreeSubGraphKind::BlendSpace1D,
                                       st->blend_space_node);
      } else if (st->kind == "blendSpace2D" && !st->blend_space_node.empty()) {
        entered = m_doc->enterSubGraph(AnimationTreeSubGraphKind::BlendSpace2D,
                                       st->blend_space_node);
      } else if (st->kind == "blend2" && !st->blend_space_node.empty()) {
        entered = m_doc->enterSubGraph(AnimationTreeSubGraphKind::Blend2,
                                       st->blend_space_node);
      }
    }
  }

  if (entered) {
    cancelNodeDrag();
    m_wire_active = false;
    m_selection = {AnimationTreeSelectionKind::Root, {}, -1};
    fitToView();
    return true;
  }
  return false;
}

bool AnimationTreeEditorController::navigateUp() {
  if (m_doc == nullptr || !m_doc->popBreadcrumb()) {
    return false;
  }
  cancelNodeDrag();
  m_wire_active = false;
  m_selection = {AnimationTreeSelectionKind::Root, {}, -1};
  fitToView();
  return true;
}

bool AnimationTreeEditorController::jumpToBreadcrumb(size_t index) {
  if (m_doc == nullptr || !m_doc->jumpToBreadcrumb(index)) {
    return false;
  }
  cancelNodeDrag();
  m_wire_active = false;
  m_selection = {AnimationTreeSelectionKind::Root, {}, -1};
  fitToView();
  return true;
}

AnimationTreeInspectorModel AnimationTreeEditorController::buildInspectorModel()
    const {
  AnimationTreeInspectorModel model;
  if (m_doc == nullptr || !m_doc->isOpen()) {
    model.selection_title = "No Document Open";
    return model;
  }
  const auto& topo = m_doc->topology();
  model.selection_kind = m_selection.kind;
  model.is_dirty = m_doc->isDirty();
  model.can_undo = m_doc->canUndo();
  model.can_redo = m_doc->canRedo();
  model.undo_label = m_doc->undoLabel();
  model.redo_label = m_doc->redoLabel();
  model.start_state = topo.start_state;
  model.time_seek_explicit_elapse = topo.time_seek_explicit_elapse;
  model.parameters = topo.tree_params;

  if (!topo.base_blend2_node.empty()) {
    model.base_node_summary = "Blend2: " + topo.base_blend2_node;
  } else if (!topo.base_blend_space_2d_node.empty()) {
    model.base_node_summary = "BlendSpace2D: " + topo.base_blend_space_2d_node;
  } else if (!topo.base_blend_space_node.empty()) {
    model.base_node_summary = "BlendSpace1D: " + topo.base_blend_space_node;
  } else {
    model.base_node_summary = "StateMachine";
  }

  switch (m_selection.kind) {
    case AnimationTreeSelectionKind::Root:
    case AnimationTreeSelectionKind::None:
      model.selection_title = "AnimationTree Root";
      model.selection_subtitle = model.base_node_summary;
      model.quick_edit_label = "Start State";
      model.quick_edit_value = topo.start_state;
      break;
    case AnimationTreeSelectionKind::StateMachine:
      model.selection_title = "StateMachine";
      model.selection_subtitle = "Start: " + (topo.start_state.empty()
                                                  ? eastl::string("(none)")
                                                  : topo.start_state);
      model.quick_edit_label = "Start State";
      model.quick_edit_value = topo.start_state;
      break;
    case AnimationTreeSelectionKind::State:
      if (const auto* st = findState(topo, m_selection.primary_id)) {
        model.selection_title = "State: " + st->name;
        model.selection_subtitle =
            st->kind + (st->name == topo.start_state ? " \xC2\xB7 START" : "");
        model.renamable = true;
        model.deletable = true;
        model.rename_value = st->name;
        model.state_name = st->name;
        model.state_kind = st->kind;
        model.state_target =
            st->kind == "clip" ? st->clip_name : st->blend_space_node;
        model.is_start_state = (st->name == topo.start_state);
        model.quick_edit_label = "Clip / Target";
        model.quick_edit_value = model.state_target;
      }
      break;
    case AnimationTreeSelectionKind::Transition:
      if (m_selection.index >= 0 &&
          static_cast<size_t>(m_selection.index) < topo.transitions.size()) {
        const auto& tr = topo.transitions[static_cast<size_t>(m_selection.index)];
        model.selection_title =
            "Transition: " + tr.from_state + " -> " + tr.to_state;
        model.selection_subtitle =
            "fade: " + formatFadeBadge(tr.fade_duration) + " \xC2\xB7 " +
            formatTransitionLabel(tr, topo);
        model.deletable = true;
        model.edge_index = m_selection.index;
        model.from_state = tr.from_state;
        model.to_state = tr.to_state;
        model.fade_duration = tr.fade_duration;
        model.at_end = tr.at_end;
        model.priority = tr.priority;
        if (!tr.conditions.empty()) {
          model.conditions = tr.conditions;
        } else if (!tr.param_name.empty() || tr.source == "add2Weight") {
          AnimationTreeTopologyData::TransitionConditionDef flat;
          flat.source = tr.source;
          flat.param_name = tr.param_name;
          flat.is_bool_predicate = tr.is_bool_predicate;
          flat.op = tr.op;
          flat.float_operand = tr.float_operand;
          flat.bool_operand = tr.bool_operand;
          model.conditions.push_back(flat);
        }
        model.quick_edit_label = "Fade (s)";
        model.quick_edit_value = fmtFloat(tr.fade_duration, 2);
      }
      break;
    case AnimationTreeSelectionKind::BlendSpace1D:
      if (const auto* s = findBs1D(topo, m_selection.primary_id)) {
        model.selection_title = "BlendSpace1D: " + s->node_name;
        model.selection_subtitle = "[" + fmtFloat(s->min_scalar, 2) + ", " +
                                   fmtFloat(s->max_scalar, 2) + "]";
        model.renamable = true;
        model.deletable = true;
        model.rename_value = s->node_name;
        model.node_name = s->node_name;
        model.default_scalar = s->scalar;
        model.min_scalar = s->min_scalar;
        model.max_scalar = s->max_scalar;
        model.points_1d = s->points;
        model.quick_edit_label = "Scalar";
        model.quick_edit_value = fmtFloat(s->scalar, 2);
      }
      break;
    case AnimationTreeSelectionKind::BlendSpace2D:
      if (const auto* s = findBs2D(topo, m_selection.primary_id)) {
        model.selection_title = "BlendSpace2D: " + s->node_name;
        model.selection_subtitle =
            "X[" + fmtFloat(s->min_x, 1) + "," + fmtFloat(s->max_x, 1) +
            "] Y[" + fmtFloat(s->min_y, 1) + "," + fmtFloat(s->max_y, 1) + "]";
        model.renamable = true;
        model.deletable = true;
        model.rename_value = s->node_name;
        model.node_name = s->node_name;
        model.default_x = s->x;
        model.default_y = s->y;
        model.min_x = s->min_x;
        model.max_x = s->max_x;
        model.min_y = s->min_y;
        model.max_y = s->max_y;
        model.points_2d = s->points;
        model.quick_edit_label = "Default (x, y)";
        model.quick_edit_value =
            fmtFloat(s->x, 2) + ", " + fmtFloat(s->y, 2);
      }
      break;
    case AnimationTreeSelectionKind::Blend2:
      if (const auto* b = findBlend2(topo, m_selection.primary_id)) {
        model.selection_title = "Blend2: " + b->node_name;
        model.selection_subtitle = b->clip_a + " / " + b->clip_b;
        model.renamable = true;
        model.deletable = true;
        model.rename_value = b->node_name;
        model.node_name = b->node_name;
        model.clip_a = b->clip_a;
        model.clip_b = b->clip_b;
        model.amount = b->amount;
        model.bone_filter_enabled = b->bone_filter_enabled;
        model.bone_filter_csv = joinCsvList(b->bone_filter);
        model.quick_edit_label = "Amount";
        model.quick_edit_value = fmtFloat(b->amount, 2);
      }
      break;
    case AnimationTreeSelectionKind::OneShot:
      model.selection_title = "OneShot";
      model.selection_subtitle = topo.oneshot_clip;
      model.deletable = true;
      model.clip_name = topo.oneshot_clip;
      model.quick_edit_label = "Clip";
      model.quick_edit_value = topo.oneshot_clip;
      break;
    case AnimationTreeSelectionKind::Add2:
      model.selection_title = "Add2";
      model.selection_subtitle = topo.add2_clip;
      model.deletable = true;
      model.clip_name = topo.add2_clip;
      model.bone_filter_enabled = topo.add2_bone_filter_enabled;
      model.bone_filter_csv = joinCsvList(topo.add2_bone_filter);
      model.quick_edit_label = "Clip";
      model.quick_edit_value = topo.add2_clip;
      break;
    case AnimationTreeSelectionKind::TimeSeek:
      model.selection_title = "TimeSeek";
      model.selection_subtitle = topo.time_seek_explicit_elapse
                                     ? "Explicit Elapse: On"
                                     : "Explicit Elapse: Off";
      model.deletable = true;
      break;
    case AnimationTreeSelectionKind::BlendPoint1D:
      if (const auto* s = findBs1D(topo, m_selection.primary_id);
          s != nullptr && m_selection.index >= 0 &&
          static_cast<size_t>(m_selection.index) < s->points.size()) {
        const auto& pt = s->points[static_cast<size_t>(m_selection.index)];
        model.selection_title = "Point 1D: " + pt.clip_name;
        model.selection_subtitle = s->node_name + " @ " + fmtFloat(pt.scalar, 2);
        model.deletable = true;
        model.parent_node_name = s->node_name;
        model.point_index = m_selection.index;
        model.point_clip_name = pt.clip_name;
        model.coord_x = pt.scalar;
        model.quick_edit_label = "Clip";
        model.quick_edit_value = pt.clip_name;
      }
      break;
    case AnimationTreeSelectionKind::BlendPoint2D:
      if (const auto* s = findBs2D(topo, m_selection.primary_id);
          s != nullptr && m_selection.index >= 0 &&
          static_cast<size_t>(m_selection.index) < s->points.size()) {
        const auto& pt = s->points[static_cast<size_t>(m_selection.index)];
        model.selection_title = "Point 2D: " + pt.clip_name;
        model.selection_subtitle = s->node_name + " @ (" + fmtFloat(pt.x, 2) +
                                   ", " + fmtFloat(pt.y, 2) + ")";
        model.deletable = true;
        model.parent_node_name = s->node_name;
        model.point_index = m_selection.index;
        model.point_clip_name = pt.clip_name;
        model.coord_x = pt.x;
        model.coord_y = pt.y;
        model.quick_edit_label = "Clip";
        model.quick_edit_value = pt.clip_name;
      }
      break;
    case AnimationTreeSelectionKind::Parameter:
      if (const auto* p = findParam(topo, m_selection.primary_id)) {
        model.selection_title = "Param: " + p->name;
        model.selection_subtitle = p->kind;
        model.renamable = true;
        model.deletable = true;
        model.rename_value = p->name;
      }
      break;
  }
  return model;
}

bool AnimationTreeEditorController::inspectorApplyQuickEdit(
    const eastl::string& value, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->isOpen()) {
    return false;
  }
  switch (m_selection.kind) {
    case AnimationTreeSelectionKind::Root:
    case AnimationTreeSelectionKind::None:
    case AnimationTreeSelectionKind::StateMachine:
      return inspectorSetStartState(value, live_tree);
    case AnimationTreeSelectionKind::State:
      if (const auto* st = findState(m_doc->topology(), m_selection.primary_id)) {
        return inspectorUpdateState(st->name, st->kind, value, live_tree);
      }
      return false;
    case AnimationTreeSelectionKind::Transition: {
      if (m_selection.index < 0) {
        return false;
      }
      float fade = 0.0f;
      if (!parseFiniteFloat(value, fade)) {
        return false;
      }
      return inspectorSetTransitionFade(
          static_cast<size_t>(m_selection.index), fade, live_tree);
    }
    case AnimationTreeSelectionKind::BlendSpace1D: {
      float scalar = 0.0f;
      if (!parseFiniteFloat(value, scalar)) {
        return false;
      }
      return inspectorSetBlendSpace1DScalar(m_selection.primary_id, scalar,
                                            live_tree);
    }
    case AnimationTreeSelectionKind::BlendSpace2D: {
      const auto parts = parseCsvList(value);
      float x = 0.0f;
      float y = 0.0f;
      if (parts.size() >= 2 && parseFiniteFloat(parts[0], x) &&
          parseFiniteFloat(parts[1], y)) {
        return inspectorSetBlendSpace2DParam(m_selection.primary_id, x, y,
                                             live_tree);
      }
      return false;
    }
    case AnimationTreeSelectionKind::Blend2: {
      float amount = 0.0f;
      if (!parseFiniteFloat(value, amount)) {
        return false;
      }
      return inspectorSetBlend2Amount(m_selection.primary_id, amount,
                                      live_tree);
    }
    case AnimationTreeSelectionKind::OneShot:
      return inspectorSetOneShotClip(value, live_tree);
    case AnimationTreeSelectionKind::Add2:
      return inspectorSetAdd2Clip(value, live_tree);
    case AnimationTreeSelectionKind::BlendPoint1D:
      if (const auto* s = findBs1D(m_doc->topology(), m_selection.primary_id);
          s != nullptr && m_selection.index >= 0 &&
          static_cast<size_t>(m_selection.index) < s->points.size()) {
        return inspectorUpdateBlendSpace1DPoint(
            s->node_name, static_cast<size_t>(m_selection.index), value,
            s->points[static_cast<size_t>(m_selection.index)].scalar, live_tree);
      }
      return false;
    case AnimationTreeSelectionKind::BlendPoint2D:
      if (const auto* s = findBs2D(m_doc->topology(), m_selection.primary_id);
          s != nullptr && m_selection.index >= 0 &&
          static_cast<size_t>(m_selection.index) < s->points.size()) {
        const auto& pt = s->points[static_cast<size_t>(m_selection.index)];
        return inspectorUpdateBlendSpace2DPoint(
            s->node_name, static_cast<size_t>(m_selection.index), value, pt.x,
            pt.y, live_tree);
      }
      return false;
    default:
      return false;
  }
}

bool AnimationTreeEditorController::inspectorUpdateState(
    const eastl::string& state_name, const eastl::string& kind,
    const eastl::string& target, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->updateState(state_name, kind, target)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetStartState(
    const eastl::string& state_name, AnimationTree* live_tree) {
  return setStartState(state_name, live_tree);
}

bool AnimationTreeEditorController::inspectorSetTransitionFade(
    size_t idx, float fade, AnimationTree* live_tree) {
  if (m_doc == nullptr ||
      !m_doc->setTransitionFadeDuration(idx, std::max(0.0f, fade))) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetTransitionAtEnd(
    size_t idx, bool at_end, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setTransitionAtEnd(idx, at_end)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetTransitionPriority(
    size_t idx, int priority, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setTransitionPriority(idx, priority)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorAddTransitionCondition(
    size_t idx,
    const AnimationTreeTopologyData::TransitionConditionDef& cond,
    AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->addTransitionCondition(idx, cond)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorUpdateTransitionCondition(
    size_t idx, size_t cond_idx,
    const AnimationTreeTopologyData::TransitionConditionDef& cond,
    AnimationTree* live_tree) {
  if (m_doc == nullptr ||
      !m_doc->updateTransitionCondition(idx, cond_idx, cond)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorRemoveTransitionCondition(
    size_t idx, size_t cond_idx, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->removeTransitionCondition(idx, cond_idx)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorReorderTransition(
    size_t from_idx, size_t to_idx, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->reorderTransition(from_idx, to_idx)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlendSpace1DScalar(
    const eastl::string& name, float val, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setBlendSpace1DScalar(name, val)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlendSpace1DRange(
    const eastl::string& name, float min_s, float max_s,
    AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setBlendSpace1DRange(name, min_s, max_s)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorAddBlendSpace1DPoint(
    const eastl::string& name, const eastl::string& clip, float s,
    AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->addBlendSpace1DPoint(name, clip, s)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorUpdateBlendSpace1DPoint(
    const eastl::string& name, size_t pt_idx, const eastl::string& clip,
    float s, AnimationTree* live_tree) {
  if (m_doc == nullptr ||
      !m_doc->updateBlendSpace1DPoint(name, pt_idx, clip, s)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorRemoveBlendSpace1DPoint(
    const eastl::string& name, size_t pt_idx, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->removeBlendSpace1DPoint(name, pt_idx)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlendSpace2DParam(
    const eastl::string& name, float x, float y, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setBlendSpace2DParam(name, x, y)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlendSpace2DRange(
    const eastl::string& name, float min_x, float max_x, float min_y,
    float max_y, AnimationTree* live_tree) {
  if (m_doc == nullptr ||
      !m_doc->setBlendSpace2DRange(name, min_x, max_x, min_y, max_y)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorAddBlendSpace2DPoint(
    const eastl::string& name, const eastl::string& clip, float x, float y,
    AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->addBlendSpace2DPoint(name, clip, x, y)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorUpdateBlendSpace2DPoint(
    const eastl::string& name, size_t pt_idx, const eastl::string& clip,
    float x, float y, AnimationTree* live_tree) {
  if (m_doc == nullptr ||
      !m_doc->updateBlendSpace2DPoint(name, pt_idx, clip, x, y)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorRemoveBlendSpace2DPoint(
    const eastl::string& name, size_t pt_idx, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->removeBlendSpace2DPoint(name, pt_idx)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlend2Clips(
    const eastl::string& name, const eastl::string& clip_a,
    const eastl::string& clip_b, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setBlend2Clips(name, clip_a, clip_b)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlend2Amount(
    const eastl::string& name, float amount, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setBlend2Amount(name, clampUnit(amount))) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlend2BoneFilterEnabled(
    const eastl::string& name, bool enabled, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setBlend2BoneFilterEnabled(name, enabled)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetBlend2BoneFilterCsv(
    const eastl::string& name, const eastl::string& csv,
    AnimationTree* live_tree) {
  if (m_doc == nullptr ||
      !m_doc->setBlend2BoneFilter(name, parseCsvList(csv))) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetOneShotClip(
    const eastl::string& clip, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setOneShotClip(clip)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetAdd2Clip(
    const eastl::string& clip, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setAdd2Clip(clip)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetAdd2BoneFilterEnabled(
    bool enabled, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setAdd2BoneFilterEnabled(enabled)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetAdd2BoneFilterCsv(
    const eastl::string& csv, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setAdd2BoneFilter(parseCsvList(csv))) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetTimeSeekExplicitElapse(
    bool enabled, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setTimeSeekExplicitElapse(enabled)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorAddParam(
    const eastl::string& name, const eastl::string& kind,
    AnimationTree* live_tree) {
  if (m_doc == nullptr) {
    return false;
  }
  const eastl::string resolved =
      name.empty() ? makeUniqueName("param") : name;
  bool ok = false;
  if (kind == "bool") {
    ok = m_doc->declareTreeParamBool(resolved, false);
  } else if (kind == "int") {
    ok = m_doc->declareTreeParamInt(resolved, 0);
  } else if (kind == "trigger") {
    ok = m_doc->declareTreeParamTrigger(resolved);
  } else {
    ok = m_doc->declareTreeParamFloat(resolved, 0.0f);
  }
  if (!ok) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorRemoveParam(
    const eastl::string& name, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->removeTreeParam(name)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorRenameParam(
    const eastl::string& old_name, const eastl::string& new_name,
    AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->renameTreeParam(old_name, new_name)) {
    return false;
  }
  if (m_selection.kind == AnimationTreeSelectionKind::Parameter &&
      m_selection.primary_id == old_name) {
    m_selection.primary_id = new_name;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetParamType(
    const eastl::string& name, const eastl::string& new_kind,
    AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setTreeParamType(name, new_kind)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetParamBoolDefault(
    const eastl::string& name, bool val, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setTreeParamBoolDefault(name, val)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetParamFloatDefault(
    const eastl::string& name, float val, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setTreeParamFloatDefault(name, val)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorSetParamIntDefault(
    const eastl::string& name, int val, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->setTreeParamIntDefault(name, val)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

bool AnimationTreeEditorController::inspectorReplaceTopologyYaml(
    const eastl::string& yaml, AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->replaceTopologyFromInspectorYaml(yaml)) {
    return false;
  }
  afterDocumentMutation(live_tree);
  return true;
}

void AnimationTreeEditorController::setLiveBindMode(
    AnimationTreeLiveBindMode mode) {
  if (m_live_bind_mode != mode) {
    m_live_bind_mode = mode;
    if (mode == AnimationTreeLiveBindMode::FollowSelection) {
      m_pinned_entity_id = k_invalid_object_id;
      m_pinned_entity_name.clear();
    }
    ++m_live_revision;
  }
}

void AnimationTreeEditorController::pinLiveTarget(
    ObjectId entity_id, const eastl::string& entity_name) {
  m_live_bind_mode = AnimationTreeLiveBindMode::PinnedTarget;
  m_pinned_entity_id = entity_id;
  m_pinned_entity_name = entity_name;
  ++m_live_revision;
}

void AnimationTreeEditorController::unpinLiveTarget() {
  setLiveBindMode(AnimationTreeLiveBindMode::FollowSelection);
}

void AnimationTreeEditorController::updateLiveSnapshot(
    AnimationTree* live_tree, ObjectId entity_id,
    const eastl::string& entity_name) {
  AnimationTreeLiveSnapshot next =
      collectAnimationTreeLiveSnapshot(live_tree, entity_id, entity_name);
  if (!liveSnapshotsEqual(m_live_snapshot, next)) {
    m_live_snapshot = eastl::move(next);
    ++m_live_revision;
  }
}

bool AnimationTreeEditorController::hotApplyToLiveTree(
    AnimationTree* live_tree) {
  if (m_doc == nullptr || !m_doc->isOpen() || live_tree == nullptr) {
    return false;
  }
  const bool ok = applyDocumentTopologyToLiveTree(*m_doc, live_tree);
  m_last_hot_apply_ok = ok;
  m_last_hot_apply_status =
      ok ? (m_live_snapshot.entity_name.empty()
                ? eastl::string("Hot-applied")
                : eastl::string("Hot-applied to ") +
                      m_live_snapshot.entity_name)
         : eastl::string("Topology validation warning");
  updateLiveSnapshot(live_tree, m_live_snapshot.entity_id,
                     m_live_snapshot.entity_name);
  return ok;
}

void AnimationTreeEditorController::finishLiveScrub(AnimationTree* live_tree) {
  if (live_tree == nullptr) {
    return;
  }
  live_tree->advance(0.0f);
  live_tree->sampleBoundSkeleton();
  updateLiveSnapshot(live_tree, m_live_snapshot.entity_id,
                     m_live_snapshot.entity_name);
}

bool AnimationTreeEditorController::scrubParamBool(AnimationTree* live_tree,
                                                   const eastl::string& name,
                                                   bool value) {
  if (!scrubAnimationTreeParamBool(live_tree, name, value)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::scrubParamFloat(AnimationTree* live_tree,
                                                    const eastl::string& name,
                                                    float value) {
  if (!scrubAnimationTreeParamFloat(live_tree, name, value)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::scrubParamInt(AnimationTree* live_tree,
                                                  const eastl::string& name,
                                                  int value) {
  if (!scrubAnimationTreeParamInt(live_tree, name, value)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::fireParamTrigger(
    AnimationTree* live_tree, const eastl::string& name) {
  if (!triggerAnimationTreeParam(live_tree, name)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::scrubBlendSpace1D(
    AnimationTree* live_tree, const eastl::string& node_name, float scalar) {
  if (!scrubAnimationTreeBlendSpace1D(live_tree, node_name, scalar)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::scrubBlendSpace2D(
    AnimationTree* live_tree, const eastl::string& node_name, float x,
    float y) {
  if (!scrubAnimationTreeBlendSpace2D(live_tree, node_name, x, y)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::scrubBlendSpaceCanvasPointer(
    AnimationTree* live_tree, float screen_x, float screen_y) {
  if (m_doc == nullptr || !m_doc->isOpen() || live_tree == nullptr) {
    return false;
  }
  float wx = 0.0f;
  float wy = 0.0f;
  screenToWorld(screen_x, screen_y, wx, wy);
  const auto cur = m_doc->currentBreadcrumb();

  if (cur.kind == AnimationTreeSubGraphKind::BlendSpace1D) {
    const auto* s = findBs1D(m_doc->topology(), cur.node_name);
    if (s == nullptr) return false;
    const float max_s = (s->max_scalar > s->min_scalar) ? s->max_scalar
                                                        : s->min_scalar + 1.0f;
    const float t = std::clamp(
        (wx - k_bs1d_domain_x0) / (k_bs1d_domain_x1 - k_bs1d_domain_x0), 0.0f,
        1.0f);
    return scrubBlendSpace1D(live_tree, cur.node_name,
                             s->min_scalar + t * (max_s - s->min_scalar));
  }

  if (cur.kind == AnimationTreeSubGraphKind::BlendSpace2D) {
    const auto* s = findBs2D(m_doc->topology(), cur.node_name);
    if (s == nullptr) return false;
    const float max_x = (s->max_x > s->min_x) ? s->max_x : s->min_x + 1.0f;
    const float max_y = (s->max_y > s->min_y) ? s->max_y : s->min_y + 1.0f;
    const float tx = std::clamp(
        (wx - k_bs2d_domain_x0) / (k_bs2d_domain_x1 - k_bs2d_domain_x0), 0.0f,
        1.0f);
    const float ty = std::clamp(
        1.0f - (wy - k_bs2d_domain_y0) / (k_bs2d_domain_y1 - k_bs2d_domain_y0),
        0.0f, 1.0f);
    return scrubBlendSpace2D(live_tree, cur.node_name,
                             s->min_x + tx * (max_x - s->min_x),
                             s->min_y + ty * (max_y - s->min_y));
  }
  return false;
}

bool AnimationTreeEditorController::scrubBlend2Amount(
    AnimationTree* live_tree, const eastl::string& node_name, float amount) {
  if (!scrubAnimationTreeBlend2Amount(live_tree, node_name, amount)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::scrubAdd2Weight(AnimationTree* live_tree,
                                                    float weight) {
  if (!scrubAnimationTreeAdd2Weight(live_tree, weight)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::fireOneShot(
    AnimationTree* live_tree, const eastl::string& clip_name) {
  if (!triggerAnimationTreeOneShot(live_tree, clip_name)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

bool AnimationTreeEditorController::forceTravelState(
    AnimationTree* live_tree, const eastl::string& state_name,
    float fade_duration) {
  if (!scrubAnimationTreeTravel(live_tree, state_name, fade_duration)) {
    return false;
  }
  finishLiveScrub(live_tree);
  return true;
}

}  // namespace Blunder
