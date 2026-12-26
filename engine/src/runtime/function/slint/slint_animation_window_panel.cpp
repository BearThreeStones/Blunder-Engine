#include "runtime/function/slint/slint_system.h"

#include <slint.h>

#include "editor_window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/core/base/macro.h"
#include "runtime/core/object/animation_player.h"
#include "runtime/core/object/animation_tree.h"
#include "runtime/core/object/object.h"
#include "runtime/core/object/object_db.h"
#include "runtime/function/editor/animation_clip_anatomy.h"
#include "runtime/function/editor/animation_clip_document.h"
#include "runtime/function/editor/animation_clip_editor_controller.h"
#include "runtime/function/editor/animation_preview_controller.h"
#include "runtime/function/editor/document_history_helpers.h"
#include "runtime/function/editor/editor_commands.h"
#include "runtime/function/editor/editor_selection_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_system.h"
#include "runtime/function/ui/docking/dock_node.h"
#include "runtime/function/ui/docking/dock_widget.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/resource/asset_registry/asset_registry.h"

namespace Blunder {
namespace {

slint::SharedString toSlintStr(const eastl::string& s) {
  return slint::SharedString(std::string_view(s.data(), s.size()));
}

eastl::string fromSlintStr(const slint::SharedString& s) {
  return eastl::string(s.data(), s.size());
}

std::string formatScalar(float v, int decimals = 3) {
  char buf[48];
  char fmt[16];
  std::snprintf(fmt, sizeof(fmt), "%%.%df", decimals);
  std::snprintf(buf, sizeof(buf), fmt, static_cast<double>(v));
  return buf;
}

bool clipBindingsEqual(const eastl::vector<AnimationPlayer::ClipBinding>& a,
                       const eastl::vector<AnimationPlayer::ClipBinding>& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].name != b[i].name || a[i].guid != b[i].guid) {
      return false;
    }
  }
  return true;
}

bool parseStrictFloat(const slint::SharedString& s, float& out_val) {
  const std::string text(s.data(), s.size());
  if (text.empty()) {
    return false;
  }
  char* end_ptr = nullptr;
  const float val = std::strtof(text.c_str(), &end_ptr);
  if (end_ptr == text.c_str() || !std::isfinite(val)) {
    return false;
  }
  while (*end_ptr != '\0' &&
         std::isspace(static_cast<unsigned char>(*end_ptr))) {
    ++end_ptr;
  }
  if (*end_ptr != '\0') {
    return false;
  }
  out_val = val;
  return true;
}

struct LiveAnimTargets {
  AnimationPreviewController* preview{nullptr};
  Object* object{nullptr};
  AnimationPlayer* player{nullptr};
  AnimationTree* tree{nullptr};
};

LiveAnimTargets resolveLiveTargets() {
  LiveAnimTargets out{};
  out.preview = g_runtime_global_context.m_animation_preview.get();
  if (out.preview == nullptr || !out.preview->hasTarget()) {
    return out;
  }
  out.object = out.preview->targetObject();
  if (out.object == nullptr) {
    return out;
  }
  if (out.object->hasAnimationPlayer()) {
    out.player = out.object->getAnimationPlayer();
  }
  if (out.object->hasAnimationTree()) {
    out.tree = out.object->getAnimationTree();
  }
  return out;
}

