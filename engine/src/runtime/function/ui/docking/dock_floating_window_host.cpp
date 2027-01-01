#include "runtime/function/ui/docking/dock_floating_window_host.h"

#include <algorithm>
#include <string_view>

#include <EASTL/algorithm.h>
#include <EASTL/sort.h>

#include <glm/vec2.hpp>

#include "runtime/core/base/macro.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/slint/slint_system.h"
#include "runtime/function/ui/docking/dock_auto_hide.h"
#include "runtime/function/ui/docking/dock_floating.h"
#include "runtime/function/ui/docking/dock_node.h"
#include "runtime/function/ui/docking/dock_widget.h"
#include "runtime/platform/window/window_system.h"

namespace Blunder {

namespace {

slint::SharedString toSharedString(const eastl::string& value) {
  return slint::SharedString(value.c_str());
}

bool clipAnatomyKeyEqual(const ClipAnatomyKey& a, const ClipAnatomyKey& b) {
  return a.time == b.time && a.key_index == b.key_index &&
         a.selected == b.selected && a.label == b.label;
}

bool clipAnatomyRowMetaEqual(const ClipAnatomyRow& a, const ClipAnatomyRow& b) {
  return a.is_group == b.is_group && a.is_method_track == b.is_method_track &&
         a.bone == b.bone && a.label == b.label && a.channel == b.channel &&
         a.collapsed == b.collapsed;
}

void syncFloatingClipAnatomyRows(
    FloatingPanelWindow& ui,
    const eastl::vector<NativeFloatClipAnatomyRow>& src_rows) {
  auto existing = ui.get_anim_preview_anatomy_rows();
  auto model =
      std::dynamic_pointer_cast<slint::VectorModel<ClipAnatomyRow>>(existing);
  if (!model) {
    model = std::make_shared<slint::VectorModel<ClipAnatomyRow>>();
    for (const NativeFloatClipAnatomyRow& row : src_rows) {
      ClipAnatomyRow slint_row{};
      slint_row.is_group = row.is_group;
      slint_row.is_method_track = row.is_method_track;
      slint_row.bone = toSharedString(row.bone);
      slint_row.label = toSharedString(row.label);
      slint_row.channel = row.channel;
      slint_row.collapsed = row.collapsed;
      auto keys = std::make_shared<slint::VectorModel<ClipAnatomyKey>>();
      for (const NativeFloatClipAnatomyKey& k : row.keys) {
        ClipAnatomyKey key{};
        key.time = k.time;
        key.key_index = k.key_index;
        key.selected = k.selected;
        key.label = toSharedString(k.label);
        keys->push_back(key);
      }
      slint_row.keys = keys;
      model->push_back(slint_row);
    }
    ui.set_anim_preview_anatomy_rows(model);
    return;
  }

  const size_t cur_count = model->row_count();
  const size_t new_count = src_rows.size();
  const size_t common = std::min(cur_count, new_count);
  for (size_t i = 0; i < common; ++i) {
    const NativeFloatClipAnatomyRow& src = src_rows[i];
    ClipAnatomyRow next{};
    next.is_group = src.is_group;
    next.is_method_track = src.is_method_track;
    next.bone = toSharedString(src.bone);
    next.label = toSharedString(src.label);
    next.channel = src.channel;
    next.collapsed = src.collapsed;

    const auto cur_opt = model->row_data(i);
    if (!cur_opt.has_value()) {
      auto keys = std::make_shared<slint::VectorModel<ClipAnatomyKey>>();
      for (const NativeFloatClipAnatomyKey& k : src.keys) {
        ClipAnatomyKey key{};
        key.time = k.time;
        key.key_index = k.key_index;
        key.selected = k.selected;
        key.label = toSharedString(k.label);
        keys->push_back(key);
      }
      next.keys = keys;
      model->set_row_data(i, next);
      continue;
    }

    ClipAnatomyRow cur = *cur_opt;
    auto keys_model =
        std::dynamic_pointer_cast<slint::VectorModel<ClipAnatomyKey>>(cur.keys);
    bool replaced_keys = false;
    if (!keys_model) {
      keys_model = std::make_shared<slint::VectorModel<ClipAnatomyKey>>();
      replaced_keys = true;
    }
    const size_t cur_k = keys_model->row_count();
    const size_t new_k = src.keys.size();
    const size_t common_k = std::min(cur_k, new_k);
    for (size_t k = 0; k < common_k; ++k) {
      ClipAnatomyKey nk{};
      nk.time = src.keys[k].time;
      nk.key_index = src.keys[k].key_index;
      nk.selected = src.keys[k].selected;
      nk.label = toSharedString(src.keys[k].label);
      const auto ck = keys_model->row_data(k);
      if (!ck.has_value() || !clipAnatomyKeyEqual(*ck, nk)) {
        keys_model->set_row_data(k, nk);
      }
    }
    for (size_t k = cur_k; k < new_k; ++k) {
      ClipAnatomyKey nk{};
      nk.time = src.keys[k].time;
      nk.key_index = src.keys[k].key_index;
      nk.selected = src.keys[k].selected;
      nk.label = toSharedString(src.keys[k].label);
      keys_model->push_back(nk);
    }
    while (keys_model->row_count() > new_k) {
      keys_model->erase(keys_model->row_count() - 1);
    }

    if (replaced_keys || !clipAnatomyRowMetaEqual(cur, next)) {
      next.keys = keys_model;
      model->set_row_data(i, next);
    }
  }
  for (size_t i = cur_count; i < new_count; ++i) {
    const NativeFloatClipAnatomyRow& src = src_rows[i];
    ClipAnatomyRow slint_row{};
    slint_row.is_group = src.is_group;
    slint_row.is_method_track = src.is_method_track;
    slint_row.bone = toSharedString(src.bone);
    slint_row.label = toSharedString(src.label);
    slint_row.channel = src.channel;
    slint_row.collapsed = src.collapsed;
    auto keys = std::make_shared<slint::VectorModel<ClipAnatomyKey>>();
    for (const NativeFloatClipAnatomyKey& k : src.keys) {
      ClipAnatomyKey key{};
      key.time = k.time;
      key.key_index = k.key_index;
      key.selected = k.selected;
      key.label = toSharedString(k.label);
      keys->push_back(key);
    }
    slint_row.keys = keys;
    model->push_back(slint_row);
  }
  while (model->row_count() > new_count) {
    model->erase(model->row_count() - 1);
  }
}

void bindFloatingAssetDrag(FloatingPanelWindow& component) {
  auto ends_with = [](std::string_view value, std::string_view suffix) {
    return value.size() >= suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
  };
  auto& drag = component.global<EditorAssetDrag>();
  drag.on_path_to_transfer([ends_with](const slint::SharedString& path) {
    const std::string_view view(path.data(), path.size());
    if (ends_with(view, ".texture.yaml") ||
        ends_with(view, ".animation.yaml") || ends_with(view, ".anim.asset")) {
      return slint::DataTransfer(path);
    }
    return slint::DataTransfer();
  });
  drag.on_transfer_to_path([](const slint::DataTransfer& data) {
    return data.plain_text().value_or(slint::SharedString());
  });
  drag.on_can_drop_texture([ends_with](const slint::DataTransfer& data) {
    const auto text = data.plain_text();
    if (!text.has_value()) {
      return false;
    }
    return ends_with(std::string_view(text->data(), text->size()), ".texture.yaml");
  });
  drag.on_can_drop_clip([ends_with](const slint::DataTransfer& data) {
    const auto text = data.plain_text();
    if (!text.has_value()) {
      return false;
    }
    const std::string_view view(text->data(), text->size());
    return ends_with(view, ".animation.yaml") || ends_with(view, ".anim.asset");
  });
}

eastl::hash_map<DockId, std::optional<slint::ComponentHandle<FloatingPanelWindow>>>
    g_float_components;

std::optional<slint::ComponentHandle<FloatingPanelWindow>>* componentFor(
    DockId node_id) {
  return &g_float_components[node_id];
}

}  // namespace

void DockFloatingWindowHost::initialize(WindowSystem* window_system,
                                        SlintSystem* slint_system) {
  m_window_system = window_system;
  m_slint_system = slint_system;
  m_child_windows = slint_system != nullptr ? &slint_system->childWindowRegistry() : nullptr;
}

void DockFloatingWindowHost::shutdown() {
  for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
    destroyEntry(it->second);
  }
  m_entries.clear();
  g_float_components.clear();
  if (m_child_windows) {
    m_child_windows->destroyAll();
  }
  m_window_system = nullptr;
  m_slint_system = nullptr;
}

DockFloatingWindowHost::FloatEntry* DockFloatingWindowHost::findEntry(DockId node_id) {
  const auto it = m_entries.find(node_id);
  return it != m_entries.end() ? &it->second : nullptr;
}

const DockFloatingWindowHost::FloatEntry* DockFloatingWindowHost::findEntry(
    DockId node_id) const {
  const auto it = m_entries.find(node_id);
  return it != m_entries.end() ? &it->second : nullptr;
}

DockFloatingWindowHost::FloatEntry* DockFloatingWindowHost::findEntryByWindowId(
    SDL_WindowID window_id) {
  for (auto& pair : m_entries) {
    if (pair.second.sdl_window != nullptr &&
        m_child_windows->windowId(pair.second.sdl_window) == window_id) {
      return &pair.second;
    }
  }
  return nullptr;
}

void DockFloatingWindowHost::destroyEntry(FloatEntry& entry) {
  SDL_Window* window = entry.sdl_window;
  if (m_slint_system != nullptr && window != nullptr) {
    m_slint_system->unregisterSlintChildAdapter(window);
  }
  if (auto* component = componentFor(entry.node_id); component && *component) {
    (*component)->operator->()->hide();
    component->reset();
    g_float_components.erase(entry.node_id);
  }
  m_float_inspector_bindings.erase(entry.node_id);
  if (window != nullptr && m_child_windows != nullptr) {
    m_child_windows->destroy(window);
    entry.sdl_window = nullptr;
  }
}

glm::vec2 DockFloatingWindowHost::toDockLocal(SDL_Window* float_window, float local_x,
                                              float local_y) const {
  return m_child_windows->floatLocalToDockLocal(float_window, local_x, local_y,
                                               m_docking_origin_x, m_docking_origin_y);
}

void DockFloatingWindowHost::syncTabs(DockManager& manager, FloatEntry& entry) {
  auto* component = componentFor(entry.node_id);
  if (!component || !*component) {
    return;
  }

  const std::shared_ptr<DockNode> float_node = manager.findNode(entry.node_id);
  if (!float_node || !float_node->isFloating()) {
    return;
  }
  const std::shared_ptr<DockNode> container = float_node->floatingContent();
  if (!container || !container->isContainer()) {
    return;
  }

  const DockLayoutMetrics& metrics = manager.metrics();
  const DockRect& frame = float_node->floatingRect();
  const float tab_h = metrics.chrome_bar_height;
  const auto& widgets = container->widgets();
  if (widgets.empty()) {
    (*component)->operator->()->set_tabs(std::make_shared<slint::VectorModel<DockTab>>());
    return;
  }

  float tab_w = metrics.tab_width;
  const float max_w =
      frame.width > 0.0f ? frame.width / static_cast<float>(widgets.size()) : tab_w;
  if (tab_w > max_w) {
    tab_w = max_w;
  }

  auto tab_model = std::make_shared<slint::VectorModel<DockTab>>();
  float tab_x = 0.0f;
  const DockAutoHideFlag auto_hide_config = manager.autoHideConfig();
  const DockId container_id = container->id();

  for (size_t i = 0; i < widgets.size(); ++i) {
    const auto& widget = widgets[i];
    if (!widget) {
      continue;
    }
    DockTab row{};
    row.widget_id = static_cast<int>(widget->id());
    row.container_id = static_cast<int>(container_id);
    row.title = toSharedString(widget->title());
    row.panel_kind = static_cast<int>(widget->panelKind());
    row.active = static_cast<int>(i) == container->activeIndex();
    row.show_pin = testAutoHideFlag(auto_hide_config,
                                    DockAutoHideFlag::dock_area_has_pin_button) &&
                   hasDockWidgetFeature(widget->features(), DockWidgetFeature::pinnable);
    row.x = tab_x;
    row.y = 0.0f;
    row.width = tab_w;
    row.height = tab_h;
    tab_x += tab_w;
    tab_model->push_back(row);
  }
  (*component)->operator->()->set_tabs(tab_model);
}

