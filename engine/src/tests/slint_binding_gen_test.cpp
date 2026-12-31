#include "runtime/function/slint/generated/ui_bindings.gen.h"
#include "runtime/function/slint/slint_binding_generator.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_failures = 0;

void expect(const char* name, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++g_failures;
  }
}

std::string readText(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream oss;
  oss << in.rdbuf();
  return oss.str();
}

struct FakePlayerHudUi {
  std::string ui_font_family{""};
  float ui_ref_width{3840.0f};
  float ui_ref_height{2160.0f};
  float ui_default_font_size{120.0f};
  float ui_version_font_size{92.0f};
  float ui_credits_title_font_size{240.0f};
  float ui_pause_title_font_size{240.0f};
  float ui_settings_title_font_size{180.0f};
  float ui_settings_label_font_size{96.0f};
  float ui_group_credits_font_size{22.0f};
  float ui_group_credits_scale{1.4f};
  float ui_popup_menu_scale_divisor{2160.0f};
  float ui_menu_left_fraction{0.068f};
  float ui_menu_center_x_fraction{0.0f};
  bool ui_menu_align_center{false};
  float ui_menu_top_fraction{0.4f};
  float ui_menu_separation{25.0f};
  std::uint32_t ui_text_color{0xFF836D48u};
  std::uint32_t ui_hover_color{0xFFF3EADCu};
  std::uint32_t ui_outline_color{0xFF292114u};
  std::uint32_t ui_popup_bg_color{0xFF434343u};
  std::uint32_t ui_pause_scrim_color{0x96C7BFB3u};
  bool viewport_image_ready{false};
  bool frame_timing_hud_visible{false};
  int hud_fps{0};
  std::string hud_cpu_text{"0.00"};
  std::string hud_gpu_text{"0.00"};
  int hud_instance_count{0};
  int hud_light_count{0};
  int hud_batch_count{0};
  int hud_draw_count{0};
  bool hud_gpu_unreliable{false};
  bool shell_start_visible{false};
  bool shell_pause_visible{false};
  bool shell_settings_visible{false};
  bool shell_continue_enabled{false};
  bool shell_can_save{false};
  std::string shell_subtitle;
  bool shell_subtitle_visible{false};
  float shell_fade{0.0f};
  std::string shell_body;
  bool shell_body_visible{false};
  std::string shell_pause_quit_label{"Quit"};
  float shell_cursor_x{0.0f};
  float shell_cursor_y{0.0f};
  int shell_cursor_frame{0};
  bool shell_cursor_visible{true};
  bool shell_cover_visible{false};
  bool shell_wordmark_visible{false};
  float shell_wordmark_rise{0.0f};
  bool shell_bubble_visible{false};
  std::string shell_bubble_text;
  int shell_focus{-1};
  std::string tr_title{"Dog Walk"};
  std::string tr_new_game{"New Game"};
  std::string tr_continue{"Continue"};
  std::string tr_settings{"Settings"};
  std::string tr_quit{"Quit"};
  std::string tr_paused{"Paused."};
  std::string tr_resume{"Resume"};
  std::string tr_save{"Save Game"};
  std::string tr_load{"Load Game"};
  std::string tr_quit_to_menu{"Main Menu"};
  std::string tr_save_and_quit{"Save & Quit"};
  std::string tr_window_mode{"Window"};
  std::string tr_resolution{"Resolution"};
  std::string tr_auto_save{"Auto-Save"};
  std::string tr_dof{"Depth of Field"};
  std::string tr_vol_master{"Master"};
  std::string tr_vol_music{"Music"};
  std::string tr_vol_ambience{"Ambience"};
  std::string tr_vol_sfx{"SFX"};
  std::string tr_vol_ui{"UI"};
  std::string tr_apply{"Apply"};
  std::string tr_reset{"Reset"};
  std::string tr_back{"Back"};
  std::string tr_on{"On"};
  std::string tr_off{"Off"};
  std::string tr_window_windowed{"Windowed"};
  std::string tr_window_borderless{"Borderless"};
  std::string tr_window_fullscreen{"Fullscreen"};
  std::string tr_controls_action{"Interact — Left Click"};
  std::string settings_window_mode{"WINDOWED"};
  int settings_resolution_x{1920};
  int settings_resolution_y{1080};
  float settings_master_volume{1.0f};
  float settings_music_volume{1.0f};
  float settings_ambience_volume{1.0f};
  float settings_sfx_volume{1.0f};
  float settings_ui_volume{1.0f};
  int settings_tab{0};
  bool settings_auto_save{true};
  std::string settings_shadow{"DEFAULT"};
  bool settings_dof{true};
  bool settings_ss_aa{true};
  bool settings_bass_cut{false};
  float settings_bass_freq{70.0f};
  bool settings_mono{false};
  float settings_mouse_sensitivity{1.0f};
  int shell_open_option_popup{0};
  float hud_box_height{110.0f};
  int set_calls{0};

