#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <new>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/forward/forward_opaque_draw.h"
#include "runtime/function/render/gpu_mesh.h"
#include "runtime/function/render/mesh_loader.h"
#include "runtime/function/render/pick/hybrid_gpu_pick_system.h"
#include "runtime/function/render/pick/pick_instance_buffer.h"
#include "runtime/function/render/render_bounds_math.h"
#include "runtime/function/render/render_draw_table.h"
#include "runtime/function/render/render_system.h"
#include "runtime/function/scene/mesh_renderer_component.h"
#include "runtime/function/scene/scene_instance.h"
#include "runtime/function/scene/scene_render_bridge.h"
#include "runtime/resource/asset/material_asset.h"
#include "runtime/resource/asset/mesh_asset.h"
#include "runtime/resource/asset_cook/mesh_cooker.h"

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_eq_u32(const char* label, uint32_t actual, uint32_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %u got %u\n", label, expected,
                 actual);
    ++g_failures;
  }
}

void expect_eq_u64(const char* label, uint64_t actual, uint64_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %llu got %llu\n", label,
                 static_cast<unsigned long long>(expected),
                 static_cast<unsigned long long>(actual));
    ++g_failures;
  }
}

void expect_eq_size(const char* label, size_t actual, size_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %zu got %zu\n", label, expected,
                 actual);
    ++g_failures;
  }
}

void expect_vec3_near(const char* label, const glm::vec3& actual,
                      const glm::vec3& expected, float eps = 1e-4f) {
  if (std::fabs(actual.x - expected.x) > eps ||
      std::fabs(actual.y - expected.y) > eps ||
      std::fabs(actual.z - expected.z) > eps) {
    std::fprintf(stderr,
                 "FAIL %s: expected (%.5f, %.5f, %.5f) got (%.5f, %.5f, %.5f)\n",
                 label, expected.x, expected.y, expected.z, actual.x, actual.y,
                 actual.z);
    ++g_failures;
  }
}

Blunder::AABB referenceEightCornerAabb(const Blunder::AABB& local,
                                       const glm::mat4& world) {
  Blunder::AABB out{};
  for (int corner = 0; corner < 8; ++corner) {
    const glm::vec3 c((corner & 1) ? local.max.x : local.min.x,
                      (corner & 2) ? local.max.y : local.min.y,
                      (corner & 4) ? local.max.z : local.min.z);
    const glm::vec3 p = glm::vec3(world * glm::vec4(c, 1.0f));
    if (corner == 0) {
      out.min = out.max = p;
    } else {
      out.expandToInclude(p);
    }
  }
  return out;
}

eastl::shared_ptr<Blunder::MaterialAsset> makeMaterial(
    const char* path, cgltf_alpha_mode alpha_mode = cgltf_alpha_mode_opaque,
    float alpha = 1.0f) {
  using namespace Blunder;
  Asset::Meta meta{};
  meta.virtual_path = path;
  return eastl::make_shared<MaterialAsset>(
      eastl::move(meta), glm::vec4(1.0f, 1.0f, 1.0f, alpha), AssetHandle{},
      nullptr, nullptr, nullptr, nullptr, glm::vec3(0.15f), glm::vec3(1.0f),
      glm::vec3(0.4f), 32.0f, 1.0f, 1.0f, alpha_mode);
}

eastl::shared_ptr<Blunder::MeshAsset> makeBoxMesh(
    const char* path, const glm::vec3& lo, const glm::vec3& hi,
    eastl::shared_ptr<Blunder::MaterialAsset> mat = nullptr) {
  using namespace Blunder;
  Asset::Meta meta{};
  meta.virtual_path = path;
  MeshVertex v0{};
  MeshVertex v1{};
  v0.position = lo;
  v1.position = hi;
  return eastl::make_shared<MeshAsset>(eastl::move(meta),
                                       eastl::vector<MeshVertex>{v0, v1},
                                       eastl::vector<uint32_t>{}, AssetHandle{},
                                       eastl::move(mat));
}

class FakePickGpuSink final : public Blunder::IPickGpuSink {
 public:
  struct BufferEntry {
    std::vector<uint8_t> shadow;
    bool destroyed{false};
    uint64_t last_read_timeline{0};
  };

  uint64_t createBuffer(size_t byte_size) override {
    if (fail_next_create) {
      fail_next_create = false;
      return 0;
    }
    const uint64_t handle = next_handle++;
    BufferEntry entry;
    entry.shadow.resize(byte_size, 0u);
    buffers.emplace(handle, std::move(entry));
    ++create_count;
    ++live_count;
    return handle;
  }

  void destroyBuffer(uint64_t handle) override {
    auto it = buffers.find(handle);
    if (it == buffers.end() || it->second.destroyed) {
      ++violations;
      std::fprintf(stderr, "FAIL destroyBuffer invalid/double-free %llu\n",
                   static_cast<unsigned long long>(handle));
      return;
    }
    if (it->second.last_read_timeline > completed_timeline) {
      ++violations;
      std::fprintf(stderr,
                   "FAIL destroyBuffer while in flight! handle=%llu read=%llu completed=%llu\n",
                   static_cast<unsigned long long>(handle),
                   static_cast<unsigned long long>(it->second.last_read_timeline),
                   static_cast<unsigned long long>(completed_timeline));
    }
    it->second.destroyed = true;
    ++destroy_count;
    --live_count;
  }

  void uploadRanges(uint64_t handle,
                    const Blunder::PickGpuUploadRange* ranges,
                    size_t count) override {
    auto it = buffers.find(handle);
    if (it == buffers.end() || it->second.destroyed) {
      ++violations;
      std::fprintf(stderr, "FAIL uploadRanges to invalid/destroyed %llu\n",
                   static_cast<unsigned long long>(handle));
      return;
    }
    if (it->second.last_read_timeline > completed_timeline) {
      ++violations;
      std::fprintf(stderr,
                   "FAIL uploadRanges write-after-read! handle=%llu read=%llu completed=%llu\n",
                   static_cast<unsigned long long>(handle),
                   static_cast<unsigned long long>(it->second.last_read_timeline),
                   static_cast<unsigned long long>(completed_timeline));
    }
    last_upload_handle = handle;
    for (size_t i = 0; i < count; ++i) {
      const auto& r = ranges[i];
      if (r.offset + r.size > it->second.shadow.size()) {
        ++violations;
        std::fprintf(stderr, "FAIL uploadRanges out of bounds\n");
        return;
      }
      std::memcpy(it->second.shadow.data() + r.offset, r.data, r.size);
      total_bytes_uploaded += r.size;
      ++total_ranges_uploaded;
      bytes_written_by_handle[handle] += r.size;
    }
  }

  bool isTimelineReached(uint64_t timeline_value) const override {
    return timeline_value <= completed_timeline;
  }

  void waitTimeline(uint64_t timeline_value) override {
    waited_timelines.push_back(timeline_value);
    if (completed_timeline < timeline_value) {
      completed_timeline = timeline_value;
    }
  }

  void markReadSubmitted(uint64_t handle, uint64_t timeline_value) {
    auto it = buffers.find(handle);
    if (it != buffers.end() && timeline_value > it->second.last_read_timeline) {
      it->second.last_read_timeline = timeline_value;
    }
  }

  bool shadowEquals(uint64_t handle,
                    const Blunder::PickInstanceBuffer& buf) const {
    auto it = buffers.find(handle);
    if (it == buffers.end() || it->second.destroyed) {
      return false;
    }
    const size_t nbytes =
        buf.gpuInstances().size() * sizeof(Blunder::PickInstanceGpu);
    if (it->second.shadow.size() < nbytes) {
      return false;
    }
    return nbytes == 0 ||
           std::memcmp(it->second.shadow.data(), buf.gpuInstances().data(),
                       nbytes) == 0;
  }

  uint64_t next_handle{1};
  bool fail_next_create{false};
  uint64_t completed_timeline{0};
  uint64_t last_upload_handle{0};
  uint64_t create_count{0};
  uint64_t destroy_count{0};
  uint64_t live_count{0};
  uint64_t violations{0};
  size_t total_bytes_uploaded{0};
  size_t total_ranges_uploaded{0};
  std::vector<uint64_t> waited_timelines;
  std::unordered_map<uint64_t, uint64_t> bytes_written_by_handle;
  std::unordered_map<uint64_t, BufferEntry> buffers;
};

