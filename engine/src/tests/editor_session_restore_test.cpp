#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/ui/docking/dock_manager.h"
#include "runtime/function/ui/docking/dock_node.h"
#include "runtime/function/ui/docking/dock_widget.h"
#include "runtime/platform/file_system/file_system.h"
#include "runtime/function/slint/slint_designer.h"
#include "runtime/function/slint/slint_hot_refresh.h"
#include "runtime/function/slint/slint_preview.h"
#include "runtime/project/editor_session_restore.h"
#include "runtime/project/project_file.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void ensureLogger() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }
}

bool nearly_equal(float a, float b) { return std::fabs(a - b) < 0.001f; }

fs::path makeTempRoot() {
  const fs::path root = fs::temp_directory_path() / "blunder_editor_session_restore_test";
  std::error_code ec;
  fs::remove_all(root, ec);
  fs::create_directories(root, ec);
  return root;
}

bool hasPanel(const Blunder::DockManager& manager, Blunder::DockPanelKind kind) {
  return manager.findWidgetByPanelKind(kind) != nullptr;
}

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();

  expect_true(
      "--scene wins over remembered GUID",
      resolveWindowedLiveScenePath("assets/Scenes/cli.scene.asset", "guid-a",
                                   "assets/Scenes/remembered.scene.asset",
                                   "assets/Scenes/env.scene.asset",
                                   "assets/Scenes/pick_test.scene.asset") ==
          "assets/Scenes/cli.scene.asset");
  expect_true(
      "remembered GUID beats env and compiled default",
      resolveWindowedLiveScenePath("", "guid-a", "assets/Scenes/remembered.scene.asset",
                                   "assets/Scenes/env.scene.asset",
                                   "assets/Scenes/pick_test.scene.asset") ==
          "assets/Scenes/remembered.scene.asset");
  expect_true(
      "missing GUID falls through to env",
      resolveWindowedLiveScenePath("", "guid-a", "", "assets/Scenes/env.scene.asset",
                                   "assets/Scenes/pick_test.scene.asset") ==
          "assets/Scenes/env.scene.asset");
  expect_true("compiled default is last",
              resolveWindowedLiveScenePath("", "", "", "",
                                           "assets/Scenes/pick_test.scene.asset") ==
                  "assets/Scenes/pick_test.scene.asset");
  expect_true(
      "project startup_scene beats compiled default when present",
      resolveWindowedLiveScenePath("", "", "", "",
                                   "assets/Scenes/pick_test.scene.asset",
                                   "assets/Scenes/startup.scene.asset") ==
          "assets/Scenes/startup.scene.asset");
  expect_true(
      "compiled default stays pick_test without project startup_scene",
      resolveWindowedLiveScenePath("", "", "", "",
                                   "assets/Scenes/pick_test.scene.asset", "") ==
          "assets/Scenes/pick_test.scene.asset");
  {
    const fs::path proj = makeTempRoot() / "startup_scene_proj";
    fs::remove_all(proj);
    fs::create_directories(proj / "Assets" / "Scenes");
    FileSystem proj_fs;
    FileSystemInitInfo proj_init;
    proj_init.project_root = proj;
    proj_fs.initialize(proj_init);
    expect_true("missing project.blunder returns empty startup_scene",
                projectStartupScenePathIfExists(proj_fs).empty());
    expect_true("write minimal project.blunder",
                writeProjectFile(proj, "NoStartup"));
    expect_true("project.blunder without startup_scene returns empty",
                projectStartupScenePathIfExists(proj_fs).empty());
    ProjectInfo info;
    info.root = proj;
    info.name = "WithStartup";
    info.startup_scene = "assets/Scenes/startup.scene.asset";
    expect_true("write project.blunder with startup_scene",
                writeProjectInfo(info));
    expect_true("missing startup_scene file returns empty",
                projectStartupScenePathIfExists(proj_fs).empty());
    {
      std::ofstream scene_out(proj / "Assets" / "Scenes" / "startup.scene.asset");
      scene_out << "{}\n";
    }
    expect_true("existing startup_scene returns configured virtual path",
                projectStartupScenePathIfExists(proj_fs) ==
                    "assets/Scenes/startup.scene.asset");
    proj_fs.shutdown();
    std::error_code ec;
    fs::remove_all(proj, ec);
  }

  {
    DockManager manager;
    manager.injectMissingDefaultPanels();
    expect_true("default inject has viewport",
                hasPanel(manager, DockPanelKind::viewport));
    expect_true("default inject has hierarchy",
                hasPanel(manager, DockPanelKind::hierarchy));
    expect_true("default inject has inspector",
                hasPanel(manager, DockPanelKind::inspector));
    expect_true("default inject has browser",
                hasPanel(manager, DockPanelKind::content_browser));
    expect_true("default inject has console", hasPanel(manager, DockPanelKind::console));
    expect_true("default inject has animation",
                hasPanel(manager, DockPanelKind::animation));
    expect_true("default inject has slint preview",
                hasPanel(manager, DockPanelKind::slint_preview));
    const auto extension = manager.findWidgetByPanelKind(DockPanelKind::extension);
    const auto browser_for_extension =
        manager.findWidgetByPanelKind(DockPanelKind::content_browser);
    expect_true("default inject has extension", extension != nullptr);
    expect_true(
        "extension title",
        extension && extension->title() == "Extension");
    expect_true(
        "extension sits to the right of the content browser",
        extension && browser_for_extension && extension->ownerContainer() &&
            browser_for_extension->ownerContainer() &&
            extension->ownerContainer() != browser_for_extension->ownerContainer() &&
            extension->ownerContainer()->parent() &&
            extension->ownerContainer()->parent() ==
                browser_for_extension->ownerContainer()->parent() &&
            extension->ownerContainer()->parent()->splitDirection() ==
                SplitDirection::horizontal &&
            extension->ownerContainer()->parent()->second() ==
                extension->ownerContainer());
    if (extension) {
      manager.closeWidget(extension->id());
      expect_true("extension cannot be removed while running",
                  hasPanel(manager, DockPanelKind::extension));
    }
    expect_true("inject does not add the external panel",
                !hasPanel(manager, DockPanelKind::external_panel));
    manager.dockBesideContentBrowser(
        manager.createWidget("Panel", DockPanelKind::external_panel));
    const auto external = manager.findWidgetByPanelKind(DockPanelKind::external_panel);
    const auto extension_anchor = manager.findWidgetByPanelKind(DockPanelKind::extension);
    expect_true("external panel title", external && external->title() == "Panel");
    expect_true(
        "external panel sits to the right of the extension panel",
        external && extension_anchor && external->ownerContainer() &&
            extension_anchor->ownerContainer() && external->ownerContainer()->parent() &&
            external->ownerContainer()->parent() == extension_anchor->ownerContainer()->parent() &&
            external->ownerContainer()->parent()->splitDirection() == SplitDirection::horizontal &&
            external->ownerContainer()->parent()->second() == external->ownerContainer() &&
            external->ownerContainer()->parent()->first() == extension_anchor->ownerContainer());
    if (external) {
      manager.closeWidget(external->id());
      expect_true("external panel cannot be removed while running",
                  hasPanel(manager, DockPanelKind::external_panel));
    }
    expect_true("slint window export",
                slintSourceExportsWindow(
                    "export component ProjectManagerWindow inherits Window {}"));
    expect_true("slint rectangle is not a window",
                !slintSourceExportsWindow(
                    "export component EditorButton inherits Rectangle {}"));
    expect_true("commented window export is ignored",
                !slintSourceExportsWindow(
                    "// export component Hidden inherits Window {}\nexport component Row inherits Rectangle {}"));
    {
      const fs::path generated = fs::path(BLUNDER_REPO_ROOT) / "engine" / "src" / "runtime" /
                                 "function" / "slint" / "slint_preview_bind_generated.inc";
      const fs::path bind_cpp = fs::path(BLUNDER_REPO_ROOT) / "engine" / "src" / "runtime" /
                                "function" / "slint" / "slint_preview_bind.cpp";
      std::ifstream generated_in(generated);
      std::ifstream bind_in(bind_cpp);
      std::string generated_text;
      std::string bind_text;
      std::string line;
      while (std::getline(generated_in, line)) {
        generated_text.append(line);
        generated_text.push_back('\n');
      }
      while (std::getline(bind_in, line)) {
        bind_text.append(line);
        bind_text.push_back('\n');
      }
      expect_true("binding generator output exists", !generated_text.empty());
      expect_true("binding reads the window title",
                  generated_text.find("source.get_window_title()") != std::string::npos);
      expect_true("binding reads hierarchy rows",
                  generated_text.find("source.get_hierarchy_tree_rows()") != std::string::npos);
      expect_true("binding reads project rows",
                  generated_text.find("source.get_projects()") != std::string::npos);
      expect_true("binding reads player hud fps",
                  generated_text.find("source.get_hud_fps()") != std::string::npos);
      expect_true("binding does not set callbacks",
                  generated_text.find("set_callback") == std::string::npos &&
                      bind_text.find("set_callback") == std::string::npos);
      expect_true("binding does not write the source window",
                  generated_text.find("source.set_") == std::string::npos);
      expect_true("binding does not nest the preview image",
                  generated_text.find("\"slint-preview-image\"") == std::string::npos);
      expect_true("binding does not nest the preview file list",
                  generated_text.find("\"slint-preview-files\"") == std::string::npos);
      expect_true("binding writes the interpreter",
                  bind_text.find("preview.set_property") != std::string::npos);
    }
    {
      using Blunder::DesignDocument;
      using Blunder::DesignEdit;
      using Blunder::DesignLength;
      using Blunder::DesignNode;
      const char* sample = R"(import { EditorTheme } from "editor_controls.slint";
export component Demo inherits Window {
    width: 400px;
    height: 50%;
    preferred-width: EditorTheme.line;
    VerticalLayout {
        width: 200px;
        height: 80px;
        Rectangle {
            width: 10px;
            height: parent.height;
            preferred-height: 32px;
        }
    }
    states [
        pressed when true: {
            width: 1px;
        }
    ]
    property <int> answer: 42;
}
)";
      const DesignDocument document = Blunder::parseDesignDocument(sample);
      expect_true("designer parses the window", document.ok && document.nodes.size() >= 3);
      const DesignNode* layout = nullptr;
      const DesignNode* rectangle = nullptr;
      for (const DesignNode& node : document.nodes) {
        if (node.kind == "VerticalLayout") {
          layout = &node;
        }
        if (node.kind == "Rectangle") {
          rectangle = &node;
        }
      }
      expect_true("designer finds the layout", layout && layout->layout);
      expect_true("designer finds the rectangle", rectangle != nullptr);
      const DesignLength* window_width = nullptr;
      const DesignLength* window_height = nullptr;
      const DesignLength* theme_width = nullptr;
      const DesignLength* answer = nullptr;
      for (const DesignLength& length : document.nodes[0].lengths) {
        if (length.name == "width") {
          window_width = &length;
        } else if (length.name == "height") {
          window_height = &length;
        } else if (length.name == "preferred-width") {
          theme_width = &length;
        } else if (length.name == "answer") {
          answer = &length;
        }
      }
      expect_true("plain window width", window_width && window_width->plain_px &&
                                            window_width->px == 400.0);
      expect_true("percent height is shown", window_height && !window_height->plain_px &&
                                                 window_height->text == "50%");
      expect_true("theme binding is shown", theme_width && !theme_width->plain_px);
      expect_true("custom property is shown", answer && !answer->plain_px && answer->text == "42");
      expect_true("state width is not the element width",
                  window_width && sample[window_width->value_begin] == '4');
      const std::string original(sample);
      const DesignEdit percent =
          Blunder::setDesignLength(original, 0, window_height ? static_cast<int>(window_height - &document.nodes[0].lengths[0]) : -1, 10.0);
      expect_true("percent length is not written", !percent.applied && percent.source == original);
      int width_slot = -1;
      int preferred_slot = -1;
      if (rectangle) {
        for (int i = 0; i < static_cast<int>(rectangle->lengths.size()); ++i) {
          if (rectangle->lengths[i].name == "width") {
            width_slot = i;
          }
          if (rectangle->lengths[i].name == "preferred-height") {
            preferred_slot = i;
          }
        }
      }
      const DesignEdit shrunk =
          Blunder::setDesignLength(original, rectangle ? rectangle->id : -1, width_slot, -5.0);
      expect_true("negative length clamps to 0px",
                  shrunk.applied && shrunk.source.find("width: 0px;") != std::string::npos &&
                      shrunk.source.find("width: 10px;") == std::string::npos);
      const DesignEdit preferred = Blunder::setDesignLength(
          original, rectangle ? rectangle->id : -1, preferred_slot, 40.0);
      expect_true("preferred height is editable",
                  preferred.applied &&
                      preferred.source.find("preferred-height: 40px;") != std::string::npos);
      const char* twice = R"(export component Demo inherits Window {
    width: 10px;
    width: 20px;
}
)";
      const DesignEdit first = Blunder::setDesignLength(twice, 0, 0, 15.0);
      expect_true("only the first plain width changes",
                  first.applied && first.source.find("width: 15px;") != std::string::npos &&
                      first.source.find("width: 20px;") != std::string::npos);
      const DesignDocument empty_page =
          Blunder::parseDesignDocument(Blunder::designEmptyPageSource());
      expect_true("a new page is an empty window",
                  empty_page.ok && empty_page.nodes.size() == 1 &&
                      empty_page.nodes[0].kind == "Page");
      const DesignEdit empty_text = Blunder::insertDesignElement(
          Blunder::designEmptyPageSource(), "page.slint", 0, "Text");
      expect_true("a new page accepts one text node",
                  empty_text.applied && empty_text.document.nodes.size() == 2 &&
                      empty_text.source.find("text: \"Text\";") != std::string::npos);
      const DesignEdit empty_layout = Blunder::insertDesignElement(
          Blunder::designEmptyPageSource(), "page.slint", 0, "FlexRow");
      const DesignNode* fresh_layout = nullptr;
      if (empty_layout.selected >= 0 &&
          empty_layout.selected < static_cast<int>(empty_layout.document.nodes.size())) {
        fresh_layout = &empty_layout.document.nodes[empty_layout.selected];
      }
      expect_true("empty page layout is 200 by 80",
                  fresh_layout && fresh_layout->kind == "FlexboxLayout" &&
                      fresh_layout->flex_row && fresh_layout->parent == 0 &&
                      empty_layout.source.find("width: 200px;") != std::string::npos &&
                      empty_layout.source.find("height: 80px;") != std::string::npos);
      int layout_width = -1;
      if (fresh_layout) {
        for (int i = 0; i < static_cast<int>(fresh_layout->lengths.size()); ++i) {
          if (fresh_layout->lengths[i].name == "width" && fresh_layout->lengths[i].plain_px) {
            layout_width = i;
          }
        }
      }
      const DesignEdit widened = Blunder::setDesignLength(
          empty_layout.source, empty_layout.selected, layout_width, 260.0);
      expect_true("dragging a fresh layout width writes 260px",
                  widened.applied && widened.source.find("width: 260px;") != std::string::npos &&
                      widened.source.find("width: 200px;") == std::string::npos);
      const DesignEdit nested = Blunder::insertDesignElement(
          empty_layout.source, "page.slint", empty_layout.selected, "Text");
      const DesignNode* nested_text = nullptr;
      if (nested.selected >= 0 &&
          nested.selected < static_cast<int>(nested.document.nodes.size())) {
        nested_text = &nested.document.nodes[nested.selected];
      }
      expect_true("text dropped on a fresh layout is its child",
                  nested.applied && nested_text && nested_text->kind == "Text" && fresh_layout &&
                      nested_text->parent == fresh_layout->id &&
                      nested.source.find("text: \"Text\";") != std::string::npos);
      const DesignEdit dropped = Blunder::insertDesignElement(
          original, "page.slint", layout ? layout->id : -1, "Text");
      expect_true("drop writes one text instance", dropped.applied);
      const DesignNode* dropped_node = nullptr;
      if (dropped.selected >= 0 &&
          dropped.selected < static_cast<int>(dropped.document.nodes.size())) {
        dropped_node = &dropped.document.nodes[dropped.selected];
      }
      expect_true("dropped text is the layout's last child",
                  dropped_node && dropped_node->kind == "Text" && layout &&
                      dropped_node->parent == layout->id);
      expect_true("new text is 120 by 32 and says Text",
                  dropped.source.find("text: \"Text\";") != std::string::npos &&
                      dropped.source.find("width: 120px;") != std::string::npos &&
                      dropped.source.find("height: 32px;") != std::string::npos &&
                      dropped.source.find("width: 10px;") != std::string::npos);
      expect_true("drop adds no position", dropped.source.find("x:") == std::string::npos &&
                                               dropped.source.find("y:") == std::string::npos);
      const std::string placed = Blunder::placeDesignSource(sample, 800.0f, 600.0f);
      expect_true("designer page compile copy has no Slint layout",
                  placed.find("VerticalLayout") == std::string::npos &&
                      placed.find("HorizontalLayout") == std::string::npos &&
                      placed.find("FlexboxLayout") == std::string::npos);
      expect_true("flexbox places the layout child",
                  placed.find("x: 0px;") != std::string::npos && placed.find("y: 0px;") != std::string::npos);
      std::string crowded = empty_layout.source;
      const DesignEdit first_text =
          Blunder::insertDesignElement(crowded, "page.slint", empty_layout.selected, "Text");
      const DesignEdit second_text = Blunder::insertDesignElement(
          first_text.source, "page.slint", empty_layout.selected, "Text");
      int crowded_width = -1;
      if (empty_layout.selected >= 0 &&
          empty_layout.selected < static_cast<int>(empty_layout.document.nodes.size())) {
        const Blunder::DesignNode& row = empty_layout.document.nodes[empty_layout.selected];
        for (int i = 0; i < static_cast<int>(row.lengths.size()); ++i) {
          if (row.lengths[i].name == "width") {
            crowded_width = i;
          }
        }
      }
      const DesignEdit narrow =
          Blunder::setDesignLength(second_text.source, empty_layout.selected, crowded_width, 80.0);
      const std::string crowded_placed = Blunder::placeDesignSource(narrow.source, 800.0f, 600.0f);
      expect_true("a narrow designer row does not crush its texts",
                  narrow.applied && crowded_placed.find("x: 120px;") != std::string::npos &&
                      crowded_placed.find("width: 120px;") != std::string::npos);
      const DesignEdit window_layout =
          Blunder::insertDesignElement(original, "page.slint",
                                       rectangle ? rectangle->id : 0, "FlexRow");
      const DesignNode* new_layout = nullptr;
      if (window_layout.selected >= 0 &&
          window_layout.selected < static_cast<int>(window_layout.document.nodes.size())) {
        new_layout = &window_layout.document.nodes[window_layout.selected];
      }
      expect_true("drop outside a layout lands on the window",
                  new_layout && new_layout->kind == "FlexboxLayout" && new_layout->flex_row &&
                      new_layout->parent == 0);
      expect_true("new layout is 200 by 80",
                  window_layout.source.find("width: 200px;") != std::string::npos &&
                      window_layout.source.find("height: 80px;") != std::string::npos);
      const DesignEdit editor_drop =
          Blunder::insertDesignElement(original, "project_manager.slint", 0, "Text");
      expect_true("project manager is editable by the designer",
                  editor_drop.applied && editor_drop.source != original);
      const DesignEdit editor_window_drop =
          Blunder::insertDesignElement(original, "editor_window.slint", 0, "Rectangle");
      expect_true("editor window is editable by the designer",
                  editor_window_drop.applied && editor_window_drop.source != original);
      const DesignEdit floating_drop =
          Blunder::insertDesignElement(original, "floating_panel_window.slint", 0, "Text");
      expect_true("floating panel is editable by the designer",
                  floating_drop.applied && floating_drop.source != original);
      const std::string player(sample);
      const DesignEdit player_drop =
          Blunder::insertDesignElement(player, "player_hud_window.slint", 0, "Rectangle");
      expect_true("player hud is editable by the designer",
                  player_drop.applied && player_drop.source != player);
      const DesignEdit controls =
          Blunder::insertDesignElement(original, "editor_controls.slint", 0, "Rectangle");
      expect_true("library file is editable by the designer",
                  controls.applied && controls.source != original);
      const DesignEdit content_browser =
          Blunder::insertDesignElement(original, "content_browser.slint", 0, "Text");
      expect_true("content browser is editable by the designer",
                  content_browser.applied && content_browser.source != original);
      expect_true("pages keep the runtime library only",
                  Blunder::designLibrary("page.slint").size() == 4 &&
                      !Blunder::designFileIsEditorUi("page.slint"));
      expect_true("editor ui classification and hot-refresh flags stay intact",
                  Blunder::designLibrary("editor_window.slint").size() == 4 &&
                      Blunder::designFileIsEditorUi("editor_window.slint") &&
                      Blunder::designFileIsEditorUi("floating_panel_window.slint") &&
                      Blunder::designFileIsEditorUi("project_manager.slint") &&
                      Blunder::designFileIsEditor("floating_panel_window.slint") &&
                      !Blunder::designFileIsEditor("player_hud_window.slint"));
      double parsed = -1.0;
      expect_true("junk number is refused", !Blunder::parseDesignNumber("abc", parsed));
      expect_true("negative number clamps to 0",
                  Blunder::parseDesignNumber("-4px", parsed) && parsed == 0.0);
      expect_true("plain number parses", Blunder::parseDesignNumber("12.5", parsed) &&
                                             parsed == 12.5);
      expect_true("disk change is detected", Blunder::designDiskChanged("a", "b") &&
                                                 !Blunder::designDiskChanged("a", "a"));
      const std::string kept = shrunk.source;
      expect_true("selection change keeps the edited number",
                  kept.find("width: 0px;") != std::string::npos);
    }
    expect_true("animation split ratio is 0.86",
                manager.root() && manager.root()->isSplit() &&
                    nearly_equal(manager.root()->splitRatio(), 0.86f));
  }

  {
    DockManager source;
    source.injectMissingDefaultPanels();
    if (source.root() && source.root()->isSplit()) {
      source.root()->setSplitRatio(0.42f);
    }
    const auto browser = source.findWidgetByPanelKind(DockPanelKind::content_browser);
    expect_true("browser exists before activate", browser != nullptr);
    if (browser) {
      source.activateWidget(browser->id());
    }
    const DockLayoutSnapshot snap = source.captureLayoutSnapshot();
    DockManager restored;
    expect_true("apply snapshot", restored.applyLayoutSnapshot(snap));
    expect_true("restored split ratio",
                restored.root() && restored.root()->isSplit() &&
                    nearly_equal(restored.root()->splitRatio(), 0.42f));
    const auto restored_browser =
        restored.findWidgetByPanelKind(DockPanelKind::content_browser);
    const auto restored_console = restored.findWidgetByPanelKind(DockPanelKind::console);
    expect_true("restored browser+console share a container",
                restored_browser && restored_console &&
                    restored_browser->ownerContainer() ==
                        restored_console->ownerContainer());
    if (restored_browser && restored_browser->ownerContainer()) {
      expect_true("active tab is content browser",
                  restored_browser->ownerContainer()->activeWidget() == restored_browser);
    }
  }

  {
    DockManager source;
    auto viewport = source.createWidget("Viewport", DockPanelKind::viewport);
    source.dockToRoot(viewport, DockSlot::center);
    source.injectMissingDefaultPanels();
    expect_true("inject keeps existing viewport",
                source.findWidgetByPanelKind(DockPanelKind::viewport) == viewport);
    expect_true("inject adds inspector beside viewport-only layout",
                hasPanel(source, DockPanelKind::inspector));
  }

  {
    DockLayoutSnapshot snap;
    snap.root.kind = DockNodeKind::container;
    snap.root.widgets.push_back(DockPanelKind::viewport);
    DockFloatingSnapshot floating;
    floating.rect = makeDockRect(12.0f, 24.0f, 320.0f, 220.0f);
    floating.native = false;
    floating.content.kind = DockNodeKind::container;
    floating.content.widgets.push_back(DockPanelKind::inspector);
    snap.floating.push_back(floating);
    DockAutoHideSnapshot hide;
    hide.kind = DockPanelKind::hierarchy;
    hide.edge = DockEdge::left;
    hide.expanded = true;
    hide.expanded_span = 310.0f;
    snap.auto_hide.push_back(hide);

    DockManager restored;
    expect_true("apply floating+auto-hide", restored.applyLayoutSnapshot(snap));
    expect_true("one floating node", restored.floatingNodes().size() == 1);
    if (!restored.floatingNodes().empty()) {
      expect_true("floating rect x",
                  nearly_equal(restored.floatingNodes()[0]->floatingRect().x, 12.0f));
    }
    const auto inspector = restored.findWidgetByPanelKind(DockPanelKind::inspector);
    const auto hierarchy = restored.findWidgetByPanelKind(DockPanelKind::hierarchy);
    expect_true("inspector is floating not auto-hide",
                inspector && !inspector->isAutoHide());
    expect_true("hierarchy is auto-hide on left",
                hierarchy && hierarchy->isAutoHide() &&
                    hierarchy->autoHideEdge() == DockEdge::left);
    restored.injectMissingDefaultPanels();
    expect_true("inject does not duplicate inspector",
                restored.findWidgetByPanelKind(DockPanelKind::inspector) == inspector);
    expect_true("inject adds browser into restored layout",
                hasPanel(restored, DockPanelKind::content_browser));
  }

  {
    const fs::path root = makeTempRoot();
    FileSystem file_system;
    FileSystemInitInfo fs_init;
    fs_init.project_root = root;
    file_system.initialize(fs_init);
    const eastl::string guid = "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
    expect_true("persist guid", persistEditorSessionRestore(file_system, &guid, nullptr));

    DockManager manager;
    manager.injectMissingDefaultPanels();
    if (manager.root() && manager.root()->isSplit()) {
      manager.root()->setSplitRatio(0.33f);
    }
    const DockLayoutSnapshot dock = manager.captureLayoutSnapshot();
    expect_true("persist dock keeps guid",
                persistEditorSessionRestore(file_system, nullptr, &dock));

    EditorSessionRestoreRecord loaded;
    expect_true("load merged record",
                loadProjectEditorSessionRestore(file_system, loaded));
    expect_true("guid survived dock write", loaded.last_live_guid == guid);
    expect_true("dock present", loaded.has_dock);
    expect_true("loaded split ratio",
                loaded.dock.root.kind == DockNodeKind::split &&
                    nearly_equal(loaded.dock.root.split_ratio, 0.33f));

    const eastl::string later = "ffffffff-0000-1111-2222-333333333333";
    expect_true("last guid write wins",
                persistEditorSessionRestore(file_system, &later, nullptr));
    EditorSessionRestoreRecord after;
    expect_true("reload after last write",
                loadProjectEditorSessionRestore(file_system, after));
    expect_true("last guid stored", after.last_live_guid == later);
    expect_true("dock still present after guid-only write", after.has_dock);

    const fs::path yaml_path = editorSessionRestorePath(file_system);
    {
      std::ofstream junk(yaml_path, std::ios::trunc);
      junk << "not: [ yaml: : :\n";
    }
    EditorSessionRestoreRecord bad;
    expect_true("unreadable restore fails closed",
                !loadEditorSessionRestore(yaml_path, bad) && bad.last_live_guid.empty() &&
                    !bad.has_dock);

    std::error_code ec;
    fs::remove_all(root, ec);
  }

  {
    const fs::path dir = fs::path(BLUNDER_REPO_ROOT) / "engine" / "src" / "runtime" /
                         "function" / "slint";
    expect_true("extension panel is a hot-refresh target",
                slintHotRefreshTarget(dir, dir / "extension_panel.slint") ==
                    SlintHotTarget::extension);
    expect_true("editor window is a hot-refresh target",
                slintHotRefreshTarget(dir, dir / "editor_window.slint") ==
                    SlintHotTarget::editor_window);
    expect_true("floating window is a hot-refresh target",
                slintHotRefreshTarget(dir, dir / "floating_panel_window.slint") ==
                    SlintHotTarget::editor_window);
    expect_true("project manager is a hot-refresh target",
                slintHotRefreshTarget(dir, dir / "project_manager.slint") ==
                    SlintHotTarget::editor_window);
    expect_true("player hud is not hot-refreshed",
                slintHotRefreshTarget(dir, dir / "player_hud_window.slint") ==
                    SlintHotTarget::none);
    expect_true("docking is not hot-refreshed",
                slintHotRefreshTarget(dir, dir / "docking_panel.slint") == SlintHotTarget::none);
    expect_true("menus are not hot-refreshed",
                slintHotRefreshTarget(dir, dir / "piercing_menu.slint") == SlintHotTarget::none);
    expect_true("a file outside the editor directory is not hot-refreshed",
                slintHotRefreshTarget(dir, dir / ".." / "outside.slint") == SlintHotTarget::none);
    expect_true(
        "an escaped import is refused",
        slintHotImportLeavesDirectory(dir, dir / "extension_panel.slint",
                                      "import { X } from \"../outside.slint\";\n"));
    expect_true(
        "a package import is refused",
        slintHotImportLeavesDirectory(dir, dir / "extension_panel.slint",
                                      "import { X } from \"@external/package.slint\";\n"));
    expect_true("an editor import stays inside",
                !slintHotImportLeavesDirectory(
                    dir, dir / "extension_panel.slint",
                    "import { EditorTheme } from \"editor_theme.slint\";\n"));

    SlintHotWatch watch;
    const auto first_stamp = fs::file_time_type::min();
    const auto saved_stamp = fs::file_time_type::max();
    expect_true("the first sight of a file does not refresh",
                watch.consider("extension_panel.slint", first_stamp, SlintHotTarget::extension) ==
                    SlintHotTarget::none);
    expect_true("an unchanged file does not refresh",
                watch.consider("extension_panel.slint", first_stamp, SlintHotTarget::extension) ==
                    SlintHotTarget::none);
    expect_true("a saved file is ready to refresh",
                watch.consider("extension_panel.slint", saved_stamp, SlintHotTarget::extension) ==
                    SlintHotTarget::extension);

    const std::string extension_source = [&] {
      std::ifstream in(dir / "extension_panel.slint", std::ios::binary);
      std::ostringstream buffer;
      buffer << in.rdbuf();
      return buffer.str();
    }();
    const SlintHotCompile compiled =
        slintHotCompileSource(dir, dir / "extension_panel.slint", extension_source);
    expect_true("extension panel compiles in the interpreter", compiled.ok);
    const SlintHotCompile broken = slintHotCompileSource(
        dir, dir / "extension_panel.slint",
        "export component ExtensionPanel inherits Rectangle {\n    Text { text: \"unterminated }\n}\n");
    expect_true("a broken extension panel does not compile", !broken.ok && !broken.error.empty());
    SlintHotPicture picture;
    picture.has_picture = true;
    picture.error = "previous";
    slintHotNoteCompile(picture, broken);
    expect_true("a compile error keeps the last picture",
                picture.has_picture && picture.error == broken.error);
    slintHotNoteCompile(picture, compiled);
    expect_true("a successful compile clears the error and keeps the picture",
                picture.has_picture && picture.error.empty());
    const SlintHotCompile docking = slintHotCompileSource(
        dir, dir / "docking_panel.slint",
        "export component Dock inherits Window { Text { text: \"no\"; } }\n");
    expect_true("docking is not compiled for hot refresh", !docking.ok);

    const fs::path hot_cpp = dir / "slint_hot_refresh.cpp";
    std::ifstream hot_in(hot_cpp);
    std::ostringstream hot_buffer;
    hot_buffer << hot_in.rdbuf();
    const std::string hot_text = hot_buffer.str();
    const fs::path system_cpp = dir / "slint_system.cpp";
    std::ifstream system_in(system_cpp);
    std::ostringstream system_buffer;
    system_buffer << system_in.rdbuf();
    const std::string system_text = system_buffer.str();
    const SlintHotFollowup failed = slintHotRefreshFollowup(dir / "editor_window.slint", false);
    expect_true("a compile error does not redraw, redock, or rebind",
                !failed.redraw && !failed.reapply_dock && !failed.rebind_callbacks);
    const SlintHotFollowup editor = slintHotRefreshFollowup(dir / "editor_window.slint", true);
    expect_true("a saved editor window redraws, redocks, and rebinds",
                editor.redraw && editor.reapply_dock && editor.rebind_callbacks);
    const SlintHotFollowup extension_follow =
        slintHotRefreshFollowup(dir / "extension_panel.slint", true);
    expect_true("a saved extension panel redraws and redocks",
                extension_follow.redraw && extension_follow.reapply_dock &&
                    !extension_follow.rebind_callbacks);
    const SlintHotFollowup floating =
        slintHotRefreshFollowup(dir / "floating_panel_window.slint", true);
    expect_true("a saved floating window redraws, redocks, and rebinds",
                floating.redraw && floating.reapply_dock && floating.rebind_callbacks);
    const SlintHotFollowup project = slintHotRefreshFollowup(dir / "project_manager.slint", true);
    expect_true("a saved project manager redraws and rebinds",
                project.redraw && !project.reapply_dock && project.rebind_callbacks);
    const SlintHotFollowup external_follow =
        slintHotRefreshFollowup(dir / "extensions" / "panel.slint", true);
    expect_true("a saved external panel redraws and redocks",
                external_follow.redraw && external_follow.reapply_dock &&
                    !external_follow.rebind_callbacks);
    const SlintHotFollowup hud = slintHotRefreshFollowup(dir / "player_hud_window.slint", true);
    expect_true("the player HUD is not hot-refreshed",
                !hud.redraw && !hud.reapply_dock && !hud.rebind_callbacks);
    expect_true("hot refresh reapplies docks and callbacks without reloading the process",
                hot_text.find("applyHotRefreshFollowup") != std::string::npos &&
                    system_text.find("reapplyDefaultPlacement") != std::string::npos &&
                    system_text.find("bindEditorWindowCallbacks") != std::string::npos &&
                    hot_text.find("relaunch") == std::string::npos &&
                    system_text.find("relaunch") == std::string::npos);
  }

  {
    DockManager manager;
    manager.injectMissingDefaultPanels();
    manager.dockBesideContentBrowser(
        manager.createWidget("Panel", DockPanelKind::external_panel));
    const auto extension_before = manager.findWidgetByPanelKind(DockPanelKind::extension);
    const auto external_before = manager.findWidgetByPanelKind(DockPanelKind::external_panel);
    const DockId extension_id = extension_before ? extension_before->id() : k_invalid_dock_id;
    const DockId external_id = external_before ? external_before->id() : k_invalid_dock_id;
    manager.reapplyDefaultPlacement();
    const auto extension = manager.findWidgetByPanelKind(DockPanelKind::extension);
    const auto external = manager.findWidgetByPanelKind(DockPanelKind::external_panel);
    const auto browser = manager.findWidgetByPanelKind(DockPanelKind::content_browser);
    expect_true("reapply keeps the extension widget",
                extension && extension->id() == extension_id);
    expect_true("reapply keeps the external panel widget",
                external && external->id() == external_id);
    expect_true(
        "reapply puts the external panel to the right of the extension panel",
        external && extension && browser && external->ownerContainer() &&
            extension->ownerContainer() && browser->ownerContainer() &&
            external->ownerContainer()->parent() &&
            external->ownerContainer()->parent() == extension->ownerContainer()->parent() &&
            external->ownerContainer()->parent()->splitDirection() == SplitDirection::horizontal &&
            external->ownerContainer()->parent()->first() == extension->ownerContainer() &&
            external->ownerContainer()->parent()->second() == external->ownerContainer() &&
            browser->ownerContainer()->parent() &&
            browser->ownerContainer()->parent()->second() == extension->ownerContainer()->parent());
    expect_true("reapply keeps the animation split ratio",
                manager.root() && manager.root()->isSplit() &&
                    nearly_equal(manager.root()->splitRatio(), 0.86f));
  }

  {
    const fs::path root = makeTempRoot();
    const fs::path exe_dir = root / "bin";
    fs::create_directories(exe_dir);
    const fs::path panel = externalPanelSlintPath(exe_dir);
    expect_true("external panel path is beside the executable",
                panel == exe_dir / "extensions" / "panel.slint");
    const ExternalPanelLoad missing = inspectExternalPanelFile(panel);
    expect_true("a missing external panel is skipped",
                !missing.present && !missing.ok && missing.error.empty());
    fs::create_directories(panel.parent_path());
    {
      std::ofstream out(panel);
      out << "export component Panel inherits Rectangle {\n    Text { text: \"Hello\"; }\n}\n";
    }
    const ExternalPanelLoad loaded = inspectExternalPanelFile(panel);
    expect_true("an external panel compiles", loaded.present && loaded.ok && loaded.error.empty());
    {
      std::ofstream sibling(panel.parent_path() / "sibling.slint");
      sibling << "export component Sibling inherits Rectangle { Text { text: \"S\"; } }\n";
      std::ofstream out(panel);
      out << "import { Sibling } from \"sibling.slint\";\n"
             "export component Panel inherits Rectangle { Sibling {} }\n";
    }
    const ExternalPanelLoad sibling = inspectExternalPanelFile(panel);
    expect_true("an external panel can import a file in its folder", sibling.ok);
    {
      std::ofstream out(panel);
      out << "import { Foo } from \"../outside.slint\";\n"
             "export component Panel inherits Rectangle {}\n";
    }
    const ExternalPanelLoad escaped = inspectExternalPanelFile(panel);
    expect_true("an external panel does not load a file outside its folder",
                escaped.present && !escaped.ok && !escaped.error.empty());
    {
      std::ofstream out(panel);
      out << "export component Panel inherits Rectangle {\n    Text { text: \"unterminated }\n}\n";
    }
    const ExternalPanelLoad broken = inspectExternalPanelFile(panel);
    expect_true("a broken external panel does not load",
                broken.present && !broken.ok && !broken.error.empty());
    {
      std::ofstream out(panel);
      out << "   \n";
    }
    const ExternalPanelLoad empty = inspectExternalPanelFile(panel);
    expect_true("an empty external panel does not load", empty.present && !empty.ok);
  }

  {
    const fs::path slint_dir = fs::path(BLUNDER_REPO_ROOT) / "engine" / "src" / "runtime" /
                               "function" / "slint";
    auto read_text = [](const fs::path& path) {
      std::ifstream in(path);
      std::ostringstream buffer;
      buffer << in.rdbuf();
      return buffer.str();
    };
    const std::string controls = read_text(slint_dir / "editor_controls.slint");
    const std::string editor = read_text(slint_dir / "editor_window.slint");
    const std::string hud = read_text(slint_dir / "player_hud_window.slint");
    const std::string designer = read_text(slint_dir / "slint_designer.cpp");
    expect_true("shared menu row, close button, and inline field exist",
                controls.find("export component EditorMenuRow") != std::string::npos &&
                    controls.find("export component EditorCloseButton") != std::string::npos &&
                    controls.find("export component EditorInlineText") != std::string::npos);
    expect_true("the editor view menu uses the shared row",
                editor.find("EditorMenuRow") != std::string::npos);
    expect_true("player HUD stays on its own controls",
                hud.find("EditorMenuRow") == std::string::npos &&
                    hud.find("EditorCloseButton") == std::string::npos &&
                    hud.find("EditorInlineText") == std::string::npos);
    expect_true("the designer offers only the runtime components",
                designer.find("\"Rectangle\"") != std::string::npos &&
                    designer.find("\"Text\"") != std::string::npos &&
                    designer.find("\"FlexColumn\"") != std::string::npos &&
                    designer.find("\"FlexRow\"") != std::string::npos &&
                    designer.find("\"EditorButton\"") == std::string::npos &&
                    designer.find("\"EditorTextField\"") == std::string::npos &&
                    designer.find("\"EditorToggle\"") == std::string::npos);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    g_runtime_global_context.m_logger_system.reset();
    return 1;
  }
  g_runtime_global_context.m_logger_system.reset();
  return 0;
}
