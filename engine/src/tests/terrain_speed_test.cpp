#include "runtime/function/scene/terrain_query.h"

#include <cstdio>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

}  // namespace

int main() {
  using namespace Blunder;

  eastl::vector<eastl::string> none;
  expect_true("empty groups are ground",
              terrainKindFromGroups(none) == TerrainKind::None);
  eastl::vector<eastl::string> snow;
  snow.push_back("Prop");
  snow.push_back("TerrainSnow");
  expect_true("snow group", terrainKindFromGroups(snow) == TerrainKind::Snow);
  eastl::vector<eastl::string> ice;
  ice.push_back("TerrainIce");
  expect_true("ice group", terrainKindFromGroups(ice) == TerrainKind::Ice);
  eastl::vector<eastl::string> both;
  both.push_back("TerrainSnow");
  both.push_back("TerrainIce");
  expect_true("ice before snow", terrainKindFromGroups(both) == TerrainKind::Ice);
  expect_true("name ice", terrainKindFromGroupName("TerrainIce") == TerrainKind::Ice);
  expect_true("name snow", terrainKindFromGroupName("TerrainSnow") == TerrainKind::Snow);
  expect_true("name other", terrainKindFromGroupName("Prop") == TerrainKind::None);
  expect_true("layer 5 mask", kTerrainAreaLayerMask == 16u);

  if (g_failures != 0) {
    std::fprintf(stderr, "%d terrain_speed_test failure(s)\n", g_failures);
    return 1;
  }
  std::printf("terrain_speed_test: all passed\n");
  return 0;
}
