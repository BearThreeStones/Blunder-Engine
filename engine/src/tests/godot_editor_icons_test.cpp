#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return {};
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

bool contains(std::string_view hay, std::string_view needle) {
  return hay.find(needle) != std::string_view::npos;
}

fs::path repo_root() {
  return fs::path(BLUNDER_REPO_ROOT);
}

}  // namespace

int main() {
  const fs::path icons_dir = repo_root() / "engine" / "3rdparty" / "godot-icons";
  const fs::path slint_dir =
      repo_root() / "engine" / "src" / "runtime" / "function" / "slint";

  const char* required_svgs[] = {
      "GuiClose.svg",
      "Pin.svg",
      "Search.svg",
      "ImportCheck.svg",
      "Reload.svg",
      "Folder.svg",
      "GuiTreeArrowRight.svg",
      "GuiTreeArrowDown.svg",
      "Instance.svg",
      "Unlinked.svg",
      "CollisionShape3D.svg",
      "CharacterBody3D.svg",
  };

  expect_true("godot-icons directory exists", fs::is_directory(icons_dir));
  expect_true("LICENSE exists", fs::is_regular_file(icons_dir / "LICENSE"));
  expect_true("README.md exists", fs::is_regular_file(icons_dir / "README.md"));

  for (const char* name : required_svgs) {
    const bool ok = fs::is_regular_file(icons_dir / name);
    if (!ok) {
      std::fprintf(stderr, "FAIL missing required SVG: %s\n", name);
      ++g_failures;
    }
  }

  int svg_count = 0;
  if (fs::is_directory(icons_dir)) {
    for (const auto& entry : fs::directory_iterator(icons_dir)) {
      if (entry.is_regular_file() && entry.path().extension() == ".svg") {
        ++svg_count;
      }
    }
  }
  expect_true("vendored pack has at least 1000 SVGs", svg_count >= 1000);

  const std::string dock = read_file(slint_dir / "dock_chrome_icons.slint");
  expect_true("dock_chrome_icons.slint readable", !dock.empty());
  expect_true("DockChromeCloseIcon uses GuiClose.svg",
              contains(dock, "GuiClose.svg"));
  expect_true("DockChromePinIcon uses Pin.svg", contains(dock, "Pin.svg"));
  expect_true("dock chrome close/pin use colorize", contains(dock, "colorize:"));
  expect_true("DockChromeMinimizeIcon export remains",
              contains(dock, "export component DockChromeMinimizeIcon"));
  expect_true("minimize is not a Godot SVG image-url",
              !contains(dock, "DockChromeMinimizeIcon") ||
                  [&] {
                    const auto min_pos = dock.find("export component DockChromeMinimizeIcon");
                    if (min_pos == std::string::npos) {
                      return false;
                    }
                    const auto next_export = dock.find("export component", min_pos + 1);
                    const std::string_view min_body =
                        next_export == std::string::npos
                            ? std::string_view{dock}.substr(min_pos)
                            : std::string_view{dock}.substr(min_pos, next_export - min_pos);
                    return !contains(min_body, "@image-url");
                  }());

  const std::string editor_icons = read_file(slint_dir / "editor_icons.slint");
  expect_true("editor_icons.slint exists", !editor_icons.empty());
  for (const char* needle : {
           "export component EditorIconSearch",
           "export component EditorIconReload",
           "export component EditorIconFolder",
           "export component EditorIconTreeArrowRight",
           "export component EditorIconTreeArrowDown",
           "export component EditorIconInstance",
           "export component EditorIconUnlinked",
           "export component EditorIconCollisionShape3D",
           "export component EditorIconCharacterBody3D",
           "Search.svg",
           "ImportCheck.svg",
           "Reload.svg",
           "Folder.svg",
           "GuiTreeArrowRight.svg",
           "GuiTreeArrowDown.svg",
           "Instance.svg",
           "Unlinked.svg",
           "CollisionShape3D.svg",
           "CharacterBody3D.svg",
           "colorize:",
       }) {
    if (!contains(editor_icons, needle)) {
      std::fprintf(stderr, "FAIL editor_icons.slint missing: %s\n", needle);
      ++g_failures;
    }
  }

  const std::string browser = read_file(slint_dir / "content_browser.slint");
  expect_true("content_browser imports editor_icons",
              contains(browser, "editor_icons.slint"));
  expect_true("content_browser uses EditorIconSearch",
              contains(browser, "EditorIconSearch"));
  expect_true("content_browser uses EditorIconReload",
              contains(browser, "EditorIconReload"));
  expect_true("content_browser uses EditorIconFolder",
              contains(browser, "EditorIconFolder"));
  expect_true("content_browser uses tree arrow icons",
              contains(browser, "EditorIconTreeArrowRight") &&
                  contains(browser, "EditorIconTreeArrowDown"));
  // UTF-8: U+1F50D search, U+27F3 refresh, U+1F4C1/U+1F4C2 folders, U+203A single right-pointing angle
  expect_true("content_browser has no search emoji",
              !contains(browser, "\xF0\x9F\x94\x8D"));
  expect_true("content_browser has no refresh unicode",
              !contains(browser, "\xE2\x9F\xB3"));
  expect_true("content_browser has no folder emoji",
              !contains(browser, "\xF0\x9F\x93\x81") &&
                  !contains(browser, "\xF0\x9F\x93\x82"));
  expect_true("content_browser has no breadcrumb angle quote",
              !contains(browser, "\xE2\x80\xBA"));

  const std::string inspector = read_file(slint_dir / "inspector_panel.slint");
  expect_true("inspector imports editor_icons",
              contains(inspector, "editor_icons.slint"));
  expect_true("inspector uses EditorIconInstance",
              contains(inspector, "EditorIconInstance"));
  expect_true("inspector uses EditorIconUnlinked",
              contains(inspector, "EditorIconUnlinked"));
  expect_true("inspector uses Collider kind icon",
              contains(inspector, "EditorIconCollisionShape3D"));
  expect_true("inspector uses Character Controller kind icon",
              contains(inspector, "EditorIconCharacterBody3D"));
  expect_true("inspector uses tree arrow icons for section",
              contains(inspector, "EditorIconTreeArrowRight") &&
                  contains(inspector, "EditorIconTreeArrowDown"));
  // UTF-8 U+26D3 chains
  expect_true("inspector has no scale-link chain emoji",
              !contains(inspector, "\xE2\x9B\x93"));

  const std::string controls = read_file(slint_dir / "editor_controls.slint");
  expect_true("editor_controls readable", !controls.empty());
  expect_true("search field uses EditorGlyphs.search",
              contains(controls, "EditorGlyphs.search"));
  expect_true("toggle uses EditorGlyphs.check",
              contains(controls, "EditorGlyphs.check"));
  expect_true("editor_icons has console-log glyph",
              contains(editor_icons, "console-log") &&
                  contains(editor_icons, "console_sev_log.svg"));
  expect_true("editor_icons has console-warning glyph",
              contains(editor_icons, "console-warning") &&
                  contains(editor_icons, "console_sev_warning.svg"));
  expect_true("editor_icons has console-error glyph",
              contains(editor_icons, "console-error") &&
                  contains(editor_icons, "console_sev_error.svg"));
  expect_true("console_sev_log.svg exists",
              fs::is_regular_file(slint_dir / "console_sev_log.svg"));
  expect_true("console_sev_warning.svg exists",
              fs::is_regular_file(slint_dir / "console_sev_warning.svg"));
  expect_true("console_sev_error.svg exists",
              fs::is_regular_file(slint_dir / "console_sev_error.svg"));

  const std::string console = read_file(slint_dir / "console_panel.slint");
  expect_true("console_panel readable", !console.empty());
  expect_true("console_panel uses ConsoleSeverityIcon",
              contains(console, "ConsoleSeverityIcon"));
  expect_true("console_panel uses ConsoleFilterButton",
              contains(console, "ConsoleFilterButton"));
  expect_true("console_panel uses console-log glyph",
              contains(console, "EditorGlyphs.console-log"));
  expect_true("console_panel uses console-warning glyph",
              contains(console, "EditorGlyphs.console-warning"));
  expect_true("console_panel uses console-error glyph",
              contains(console, "EditorGlyphs.console-error"));
  // UTF-8: U+2315 telephone recorder (search stand-in), U+2713 check mark
  expect_true("editor_controls has no search unicode",
              !contains(controls, "\xE2\x8C\x95"));
  expect_true("editor_controls has no check unicode",
              !contains(controls, "\xE2\x9C\x93"));

  const std::string toolbar = read_file(slint_dir / "transform_toolbar.slint");
  expect_true("transform_toolbar readable", !toolbar.empty());
  expect_true("gizmo toolbar is a fixed 172px strip",
              contains(toolbar, "width: 172px;") &&
                  contains(toolbar, "max-width: 172px;"));
  expect_true("gizmo tool slots are 28px",
              contains(toolbar, "width: 28px;") &&
                  contains(toolbar, "max-width: 28px;"));
  expect_true("gizmo toolbar draws path glyphs",
              contains(toolbar, "Path {") && contains(toolbar, "commands:"));
  for (const char* label : {"Move", "Rotate", "Scale", "Global", "Gizmos"}) {
    if (!contains(toolbar, label)) {
      std::fprintf(stderr, "FAIL transform_toolbar missing label: %s\n", label);
      ++g_failures;
    }
  }
  expect_true("foldout row fills its header",
              contains(controls, "width: parent.width;") &&
                  contains(controls, "export component EditorFoldout"));
  const std::string fields = read_file(slint_dir / "axis_number_field.slint");
  expect_true("axis letters keep a fixed slot",
              contains(fields, "min-width: 12px;") &&
                  !contains(fields, "font-weight: 700"));

  if (g_failures == 0) {
    std::printf("godot_editor_icons_test: all passed (%d svgs)\n", svg_count);
    return 0;
  }
  std::fprintf(stderr, "godot_editor_icons_test: %d failure(s)\n", g_failures);
  return 1;
}
