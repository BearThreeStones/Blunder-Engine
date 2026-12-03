#include "runtime/function/slint/generated/slint_designer_inspector_panel_viewmodel.gen.h"
#include "runtime/function/slint/slint_binding_generator.h"
#include "runtime/function/slint/slint_designer.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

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

struct FakeDesignerInspectorUi {
  std::string designer_node_label;
  bool designer_has_selection{false};
  bool designer_has_property{false};
  int designer_property_count{0};
  std::string designer_property_name;
  std::string designer_property_type;
  std::string designer_status_text;
  std::string designer_control_name;
  std::string designer_control_type;
  int designer_property_index{0};
  bool designer_prop_in_out{false};
  std::string designer_prop_default;
  std::string designer_layout_width;
  std::string designer_layout_height;
  std::string designer_layout_x;
  std::string designer_layout_y;
  std::string designer_control_text;
  std::string designer_new_prop_name;
  std::string designer_new_prop_type{"string"};
  bool designer_new_prop_in_out{false};
  std::string designer_new_prop_default;

  int set_calls{0};

  std::string get_designer_node_label() const { return designer_node_label; }
  bool get_designer_has_selection() const { return designer_has_selection; }
  bool get_designer_has_property() const { return designer_has_property; }
  int get_designer_property_count() const { return designer_property_count; }
  std::string get_designer_property_name() const { return designer_property_name; }
  std::string get_designer_property_type() const { return designer_property_type; }
  std::string get_designer_status_text() const { return designer_status_text; }
  std::string get_designer_control_name() const { return designer_control_name; }
  std::string get_designer_control_type() const { return designer_control_type; }
  int get_designer_property_index() const { return designer_property_index; }
  bool get_designer_prop_in_out() const { return designer_prop_in_out; }
  std::string get_designer_prop_default() const { return designer_prop_default; }
  std::string get_designer_layout_width() const { return designer_layout_width; }
  std::string get_designer_layout_height() const { return designer_layout_height; }
  std::string get_designer_layout_x() const { return designer_layout_x; }
  std::string get_designer_layout_y() const { return designer_layout_y; }
  std::string get_designer_control_text() const { return designer_control_text; }
  std::string get_designer_new_prop_name() const { return designer_new_prop_name; }
  std::string get_designer_new_prop_type() const { return designer_new_prop_type; }
  bool get_designer_new_prop_in_out() const { return designer_new_prop_in_out; }
  std::string get_designer_new_prop_default() const { return designer_new_prop_default; }

  void set_designer_node_label(std::string_view v) { designer_node_label = v; ++set_calls; }
  void set_designer_has_selection(bool v) { designer_has_selection = v; ++set_calls; }
  void set_designer_has_property(bool v) { designer_has_property = v; ++set_calls; }
  void set_designer_property_count(int v) { designer_property_count = v; ++set_calls; }
  void set_designer_property_name(std::string_view v) { designer_property_name = v; ++set_calls; }
  void set_designer_property_type(std::string_view v) { designer_property_type = v; ++set_calls; }
  void set_designer_status_text(std::string_view v) { designer_status_text = v; ++set_calls; }
  void set_designer_control_name(std::string_view v) { designer_control_name = v; ++set_calls; }
  void set_designer_control_type(std::string_view v) { designer_control_type = v; ++set_calls; }
  void set_designer_property_index(int v) { designer_property_index = v; ++set_calls; }
  void set_designer_prop_in_out(bool v) { designer_prop_in_out = v; ++set_calls; }
  void set_designer_prop_default(std::string_view v) { designer_prop_default = v; ++set_calls; }
  void set_designer_layout_width(std::string_view v) { designer_layout_width = v; ++set_calls; }
  void set_designer_layout_height(std::string_view v) { designer_layout_height = v; ++set_calls; }
  void set_designer_layout_x(std::string_view v) { designer_layout_x = v; ++set_calls; }
  void set_designer_layout_y(std::string_view v) { designer_layout_y = v; ++set_calls; }
  void set_designer_control_text(std::string_view v) { designer_control_text = v; ++set_calls; }
  void set_designer_new_prop_name(std::string_view v) { designer_new_prop_name = v; ++set_calls; }
  void set_designer_new_prop_type(std::string_view v) { designer_new_prop_type = v; ++set_calls; }
  void set_designer_new_prop_in_out(bool v) { designer_new_prop_in_out = v; ++set_calls; }
  void set_designer_new_prop_default(std::string_view v) { designer_new_prop_default = v; ++set_calls; }
};

}  // namespace

