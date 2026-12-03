#pragma once

#include "runtime/function/ui/layout/yoga_surfaces.h"

#include <slint.h>

#include <memory>
#include <vector>

namespace Blunder {

template <typename Place>
std::shared_ptr<slint::VectorModel<Place>> yogaPlaceModel(const std::vector<YogaFrame>& frames) {
  auto model = std::make_shared<slint::VectorModel<Place>>();
  for (const YogaFrame& frame : frames) {
    Place place{};
    place.x = frame.x;
    place.y = frame.y;
    place.width = frame.width;
    place.height = frame.height;
    model->push_back(place);
  }
  return model;
}

template <typename Row>
void writeHierarchyPlaces(Row& row, float row_width, float y, int depth, int icon_count) {
  const HierarchyRowPlaces placed = layoutHierarchyRow(row_width, depth, icon_count, y);
  row.row_y = placed.y;
  row.row_height = placed.height;
  row.chevron_x = placed.chevron_x;
  row.checkbox_x = placed.checkbox_x;
  row.label_x = placed.label_x;
  row.label_width = placed.label_width;
  row.icon_x = placed.icon_x;
  row.icon_stride = placed.icon_stride;
  row.gutter_stride = placed.gutter_stride;
}

template <typename Row>
void writeDesignRowPlace(Row& row, float y, float height) {
  row.row_y = y;
  row.row_height = height;
}

template <typename Row>
void writeLengthPlace(Row& row, const LengthRowPlaces& placed) {
  row.row_y = placed.y;
  row.row_height = placed.height;
  row.field_x = placed.field_x;
  row.field_y = placed.field_y;
  row.field_width = placed.field_width;
  row.handle_x = placed.handle_x;
  row.handle_width = placed.handle_width;
}

}  // namespace Blunder