void DockFloatingWindowHost::applySnapshotToEntry(FloatEntry& entry,
                                                  const NativeFloatPanelSnapshot& snapshot) {
  auto* component = componentFor(entry.node_id);
  if (!component || !*component) {
    return;
  }
  auto& ui = *(*component)->operator->();
  switch (snapshot.panel_kind) {
    case DockPanelKind::hierarchy: {
      auto fill_row = [](HierarchyTreeRow& slint_row, const NativeFloatHierarchyRow& row,
                         std::size_t) {
        slint_row.entity_id = row.entity_id;
        slint_row.name = toSharedString(row.name);
        slint_row.depth = row.depth;
        slint_row.expanded = row.expanded;
        slint_row.has_children = row.has_children;
        slint_row.selected = row.selected;
        slint_row.is_last_sibling = row.is_last_sibling;
        slint_row.ancestor_cont_mask = row.ancestor_cont_mask;
        slint_row.object_active = row.object_active;
        slint_row.active_in_hierarchy = row.active_in_hierarchy;
        auto icons = std::make_shared<slint::VectorModel<HierarchyRowIcon>>();
        const size_t icon_n = row.icon_kinds.size();
        for (size_t i = 0; i < icon_n; ++i) {
          HierarchyRowIcon icon{};
          icon.kind = row.icon_kinds[i];
          icon.index = i < row.icon_indices.size() ? row.icon_indices[i] : 0;
          icons->push_back(icon);
        }
        slint_row.icons = icons;
      };
      const auto existing = ui.get_hierarchy_tree_rows();
      bool patch = existing && existing->row_count() == snapshot.hierarchy_rows.size();
      if (patch) {
        for (std::size_t i = 0; i < snapshot.hierarchy_rows.size(); ++i) {
          const auto cur = existing->row_data(i);
          if (!cur.has_value() ||
              cur->entity_id != snapshot.hierarchy_rows[i].entity_id) {
            patch = false;
            break;
          }
        }
      }
      if (patch) {
        for (std::size_t i = 0; i < snapshot.hierarchy_rows.size(); ++i) {
          HierarchyTreeRow slint_row = existing->row_data(i).value();
          const NativeFloatHierarchyRow& row = snapshot.hierarchy_rows[i];
          if (slint_row.name != toSharedString(row.name) ||
              slint_row.depth != row.depth ||
              slint_row.expanded != row.expanded ||
              slint_row.has_children != row.has_children ||
              slint_row.selected != row.selected ||
              slint_row.is_last_sibling != row.is_last_sibling ||
              slint_row.ancestor_cont_mask != row.ancestor_cont_mask ||
              slint_row.object_active != row.object_active ||
              slint_row.active_in_hierarchy != row.active_in_hierarchy) {
            fill_row(slint_row, row, i);
            existing->set_row_data(i, slint_row);
          } else {
            const auto cur_icons = slint_row.icons;
            bool icons_differ =
                !cur_icons || cur_icons->row_count() != row.icon_kinds.size();
            if (!icons_differ) {
              for (size_t k = 0; k < row.icon_kinds.size(); ++k) {
                const auto icon = cur_icons->row_data(k);
                const int want_index =
                    k < row.icon_indices.size() ? row.icon_indices[k] : 0;
                if (!icon.has_value() || icon->kind != row.icon_kinds[k] ||
                    icon->index != want_index) {
                  icons_differ = true;
                  break;
                }
              }
            }
            if (icons_differ) {
              fill_row(slint_row, row, i);
              existing->set_row_data(i, slint_row);
            }
          }
        }
      } else {
        auto rows = std::make_shared<slint::VectorModel<HierarchyTreeRow>>();
        for (std::size_t i = 0; i < snapshot.hierarchy_rows.size(); ++i) {
          const NativeFloatHierarchyRow& row = snapshot.hierarchy_rows[i];
          HierarchyTreeRow slint_row{};
          fill_row(slint_row, row, i);
          rows->push_back(slint_row);
        }
        ui.set_hierarchy_tree_rows(rows);
      }
      ui.set_hierarchy_selected_entity_id(snapshot.hierarchy_selected_entity_id);
      ui.set_hierarchy_scene_display_name(
          toSharedString(snapshot.hierarchy_scene_display_name));
      break;
    }
    case DockPanelKind::inspector:
      ui.set_inspector_has_selection(snapshot.inspector_has_selection);
      ui.set_inspector_entity_name(toSharedString(snapshot.inspector_entity_name));
      ui.set_inspector_object_active(snapshot.inspector_object_active);
      ui.set_inspector_object_active_mixed(snapshot.inspector_object_active_mixed);
      ui.set_inspector_pos_x(snapshot.inspector_pos_x);
      ui.set_inspector_pos_y(snapshot.inspector_pos_y);
      ui.set_inspector_pos_z(snapshot.inspector_pos_z);
      ui.set_inspector_rot_x(snapshot.inspector_rot_x);
      ui.set_inspector_rot_y(snapshot.inspector_rot_y);
      ui.set_inspector_rot_z(snapshot.inspector_rot_z);
      ui.set_inspector_scale_x(snapshot.inspector_scale_x);
      ui.set_inspector_scale_y(snapshot.inspector_scale_y);
      ui.set_inspector_scale_z(snapshot.inspector_scale_z);
      ui.set_inspector_quat_x(snapshot.inspector_quat_x);
      ui.set_inspector_quat_y(snapshot.inspector_quat_y);
      ui.set_inspector_quat_z(snapshot.inspector_quat_z);
      ui.set_inspector_quat_w(snapshot.inspector_quat_w);
      ui.set_inspector_pos_x_mixed(snapshot.inspector_pos_x_mixed);
      ui.set_inspector_pos_y_mixed(snapshot.inspector_pos_y_mixed);
      ui.set_inspector_pos_z_mixed(snapshot.inspector_pos_z_mixed);
      ui.set_inspector_rot_x_mixed(snapshot.inspector_rot_x_mixed);
      ui.set_inspector_rot_y_mixed(snapshot.inspector_rot_y_mixed);
      ui.set_inspector_rot_z_mixed(snapshot.inspector_rot_z_mixed);
      ui.set_inspector_scale_x_mixed(snapshot.inspector_scale_x_mixed);
      ui.set_inspector_scale_y_mixed(snapshot.inspector_scale_y_mixed);
      ui.set_inspector_scale_z_mixed(snapshot.inspector_scale_z_mixed);
      ui.set_inspector_transform_expanded(snapshot.inspector_transform_expanded);
      ui.set_inspector_rotation_edit_mode_euler(
          snapshot.inspector_rotation_edit_mode_euler);
      ui.set_inspector_scale_link_enabled(snapshot.inspector_scale_link_enabled);
      ui.set_inspector_multi_edit_visible(snapshot.inspector_multi_edit_visible);
      ui.set_inspector_multi_edit_absolute(snapshot.inspector_multi_edit_absolute);
      {
        auto behaviour_model = std::make_shared<slint::VectorModel<BehaviourRow>>();
        for (const NativeFloatBehaviourRow& row : snapshot.inspector_behaviours) {
          BehaviourRow slint_row{};
          slint_row.behaviour_id = row.behaviour_id;
          slint_row.type_name = toSharedString(row.type_name);
          slint_row.missing = row.missing;
          auto prop_model = std::make_shared<slint::VectorModel<BehaviourPropRow>>();
          for (const NativeFloatBehaviourPropRow& prop : row.props) {
            BehaviourPropRow slint_prop{};
            slint_prop.key = toSharedString(prop.key);
            slint_prop.kind = toSharedString(prop.kind);
            slint_prop.bool_value = prop.bool_value;
            slint_prop.number_value = prop.number_value;
            slint_prop.string_value = toSharedString(prop.string_value);
            slint_prop.missing_type = prop.missing_type;
            slint_prop.clip_name_invalid = prop.clip_name_invalid;
            prop_model->push_back(slint_prop);
          }
          slint_row.props = prop_model;
          behaviour_model->push_back(slint_row);
        }
        ui.set_inspector_behaviours(behaviour_model);
        auto choices_model = std::make_shared<slint::VectorModel<slint::SharedString>>();
        for (const eastl::string& choice : snapshot.inspector_behaviour_type_choices) {
          choices_model->push_back(toSharedString(choice));
        }
        ui.set_inspector_behaviour_type_choices(choices_model);
        auto clip_name_choices =
            std::make_shared<slint::VectorModel<slint::SharedString>>();
        for (const eastl::string& choice :
             snapshot.inspector_behaviour_clip_name_choices) {
          clip_name_choices->push_back(toSharedString(choice));
        }
        ui.set_inspector_behaviour_clip_name_choices(clip_name_choices);
        ui.set_inspector_behaviours_expanded(snapshot.inspector_behaviours_expanded);
      }
      {
        auto skeleton_model = std::make_shared<slint::VectorModel<SkeletonModifierRow>>();
        for (const NativeFloatSkeletonModifierRow& row : snapshot.inspector_skeleton_modifiers) {
          SkeletonModifierRow slint_row{};
          slint_row.modifier_index = row.modifier_index;
          slint_row.type_name = toSharedString(row.type_name);
          slint_row.enabled = row.enabled;
          slint_row.missing = row.missing;
          slint_row.bone_name = toSharedString(row.bone_name);
          slint_row.open_amount = row.open_amount;
          slint_row.attach_driven = row.attach_driven;
          slint_row.target_x = row.target_x;
          slint_row.target_y = row.target_y;
          slint_row.target_z = row.target_z;
          slint_row.child_entity_name = toSharedString(row.child_entity_name);
          slint_row.end_bone_name = toSharedString(row.end_bone_name);
          slint_row.stiffness = row.stiffness;
          slint_row.drag = row.drag;
          slint_row.gravity_x = row.gravity_x;
          slint_row.gravity_y = row.gravity_y;
          slint_row.gravity_z = row.gravity_z;
          slint_row.end_bone_length = row.end_bone_length;
          skeleton_model->push_back(slint_row);
        }
        ui.set_inspector_skeleton_modifiers(skeleton_model);
        auto skeleton_choices_model =
            std::make_shared<slint::VectorModel<slint::SharedString>>();
        for (const eastl::string& choice : snapshot.inspector_skeleton_modifier_type_choices) {
          skeleton_choices_model->push_back(toSharedString(choice));
        }
        ui.set_inspector_skeleton_modifier_type_choices(skeleton_choices_model);
        ui.set_inspector_skeleton_modifiers_expanded(
            snapshot.inspector_skeleton_modifiers_expanded);
      }
      ui.set_inspector_has_camera(snapshot.inspector_has_camera);
      ui.set_inspector_camera_fov(snapshot.inspector_camera_fov);
      ui.set_inspector_camera_near(snapshot.inspector_camera_near);
      ui.set_inspector_camera_far(snapshot.inspector_camera_far);
      ui.set_inspector_camera_is_main(snapshot.inspector_camera_is_main);
      ui.set_inspector_camera_dof_enabled(snapshot.inspector_camera_dof_enabled);
      ui.set_inspector_camera_dof_near(snapshot.inspector_camera_dof_near);
      ui.set_inspector_camera_dof_transition(snapshot.inspector_camera_dof_transition);
      ui.set_inspector_camera_dof_amount(snapshot.inspector_camera_dof_amount);
      ui.set_inspector_camera_expanded(snapshot.inspector_camera_expanded);
      ui.set_inspector_has_camera_follow(snapshot.inspector_has_camera_follow);
      ui.set_inspector_follow_enabled(snapshot.inspector_follow_enabled);
      ui.set_inspector_follow_mode(toSharedString(snapshot.inspector_follow_mode));
      ui.set_inspector_follow_hybrid_blend(snapshot.inspector_follow_hybrid_blend);
      ui.set_inspector_follow_smoothing(snapshot.inspector_follow_smoothing);
      ui.set_inspector_follow_near_arm(snapshot.inspector_follow_near_arm);
      ui.set_inspector_follow_far_arm(snapshot.inspector_follow_far_arm);
      ui.set_inspector_follow_near_pitch(snapshot.inspector_follow_near_pitch);
      ui.set_inspector_follow_far_pitch(snapshot.inspector_follow_far_pitch);
      ui.set_inspector_follow_near_fov(snapshot.inspector_follow_near_fov);
      ui.set_inspector_follow_far_fov(snapshot.inspector_follow_far_fov);
      ui.set_inspector_follow_look_height(snapshot.inspector_follow_look_height);
      ui.set_inspector_follow_zoom_threshold(snapshot.inspector_follow_zoom_threshold);
      ui.set_inspector_follow_max_tether(snapshot.inspector_follow_max_tether);
      ui.set_inspector_follow_close_share(snapshot.inspector_follow_close_share);
      ui.set_inspector_follow_far_share(snapshot.inspector_follow_far_share);
      ui.set_inspector_follow_pan_limit(snapshot.inspector_follow_pan_limit);
      ui.set_inspector_follow_dof_enabled(snapshot.inspector_follow_dof_enabled);
      ui.set_inspector_follow_dof_transition(snapshot.inspector_follow_dof_transition);
      ui.set_inspector_follow_dof_amount(snapshot.inspector_follow_dof_amount);
      ui.set_inspector_follow_primary_group(
          toSharedString(snapshot.inspector_follow_primary_group));
      ui.set_inspector_follow_secondary_group(
          toSharedString(snapshot.inspector_follow_secondary_group));
      ui.set_inspector_camera_follow_expanded(snapshot.inspector_camera_follow_expanded);
      ui.set_inspector_has_tether(snapshot.inspector_has_tether);
      ui.set_inspector_tether_enabled(snapshot.inspector_tether_enabled);
      ui.set_inspector_tether_primary_group(
          toSharedString(snapshot.inspector_tether_primary_group));
      ui.set_inspector_tether_handler_group(
          toSharedString(snapshot.inspector_tether_handler_group));
      ui.set_inspector_tether_pivot_group(
          toSharedString(snapshot.inspector_tether_pivot_group));
      ui.set_inspector_tether_secured_anchor(
          toSharedString(snapshot.inspector_tether_secured_anchor));
      ui.set_inspector_tether_max_length(snapshot.inspector_tether_max_length);
      ui.set_inspector_tether_locking_threshold(snapshot.inspector_tether_locking_threshold);
      ui.set_inspector_tether_ribbon_width(snapshot.inspector_tether_ribbon_width);
      ui.set_inspector_tether_color_r(snapshot.inspector_tether_color_r);
      ui.set_inspector_tether_color_g(snapshot.inspector_tether_color_g);
      ui.set_inspector_tether_color_b(snapshot.inspector_tether_color_b);
      ui.set_inspector_tether_fixed_height(snapshot.inspector_tether_fixed_height);
      ui.set_inspector_tether_start_secured(snapshot.inspector_tether_start_secured);
      ui.set_inspector_tether_expanded(snapshot.inspector_tether_expanded);
      ui.set_inspector_has_light(snapshot.inspector_has_light);
      ui.set_inspector_light_type(snapshot.inspector_light_type);
      ui.set_inspector_light_color_r(snapshot.inspector_light_color_r);
      ui.set_inspector_light_color_g(snapshot.inspector_light_color_g);
      ui.set_inspector_light_color_b(snapshot.inspector_light_color_b);
      ui.set_inspector_light_intensity(snapshot.inspector_light_intensity);
      ui.set_inspector_light_enabled(snapshot.inspector_light_enabled);
      ui.set_inspector_light_negative(snapshot.inspector_light_negative);
      ui.set_inspector_light_contribution(snapshot.inspector_light_contribution);
      ui.set_inspector_light_range(snapshot.inspector_light_range);
      ui.set_inspector_light_inner_cone(snapshot.inspector_light_inner_cone);
      ui.set_inspector_light_outer_cone(snapshot.inspector_light_outer_cone);
      ui.set_inspector_light_width(snapshot.inspector_light_width);
      ui.set_inspector_light_height(snapshot.inspector_light_height);
      ui.set_inspector_light_volumetric_fog_energy(snapshot.inspector_light_volumetric_fog_energy);
      ui.set_inspector_light_linking_text(
          toSharedString(snapshot.inspector_light_linking_text));
      ui.set_inspector_light_expanded(snapshot.inspector_light_expanded);
      ui.set_inspector_has_fog(snapshot.inspector_has_fog);
      ui.set_inspector_fog_enabled(snapshot.inspector_fog_enabled);
      ui.set_inspector_fog_volumetric_enabled(snapshot.inspector_fog_volumetric_enabled);
      ui.set_inspector_fog_density(snapshot.inspector_fog_density);
      ui.set_inspector_fog_height_falloff(snapshot.inspector_fog_height_falloff);
      ui.set_inspector_fog_view_distance(snapshot.inspector_fog_view_distance);
      ui.set_inspector_fog_albedo_r(snapshot.inspector_fog_albedo_r);
      ui.set_inspector_fog_albedo_g(snapshot.inspector_fog_albedo_g);
      ui.set_inspector_fog_albedo_b(snapshot.inspector_fog_albedo_b);
      ui.set_inspector_fog_g(snapshot.inspector_fog_g);
      ui.set_inspector_fog_emission_r(snapshot.inspector_fog_emission_r);
      ui.set_inspector_fog_emission_g(snapshot.inspector_fog_emission_g);
      ui.set_inspector_fog_emission_b(snapshot.inspector_fog_emission_b);
      ui.set_inspector_fog_emission_energy(snapshot.inspector_fog_emission_energy);
      ui.set_inspector_fog_ambient_inject(snapshot.inspector_fog_ambient_inject);
      ui.set_inspector_fog_expanded(snapshot.inspector_fog_expanded);
      ui.set_inspector_has_environment(snapshot.inspector_has_environment);
      ui.set_inspector_env_enabled(snapshot.inspector_env_enabled);
      ui.set_inspector_env_sky_enabled(snapshot.inspector_env_sky_enabled);
      ui.set_inspector_env_ssao_enabled(snapshot.inspector_env_ssao_enabled);
      ui.set_inspector_env_sdfgi_enabled(snapshot.inspector_env_sdfgi_enabled);
      ui.set_inspector_env_glow_enabled(snapshot.inspector_env_glow_enabled);
      ui.set_inspector_env_lut_enabled(snapshot.inspector_env_lut_enabled);
      ui.set_inspector_env_tonemap_mode(snapshot.inspector_env_tonemap_mode);
      ui.set_inspector_env_sky_top_r(snapshot.inspector_env_sky_top_r);
      ui.set_inspector_env_sky_top_g(snapshot.inspector_env_sky_top_g);
      ui.set_inspector_env_sky_top_b(snapshot.inspector_env_sky_top_b);
      ui.set_inspector_env_sky_horizon_r(snapshot.inspector_env_sky_horizon_r);
      ui.set_inspector_env_sky_horizon_g(snapshot.inspector_env_sky_horizon_g);
      ui.set_inspector_env_sky_horizon_b(snapshot.inspector_env_sky_horizon_b);
      ui.set_inspector_env_sky_curve(snapshot.inspector_env_sky_curve);
      ui.set_inspector_env_sky_energy(snapshot.inspector_env_sky_energy);
      ui.set_inspector_env_bg_color_r(snapshot.inspector_env_bg_color_r);
      ui.set_inspector_env_bg_color_g(snapshot.inspector_env_bg_color_g);
      ui.set_inspector_env_bg_color_b(snapshot.inspector_env_bg_color_b);
      ui.set_inspector_env_bg_energy(snapshot.inspector_env_bg_energy);
      ui.set_inspector_env_ssao_radius(snapshot.inspector_env_ssao_radius);
      ui.set_inspector_env_ssao_intensity(snapshot.inspector_env_ssao_intensity);
      ui.set_inspector_env_ssao_power(snapshot.inspector_env_ssao_power);
      ui.set_inspector_env_ssao_strength(snapshot.inspector_env_ssao_strength);
      ui.set_inspector_env_glow_strength(snapshot.inspector_env_glow_strength);
      ui.set_inspector_env_glow_bloom(snapshot.inspector_env_glow_bloom);
      ui.set_inspector_env_glow_level3(snapshot.inspector_env_glow_level3);
      ui.set_inspector_env_color_lut_path(
          toSharedString(snapshot.inspector_env_color_lut_path));
      ui.set_inspector_environment_expanded(snapshot.inspector_environment_expanded);
      ui.set_inspector_has_collider(snapshot.inspector_has_collider);
      ui.set_inspector_collider_shape(snapshot.inspector_collider_shape);
      ui.set_inspector_collider_body(snapshot.inspector_collider_body);
      ui.set_inspector_collider_layer(snapshot.inspector_collider_layer);
      ui.set_inspector_collider_mask(snapshot.inspector_collider_mask);
      ui.set_inspector_collider_box_x(snapshot.inspector_collider_box_x);
      ui.set_inspector_collider_box_y(snapshot.inspector_collider_box_y);
      ui.set_inspector_collider_box_z(snapshot.inspector_collider_box_z);
      ui.set_inspector_collider_sphere_radius(snapshot.inspector_collider_sphere_radius);
      ui.set_inspector_collider_capsule_radius(snapshot.inspector_collider_capsule_radius);
      ui.set_inspector_collider_capsule_height(snapshot.inspector_collider_capsule_height);
      ui.set_inspector_collider_expanded(snapshot.inspector_collider_expanded);
      ui.set_inspector_has_character_controller(snapshot.inspector_has_character_controller);
      ui.set_inspector_cct_radius(snapshot.inspector_cct_radius);
      ui.set_inspector_cct_height(snapshot.inspector_cct_height);
      ui.set_inspector_cct_slope_limit(snapshot.inspector_cct_slope_limit);
      ui.set_inspector_cct_step_height(snapshot.inspector_cct_step_height);
      ui.set_inspector_cct_snap(snapshot.inspector_cct_snap);
      ui.set_inspector_cct_skin(snapshot.inspector_cct_skin);
      ui.set_inspector_cct_mask(snapshot.inspector_cct_mask);
      ui.set_inspector_character_controller_expanded(
          snapshot.inspector_character_controller_expanded);
      ui.set_inspector_groups_text(toSharedString(snapshot.inspector_groups_text));
      ui.set_inspector_has_animation_player(snapshot.inspector_has_animation_player);
      {
        auto clip_model = std::make_shared<slint::VectorModel<AnimationClipRow>>();
        for (const NativeFloatAnimationClipRow& row : snapshot.inspector_animation_clips) {
          AnimationClipRow slint_row{};
          slint_row.entry_index = row.entry_index;
          slint_row.clip_name = toSharedString(row.clip_name);
          slint_row.clip_guid = toSharedString(row.clip_guid);
          slint_row.clip_display = toSharedString(row.clip_display);
          slint_row.clip_invalid = row.clip_invalid;
          clip_model->push_back(slint_row);
        }
        ui.set_inspector_animation_clips(clip_model);
      }
      ui.set_inspector_animation_player_expanded(
          snapshot.inspector_animation_player_expanded);
      ui.set_inspector_add_menu_enabled(snapshot.inspector_add_menu_enabled);
      ui.set_inspector_has_skeleton(snapshot.inspector_has_skeleton);
      ui.set_inspector_has_animation_tree(snapshot.inspector_has_animation_tree);
      ui.set_inspector_remove_skeleton_enabled(snapshot.inspector_remove_skeleton_enabled);
      ui.set_inspector_asset_mode(snapshot.inspector_asset_mode);
      ui.set_inspector_asset_display_name(
          toSharedString(snapshot.inspector_asset_display_name));
      ui.set_inspector_asset_guid(toSharedString(snapshot.inspector_asset_guid));
      ui.set_inspector_asset_type(toSharedString(snapshot.inspector_asset_type));
      ui.set_inspector_asset_intermediate_path(
          toSharedString(snapshot.inspector_asset_intermediate_path));
      ui.set_mesh_material_section_visible(snapshot.mesh_material_section_visible);
      ui.set_mesh_expand_hierarchy(snapshot.mesh_expand_hierarchy);
      ui.set_mesh_material_unlit(snapshot.mesh_material_unlit);
      ui.set_mesh_material_double_sided(snapshot.mesh_material_double_sided);
      ui.set_mesh_base_color_r(snapshot.mesh_base_color_r);
      ui.set_mesh_base_color_g(snapshot.mesh_base_color_g);
      ui.set_mesh_base_color_b(snapshot.mesh_base_color_b);
      ui.set_mesh_base_color_a(snapshot.mesh_base_color_a);
      ui.set_mesh_metallic(snapshot.mesh_metallic);
      ui.set_mesh_roughness(snapshot.mesh_roughness);
      ui.set_mesh_ambient_r(snapshot.mesh_ambient_r);
      ui.set_mesh_ambient_g(snapshot.mesh_ambient_g);
      ui.set_mesh_ambient_b(snapshot.mesh_ambient_b);
      ui.set_mesh_diffuse_r(snapshot.mesh_diffuse_r);
      ui.set_mesh_diffuse_g(snapshot.mesh_diffuse_g);
      ui.set_mesh_diffuse_b(snapshot.mesh_diffuse_b);
      ui.set_mesh_specular_r(snapshot.mesh_specular_r);
      ui.set_mesh_specular_g(snapshot.mesh_specular_g);
      ui.set_mesh_specular_b(snapshot.mesh_specular_b);
      ui.set_mesh_shininess(snapshot.mesh_shininess);
      ui.set_mesh_slot_base_color_name(
          toSharedString(snapshot.mesh_slot_base_color_name));
      ui.set_mesh_slot_base_color_assigned(snapshot.mesh_slot_base_color_assigned);
      ui.set_mesh_slot_metallic_name(toSharedString(snapshot.mesh_slot_metallic_name));
      ui.set_mesh_slot_metallic_assigned(snapshot.mesh_slot_metallic_assigned);
      ui.set_mesh_slot_normal_name(toSharedString(snapshot.mesh_slot_normal_name));
      ui.set_mesh_slot_normal_assigned(snapshot.mesh_slot_normal_assigned);
      ui.set_mesh_slot_occlusion_name(
          toSharedString(snapshot.mesh_slot_occlusion_name));
      ui.set_mesh_slot_occlusion_assigned(snapshot.mesh_slot_occlusion_assigned);
      break;

    case DockPanelKind::content_browser: {
      auto tree_model = std::make_shared<slint::VectorModel<BrowserTreeRow>>();
      for (const NativeFloatBrowserTreeRow& row : snapshot.browser_tree_rows) {
        BrowserTreeRow slint_row{};
        slint_row.path = toSharedString(row.path);
        slint_row.name = toSharedString(row.name);
        slint_row.depth = row.depth;
        slint_row.is_dir = row.is_dir;
        slint_row.expanded = row.expanded;
        slint_row.has_children = row.has_children;
        tree_model->push_back(slint_row);
      }
      ui.set_browser_tree_rows(tree_model);

      auto grid_model = std::make_shared<slint::VectorModel<BrowserGridRow>>();
      for (const NativeFloatBrowserGridRow& row : snapshot.browser_grid_rows) {
        BrowserGridRow slint_row{};
        slint_row.path = toSharedString(row.path);
        slint_row.name = toSharedString(row.name);
        slint_row.thumb = row.thumb;
        slint_row.is_dir = row.is_dir;
        slint_row.is_scene = row.is_scene;
        slint_row.selected = row.selected;
        slint_row.type_kind = row.type_kind;
        slint_row.type_label = toSharedString(row.type_label);
        slint_row.size_text = toSharedString(row.size_text);
        slint_row.date_text = toSharedString(row.date_text);
        grid_model->push_back(slint_row);
      }
      if (!g_runtime_global_context.inlineRenameActive()) {
        ui.set_browser_grid_rows(grid_model);
      }

      auto path_model = std::make_shared<slint::VectorModel<BrowserPathSegment>>();
      for (const NativeFloatBrowserPathSegment& seg : snapshot.browser_path_segments) {
        BrowserPathSegment slint_seg{};
        slint_seg.path = toSharedString(seg.path);
        slint_seg.name = toSharedString(seg.name);
        path_model->push_back(slint_seg);
      }
      ui.set_browser_path_segments(path_model);

      ui.set_browser_drag_active(snapshot.browser_drag_active);
      ui.set_browser_drag_source_path(toSharedString(snapshot.browser_drag_source_path));
      ui.set_browser_drop_highlight_path(
          toSharedString(snapshot.browser_drop_highlight_path));
      ui.set_browser_viewport_drop_active(snapshot.browser_viewport_drop_active);
      ui.set_browser_status_text(toSharedString(snapshot.browser_status_text));
      ui.set_browser_selected_folder_path(
          toSharedString(snapshot.browser_selected_folder_path));
      ui.set_browser_thumb_size(snapshot.browser_thumb_size);
      ui.set_browser_details_view(snapshot.browser_details_view);
      ui.set_browser_sort_column(snapshot.browser_sort_column);
      ui.set_browser_sort_ascending(snapshot.browser_sort_ascending);
      auto history_model = std::make_shared<slint::VectorModel<HistoryRow>>();
      for (const NativeFloatHistoryRow& row : snapshot.history_rows) {
        HistoryRow slint_row{};
        slint_row.label = toSharedString(row.label);
        slint_row.index = row.index;
        slint_row.stack = row.stack;
        slint_row.is_applied = row.is_applied;
        slint_row.is_current = row.is_current;
        slint_row.is_group = row.is_group;
        history_model->push_back(slint_row);
      }
      ui.set_history_rows(history_model);
      ui.set_history_filter_scene(snapshot.history_filter_scene);
      ui.set_history_filter_global(snapshot.history_filter_global);
      ui.set_browser_inline_rename_path(
          toSharedString(snapshot.browser_inline_rename_path));
      ui.set_browser_inline_rename_buffer(
          toSharedString(snapshot.browser_inline_rename_buffer));
      break;
    }
    case DockPanelKind::animation: {
      ui.set_anim_preview_enabled(snapshot.anim_preview_enabled);
      ui.set_anim_preview_playing(snapshot.anim_preview_playing);
      ui.set_anim_preview_pause_enabled(snapshot.anim_preview_pause_enabled);
      ui.set_anim_preview_stop_enabled(snapshot.anim_preview_stop_enabled);
      ui.set_anim_preview_paused(snapshot.anim_preview_paused);
      ui.set_anim_preview_looping(snapshot.anim_preview_looping);
      ui.set_anim_preview_time_scale(snapshot.anim_preview_time_scale);
      ui.set_anim_preview_time_scale_text(
          toSharedString(snapshot.anim_preview_time_scale_text));
      ui.set_anim_preview_playhead(snapshot.anim_preview_playhead);
      ui.set_anim_preview_clip_length(snapshot.anim_preview_clip_length);
      ui.set_anim_preview_clip_name(toSharedString(snapshot.anim_preview_clip_name));
      ui.set_anim_preview_clock_text(toSharedString(snapshot.anim_preview_clock_text));
      auto fire_model = std::make_shared<slint::VectorModel<slint::SharedString>>();
      for (const eastl::string& name : snapshot.anim_preview_fire_clips) {
        fire_model->push_back(toSharedString(name));
      }
      ui.set_anim_preview_fire_clips(fire_model);
      ui.set_anim_preview_fire_target(toSharedString(snapshot.anim_preview_fire_target));
      ui.set_anim_preview_in_cine(snapshot.anim_preview_in_cine);
      ui.set_anim_preview_input_suppressed(snapshot.anim_preview_input_suppressed);
      ui.set_anim_preview_anatomy_filter(
          toSharedString(snapshot.anim_preview_anatomy_filter));
      syncFloatingClipAnatomyRows(ui, snapshot.anim_preview_anatomy_rows);
      ui.set_anim_clip_open(snapshot.anim_clip_open);
      ui.set_anim_clip_read_only(snapshot.anim_clip_read_only);
      ui.set_anim_clip_read_only_reason(
          toSharedString(snapshot.anim_clip_read_only_reason));
      ui.set_anim_clip_dirty(snapshot.anim_clip_dirty);
      ui.set_anim_clip_can_undo(snapshot.anim_clip_can_undo);
      ui.set_anim_clip_can_redo(snapshot.anim_clip_can_redo);
      ui.set_anim_clip_can_save(snapshot.anim_clip_can_save);
      ui.set_anim_clip_can_duplicate(snapshot.anim_clip_can_duplicate);
      ui.set_anim_clip_undo_label(
          toSharedString(snapshot.anim_clip_undo_label));
      ui.set_anim_clip_redo_label(
          toSharedString(snapshot.anim_clip_redo_label));
      ui.set_anim_clip_snap_enabled(snapshot.anim_clip_snap_enabled);
      ui.set_anim_clip_snap_fps(snapshot.anim_clip_snap_fps);
      ui.set_anim_clip_inspector_kind(snapshot.anim_clip_inspector_kind);
      ui.set_anim_clip_inspector_header(
          toSharedString(snapshot.anim_clip_inspector_header));
      ui.set_anim_clip_inspector_channel(snapshot.anim_clip_inspector_channel);
      ui.set_anim_clip_inspector_interp(snapshot.anim_clip_inspector_interp);
      ui.set_anim_clip_inspector_time_text(
          toSharedString(snapshot.anim_clip_inspector_time_text));
      ui.set_anim_clip_inspector_x_text(
          toSharedString(snapshot.anim_clip_inspector_x_text));
      ui.set_anim_clip_inspector_y_text(
          toSharedString(snapshot.anim_clip_inspector_y_text));
      ui.set_anim_clip_inspector_z_text(
          toSharedString(snapshot.anim_clip_inspector_z_text));
      ui.set_anim_clip_inspector_w_text(
          toSharedString(snapshot.anim_clip_inspector_w_text));
      ui.set_anim_clip_inspector_rot_euler(
          snapshot.anim_clip_inspector_rot_euler);
      ui.set_anim_clip_inspector_method_name(
          toSharedString(snapshot.anim_clip_inspector_method_name));
      ui.set_anim_clip_inspector_method_args(
          toSharedString(snapshot.anim_clip_inspector_method_args));
      ui.set_anim_clip_inspector_method_args_over_cap(
          snapshot.anim_clip_inspector_method_args_over_cap);
      break;
    }
    case DockPanelKind::console: {
      auto model = std::make_shared<slint::VectorModel<ConsoleRow>>();
      for (const NativeFloatConsoleRow& row : snapshot.console_rows) {
        ConsoleRow slint_row{};
        slint_row.time = toSharedString(row.time);
        slint_row.severity = row.severity;
        slint_row.text = toSharedString(row.text);
        slint_row.stack = toSharedString(row.stack);
        slint_row.origin = row.origin;
        slint_row.count = row.count;
        slint_row.ring_index = row.ring_index;
        model->push_back(slint_row);
      }
      ui.set_console_rows(model);
      ui.set_console_selected_index(snapshot.console_selected_index);
      ui.set_console_detail_text(toSharedString(snapshot.console_detail_text));
      ui.set_console_detail_stack(toSharedString(snapshot.console_detail_stack));
      ui.set_console_collapse(snapshot.console_collapse);
      ui.set_console_clear_on_play(snapshot.console_clear_on_play);
      ui.set_console_error_pause(snapshot.console_error_pause);
      ui.set_console_filter_log(snapshot.console_filter_log);
      ui.set_console_filter_warning(snapshot.console_filter_warning);
      ui.set_console_filter_error(snapshot.console_filter_error);
      ui.set_console_count_log(snapshot.console_count_log);
      ui.set_console_count_warning(snapshot.console_count_warning);
      ui.set_console_count_error(snapshot.console_count_error);
      ui.set_console_search_text(toSharedString(snapshot.console_search_text));
      break;
    }
    default:
      break;
  }
}