AnimationChannel channelFromInt(int channel) {
  switch (channel) {
    case 1:
      return AnimationChannel::Rotation;
    case 2:
      return AnimationChannel::Scale;
    case 0:
    default:
      return AnimationChannel::Translation;
  }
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

std::vector<ClipAnatomyRow> buildSlintRowsFromProjection(
    const AnimationClipTimelineProjection& proj) {
  std::vector<ClipAnatomyRow> rows;
  rows.reserve(proj.rows.size());
  for (const AnimationClipTimelineRowView& src : proj.rows) {
    ClipAnatomyRow row{};
    row.is_group = src.is_group;
    row.is_method_track = src.is_method_track;
    row.bone = toSlintStr(src.bone);
    row.label = toSlintStr(src.label);
    row.channel = src.channel;
    row.collapsed = src.collapsed;
    auto keys = std::make_shared<slint::VectorModel<ClipAnatomyKey>>();
    for (const AnimationClipTimelineKeyView& k : src.keys) {
      ClipAnatomyKey sk{};
      sk.time = k.time;
      sk.key_index = k.key_index;
      sk.selected = k.selected;
      sk.label = toSlintStr(k.label);
      keys->push_back(sk);
    }
    row.keys = keys;
    rows.push_back(std::move(row));
  }
  return rows;
}

std::vector<ClipAnatomyRow> buildSlintRowsFromAnatomy(
    const AnimationPreviewController& preview) {
  std::vector<ClipAnatomyRow> rows;
  if (!preview.windowBound()) {
    return rows;
  }
  for (const AnimationAnatomyRow& src : preview.anatomyRows()) {
    ClipAnatomyRow row{};
    row.is_group = src.group;
    row.is_method_track = false;
    row.bone = toSlintStr(src.bone);
    row.label = toSlintStr(src.label);
    row.channel = static_cast<int>(src.channel);
    row.collapsed = src.collapsed;
    auto keys = std::make_shared<slint::VectorModel<ClipAnatomyKey>>();
    int idx = 0;
    for (const float time : src.key_times) {
      ClipAnatomyKey sk{};
      sk.time = time;
      sk.key_index = idx++;
      sk.selected = false;
      keys->push_back(sk);
    }
    row.keys = keys;
    rows.push_back(std::move(row));
  }
  return rows;
}

// Patches row/key VectorModels in place so active marker TouchAreas retain
// pointer capture across key-drag-moved ticks and re-sorts.
template <typename GetFn, typename SetFn>
void syncClipAnatomyRowsModel(const std::vector<ClipAnatomyRow>& rows,
                              GetFn&& get_fn, SetFn&& set_fn) {
  auto existing = get_fn();
  auto model =
      std::dynamic_pointer_cast<slint::VectorModel<ClipAnatomyRow>>(existing);
  if (!model) {
    model = std::make_shared<slint::VectorModel<ClipAnatomyRow>>(rows);
    set_fn(model);
    return;
  }
  const size_t cur_count = model->row_count();
  const size_t new_count = rows.size();
  const size_t common = std::min(cur_count, new_count);
  for (size_t i = 0; i < common; ++i) {
    const auto cur_opt = model->row_data(i);
    if (!cur_opt.has_value()) {
      model->set_row_data(i, rows[i]);
      continue;
    }
    ClipAnatomyRow cur = *cur_opt;
    auto keys_model =
        std::dynamic_pointer_cast<slint::VectorModel<ClipAnatomyKey>>(cur.keys);
    const auto new_keys_model =
        std::dynamic_pointer_cast<slint::VectorModel<ClipAnatomyKey>>(
            rows[i].keys);
    bool replaced_keys = false;
    if (keys_model && new_keys_model) {
      const size_t cur_k = keys_model->row_count();
      const size_t new_k = new_keys_model->row_count();
      const size_t common_k = std::min(cur_k, new_k);
      for (size_t k = 0; k < common_k; ++k) {
        const auto ck = keys_model->row_data(k);
        const auto nk = new_keys_model->row_data(k);
        if (nk.has_value() && (!ck.has_value() || !clipAnatomyKeyEqual(*ck, *nk))) {
          keys_model->set_row_data(k, *nk);
        }
      }
      for (size_t k = cur_k; k < new_k; ++k) {
        if (const auto nk = new_keys_model->row_data(k)) {
          keys_model->push_back(*nk);
        }
      }
      while (keys_model->row_count() > new_k) {
        keys_model->erase(keys_model->row_count() - 1);
      }
    } else {
      cur.keys = rows[i].keys;
      replaced_keys = true;
    }
    if (replaced_keys || !clipAnatomyRowMetaEqual(cur, rows[i])) {
      ClipAnatomyRow updated = rows[i];
      if (!replaced_keys) {
        updated.keys = cur.keys;
      }
      model->set_row_data(i, updated);
    }
  }
  for (size_t i = cur_count; i < new_count; ++i) {
    model->push_back(rows[i]);
  }
  while (model->row_count() > new_count) {
    model->erase(model->row_count() - 1);
  }
}

}  // namespace

