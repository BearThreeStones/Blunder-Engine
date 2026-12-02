#include "runtime/function/ui/layout/yoga_surfaces.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace Blunder {
namespace {

YogaSpec node(int parent, YogaDirection direction) {
  YogaSpec spec;
  spec.parent = parent;
  spec.direction = direction;
  spec.flex_shrink = 0.0f;
  return spec;
}

void box(YogaSpec& spec, float width, float height) {
  spec.width = width;
  spec.height = height;
  spec.flex_shrink = 0.0f;
}

std::vector<YogaFrame> childrenOf(const std::vector<YogaFrame>& frames, int first, int count) {
  std::vector<YogaFrame> out;
  out.reserve(static_cast<std::size_t>(count));
  for (int i = 0; i < count; ++i) {
    const int index = first + i;
    if (index >= 0 && index < static_cast<int>(frames.size())) {
      out.push_back(frames[static_cast<std::size_t>(index)]);
    }
  }
  return out;
}

}  // namespace

std::vector<YogaFrame> layoutEditorShell(float window_w, float window_h) {
  const float width = std::max(window_w, 1.0f);
  const float height = std::max(window_h, 1.0f);
  std::vector<YogaSpec> specs(static_cast<std::size_t>(EditorShellSlots::menu_panel));
  specs[EditorShellSlots::window] = node(-1, YogaDirection::column);
  box(specs[EditorShellSlots::window], width, height);

  specs[EditorShellSlots::app_bar] = node(EditorShellSlots::window, YogaDirection::row);
  box(specs[EditorShellSlots::app_bar], width, k_yoga_app_bar_height);
  specs[EditorShellSlots::app_bar].padding_left = 12.0f;
  specs[EditorShellSlots::app_bar].padding_right = 12.0f;
  specs[EditorShellSlots::app_bar].padding_top = 11.0f;
  specs[EditorShellSlots::app_bar].padding_bottom = 11.0f;
  specs[EditorShellSlots::app_bar].gap = 4.0f;
  specs[EditorShellSlots::app_bar].align = YogaItemAlign::center;

  specs[EditorShellSlots::dock_host] = node(EditorShellSlots::window, YogaDirection::column);
  specs[EditorShellSlots::dock_host].width = width;
  specs[EditorShellSlots::dock_host].flex_grow = 1.0f;
  specs[EditorShellSlots::dock_host].flex_shrink = 1.0f;
  specs[EditorShellSlots::dock_host].min_height = 80.0f;

  specs[EditorShellSlots::wordmark] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::wordmark], 160.0f, 22.0f);
  specs[EditorShellSlots::word_gap] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::word_gap], 12.0f, 22.0f);
  specs[EditorShellSlots::save] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::save], 64.0f, 22.0f);
  specs[EditorShellSlots::undo] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::undo], 64.0f, 22.0f);
  specs[EditorShellSlots::redo] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::redo], 64.0f, 22.0f);
  specs[EditorShellSlots::save_as] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::save_as], 96.0f, 22.0f);

  specs[EditorShellSlots::spacer_left] = node(EditorShellSlots::app_bar, YogaDirection::row);
  specs[EditorShellSlots::spacer_left].flex_grow = 1.0f;
  specs[EditorShellSlots::spacer_left].flex_shrink = 1.0f;
  specs[EditorShellSlots::spacer_left].min_width = 0.0f;
  specs[EditorShellSlots::spacer_left].height = 1.0f;

  specs[EditorShellSlots::play_group] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::play_group], 98.0f, 26.0f);
  specs[EditorShellSlots::play_group].padding_left = 2.0f;
  specs[EditorShellSlots::play_group].padding_right = 2.0f;
  specs[EditorShellSlots::play_group].padding_top = 2.0f;
  specs[EditorShellSlots::play_group].padding_bottom = 2.0f;
  specs[EditorShellSlots::play_group].gap = 2.0f;
  specs[EditorShellSlots::play_group].align = YogaItemAlign::center;

  specs[EditorShellSlots::spacer_right] = specs[EditorShellSlots::spacer_left];
  specs[EditorShellSlots::view_button] = node(EditorShellSlots::app_bar, YogaDirection::row);
  box(specs[EditorShellSlots::view_button], 72.0f, 22.0f);

  specs[EditorShellSlots::play] = node(EditorShellSlots::play_group, YogaDirection::row);
  box(specs[EditorShellSlots::play], 22.0f, 22.0f);
  specs[EditorShellSlots::pause] = specs[EditorShellSlots::play];
  specs[EditorShellSlots::reload] = specs[EditorShellSlots::play];
  specs[EditorShellSlots::stop] = specs[EditorShellSlots::play];

  std::vector<YogaFrame> frames = layoutYoga(specs);
  frames.resize(static_cast<std::size_t>(EditorShellSlots::count));

  std::vector<YogaSpec> menu(static_cast<std::size_t>(1 + EditorShellSlots::menu_rows));
  menu[0] = node(-1, YogaDirection::column);
  menu[0].width = 240.0f;
  menu[0].padding_left = 4.0f;
  menu[0].padding_right = 4.0f;
  menu[0].padding_top = 4.0f;
  menu[0].padding_bottom = 4.0f;
  for (int i = 0; i < EditorShellSlots::menu_rows; ++i) {
    menu[static_cast<std::size_t>(i + 1)] = node(0, YogaDirection::row);
    box(menu[static_cast<std::size_t>(i + 1)], 232.0f, 26.0f);
  }
  const std::vector<YogaFrame> menu_frames = layoutYoga(menu);
  if (!menu_frames.empty()) {
    frames[EditorShellSlots::menu_panel] = menu_frames[0];
  }
  for (int i = 0; i < EditorShellSlots::menu_rows && i + 1 < static_cast<int>(menu_frames.size());
       ++i) {
    frames[static_cast<std::size_t>(EditorShellSlots::menu_row0 + i)] =
        menu_frames[static_cast<std::size_t>(i + 1)];
  }
  return frames;
}