void assertBucketSizesMatch(const Blunder::RenderDrawTable& table) {
  const auto& op = table.opaqueBucket();
  expect_eq_size("op models", op.models.size(), op.size());
  expect_eq_size("op local_bounds", op.local_bounds.size(), op.size());
  expect_eq_size("op world_bounds", op.world_bounds.size(), op.size());
  expect_eq_size("op gpu_meshes", op.gpu_meshes.size(), op.size());
  expect_eq_size("op slot_indices", op.slot_indices.size(), op.size());
  expect_eq_size("op draw_keys", op.draw_keys.size(), op.size());
  expect_eq_size("op textures", op.textures.size(), op.size());
  expect_eq_size("op materials", op.materials.size(), op.size());
  expect_eq_size("op bone_palettes", op.bone_palettes.size(), op.size());

  const auto& tr = table.transparentBucket();
  expect_eq_size("tr models", tr.models.size(), tr.size());
  expect_eq_size("tr local_bounds", tr.local_bounds.size(), tr.size());
  expect_eq_size("tr world_bounds", tr.world_bounds.size(), tr.size());
  expect_eq_size("tr gpu_meshes", tr.gpu_meshes.size(), tr.size());
  expect_eq_size("tr slot_indices", tr.slot_indices.size(), tr.size());
  expect_eq_size("tr draw_keys", tr.draw_keys.size(), tr.size());
  expect_eq_size("tr textures", tr.textures.size(), tr.size());
  expect_eq_size("tr materials", tr.materials.size(), tr.size());
  expect_eq_size("tr bone_palettes", tr.bone_palettes.size(), tr.size());

  const auto& gd = table.gpuDrivenBucket();
  expect_eq_size("gd models", gd.models.size(), gd.size());
  expect_eq_size("gd local_bounds", gd.local_bounds.size(), gd.size());
  expect_eq_size("gd world_bounds", gd.world_bounds.size(), gd.size());
  expect_eq_size("gd gpu_meshes", gd.gpu_meshes.size(), gd.size());
  expect_eq_size("gd receiver_ids", gd.receiver_ids.size(), gd.size());
  expect_eq_size("gd draw_keys", gd.draw_keys.size(), gd.size());
  expect_eq_size("gd textures", gd.textures.size(), gd.size());
  expect_eq_size("gd materials", gd.materials.size(), gd.size());

  // Forward slot_indices must be dense 0 .. opaque + transparent - 1.
  std::vector<uint32_t> slots;
  slots.reserve(op.size() + tr.size());
  for (uint32_t s : op.slot_indices) slots.push_back(s);
  for (uint32_t s : tr.slot_indices) slots.push_back(s);
  std::sort(slots.begin(), slots.end());
  for (uint32_t i = 0; i < static_cast<uint32_t>(slots.size()); ++i) {
    expect_eq_u32("dense forward slot", slots[i], i);
  }
}

bool pickGpuRowMatches(const Blunder::PickInstanceGpu& a,
                       const Blunder::PickInstanceGpu& b) {
  if (a.entity_id != b.entity_id || a.parent_id != b.parent_id ||
      a.flags != b.flags) {
    return false;
  }
  return std::memcmp(a.aabb_min, b.aabb_min, sizeof(a.aabb_min)) == 0 &&
         std::memcmp(a.aabb_max, b.aabb_max, sizeof(a.aabb_max)) == 0;
}

void assertPickEquivalence(const char* label,
                           const Blunder::PickInstanceBuffer& inc,
                           const Blunder::PickInstanceBuffer& oracle,
                           bool require_same_order) {
  const auto& inc_rows = inc.gpuInstances();
  const auto& orc_rows = oracle.gpuInstances();
  if (inc_rows.size() != orc_rows.size()) {
    std::fprintf(stderr, "FAIL %s: count inc=%zu oracle=%zu\n", label,
                 inc_rows.size(), orc_rows.size());
    ++g_failures;
    return;
  }

  const auto& inc_draws = inc.pickDraws();
  const auto& orc_draws = oracle.pickDraws();
  expect_eq_size(label, inc_draws.size(), orc_draws.size());

  if (require_same_order) {
    for (size_t i = 0; i < inc_rows.size(); ++i) {
      if (std::memcmp(&inc_rows[i], &orc_rows[i],
                      sizeof(Blunder::PickInstanceGpu)) != 0) {
        std::fprintf(stderr, "FAIL %s: row[%zu] byte mismatch\n", label, i);
        ++g_failures;
        return;
      }
      if (std::memcmp(&inc.worldMatrices()[i][0][0],
                      &oracle.worldMatrices()[i][0][0],
                      sizeof(glm::mat4)) != 0) {
        std::fprintf(stderr, "FAIL %s: worldMatrix[%zu] mismatch\n", label, i);
        ++g_failures;
        return;
      }
    }
    return;
  }

  std::unordered_map<uint32_t, size_t> oracle_by_id;
  oracle_by_id.reserve(orc_rows.size());
  for (size_t i = 0; i < orc_rows.size(); ++i) {
    oracle_by_id[orc_rows[i].entity_id] = i;
  }

  for (size_t i = 0; i < inc_rows.size(); ++i) {
    auto it = oracle_by_id.find(inc_rows[i].entity_id);
    if (it == oracle_by_id.end()) {
      std::fprintf(stderr, "FAIL %s: extra entity %u in incremental\n", label,
                   inc_rows[i].entity_id);
      ++g_failures;
      return;
    }
    const size_t oi = it->second;
    if (!pickGpuRowMatches(inc_rows[i], orc_rows[oi])) {
      std::fprintf(stderr, "FAIL %s: row mismatch for entity %u\n", label,
                   inc_rows[i].entity_id);
      ++g_failures;
      return;
    }
    if (std::memcmp(&inc.worldMatrices()[i][0][0],
                    &oracle.worldMatrices()[oi][0][0],
                    sizeof(glm::mat4)) != 0) {
      std::fprintf(stderr, "FAIL %s: worldMatrix mismatch for entity %u\n",
                   label, inc_rows[i].entity_id);
      ++g_failures;
      return;
    }
    if (!inc_draws.empty() && !orc_draws.empty()) {
      const uint32_t idxi = inc_rows[i].draw_index;
      const uint32_t idxo = orc_rows[oi].draw_index;
      if (idxi != i || idxo != oi) {
        std::fprintf(stderr, "FAIL %s: draw_index mismatch for entity %u\n",
                     label, inc_rows[i].entity_id);
        ++g_failures;
        return;
      }
      const auto& di = inc_draws[idxi];
      const auto& dor = orc_draws[idxo];
      if (di.entity_id != dor.entity_id || di.gpu_mesh != dor.gpu_mesh ||
          di.alpha_mode != dor.alpha_mode ||
          di.alpha_cutoff != dor.alpha_cutoff ||
          di.base_color_alpha != dor.base_color_alpha ||
          di.has_base_color_texture != dor.has_base_color_texture) {
        std::fprintf(stderr, "FAIL %s: PickDraw mismatch for entity %u\n",
                     label, inc_rows[i].entity_id);
        ++g_failures;
        return;
      }
    }
  }
}

