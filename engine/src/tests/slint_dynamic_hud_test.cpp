#include "runtime/core/reflection/engine_c_abi.h"
#include "runtime/function/slint/slint_dynamic_hud.h"

#include <slint-platform.h>

#include <cmath>
#include <cstdint>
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

class HeadlessHudAdapter final : public slint::platform::WindowAdapter {
 public:
  HeadlessHudAdapter()
      : m_renderer(slint::platform::SoftwareRenderer::RepaintBufferType::NewBuffer) {}

  void request_redraw() override {}
  void set_size(slint::PhysicalSize size) override { m_size = size; }
  slint::PhysicalSize size() override { return m_size; }
  slint::platform::AbstractRenderer& renderer() override { return m_renderer; }

 private:
  slint::platform::SoftwareRenderer m_renderer;
  slint::PhysicalSize m_size{{320, 240}};
};

class HeadlessHudPlatform final : public slint::platform::Platform {
 public:
  std::unique_ptr<slint::platform::WindowAdapter> create_window_adapter() override {
    return std::make_unique<HeadlessHudAdapter>();
  }
};

void write_text(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out << content;
}

void write_1x1_png(const fs::path& path) {
  // Valid 1x1 RGBA opaque white PNG (including full IEND CRC 42 60 82).
  static constexpr uint8_t kValidPng[70] = {
      0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
      0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
      0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00, 0x00, 0x00,
      0x0D, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0xF8, 0xCF, 0xC0, 0xF0,
      0x1F, 0x00, 0x05, 0x00, 0x01, 0xFF, 0x89, 0x99, 0x3D, 0x1D, 0x00, 0x00,
      0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
  };
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(kValidPng), sizeof(kValidPng));
}

}  // namespace

