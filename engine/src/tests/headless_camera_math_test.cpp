#include "runtime/function/render/headless_camera_math.h"

#include <cmath>
#include <cstdio>

#include <glm/glm.hpp>

#include "runtime/function/render/editor_camera.h"
#include "runtime/function/render/gizmo/translate_modal_session.h"
#include "runtime/function/render/viewport_unproject.h"
#include "runtime/function/scene/play_camera_resolve.h"

namespace {

int g_failures = 0;

void expectTrue(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", label);
    ++g_failures;
  }
}

bool nearFloat(float a, float b, float eps = 1e-5f) {
  const float scale = std::fmax(1.0f, std::fmax(std::fabs(a), std::fabs(b)));
  return std::fabs(a - b) <= eps * scale;
}

bool nearVec3(const Blunder::Vec3& a, const Blunder::Vec3& b,
              float eps = 1e-5f) {
  return nearFloat(a.x, b.x, eps) && nearFloat(a.y, b.y, eps) &&
         nearFloat(a.z, b.z, eps);
}

bool nearMat4(const Blunder::Mat4& a, const Blunder::Mat4& b,
              float eps = 1e-5f) {
  for (int c = 0; c < 4; ++c) {
    for (int r = 0; r < 4; ++r) {
      if (!nearFloat(a[c][r], b[c][r], eps)) {
        return false;
      }
    }
  }
  return true;
}

void expectRenderViewMatchesEditorCamera(const char* label,
                                         const Blunder::RenderView& rv,
                                         const Blunder::EditorCamera& cam) {
  char buf[256];
  std::snprintf(buf, sizeof(buf), "%s: valid", label);
  expectTrue(buf, rv.valid);
  std::snprintf(buf, sizeof(buf), "%s: position", label);
  expectTrue(buf, nearVec3(rv.position, cam.getPosition()));
  std::snprintf(buf, sizeof(buf), "%s: focal_point", label);
  expectTrue(buf, nearVec3(rv.focal_point, cam.getFocalPoint()));
  std::snprintf(buf, sizeof(buf), "%s: distance", label);
  expectTrue(buf, nearFloat(rv.distance, cam.getDistance()));
  std::snprintf(buf, sizeof(buf), "%s: forward", label);
  expectTrue(buf, nearVec3(rv.forward, cam.getForwardDirection()));
  std::snprintf(buf, sizeof(buf), "%s: right", label);
  expectTrue(buf, nearVec3(rv.right, cam.getRightDirection()));
  std::snprintf(buf, sizeof(buf), "%s: up", label);
  expectTrue(buf, nearVec3(rv.up, cam.getUpDirection()));
  std::snprintf(buf, sizeof(buf), "%s: view", label);
  expectTrue(buf, nearMat4(rv.view, cam.getViewMatrix()));
  std::snprintf(buf, sizeof(buf), "%s: projection", label);
  expectTrue(buf, nearMat4(rv.projection, cam.getProjectionMatrix()));
  std::snprintf(buf, sizeof(buf), "%s: projection Y-flip", label);
  expectTrue(buf, rv.projection[1][1] < 0.0f);
  std::snprintf(buf, sizeof(buf), "%s: near_clip", label);
  expectTrue(buf, nearFloat(rv.near_clip, cam.getNearClip()));
  std::snprintf(buf, sizeof(buf), "%s: far_clip", label);
  expectTrue(buf, nearFloat(rv.far_clip, cam.getFarClip()));
  std::snprintf(buf, sizeof(buf), "%s: vertical_fov", label);
  expectTrue(buf, nearFloat(rv.vertical_fov, cam.getVerticalFov()));
  std::snprintf(buf, sizeof(buf), "%s: projection_mode", label);
  expectTrue(buf, rv.projection_mode == cam.getProjectionMode());
}

}  // namespace

