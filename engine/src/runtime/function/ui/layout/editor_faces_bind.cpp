#include "runtime/function/ui/layout/editor_faces_bind.h"

#include "editor_window.h"
#include "project_manager.h"
#include "runtime/function/ui/layout/yoga_surfaces.h"

#include <string>
#include <vector>

namespace Blunder {
namespace {

#include "runtime/function/ui/layout/yoga_recipes_gen.inc"

template <typename Place>
Place makePlace(const YogaFrame& frame) {
  Place place{};
  place.x = frame.x;
  place.y = frame.y;
  place.width = frame.width;
  place.height = frame.height;
  return place;
}

template <typename Place, typename ButtonFaceT>
ButtonFaceT makeButton(const YogaButtonFace& face) {
  ButtonFaceT out{};
  out.width = face.width;
  out.height = face.height;
  out.icon = makePlace<Place>(face.icon);
  out.label = makePlace<Place>(face.label);
  out.extra = makePlace<Place>(face.extra);
  return out;
}

template <typename Place, typename FieldRowT>
FieldRowT makeField(const YogaFieldRow& row) {
  FieldRowT out{};
  out.label = makePlace<Place>(row.label);
  out.extra = makePlace<Place>(row.extra);
  out.field = makePlace<Place>(row.field);
  out.inner = makePlace<Place>(row.inner);
  out.trail = makePlace<Place>(row.trail);
  return out;
}

std::vector<int> readFlags(const std::shared_ptr<slint::Model<bool>>& model) {
  std::vector<int> out;
  if (!model) {
    return out;
  }
  out.reserve(model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    const auto value = model->row_data(i);
    out.push_back(value.has_value() && *value ? 1 : 0);
  }
  return out;
}

std::vector<int> readCounts(const std::shared_ptr<slint::Model<int>>& model) {
  std::vector<int> out;
  if (!model) {
    return out;
  }
  out.reserve(model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    const auto value = model->row_data(i);
    out.push_back(value.has_value() ? *value : 0);
  }
  return out;
}

const YogaRecipeNode* recipeFor(int kind, int& count) {
  count = 0;
  const YogaRecipeNode* nodes = nullptr;
  switch (kind) {
    case 1: nodes = k_yoga_recipe_1; count = 15; break;
    case 2: nodes = k_yoga_recipe_2; count = 11; break;
    case 3: nodes = k_yoga_recipe_3; count = 3; break;
    case 4: nodes = k_yoga_recipe_4; count = 6; break;
    case 5: nodes = k_yoga_recipe_5; count = 28; break;
    case 6: nodes = k_yoga_recipe_6; count = 46; break;
    case 8: nodes = k_yoga_recipe_8; count = 68; break;
    case 10: nodes = k_yoga_recipe_10; count = 301; break;
    default: break;
  }
  return nodes;
}

template <typename Place>
std::shared_ptr<slint::Model<Place>> placeModel(const std::vector<YogaFrame>& frames) {
  auto model = std::make_shared<slint::VectorModel<Place>>();
  for (const YogaFrame& frame : frames) {
    model->push_back(makePlace<Place>(frame));
  }
  return model;
}

template <typename Place, typename ButtonFaceT, typename FieldRowT, typename Faces>
void bindFaceCallbacks(Faces& faces) {
  faces.on_button_face([](const slint::SharedString& text, bool icon, float box_w, float box_h,
                           float pad) {
    return makeButton<Place, ButtonFaceT>(
        layoutButtonFace(box_w, box_h, std::string(text), icon, pad));
  });
  faces.on_field_row([](float width, float height, float label_w, float extra_w, float gap,
                        float pad) {
    return makeField<Place, FieldRowT>(layoutFieldRow(width, height, label_w, extra_w, gap, pad));
  });
  faces.on_chip_face([](const slint::SharedString& label, int count, float box_w, float box_h) {
    return makeButton<Place, ButtonFaceT>(
        layoutChipFace(std::string(label), count, box_w, box_h));
  });
  faces.on_name_cell([](float width, float height, float indent) {
    return makeField<Place, FieldRowT>(layoutFieldRow(width, height, 0.0f, 12.0f, 5.0f, indent));
  });
}

std::vector<float> readFloats(const std::shared_ptr<slint::Model<float>>& model) {
  std::vector<float> out;
  if (!model) {
    return out;
  }
  out.reserve(model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    const auto value = model->row_data(i);
    out.push_back(value.has_value() ? *value : 0.0f);
  }
  return out;
}

std::vector<std::string> readStrings(const std::shared_ptr<slint::Model<slint::SharedString>>& model) {
  std::vector<std::string> out;
  if (!model) {
    return out;
  }
  out.reserve(model->row_count());
  for (std::size_t i = 0; i < model->row_count(); ++i) {
    const auto value = model->row_data(i);
    out.push_back(value.has_value() ? std::string(*value) : std::string());
  }
  return out;
}

template <typename Place, typename Faces>
void bindChrome(Faces& faces) {
  faces.on_column([](float width, std::shared_ptr<slint::Model<float>> heights, float pad,
                     float gap) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutPaddedColumn(width, readFloats(heights), pad, gap));
  });
  faces.on_end_row([](float width, float height, std::shared_ptr<slint::Model<slint::SharedString>> labels,
                      bool align_end) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutEndAlignedButtons(width, height, readStrings(labels), align_end));
  });
  faces.on_color_picker([](float width, bool show_alpha) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutColorPicker(width, show_alpha));
  });
  faces.on_segments([](float width, float height, int count) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutSegmented(width, height, count));
  });
  faces.on_projects([](float width, float height, int count) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutProjectManager(width, height, count));
  });
  faces.on_toolbar([]() -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutToolStrip());
  });
  faces.on_menu([](float width, int count) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutMenuRows(width, count));
  });
  faces.on_canvas([](float width, float height, int node_count, int edge_count,
                     bool dirty) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(layoutAnimationCanvas(width, height, node_count, edge_count, dirty));
  });
  faces.on_card([](float width, float height, int kind, int shape, int prop_count,
                   const slint::SharedString& mesh) -> std::shared_ptr<slint::Model<Place>> {
    return placeModel<Place>(
        layoutAttachmentCard(width, height, kind, shape, prop_count, std::string(mesh)));
  });
}

