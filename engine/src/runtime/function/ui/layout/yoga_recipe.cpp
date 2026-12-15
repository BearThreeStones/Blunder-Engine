#include "runtime/function/ui/layout/yoga_surfaces.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Blunder {
namespace {

constexpr float k_text_px = 8.0f;
constexpr float k_icon_px = 14.0f;

float textWidth(std::string_view text) {
  if (text.empty()) {
    return 0.0f;
  }
  return std::max(8.0f, static_cast<float>(text.size()) * k_text_px);
}

YogaSpec node(int parent, YogaDirection direction) {
  YogaSpec spec;
  spec.parent = parent;
  spec.direction = direction;
  spec.flex_shrink = 0.0f;
  return spec;
}

void fixedBox(YogaSpec& spec, float width, float height) {
  spec.width = width;
  spec.height = height;
  spec.flex_shrink = 0.0f;
}

bool shown(const YogaRecipeNode& item, const std::vector<int>& vis) {
  if (item.vis < 0) {
    return true;
  }
  if (item.vis >= static_cast<int>(vis.size())) {
    return true;
  }
  return vis[static_cast<std::size_t>(item.vis)] != 0;
}

int counted(const YogaRecipeNode& item, const std::vector<int>& counts) {
  if (item.count < 0 || item.count >= static_cast<int>(counts.size())) {
    return 0;
  }
  return std::max(0, counts[static_cast<std::size_t>(item.count)]);
}

YogaDirection directionOf(int direction) {
  return direction == 1 ? YogaDirection::row : YogaDirection::column;
}

YogaJustify justifyOf(int justify) {
  if (justify == 1) {
    return YogaJustify::center;
  }
  if (justify == 2) {
    return YogaJustify::end;
  }
  return YogaJustify::start;
}

YogaItemAlign alignOf(int align_items) {
  if (align_items == 1) {
    return YogaItemAlign::center;
  }
  if (align_items == 2) {
    return YogaItemAlign::start;
  }
  return YogaItemAlign::stretch;
}

void applySize(YogaSpec& spec, const YogaRecipeNode& item, float panel_w, float panel_h,
               bool visible, int count, bool as_root) {
  spec.direction = directionOf(item.direction);
  spec.justify = justifyOf(item.justify);
  spec.align = alignOf(item.align_items);
  spec.padding_left = item.pad_l;
  spec.padding_right = item.pad_r;
  spec.padding_top = item.pad_t;
  spec.padding_bottom = item.pad_b;
  spec.flex_grow = 0.0f;
  spec.flex_shrink = 0.0f;
  spec.min_width = item.min_width > 0.0f ? item.min_width : k_yoga_auto;
  spec.min_height = item.min_height > 0.0f ? item.min_height : k_yoga_auto;

  if (!visible) {
    spec.width = item.direction == 1 ? 0.0f : (as_root ? panel_w : k_yoga_auto);
    spec.height = 0.0f;
    spec.min_height = 0.0f;
    spec.flex_grow = 0.0f;
    return;
  }

  if (as_root) {
    spec.width = panel_w;
    // A nested column sizes to its rows. A nested row fills the box it was
    // measured from, so horizontal children can stretch on the cross axis.
    if (item.template_root == 2 && item.direction == 0) {
      spec.height = k_yoga_auto;
    } else {
      spec.height = panel_h;
    }
    return;
  }

  if (item.width_mode == 0) {
    spec.width = item.width;
  } else if (item.width_mode == 2) {
    spec.width = k_yoga_auto;
    spec.flex_grow = std::max(item.grow, 1.0f);
    spec.flex_shrink = 1.0f;
    if (!(item.min_width > 0.0f)) {
      spec.min_width = 8.0f;
    }
  } else if (item.width_mode == 4) {
    spec.width = static_cast<float>(count);
  } else if (item.width_mode == 5) {
    spec.width = static_cast<float>(count) * item.row_h;
    spec.flex_grow = 0.0f;
    spec.flex_shrink = 0.0f;
  }

  if (item.height_mode == 0) {
    spec.height = item.height;
  } else if (item.height_mode == 2) {
    spec.height = k_yoga_auto;
    spec.flex_grow = item.grow > 0.0f ? item.grow : 1.0f;
    spec.flex_shrink = 1.0f;
    if (!(item.min_height > 0.0f)) {
      spec.min_height = 1.0f;
    }
  } else if (item.height_mode == 3) {
    spec.height = static_cast<float>(count) * item.row_h;
    spec.min_height = spec.height;
  }
}

std::vector<YogaFrame> layoutTree(const std::vector<int>& indices, const YogaRecipeNode* nodes,
                                  float root_w, float root_h, const std::vector<int>& vis,
                                  const std::vector<int>& counts) {
  std::vector<YogaFrame> frames(indices.size());
  if (indices.empty()) {
    return frames;
  }
  std::vector<int> spec_of_index(indices.size(), -1);
  std::vector<YogaSpec> specs;
  std::vector<int> spec_source;
  for (int i = 0; i < static_cast<int>(indices.size()); ++i) {
    const int node_index = indices[static_cast<std::size_t>(i)];
    const YogaRecipeNode& item = nodes[node_index];
    if (i > 0 && !shown(item, vis)) {
      continue;
    }
    int parent_spec = -1;
    if (i > 0) {
      for (int j = 0; j < i; ++j) {
        if (indices[static_cast<std::size_t>(j)] == item.parent) {
          parent_spec = spec_of_index[static_cast<std::size_t>(j)];
          break;
        }
      }
      if (parent_spec < 0) {
        continue;
      }
    }
    YogaSpec spec = node(parent_spec, directionOf(item.direction));
    applySize(spec, item, root_w, root_h, true, counted(item, counts), i == 0);
    spec.gap = item.spacing;
    spec_of_index[static_cast<std::size_t>(i)] = static_cast<int>(specs.size());
    spec_source.push_back(i);
    specs.push_back(spec);
  }
  const std::vector<YogaFrame> laid = layoutYoga(specs);
  for (int i = 0; i < static_cast<int>(spec_source.size()) && i < static_cast<int>(laid.size());
       ++i) {
    frames[static_cast<std::size_t>(spec_source[static_cast<std::size_t>(i)])] =
        laid[static_cast<std::size_t>(i)];
  }
  return frames;
}

std::vector<int> collectTree(const YogaRecipeNode* nodes, int node_count, int root_index) {
  std::vector<int> indices;
  indices.push_back(root_index);
  for (int i = 0; i < static_cast<int>(indices.size()); ++i) {
    const int parent = indices[static_cast<std::size_t>(i)];
    for (int n = 0; n < node_count; ++n) {
      if (n != root_index && nodes[n].parent == parent && nodes[n].template_root == 0) {
        indices.push_back(n);
      }
    }
  }
  return indices;
}

}  // namespace