std::vector<YogaFrame> layoutFloatChrome(float width, float height) {
  const float w = std::max(width, 1.0f);
  const float h = std::max(height, 1.0f);
  std::vector<YogaSpec> specs(3);
  specs[0] = node(-1, YogaDirection::column);
  box(specs[0], w, h);
  specs[1] = node(0, YogaDirection::row);
  box(specs[1], w, k_yoga_dock_chrome);
  specs[1].min_height = k_yoga_dock_chrome;
  specs[2] = node(0, YogaDirection::column);
  specs[2].width = w;
  specs[2].flex_grow = 1.0f;
  specs[2].flex_shrink = 1.0f;
  specs[2].min_height = 48.0f;
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  if (frames.size() < 3) {
    return {};
  }
  return {frames[1], frames[2]};
}

std::vector<YogaFrame> layoutPreviewPanel(float panel_w, float panel_h, int library_count) {
  const float width = std::max(panel_w, 1.0f);
  const float height = std::max(panel_h, 1.0f);
  const int libraries = std::max(library_count, 0);
  const float library_h = 18.0f + k_yoga_row_height * static_cast<float>(libraries);
  std::vector<YogaSpec> specs(static_cast<std::size_t>(PreviewSlots::length_list + 1));
  specs[PreviewSlots::panel] = node(-1, YogaDirection::row);
  box(specs[PreviewSlots::panel], width, height);

  specs[PreviewSlots::list_column] = node(PreviewSlots::panel, YogaDirection::column);
  box(specs[PreviewSlots::list_column], k_yoga_preview_list_width, height);
  specs[PreviewSlots::list_column].min_width = 160.0f;

  specs[PreviewSlots::rule_left] = node(PreviewSlots::panel, YogaDirection::column);
  box(specs[PreviewSlots::rule_left], 1.0f, height);
  specs[PreviewSlots::canvas] = node(PreviewSlots::panel, YogaDirection::column);
  specs[PreviewSlots::canvas].height = height;
  specs[PreviewSlots::canvas].flex_grow = 1.0f;
  specs[PreviewSlots::canvas].flex_shrink = 1.0f;
  specs[PreviewSlots::canvas].min_width = 80.0f;
  specs[PreviewSlots::rule_right] = node(PreviewSlots::panel, YogaDirection::column);
  box(specs[PreviewSlots::rule_right], 1.0f, height);
  specs[PreviewSlots::inspector] = node(PreviewSlots::panel, YogaDirection::column);
  box(specs[PreviewSlots::inspector], k_yoga_preview_inspector_width, height);
  specs[PreviewSlots::inspector].min_width = 160.0f;

  specs[PreviewSlots::header] = node(PreviewSlots::list_column, YogaDirection::row);
  box(specs[PreviewSlots::header], k_yoga_preview_list_width, 28.0f);
  specs[PreviewSlots::header].min_height = 28.0f;
  specs[PreviewSlots::header].padding_left = 8.0f;
  specs[PreviewSlots::header].padding_right = 6.0f;
  specs[PreviewSlots::header].gap = 6.0f;
  specs[PreviewSlots::header].align = YogaItemAlign::center;

  specs[PreviewSlots::rule_after_header] = node(PreviewSlots::list_column, YogaDirection::row);
  box(specs[PreviewSlots::rule_after_header], k_yoga_preview_list_width, 1.0f);
  specs[PreviewSlots::file_list] = node(PreviewSlots::list_column, YogaDirection::column);
  specs[PreviewSlots::file_list].width = k_yoga_preview_list_width;
  specs[PreviewSlots::file_list].flex_grow = 1.0f;
  specs[PreviewSlots::file_list].flex_shrink = 1.0f;
  specs[PreviewSlots::file_list].min_height = 44.0f;
  specs[PreviewSlots::rule_after_files] = node(PreviewSlots::list_column, YogaDirection::row);
  box(specs[PreviewSlots::rule_after_files], k_yoga_preview_list_width, 1.0f);
  specs[PreviewSlots::hierarchy_label] = node(PreviewSlots::list_column, YogaDirection::row);
  box(specs[PreviewSlots::hierarchy_label], k_yoga_preview_list_width, 18.0f);
  specs[PreviewSlots::hierarchy_list] = node(PreviewSlots::list_column, YogaDirection::column);
  specs[PreviewSlots::hierarchy_list].width = k_yoga_preview_list_width;
  specs[PreviewSlots::hierarchy_list].flex_grow = 1.0f;
  specs[PreviewSlots::hierarchy_list].flex_shrink = 1.0f;
  specs[PreviewSlots::hierarchy_list].min_height = 44.0f;
  specs[PreviewSlots::rule_before_library] = node(PreviewSlots::list_column, YogaDirection::row);
  box(specs[PreviewSlots::rule_before_library], k_yoga_preview_list_width, 1.0f);
  specs[PreviewSlots::library] = node(PreviewSlots::list_column, YogaDirection::column);
  box(specs[PreviewSlots::library], k_yoga_preview_list_width, library_h);
  specs[PreviewSlots::library].min_height = library_h;

  specs[PreviewSlots::header_title] = node(PreviewSlots::header, YogaDirection::row);
  specs[PreviewSlots::header_title].height = 20.0f;
  specs[PreviewSlots::header_title].flex_grow = 1.0f;
  specs[PreviewSlots::header_title].flex_shrink = 1.0f;
  specs[PreviewSlots::header_title].min_width = 24.0f;
  specs[PreviewSlots::header_new] = node(PreviewSlots::header, YogaDirection::row);
  box(specs[PreviewSlots::header_new], 40.0f, 20.0f);
  specs[PreviewSlots::header_save] = node(PreviewSlots::header, YogaDirection::row);
  box(specs[PreviewSlots::header_save], 48.0f, 20.0f);

  specs[PreviewSlots::inspector_title] = node(PreviewSlots::inspector, YogaDirection::row);
  box(specs[PreviewSlots::inspector_title], k_yoga_preview_inspector_width, 28.0f);
  specs[PreviewSlots::inspector_rule] = node(PreviewSlots::inspector, YogaDirection::row);
  box(specs[PreviewSlots::inspector_rule], k_yoga_preview_inspector_width, 1.0f);
  specs[PreviewSlots::length_list] = node(PreviewSlots::inspector, YogaDirection::column);
  specs[PreviewSlots::length_list].width = k_yoga_preview_inspector_width;
  specs[PreviewSlots::length_list].flex_grow = 1.0f;
  specs[PreviewSlots::length_list].flex_shrink = 1.0f;
  specs[PreviewSlots::length_list].min_height = 36.0f;

  std::vector<YogaFrame> frames = layoutYoga(specs);
  frames.resize(static_cast<std::size_t>(PreviewSlots::count));

  std::vector<YogaSpec> dialog(6);
  dialog[0] = node(-1, YogaDirection::column);
  box(dialog[0], width, height);
  dialog[0].justify = YogaJustify::center;
  dialog[0].align = YogaItemAlign::center;
  dialog[1] = node(0, YogaDirection::column);
  box(dialog[1], 280.0f, 118.0f);
  dialog[1].padding_left = 12.0f;
  dialog[1].padding_right = 12.0f;
  dialog[1].padding_top = 12.0f;
  dialog[1].padding_bottom = 12.0f;
  dialog[1].gap = 12.0f;
  dialog[2] = node(1, YogaDirection::row);
  box(dialog[2], 256.0f, 36.0f);
  dialog[3] = node(1, YogaDirection::row);
  box(dialog[3], 256.0f, 24.0f);
  dialog[3].justify = YogaJustify::end;
  dialog[3].gap = 8.0f;
  dialog[3].align = YogaItemAlign::center;
  dialog[4] = node(3, YogaDirection::row);
  box(dialog[4], 72.0f, 24.0f);
  dialog[5] = node(3, YogaDirection::row);
  box(dialog[5], 72.0f, 24.0f);
  const std::vector<YogaFrame> dialog_frames = layoutYoga(dialog);
  if (dialog_frames.size() >= 6) {
    frames[PreviewSlots::dialog_card] = dialog_frames[1];
    frames[PreviewSlots::dialog_text] = dialog_frames[2];
    frames[PreviewSlots::dialog_save] = dialog_frames[4];
    frames[PreviewSlots::dialog_save].x += dialog_frames[3].x;
    frames[PreviewSlots::dialog_save].y += dialog_frames[3].y;
    frames[PreviewSlots::dialog_discard] = dialog_frames[5];
    frames[PreviewSlots::dialog_discard].x += dialog_frames[3].x;
    frames[PreviewSlots::dialog_discard].y += dialog_frames[3].y;
  }
  return frames;
}