  bool get_frame_timing_hud_visible() const { return frame_timing_hud_visible; }
  std::string get_settings_window_mode() const { return settings_window_mode; }
  int get_settings_resolution_x() const { return settings_resolution_x; }
  int get_settings_resolution_y() const { return settings_resolution_y; }
  float get_settings_master_volume() const { return settings_master_volume; }
  float get_settings_music_volume() const { return settings_music_volume; }
  float get_settings_ambience_volume() const { return settings_ambience_volume; }
  float get_settings_sfx_volume() const { return settings_sfx_volume; }
  float get_settings_ui_volume() const { return settings_ui_volume; }
  int get_settings_tab() const { return settings_tab; }
  bool get_settings_auto_save() const { return settings_auto_save; }
  std::string get_settings_shadow() const { return settings_shadow; }
  bool get_settings_dof() const { return settings_dof; }
  bool get_settings_ss_aa() const { return settings_ss_aa; }
  bool get_settings_bass_cut() const { return settings_bass_cut; }
  float get_settings_bass_freq() const { return settings_bass_freq; }
  bool get_settings_mono() const { return settings_mono; }
  float get_settings_mouse_sensitivity() const { return settings_mouse_sensitivity; }
  int get_shell_open_option_popup() const { return shell_open_option_popup; }