YogaButtonFace layoutButtonFace(float box_w, float box_h, std::string_view text, bool has_icon,
                                 float pad) {
  const float height = box_h > 1.0f ? box_h : k_yoga_row_height;
  const bool icon_only = has_icon && text.empty();
  const float used_pad = icon_only ? 0.0f : std::max(0.0f, pad);
  const float gap = (has_icon && !text.empty()) ? 4.0f : 0.0f;
  const float label_w = textWidth(text);
  const float icon_w = has_icon ? k_icon_px : 0.0f;
  const float hug = used_pad * 2.0f + icon_w + gap + label_w;
  const float min_w = icon_only ? std::max(height, k_yoga_row_height) : 28.0f;
  const float hug_w = std::max(hug, min_w);
  const float box = box_w > 1.0f ? box_w : hug_w;

  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  fixedBox(root, box, height);
  root.padding_left = used_pad;
  root.padding_right = used_pad;
  root.gap = gap;
  root.align = YogaItemAlign::center;
  root.justify = YogaJustify::center;
  specs.push_back(root);
  int icon_index = -1;
  int label_index = -1;
  if (has_icon) {
    icon_index = static_cast<int>(specs.size());
    YogaSpec icon = node(0, YogaDirection::row);
    fixedBox(icon, k_icon_px, k_icon_px);
    specs.push_back(icon);
  }
  if (!text.empty()) {
    label_index = static_cast<int>(specs.size());
    YogaSpec label = node(0, YogaDirection::row);
    fixedBox(label, std::max(1.0f, label_w), height);
    specs.push_back(label);
  }
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  YogaButtonFace face;
  face.width = hug_w;
  face.height = height;
  if (icon_index >= 0 && icon_index < static_cast<int>(frames.size())) {
    face.icon = frames[static_cast<std::size_t>(icon_index)];
  }
  if (label_index >= 0 && label_index < static_cast<int>(frames.size())) {
    face.label = frames[static_cast<std::size_t>(label_index)];
  }
  return face;
}

YogaFieldRow layoutFieldRow(float width, float height, float label_w, float extra_w, float gap,
                             float pad) {
  const float box_w = std::max(width, 1.0f);
  const float box_h = height > 1.0f ? height : k_yoga_row_height;
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  fixedBox(root, box_w, box_h);
  root.padding_left = pad;
  root.padding_right = pad;
  root.gap = gap;
  root.align = YogaItemAlign::center;
  specs.push_back(root);
  int label_index = -1;
  int extra_index = -1;
  int field_index = -1;
  if (label_w > 0.0f) {
    label_index = static_cast<int>(specs.size());
    YogaSpec label = node(0, YogaDirection::row);
    fixedBox(label, label_w, box_h);
    specs.push_back(label);
  }
  if (extra_w > 0.0f) {
    extra_index = static_cast<int>(specs.size());
    YogaSpec extra = node(0, YogaDirection::row);
    fixedBox(extra, extra_w, box_h);
    specs.push_back(extra);
  }
  field_index = static_cast<int>(specs.size());
  YogaSpec field = node(0, YogaDirection::row);
  field.height = box_h;
  field.flex_grow = 1.0f;
  field.flex_shrink = 1.0f;
  field.min_width = 8.0f;
  specs.push_back(field);
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  YogaFieldRow row;
  if (label_index >= 0) {
    row.label = frames[static_cast<std::size_t>(label_index)];
  }
  if (extra_index >= 0) {
    row.extra = frames[static_cast<std::size_t>(extra_index)];
  }
  if (field_index >= 0 && field_index < static_cast<int>(frames.size())) {
    row.field = frames[static_cast<std::size_t>(field_index)];
  }
  return row;
}

YogaAxisFace layoutAxisFace(float width, float height, bool show_label, bool show_unit,
                             bool show_slider) {
  const float box_w = std::max(width, 1.0f);
  const float box_h = height > 1.0f ? height : (show_slider ? 32.0f : k_yoga_row_height);
  const float row_h = show_slider ? 16.0f : std::max(16.0f, box_h - 4.0f);
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::column);
  fixedBox(root, box_w, box_h);
  root.padding_left = 4.0f;
  root.padding_right = 4.0f;
  root.padding_top = 2.0f;
  root.padding_bottom = 2.0f;
  root.gap = show_slider ? 2.0f : 0.0f;
  specs.push_back(root);
  YogaSpec row = node(0, YogaDirection::row);
  row.height = row_h;
  row.flex_shrink = 0.0f;
  row.gap = 3.0f;
  row.align = YogaItemAlign::center;
  specs.push_back(row);
  int axis_index = -1;
  if (show_label) {
    axis_index = static_cast<int>(specs.size());
    YogaSpec axis = node(1, YogaDirection::row);
    fixedBox(axis, 9.0f, row_h);
    specs.push_back(axis);
  }
  const int value_index = static_cast<int>(specs.size());
  YogaSpec value = node(1, YogaDirection::row);
  value.height = row_h;
  value.flex_grow = 1.0f;
  value.flex_shrink = 1.0f;
  value.min_width = 8.0f;
  specs.push_back(value);
  int unit_index = -1;
  if (show_unit) {
    unit_index = static_cast<int>(specs.size());
    YogaSpec unit = node(1, YogaDirection::row);
    fixedBox(unit, 10.0f, row_h);
    specs.push_back(unit);
  }
  int slider_index = -1;
  if (show_slider) {
    slider_index = static_cast<int>(specs.size());
    YogaSpec slider = node(0, YogaDirection::row);
    slider.height = 6.0f;
    slider.min_height = 6.0f;
    slider.flex_grow = 1.0f;
    slider.flex_shrink = 0.0f;
    specs.push_back(slider);
  }
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  YogaAxisFace face;
  face.value_row = frames.size() > 1 ? frames[1] : YogaFrame{};
  auto in_root = [&](YogaFrame frame) {
    frame.x += face.value_row.x;
    frame.y += face.value_row.y;
    return frame;
  };
  if (axis_index >= 0) {
    face.axis = in_root(frames[static_cast<std::size_t>(axis_index)]);
  }
  if (value_index < static_cast<int>(frames.size())) {
    face.value = in_root(frames[static_cast<std::size_t>(value_index)]);
  }
  if (unit_index >= 0) {
    face.unit = in_root(frames[static_cast<std::size_t>(unit_index)]);
  }
  if (slider_index >= 0) {
    face.slider = frames[static_cast<std::size_t>(slider_index)];
  }
  return face;
}