int main() {
  using namespace Blunder;

  ViewportRect viewport{};
  viewport.origin_x = 0;
  viewport.origin_y = 0;
  viewport.logical_width = 1280.0f;
  viewport.logical_height = 720.0f;
  viewport.render_width = 1280.0f;
  viewport.render_height = 720.0f;

  // 1. Sponza AABB
  {
    const AABB sponza(Vec3(-1921.0f, -1105.0f, -126.0f),
                      Vec3(1800.0f, 1183.0f, 1429.0f));
    const float radius = glm::length(sponza.extents());
    const RenderView rv = computeWorldAabbRenderView(sponza, viewport);

    EditorCamera cam(nullptr);
    cam.setViewportRect(0, 0, 1280.0f, 720.0f, 1280.0f, 720.0f);
    cam.snapFocusOnAABB(sponza);

    expectRenderViewMatchesEditorCamera("Sponza AABB", rv, cam);
    expectTrue("Sponza eye above roof", rv.position.z > sponza.max.z);
    expectTrue("Sponza distance >= 3*radius", rv.distance >= radius * 3.0f);

    const Mat4 vp = rv.projection * rv.view;
    bool all_corners_framed = true;
    for (int mask = 0; mask < 8; ++mask) {
      const Vec3 corner((mask & 1) ? sponza.max.x : sponza.min.x,
                        (mask & 2) ? sponza.max.y : sponza.min.y,
                        (mask & 4) ? sponza.max.z : sponza.min.z);
      const Vec4 clip = vp * Vec4(corner, 1.0f);
      if (clip.w <= 1e-4f) {
        all_corners_framed = false;
        break;
      }
      const float ndc_x = clip.x / clip.w;
      const float ndc_y = clip.y / clip.w;
      if (ndc_x < -1.15f || ndc_x > 1.15f || ndc_y < -1.15f ||
          ndc_y > 1.15f) {
        all_corners_framed = false;
        break;
      }
    }
    expectTrue("Sponza 8 corners framed in NDC [-1.15, 1.15]",
               all_corners_framed);
  }

  // 2. Dog AABB
  {
    const AABB dog(Vec3(-0.5f, -0.5f, 0.0f), Vec3(0.5f, 0.5f, 1.5f));
    const float radius = glm::length(dog.extents());
    const RenderView rv = computeWorldAabbRenderView(dog, viewport);

    EditorCamera cam(nullptr);
    cam.setViewportRect(0, 0, 1280.0f, 720.0f, 1280.0f, 720.0f);
    cam.snapFocusOnAABB(dog);

    expectRenderViewMatchesEditorCamera("Dog AABB", rv, cam);
    expectTrue("Dog distance < 8.0", rv.distance < 8.0f);
    expectTrue("Dog distance < 3*radius", rv.distance < radius * 3.0f);
    expectTrue("Dog eye above min.z", rv.position.z > dog.min.z);
  }

  // 3. Long-distance LOOKAT
  {
    const Vec3 eye(-5500.0f, -6200.0f, 4200.0f);
    const Vec3 target(-60.0f, 40.0f, 650.0f);
    const RenderView rv = computeLookAtRenderView(eye, target, viewport);

    EditorCamera cam(nullptr);
    cam.setViewportRect(0, 0, 1280.0f, 720.0f, 1280.0f, 720.0f);
    cam.snapLookAt(eye, target);

    expectRenderViewMatchesEditorCamera("Far LOOKAT", rv, cam);
    expectTrue("Far LOOKAT dynamic near > 10",
               rv.near_clip > 10.0f && rv.near_clip < rv.far_clip * 0.5f);

    const Vec4 clip = rv.projection * rv.view * Vec4(target, 1.0f);
    expectTrue("Far LOOKAT target clip.w > 1e-4", clip.w > 1e-4f);
    const float ndc_z = clip.z / clip.w;
    expectTrue("Far LOOKAT target ndc.z in (0, 0.999)",
               ndc_z > 0.0f && ndc_z < 0.999f);
  }

  // 4. parseLookatEnv cases
  {
    Vec3 eye(1.0f, 2.0f, 3.0f);
    Vec3 target(4.0f, 5.0f, 6.0f);
    expectTrue("parseLookatEnv nullptr", !parseLookatEnv(nullptr, eye, target));
    expectTrue("parseLookatEnv empty", !parseLookatEnv("", eye, target));
    expectTrue("parseLookatEnv too few",
               !parseLookatEnv("1,2,3,4,5", eye, target));
    expectTrue("parseLookatEnv preserves outputs on failure",
               nearVec3(eye, Vec3(1.0f, 2.0f, 3.0f)) &&
                   nearVec3(target, Vec3(4.0f, 5.0f, 6.0f)));
    expectTrue("parseLookatEnv valid",
               parseLookatEnv("-5500.5,-6200.25,4200,-60,40.5,650", eye,
                              target));
    expectTrue("parseLookatEnv eye values",
               nearVec3(eye, Vec3(-5500.5f, -6200.25f, 4200.0f)));
    expectTrue("parseLookatEnv target values",
               nearVec3(target, Vec3(-60.0f, 40.5f, 650.0f)));
  }

  // 5. Degenerate computeLookAtRenderView
  {
    const RenderView rv = computeLookAtRenderView(
        Vec3(1.0f, 2.0f, 3.0f), Vec3(1.0f, 2.0f, 3.0f), viewport);
    expectTrue("Degenerate eye==target invalid", !rv.valid);
  }

  // 6. min_eye_z lift recomputes near_clip and projection consistently
  {
    // Flat wide box under wide vertical FOV so initial eye.z < min_eye_z.
    const AABB flat_wide(Vec3(-4.0f, -4.0f, 0.0f), Vec3(4.0f, 4.0f, 0.1f));
    HeadlessCameraParams params{};
    params.viewport = viewport;
    params.vertical_fov = glm::radians(90.0f);
    params.base_near_clip = 0.001f;  // force dynamic near = distance * 0.002f

    const RenderView rv = computeWorldAabbRenderView(flat_wide, params);
    expectTrue("min_eye_z lift valid", rv.valid);
    const float expected_near =
        glm::max(params.base_near_clip, rv.distance * 0.002f);
    expectTrue("min_eye_z lift near matches final distance",
               nearFloat(rv.near_clip, expected_near));

    // Recover baked near plane from Vulkan ZO perspective projection:
    // P[2][2] = f / (n - f), P[3][2] = (f * n) / (n - f) => n = P[3][2] / P[2][2]
    const float baked_near = rv.projection[3][2] / rv.projection[2][2];
    expectTrue("min_eye_z lift projection baked near matches rv.near_clip",
               nearFloat(baked_near, rv.near_clip, 1e-4f));

    // Also verify default-base-near parity with EditorCamera::snapFocusOnAABB
    HeadlessCameraParams cam_params{};
    cam_params.viewport = viewport;
    cam_params.vertical_fov = glm::radians(90.0f);
    const RenderView rv_cam = computeWorldAabbRenderView(flat_wide, cam_params);

    EditorCamera cam(nullptr);
    cam.setViewportRect(0, 0, 1280.0f, 720.0f, 1280.0f, 720.0f);
    cam.setVerticalFov(glm::radians(90.0f));
    cam.snapFocusOnAABB(flat_wide);
    expectRenderViewMatchesEditorCamera("min_eye_z lift", rv_cam, cam);
  }

  // 7. fromResolvedPlayCamera sanity check
  {
    PlayCameraResolveInput input{};
    input.entity_id = 42;
    input.world = glm::translate(Mat4(1.0f), Vec3(0.0f, -5.0f, 2.0f));
    input.camera.is_main = true;
    input.camera.vertical_fov_degrees = 50.0f;
    input.camera.near_clip = 0.2f;
    input.camera.far_clip = 500.0f;

    const ResolvedPlayCamera resolved =
        resolvePlayCamera(&input, 1, 1280.0f / 720.0f);
    const RenderView rv = fromResolvedPlayCamera(resolved, viewport);
    expectTrue("fromResolvedPlayCamera valid", rv.valid);
    expectTrue("fromResolvedPlayCamera view", nearMat4(rv.view, resolved.view));
    expectTrue("fromResolvedPlayCamera projection",
               nearMat4(rv.projection, resolved.projection));
    expectTrue("fromResolvedPlayCamera position",
               nearVec3(rv.position, resolved.position));
    expectTrue("fromResolvedPlayCamera forward",
               nearVec3(rv.forward, resolved.forward));
    expectTrue("fromResolvedPlayCamera near/far",
               nearFloat(rv.near_clip, resolved.near_clip) &&
                   nearFloat(rv.far_clip, resolved.far_clip));
  }

  // 8. Pure viewport coordinate conversions & ray unprojection (explicit scale, no WindowSystem*)
  {
    ViewportRect hidpi{};
    hidpi.origin_x = 100;
    hidpi.origin_y = 50;
    hidpi.logical_width = 800.0f;
    hidpi.logical_height = 400.0f;
    hidpi.render_width = 1600.0f;
    hidpi.render_height = 800.0f;
    hidpi.window_to_logical_scale = Vec2(0.5f, 0.5f);
    hidpi.has_window = true;

    // Window (1000, 500) -> logical (500, 250) -> viewport local (400, 200) -> render pixel (800, 400)
    const Vec2 win_pt(1000.0f, 500.0f);
    expectTrue("pure isWindowPositionInViewport inside",
               isWindowPositionInViewport(win_pt, hidpi));
    expectTrue("pure isWindowPositionInViewport outside",
               !isWindowPositionInViewport(Vec2(10.0f, 10.0f), hidpi));
    const Vec2 local = windowToViewportLocal(win_pt, hidpi);
    expectTrue("pure windowToViewportLocal",
               nearFloat(local.x, 400.0f) && nearFloat(local.y, 200.0f));
    const glm::ivec2 px = windowToViewportRenderPixel(win_pt, hidpi);
    expectTrue("pure windowToViewportRenderPixel", px.x == 800 && px.y == 400);

    const RenderView rv = computeLookAtRenderView(
        Vec3(0.0f, -10.0f, 0.0f), Vec3(0.0f, 0.0f, 0.0f), hidpi);
    const Ray center_ray = makeRayFromWindowPosition(win_pt, rv);
    expectTrue("center ray points along view.forward",
               glm::dot(center_ray.direction, rv.forward) > 0.9999f);

    const TranslateModalCameraState modal_cam =
        cameraStateFromRenderView(rv, Vec3(0.0f, 0.0f, 0.0f));
    expectTrue("cameraStateFromRenderView position",
               nearVec3(modal_cam.position, rv.position));
    expectTrue("cameraStateFromRenderView world_per_pixel > 0",
               modal_cam.viewport_height_world_per_pixel > 0.0f);
  }

  if (g_failures > 0) {
    std::fprintf(stderr, "headless_camera_math_test FAILED (%d failures)\n",
                 g_failures);
    return 1;
  }
  std::printf("headless_camera_math_test PASSED\n");
  return 0;
}
