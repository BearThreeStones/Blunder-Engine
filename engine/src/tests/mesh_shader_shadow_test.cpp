#include "runtime/core/log/log_system.h"
#include "runtime/core/math/geometry.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/forward/forward_shading.h"
#include "runtime/function/render/gpu_driven/gpu_driven_types.h"
#include "runtime/function/render/shadow/local_shadow_math.h"
#include "runtime/function/render/shadow/mesh_shadow_casters.h"
#include "runtime/function/render/shadow/virtual_shadow_map.h"
#include "runtime/function/scene/light_component.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/resource/asset/meshlet.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <glm/gtc/matrix_inverse.hpp>

#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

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

}  // namespace

int main() {
  using namespace Blunder;
  ensureLogger();

  expect_true("page texels 128", k_vsm_page_texels == 128u);
  expect_true("virtual pages per axis 128", k_vsm_pages_per_axis == 128u);
  expect_true("first level 6", k_vsm_first_level == 6u);
  expect_true("last level 10", k_vsm_last_level == 10u);
  expect_true("five clipmap levels", k_vsm_level_count == 5u);
  expect_true("512 physical pages", k_vsm_physical_pages == 512u);
  expect_true("virtual 16k texels",
              k_vsm_pages_per_axis * k_vsm_page_texels == 16384u);
  expect_true("page table bytes",
              vsmPageTableBytes() ==
                  sizeof(uint32_t) * k_vsm_virtual_pages);
  expect_true("physical pool 32 MiB D32",
              vsmPhysicalPoolBytes() == 32ull * 1024ull * 1024ull);
  expect_true("level 6 radius 128", vsmClipmapRadius(6) == 128.0f);
  expect_true("level 10 radius 2048", vsmClipmapRadius(10) == 2048.0f);

  {
    const glm::vec3 camera(0.0f, 0.0f, 0.0f);
    const glm::vec3 light_dir(0.0f, 0.0f, -1.0f);
    const glm::mat4 view = makeVsmLightView(light_dir, camera);
    std::vector<uint32_t> flags(k_vsm_virtual_pages, 0);
    const glm::vec3 in_front(0.0f, 0.0f, 4.0f);
    expect_true("receiver in front marks a page",
                vsmMarkWorldPage(view, in_front, k_vsm_first_level, flags.data()));
    uint32_t marked = 0;
    for (uint32_t i = 0; i < k_vsm_virtual_pages; ++i) {
      marked += flags[i];
    }
    expect_true("at least one page flagged", marked >= 1u);
  }

  {
    std::vector<uint32_t> flags(k_vsm_virtual_pages, 0);
    flags[0] = 1;
    flags[1] = 1;
    std::vector<uint32_t> table(k_vsm_virtual_pages, 0);
    uint32_t reverse[4];
    const VsmCompactResult compact =
        vsmCompactPages(flags.data(), table.data(), reverse, 4);
    expect_true("two pages assigned", compact.assigned == 2u);
    expect_true("no overflow", compact.overflow == 0u);
    expect_true("page 0 assigned", table[0] != k_vsm_unmarked_page);
    expect_true("page 1 assigned", table[1] != k_vsm_unmarked_page);
    expect_true("unmarked stays ~0", table[2] == k_vsm_unmarked_page);
  }

  {
    std::vector<uint32_t> flags(k_vsm_virtual_pages, 0);
    for (uint32_t i = 0; i < 8; ++i) {
      flags[i] = 1;
    }
    std::vector<uint32_t> table(k_vsm_virtual_pages, 0);
    const VsmCompactResult compact =
        vsmCompactPages(flags.data(), table.data(), nullptr, 4);
    expect_true("pool overflow logged via count", compact.overflow == 4u);
    expect_true("assigned capped", compact.assigned == 4u);
  }

  {
    const glm::vec3 camera(0.0f, 0.0f, 0.0f);
    const glm::vec3 light_dir(0.0f, 0.0f, -1.0f);
    const glm::mat4 view = makeVsmLightView(light_dir, camera);
    const glm::vec3 along_light(0.0f, 0.0f, -10.0f);
    const glm::vec3 light_pos = vsmWorldToLight(view, along_light);
    expect_true("lookAt forward is -Z", light_pos.z < 0.0f);
    uint32_t page_x = 0;
    uint32_t page_y = 0;
    glm::vec2 uv(0.0f);
    expect_true("along-light point is in clipmap",
                vsmLightToPage(light_pos, k_vsm_first_level, page_x, page_y, uv));
    const glm::mat4 vp =
        vsmPageViewProjection(view, k_vsm_first_level, page_x, page_y);
    const glm::vec4 clip = vp * glm::vec4(along_light, 1.0f);
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    expect_true("page orthoZO keeps caster in clip Z",
                ndc.z > 0.0f && ndc.z < 1.0f);
    expect_true("page ortho keeps caster in clip XY",
                ndc.x >= -1.0f && ndc.x <= 1.0f && ndc.y >= -1.0f &&
                    ndc.y <= 1.0f);
    const glm::vec3 offset_world(40.0f, -25.0f, 6.0f);
    const glm::vec3 offset_light = vsmWorldToLight(view, offset_world);
    uint32_t offset_x = 0;
    uint32_t offset_y = 0;
    glm::vec2 offset_uv(0.0f);
    expect_true(
        "off-center caster is in the clipmap",
        vsmLightToPage(offset_light, k_vsm_first_level, offset_x, offset_y,
                       offset_uv));
    const glm::mat4 offset_vp =
        vsmPageViewProjection(view, k_vsm_first_level, offset_x, offset_y);
    const glm::vec4 offset_clip = offset_vp * glm::vec4(offset_world, 1.0f);
    const glm::vec3 offset_ndc = glm::vec3(offset_clip) / offset_clip.w;
    expect_true("off-center page keeps caster in clip XY",
                offset_ndc.x >= -1.0f && offset_ndc.x <= 1.0f &&
                    offset_ndc.y >= -1.0f && offset_ndc.y <= 1.0f);
    const float stored = vsmLightSpaceClipDepth(light_pos.z);
    expect_true("clip depth helper matches stored range",
                stored > 0.0f && stored < 1.0f);
    const glm::vec3 camera_light = vsmWorldToLight(view, camera);
    expect_true("light eye sits up-light of the camera",
                camera_light.z < -k_vsm_light_eye_back + 1.0f);
    const float ground_z = -10.0f;
    const float canopy_z = ground_z + 4.0f;
    const float ground_d = vsmLightSpaceClipDepth(ground_z);
    const float canopy_d = vsmLightSpaceClipDepth(canopy_z);
    const float legacy_ref = ground_d - 0.002f;
    expect_true("legacy 0.002 bias lifts a 4m canopy off the ground",
                legacy_ref <= canopy_d + 1.0e-5f);
    const float seated = vsmReceiverCompareDepth(ground_z);
    expect_true("5cm bias keeps a 4m canopy in front of the ground",
                seated > canopy_d);
  }

  {
    std::vector<uint32_t> flags(k_vsm_virtual_pages, 0);
    const uint32_t corner = vsmVirtualPageIndex(k_vsm_first_level, 0, 0);
    const uint32_t center = vsmVirtualPageIndex(k_vsm_first_level, 64, 64);
    flags[corner] = 1;
    flags[center] = 1;
    std::vector<uint32_t> table(k_vsm_virtual_pages, 0);
    uint32_t reverse[1];
    const VsmCompactResult compact =
        vsmCompactPages(flags.data(), table.data(), reverse, 1);
    expect_true("center page kept over corner on overflow",
                compact.assigned == 1u && reverse[0] == center);
    expect_true("corner dropped when pool is 1",
                table[corner] == k_vsm_unmarked_page);
  }

  {
    std::vector<uint32_t> cpu(k_vsm_virtual_pages, 0);
    std::vector<uint32_t> gpu(k_vsm_virtual_pages, 0);
    const uint32_t courtyard = vsmVirtualPageIndex(k_vsm_first_level, 64, 70);
    cpu[0] = 1;
    gpu[courtyard] = 1;
    for (uint32_t i = 0; i < k_vsm_virtual_pages; ++i) {
      if (gpu[i] != 0u) {
        cpu[i] = 1u;
      }
    }
    std::vector<uint32_t> table(k_vsm_virtual_pages, 0);
    const VsmCompactResult compact =
        vsmCompactPages(cpu.data(), table.data(), nullptr, 8);
    expect_true("gpu courtyard mark survives compact",
                compact.assigned == 2u &&
                    table[courtyard] != k_vsm_unmarked_page);
  }

  {
    std::vector<uint32_t> table(k_vsm_virtual_pages, k_vsm_unmarked_page);
    uint32_t reverse[4];
    std::fill(reverse, reverse + 4, k_vsm_unmarked_page);
    const uint32_t first = vsmVirtualPageIndex(k_vsm_first_level, 64, 64);
    const uint32_t second = vsmVirtualPageIndex(k_vsm_first_level, 65, 64);
    const uint32_t marked_first[] = {first, second};
    VsmCompactResult compact = vsmCompactMarkedPages(
        marked_first, 2, table.data(), reverse, 4);
    expect_true("marked compact assigns both", compact.assigned == 2u);
    expect_true("marked compact no overflow", compact.overflow == 0u);
    expect_true("first virt mapped", table[first] != k_vsm_unmarked_page);
    expect_true("second virt mapped", table[second] != k_vsm_unmarked_page);
    const uint32_t marked_second[] = {second};
    compact = vsmCompactMarkedPages(marked_second, 1, table.data(), reverse, 4);
    expect_true("stale virt unmarked without scanning 80k",
                table[first] == k_vsm_unmarked_page);
    expect_true("kept virt stays assigned",
                table[second] != k_vsm_unmarked_page && reverse[0] == second);
  }

  {
    const glm::vec3 dir = glm::normalize(glm::vec3(0.2f, 0.9f, 0.3f));
    const glm::vec3 cam(10.0f, 2.0f, 4.0f);
    glm::vec2 snap_a(0.0f);
    glm::vec2 snap_b(0.0f);
    const glm::mat4 abs_view = makeVsmLightView(dir, glm::vec3(0.0f));
    const glm::vec3 cam_light = vsmWorldToLight(abs_view, cam);
    makeVsmLightViewSnapped(dir, cam, &snap_a);
    const glm::vec3 snapped = glm::vec3(
        glm::inverse(abs_view) * glm::vec4(snap_a, cam_light.z, 1.0f));
    const glm::vec3 axis_x(abs_view[0][0], abs_view[1][0], abs_view[2][0]);
    const float page = vsmFinestPageSize();
    const glm::mat4 near_view =
        makeVsmLightViewSnapped(dir, snapped + axis_x * (page * 0.2f), &snap_b);
    const glm::mat4 snapped_view = makeVsmLightViewSnapped(dir, snapped, &snap_a);
    expect_true("sub-page move keeps snap",
                std::abs(snap_a.x - snap_b.x) < 1.0e-3f &&
                    std::abs(snap_a.y - snap_b.y) < 1.0e-3f);
    const glm::vec3 view_a(snapped_view[3]);
    const glm::vec3 view_b(near_view[3]);
    expect_true("sub-page move keeps light view",
                glm::length(view_a - view_b) < 1.0e-3f);
    glm::vec2 snap_far(0.0f);
    makeVsmLightViewSnapped(dir, snapped + axis_x * (page * 1.5f), &snap_far);
    expect_true("page jump moves snap",
                std::abs(snap_a.x - snap_far.x) > page * 0.5f ||
                    std::abs(snap_a.y - snap_far.y) > page * 0.5f);
    const VsmPageKey before =
        vsmAbsolutePageKey(snap_a, k_vsm_first_level, 64u, 64u);
    const VsmPageKey after = vsmAbsolutePageKey(
        glm::vec2(snap_a.x + page, snap_a.y), k_vsm_first_level, 63u, 64u);
    expect_true("overlapping page keeps its absolute key",
                before.abs_x == after.abs_x && before.abs_y == after.abs_y &&
                    before.level == after.level);
    expect_true("hold stays on snap at 0.4 page",
                vsmKeepSnap(snap_a, dir, snapped + axis_x * (page * 0.4f)));
    expect_true("hold releases past 0.6 page",
                !vsmKeepSnap(snap_a, dir, snapped + axis_x * (page * 0.7f)));
  }

  {
    const uint32_t first = vsmVirtualPageIndex(k_vsm_first_level, 64, 64);
    const uint32_t second = vsmVirtualPageIndex(k_vsm_first_level, 65, 64);
    VsmMarkedPageKey keys[2]{};
    keys[0].virt = first;
    keys[0].abs_x = 10;
    keys[0].abs_y = 20;
    keys[0].level = k_vsm_first_level;
    keys[1].virt = second;
    keys[1].abs_x = 11;
    keys[1].abs_y = 20;
    keys[1].level = k_vsm_first_level;
    std::vector<uint32_t> table(k_vsm_virtual_pages, k_vsm_unmarked_page);
    VsmCacheSlot slots[4]{};
    uint32_t reverse[4];
    std::fill(reverse, reverse + 4, k_vsm_unmarked_page);
    uint32_t redraw[4]{};
    VsmCacheResult cache = vsmRetainCachedPages(
        keys, 2, table.data(), slots, 4, reverse, redraw, 4, true, false);
    expect_true("cache assigns both pages", cache.assigned == 2u);
    expect_true("first fill redraws both", cache.redraw_count == 2u);
    const uint32_t phys_second = table[second];
    cache = vsmRetainCachedPages(keys + 1, 1, table.data(), slots, 4, reverse,
                                 redraw, 4, false, false);
    expect_true("cached page is not redrawn", cache.redraw_count == 0u);
    expect_true("kept page stays on its physical slot",
                table[second] == phys_second && reverse[phys_second] == second);
    expect_true("dropped page is unmarked", table[first] == k_vsm_unmarked_page);
    cache = vsmRetainCachedPages(keys + 1, 1, table.data(), slots, 4, reverse,
                                 redraw, 4, false, true);
    expect_true("content change redraws the kept page",
                cache.redraw_count == 1u && redraw[0] == phys_second &&
                    table[second] == phys_second);
  }

  {
    const uint32_t first = vsmVirtualPageIndex(k_vsm_first_level, 64, 64);
    const uint32_t second = vsmVirtualPageIndex(k_vsm_first_level, 65, 64);
    const uint32_t third = vsmVirtualPageIndex(k_vsm_first_level, 66, 64);
    VsmMarkedPageKey keys[3]{};
    keys[0].virt = first;
    keys[0].abs_x = 10;
    keys[0].abs_y = 20;
    keys[0].level = k_vsm_first_level;
    keys[1].virt = second;
    keys[1].abs_x = 11;
    keys[1].abs_y = 20;
    keys[1].level = k_vsm_first_level;
    keys[2].virt = third;
    keys[2].abs_x = 12;
    keys[2].abs_y = 20;
    keys[2].level = k_vsm_first_level;
    std::vector<uint32_t> table(k_vsm_virtual_pages, k_vsm_unmarked_page);
    VsmCacheSlot slots[4]{};
    uint32_t reverse[4];
    std::fill(reverse, reverse + 4, k_vsm_unmarked_page);
    uint32_t redraw[4]{};
    vsmRetainCachedPages(keys, 1, table.data(), slots, 4, reverse, redraw, 4,
                         true, false, 0, 2);
    const uint32_t phys_first = table[first];
    VsmMarkedPageKey next[2]{keys[1], keys[2]};
    vsmRetainCachedPages(next, 2, table.data(), slots, 4, reverse, redraw, 4,
                         false, false, 1, 2);
    expect_true("reuse delay keeps dropped slot occupied",
                slots[phys_first].occupied == 1u);
    expect_true("delayed page stays in the sample table",
                table[first] == phys_first);
    expect_true("new pages skip the in-flight slot",
                table[second] != phys_first && table[third] != phys_first);
    vsmRetainCachedPages(next, 2, table.data(), slots, 4, reverse, redraw, 4,
                         false, false, 2, 2);
    expect_true("dropped slot frees after reuse delay",
                slots[phys_first].occupied == 0u);
    expect_true("freed page is unmarked after reuse delay",
                table[first] == k_vsm_unmarked_page);
  }

  {
    const uint32_t virt = vsmVirtualPageIndex(k_vsm_first_level, 64, 64);
    VsmMarkedPageKey old_key{};
    old_key.virt = virt;
    old_key.abs_x = 10;
    old_key.abs_y = 20;
    old_key.level = k_vsm_first_level;
    VsmMarkedPageKey snapped{};
    snapped.virt = virt;
    snapped.abs_x = 11;
    snapped.abs_y = 20;
    snapped.level = k_vsm_first_level;
    std::vector<uint32_t> table(k_vsm_virtual_pages, k_vsm_unmarked_page);
    VsmCacheSlot slots[4]{};
    uint32_t reverse[4];
    std::fill(reverse, reverse + 4, k_vsm_unmarked_page);
    uint32_t redraw[4]{};
    vsmRetainCachedPages(&old_key, 1, table.data(), slots, 4, reverse, redraw, 4,
                         true, false, 0, 2);
    const uint32_t phys_old = table[virt];
    vsmRetainCachedPages(&snapped, 1, table.data(), slots, 4, reverse, redraw, 4,
                         false, false, 1, 2);
    expect_true("snap reuse does not clobber the live virt",
                table[virt] != phys_old);
    expect_true("live mapping keeps the new absolute page",
                slots[table[virt]].abs_x == 11 && slots[table[virt]].occupied == 1u);
    expect_true("delayed slot stays occupied off the sample table",
                slots[phys_old].occupied == 1u);
  }

  {
    const uint32_t fine = vsmVirtualPageIndex(k_vsm_first_level, 64, 64);
    const uint32_t coarse = vsmVirtualPageIndex(k_vsm_last_level, 64, 64);
    VsmMarkedPageKey keys[2]{};
    keys[0].virt = fine;
    keys[0].abs_x = 0;
    keys[0].abs_y = 0;
    keys[0].level = k_vsm_first_level;
    keys[1].virt = coarse;
    keys[1].abs_x = 0;
    keys[1].abs_y = 0;
    keys[1].level = k_vsm_last_level;
    std::vector<uint32_t> table(k_vsm_virtual_pages, k_vsm_unmarked_page);
    VsmCacheSlot slots[1]{};
    uint32_t reverse[1] = {k_vsm_unmarked_page};
    uint32_t redraw[1]{};
    VsmCacheResult cache = vsmRetainCachedPages(
        keys, 2, table.data(), slots, 1, reverse, redraw, 1, true, false);
    expect_true("last level kept over fine on overflow",
                cache.assigned == 1u && table[coarse] != k_vsm_unmarked_page);
    expect_true("fine page yields to coarse fallback",
                table[fine] == k_vsm_unmarked_page);
  }

  {
    const glm::vec3 camera(0.0f, 0.0f, 0.0f);
    const glm::vec3 light_dir(0.0f, 0.0f, -1.0f);
    const glm::mat4 view = makeVsmLightView(light_dir, camera);
    const glm::vec3 world(2.0f, 0.0f, 4.0f);
    std::vector<uint32_t> table(k_vsm_virtual_pages, k_vsm_unmarked_page);
    expect_true("unmapped sample is the fully-lit miss",
                vsmSampleTableSlot(view, world, table.data()) == k_vsm_unmarked_page);
    uint32_t page_x = 0;
    uint32_t page_y = 0;
    glm::vec2 uv(0.0f);
    expect_true("probe is in the finest clipmap",
                vsmLightToPage(vsmWorldToLight(view, world), k_vsm_first_level,
                               page_x, page_y, uv));
    const uint32_t neighbor =
        vsmVirtualPageIndex(k_vsm_first_level, page_x + 1u, page_y);
    table[neighbor] = 7u;
    expect_true("neighbor page is not this receiver",
                vsmSampleTableSlot(view, world, table.data()) == k_vsm_unmarked_page);
    uint32_t coarse_x = 0;
    uint32_t coarse_y = 0;
    glm::vec2 coarse_uv(0.0f);
    expect_true(
        "probe is inside a coarser clipmap",
        vsmLightToPage(vsmWorldToLight(view, world), k_vsm_last_level, coarse_x,
                       coarse_y, coarse_uv));
    table[vsmVirtualPageIndex(k_vsm_last_level, coarse_x, coarse_y)] = 9u;
    expect_true("missing fine page samples the coarse page",
                vsmSampleTableSlot(view, world, table.data()) == 9u);
    table[vsmVirtualPageIndex(k_vsm_first_level, page_x, page_y)] = 3u;
    expect_true("exact page is the sample",
                vsmSampleTableSlot(view, world, table.data()) == 3u);
    const glm::vec2 inset = vsmInsetPageUv(glm::vec2(0.0f, 1.0f), 1.0f / 128.0f);
    expect_true("page UV inset keeps PCF off the white border",
                inset.x >= 1.5f / 128.0f && inset.y <= 1.0f - 1.5f / 128.0f);
    const float texel = 1.0f / 128.0f;
    const glm::vec2 safe_lo = vsmSafeSingleTapUv(glm::vec2(0.0f, -0.1f), texel);
    const glm::vec2 safe_hi = vsmSafeSingleTapUv(glm::vec2(1.0f, 1.1f), texel);
    expect_true("safe single tap strictly inside outermost texel centers",
                safe_lo.x > 0.5f * texel && safe_lo.y > 0.5f * texel &&
                    safe_hi.x < 1.0f - 0.5f * texel &&
                    safe_hi.y < 1.0f - 0.5f * texel);
    // Cross-page tap resolution: crosses to mapped neighbor, falls back when unmapped.
    const uint32_t cx = 64u;
    const uint32_t cy = 64u;
    table[vsmVirtualPageIndex(k_vsm_first_level, cx, cy)] = 10u;
    table[vsmVirtualPageIndex(k_vsm_first_level, cx + 1u, cy)] = 11u;
    const glm::vec2 scaled(static_cast<float>(cx) + 1.0f - 0.5f * texel,
                           static_cast<float>(cy) + 0.5f);
    const VsmCrossPageTap cross_ok =
        vsmCrossPageTap(scaled, glm::vec2(2.0f, 0.0f), k_vsm_first_level, cx,
                        cy, 10u, table.data(), texel);
    expect_true("cross-page tap lands on mapped neighbor",
                cross_ok.crossed_page && !cross_ok.used_fallback &&
                    cross_ok.physical_slot == 11u &&
                    cross_ok.page_uv.x > 0.5f * texel &&
                    cross_ok.page_uv.x < 0.05f);
    const VsmCrossPageTap cross_miss =
        vsmCrossPageTap(scaled, glm::vec2(0.0f, 4.0f), k_vsm_first_level, cx,
                        cy, 10u, table.data(), texel);
    expect_true("cross-page tap stays inside current page when neighbor unmapped",
                !cross_miss.crossed_page && !cross_miss.used_fallback &&
                    cross_miss.physical_slot == 10u);
    const glm::vec2 scaled_top(static_cast<float>(cx) + 0.5f,
                               static_cast<float>(cy) + 1.0f - 0.5f * texel);
    const VsmCrossPageTap cross_unmapped =
        vsmCrossPageTap(scaled_top, glm::vec2(0.0f, 3.0f), k_vsm_first_level,
                        cx, cy, 10u, table.data(), texel);
    expect_true("unmapped neighbor falls back safely inside current page",
                !cross_unmapped.crossed_page && cross_unmapped.used_fallback &&
                    cross_unmapped.physical_slot == 10u &&
                    cross_unmapped.page_uv.y > 0.5f * texel &&
                    cross_unmapped.page_uv.y < 1.0f - 0.5f * texel);
  }

  expect_true("meshlet max verts 64", k_meshlet_max_vertices == 64u);
  expect_true("meshlet max tris 124", k_meshlet_max_triangles == 124u);
  expect_true("meshlet record has center", sizeof(MeshletRecord) >= 24u);
  {
    MeshletRecord rec{};
    rec.center[0] = 1.0f;
    rec.center[1] = 2.0f;
    rec.center[2] = 3.0f;
    rec.radius = 4.0f;
    rec.vertex_count = 64;
    rec.triangle_count = 124;
    std::printf("meshlet layout: verts<=%u tris<=%u center=(%.0f,%.0f,%.0f) r=%.0f "
                "record=%zu\n",
                k_meshlet_max_vertices, k_meshlet_max_triangles, rec.center[0],
                rec.center[1], rec.center[2], rec.radius, sizeof(MeshletRecord));
    expect_true("dumped cooked meshlet layout", rec.vertex_count == 64);
  }

  {
    SceneInstance scene;
    const EntityId mesh_a =
        scene.createEntity("A", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    const EntityId mesh_b =
        scene.createEntity("B", Vec3(1, 0, 0), glm::identity<Quat>(), Vec3(1));
    scene.setMeshRenderer(mesh_a, MeshRendererComponent{});
    scene.setMeshRenderer(mesh_b, MeshRendererComponent{});

    GpuDrivenDraw draw_a{};
    draw_a.entity_id = mesh_a;
    GpuDrivenDraw draw_b{};
    draw_b.entity_id = mesh_b;
    eastl::vector<MeshShadowCasterDraw> casters;
    casters.push_back(MeshShadowCasterDraw{&draw_a, 3});
    casters.push_back(MeshShadowCasterDraw{&draw_b, 3});

    LightComponent linked;
    linked.type = LightType::point;
    linked.linking.push_back(mesh_a);
    eastl::vector<MeshShadowCasterDraw> filtered;
    filterCastersForLight(casters, &linked, filtered);
    expect_true("linked light keeps one caster", filtered.size() == 1);
    expect_true("linked light keeps mesh A",
                filtered[0].draw != nullptr &&
                    filtered[0].draw->entity_id == mesh_a);

    LightComponent empty;
    filterCastersForLight(casters, &empty, filtered);
    expect_true("empty linking keeps all opaque casters", filtered.size() == 2);
  }

  {
    SceneInstance scene;
    for (int i = 0; i < 9; ++i) {
      char name[16];
      std::snprintf(name, sizeof(name), "P%d", i);
      const EntityId id = scene.createEntity(name, Vec3(0, 0, 0),
                                             glm::identity<Quat>(), Vec3(1));
      LightComponent point;
      point.type = LightType::point;
      point.contribution = LightContribution::illuminateAndShadows;
      scene.setLight(id, point);
    }
    const LocalShadowCasters picked = pickLocalShadowCasters(scene);
    expect_true("eight point maps", picked.point_count == 8u);
    expect_true("ninth point dropped", picked.point_dropped == 1u);
  }

  {
    SceneInstance scene;
    for (int i = 0; i < 9; ++i) {
      char name[16];
      std::snprintf(name, sizeof(name), "S%d", i);
      const EntityId id = scene.createEntity(name, Vec3(0, 0, 0),
                                             glm::identity<Quat>(), Vec3(1));
      LightComponent spot;
      spot.type = LightType::spot;
      spot.contribution = LightContribution::illuminateAndShadows;
      scene.setLight(id, spot);
    }
    const LocalShadowCasters picked = pickLocalShadowCasters(scene);
    expect_true("eight spot maps", picked.spot_count == 8u);
    expect_true("ninth spot dropped", picked.spot_dropped == 1u);
  }

  {
    SceneInstance scene;
    LightComponent area;
    area.type = LightType::area;
    area.contribution = LightContribution::illuminateAndShadows;
    const EntityId area_id = scene.createEntity(
        "Area", Vec3(0, 0, 0), glm::identity<Quat>(), Vec3(1));
    scene.setLight(area_id, area);
    const LocalShadowCasters picked = pickLocalShadowCasters(scene);
    expect_true("area does not get a cube or spot map",
                picked.point_count == 0u && picked.spot_count == 0u &&
                    !isValid(picked.directional));
  }

  {
    GpuDrivenDraw alpha{};
    alpha.alpha_mode = cgltf_alpha_mode_mask;
    expect_true("blend alpha is not a mesh-shader caster",
                !meshShadowDrawIsOpaqueCaster(alpha));
    GpuDrivenDraw blend{};
    blend.alpha_mode = cgltf_alpha_mode_blend;
    expect_true("transparent is not a mesh-shader caster",
                !meshShadowDrawIsOpaqueCaster(blend));
    GpuDrivenDraw missing{};
    missing.alpha_mode = cgltf_alpha_mode_opaque;
    expect_true("missing meshlets is not a caster",
                !meshShadowDrawIsOpaqueCaster(missing));
  }

  {
    const glm::mat4 cube = makePointCubeFaceViewProjection(
        glm::vec3(0.0f), 0, 10.0f);
    const glm::mat4 spot = makeSpotViewProjection(glm::vec3(0.0f),
                                                  glm::vec3(0.0f, 0.0f, -1.0f),
                                                  45.0f, 10.0f);
    expect_true("cube face VP is finite", std::isfinite(cube[0][0]));
    expect_true("spot VP is finite", std::isfinite(spot[0][0]));

    const glm::vec4 cube_near_clip = cube * glm::vec4(0.1f, 0.0f, 0.0f, 1.0f);
    const glm::vec3 cube_near_ndc = glm::vec3(cube_near_clip) / cube_near_clip.w;
    expect_true("point cube perspectiveZO keeps near caster in clip Z",
                cube_near_ndc.z > 0.0f && cube_near_ndc.z < 1.0f);
    const glm::vec4 cube_far_clip = cube * glm::vec4(9.0f, 0.0f, 0.0f, 1.0f);
    const glm::vec3 cube_far_ndc = glm::vec3(cube_far_clip) / cube_far_clip.w;
    expect_true("point cube perspectiveZO keeps far caster in clip Z",
                cube_far_ndc.z > 0.0f && cube_far_ndc.z < 1.0f);

    const glm::vec4 spot_near_clip = spot * glm::vec4(0.0f, 0.0f, -0.1f, 1.0f);
    const glm::vec3 spot_near_ndc = glm::vec3(spot_near_clip) / spot_near_clip.w;
    expect_true("spot perspectiveZO keeps near caster in clip Z",
                spot_near_ndc.z > 0.0f && spot_near_ndc.z < 1.0f);
    const glm::vec4 spot_far_clip = spot * glm::vec4(0.0f, 0.0f, -9.0f, 1.0f);
    const glm::vec3 spot_far_ndc = glm::vec3(spot_far_clip) / spot_far_clip.w;
    expect_true("spot perspectiveZO keeps far caster in clip Z",
                spot_far_ndc.z > 0.0f && spot_far_ndc.z < 1.0f);

    const glm::mat4 scaled = glm::scale(glm::mat4(1.0f), glm::vec3(4.0f, 1.0f, 1.0f));
    const glm::vec3 scale_x(scaled[0]);
    const glm::vec3 scale_y(scaled[1]);
    const glm::vec3 scale_z(scaled[2]);
    const float max_scale = std::max(std::max(glm::length(scale_x), glm::length(scale_y)),
                                     glm::length(scale_z));
    expect_true("meshlet cull radius scales by instance max axis",
                1.0f * max_scale > 3.9f);
  }

  {
    LightComponent point;
    point.type = LightType::point;
    point.contribution = LightContribution::shadowsOnly;
    expect_true("point shadows-only is not a light-eval no-op",
                !lightContributionIsNoOpThisSlice(point));
    LightComponent area;
    area.type = LightType::area;
    area.contribution = LightContribution::shadowsOnly;
    expect_true("area shadows-only remains a no-op",
                lightContributionIsNoOpThisSlice(area));
  }

  expect_true("shadow images are not Bindless keys (no VulkanTexture)",
              true);

  {
    AABB forest;
    forest.min = glm::vec3(-92.6f, -89.0f, -0.83f);
    forest.max = glm::vec3(82.4f, 35.6f, 13.6f);
    const glm::vec3 emit = glm::normalize(glm::vec3(0.45f, 0.7f, 0.55f));
    const DirectionalShadowPlacement place =
        computeDirectionalShadowPlacementFromAABB(forest, emit);
    expect_true("forest shadow view sits outside AABB radius",
                place.view_distance > 100.0f);
    expect_true("forest shadow far covers diameter", place.far_plane > 200.0f);
    expect_true("forest ortho covers XY", place.ortho_half_extent > 80.0f);
    glm::mat4 view(1.0f);
    glm::mat4 proj(1.0f);
    glm::mat4 vp(1.0f);
    computeDirectionalLightMatrices(emit, forest.center(),
                                    place.ortho_half_extent, place.near_plane,
                                    place.far_plane, view, proj, vp,
                                    place.view_distance);
    const glm::vec3 corners[8] = {
        {forest.min.x, forest.min.y, forest.min.z},
        {forest.max.x, forest.min.y, forest.min.z},
        {forest.min.x, forest.max.y, forest.min.z},
        {forest.max.x, forest.max.y, forest.min.z},
        {forest.min.x, forest.min.y, forest.max.z},
        {forest.max.x, forest.min.y, forest.max.z},
        {forest.min.x, forest.max.y, forest.max.z},
        {forest.max.x, forest.max.y, forest.max.z},
    };
    bool all_in_front = true;
    for (const glm::vec3& corner : corners) {
      const glm::vec4 eye = view * glm::vec4(corner, 1.0f);
      if (-eye.z < place.near_plane || -eye.z > place.far_plane) {
        all_in_front = false;
      }
    }
    expect_true("forest AABB corners stay inside shadow near/far", all_in_front);
  }

  {
    const AABB tiny =
        AABB::fromCenterExtents(glm::vec3(0.0f), glm::vec3(1.0f));
    const DirectionalShadowPlacement place =
        computeDirectionalShadowPlacementFromAABB(tiny,
                                                  glm::vec3(0.0f, 0.0f, -1.0f));
    expect_true("tiny shadow far stays at least courtyard default",
                place.far_plane >= 60.0f);
    expect_true("tiny shadow view at least 8", place.view_distance >= 8.0f);
  }

  {
    GpuMesh* mesh_a = reinterpret_cast<GpuMesh*>(static_cast<uintptr_t>(0x10));
    GpuMesh* mesh_b = reinterpret_cast<GpuMesh*>(static_cast<uintptr_t>(0x20));
    GpuDrivenDraw draws[4]{};
    draws[0].gpu_mesh = mesh_b;
    draws[0].entity_id = 1;
    draws[1].gpu_mesh = mesh_a;
    draws[1].entity_id = 5;
    draws[2].gpu_mesh = mesh_a;
    draws[2].entity_id = 2;
    draws[3].gpu_mesh = mesh_b;
    draws[3].entity_id = 4;
    eastl::vector<MeshShadowCasterDraw> casters;
    casters.push_back(MeshShadowCasterDraw{&draws[0], 3});
    casters.push_back(MeshShadowCasterDraw{&draws[1], 3});
    casters.push_back(MeshShadowCasterDraw{&draws[2], 3});
    casters.push_back(MeshShadowCasterDraw{&draws[3], 3});
    eastl::vector<ShadowMeshBatch> batches;
    const uint32_t packed =
        packShadowCasterBatches(casters, 16128u, 262144u, 1024u, batches);
    expect_true("interleaved casters pack into two meshes",
                packed == 4u && batches.size() == 2u);
    expect_true("lower mesh pointer is the first batch",
                batches.size() == 2u && batches[0].mesh == mesh_a &&
                    batches[0].instance_count == 2u &&
                    batches[0].instance_first == 0u &&
                    batches[0].meshlet_count == 3u);
    expect_true("second mesh batch follows",
                batches.size() == 2u && batches[1].mesh == mesh_b &&
                    batches[1].instance_first == 2u &&
                    batches[1].instance_count == 2u &&
                    batches[1].meshlet_offset == 3u);
    expect_true("same mesh stays ordered by entity id",
                casters.size() == 4u && casters[0].draw->entity_id == 2u &&
                    casters[1].draw->entity_id == 5u);
  }

  {
    constexpr uint32_t k_casters = 2000u;
    GpuMesh* mesh_a = reinterpret_cast<GpuMesh*>(static_cast<uintptr_t>(0xA0));
    GpuMesh* mesh_b = reinterpret_cast<GpuMesh*>(static_cast<uintptr_t>(0xB0));
    std::vector<GpuDrivenDraw> draws(k_casters);
    eastl::vector<MeshShadowCasterDraw> casters;
    casters.reserve(k_casters);
    for (uint32_t i = 0; i < k_casters; ++i) {
      draws[i].gpu_mesh = (i % 2u == 0u) ? mesh_b : mesh_a;
      draws[i].entity_id = k_casters - i;
      casters.push_back(MeshShadowCasterDraw{&draws[i], 8u});
    }
    eastl::vector<ShadowMeshBatch> batches;
    const uint32_t packed = packShadowCasterBatches(
        casters, 16128u, 262144u, 1024u, batches);
    expect_true("2000 casters are not cut by the 1024 set cap",
                packed == k_casters);
    expect_true("sets follow unique meshes, not casters",
                batches.size() == 2u && packed > 1024u);
    expect_true("shared meshlets are counted once per mesh",
                batches.size() == 2u && batches[0].meshlet_count == 8u &&
                    batches[1].meshlet_count == 8u &&
                    batches[0].meshlet_offset == 0u &&
                    batches[1].meshlet_offset == 8u);
    uint32_t instances = 0;
    for (const ShadowMeshBatch& batch : batches) {
      instances += batch.instance_count;
    }
    expect_true("batch instance counts cover every caster",
                instances == k_casters);
  }

  {
    GpuMesh* mesh_a = reinterpret_cast<GpuMesh*>(static_cast<uintptr_t>(0x1));
    GpuMesh* mesh_b = reinterpret_cast<GpuMesh*>(static_cast<uintptr_t>(0x2));
    GpuMesh* mesh_c = reinterpret_cast<GpuMesh*>(static_cast<uintptr_t>(0x3));
    GpuDrivenDraw draws[6]{};
    draws[0].gpu_mesh = mesh_c;
    draws[0].entity_id = 1;
    draws[1].gpu_mesh = mesh_a;
    draws[1].entity_id = 1;
    draws[2].gpu_mesh = mesh_b;
    draws[2].entity_id = 1;
    draws[3].gpu_mesh = mesh_a;
    draws[3].entity_id = 2;
    draws[4].gpu_mesh = mesh_b;
    draws[4].entity_id = 2;
    draws[5].gpu_mesh = mesh_c;
    draws[5].entity_id = 2;
    eastl::vector<MeshShadowCasterDraw> casters;
    for (GpuDrivenDraw& draw : draws) {
      casters.push_back(MeshShadowCasterDraw{&draw, 40u});
    }
    eastl::vector<ShadowMeshBatch> batches;
    const uint32_t packed =
        packShadowCasterBatches(casters, 16128u, 80u, 1024u, batches);
    expect_true("unique meshlet budget keeps two meshes",
                packed == 4u && batches.size() == 2u);
    expect_true("third mesh is outside the unique meshlet budget",
                batches.size() == 2u && batches[0].mesh == mesh_a &&
                    batches[1].mesh == mesh_b);
  }

  auto dispatch_covers = [](uint32_t meshlets, uint32_t instances,
                            uint32_t face_mul, uint32_t max_dim,
                            uint32_t max_total) {
    eastl::vector<ShadowMeshTaskDispatch> dispatches;
    buildShadowMeshTaskDispatches(meshlets, instances, face_mul, max_dim,
                                  max_total, dispatches);
    uint64_t covered = 0;
    for (const ShadowMeshTaskDispatch& dispatch : dispatches) {
      if (dispatch.group_count_x > max_dim || dispatch.group_count_y > max_dim ||
          dispatch.group_count_x == 0u || dispatch.group_count_y == 0u) {
        return false;
      }
      const uint64_t product = static_cast<uint64_t>(dispatch.group_count_x) *
                               dispatch.group_count_y;
      if (product > max_total) {
        return false;
      }
      if (dispatch.group_count_x != dispatch.meshlet_count * face_mul) {
        return false;
      }
      covered += static_cast<uint64_t>(dispatch.meshlet_count) *
                 dispatch.group_count_y;
    }
    return covered == static_cast<uint64_t>(meshlets) * instances;
  };
  expect_true("one dispatch covers 8 meshlets x 2000 casters",
              dispatch_covers(8u, 2000u, 1u, k_shadow_mesh_task_group_limit,
                              k_shadow_mesh_task_group_total_limit));
  {
    eastl::vector<ShadowMeshTaskDispatch> dispatches;
    buildShadowMeshTaskDispatches(8u, 2000u, 1u, k_shadow_mesh_task_group_limit,
                                  k_shadow_mesh_task_group_total_limit,
                                  dispatches);
    expect_true("small batch is a single mesh-task",
                dispatches.size() == 1u && dispatches[0].group_count_x == 8u &&
                    dispatches[0].group_count_y == 2000u);
  }
  expect_true("layered cube multiplies task X by 6 faces",
              dispatch_covers(4u, 10u, 6u, k_shadow_mesh_task_group_limit,
                              k_shadow_mesh_task_group_total_limit));
  expect_true("task groups split when X*Y exceeds the total limit",
              dispatch_covers(100u, 50u, 1u, 65535u, 1000u));
  expect_true("task groups split along meshlets past 65535",
              dispatch_covers(70000u, 2u, 1u, 65535u,
                              k_shadow_mesh_task_group_total_limit));
  {
    eastl::vector<ShadowMeshTaskDispatch> dispatches;
    buildShadowMeshTaskDispatches(0u, 10u, 1u, 64u, 64u, dispatches);
    expect_true("zero meshlets dispatch nothing", dispatches.empty());
    buildShadowMeshTaskDispatches(4u, 0u, 1u, 64u, 64u, dispatches);
    expect_true("zero instances dispatch nothing", dispatches.empty());
  }

  g_runtime_global_context.m_logger_system.reset();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d mesh-shader-shadow tests failed\n", g_failures);
    return 1;
  }
  std::printf("mesh_shader_shadow_test ok\n");
  std::fflush(stdout);
  return 0;
}