YogaButtonFace layoutChipFace(std::string_view label, int count, float box_w, float box_h) {
  const float height = box_h > 1.0f ? box_h : k_yoga_row_height;
  const std::string count_text = std::to_string(std::max(0, count));
  const float badge_w = std::max(16.0f, textWidth(count_text) + 8.0f);
  const float label_w = textWidth(label);
  const float gap = 5.0f;
  const float pad = 8.0f;
  const float hug = pad * 2.0f + k_icon_px + gap + label_w + gap + badge_w;
  const float box = box_w > 1.0f ? box_w : hug;
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  fixedBox(root, box, height);
  root.padding_left = pad;
  root.padding_right = pad;
  root.gap = gap;
  root.align = YogaItemAlign::center;
  root.justify = YogaJustify::center;
  specs.push_back(root);
  YogaSpec icon = node(0, YogaDirection::row);
  fixedBox(icon, k_icon_px, k_icon_px);
  specs.push_back(icon);
  YogaSpec text = node(0, YogaDirection::row);
  fixedBox(text, std::max(1.0f, label_w), height);
  specs.push_back(text);
  YogaSpec badge = node(0, YogaDirection::row);
  fixedBox(badge, badge_w, 16.0f);
  specs.push_back(badge);
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  YogaButtonFace face;
  face.width = hug;
  face.height = height;
  face.icon = frames[1];
  face.label = frames[2];
  face.extra = frames[3];
  return face;
}

std::vector<YogaFrame> layoutRecipe(const YogaRecipeNode* nodes, int node_count, float panel_w,
                                    float panel_h, const std::vector<int>& vis,
                                    const std::vector<int>& counts) {
  int slot_count = 0;
  int main_root = -1;
  for (int i = 0; i < node_count; ++i) {
    slot_count = std::max(slot_count, nodes[i].slot + 1);
    if (nodes[i].parent < 0 && nodes[i].template_root == 0 && main_root < 0) {
      main_root = i;
    }
  }
  std::vector<YogaFrame> frames(static_cast<std::size_t>(std::max(slot_count, 0)));
  if (main_root >= 0) {
    const std::vector<int> main_nodes = collectTree(nodes, node_count, main_root);
    const std::vector<YogaFrame> laid =
        layoutTree(main_nodes, nodes, std::max(panel_w, 1.0f), std::max(panel_h, 1.0f), vis,
                   counts);
    for (int i = 0; i < static_cast<int>(main_nodes.size()) && i < static_cast<int>(laid.size());
         ++i) {
      const int slot = nodes[main_nodes[static_cast<std::size_t>(i)]].slot;
      if (slot >= 0 && slot < slot_count) {
        frames[static_cast<std::size_t>(slot)] = laid[static_cast<std::size_t>(i)];
      }
    }
  }
  for (int i = 0; i < node_count; ++i) {
    if (nodes[i].template_root == 0 || nodes[i].parent >= 0) {
      continue;
    }
    float width = std::max(panel_w, 1.0f);
    float height = nodes[i].height > 1.0f ? nodes[i].height : std::max(nodes[i].row_h, 1.0f);
    if (nodes[i].measure_from >= 0 && nodes[i].measure_from < slot_count) {
      const YogaFrame& measured = frames[static_cast<std::size_t>(nodes[i].measure_from)];
      if (measured.width > 1.0f) {
        width = measured.width;
      }
      if (nodes[i].template_root == 2 && nodes[i].direction == 1 && measured.height > 1.0f) {
        height = measured.height;
      }
    }
    const std::vector<int> tree = collectTree(nodes, node_count, i);
    const std::vector<YogaFrame> laid =
        layoutTree(tree, nodes, width, std::max(height, 1.0f), vis, counts);
    for (int n = 0; n < static_cast<int>(tree.size()) && n < static_cast<int>(laid.size()); ++n) {
      const int slot = nodes[tree[static_cast<std::size_t>(n)]].slot;
      if (slot >= 0 && slot < slot_count) {
        frames[static_cast<std::size_t>(slot)] = laid[static_cast<std::size_t>(n)];
      }
    }
  }
  return frames;
}

std::vector<YogaFrame> layoutBrowserGrid(float width, int count, float thumb, bool details) {
  const int n = std::max(count, 0);
  const float box_w = std::max(width, 1.0f);
  const float cell_w = details ? box_w : std::max(thumb, 32.0f);
  const float cell_h = details ? k_yoga_row_height : (std::max(thumb, 32.0f) + 24.0f);
  std::vector<YogaSpec> specs;
  specs.reserve(static_cast<std::size_t>(n + 1));
  YogaSpec root = node(-1, YogaDirection::row);
  root.width = box_w;
  root.wrap = !details;
  root.gap = details ? 0.0f : 8.0f;
  root.padding_left = details ? 0.0f : 4.0f;
  root.padding_right = details ? 0.0f : 4.0f;
  root.padding_top = details ? 0.0f : 4.0f;
  root.padding_bottom = details ? 0.0f : 4.0f;
  root.align = YogaItemAlign::start;
  specs.push_back(root);
  for (int i = 0; i < n; ++i) {
    YogaSpec cell = node(0, YogaDirection::column);
    fixedBox(cell, cell_w, cell_h);
    specs.push_back(cell);
  }
  std::vector<YogaFrame> frames = layoutYoga(specs);
  if (!frames.empty()) {
    frames.erase(frames.begin());
  }
  return frames;
}