void SlintSystem::ensureAnimationClipController() {
  if (!m_anim_clip_controller) {
    m_anim_clip_controller = std::make_unique<AnimationClipEditorController>();
  }
}

void SlintSystem::notifyViewportAfterAnimationClipEdit() {
  const LiveAnimTargets live = resolveLiveTargets();
  if (live.preview != nullptr) {
    live.preview->resampleBoundSkeleton();
  } else if (live.player != nullptr) {
    live.player->resampleBoundSkeleton();
  }
  if (RenderSystem* rs = g_runtime_global_context.m_render_system.get()) {
    rs->requestViewportRedraw();
  }
  noteViewportLiveAuthoring();
}

void SlintSystem::bindAnimationWindowEditorCallbacks(
    MainEditorWindow& component) {
  DockFloatingWindowHost::Callbacks shared{};
  bindFloatingAnimationWindowEditorCallbacks(shared);

  component.on_anim_window_focus_changed(shared.on_anim_window_focus_changed);
  component.on_anim_clip_undo_requested(shared.on_anim_clip_undo_requested);
  component.on_anim_clip_redo_requested(shared.on_anim_clip_redo_requested);
  component.on_anim_clip_save_requested(shared.on_anim_clip_save_requested);
  component.on_anim_clip_duplicate_requested(
      shared.on_anim_clip_duplicate_requested);
  component.on_anim_clip_snap_toggled(shared.on_anim_clip_snap_toggled);
  component.on_anim_clip_snap_fps_changed(shared.on_anim_clip_snap_fps_changed);
  component.on_anim_clip_add_key_requested(
      shared.on_anim_clip_add_key_requested);
  component.on_anim_clip_add_event_requested(
      shared.on_anim_clip_add_event_requested);
  component.on_anim_clip_delete_key_requested(
      shared.on_anim_clip_delete_key_requested);
  component.on_anim_clip_key_selected(shared.on_anim_clip_key_selected);
  component.on_anim_clip_key_drag_started(shared.on_anim_clip_key_drag_started);
  component.on_anim_clip_key_drag_moved(shared.on_anim_clip_key_drag_moved);
  component.on_anim_clip_key_drag_ended(shared.on_anim_clip_key_drag_ended);
  component.on_anim_clip_key_drag_cancelled(
      shared.on_anim_clip_key_drag_cancelled);
  component.on_anim_clip_inspector_time_committed(
      shared.on_anim_clip_inspector_time_committed);
  component.on_anim_clip_inspector_interp_changed(
      shared.on_anim_clip_inspector_interp_changed);
  component.on_anim_clip_inspector_rot_mode_changed(
      shared.on_anim_clip_inspector_rot_mode_changed);
  component.on_anim_clip_inspector_value_committed(
      shared.on_anim_clip_inspector_value_committed);
  component.on_anim_clip_inspector_method_name_committed(
      shared.on_anim_clip_inspector_method_name_committed);
  component.on_anim_clip_inspector_method_args_committed(
      shared.on_anim_clip_inspector_method_args_committed);
}

