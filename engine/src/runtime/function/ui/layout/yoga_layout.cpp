#include "runtime/function/ui/layout/yoga_layout.h"

#include <yoga/Yoga.h>

#include <cmath>
#include <vector>

namespace Blunder {
namespace {

bool isAuto(float value) { return !std::isfinite(value); }

void applySpec(YGNodeRef node, const YogaSpec& spec) {
  if (isAuto(spec.width)) {
    YGNodeStyleSetWidthAuto(node);
  } else {
    YGNodeStyleSetWidth(node, spec.width);
  }
  if (isAuto(spec.height)) {
    YGNodeStyleSetHeightAuto(node);
  } else {
    YGNodeStyleSetHeight(node, spec.height);
  }
  if (!isAuto(spec.min_width)) {
    YGNodeStyleSetMinWidth(node, spec.min_width);
  }
  if (!isAuto(spec.min_height)) {
    YGNodeStyleSetMinHeight(node, spec.min_height);
  }
  YGNodeStyleSetFlexGrow(node, spec.flex_grow);
  YGNodeStyleSetFlexShrink(node, spec.flex_shrink);
  YGNodeStyleSetFlexDirection(node, spec.direction == YogaDirection::row ? YGFlexDirectionRow
                                                                        : YGFlexDirectionColumn);
  YGJustify justify = YGJustifyFlexStart;
  if (spec.justify == YogaJustify::center) {
    justify = YGJustifyCenter;
  } else if (spec.justify == YogaJustify::end) {
    justify = YGJustifyFlexEnd;
  }
  YGNodeStyleSetJustifyContent(node, justify);
  YGAlign align = YGAlignStretch;
  if (spec.align == YogaItemAlign::center) {
    align = YGAlignCenter;
  } else if (spec.align == YogaItemAlign::start) {
    align = YGAlignFlexStart;
  }
  YGNodeStyleSetAlignItems(node, align);
  if (spec.padding_left != 0.0f) {
    YGNodeStyleSetPadding(node, YGEdgeLeft, spec.padding_left);
  }
  if (spec.padding_right != 0.0f) {
    YGNodeStyleSetPadding(node, YGEdgeRight, spec.padding_right);
  }
  if (spec.padding_top != 0.0f) {
    YGNodeStyleSetPadding(node, YGEdgeTop, spec.padding_top);
  }
  if (spec.padding_bottom != 0.0f) {
    YGNodeStyleSetPadding(node, YGEdgeBottom, spec.padding_bottom);
  }
  if (spec.margin_top != 0.0f) {
    YGNodeStyleSetMargin(node, YGEdgeTop, spec.margin_top);
  }
  if (spec.gap != 0.0f) {
    YGNodeStyleSetGap(node, YGGutterAll, spec.gap);
  }
  if (spec.wrap) {
    YGNodeStyleSetFlexWrap(node, YGWrapWrap);
  }
}

void freeUnattached(std::vector<YGNodeRef>& nodes) {
  for (std::size_t i = nodes.size(); i > 0; --i) {
    YGNodeRef node = nodes[i - 1];
    if (node != nullptr && YGNodeGetOwner(node) == nullptr) {
      YGNodeFreeRecursive(node);
      nodes[i - 1] = nullptr;
    }
  }
}

}  // namespace

std::vector<YogaFrame> layoutYoga(const std::vector<YogaSpec>& specs) {
  std::vector<YogaFrame> frames(specs.size());
  if (specs.empty() || specs[0].parent != -1) {
    return frames;
  }
  YGConfigRef config = YGConfigNew();
  if (config == nullptr) {
    return frames;
  }
  YGConfigSetPointScaleFactor(config, 0.0f);
  std::vector<YGNodeRef> nodes(specs.size(), nullptr);
  for (std::size_t i = 0; i < specs.size(); ++i) {
    nodes[i] = YGNodeNewWithConfig(config);
    if (nodes[i] == nullptr) {
      freeUnattached(nodes);
      YGConfigFree(config);
      return frames;
    }
    applySpec(nodes[i], specs[i]);
  }
  for (std::size_t i = 1; i < specs.size(); ++i) {
    const int parent = specs[i].parent;
    if (parent < 0 || static_cast<std::size_t>(parent) >= i || nodes[parent] == nullptr) {
      freeUnattached(nodes);
      YGConfigFree(config);
      return std::vector<YogaFrame>(specs.size());
    }
    YGNodeInsertChild(nodes[parent], nodes[i], YGNodeGetChildCount(nodes[parent]));
  }
  YGNodeCalculateLayout(nodes[0], YGUndefined, YGUndefined, YGDirectionLTR);
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    frames[i].x = YGNodeLayoutGetLeft(nodes[i]);
    frames[i].y = YGNodeLayoutGetTop(nodes[i]);
    frames[i].width = YGNodeLayoutGetWidth(nodes[i]);
    frames[i].height = YGNodeLayoutGetHeight(nodes[i]);
  }
  YGNodeFreeRecursive(nodes[0]);
  YGConfigFree(config);
  return frames;
}

}  // namespace Blunder
