#pragma once

#include <cstdint>
#include <limits>
#include <vector>

namespace Blunder {

// Quiet NaN. Yoga treats this as an undefined style size.
inline constexpr float k_yoga_auto = std::numeric_limits<float>::quiet_NaN();

enum class YogaDirection : std::uint8_t { column, row };
enum class YogaJustify : std::uint8_t { start, center, end };
enum class YogaItemAlign : std::uint8_t { stretch, center, start };

// One node in a tree that Facebook Yoga lays out.
// specs[0] is the root. Every other parent index is an earlier spec.
struct YogaSpec {
  int parent{-1};
  YogaDirection direction{YogaDirection::column};
  YogaJustify justify{YogaJustify::start};
  YogaItemAlign align{YogaItemAlign::stretch};
  float width{k_yoga_auto};
  float height{k_yoga_auto};
  float min_width{k_yoga_auto};
  float min_height{k_yoga_auto};
  float flex_grow{0.0f};
  float flex_shrink{0.0f};
  float padding_left{0.0f};
  float padding_right{0.0f};
  float padding_top{0.0f};
  float padding_bottom{0.0f};
  float margin_top{0.0f};
  float gap{0.0f};
  bool wrap{false};
};

// Parent-relative box from YGNodeCalculateLayout.
struct YogaFrame {
  float x{0.0f};
  float y{0.0f};
  float width{0.0f};
  float height{0.0f};
};

std::vector<YogaFrame> layoutYoga(const std::vector<YogaSpec>& specs);

}  // namespace Blunder