void DockFloatingWindowHost::applyPanelSnapshot(DockId node_id,
                                                const NativeFloatPanelSnapshot& snapshot) {
  FloatEntry* entry = findEntry(node_id);
  if (!entry) {
    return;
  }
  applySnapshotToEntry(*entry, snapshot);
}

void DockFloatingWindowHost::setFloatVisible(DockId node_id, bool visible) {
  FloatEntry* entry = findEntry(node_id);
  if (!entry || !entry->sdl_window) {
    return;
  }
  if (auto* component = componentFor(node_id); component && *component) {
    if (visible) {
      (*component)->operator->()->show();
    } else {
      (*component)->operator->()->hide();
    }
  }
  if (visible) {
    SDL_ShowWindow(entry->sdl_window);
  } else {
    SDL_HideWindow(entry->sdl_window);
  }
}

void DockFloatingWindowHost::createEntry(const std::shared_ptr<DockNode>& node,
                                         const std::shared_ptr<DockWidget>& widget,
                                         const DockRect& frame, float docking_origin_x,
                                         float docking_origin_y) {
  if (!m_slint_system || !widget || !node) {
    return;
  }
  if (!m_child_windows) {
    return;
  }
  const glm::ivec2 screen =
      m_child_windows->clientToScreen(docking_origin_x + frame.x, docking_origin_y + frame.y);
  SDL_Window* window = m_child_windows->create(
      widget->title().c_str(), screen.x, screen.y, static_cast<int>(frame.width),
      static_cast<int>(frame.height));
  if (!window) {
    return;
  }

  m_slint_system->setPendingSlintChildWindow(window);
  try {
    auto component = FloatingPanelWindow::create();
    bindFloatingAssetDrag(*component);
    const DockId node_id = node->id();

    component->set_node_id(static_cast<int>(node_id));
    component->set_panel_kind(static_cast<int>(widget->panelKind()));
    component->set_title_text(toSharedString(widget->title()));

    const DockId widget_id = widget->id();
    const DockId container_id =
        node->floatingContent() ? node->floatingContent()->id() : k_invalid_dock_id;

    component->on_close_pressed([this, widget_id]() {
      if (m_callbacks.on_close_widget) {
        m_callbacks.on_close_widget(widget_id);
      }
    });
    component->on_slint_preview_file_selected([this](int index) {
      if (m_callbacks.on_slint_preview_file_selected) {
        m_callbacks.on_slint_preview_file_selected(index);
      }
    });
    component->on_slint_preview_node_selected([this](int node) {
      if (m_callbacks.on_slint_preview_node_selected) {
        m_callbacks.on_slint_preview_node_selected(node);
      }
    });
    component->on_slint_preview_length_changed(
        [this](int slot, const slint::SharedString& text) {
          if (m_callbacks.on_slint_preview_length_changed) {
            m_callbacks.on_slint_preview_length_changed(slot, text);
          }
        });
    component->on_slint_preview_component_dropped([this](const slint::SharedString& kind) {
      if (m_callbacks.on_slint_preview_component_dropped) {
        m_callbacks.on_slint_preview_component_dropped(kind);
      }
    });
    component->on_slint_preview_new_page_requested([this]() {
      if (m_callbacks.on_slint_preview_new_page_requested) {
        m_callbacks.on_slint_preview_new_page_requested();
      }
    });
    component->on_slint_preview_save_requested([this]() {
      if (m_callbacks.on_slint_preview_save_requested) {
        m_callbacks.on_slint_preview_save_requested();
      }
    });
    component->on_slint_preview_discard_requested([this]() {
      if (m_callbacks.on_slint_preview_discard_requested) {
        m_callbacks.on_slint_preview_discard_requested();
      }
    });
    component->on_slint_preview_canvas_clicked([this](float x, float y) {
      if (m_callbacks.on_slint_preview_canvas_clicked) {
        m_callbacks.on_slint_preview_canvas_clicked(x, y);
      }
    });
    component->on_designer_control_name_committed([this](const slint::SharedString& name) {
      if (m_callbacks.on_designer_control_name_committed) {
        m_callbacks.on_designer_control_name_committed(name);
      }
    });
    component->on_designer_control_type_committed([this](const slint::SharedString& type) {
      if (m_callbacks.on_designer_control_type_committed) {
        m_callbacks.on_designer_control_type_committed(type);
      }
    });
    component->on_designer_property_index_selected([this](int idx) {
      if (m_callbacks.on_designer_property_index_selected) {
        m_callbacks.on_designer_property_index_selected(idx);
      }
    });
    component->on_designer_property_direction_toggled([this](bool in_out) {
      if (m_callbacks.on_designer_property_direction_toggled) {
        m_callbacks.on_designer_property_direction_toggled(in_out);
      }
    });
    component->on_designer_property_default_committed([this](const slint::SharedString& val) {
      if (m_callbacks.on_designer_property_default_committed) {
        m_callbacks.on_designer_property_default_committed(val);
      }
    });
    component->on_designer_layout_field_committed(
        [this](const slint::SharedString& field, const slint::SharedString& val) {
          if (m_callbacks.on_designer_layout_field_committed) {
            m_callbacks.on_designer_layout_field_committed(field, val);
          }
        });
    component->on_designer_control_text_committed([this](const slint::SharedString& text) {
      if (m_callbacks.on_designer_control_text_committed) {
        m_callbacks.on_designer_control_text_committed(text);
      }
    });
    component->on_designer_add_property_requested(
        [this](const slint::SharedString& name, const slint::SharedString& type, bool in_out,
               const slint::SharedString& def) {
          if (m_callbacks.on_designer_add_property_requested) {
            m_callbacks.on_designer_add_property_requested(name, type, in_out, def);
          }
        });
    component->on_title_move_pressed([this, node_id, window](float x, float y) {
      if (m_callbacks.on_floating_pressed) {
        const glm::vec2 dock = toDockLocal(window, x, y);
        m_callbacks.on_floating_pressed(node_id, dock.x, dock.y, false, DockResizeEdge::none);
      }
      if (window) {
        m_child_windows->raise(window);
      }
    });
    component->on_title_move_moved([this, window](float x, float y) {
      if (m_callbacks.on_floating_moved) {
        const glm::vec2 dock = toDockLocal(window, x, y);
        m_callbacks.on_floating_moved(dock.x, dock.y);
      }
    });
    component->on_title_move_released([this]() {
      if (m_callbacks.on_floating_released) {
        m_callbacks.on_floating_released();
      }
    });
    component->on_grip_resize_pressed([this, node_id, window](int edge, float x, float y) {
      if (m_callbacks.on_floating_pressed) {
        const glm::vec2 dock = toDockLocal(window, x, y);
        m_callbacks.on_floating_pressed(node_id, dock.x, dock.y, true,
                                        static_cast<DockResizeEdge>(edge));
      }
    });
    component->on_grip_resize_moved([this, window](float x, float y) {
      if (m_callbacks.on_floating_moved) {
        const glm::vec2 dock = toDockLocal(window, x, y);
        m_callbacks.on_floating_moved(dock.x, dock.y);
      }
    });
    component->on_grip_resize_released([this]() {
      if (m_callbacks.on_floating_released) {
        m_callbacks.on_floating_released();
      }
    });
    component->on_tab_pressed([this, window](int widget_id, float x, float y) {
      if (m_callbacks.on_tab_pressed) {
        const glm::vec2 dock = toDockLocal(window, x, y);
        m_callbacks.on_tab_pressed(static_cast<DockId>(widget_id), dock.x, dock.y);
      }
    });
    component->on_tab_moved([this, window](float x, float y) {
      if (m_callbacks.on_tab_moved) {
        const glm::vec2 dock = toDockLocal(window, x, y);
        m_callbacks.on_tab_moved(dock.x, dock.y);
      }
    });
    component->on_tab_released([this, window](float x, float y) {
      if (m_callbacks.on_tab_released) {
        const glm::vec2 dock = toDockLocal(window, x, y);
        m_callbacks.on_tab_released(dock.x, dock.y);
      }
    });
    component->on_widget_closed([this](int widget_id) {
      if (m_callbacks.on_close_widget) {
        m_callbacks.on_close_widget(static_cast<DockId>(widget_id));
      }
    });
    component->on_hierarchy_entity_selected([this](int entity_id) {
      if (m_callbacks.on_hierarchy_entity_selected) {
        m_callbacks.on_hierarchy_entity_selected(entity_id);
      }
    });
    component->on_hierarchy_entity_context_selected([this](int entity_id) {
      if (m_callbacks.on_hierarchy_entity_context_selected) {
        m_callbacks.on_hierarchy_entity_context_selected(entity_id);
      }
    });
    component->on_hierarchy_entity_toggle([this](int entity_id) {
      if (m_callbacks.on_hierarchy_entity_toggle) {
        m_callbacks.on_hierarchy_entity_toggle(entity_id);
      }
    });
    component->on_hierarchy_create_requested(
        [this](int parent_id, const slint::SharedString& kind) {
          if (m_callbacks.on_hierarchy_create_requested) {
            m_callbacks.on_hierarchy_create_requested(parent_id, kind);
          }
        });
    component->on_hierarchy_delete_requested([this](int entity_id) {
      if (m_callbacks.on_hierarchy_delete_requested) {
        m_callbacks.on_hierarchy_delete_requested(entity_id);
      }
    });
    component->on_hierarchy_icon_pressed(
        [this](int entity_id, float mouse_x, float row_width) {
          if (m_callbacks.on_hierarchy_icon_pressed) {
            m_callbacks.on_hierarchy_icon_pressed(entity_id, mouse_x, row_width);
          }
        });
    component->on_hierarchy_active_checkbox_clicked([this](int entity_id) {
      if (m_callbacks.on_hierarchy_active_checkbox_clicked) {
        m_callbacks.on_hierarchy_active_checkbox_clicked(entity_id);
      }
    });
    component->on_hierarchy_active_toggle_requested([this]() {
      if (m_callbacks.on_hierarchy_active_toggle_requested) {
        m_callbacks.on_hierarchy_active_toggle_requested();
      }
    });
    component->on_inspector_object_active_toggled([this]() {
      if (m_callbacks.on_inspector_object_active_toggled) {
        m_callbacks.on_inspector_object_active_toggled();
      }
    });
    component->on_inspector_activated([this]() {
      if (m_callbacks.on_inspector_activated) {
        m_callbacks.on_inspector_activated();
      }
    });
    component->on_mesh_expand_hierarchy_toggled([this](bool checked) {
      if (m_callbacks.on_mesh_expand_hierarchy_toggled) {
        m_callbacks.on_mesh_expand_hierarchy_toggled(checked);
      }
    });
    component->on_mesh_material_unlit_toggled([this](bool checked) {
      if (m_callbacks.on_mesh_material_unlit_toggled) {
        m_callbacks.on_mesh_material_unlit_toggled(checked);
      }
    });
    component->on_mesh_material_double_sided_toggled([this](bool checked) {
      if (m_callbacks.on_mesh_material_double_sided_toggled) {
        m_callbacks.on_mesh_material_double_sided_toggled(checked);
      }
    });
    component->on_mesh_material_scalar_committed(
        [this](int field, float a, float b, float c, float d, bool commit) {
          if (m_callbacks.on_mesh_material_scalar_committed) {
            m_callbacks.on_mesh_material_scalar_committed(field, a, b, c, d, commit);
          }
        });
    component->on_color_hex_entered(
        [this](int target, const slint::SharedString& hex) {
          if (m_callbacks.on_color_hex_entered) {
            m_callbacks.on_color_hex_entered(target, hex);
          }
        });
    component->on_mesh_material_reset_requested([this]() {
      if (m_callbacks.on_mesh_material_reset_requested) {
        m_callbacks.on_mesh_material_reset_requested();
      }
    });
    component->on_mesh_slot_pick_requested([this](int slot) {
      if (m_callbacks.on_mesh_slot_pick_requested) {
        m_callbacks.on_mesh_slot_pick_requested(slot);
      }
    });
    component->on_mesh_slot_clear_requested([this](int slot) {
      if (m_callbacks.on_mesh_slot_clear_requested) {
        m_callbacks.on_mesh_slot_clear_requested(slot);
      }
    });
    component->on_mesh_slot_drop_requested([this](int slot, const slint::SharedString& path) {
      if (m_callbacks.on_mesh_slot_drop_requested) {
        m_callbacks.on_mesh_slot_drop_requested(slot, path);
      }
    });
    component->on_inspector_animation_clip_drop_requested(
        [this](int drop_target, const slint::SharedString& path) {
          if (m_callbacks.on_inspector_animation_clip_drop_requested) {
            m_callbacks.on_inspector_animation_clip_drop_requested(drop_target, path);
          }
        });
    component->on_inspector_transform_edited([this]() {
      if (m_callbacks.on_inspector_transform_edited) {
        m_callbacks.on_inspector_transform_edited();
      }
    });
    component->on_inspector_field_text_committed(
        [this](int field_id, const slint::SharedString& text) {
          if (m_callbacks.on_inspector_field_text_committed) {
            m_callbacks.on_inspector_field_text_committed(field_id, text);
          }
        });
    component->on_inspector_field_focus_changed([this](int field_id, bool focused) {
      if (m_callbacks.on_inspector_field_focus_changed) {
        m_callbacks.on_inspector_field_focus_changed(field_id, focused);
      }
    });
    component->on_inspector_rotation_mode_changed([this](bool euler) {
      if (m_callbacks.on_inspector_rotation_mode_changed) {
        m_callbacks.on_inspector_rotation_mode_changed(euler);
      }
    });
    component->on_inspector_scale_link_toggled([this](bool linked) {
      if (m_callbacks.on_inspector_scale_link_toggled) {
        m_callbacks.on_inspector_scale_link_toggled(linked);
      }
    });
    component->on_inspector_multi_edit_mode_changed([this](bool absolute) {
      if (m_callbacks.on_inspector_multi_edit_mode_changed) {
        m_callbacks.on_inspector_multi_edit_mode_changed(absolute);
      }
    });
    component->on_inspector_add_behaviour([this](const slint::SharedString& type) {
      if (m_callbacks.on_inspector_add_behaviour) {
        m_callbacks.on_inspector_add_behaviour(type);
      }
    });
    component->on_inspector_remove_behaviour([this](int behaviour_id) {
      if (m_callbacks.on_inspector_remove_behaviour) {
        m_callbacks.on_inspector_remove_behaviour(behaviour_id);
      }
    });
    component->on_inspector_reorder_behaviour([this](int from_index, int to_index) {
      if (m_callbacks.on_inspector_reorder_behaviour) {
        m_callbacks.on_inspector_reorder_behaviour(from_index, to_index);
      }
    });
    component->on_inspector_open_behaviour_script(
        [this](const slint::SharedString& type_name) {
          if (m_callbacks.on_inspector_open_behaviour_script) {
            m_callbacks.on_inspector_open_behaviour_script(type_name);
          }
        });
    component->on_inspector_commit_behaviour_prop(
        [this](int behaviour_id, const slint::SharedString& key,
               const slint::SharedString& text, float number, bool flag, bool commit) {
          if (m_callbacks.on_inspector_commit_behaviour_prop) {
            m_callbacks.on_inspector_commit_behaviour_prop(behaviour_id, key, text,
                                                             number, flag, commit);
          }
        });
    component->on_inspector_add_skeleton_modifier([this](const slint::SharedString& type) {
      if (m_callbacks.on_inspector_add_skeleton_modifier) {
        m_callbacks.on_inspector_add_skeleton_modifier(type);
      }
    });
    component->on_inspector_remove_skeleton_modifier([this](int modifier_index) {
      if (m_callbacks.on_inspector_remove_skeleton_modifier) {
        m_callbacks.on_inspector_remove_skeleton_modifier(modifier_index);
      }
    });
    component->on_inspector_reorder_skeleton_modifier([this](int from_index, int to_index) {
      if (m_callbacks.on_inspector_reorder_skeleton_modifier) {
        m_callbacks.on_inspector_reorder_skeleton_modifier(from_index, to_index);
      }
    });
    component->on_inspector_set_skeleton_modifier_enabled([this](int modifier_index, bool enabled) {
      if (m_callbacks.on_inspector_set_skeleton_modifier_enabled) {
        m_callbacks.on_inspector_set_skeleton_modifier_enabled(modifier_index, enabled);
      }
    });
    component->on_inspector_commit_skeleton_modifier_field(
        [this](int modifier_index, const slint::SharedString& key,
               const slint::SharedString& text, float number, bool flag, bool commit) {
          if (m_callbacks.on_inspector_commit_skeleton_modifier_field) {
            m_callbacks.on_inspector_commit_skeleton_modifier_field(
                modifier_index, key, text, number, flag, commit);
          }
        });
    const auto syncInspectorBack = [this](const FloatingPanelWindow& ui) {
      if (!m_callbacks.on_inspector_sync_from_float) {
        return;
      }
      NativeFloatPanelSnapshot back{};
      back.inspector_has_camera = ui.get_inspector_has_camera();
      back.inspector_camera_fov = ui.get_inspector_camera_fov();
      back.inspector_camera_near = ui.get_inspector_camera_near();
      back.inspector_camera_far = ui.get_inspector_camera_far();
      back.inspector_camera_is_main = ui.get_inspector_camera_is_main();
      back.inspector_camera_dof_enabled = ui.get_inspector_camera_dof_enabled();
      back.inspector_camera_dof_near = ui.get_inspector_camera_dof_near();
      back.inspector_camera_dof_transition = ui.get_inspector_camera_dof_transition();
      back.inspector_camera_dof_amount = ui.get_inspector_camera_dof_amount();
      back.inspector_has_camera_follow = ui.get_inspector_has_camera_follow();
      back.inspector_follow_enabled = ui.get_inspector_follow_enabled();
      back.inspector_follow_mode = ui.get_inspector_follow_mode().data();
      back.inspector_follow_hybrid_blend = ui.get_inspector_follow_hybrid_blend();
      back.inspector_follow_smoothing = ui.get_inspector_follow_smoothing();
      back.inspector_follow_near_arm = ui.get_inspector_follow_near_arm();
      back.inspector_follow_far_arm = ui.get_inspector_follow_far_arm();
      back.inspector_follow_near_pitch = ui.get_inspector_follow_near_pitch();
      back.inspector_follow_far_pitch = ui.get_inspector_follow_far_pitch();
      back.inspector_follow_near_fov = ui.get_inspector_follow_near_fov();
      back.inspector_follow_far_fov = ui.get_inspector_follow_far_fov();
      back.inspector_follow_look_height = ui.get_inspector_follow_look_height();
      back.inspector_follow_zoom_threshold = ui.get_inspector_follow_zoom_threshold();
      back.inspector_follow_max_tether = ui.get_inspector_follow_max_tether();
      back.inspector_follow_close_share = ui.get_inspector_follow_close_share();
      back.inspector_follow_far_share = ui.get_inspector_follow_far_share();
      back.inspector_follow_pan_limit = ui.get_inspector_follow_pan_limit();
      back.inspector_follow_dof_enabled = ui.get_inspector_follow_dof_enabled();
      back.inspector_follow_dof_transition = ui.get_inspector_follow_dof_transition();
      back.inspector_follow_dof_amount = ui.get_inspector_follow_dof_amount();
      back.inspector_follow_primary_group = ui.get_inspector_follow_primary_group().data();
      back.inspector_follow_secondary_group =
          ui.get_inspector_follow_secondary_group().data();
      back.inspector_has_tether = ui.get_inspector_has_tether();
      back.inspector_tether_enabled = ui.get_inspector_tether_enabled();
      back.inspector_tether_primary_group = ui.get_inspector_tether_primary_group().data();
      back.inspector_tether_handler_group = ui.get_inspector_tether_handler_group().data();
      back.inspector_tether_pivot_group = ui.get_inspector_tether_pivot_group().data();
      back.inspector_tether_secured_anchor = ui.get_inspector_tether_secured_anchor().data();
      back.inspector_tether_max_length = ui.get_inspector_tether_max_length();
      back.inspector_tether_locking_threshold = ui.get_inspector_tether_locking_threshold();
      back.inspector_tether_ribbon_width = ui.get_inspector_tether_ribbon_width();
      back.inspector_tether_color_r = ui.get_inspector_tether_color_r();
      back.inspector_tether_color_g = ui.get_inspector_tether_color_g();
      back.inspector_tether_color_b = ui.get_inspector_tether_color_b();
      back.inspector_tether_fixed_height = ui.get_inspector_tether_fixed_height();
      back.inspector_tether_start_secured = ui.get_inspector_tether_start_secured();
      back.inspector_has_light = ui.get_inspector_has_light();
      back.inspector_light_type = ui.get_inspector_light_type();
      back.inspector_light_color_r = ui.get_inspector_light_color_r();
      back.inspector_light_color_g = ui.get_inspector_light_color_g();
      back.inspector_light_color_b = ui.get_inspector_light_color_b();
      back.inspector_light_intensity = ui.get_inspector_light_intensity();
      back.inspector_light_enabled = ui.get_inspector_light_enabled();
      back.inspector_light_negative = ui.get_inspector_light_negative();
      back.inspector_light_contribution = ui.get_inspector_light_contribution();
      back.inspector_light_range = ui.get_inspector_light_range();
      back.inspector_light_inner_cone = ui.get_inspector_light_inner_cone();
      back.inspector_light_outer_cone = ui.get_inspector_light_outer_cone();
      back.inspector_light_width = ui.get_inspector_light_width();
      back.inspector_light_height = ui.get_inspector_light_height();
      back.inspector_light_volumetric_fog_energy = ui.get_inspector_light_volumetric_fog_energy();
      back.inspector_light_linking_text = ui.get_inspector_light_linking_text().data();
      back.inspector_has_fog = ui.get_inspector_has_fog();
      back.inspector_fog_enabled = ui.get_inspector_fog_enabled();
      back.inspector_fog_volumetric_enabled = ui.get_inspector_fog_volumetric_enabled();
      back.inspector_fog_density = ui.get_inspector_fog_density();
      back.inspector_fog_height_falloff = ui.get_inspector_fog_height_falloff();
      back.inspector_fog_view_distance = ui.get_inspector_fog_view_distance();
      back.inspector_fog_albedo_r = ui.get_inspector_fog_albedo_r();
      back.inspector_fog_albedo_g = ui.get_inspector_fog_albedo_g();
      back.inspector_fog_albedo_b = ui.get_inspector_fog_albedo_b();
      back.inspector_fog_g = ui.get_inspector_fog_g();
      back.inspector_fog_emission_r = ui.get_inspector_fog_emission_r();
      back.inspector_fog_emission_g = ui.get_inspector_fog_emission_g();
      back.inspector_fog_emission_b = ui.get_inspector_fog_emission_b();
      back.inspector_fog_emission_energy = ui.get_inspector_fog_emission_energy();
      back.inspector_fog_ambient_inject = ui.get_inspector_fog_ambient_inject();
      back.inspector_has_environment = ui.get_inspector_has_environment();
      back.inspector_env_enabled = ui.get_inspector_env_enabled();
      back.inspector_env_sky_enabled = ui.get_inspector_env_sky_enabled();
      back.inspector_env_ssao_enabled = ui.get_inspector_env_ssao_enabled();
      back.inspector_env_sdfgi_enabled = ui.get_inspector_env_sdfgi_enabled();
      back.inspector_env_glow_enabled = ui.get_inspector_env_glow_enabled();
      back.inspector_env_lut_enabled = ui.get_inspector_env_lut_enabled();
      back.inspector_env_tonemap_mode = ui.get_inspector_env_tonemap_mode();
      back.inspector_env_sky_top_r = ui.get_inspector_env_sky_top_r();
      back.inspector_env_sky_top_g = ui.get_inspector_env_sky_top_g();
      back.inspector_env_sky_top_b = ui.get_inspector_env_sky_top_b();
      back.inspector_env_sky_horizon_r = ui.get_inspector_env_sky_horizon_r();
      back.inspector_env_sky_horizon_g = ui.get_inspector_env_sky_horizon_g();
      back.inspector_env_sky_horizon_b = ui.get_inspector_env_sky_horizon_b();
      back.inspector_env_sky_curve = ui.get_inspector_env_sky_curve();
      back.inspector_env_sky_energy = ui.get_inspector_env_sky_energy();
      back.inspector_env_bg_color_r = ui.get_inspector_env_bg_color_r();
      back.inspector_env_bg_color_g = ui.get_inspector_env_bg_color_g();
      back.inspector_env_bg_color_b = ui.get_inspector_env_bg_color_b();
      back.inspector_env_bg_energy = ui.get_inspector_env_bg_energy();
      back.inspector_env_ssao_radius = ui.get_inspector_env_ssao_radius();
      back.inspector_env_ssao_intensity = ui.get_inspector_env_ssao_intensity();
      back.inspector_env_ssao_power = ui.get_inspector_env_ssao_power();
      back.inspector_env_ssao_strength = ui.get_inspector_env_ssao_strength();
      back.inspector_env_glow_strength = ui.get_inspector_env_glow_strength();
      back.inspector_env_glow_bloom = ui.get_inspector_env_glow_bloom();
      back.inspector_env_glow_level3 = ui.get_inspector_env_glow_level3();
      back.inspector_env_color_lut_path = ui.get_inspector_env_color_lut_path().data();
      back.mesh_expand_hierarchy = ui.get_mesh_expand_hierarchy();
      back.mesh_material_unlit = ui.get_mesh_material_unlit();
      back.mesh_material_double_sided = ui.get_mesh_material_double_sided();
      m_callbacks.on_inspector_sync_from_float(back);
    };
    slint::ComponentWeakHandle<FloatingPanelWindow> weak_ui(component);
    component->on_inspector_camera_edited([this, weak_ui, syncInspectorBack](bool commit) {
      if (auto locked = weak_ui.lock()) {
        syncInspectorBack(*(*locked));
      }
      if (m_callbacks.on_inspector_camera_edited) {
        m_callbacks.on_inspector_camera_edited(commit);
      }
    });
    component->on_inspector_camera_follow_edited(
        [this, weak_ui, syncInspectorBack](bool commit) {
          if (auto locked = weak_ui.lock()) {
            syncInspectorBack(*(*locked));
          }
          if (m_callbacks.on_inspector_camera_follow_edited) {
            m_callbacks.on_inspector_camera_follow_edited(commit);
          }
        });
    component->on_inspector_tether_edited([this, weak_ui, syncInspectorBack](bool commit) {
      if (auto locked = weak_ui.lock()) {
        syncInspectorBack(*(*locked));
      }
      if (m_callbacks.on_inspector_tether_edited) {
        m_callbacks.on_inspector_tether_edited(commit);
      }
    });
    component->on_inspector_light_edited([this, weak_ui, syncInspectorBack](bool commit) {
      if (auto locked = weak_ui.lock()) {
        syncInspectorBack(*(*locked));
      }
      if (m_callbacks.on_inspector_light_edited) {
        m_callbacks.on_inspector_light_edited(commit);
      }
    });
    component->on_inspector_fog_edited([this, weak_ui, syncInspectorBack](bool commit) {
      if (auto locked = weak_ui.lock()) {
        syncInspectorBack(*(*locked));
      }
      if (m_callbacks.on_inspector_fog_edited) {
        m_callbacks.on_inspector_fog_edited(commit);
      }
    });
    component->on_inspector_environment_edited(
        [this, weak_ui, syncInspectorBack](bool commit) {
          if (auto locked = weak_ui.lock()) {
            syncInspectorBack(*(*locked));
          }
          if (m_callbacks.on_inspector_environment_edited) {
            m_callbacks.on_inspector_environment_edited(commit);
          }
        });
    component->on_inspector_collider_edited([this](bool commit) {
      if (m_callbacks.on_inspector_collider_edited) {
        m_callbacks.on_inspector_collider_edited(commit);
      }
    });
    component->on_inspector_character_controller_edited([this](bool commit) {
      if (m_callbacks.on_inspector_character_controller_edited) {
        m_callbacks.on_inspector_character_controller_edited(commit);
      }
    });
    component->on_inspector_groups_edited([this]() {
      if (m_callbacks.on_inspector_groups_edited) {
        m_callbacks.on_inspector_groups_edited();
      }
    });
    component->on_inspector_add_unique_attachment([this](const slint::SharedString& kind) {
      if (m_callbacks.on_inspector_add_unique_attachment) {
        m_callbacks.on_inspector_add_unique_attachment(kind);
      }
    });
    component->on_inspector_remove_unique_attachment([this](const slint::SharedString& kind) {
      if (m_callbacks.on_inspector_remove_unique_attachment) {
        m_callbacks.on_inspector_remove_unique_attachment(kind);
      }
    });
    component->on_inspector_add_clip([this]() {
      if (m_callbacks.on_inspector_add_clip) {
        m_callbacks.on_inspector_add_clip();
      }
    });
    component->on_inspector_remove_clip([this](int entry_index) {
      if (m_callbacks.on_inspector_remove_clip) {
        m_callbacks.on_inspector_remove_clip(entry_index);
      }
    });
    component->on_inspector_commit_animation_clip(
        [this](int entry_index, const slint::SharedString& clip_name,
               const slint::SharedString& clip_guid) {
          if (m_callbacks.on_inspector_commit_animation_clip) {
            m_callbacks.on_inspector_commit_animation_clip(entry_index, clip_name,
                                                         clip_guid);
          }
        });
    component->on_inspector_open_clip_picker([this](int target_index) {
      if (m_callbacks.on_inspector_open_clip_picker) {
        m_callbacks.on_inspector_open_clip_picker(target_index);
      }
    });
    component->on_inspector_pick_clip_choice(
        [this](const slint::SharedString& guid, const slint::SharedString& stem,
               const slint::SharedString& display) {
          if (m_callbacks.on_inspector_pick_clip_choice) {
            m_callbacks.on_inspector_pick_clip_choice(guid, stem, display);
          }
        });
    component->on_browser_folder_selected([this](const slint::SharedString& path) {
      if (m_callbacks.on_browser_folder_selected) {
        m_callbacks.on_browser_folder_selected(path);
      }
    });
    component->on_browser_folder_toggle([this](const slint::SharedString& path) {
      if (m_callbacks.on_browser_folder_toggle) {
        m_callbacks.on_browser_folder_toggle(path);
      }
    });
    component->on_browser_refresh_requested([this]() {
      if (m_callbacks.on_browser_refresh_requested) {
        m_callbacks.on_browser_refresh_requested();
      }
    });
    component->on_browser_import_requested([this]() {
      if (m_callbacks.on_browser_import_requested) {
        m_callbacks.on_browser_import_requested();
      }
    });
    component->on_browser_new_scene_requested(
        [this](const slint::SharedString& path) {
          if (m_callbacks.on_browser_new_scene_requested) {
            m_callbacks.on_browser_new_scene_requested(path);
          }
        });
    component->on_browser_new_folder_requested(
        [this](const slint::SharedString& path) {
          if (m_callbacks.on_browser_new_folder_requested) {
            m_callbacks.on_browser_new_folder_requested(path);
          }
        });
    component->on_browser_rename_requested(
        [this](const slint::SharedString& path) {
          if (m_callbacks.on_browser_rename_requested) {
            m_callbacks.on_browser_rename_requested(path);
          }
        });
    component->on_browser_delete_requested(
        [this](const slint::SharedString& path) {
          if (m_callbacks.on_browser_delete_requested) {
            m_callbacks.on_browser_delete_requested(path);
          }
        });
    component->on_history_filter_changed([this, component]() {
      if (m_callbacks.on_history_filter_changed) {
        m_callbacks.on_history_filter_changed(
            component->get_history_filter_scene(),
            component->get_history_filter_global());
      }
    });
    component->on_history_entry_clicked([this](int stack, int index) {
      if (m_callbacks.on_history_entry_clicked) {
        m_callbacks.on_history_entry_clicked(stack, index);
      }
    });
    component->on_console_clear_clicked([this]() {
      if (m_callbacks.on_console_clear_clicked) {
        m_callbacks.on_console_clear_clicked();
      }
    });
    component->on_console_collapse_toggled([this, component]() {
      if (m_callbacks.on_console_collapse_toggled) {
        m_callbacks.on_console_collapse_toggled(component->get_console_collapse());
      }
    });
    component->on_console_clear_on_play_toggled([this, component]() {
      if (m_callbacks.on_console_clear_on_play_toggled) {
        m_callbacks.on_console_clear_on_play_toggled(
            component->get_console_clear_on_play());
      }
    });
    component->on_console_error_pause_toggled([this, component]() {
      if (m_callbacks.on_console_error_pause_toggled) {
        m_callbacks.on_console_error_pause_toggled(
            component->get_console_error_pause());
      }
    });
    component->on_console_filter_changed([this, component]() {
      if (m_callbacks.on_console_filter_changed) {
        m_callbacks.on_console_filter_changed(
            component->get_console_filter_log(),
            component->get_console_filter_warning(),
            component->get_console_filter_error());
      }
    });
    component->on_console_search_edited([this, component]() {
      if (m_callbacks.on_console_search_edited) {
        m_callbacks.on_console_search_edited(component->get_console_search_text());
      }
    });
    component->on_console_row_selected([this](int index) {
      if (m_callbacks.on_console_row_selected) {
        m_callbacks.on_console_row_selected(index);
      }
    });
    component->on_browser_inline_rename_commit(
        [this](const slint::SharedString& name) {
          if (m_callbacks.on_browser_inline_rename_commit) {
            m_callbacks.on_browser_inline_rename_commit(name);
          }
        });
    component->on_browser_inline_rename_cancel([this]() {
      if (m_callbacks.on_browser_inline_rename_cancel) {
        m_callbacks.on_browser_inline_rename_cancel();
      }
    });
    component->on_anim_preview_play_requested([this]() {
      if (m_callbacks.on_anim_preview_play_requested) {
        m_callbacks.on_anim_preview_play_requested();
      }
    });
    component->on_anim_preview_pause_requested([this]() {
      if (m_callbacks.on_anim_preview_pause_requested) {
        m_callbacks.on_anim_preview_pause_requested();
      }
    });
    component->on_anim_preview_stop_requested([this]() {
      if (m_callbacks.on_anim_preview_stop_requested) {
        m_callbacks.on_anim_preview_stop_requested();
      }
    });
    component->on_anim_preview_loop_toggled([this]() {
      if (m_callbacks.on_anim_preview_loop_toggled) {
        m_callbacks.on_anim_preview_loop_toggled();
      }
    });
    component->on_anim_preview_params_edited([this]() {
      if (m_callbacks.on_anim_preview_params_edited) {
        m_callbacks.on_anim_preview_params_edited();
      }
    });
    component->on_anim_preview_timescale_pressed([this]() {
      if (m_callbacks.on_anim_preview_timescale_pressed) {
        m_callbacks.on_anim_preview_timescale_pressed();
      }
    });
    component->on_anim_preview_timescale_edited([this]() {
      if (m_callbacks.on_anim_preview_timescale_edited) {
        m_callbacks.on_anim_preview_timescale_edited();
      }
    });
    component->on_anim_preview_sync_fire_requested([this]() {
      if (m_callbacks.on_anim_preview_sync_fire_requested) {
        m_callbacks.on_anim_preview_sync_fire_requested();
      }
    });
    component->on_anim_preview_enter_cine_requested([this]() {
      if (m_callbacks.on_anim_preview_enter_cine_requested) {
        m_callbacks.on_anim_preview_enter_cine_requested();
      }
    });
    component->on_anim_preview_end_cine_requested([this]() {
      if (m_callbacks.on_anim_preview_end_cine_requested) {
        m_callbacks.on_anim_preview_end_cine_requested();
      }
    });
    component->on_anim_preview_seeked([this](float seconds) {
      if (m_callbacks.on_anim_preview_seeked) {
        m_callbacks.on_anim_preview_seeked(seconds);
      }
    });
    component->on_anim_preview_anatomy_filter_changed(
        [this](const slint::SharedString& query) {
          if (m_callbacks.on_anim_preview_anatomy_filter_changed) {
            m_callbacks.on_anim_preview_anatomy_filter_changed(query);
          }
        });
    component->on_anim_preview_anatomy_group_toggled(
        [this](const slint::SharedString& bone_name) {
          if (m_callbacks.on_anim_preview_anatomy_group_toggled) {
            m_callbacks.on_anim_preview_anatomy_group_toggled(bone_name);
          }
        });
    component->on_anim_preview_fire_target_changed(
        [this](const slint::SharedString& name) {
          if (m_callbacks.on_anim_preview_fire_target_changed) {
            m_callbacks.on_anim_preview_fire_target_changed(name);
          }
        });
    component->on_anim_window_focus_changed([this](bool focused) {
      if (m_callbacks.on_anim_window_focus_changed) {
        m_callbacks.on_anim_window_focus_changed(focused);
      }
    });
    component->on_anim_clip_undo_requested([this]() {
      if (m_callbacks.on_anim_clip_undo_requested) {
        m_callbacks.on_anim_clip_undo_requested();
      }
    });
    component->on_anim_clip_redo_requested([this]() {
      if (m_callbacks.on_anim_clip_redo_requested) {
        m_callbacks.on_anim_clip_redo_requested();
      }
    });
    component->on_anim_clip_save_requested([this]() {
      if (m_callbacks.on_anim_clip_save_requested) {
        m_callbacks.on_anim_clip_save_requested();
      }
    });
    component->on_anim_clip_duplicate_requested([this]() {
      if (m_callbacks.on_anim_clip_duplicate_requested) {
        m_callbacks.on_anim_clip_duplicate_requested();
      }
    });
    component->on_anim_clip_snap_toggled([this]() {
      if (m_callbacks.on_anim_clip_snap_toggled) {
        m_callbacks.on_anim_clip_snap_toggled();
      }
    });
    component->on_anim_clip_snap_fps_changed([this](int fps) {
      if (m_callbacks.on_anim_clip_snap_fps_changed) {
        m_callbacks.on_anim_clip_snap_fps_changed(fps);
      }
    });
    component->on_anim_clip_add_key_requested([this]() {
      if (m_callbacks.on_anim_clip_add_key_requested) {
        m_callbacks.on_anim_clip_add_key_requested();
      }
    });
    component->on_anim_clip_add_event_requested([this]() {
      if (m_callbacks.on_anim_clip_add_event_requested) {
        m_callbacks.on_anim_clip_add_event_requested();
      }
    });
    component->on_anim_clip_delete_key_requested([this]() {
      if (m_callbacks.on_anim_clip_delete_key_requested) {
        m_callbacks.on_anim_clip_delete_key_requested();
      }
    });
    component->on_anim_clip_key_selected(
        [this](bool is_method, const slint::SharedString& bone, int channel,
               int key_index) {
          if (m_callbacks.on_anim_clip_key_selected) {
            m_callbacks.on_anim_clip_key_selected(is_method, bone, channel,
                                                  key_index);
          }
        });
    component->on_anim_clip_key_drag_started(
        [this](bool is_method, const slint::SharedString& bone, int channel,
               int key_index) {
          if (m_callbacks.on_anim_clip_key_drag_started) {
            m_callbacks.on_anim_clip_key_drag_started(is_method, bone, channel,
                                                      key_index);
          }
        });
    component->on_anim_clip_key_drag_moved([this](float raw_t) {
      if (m_callbacks.on_anim_clip_key_drag_moved) {
        m_callbacks.on_anim_clip_key_drag_moved(raw_t);
      }
    });
    component->on_anim_clip_key_drag_ended([this]() {
      if (m_callbacks.on_anim_clip_key_drag_ended) {
        m_callbacks.on_anim_clip_key_drag_ended();
      }
    });
    component->on_anim_clip_key_drag_cancelled([this]() {
      if (m_callbacks.on_anim_clip_key_drag_cancelled) {
        m_callbacks.on_anim_clip_key_drag_cancelled();
      }
    });
    component->on_anim_clip_inspector_time_committed(
        [this](const slint::SharedString& text) {
          if (m_callbacks.on_anim_clip_inspector_time_committed) {
            m_callbacks.on_anim_clip_inspector_time_committed(text);
          }
        });
    component->on_anim_clip_inspector_interp_changed([this](int interp) {
      if (m_callbacks.on_anim_clip_inspector_interp_changed) {
        m_callbacks.on_anim_clip_inspector_interp_changed(interp);
      }
    });
    component->on_anim_clip_inspector_rot_mode_changed([this](bool euler) {
      if (m_callbacks.on_anim_clip_inspector_rot_mode_changed) {
        m_callbacks.on_anim_clip_inspector_rot_mode_changed(euler);
      }
    });
    component->on_anim_clip_inspector_value_committed(
        [this](const slint::SharedString& x, const slint::SharedString& y,
               const slint::SharedString& z, const slint::SharedString& w) {
          if (m_callbacks.on_anim_clip_inspector_value_committed) {
            m_callbacks.on_anim_clip_inspector_value_committed(x, y, z, w);
          }
        });
    component->on_anim_clip_inspector_method_name_committed(
        [this](const slint::SharedString& text) {
          if (m_callbacks.on_anim_clip_inspector_method_name_committed) {
            m_callbacks.on_anim_clip_inspector_method_name_committed(text);
          }
        });
    component->on_anim_clip_inspector_method_args_committed(
        [this](const slint::SharedString& text) {
          if (m_callbacks.on_anim_clip_inspector_method_args_committed) {
            m_callbacks.on_anim_clip_inspector_method_args_committed(text);
          }
        });
    component->on_browser_grid_select(
        [this](const slint::SharedString& path, bool ctrl, bool shift) {
          if (m_callbacks.on_browser_grid_select) {
            m_callbacks.on_browser_grid_select(path, ctrl, shift);
          }
        });
    component->on_browser_item_press(
        [this](const slint::SharedString& path, float x, float y) {
          if (m_callbacks.on_browser_item_press) {
            m_callbacks.on_browser_item_press(path, x, y);
          }
        });
    component->on_browser_item_move(
        [this](const slint::SharedString& path, float x, float y) {
          if (m_callbacks.on_browser_item_move) {
            m_callbacks.on_browser_item_move(path, x, y);
          }
        });
    component->on_browser_item_release(
        [this](const slint::SharedString& path, float x, float y) {
          if (m_callbacks.on_browser_item_release) {
            m_callbacks.on_browser_item_release(path, x, y);
          }
        });
    component->on_browser_item_double_clicked(
        [this](const slint::SharedString& path) {
          if (m_callbacks.on_browser_item_double_clicked) {
            m_callbacks.on_browser_item_double_clicked(path);
          }
        });
    component->on_browser_search_changed([this](const slint::SharedString& text) {
      if (m_callbacks.on_browser_search_changed) {
        m_callbacks.on_browser_search_changed(text);
      }
    });
    component->on_browser_path_segment_clicked([this](const slint::SharedString& path) {
      if (m_callbacks.on_browser_path_segment_clicked) {
        m_callbacks.on_browser_path_segment_clicked(path);
      }
    });
    component->on_browser_sort_clicked([this](int column) {
      if (m_callbacks.on_browser_sort_clicked) {
        m_callbacks.on_browser_sort_clicked(column);
      }
    });

    component->show();

    FloatEntry entry{};
    entry.node_id = node_id;
    entry.widget_id = widget_id;
    entry.container_id = container_id;
    entry.panel_kind = widget->panelKind();
    entry.sdl_window = window;
    m_entries[node_id] = eastl::move(entry);
    *componentFor(node_id) = component;
    if (m_slint_system != nullptr) {
      m_slint_system->publishExternalPanelImage();
    }
  } catch (const std::exception& e) {
    LOG_ERROR("[DockFloatingWindowHost] failed to create Slint float window: {}", e.what());
    if (m_slint_system != nullptr) {
      m_slint_system->unregisterSlintChildAdapter(window);
    }
    m_child_windows->destroy(window);
  } catch (...) {
    LOG_ERROR("[DockFloatingWindowHost] failed to create Slint float window");
    if (m_slint_system != nullptr) {
      m_slint_system->unregisterSlintChildAdapter(window);
    }
    m_child_windows->destroy(window);
  }
}