void SlintSystem::bindFloatingAnimationWindowEditorCallbacks(
    DockFloatingWindowHost::Callbacks& callbacks) {
  ensureAnimationClipController();

  callbacks.on_anim_window_focus_changed = [this](bool focused) {
    m_anim_window_focused = focused;
  };
  callbacks.on_anim_window_shortcut = [this](const SDL_Event& event) {
    return handleAnimationWindowShortcut(event, true);
  };
  callbacks.on_anim_clip_undo_requested = [this]() {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    if (m_anim_clip_controller->undo(live.player, live.tree, live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_redo_requested = [this]() {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    if (m_anim_clip_controller->redo(live.player, live.tree, live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_save_requested = [this]() {
    ensureAnimationClipController();
    if (FileSystem* fs = g_runtime_global_context.m_file_system.get()) {
      m_anim_clip_controller->save(*fs);
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_duplicate_requested = [this]() {
    ensureAnimationClipController();
    FileSystem* fs = g_runtime_global_context.m_file_system.get();
    AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
    if (fs == nullptr || registry == nullptr) {
      return;
    }
    const LiveAnimTargets live = resolveLiveTargets();
    eastl::vector<AnimationPlayer::ClipBinding> before_bindings;
    eastl::vector<AnimationPlayer::ClipBinding> after_bindings;
    if (m_anim_clip_controller->duplicateReadOnlyClip(
            *fs, *registry, live.player, live.tree, live.preview,
            &before_bindings, &after_bindings)) {
      // Record the clip-binding swap on Document History when scene/entity are
      // available so the rebind is undoable alongside the scene.
      const auto services = lockServices();
      SceneInstance* scene =
          services && services->scene ? services->scene->getActiveInstance()
                                      : nullptr;
      EntityId entity_id = k_invalid_entity_id;
      if (services && services->selection &&
          services->selection->getSelectedIds().size() == 1) {
        entity_id = services->selection->getPrimarySelection();
      }
      if (scene != nullptr && isValid(entity_id) &&
          !clipBindingsEqual(before_bindings, after_bindings)) {
        const SelectionSnapshot snap = currentSelectionSnapshot();
        pushDocumentCommand(makeSetAnimationPlayerClipBindingsCommand(
            scene, entity_id, eastl::move(before_bindings),
            eastl::move(after_bindings), snap, snap));
      }
      syncInspectorAnimationPlayerFromSelection();
      syncInspectorBehavioursFromSelection();
      syncContentBrowser();
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_snap_toggled = [this]() {
    ensureAnimationClipController();
    m_anim_clip_controller->setSnapEnabled(
        !m_anim_clip_controller->isSnapEnabled());
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_snap_fps_changed = [this](int fps) {
    ensureAnimationClipController();
    m_anim_clip_controller->setSnapFps(static_cast<float>(fps));
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_add_key_requested = [this]() {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    const float playhead =
        live.preview != nullptr ? live.preview->playbackPosition() : 0.0f;
    if (m_anim_clip_controller->addTrsKeyframeAtTime(
            {}, AnimationChannel::Translation, playhead, live.player, live.tree,
            live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_add_event_requested = [this]() {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    const float playhead =
        live.preview != nullptr ? live.preview->playbackPosition() : 0.0f;
    if (m_anim_clip_controller->addMethodEventAtTime(
            playhead, "OnEvent", live.player, live.tree, live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_delete_key_requested = [this]() {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    if (m_anim_clip_controller->deleteSelected(live.player, live.tree,
                                               live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_key_selected =
      [this](bool is_method, const slint::SharedString& bone, int channel,
             int key_index) {
        ensureAnimationClipController();
        if (is_method) {
          m_anim_clip_controller->selectMethodEvent(key_index);
        } else {
          m_anim_clip_controller->selectTrsKeyframe(
              fromSlintStr(bone), channelFromInt(channel), key_index);
        }
        syncAnimationWindowEditorPanel(true);
      };
  callbacks.on_anim_clip_key_drag_started =
      [this](bool is_method, const slint::SharedString& bone, int channel,
             int key_index) {
        ensureAnimationClipController();
        if (is_method) {
          m_anim_clip_controller->beginMethodEventDrag(key_index);
        } else {
          m_anim_clip_controller->beginTrsKeyframeDrag(
              fromSlintStr(bone), channelFromInt(channel), key_index);
        }
        syncAnimationWindowEditorPanel(true);
      };
  callbacks.on_anim_clip_key_drag_moved = [this](float raw_t) {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    if (m_anim_clip_controller->updateKeyDrag(raw_t, live.player, live.tree,
                                              live.preview)) {
      notifyViewportAfterAnimationClipEdit();
      syncAnimationWindowEditorPanel(true);
    }
  };
  callbacks.on_anim_clip_key_drag_ended = [this]() {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    if (m_anim_clip_controller->commitKeyDrag(live.player, live.tree,
                                              live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_key_drag_cancelled = [this]() {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    m_anim_clip_controller->cancelKeyDrag(live.player, live.tree, live.preview);
    notifyViewportAfterAnimationClipEdit();
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_inspector_time_committed =
      [this](const slint::SharedString& text) {
        ensureAnimationClipController();
        float parsed = 0.0f;
        if (parseStrictFloat(text, parsed)) {
          const LiveAnimTargets live = resolveLiveTargets();
          if (m_anim_clip_controller->editSelectedTime(parsed, live.player,
                                                       live.tree, live.preview)) {
            notifyViewportAfterAnimationClipEdit();
          }
        }
        syncAnimationWindowEditorPanel(true);
      };
  callbacks.on_anim_clip_inspector_interp_changed = [this](int interp) {
    ensureAnimationClipController();
    const LiveAnimTargets live = resolveLiveTargets();
    const AnimationInterpolation mode =
        interp == 0 ? AnimationInterpolation::Constant
                    : AnimationInterpolation::Linear;
    if (m_anim_clip_controller->setSelectedTrackInterpolation(
            mode, live.player, live.tree, live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_inspector_rot_mode_changed = [this](bool euler) {
    ensureAnimationClipController();
    m_anim_clip_controller->setRotationEditMode(
        euler ? AnimationRotationEditMode::EulerDegrees
              : AnimationRotationEditMode::QuaternionXYZW);
    syncAnimationWindowEditorPanel(true);
  };
  callbacks.on_anim_clip_inspector_value_committed =
      [this](const slint::SharedString& sx, const slint::SharedString& sy,
             const slint::SharedString& sz, const slint::SharedString& sw) {
        ensureAnimationClipController();
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        if (!parseStrictFloat(sx, x) || !parseStrictFloat(sy, y) ||
            !parseStrictFloat(sz, z)) {
          syncAnimationWindowEditorPanel(true);
          return;
        }
        const LiveAnimTargets live = resolveLiveTargets();
        const AnimationClipSelection& sel = m_anim_clip_controller->selection();
        bool edited = false;
        if (sel.kind == AnimationClipSelectionKind::TrsKeyframe) {
          if (sel.channel == AnimationChannel::Rotation) {
            if (m_anim_clip_controller->rotationEditMode() ==
                AnimationRotationEditMode::EulerDegrees) {
              edited = m_anim_clip_controller->editSelectedRotationEulerDegrees(
                  Vec3(x, y, z), live.player, live.tree, live.preview);
            } else {
              float w = 1.0f;
              if (parseStrictFloat(sw, w)) {
                edited = m_anim_clip_controller->editSelectedRotationQuat(
                    Quat(w, x, y, z), live.player, live.tree, live.preview);
              }
            }
          } else {
            edited = m_anim_clip_controller->editSelectedVec3(
                Vec3(x, y, z), live.player, live.tree, live.preview);
          }
        }
        if (edited) {
          notifyViewportAfterAnimationClipEdit();
        }
        syncAnimationWindowEditorPanel(true);
      };
  callbacks.on_anim_clip_inspector_method_name_committed =
      [this](const slint::SharedString& text) {
        ensureAnimationClipController();
        const LiveAnimTargets live = resolveLiveTargets();
        if (m_anim_clip_controller->editSelectedMethodName(
                fromSlintStr(text), live.player, live.tree, live.preview)) {
          notifyViewportAfterAnimationClipEdit();
        }
        syncAnimationWindowEditorPanel(true);
      };
  callbacks.on_anim_clip_inspector_method_args_committed =
      [this](const slint::SharedString& text) {
        ensureAnimationClipController();
        const LiveAnimTargets live = resolveLiveTargets();
        if (m_anim_clip_controller->editSelectedMethodArgsCsv(
                fromSlintStr(text), live.player, live.tree, live.preview)) {
          notifyViewportAfterAnimationClipEdit();
        }
        syncAnimationWindowEditorPanel(true);
      };
}

void SlintSystem::syncAnimationWindowEditorPanel(const bool force) {
  if (!m_window_component) {
    return;
  }
  AnimationPreviewController* preview =
      g_runtime_global_context.m_animation_preview.get();
  if (preview == nullptr) {
    return;
  }
  ensureAnimationClipController();

  try {
    FileSystem* fs = g_runtime_global_context.m_file_system.get();
    AssetRegistry* registry = g_runtime_global_context.m_asset_registry.get();
    m_anim_clip_controller->syncActiveClipFromRuntime(preview, fs, registry);
    preview->refreshClipAnatomy(false);

    const uint64_t doc_rev = m_anim_clip_controller->document().revision();
    const uint64_t ctrl_rev = m_anim_clip_controller->controllerRevision();
    const uint32_t anat_rev = preview->anatomyRevision();
    if (!force && m_anim_anatomy_synced && anat_rev == m_anim_anatomy_revision &&
        doc_rev == m_anim_clip_last_doc_rev &&
        ctrl_rev == m_anim_clip_last_ctrl_rev) {
      return;
    }

    auto& ui = *m_window_component->operator->();
    const AnimationClipTimelineProjection proj =
        m_anim_clip_controller->buildProjection(preview);

    ui.set_anim_clip_open(proj.open);
    ui.set_anim_clip_read_only(proj.read_only);
    ui.set_anim_clip_read_only_reason(toSlintStr(proj.read_only_reason));
    ui.set_anim_clip_dirty(proj.dirty);
    ui.set_anim_clip_can_undo(proj.can_undo);
    ui.set_anim_clip_can_redo(proj.can_redo);
    ui.set_anim_clip_can_save(proj.can_save);
    ui.set_anim_clip_can_duplicate(proj.can_duplicate);
    ui.set_anim_clip_undo_label(toSlintStr(proj.undo_label));
    ui.set_anim_clip_redo_label(toSlintStr(proj.redo_label));
    ui.set_anim_clip_snap_enabled(proj.snap_enabled);
    ui.set_anim_clip_snap_fps(static_cast<int>(std::lround(proj.snap_fps)));
    if (proj.open) {
      ui.set_anim_preview_clip_length(proj.duration);
    }

    ui.set_anim_clip_inspector_kind(static_cast<int>(proj.inspector.kind));
    ui.set_anim_clip_inspector_header(toSlintStr(proj.inspector.header_text));
    ui.set_anim_clip_inspector_channel(proj.inspector.channel);
    ui.set_anim_clip_inspector_interp(proj.inspector.interpolation);
    ui.set_anim_clip_inspector_rot_euler(proj.inspector.rotation_mode_euler);
    ui.set_anim_clip_inspector_method_args_over_cap(
        proj.inspector.method_args_over_cap);

    if (proj.inspector.kind != AnimationClipSelectionKind::None) {
      ui.set_anim_clip_inspector_time_text(
          slint::SharedString(formatScalar(proj.inspector.time, 3)));
    } else {
      ui.set_anim_clip_inspector_time_text(slint::SharedString());
    }

    if (proj.inspector.kind == AnimationClipSelectionKind::TrsKeyframe) {
      if (proj.inspector.channel == static_cast<int>(AnimationChannel::Rotation)) {
        if (proj.inspector.rotation_mode_euler) {
          ui.set_anim_clip_inspector_x_text(slint::SharedString(
              formatScalar(proj.inspector.euler_degrees.x, 2)));
          ui.set_anim_clip_inspector_y_text(slint::SharedString(
              formatScalar(proj.inspector.euler_degrees.y, 2)));
          ui.set_anim_clip_inspector_z_text(slint::SharedString(
              formatScalar(proj.inspector.euler_degrees.z, 2)));
          ui.set_anim_clip_inspector_w_text(slint::SharedString("0"));
        } else {
          ui.set_anim_clip_inspector_x_text(
              slint::SharedString(formatScalar(proj.inspector.quat_xyzw.x, 4)));
          ui.set_anim_clip_inspector_y_text(
              slint::SharedString(formatScalar(proj.inspector.quat_xyzw.y, 4)));
          ui.set_anim_clip_inspector_z_text(
              slint::SharedString(formatScalar(proj.inspector.quat_xyzw.z, 4)));
          ui.set_anim_clip_inspector_w_text(
              slint::SharedString(formatScalar(proj.inspector.quat_xyzw.w, 4)));
        }
      } else {
        ui.set_anim_clip_inspector_x_text(
            slint::SharedString(formatScalar(proj.inspector.vec3_value.x, 3)));
        ui.set_anim_clip_inspector_y_text(
            slint::SharedString(formatScalar(proj.inspector.vec3_value.y, 3)));
        ui.set_anim_clip_inspector_z_text(
            slint::SharedString(formatScalar(proj.inspector.vec3_value.z, 3)));
        ui.set_anim_clip_inspector_w_text(slint::SharedString());
      }
      ui.set_anim_clip_inspector_method_name(slint::SharedString());
      ui.set_anim_clip_inspector_method_args(slint::SharedString());
    } else if (proj.inspector.kind == AnimationClipSelectionKind::MethodEvent) {
      ui.set_anim_clip_inspector_method_name(
          toSlintStr(proj.inspector.method_name));
      ui.set_anim_clip_inspector_method_args(
          toSlintStr(proj.inspector.method_args_csv));
    }

    const std::vector<ClipAnatomyRow> slint_rows =
        proj.open ? buildSlintRowsFromProjection(proj)
                  : buildSlintRowsFromAnatomy(*preview);
    syncClipAnatomyRowsModel(
        slint_rows, [&ui]() { return ui.get_anim_preview_anatomy_rows(); },
        [&ui](const std::shared_ptr<slint::Model<ClipAnatomyRow>>& model) {
          ui.set_anim_preview_anatomy_rows(model);
        });

    m_anim_anatomy_revision = anat_rev;
    m_anim_clip_last_doc_rev = doc_rev;
    m_anim_clip_last_ctrl_rev = ctrl_rev;
    m_anim_anatomy_synced = true;
    pushFloatingAnimationWindowFromMain();
  } catch (const std::exception& e) {
    LOG_ERROR("[SlintSystem::syncAnimationWindowEditorPanel] {}", e.what());
  } catch (...) {
    LOG_ERROR("[SlintSystem::syncAnimationWindowEditorPanel] unknown exception");
  }
}

void SlintSystem::fillFloatingAnimationEditorSnapshot(
    MainEditorWindow& main, NativeFloatPanelSnapshot& snapshot) {
  snapshot.anim_clip_open = main.get_anim_clip_open();
  snapshot.anim_clip_read_only = main.get_anim_clip_read_only();
  snapshot.anim_clip_read_only_reason =
      main.get_anim_clip_read_only_reason().data();
  snapshot.anim_clip_dirty = main.get_anim_clip_dirty();
  snapshot.anim_clip_can_undo = main.get_anim_clip_can_undo();
  snapshot.anim_clip_can_redo = main.get_anim_clip_can_redo();
  snapshot.anim_clip_can_save = main.get_anim_clip_can_save();
  snapshot.anim_clip_can_duplicate = main.get_anim_clip_can_duplicate();
  snapshot.anim_clip_undo_label = main.get_anim_clip_undo_label().data();
  snapshot.anim_clip_redo_label = main.get_anim_clip_redo_label().data();
  snapshot.anim_clip_snap_enabled = main.get_anim_clip_snap_enabled();
  snapshot.anim_clip_snap_fps = main.get_anim_clip_snap_fps();
  snapshot.anim_clip_inspector_kind = main.get_anim_clip_inspector_kind();
  snapshot.anim_clip_inspector_header =
      main.get_anim_clip_inspector_header().data();
  snapshot.anim_clip_inspector_channel = main.get_anim_clip_inspector_channel();
  snapshot.anim_clip_inspector_interp = main.get_anim_clip_inspector_interp();
  snapshot.anim_clip_inspector_time_text =
      main.get_anim_clip_inspector_time_text().data();
  snapshot.anim_clip_inspector_x_text =
      main.get_anim_clip_inspector_x_text().data();
  snapshot.anim_clip_inspector_y_text =
      main.get_anim_clip_inspector_y_text().data();
  snapshot.anim_clip_inspector_z_text =
      main.get_anim_clip_inspector_z_text().data();
  snapshot.anim_clip_inspector_w_text =
      main.get_anim_clip_inspector_w_text().data();
  snapshot.anim_clip_inspector_rot_euler =
      main.get_anim_clip_inspector_rot_euler();
  snapshot.anim_clip_inspector_method_name =
      main.get_anim_clip_inspector_method_name().data();
  snapshot.anim_clip_inspector_method_args =
      main.get_anim_clip_inspector_method_args().data();
  snapshot.anim_clip_inspector_method_args_over_cap =
      main.get_anim_clip_inspector_method_args_over_cap();
}

bool SlintSystem::handleAnimationWindowShortcut(const SDL_Event& event,
                                                const bool from_floating) {
  if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) {
    return false;
  }
  if (!m_anim_window_focused ||
      g_runtime_global_context.inlineRenameActive()) {
    return false;
  }
  if (!from_floating) {
    const auto widget =
        m_dock_manager.findWidgetByPanelKind(DockPanelKind::animation);
    if (!widget) {
      return false;
    }
    auto owner = widget->ownerContainer();
    if (!owner || owner->activeWidget() != widget) {
      return false;
    }
  }
  ensureAnimationClipController();
  if (!m_anim_clip_controller->document().isOpen()) {
    return false;
  }
  const LiveAnimTargets live = resolveLiveTargets();
  const bool alt_or_gui =
      (event.key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI)) != 0;
  const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0 && !alt_or_gui;
  const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;

  if (ctrl && event.key.key == SDLK_Z) {
    const bool ok =
        shift ? m_anim_clip_controller->redo(live.player, live.tree, live.preview)
              : m_anim_clip_controller->undo(live.player, live.tree, live.preview);
    if (ok) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
    return true;
  }
  if (ctrl && event.key.key == SDLK_Y) {
    if (m_anim_clip_controller->redo(live.player, live.tree, live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
    return true;
  }
  if (ctrl && event.key.key == SDLK_S) {
    if (FileSystem* fs = g_runtime_global_context.m_file_system.get()) {
      m_anim_clip_controller->save(*fs);
    }
    syncAnimationWindowEditorPanel(true);
    return true;
  }
  if (!ctrl && !alt_or_gui &&
      (event.key.key == SDLK_DELETE || event.key.key == SDLK_BACKSPACE)) {
    if (m_anim_clip_controller->deleteSelected(live.player, live.tree,
                                               live.preview)) {
      notifyViewportAfterAnimationClipEdit();
    }
    syncAnimationWindowEditorPanel(true);
    return true;
  }
  if (!ctrl && !alt_or_gui && event.key.key == SDLK_ESCAPE &&
      m_anim_clip_controller->isDraggingKey()) {
    m_anim_clip_controller->cancelKeyDrag(live.player, live.tree, live.preview);
    notifyViewportAfterAnimationClipEdit();
    syncAnimationWindowEditorPanel(true);
    return true;
  }
  return false;
}

}  // namespace Blunder