std::vector<YogaFrame> layoutLibraryRows(int library_count, float width) {
  const int count = std::max(library_count, 0);
  if (count == 0) {
    return {};
  }
  const float row_w = std::max(width, 1.0f);
  std::vector<YogaSpec> specs(static_cast<std::size_t>(count + 1));
  specs[0] = node(-1, YogaDirection::column);
  specs[0].width = row_w;
  for (int i = 0; i < count; ++i) {
    specs[static_cast<std::size_t>(i + 1)] = node(0, YogaDirection::column);
    const float item_h = (i == 0 ? 18.0f : 0.0f) + k_yoga_row_height;
    box(specs[static_cast<std::size_t>(i + 1)], row_w, item_h);
    specs[static_cast<std::size_t>(i + 1)].min_height = item_h;
  }
  return childrenOf(layoutYoga(specs), 1, count);
}

std::vector<YogaFrame> layoutStackedRows(int count, float row_height, float width) {
  const int rows = std::max(count, 0);
  if (rows == 0) {
    return {};
  }
  std::vector<YogaSpec> specs(static_cast<std::size_t>(rows + 1));
  specs[0] = node(-1, YogaDirection::column);
  specs[0].width = std::max(width, 1.0f);
  for (int i = 0; i < rows; ++i) {
    specs[static_cast<std::size_t>(i + 1)] = node(0, YogaDirection::row);
    box(specs[static_cast<std::size_t>(i + 1)], specs[0].width, row_height);
    specs[static_cast<std::size_t>(i + 1)].min_height = row_height;
  }
  return childrenOf(layoutYoga(specs), 1, rows);
}

