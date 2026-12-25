#include "runtime/function/render/vulkan_backend/vulkan_transient_pool.h"

#include <cstdint>
#include <cstdio>
#include <memory>

#include <vulkan/vulkan.h>

#include "runtime/function/render/frame_graph/frame_graph.h"

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

class MockVulkanTransientBackend final
    : public Blunder::vulkan_backend::IVulkanTransientBackend {
 public:
  uint64_t next_handle{1};
  int image_creates{0};
  int image_destroys{0};
  int buffer_creates{0};
  int buffer_destroys{0};
  int fail_image_at{0};
  int fail_buffer_at{0};

  bool createImage(
      const Blunder::FrameGraphResourceDesc& desc, uint32_t fg_usage_mask,
      Blunder::vulkan_backend::VulkanTransientImageAllocation& out) override {
    VkImageCreateInfo info{};
    VkImageViewType view_type = VK_IMAGE_VIEW_TYPE_2D;
    if (!Blunder::vulkan_backend::buildVkImageCreateInfo(desc, fg_usage_mask,
                                                         info, view_type)) {
      return false;
    }
    ++image_creates;
    if (fail_image_at != 0 && image_creates == fail_image_at) {
      return false;
    }
    const uint64_t id = next_handle++;
    out.image = reinterpret_cast<VkImage>(id);
    out.view = reinterpret_cast<VkImageView>(id + 100000u);
    out.allocation = reinterpret_cast<VmaAllocation>(id + 200000u);
    out.format = info.format;
    out.barrier_aspect =
        Blunder::vulkan_backend::toVkImageBarrierAspect(desc.format);
    out.mip_levels = info.mipLevels;
    out.array_layers = info.arrayLayers;
    return true;
  }

  void destroyImage(
      const Blunder::vulkan_backend::VulkanTransientImageAllocation&) override {
    ++image_destroys;
  }

  bool createBuffer(
      const Blunder::FrameGraphResourceDesc& desc, uint32_t fg_usage_mask,
      Blunder::vulkan_backend::VulkanTransientBufferAllocation& out) override {
    VkBufferCreateInfo info{};
    if (!Blunder::vulkan_backend::buildVkBufferCreateInfo(desc, fg_usage_mask,
                                                          info)) {
      return false;
    }
    ++buffer_creates;
    if (fail_buffer_at != 0 && buffer_creates == fail_buffer_at) {
      return false;
    }
    const uint64_t id = next_handle++;
    out.buffer = reinterpret_cast<VkBuffer>(id);
    out.allocation = reinterpret_cast<VmaAllocation>(id + 300000u);
    out.size = desc.size;
    return true;
  }

  void destroyBuffer(
      const Blunder::vulkan_backend::VulkanTransientBufferAllocation&) override {
    ++buffer_destroys;
  }
};

Blunder::FrameGraphResourceDesc makeColorDesc(uint32_t w, uint32_t h) {
  Blunder::FrameGraphResourceDesc d{};
  d.format = Blunder::FrameGraphFormat::R8G8B8A8_UNORM;
  d.width = w;
  d.height = h;
  d.depth = 1;
  d.sample_count = 1;
  d.mip_count = 1;
  d.array_layers = 1;
  return d;
}

struct DummyExtTex final : public Blunder::rhi::IGpuTexture {};

void buildAliasedGraph(Blunder::FrameGraph& g) {
  static DummyExtTex s_chain;
  g.reset();
  Blunder::GraphBuilder b(g);
  const auto desc = makeColorDesc(256, 256);
  const auto ext = b.importExternal(desc, &s_chain, "ext");
  const auto t0 =
      b.createTransient(Blunder::FrameGraphResourceShape::Texture, desc, "t0");
  const auto t1 =
      b.createTransient(Blunder::FrameGraphResourceShape::Texture, desc, "t1");
  const auto p0 = b.addPass("p0");
  b.write(p0, t0, Blunder::FrameGraphUsage::ColorAttachment);
  const auto p1 = b.addPass("p1");
  b.read(p1, t0, Blunder::FrameGraphUsage::Sampled);
  b.write(p1, ext, Blunder::FrameGraphUsage::ColorAttachment);
  const auto p2 = b.addPass("p2");
  b.read(p2, ext, Blunder::FrameGraphUsage::Sampled);
  b.write(p2, t1, Blunder::FrameGraphUsage::TransferDst);
  const auto p3 = b.addPass("p3");
  b.read(p3, t1, Blunder::FrameGraphUsage::Sampled);
  b.markSink(p3);
}

void buildTwoSlotGraph(Blunder::FrameGraph& g) {
  g.reset();
  Blunder::GraphBuilder b(g);
  const auto desc = makeColorDesc(128, 128);
  const auto a =
      b.createTransient(Blunder::FrameGraphResourceShape::Texture, desc, "a");
  const auto b_tex =
      b.createTransient(Blunder::FrameGraphResourceShape::Texture, desc, "b");
  const auto p0 = b.addPass("p0");
  b.write(p0, a, Blunder::FrameGraphUsage::ColorAttachment);
  b.write(p0, b_tex, Blunder::FrameGraphUsage::ColorAttachment);
  const auto p1 = b.addPass("p1");
  b.read(p1, a, Blunder::FrameGraphUsage::Sampled);
  b.read(p1, b_tex, Blunder::FrameGraphUsage::Sampled);
  b.markSink(p1);
}

}  // namespace