template <typename Place, typename AxisFaceT, typename Faces>
void bindAxisFace(Faces& faces) {
  faces.on_axis_face([](float width, float height, bool show_label, bool show_unit, bool show_slider) {
    const YogaAxisFace face = layoutAxisFace(width, height, show_label, show_unit, show_slider);
    AxisFaceT out{};
    out.axis = makePlace<Place>(face.axis);
    out.value = makePlace<Place>(face.value);
    out.unit = makePlace<Place>(face.unit);
    out.slider = makePlace<Place>(face.slider);
    out.value_row = makePlace<Place>(face.value_row);
    return out;
  });
}

template <typename Place, typename Faces>
void bindPanelCallback(Faces& faces) {
  faces.on_panel([](int kind, float width, float height, std::shared_ptr<slint::Model<bool>> vis,
                    std::shared_ptr<slint::Model<int>> counts) -> std::shared_ptr<slint::Model<Place>> {
    int count = 0;
    const YogaRecipeNode* nodes = recipeFor(kind, count);
    if (nodes == nullptr || count <= 0) {
      return std::make_shared<slint::VectorModel<Place>>();
    }
    const float used_h = kind == 3 ? 28.0f : height;
    const std::vector<YogaFrame> frames =
        layoutRecipe(nodes, count, width, used_h, readFlags(vis), readCounts(counts));
    return placeModel<Place>(frames);
  });
}

}  // namespace

void installEditorFaces(MainEditorWindow& ui) {
  auto& faces = ui.global<EditorFaces>();
  bindFaceCallbacks<YogaPlace, ButtonFace, FieldRow>(faces);
  bindAxisFace<YogaPlace, AxisFace>(faces);
  bindChrome<YogaPlace>(faces);
  bindPanelCallback<YogaPlace>(faces);
  faces.set_epoch(faces.get_epoch() + 1);
}

void installEditorFaces(FloatingPanelWindow& ui) {
  auto& faces = ui.global<EditorFaces>();
  bindFaceCallbacks<YogaPlace, ButtonFace, FieldRow>(faces);
  bindAxisFace<YogaPlace, AxisFace>(faces);
  bindChrome<YogaPlace>(faces);
  bindPanelCallback<YogaPlace>(faces);
  faces.set_epoch(faces.get_epoch() + 1);
}

void installEditorFaces(BlunderPm::ProjectManagerWindow& ui) {
  auto& faces = ui.global<BlunderPm::EditorFaces>();
  bindFaceCallbacks<BlunderPm::YogaPlace, BlunderPm::ButtonFace, BlunderPm::FieldRow>(faces);
  bindChrome<BlunderPm::YogaPlace>(faces);
  faces.set_epoch(faces.get_epoch() + 1);
}

}  // namespace Blunder
