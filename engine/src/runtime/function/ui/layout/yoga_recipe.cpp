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
  std::vector<YogaSpec> specs;
  YogaSpec root = node(-1, YogaDirection::column);
  fixedBox(root, box_w, box_h);
  root.padding_left = 4.0f;
  root.padding_right = 4.0f;
  root.padding_top = 2.0f;
  root.padding_bottom = 2.0f;
  root.gap = 2.0f;
  specs.push_back(root);
  YogaSpec row = node(0, YogaDirection::row);
  row.height = 16.0f;
  row.flex_shrink = 0.0f;
  row.gap = 4.0f;
  row.align = YogaItemAlign::center;
  specs.push_back(row);
  int axis_index = -1;
  if (show_label) {
    axis_index = static_cast<int>(specs.size());
    YogaSpec axis = node(1, YogaDirection::row);
    fixedBox(axis, 10.0f, 16.0f);
    specs.push_back(axis);
  }
  const int value_index = static_cast<int>(specs.size());
  YogaSpec value = node(1, YogaDirection::row);
  value.height = 16.0f;
  value.flex_grow = 1.0f;
  value.flex_shrink = 1.0f;
  value.min_width = 8.0f;
  specs.push_back(value);
  int unit_index = -1;
  if (show_unit) {
    unit_index = static_cast<int>(specs.size());
    YogaSpec unit = node(1, YogaDirection::row);
    fixedBox(unit, 16.0f, 16.0f);
    specs.push_back(unit);
  }
  int slider_index = -1;
  if (show_slider) {
    slider_index = static_cast<int>(specs.size());
    YogaSpec slider = node(0, YogaDirection::row);
    slider.height = 6.0f;
    slider.flex_grow = 1.0f;
    slider.flex_shrink = 1.0f;
    slider.min_width = 8.0f;
    specs.push_back(slider);
  }
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  YogaAxisFace face;
  face.value_row = frames.size() > 1 ? frames[1] : YogaFrame{};
  if (axis_index >= 0) {
    face.axis = frames[static_cast<std::size_t>(axis_index)];
  }
  if (value_index < static_cast<int>(frames.size())) {
    face.value = frames[static_cast<std::size_t>(value_index)];
  }
  if (unit_index >= 0) {
    face.unit = frames[static_cast<std::size_t>(unit_index)];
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

}  // namespace Blunder