std::vector<YogaFrame> layoutBrowserCrumbs(float width, const std::vector<float>& text_widths) {
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  fixedBox(root, std::max(width, 1.0f), 24.0f);
  root.padding_left = 10.0f;
  root.padding_right = 10.0f;
  root.align = YogaItemAlign::center;
  specs.push_back(root);
  for (int i = 0; i < static_cast<int>(text_widths.size()); ++i) {
    if (i > 0) {
      YogaSpec arrow = node(0, YogaDirection::row);
      fixedBox(arrow, 18.0f, 24.0f);
      specs.push_back(arrow);
    }
    YogaSpec seg = node(0, YogaDirection::row);
    fixedBox(seg, std::max(8.0f, text_widths[static_cast<std::size_t>(i)] + 8.0f), 24.0f);
    specs.push_back(seg);
  }
  std::vector<YogaFrame> frames = layoutYoga(specs);
  if (!frames.empty()) {
    frames.erase(frames.begin());
  }
  return frames;
}

std::vector<YogaFrame> layoutBrowserTreeRow(float width, int depth) {
  const float box_w = std::max(width, 1.0f);
  const float indent = 4.0f + static_cast<float>(std::max(depth, 0)) * 16.0f;
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  fixedBox(root, box_w, k_yoga_row_height);
  root.padding_left = indent;
  root.align = YogaItemAlign::center;
  specs.push_back(root);
  YogaSpec chevron = node(0, YogaDirection::row);
  fixedBox(chevron, 18.0f, k_yoga_row_height);
  specs.push_back(chevron);
  YogaSpec icon = node(0, YogaDirection::row);
  fixedBox(icon, 18.0f, k_yoga_row_height);
  specs.push_back(icon);
  YogaSpec label = node(0, YogaDirection::row);
  label.height = k_yoga_row_height;
  label.flex_grow = 1.0f;
  label.flex_shrink = 1.0f;
  label.min_width = 8.0f;
  specs.push_back(label);
  return layoutYoga(specs);
}

std::vector<YogaFrame> layoutPaddedColumn(float width, const std::vector<float>& heights, float pad,
                                          float gap) {
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::column);
  root.width = std::max(width, 1.0f);
  root.padding_left = pad;
  root.padding_right = pad;
  root.padding_top = pad;
  root.padding_bottom = pad;
  root.gap = gap;
  specs.push_back(root);
  for (float height : heights) {
    if (height <= 0.0f) {
      continue;
    }
    YogaSpec child = node(0, YogaDirection::row);
    child.height = height;
    child.flex_shrink = 0.0f;
    specs.push_back(child);
  }
  const std::vector<YogaFrame> laid = layoutYoga(specs);
  std::vector<YogaFrame> frames(heights.size() + 1);
  if (!laid.empty()) {
    frames[0] = laid[0];
  }
  int spec = 1;
  for (std::size_t i = 0; i < heights.size(); ++i) {
    if (heights[i] <= 0.0f) {
      continue;
    }
    if (spec < static_cast<int>(laid.size())) {
      frames[i + 1] = laid[static_cast<std::size_t>(spec)];
    }
    ++spec;
  }
  return frames;
}

std::vector<YogaFrame> layoutEndAlignedButtons(float width, float row_h,
                                               const std::vector<std::string>& labels, bool align_end) {
  const float height = row_h > 1.0f ? row_h : k_yoga_row_height;
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  fixedBox(root, std::max(width, 1.0f), height);
  root.justify = align_end ? YogaJustify::end : YogaJustify::start;
  root.align = YogaItemAlign::center;
  root.gap = 8.0f;
  specs.push_back(root);
  for (const std::string& label : labels) {
    const YogaButtonFace face = layoutButtonFace(0.0f, height, label, false, 10.0f);
    YogaSpec button = node(0, YogaDirection::row);
    fixedBox(button, face.width, height);
    specs.push_back(button);
  }
  std::vector<YogaFrame> frames = layoutYoga(specs);
  if (!frames.empty()) {
    frames.erase(frames.begin());
  }
  return frames;
}

std::vector<YogaFrame> layoutColorPicker(float width, bool show_alpha) {
  const float box_w = std::max(width, 1.0f);
  const float channel_h = k_yoga_row_height;
  std::vector<float> rows = {132.0f, 22.0f, 22.0f, channel_h, channel_h, channel_h,
                             show_alpha ? channel_h : 0.0f, channel_h};
  std::vector<YogaFrame> frames(23);
  const std::vector<YogaFrame> column = layoutPaddedColumn(box_w, rows, 8.0f, 8.0f);
  frames[0] = column[0];
  const int row_slots[] = {1, 3, 4, 8, 11, 14, 17, 20};
  for (int i = 0; i < 8; ++i) {
    frames[static_cast<std::size_t>(row_slots[i])] = column[static_cast<std::size_t>(i + 1)];
  }

  auto place_row = [](std::vector<YogaSpec>& specs, int parent, float w, float h, float gap) {
    YogaSpec row = node(parent, YogaDirection::row);
    fixedBox(row, w, h);
    row.gap = gap;
    row.align = YogaItemAlign::center;
    specs.push_back(row);
  };

  const YogaFrame& wheel_row = frames[1];
  std::vector<YogaSpec> wheel_specs;
  YogaSpec wheel_root = node(-1, YogaDirection::row);
  fixedBox(wheel_root, std::max(wheel_row.width, 1.0f), 132.0f);
  wheel_root.gap = 8.0f;
  wheel_root.align = YogaItemAlign::center;
  wheel_specs.push_back(wheel_root);
  YogaSpec wheel = node(0, YogaDirection::row);
  fixedBox(wheel, 132.0f, 132.0f);
  wheel_specs.push_back(wheel);
  YogaSpec bar = node(0, YogaDirection::row);
  fixedBox(bar, 14.0f, 132.0f);
  wheel_specs.push_back(bar);
  const std::vector<YogaFrame> wheel_frames = layoutYoga(wheel_specs);
  if (wheel_frames.size() >= 3) {
    frames[1] = wheel_frames[1];
    frames[1].x += wheel_row.x;
    frames[1].y += wheel_row.y;
    frames[2] = wheel_frames[2];
    frames[2].x += wheel_row.x;
    frames[2].y += wheel_row.y;
  }

  const YogaFrame& mode_row = frames[4];
  std::vector<YogaSpec> mode_specs;
  place_row(mode_specs, -1, std::max(mode_row.width, 1.0f), 22.0f, 4.0f);
  for (int i = 0; i < 3; ++i) {
    YogaSpec mode = node(0, YogaDirection::row);
    mode.height = 22.0f;
    mode.flex_grow = 1.0f;
    mode.flex_shrink = 1.0f;
    mode.min_width = 24.0f;
    mode_specs.push_back(mode);
  }
  const std::vector<YogaFrame> mode_frames = layoutYoga(mode_specs);
  for (int i = 0; i < 3 && i + 1 < static_cast<int>(mode_frames.size()); ++i) {
    frames[static_cast<std::size_t>(5 + i)] = mode_frames[static_cast<std::size_t>(i + 1)];
    frames[static_cast<std::size_t>(5 + i)].x += mode_row.x;
    frames[static_cast<std::size_t>(5 + i)].y += mode_row.y;
  }

  auto place_channel = [&](int row_index, int label_index, int field_index, float label_w) {
    const YogaFrame& row = frames[static_cast<std::size_t>(row_index)];
    if (row.height <= 1.0f) {
      return;
    }
    const YogaFieldRow field = layoutFieldRow(std::max(row.width, 1.0f), row.height, label_w, 0.0f, 6.0f, 0.0f);
    frames[static_cast<std::size_t>(label_index)] = field.label;
    frames[static_cast<std::size_t>(label_index)].x += row.x;
    frames[static_cast<std::size_t>(label_index)].y += row.y;
    frames[static_cast<std::size_t>(field_index)] = field.field;
    frames[static_cast<std::size_t>(field_index)].x += row.x;
    frames[static_cast<std::size_t>(field_index)].y += row.y;
  };
  place_channel(8, 9, 10, 12.0f);
  place_channel(11, 12, 13, 12.0f);
  place_channel(14, 15, 16, 12.0f);
  place_channel(17, 18, 19, 12.0f);
  place_channel(20, 21, 22, 28.0f);
  return frames;
}

