// Generated from the Window .slint files. One-way C++ getters into the
// interpreter instance. Do not edit by hand.

template<typename T>
std::uint64_t hashModel_string(const std::shared_ptr<slint::Model<T>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixString(hash, *row);
    }
  }
  return hash;
}

template<typename T>
slint::interpreter::Value modelToValue_string(const std::shared_ptr<slint::Model<T>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(*row));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_AnimationClipPickerRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.display_name);
  mixString(hash, row.guid);
  mixString(hash, row.stem);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_AnimationClipPickerRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_AnimationClipPickerRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_AnimationClipPickerRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("display-name", slint::interpreter::Value(row.display_name));
  value.set_field("guid", slint::interpreter::Value(row.guid));
  value.set_field("stem", slint::interpreter::Value(row.stem));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_AnimationClipPickerRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_AnimationClipPickerRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_AnimationClipRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.entry_index)));
  mixString(hash, row.clip_name);
  mixString(hash, row.clip_guid);
  mixString(hash, row.clip_display);
  mixHash(hash, row.clip_invalid ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_AnimationClipRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_AnimationClipRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_AnimationClipRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("entry-index", slint::interpreter::Value(row.entry_index));
  value.set_field("clip-name", slint::interpreter::Value(row.clip_name));
  value.set_field("clip-guid", slint::interpreter::Value(row.clip_guid));
  value.set_field("clip-display", slint::interpreter::Value(row.clip_display));
  value.set_field("clip-invalid", slint::interpreter::Value(row.clip_invalid));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_AnimationClipRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_AnimationClipRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_AnimationTreeCanvasEdgeRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(row.edge_index));
  mixString(hash, row.label);
  mixString(hash, row.fade_badge);
  mixHash(hash, row.is_transition ? 1u : 0u);
  mixHash(hash, row.selected ? 1u : 0u);
  mixHash(hash, row.deletable ? 1u : 0u);
  mixHash(hash, row.live_crossfade ? 1u : 0u);
  mixFloat(hash, row.live_crossfade_progress);
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  mixFloat(hash, row.mid_x);
  mixFloat(hash, row.mid_y);
  mixString(hash, row.commands);
  mixString(hash, row.arrow_commands);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_AnimationTreeCanvasEdgeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_AnimationTreeCanvasEdgeRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_AnimationTreeCanvasEdgeRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("edge-index", slint::interpreter::Value(static_cast<double>(row.edge_index)));
  value.set_field("label", slint::interpreter::Value(row.label));
  value.set_field("fade-badge", slint::interpreter::Value(row.fade_badge));
  value.set_field("is-transition", slint::interpreter::Value(row.is_transition));
  value.set_field("selected", slint::interpreter::Value(row.selected));
  value.set_field("deletable", slint::interpreter::Value(row.deletable));
  value.set_field("live-crossfade", slint::interpreter::Value(row.live_crossfade));
  value.set_field("live-crossfade-progress", slint::interpreter::Value(static_cast<double>(row.live_crossfade_progress)));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  value.set_field("mid-x", slint::interpreter::Value(static_cast<double>(row.mid_x)));
  value.set_field("mid-y", slint::interpreter::Value(static_cast<double>(row.mid_y)));
  value.set_field("commands", slint::interpreter::Value(row.commands));
  value.set_field("arrow-commands", slint::interpreter::Value(row.arrow_commands));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_AnimationTreeCanvasEdgeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_AnimationTreeCanvasEdgeRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_AnimationTreeCanvasNodeRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.node_id);
  mixString(hash, row.title);
  mixString(hash, row.subtitle);
  mixString(hash, row.kind_badge);
  mixHash(hash, static_cast<std::uint64_t>(row.kind_int));
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  mixHash(hash, row.selected ? 1u : 0u);
  mixHash(hash, row.is_start ? 1u : 0u);
  mixHash(hash, row.can_drill_down ? 1u : 0u);
  mixHash(hash, row.deletable ? 1u : 0u);
  mixHash(hash, row.live_active ? 1u : 0u);
  mixHash(hash, row.live_pulse ? 1u : 0u);
  mixFloat(hash, row.live_progress);
  mixString(hash, row.live_badge);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_AnimationTreeCanvasNodeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_AnimationTreeCanvasNodeRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_AnimationTreeCanvasNodeRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("node-id", slint::interpreter::Value(row.node_id));
  value.set_field("title", slint::interpreter::Value(row.title));
  value.set_field("subtitle", slint::interpreter::Value(row.subtitle));
  value.set_field("kind-badge", slint::interpreter::Value(row.kind_badge));
  value.set_field("kind-int", slint::interpreter::Value(static_cast<double>(row.kind_int)));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  value.set_field("selected", slint::interpreter::Value(row.selected));
  value.set_field("is-start", slint::interpreter::Value(row.is_start));
  value.set_field("can-drill-down", slint::interpreter::Value(row.can_drill_down));
  value.set_field("deletable", slint::interpreter::Value(row.deletable));
  value.set_field("live-active", slint::interpreter::Value(row.live_active));
  value.set_field("live-pulse", slint::interpreter::Value(row.live_pulse));
  value.set_field("live-progress", slint::interpreter::Value(static_cast<double>(row.live_progress)));
  value.set_field("live-badge", slint::interpreter::Value(row.live_badge));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_AnimationTreeCanvasNodeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_AnimationTreeCanvasNodeRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_PreviewBehaviourPropRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.key);
  mixString(hash, row.kind);
  mixHash(hash, row.bool_value ? 1u : 0u);
  mixFloat(hash, row.number_value);
  mixString(hash, row.string_value);
  mixHash(hash, row.missing_type ? 1u : 0u);
  mixHash(hash, row.clip_name_invalid ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_PreviewBehaviourPropRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_PreviewBehaviourPropRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_PreviewBehaviourPropRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("key", slint::interpreter::Value(row.key));
  value.set_field("kind", slint::interpreter::Value(row.kind));
  value.set_field("bool-value", slint::interpreter::Value(row.bool_value));
  value.set_field("number-value", slint::interpreter::Value(static_cast<double>(row.number_value)));
  value.set_field("string-value", slint::interpreter::Value(row.string_value));
  value.set_field("missing-type", slint::interpreter::Value(row.missing_type));
  value.set_field("clip-name-invalid", slint::interpreter::Value(row.clip_name_invalid));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_PreviewBehaviourPropRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_PreviewBehaviourPropRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_AttachmentPreviewCardRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.entity_id)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.kind)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.index)));
  mixHash(hash, row.pinned ? 1u : 0u);
  mixString(hash, row.title);
  mixFloat(hash, row.card_x);
  mixFloat(hash, row.card_y);
  mixFloat(hash, row.pos_x);
  mixFloat(hash, row.pos_y);
  mixFloat(hash, row.pos_z);
  mixFloat(hash, row.rot_x);
  mixFloat(hash, row.rot_y);
  mixFloat(hash, row.rot_z);
  mixFloat(hash, row.scale_x);
  mixFloat(hash, row.scale_y);
  mixFloat(hash, row.scale_z);
  mixFloat(hash, row.camera_fov);
  mixFloat(hash, row.camera_near);
  mixFloat(hash, row.camera_far);
  mixHash(hash, row.camera_is_main ? 1u : 0u);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.light_type)));
  mixFloat(hash, row.light_color_r);
  mixFloat(hash, row.light_color_g);
  mixFloat(hash, row.light_color_b);
  mixFloat(hash, row.light_intensity);
  mixHash(hash, row.light_enabled ? 1u : 0u);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.light_contribution)));
  mixFloat(hash, row.light_range);
  mixFloat(hash, row.light_inner_cone);
  mixFloat(hash, row.light_outer_cone);
  mixFloat(hash, row.light_width);
  mixFloat(hash, row.light_height);
  mixString(hash, row.light_linking);
  mixHash(hash, row.fog_enabled ? 1u : 0u);
  mixHash(hash, row.fog_volumetric_enabled ? 1u : 0u);
  mixFloat(hash, row.fog_density);
  mixFloat(hash, row.fog_height_falloff);
  mixFloat(hash, row.fog_view_distance);
  mixFloat(hash, row.fog_albedo_r);
  mixFloat(hash, row.fog_albedo_g);
  mixFloat(hash, row.fog_albedo_b);
  mixFloat(hash, row.fog_g);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.collider_shape)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.collider_body)));
  mixFloat(hash, row.collider_layer);
  mixFloat(hash, row.collider_mask);
  mixFloat(hash, row.collider_box_x);
  mixFloat(hash, row.collider_box_y);
  mixFloat(hash, row.collider_box_z);
  mixFloat(hash, row.collider_sphere_radius);
  mixFloat(hash, row.collider_capsule_radius);
  mixFloat(hash, row.collider_capsule_height);
  mixFloat(hash, row.cct_radius);
  mixFloat(hash, row.cct_height);
  mixFloat(hash, row.cct_slope_limit);
  mixFloat(hash, row.cct_step_height);
  mixFloat(hash, row.cct_snap);
  mixFloat(hash, row.cct_skin);
  mixFloat(hash, row.cct_mask);
  mixString(hash, row.mesh_path);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.behaviour_id)));
  mixString(hash, row.behaviour_type);
  mixHash(hash, row.behaviour_missing ? 1u : 0u);
  mixHash(hash, hashModel_PreviewBehaviourPropRow(row.behaviour_props));
  mixString(hash, row.modifier_type);
  mixHash(hash, row.modifier_enabled ? 1u : 0u);
  mixHash(hash, row.modifier_missing ? 1u : 0u);
  mixString(hash, row.modifier_bone);
  mixFloat(hash, row.modifier_open_amount);
  mixHash(hash, row.modifier_attach_driven ? 1u : 0u);
  mixFloat(hash, row.modifier_target_x);
  mixFloat(hash, row.modifier_target_y);
  mixFloat(hash, row.modifier_target_z);
  mixString(hash, row.modifier_child_name);
  mixHash(hash, row.tree_canvas_enabled ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_AttachmentPreviewCardRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_AttachmentPreviewCardRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_AttachmentPreviewCardRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("entity-id", slint::interpreter::Value(row.entity_id));
  value.set_field("kind", slint::interpreter::Value(row.kind));
  value.set_field("index", slint::interpreter::Value(row.index));
  value.set_field("pinned", slint::interpreter::Value(row.pinned));
  value.set_field("title", slint::interpreter::Value(row.title));
  value.set_field("card-x", slint::interpreter::Value(static_cast<double>(row.card_x)));
  value.set_field("card-y", slint::interpreter::Value(static_cast<double>(row.card_y)));
  value.set_field("pos-x", slint::interpreter::Value(static_cast<double>(row.pos_x)));
  value.set_field("pos-y", slint::interpreter::Value(static_cast<double>(row.pos_y)));
  value.set_field("pos-z", slint::interpreter::Value(static_cast<double>(row.pos_z)));
  value.set_field("rot-x", slint::interpreter::Value(static_cast<double>(row.rot_x)));
  value.set_field("rot-y", slint::interpreter::Value(static_cast<double>(row.rot_y)));
  value.set_field("rot-z", slint::interpreter::Value(static_cast<double>(row.rot_z)));
  value.set_field("scale-x", slint::interpreter::Value(static_cast<double>(row.scale_x)));
  value.set_field("scale-y", slint::interpreter::Value(static_cast<double>(row.scale_y)));
  value.set_field("scale-z", slint::interpreter::Value(static_cast<double>(row.scale_z)));
  value.set_field("camera-fov", slint::interpreter::Value(static_cast<double>(row.camera_fov)));
  value.set_field("camera-near", slint::interpreter::Value(static_cast<double>(row.camera_near)));
  value.set_field("camera-far", slint::interpreter::Value(static_cast<double>(row.camera_far)));
  value.set_field("camera-is-main", slint::interpreter::Value(row.camera_is_main));
  value.set_field("light-type", slint::interpreter::Value(row.light_type));
  value.set_field("light-color-r", slint::interpreter::Value(static_cast<double>(row.light_color_r)));
  value.set_field("light-color-g", slint::interpreter::Value(static_cast<double>(row.light_color_g)));
  value.set_field("light-color-b", slint::interpreter::Value(static_cast<double>(row.light_color_b)));
  value.set_field("light-intensity", slint::interpreter::Value(static_cast<double>(row.light_intensity)));
  value.set_field("light-enabled", slint::interpreter::Value(row.light_enabled));
  value.set_field("light-contribution", slint::interpreter::Value(row.light_contribution));
  value.set_field("light-range", slint::interpreter::Value(static_cast<double>(row.light_range)));
  value.set_field("light-inner-cone", slint::interpreter::Value(static_cast<double>(row.light_inner_cone)));
  value.set_field("light-outer-cone", slint::interpreter::Value(static_cast<double>(row.light_outer_cone)));
  value.set_field("light-width", slint::interpreter::Value(static_cast<double>(row.light_width)));
  value.set_field("light-height", slint::interpreter::Value(static_cast<double>(row.light_height)));
  value.set_field("light-linking", slint::interpreter::Value(row.light_linking));
  value.set_field("fog-enabled", slint::interpreter::Value(row.fog_enabled));
  value.set_field("fog-volumetric-enabled", slint::interpreter::Value(row.fog_volumetric_enabled));
  value.set_field("fog-density", slint::interpreter::Value(static_cast<double>(row.fog_density)));
  value.set_field("fog-height-falloff", slint::interpreter::Value(static_cast<double>(row.fog_height_falloff)));
  value.set_field("fog-view-distance", slint::interpreter::Value(static_cast<double>(row.fog_view_distance)));
  value.set_field("fog-albedo-r", slint::interpreter::Value(static_cast<double>(row.fog_albedo_r)));
  value.set_field("fog-albedo-g", slint::interpreter::Value(static_cast<double>(row.fog_albedo_g)));
  value.set_field("fog-albedo-b", slint::interpreter::Value(static_cast<double>(row.fog_albedo_b)));
  value.set_field("fog-g", slint::interpreter::Value(static_cast<double>(row.fog_g)));
  value.set_field("collider-shape", slint::interpreter::Value(row.collider_shape));
  value.set_field("collider-body", slint::interpreter::Value(row.collider_body));
  value.set_field("collider-layer", slint::interpreter::Value(static_cast<double>(row.collider_layer)));
  value.set_field("collider-mask", slint::interpreter::Value(static_cast<double>(row.collider_mask)));
  value.set_field("collider-box-x", slint::interpreter::Value(static_cast<double>(row.collider_box_x)));
  value.set_field("collider-box-y", slint::interpreter::Value(static_cast<double>(row.collider_box_y)));
  value.set_field("collider-box-z", slint::interpreter::Value(static_cast<double>(row.collider_box_z)));
  value.set_field("collider-sphere-radius", slint::interpreter::Value(static_cast<double>(row.collider_sphere_radius)));
  value.set_field("collider-capsule-radius", slint::interpreter::Value(static_cast<double>(row.collider_capsule_radius)));
  value.set_field("collider-capsule-height", slint::interpreter::Value(static_cast<double>(row.collider_capsule_height)));
  value.set_field("cct-radius", slint::interpreter::Value(static_cast<double>(row.cct_radius)));
  value.set_field("cct-height", slint::interpreter::Value(static_cast<double>(row.cct_height)));
  value.set_field("cct-slope-limit", slint::interpreter::Value(static_cast<double>(row.cct_slope_limit)));
  value.set_field("cct-step-height", slint::interpreter::Value(static_cast<double>(row.cct_step_height)));
  value.set_field("cct-snap", slint::interpreter::Value(static_cast<double>(row.cct_snap)));
  value.set_field("cct-skin", slint::interpreter::Value(static_cast<double>(row.cct_skin)));
  value.set_field("cct-mask", slint::interpreter::Value(static_cast<double>(row.cct_mask)));
  value.set_field("mesh-path", slint::interpreter::Value(row.mesh_path));
  value.set_field("behaviour-id", slint::interpreter::Value(row.behaviour_id));
  value.set_field("behaviour-type", slint::interpreter::Value(row.behaviour_type));
  value.set_field("behaviour-missing", slint::interpreter::Value(row.behaviour_missing));
  value.set_field("behaviour-props", modelToValue_PreviewBehaviourPropRow(row.behaviour_props));
  value.set_field("modifier-type", slint::interpreter::Value(row.modifier_type));
  value.set_field("modifier-enabled", slint::interpreter::Value(row.modifier_enabled));
  value.set_field("modifier-missing", slint::interpreter::Value(row.modifier_missing));
  value.set_field("modifier-bone", slint::interpreter::Value(row.modifier_bone));
  value.set_field("modifier-open-amount", slint::interpreter::Value(static_cast<double>(row.modifier_open_amount)));
  value.set_field("modifier-attach-driven", slint::interpreter::Value(row.modifier_attach_driven));
  value.set_field("modifier-target-x", slint::interpreter::Value(static_cast<double>(row.modifier_target_x)));
  value.set_field("modifier-target-y", slint::interpreter::Value(static_cast<double>(row.modifier_target_y)));
  value.set_field("modifier-target-z", slint::interpreter::Value(static_cast<double>(row.modifier_target_z)));
  value.set_field("modifier-child-name", slint::interpreter::Value(row.modifier_child_name));
  value.set_field("tree-canvas-enabled", slint::interpreter::Value(row.tree_canvas_enabled));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_AttachmentPreviewCardRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_AttachmentPreviewCardRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_BehaviourPropRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.key);
  mixString(hash, row.kind);
  mixHash(hash, row.bool_value ? 1u : 0u);
  mixFloat(hash, row.number_value);
  mixString(hash, row.string_value);
  mixHash(hash, row.missing_type ? 1u : 0u);
  mixHash(hash, row.clip_name_invalid ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_BehaviourPropRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_BehaviourPropRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_BehaviourPropRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("key", slint::interpreter::Value(row.key));
  value.set_field("kind", slint::interpreter::Value(row.kind));
  value.set_field("bool-value", slint::interpreter::Value(row.bool_value));
  value.set_field("number-value", slint::interpreter::Value(static_cast<double>(row.number_value)));
  value.set_field("string-value", slint::interpreter::Value(row.string_value));
  value.set_field("missing-type", slint::interpreter::Value(row.missing_type));
  value.set_field("clip-name-invalid", slint::interpreter::Value(row.clip_name_invalid));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_BehaviourPropRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_BehaviourPropRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_BehaviourRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.behaviour_id)));
  mixString(hash, row.type_name);
  mixHash(hash, row.missing ? 1u : 0u);
  mixHash(hash, hashModel_BehaviourPropRow(row.props));
  return hash;
}