int main() {
  using namespace Blunder;
  slint::platform::set_platform(std::make_unique<HeadlessHudPlatform>());

  const fs::path base =
      fs::temp_directory_path() / "blunder_slint_dynamic_hud_test";
  fs::remove_all(base);
  const fs::path project_root = base / "proj";
  const fs::path hud_dir = project_root / "Assets" / "UI";
  fs::create_directories(hud_dir);
  write_text(base / "outside.slint", "export component Outside inherits Rectangle {}\n");
  write_text(project_root / "Assets" / "escape.slint",
             "export component Escaped inherits Rectangle {}\n");
  write_text(hud_dir / "bad_import.slint",
             "import { Escaped } from \"../escape.slint\";\n"
             "export component BadHud inherits Window { Escaped {} }\n");
  write_text(hud_dir / "bad_bare_import.slint",
             "import \"../escape.slint\";\n"
             "export component BadBareHud inherits Window {}\n");
  write_text(hud_dir / "bad_module.slint",
             "import { Foo } from \"evil-stdlib.slint\";\n"
             "export component BadModuleHud inherits Window {}\n");
  write_text(hud_dir / "good_stdlib.slint",
             "import { Button } from \"std-widgets.slint\";\n"
             "export component GoodStdlibHud inherits Window {\n"
             "    Button { text: \"OK\"; }\n"
             "}\n");
  write_text(hud_dir / "bad_image_url.slint",
             "export component BadImageHud inherits Window {\n"
             "    Image { source: @image-url(\"../../../escape.png\"); }\n"
             "}\n");
  write_text(hud_dir / "good_image_url.slint",
             "export component GoodImageHud inherits Window {\n"
             "    Image { source: @image-url(\"icon.png\"); }\n"
             "}\n");
  write_text(hud_dir / "not_a_window.slint",
             "export component NotAWindow inherits Rectangle {}\n");
  write_text(hud_dir / "broken.slint",
             "export component BrokenHud inherits Window { property <int> x = ; }\n");
  write_1x1_png(project_root / "Assets" / "UI" / "icon.png");
  write_1x1_png(base / "escape.png");
  write_text(hud_dir / "custom_hud.slint",
             "export component CustomHud inherits Window {\n"
             "    in-out property <image> viewport-image;\n"
             "    in-out property <bool> viewport-image-ready: false;\n"
             "    in-out property <string> subtitle-text: \"\";\n"
             "    in-out property <bool> subtitle-visible: false;\n"
             "    in-out property <int> prompt-count: 0;\n"
             "    in-out property <float> prompt-x: 0.0;\n"
             "    in-out property <image> prompt-icon;\n"
             "    callback start-clicked();\n"
             "    callback action-fired(string);\n"
             "}\n");

  SlintDynamicHud hud;
  std::string err;

  int is_dyn = -1;
  expect_true("inactive dynamic hud reports 0",
              blunder_hud_is_dynamic(&is_dyn) == BLUNDER_ENGINE_OK &&
                  is_dyn == 0);

  expect_true("empty path returns false cleanly",
              !hud.loadFromProject(project_root, "", {}, false, &err) &&
                  err.empty() && !hud.isLoaded());

  expect_true("path traversal rejected",
              !hud.loadFromProject(project_root, "../outside.slint", {}, false,
                                   &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("absolute path rejected",
              !hud.loadFromProject(project_root,
                                   (hud_dir / "custom_hud.slint").string(), {},
                                   false, &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("escaping import rejected",
              !hud.loadFromProject(project_root, "Assets/UI/bad_import.slint",
                                   {}, false, &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("bare escaping import rejected",
              !hud.loadFromProject(project_root,
                                   "Assets/UI/bad_bare_import.slint", {}, false,
                                   &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("disallowed bare module rejected",
              !hud.loadFromProject(project_root, "Assets/UI/bad_module.slint",
                                   {}, false, &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("allowed std-widgets.slint import succeeds",
              hud.loadFromProject(project_root, "Assets/UI/good_stdlib.slint",
                                  {}, false, &err) &&
                  hud.isLoaded() && err.empty());
  hud.unload();

  expect_true("escaping @image-url rejected",
              !hud.loadFromProject(project_root,
                                   "Assets/UI/bad_image_url.slint", {}, false,
                                   &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("project-relative @image-url accepted",
              hud.loadFromProject(project_root,
                                  "Assets/UI/good_image_url.slint", {}, false,
                                  &err) &&
                  hud.isLoaded() && err.empty());
  hud.unload();

  expect_true("non-Window root component rejected",
              !hud.loadFromProject(project_root, "Assets/UI/not_a_window.slint",
                                   {}, false, &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("syntax error fails cleanly",
              !hud.loadFromProject(project_root, "Assets/UI/broken.slint", {},
                                   false, &err) &&
                  !err.empty() && !hud.isLoaded());

  expect_true("valid hud loads",
              hud.loadFromProject(project_root, "Assets/UI/custom_hud.slint",
                                  {}, false, &err) &&
                  hud.isLoaded() && err.empty());
  SlintDynamicHud::setActiveInstance(&hud);

  expect_true("active dynamic hud reports 1",
              blunder_hud_is_dynamic(&is_dyn) == BLUNDER_ENGINE_OK &&
                  is_dyn == 1);
  expect_true("has viewport-image property", hud.hasProperty("viewport-image"));
  expect_true("has viewport-image-ready property",
              hud.hasProperty("viewport-image-ready"));

  expect_true("set/get bool round-trip",
              blunder_hud_set_bool("subtitle-visible", 1) == BLUNDER_ENGINE_OK);
  int bval = 0;
  expect_true("get bool returns 1",
              blunder_hud_get_bool("subtitle-visible", &bval) ==
                      BLUNDER_ENGINE_OK &&
                  bval == 1);

  expect_true("set int",
              blunder_hud_set_int("prompt-count", 3) == BLUNDER_ENGINE_OK);
  int ival = 0;
  expect_true("get int returns 3",
              blunder_hud_get_int("prompt-count", &ival) == BLUNDER_ENGINE_OK &&
                  ival == 3);

  expect_true("set float",
              blunder_hud_set_float("prompt-x", 42.5f) == BLUNDER_ENGINE_OK);
  float fval = 0.0f;
  expect_true("get float returns 42.5",
              blunder_hud_get_float("prompt-x", &fval) == BLUNDER_ENGINE_OK &&
                  std::fabs(fval - 42.5f) < 1e-3f);

  expect_true("set string",
              blunder_hud_set_string("subtitle-text", "Hello HUD") ==
                  BLUNDER_ENGINE_OK);
  char sbuf[64]{};
  expect_true("get string returns Hello HUD",
              blunder_hud_get_string("subtitle-text", sbuf, sizeof(sbuf)) ==
                      BLUNDER_ENGINE_OK &&
                  std::string(sbuf) == "Hello HUD");

  expect_true("missing property returns error",
              blunder_hud_set_int("does-not-exist", 1) == BLUNDER_ENGINE_ERROR &&
                  blunder_hud_get_int("does-not-exist", &ival) ==
                      BLUNDER_ENGINE_ERROR);

  expect_true("set image rejects traversal",
              blunder_hud_set_image("prompt-icon", "../escape.png") ==
                  BLUNDER_ENGINE_ERROR);
  expect_true("set image accepts project png",
              blunder_hud_set_image("prompt-icon", "Assets/UI/icon.png") ==
                  BLUNDER_ENGINE_OK);

  expect_true("invoke start-clicked", hud.invokeCallback("start-clicked"));
  expect_true("invoke action-fired",
              hud.invokeCallback("action-fired", "save"));

  char cb_name[64]{};
  char cb_arg[64]{};
  int has_ev = 0;
  expect_true("poll first callback",
              blunder_hud_poll_callback(cb_name, sizeof(cb_name), cb_arg,
                                        sizeof(cb_arg), &has_ev) ==
                      BLUNDER_ENGINE_OK &&
                  has_ev == 1 && std::string(cb_name) == "start-clicked" &&
                  std::string(cb_arg).empty());
  expect_true("poll second callback",
              blunder_hud_poll_callback(cb_name, sizeof(cb_name), cb_arg,
                                        sizeof(cb_arg), &has_ev) ==
                      BLUNDER_ENGINE_OK &&
                  has_ev == 1 && std::string(cb_name) == "action-fired" &&
                  std::string(cb_arg) == "save");
  expect_true("poll empty queue",
              blunder_hud_poll_callback(cb_name, sizeof(cb_name), cb_arg,
                                        sizeof(cb_arg), &has_ev) ==
                      BLUNDER_ENGINE_OK &&
                  has_ev == 0);

  hud.unload();
  expect_true("unload resets blunder_hud_is_dynamic to 0",
              blunder_hud_is_dynamic(&is_dyn) == BLUNDER_ENGINE_OK &&
                  is_dyn == 0);

  fs::remove_all(base);
  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