int main() {
  using namespace Blunder;
  using namespace Blunder::vulkan_backend;

  // 1. Format mapping table (all 12 entries).
  expect_true("toVkFormat Undefined",
              toVkFormat(FrameGraphFormat::Undefined) == VK_FORMAT_UNDEFINED);
  expect_true("toVkFormat R8G8B8A8_UNORM",
              toVkFormat(FrameGraphFormat::R8G8B8A8_UNORM) ==
                  VK_FORMAT_R8G8B8A8_UNORM);
  expect_true("toVkFormat D32_SFLOAT",
              toVkFormat(FrameGraphFormat::D32_SFLOAT) == VK_FORMAT_D32_SFLOAT);
  expect_true("toVkFormat R8_UNORM",
              toVkFormat(FrameGraphFormat::R8_UNORM) == VK_FORMAT_R8_UNORM);
  expect_true("toVkFormat R8_UINT",
              toVkFormat(FrameGraphFormat::R8_UINT) == VK_FORMAT_R8_UINT);
  expect_true("toVkFormat R16_SFLOAT",
              toVkFormat(FrameGraphFormat::R16_SFLOAT) == VK_FORMAT_R16_SFLOAT);
  expect_true("toVkFormat R32_SFLOAT",
              toVkFormat(FrameGraphFormat::R32_SFLOAT) == VK_FORMAT_R32_SFLOAT);
  expect_true("toVkFormat R32_UINT",
              toVkFormat(FrameGraphFormat::R32_UINT) == VK_FORMAT_R32_UINT);
  expect_true("toVkFormat R8G8B8A8_SRGB",
              toVkFormat(FrameGraphFormat::R8G8B8A8_SRGB) ==
                  VK_FORMAT_R8G8B8A8_SRGB);
  expect_true("toVkFormat R16G16B16A16_SFLOAT",
              toVkFormat(FrameGraphFormat::R16G16B16A16_SFLOAT) ==
                  VK_FORMAT_R16G16B16A16_SFLOAT);
  expect_true("toVkFormat D24_UNORM_S8_UINT",
              toVkFormat(FrameGraphFormat::D24_UNORM_S8_UINT) ==
                  VK_FORMAT_D24_UNORM_S8_UINT);
  expect_true("toVkFormat R16_UINT",
              toVkFormat(FrameGraphFormat::R16_UINT) == VK_FORMAT_R16_UINT);

  // 2. Depth aspects & sample count validation.
  expect_true("D24S8 barrier aspect has depth+stencil",
              toVkImageBarrierAspect(FrameGraphFormat::D24_UNORM_S8_UINT) ==
                  (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT));
  expect_true("D24S8 view aspect depth only",
              toVkImageViewAspect(FrameGraphFormat::D24_UNORM_S8_UINT) ==
                  VK_IMAGE_ASPECT_DEPTH_BIT);
  expect_true("Invalid sample count rejected",
              toVkSampleCount(3) == static_cast<VkSampleCountFlagBits>(0));

  // 3. Usage mappings & 2D/3D/2D_ARRAY create info.
  {
    const uint32_t color_mask =
        (1u << static_cast<uint32_t>(FrameGraphUsage::ColorAttachment)) |
        (1u << static_cast<uint32_t>(FrameGraphUsage::Sampled)) |
        (1u << static_cast<uint32_t>(FrameGraphUsage::TransferDst));
    const VkImageUsageFlags usage =
        toVkImageUsage(color_mask, FrameGraphFormat::R8G8B8A8_UNORM);
    expect_true("Color usage bits",
                (usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0 &&
                    (usage & VK_IMAGE_USAGE_SAMPLED_BIT) != 0 &&
                    (usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0);

    const uint32_t buf_mask =
        (1u << static_cast<uint32_t>(FrameGraphUsage::Storage)) |
        (1u << static_cast<uint32_t>(FrameGraphUsage::IndirectArgs));
    const VkBufferUsageFlags b_usage = toVkBufferUsage(buf_mask);
    expect_true("Buffer usage bits",
                (b_usage & VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) != 0 &&
                    (b_usage & VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT) != 0);

    VkImageCreateInfo info{};
    VkImageViewType view_type = VK_IMAGE_VIEW_TYPE_2D;
    FrameGraphResourceDesc d3d = makeColorDesc(16, 16);
    d3d.depth = 8;
    expect_true("3D create info",
                buildVkImageCreateInfo(d3d, color_mask, info, view_type) &&
                    info.imageType == VK_IMAGE_TYPE_3D &&
                    view_type == VK_IMAGE_VIEW_TYPE_3D);

    FrameGraphResourceDesc darr = makeColorDesc(16, 16);
    darr.array_layers = 4;
    expect_true("2D array create info",
                buildVkImageCreateInfo(darr, color_mask, info, view_type) &&
                    info.imageType == VK_IMAGE_TYPE_2D &&
                    view_type == VK_IMAGE_VIEW_TYPE_2D_ARRAY);

    FrameGraphResourceDesc bad = makeColorDesc(16, 16);
    bad.format = FrameGraphFormat::Undefined;
    expect_true("Undefined image desc rejected",
                !buildVkImageCreateInfo(bad, color_mask, info, view_type));
  }

  // 4. Same-frame aliasing, FIF isolation, cross-frame reuse.
  {
    auto mock_ptr = std::make_unique<MockVulkanTransientBackend>();
    MockVulkanTransientBackend* mock = mock_ptr.get();
    VulkanTransientPool pool;
    pool.initializeWithBackend(std::move(mock_ptr), 2u, 4u);

    FrameGraph g0;
    FrameGraph g1;
    buildAliasedGraph(g0);
    buildAliasedGraph(g1);
    expect_true("g0 compile", g0.compile().ok);
    expect_true("g1 compile", g1.compile().ok);
    expect_true("g0 alloc slot 0", pool.allocateGraph(g0, 0).ok);
    expect_true("g0 plan", g0.planBarriers().ok);
    expect_true("aliased graph creates 1 image", mock->image_creates == 1);

    bool has_aliasing = false;
    for (const FrameGraphBarrier& bar : g0.barriers()) {
      if (bar.aliasing) {
        has_aliasing = true;
      }
    }
    expect_true("aliased graph emits aliasing barrier", has_aliasing);

    expect_true("g1 alloc slot 1", pool.allocateGraph(g1, 1).ok);
    expect_true("FIF isolation creates distinct image",
                mock->image_creates == 2);
    auto* tex0 = static_cast<IVulkanGpuTexture*>(
        g0.resolvedTexture(FrameGraphHandle{1}));
    auto* tex1 = static_cast<IVulkanGpuTexture*>(
        g1.resolvedTexture(FrameGraphHandle{1}));
    expect_true("slot 0 and slot 1 images differ",
                tex0 != nullptr && tex1 != nullptr &&
                    tex0->vkImage() != tex1->vkImage());
    expect_true("allocation IDs are nonzero and unique",
                tex0 != nullptr && tex1 != nullptr &&
                    tex0->allocationId() != 0u &&
                    tex1->allocationId() != 0u &&
                    tex0->allocationId() != tex1->allocationId());

    pool.notifySubmitted(10);
    pool.beginFrame(0, 9);
    expect_true("slot 0 beginFrame does not affect slot 1",
                pool.stats().total_active_slots == 1);
    buildAliasedGraph(g0);
    expect_true("g0 recompile", g0.compile().ok);
    expect_true("g0 realloc slot 0", pool.allocateGraph(g0, 0).ok);
    expect_true("cross-frame reuse hits cache",
                mock->image_creates == 2 && pool.stats().total_cache_hits == 1);

    // Deferred retirement on resize(false).
    pool.onResize(false);
    expect_true("onResize increments generation", pool.poolGeneration() == 1);
    expect_true("onResize(false) defers destroy",
                mock->image_destroys == 0 &&
                    pool.stats().pending_retired_images == 2);
    pool.flushRetired(false);
    expect_true("flushRetired(false) respects last completed watermark (9 < 10)",
                mock->image_destroys == 0 &&
                    pool.stats().pending_retired_images == 2);
    pool.collectGarbage(9);
    expect_true("collectGarbage below watermark keeps retired",
                mock->image_destroys == 0);
    pool.collectGarbage(10);
    expect_true("collectGarbage at watermark destroys retired",
                mock->image_destroys == 2 &&
                    pool.stats().pending_retired_images == 0);

    // Immediate cleanup on onResize(true) and shutdown.
    buildAliasedGraph(g0);
    expect_true("g0 compile 2", g0.compile().ok);
    expect_true("g0 alloc 2", pool.allocateGraph(g0, 0).ok);
    pool.onResize(true);
    expect_true("onResize(true) destroys immediately",
                mock->image_destroys == 3 &&
                    pool.stats().pending_retired_images == 0);
    pool.shutdown();
  }

  // 5. Allocation failure rollback.
  {
    auto mock_ptr = std::make_unique<MockVulkanTransientBackend>();
    MockVulkanTransientBackend* mock = mock_ptr.get();
    mock->fail_image_at = 2;
    VulkanTransientPool pool;
    pool.initializeWithBackend(std::move(mock_ptr), 2u, 4u);

    FrameGraph g;
    buildTwoSlotGraph(g);
    expect_true("rollback graph compile", g.compile().ok);
    const FrameGraphAllocateResult res = pool.allocateGraph(g, 0);
    expect_true("alloc failure returns AllocFailed",
                !res.ok && res.reason == FrameGraphAllocateReason::AllocFailed);
    expect_true("rollback releases all borrowed slots",
                pool.stats().total_active_slots == 0);
    pool.shutdown();
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("vulkan_transient_pool_test OK\n");
  return 0;
}