  void set_ui_font_family(std::string_view v) { ui_font_family = v; ++set_calls; }
  void set_ui_ref_width(float v) { ui_ref_width = v; ++set_calls; }
  void set_ui_ref_height(float v) { ui_ref_height = v; ++set_calls; }
  void set_ui_default_font_size(float v) { ui_default_font_size = v; ++set_calls; }
  void set_ui_version_font_size(float v) { ui_version_font_size = v; ++set_calls; }
  void set_ui_credits_title_font_size(float v) { ui_credits_title_font_size = v; ++set_calls; }
  void set_ui_pause_title_font_size(float v) { ui_pause_title_font_size = v; ++set_calls; }
  void set_ui_settings_title_font_size(float v) { ui_settings_title_font_size = v; ++set_calls; }
  void set_ui_settings_label_font_size(float v) { ui_settings_label_font_size = v; ++set_calls; }
  void set_ui_group_credits_font_size(float v) { ui_group_credits_font_size = v; ++set_calls; }
  void set_ui_group_credits_scale(float v) { ui_group_credits_scale = v; ++set_calls; }
  void set_ui_popup_menu_scale_divisor(float v) { ui_popup_menu_scale_divisor = v; ++set_calls; }
  void set_ui_menu_left_fraction(float v) { ui_menu_left_fraction = v; ++set_calls; }
  void set_ui_menu_center_x_fraction(float v) { ui_menu_center_x_fraction = v; ++set_calls; }
  void set_ui_menu_align_center(bool v) { ui_menu_align_center = v; ++set_calls; }
  void set_ui_menu_top_fraction(float v) { ui_menu_top_fraction = v; ++set_calls; }
  void set_ui_menu_separation(float v) { ui_menu_separation = v; ++set_calls; }
  void set_ui_text_color(std::uint32_t v) { ui_text_color = v; ++set_calls; }
  void set_ui_hover_color(std::uint32_t v) { ui_hover_color = v; ++set_calls; }
  void set_ui_outline_color(std::uint32_t v) { ui_outline_color = v; ++set_calls; }
  void set_ui_popup_bg_color(std::uint32_t v) { ui_popup_bg_color = v; ++set_calls; }
  void set_ui_pause_scrim_color(std::uint32_t v) { ui_pause_scrim_color = v; ++set_calls; }
  void set_ui_has_settings_backdrop(bool) { ++set_calls; }
  void set_ui_settings_backdrop_left_bleed(float) { ++set_calls; }
  void set_ui_has_tab_selection(bool) { ++set_calls; }
  void set_ui_has_tab_cycle(bool) { ++set_calls; }
  void set_ui_has_checkbox_empty(bool) { ++set_calls; }
  void set_ui_has_checkbox_checked(bool) { ++set_calls; }
  void set_ui_has_toggle_on(bool) { ++set_calls; }
  void set_ui_has_toggle_off(bool) { ++set_calls; }
  void set_ui_has_slider_base(bool) { ++set_calls; }
  void set_ui_has_slider_fill(bool) { ++set_calls; }
  void set_ui_has_slider_handle(bool) { ++set_calls; }
  void set_ui_has_dropdown_bg(bool) { ++set_calls; }
  void set_ui_has_dropdown_hover(bool) { ++set_calls; }
  void set_ui_has_keycap_back(bool) { ++set_calls; }
  void set_ui_has_keycap_reset(bool) { ++set_calls; }
  void set_ui_has_controls_diagram(bool) { ++set_calls; }
  void set_shell_video_active(bool) { ++set_calls; }
  void set_shell_has_gameplay_cursor_image(bool) { ++set_calls; }
  void set_shell_cursor_angle_rad(float) { ++set_calls; }
  void set_shell_settings_from_pause(bool) { ++set_calls; }
  void set_shell_prompt_0_visible(bool) { ++set_calls; }
  void set_shell_prompt_0_x(float) { ++set_calls; }
  void set_shell_prompt_0_y(float) { ++set_calls; }
  void set_shell_prompt_0_size(float) { ++set_calls; }
  void set_shell_prompt_1_visible(bool) { ++set_calls; }
  void set_shell_prompt_1_x(float) { ++set_calls; }
  void set_shell_prompt_1_y(float) { ++set_calls; }
  void set_shell_prompt_1_size(float) { ++set_calls; }
  void set_shell_prompt_2_visible(bool) { ++set_calls; }
  void set_shell_prompt_2_x(float) { ++set_calls; }
  void set_shell_prompt_2_y(float) { ++set_calls; }
  void set_shell_prompt_2_size(float) { ++set_calls; }
  void set_shell_prompt_3_visible(bool) { ++set_calls; }
  void set_shell_prompt_3_x(float) { ++set_calls; }
  void set_shell_prompt_3_y(float) { ++set_calls; }
  void set_shell_prompt_3_size(float) { ++set_calls; }
  void set_viewport_image_ready(bool v) { viewport_image_ready = v; ++set_calls; }
  void set_frame_timing_hud_visible(bool v) { frame_timing_hud_visible = v; ++set_calls; }
  void set_hud_fps(int v) { hud_fps = v; ++set_calls; }
  void set_hud_cpu_text(std::string_view v) { hud_cpu_text = v; ++set_calls; }
  void set_hud_gpu_text(std::string_view v) { hud_gpu_text = v; ++set_calls; }
  void set_hud_instance_count(int v) { hud_instance_count = v; ++set_calls; }
  void set_hud_light_count(int v) { hud_light_count = v; ++set_calls; }
  void set_hud_batch_count(int v) { hud_batch_count = v; ++set_calls; }
  void set_hud_draw_count(int v) { hud_draw_count = v; ++set_calls; }
  void set_hud_gpu_unreliable(bool v) { hud_gpu_unreliable = v; ++set_calls; }
  void set_shell_start_visible(bool v) { shell_start_visible = v; ++set_calls; }
  void set_shell_pause_visible(bool v) { shell_pause_visible = v; ++set_calls; }
  void set_shell_settings_visible(bool v) { shell_settings_visible = v; ++set_calls; }
  void set_shell_continue_enabled(bool v) { shell_continue_enabled = v; ++set_calls; }
  void set_shell_can_save(bool v) { shell_can_save = v; ++set_calls; }
  void set_shell_subtitle(std::string_view v) { shell_subtitle = v; ++set_calls; }
  void set_shell_subtitle_visible(bool v) { shell_subtitle_visible = v; ++set_calls; }
  void set_shell_fade(float v) { shell_fade = v; ++set_calls; }
  void set_shell_body(std::string_view v) { shell_body = v; ++set_calls; }
  void set_shell_body_visible(bool v) { shell_body_visible = v; ++set_calls; }
  void set_shell_pause_quit_label(std::string_view v) { shell_pause_quit_label = v; ++set_calls; }
  void set_shell_cursor_x(float v) { shell_cursor_x = v; ++set_calls; }
  void set_shell_cursor_y(float v) { shell_cursor_y = v; ++set_calls; }
  void set_shell_cursor_frame(int v) { shell_cursor_frame = v; ++set_calls; }
  void set_shell_cursor_visible(bool v) { shell_cursor_visible = v; ++set_calls; }
  void set_shell_cover_visible(bool v) { shell_cover_visible = v; ++set_calls; }
  void set_shell_wordmark_visible(bool v) { shell_wordmark_visible = v; ++set_calls; }
  void set_shell_wordmark_rise(float v) { shell_wordmark_rise = v; ++set_calls; }
  void set_shell_bubble_visible(bool v) { shell_bubble_visible = v; ++set_calls; }
  void set_shell_bubble_text(std::string_view v) { shell_bubble_text = v; ++set_calls; }
  void set_shell_focus(int v) { shell_focus = v; ++set_calls; }
  void set_tr_title(std::string_view v) { tr_title = v; ++set_calls; }
  void set_tr_new_game(std::string_view v) { tr_new_game = v; ++set_calls; }
  void set_tr_continue(std::string_view v) { tr_continue = v; ++set_calls; }
  void set_tr_settings(std::string_view v) { tr_settings = v; ++set_calls; }
  void set_tr_quit(std::string_view v) { tr_quit = v; ++set_calls; }
  void set_tr_paused(std::string_view v) { tr_paused = v; ++set_calls; }
  void set_tr_resume(std::string_view v) { tr_resume = v; ++set_calls; }
  void set_tr_save(std::string_view v) { tr_save = v; ++set_calls; }
  void set_tr_load(std::string_view v) { tr_load = v; ++set_calls; }
  void set_tr_quit_to_menu(std::string_view v) { tr_quit_to_menu = v; ++set_calls; }
  void set_tr_save_and_quit(std::string_view v) { tr_save_and_quit = v; ++set_calls; }
  void set_tr_window_mode(std::string_view v) { tr_window_mode = v; ++set_calls; }
  void set_tr_resolution(std::string_view v) { tr_resolution = v; ++set_calls; }
  void set_tr_auto_save(std::string_view v) { tr_auto_save = v; ++set_calls; }
  void set_tr_dof(std::string_view v) { tr_dof = v; ++set_calls; }
  void set_tr_vol_master(std::string_view v) { tr_vol_master = v; ++set_calls; }
  void set_tr_vol_music(std::string_view v) { tr_vol_music = v; ++set_calls; }
  void set_tr_vol_ambience(std::string_view v) { tr_vol_ambience = v; ++set_calls; }
  void set_tr_vol_sfx(std::string_view v) { tr_vol_sfx = v; ++set_calls; }
  void set_tr_vol_ui(std::string_view v) { tr_vol_ui = v; ++set_calls; }
  void set_tr_apply(std::string_view v) { tr_apply = v; ++set_calls; }
  void set_tr_reset(std::string_view v) { tr_reset = v; ++set_calls; }
  void set_tr_back(std::string_view v) { tr_back = v; ++set_calls; }
  void set_tr_on(std::string_view v) { tr_on = v; ++set_calls; }
  void set_tr_off(std::string_view v) { tr_off = v; ++set_calls; }
  void set_tr_window_windowed(std::string_view v) { tr_window_windowed = v; ++set_calls; }
  void set_tr_window_borderless(std::string_view v) { tr_window_borderless = v; ++set_calls; }
  void set_tr_window_fullscreen(std::string_view v) { tr_window_fullscreen = v; ++set_calls; }
  void set_tr_controls_action(std::string_view v) { tr_controls_action = v; ++set_calls; }
  void set_settings_window_mode(std::string_view v) { settings_window_mode = v; ++set_calls; }
  void set_settings_resolution_x(int v) { settings_resolution_x = v; ++set_calls; }
  void set_settings_resolution_y(int v) { settings_resolution_y = v; ++set_calls; }
  void set_settings_master_volume(float v) { settings_master_volume = v; ++set_calls; }
  void set_settings_music_volume(float v) { settings_music_volume = v; ++set_calls; }
  void set_settings_ambience_volume(float v) { settings_ambience_volume = v; ++set_calls; }
  void set_settings_sfx_volume(float v) { settings_sfx_volume = v; ++set_calls; }
  void set_settings_ui_volume(float v) { settings_ui_volume = v; ++set_calls; }
  void set_settings_tab(int v) { settings_tab = v; ++set_calls; }
  void set_settings_auto_save(bool v) { settings_auto_save = v; ++set_calls; }
  void set_settings_shadow(std::string_view v) { settings_shadow = v; ++set_calls; }
  void set_settings_dof(bool v) { settings_dof = v; ++set_calls; }
  void set_settings_ss_aa(bool v) { settings_ss_aa = v; ++set_calls; }
  void set_settings_bass_cut(bool v) { settings_bass_cut = v; ++set_calls; }
  void set_settings_bass_freq(float v) { settings_bass_freq = v; ++set_calls; }
  void set_settings_mono(bool v) { settings_mono = v; ++set_calls; }
  void set_settings_mouse_sensitivity(float v) { settings_mouse_sensitivity = v; ++set_calls; }
  void set_shell_open_option_popup(int v) { shell_open_option_popup = v; ++set_calls; }
  void set_hud_box_height(float v) { hud_box_height = v; ++set_calls; }
};