void DockFloatingWindowHost::sync(DockManager& manager, const DockLayoutModel& model,
                                  float docking_origin_x, float docking_origin_y) {
  m_docking_origin_x = docking_origin_x;
  m_docking_origin_y = docking_origin_y;
  if (!testFloatingFlag(manager.floatingConfig(), DockFloatingFlag::native_os_window)) {
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
      destroyEntry(it->second);
    }
    m_entries.clear();
    return;
  }

  eastl::vector<DockId> active_ids;
  for (const std::shared_ptr<DockNode>& node : manager.floatingNodes()) {
    if (!node || !manager.isNativeFloating(node->id())) {
      continue;
    }
    active_ids.push_back(node->id());
    const std::shared_ptr<DockWidget> widget =
        node->floatingContent() ? node->floatingContent()->activeWidget() : nullptr;
    if (!widget) {
      continue;
    }
    FloatEntry* entry = findEntry(node->id());
    const DockRect frame = node->floatingRect();
    if (!entry) {
      createEntry(node, widget, frame, docking_origin_x, docking_origin_y);
      entry = findEntry(node->id());
    }
    if (!entry || !entry->sdl_window) {
      continue;
    }
    const glm::ivec2 screen = m_child_windows->clientToScreen(docking_origin_x + frame.x,
                                                             docking_origin_y + frame.y);
    m_child_windows->move(entry->sdl_window, screen.x, screen.y);
    m_child_windows->resize(entry->sdl_window, static_cast<int>(frame.width),
                         static_cast<int>(frame.height));
    if (widget->panelKind() != entry->panel_kind) {
      if (auto* component = componentFor(entry->node_id); component && *component) {
        (*component)->operator->()->set_panel_kind(static_cast<int>(widget->panelKind()));
        (*component)->operator->()->set_title_text(toSharedString(widget->title()));
      }
      entry->panel_kind = widget->panelKind();
    }
    syncTabs(manager, *entry);
  }

  eastl::vector<DockId> stale_ids;
  for (const auto& pair : m_entries) {
    if (eastl::find(active_ids.begin(), active_ids.end(), pair.first) == active_ids.end()) {
      stale_ids.push_back(pair.first);
    }
  }
  for (DockId stale_id : stale_ids) {
    destroyEntry(m_entries[stale_id]);
    m_entries.erase(stale_id);
  }
}

