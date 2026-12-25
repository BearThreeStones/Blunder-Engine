#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"

#include <cstdio>

#include <vulkan/vulkan.h>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

Blunder::FrameGraphBarrier makeBarrier(Blunder::FrameGraphUsage from_usage,
                                       Blunder::FrameGraphAccessKind from_access,
                                       bool from_undefined,
                                       Blunder::FrameGraphUsage to_usage,
                                       Blunder::FrameGraphAccessKind to_access) {
  Blunder::FrameGraphBarrier barrier{};
  barrier.from.undefined = from_undefined;
  barrier.from.usage = from_usage;
  barrier.from.access = from_access;
  barrier.to.undefined = false;
  barrier.to.usage = to_usage;
  barrier.to.access = to_access;
  return barrier;
}

}  // namespace

int main() {
  using Blunder::FrameGraphAccessKind;
  using Blunder::FrameGraphResourceShape;
  using Blunder::FrameGraphUsage;
  using Blunder::vulkan_backend::mapFrameGraphBarrier;

  const Blunder::FrameGraphBarrier color = makeBarrier(
      FrameGraphUsage::Sampled, FrameGraphAccessKind::Read, true,
      FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write);
  const auto color_mapped =
      mapFrameGraphBarrier(color, FrameGraphResourceShape::Texture);
  expect_true("Undefined from is UNDEFINED / TOP_OF_PIPE",
              color_mapped.old_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                  color_mapped.src_access == 0 &&
                  color_mapped.src_stage == VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT);
  expect_true("ColorAttachment Write is COLOR_ATTACHMENT_OPTIMAL",
              color_mapped.new_layout ==
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL &&
                  (color_mapped.dst_access &
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) != 0 &&
                  (color_mapped.dst_stage &
                   VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT) != 0 &&
                  !color_mapped.is_buffer);

  const Blunder::FrameGraphBarrier depth = makeBarrier(
      FrameGraphUsage::DepthAttachment, FrameGraphAccessKind::Write, false,
      FrameGraphUsage::DepthAttachment, FrameGraphAccessKind::Write);
  const auto depth_mapped =
      mapFrameGraphBarrier(depth, FrameGraphResourceShape::Texture);
  expect_true("DepthAttachment Write is DEPTH_STENCIL_ATTACHMENT_OPTIMAL",
              depth_mapped.new_layout ==
                      VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL &&
                  (depth_mapped.dst_access &
                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT) != 0 &&
                  !depth_mapped.is_buffer);

  const Blunder::FrameGraphBarrier sampled = makeBarrier(
      FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write, false,
      FrameGraphUsage::Sampled, FrameGraphAccessKind::Read);
  const auto sampled_mapped =
      mapFrameGraphBarrier(sampled, FrameGraphResourceShape::Texture);
  expect_true("Sampled Read is SHADER_READ_ONLY_OPTIMAL",
              sampled_mapped.new_layout ==
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
                  (sampled_mapped.dst_access & VK_ACCESS_SHADER_READ_BIT) !=
                      0 &&
                  !sampled_mapped.is_buffer);

  const Blunder::FrameGraphBarrier storage = makeBarrier(
      FrameGraphUsage::Storage, FrameGraphAccessKind::Write, false,
      FrameGraphUsage::Storage, FrameGraphAccessKind::Read);
  const auto storage_mapped =
      mapFrameGraphBarrier(storage, FrameGraphResourceShape::Buffer);
  expect_true("Buffer Storage is buffer barrier with shader access",
              storage_mapped.is_buffer &&
                  storage_mapped.old_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                  storage_mapped.new_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                  (storage_mapped.src_access & VK_ACCESS_SHADER_WRITE_BIT) !=
                      0 &&
                  (storage_mapped.dst_access & VK_ACCESS_SHADER_READ_BIT) != 0);

  const Blunder::FrameGraphBarrier xfer = makeBarrier(
      FrameGraphUsage::TransferDst, FrameGraphAccessKind::Write, false,
      FrameGraphUsage::TransferSrc, FrameGraphAccessKind::Read);
  const auto xfer_mapped =
      mapFrameGraphBarrier(xfer, FrameGraphResourceShape::Texture);
  expect_true("TransferDst -> TransferSrc mapping",
              !xfer_mapped.is_buffer &&
                  xfer_mapped.old_layout ==
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
                  xfer_mapped.src_access == VK_ACCESS_TRANSFER_WRITE_BIT &&
                  xfer_mapped.src_stage == VK_PIPELINE_STAGE_TRANSFER_BIT &&
                  xfer_mapped.new_layout ==
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
                  xfer_mapped.dst_access == VK_ACCESS_TRANSFER_READ_BIT &&
                  xfer_mapped.dst_stage == VK_PIPELINE_STAGE_TRANSFER_BIT);

  const Blunder::FrameGraphBarrier indirect = makeBarrier(
      FrameGraphUsage::Storage, FrameGraphAccessKind::Write, false,
      FrameGraphUsage::IndirectArgs, FrameGraphAccessKind::Read);
  const auto indirect_mapped =
      mapFrameGraphBarrier(indirect, FrameGraphResourceShape::Buffer);
  expect_true("IndirectArgs buffer mapping",
              indirect_mapped.is_buffer &&
                  indirect_mapped.dst_access ==
                      VK_ACCESS_INDIRECT_COMMAND_READ_BIT &&
                  indirect_mapped.dst_stage ==
                      VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);

  const Blunder::FrameGraphBarrier vrs = makeBarrier(
      FrameGraphUsage::Storage, FrameGraphAccessKind::Write, false,
      FrameGraphUsage::ShadingRate, FrameGraphAccessKind::Read);
  const auto vrs_mapped =
      mapFrameGraphBarrier(vrs, FrameGraphResourceShape::Texture);
  expect_true(
      "ShadingRate texture mapping",
      !vrs_mapped.is_buffer &&
          vrs_mapped.new_layout ==
              VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR &&
          vrs_mapped.dst_access ==
              VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR &&
          vrs_mapped.dst_stage ==
              VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR);

  Blunder::FrameGraphBarrier alias_write = makeBarrier(
      FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write, true,
      FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write);
  alias_write.aliasing = true;
  const auto alias_write_mapped =
      mapFrameGraphBarrier(alias_write, FrameGraphResourceShape::Texture);
  expect_true("Aliasing write keeps src stage/access with UNDEFINED layout",
              alias_write_mapped.old_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                  alias_write_mapped.src_stage ==
                      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT &&
                  alias_write_mapped.src_access ==
                      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);

  Blunder::FrameGraphBarrier alias_read = makeBarrier(
      FrameGraphUsage::Sampled, FrameGraphAccessKind::Read, true,
      FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write);
  alias_read.aliasing = true;
  const auto alias_read_mapped =
      mapFrameGraphBarrier(alias_read, FrameGraphResourceShape::Texture);
  expect_true("Aliasing read keeps src stage and zeros src access (WAR)",
              alias_read_mapped.old_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                  alias_read_mapped.src_stage ==
                      (VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT) &&
                  alias_read_mapped.src_access == 0);

  // Buffer aliasing (WAW and WAR).
  Blunder::FrameGraphBarrier buf_alias_write = makeBarrier(
      FrameGraphUsage::Storage, FrameGraphAccessKind::Write, true,
      FrameGraphUsage::Storage, FrameGraphAccessKind::Write);
  buf_alias_write.aliasing = true;
  const auto buf_alias_write_mapped =
      mapFrameGraphBarrier(buf_alias_write, FrameGraphResourceShape::Buffer);
  expect_true("Buffer aliasing write keeps shader write access",
              buf_alias_write_mapped.is_buffer &&
                  buf_alias_write_mapped.old_layout ==
                      VK_IMAGE_LAYOUT_UNDEFINED &&
                  buf_alias_write_mapped.new_layout ==
                      VK_IMAGE_LAYOUT_UNDEFINED &&
                  buf_alias_write_mapped.src_access ==
                      VK_ACCESS_SHADER_WRITE_BIT &&
                  buf_alias_write_mapped.src_stage ==
                      (VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT));

  Blunder::FrameGraphBarrier buf_alias_read = makeBarrier(
      FrameGraphUsage::IndirectArgs, FrameGraphAccessKind::Read, true,
      FrameGraphUsage::Storage, FrameGraphAccessKind::Write);
  buf_alias_read.aliasing = true;
  const auto buf_alias_read_mapped =
      mapFrameGraphBarrier(buf_alias_read, FrameGraphResourceShape::Buffer);
  expect_true("Buffer aliasing read zeros src access and keeps stage",
              buf_alias_read_mapped.is_buffer &&
                  buf_alias_read_mapped.src_access == 0 &&
                  buf_alias_read_mapped.src_stage ==
                      VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT);

  // Aliasing write-bit filtering with mismatched AccessKind vs Usage.
  Blunder::FrameGraphBarrier alias_read_tdst = makeBarrier(
      FrameGraphUsage::TransferDst, FrameGraphAccessKind::Read, true,
      FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write);
  alias_read_tdst.aliasing = true;
  const auto alias_read_tdst_mapped =
      mapFrameGraphBarrier(alias_read_tdst, FrameGraphResourceShape::Texture);
  expect_true("Aliasing Read(TransferDst) preserves TRANSFER_WRITE",
              alias_read_tdst_mapped.src_access ==
                  VK_ACCESS_TRANSFER_WRITE_BIT);

  Blunder::FrameGraphBarrier alias_write_tsrc = makeBarrier(
      FrameGraphUsage::TransferSrc, FrameGraphAccessKind::Write, true,
      FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write);
  alias_write_tsrc.aliasing = true;
  const auto alias_write_tsrc_mapped =
      mapFrameGraphBarrier(alias_write_tsrc, FrameGraphResourceShape::Texture);
  expect_true("Aliasing Write(TransferSrc) clears read-only src access",
              alias_write_tsrc_mapped.src_access == 0);

  // DepthAttachment Read mapping.
  const Blunder::FrameGraphBarrier depth_read = makeBarrier(
      FrameGraphUsage::DepthAttachment, FrameGraphAccessKind::Write, false,
      FrameGraphUsage::DepthAttachment, FrameGraphAccessKind::Read);
  const auto depth_read_mapped =
      mapFrameGraphBarrier(depth_read, FrameGraphResourceShape::Texture);
  expect_true("DepthAttachment Read is READ_ONLY_OPTIMAL with fragment stage",
              !depth_read_mapped.is_buffer &&
                  depth_read_mapped.new_layout ==
                      VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL &&
                  depth_read_mapped.dst_access ==
                      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT &&
                  depth_read_mapped.dst_stage ==
                      (VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                       VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT));

  // Sampled Write mapping.
  const Blunder::FrameGraphBarrier sampled_write = makeBarrier(
      FrameGraphUsage::Sampled, FrameGraphAccessKind::Read, false,
      FrameGraphUsage::Sampled, FrameGraphAccessKind::Write);
  const auto sampled_write_mapped =
      mapFrameGraphBarrier(sampled_write, FrameGraphResourceShape::Texture);
  expect_true("Sampled Write is GENERAL with SHADER_WRITE",
              !sampled_write_mapped.is_buffer &&
                  sampled_write_mapped.new_layout == VK_IMAGE_LAYOUT_GENERAL &&
                  sampled_write_mapped.dst_access ==
                      VK_ACCESS_SHADER_WRITE_BIT &&
                  sampled_write_mapped.dst_stage ==
                      (VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT));

  // End-to-end graph -> mapFrameGraphBarrier: buffer write(Storage) +
  // read(IndirectArgs) in predecessor terminal pass.
  {
    Blunder::FrameGraph g;
    Blunder::GraphBuilder b(g);
    const Blunder::FrameGraphHandle bufA = b.createTransientBuffer(
        Blunder::FrameGraphBufferDesc{256, 16, 0}, "bufA");
    const Blunder::FrameGraphHandle bufB = b.createTransientBuffer(
        Blunder::FrameGraphBufferDesc{256, 16, 0}, "bufB");
    const Blunder::FrameGraphPassHandle p0 = b.addPass("write_then_indirect");
    b.write(p0, bufA, FrameGraphUsage::Storage);
    b.read(p0, bufA, FrameGraphUsage::IndirectArgs);
    b.markSink(p0);
    const Blunder::FrameGraphPassHandle p1 = b.addPass("reuse_slot");
    b.write(p1, bufB, FrameGraphUsage::Storage);
    b.markSink(p1);
    expect_true("E2E buf alias compile", g.compile().ok);
    expect_true("E2E buf alias plan", g.planBarriers().ok);
    bool found = false;
    for (const Blunder::FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == bufB.index && bar.aliasing) {
        found = true;
        const auto m =
            mapFrameGraphBarrier(bar, FrameGraphResourceShape::Buffer);
        expect_true(
            "E2E buf alias keeps trailing DRAW_INDIRECT stage and write-only "
            "src_access",
            m.is_buffer && m.old_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                m.new_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                m.src_stage == (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT) &&
                m.src_access == VK_ACCESS_SHADER_WRITE_BIT);
      }
    }
    expect_true("E2E buf alias barrier found", found);
  }

  // End-to-end graph -> mapFrameGraphBarrier: texture write(ColorAttachment) +
  // read(Sampled) in predecessor terminal pass.
  {
    Blunder::FrameGraph g;
    Blunder::GraphBuilder b(g);
    Blunder::FrameGraphResourceDesc desc{};
    desc.width = 64;
    desc.height = 64;
    desc.sample_count = 1;
    desc.mip_count = 1;
    desc.format = Blunder::FrameGraphFormat::R8G8B8A8_UNORM;
    const Blunder::FrameGraphHandle texA =
        b.createTransient(FrameGraphResourceShape::Texture, desc, "texA");
    const Blunder::FrameGraphHandle texB =
        b.createTransient(FrameGraphResourceShape::Texture, desc, "texB");
    const Blunder::FrameGraphPassHandle p0 = b.addPass("color_then_sampled");
    b.write(p0, texA, FrameGraphUsage::ColorAttachment);
    b.read(p0, texA, FrameGraphUsage::Sampled);
    b.markSink(p0);
    const Blunder::FrameGraphPassHandle p1 = b.addPass("reuse_tex_slot");
    b.write(p1, texB, FrameGraphUsage::ColorAttachment);
    b.markSink(p1);
    expect_true("E2E tex alias compile", g.compile().ok);
    expect_true("E2E tex alias plan", g.planBarriers().ok);
    bool found = false;
    for (const Blunder::FrameGraphBarrier& bar : g.barriers()) {
      if (bar.resource.index == texB.index && bar.aliasing) {
        found = true;
        const auto m =
            mapFrameGraphBarrier(bar, FrameGraphResourceShape::Texture);
        expect_true(
            "E2E tex alias keeps trailing sampled stages and write-only "
            "src_access",
            !m.is_buffer && m.old_layout == VK_IMAGE_LAYOUT_UNDEFINED &&
                m.src_stage ==
                    (VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT) &&
                m.src_access == VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
      }
    }
    expect_true("E2E tex alias barrier found", found);
  }

  // Manual aliasing_src_stages / aliasing_src_access with read-bit filtering.
  {
    Blunder::FrameGraphBarrier manual = makeBarrier(
        FrameGraphUsage::Storage, FrameGraphAccessKind::Write, true,
        FrameGraphUsage::Storage, FrameGraphAccessKind::Write);
    manual.aliasing = true;
    manual.aliasing_src_stages = Blunder::FrameGraphStage::k_draw_indirect;
    manual.aliasing_src_access =
        Blunder::FrameGraphAccess::k_indirect_command_read;
    const auto m =
        mapFrameGraphBarrier(manual, FrameGraphResourceShape::Buffer);
    expect_true("Manual aliasing_src_stages/access merges stage and masks "
                "read access bit",
                m.is_buffer &&
                    m.src_stage == (VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                    VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT) &&
                    m.src_access == VK_ACCESS_SHADER_WRITE_BIT);
  }

  // Slice 2: 3-arg depth mapping & buildVulkanBarrierCommand checks.
  {
    using Blunder::FrameGraphFormat;
    using Blunder::vulkan_backend::buildVulkanBarrierCommand;
    using Blunder::vulkan_backend::mapFrameGraphBarrier;

    const Blunder::FrameGraphBarrier depth_to_sample = makeBarrier(
        FrameGraphUsage::DepthAttachment, FrameGraphAccessKind::Write, false,
        FrameGraphUsage::Sampled, FrameGraphAccessKind::Read);
    const auto dm = mapFrameGraphBarrier(depth_to_sample,
                                         FrameGraphResourceShape::Texture,
                                         FrameGraphFormat::D32_SFLOAT);
    expect_true("3-arg D32_SFLOAT DepthWrite -> SampledRead layout",
                dm.old_layout ==
                        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL &&
                    dm.new_layout ==
                        VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

    const Blunder::FrameGraphBarrier load_color = makeBarrier(
        FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write, false,
        FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write);
    const auto load_cmd = buildVulkanBarrierCommand(
        load_color, FrameGraphResourceShape::Texture,
        FrameGraphFormat::R8G8B8A8_UNORM, reinterpret_cast<VkImage>(0x1),
        VK_IMAGE_ASPECT_COLOR_BIT, 4u, 6u, VK_NULL_HANDLE);
    expect_true(
        "LOAD/blend ColorAttachment Write adds READ_BIT and keeps mip/layers",
        load_cmd.should_emit && !load_cmd.is_buffer &&
            (load_cmd.image_barrier.dstAccessMask &
             (VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
              VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT)) ==
                (VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                 VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) &&
            load_cmd.image_barrier.subresourceRange.levelCount == 4u &&
            load_cmd.image_barrier.subresourceRange.layerCount == 6u);

    const Blunder::FrameGraphBarrier first_color = makeBarrier(
        FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write, true,
        FrameGraphUsage::ColorAttachment, FrameGraphAccessKind::Write);
    const auto first_cmd = buildVulkanBarrierCommand(
        first_color, FrameGraphResourceShape::Texture,
        FrameGraphFormat::R8G8B8A8_UNORM, reinterpret_cast<VkImage>(0x1),
        VK_IMAGE_ASPECT_COLOR_BIT, 1u, 1u, VK_NULL_HANDLE);
    expect_true(
        "First write from UNDEFINED does not add COLOR_ATTACHMENT_READ_BIT",
        first_cmd.should_emit &&
            (first_cmd.image_barrier.dstAccessMask &
             VK_ACCESS_COLOR_ATTACHMENT_READ_BIT) == 0u &&
            (first_cmd.image_barrier.dstAccessMask &
             VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT) != 0u);

    const Blunder::FrameGraphBarrier depth_rr = makeBarrier(
        FrameGraphUsage::Sampled, FrameGraphAccessKind::Read, false,
        FrameGraphUsage::DepthAttachment, FrameGraphAccessKind::Read);
    const auto rr_cmd = buildVulkanBarrierCommand(
        depth_rr, FrameGraphResourceShape::Texture,
        FrameGraphFormat::D32_SFLOAT, reinterpret_cast<VkImage>(0x2),
        VK_IMAGE_ASPECT_DEPTH_BIT, 1u, 1u, VK_NULL_HANDLE);
    expect_true(
        "Depth Read(Sampled) -> Read(DepthAttachment) emits execution-chain visibility barrier",
        rr_cmd.should_emit && !rr_cmd.is_buffer &&
            rr_cmd.image_barrier.oldLayout ==
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL &&
            rr_cmd.image_barrier.newLayout ==
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL &&
            rr_cmd.image_barrier.srcAccessMask == 0u &&
            (rr_cmd.image_barrier.dstAccessMask &
             VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT) != 0u &&
            (rr_cmd.dst_stage &
             (VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT)) != 0u);

    const Blunder::FrameGraphBarrier depth_rr_same = makeBarrier(
        FrameGraphUsage::Sampled, FrameGraphAccessKind::Read, false,
        FrameGraphUsage::Sampled, FrameGraphAccessKind::Read);
    const auto rr_same_cmd = buildVulkanBarrierCommand(
        depth_rr_same, FrameGraphResourceShape::Texture,
        FrameGraphFormat::D32_SFLOAT, reinterpret_cast<VkImage>(0x2),
        VK_IMAGE_ASPECT_DEPTH_BIT, 1u, 1u, VK_NULL_HANDLE);
    expect_true("Depth Read(Sampled) -> Read(Sampled) same usage skipped",
                !rr_same_cmd.should_emit);

    const Blunder::FrameGraphBarrier buf_rr_diff = makeBarrier(
        FrameGraphUsage::Storage, FrameGraphAccessKind::Read, false,
        FrameGraphUsage::IndirectArgs, FrameGraphAccessKind::Read);
    const auto buf_rr_cmd = buildVulkanBarrierCommand(
        buf_rr_diff, FrameGraphResourceShape::Buffer,
        FrameGraphFormat::Undefined, VK_NULL_HANDLE, 0u, 1u, 1u,
        reinterpret_cast<VkBuffer>(0x3));
    expect_true(
        "Buffer Read(Storage) -> Read(IndirectArgs) emits visibility barrier",
        buf_rr_cmd.should_emit && buf_rr_cmd.is_buffer &&
            buf_rr_cmd.buffer_barrier.srcAccessMask == 0u &&
            (buf_rr_cmd.buffer_barrier.dstAccessMask &
             VK_ACCESS_INDIRECT_COMMAND_READ_BIT) != 0u);

    const Blunder::FrameGraphBarrier buf_rr_same = makeBarrier(
        FrameGraphUsage::IndirectArgs, FrameGraphAccessKind::Read, false,
        FrameGraphUsage::IndirectArgs, FrameGraphAccessKind::Read);
    const auto buf_rr_same_cmd = buildVulkanBarrierCommand(
        buf_rr_same, FrameGraphResourceShape::Buffer,
        FrameGraphFormat::Undefined, VK_NULL_HANDLE, 0u, 1u, 1u,
        reinterpret_cast<VkBuffer>(0x3));
    expect_true("Buffer Read(IndirectArgs) -> Read(IndirectArgs) skipped",
                !buf_rr_same_cmd.should_emit);
  }

  // Slice 3: QFOT Release/Acquire barrier command & Compute stage sanitization.
  {
    using Blunder::FrameGraphFormat;
    using Blunder::FrameGraphQfotKind;
    using Blunder::FrameGraphQueueKind;
    using Blunder::vulkan_backend::buildVulkanBarrierCommand;

    Blunder::FrameGraphBarrier rel = makeBarrier(
        FrameGraphUsage::Storage, FrameGraphAccessKind::Write, false,
        FrameGraphUsage::ShadingRate, FrameGraphAccessKind::Read);
    rel.qfot = FrameGraphQfotKind::Release;
    rel.src_queue = FrameGraphQueueKind::AsyncCompute;
    rel.dst_queue = FrameGraphQueueKind::Graphics;

    const auto rel_cmd = buildVulkanBarrierCommand(
        rel, FrameGraphResourceShape::Texture, FrameGraphFormat::R8_UINT,
        reinterpret_cast<VkImage>(0x10), VK_IMAGE_ASPECT_COLOR_BIT, 1u, 1u,
        VK_NULL_HANDLE, /*graphics_queue_family=*/0u,
        /*compute_queue_family=*/2u);
    expect_true("QFOT Release sets queue families, BOTTOM_OF_PIPE, dstAccess=0",
                rel_cmd.should_emit &&
                    rel_cmd.image_barrier.srcQueueFamilyIndex == 2u &&
                    rel_cmd.image_barrier.dstQueueFamilyIndex == 0u &&
                    rel_cmd.dst_stage == VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT &&
                    rel_cmd.image_barrier.dstAccessMask == 0u &&
                    (rel_cmd.src_stage &
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT) == 0u);

    Blunder::FrameGraphBarrier acq = rel;
    acq.qfot = FrameGraphQfotKind::Acquire;
    const auto acq_cmd = buildVulkanBarrierCommand(
        acq, FrameGraphResourceShape::Texture, FrameGraphFormat::R8_UINT,
        reinterpret_cast<VkImage>(0x10), VK_IMAGE_ASPECT_COLOR_BIT, 1u, 1u,
        VK_NULL_HANDLE, /*graphics_queue_family=*/0u,
        /*compute_queue_family=*/2u);
    expect_true("QFOT Acquire sets matching layouts, srcStage==dstStage, srcAccess=0",
                acq_cmd.should_emit &&
                    acq_cmd.image_barrier.srcQueueFamilyIndex == 2u &&
                    acq_cmd.image_barrier.dstQueueFamilyIndex == 0u &&
                    acq_cmd.src_stage == acq_cmd.dst_stage &&
                    acq_cmd.image_barrier.srcAccessMask == 0u &&
                    acq_cmd.image_barrier.oldLayout ==
                        rel_cmd.image_barrier.oldLayout &&
                    acq_cmd.image_barrier.newLayout ==
                        rel_cmd.image_barrier.newLayout);

    // Fallback (equal queue families) suppresses Release and emits Acquire as a
    // single intra-queue barrier using VK_QUEUE_FAMILY_IGNORED (P1-4).
    const auto fb_rel_cmd = buildVulkanBarrierCommand(
        rel, FrameGraphResourceShape::Texture, FrameGraphFormat::R8_UINT,
        reinterpret_cast<VkImage>(0x10), VK_IMAGE_ASPECT_COLOR_BIT, 1u, 1u,
        VK_NULL_HANDLE, 0u, 0u);
    expect_true("Fallback suppresses QFOT Release half",
                !fb_rel_cmd.should_emit);
    const auto fb_acq_cmd = buildVulkanBarrierCommand(
        acq, FrameGraphResourceShape::Texture, FrameGraphFormat::R8_UINT,
        reinterpret_cast<VkImage>(0x10), VK_IMAGE_ASPECT_COLOR_BIT, 1u, 1u,
        VK_NULL_HANDLE, 0u, 0u);
    expect_true("Fallback emits Acquire with VK_QUEUE_FAMILY_IGNORED and restored srcAccess",
                fb_acq_cmd.should_emit &&
                    fb_acq_cmd.image_barrier.srcQueueFamilyIndex ==
                        VK_QUEUE_FAMILY_IGNORED &&
                    fb_acq_cmd.image_barrier.dstQueueFamilyIndex ==
                        VK_QUEUE_FAMILY_IGNORED &&
                    fb_acq_cmd.image_barrier.srcAccessMask ==
                        VK_ACCESS_SHADER_WRITE_BIT);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("vulkan_frame_graph_recorder_test OK\n");
  return 0;
}