std::vector<YogaFrame> layoutHierarchyChrome(float panel_w, float panel_h) {
  const float width = std::max(panel_w, 1.0f);
  const float height = std::max(panel_h, 1.0f);
  std::vector<YogaSpec> specs(5);
  specs[0] = node(-1, YogaDirection::column);
  box(specs[0], width, height);
  specs[0].padding_left = 8.0f;
  specs[0].padding_right = 8.0f;
  specs[0].padding_top = 8.0f;
  specs[0].padding_bottom = 8.0f;
  specs[0].gap = 6.0f;
  specs[1] = node(0, YogaDirection::row);
  specs[1].height = 22.0f;
  specs[1].min_height = 22.0f;
  specs[1].flex_shrink = 0.0f;
  specs[1].gap = 4.0f;
  specs[1].align = YogaItemAlign::center;
  specs[2] = node(0, YogaDirection::column);
  specs[2].flex_grow = 1.0f;
  specs[2].flex_shrink = 1.0f;
  specs[2].min_height = 22.0f;
  specs[3] = node(1, YogaDirection::row);
  box(specs[3], 14.0f, 14.0f);
  specs[4] = node(1, YogaDirection::row);
  specs[4].height = 22.0f;
  specs[4].flex_grow = 1.0f;
  specs[4].flex_shrink = 1.0f;
  specs[4].min_width = 24.0f;
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  std::vector<YogaFrame> out(static_cast<std::size_t>(HierarchyChromeSlots::count));
  if (frames.size() >= 5) {
    out[HierarchyChromeSlots::header] = frames[1];
    out[HierarchyChromeSlots::tree] = frames[2];
    out[HierarchyChromeSlots::header_icon] = frames[3];
    out[HierarchyChromeSlots::header_label] = frames[4];
  }
  return out;
}