void DockFloatingWindowHost::renderFrames() {
  if (!m_slint_system || !m_child_windows) {
    return;
  }
  for (const auto& pair : m_entries) {
    SDL_Window* window = pair.second.sdl_window;
    if (!window) {
      continue;
    }
    if ((SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) != 0) {
      continue;
    }
    const SDL_WindowID window_id = m_child_windows->windowId(window);
    if (window_id == 0) {
      continue;
    }
    if (SlintSystem::SlintWindowAdapter* adapter =
            m_slint_system->slintAdapterForWindow(window_id)) {
      m_slint_system->renderSlintAdapter(adapter);
    }
  }
}

bool DockFloatingWindowHost::processEvent(const SDL_Event& event) {
  if (!m_slint_system) {
    return false;
  }
  SDL_WindowID event_window_id = 0;
  switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
      event_window_id = event.motion.windowID;
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      event_window_id = event.button.windowID;
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      event_window_id = event.wheel.windowID;
      break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
      event_window_id = event.key.windowID;
      break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_EXPOSED:
      event_window_id = event.window.windowID;
      break;
    default:
      return false;
  }
  if (event_window_id == 0) {
    return false;
  }
  FloatEntry* entry = findEntryByWindowId(event_window_id);
  if (!entry) {
    return false;
  }
  if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
      event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
    m_child_windows->raise(entry->sdl_window);
  }
  if (event.type == SDL_EVENT_KEY_DOWN && entry->panel_kind == DockPanelKind::slint_preview &&
      !event.key.repeat && event.key.key == SDLK_S && (event.key.mod & SDL_KMOD_CTRL) != 0 &&
      (event.key.mod & (SDL_KMOD_ALT | SDL_KMOD_SHIFT | SDL_KMOD_GUI)) == 0 &&
      !g_runtime_global_context.inlineRenameActive()) {
    if (m_callbacks.on_slint_preview_save_requested) {
      m_callbacks.on_slint_preview_save_requested();
    }
    return true;
  }
  if (event.type == SDL_EVENT_KEY_DOWN && entry->panel_kind == DockPanelKind::animation &&
      m_callbacks.on_anim_window_shortcut &&
      m_callbacks.on_anim_window_shortcut(event)) {
    return true;
  }
  if (SlintSystem::SlintWindowAdapter* adapter =
          m_slint_system->slintAdapterForWindow(event_window_id)) {
    return m_slint_system->processSlintAdapterEvent(adapter, event);
  }
  return false;
}