std::vector<YogaFrame> layoutSegmented(float width, float height, int count) {
  const int n = std::max(count, 0);
  const float box_h = height > 1.0f ? height : 26.0f;
  const float box_w = width > 1.0f ? width : std::max(1.0f, static_cast<float>(n) * 48.0f);
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  fixedBox(root, box_w, box_h);
  root.padding_left = 2.0f;
  root.padding_right = 2.0f;
  root.padding_top = 2.0f;
  root.padding_bottom = 2.0f;
  root.gap = 2.0f;
  root.align = YogaItemAlign::center;
  specs.push_back(root);
  for (int i = 0; i < n; ++i) {
    YogaSpec segment = node(0, YogaDirection::row);
    segment.height = std::max(1.0f, box_h - 4.0f);
    segment.flex_grow = 1.0f;
    segment.flex_shrink = 1.0f;
    segment.min_width = 24.0f;
    specs.push_back(segment);
  }
  std::vector<YogaFrame> frames = layoutYoga(specs);
  if (!frames.empty()) {
    frames.erase(frames.begin());
  }
  return frames;
}

std::vector<YogaFrame> layoutProjectManager(float width, float height, int project_count) {
  const float box_w = std::max(width, 1.0f);
  const float box_h = std::max(height, 1.0f);
  const float create_w = layoutButtonFace(0.0f, k_yoga_row_height, "Create", false, 10.0f).width;
  const float import_w = layoutButtonFace(0.0f, k_yoga_row_height, "Import", false, 10.0f).width;
  std::vector<YogaSpec> specs(static_cast<std::size_t>(ProjectSlots::row_box));
  specs[ProjectSlots::root] = node(-1, YogaDirection::column);
  fixedBox(specs[ProjectSlots::root], box_w, box_h);

  specs[ProjectSlots::bar] = node(ProjectSlots::root, YogaDirection::row);
  fixedBox(specs[ProjectSlots::bar], box_w, k_yoga_app_bar_height);
  specs[ProjectSlots::bar].padding_left = 16.0f;
  specs[ProjectSlots::bar].padding_right = 16.0f;
  specs[ProjectSlots::bar].gap = 24.0f;
  specs[ProjectSlots::bar].align = YogaItemAlign::center;

  specs[ProjectSlots::wordmark] = node(ProjectSlots::bar, YogaDirection::row);
  fixedBox(specs[ProjectSlots::wordmark], 120.0f, 22.0f);
  specs[ProjectSlots::title_block] = node(ProjectSlots::bar, YogaDirection::column);
  fixedBox(specs[ProjectSlots::title_block], 72.0f, 22.0f);
  specs[ProjectSlots::title_block].align = YogaItemAlign::center;
  specs[ProjectSlots::title_block].gap = 2.0f;
  specs[ProjectSlots::title] = node(ProjectSlots::title_block, YogaDirection::row);
  fixedBox(specs[ProjectSlots::title], 72.0f, 16.0f);
  specs[ProjectSlots::underline] = node(ProjectSlots::title_block, YogaDirection::row);
  fixedBox(specs[ProjectSlots::underline], 64.0f, 2.0f);

  specs[ProjectSlots::rule_top] = node(ProjectSlots::root, YogaDirection::row);
  fixedBox(specs[ProjectSlots::rule_top], box_w, 1.0f);

  specs[ProjectSlots::body] = node(ProjectSlots::root, YogaDirection::row);
  specs[ProjectSlots::body].width = box_w;
  specs[ProjectSlots::body].flex_grow = 1.0f;
  specs[ProjectSlots::body].flex_shrink = 1.0f;
  specs[ProjectSlots::body].min_height = 80.0f;
  specs[ProjectSlots::body].padding_left = 12.0f;
  specs[ProjectSlots::body].padding_right = 12.0f;
  specs[ProjectSlots::body].padding_top = 12.0f;
  specs[ProjectSlots::body].padding_bottom = 12.0f;
  specs[ProjectSlots::body].gap = 12.0f;

  specs[ProjectSlots::left] = node(ProjectSlots::body, YogaDirection::column);
  specs[ProjectSlots::left].flex_grow = 1.0f;
  specs[ProjectSlots::left].flex_shrink = 1.0f;
  specs[ProjectSlots::left].min_width = 160.0f;
  specs[ProjectSlots::left].gap = 10.0f;

  specs[ProjectSlots::actions] = node(ProjectSlots::left, YogaDirection::row);
  specs[ProjectSlots::actions].height = k_yoga_row_height;
  specs[ProjectSlots::actions].gap = 8.0f;
  specs[ProjectSlots::actions].align = YogaItemAlign::center;
  specs[ProjectSlots::create] = node(ProjectSlots::actions, YogaDirection::row);
  fixedBox(specs[ProjectSlots::create], create_w, k_yoga_row_height);
  specs[ProjectSlots::import_btn] = node(ProjectSlots::actions, YogaDirection::row);
  fixedBox(specs[ProjectSlots::import_btn], import_w, k_yoga_row_height);

  specs[ProjectSlots::list] = node(ProjectSlots::left, YogaDirection::column);
  specs[ProjectSlots::list].flex_grow = 1.0f;
  specs[ProjectSlots::list].flex_shrink = 1.0f;
  specs[ProjectSlots::list].min_height = 80.0f;

  specs[ProjectSlots::right] = node(ProjectSlots::body, YogaDirection::column);
  fixedBox(specs[ProjectSlots::right], 140.0f, 10.0f);
  specs[ProjectSlots::right].height = k_yoga_auto;
  specs[ProjectSlots::right].padding_top = 34.0f;
  specs[ProjectSlots::right].gap = 8.0f;
  specs[ProjectSlots::open] = node(ProjectSlots::right, YogaDirection::row);
  specs[ProjectSlots::open].height = k_yoga_row_height;
  specs[ProjectSlots::open].flex_shrink = 0.0f;
  specs[ProjectSlots::remove] = node(ProjectSlots::right, YogaDirection::row);
  specs[ProjectSlots::remove].height = k_yoga_row_height;
  specs[ProjectSlots::remove].flex_shrink = 0.0f;

  specs[ProjectSlots::rule_bottom] = node(ProjectSlots::root, YogaDirection::row);
  fixedBox(specs[ProjectSlots::rule_bottom], box_w, 1.0f);
  specs[ProjectSlots::status] = node(ProjectSlots::root, YogaDirection::row);
  fixedBox(specs[ProjectSlots::status], box_w, 28.0f);
  specs[ProjectSlots::status].padding_left = 12.0f;
  specs[ProjectSlots::status].padding_right = 12.0f;
  specs[ProjectSlots::status].align = YogaItemAlign::center;
  specs[ProjectSlots::status_text] = node(ProjectSlots::status, YogaDirection::row);
  specs[ProjectSlots::status_text].height = 16.0f;
  specs[ProjectSlots::status_text].flex_grow = 1.0f;
  specs[ProjectSlots::status_text].flex_shrink = 1.0f;
  specs[ProjectSlots::status_text].min_width = 8.0f;

  std::vector<YogaFrame> frames = layoutYoga(specs);
  frames.resize(static_cast<std::size_t>(ProjectSlots::count));

  const float list_w = std::max(frames[ProjectSlots::list].width, 1.0f);
  std::vector<YogaSpec> row_specs;
  YogaSpec row_root = node(-1, YogaDirection::row);
  fixedBox(row_root, std::max(1.0f, list_w - 12.0f), 56.0f);
  row_root.padding_left = 12.0f;
  row_root.padding_right = 12.0f;
  row_root.gap = 16.0f;
  row_root.align = YogaItemAlign::center;
  row_specs.push_back(row_root);
  YogaSpec names = node(0, YogaDirection::column);
  names.flex_grow = 1.0f;
  names.flex_shrink = 1.0f;
  names.min_width = 24.0f;
  names.gap = 2.0f;
  names.height = 36.0f;
  row_specs.push_back(names);
  YogaSpec name = node(1, YogaDirection::row);
  fixedBox(name, 24.0f, 18.0f);
  name.width = k_yoga_auto;
  name.flex_grow = 1.0f;
  name.flex_shrink = 1.0f;
  row_specs.push_back(name);
  YogaSpec path = node(1, YogaDirection::row);
  fixedBox(path, 24.0f, 14.0f);
  path.width = k_yoga_auto;
  path.flex_grow = 1.0f;
  path.flex_shrink = 1.0f;
  row_specs.push_back(path);
  YogaSpec date = node(0, YogaDirection::row);
  fixedBox(date, 150.0f, 36.0f);
  row_specs.push_back(date);
  const std::vector<YogaFrame> row = layoutYoga(row_specs);
  frames[ProjectSlots::row_box] = YogaFrame{6.0f, 6.0f, std::max(0.0f, list_w - 12.0f), 56.0f};
  frames[ProjectSlots::row_stride] = YogaFrame{0.0f, 0.0f, 0.0f, 62.0f};
  if (row.size() >= 5) {
    frames[ProjectSlots::row_name] = row[2];
    frames[ProjectSlots::row_name].x += row[1].x;
    frames[ProjectSlots::row_name].y += row[1].y;
    frames[ProjectSlots::row_path] = row[3];
    frames[ProjectSlots::row_path].x += row[1].x;
    frames[ProjectSlots::row_path].y += row[1].y;
    frames[ProjectSlots::row_date] = row[4];
  }
  (void)project_count;
  return frames;
}

