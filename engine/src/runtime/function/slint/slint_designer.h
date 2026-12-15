#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Blunder {

// One plain-pixel length already written on an element, or a length that is
// shown and left unchanged (expression, percent, theme, custom property).
struct DesignLength {
  std::string name;
  bool plain_px{false};
  double px{0.0};
  std::string text;
  std::size_t value_begin{0};
  std::size_t value_end{0};
};

struct DesignNode {
  int id{0};
  int parent{-1};
  int depth{0};
  std::string kind;
  std::string name;
  std::string label;
  bool layout{false};
  std::size_t body_open{0};
  std::size_t body_close{0};
  std::vector<DesignLength> lengths;
};

struct DesignDocument {
  bool ok{false};
  std::vector<DesignNode> nodes;
};

struct DesignEdit {
  bool applied{false};
  std::string source;
  DesignDocument document;
  int selected{-1};
};

DesignDocument parseDesignDocument(std::string_view source);

// Player HUD is not hot-refreshed. Every other editor source file is.
// The designer does not use this to decide what it may open.
bool designFileIsEditor(std::string_view filename);

// True for editor UI sources, including editor_window.slint,
// floating_panel_window.slint, project_manager.slint, and the other panels.
// The designer must not open or write these. Hot refresh is unchanged.
bool designFileIsEditorUi(std::string_view filename);

// An empty Window with no children.
std::string designEmptyPageSource();

// Rectangle, Text, YogaColumn, and YogaRow. Older pages may still contain
// VerticalLayout and HorizontalLayout; those are placed by Yoga too.
// The editor control library stays hidden on every file.
std::vector<std::string> designLibrary(std::string_view filename);

// Compile-only copy. Layout nodes become Rectangles and children receive
// x/y from Yoga. The stored page is unchanged.
std::string placeDesignSource(std::string_view source, float page_width, float page_height);

std::vector<int> designNodePath(const DesignDocument& document, int node);
int designNodeAt(const DesignDocument& document, const std::vector<int>& path);

// Writes one plain px value. Min 0. Expressions and other non-plain values are refused.
DesignEdit setDesignLength(std::string source, int node, int slot, double px);

// Parses a confirmed number. Empty or non-numeric text is refused. Negatives clamp to 0.
bool parseDesignNumber(std::string_view text, double& px);

// Inserts one runtime element into the selected layout, or the Window when that
// selection is not a layout. Refuses editor UI files.
DesignEdit insertDesignElement(std::string source, std::string_view filename, int selected_node,
                               std::string_view kind);

// True when the file on disk is no longer the baseline this edit started from.
bool designDiskChanged(std::string_view baseline, std::string_view disk);

}  // namespace Blunder