template<typename Row>
std::uint64_t hashModel_BehaviourRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_BehaviourRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_BehaviourRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("behaviour-id", slint::interpreter::Value(row.behaviour_id));
  value.set_field("type-name", slint::interpreter::Value(row.type_name));
  value.set_field("missing", slint::interpreter::Value(row.missing));
  value.set_field("props", modelToValue_BehaviourPropRow(row.props));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_BehaviourRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_BehaviourRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_BrowserGridRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.path);
  mixString(hash, row.name);
  mixHash(hash, hashImage(row.thumb));
  mixHash(hash, row.is_dir ? 1u : 0u);
  mixHash(hash, row.is_scene ? 1u : 0u);
  mixHash(hash, row.selected ? 1u : 0u);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.type_kind)));
  mixString(hash, row.type_label);
  mixString(hash, row.size_text);
  mixString(hash, row.date_text);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_BrowserGridRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_BrowserGridRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_BrowserGridRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("path", slint::interpreter::Value(row.path));
  value.set_field("name", slint::interpreter::Value(row.name));
  value.set_field("thumb", slint::interpreter::Value(row.thumb));
  value.set_field("is-dir", slint::interpreter::Value(row.is_dir));
  value.set_field("is-scene", slint::interpreter::Value(row.is_scene));
  value.set_field("selected", slint::interpreter::Value(row.selected));
  value.set_field("type-kind", slint::interpreter::Value(row.type_kind));
  value.set_field("type-label", slint::interpreter::Value(row.type_label));
  value.set_field("size-text", slint::interpreter::Value(row.size_text));
  value.set_field("date-text", slint::interpreter::Value(row.date_text));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_BrowserGridRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_BrowserGridRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_BrowserPathSegment(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.path);
  mixString(hash, row.name);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_BrowserPathSegment(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_BrowserPathSegment(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_BrowserPathSegment(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("path", slint::interpreter::Value(row.path));
  value.set_field("name", slint::interpreter::Value(row.name));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_BrowserPathSegment(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_BrowserPathSegment(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_BrowserTreeRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.path);
  mixString(hash, row.name);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.depth)));
  mixHash(hash, row.is_dir ? 1u : 0u);
  mixHash(hash, row.expanded ? 1u : 0u);
  mixHash(hash, row.has_children ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_BrowserTreeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_BrowserTreeRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_BrowserTreeRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("path", slint::interpreter::Value(row.path));
  value.set_field("name", slint::interpreter::Value(row.name));
  value.set_field("depth", slint::interpreter::Value(row.depth));
  value.set_field("is-dir", slint::interpreter::Value(row.is_dir));
  value.set_field("expanded", slint::interpreter::Value(row.expanded));
  value.set_field("has-children", slint::interpreter::Value(row.has_children));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_BrowserTreeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_BrowserTreeRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_ClipAnatomyKey(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixFloat(hash, row.time);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_ClipAnatomyKey(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_ClipAnatomyKey(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_ClipAnatomyKey(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("time", slint::interpreter::Value(static_cast<double>(row.time)));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_ClipAnatomyKey(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_ClipAnatomyKey(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_ClipAnatomyRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, row.is_group ? 1u : 0u);
  mixString(hash, row.bone);
  mixString(hash, row.label);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.channel)));
  mixHash(hash, row.collapsed ? 1u : 0u);
  mixHash(hash, hashModel_ClipAnatomyKey(row.keys));
  return hash;
}

template<typename Row>
std::uint64_t hashModel_ClipAnatomyRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_ClipAnatomyRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_ClipAnatomyRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("is-group", slint::interpreter::Value(row.is_group));
  value.set_field("bone", slint::interpreter::Value(row.bone));
  value.set_field("label", slint::interpreter::Value(row.label));
  value.set_field("channel", slint::interpreter::Value(row.channel));
  value.set_field("collapsed", slint::interpreter::Value(row.collapsed));
  value.set_field("keys", modelToValue_ClipAnatomyKey(row.keys));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_ClipAnatomyRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_ClipAnatomyRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_ConsoleRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.time);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.origin)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.severity)));
  mixString(hash, row.text);
  mixString(hash, row.stack);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.count)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.ring_index)));
  return hash;
}

