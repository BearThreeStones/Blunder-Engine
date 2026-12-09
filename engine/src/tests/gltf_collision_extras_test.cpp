#include "runtime/function/scene/gltf_collision_extras.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

bool nearf(float a, float b, float eps = 1e-4f) {
  return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
  using namespace Blunder;

  {
    const char* json =
        "{\"collision_info\":{\"triangles\":["
        "{\"v0\":[-10,-10,0],\"v1\":[10,-10,0],\"v2\":[0,10,0]}"
        "]}}";
    ColliderComponent collider{};
    expect_true("present extras attach",
                parseCollisionExtrasJson(json, std::strlen(json), collider));
    expect_true("static trimesh",
                collider.shape == ColliderShapeKind::TriangleMesh &&
                    collider.body_kind == ColliderBodyKind::Static);
    expect_true("one triangle", collider.triangles.size() == 1);
    expect_true("v0 x", collider.triangles[0].v0.x == -10.0f);
  }

  // PRIMITIVE shape 0: Sphere
  {
    const char* json =
        "{\"collision_info\":{\"type\":\"PRIMITIVE\",\"shape\":0,\"radius\":0.75}}";
    ColliderComponent collider{};
    expect_true("primitive sphere parsed",
                parseCollisionExtrasJson(json, std::strlen(json), collider));
    expect_true("primitive sphere kind",
                collider.shape == ColliderShapeKind::Sphere &&
                    collider.body_kind == ColliderBodyKind::Static);
    expect_true("primitive sphere radius", nearf(collider.sphere_radius, 0.75f));
  }

  // PRIMITIVE shape 1: Box (Blender Z-up size -> half extents)
  {
    const char* json =
        "{\"collision_info\":{\"type\":\"PRIMITIVE\",\"shape\":1,"
        "\"radius\":0.5,\"height\":2.0,\"size\":[3.345,0.171,0.367]}}";
    ColliderComponent collider{};
    expect_true("primitive box parsed",
                parseCollisionExtrasJson(json, std::strlen(json), collider));
    expect_true("primitive box kind",
                collider.shape == ColliderShapeKind::Box &&
                    collider.body_kind == ColliderBodyKind::Static);
    expect_true("primitive box half extents Z-up",
                nearf(collider.box_half_extents.x, 1.6725f) &&
                    nearf(collider.box_half_extents.y, 0.0855f) &&
                    nearf(collider.box_half_extents.z, 0.1835f));
  }

  // PRIMITIVE shape 2: Capsule
  {
    const char* json =
        "{\"collision_info\":{\"type\":\"PRIMITIVE\",\"shape\":2,"
        "\"radius\":0.551,\"height\":1.568,\"size\":[1.0,1.0,1.0]}}";
    ColliderComponent collider{};
    expect_true("primitive capsule parsed",
                parseCollisionExtrasJson(json, std::strlen(json), collider));
    expect_true("primitive capsule kind",
                collider.shape == ColliderShapeKind::Capsule &&
                    collider.body_kind == ColliderBodyKind::Static);
    expect_true("primitive capsule dims",
                nearf(collider.capsule_radius, 0.551f) &&
                    nearf(collider.capsule_height, 1.568f));
  }

  // PRIMITIVE shape 3: Cylinder -> native vertical Cylinder collider (with sibling extras)
  {
    const char* json =
        "{\"booleans\":{},\"ant_landscape\":{},\"collision_info\":{"
        "\"type\":\"PRIMITIVE\",\"shape\":3,\"radius\":0.375,\"height\":2.23,"
        "\"size\":[1.0,1.0,1.0]}}";
    ColliderComponent collider{};
    expect_true("primitive cylinder parsed",
                parseCollisionExtrasJson(json, std::strlen(json), collider));
    expect_true("primitive cylinder maps to native cylinder",
                collider.shape == ColliderShapeKind::Cylinder &&
                    collider.body_kind == ColliderBodyKind::Static);
    expect_true("primitive cylinder dims",
                nearf(collider.cylinder_radius, 0.375f) &&
                    nearf(collider.cylinder_height, 2.23f));
  }

  // Flat cylinder preserves height < 2*radius (not clamped like Capsule)
  {
    const char* json =
        "{\"collision_info\":{\"type\":\"PRIMITIVE\",\"shape\":3,"
        "\"radius\":0.8,\"height\":0.4}}";
    ColliderComponent collider{};
    expect_true("flat cylinder parsed",
                parseCollisionExtrasJson(json, std::strlen(json), collider));
    expect_true("flat cylinder preserves exact height",
                collider.shape == ColliderShapeKind::Cylinder &&
                    nearf(collider.cylinder_radius, 0.8f) &&
                    nearf(collider.cylinder_height, 0.4f));
  }

  // MESH type without inline triangles returns false so caller falls back to node->mesh
  {
    const char* json =
        "{\"collision_info\":{\"type\":\"MESH\",\"concave\":true}}";
    ColliderComponent collider{};
    expect_true("mesh collision_info defers to mesh extraction",
                !parseCollisionExtrasJson(json, std::strlen(json), collider));
  }

  {
    const char* json = "{\"collision_info\":{}}";
    ColliderComponent collider{};
    expect_true("empty extras skip",
                !parseCollisionExtrasJson(json, std::strlen(json), collider));
  }

  {
    const char* json = "{\"name\":\"Mesh\"}";
    ColliderComponent collider{};
    expect_true("missing extras skip",
                !parseCollisionExtrasJson(json, std::strlen(json), collider));
  }

  {
    ColliderComponent collider{};
    expect_true("null skip", !parseCollisionExtrasJson(nullptr, 0, collider));
    expect_true("zero length skip", !parseCollisionExtrasJson("", 0, collider));
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d gltf_collision_extras_test failure(s)\n", g_failures);
    return 1;
  }
  std::printf("gltf_collision_extras_test: all passed\n");
  return 0;
}
