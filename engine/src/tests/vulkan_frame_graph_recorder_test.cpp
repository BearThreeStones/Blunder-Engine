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

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("vulkan_frame_graph_recorder_test OK\n");
  return 0;
}