std::vector<YogaFrame> layoutToolStrip() {
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::row);
  root.height = 32.0f;
  root.padding_left = 4.0f;
  root.padding_right = 4.0f;
  root.padding_top = 4.0f;
  root.padding_bottom = 4.0f;
  root.gap = 2.0f;
  root.align = YogaItemAlign::center;
  specs.push_back(root);
  for (int i = 0; i < 7; ++i) {
    const bool spacer = i == 3 || i == 5;
    YogaSpec item = node(0, YogaDirection::row);
    fixedBox(item, spacer ? 6.0f : 28.0f, 24.0f);
    specs.push_back(item);
  }
  return layoutYoga(specs);
}

std::vector<YogaFrame> layoutMenuRows(float width, int count) {
  const int rows = std::max(count, 0);
  const std::vector<float> heights(static_cast<std::size_t>(rows), 26.0f);
  return layoutPaddedColumn(width > 1.0f ? width : 200.0f, heights, 4.0f, 0.0f);
}

std::vector<YogaFrame> layoutAnimationCanvas(float width, float height, int node_count,
                                             int edge_count, bool dirty) {
  (void)height;
  const float box_w = std::max(width, 1.0f);
  const int nodes_n = std::max(node_count, 0);
  const int edges_n = std::max(edge_count, 0);
  const auto list_height = [](int count) {
    if (count <= 0) {
      return 0.0f;
    }
    return static_cast<float>(count) * 16.0f + static_cast<float>(count - 1) * 2.0f;
  };
  const std::vector<float> rows = {22.0f, 16.0f, 16.0f, list_height(nodes_n), 16.0f,
                                   list_height(edges_n)};
  const std::vector<YogaFrame> column = layoutPaddedColumn(box_w, rows, 8.0f, 6.0f);
  std::vector<YogaFrame> frames(static_cast<std::size_t>(CanvasSlots::count));
  if (column.size() >= 7) {
    frames[CanvasSlots::root] = column[0];
    frames[CanvasSlots::header] = column[1];
    frames[CanvasSlots::guid] = column[2];
    frames[CanvasSlots::nodes_label] = column[3];
    frames[CanvasSlots::node_list] = column[4];
    frames[CanvasSlots::edges_label] = column[5];
    frames[CanvasSlots::edge_list] = column[6];
  }

  const YogaFrame& header = frames[CanvasSlots::header];
  std::vector<YogaSpec> specs;
  YogaSpec row = node(-1, YogaDirection::row);
  fixedBox(row, std::max(header.width, 1.0f), 22.0f);
  row.gap = 8.0f;
  row.align = YogaItemAlign::center;
  specs.push_back(row);
  YogaSpec title = node(0, YogaDirection::row);
  title.height = 22.0f;
  title.flex_grow = 1.0f;
  title.flex_shrink = 1.0f;
  title.min_width = 8.0f;
  specs.push_back(title);
  YogaSpec dirty_box = node(0, YogaDirection::row);
  fixedBox(dirty_box, dirty ? textWidth("(dirty)") : 0.0f, 22.0f);
  specs.push_back(dirty_box);
  YogaSpec save = node(0, YogaDirection::row);
  fixedBox(save, layoutButtonFace(0.0f, 22.0f, "Save", false, 10.0f).width, 22.0f);
  specs.push_back(save);
  YogaSpec close = node(0, YogaDirection::row);
  fixedBox(close, layoutButtonFace(0.0f, 22.0f, "Close", false, 10.0f).width, 22.0f);
  specs.push_back(close);
  const std::vector<YogaFrame> header_frames = layoutYoga(specs);
  const int header_slots[] = {CanvasSlots::title, CanvasSlots::dirty, CanvasSlots::save,
                              CanvasSlots::close};
  for (int i = 0; i < 4; ++i) {
    if (i + 1 >= static_cast<int>(header_frames.size())) {
      continue;
    }
    frames[static_cast<std::size_t>(header_slots[i])] = header_frames[static_cast<std::size_t>(i + 1)];
    frames[static_cast<std::size_t>(header_slots[i])].x += header.x;
    frames[static_cast<std::size_t>(header_slots[i])].y += header.y;
  }

  const float inner = std::max(1.0f, box_w - 16.0f);
  std::vector<YogaSpec> row_specs;
  YogaSpec node_row = node(-1, YogaDirection::row);
  fixedBox(node_row, inner, 16.0f);
  node_row.gap = 8.0f;
  node_row.align = YogaItemAlign::center;
  row_specs.push_back(node_row);
  YogaSpec kind = node(0, YogaDirection::row);
  fixedBox(kind, 100.0f, 16.0f);
  row_specs.push_back(kind);
  YogaSpec id = node(0, YogaDirection::row);
  id.height = 16.0f;
  id.flex_grow = 1.0f;
  id.flex_shrink = 1.0f;
  id.min_width = 8.0f;
  row_specs.push_back(id);
  const std::vector<YogaFrame> row_frames = layoutYoga(row_specs);
  frames[CanvasSlots::node_row] = YogaFrame{0.0f, 0.0f, inner, 16.0f};
  frames[CanvasSlots::node_stride] = YogaFrame{0.0f, 0.0f, 0.0f, 18.0f};
  if (row_frames.size() >= 3) {
    frames[CanvasSlots::node_kind] = row_frames[1];
    frames[CanvasSlots::node_id] = row_frames[2];
  }
  frames[CanvasSlots::edge_row] = YogaFrame{0.0f, 0.0f, inner, 16.0f};
  frames[CanvasSlots::edge_stride] = YogaFrame{0.0f, 0.0f, 0.0f, 18.0f};
  return frames;
}