struct FakeConsolePanelUi {
  int selected_index{-1};
  std::string detail_text;
  std::string detail_stack;
  bool collapse{false};
  bool clear_on_play{true};
  bool error_pause{false};
  bool filter_log{true};
  bool filter_warning{true};
  bool filter_error{true};
  int count_log{0};
  int count_warning{0};
  int count_error{0};
  std::string search_text;
  int set_calls{0};

  int get_selected_index() const { return selected_index; }
  std::string get_detail_text() const { return detail_text; }
  std::string get_detail_stack() const { return detail_stack; }
  bool get_collapse() const { return collapse; }
  bool get_clear_on_play() const { return clear_on_play; }
  bool get_error_pause() const { return error_pause; }
  bool get_filter_log() const { return filter_log; }
  bool get_filter_warning() const { return filter_warning; }
  bool get_filter_error() const { return filter_error; }
  std::string get_search_text() const { return search_text; }

  void set_selected_index(int v) { selected_index = v; ++set_calls; }
  void set_detail_text(std::string_view v) { detail_text = v; ++set_calls; }
  void set_detail_stack(std::string_view v) { detail_stack = v; ++set_calls; }
  void set_collapse(bool v) { collapse = v; ++set_calls; }
  void set_clear_on_play(bool v) { clear_on_play = v; ++set_calls; }
  void set_error_pause(bool v) { error_pause = v; ++set_calls; }
  void set_filter_log(bool v) { filter_log = v; ++set_calls; }
  void set_filter_warning(bool v) { filter_warning = v; ++set_calls; }
  void set_filter_error(bool v) { filter_error = v; ++set_calls; }
  void set_count_log(int v) { count_log = v; ++set_calls; }
  void set_count_warning(int v) { count_warning = v; ++set_calls; }
  void set_count_error(int v) { count_error = v; ++set_calls; }
  void set_search_text(std::string_view v) { search_text = v; ++set_calls; }
};

}  // namespace