bool DockFloatingWindowHost::slintPreviewImageSize(float& width, float& height) const {
  for (const auto& pair : m_entries) {
    const FloatEntry& entry = pair.second;
    if (entry.panel_kind != DockPanelKind::slint_preview || entry.sdl_window == nullptr) {
      continue;
    }
    int window_w = 0;
    int window_h = 0;
    if (!SDL_GetWindowSize(entry.sdl_window, &window_w, &window_h)) {
      return false;
    }
    constexpr float k_preview_inspector_width = 220.0f;
    width = static_cast<float>(window_w) - k_slint_preview_list_width - k_preview_inspector_width;
    if (width < 1.0f) {
      width = 1.0f;
    }
    height = static_cast<float>(window_h) - k_slint_preview_float_chrome;
    return width >= 1.0f && height >= 1.0f;
  }
  return false;
}

const FloatingPanelWindow* DockFloatingWindowHost::firstLivePanel() const {
  const FloatingPanelWindow* found = nullptr;
  DockId best = 0;
  bool have = false;
  for (auto it = g_float_components.begin(); it != g_float_components.end(); ++it) {
    if (!it->second) {
      continue;
    }
    if (have && !(it->first < best)) {
      continue;
    }
    found = (*it->second).operator->();
    best = it->first;
    have = true;
  }
  return found;
}

