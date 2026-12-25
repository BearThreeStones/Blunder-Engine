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

}  // namespace

int main() {
  const fs::path repo = fs::path(BLUNDER_REPO_ROOT);
  const fs::path slint_path = repo / "engine" / "src" / "runtime" / "function" /
                              "slint" / "camera_preview_panel.slint";
  const fs::path slint_cpp_path = repo / "engine" / "src" / "runtime" /
                                  "function" / "slint" / "slint_system.cpp";
  const fs::path render_path = repo / "engine" / "src" / "runtime" / "function" /
                               "render" / "render_system.cpp";
  const fs::path deferred_path = repo / "engine" / "src" / "runtime" /
                                 "function" / "render" / "deferred" /
                                 "deferred_render_path.cpp";
  const fs::path gpu_driven_h_path = repo / "engine" / "src" / "runtime" /
                                     "function" / "render" / "gpu_driven" /
                                     "gpu_driven_renderer.h";

  const std::string panel = read_file(slint_path);
  const std::string slint_cpp = read_file(slint_cpp_path);
  const std::string render = read_file(render_path);
  const std::string deferred = read_file(deferred_path);
  const std::string gpu_driven_h = read_file(gpu_driven_h_path);
  expect_true("camera_preview_panel.slint readable", !panel.empty());
  expect_true("slint_system.cpp readable", !slint_cpp.empty());
  expect_true("render_system.cpp readable", !render.empty());
  expect_true("deferred_render_path.cpp readable", !deferred.empty());
  expect_true("gpu_driven_renderer.h readable", !gpu_driven_h.empty());

  // Selecting a Camera must not destroy/recreate the PiP chrome. Root already
  // has visible:; a nested `if preview-visible` rebuilds the panel every switch.
  expect_true("camera preview chrome stays in the tree while hidden",
              contains(panel, "panel := Rectangle"));
  expect_true("camera preview does not destroy chrome on select",
              !contains(panel,
                        "if root.preview-visible && !root.layout-drag-active: "
                        "panel := Rectangle"));

  // Selecting a Camera already requestViewportRedraws. Forcing the main
  // viewport every idle tick while preview is up double-renders the scene.
  expect_true("idle camera preview does not force every main viewport frame",
              !contains(render, "if (shouldForceViewportForCameraPreview())"));

  // Camera Preview runs in the same command buffer as Viewport; GPU-driven
  // per-view UBOs/descriptor sets must be isolated so preview never overwrites
  // the viewport camera matrices.
  expect_true("gpu_driven isolates camera preview view slot",
              contains(gpu_driven_h, "k_camera_preview_view_slot = 1u") &&
                  contains(deferred, "GpuDrivenRenderer::viewSlotForCameraPreview(") &&
                  contains(deferred, "stream == SecondaryStream::camera_preview)"));

  // Camera Preview must stay shadows-off, never defer display to volumetric
  // fog, and never run the Viewport froxel clustered lighting pass.
  expect_true("camera preview disables shadows and defer_display_to_fog",
              contains(render, "preview_state.shadows_enabled = false;") &&
                  contains(render, "preview_state.defer_display_to_fog = false;") &&
                  contains(render, "preview_state.mesh_shadows = nullptr;"));
  expect_true("deferred lighting scopes froxel clustering to viewport stream",
              contains(deferred,
                       "const bool use_clustered_froxels = stream == "
                       "SecondaryStream::viewport;") &&
                  contains(deferred,
                           "ForwardRenderPath::cameraPreviewDescriptorFrame("
                           "frame_index)"));

  // Slint's Image holds a CoW SharedPixelBuffer; mutating a retained buffer
  // without re-binding freezes Camera Preview on the first frame ever shown.
  expect_true("setCameraPreviewImage binds fresh SharedPixelBuffer every upload",
              !contains(slint_cpp, "m_camera_preview_slint_image_bound") &&
                  contains(slint_cpp, "ui->set_camera_preview_image(image);"));

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "camera_preview_pacing_test: all passed\n");
  return 0;
}
