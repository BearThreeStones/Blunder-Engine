#pragma once

#include "runtime/core/base/core_export.h"

#include "runtime/function/slint/generated/slint_designer_inspector_panel_viewmodel.gen.h"
#include "runtime/function/slint/slint_binding_generator.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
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

// One declared property on a control (`in` / `in-out` / `out` / `private` / plain).
struct DesignProperty {
  std::string name;
  std::string type;
  std::string direction;  // "in", "in-out", "out", "private", or ""
  bool in_out{false};
  bool has_default{false};
  std::string default_value;
  std::size_t stmt_begin{0};
  std::size_t stmt_end{0};
  std::size_t dir_begin{0};
  std::size_t dir_end{0};
  std::size_t type_begin{0};
  std::size_t type_end{0};
  std::size_t name_begin{0};
  std::size_t name_end{0};
  std::size_t default_begin{0};
  std::size_t default_end{0};
};

// The `text:` assignment on a control, if present.
struct DesignText {
  bool present{false};
  bool plain_string{false};
  std::string value;
  std::string raw;
  std::size_t value_begin{0};
  std::size_t value_end{0};
};

struct DesignNode {
  int id{0};
  int parent{-1};
  int depth{0};
  bool is_root{false};
  std::string kind;
  std::string base_kind;
  std::string name;
  std::string label;
  bool layout{false};
  bool flex_row{false};
  std::size_t name_begin{0};
  std::size_t name_end{0};
  std::size_t name_assign_end{0};
  std::size_t kind_begin{0};
  std::size_t kind_end{0};
  std::size_t body_open{0};
  std::size_t body_close{0};
  std::vector<DesignProperty> properties;
  std::vector<DesignLength> lengths;
  std::vector<std::pair<std::size_t, std::size_t>> layout_prop_ranges;
  DesignText text;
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

struct DesignRect {
  int node{-1};
  float x{0.0f};
  float y{0.0f};
  float width{0.0f};
  float height{0.0f};
};

struct DesignCommitResult {
  bool wrote{false};
  bool generated{false};
  std::string error;
  DesignEdit edit;
  SlintGenerationResult generation;
};

using DesignFileWriterFn =
    std::function<bool(const std::filesystem::path&, std::string_view, std::string&)>;
using DesignGeneratorFn = std::function<SlintGenerationResult(const std::filesystem::path&)>;

// Parses any `.slint` component file (Window, Rectangle, panel, or bare component).
BLUNDER_CORE_API DesignDocument parseDesignDocument(std::string_view source);

// Player HUD is not hot-refreshed. Every other editor source file is.
BLUNDER_CORE_API bool designFileIsEditor(std::string_view filename);

// True for built-in editor UI source filenames.
BLUNDER_CORE_API bool designFileIsEditorUi(std::string_view filename);

// An empty Window with no children.
BLUNDER_CORE_API std::string designEmptyPageSource();

// Rectangle, Text, FlexColumn, and FlexRow (emitting FlexboxLayout). Older pages
// may still contain VerticalLayout and HorizontalLayout; those are placed too.
BLUNDER_CORE_API std::vector<std::string> designLibrary(std::string_view filename);

// Compile-only copy. Layout nodes become Rectangles and children receive
// x/y from flexbox placement. The stored file is unchanged.
BLUNDER_CORE_API std::string placeDesignSource(std::string_view source, float page_width, float page_height);

// Computes logical hit-test rectangles for every node in `document`.
BLUNDER_CORE_API std::vector<DesignRect> computeDesignHitRects(const DesignDocument& document, float page_width,
                                              float page_height);

// Returns the deepest control containing `(click_x, click_y)`, or -1 if none.
BLUNDER_CORE_API int hitTestDesignNode(const DesignDocument& document, float page_width, float page_height,
                      float click_x, float click_y);

BLUNDER_CORE_API std::vector<int> designNodePath(const DesignDocument& document, int node);
BLUNDER_CORE_API int designNodeAt(const DesignDocument& document, const std::vector<int>& path);

// Writes one plain px value. Min 0. Expressions and other non-plain values are refused.
BLUNDER_CORE_API DesignEdit setDesignLength(std::string source, int node, int slot, double px);

// Writes or inserts one layout length (`width`, `height`, `x`, `y`, `preferred-width`,
// `preferred-height`) on the selected control. Refuses non-plain existing expressions.
BLUNDER_CORE_API DesignEdit setDesignLayoutLength(std::string source, int node, std::string_view prop_name,
                                 double px);

// Edits the selected control's identifier (`id := Kind`) or root component name.
BLUNDER_CORE_API DesignEdit setDesignControlName(std::string source, int node, std::string_view new_name);

// Edits the selected control's type (`Kind` for children, `inherits <Base>` for root).
BLUNDER_CORE_API DesignEdit setDesignControlType(std::string source, int node, std::string_view new_type);

// Edits one declared property on the selected control: name, type, `in` vs `in-out`, default.
BLUNDER_CORE_API DesignEdit setDesignPropertyName(std::string source, int node, int prop_slot,
                                 std::string_view new_name);
BLUNDER_CORE_API DesignEdit setDesignPropertyType(std::string source, int node, int prop_slot,
                                 std::string_view new_type);
BLUNDER_CORE_API DesignEdit setDesignPropertyDirection(std::string source, int node, int prop_slot, bool is_in_out);
BLUNDER_CORE_API DesignEdit setDesignPropertyDefault(std::string source, int node, int prop_slot,
                                    std::string_view new_default);

// Edits or inserts `text: "...";` on the selected control.
BLUNDER_CORE_API DesignEdit setDesignControlText(std::string source, int node, std::string_view new_text);

// Adds `in property <type> name: default;` or `in-out property <type> name: default;`
// to the selected control.
BLUNDER_CORE_API DesignEdit addDesignProperty(std::string source, int node, std::string_view name,
                             std::string_view type, bool is_in_out,
                             std::string_view default_value);

// Parses a confirmed number. Empty or non-numeric text is refused. Negatives clamp to 0.
BLUNDER_CORE_API bool parseDesignNumber(std::string_view text, double& px);

// Inserts one runtime element into the selected layout, or the root component when that
// selection is not a layout. Works on any open `.slint` file.
BLUNDER_CORE_API DesignEdit insertDesignElement(std::string source, std::string_view filename, int selected_node,
                               std::string_view kind);

// Writes `edit.source` back into `slint_file` and then runs the generator.
// If the edit was not applied or the write fails, the generator is NOT invoked.
BLUNDER_CORE_API DesignCommitResult commitDesignEditAndGenerate(const std::filesystem::path& slint_file,
                                               DesignEdit edit,
                                               const DesignFileWriterFn& writer = {},
                                               const DesignGeneratorFn& generator = {});

// True when the file on disk is no longer the baseline this edit started from.
BLUNDER_CORE_API bool designDiskChanged(std::string_view baseline, std::string_view disk);

// Bitmask of designer inspector fields that should be loaded from parsed `.slint` source
// into the two-way ViewModel on the next refresh. Unset bits preserve user drafts.
enum class DesignInspectorField : std::uint32_t {
  none = 0,
  control_name = 1u << 0,
  control_type = 1u << 1,
  property_name = 1u << 2,
  property_type = 1u << 3,
  property_direction = 1u << 4,
  property_default = 1u << 5,
  property_index = 1u << 6,
  layout_width = 1u << 7,
  layout_height = 1u << 8,
  layout_x = 1u << 9,
  layout_y = 1u << 10,
  control_text = 1u << 11,
  new_prop_drafts = 1u << 12,
  property_all = property_name | property_type | property_direction | property_default |
                 property_index,
  layout_all = layout_width | layout_height | layout_x | layout_y,
  all = control_name | control_type | property_all | layout_all | control_text,
};

constexpr DesignInspectorField operator|(DesignInspectorField a, DesignInspectorField b) {
  return static_cast<DesignInspectorField>(static_cast<std::uint32_t>(a) |
                                           static_cast<std::uint32_t>(b));
}

constexpr DesignInspectorField operator&(DesignInspectorField a, DesignInspectorField b) {
  return static_cast<DesignInspectorField>(static_cast<std::uint32_t>(a) &
                                           static_cast<std::uint32_t>(b));
}

constexpr DesignInspectorField& operator|=(DesignInspectorField& a, DesignInspectorField b) {
  a = a | b;
  return a;
}

constexpr bool designInspectorHasField(DesignInspectorField mask, DesignInspectorField field) {
  return (static_cast<std::uint32_t>(mask) & static_cast<std::uint32_t>(field)) != 0u;
}

BLUNDER_CORE_API DesignInspectorField designInspectorLayoutField(std::string_view field);

struct DesignInspectorSelection {
  bool valid{false};
  bool unsaved{false};
  std::filesystem::path file_path;
  int node{-1};
  std::vector<int> node_path;

  bool operator==(const DesignInspectorSelection&) const = default;
};

struct DesignInspectorSyncState {
  bool initialized{false};
  DesignInspectorSelection loaded_selection{};
  int loaded_property{-1};
  DesignInspectorField pending_refresh{DesignInspectorField::none};

  void requestRefresh(DesignInspectorField fields) { pending_refresh |= fields; }
};

// Synchronizes `vm` from `document` without overwriting uncommitted user drafts.
// Loads all fields when the selection changes, loads selected property fields when the
// selected property changes, and otherwise refreshes only fields marked in `state.pending_refresh`.
BLUNDER_CORE_API void syncDesignerInspectorViewModel(DesignInspectorSyncState& state, const DesignDocument& document,
                                    const DesignInspectorSelection& selection,
                                    int& selected_property, std::string_view inspector_status,
                                    UiGenerated::SlintDesignerInspectorPanelViewModel& vm);

}  // namespace Blunder