void testRenderDrawTableSoA() {
  using namespace Blunder;
  RenderDrawTable table;

  auto stub_a = GpuMesh::createNullBackendStub(3u, true);
  auto stub_b = GpuMesh::createNullBackendStub(6u, true);
  auto mat_a = makeMaterial("mat_a");
  auto mat_b = makeMaterial("mat_b");
  const AABB local_box{glm::vec3(-1.0f, -2.0f, -0.5f),
                       glm::vec3(2.0f, 3.0f, 1.5f)};

  const EntityId op0 = makeEntityId(1u, 1u);
  const EntityId op1 = makeEntityId(2u, 1u);
  const EntityId op2 = makeEntityId(3u, 1u);
  const EntityId tr0 = makeEntityId(4u, 1u);
  const EntityId tr1 = makeEntityId(5u, 1u);
  const EntityId tr2 = makeEntityId(6u, 1u);
  const EntityId gd0 = makeEntityId(7u, 1u);
  const EntityId gd1 = makeEntityId(8u, 1u);
  const EntityId gd2 = makeEntityId(9u, 1u);

  const glm::mat4 xform =
      glm::translate(glm::mat4(1.0f), glm::vec3(3.0f, -4.0f, 5.0f)) *
      glm::mat4_cast(glm::angleAxis(glm::radians(37.0f),
                                    glm::normalize(glm::vec3(1.0f, 2.0f, 0.5f)))) *
      glm::scale(glm::mat4(1.0f), glm::vec3(-2.0f, 1.5f, 3.0f));

  table.addOpaque(stub_a.get(), mat_a, RenderDrawTextures{}, xform, 0.5f,
                  cgltf_alpha_mode_opaque, false, {}, op0, &local_box);
  table.addOpaque(stub_a.get(), mat_a, RenderDrawTextures{}, glm::mat4(1.0f),
                  0.5f, cgltf_alpha_mode_opaque, false, {}, op1, nullptr);
  table.addOpaque(stub_b.get(), mat_b, RenderDrawTextures{}, glm::mat4(1.0f),
                  0.5f, cgltf_alpha_mode_opaque, true, {}, op2, &local_box);
  // Standalone draw (k_invalid_entity_id).
  table.addOpaque(stub_a.get(), mat_a, RenderDrawTextures{}, glm::mat4(1.0f),
                  0.5f, cgltf_alpha_mode_opaque, false, {}, k_invalid_entity_id,
                  nullptr);

  table.addTransparent(stub_a.get(), mat_a, RenderDrawTextures{},
                       glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 5)),
                       0.5f, false, {}, tr0, &local_box);
  table.addTransparent(stub_a.get(), mat_a, RenderDrawTextures{},
                       glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 20)),
                       0.5f, false, {}, tr1, &local_box);
  table.addTransparent(stub_a.get(), mat_a, RenderDrawTextures{},
                       glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 10)),
                       0.5f, false, {}, tr2, &local_box);

  table.addGpuDriven(stub_a.get(), mat_a, RenderDrawTextures{}, xform, 0.5f,
                     cgltf_alpha_mode_opaque, false, gd0, &local_box, 11u);
  table.addGpuDriven(stub_b.get(), mat_b, RenderDrawTextures{}, glm::mat4(1.0f),
                     0.5f, cgltf_alpha_mode_mask, true, gd1, &local_box, 22u);
  table.addGpuDriven(stub_a.get(), mat_a, RenderDrawTextures{}, glm::mat4(1.0f),
                     0.5f, cgltf_alpha_mode_opaque, false, gd2, &local_box, 33u);

  assertBucketSizesMatch(table);

  // World bounds must match 8-corner reference under rotation + negative/non-uniform scale.
  AABB wb{};
  expect_true("op0 has world bounds", table.findWorldBounds(op0, wb));
  const AABB ref_wb = referenceEightCornerAabb(local_box, xform);
  expect_vec3_near("world bounds min", wb.min, ref_wb.min);
  expect_vec3_near("world bounds max", wb.max, ref_wb.max);
  expect_true("op1 without local_bounds returns false",
              !table.findWorldBounds(op1, wb));

  // Compat pointer stability across pose patch and texture refresh.
  const GpuDrivenDraw* compat_before = table.gpuDrivenCompatData();
  expect_true("compat_before non-null", compat_before != nullptr);
  const glm::mat4 gd0_new =
      glm::translate(glm::mat4(1.0f), glm::vec3(42.0f, 1.0f, -9.0f));
  bool was_gd = false;
  expect_true("updatePose no-op returns false",
              !table.updatePose(gd0, xform, stub_a.get(), {}, was_gd));
  expect_true("updatePose reports gpu-driven", was_gd);
  expect_true("updatePose changed returns true",
              table.updatePose(gd0, gd0_new, stub_b.get(), {}, was_gd));
  const GpuDrivenDraw* compat_after_pose = table.gpuDrivenCompatData();
  expect_true("compat pointer stable across pose patch",
              compat_after_pose == compat_before);
  expect_true("compat[0].model patched in place",
              std::memcmp(&compat_after_pose[0].model[0][0], &gd0_new[0][0],
                          sizeof(glm::mat4)) == 0);
  expect_true("compat[0].gpu_mesh patched in place",
              compat_after_pose[0].gpu_mesh == stub_b.get());

  // NaN-equal guard on updatePose.
  const float qnan = std::numeric_limits<float>::quiet_NaN();
  glm::mat4 nan_mat(1.0f);
  nan_mat[3][0] = qnan;
  expect_true("updatePose with NaN writes",
              table.updatePose(op1, nan_mat, nullptr, {}, was_gd));
  expect_true("updatePose identical NaN returns false",
              !table.updatePose(op1, nan_mat, nullptr, {}, was_gd));

  // Cold texture refresh patches compat in place without reallocation.
  auto* fake_tex = reinterpret_cast<VulkanTexture*>(static_cast<uintptr_t>(0x1234));
  const bool tex_changed = table.refreshTextures(
      [&](const eastl::shared_ptr<MaterialAsset>& mat,
          RenderDrawTextures& tex) {
        if (mat == mat_a) {
          tex.base_color = fake_tex;
          return true;
        }
        return false;
      });
  expect_true("refreshTextures reported change", tex_changed);
  const GpuDrivenDraw* compat_after_tex = table.gpuDrivenCompatData();
  expect_true("compat pointer stable across texture refresh",
              compat_after_tex == compat_before);
  expect_true("compat[0].base_color_texture patched in place",
              compat_after_tex[0].base_color_texture == fake_tex);
  expect_true("compat[0].model preserved across texture refresh",
              std::memcmp(&compat_after_tex[0].model[0][0], &gd0_new[0][0],
                          sizeof(glm::mat4)) == 0);

  // Transparent back-to-front sorting without mutating storage order.
  eastl::vector<ForwardOpaqueDraw> sorted_out;
  eastl::vector<TransparentSortEntry> scratch;
  table.buildSortedTransparentDraws(glm::vec3(0.0f), sorted_out, scratch);
  expect_eq_size("sorted transparent count", sorted_out.size(), 3u);
  expect_eq_u32("far first", sorted_out[0].entity_id, tr1);
  expect_eq_u32("mid second", sorted_out[1].entity_id, tr2);
  expect_eq_u32("near third", sorted_out[2].entity_id, tr0);
  expect_eq_u32("storage order untouched [0]",
                table.transparentBucket().entity_ids[0], tr0);
  expect_eq_u32("storage order untouched [1]",
                table.transparentBucket().entity_ids[1], tr1);
  expect_eq_u32("storage order untouched [2]",
                table.transparentBucket().entity_ids[2], tr2);

  // Swap-remove from head, middle, and tail of each bucket.
  expect_true("remove op0 (head)", table.remove(op0));
  assertBucketSizesMatch(table);
  expect_true("remove tr1 (middle)", table.remove(tr1));
  assertBucketSizesMatch(table);
  expect_true("remove gd2 (tail)", table.remove(gd2));
  assertBucketSizesMatch(table);
  expect_true("remove gd0 (head)", table.remove(gd0));
  assertBucketSizesMatch(table);

  // Generational slot reuse and cross-bucket eviction.
  const EntityId gd1_v2 = makeEntityId(entitySlotIndex(gd1), 2u);
  expect_true("stale gd1 still valid", table.has(gd1));
  expect_true("v2 rejected before insert", !table.has(gd1_v2));
  expect_true("v2 remove returns false", !table.remove(gd1_v2));
  expect_true("v2 updatePose returns false",
              !table.updatePose(gd1_v2, glm::mat4(1.0f), nullptr, {}, was_gd));
  table.addOpaque(stub_a.get(), mat_a, RenderDrawTextures{}, glm::mat4(1.0f),
                  0.5f, cgltf_alpha_mode_opaque, false, {}, gd1_v2, &local_box);
  expect_true("old gd1 evicted by v2", !table.has(gd1));
  expect_true("v2 present in table", table.has(gd1_v2));
  RenderDrawSlot slot_v2{};
  expect_true("findSlot(v2)", table.findSlot(gd1_v2, slot_v2));
  expect_true("v2 moved to Opaque", slot_v2.bucket == DrawBucket::Opaque);
  expect_eq_u32("gpu driven bucket empty",
                static_cast<uint32_t>(table.gpuDrivenCount()), 0u);
  assertBucketSizesMatch(table);

  // P2-1 regression: clearGpuDriven() and clearAll() drop compat storage and
  // release MaterialAsset shared_ptr references immediately.
  {
    RenderDrawTable compat_table;
    auto mat_only = makeMaterial("mat_compat_release", cgltf_alpha_mode_opaque,
                                 1.0f);
    const long base_use = mat_only.use_count();
    compat_table.addGpuDriven(stub_a.get(), mat_only, RenderDrawTextures{},
                              glm::mat4(1.0f), 0.5f, cgltf_alpha_mode_opaque,
                              false, makeEntityId(0u, 1u), &local_box);
    expect_true("compat materialized", compat_table.gpuDrivenCompatData() != nullptr);
    expect_true("material retained in compat + bucket",
                mat_only.use_count() > base_use);
    compat_table.clearGpuDriven();
    expect_true("clearGpuDriven empties compat view",
                compat_table.gpuDrivenCompatCount() == 0u &&
                    compat_table.gpuDrivenCompatData() == nullptr);
    expect_true("clearGpuDriven releases MaterialAsset",
                mat_only.use_count() == base_use);

    compat_table.addGpuDriven(stub_a.get(), mat_only, RenderDrawTextures{},
                              glm::mat4(1.0f), 0.5f, cgltf_alpha_mode_opaque,
                              false, makeEntityId(1u, 1u), &local_box);
    expect_true("compat materialized again",
                compat_table.gpuDrivenCompatData() != nullptr);
    compat_table.clearAll();
    expect_true("clearAll empties compat view",
                compat_table.gpuDrivenCompatCount() == 0u &&
                    compat_table.gpuDrivenCompatData() == nullptr);
    expect_true("clearAll releases MaterialAsset",
                mat_only.use_count() == base_use);
  }
}