HierarchyRowPlaces layoutHierarchyRow(float row_width, int depth, int icon_count, float y) {
  const int columns = std::max(depth, 0);
  const int icons = std::max(icon_count, 0);
  const float width = std::max(row_width, 1.0f);
  std::vector<YogaSpec> specs;
  specs.push_back(node(-1, YogaDirection::row));
  box(specs[0], width, k_yoga_row_height);
  specs[0].align = YogaItemAlign::center;
  auto add = [&](float item_w, bool grow) {
    YogaSpec child = node(0, YogaDirection::row);
    child.height = k_yoga_row_height;
    child.flex_shrink = grow ? 1.0f : 0.0f;
    if (grow) {
      child.flex_grow = 1.0f;
      child.min_width = 24.0f;
    } else {
      child.width = item_w;
      child.min_width = item_w;
    }
    specs.push_back(child);
  };
  for (int i = 0; i < columns; ++i) {
    add(18.0f, false);
  }
  add(18.0f, false);
  add(4.0f, false);
  add(16.0f, false);
  add(4.0f, false);
  add(0.0f, true);
  for (int i = 0; i < icons; ++i) {
    if (i > 0) {
      add(2.0f, false);
    }
    add(16.0f, false);
  }
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  HierarchyRowPlaces places;
  places.y = y;
  places.height = k_yoga_row_height;
  int index = 1;
  if (columns >= 2 && index + 1 < static_cast<int>(frames.size())) {
    places.gutter_stride = frames[static_cast<std::size_t>(index + 1)].x -
                            frames[static_cast<std::size_t>(index)].x;
  }
  index += columns;
  if (index < static_cast<int>(frames.size())) {
    places.chevron_x = frames[static_cast<std::size_t>(index)].x;
  }
  index += 2;
  if (index < static_cast<int>(frames.size())) {
    places.checkbox_x = frames[static_cast<std::size_t>(index)].x;
  }
  index += 2;
  if (index < static_cast<int>(frames.size())) {
    places.label_x = frames[static_cast<std::size_t>(index)].x;
    places.label_width = frames[static_cast<std::size_t>(index)].width;
  }
  ++index;
  if (icons > 0 && index < static_cast<int>(frames.size())) {
    places.icon_x = frames[static_cast<std::size_t>(index)].x;
    if (icons > 1) {
      const int second = index + 2;
      if (second < static_cast<int>(frames.size())) {
        places.icon_stride = frames[static_cast<std::size_t>(second)].x - places.icon_x;
      }
    }
  }
  if (!(places.gutter_stride > 0.0f)) {
    places.gutter_stride = 18.0f;
  }
  if (!(places.icon_stride > 0.0f)) {
    places.icon_stride = 18.0f;
  }
  return places;
}

