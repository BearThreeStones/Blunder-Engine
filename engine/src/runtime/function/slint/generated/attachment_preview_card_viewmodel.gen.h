// Generated from attachment_preview_card.slint. Do not edit by hand.
// One-way (`in`) and two-way (`in-out`) ViewModel + copy-on-change binding.
#pragma once

#include "runtime/function/slint/slint_binding_runtime.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Blunder::UiGenerated {

struct AttachmentPreviewCardViewModel {
  static constexpr std::size_t k_property_count = 0;
  static constexpr std::size_t k_two_way_count = 0;

  bool operator==(const AttachmentPreviewCardViewModel&) const = default;
};

struct AttachmentPreviewCardBinding {
  AttachmentPreviewCardViewModel last{};
  bool initialized{false};

  void reset() {
    last = {};
    initialized = false;
  }

  template <typename Ui>
  bool pull(const Ui& ui, AttachmentPreviewCardViewModel& vm) {
    (void)ui;
    (void)vm;
    return false;
  }

  template <typename Ui>
  bool push(const AttachmentPreviewCardViewModel& vm, Ui& ui) {
    (void)vm;
    (void)ui;
    initialized = true;
    return false;
  }

  template <typename Ui>
  bool sync(AttachmentPreviewCardViewModel& vm, Ui& ui) {
    bool changed = false;
    changed |= pull(ui, vm);
    changed |= push(vm, ui);
    return changed;
  }
};

}  // namespace Blunder::UiGenerated