std::vector<YogaFrame> layoutAttachmentCard(float width, float height, int kind, int shape,
                                            int prop_count, std::string_view mesh_path) {
  const float box_w = std::max(width, 1.0f);
  const float box_h = std::max(height, 1.0f);
  std::vector<YogaFrame> frames(static_cast<std::size_t>(CardSlots::count));

  std::vector<YogaSpec> bar_specs;
  YogaSpec bar = node(-1, YogaDirection::row);
  fixedBox(bar, box_w, 26.0f);
  bar.padding_left = 8.0f;
  bar.padding_right = 4.0f;
  bar.gap = 4.0f;
  bar.align = YogaItemAlign::center;
  bar_specs.push_back(bar);
  YogaSpec title = node(0, YogaDirection::row);
  title.height = 22.0f;
  title.flex_grow = 1.0f;
  title.flex_shrink = 1.0f;
  title.min_width = 8.0f;
  bar_specs.push_back(title);
  YogaSpec pin = node(0, YogaDirection::row);
  fixedBox(pin, 22.0f, 22.0f);
  bar_specs.push_back(pin);
  YogaSpec close = node(0, YogaDirection::row);
  fixedBox(close, 22.0f, 22.0f);
  bar_specs.push_back(close);
  const std::vector<YogaFrame> header = layoutYoga(bar_specs);
  if (header.size() >= 4) {
    frames[CardSlots::header] = header[0];
    frames[CardSlots::title] = header[1];
    frames[CardSlots::pin] = header[2];
    frames[CardSlots::close] = header[3];
  }
  frames[CardSlots::rule] = YogaFrame{0.0f, 26.0f, box_w, 1.0f};
  frames[CardSlots::flick] = YogaFrame{0.0f, 27.0f, box_w, std::max(0.0f, box_h - 27.0f)};

  const int props = std::max(prop_count, 0);
  const float line = 22.0f;
  const float label = 16.0f;
  if (kind == 6) {
    std::vector<float> heights;
    heights.push_back(label);
    heights.insert(heights.end(), static_cast<std::size_t>(props), line);
    heights.push_back(line);
    const std::vector<YogaFrame> column = layoutPaddedColumn(box_w, heights, 8.0f, 6.0f);
    if (!column.empty()) {
      frames[CardSlots::content] = column[0];
    }
    if (column.size() > 1) {
      frames[CardSlots::beh_type] = column[1];
    }
    if (props > 0 && column.size() > 2) {
      frames[CardSlots::beh_prop] = column[2];
    }
    frames[CardSlots::beh_stride] = YogaFrame{0.0f, 0.0f, 0.0f, line + 6.0f};
    if (column.size() > static_cast<std::size_t>(props + 2)) {
      frames[CardSlots::beh_remove] = column[static_cast<std::size_t>(props + 2)];
    }
  } else {
    const int row_count = CardSlots::cct_remove - CardSlots::pos_label + 1;
    std::vector<float> heights(static_cast<std::size_t>(row_count), 0.0f);
    const auto set = [&](int slot, float row_h) {
      heights[static_cast<std::size_t>(slot - CardSlots::pos_label)] = row_h;
    };
    if (kind == 0) {
      set(CardSlots::pos_label, label);
      set(CardSlots::pos_row, line);
      set(CardSlots::rot_label, label);
      set(CardSlots::rot_row, line);
      set(CardSlots::scale_label, label);
      set(CardSlots::scale_row, line);
    } else if (kind == 1) {
      const float inner = std::max(1.0f, box_w - 16.0f);
      const int lines = std::max(
          1, static_cast<int>(std::ceil(static_cast<double>(mesh_path.size()) * 7.0 / inner)));
      set(CardSlots::mesh, static_cast<float>(lines) * label);
    } else if (kind == 2) {
      set(CardSlots::cam_fov, line);
      set(CardSlots::cam_near, line);
      set(CardSlots::cam_far, line);
      set(CardSlots::cam_main, line);
      set(CardSlots::cam_remove, line);
    } else if (kind == 3) {
      set(CardSlots::light_type, line);
      set(CardSlots::light_color, line);
      set(CardSlots::light_intensity, line);
      set(CardSlots::light_enabled, line);
      set(CardSlots::light_range, line);
      set(CardSlots::light_remove, line);
    } else if (kind == 4) {
      set(CardSlots::skel_note, label);
      set(CardSlots::skel_remove, line);
    } else if (kind == 5) {
      set(CardSlots::tree_open, line);
      set(CardSlots::tree_remove, line);
    } else if (kind == 7) {
      set(CardSlots::mod_type, label);
      set(CardSlots::mod_enabled, line);
      set(CardSlots::mod_bone, line);
      set(CardSlots::mod_remove, line);
    } else if (kind == 8) {
      set(CardSlots::fog_enabled, line);
      set(CardSlots::fog_vol, line);
      set(CardSlots::fog_density, line);
      set(CardSlots::fog_falloff, line);
      set(CardSlots::fog_view, line);
      set(CardSlots::fog_albedo, line);
      set(CardSlots::fog_g, line);
      set(CardSlots::fog_remove, line);
    } else if (kind == 9) {
      set(CardSlots::col_shape, line);
      set(CardSlots::col_body, line);
      set(CardSlots::col_layer, line);
      set(CardSlots::col_mask, line);
      if (shape == 0) {
        set(CardSlots::col_hx, line);
        set(CardSlots::col_hy, line);
        set(CardSlots::col_hz, line);
      } else if (shape == 1) {
        set(CardSlots::col_radius, line);
      } else if (shape == 2) {
        set(CardSlots::col_cap_r, line);
        set(CardSlots::col_cap_h, line);
      }
      set(CardSlots::col_remove, line);
    } else if (kind == 10) {
      set(CardSlots::cct_radius, line);
      set(CardSlots::cct_height, line);
      set(CardSlots::cct_slope, line);
      set(CardSlots::cct_step, line);
      set(CardSlots::cct_snap, line);
      set(CardSlots::cct_skin, line);
      set(CardSlots::cct_mask, line);
      set(CardSlots::cct_remove, line);
    }
    const std::vector<YogaFrame> column = layoutPaddedColumn(box_w, heights, 8.0f, 6.0f);
    if (!column.empty()) {
      frames[CardSlots::content] = column[0];
    }
    for (int i = 0; i < row_count && i + 1 < static_cast<int>(column.size()); ++i) {
      frames[static_cast<std::size_t>(CardSlots::pos_label + i)] = column[static_cast<std::size_t>(i + 1)];
    }
  }

  const float axis_w = frames[CardSlots::pos_row].width > 1.0f
                           ? frames[CardSlots::pos_row].width
                           : std::max(1.0f, box_w - 16.0f);
  std::vector<YogaSpec> axis_specs;
  YogaSpec axis_row = node(-1, YogaDirection::row);
  fixedBox(axis_row, axis_w, line);
  axis_row.gap = 4.0f;
  axis_row.align = YogaItemAlign::center;
  axis_specs.push_back(axis_row);
  for (int i = 0; i < 3; ++i) {
    YogaSpec column = node(0, YogaDirection::row);
    column.height = line;
    column.flex_grow = 1.0f;
    column.flex_shrink = 1.0f;
    column.min_width = 40.0f;
    axis_specs.push_back(column);
  }
  const std::vector<YogaFrame> axis = layoutYoga(axis_specs);
  if (axis.size() >= 4) {
    frames[CardSlots::axis0] = axis[1];
    frames[CardSlots::axis1] = axis[2];
    frames[CardSlots::axis2] = axis[3];
  }
  return frames;
}

}  // namespace Blunder
