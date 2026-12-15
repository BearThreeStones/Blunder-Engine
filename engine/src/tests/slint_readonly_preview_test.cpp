#include "runtime/function/slint/slint_readonly_preview.h"

#include <slint-platform.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

class PreviewTestPlatform final : public slint::platform::Platform {
 public:
  std::unique_ptr<slint::platform::WindowAdapter> create_window_adapter() override {
    if (auto preview = Blunder::acquireSlintPreviewWindowAdapter()) {
      return preview;
    }
    std::fprintf(stderr, "FAIL unexpected non-preview window\n");
    ++g_failures;
    return {};
  }
};

void write_file(const fs::path& path, const std::string& text) {
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  output << text;
}

void bump_mtime(const fs::path& path) {
  const auto stamp = fs::last_write_time(path);
  fs::last_write_time(path, stamp + std::chrono::seconds(2));
}

void test_source_filter() {
  expect_true("exported window",
              Blunder::slintSourceExportsWindow(
                  "export component Foo inherits Window {\n}\n"));
  expect_true("rectangle is not a window",
              !Blunder::slintSourceExportsWindow(
                  "export component Foo inherits Rectangle {}\n"));
  expect_true("commented export is ignored",
              !Blunder::slintSourceExportsWindow(
                  "// export component Foo inherits Window {}\n"));
  expect_true("private window is ignored",
              !Blunder::slintSourceExportsWindow("component Foo inherits Window {}\n"));
}

void test_directory_and_snapshot() {
  const fs::path dir = fs::temp_directory_path() / "blunder-slint-preview-test";
  fs::remove_all(dir);
  fs::create_directories(dir);
  write_file(dir / "panel.slint", "export component Panel inherits Rectangle {}\n");
  write_file(dir / "aaa.slint",
             "export component Aaa inherits Window { background: #224466; }\n");
  write_file(dir / "project_manager.slint",
             "export component ProjectManagerWindow inherits Window { background: #112233; }\n");

  Blunder::SlintReadonlyPreview preview(dir.string());
  preview.setViewport(180, 100);
  expect_true("first tick reports a change", preview.tick());
  expect_true("rectangle file is hidden", preview.fileNames().size() == 2);
  expect_true("project manager is the default file",
              preview.fileName() == "project_manager.slint");
  expect_true("preview has an image", preview.hasImage());
  expect_true("snapshot matches the panel width", preview.imageWidth() == 180);
  expect_true("snapshot matches the panel height", preview.imageHeight() == 100);
  expect_true("compile error is empty", preview.errorText().empty());
  const uint64_t good = preview.imageFingerprint();
  expect_true("snapshot has pixels", good != 0);

  write_file(dir / "project_manager.slint",
             "export component ProjectManagerWindow inherits Window { !!! }\n");
  bump_mtime(dir / "project_manager.slint");
  preview.tick();
  expect_true("failed compile keeps the image", preview.hasImage());
  expect_true("failed compile keeps the pixels", preview.imageFingerprint() == good);
  expect_true("failed compile shows an error", !preview.errorText().empty());

  expect_true("can move to the next window file", preview.canSelectRelative(1));
  preview.selectRelative(1);
  preview.tick();
  expect_true("selection switched", preview.fileName() == "aaa.slint");
  expect_true("switched file still previews", preview.hasImage());
  expect_true("switched file compiled", preview.errorText().empty());

  const fs::path ui = fs::path(BLUNDER_REPO_ROOT) / "engine/src/runtime/function/slint";
  Blunder::SlintReadonlyPreview shipped(ui.string());
  shipped.setViewport(320, 180);
  shipped.tick();
  expect_true("shipped list starts at project_manager.slint",
              shipped.fileName() == "project_manager.slint");
  expect_true("shipped project_manager.slint compiles", shipped.errorText().empty());
  if (!shipped.errorText().empty()) {
    std::fprintf(stderr, "shipped preview error: %s\n", shipped.errorText().c_str());
  }
  expect_true("shipped project_manager.slint has a snapshot", shipped.hasImage());
  expect_true("shipped snapshot uses the panel size",
              shipped.imageWidth() == 320 && shipped.imageHeight() == 180);
}

}  // namespace

int main() {
  test_source_filter();
  slint::platform::set_platform(std::make_unique<PreviewTestPlatform>());
  test_directory_and_snapshot();
  if (g_failures != 0) {
    std::fprintf(stderr, "slint_readonly_preview_test: %d failed\n", g_failures);
    return 1;
  }
  std::printf("slint_readonly_preview_test: all passed\n");
  return 0;
}