void DockFloatingWindowHost::applySlintPreview(
    const std::shared_ptr<slint::Model<slint::SharedString>>& files, int selected_index,
    const slint::Image& image, bool has_image, bool push_image,
    const slint::SharedString& error_text, const slint::SharedString& status_text,
    const std::shared_ptr<slint::Model<SlintDesignRow>>& hierarchy, int node,
    const slint::SharedString& node_label,
    const std::shared_ptr<slint::Model<SlintLengthRow>>& lengths,
    const std::shared_ptr<slint::Model<slint::SharedString>>& library, bool dirty, bool switch_ask,
    const UiGenerated::SlintDesignerInspectorPanelViewModel& inspector_vm,
    std::uint64_t generation) {
  eastl::vector<DockId> nodes;
  for (const auto& pair : m_entries) {
    if (pair.second.panel_kind == DockPanelKind::slint_preview) {
      nodes.push_back(pair.first);
    }
  }
  eastl::sort(nodes.begin(), nodes.end());
  const bool same_nodes = nodes.size() == m_slint_preview_nodes.size() &&
                          eastl::equal(nodes.begin(), nodes.end(), m_slint_preview_nodes.begin());
  if (generation == m_slint_preview_generation && same_nodes && !push_image &&
      m_slint_preview_pushed_image == has_image) {
    return;
  }
  for (const DockId node_id : nodes) {
    auto* component = componentFor(node_id);
    if (component == nullptr || !*component) {
      continue;
    }
    auto& ui = *(*component)->operator->();
    if (files) {
      ui.set_slint_preview_files(files);
    }
    ui.set_slint_preview_selected_index(selected_index);
    ui.set_slint_preview_has_image(has_image);
    ui.set_slint_preview_error(error_text);
    ui.set_slint_preview_status(status_text);
    if (hierarchy) {
      ui.set_slint_preview_hierarchy(hierarchy);
    }
    ui.set_slint_preview_node(node);
    ui.set_slint_preview_node_label(node_label);
    if (lengths) {
      ui.set_slint_preview_lengths(lengths);
    }
    if (library) {
      ui.set_slint_preview_library(library);
    }
    ui.set_slint_preview_dirty(dirty);
    ui.set_slint_preview_switch_ask(switch_ask);
    m_float_inspector_bindings[node_id].push(inspector_vm, ui);
    if (push_image || !same_nodes) {
      ui.set_slint_preview_image(image);
    }
  }
  m_slint_preview_generation = generation;
  m_slint_preview_nodes = eastl::move(nodes);
  if (push_image) {
    m_slint_preview_pushed_image = has_image;
  }
}

