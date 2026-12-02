#pragma once

#include "runtime/function/ui/layout/yoga_layout.h"

#include <string>
#include <string_view>
#include <vector>

namespace Blunder {

// Indices match editor_window.slint shell-places.
struct EditorShellSlots {
  static constexpr int window = 0;
  static constexpr int app_bar = 1;
  static constexpr int dock_host = 2;
  static constexpr int wordmark = 3;
  static constexpr int word_gap = 4;
  static constexpr int save = 5;
  static constexpr int undo = 6;
  static constexpr int redo = 7;
  static constexpr int save_as = 8;
  static constexpr int spacer_left = 9;
  static constexpr int play_group = 10;
  static constexpr int spacer_right = 11;
  static constexpr int view_button = 12;
  static constexpr int play = 13;
  static constexpr int pause = 14;
  static constexpr int reload = 15;
  static constexpr int stop = 16;
  static constexpr int menu_panel = 17;
  static constexpr int menu_row0 = 18;
  static constexpr int menu_rows = 8;
  static constexpr int count = menu_row0 + menu_rows;
};

// Indices match slint_preview_panel.slint places.
struct PreviewSlots {
  static constexpr int panel = 0;
  static constexpr int list_column = 1;
  static constexpr int rule_left = 2;
  static constexpr int canvas = 3;
  static constexpr int rule_right = 4;
  static constexpr int inspector = 5;
  static constexpr int header = 6;
  static constexpr int rule_after_header = 7;
  static constexpr int file_list = 8;
  static constexpr int rule_after_files = 9;
  static constexpr int hierarchy_label = 10;
  static constexpr int hierarchy_list = 11;
  static constexpr int rule_before_library = 12;
  static constexpr int library = 13;
  static constexpr int header_title = 14;
  static constexpr int header_new = 15;
  static constexpr int header_save = 16;
  static constexpr int inspector_title = 17;
  static constexpr int inspector_rule = 18;
  static constexpr int length_list = 19;
  static constexpr int dialog_card = 20;
  static constexpr int dialog_text = 21;
  static constexpr int dialog_save = 22;
  static constexpr int dialog_discard = 23;
  static constexpr int count = 24;
};

struct HierarchyChromeSlots {
  static constexpr int header = 0;
  static constexpr int tree = 1;
  static constexpr int header_icon = 2;
  static constexpr int header_label = 3;
  static constexpr int count = 4;
};

struct HierarchyRowPlaces {
  float y{0.0f};
  float height{22.0f};
  float chevron_x{0.0f};
  float checkbox_x{0.0f};
  float label_x{0.0f};
  float label_width{0.0f};
  float icon_x{0.0f};
  float icon_stride{18.0f};
  float gutter_stride{18.0f};
};

struct LengthRowPlaces {
  float y{0.0f};
  float height{36.0f};
  float field_x{0.0f};
  float field_y{0.0f};
  float field_width{0.0f};
  float handle_x{0.0f};
  float handle_width{0.0f};
};

struct FrameTimingLayout {
  YogaFrame box{};
  std::vector<YogaFrame> lines;
  std::vector<YogaFrame> passes;
};

struct HudStartSlots {
  // Continue, New Game, Settings, Credits, Quit.
  static constexpr int button0 = 0;
  static constexpr int count = 5;
};

struct HudPauseSlots {
  /// "Paused." label. Not a button.
  static constexpr int title = 0;
  static constexpr int button0 = 1;
  static constexpr int count = 7;
};

// Indices are the player HUD settings-places slots. Tab content is filled for
// the visible tab only; Apply and Back stay at the end of that column.
struct HudSettingsSlots {
  static constexpr int title = 0;
  static constexpr int tab_general = 1;
  static constexpr int tab_graphics = 2;
  static constexpr int tab_sounds = 3;
  static constexpr int tab_controls = 4;
  static constexpr int auto_save = 5;
  static constexpr int window_label = 6;
  static constexpr int window_button = 7;
  static constexpr int shadow_label = 8;
  static constexpr int shadow_button = 9;
  static constexpr int dof = 10;
  static constexpr int aa = 11;
  static constexpr int volume0 = 12;
  static constexpr int bass_cut = 32;
  static constexpr int freq_label = 33;
  static constexpr int freq_minus = 34;
  static constexpr int freq_value = 35;
  static constexpr int freq_plus = 36;
  static constexpr int mono = 37;
  static constexpr int mouse_label = 38;
  static constexpr int mouse_minus = 39;
  static constexpr int mouse_value = 40;
  static constexpr int mouse_plus = 41;
  static constexpr int apply = 42;
  static constexpr int back = 43;
  static constexpr int resolution_label = 44;
  static constexpr int resolution_button = 45;
  static constexpr int move_label = 46;
  static constexpr int pause_label = 47;
  static constexpr int bark_label = 48;
  static constexpr int count = 49;
};

// Fixed chrome heights shared with editor_theme.slint and DockChromeMetrics.
inline constexpr float k_yoga_app_bar_height = 48.0f;
inline constexpr float k_yoga_dock_chrome = 32.0f;
inline constexpr float k_yoga_pane_min = 120.0f;
inline constexpr float k_yoga_preview_list_width = 200.0f;
inline constexpr float k_yoga_preview_inspector_width = 220.0f;
inline constexpr float k_yoga_row_height = 22.0f;

std::vector<YogaFrame> layoutEditorShell(float window_w, float window_h);
std::vector<YogaFrame> layoutFloatChrome(float width, float height);
std::vector<YogaFrame> layoutPreviewPanel(float panel_w, float panel_h, int library_count);
std::vector<YogaFrame> layoutLibraryRows(int library_count, float width);
std::vector<YogaFrame> layoutStackedRows(int count, float row_height, float width);
std::vector<YogaFrame> layoutHierarchyChrome(float panel_w, float panel_h);
HierarchyRowPlaces layoutHierarchyRow(float row_width, int depth, int icon_count, float y);
std::vector<LengthRowPlaces> layoutLengthRows(float content_width, const std::vector<bool>& plain);
FrameTimingLayout layoutFrameTiming(bool unreliable, int pass_count);
std::vector<YogaFrame> layoutHudSettingsTab(float window_w, float window_h, int tab);
std::vector<YogaFrame> layoutHudStart(float window_w, float window_h);
std::vector<YogaFrame> layoutHudPause(float window_w, float window_h);
std::vector<YogaFrame> layoutHudSettings(float window_w, float window_h);

// Hug width plus the icon and label boxes inside a button. box_w <= 1 means hug.
struct YogaButtonFace {
  float width{0.0f};
  float height{0.0f};
  YogaFrame icon{};
  YogaFrame label{};
  YogaFrame extra{};
};

// label / extra / field are parent-relative. inner and trail are also parent-relative.
struct YogaFieldRow {
  YogaFrame label{};
  YogaFrame extra{};
  YogaFrame field{};
  YogaFrame inner{};
  YogaFrame trail{};
};

struct YogaAxisFace {
  YogaFrame axis{};
  YogaFrame value{};
  YogaFrame unit{};
  YogaFrame slider{};
  YogaFrame value_row{};
};

// One node of a panel tree. layoutRecipe runs Facebook Yoga on it.
// parent -1 is a root. template_root nodes are their own tree; their frames stay
// parent-relative so a repeated row can place children from them.
// width_mode / height_mode: 0 fixed, 1 auto, 2 flex, 3 count * row_h.
struct YogaRecipeNode {
  int parent{-1};
  int slot{0};
  int direction{0};
  int justify{0};
  int align_items{0};
  int width_mode{1};
  int height_mode{1};
  float width{0.0f};
  float height{0.0f};
  float min_width{0.0f};
  float min_height{0.0f};
  float grow{0.0f};
  float shrink{0.0f};
  float pad_l{0.0f};
  float pad_r{0.0f};
  float pad_t{0.0f};
  float pad_b{0.0f};
  float spacing{0.0f};
  int vis{-1};
  int count{-1};
  float row_h{0.0f};
  int template_root{0};
  // Template roots copy this output slot's width before they are measured.
  int measure_from{-1};
};

YogaButtonFace layoutButtonFace(float box_w, float box_h, std::string_view text, bool has_icon,
                                 float pad);
YogaFieldRow layoutFieldRow(float width, float height, float label_w, float extra_w, float gap,
                             float pad);
YogaAxisFace layoutAxisFace(float width, float height, bool show_label, bool show_unit,
                             bool show_slider);
YogaButtonFace layoutChipFace(std::string_view label, int count, float box_w, float box_h);
std::vector<YogaFrame> layoutRecipe(const YogaRecipeNode* nodes, int node_count, float panel_w,
                                    float panel_h, const std::vector<int>& vis,
                                    const std::vector<int>& counts);
std::vector<YogaFrame> layoutBrowserGrid(float width, int count, float thumb, bool details);
std::vector<YogaFrame> layoutBrowserCrumbs(float width, const std::vector<float>& text_widths);
std::vector<YogaFrame> layoutBrowserTreeRow(float width, int depth);

// frames[0] is the padded column. Later frames are the children, parent-relative.
// A non-positive child height is omitted and does not take a gap.
std::vector<YogaFrame> layoutPaddedColumn(float width, const std::vector<float>& heights, float pad,
                                          float gap);
// One frame per label, parent-relative to a row of `width`. align_end packs them to the right.
std::vector<YogaFrame> layoutEndAlignedButtons(float width, float row_h,
                                               const std::vector<std::string>& labels, bool align_end);
// Color picker popup. Index 0 is the column; the rest are documented in color_picker.slint.
std::vector<YogaFrame> layoutColorPicker(float width, bool show_alpha);
// Equal segments inside EditorSegmented. One frame per segment.
std::vector<YogaFrame> layoutSegmented(float width, float height, int count);
// Project manager window. See ProjectSlots.
std::vector<YogaFrame> layoutProjectManager(float width, float height, int project_count);

struct ProjectSlots {
  static constexpr int root = 0;
  static constexpr int bar = 1;
  static constexpr int wordmark = 2;
  static constexpr int title_block = 3;
  static constexpr int title = 4;
  static constexpr int underline = 5;
  static constexpr int rule_top = 6;
  static constexpr int body = 7;
  static constexpr int left = 8;
  static constexpr int actions = 9;
  static constexpr int create = 10;
  static constexpr int import_btn = 11;
  static constexpr int list = 12;
  static constexpr int right = 13;
  static constexpr int open = 14;
  static constexpr int remove = 15;
  static constexpr int rule_bottom = 16;
  static constexpr int status = 17;
  static constexpr int status_text = 18;
  static constexpr int row_box = 19;
  static constexpr int row_stride = 20;
  static constexpr int row_name = 21;
  static constexpr int row_path = 22;
  static constexpr int row_date = 23;
  static constexpr int count = 24;
};

// Transform toolbar. 0 is the strip. 1..3 move/rotate/scale, 4 and 6 are gaps, 5 and 7 are the
// space and gizmo buttons.
struct ToolStripSlots {
  static constexpr int root = 0;
  static constexpr int move = 1;
  static constexpr int rotate = 2;
  static constexpr int scale = 3;
  static constexpr int gap_after_scale = 4;
  static constexpr int space = 5;
  static constexpr int gap_after_space = 6;
  static constexpr int gizmos = 7;
  static constexpr int count = 8;
};

// Animation-tree canvas. Header children are panel-relative. Node kind/id are row-relative.
struct CanvasSlots {
  static constexpr int root = 0;
  static constexpr int header = 1;
  static constexpr int title = 2;
  static constexpr int dirty = 3;
  static constexpr int save = 4;
  static constexpr int close = 5;
  static constexpr int guid = 6;
  static constexpr int nodes_label = 7;
  static constexpr int node_list = 8;
  static constexpr int node_row = 9;
  static constexpr int node_kind = 10;
  static constexpr int node_id = 11;
  static constexpr int node_stride = 12;
  static constexpr int edges_label = 13;
  static constexpr int edge_list = 14;
  static constexpr int edge_row = 15;
  static constexpr int edge_stride = 16;
  static constexpr int count = 17;
};

// Attachment preview card. Header children are header-relative. Rows are content-relative.
// Axis columns are relative to an axis row. Behaviour props repeat from `beh_prop` by `beh_stride`.
struct CardSlots {
  static constexpr int header = 0;
  static constexpr int title = 1;
  static constexpr int pin = 2;
  static constexpr int close = 3;
  static constexpr int rule = 4;
  static constexpr int flick = 5;
  static constexpr int content = 6;
  static constexpr int pos_label = 7;
  static constexpr int pos_row = 8;
  static constexpr int rot_label = 9;
  static constexpr int rot_row = 10;
  static constexpr int scale_label = 11;
  static constexpr int scale_row = 12;
  static constexpr int mesh = 13;
  static constexpr int cam_fov = 14;
  static constexpr int cam_near = 15;
  static constexpr int cam_far = 16;
  static constexpr int cam_main = 17;
  static constexpr int cam_remove = 18;
  static constexpr int light_type = 19;
  static constexpr int light_color = 20;
  static constexpr int light_intensity = 21;
  static constexpr int light_enabled = 22;
  static constexpr int light_range = 23;
  static constexpr int light_remove = 24;
  static constexpr int skel_note = 25;
  static constexpr int skel_remove = 26;
  static constexpr int tree_open = 27;
  static constexpr int tree_remove = 28;
  static constexpr int beh_type = 29;
  static constexpr int beh_prop = 30;
  static constexpr int beh_stride = 31;
  static constexpr int beh_remove = 32;
  static constexpr int mod_type = 33;
  static constexpr int mod_enabled = 34;
  static constexpr int mod_bone = 35;
  static constexpr int mod_remove = 36;
  static constexpr int fog_enabled = 37;
  static constexpr int fog_vol = 38;
  static constexpr int fog_density = 39;
  static constexpr int fog_falloff = 40;
  static constexpr int fog_view = 41;
  static constexpr int fog_albedo = 42;
  static constexpr int fog_g = 43;
  static constexpr int fog_remove = 44;
  static constexpr int col_shape = 45;
  static constexpr int col_body = 46;
  static constexpr int col_layer = 47;
  static constexpr int col_mask = 48;
  static constexpr int col_hx = 49;
  static constexpr int col_hy = 50;
  static constexpr int col_hz = 51;
  static constexpr int col_radius = 52;
  static constexpr int col_cap_r = 53;
  static constexpr int col_cap_h = 54;
  static constexpr int col_remove = 55;
  static constexpr int cct_radius = 56;
  static constexpr int cct_height = 57;
  static constexpr int cct_slope = 58;
  static constexpr int cct_step = 59;
  static constexpr int cct_snap = 60;
  static constexpr int cct_skin = 61;
  static constexpr int cct_mask = 62;
  static constexpr int cct_remove = 63;
  static constexpr int axis0 = 64;
  static constexpr int axis1 = 65;
  static constexpr int axis2 = 66;
  static constexpr int count = 67;
};

std::vector<YogaFrame> layoutToolStrip();
std::vector<YogaFrame> layoutMenuRows(float width, int count);
std::vector<YogaFrame> layoutAnimationCanvas(float width, float height, int node_count,
                                             int edge_count, bool dirty);
std::vector<YogaFrame> layoutAttachmentCard(float width, float height, int kind, int shape,
                                            int prop_count, std::string_view mesh_path);

}  // namespace Blunder