std::vector<LengthRowPlaces> layoutLengthRows(float content_width,
                                              const std::vector<bool>& plain) {
  const float width = std::max(content_width, 1.0f);
  std::vector<YogaSpec> specs(plain.size() + 1);
  specs[0] = node(-1, YogaDirection::column);
  specs[0].width = width;
  specs[0].padding_left = 6.0f;
  specs[0].padding_right = 6.0f;
  specs[0].padding_top = 6.0f;
  specs[0].padding_bottom = 6.0f;
  specs[0].gap = 2.0f;
  for (std::size_t i = 0; i < plain.size(); ++i) {
    specs[i + 1] = node(0, YogaDirection::column);
    box(specs[i + 1], width - 12.0f, plain[i] ? 52.0f : 36.0f);
  }
  const std::vector<YogaFrame> rows = layoutYoga(specs);
  std::vector<LengthRowPlaces> out(plain.size());
  for (std::size_t i = 0; i < plain.size(); ++i) {
    LengthRowPlaces place;
    if (i + 1 < rows.size()) {
      place.y = rows[i + 1].y;
      place.height = rows[i + 1].height;
    }
    const float inner_w = std::max(width - 12.0f, 1.0f);
    std::vector<YogaSpec> inner(plain[i] ? 5 : 3);
    inner[0] = node(-1, YogaDirection::column);
    box(inner[0], inner_w, place.height > 0.0f ? place.height : (plain[i] ? 52.0f : 36.0f));
    inner[1] = node(0, YogaDirection::row);
    box(inner[1], inner_w, 16.0f);
    if (plain[i]) {
      inner[2] = node(0, YogaDirection::row);
      inner[2].flex_grow = 1.0f;
      inner[2].flex_shrink = 1.0f;
      inner[2].min_height = 0.0f;
      inner[3] = node(0, YogaDirection::row);
      box(inner[3], inner_w, 22.0f);
      inner[3].gap = 4.0f;
      inner[3].align = YogaItemAlign::center;
      inner[4] = node(3, YogaDirection::row);
      inner[4].height = 22.0f;
      inner[4].flex_grow = 1.0f;
      inner[4].flex_shrink = 1.0f;
      inner[4].min_width = 24.0f;
      YogaSpec handle = node(3, YogaDirection::row);
      box(handle, 16.0f, 22.0f);
      inner.push_back(handle);
      const std::vector<YogaFrame> parts = layoutYoga(inner);
      if (parts.size() >= 6) {
        place.field_x = parts[4].x;
        place.field_y = parts[3].y + parts[4].y;
        place.field_width = parts[4].width;
        place.handle_x = parts[3].x + parts[5].x;
        place.handle_width = parts[5].width;
      }
    } else {
      inner[2] = node(0, YogaDirection::row);
      box(inner[2], inner_w, 16.0f);
      const std::vector<YogaFrame> parts = layoutYoga(inner);
      if (parts.size() >= 3) {
        place.field_x = parts[2].x;
        place.field_y = parts[2].y;
        place.field_width = parts[2].width;
      }
    }
    out[i] = place;
  }
  return out;
}

FrameTimingLayout layoutFrameTiming(bool unreliable, int pass_count) {
  const int passes = std::max(pass_count, 0);
  const float box_w = 268.0f;
  std::vector<YogaSpec> specs(static_cast<std::size_t>(7 + passes));
  specs[0] = node(-1, YogaDirection::column);
  specs[0].width = box_w;
  specs[0].padding_left = 8.0f;
  specs[0].padding_right = 8.0f;
  specs[0].padding_top = 8.0f;
  specs[0].padding_bottom = 8.0f;
  specs[0].gap = 3.0f;
  const float line_h[6] = {16.0f, 15.0f, 15.0f, unreliable ? 28.0f : 0.0f, 14.0f, 14.0f};
  for (int i = 0; i < 6; ++i) {
    specs[static_cast<std::size_t>(i + 1)] = node(0, YogaDirection::row);
    box(specs[static_cast<std::size_t>(i + 1)], box_w - 16.0f, line_h[i]);
    specs[static_cast<std::size_t>(i + 1)].min_height = line_h[i];
  }
  for (int i = 0; i < passes; ++i) {
    specs[static_cast<std::size_t>(7 + i)] = node(0, YogaDirection::row);
    box(specs[static_cast<std::size_t>(7 + i)], box_w - 16.0f, 14.0f);
    specs[static_cast<std::size_t>(7 + i)].min_height = 14.0f;
  }
  const std::vector<YogaFrame> frames = layoutYoga(specs);
  FrameTimingLayout laid;
  if (!frames.empty()) {
    laid.box = frames[0];
  }
  laid.lines = childrenOf(frames, 1, 6);
  laid.passes = childrenOf(frames, 7, passes);
  return laid;
}

namespace {

std::vector<YogaFrame> centeredColumn(float window_w, float window_h, float gap,
                                      const std::vector<std::pair<float, float>>& items) {
  const float width = std::max(window_w, 1.0f);
  const float height = std::max(window_h, 1.0f);
  std::vector<YogaSpec> specs(items.size() + 1);
  specs[0] = node(-1, YogaDirection::column);
  box(specs[0], width, height);
  specs[0].justify = YogaJustify::center;
  specs[0].align = YogaItemAlign::center;
  specs[0].gap = gap;
  specs[0].padding_top = 24.0f;
  specs[0].padding_bottom = 24.0f;
  specs[0].padding_left = 24.0f;
  specs[0].padding_right = 24.0f;
  for (std::size_t i = 0; i < items.size(); ++i) {
    specs[i + 1] = node(0, YogaDirection::row);
    box(specs[i + 1], items[i].first, items[i].second);
    specs[i + 1].min_width = items[i].first;
    specs[i + 1].min_height = items[i].second;
  }
  return childrenOf(layoutYoga(specs), 1, static_cast<int>(items.size()));
}

}  // namespace

