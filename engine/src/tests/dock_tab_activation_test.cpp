#include "runtime/function/ui/docking/dock_layout_model.h"
#include "runtime/function/ui/docking/dock_manager.h"
#include "runtime/function/ui/docking/dock_node.h"
#include "runtime/function/ui/docking/dock_widget.h"

#include <glm/vec2.hpp>

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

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

const Blunder::DockTileView* tileForPanel(const Blunder::DockLayoutModel& model,
                                          Blunder::DockPanelKind kind) {
  for (const Blunder::DockTileView& tile : model.tiles) {
    if (tile.active_panel_kind == kind) {
      return &tile;
    }
  }
  return nullptr;
}

}  // namespace

int main() {
  using namespace Blunder;

  {
    DockManager manager;
    manager.setHostRect(makeDockRect(0.0f, 0.0f, 1920.0f, 1080.0f));

    auto viewport = manager.createWidget("Viewport", DockPanelKind::viewport);
    manager.dockToRoot(viewport, DockSlot::center);
    const auto center = viewport->ownerContainer();
    expect_true("viewport has container", center != nullptr);

    auto content =
        manager.createWidget("Content Browser", DockPanelKind::content_browser);
    manager.dockWidget(center->id(), DockSlot::bottom, content);

    auto console = manager.createWidget("Console", DockPanelKind::console);
    const auto browser_container = content->ownerContainer();
    expect_true("content browser has container", browser_container != nullptr);
    manager.dockWidget(browser_container->id(), DockSlot::center, console);

    expect_true("console shares content-browser container",
                console->ownerContainer() == content->ownerContainer());

    const DockLayoutModel before = manager.buildLayoutModel();
    expect_true("console tab is active after docking onto browser",
                tileForPanel(before, DockPanelKind::console) != nullptr);
    expect_true("content browser is not the active tab yet",
                tileForPanel(before, DockPanelKind::content_browser) == nullptr);

    manager.activateWidget(content->id());
    const DockLayoutModel after = manager.buildLayoutModel();
    expect_true("activating content browser switches the shared tile",
                tileForPanel(after, DockPanelKind::content_browser) != nullptr);
    expect_true("console is no longer the active tab",
                tileForPanel(after, DockPanelKind::console) == nullptr);
  }

  {
    expect_true("viewport skips native OS float",
                !dockPanelOpensNativeOsWindow(DockPanelKind::viewport));
    expect_true("profiler skips native OS float",
                !dockPanelOpensNativeOsWindow(DockPanelKind::profiler));
    expect_true("console uses native OS float",
                dockPanelOpensNativeOsWindow(DockPanelKind::console));

    DockManager manager;
    manager.setHostRect(makeDockRect(0.0f, 0.0f, 1920.0f, 1080.0f));
    manager.setFloatingConfig(DockFloatingFlag::drag_preview |
                              DockFloatingFlag::native_os_window);

    auto viewport = manager.createWidget("Viewport", DockPanelKind::viewport);
    manager.dockToRoot(viewport, DockSlot::center);
    auto profiler =
        manager.createWidget("Profiler", DockPanelKind::profiler);
    manager.dockToRoot(profiler, DockSlot::bottom);

    const DockLayoutModel laid = manager.buildLayoutModel();
    const DockTabView* profiler_tab = nullptr;
    for (const DockTabView& tab : laid.tabs) {
      if (tab.panel_kind == DockPanelKind::profiler) {
        profiler_tab = &tab;
        break;
      }
    }
    expect_true("profiler tab exists", profiler_tab != nullptr);
    if (profiler_tab != nullptr) {
      const glm::vec2 start{profiler_tab->rect.x + profiler_tab->rect.width * 0.5f,
                            profiler_tab->rect.y + profiler_tab->rect.height * 0.5f};
      manager.beginDrag(profiler->id(), start);
      manager.handleDragMove({start.x + 24.0f, start.y});
      manager.endDrag();
    }
    expect_true("undocking profiler creates a float",
                manager.floatingNodes().size() == 1u);
    if (!manager.floatingNodes().empty()) {
      expect_true("profiler float is in-host, not native OS window",
                  !manager.isNativeFloating(manager.floatingNodes()[0]->id()));
    }
  }

  {
    DockManager wide;
    wide.setHostRect(makeDockRect(0.0f, 0.0f, 1920.0f, 1080.0f));
    auto viewport = wide.createWidget("Viewport", DockPanelKind::viewport);
    wide.dockToRoot(viewport, DockSlot::center);
    auto side = wide.createWidget("Hierarchy", DockPanelKind::hierarchy);
    wide.dockWidget(viewport->ownerContainer()->id(), DockSlot::right, side);
    const DockLayoutModel model = wide.buildLayoutModel();
    const DockTileView* viewport_tile = tileForPanel(model, DockPanelKind::viewport);
    const DockTileView* hierarchy_tile = tileForPanel(model, DockPanelKind::hierarchy);
    expect_true("wide split keeps the ratio",
                viewport_tile && hierarchy_tile &&
                    std::fabs(viewport_tile->content_rect.width - 1304.92f) < 1.0f &&
                    std::fabs(hierarchy_tile->content_rect.width - 614.08f) < 1.0f);

    // Hairline splitter geometry and resize behavior (horizontal & vertical).
    expect_true("default splitter thickness is 1px",
                std::fabs(wide.metrics().splitter_thickness - 1.0f) < 0.001f);
    expect_true("wide split has 1px vertical splitter spanning host width",
                model.splitters.size() == 1 &&
                    std::fabs(model.splitters[0].rect.width - 1.0f) < 0.001f &&
                    viewport_tile && hierarchy_tile &&
                    std::fabs(viewport_tile->content_rect.width +
                              model.splitters[0].rect.width +
                              hierarchy_tile->content_rect.width - 1920.0f) < 0.5f);
    wide.resizeSplitter(model.splitters[0].node_id, glm::vec2{960.0f, 400.0f});
    const DockLayoutModel resized_h = wide.buildLayoutModel();
    const DockTileView* vp_after = tileForPanel(resized_h, DockPanelKind::viewport);
    expect_true("horizontal resizeSplitter works with 1px thickness",
                vp_after && std::fabs(vp_after->content_rect.width - 960.0f) < 2.0f);

    DockManager vsplit;
    vsplit.setHostRect(makeDockRect(0.0f, 0.0f, 1280.0f, 800.0f));
    auto vtop = vsplit.createWidget("Viewport", DockPanelKind::viewport);
    vsplit.dockToRoot(vtop, DockSlot::center);
    auto vbot = vsplit.createWidget("Console", DockPanelKind::console);
    vsplit.dockToRoot(vbot, DockSlot::bottom);
    const DockLayoutModel vmodel = vsplit.buildLayoutModel();
    const DockTileView* vtop_tile = tileForPanel(vmodel, DockPanelKind::viewport);
    const DockTileView* vbot_tile = tileForPanel(vmodel, DockPanelKind::console);
    expect_true("vertical split has 1px horizontal splitter spanning host height",
                vmodel.splitters.size() == 1 &&
                    std::fabs(vmodel.splitters[0].rect.height - 1.0f) < 0.001f &&
                    vtop_tile && vbot_tile &&
                    std::fabs((vtop_tile->tab_bar_rect.height + vtop_tile->content_rect.height) +
                              vmodel.splitters[0].rect.height +
                              (vbot_tile->tab_bar_rect.height + vbot_tile->content_rect.height) -
                              800.0f) < 0.5f);

    DockManager narrow;
    narrow.setHostRect(makeDockRect(0.0f, 0.0f, 240.0f, 180.0f));
    auto narrow_viewport = narrow.createWidget("Viewport", DockPanelKind::viewport);
    narrow.dockToRoot(narrow_viewport, DockSlot::center);
    auto narrow_side = narrow.createWidget("Hierarchy", DockPanelKind::hierarchy);
    narrow.dockWidget(narrow_viewport->ownerContainer()->id(), DockSlot::right, narrow_side);
    const DockLayoutModel cramped = narrow.buildLayoutModel();
    const DockTileView* left = tileForPanel(cramped, DockPanelKind::viewport);
    const DockTileView* right = tileForPanel(cramped, DockPanelKind::hierarchy);
    expect_true("a small window does not crush dock panes",
                left && right && left->content_rect.width >= 120.0f - 0.5f &&
                    right->content_rect.width >= 120.0f - 0.5f &&
                    left->tab_bar_rect.height >= 32.0f - 0.5f &&
                    right->tab_bar_rect.height >= 32.0f - 0.5f);
  }

  const fs::path slint_dir = fs::path(BLUNDER_REPO_ROOT) / "engine" / "src" /
                             "runtime" / "function" / "slint";
  const fs::path docking_dir = fs::path(BLUNDER_REPO_ROOT) / "engine" / "src" /
                               "runtime" / "function" / "ui" / "docking";
  const std::string editor = read_file(slint_dir / "editor_window.slint");
  const std::string floating = read_file(slint_dir / "floating_panel_window.slint");
  const std::string float_host =
      read_file(docking_dir / "dock_floating_window_host.cpp");
  expect_true("editor_window.slint readable", !editor.empty());
  expect_true("floating_panel_window.slint readable", !floating.empty());
  expect_true("dock_floating_window_host.cpp readable", !float_host.empty());

  // Switching the shared bottom tabs must hide panels, not destroy them.
  // Destroying ConsolePanel (search TextInput / two-way binds) to create
  // ContentBrowser (ContextMenuArea) crashes Slint.
  expect_true("tile keeps browser alive when console is showing",
              contains(editor, "visible: tile.active-panel-kind == 4"));
  expect_true("tile keeps console alive when browser is showing",
              contains(editor, "visible: tile.active-panel-kind == 6"));
  expect_true("overlay keeps browser alive when console is showing",
              contains(editor, "visible: overlay.panel-kind == 4"));
  expect_true("overlay keeps console alive when browser is showing",
              contains(editor, "visible: overlay.panel-kind == 6"));
  expect_true("tile does not destroy ConsolePanel on tab switch",
              !contains(editor, "if tile.active-panel-kind == 6: ConsolePanel"));
  expect_true("overlay does not destroy ConsolePanel on tab switch",
              !contains(editor, "if overlay.panel-kind == 6: ConsolePanel"));
  expect_true("float keeps browser alive when console is showing",
              contains(floating, "visible: root.panel-kind == 4"));
  expect_true("float keeps console alive when browser is showing",
              contains(floating, "visible: root.panel-kind == 6"));
  expect_true("float does not destroy ConsolePanel on tab switch",
              !contains(floating, "if root.panel-kind == 6 : ConsolePanel"));
  expect_true("native float sync updates panel-kind when the active tab changes",
              contains(float_host, "widget->panelKind() != entry->panel_kind") ||
                  contains(float_host, "widget->panelKind() != entry.panel_kind") ||
                  contains(float_host, "entry.panel_kind != widget->panelKind()") ||
                  contains(float_host, "entry->panel_kind != widget->panelKind()"));

  // Hairline splitter chrome invariants.
  const std::string docking_slint = read_file(slint_dir / "docking_panel.slint");
  const std::string browser_slint = read_file(slint_dir / "content_browser.slint");
  expect_true("docking_panel.slint readable", !docking_slint.empty());
  expect_true("content_browser.slint readable", !browser_slint.empty());
  expect_true("DockSplittersLayer uses wider transparent hit area with 1px line",
              contains(docking_slint, "hit-thickness: 7px;") &&
                  contains(docking_slint, "width: handle.vertical ? 1px : parent.width;") &&
                  contains(docking_slint, "height: handle.vertical ? parent.height : 1px;"));
  expect_true("DockAutoHideOverlaysLayer draws 1px line inside resize handle",
              contains(docking_slint, "width: (overlay.edge == 0 || overlay.edge == 1) ? 1px : parent.width;") &&
                  contains(docking_slint, "height: (overlay.edge == 2 || overlay.edge == 3) ? 1px : parent.height;"));
  expect_true("content_browser tree/grid divider is 1px",
              !contains(browser_slint, "width: 3px;\n                    background: EditorTheme.hairline;") &&
                  !contains(browser_slint, "width: 3px;\r\n                    background: EditorTheme.hairline;") &&
                  contains(browser_slint, "// Vertical divider (tree ↔ grid)"));
  expect_true("editor_window docked tiles remove 4-sided 1px border",
              contains(editor, "border-width: 0px;\n                    // Viewport chrome is square") ||
                  contains(editor, "border-width: 0px;\r\n                    // Viewport chrome is square"));

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "dock_tab_activation_test: all passed\n");
  return 0;
}
