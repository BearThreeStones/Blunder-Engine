// Generated from camera_preview_panel.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct CameraPreviewPanelViewModel {
  static constexpr std::size_t k_property_count = 11;
  static constexpr std::size_t k_two_way_count = 6;
  bool preview_visible{false};
  bool collapsed{false};
  std::string title{"Camera"};
  float host_width{0.0f};
  float host_height{0.0f};
  bool layout_drag_active{false};
  float panel_x{0.0f};
  float panel_y{0.0f};
  float content_w{320.0f};
  float content_h{180.0f};
  bool position_initialized{false};

  bool operator==(const CameraPreviewPanelViewModel&) const = default;
};

struct CameraPreviewPanelBinding {
  CameraPreviewPanelViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, CameraPreviewPanelViewModel& vm) {
    if (!initialized) {
      return false;
    }
    bool changed = false;
    {
      const bool cur = ui.get_collapsed();
      if (!UiBinding::sameScalar(cur, last.collapsed)) {
        vm.collapsed = cur;
        last.collapsed = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_panel_x();
      if (!UiBinding::sameScalar(cur, last.panel_x)) {
        vm.panel_x = cur;
        last.panel_x = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_panel_y();
      if (!UiBinding::sameScalar(cur, last.panel_y)) {
        vm.panel_y = cur;
        last.panel_y = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_content_w();
      if (!UiBinding::sameScalar(cur, last.content_w)) {
        vm.content_w = cur;
        last.content_w = cur;
        changed = true;
      }
    }
    {
      const float cur = ui.get_content_h();
      if (!UiBinding::sameScalar(cur, last.content_h)) {
        vm.content_h = cur;
        last.content_h = cur;
        changed = true;
      }
    }
    {
      const bool cur = ui.get_position_initialized();
      if (!UiBinding::sameScalar(cur, last.position_initialized)) {
        vm.position_initialized = cur;
        last.position_initialized = cur;
        changed = true;
      }
    }
    return changed;
  }

  template <typename Ui>
  bool push(const CameraPreviewPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    if (!initialized || !UiBinding::sameScalar(vm.preview_visible, last.preview_visible)) {
      ui.set_preview_visible(vm.preview_visible);
      last.preview_visible = vm.preview_visible;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.collapsed, last.collapsed)) {
      ui.set_collapsed(vm.collapsed);
      last.collapsed = vm.collapsed;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.title, last.title)) {
      ui.set_title(UiBinding::toUiString(vm.title));
      last.title = vm.title;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.host_width, last.host_width)) {
      ui.set_host_width(vm.host_width);
      last.host_width = vm.host_width;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.host_height, last.host_height)) {
      ui.set_host_height(vm.host_height);
      last.host_height = vm.host_height;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.layout_drag_active, last.layout_drag_active)) {
      ui.set_layout_drag_active(vm.layout_drag_active);
      last.layout_drag_active = vm.layout_drag_active;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.panel_x, last.panel_x)) {
      ui.set_panel_x(vm.panel_x);
      last.panel_x = vm.panel_x;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.panel_y, last.panel_y)) {
      ui.set_panel_y(vm.panel_y);
      last.panel_y = vm.panel_y;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.content_w, last.content_w)) {
      ui.set_content_w(vm.content_w);
      last.content_w = vm.content_w;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.content_h, last.content_h)) {
      ui.set_content_h(vm.content_h);
      last.content_h = vm.content_h;
      changed = true;
    }
    if (!initialized || !UiBinding::sameScalar(vm.position_initialized, last.position_initialized)) {
      ui.set_position_initialized(vm.position_initialized);
      last.position_initialized = vm.position_initialized;
      changed = true;
    }
    initialized = true;
    return changed;
  }

  template <typename Ui>
  bool sync(CameraPreviewPanelViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