std::size_t DockFloatingWindowHost::floatComponentCount() const {
  std::size_t count = 0;
  for (const auto& pair : g_float_components) {
    if (pair.second) {
      ++count;
    }
  }
  return count;
}

void DockFloatingWindowHost::publishHotRefresh(bool extension_has,
                                                const slint::Image& extension_image,
                                                std::string_view extension_error, bool window_has,
                                                const slint::Image& window_image,
                                                std::string_view window_error) {
  const slint::SharedString extension_text(std::string(extension_error).c_str());
  const slint::SharedString window_text(std::string(window_error).c_str());
  for (auto& pair : g_float_components) {
    if (!pair.second) {
      continue;
    }
    FloatingPanelWindow& ui = **pair.second;
    ui.set_extension_hot_error(extension_text);
    if (extension_has) {
      ui.set_extension_hot_image(extension_image);
      ui.set_extension_hot_has_image(true);
    }
    ui.set_window_hot_error(window_text);
    if (window_has) {
      ui.set_window_hot_image(window_image);
      ui.set_window_hot_has_image(true);
    }
  }
}

void DockFloatingWindowHost::publishExternalPanel(bool has_image, const slint::Image& image,
                                                   std::string_view error) {
  const slint::SharedString error_text(std::string(error).c_str());
  for (auto& pair : g_float_components) {
    if (!pair.second) {
      continue;
    }
    FloatingPanelWindow& ui = **pair.second;
    ui.set_external_panel_error(error_text);
    ui.set_external_panel_has_image(has_image);
    if (has_image) {
      ui.set_external_panel_image(image);
    }
  }
}

}  // namespace Blunder