std::vector<YogaFrame> layoutHudStart(float window_w, float window_h) {
  // main_menu.tscn: VBox at ~1.1% from the left, top at ~53% of the height.
  // Plain left-aligned text rows, no centered column.
  const float width = std::max(window_w, 1.0f);
  const float height = std::max(window_h, 1.0f);
  const float item_h = std::clamp(height * 0.068f, 36.0f, 72.0f);
  const float item_w = std::max(240.0f, width * 0.2f);
  const float gap = std::max(6.0f, height * 0.012f);
  constexpr int kItems = HudStartSlots::count;
  const float total = item_h * static_cast<float>(kItems) + gap * static_cast<float>(kItems - 1);
  const float margin = 8.0f;
  const float top = std::max(0.0f, std::min(height * 0.533f, height - total - margin));

  std::vector<YogaSpec> specs(static_cast<std::size_t>(kItems) + 1);
  specs[0] = node(-1, YogaDirection::column);
  box(specs[0], width, height);
  specs[0].justify = YogaJustify::start;
  specs[0].align = YogaItemAlign::start;
  specs[0].gap = gap;
  specs[0].padding_left = width * 0.011f;
  specs[0].padding_top = top;
  for (int i = 0; i < kItems; ++i) {
    YogaSpec& item = specs[static_cast<std::size_t>(i) + 1];
    item = node(0, YogaDirection::row);
    box(item, item_w, item_h);
    item.min_width = item_w;
    item.min_height = item_h;
  }
  return childrenOf(layoutYoga(specs), 1, kItems);
}

std::vector<YogaFrame> layoutHudPause(float window_w, float window_h) {
  // Slot 0 is the "Paused." label, then Continue, Save Game, Load Game,
  // Main Menu, Settings, and the quit button (pause.tscn order).
  return centeredColumn(window_w, window_h, 10.0f,
                        {{240.0f, 48.0f},
                         {240.0f, 36.0f},
                         {240.0f, 36.0f},
                         {240.0f, 36.0f},
                         {240.0f, 36.0f},
                         {240.0f, 36.0f},
                         {240.0f, 36.0f}});
}