template<typename Row>
std::uint64_t hashModel_ConsoleRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_ConsoleRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_ConsoleRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("time", slint::interpreter::Value(row.time));
  value.set_field("origin", slint::interpreter::Value(row.origin));
  value.set_field("severity", slint::interpreter::Value(row.severity));
  value.set_field("text", slint::interpreter::Value(row.text));
  value.set_field("stack", slint::interpreter::Value(row.stack));
  value.set_field("count", slint::interpreter::Value(row.count));
  value.set_field("ring-index", slint::interpreter::Value(row.ring_index));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_ConsoleRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_ConsoleRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockAutoHideDropPreview(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, row.visible ? 1u : 0u);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.edge)));
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockAutoHideDropPreview(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockAutoHideDropPreview(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockAutoHideDropPreview(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("visible", slint::interpreter::Value(row.visible));
  value.set_field("edge", slint::interpreter::Value(row.edge));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockAutoHideDropPreview(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockAutoHideDropPreview(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockAutoHideOverlay(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.widget_id)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.edge)));
  mixString(hash, row.title);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.panel_kind)));
  mixFloat(hash, row.frame_x);
  mixFloat(hash, row.frame_y);
  mixFloat(hash, row.frame_width);
  mixFloat(hash, row.frame_height);
  mixFloat(hash, row.title_x);
  mixFloat(hash, row.title_y);
  mixFloat(hash, row.title_width);
  mixFloat(hash, row.title_height);
  mixFloat(hash, row.content_x);
  mixFloat(hash, row.content_y);
  mixFloat(hash, row.content_width);
  mixFloat(hash, row.content_height);
  mixFloat(hash, row.resize_x);
  mixFloat(hash, row.resize_y);
  mixFloat(hash, row.resize_width);
  mixFloat(hash, row.resize_height);
  mixHash(hash, row.show_close ? 1u : 0u);
  mixHash(hash, row.show_minimize ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockAutoHideOverlay(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockAutoHideOverlay(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockAutoHideOverlay(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("widget-id", slint::interpreter::Value(row.widget_id));
  value.set_field("edge", slint::interpreter::Value(row.edge));
  value.set_field("title", slint::interpreter::Value(row.title));
  value.set_field("panel-kind", slint::interpreter::Value(row.panel_kind));
  value.set_field("frame-x", slint::interpreter::Value(static_cast<double>(row.frame_x)));
  value.set_field("frame-y", slint::interpreter::Value(static_cast<double>(row.frame_y)));
  value.set_field("frame-width", slint::interpreter::Value(static_cast<double>(row.frame_width)));
  value.set_field("frame-height", slint::interpreter::Value(static_cast<double>(row.frame_height)));
  value.set_field("title-x", slint::interpreter::Value(static_cast<double>(row.title_x)));
  value.set_field("title-y", slint::interpreter::Value(static_cast<double>(row.title_y)));
  value.set_field("title-width", slint::interpreter::Value(static_cast<double>(row.title_width)));
  value.set_field("title-height", slint::interpreter::Value(static_cast<double>(row.title_height)));
  value.set_field("content-x", slint::interpreter::Value(static_cast<double>(row.content_x)));
  value.set_field("content-y", slint::interpreter::Value(static_cast<double>(row.content_y)));
  value.set_field("content-width", slint::interpreter::Value(static_cast<double>(row.content_width)));
  value.set_field("content-height", slint::interpreter::Value(static_cast<double>(row.content_height)));
  value.set_field("resize-x", slint::interpreter::Value(static_cast<double>(row.resize_x)));
  value.set_field("resize-y", slint::interpreter::Value(static_cast<double>(row.resize_y)));
  value.set_field("resize-width", slint::interpreter::Value(static_cast<double>(row.resize_width)));
  value.set_field("resize-height", slint::interpreter::Value(static_cast<double>(row.resize_height)));
  value.set_field("show-close", slint::interpreter::Value(row.show_close));
  value.set_field("show-minimize", slint::interpreter::Value(row.show_minimize));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockAutoHideOverlay(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockAutoHideOverlay(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockAutoHideTab(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.widget_id)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.edge)));
  mixString(hash, row.title);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.panel_kind)));
  mixHash(hash, row.expanded ? 1u : 0u);
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockAutoHideTab(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockAutoHideTab(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockAutoHideTab(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("widget-id", slint::interpreter::Value(row.widget_id));
  value.set_field("edge", slint::interpreter::Value(row.edge));
  value.set_field("title", slint::interpreter::Value(row.title));
  value.set_field("panel-kind", slint::interpreter::Value(row.panel_kind));
  value.set_field("expanded", slint::interpreter::Value(row.expanded));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockAutoHideTab(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockAutoHideTab(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockDragPreview(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, row.visible ? 1u : 0u);
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  mixString(hash, row.title);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockDragPreview(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockDragPreview(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockDragPreview(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("visible", slint::interpreter::Value(row.visible));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  value.set_field("title", slint::interpreter::Value(row.title));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockDragPreview(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockDragPreview(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockFloating(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.node_id)));
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  mixFloat(hash, row.chrome_height);
  mixFloat(hash, row.grip_size);
  mixString(hash, row.title);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockFloating(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockFloating(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockFloating(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("node-id", slint::interpreter::Value(row.node_id));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  value.set_field("chrome-height", slint::interpreter::Value(static_cast<double>(row.chrome_height)));
  value.set_field("grip-size", slint::interpreter::Value(static_cast<double>(row.grip_size)));
  value.set_field("title", slint::interpreter::Value(row.title));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockFloating(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockFloating(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockGuide(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.slot)));
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  mixHash(hash, row.highlighted ? 1u : 0u);
  mixHash(hash, row.faint ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockGuide(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockGuide(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockGuide(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("slot", slint::interpreter::Value(row.slot));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  value.set_field("highlighted", slint::interpreter::Value(row.highlighted));
  value.set_field("faint", slint::interpreter::Value(row.faint));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockGuide(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockGuide(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockHostGuide(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.slot)));
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  mixHash(hash, row.highlighted ? 1u : 0u);
  mixHash(hash, row.faint ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockHostGuide(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockHostGuide(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockHostGuide(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("slot", slint::interpreter::Value(row.slot));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  value.set_field("highlighted", slint::interpreter::Value(row.highlighted));
  value.set_field("faint", slint::interpreter::Value(row.faint));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockHostGuide(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockHostGuide(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockPreview(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, row.visible ? 1u : 0u);
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockPreview(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockPreview(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockPreview(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("visible", slint::interpreter::Value(row.visible));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockPreview(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockPreview(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockSplitterHandle(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.node_id)));
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  mixHash(hash, row.vertical ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockSplitterHandle(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockSplitterHandle(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockSplitterHandle(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("node-id", slint::interpreter::Value(row.node_id));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  value.set_field("vertical", slint::interpreter::Value(row.vertical));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockSplitterHandle(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockSplitterHandle(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockTab(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.widget_id)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.container_id)));
  mixString(hash, row.title);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.panel_kind)));
  mixHash(hash, row.active ? 1u : 0u);
  mixHash(hash, row.show_pin ? 1u : 0u);
  mixFloat(hash, row.x);
  mixFloat(hash, row.y);
  mixFloat(hash, row.width);
  mixFloat(hash, row.height);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockTab(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockTab(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockTab(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("widget-id", slint::interpreter::Value(row.widget_id));
  value.set_field("container-id", slint::interpreter::Value(row.container_id));
  value.set_field("title", slint::interpreter::Value(row.title));
  value.set_field("panel-kind", slint::interpreter::Value(row.panel_kind));
  value.set_field("active", slint::interpreter::Value(row.active));
  value.set_field("show-pin", slint::interpreter::Value(row.show_pin));
  value.set_field("x", slint::interpreter::Value(static_cast<double>(row.x)));
  value.set_field("y", slint::interpreter::Value(static_cast<double>(row.y)));
  value.set_field("width", slint::interpreter::Value(static_cast<double>(row.width)));
  value.set_field("height", slint::interpreter::Value(static_cast<double>(row.height)));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockTab(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockTab(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_DockTile(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.node_id)));
  mixFloat(hash, row.tab_x);
  mixFloat(hash, row.tab_y);
  mixFloat(hash, row.tab_width);
  mixFloat(hash, row.tab_height);
  mixFloat(hash, row.content_x);
  mixFloat(hash, row.content_y);
  mixFloat(hash, row.content_width);
  mixFloat(hash, row.content_height);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.active_widget_id)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.active_panel_kind)));
  mixHash(hash, row.floating ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_DockTile(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_DockTile(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_DockTile(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("node-id", slint::interpreter::Value(row.node_id));
  value.set_field("tab-x", slint::interpreter::Value(static_cast<double>(row.tab_x)));
  value.set_field("tab-y", slint::interpreter::Value(static_cast<double>(row.tab_y)));
  value.set_field("tab-width", slint::interpreter::Value(static_cast<double>(row.tab_width)));
  value.set_field("tab-height", slint::interpreter::Value(static_cast<double>(row.tab_height)));
  value.set_field("content-x", slint::interpreter::Value(static_cast<double>(row.content_x)));
  value.set_field("content-y", slint::interpreter::Value(static_cast<double>(row.content_y)));
  value.set_field("content-width", slint::interpreter::Value(static_cast<double>(row.content_width)));
  value.set_field("content-height", slint::interpreter::Value(static_cast<double>(row.content_height)));
  value.set_field("active-widget-id", slint::interpreter::Value(row.active_widget_id));
  value.set_field("active-panel-kind", slint::interpreter::Value(row.active_panel_kind));
  value.set_field("floating", slint::interpreter::Value(row.floating));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_DockTile(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_DockTile(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_FrameTimingPassRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.name);
  mixString(hash, row.ms_text);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_FrameTimingPassRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_FrameTimingPassRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_FrameTimingPassRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("name", slint::interpreter::Value(row.name));
  value.set_field("ms-text", slint::interpreter::Value(row.ms_text));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_FrameTimingPassRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_FrameTimingPassRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_HierarchyRowIcon(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.kind)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.index)));
  return hash;
}

template<typename Row>
std::uint64_t hashModel_HierarchyRowIcon(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_HierarchyRowIcon(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_HierarchyRowIcon(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("kind", slint::interpreter::Value(row.kind));
  value.set_field("index", slint::interpreter::Value(row.index));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_HierarchyRowIcon(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_HierarchyRowIcon(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_HierarchyTreeRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.entity_id)));
  mixString(hash, row.name);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.depth)));
  mixHash(hash, row.expanded ? 1u : 0u);
  mixHash(hash, row.has_children ? 1u : 0u);
  mixHash(hash, row.selected ? 1u : 0u);
  mixHash(hash, row.is_last_sibling ? 1u : 0u);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.ancestor_cont_mask)));
  mixHash(hash, row.object_active ? 1u : 0u);
  mixHash(hash, row.active_in_hierarchy ? 1u : 0u);
  mixHash(hash, hashModel_HierarchyRowIcon(row.icons));
  return hash;
}

template<typename Row>
std::uint64_t hashModel_HierarchyTreeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_HierarchyTreeRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_HierarchyTreeRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("entity-id", slint::interpreter::Value(row.entity_id));
  value.set_field("name", slint::interpreter::Value(row.name));
  value.set_field("depth", slint::interpreter::Value(row.depth));
  value.set_field("expanded", slint::interpreter::Value(row.expanded));
  value.set_field("has-children", slint::interpreter::Value(row.has_children));
  value.set_field("selected", slint::interpreter::Value(row.selected));
  value.set_field("is-last-sibling", slint::interpreter::Value(row.is_last_sibling));
  value.set_field("ancestor-cont-mask", slint::interpreter::Value(row.ancestor_cont_mask));
  value.set_field("object-active", slint::interpreter::Value(row.object_active));
  value.set_field("active-in-hierarchy", slint::interpreter::Value(row.active_in_hierarchy));
  value.set_field("icons", modelToValue_HierarchyRowIcon(row.icons));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_HierarchyTreeRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_HierarchyTreeRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_HistoryRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.label);
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.index)));
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.stack)));
  mixHash(hash, row.is_applied ? 1u : 0u);
  mixHash(hash, row.is_current ? 1u : 0u);
  mixHash(hash, row.is_group ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_HistoryRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_HistoryRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_HistoryRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("label", slint::interpreter::Value(row.label));
  value.set_field("index", slint::interpreter::Value(row.index));
  value.set_field("stack", slint::interpreter::Value(row.stack));
  value.set_field("is-applied", slint::interpreter::Value(row.is_applied));
  value.set_field("is-current", slint::interpreter::Value(row.is_current));
  value.set_field("is-group", slint::interpreter::Value(row.is_group));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_HistoryRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_HistoryRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_PiercingMenuRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.entity_id)));
  mixString(hash, row.name);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_PiercingMenuRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_PiercingMenuRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_PiercingMenuRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("entity-id", slint::interpreter::Value(row.entity_id));
  value.set_field("name", slint::interpreter::Value(row.name));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_PiercingMenuRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_PiercingMenuRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_ProfilerFrameBar(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixFloat(hash, row.cpu_t);
  mixFloat(hash, row.gpu_t);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_ProfilerFrameBar(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_ProfilerFrameBar(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_ProfilerFrameBar(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("cpu-t", slint::interpreter::Value(static_cast<double>(row.cpu_t)));
  value.set_field("gpu-t", slint::interpreter::Value(static_cast<double>(row.gpu_t)));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_ProfilerFrameBar(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_ProfilerFrameBar(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_ProfilerLaneRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.name);
  mixString(hash, row.ms_text);
  mixHash(hash, row.is_gpu ? 1u : 0u);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_ProfilerLaneRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_ProfilerLaneRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_ProfilerLaneRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("name", slint::interpreter::Value(row.name));
  value.set_field("ms-text", slint::interpreter::Value(row.ms_text));
  value.set_field("is-gpu", slint::interpreter::Value(row.is_gpu));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_ProfilerLaneRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_ProfilerLaneRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_ProjectRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixString(hash, row.name);
  mixString(hash, row.path);
  mixHash(hash, row.missing ? 1u : 0u);
  mixString(hash, row.last_opened);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_ProjectRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_ProjectRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_ProjectRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("name", slint::interpreter::Value(row.name));
  value.set_field("path", slint::interpreter::Value(row.path));
  value.set_field("missing", slint::interpreter::Value(row.missing));
  value.set_field("last-opened", slint::interpreter::Value(row.last_opened));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_ProjectRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_ProjectRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

template<typename Row>
std::uint64_t hash_SkeletonModifierRow(const Row& row) {
  std::uint64_t hash = 14695981039346656037ull;
  mixHash(hash, static_cast<std::uint64_t>(static_cast<std::int64_t>(row.modifier_index)));
  mixString(hash, row.type_name);
  mixHash(hash, row.enabled ? 1u : 0u);
  mixHash(hash, row.missing ? 1u : 0u);
  mixString(hash, row.bone_name);
  mixFloat(hash, row.open_amount);
  mixHash(hash, row.attach_driven ? 1u : 0u);
  mixFloat(hash, row.target_x);
  mixFloat(hash, row.target_y);
  mixFloat(hash, row.target_z);
  mixString(hash, row.child_entity_name);
  mixString(hash, row.end_bone_name);
  mixFloat(hash, row.stiffness);
  mixFloat(hash, row.drag);
  mixFloat(hash, row.gravity_x);
  mixFloat(hash, row.gravity_y);
  mixFloat(hash, row.gravity_z);
  mixFloat(hash, row.end_bone_length);
  return hash;
}

template<typename Row>
std::uint64_t hashModel_SkeletonModifierRow(const std::shared_ptr<slint::Model<Row>>& model) {
  std::uint64_t hash = 14695981039346656037ull;
  if (!model) {
    return hash;
  }
  mixHash(hash, model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    if (const auto row = model->row_data(i)) {
      mixHash(hash, hash_SkeletonModifierRow(*row));
    }
  }
  return hash;
}

template<typename Row>
slint::interpreter::Struct struct_SkeletonModifierRow(const Row& row) {
  slint::interpreter::Struct value;
  value.set_field("modifier-index", slint::interpreter::Value(row.modifier_index));
  value.set_field("type-name", slint::interpreter::Value(row.type_name));
  value.set_field("enabled", slint::interpreter::Value(row.enabled));
  value.set_field("missing", slint::interpreter::Value(row.missing));
  value.set_field("bone-name", slint::interpreter::Value(row.bone_name));
  value.set_field("open-amount", slint::interpreter::Value(static_cast<double>(row.open_amount)));
  value.set_field("attach-driven", slint::interpreter::Value(row.attach_driven));
  value.set_field("target-x", slint::interpreter::Value(static_cast<double>(row.target_x)));
  value.set_field("target-y", slint::interpreter::Value(static_cast<double>(row.target_y)));
  value.set_field("target-z", slint::interpreter::Value(static_cast<double>(row.target_z)));
  value.set_field("child-entity-name", slint::interpreter::Value(row.child_entity_name));
  value.set_field("end-bone-name", slint::interpreter::Value(row.end_bone_name));
  value.set_field("stiffness", slint::interpreter::Value(static_cast<double>(row.stiffness)));
  value.set_field("drag", slint::interpreter::Value(static_cast<double>(row.drag)));
  value.set_field("gravity-x", slint::interpreter::Value(static_cast<double>(row.gravity_x)));
  value.set_field("gravity-y", slint::interpreter::Value(static_cast<double>(row.gravity_y)));
  value.set_field("gravity-z", slint::interpreter::Value(static_cast<double>(row.gravity_z)));
  value.set_field("end-bone-length", slint::interpreter::Value(static_cast<double>(row.end_bone_length)));
  return value;
}

template<typename Row>
slint::interpreter::Value modelToValue_SkeletonModifierRow(const std::shared_ptr<slint::Model<Row>>& model) {
  auto rows = std::make_shared<slint::VectorModel<slint::interpreter::Value>>();
  if (model) {
    for (std::size_t i = 0; i < model->row_count(); ++i) {
      if (const auto row = model->row_data(i)) {
        rows->push_back(slint::interpreter::Value(struct_SkeletonModifierRow(*row)));
      }
    }
  }
  return slint::interpreter::Value(std::static_pointer_cast<slint::Model<slint::interpreter::Value>>(rows));
}

bool push_MainEditorWindow(const MainEditorWindow& source,
    slint::interpreter::ComponentInstance& preview, PreviewBindCache& cache) {
  bool changed = false;
  changed |= cache.setString(preview, "window-title", source.get_window_title());
  changed |= cache.setString(preview, "app-bar-wordmark", source.get_app_bar_wordmark());
  changed |= cache.setImage(preview, "viewport-image", source.get_viewport_image());
  changed |= cache.setNumber(preview, "viewport-origin-x", static_cast<double>(source.get_viewport_origin_x()));
  changed |= cache.setNumber(preview, "viewport-origin-y", static_cast<double>(source.get_viewport_origin_y()));
  changed |= cache.setNumber(preview, "viewport-width", static_cast<double>(source.get_viewport_width()));
  changed |= cache.setNumber(preview, "viewport-height", static_cast<double>(source.get_viewport_height()));
  changed |= cache.setNumber(preview, "light-dir-x", static_cast<double>(source.get_light_dir_x()));
  changed |= cache.setNumber(preview, "light-dir-y", static_cast<double>(source.get_light_dir_y()));
  changed |= cache.setNumber(preview, "light-dir-z", static_cast<double>(source.get_light_dir_z()));
  changed |= cache.setNumber(preview, "light-color-r", static_cast<double>(source.get_light_color_r()));
  changed |= cache.setNumber(preview, "light-color-g", static_cast<double>(source.get_light_color_g()));
  changed |= cache.setNumber(preview, "light-color-b", static_cast<double>(source.get_light_color_b()));
  if (const auto model = source.get_hierarchy_tree_rows()) {
    const std::uint64_t hash = hashModel_HierarchyTreeRow(model);
    if (cache.modelStale("hierarchy-tree-rows", hash)) {
      changed |= cache.setModel(preview, "hierarchy-tree-rows", hash, modelToValue_HierarchyTreeRow(model));
    }
  }
  changed |= cache.setNumber(preview, "hierarchy-selected-entity-id", static_cast<double>(source.get_hierarchy_selected_entity_id()));
  changed |= cache.setString(preview, "hierarchy-scene-display-name", source.get_hierarchy_scene_display_name());
  changed |= cache.setNumber(preview, "hierarchy-origin-x", static_cast<double>(source.get_hierarchy_origin_x()));
  changed |= cache.setNumber(preview, "hierarchy-origin-y", static_cast<double>(source.get_hierarchy_origin_y()));
  changed |= cache.setNumber(preview, "hierarchy-width", static_cast<double>(source.get_hierarchy_width()));
  changed |= cache.setNumber(preview, "hierarchy-height", static_cast<double>(source.get_hierarchy_height()));
  changed |= cache.setNumber(preview, "hierarchy-tree-origin-y", static_cast<double>(source.get_hierarchy_tree_origin_y()));
  if (const auto model = source.get_attachment_preview_cards()) {
    const std::uint64_t hash = hashModel_AttachmentPreviewCardRow(model);
    if (cache.modelStale("attachment-preview-cards", hash)) {
      changed |= cache.setModel(preview, "attachment-preview-cards", hash, modelToValue_AttachmentPreviewCardRow(model));
    }
  }
  if (const auto model = source.get_browser_tree_rows()) {
    const std::uint64_t hash = hashModel_BrowserTreeRow(model);
    if (cache.modelStale("browser-tree-rows", hash)) {
      changed |= cache.setModel(preview, "browser-tree-rows", hash, modelToValue_BrowserTreeRow(model));
    }
  }
  if (const auto model = source.get_browser_grid_rows()) {
    const std::uint64_t hash = hashModel_BrowserGridRow(model);
    if (cache.modelStale("browser-grid-rows", hash)) {
      changed |= cache.setModel(preview, "browser-grid-rows", hash, modelToValue_BrowserGridRow(model));
    }
  }
  if (const auto model = source.get_browser_path_segments()) {
    const std::uint64_t hash = hashModel_BrowserPathSegment(model);
    if (cache.modelStale("browser-path-segments", hash)) {
      changed |= cache.setModel(preview, "browser-path-segments", hash, modelToValue_BrowserPathSegment(model));
    }
  }
  changed |= cache.setBool(preview, "browser-drag-active", source.get_browser_drag_active());
  changed |= cache.setString(preview, "browser-drag-source-path", source.get_browser_drag_source_path());
  changed |= cache.setString(preview, "browser-drop-highlight-path", source.get_browser_drop_highlight_path());
  changed |= cache.setBool(preview, "browser-viewport-drop-active", source.get_browser_viewport_drop_active());
  changed |= cache.setString(preview, "browser-status-text", source.get_browser_status_text());
  changed |= cache.setString(preview, "browser-selected-folder-path", source.get_browser_selected_folder_path());
  changed |= cache.setString(preview, "browser-selected-grid-path", source.get_browser_selected_grid_path());
  changed |= cache.setNumber(preview, "browser-origin-x", static_cast<double>(source.get_browser_origin_x()));
  changed |= cache.setNumber(preview, "browser-origin-y", static_cast<double>(source.get_browser_origin_y()));
  changed |= cache.setNumber(preview, "browser-width", static_cast<double>(source.get_browser_width()));
  changed |= cache.setNumber(preview, "browser-height", static_cast<double>(source.get_browser_height()));
  changed |= cache.setNumber(preview, "browser-tree-origin-y", static_cast<double>(source.get_browser_tree_origin_y()));
  changed |= cache.setNumber(preview, "browser-tree-panel-height", static_cast<double>(source.get_browser_tree_panel_height()));
  changed |= cache.setNumber(preview, "browser-tree-panel-width", static_cast<double>(source.get_browser_tree_panel_width()));
  changed |= cache.setNumber(preview, "browser-thumb-size", static_cast<double>(source.get_browser_thumb_size()));
  changed |= cache.setBool(preview, "browser-details-view", source.get_browser_details_view());
  changed |= cache.setNumber(preview, "browser-sort-column", static_cast<double>(source.get_browser_sort_column()));
  changed |= cache.setBool(preview, "browser-sort-ascending", source.get_browser_sort_ascending());
  if (const auto model = source.get_history_rows()) {
    const std::uint64_t hash = hashModel_HistoryRow(model);
    if (cache.modelStale("history-rows", hash)) {
      changed |= cache.setModel(preview, "history-rows", hash, modelToValue_HistoryRow(model));
    }
  }
  changed |= cache.setBool(preview, "history-filter-scene", source.get_history_filter_scene());
  changed |= cache.setBool(preview, "history-filter-global", source.get_history_filter_global());
  changed |= cache.setNumber(preview, "filesystem-history-subtab", static_cast<double>(source.get_filesystem_history_subtab()));
  if (const auto model = source.get_console_rows()) {
    const std::uint64_t hash = hashModel_ConsoleRow(model);
    if (cache.modelStale("console-rows", hash)) {
      changed |= cache.setModel(preview, "console-rows", hash, modelToValue_ConsoleRow(model));
    }
  }
  changed |= cache.setNumber(preview, "console-selected-index", static_cast<double>(source.get_console_selected_index()));
  changed |= cache.setString(preview, "console-detail-text", source.get_console_detail_text());
  changed |= cache.setString(preview, "console-detail-stack", source.get_console_detail_stack());
  changed |= cache.setBool(preview, "console-collapse", source.get_console_collapse());
  changed |= cache.setBool(preview, "console-clear-on-play", source.get_console_clear_on_play());
  changed |= cache.setBool(preview, "console-error-pause", source.get_console_error_pause());
  changed |= cache.setBool(preview, "console-filter-log", source.get_console_filter_log());
  changed |= cache.setBool(preview, "console-filter-warning", source.get_console_filter_warning());
  changed |= cache.setBool(preview, "console-filter-error", source.get_console_filter_error());
  changed |= cache.setNumber(preview, "console-count-log", static_cast<double>(source.get_console_count_log()));
  changed |= cache.setNumber(preview, "console-count-warning", static_cast<double>(source.get_console_count_warning()));
  changed |= cache.setNumber(preview, "console-count-error", static_cast<double>(source.get_console_count_error()));
  changed |= cache.setString(preview, "console-search-text", source.get_console_search_text());
  changed |= cache.setString(preview, "browser-inline-rename-path", source.get_browser_inline_rename_path());
  changed |= cache.setString(preview, "browser-inline-rename-buffer", source.get_browser_inline_rename_buffer());
  changed |= cache.setString(preview, "inspector-entity-name", source.get_inspector_entity_name());
  changed |= cache.setBool(preview, "inspector-has-selection", source.get_inspector_has_selection());
  changed |= cache.setBool(preview, "inspector-object-active", source.get_inspector_object_active());
  changed |= cache.setBool(preview, "inspector-object-active-mixed", source.get_inspector_object_active_mixed());
  changed |= cache.setNumber(preview, "inspector-pos-x", static_cast<double>(source.get_inspector_pos_x()));
  changed |= cache.setNumber(preview, "inspector-pos-y", static_cast<double>(source.get_inspector_pos_y()));
  changed |= cache.setNumber(preview, "inspector-pos-z", static_cast<double>(source.get_inspector_pos_z()));
  changed |= cache.setNumber(preview, "inspector-rot-x", static_cast<double>(source.get_inspector_rot_x()));
  changed |= cache.setNumber(preview, "inspector-rot-y", static_cast<double>(source.get_inspector_rot_y()));
  changed |= cache.setNumber(preview, "inspector-rot-z", static_cast<double>(source.get_inspector_rot_z()));
  changed |= cache.setNumber(preview, "inspector-scale-x", static_cast<double>(source.get_inspector_scale_x()));
  changed |= cache.setNumber(preview, "inspector-scale-y", static_cast<double>(source.get_inspector_scale_y()));
  changed |= cache.setNumber(preview, "inspector-scale-z", static_cast<double>(source.get_inspector_scale_z()));
  changed |= cache.setNumber(preview, "inspector-quat-x", static_cast<double>(source.get_inspector_quat_x()));
  changed |= cache.setNumber(preview, "inspector-quat-y", static_cast<double>(source.get_inspector_quat_y()));
  changed |= cache.setNumber(preview, "inspector-quat-z", static_cast<double>(source.get_inspector_quat_z()));
  changed |= cache.setNumber(preview, "inspector-quat-w", static_cast<double>(source.get_inspector_quat_w()));
  changed |= cache.setBool(preview, "inspector-pos-x-mixed", source.get_inspector_pos_x_mixed());
  changed |= cache.setBool(preview, "inspector-pos-y-mixed", source.get_inspector_pos_y_mixed());
  changed |= cache.setBool(preview, "inspector-pos-z-mixed", source.get_inspector_pos_z_mixed());
  changed |= cache.setBool(preview, "inspector-rot-x-mixed", source.get_inspector_rot_x_mixed());
  changed |= cache.setBool(preview, "inspector-rot-y-mixed", source.get_inspector_rot_y_mixed());
  changed |= cache.setBool(preview, "inspector-rot-z-mixed", source.get_inspector_rot_z_mixed());
  changed |= cache.setBool(preview, "inspector-scale-x-mixed", source.get_inspector_scale_x_mixed());
  changed |= cache.setBool(preview, "inspector-scale-y-mixed", source.get_inspector_scale_y_mixed());
  changed |= cache.setBool(preview, "inspector-scale-z-mixed", source.get_inspector_scale_z_mixed());
  changed |= cache.setBool(preview, "inspector-transform-expanded", source.get_inspector_transform_expanded());
  changed |= cache.setBool(preview, "inspector-rotation-edit-mode-euler", source.get_inspector_rotation_edit_mode_euler());
  changed |= cache.setBool(preview, "inspector-scale-link-enabled", source.get_inspector_scale_link_enabled());
  changed |= cache.setBool(preview, "inspector-multi-edit-visible", source.get_inspector_multi_edit_visible());
  changed |= cache.setBool(preview, "inspector-multi-edit-absolute", source.get_inspector_multi_edit_absolute());
  if (const auto model = source.get_inspector_behaviours()) {
    const std::uint64_t hash = hashModel_BehaviourRow(model);
    if (cache.modelStale("inspector-behaviours", hash)) {
      changed |= cache.setModel(preview, "inspector-behaviours", hash, modelToValue_BehaviourRow(model));
    }
  }
  if (const auto model = source.get_inspector_behaviour_type_choices()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("inspector-behaviour-type-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-behaviour-type-choices", hash, modelToValue_string(model));
    }
  }
  if (const auto model = source.get_inspector_behaviour_clip_name_choices()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("inspector-behaviour-clip-name-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-behaviour-clip-name-choices", hash, modelToValue_string(model));
    }
  }
  changed |= cache.setNumber(preview, "inspector-behaviour-clip-name-picker-id", static_cast<double>(source.get_inspector_behaviour_clip_name_picker_id()));
  changed |= cache.setString(preview, "inspector-behaviour-clip-name-picker-key", source.get_inspector_behaviour_clip_name_picker_key());
  changed |= cache.setBool(preview, "inspector-behaviours-expanded", source.get_inspector_behaviours_expanded());
  if (const auto model = source.get_inspector_skeleton_modifiers()) {
    const std::uint64_t hash = hashModel_SkeletonModifierRow(model);
    if (cache.modelStale("inspector-skeleton-modifiers", hash)) {
      changed |= cache.setModel(preview, "inspector-skeleton-modifiers", hash, modelToValue_SkeletonModifierRow(model));
    }
  }
  if (const auto model = source.get_inspector_skeleton_modifier_type_choices()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("inspector-skeleton-modifier-type-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-skeleton-modifier-type-choices", hash, modelToValue_string(model));
    }
  }
  changed |= cache.setBool(preview, "inspector-skeleton-modifiers-expanded", source.get_inspector_skeleton_modifiers_expanded());
  changed |= cache.setBool(preview, "inspector-has-camera", source.get_inspector_has_camera());
  changed |= cache.setNumber(preview, "inspector-camera-fov", static_cast<double>(source.get_inspector_camera_fov()));
  changed |= cache.setNumber(preview, "inspector-camera-near", static_cast<double>(source.get_inspector_camera_near()));
  changed |= cache.setNumber(preview, "inspector-camera-far", static_cast<double>(source.get_inspector_camera_far()));
  changed |= cache.setBool(preview, "inspector-camera-is-main", source.get_inspector_camera_is_main());
  changed |= cache.setBool(preview, "inspector-camera-expanded", source.get_inspector_camera_expanded());
  changed |= cache.setBool(preview, "inspector-has-light", source.get_inspector_has_light());
  changed |= cache.setNumber(preview, "inspector-light-type", static_cast<double>(source.get_inspector_light_type()));
  changed |= cache.setNumber(preview, "inspector-light-color-r", static_cast<double>(source.get_inspector_light_color_r()));
  changed |= cache.setNumber(preview, "inspector-light-color-g", static_cast<double>(source.get_inspector_light_color_g()));
  changed |= cache.setNumber(preview, "inspector-light-color-b", static_cast<double>(source.get_inspector_light_color_b()));
  changed |= cache.setNumber(preview, "inspector-light-intensity", static_cast<double>(source.get_inspector_light_intensity()));
  changed |= cache.setBool(preview, "inspector-light-enabled", source.get_inspector_light_enabled());
  changed |= cache.setNumber(preview, "inspector-light-contribution", static_cast<double>(source.get_inspector_light_contribution()));
  changed |= cache.setNumber(preview, "inspector-light-range", static_cast<double>(source.get_inspector_light_range()));
  changed |= cache.setNumber(preview, "inspector-light-inner-cone", static_cast<double>(source.get_inspector_light_inner_cone()));
  changed |= cache.setNumber(preview, "inspector-light-outer-cone", static_cast<double>(source.get_inspector_light_outer_cone()));
  changed |= cache.setNumber(preview, "inspector-light-width", static_cast<double>(source.get_inspector_light_width()));
  changed |= cache.setNumber(preview, "inspector-light-height", static_cast<double>(source.get_inspector_light_height()));
  changed |= cache.setString(preview, "inspector-light-linking-text", source.get_inspector_light_linking_text());
  changed |= cache.setBool(preview, "inspector-light-expanded", source.get_inspector_light_expanded());
  changed |= cache.setBool(preview, "inspector-has-fog", source.get_inspector_has_fog());
  changed |= cache.setBool(preview, "inspector-fog-enabled", source.get_inspector_fog_enabled());
  changed |= cache.setBool(preview, "inspector-fog-volumetric-enabled", source.get_inspector_fog_volumetric_enabled());
  changed |= cache.setNumber(preview, "inspector-fog-density", static_cast<double>(source.get_inspector_fog_density()));
  changed |= cache.setNumber(preview, "inspector-fog-height-falloff", static_cast<double>(source.get_inspector_fog_height_falloff()));
  changed |= cache.setNumber(preview, "inspector-fog-view-distance", static_cast<double>(source.get_inspector_fog_view_distance()));
  changed |= cache.setNumber(preview, "inspector-fog-albedo-r", static_cast<double>(source.get_inspector_fog_albedo_r()));
  changed |= cache.setNumber(preview, "inspector-fog-albedo-g", static_cast<double>(source.get_inspector_fog_albedo_g()));
  changed |= cache.setNumber(preview, "inspector-fog-albedo-b", static_cast<double>(source.get_inspector_fog_albedo_b()));
  changed |= cache.setNumber(preview, "inspector-fog-g", static_cast<double>(source.get_inspector_fog_g()));
  changed |= cache.setBool(preview, "inspector-fog-expanded", source.get_inspector_fog_expanded());
  changed |= cache.setBool(preview, "inspector-has-collider", source.get_inspector_has_collider());
  changed |= cache.setNumber(preview, "inspector-collider-shape", static_cast<double>(source.get_inspector_collider_shape()));
  changed |= cache.setNumber(preview, "inspector-collider-body", static_cast<double>(source.get_inspector_collider_body()));
  changed |= cache.setNumber(preview, "inspector-collider-layer", static_cast<double>(source.get_inspector_collider_layer()));
  changed |= cache.setNumber(preview, "inspector-collider-mask", static_cast<double>(source.get_inspector_collider_mask()));
  changed |= cache.setNumber(preview, "inspector-collider-box-x", static_cast<double>(source.get_inspector_collider_box_x()));
  changed |= cache.setNumber(preview, "inspector-collider-box-y", static_cast<double>(source.get_inspector_collider_box_y()));
  changed |= cache.setNumber(preview, "inspector-collider-box-z", static_cast<double>(source.get_inspector_collider_box_z()));
  changed |= cache.setNumber(preview, "inspector-collider-sphere-radius", static_cast<double>(source.get_inspector_collider_sphere_radius()));
  changed |= cache.setNumber(preview, "inspector-collider-capsule-radius", static_cast<double>(source.get_inspector_collider_capsule_radius()));
  changed |= cache.setNumber(preview, "inspector-collider-capsule-height", static_cast<double>(source.get_inspector_collider_capsule_height()));
  changed |= cache.setBool(preview, "inspector-collider-expanded", source.get_inspector_collider_expanded());
  changed |= cache.setBool(preview, "inspector-has-character-controller", source.get_inspector_has_character_controller());
  changed |= cache.setNumber(preview, "inspector-cct-radius", static_cast<double>(source.get_inspector_cct_radius()));
  changed |= cache.setNumber(preview, "inspector-cct-height", static_cast<double>(source.get_inspector_cct_height()));
  changed |= cache.setNumber(preview, "inspector-cct-slope-limit", static_cast<double>(source.get_inspector_cct_slope_limit()));
  changed |= cache.setNumber(preview, "inspector-cct-step-height", static_cast<double>(source.get_inspector_cct_step_height()));
  changed |= cache.setNumber(preview, "inspector-cct-snap", static_cast<double>(source.get_inspector_cct_snap()));
  changed |= cache.setNumber(preview, "inspector-cct-skin", static_cast<double>(source.get_inspector_cct_skin()));
  changed |= cache.setNumber(preview, "inspector-cct-mask", static_cast<double>(source.get_inspector_cct_mask()));
  changed |= cache.setBool(preview, "inspector-character-controller-expanded", source.get_inspector_character_controller_expanded());
  changed |= cache.setString(preview, "inspector-groups-text", source.get_inspector_groups_text());
  changed |= cache.setBool(preview, "inspector-has-animation-player", source.get_inspector_has_animation_player());
  if (const auto model = source.get_inspector_animation_clips()) {
    const std::uint64_t hash = hashModel_AnimationClipRow(model);
    if (cache.modelStale("inspector-animation-clips", hash)) {
      changed |= cache.setModel(preview, "inspector-animation-clips", hash, modelToValue_AnimationClipRow(model));
    }
  }
  if (const auto model = source.get_inspector_clip_picker_choices()) {
    const std::uint64_t hash = hashModel_AnimationClipPickerRow(model);
    if (cache.modelStale("inspector-clip-picker-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-clip-picker-choices", hash, modelToValue_AnimationClipPickerRow(model));
    }
  }
  changed |= cache.setBool(preview, "inspector-clip-picker-open", source.get_inspector_clip_picker_open());
  changed |= cache.setNumber(preview, "inspector-clip-picker-target-index", static_cast<double>(source.get_inspector_clip_picker_target_index()));
  changed |= cache.setNumber(preview, "inspector-clip-drop-highlight-index", static_cast<double>(source.get_inspector_clip_drop_highlight_index()));
  changed |= cache.setNumber(preview, "inspector-clip-list-origin-x", static_cast<double>(source.get_inspector_clip_list_origin_x()));
  changed |= cache.setNumber(preview, "inspector-clip-list-origin-y", static_cast<double>(source.get_inspector_clip_list_origin_y()));
  changed |= cache.setNumber(preview, "inspector-clip-list-width", static_cast<double>(source.get_inspector_clip_list_width()));
  changed |= cache.setNumber(preview, "inspector-clip-row-pitch", static_cast<double>(source.get_inspector_clip_row_pitch()));
  changed |= cache.setNumber(preview, "inspector-add-clip-origin-y", static_cast<double>(source.get_inspector_add_clip_origin_y()));
  changed |= cache.setNumber(preview, "inspector-add-clip-height", static_cast<double>(source.get_inspector_add_clip_height()));
  changed |= cache.setBool(preview, "inspector-animation-player-expanded", source.get_inspector_animation_player_expanded());
  changed |= cache.setBool(preview, "inspector-add-menu-enabled", source.get_inspector_add_menu_enabled());
  changed |= cache.setBool(preview, "inspector-has-skeleton", source.get_inspector_has_skeleton());
  changed |= cache.setBool(preview, "inspector-has-animation-tree", source.get_inspector_has_animation_tree());
  changed |= cache.setBool(preview, "inspector-remove-skeleton-enabled", source.get_inspector_remove_skeleton_enabled());
  changed |= cache.setBool(preview, "inspector-asset-mode", source.get_inspector_asset_mode());
  changed |= cache.setString(preview, "inspector-asset-display-name", source.get_inspector_asset_display_name());
  changed |= cache.setString(preview, "inspector-asset-guid", source.get_inspector_asset_guid());
  changed |= cache.setString(preview, "inspector-asset-type", source.get_inspector_asset_type());
  changed |= cache.setString(preview, "inspector-asset-intermediate-path", source.get_inspector_asset_intermediate_path());
  changed |= cache.setImage(preview, "inspector-mesh-preview-image", source.get_inspector_mesh_preview_image());
  changed |= cache.setBool(preview, "inspector-mesh-preview-has-image", source.get_inspector_mesh_preview_has_image());
  changed |= cache.setBool(preview, "mesh-material-section-visible", source.get_mesh_material_section_visible());
  changed |= cache.setBool(preview, "mesh-material-unlit", source.get_mesh_material_unlit());
  changed |= cache.setNumber(preview, "mesh-base-color-r", static_cast<double>(source.get_mesh_base_color_r()));
  changed |= cache.setNumber(preview, "mesh-base-color-g", static_cast<double>(source.get_mesh_base_color_g()));
  changed |= cache.setNumber(preview, "mesh-base-color-b", static_cast<double>(source.get_mesh_base_color_b()));
  changed |= cache.setNumber(preview, "mesh-base-color-a", static_cast<double>(source.get_mesh_base_color_a()));
  changed |= cache.setNumber(preview, "mesh-metallic", static_cast<double>(source.get_mesh_metallic()));
  changed |= cache.setNumber(preview, "mesh-roughness", static_cast<double>(source.get_mesh_roughness()));
  changed |= cache.setNumber(preview, "mesh-ambient-r", static_cast<double>(source.get_mesh_ambient_r()));
  changed |= cache.setNumber(preview, "mesh-ambient-g", static_cast<double>(source.get_mesh_ambient_g()));
  changed |= cache.setNumber(preview, "mesh-ambient-b", static_cast<double>(source.get_mesh_ambient_b()));
  changed |= cache.setNumber(preview, "mesh-diffuse-r", static_cast<double>(source.get_mesh_diffuse_r()));
  changed |= cache.setNumber(preview, "mesh-diffuse-g", static_cast<double>(source.get_mesh_diffuse_g()));
  changed |= cache.setNumber(preview, "mesh-diffuse-b", static_cast<double>(source.get_mesh_diffuse_b()));
  changed |= cache.setNumber(preview, "mesh-specular-r", static_cast<double>(source.get_mesh_specular_r()));
  changed |= cache.setNumber(preview, "mesh-specular-g", static_cast<double>(source.get_mesh_specular_g()));
  changed |= cache.setNumber(preview, "mesh-specular-b", static_cast<double>(source.get_mesh_specular_b()));
  changed |= cache.setNumber(preview, "mesh-shininess", static_cast<double>(source.get_mesh_shininess()));
  changed |= cache.setString(preview, "mesh-slot-base-color-name", source.get_mesh_slot_base_color_name());
  changed |= cache.setBool(preview, "mesh-slot-base-color-assigned", source.get_mesh_slot_base_color_assigned());
  changed |= cache.setString(preview, "mesh-slot-metallic-name", source.get_mesh_slot_metallic_name());
  changed |= cache.setBool(preview, "mesh-slot-metallic-assigned", source.get_mesh_slot_metallic_assigned());
  changed |= cache.setString(preview, "mesh-slot-normal-name", source.get_mesh_slot_normal_name());
  changed |= cache.setBool(preview, "mesh-slot-normal-assigned", source.get_mesh_slot_normal_assigned());
  changed |= cache.setString(preview, "mesh-slot-occlusion-name", source.get_mesh_slot_occlusion_name());
  changed |= cache.setBool(preview, "mesh-slot-occlusion-assigned", source.get_mesh_slot_occlusion_assigned());
  changed |= cache.setBool(preview, "edit-can-undo", source.get_edit_can_undo());
  changed |= cache.setBool(preview, "edit-can-redo", source.get_edit_can_redo());
  changed |= cache.setBool(preview, "play-pause-enabled", source.get_play_pause_enabled());
  changed |= cache.setBool(preview, "play-stop-enabled", source.get_play_stop_enabled());
  changed |= cache.setBool(preview, "play-reload-enabled", source.get_play_reload_enabled());
  changed |= cache.setBool(preview, "play-session-paused", source.get_play_session_paused());
  changed |= cache.setBool(preview, "anim-preview-enabled", source.get_anim_preview_enabled());
  changed |= cache.setBool(preview, "anim-preview-playing", source.get_anim_preview_playing());
  changed |= cache.setBool(preview, "anim-preview-pause-enabled", source.get_anim_preview_pause_enabled());
  changed |= cache.setBool(preview, "anim-preview-stop-enabled", source.get_anim_preview_stop_enabled());
  changed |= cache.setBool(preview, "anim-preview-paused", source.get_anim_preview_paused());
  changed |= cache.setBool(preview, "anim-preview-looping", source.get_anim_preview_looping());
  changed |= cache.setNumber(preview, "anim-preview-time-scale", static_cast<double>(source.get_anim_preview_time_scale()));
  changed |= cache.setString(preview, "anim-preview-time-scale-text", source.get_anim_preview_time_scale_text());
  changed |= cache.setNumber(preview, "anim-preview-playhead", static_cast<double>(source.get_anim_preview_playhead()));
  changed |= cache.setNumber(preview, "anim-preview-clip-length", static_cast<double>(source.get_anim_preview_clip_length()));
  changed |= cache.setString(preview, "anim-preview-clip-name", source.get_anim_preview_clip_name());
  changed |= cache.setString(preview, "anim-preview-clock-text", source.get_anim_preview_clock_text());
  if (const auto model = source.get_anim_preview_fire_clips()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("anim-preview-fire-clips", hash)) {
      changed |= cache.setModel(preview, "anim-preview-fire-clips", hash, modelToValue_string(model));
    }
  }
  changed |= cache.setString(preview, "anim-preview-fire-target", source.get_anim_preview_fire_target());
  changed |= cache.setBool(preview, "anim-preview-in-cine", source.get_anim_preview_in_cine());
  changed |= cache.setBool(preview, "anim-preview-input-suppressed", source.get_anim_preview_input_suppressed());
  changed |= cache.setBool(preview, "anim-preview-enter-cine-enabled", source.get_anim_preview_enter_cine_enabled());
  changed |= cache.setBool(preview, "anim-preview-end-cine-enabled", source.get_anim_preview_end_cine_enabled());
  if (const auto model = source.get_anim_preview_anatomy_rows()) {
    const std::uint64_t hash = hashModel_ClipAnatomyRow(model);
    if (cache.modelStale("anim-preview-anatomy-rows", hash)) {
      changed |= cache.setModel(preview, "anim-preview-anatomy-rows", hash, modelToValue_ClipAnatomyRow(model));
    }
  }
  changed |= cache.setString(preview, "anim-preview-anatomy-filter", source.get_anim_preview_anatomy_filter());
  changed |= cache.setBool(preview, "anim-tree-canvas-open", source.get_anim_tree_canvas_open());
  changed |= cache.setString(preview, "anim-tree-canvas-guid", source.get_anim_tree_canvas_guid());
  changed |= cache.setBool(preview, "anim-tree-canvas-dirty", source.get_anim_tree_canvas_dirty());
  if (const auto model = source.get_anim_tree_canvas_nodes()) {
    const std::uint64_t hash = hashModel_AnimationTreeCanvasNodeRow(model);
    if (cache.modelStale("anim-tree-canvas-nodes", hash)) {
      changed |= cache.setModel(preview, "anim-tree-canvas-nodes", hash, modelToValue_AnimationTreeCanvasNodeRow(model));
    }
  }
  if (const auto model = source.get_anim_tree_canvas_edges()) {
    const std::uint64_t hash = hashModel_AnimationTreeCanvasEdgeRow(model);
    if (cache.modelStale("anim-tree-canvas-edges", hash)) {
      changed |= cache.setModel(preview, "anim-tree-canvas-edges", hash, modelToValue_AnimationTreeCanvasEdgeRow(model));
    }
  }
  changed |= cache.setBool(preview, "anim-tree-canvas-open-enabled", source.get_anim_tree_canvas_open_enabled());
  changed |= cache.setBool(preview, "play-dirty-dialog-visible", source.get_play_dirty_dialog_visible());
  changed |= cache.setString(preview, "play-dirty-body-text", source.get_play_dirty_body_text());
  changed |= cache.setString(preview, "play-dirty-save-text", source.get_play_dirty_save_text());
  changed |= cache.setString(preview, "play-dirty-last-saved-text", source.get_play_dirty_last_saved_text());
  changed |= cache.setBool(preview, "open-dirty-dialog-visible", source.get_open_dirty_dialog_visible());
  changed |= cache.setBool(preview, "detection-reimport-dialog-visible", source.get_detection_reimport_dialog_visible());
  changed |= cache.setNumber(preview, "detection-reimport-asset-count", static_cast<double>(source.get_detection_reimport_asset_count()));
  changed |= cache.setBool(preview, "browser-delete-dialog-visible", source.get_browser_delete_dialog_visible());
  changed |= cache.setString(preview, "browser-delete-dialog-name", source.get_browser_delete_dialog_name());
  changed |= cache.setNumber(preview, "browser-delete-dialog-asset-count", static_cast<double>(source.get_browser_delete_dialog_asset_count()));
  changed |= cache.setBool(preview, "viewport-is-perspective", source.get_viewport_is_perspective());
  changed |= cache.setBool(preview, "froxel-occupancy-heatmap", source.get_froxel_occupancy_heatmap());
  changed |= cache.setBool(preview, "vrs-rate-mask", source.get_vrs_rate_mask());
  changed |= cache.setBool(preview, "frame-timing-hud-visible", source.get_frame_timing_hud_visible());
  changed |= cache.setBool(preview, "profiler-dock-open", source.get_profiler_dock_open());
  changed |= cache.setNumber(preview, "hud-fps", static_cast<double>(source.get_hud_fps()));
  changed |= cache.setString(preview, "hud-cpu-text", source.get_hud_cpu_text());
  changed |= cache.setString(preview, "hud-gpu-text", source.get_hud_gpu_text());
  changed |= cache.setNumber(preview, "hud-instance-count", static_cast<double>(source.get_hud_instance_count()));
  changed |= cache.setNumber(preview, "hud-light-count", static_cast<double>(source.get_hud_light_count()));
  changed |= cache.setNumber(preview, "hud-batch-count", static_cast<double>(source.get_hud_batch_count()));
  changed |= cache.setNumber(preview, "hud-draw-count", static_cast<double>(source.get_hud_draw_count()));
  changed |= cache.setBool(preview, "hud-gpu-unreliable", source.get_hud_gpu_unreliable());
  if (const auto model = source.get_hud_passes()) {
    const std::uint64_t hash = hashModel_FrameTimingPassRow(model);
    if (cache.modelStale("hud-passes", hash)) {
      changed |= cache.setModel(preview, "hud-passes", hash, modelToValue_FrameTimingPassRow(model));
    }
  }
  if (const auto model = source.get_profiler_frames()) {
    const std::uint64_t hash = hashModel_ProfilerFrameBar(model);
    if (cache.modelStale("profiler-frames", hash)) {
      changed |= cache.setModel(preview, "profiler-frames", hash, modelToValue_ProfilerFrameBar(model));
    }
  }
  if (const auto model = source.get_profiler_lanes()) {
    const std::uint64_t hash = hashModel_ProfilerLaneRow(model);
    if (cache.modelStale("profiler-lanes", hash)) {
      changed |= cache.setModel(preview, "profiler-lanes", hash, modelToValue_ProfilerLaneRow(model));
    }
  }
  changed |= cache.setNumber(preview, "profiler-selected-index", static_cast<double>(source.get_profiler_selected_index()));
  changed |= cache.setString(preview, "profiler-inspect-name", source.get_profiler_inspect_name());
  changed |= cache.setString(preview, "profiler-inspect-detail", source.get_profiler_inspect_detail());
  changed |= cache.setNumber(preview, "froxel-dropped-lights", static_cast<double>(source.get_froxel_dropped_lights()));
  changed |= cache.setBool(preview, "viewport-image-ready", source.get_viewport_image_ready());
  changed |= cache.setNumber(preview, "transform-gizmo-mode", static_cast<double>(source.get_transform_gizmo_mode()));
  changed |= cache.setBool(preview, "transform-gizmo-space-global", source.get_transform_gizmo_space_global());
  changed |= cache.setBool(preview, "scene-gizmos-visible", source.get_scene_gizmos_visible());
  changed |= cache.setBool(preview, "collision-gizmos-visible", source.get_collision_gizmos_visible());
  changed |= cache.setBool(preview, "camera-preview-visible", source.get_camera_preview_visible());
  changed |= cache.setImage(preview, "camera-preview-image", source.get_camera_preview_image());
  changed |= cache.setBool(preview, "camera-preview-collapsed", source.get_camera_preview_collapsed());
  changed |= cache.setString(preview, "camera-preview-title", source.get_camera_preview_title());
  changed |= cache.setNumber(preview, "camera-preview-panel-x", static_cast<double>(source.get_camera_preview_panel_x()));
  changed |= cache.setNumber(preview, "camera-preview-panel-y", static_cast<double>(source.get_camera_preview_panel_y()));
  changed |= cache.setNumber(preview, "camera-preview-content-w", static_cast<double>(source.get_camera_preview_content_w()));
  changed |= cache.setNumber(preview, "camera-preview-content-h", static_cast<double>(source.get_camera_preview_content_h()));
  changed |= cache.setBool(preview, "camera-preview-position-initialized", source.get_camera_preview_position_initialized());
  changed |= cache.setBool(preview, "open-progress-visible", source.get_open_progress_visible());
  changed |= cache.setNumber(preview, "open-progress-percent", static_cast<double>(source.get_open_progress_percent()));
  changed |= cache.setString(preview, "open-progress-caption", source.get_open_progress_caption());
  changed |= cache.setNumber(preview, "open-progress-elapsed-seconds", static_cast<double>(source.get_open_progress_elapsed_seconds()));
  changed |= cache.setBool(preview, "import-mesh-dialog-visible", source.get_import_mesh_dialog_visible());
  changed |= cache.setBool(preview, "import-mesh-materials", source.get_import_mesh_materials());
  changed |= cache.setBool(preview, "import-mesh-animations", source.get_import_mesh_animations());
  changed |= cache.setNumber(preview, "import-mesh-scale", static_cast<double>(source.get_import_mesh_scale()));
  changed |= cache.setBool(preview, "piercing-menu-visible", source.get_piercing_menu_visible());
  changed |= cache.setNumber(preview, "piercing-menu-anchor-x", static_cast<double>(source.get_piercing_menu_anchor_x()));
  changed |= cache.setNumber(preview, "piercing-menu-anchor-y", static_cast<double>(source.get_piercing_menu_anchor_y()));
  if (const auto model = source.get_piercing_menu_rows()) {
    const std::uint64_t hash = hashModel_PiercingMenuRow(model);
    if (cache.modelStale("piercing-menu-rows", hash)) {
      changed |= cache.setModel(preview, "piercing-menu-rows", hash, modelToValue_PiercingMenuRow(model));
    }
  }
  changed |= cache.setBool(preview, "view-menu-visible", source.get_view_menu_visible());
  changed |= cache.setNumber(preview, "view-menu-anchor-x", static_cast<double>(source.get_view_menu_anchor_x()));
  changed |= cache.setNumber(preview, "view-menu-anchor-y", static_cast<double>(source.get_view_menu_anchor_y()));
  changed |= cache.setBool(preview, "docking-visible", source.get_docking_visible());
  if (const auto model = source.get_docking_tiles()) {
    const std::uint64_t hash = hashModel_DockTile(model);
    if (cache.modelStale("docking-tiles", hash)) {
      changed |= cache.setModel(preview, "docking-tiles", hash, modelToValue_DockTile(model));
    }
  }
  if (const auto model = source.get_docking_tabs()) {
    const std::uint64_t hash = hashModel_DockTab(model);
    if (cache.modelStale("docking-tabs", hash)) {
      changed |= cache.setModel(preview, "docking-tabs", hash, modelToValue_DockTab(model));
    }
  }
  if (const auto model = source.get_docking_splitters()) {
    const std::uint64_t hash = hashModel_DockSplitterHandle(model);
    if (cache.modelStale("docking-splitters", hash)) {
      changed |= cache.setModel(preview, "docking-splitters", hash, modelToValue_DockSplitterHandle(model));
    }
  }
  if (const auto model = source.get_docking_guides()) {
    const std::uint64_t hash = hashModel_DockGuide(model);
    if (cache.modelStale("docking-guides", hash)) {
      changed |= cache.setModel(preview, "docking-guides", hash, modelToValue_DockGuide(model));
    }
  }
  if (const auto model = source.get_docking_host_guides()) {
    const std::uint64_t hash = hashModel_DockHostGuide(model);
    if (cache.modelStale("docking-host-guides", hash)) {
      changed |= cache.setModel(preview, "docking-host-guides", hash, modelToValue_DockHostGuide(model));
    }
  }
  if (const auto model = source.get_docking_floatings()) {
    const std::uint64_t hash = hashModel_DockFloating(model);
    if (cache.modelStale("docking-floatings", hash)) {
      changed |= cache.setModel(preview, "docking-floatings", hash, modelToValue_DockFloating(model));
    }
  }
  {
    const auto value = source.get_docking_preview();
    const std::uint64_t hash = hash_DockPreview(value);
    if (cache.modelStale("docking-preview", hash)) {
      changed |= cache.setModel(preview, "docking-preview", hash, slint::interpreter::Value(struct_DockPreview(value)));
    }
  }
  {
    const auto value = source.get_docking_host_dock_preview();
    const std::uint64_t hash = hash_DockPreview(value);
    if (cache.modelStale("docking-host-dock-preview", hash)) {
      changed |= cache.setModel(preview, "docking-host-dock-preview", hash, slint::interpreter::Value(struct_DockPreview(value)));
    }
  }
  {
    const auto value = source.get_docking_auto_hide_drop_preview();
    const std::uint64_t hash = hash_DockAutoHideDropPreview(value);
    if (cache.modelStale("docking-auto-hide-drop-preview", hash)) {
      changed |= cache.setModel(preview, "docking-auto-hide-drop-preview", hash, slint::interpreter::Value(struct_DockAutoHideDropPreview(value)));
    }
  }
  changed |= cache.setBool(preview, "docking-cross-guides-visible", source.get_docking_cross_guides_visible());
  {
    const auto value = source.get_docking_drag_preview();
    const std::uint64_t hash = hash_DockDragPreview(value);
    if (cache.modelStale("docking-drag-preview", hash)) {
      changed |= cache.setModel(preview, "docking-drag-preview", hash, slint::interpreter::Value(struct_DockDragPreview(value)));
    }
  }
  changed |= cache.setBool(preview, "docking-drag-active", source.get_docking_drag_active());
  if (const auto model = source.get_docking_auto_hide_tabs()) {
    const std::uint64_t hash = hashModel_DockAutoHideTab(model);
    if (cache.modelStale("docking-auto-hide-tabs", hash)) {
      changed |= cache.setModel(preview, "docking-auto-hide-tabs", hash, modelToValue_DockAutoHideTab(model));
    }
  }
  if (const auto model = source.get_docking_auto_hide_overlays()) {
    const std::uint64_t hash = hashModel_DockAutoHideOverlay(model);
    if (cache.modelStale("docking-auto-hide-overlays", hash)) {
      changed |= cache.setModel(preview, "docking-auto-hide-overlays", hash, modelToValue_DockAutoHideOverlay(model));
    }
  }
  return changed;
}

bool push_FloatingPanelWindow(const FloatingPanelWindow& source,
    slint::interpreter::ComponentInstance& preview, PreviewBindCache& cache) {
  bool changed = false;
  changed |= cache.setNumber(preview, "node-id", static_cast<double>(source.get_node_id()));
  changed |= cache.setNumber(preview, "panel-kind", static_cast<double>(source.get_panel_kind()));
  changed |= cache.setString(preview, "title-text", source.get_title_text());
  if (const auto model = source.get_tabs()) {
    const std::uint64_t hash = hashModel_DockTab(model);
    if (cache.modelStale("tabs", hash)) {
      changed |= cache.setModel(preview, "tabs", hash, modelToValue_DockTab(model));
    }
  }
  if (const auto model = source.get_hierarchy_tree_rows()) {
    const std::uint64_t hash = hashModel_HierarchyTreeRow(model);
    if (cache.modelStale("hierarchy-tree-rows", hash)) {
      changed |= cache.setModel(preview, "hierarchy-tree-rows", hash, modelToValue_HierarchyTreeRow(model));
    }
  }
  changed |= cache.setNumber(preview, "hierarchy-selected-entity-id", static_cast<double>(source.get_hierarchy_selected_entity_id()));
  changed |= cache.setString(preview, "hierarchy-scene-display-name", source.get_hierarchy_scene_display_name());
  changed |= cache.setBool(preview, "inspector-has-selection", source.get_inspector_has_selection());
  changed |= cache.setString(preview, "inspector-entity-name", source.get_inspector_entity_name());
  changed |= cache.setBool(preview, "inspector-object-active", source.get_inspector_object_active());
  changed |= cache.setBool(preview, "inspector-object-active-mixed", source.get_inspector_object_active_mixed());
  changed |= cache.setNumber(preview, "inspector-pos-x", static_cast<double>(source.get_inspector_pos_x()));
  changed |= cache.setNumber(preview, "inspector-pos-y", static_cast<double>(source.get_inspector_pos_y()));
  changed |= cache.setNumber(preview, "inspector-pos-z", static_cast<double>(source.get_inspector_pos_z()));
  changed |= cache.setNumber(preview, "inspector-rot-x", static_cast<double>(source.get_inspector_rot_x()));
  changed |= cache.setNumber(preview, "inspector-rot-y", static_cast<double>(source.get_inspector_rot_y()));
  changed |= cache.setNumber(preview, "inspector-rot-z", static_cast<double>(source.get_inspector_rot_z()));
  changed |= cache.setNumber(preview, "inspector-scale-x", static_cast<double>(source.get_inspector_scale_x()));
  changed |= cache.setNumber(preview, "inspector-scale-y", static_cast<double>(source.get_inspector_scale_y()));
  changed |= cache.setNumber(preview, "inspector-scale-z", static_cast<double>(source.get_inspector_scale_z()));
  changed |= cache.setNumber(preview, "inspector-quat-x", static_cast<double>(source.get_inspector_quat_x()));
  changed |= cache.setNumber(preview, "inspector-quat-y", static_cast<double>(source.get_inspector_quat_y()));
  changed |= cache.setNumber(preview, "inspector-quat-z", static_cast<double>(source.get_inspector_quat_z()));
  changed |= cache.setNumber(preview, "inspector-quat-w", static_cast<double>(source.get_inspector_quat_w()));
  changed |= cache.setBool(preview, "inspector-pos-x-mixed", source.get_inspector_pos_x_mixed());
  changed |= cache.setBool(preview, "inspector-pos-y-mixed", source.get_inspector_pos_y_mixed());
  changed |= cache.setBool(preview, "inspector-pos-z-mixed", source.get_inspector_pos_z_mixed());
  changed |= cache.setBool(preview, "inspector-rot-x-mixed", source.get_inspector_rot_x_mixed());
  changed |= cache.setBool(preview, "inspector-rot-y-mixed", source.get_inspector_rot_y_mixed());
  changed |= cache.setBool(preview, "inspector-rot-z-mixed", source.get_inspector_rot_z_mixed());
  changed |= cache.setBool(preview, "inspector-scale-x-mixed", source.get_inspector_scale_x_mixed());
  changed |= cache.setBool(preview, "inspector-scale-y-mixed", source.get_inspector_scale_y_mixed());
  changed |= cache.setBool(preview, "inspector-scale-z-mixed", source.get_inspector_scale_z_mixed());
  changed |= cache.setBool(preview, "inspector-transform-expanded", source.get_inspector_transform_expanded());
  changed |= cache.setBool(preview, "inspector-rotation-edit-mode-euler", source.get_inspector_rotation_edit_mode_euler());
  changed |= cache.setBool(preview, "inspector-scale-link-enabled", source.get_inspector_scale_link_enabled());
  changed |= cache.setBool(preview, "inspector-multi-edit-visible", source.get_inspector_multi_edit_visible());
  changed |= cache.setBool(preview, "inspector-multi-edit-absolute", source.get_inspector_multi_edit_absolute());
  if (const auto model = source.get_inspector_behaviours()) {
    const std::uint64_t hash = hashModel_BehaviourRow(model);
    if (cache.modelStale("inspector-behaviours", hash)) {
      changed |= cache.setModel(preview, "inspector-behaviours", hash, modelToValue_BehaviourRow(model));
    }
  }
  if (const auto model = source.get_inspector_behaviour_type_choices()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("inspector-behaviour-type-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-behaviour-type-choices", hash, modelToValue_string(model));
    }
  }
  if (const auto model = source.get_inspector_behaviour_clip_name_choices()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("inspector-behaviour-clip-name-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-behaviour-clip-name-choices", hash, modelToValue_string(model));
    }
  }
  changed |= cache.setNumber(preview, "inspector-behaviour-clip-name-picker-id", static_cast<double>(source.get_inspector_behaviour_clip_name_picker_id()));
  changed |= cache.setString(preview, "inspector-behaviour-clip-name-picker-key", source.get_inspector_behaviour_clip_name_picker_key());
  changed |= cache.setBool(preview, "inspector-behaviours-expanded", source.get_inspector_behaviours_expanded());
  if (const auto model = source.get_inspector_skeleton_modifiers()) {
    const std::uint64_t hash = hashModel_SkeletonModifierRow(model);
    if (cache.modelStale("inspector-skeleton-modifiers", hash)) {
      changed |= cache.setModel(preview, "inspector-skeleton-modifiers", hash, modelToValue_SkeletonModifierRow(model));
    }
  }
  if (const auto model = source.get_inspector_skeleton_modifier_type_choices()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("inspector-skeleton-modifier-type-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-skeleton-modifier-type-choices", hash, modelToValue_string(model));
    }
  }
  changed |= cache.setBool(preview, "inspector-skeleton-modifiers-expanded", source.get_inspector_skeleton_modifiers_expanded());
  changed |= cache.setBool(preview, "inspector-has-camera", source.get_inspector_has_camera());
  changed |= cache.setNumber(preview, "inspector-camera-fov", static_cast<double>(source.get_inspector_camera_fov()));
  changed |= cache.setNumber(preview, "inspector-camera-near", static_cast<double>(source.get_inspector_camera_near()));
  changed |= cache.setNumber(preview, "inspector-camera-far", static_cast<double>(source.get_inspector_camera_far()));
  changed |= cache.setBool(preview, "inspector-camera-is-main", source.get_inspector_camera_is_main());
  changed |= cache.setBool(preview, "inspector-camera-expanded", source.get_inspector_camera_expanded());
  changed |= cache.setBool(preview, "inspector-has-light", source.get_inspector_has_light());
  changed |= cache.setNumber(preview, "inspector-light-type", static_cast<double>(source.get_inspector_light_type()));
  changed |= cache.setNumber(preview, "inspector-light-color-r", static_cast<double>(source.get_inspector_light_color_r()));
  changed |= cache.setNumber(preview, "inspector-light-color-g", static_cast<double>(source.get_inspector_light_color_g()));
  changed |= cache.setNumber(preview, "inspector-light-color-b", static_cast<double>(source.get_inspector_light_color_b()));
  changed |= cache.setNumber(preview, "inspector-light-intensity", static_cast<double>(source.get_inspector_light_intensity()));
  changed |= cache.setBool(preview, "inspector-light-enabled", source.get_inspector_light_enabled());
  changed |= cache.setNumber(preview, "inspector-light-contribution", static_cast<double>(source.get_inspector_light_contribution()));
  changed |= cache.setNumber(preview, "inspector-light-range", static_cast<double>(source.get_inspector_light_range()));
  changed |= cache.setNumber(preview, "inspector-light-inner-cone", static_cast<double>(source.get_inspector_light_inner_cone()));
  changed |= cache.setNumber(preview, "inspector-light-outer-cone", static_cast<double>(source.get_inspector_light_outer_cone()));
  changed |= cache.setNumber(preview, "inspector-light-width", static_cast<double>(source.get_inspector_light_width()));
  changed |= cache.setNumber(preview, "inspector-light-height", static_cast<double>(source.get_inspector_light_height()));
  changed |= cache.setString(preview, "inspector-light-linking-text", source.get_inspector_light_linking_text());
  changed |= cache.setBool(preview, "inspector-light-expanded", source.get_inspector_light_expanded());
  changed |= cache.setBool(preview, "inspector-has-fog", source.get_inspector_has_fog());
  changed |= cache.setBool(preview, "inspector-fog-enabled", source.get_inspector_fog_enabled());
  changed |= cache.setBool(preview, "inspector-fog-volumetric-enabled", source.get_inspector_fog_volumetric_enabled());
  changed |= cache.setNumber(preview, "inspector-fog-density", static_cast<double>(source.get_inspector_fog_density()));
  changed |= cache.setNumber(preview, "inspector-fog-height-falloff", static_cast<double>(source.get_inspector_fog_height_falloff()));
  changed |= cache.setNumber(preview, "inspector-fog-view-distance", static_cast<double>(source.get_inspector_fog_view_distance()));
  changed |= cache.setNumber(preview, "inspector-fog-albedo-r", static_cast<double>(source.get_inspector_fog_albedo_r()));
  changed |= cache.setNumber(preview, "inspector-fog-albedo-g", static_cast<double>(source.get_inspector_fog_albedo_g()));
  changed |= cache.setNumber(preview, "inspector-fog-albedo-b", static_cast<double>(source.get_inspector_fog_albedo_b()));
  changed |= cache.setNumber(preview, "inspector-fog-g", static_cast<double>(source.get_inspector_fog_g()));
  changed |= cache.setBool(preview, "inspector-fog-expanded", source.get_inspector_fog_expanded());
  changed |= cache.setBool(preview, "inspector-has-collider", source.get_inspector_has_collider());
  changed |= cache.setNumber(preview, "inspector-collider-shape", static_cast<double>(source.get_inspector_collider_shape()));
  changed |= cache.setNumber(preview, "inspector-collider-body", static_cast<double>(source.get_inspector_collider_body()));
  changed |= cache.setNumber(preview, "inspector-collider-layer", static_cast<double>(source.get_inspector_collider_layer()));
  changed |= cache.setNumber(preview, "inspector-collider-mask", static_cast<double>(source.get_inspector_collider_mask()));
  changed |= cache.setNumber(preview, "inspector-collider-box-x", static_cast<double>(source.get_inspector_collider_box_x()));
  changed |= cache.setNumber(preview, "inspector-collider-box-y", static_cast<double>(source.get_inspector_collider_box_y()));
  changed |= cache.setNumber(preview, "inspector-collider-box-z", static_cast<double>(source.get_inspector_collider_box_z()));
  changed |= cache.setNumber(preview, "inspector-collider-sphere-radius", static_cast<double>(source.get_inspector_collider_sphere_radius()));
  changed |= cache.setNumber(preview, "inspector-collider-capsule-radius", static_cast<double>(source.get_inspector_collider_capsule_radius()));
  changed |= cache.setNumber(preview, "inspector-collider-capsule-height", static_cast<double>(source.get_inspector_collider_capsule_height()));
  changed |= cache.setBool(preview, "inspector-collider-expanded", source.get_inspector_collider_expanded());
  changed |= cache.setBool(preview, "inspector-has-character-controller", source.get_inspector_has_character_controller());
  changed |= cache.setNumber(preview, "inspector-cct-radius", static_cast<double>(source.get_inspector_cct_radius()));
  changed |= cache.setNumber(preview, "inspector-cct-height", static_cast<double>(source.get_inspector_cct_height()));
  changed |= cache.setNumber(preview, "inspector-cct-slope-limit", static_cast<double>(source.get_inspector_cct_slope_limit()));
  changed |= cache.setNumber(preview, "inspector-cct-step-height", static_cast<double>(source.get_inspector_cct_step_height()));
  changed |= cache.setNumber(preview, "inspector-cct-snap", static_cast<double>(source.get_inspector_cct_snap()));
  changed |= cache.setNumber(preview, "inspector-cct-skin", static_cast<double>(source.get_inspector_cct_skin()));
  changed |= cache.setNumber(preview, "inspector-cct-mask", static_cast<double>(source.get_inspector_cct_mask()));
  changed |= cache.setBool(preview, "inspector-character-controller-expanded", source.get_inspector_character_controller_expanded());
  changed |= cache.setString(preview, "inspector-groups-text", source.get_inspector_groups_text());
  changed |= cache.setBool(preview, "inspector-has-animation-player", source.get_inspector_has_animation_player());
  if (const auto model = source.get_inspector_animation_clips()) {
    const std::uint64_t hash = hashModel_AnimationClipRow(model);
    if (cache.modelStale("inspector-animation-clips", hash)) {
      changed |= cache.setModel(preview, "inspector-animation-clips", hash, modelToValue_AnimationClipRow(model));
    }
  }
  if (const auto model = source.get_inspector_clip_picker_choices()) {
    const std::uint64_t hash = hashModel_AnimationClipPickerRow(model);
    if (cache.modelStale("inspector-clip-picker-choices", hash)) {
      changed |= cache.setModel(preview, "inspector-clip-picker-choices", hash, modelToValue_AnimationClipPickerRow(model));
    }
  }
  changed |= cache.setBool(preview, "inspector-clip-picker-open", source.get_inspector_clip_picker_open());
  changed |= cache.setNumber(preview, "inspector-clip-picker-target-index", static_cast<double>(source.get_inspector_clip_picker_target_index()));
  changed |= cache.setNumber(preview, "inspector-clip-drop-highlight-index", static_cast<double>(source.get_inspector_clip_drop_highlight_index()));
  changed |= cache.setBool(preview, "inspector-animation-player-expanded", source.get_inspector_animation_player_expanded());
  changed |= cache.setBool(preview, "inspector-add-menu-enabled", source.get_inspector_add_menu_enabled());
  changed |= cache.setBool(preview, "inspector-has-skeleton", source.get_inspector_has_skeleton());
  changed |= cache.setBool(preview, "inspector-has-animation-tree", source.get_inspector_has_animation_tree());
  changed |= cache.setBool(preview, "inspector-remove-skeleton-enabled", source.get_inspector_remove_skeleton_enabled());
  changed |= cache.setBool(preview, "inspector-asset-mode", source.get_inspector_asset_mode());
  changed |= cache.setString(preview, "inspector-asset-display-name", source.get_inspector_asset_display_name());
  changed |= cache.setString(preview, "inspector-asset-guid", source.get_inspector_asset_guid());
  changed |= cache.setString(preview, "inspector-asset-type", source.get_inspector_asset_type());
  changed |= cache.setString(preview, "inspector-asset-intermediate-path", source.get_inspector_asset_intermediate_path());
  changed |= cache.setBool(preview, "mesh-material-section-visible", source.get_mesh_material_section_visible());
  changed |= cache.setBool(preview, "mesh-material-unlit", source.get_mesh_material_unlit());
  changed |= cache.setNumber(preview, "mesh-base-color-r", static_cast<double>(source.get_mesh_base_color_r()));
  changed |= cache.setNumber(preview, "mesh-base-color-g", static_cast<double>(source.get_mesh_base_color_g()));
  changed |= cache.setNumber(preview, "mesh-base-color-b", static_cast<double>(source.get_mesh_base_color_b()));
  changed |= cache.setNumber(preview, "mesh-base-color-a", static_cast<double>(source.get_mesh_base_color_a()));
  changed |= cache.setNumber(preview, "mesh-metallic", static_cast<double>(source.get_mesh_metallic()));
  changed |= cache.setNumber(preview, "mesh-roughness", static_cast<double>(source.get_mesh_roughness()));
  changed |= cache.setNumber(preview, "mesh-ambient-r", static_cast<double>(source.get_mesh_ambient_r()));
  changed |= cache.setNumber(preview, "mesh-ambient-g", static_cast<double>(source.get_mesh_ambient_g()));
  changed |= cache.setNumber(preview, "mesh-ambient-b", static_cast<double>(source.get_mesh_ambient_b()));
  changed |= cache.setNumber(preview, "mesh-diffuse-r", static_cast<double>(source.get_mesh_diffuse_r()));
  changed |= cache.setNumber(preview, "mesh-diffuse-g", static_cast<double>(source.get_mesh_diffuse_g()));
  changed |= cache.setNumber(preview, "mesh-diffuse-b", static_cast<double>(source.get_mesh_diffuse_b()));
  changed |= cache.setNumber(preview, "mesh-specular-r", static_cast<double>(source.get_mesh_specular_r()));
  changed |= cache.setNumber(preview, "mesh-specular-g", static_cast<double>(source.get_mesh_specular_g()));
  changed |= cache.setNumber(preview, "mesh-specular-b", static_cast<double>(source.get_mesh_specular_b()));
  changed |= cache.setNumber(preview, "mesh-shininess", static_cast<double>(source.get_mesh_shininess()));
  changed |= cache.setString(preview, "mesh-slot-base-color-name", source.get_mesh_slot_base_color_name());
  changed |= cache.setBool(preview, "mesh-slot-base-color-assigned", source.get_mesh_slot_base_color_assigned());
  changed |= cache.setString(preview, "mesh-slot-metallic-name", source.get_mesh_slot_metallic_name());
  changed |= cache.setBool(preview, "mesh-slot-metallic-assigned", source.get_mesh_slot_metallic_assigned());
  changed |= cache.setString(preview, "mesh-slot-normal-name", source.get_mesh_slot_normal_name());
  changed |= cache.setBool(preview, "mesh-slot-normal-assigned", source.get_mesh_slot_normal_assigned());
  changed |= cache.setString(preview, "mesh-slot-occlusion-name", source.get_mesh_slot_occlusion_name());
  changed |= cache.setBool(preview, "mesh-slot-occlusion-assigned", source.get_mesh_slot_occlusion_assigned());
  if (const auto model = source.get_browser_tree_rows()) {
    const std::uint64_t hash = hashModel_BrowserTreeRow(model);
    if (cache.modelStale("browser-tree-rows", hash)) {
      changed |= cache.setModel(preview, "browser-tree-rows", hash, modelToValue_BrowserTreeRow(model));
    }
  }
  if (const auto model = source.get_browser_grid_rows()) {
    const std::uint64_t hash = hashModel_BrowserGridRow(model);
    if (cache.modelStale("browser-grid-rows", hash)) {
      changed |= cache.setModel(preview, "browser-grid-rows", hash, modelToValue_BrowserGridRow(model));
    }
  }
  if (const auto model = source.get_browser_path_segments()) {
    const std::uint64_t hash = hashModel_BrowserPathSegment(model);
    if (cache.modelStale("browser-path-segments", hash)) {
      changed |= cache.setModel(preview, "browser-path-segments", hash, modelToValue_BrowserPathSegment(model));
    }
  }
  changed |= cache.setBool(preview, "browser-drag-active", source.get_browser_drag_active());
  changed |= cache.setString(preview, "browser-drag-source-path", source.get_browser_drag_source_path());
  changed |= cache.setString(preview, "browser-drop-highlight-path", source.get_browser_drop_highlight_path());
  changed |= cache.setBool(preview, "browser-viewport-drop-active", source.get_browser_viewport_drop_active());
  changed |= cache.setString(preview, "browser-status-text", source.get_browser_status_text());
  changed |= cache.setString(preview, "browser-selected-folder-path", source.get_browser_selected_folder_path());
  changed |= cache.setString(preview, "browser-selected-grid-path", source.get_browser_selected_grid_path());
  changed |= cache.setNumber(preview, "browser-thumb-size", static_cast<double>(source.get_browser_thumb_size()));
  changed |= cache.setBool(preview, "browser-details-view", source.get_browser_details_view());
  changed |= cache.setNumber(preview, "browser-sort-column", static_cast<double>(source.get_browser_sort_column()));
  changed |= cache.setBool(preview, "browser-sort-ascending", source.get_browser_sort_ascending());
  if (const auto model = source.get_history_rows()) {
    const std::uint64_t hash = hashModel_HistoryRow(model);
    if (cache.modelStale("history-rows", hash)) {
      changed |= cache.setModel(preview, "history-rows", hash, modelToValue_HistoryRow(model));
    }
  }
  changed |= cache.setBool(preview, "history-filter-scene", source.get_history_filter_scene());
  changed |= cache.setBool(preview, "history-filter-global", source.get_history_filter_global());
  changed |= cache.setNumber(preview, "filesystem-history-subtab", static_cast<double>(source.get_filesystem_history_subtab()));
  if (const auto model = source.get_console_rows()) {
    const std::uint64_t hash = hashModel_ConsoleRow(model);
    if (cache.modelStale("console-rows", hash)) {
      changed |= cache.setModel(preview, "console-rows", hash, modelToValue_ConsoleRow(model));
    }
  }
  changed |= cache.setNumber(preview, "console-selected-index", static_cast<double>(source.get_console_selected_index()));
  changed |= cache.setString(preview, "console-detail-text", source.get_console_detail_text());
  changed |= cache.setString(preview, "console-detail-stack", source.get_console_detail_stack());
  changed |= cache.setBool(preview, "console-collapse", source.get_console_collapse());
  changed |= cache.setBool(preview, "console-clear-on-play", source.get_console_clear_on_play());
  changed |= cache.setBool(preview, "console-error-pause", source.get_console_error_pause());
  changed |= cache.setBool(preview, "console-filter-log", source.get_console_filter_log());
  changed |= cache.setBool(preview, "console-filter-warning", source.get_console_filter_warning());
  changed |= cache.setBool(preview, "console-filter-error", source.get_console_filter_error());
  changed |= cache.setNumber(preview, "console-count-log", static_cast<double>(source.get_console_count_log()));
  changed |= cache.setNumber(preview, "console-count-warning", static_cast<double>(source.get_console_count_warning()));
  changed |= cache.setNumber(preview, "console-count-error", static_cast<double>(source.get_console_count_error()));
  changed |= cache.setString(preview, "console-search-text", source.get_console_search_text());
  changed |= cache.setString(preview, "browser-inline-rename-path", source.get_browser_inline_rename_path());
  changed |= cache.setString(preview, "browser-inline-rename-buffer", source.get_browser_inline_rename_buffer());
  changed |= cache.setBool(preview, "anim-preview-enabled", source.get_anim_preview_enabled());
  changed |= cache.setBool(preview, "anim-preview-playing", source.get_anim_preview_playing());
  changed |= cache.setBool(preview, "anim-preview-pause-enabled", source.get_anim_preview_pause_enabled());
  changed |= cache.setBool(preview, "anim-preview-stop-enabled", source.get_anim_preview_stop_enabled());
  changed |= cache.setBool(preview, "anim-preview-paused", source.get_anim_preview_paused());
  changed |= cache.setBool(preview, "anim-preview-looping", source.get_anim_preview_looping());
  changed |= cache.setNumber(preview, "anim-preview-time-scale", static_cast<double>(source.get_anim_preview_time_scale()));
  changed |= cache.setString(preview, "anim-preview-time-scale-text", source.get_anim_preview_time_scale_text());
  changed |= cache.setNumber(preview, "anim-preview-playhead", static_cast<double>(source.get_anim_preview_playhead()));
  changed |= cache.setNumber(preview, "anim-preview-clip-length", static_cast<double>(source.get_anim_preview_clip_length()));
  changed |= cache.setString(preview, "anim-preview-clip-name", source.get_anim_preview_clip_name());
  changed |= cache.setString(preview, "anim-preview-clock-text", source.get_anim_preview_clock_text());
  if (const auto model = source.get_anim_preview_fire_clips()) {
    const std::uint64_t hash = hashModel_string(model);
    if (cache.modelStale("anim-preview-fire-clips", hash)) {
      changed |= cache.setModel(preview, "anim-preview-fire-clips", hash, modelToValue_string(model));
    }
  }
  changed |= cache.setString(preview, "anim-preview-fire-target", source.get_anim_preview_fire_target());
  changed |= cache.setBool(preview, "anim-preview-in-cine", source.get_anim_preview_in_cine());
  changed |= cache.setBool(preview, "anim-preview-input-suppressed", source.get_anim_preview_input_suppressed());
  if (const auto model = source.get_anim_preview_anatomy_rows()) {
    const std::uint64_t hash = hashModel_ClipAnatomyRow(model);
    if (cache.modelStale("anim-preview-anatomy-rows", hash)) {
      changed |= cache.setModel(preview, "anim-preview-anatomy-rows", hash, modelToValue_ClipAnatomyRow(model));
    }
  }
  changed |= cache.setString(preview, "anim-preview-anatomy-filter", source.get_anim_preview_anatomy_filter());
  return changed;
}

bool push_ProjectManagerWindow(const ::BlunderPm::ProjectManagerWindow& source,
    slint::interpreter::ComponentInstance& preview, PreviewBindCache& cache) {
  bool changed = false;
  if (const auto model = source.get_projects()) {
    const std::uint64_t hash = hashModel_ProjectRow(model);
    if (cache.modelStale("projects", hash)) {
      changed |= cache.setModel(preview, "projects", hash, modelToValue_ProjectRow(model));
    }
  }
  changed |= cache.setNumber(preview, "selected-index", static_cast<double>(source.get_selected_index()));
  changed |= cache.setString(preview, "status-text", source.get_status_text());
  changed |= cache.setBool(preview, "create-dialog-visible", source.get_create_dialog_visible());
  changed |= cache.setString(preview, "create-name", source.get_create_name());
  changed |= cache.setString(preview, "create-path", source.get_create_path());
  changed |= cache.setBool(preview, "create-folder", source.get_create_folder());
  changed |= cache.setBool(preview, "import-dialog-visible", source.get_import_dialog_visible());
  changed |= cache.setString(preview, "import-path", source.get_import_path());
  return changed;
}

bool push_PlayerHudWindow(const ::BlunderPlayerHud::PlayerHudWindow& source,
    slint::interpreter::ComponentInstance& preview, PreviewBindCache& cache) {
  bool changed = false;
  changed |= cache.setImage(preview, "viewport-image", source.get_viewport_image());
  changed |= cache.setBool(preview, "viewport-image-ready", source.get_viewport_image_ready());
  changed |= cache.setBool(preview, "frame-timing-hud-visible", source.get_frame_timing_hud_visible());
  changed |= cache.setNumber(preview, "hud-fps", static_cast<double>(source.get_hud_fps()));
  changed |= cache.setString(preview, "hud-cpu-text", source.get_hud_cpu_text());
  changed |= cache.setString(preview, "hud-gpu-text", source.get_hud_gpu_text());
  changed |= cache.setNumber(preview, "hud-instance-count", static_cast<double>(source.get_hud_instance_count()));
  changed |= cache.setNumber(preview, "hud-light-count", static_cast<double>(source.get_hud_light_count()));
  changed |= cache.setNumber(preview, "hud-batch-count", static_cast<double>(source.get_hud_batch_count()));
  changed |= cache.setNumber(preview, "hud-draw-count", static_cast<double>(source.get_hud_draw_count()));
  changed |= cache.setBool(preview, "hud-gpu-unreliable", source.get_hud_gpu_unreliable());
  if (const auto model = source.get_hud_passes()) {
    const std::uint64_t hash = hashModel_FrameTimingPassRow(model);
    if (cache.modelStale("hud-passes", hash)) {
      changed |= cache.setModel(preview, "hud-passes", hash, modelToValue_FrameTimingPassRow(model));
    }
  }
  changed |= cache.setBool(preview, "shell-start-visible", source.get_shell_start_visible());
  changed |= cache.setBool(preview, "shell-pause-visible", source.get_shell_pause_visible());
  changed |= cache.setBool(preview, "shell-settings-visible", source.get_shell_settings_visible());
  changed |= cache.setBool(preview, "shell-continue-enabled", source.get_shell_continue_enabled());
  changed |= cache.setString(preview, "shell-subtitle", source.get_shell_subtitle());
  changed |= cache.setBool(preview, "shell-subtitle-visible", source.get_shell_subtitle_visible());
  changed |= cache.setNumber(preview, "shell-cursor-x", static_cast<double>(source.get_shell_cursor_x()));
  changed |= cache.setNumber(preview, "shell-cursor-y", static_cast<double>(source.get_shell_cursor_y()));
  changed |= cache.setNumber(preview, "shell-cursor-frame", static_cast<double>(source.get_shell_cursor_frame()));
  changed |= cache.setString(preview, "tr-title", source.get_tr_title());
  changed |= cache.setString(preview, "tr-new-game", source.get_tr_new_game());
  changed |= cache.setString(preview, "tr-continue", source.get_tr_continue());
  changed |= cache.setString(preview, "tr-settings", source.get_tr_settings());
  changed |= cache.setString(preview, "tr-quit", source.get_tr_quit());
  changed |= cache.setString(preview, "tr-paused", source.get_tr_paused());
  changed |= cache.setString(preview, "tr-resume", source.get_tr_resume());
  changed |= cache.setString(preview, "tr-save", source.get_tr_save());
  changed |= cache.setString(preview, "tr-load", source.get_tr_load());
  changed |= cache.setString(preview, "tr-quit-to-menu", source.get_tr_quit_to_menu());
  changed |= cache.setString(preview, "tr-save-and-quit", source.get_tr_save_and_quit());
  changed |= cache.setString(preview, "tr-window-mode", source.get_tr_window_mode());
  changed |= cache.setString(preview, "tr-resolution", source.get_tr_resolution());
  changed |= cache.setString(preview, "tr-auto-save", source.get_tr_auto_save());
  changed |= cache.setString(preview, "tr-dof", source.get_tr_dof());
  changed |= cache.setString(preview, "tr-vol-master", source.get_tr_vol_master());
  changed |= cache.setString(preview, "tr-vol-music", source.get_tr_vol_music());
  changed |= cache.setString(preview, "tr-vol-ambience", source.get_tr_vol_ambience());
  changed |= cache.setString(preview, "tr-vol-sfx", source.get_tr_vol_sfx());
  changed |= cache.setString(preview, "tr-vol-ui", source.get_tr_vol_ui());
  changed |= cache.setString(preview, "tr-apply", source.get_tr_apply());
  changed |= cache.setString(preview, "tr-reset", source.get_tr_reset());
  changed |= cache.setString(preview, "tr-back", source.get_tr_back());
  changed |= cache.setString(preview, "tr-on", source.get_tr_on());
  changed |= cache.setString(preview, "tr-off", source.get_tr_off());
  changed |= cache.setString(preview, "tr-window-windowed", source.get_tr_window_windowed());
  changed |= cache.setString(preview, "tr-window-borderless", source.get_tr_window_borderless());
  changed |= cache.setString(preview, "tr-window-fullscreen", source.get_tr_window_fullscreen());
  changed |= cache.setString(preview, "tr-controls-action", source.get_tr_controls_action());
  changed |= cache.setString(preview, "settings-window-mode", source.get_settings_window_mode());
  changed |= cache.setNumber(preview, "settings-resolution-x", static_cast<double>(source.get_settings_resolution_x()));
  changed |= cache.setNumber(preview, "settings-resolution-y", static_cast<double>(source.get_settings_resolution_y()));
  changed |= cache.setBool(preview, "settings-auto-save", source.get_settings_auto_save());
  changed |= cache.setBool(preview, "settings-dof", source.get_settings_dof());
  changed |= cache.setNumber(preview, "settings-master-volume", static_cast<double>(source.get_settings_master_volume()));
  changed |= cache.setNumber(preview, "settings-music-volume", static_cast<double>(source.get_settings_music_volume()));
  changed |= cache.setNumber(preview, "settings-ambience-volume", static_cast<double>(source.get_settings_ambience_volume()));
  changed |= cache.setNumber(preview, "settings-sfx-volume", static_cast<double>(source.get_settings_sfx_volume()));
  changed |= cache.setNumber(preview, "settings-ui-volume", static_cast<double>(source.get_settings_ui_volume()));
  return changed;
}

bool pushOneWayPreview(
    const std::filesystem::path& instance_path,
    slint::interpreter::ComponentInstance& preview,
    PreviewBindCache& cache,
    const MainEditorWindow* editor,
    const ::BlunderPm::ProjectManagerWindow* projects,
    const ::BlunderPlayerHud::PlayerHudWindow* hud,
    const FloatingPanelWindow* floating) {
  const std::string file = instance_path.filename().string();
  if (file != cache.boundFile()) {
    cache.clear();
    cache.setBoundFile(file);
  }
  if (file == "editor_window.slint") {
    if (editor == nullptr) {
      return false;
    }
    return push_MainEditorWindow(*editor, preview, cache);
  }
  if (file == "floating_panel_window.slint") {
    if (floating == nullptr) {
      return false;
    }
    return push_FloatingPanelWindow(*floating, preview, cache);
  }
  if (file == "project_manager.slint") {
    if (projects == nullptr) {
      return false;
    }
    return push_ProjectManagerWindow(*projects, preview, cache);
  }
  if (file == "player_hud_window.slint") {
    if (hud == nullptr) {
      return false;
    }
    return push_PlayerHudWindow(*hud, preview, cache);
  }
  return false;
}