int main() {
  using namespace Blunder;
  namespace fs = std::filesystem;

  const fs::path slint_dir =
      fs::path(BLUNDER_REPO_ROOT) / "engine" / "src" / "runtime" / "function" / "slint";

  // 1. Any open .slint file parses (not only new Window pages).
  {
    const std::string console_src = readText(slint_dir / "console_panel.slint");
    const DesignDocument console_doc = parseDesignDocument(console_src);
    expect("parses non-Window editor panel console_panel.slint",
           console_doc.ok && !console_doc.nodes.empty() &&
               console_doc.nodes[0].kind == "ConsolePanel");

    const std::string hud_src = readText(slint_dir / "player_hud_window.slint");
    const DesignDocument hud_doc = parseDesignDocument(hud_src);
    expect("parses player_hud_window.slint",
           hud_doc.ok && !hud_doc.nodes.empty() && hud_doc.nodes[0].kind == "PlayerHudWindow");

    const std::string inspector_src = readText(slint_dir / "inspector_panel.slint");
    const DesignDocument inspector_doc = parseDesignDocument(inspector_src);
    expect("scene transform InspectorPanel remains intact and parseable",
           inspector_doc.ok && inspector_doc.nodes[0].kind == "InspectorPanel");
  }

  // 2. Separate designer inspector panel has locked field order:
  //    name, type, in/in-out, default, layout, text, Add property.
  {
    const std::string panel_src = readText(slint_dir / "slint_designer_inspector_panel.slint");
    const std::size_t p_name = panel_src.find("text: \"Name\";");
    const std::size_t p_type = panel_src.find("text: \"Type\";");
    const std::size_t p_dir = panel_src.find("in / in-out");
    const std::size_t p_def = panel_src.find("text: \"Default\";");
    const std::size_t p_layout = panel_src.find("text: \"Layout\";");
    const std::size_t p_text = panel_src.find("text: \"Text\";");
    const std::size_t p_add = panel_src.find("text: \"Add property\";");
    expect("designer inspector panel field order is locked",
           p_name != std::string::npos && p_type != std::string::npos &&
               p_dir != std::string::npos && p_def != std::string::npos &&
               p_layout != std::string::npos && p_text != std::string::npos &&
               p_add != std::string::npos && p_name < p_type && p_type < p_dir && p_dir < p_def &&
               p_def < p_layout && p_layout < p_text && p_text < p_add);
  }

  // 3. Click a control to select it, and edit ONLY the selected control.
  {
    const std::string sample = R"(export component SamplePanel inherits Rectangle {
    in property <string> heading: "Old";
    width: 400px;
    height: 300px;
    first_box := Rectangle {
        x: 10px;
        y: 20px;
        width: 100px;
        height: 40px;
    }
    second_label := Text {
        x: 150px;
        y: 80px;
        width: 140px;
        height: 30px;
        text: "Original";
    }
}
)";
    const DesignDocument doc = parseDesignDocument(sample);
    expect("sample parses root and 2 children", doc.ok && doc.nodes.size() == 3);
    const int hit_first = hitTestDesignNode(doc, 400.0f, 300.0f, 50.0f, 35.0f);
    const int hit_second = hitTestDesignNode(doc, 400.0f, 300.0f, 200.0f, 95.0f);
    const int hit_root = hitTestDesignNode(doc, 400.0f, 300.0f, 380.0f, 280.0f);
    expect("clicking first control selects first_box",
           hit_first >= 0 && doc.nodes[hit_first].name == "first_box");
    expect("clicking second control selects second_label",
           hit_second >= 0 && doc.nodes[hit_second].name == "second_label");
    expect("clicking empty canvas selects root", hit_root == 0);

    // Edit ONLY second_label: name, type, layout, text. first_box must remain untouched!
    DesignEdit e1 = setDesignControlName(sample, hit_second, "title_text");
    expect("rename selected control",
           e1.applied && e1.source.find("title_text := Text") != std::string::npos &&
               e1.source.find("first_box := Rectangle") != std::string::npos);

    DesignEdit e2 = setDesignControlType(e1.source, e1.selected, "Rectangle");
    expect("change selected control type",
           e2.applied && e2.source.find("title_text := Rectangle") != std::string::npos &&
               e2.source.find("first_box := Rectangle") != std::string::npos);

    DesignEdit e3 = setDesignLayoutLength(e2.source, e2.selected, "width", 220.0);
    expect("edit selected control layout width only",
           e3.applied && e3.source.find("width: 220px;") != std::string::npos &&
               e3.source.find("width: 100px;") != std::string::npos);

    DesignEdit e4 = setDesignControlText(e3.source, e3.selected, "Updated");
    expect("edit selected control text",
           e4.applied && e4.source.find("text: \"Updated\";") != std::string::npos);

    // Edit root property direction (`in` -> `in-out`), default, and Add property.
    DesignEdit e5 = setDesignPropertyDirection(e4.source, 0, 0, true);
    expect("toggle property in -> in-out",
           e5.applied && e5.source.find("in-out property <string> heading: \"Old\";") !=
                             std::string::npos);

    DesignEdit e6 = setDesignPropertyDefault(e5.source, 0, 0, "\"New\"");
    expect("edit property default",
           e6.applied && e6.source.find("in-out property <string> heading: \"New\";") !=
                             std::string::npos);

    DesignEdit e7 = addDesignProperty(e6.source, 0, "score", "int", true, "10");
    expect("add property inserts new in-out property",
           e7.applied && e7.source.find("in-out property <int> score: 10;") != std::string::npos);

    // 4. Write-back then generate; if write fails, do NOT generate!
    const fs::path temp_root = fs::temp_directory_path() / "blunder_designer_inspector_test";
    std::error_code ec;
    fs::remove_all(temp_root, ec);
    fs::create_directories(temp_root, ec);
    const fs::path target_slint = temp_root / "sample_panel.slint";
    const fs::path cpp_out = temp_root / "cpp";
    const fs::path cs_out = temp_root / "cs";

    int gen_calls = 0;
    const DesignCommitResult fail_commit = commitDesignEditAndGenerate(
        target_slint, e7,
        [](const fs::path&, std::string_view, std::string& err) {
          err = "simulated write failure";
          return false;
        },
        [&](const fs::path& file) {
          ++gen_calls;
          return generateSlintBindingsForFile(file, cpp_out, cs_out);
        });
    expect("write failure skips generator",
           !fail_commit.wrote && !fail_commit.generated && gen_calls == 0);

    const DesignCommitResult ok_commit = commitDesignEditAndGenerate(
        target_slint, e7, {},
        [&](const fs::path& file) {
          ++gen_calls;
          return generateSlintBindingsForFile(file, cpp_out, cs_out);
        });
    expect("write success runs generator and emits C++ and C# files",
           ok_commit.wrote && ok_commit.generated && gen_calls == 1 &&
               fs::exists(cpp_out / "sample_panel_viewmodel.gen.h") &&
               fs::exists(cs_out / "SamplePanelFace.g.cs"));
    const std::string gen_h = readText(cpp_out / "sample_panel_viewmodel.gen.h");
    const std::string gen_cs = readText(cs_out / "SamplePanelFace.g.cs");
    expect("generated C++ includes added score property",
           gen_h.find("int score{10};") != std::string::npos &&
               gen_h.find("ui.get_score()") != std::string::npos &&
               gen_h.find("ui.set_score(") != std::string::npos);
    expect("generated C# face includes added two-way score property without reflection",
           gen_cs.find("public int Score") != std::string::npos &&
               gen_cs.find("Fields.Score => true") != std::string::npos &&
               gen_cs.find("System.Reflection") == std::string::npos);
    fs::remove_all(temp_root, ec);
  }

  // 5. Generated designer inspector ViewModel + one-copy Binding:
  //    copy on change only, two-way `in-out` pulls, one-way `in` never pulls.
  {
    UiGenerated::SlintDesignerInspectorPanelViewModel vm{};
    UiGenerated::SlintDesignerInspectorPanelBinding binding{};
    FakeDesignerInspectorUi ui{};

    vm.designer_node_label = "title: Text";
    vm.designer_control_name = "title";
    vm.designer_prop_in_out = true;
    const bool first_sync = binding.sync(vm, ui);
    expect("first sync pushes initial values",
           first_sync && ui.set_calls == static_cast<int>(vm.k_property_count) &&
               ui.designer_node_label == "title: Text" && ui.designer_control_name == "title");

    ui.set_calls = 0;
    const bool idle_sync = binding.sync(vm, ui);
    expect("unchanged frame performs zero copies", !idle_sync && ui.set_calls == 0);

    vm.designer_control_text = "Hello";
    const bool one_change = binding.sync(vm, ui);
    expect("single property change performs exactly one setter call",
           one_change && ui.set_calls == 1 && ui.designer_control_text == "Hello");

    // Simulate user editing a two-way (`in-out`) field in UI.
    ui.set_calls = 0;
    ui.designer_control_name = "edited_by_user";
    // Simulate a mutation on a one-way (`in`) field in UI -- must NOT pull back!
    ui.designer_node_label = "tampered_one_way";
    const bool pulled = binding.sync(vm, ui);
    expect("two-way field pulls from UI without echo; one-way field does not pull",
           pulled && vm.designer_control_name == "edited_by_user" && ui.set_calls == 0 &&
               vm.designer_node_label == "title: Text");
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("slint_designer_inspector_test: all checks passed\n");
  return 0;
}