int main() {
  using namespace Blunder;
  using namespace Blunder::UiGenerated;
  namespace fs = std::filesystem;

  const fs::path repo(BLUNDER_REPO_ROOT);
  const fs::path slint_dir = repo / "engine" / "src" / "runtime" / "function" / "slint";
  const fs::path cpp_dir = slint_dir / "generated";
  const fs::path cs_dir = repo / "engine" / "managed" / "Blunder.Api" / "Generated" / "Ui";

  // 1. Verify all 28 target .slint files are discovered and generated (C++ + C#, no reflection).
  {
    const std::vector<fs::path> targets = defaultSlintBindingFiles(slint_dir);
    expect("generator covers all 28 editor panels/windows and game window", targets.size() == 28);
    for (const fs::path& file : targets) {
      const fs::path gen_h = cpp_dir / (file.stem().string() + "_viewmodel.gen.h");
      expect(file.filename().string().c_str(), fs::exists(gen_h));
      const std::string src = readText(file);
      const auto comps = parseSlintComponents(src, file.filename().string());
      for (const SlintComponentSpec& comp : comps) {
        const fs::path gen_cs = cs_dir / (comp.name + "Face.g.cs");
        expect(comp.name.c_str(), fs::exists(gen_cs));
        const std::string cs_text = readText(gen_cs);
        expect("generated C# face has no System.Reflection",
               cs_text.find("System.Reflection") == std::string::npos);
      }
    }
  }

  // 2. Verify all major editor and game ViewModel types exist and compile cleanly.
  {
    expect("PlayerHudWindow covers HUD, title, pause, and settings",
           PlayerHudWindowViewModel::k_property_count >= 49 &&
               PlayerHudWindowViewModel::k_two_way_count == 19);
    expect("MainEditorWindow covers docked editor panels",
           MainEditorWindowViewModel::k_property_count > 200 &&
               MainEditorWindowViewModel::k_two_way_count > 100);
    expect("FloatingPanelWindow covers floating panels",
           FloatingPanelWindowViewModel::k_property_count > 150 &&
               FloatingPanelWindowViewModel::k_two_way_count > 80);
    expect("InspectorPanelViewModel generated", InspectorPanelViewModel::k_property_count > 100);
    expect("ConsolePanelViewModel generated", ConsolePanelViewModel::k_property_count == 13);
    expect("ContentBrowserViewModel generated", ContentBrowserViewModel::k_property_count > 15);
    expect("HierarchyPanelViewModel generated", HierarchyPanelViewModel::k_property_count > 0);
    expect("HistoryPanelViewModel generated", HistoryPanelViewModel::k_property_count > 0);
    expect("FilesystemHistoryHostViewModel generated",
           FilesystemHistoryHostViewModel::k_property_count > 15);
    expect("AnimationWindowPanelViewModel generated",
           AnimationWindowPanelViewModel::k_property_count > 10);
    expect("AnimationTreeCanvasPanelViewModel generated",
           AnimationTreeCanvasPanelViewModel::k_property_count > 0);
    expect("CameraPreviewPanelViewModel generated",
           CameraPreviewPanelViewModel::k_property_count > 5);
    expect("ProfilerPanelViewModel generated", ProfilerPanelViewModel::k_property_count > 0);
    expect("ProjectManagerWindowViewModel generated",
           ProjectManagerWindowViewModel::k_property_count == 10);
    expect("SlintPreviewPanelViewModel generated",
           SlintPreviewPanelViewModel::k_property_count > 20);
    expect("SlintDesignerInspectorPanelViewModel generated",
           SlintDesignerInspectorPanelViewModel::k_property_count == 21);
    expect("FrameTimingHudViewModel generated", FrameTimingHudViewModel::k_property_count >= 10);
    expect("TransformToolbarViewModel generated", TransformToolbarViewModel::k_property_count >= 3);
    expect("ViewportProjectionToggleViewModel generated",
           ViewportProjectionToggleViewModel::k_property_count >= 1);
  }

  // 3. Game window (`PlayerHudWindow`): copy on change only, two-way settings, one-way HUD/title/pause.
  {
    PlayerHudWindowViewModel vm{};
    PlayerHudWindowBinding binding{};
    FakePlayerHudUi ui{};

    vm.shell_start_visible = true;
    vm.shell_continue_enabled = true;
    vm.hud_fps = 120;
    vm.settings_master_volume = 0.8f;

    expect("first PlayerHudWindow sync pushes all initial properties",
           binding.sync(vm, ui) &&
               ui.set_calls == static_cast<int>(PlayerHudWindowViewModel::k_property_count) &&
               ui.shell_start_visible && ui.hud_fps == 120 &&
               ui.settings_master_volume == 0.8f);

    // 10 idle frames must make ZERO copies.
    ui.set_calls = 0;
    for (int f = 0; f < 10; ++f) {
      expect("idle PlayerHudWindow frame makes zero copies", !binding.sync(vm, ui));
    }
    expect("total setter calls across 10 idle frames is 0", ui.set_calls == 0);

    // Pause screen toggles on: only changed fields copy.
    vm.shell_start_visible = false;
    vm.shell_pause_visible = true;
    expect("changing 2 fields copies exactly 2 fields",
           binding.sync(vm, ui) && ui.set_calls == 2 && !ui.shell_start_visible &&
               ui.shell_pause_visible);

    // User edits Settings (two-way `in-out`) in Slint UI; one-way `in` field tampered in UI.
    ui.set_calls = 0;
    ui.settings_window_mode = "BORDERLESS";
    ui.settings_music_volume = 0.4f;
    ui.hud_fps = 9999;  // One-way `in` property must NOT pull back!
    expect("two-way settings pull without echoing; one-way HUD does not pull",
           binding.sync(vm, ui) && vm.settings_window_mode == "BORDERLESS" &&
               vm.settings_music_volume == 0.4f && vm.hud_fps == 120 && ui.set_calls == 0);
  }

  // 4. Editor panel (`ConsolePanel`): copy on change only, two-way search/filters, one-way counts.
  {
    ConsolePanelViewModel vm{};
    ConsolePanelBinding binding{};
    FakeConsolePanelUi ui{};

    vm.count_error = 3;
    vm.collapse = true;
    expect("first ConsolePanel sync pushes initial values",
           binding.sync(vm, ui) && ui.count_error == 3 && ui.collapse);

    ui.set_calls = 0;
    expect("idle ConsolePanel frame makes zero copies", !binding.sync(vm, ui) && ui.set_calls == 0);

    ui.search_text = "shader";
    ui.count_error = 99;  // One-way `in` field must NOT pull back!
    expect("ConsolePanel pulls two-way search_text and ignores one-way count_error",
           binding.sync(vm, ui) && vm.search_text == "shader" && vm.count_error == 3 &&
               ui.set_calls == 0);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("slint_binding_gen_test: all checks passed\n");
  return 0;
}