void testPickIncrementalEquivalence() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;

  auto mat_opaque = makeMaterial("mat_op", cgltf_alpha_mode_opaque, 1.0f);
  auto mat_blend = makeMaterial("mat_bl", cgltf_alpha_mode_blend, 0.5f);
  auto mesh_a = makeBoxMesh("mesh_a", glm::vec3(-0.5f), glm::vec3(0.5f), mat_opaque);
  auto mesh_b = makeBoxMesh("mesh_b", glm::vec3(-2.0f, 0.0f, -1.0f),
                            glm::vec3(2.0f, 4.0f, 1.0f), mat_opaque);
  auto mesh_blend =
      makeBoxMesh("mesh_blend", glm::vec3(-1.0f), glm::vec3(1.0f), mat_blend);

  render.registerGpuMeshForHeadlessTest(
      mesh_a.get(), GpuMesh::createNullBackendStub(6u, true));
  render.registerGpuMeshForHeadlessTest(
      mesh_b.get(), GpuMesh::createNullBackendStub(12u, true));
  render.registerGpuMeshForHeadlessTest(
      mesh_blend.get(), GpuMesh::createNullBackendStub(6u, false));

  std::vector<EntityId> entities;
  entities.reserve(50);
  for (int i = 0; i < 50; ++i) {
    const EntityId parent = (i >= 30 && i % 2 == 0) ? entities[i - 30]
                                                    : k_invalid_entity_id;
    const EntityId id = scene.createEntity(
        ("E" + std::to_string(i)).c_str(),
        Vec3(static_cast<float>(i) * 2.0f, 0.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f), parent);
    MeshRendererComponent mr{};
    mr.mesh = (i % 5 == 0) ? mesh_b : mesh_a;
    mr.material = mat_opaque;
    scene.setMeshRenderer(id, eastl::move(mr));
    entities.push_back(id);
  }

  PickInstanceBuffer inc;
  PickInstanceBuffer oracle;
  FakePickGpuSink sink;

  syncSceneToRender(&render, &scene);
  expect_true("initial pick sync FullRebuild",
              inc.syncIncremental(scene, &render) == PickSyncMode::FullRebuild);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("initial 50", inc, oracle, true);
  inc.syncGpuWithSink(sink);
  expect_true("initial full upload", inc.uploadStats().full_uploads == 1u);

  // No-op sync -> UpToDate.
  expect_true("no-op sync is UpToDate",
              inc.syncIncremental(scene, &render) == PickSyncMode::UpToDate);
  inc.syncGpuWithSink(sink);
  expect_true("no-op upload counted", inc.uploadStats().noop_uploads == 1u);

  // No-op setTransform (same TRS).
  scene.setTransform(entities[3], Vec3(6.0f, 0.0f, 0.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  expect_true("identical TRS stays UpToDate",
              inc.syncIncremental(scene, &render) == PickSyncMode::UpToDate);

  // Transform parent + child subtree & direct Entity* edit + markTransformsDirty.
  scene.setTransform(entities[0], Vec3(10.0f, 5.0f, -2.0f),
                     glm::angleAxis(glm::radians(45.0f), Vec3(0, 1, 0)),
                     Vec3(1.5f));
  if (Entity* raw = scene.getEntity(entities[4])) {
    raw->setPosition(Vec3(-9.0f, 3.0f, 7.0f));
    scene.markTransformsDirty();
  }
  expect_true("transform sync IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("transform-only index-for-index", inc, oracle, true);
  inc.syncGpuWithSink(sink);
  expect_true("partial upload incremented",
              inc.uploadStats().partial_uploads == 1u);
  expect_true("full upload unchanged", inc.uploadStats().full_uploads == 1u);
  expect_true("shadow equals CPU after transform",
              sink.shadowEquals(sink.last_upload_handle, inc));

  // Destroy 15 entities (including parents with children) + create 15 reusing slots.
  std::vector<EntityId> destroyed_parents;
  for (int i = 0; i < 15; ++i) {
    destroyed_parents.push_back(entities[i]);
    scene.destroyEntity(entities[i]);
  }
  std::vector<EntityId> reborn;
  for (int i = 0; i < 15; ++i) {
    const EntityId id = scene.createEntity(
        ("R" + std::to_string(i)).c_str(),
        Vec3(static_cast<float>(i) * 3.0f, 10.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh_a;
    mr.material = mat_opaque;
    scene.setMeshRenderer(id, eastl::move(mr));
    reborn.push_back(id);
  }
  expect_true("destroy+reuse IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("destroy+reuse", inc, oracle, false);
  for (EntityId old_id : destroyed_parents) {
    expect_true("old gen absent", !inc.hasEntity(old_id));
  }
  // Detached child (entities[30] had parent entities[0]) must have parent == invalid.
  for (const PickInstanceGpu& row : inc.gpuInstances()) {
    if (row.entity_id == static_cast<uint32_t>(entities[30])) {
      expect_eq_u32("detached child parent cleared", row.parent_id,
                    static_cast<uint32_t>(k_invalid_entity_id));
    }
  }

  // Soft-delete & restore subtree (entities[2] had child entities[32] -> already destroyed;
  // reparent entities[41] under entities[40], soft-delete entities[40]).
  scene.setEntityParent(entities[41], entities[40]);
  expect_true("reparent IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("after reparent", inc, oracle, false);

  scene.softDeleteEntity(entities[40]);
  expect_true("soft-delete IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  expect_true("soft-deleted parent removed", !inc.hasEntity(entities[40]));
  expect_true("soft-deleted child removed", !inc.hasEntity(entities[41]));
  scene.setTransform(entities[41], Vec3(99.0f, 1.0f, 2.0f),
                     glm::identity<Quat>(), Vec3(1.0f));
  oracle.rebuild(scene, &render);
  assertPickEquivalence("after soft-delete", inc, oracle, false);

  scene.restoreEntity(entities[40]);
  expect_true("restore IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("after restore", inc, oracle, false);

  // Visibility toggle + same-frame off->on.
  scene.setObjectActive(entities[40], false);
  expect_true("hide IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  expect_true("hidden parent absent", !inc.hasEntity(entities[40]));
  expect_true("hidden child absent", !inc.hasEntity(entities[41]));

  scene.setObjectActive(entities[40], true);
  scene.setObjectActive(entities[40], false);
  scene.setObjectActive(entities[40], true);
  expect_true("same-frame toggle IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("after same-frame toggle", inc, oracle, false);

  // Mesh swap, opaque->blend, blend->opaque, null mesh, clearMeshRenderer.
  {
    MeshRendererComponent mr{};
    mr.mesh = mesh_b;
    mr.material = mat_opaque;
    scene.setMeshRenderer(entities[20], mr);
    mr.mesh = mesh_blend;
    mr.material = mat_blend;
    scene.setMeshRenderer(entities[21], mr);
    mr.mesh = nullptr;
    mr.material = mat_opaque;
    scene.setMeshRenderer(entities[22], mr);
    scene.clearMeshRenderer(entities[23]);
  }
  expect_true("mesh/material swaps IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  expect_true("blend excluded", !inc.hasEntity(entities[21]));
  expect_true("null mesh excluded", !inc.hasEntity(entities[22]));
  expect_true("cleared excluded", !inc.hasEntity(entities[23]));
  // P0-2 regression: swapped mesh_b must bind mesh_b's GpuMesh* even BEFORE
  // syncSceneToRender() runs (never stuck on RenderDrawTable's old mesh_a).
  {
    eastl::vector<PickOverlay::PickDraw> swapped_draws;
    inc.extractPickDrawsForEntities(eastl::vector<EntityId>{entities[20]},
                                    swapped_draws);
    expect_eq_size("swapped draw count 1", swapped_draws.size(), 1u);
    if (!swapped_draws.empty()) {
      expect_true("swapped entity[20] uses mesh_b GpuMesh*",
                  swapped_draws[0].gpu_mesh ==
                      render.findUploadedGpuMeshByAssetId(mesh_b->runtimeId()));
    }
  }
  oracle.rebuild(scene, &render);
  assertPickEquivalence("after mesh/material swaps", inc, oracle, false);

  {
    MeshRendererComponent mr{};
    mr.mesh = mesh_a;
    mr.material = mat_opaque;
    scene.setMeshRenderer(entities[21], mr);
  }
  expect_true("blend->opaque IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("after blend->opaque", inc, oracle, false);

  // Reparent under inactive parent -> removed, reparent back -> re-added.
  scene.setObjectActive(entities[25], false);
  scene.setEntityParent(entities[26], entities[25]);
  expect_true("reparent under inactive IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  expect_true("child under inactive removed", !inc.hasEntity(entities[26]));
  scene.setEntityParent(entities[26], k_invalid_entity_id);
  expect_true("reparent back to root IncrementalPatch",
              inc.syncIncremental(scene, &render) ==
                  PickSyncMode::IncrementalPatch);
  oracle.rebuild(scene, &render);
  assertPickEquivalence("after reparent back", inc, oracle, false);

  // invalidateAllGpuMeshes -> FullRebuild & 0 pickable.
  render.invalidateAllGpuMeshes();
  expect_true("invalidateAllGpuMeshes triggers FullRebuild",
              inc.syncIncremental(scene, &render) == PickSyncMode::FullRebuild);
  expect_eq_u32("0 pickable after invalidateAllGpuMeshes",
                inc.gpuInstanceCount(), 0u);
  inc.syncGpuWithSink(sink);
  expect_eq_u64("empty scene has no GPU violation", sink.violations, 0u);

  // Scene clear() triggers FullRebuild.
  scene.clear();
  expect_true("scene.clear triggers FullRebuild",
              inc.syncIncremental(scene, &render) == PickSyncMode::FullRebuild);
  expect_eq_u32("0 pickable after clear", inc.gpuInstanceCount(), 0u);

  inc.shutdownGpuWithSink(sink);
  expect_eq_u64("zero leaked buffers", sink.live_count, 0u);
}

void testCoalescingAndBulkFallback() {
  using namespace Blunder;
  // >= 50% dirty -> full upload fallback.
  {
    bool force_full = false;
    eastl::vector<PickDirtyRange> raw = {{0, 50}};
    const auto merged =
        PickInstanceBuffer::coalesceDirtyRanges(raw, 100u, force_full);
    expect_true("50% dirty triggers force_full", force_full);
    expect_eq_size("full span size", merged.size(), 1u);
    expect_eq_u32("full span end", merged[0].end, 100u);
  }
  // > 64 disjoint spans -> full upload fallback.
  {
    bool force_full = false;
    eastl::vector<PickDirtyRange> raw;
    for (uint32_t i = 0; i < 65u; ++i) {
      raw.push_back(PickDirtyRange{i * 10u, i * 10u + 1u});
    }
    const auto merged =
        PickInstanceBuffer::coalesceDirtyRanges(raw, 2000u, force_full);
    expect_true(">64 spans triggers force_full", force_full);
    expect_eq_size("full span size", merged.size(), 1u);
  }
  // Bulk structural churn (>50% of >128 entities) -> FullRebuild.
  {
    SceneInstance scene;
    auto mesh = makeBoxMesh("bulk_mesh", glm::vec3(0.0f), glm::vec3(1.0f));
    std::vector<EntityId> ids;
    for (int i = 0; i < 200; ++i) {
      const EntityId id = scene.createEntity(
          ("B" + std::to_string(i)).c_str(),
          Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
          Vec3(1.0f));
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      scene.setMeshRenderer(id, eastl::move(mr));
      ids.push_back(id);
    }
    PickInstanceBuffer buf;
    expect_true("bulk initial FullRebuild",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::FullRebuild);
    for (int i = 0; i < 120; ++i) {
      scene.setTransform(ids[i], Vec3(static_cast<float>(i), 10.0f, 0.0f),
                         glm::identity<Quat>(), Vec3(1.0f));
    }
    expect_true("bulk churn falls back to FullRebuild",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::FullRebuild);
  }
}

void testMultiFrameInFlightGpuSafety() {
  using namespace Blunder;
  SceneInstance scene;
  auto mesh = makeBoxMesh("mf_mesh", glm::vec3(0.0f), glm::vec3(1.0f));
  std::vector<EntityId> ids;
  for (int i = 0; i < 40; ++i) {
    const EntityId id = scene.createEntity(
        ("M" + std::to_string(i)).c_str(),
        Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(id, eastl::move(mr));
    ids.push_back(id);
  }

  PickInstanceBuffer buf;
  FakePickGpuSink sink;
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  const uint64_t b0 = sink.last_upload_handle;
  const uint64_t b0_bytes_after_init = sink.bytes_written_by_handle[b0];
  expect_eq_u32("initial capacity 64", buf.uploadStats().active_capacity, 64u);
  expect_eq_u32("initial active slot 0", buf.uploadStats().active_slot, 0u);

  // Mark slot 0 in flight at timeline 10.
  buf.notifyGpuReadSubmitted(10u);
  sink.markReadSubmitted(b0, 10u);
  sink.completed_timeline = 9u;

  // Mutate 3 entities while slot 0 is in flight -> must switch to slot 1 (B1),
  // zero writes to B0, B0 NOT destroyed.
  for (int i = 0; i < 3; ++i) {
    scene.setTransform(ids[i], Vec3(static_cast<float>(i), 5.0f, 0.0f),
                       glm::identity<Quat>(), Vec3(1.0f));
  }
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  const uint64_t b1 = sink.last_upload_handle;
  expect_true("switched to new buffer B1", b1 != b0);
  expect_eq_u64("slot_switches == 1", buf.uploadStats().slot_switches, 1u);
  expect_eq_u32("active slot is 1", buf.uploadStats().active_slot, 1u);
  expect_eq_u64("B0 not overwritten", sink.bytes_written_by_handle[b0],
                b0_bytes_after_init);
  expect_true("B0 not destroyed", !sink.buffers[b0].destroyed);
  expect_true("B1 matches CPU", sink.shadowEquals(b1, buf));

  // Mark slot 1 in flight at timeline 11, grow capacity 40 -> 80 (>64 -> 128)
  // while completed_timeline == 9 -> must waitTimeline(10) before reusing slot 0.
  buf.notifyGpuReadSubmitted(11u);
  sink.markReadSubmitted(b1, 11u);
  for (int i = 40; i < 80; ++i) {
    const EntityId id = scene.createEntity(
        ("M" + std::to_string(i)).c_str(),
        Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(id, eastl::move(mr));
    ids.push_back(id);
  }
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  expect_true("waited for timeline 10",
              std::find(sink.waited_timelines.begin(),
                        sink.waited_timelines.end(),
                        10u) != sink.waited_timelines.end());
  expect_eq_u32("capacity grew to 128", buf.uploadStats().active_capacity,
                128u);
  expect_true("grown shadow matches CPU",
              sink.shadowEquals(sink.last_upload_handle, buf));
  expect_true("B1 still untouched and alive", !sink.buffers[b1].destroyed);

  // Empty scene while active slot is in flight -> deferred retirement, NOT immediate destroy.
  const uint64_t b_active = sink.last_upload_handle;
  buf.notifyGpuReadSubmitted(15u);
  sink.markReadSubmitted(b_active, 15u);
  scene.clear();
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  expect_true("in-flight active buffer deferred (not destroyed yet)",
              !sink.buffers[b_active].destroyed);
  expect_true("retired_buffers > 0", buf.uploadStats().retired_buffers >= 1u);

  // Advance timeline past all in-flight work and reclaim.
  sink.completed_timeline = 20u;
  buf.reclaimRetiredBuffers(sink);
  expect_true("retired buffer destroyed after timeline reached",
              sink.buffers[b_active].destroyed);
  expect_eq_u64("all retired reclaimed", buf.uploadStats().reclaimed_buffers,
                buf.uploadStats().retired_buffers);
  expect_eq_u64("zero GPU safety violations", sink.violations, 0u);

  // Shutdown and re-init cleanly.
  buf.shutdownGpuWithSink(sink);
  expect_eq_u64("zero leaked buffers after shutdown", sink.live_count, 0u);

  const EntityId e = scene.createEntity("Reinit", Vec3(1, 2, 3),
                                        glm::identity<Quat>(), Vec3(1.0f));
  MeshRendererComponent mr{};
  mr.mesh = mesh;
  scene.setMeshRenderer(e, eastl::move(mr));
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  expect_true("re-init buffer created & matches CPU",
              sink.shadowEquals(sink.last_upload_handle, buf));
  buf.shutdownGpuWithSink(sink);
  expect_eq_u64("zero leaked buffers after re-init shutdown", sink.live_count,
                0u);
  expect_eq_u64("zero violations total", sink.violations, 0u);
}

void testScale5000EntitiesOnePercentDirty() {
  using namespace Blunder;
  constexpr int kCount = 5000;
  SceneInstance scene;
  RenderSystem render;
  auto mat = makeMaterial("scale_mat", cgltf_alpha_mode_opaque, 1.0f);
  auto mesh =
      makeBoxMesh("scale_mesh", glm::vec3(-0.5f), glm::vec3(0.5f), mat);
  render.registerGpuMeshForHeadlessTest(
      mesh.get(), GpuMesh::createNullBackendStub(6u, true));

  std::vector<EntityId> ids;
  ids.reserve(kCount);
  for (int i = 0; i < kCount; ++i) {
    const EntityId id = scene.createEntity(
        ("S" + std::to_string(i)).c_str(),
        Vec3(static_cast<float>(i % 100) * 2.0f,
             static_cast<float>(i / 100) * 2.0f, 0.0f),
        glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat;
    scene.setMeshRenderer(id, eastl::move(mr));
    ids.push_back(id);
  }

  syncSceneToRender(&render, &scene);
  const uint32_t initial_rebuilds = render.meshDrawListRebuildCount();

  PickInstanceBuffer inc;
  FakePickGpuSink sink;
  expect_true("5k initial sync FullRebuild",
              inc.syncIncremental(scene, &render) == PickSyncMode::FullRebuild);
  inc.syncGpuWithSink(sink);
  expect_eq_u64("5k initial full upload", inc.uploadStats().full_uploads, 1u);

  const size_t full_bytes =
      static_cast<size_t>(kCount) * sizeof(PickInstanceGpu);
  for (int frame = 0; frame < 10; ++frame) {
    for (int k = 0; k < 50; ++k) {
      const int idx = (k * 97 + frame * 13) % kCount;
      scene.setTransform(
          ids[idx],
          Vec3(static_cast<float>(idx % 100) * 2.0f,
               static_cast<float>(idx / 100) * 2.0f,
               static_cast<float>(frame + 1) * 0.5f),
          glm::identity<Quat>(), Vec3(1.0f));
    }
    syncSceneToRender(&render, &scene);
    expect_true("5k frame IncrementalPatch",
                inc.syncIncremental(scene, &render) ==
                    PickSyncMode::IncrementalPatch);
    inc.syncGpuWithSink(sink);
    expect_true("5k last_uploaded_bytes < 10% of full",
                inc.uploadStats().last_uploaded_bytes < full_bytes / 10u);
  }

  expect_eq_u32("5k draw list rebuild delta == 0",
                render.meshDrawListRebuildCount(), initial_rebuilds);
  expect_eq_u64("5k partial_uploads == 10", inc.uploadStats().partial_uploads,
                10u);
  expect_eq_u64("5k full_uploads == 1", inc.uploadStats().full_uploads, 1u);

  PickInstanceBuffer oracle;
  oracle.rebuild(scene, &render);
  assertPickEquivalence("5k oracle byte-exact", inc, oracle, true);
  expect_true("5k shadow matches oracle byte-exact",
              sink.shadowEquals(sink.last_upload_handle, oracle));
  expect_eq_u64("5k zero GPU violations", sink.violations, 0u);

  inc.shutdownGpuWithSink(sink);
  expect_eq_u64("5k zero leaked buffers", sink.live_count, 0u);
}

void testSkinnedMeshResolutionAndStaleUpsert() {
  using namespace Blunder;
  SceneInstance scene;
  RenderSystem render;

  auto mat_opaque = makeMaterial("skin_op", cgltf_alpha_mode_opaque, 1.0f);
  auto mesh =
      makeBoxMesh("skin_mesh", glm::vec3(-1.0f), glm::vec3(1.0f), mat_opaque);
  GpuMesh* unskinned_stub = render.registerGpuMeshForHeadlessTest(
      mesh.get(), GpuMesh::createNullBackendStub(6u, true));
  auto skinned_owned = GpuMesh::createNullBackendStub(6u, false);
  GpuMesh* skinned_stub = skinned_owned.get();
  render.registerUploadedSkinnedGpuMeshAssetId(mesh->runtimeId(), true,
                                               skinned_stub);

  const EntityId e_skin =
      scene.createEntity("Skinned", Vec3(0.0f), glm::identity<Quat>(),
                         Vec3(1.0f));
  {
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat_opaque;
    scene.setMeshRenderer(e_skin, mr);
  }
  // Simulate RenderDrawTable holding the 96B #gpu_skinned GpuMesh*.
  render.addOpaqueMeshDraw(skinned_stub, mat_opaque, nullptr, nullptr, nullptr,
                           nullptr, glm::mat4(1.0f), 0.5f,
                           cgltf_alpha_mode_opaque, false, {}, e_skin);

  PickInstanceBuffer buf;
  buf.syncIncremental(scene, &render);
  eastl::vector<PickOverlay::PickDraw> draws;
  buf.extractPickDrawsForEntities(eastl::vector<EntityId>{e_skin}, draws);
  expect_eq_size("skinned entity draw count", draws.size(), 1u);
  if (!draws.empty()) {
    expect_true("P0-2: pick resolves unskinned MeshAsset GpuMesh*",
                draws[0].gpu_mesh == unskinned_stub);
    expect_true("P0-2: pick does NOT bind #gpu_skinned buffer",
                draws[0].gpu_mesh != skinned_stub);
  }

  // P1-1 regression: stale-generation EntityId passed to upsertEntity() must
  // NOT evict the live newer-generation occupant sharing the same slot.
  const EntityId e_old = e_skin;
  scene.destroyEntity(e_old);
  const EntityId e_new =
      scene.createEntity("Reborn", Vec3(2.0f, 0.0f, 0.0f),
                         glm::identity<Quat>(), Vec3(1.0f));
  expect_true("reborn reuses slot with bumped gen",
              entitySlotIndex(e_new) == entitySlotIndex(e_old) &&
                  e_new != e_old);
  {
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat_opaque;
    scene.setMeshRenderer(e_new, mr);
  }
  buf.syncIncremental(scene, &render);
  expect_true("live e_new present", buf.hasEntity(e_new));
  expect_true("P1-1: stale upsertEntity returns false",
              !buf.upsertEntity(scene, &render, e_old));
  expect_true("P1-1: live e_new NOT evicted by stale upsertEntity",
              buf.hasEntity(e_new));
}

void testSceneSwitchAndAbaHazard() {
  using namespace Blunder;
  auto mesh = makeBoxMesh("aba_mesh", glm::vec3(0.0f), glm::vec3(1.0f));
  PickInstanceBuffer buf;

  // Distinct addresses: Scene A -> Scene B.
  {
    SceneInstance scene_a;
    SceneInstance scene_b;
    const EntityId a = scene_a.createEntity("A", Vec3(0.0f),
                                            glm::identity<Quat>(), Vec3(1.0f));
    const EntityId b = scene_b.createEntity("B", Vec3(50.0f, 0.0f, 0.0f),
                                            glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene_a.setMeshRenderer(a, mr);
    scene_b.setMeshRenderer(b, mr);

    expect_true("scene A FullRebuild",
                buf.syncIncremental(scene_a, nullptr) ==
                    PickSyncMode::FullRebuild);
    expect_true("isSyncedWith(scene B) false", !buf.isSyncedWith(scene_b, nullptr));
    expect_true("scene B FullRebuild",
                buf.syncIncremental(scene_b, nullptr) ==
                    PickSyncMode::FullRebuild);
    AABB bounds{};
    expect_true("scene B bounds loaded", buf.findEntityBounds(b, bounds));
    expect_vec3_near("scene B min matches B", bounds.min,
                     glm::vec3(50.0f, 0.0f, 0.0f));
  }

  // Same-address ABA via placement new with identical meshStateGeneration and
  // meshWorldGeneration.
  buf.clear();
  std::aligned_storage_t<sizeof(SceneInstance), alignof(SceneInstance)> storage;
  SceneInstance* ptr = new (&storage) SceneInstance();
  const uint64_t uid_a = ptr->instanceUid();
  const EntityId ea =
      ptr->createEntity("ABA_A", Vec3(1.0f, 2.0f, 3.0f), glm::identity<Quat>(),
                        Vec3(1.0f));
  {
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    ptr->setMeshRenderer(ea, mr);
  }
  expect_true("ABA scene A FullRebuild",
              buf.syncIncremental(*ptr, nullptr) == PickSyncMode::FullRebuild);
  const uint64_t state_gen_a = ptr->meshStateGeneration();
  const uint64_t world_gen_a = ptr->meshWorldGeneration();
  ptr->~SceneInstance();

  ptr = new (&storage) SceneInstance();
  const uint64_t uid_b = ptr->instanceUid();
  expect_true("P1-3: ABA UID strictly bumped", uid_b != uid_a);
  const EntityId eb =
      ptr->createEntity("ABA_B", Vec3(100.0f, 200.0f, 300.0f),
                        glm::identity<Quat>(), Vec3(1.0f));
  {
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    ptr->setMeshRenderer(eb, mr);
  }
  ptr->ensureWorldMatrices();
  expect_eq_u64("ABA setup matching state gen", ptr->meshStateGeneration(),
                state_gen_a);
  expect_eq_u64("ABA setup matching world gen", ptr->meshWorldGeneration(),
                world_gen_a);
  expect_true("P1-3: isSyncedWith rejects same-address new SceneInstance",
              !buf.isSyncedWith(*ptr, nullptr));
  expect_true("P1-3: syncIncremental triggers FullRebuild on ABA",
              buf.syncIncremental(*ptr, nullptr) == PickSyncMode::FullRebuild);
  AABB bounds{};
  expect_true("P1-3: ABA scene B bounds loaded", buf.findEntityBounds(eb, bounds));
  expect_vec3_near("P1-3: ABA min matches B not A", bounds.min,
                   glm::vec3(100.0f, 200.0f, 300.0f));
  ptr->~SceneInstance();
}

void testLogOverflowRoundTripAndBufferLifecycle() {
  using namespace Blunder;
  auto mesh = makeBoxMesh("edge_mesh", glm::vec3(-0.5f), glm::vec3(0.5f));

  // m_mesh_state_change_log cap overflow (> 8,192 events) -> FullRebuild.
  {
    SceneInstance scene;
    const EntityId e = scene.createEntity("SLog", Vec3(0.0f),
                                          glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(e, mr);
    PickInstanceBuffer inc;
    expect_true("state overflow init",
                inc.syncIncremental(scene, nullptr) ==
                    PickSyncMode::FullRebuild);
    for (int i = 0; i < 8300; ++i) {
      scene.setObjectActive(e, (i % 2) == 0);
    }
    scene.setObjectActive(e, true);
    expect_true("state log overflow forces FullRebuild",
                inc.syncIncremental(scene, nullptr) ==
                    PickSyncMode::FullRebuild);
    PickInstanceBuffer oracle;
    oracle.rebuild(scene, nullptr);
    assertPickEquivalence("state log overflow oracle", inc, oracle, true);
  }

  // m_mesh_world_change_log cap overflow (> 8,192 events) -> FullRebuild.
  {
    SceneInstance scene;
    const EntityId e = scene.createEntity("WLog", Vec3(0.0f),
                                          glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(e, mr);
    PickInstanceBuffer inc;
    expect_true("world overflow init",
                inc.syncIncremental(scene, nullptr) ==
                    PickSyncMode::FullRebuild);
    for (int i = 1; i <= 8300; ++i) {
      scene.setTransform(e, Vec3(static_cast<float>(i), 0.0f, 0.0f),
                         glm::identity<Quat>(), Vec3(1.0f));
      scene.ensureWorldMatrices();
    }
    expect_true("world log overflow forces FullRebuild",
                inc.syncIncremental(scene, nullptr) ==
                    PickSyncMode::FullRebuild);
    PickInstanceBuffer oracle;
    oracle.rebuild(scene, nullptr);
    assertPickEquivalence("world log overflow oracle", inc, oracle, true);
  }

  // Round-trip slot switch (slot 0 -> slot 1 -> slot 0): dirty ranges recorded
  // while slot 0 was in flight and uploaded to slot 1 must be preserved and
  // uploaded when later switching back to slot 0.
  {
    SceneInstance scene;
    std::vector<EntityId> ids;
    for (int i = 0; i < 32; ++i) {
      const EntityId id = scene.createEntity(
          ("RT" + std::to_string(i)).c_str(),
          Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
          Vec3(1.0f));
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      scene.setMeshRenderer(id, mr);
      ids.push_back(id);
    }
    PickInstanceBuffer buf;
    FakePickGpuSink sink;
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    const uint64_t b0 = sink.last_upload_handle;
    expect_eq_u32("rt start slot 0", buf.uploadStats().active_slot, 0u);

    // Slot 0 in flight at 10; mutate id[0] -> switches to slot 1 (b1).
    buf.notifyGpuReadSubmitted(10u);
    sink.markReadSubmitted(b0, 10u);
    sink.completed_timeline = 9u;
    scene.setTransform(ids[0], Vec3(0.0f, 11.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    const uint64_t b1 = sink.last_upload_handle;
    expect_eq_u32("rt switched to slot 1", buf.uploadStats().active_slot, 1u);
    expect_true("rt b1 matches after edit 0", sink.shadowEquals(b1, buf));

    // Slot 0 finished, slot 1 in flight at 11; mutate id[1] -> switches back to slot 0 (b0).
    buf.notifyGpuReadSubmitted(11u);
    sink.markReadSubmitted(b1, 11u);
    sink.completed_timeline = 10u;
    scene.setTransform(ids[1], Vec3(1.0f, 22.0f, 0.0f), glm::identity<Quat>(),
                       Vec3(1.0f));
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    expect_eq_u32("rt switched back to slot 0", buf.uploadStats().active_slot,
                  0u);
    expect_eq_u64("rt reused b0", sink.last_upload_handle, b0);
    expect_true("rt b0 has BOTH edit 0 and edit 1", sink.shadowEquals(b0, buf));
    expect_eq_u64("rt zero GPU violations", sink.violations, 0u);
    buf.shutdownGpuWithSink(sink);
  }

  // Tail swap-remove (dense == last) followed by GPU sync and subsequent append.
  {
    SceneInstance scene;
    std::vector<EntityId> ids;
    for (int i = 0; i < 4; ++i) {
      const EntityId id = scene.createEntity(
          ("T" + std::to_string(i)).c_str(),
          Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
          Vec3(1.0f));
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      scene.setMeshRenderer(id, mr);
      ids.push_back(id);
    }
    PickInstanceBuffer buf;
    FakePickGpuSink sink;
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    const EntityId tail_id = buf.entityIds().back();
    scene.destroyEntity(tail_id);
    expect_true("tail remove incremental",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::IncrementalPatch);
    expect_eq_u32("count 3 after tail remove", buf.gpuInstanceCount(), 3u);
    buf.syncGpuWithSink(sink);
    expect_true("shadow matches after tail remove",
                sink.shadowEquals(sink.last_upload_handle, buf));

    const EntityId appended = scene.createEntity("T_new", Vec3(9.0f, 0.0f, 0.0f),
                                                 glm::identity<Quat>(),
                                                 Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(appended, mr);
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    expect_eq_u32("count 4 after append", buf.gpuInstanceCount(), 4u);
    expect_true("shadow matches after append",
                sink.shadowEquals(sink.last_upload_handle, buf));
    buf.shutdownGpuWithSink(sink);
  }

  // k_pending_ranges_overflow_cap (512 pending ranges) -> full upload fallback.
  {
    SceneInstance scene;
    std::vector<EntityId> ids;
    for (int i = 0; i < 1200; ++i) {
      const EntityId id = scene.createEntity(
          ("O" + std::to_string(i)).c_str(),
          Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
          Vec3(1.0f));
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      scene.setMeshRenderer(id, mr);
      ids.push_back(id);
    }
    PickInstanceBuffer buf;
    FakePickGpuSink sink;
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    const uint64_t full_before = buf.uploadStats().full_uploads;

    for (size_t i = 0; i < PickInstanceBuffer::k_pending_ranges_overflow_cap + 2u;
         ++i) {
      const EntityId id = ids[i * 2u];
      buf.patchEntityTransform(
          id, glm::translate(glm::mat4(1.0f),
                             glm::vec3(static_cast<float>(i), 5.0f, 0.0f)));
    }
    buf.syncGpuWithSink(sink);
    expect_eq_u64("pending ranges overflow triggered full upload",
                  buf.uploadStats().full_uploads, full_before + 1u);
    expect_true("overflow shadow matches CPU",
                sink.shadowEquals(sink.last_upload_handle, buf));
    buf.shutdownGpuWithSink(sink);
  }

  // k_shrink_min_capacity (>= 4096 -> < 1/4) shrink reallocation.
  {
    SceneInstance scene;
    std::vector<EntityId> ids;
    for (int i = 0; i < 4200; ++i) {
      const EntityId id = scene.createEntity(
          ("SH" + std::to_string(i)).c_str(),
          Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
          Vec3(1.0f));
      MeshRendererComponent mr{};
      mr.mesh = mesh;
      scene.setMeshRenderer(id, mr);
      ids.push_back(id);
    }
    PickInstanceBuffer buf;
    FakePickGpuSink sink;
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    const uint32_t grown_cap = buf.uploadStats().active_capacity;
    expect_true("grown cap >= 4096",
                grown_cap >= PickInstanceBuffer::k_shrink_min_capacity);

    for (int i = 500; i < 4200; ++i) {
      scene.destroyEntity(ids[i]);
    }
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    expect_true("shrunk cap < grown_cap",
                buf.uploadStats().active_capacity < grown_cap);
    expect_true("shrunk shadow matches CPU",
                sink.shadowEquals(sink.last_upload_handle, buf));
    buf.shutdownGpuWithSink(sink);
  }

  // P2-2 regression: createBuffer() returning 0 resets slot cleanly and keeps
  // needs_full_upload so the next sync retries and succeeds.
  {
    SceneInstance scene;
    const EntityId e = scene.createEntity("FailAlloc", Vec3(3.0f, 4.0f, 5.0f),
                                          glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(e, mr);
    PickInstanceBuffer buf;
    FakePickGpuSink sink;
    sink.fail_next_create = true;
    buf.syncIncremental(scene, nullptr);
    buf.syncGpuWithSink(sink);
    expect_eq_u32("failed create leaves capacity 0",
                  buf.uploadStats().active_capacity, 0u);
    expect_eq_u64("failed create does not count full upload",
                  buf.uploadStats().full_uploads, 0u);
    expect_eq_u64("failed create zero violations", sink.violations, 0u);

    buf.syncGpuWithSink(sink);
    expect_eq_u64("retry succeeds with full upload",
                  buf.uploadStats().full_uploads, 1u);
    expect_true("retry shadow matches CPU",
                sink.shadowEquals(sink.last_upload_handle, buf));
    buf.shutdownGpuWithSink(sink);
  }
}

void testStreamedMeshRebindAndNegativeScale() {
  using namespace Blunder;

  // Negative-scale AABB through PickInstanceBuffer::rebuild() and
  // patchEntityTransform().
  {
    SceneInstance scene;
    auto mesh = makeBoxMesh("neg_mesh", glm::vec3(-1.0f, -2.0f, -3.0f),
                            glm::vec3(4.0f, 5.0f, 6.0f));
    const EntityId e = scene.createEntity(
        "Neg", Vec3(2.0f, -3.0f, 4.0f),
        glm::angleAxis(glm::radians(33.0f),
                       glm::normalize(glm::vec3(1.0f, -2.0f, 0.5f))),
        Vec3(-2.0f, 3.0f, -0.5f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(e, mr);
    scene.ensureWorldMatrices();

    PickInstanceBuffer buf;
    buf.rebuild(scene, nullptr);
    AABB actual{};
    expect_true("neg rebuild bounds found", buf.findEntityBounds(e, actual));
    const AABB expected_rebuild =
        referenceEightCornerAabb(mesh->getLocalBounds(), scene.getWorldMatrix(e));
    expect_vec3_near("neg rebuild min", actual.min, expected_rebuild.min);
    expect_vec3_near("neg rebuild max", actual.max, expected_rebuild.max);

    const glm::mat4 patched =
        glm::translate(glm::mat4(1.0f), glm::vec3(-7.0f, 8.0f, -9.0f)) *
        glm::mat4_cast(glm::angleAxis(
            glm::radians(-61.0f),
            glm::normalize(glm::vec3(-0.3f, 0.8f, -0.5f)))) *
        glm::scale(glm::mat4(1.0f), glm::vec3(-1.5f, -2.5f, 4.0f));
    expect_true("neg patchEntityTransform returns true",
                buf.patchEntityTransform(e, patched));
    expect_true("neg patch bounds found", buf.findEntityBounds(e, actual));
    const AABB expected_patch =
        referenceEightCornerAabb(mesh->getLocalBounds(), patched);
    expect_vec3_near("neg patch min", actual.min, expected_patch.min);
    expect_vec3_near("neg patch max", actual.max, expected_patch.max);
  }

  // rebindMeshRendererMaterialsFromMeshes() incremental pick sync.
  {
    SceneInstance scene;
    auto mat_op = makeMaterial("rebind_op", cgltf_alpha_mode_opaque, 1.0f);
    auto mat_bl = makeMaterial("rebind_bl", cgltf_alpha_mode_blend, 0.5f);
    auto mesh = makeBoxMesh("rebind_mesh", glm::vec3(0.0f), glm::vec3(1.0f),
                            mat_bl);
    const EntityId e = scene.createEntity("Rebind", Vec3(0.0f),
                                          glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    mr.material = mat_op;
    scene.setMeshRenderer(e, mr);

    PickInstanceBuffer buf;
    buf.syncIncremental(scene, nullptr);
    expect_true("rebind before: opaque entity included", buf.hasEntity(e));
    scene.rebindMeshRendererMaterialsFromMeshes();
    expect_true("rebind incremental patch",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::IncrementalPatch);
    expect_true("rebind after: blend entity excluded", !buf.hasEntity(e));
  }

  // bindStreamedMeshes() incremental pick sync.
  {
    const std::filesystem::path temp_dir =
        std::filesystem::temp_directory_path() /
        ("blunder_pick_stream_test_" +
         std::to_string(static_cast<unsigned long long>(
             std::chrono::steady_clock::now().time_since_epoch().count())));
    std::filesystem::create_directories(temp_dir);
    const std::filesystem::path cook_path = temp_dir / "streamed.meshbin";
    eastl::vector<MeshVertex> verts(3);
    verts[0].position = glm::vec3(0.0f, 0.0f, 0.0f);
    verts[1].position = glm::vec3(2.0f, 0.0f, 0.0f);
    verts[2].position = glm::vec3(0.0f, 3.0f, 0.0f);
    eastl::vector<uint32_t> indices = {0u, 1u, 2u};
    expect_true("write streamed.meshbin",
                writeMeshCookFile(cook_path, verts, indices));

    JobSystem jobs;
    jobs.initialize(0);
    MeshLoader loader;
    MeshLoader::InitInfo info{};
    info.job_system = &jobs;
    loader.initialize(info);

    const char* kKey = "ffffffff-1111-2222-3333-444444444444";
    SceneInstance scene;
    const EntityId e = scene.createEntity("Streamed", Vec3(1.0f, 2.0f, 3.0f),
                                          glm::identity<Quat>(), Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.pending_mesh_key = kKey;
    scene.setMeshRenderer(e, mr);

    PickInstanceBuffer buf;
    buf.syncIncremental(scene, nullptr);
    expect_true("streamed pending excluded before bind", !buf.hasEntity(e));

    MeshLoader::Request req{};
    req.key = kKey;
    req.guid = kKey;
    req.virtual_path = "assets/Meshes/streamed.mesh.yaml";
    req.cooked_path = cook_path;
    loader.request(req);
    jobs.wait();
    loader.tick();
    scene.bindStreamedMeshes(loader);

    expect_true("bindStreamedMeshes triggers IncrementalPatch",
                buf.syncIncremental(scene, nullptr) ==
                    PickSyncMode::IncrementalPatch);
    expect_true("streamed entity present after bind", buf.hasEntity(e));

    loader.shutdown();
    jobs.shutdown();
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
  }
}

void testBroadPassRecordsGpuReadTimeline() {
  using namespace Blunder;
  SceneInstance scene;
  auto mesh = makeBoxMesh("bp_timeline_mesh", glm::vec3(0.0f), glm::vec3(1.0f));
  std::vector<EntityId> ids;
  for (int i = 0; i < 8; ++i) {
    const EntityId id = scene.createEntity(
        ("BP" + std::to_string(i)).c_str(),
        Vec3(static_cast<float>(i), 0.0f, 0.0f), glm::identity<Quat>(),
        Vec3(1.0f));
    MeshRendererComponent mr{};
    mr.mesh = mesh;
    scene.setMeshRenderer(id, mr);
    ids.push_back(id);
  }

  PickInstanceBuffer buf;
  FakePickGpuSink sink;
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  const uint64_t b0 = sink.last_upload_handle;
  const uint64_t b0_bytes_after_init = sink.bytes_written_by_handle[b0];
  expect_eq_u32("bp initial active slot 0", buf.uploadStats().active_slot, 0u);

  struct SubmitState {
    FakePickGpuSink* sink{nullptr};
    uint64_t handle{0};
    uint64_t next_timeline{0};
    uint32_t call_count{0};
    VkBuffer last_buffer{VK_NULL_HANDLE};
    uint32_t last_instance_count{0};
  } submit_state{&sink, b0, 42u, 0u, VK_NULL_HANDLE, 0u};

  auto submit_hook = [](void* user, const Ray& /*ray*/,
                        VkBuffer instance_buffer,
                        uint32_t instance_count) -> uint64_t {
    auto* state = static_cast<SubmitState*>(user);
    ++state->call_count;
    state->last_buffer = instance_buffer;
    state->last_instance_count = instance_count;
    if (state->next_timeline != 0) {
      state->sink->markReadSubmitted(state->handle, state->next_timeline);
    }
    return state->next_timeline;
  };

  HybridGpuPickSystem pick;
  pick.setBroadPassSubmitHookForHeadlessTest(submit_hook, &submit_state);

  const Ray ray{glm::vec3(0.0f, 0.0f, -5.0f), glm::vec3(0.0f, 0.0f, 1.0f)};
  const VkBuffer b0_vk =
      reinterpret_cast<VkBuffer>(static_cast<uintptr_t>(b0));

  // Broad pass submitted on slot 0 (b0) with timeline 42; still in flight at 41.
  sink.completed_timeline = 41u;
  pick.submitBroadPassForHeadlessTest(ray, b0_vk, buf.gpuInstanceCount(), &buf);
  expect_eq_u32("bp hook invoked once", submit_state.call_count, 1u);
  expect_true("bp hook received b0 handle", submit_state.last_buffer == b0_vk);
  expect_eq_u32("bp hook received instance count",
                submit_state.last_instance_count, buf.gpuInstanceCount());

  // Mutate an entity while broad pass 42 is in flight -> MUST switch to slot 1
  // (b1) without overwriting or destroying b0.
  scene.setTransform(ids[0], Vec3(0.0f, 3.0f, 0.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  const uint64_t b1 = sink.last_upload_handle;
  expect_true("bp switched to alternate buffer b1", b1 != b0);
  expect_eq_u64("bp slot_switches == 1", buf.uploadStats().slot_switches, 1u);
  expect_eq_u32("bp active slot is 1", buf.uploadStats().active_slot, 1u);
  expect_eq_u64("bp b0 not overwritten while in flight",
                sink.bytes_written_by_handle[b0], b0_bytes_after_init);
  expect_true("bp b0 not destroyed while in flight", !sink.buffers[b0].destroyed);
  expect_true("bp b1 matches CPU", sink.shadowEquals(b1, buf));

  // Submit broad pass on slot 1 (b1) at timeline 50, then a 0-timeline submit
  // which must NOT clear slot 1's recorded timeline.
  const VkBuffer b1_vk =
      reinterpret_cast<VkBuffer>(static_cast<uintptr_t>(b1));
  submit_state.handle = b1;
  submit_state.next_timeline = 50u;
  pick.submitBroadPassForHeadlessTest(ray, b1_vk, buf.gpuInstanceCount(), &buf);
  submit_state.next_timeline = 0u;
  pick.submitBroadPassForHeadlessTest(ray, b1_vk, buf.gpuInstanceCount(), &buf);

  // At completed_timeline == 49, b0 (42) is idle and b1 (50) is still in flight.
  sink.completed_timeline = 49u;
  scene.setTransform(ids[1], Vec3(1.0f, 4.0f, 0.0f), glm::identity<Quat>(),
                     Vec3(1.0f));
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  expect_eq_u32("bp switched back to idle slot 0", buf.uploadStats().active_slot,
                0u);
  expect_eq_u64("bp reused b0", sink.last_upload_handle, b0);
  expect_true("bp no wait needed for idle b0", sink.waited_timelines.empty());
  expect_true("bp b0 matches CPU after reuse", sink.shadowEquals(b0, buf));

  // Clear scene while slot 0 (b0) has broad pass 60 in flight -> deferred
  // retirement until completed_timeline reaches 60.
  submit_state.handle = b0;
  submit_state.next_timeline = 60u;
  pick.submitBroadPassForHeadlessTest(ray, b0_vk, buf.gpuInstanceCount(), &buf);
  sink.completed_timeline = 59u;
  scene.clear();
  buf.syncIncremental(scene, nullptr);
  buf.syncGpuWithSink(sink);
  expect_true("bp in-flight b0 deferred on clear", !sink.buffers[b0].destroyed);
  expect_true("bp retired_buffers >= 1", buf.uploadStats().retired_buffers >= 1u);

  sink.completed_timeline = 60u;
  buf.reclaimRetiredBuffers(sink);
  expect_true("bp b0 destroyed after timeline 60 reached",
              sink.buffers[b0].destroyed);
  expect_eq_u64("bp zero GPU safety violations", sink.violations, 0u);

  buf.shutdownGpuWithSink(sink);
  expect_eq_u64("bp zero leaked buffers after shutdown", sink.live_count, 0u);
}

}  // namespace

int main() {
  using namespace Blunder;
  if (!g_runtime_global_context.m_logger_system) {
    g_runtime_global_context.m_logger_system = eastl::make_shared<LogSystem>();
  }

  testRenderDrawTableSoA();
  testPickIncrementalEquivalence();
  testCoalescingAndBulkFallback();
  testMultiFrameInFlightGpuSafety();
  testScale5000EntitiesOnePercentDirty();
  testSkinnedMeshResolutionAndStaleUpsert();
  testSceneSwitchAndAbaHazard();
  testLogOverflowRoundTripAndBufferLifecycle();
  testStreamedMeshRebindAndNegativeScale();
  testBroadPassRecordsGpuReadTimeline();

  g_runtime_global_context.m_logger_system.reset();

  if (g_failures == 0) {
    std::printf("render_soa_draw_picking_test: all passed\n");
    return 0;
  }
  std::fprintf(stderr, "render_soa_draw_picking_test: %d failure(s)\n",
               g_failures);
  return 1;
}