std::vector<YogaFrame> layoutHudSettingsTab(float window_w, float window_h, int tab) {
  if (tab < 0 || tab > 3) {
    tab = 0;
  }
  const float width = std::max(window_w, 1.0f);
  const float height = std::max(window_h, 1.0f);
  std::vector<YogaSpec> specs;
  specs.push_back(node(-1, YogaDirection::column));
  box(specs[0], width, height);
  specs[0].justify = YogaJustify::center;
  specs[0].align = YogaItemAlign::center;
  specs[0].gap = 10.0f;
  specs[0].padding_top = 24.0f;
  specs[0].padding_bottom = 24.0f;
  specs[0].padding_left = 24.0f;
  specs[0].padding_right = 24.0f;

  auto add = [&](int parent, float w, float h) {
    const int index = static_cast<int>(specs.size());
    specs.push_back(node(parent, YogaDirection::row));
    box(specs.back(), w, h);
    specs.back().min_width = w;
    specs.back().min_height = h;
    return index;
  };
  auto add_row = [&](int parent, float w, float h) {
    const int index = add(parent, w, h);
    specs[static_cast<std::size_t>(index)].gap = 8.0f;
    specs[static_cast<std::size_t>(index)].align = YogaItemAlign::center;
    return index;
  };

  std::array<int, HudSettingsSlots::count> slot_of{};
  slot_of.fill(-1);
  slot_of[HudSettingsSlots::title] = add(0, 258.0f, 40.0f);
  const int tabs = add_row(0, 464.0f, 36.0f);
  slot_of[HudSettingsSlots::tab_general] = add(tabs, 110.0f, 36.0f);
  slot_of[HudSettingsSlots::tab_graphics] = add(tabs, 110.0f, 36.0f);
  slot_of[HudSettingsSlots::tab_sounds] = add(tabs, 110.0f, 36.0f);
  slot_of[HudSettingsSlots::tab_controls] = add(tabs, 110.0f, 36.0f);

  if (tab == 0) {
    slot_of[HudSettingsSlots::auto_save] = add(0, 220.0f, 36.0f);
  } else if (tab == 1) {
    const int window_row = add_row(0, 360.0f, 36.0f);
    slot_of[HudSettingsSlots::window_label] = add(window_row, 168.0f, 28.0f);
    slot_of[HudSettingsSlots::window_button] = add(window_row, 184.0f, 36.0f);
    const int resolution_row = add_row(0, 360.0f, 36.0f);
    slot_of[HudSettingsSlots::resolution_label] = add(resolution_row, 168.0f, 28.0f);
    slot_of[HudSettingsSlots::resolution_button] = add(resolution_row, 184.0f, 36.0f);
    const int shadow_row = add_row(0, 360.0f, 36.0f);
    slot_of[HudSettingsSlots::shadow_label] = add(shadow_row, 168.0f, 28.0f);
    slot_of[HudSettingsSlots::shadow_button] = add(shadow_row, 184.0f, 36.0f);
    slot_of[HudSettingsSlots::dof] = add(0, 220.0f, 36.0f);
    slot_of[HudSettingsSlots::aa] = add(0, 220.0f, 36.0f);
  } else if (tab == 2) {
    for (int volume = 0; volume < 5; ++volume) {
      const int row = add_row(0, 234.0f, 36.0f);
      const int base = HudSettingsSlots::volume0 + volume * 4;
      slot_of[static_cast<std::size_t>(base)] = add(row, 90.0f, 28.0f);
      slot_of[static_cast<std::size_t>(base + 1)] = add(row, 36.0f, 28.0f);
      slot_of[static_cast<std::size_t>(base + 2)] = add(row, 48.0f, 28.0f);
      slot_of[static_cast<std::size_t>(base + 3)] = add(row, 36.0f, 28.0f);
    }
    slot_of[HudSettingsSlots::bass_cut] = add(0, 220.0f, 36.0f);
    const int freq_row = add_row(0, 234.0f, 36.0f);
    slot_of[HudSettingsSlots::freq_label] = add(freq_row, 90.0f, 28.0f);
    slot_of[HudSettingsSlots::freq_minus] = add(freq_row, 36.0f, 28.0f);
    slot_of[HudSettingsSlots::freq_value] = add(freq_row, 48.0f, 28.0f);
    slot_of[HudSettingsSlots::freq_plus] = add(freq_row, 36.0f, 28.0f);
    slot_of[HudSettingsSlots::mono] = add(0, 220.0f, 36.0f);
  } else {
    slot_of[HudSettingsSlots::move_label] = add(0, 240.0f, 28.0f);
    slot_of[HudSettingsSlots::pause_label] = add(0, 240.0f, 28.0f);
    slot_of[HudSettingsSlots::bark_label] = add(0, 240.0f, 28.0f);
    const int mouse_row = add_row(0, 360.0f, 36.0f);
    slot_of[HudSettingsSlots::mouse_label] = add(mouse_row, 176.0f, 28.0f);
    slot_of[HudSettingsSlots::mouse_minus] = add(mouse_row, 36.0f, 28.0f);
    slot_of[HudSettingsSlots::mouse_value] = add(mouse_row, 48.0f, 28.0f);
    slot_of[HudSettingsSlots::mouse_plus] = add(mouse_row, 36.0f, 28.0f);
  }
  slot_of[HudSettingsSlots::apply] = add(0, 240.0f, 36.0f);
  slot_of[HudSettingsSlots::back] = add(0, 240.0f, 36.0f);

  const std::vector<YogaFrame> frames = layoutYoga(specs);
  std::vector<YogaFrame> out(static_cast<std::size_t>(HudSettingsSlots::count));
  for (int slot = 0; slot < HudSettingsSlots::count; ++slot) {
    const int index = slot_of[static_cast<std::size_t>(slot)];
    if (index <= 0 || index >= static_cast<int>(frames.size())) {
      continue;
    }
    YogaFrame frame = frames[static_cast<std::size_t>(index)];
    int parent = specs[static_cast<std::size_t>(index)].parent;
    while (parent > 0) {
      frame.x += frames[static_cast<std::size_t>(parent)].x;
      frame.y += frames[static_cast<std::size_t>(parent)].y;
      parent = specs[static_cast<std::size_t>(parent)].parent;
    }
    out[static_cast<std::size_t>(slot)] = frame;
  }
  return out;
}

std::vector<YogaFrame> layoutHudSettings(float window_w, float window_h) {
  return layoutHudSettingsTab(window_w, window_h, 0);
}

}  // namespace Blunder
