#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include <vulkan/vulkan.h>

#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/frame_graph/frame_graph_node_registry.h"
#include "runtime/function/render/frame_graph/render_graph_compiler.h"
#include "runtime/function/render/frame_graph/render_graph_hot_reload.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan_backend/vulkan_custom_pass_runtime.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_executor.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"
#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_buffer.h"
#include "runtime/function/render/vulkan_backend/vulkan_imported_gpu_texture.h"
#include "runtime/function/render/vulkan_backend/vulkan_transient_pool.h"

namespace {

int g_failures = 0;

VKAPI_ATTR VkBool32 VKAPI_CALL testDebugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
  if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) && data &&
      data->pMessage) {
    std::fprintf(stderr, "[VAL ERROR] %s\n", data->pMessage);
    std::fflush(stderr);
  }
  return VK_FALSE;
}

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

std::string writeTempFile(const std::filesystem::path& path,
                          const char* content, bool bump_mtime = false) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
  ofs << content;
  ofs.close();
  if (bump_mtime) {
    std::error_code ec;
    const auto wt = std::filesystem::last_write_time(path, ec);
    if (!ec) {
      std::filesystem::last_write_time(path, wt + std::chrono::seconds(2), ec);
    }
  }
  return path.generic_string();
}

std::string uniquePidSuffix() {
#ifdef _WIN32
  return std::to_string(_getpid());
#else
  return std::to_string(getpid());
#endif
}

bool waitForHrReload(Blunder::RenderGraphHotReloadManager& hr,
                     const Blunder::FrameGraphNodeRegistry& reg,
                     const Blunder::RenderGraphBuildInputs& inputs,
                     const Blunder::FrameGraphCompileOptions& opts,
                     bool expect_reload_ok) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(2);
  const uint64_t fb_before = hr.fallbackCount();
  while (std::chrono::steady_clock::now() < deadline) {
    const bool ok = hr.pollAndReloadIfChanged(reg, inputs, opts);
    if (expect_reload_ok && ok) {
      return true;
    }
    if (!expect_reload_ok && hr.fallbackCount() > fb_before) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  return false;
}

struct TempImage {
  VkImage image{VK_NULL_HANDLE};
  VkImageView view{VK_NULL_HANDLE};
  VmaAllocation alloc{VK_NULL_HANDLE};

  void create(Blunder::VulkanContext& ctx, Blunder::VulkanAllocator& va,
              uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage) {
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = fmt;
    ii.extent = {w, h, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    expect_true("vmaCreateImage",
                vmaCreateImage(va.getAllocator(), &ii, &ai, &image, &alloc,
                               nullptr) == VK_SUCCESS);

    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    expect_true("vkCreateImageView",
                vkCreateImageView(ctx.getDevice(), &vi, nullptr, &view) ==
                    VK_SUCCESS);
  }

  void destroy(Blunder::VulkanContext& ctx, Blunder::VulkanAllocator& va) {
    if (view != VK_NULL_HANDLE) {
      vkDestroyImageView(ctx.getDevice(), view, nullptr);
      view = VK_NULL_HANDLE;
    }
    if (image != VK_NULL_HANDLE) {
      vmaDestroyImage(va.getAllocator(), image, alloc);
      image = VK_NULL_HANDLE;
      alloc = VK_NULL_HANDLE;
    }
  }
};

void recordCopyImageToBuffer(Blunder::IFrameGraphRecorder& rec, VkImage src,
                             VkBuffer dst, uint32_t w, uint32_t h) {
  auto* vk_rec =
      dynamic_cast<Blunder::vulkan_backend::VulkanFrameGraphRecorder*>(&rec);
  if (!vk_rec) return;
  VkBufferImageCopy region{};
  region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  region.imageSubresource.layerCount = 1;
  region.imageExtent = {w, h, 1};
  vkCmdCopyImageToBuffer(vk_rec->activeCommandBuffer(), src,
                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, 1,
                         &region);
}

void transitionImageToColorAttachment(VkCommandBuffer cmd, VkImage image) {
  VkImageMemoryBarrier b{};
  b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  b.srcAccessMask = 0;
  b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  b.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  b.subresourceRange.levelCount = 1;
  b.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
                       nullptr, 0, nullptr, 1, &b);
}

void runSuite(const char* suite_name, bool disable_async_compute,
              Blunder::SlangCompiler& compiler) {
  using namespace Blunder;
  using namespace Blunder::vulkan_backend;

  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() /
      ("blunder_fg_slice5a_vk_" + uniquePidSuffix() + "_" + suite_name);
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);

  VulkanContext ctx;
  VulkanContextCreateInfo cinfo{};
  cinfo.window_system = nullptr;
  cinfo.enable_validation = true;
  cinfo.disable_async_compute = disable_async_compute;
  ctx.initialize(cinfo);
  ctx.resetValidationErrorCount();

  VkDebugUtilsMessengerEXT dbg = VK_NULL_HANDLE;
  auto* create_dbg = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
      vkGetInstanceProcAddr(ctx.getInstance(),
                            "vkCreateDebugUtilsMessengerEXT"));
  auto* destroy_dbg = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
      vkGetInstanceProcAddr(ctx.getInstance(),
                            "vkDestroyDebugUtilsMessengerEXT"));
  if (create_dbg) {
    VkDebugUtilsMessengerCreateInfoEXT dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    dci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    dci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                      VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
    dci.pfnUserCallback = testDebugCallback;
    create_dbg(ctx.getInstance(), &dci, nullptr, &dbg);
  }

  VulkanAllocator alloc;
  alloc.initialize(&ctx);
  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  constexpr uint32_t k_fif = VulkanSync::k_max_frames_in_flight;
  VulkanTransientPool transient_pool;
  transient_pool.initialize(&ctx, &alloc, k_fif, 8u);

  VulkanFrameGraphExecutor executor;
  executor.initialize(&ctx, &sync, k_fif, nullptr);

  VulkanCustomPassRuntime custom_rt;
  expect_true("custom_rt init", custom_rt.initialize(&ctx, &compiler, k_fif));

  const FrameGraphNodeRegistry reg = FrameGraphNodeRegistry::createDefault();

  std::printf("[%s] device='%s' gfx_fam=%u comp_fam=%u dedicated_ac=%d\n",
              suite_name, ctx.physicalDeviceName(),
              ctx.getGraphicsQueueFamily(), ctx.getComputeQueueFamily(),
              ctx.hasDedicatedComputeQueue() ? 1 : 0);

  // Common copy-sink node descriptor registered into a local copy of registry.
  FrameGraphNodeRegistry test_reg = reg;
  {
    FrameGraphNodeDescriptor copy_buf{};
    copy_buf.type_id = "test.copy_buf";
    copy_buf.default_sink = true;
    copy_buf.default_allow_parallel_record = false;
    copy_buf.ports = {
        {"src", RenderGraphPortDirection::Input,
         FrameGraphResourceShape::Buffer, FrameGraphUsage::TransferSrc, true},
        {"dst", RenderGraphPortDirection::Output,
         FrameGraphResourceShape::Buffer, FrameGraphUsage::TransferDst, true},
    };
    test_reg.registerNode(copy_buf);

    FrameGraphNodeDescriptor copy_img{};
    copy_img.type_id = "test.copy_img";
    copy_img.default_sink = true;
    copy_img.default_allow_parallel_record = false;
    copy_img.ports = {
        {"src", RenderGraphPortDirection::Input,
         FrameGraphResourceShape::Texture, FrameGraphUsage::TransferSrc, true},
        {"dst", RenderGraphPortDirection::Output,
         FrameGraphResourceShape::Buffer, FrameGraphUsage::TransferDst, true},
    };
    test_reg.registerNode(copy_img);
  }

  // Write shaders.
  const std::string buf_cs = writeTempFile(
      dir / "buf_write.slang",
      R"(
struct Params { uint base_val; uint step_val; };
[[vk::push_constant]] Params pc;
[[vk::binding(0, 0)]] RWStructuredBuffer<uint> outBuf;
[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID) {
    outBuf[tid.x] = pc.base_val + tid.x * pc.step_val;
}
)");

  const std::string fill_img_cs = writeTempFile(
      dir / "fill_img.slang",
      R"(
struct Params { float4 color; };
[[vk::push_constant]] Params pc;
[[vk::binding(0, 0)]] RWTexture2D<float4> outImg;
[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID) {
    uint w, h;
    outImg.GetDimensions(w, h);
    if (tid.x < w && tid.y < h) {
        outImg[tid.xy] = pc.color;
    }
}
)");

  const std::string fs_tint = writeTempFile(
      dir / "fs_tint.slang",
      R"(
struct Params { float4 tint; };
[[vk::push_constant]] Params pc;
[[vk::binding(0, 0)]] Texture2D<float4> srcTex;
[[vk::binding(1, 0)]] SamplerState srcSamp;
struct VsOut { float4 pos : SV_Position; [[vk::location(0)]] float2 uv; };
[shader("vertex")]
VsOut vertexMain(uint vid : SV_VertexID) {
    VsOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    o.uv = uv;
    return o;
}
[shader("fragment")]
float4 fragmentMain(VsOut i) : SV_Target {
    return srcTex.Sample(srcSamp, i.uv) * pc.tint;
}
)");

  const std::string fs_solid = writeTempFile(
      dir / "fs_solid.slang",
      R"(
struct Params { float4 color; };
[[vk::push_constant]] Params pc;
struct VsOut { float4 pos : SV_Position; };
[shader("vertex")]
VsOut vertexMain(uint vid : SV_VertexID) {
    VsOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    return o;
}
[shader("fragment")]
float4 fragmentMain(VsOut i) : SV_Target {
    return pc.color;
}
)");

  const FrameGraphCompileOptions compile_opts{
      ctx.hasDedicatedComputeQueue(), /*enable_parallel_waves=*/false};

  // =========================================================================
  // Test 1: CustomComputePass buffer write + readback
  // =========================================================================
  {
    constexpr uint64_t k_count = 64u;
    constexpr uint64_t k_bytes = k_count * sizeof(uint32_t);
    VulkanBuffer out_buf, rb_buf;
    out_buf.create(&alloc, k_bytes,
                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                   VMA_MEMORY_USAGE_GPU_ONLY);
    rb_buf.create(&alloc, k_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);

    VulkanImportedGpuBuffer out_imp, rb_imp;
    out_imp.bind(out_buf.getBuffer(), k_bytes);
    rb_imp.bind(rb_buf.getBuffer(), k_bytes);

    const std::string yaml =
        "schema_version: 1\n"
        "name: \"test1_buf\"\n"
        "externals:\n"
        "  - { id: ext.out, name: out, external_key: out, shape: Buffer, size_mode: Fixed, byte_size: 256 }\n"
        "  - { id: ext.rb, name: rb, external_key: rb, shape: Buffer, size_mode: Fixed, byte_size: 256 }\n"
        "nodes:\n"
        "  - id: cs_write\n"
        "    type: CustomComputePass\n"
        "    queue: Graphics\n"
        "    ports:\n"
        "      - { name: out_buf, direction: Output, shape: Buffer, usage: Storage, binding: 0, set: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + buf_cs + "\"\n"
        "      entry_point: \"main\"\n"
        "      dispatch_mode: \"Explicit\"\n"
        "      dispatch_x: 1\n"
        "    push_constants:\n"
        "      - { name: base_val, type: UInt, value: 10 }\n"
        "      - { name: step_val, type: UInt, value: 3 }\n"
        "  - id: copy_node\n"
        "    type: test.copy_buf\n"
        "    sink: true\n"
        "edges:\n"
        "  - { from_node: cs_write, from_port: out_buf, to_node: copy_node, to_port: src, resource: ext.out }\n"
        "  - { from_node: copy_node, from_port: dst, to_resource: ext.rb }\n";

    RenderGraphAsset asset;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t1 parse", parseRenderGraphAsset(yaml, asset, diags));

    RenderGraphBuildInputs inputs{};
    inputs.width = 16;
    inputs.height = 16;
    inputs.externals["out"] = {nullptr, &out_imp, k_bytes, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.externals["rb"] = {nullptr, &rb_imp, k_bytes, 0, 0, 1,
                              FrameGraphFormat::Undefined, false};
    inputs.pass_callbacks["copy_node"] = [&](IFrameGraphRecorder& rec,
                                             const MainRenderGraphHandles&) {
      auto* vk_rec = dynamic_cast<VulkanFrameGraphRecorder*>(&rec);
      VkBufferCopy copy{0, 0, k_bytes};
      vkCmdCopyBuffer(vk_rec->activeCommandBuffer(), out_buf.getBuffer(),
                      rb_buf.getBuffer(), 1, &copy);
    };
    inputs.custom_pass_runtime = &custom_rt;
    inputs.frame_slot = 0;
    inputs.staging_generation = 1;

    custom_rt.beginFrame(0, 0, 0);
    transient_pool.beginFrame(0, 0, 0);
    executor.beginFrame(0);

    FrameGraph fg;
    const auto out = RenderGraphCompiler::buildAndCompile(
        fg, asset, test_reg, inputs, compile_opts);
    expect_true("t1 compile", out.ok);
    expect_true("t1 alloc", transient_pool.allocateGraph(fg, 0).ok);
    expect_true("t1 barriers", fg.planBarriers().ok);

    VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
    sp.frame_slot = 0;
    const auto er = executor.executeAndSubmit(fg, sp);
    expect_true("t1 submit", er.ok);
    sync.setSlotValue(0, er.final_graphics_timeline);
    sync.setComputeSlotValue(0, er.final_compute_timeline);
    custom_rt.notifySubmitted(er.final_graphics_timeline,
                              er.final_compute_timeline);
    transient_pool.notifySubmitted(er.final_graphics_timeline,
                                   er.final_compute_timeline);
    sync.waitSlot(0, 5'000'000'000ull);

    uint32_t data[k_count]{};
    expect_true("t1 download", rb_buf.download(data, k_bytes));
    bool all_match = true;
    for (uint32_t i = 0; i < k_count; ++i) {
      if (data[i] != 10u + i * 3u) all_match = false;
    }
    expect_true("t1 buffer pattern exact", all_match);

    out_buf.destroy();
    rb_buf.destroy();
  }

  // =========================================================================
  // Test 2: AsyncCompute CustomComputePass -> Graphics CustomFullscreenPass
  // =========================================================================
  {
    constexpr uint32_t k_w = 16, k_h = 16;
    constexpr uint64_t k_img_bytes = k_w * k_h * 4;
    TempImage out_img;
    out_img.create(ctx, alloc, k_w, k_h, VK_FORMAT_R8G8B8A8_UNORM,
                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    VulkanBuffer rb_buf;
    rb_buf.create(&alloc, k_img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);

    VulkanImportedGpuTexture out_imp;
    out_imp.bind(out_img.image, out_img.view, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_ASPECT_COLOR_BIT);
    VulkanImportedGpuBuffer rb_imp;
    rb_imp.bind(rb_buf.getBuffer(), k_img_bytes);

    const std::string yaml =
        "schema_version: 1\n"
        "name: \"test2_ac_to_gfx\"\n"
        "externals:\n"
        "  - { id: ext.out, name: out, external_key: out, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
        "  - { id: ext.rb, name: rb, external_key: rb, shape: Buffer, size_mode: Fixed, byte_size: 1024 }\n"
        "transients:\n"
        "  - { id: res.mid, name: mid, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
        "nodes:\n"
        "  - id: ac_fill\n"
        "    type: CustomComputePass\n"
        "    queue: AsyncCompute\n"
        "    ports:\n"
        "      - { name: dst, direction: Output, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 0, set: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + fill_img_cs + "\"\n"
        "      entry_point: \"main\"\n"
        "      dispatch_mode: \"OutputScaled\"\n"
        "      group_size_x: 8\n"
        "      group_size_y: 8\n"
        "      group_size_z: 1\n"
        "    push_constants:\n"
        "      - { name: color, type: Vec4, value: [1.0, 0.5, 1.0, 1.0] }\n"
        "  - id: fs_tint\n"
        "    type: CustomFullscreenPass\n"
        "    queue: Graphics\n"
        "    ports:\n"
        "      - { name: src, direction: Input, shape: Texture, usage: Sampled, format: R8G8B8A8_UNORM, binding: 0, set: 0 }\n"
        "      - { name: dst, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0, set: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + fs_tint + "\"\n"
        "      vertex_entry: \"vertexMain\"\n"
        "      fragment_entry: \"fragmentMain\"\n"
        "      load_op: \"Clear\"\n"
        "    push_constants:\n"
        "      - { name: tint, type: Vec4, value: [0.5, 1.0, 0.0, 1.0] }\n"
        "  - id: copy_node\n"
        "    type: test.copy_img\n"
        "    sink: true\n"
        "edges:\n"
        "  - { from_node: ac_fill, from_port: dst, to_node: fs_tint, to_port: src, resource: res.mid }\n"
        "  - { from_node: fs_tint, from_port: dst, to_node: copy_node, to_port: src, resource: ext.out }\n"
        "  - { from_node: copy_node, from_port: dst, to_resource: ext.rb }\n";

    RenderGraphAsset asset;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t2 parse", parseRenderGraphAsset(yaml, asset, diags));

    RenderGraphBuildInputs inputs{};
    inputs.width = k_w;
    inputs.height = k_h;
    inputs.externals["out"] = {&out_imp, nullptr, 0, k_w, k_h, 1,
                               FrameGraphFormat::R8G8B8A8_UNORM, false};
    inputs.externals["rb"] = {nullptr, &rb_imp, k_img_bytes, 0, 0, 1,
                              FrameGraphFormat::Undefined, false};
    inputs.pass_callbacks["copy_node"] = [&](IFrameGraphRecorder& rec,
                                             const MainRenderGraphHandles&) {
      recordCopyImageToBuffer(rec, out_img.image, rb_buf.getBuffer(), k_w, k_h);
    };
    inputs.custom_pass_runtime = &custom_rt;
    inputs.frame_slot = 1;
    inputs.staging_generation = 2;

    custom_rt.beginFrame(1, sync.slotValue(1), sync.computeSlotValue(1));
    transient_pool.beginFrame(1, sync.slotValue(1), sync.computeSlotValue(1));
    executor.beginFrame(1);

    FrameGraph fg;
    const auto out = RenderGraphCompiler::buildAndCompile(
        fg, asset, test_reg, inputs, compile_opts);
    expect_true("t2 compile", out.ok);
    expect_true("t2 alloc", transient_pool.allocateGraph(fg, 1).ok);
    expect_true("t2 barriers", fg.planBarriers().ok);

    VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
    sp.frame_slot = 1;
    sp.graphics_prologue = [&](VkCommandBuffer cmd) {
      transitionImageToColorAttachment(cmd, out_img.image);
    };
    const auto er = executor.executeAndSubmit(fg, sp);
    expect_true("t2 submit", er.ok);
    sync.setSlotValue(1, er.final_graphics_timeline);
    sync.setComputeSlotValue(1, er.final_compute_timeline);
    custom_rt.notifySubmitted(er.final_graphics_timeline,
                              er.final_compute_timeline);
    transient_pool.notifySubmitted(er.final_graphics_timeline,
                                   er.final_compute_timeline);
    sync.waitSlot(1, 5'000'000'000ull);

    std::vector<uint8_t> px(k_img_bytes);
    expect_true("t2 download", rb_buf.download(px.data(), k_img_bytes));
    // Expected: (1.0*0.5, 0.5*1.0, 1.0*0.0, 1.0) => (128, 128, 0, 255) +/- 2
    const auto near_u8 = [](uint8_t a, uint8_t b) {
      return (a > b ? a - b : b - a) <= 2;
    };
    expect_true("t2 pixel match",
                near_u8(px[0], 128) && near_u8(px[1], 128) &&
                    near_u8(px[2], 0) && near_u8(px[3], 255));

    out_img.destroy(ctx, alloc);
    rb_buf.destroy();
  }

  // =========================================================================
  // Test 3 & 4: Chained Fullscreen (Clear->Load blend) + FIF=2 Hot Reload
  //             with Atomic Fallback & Recovery
  // =========================================================================
  {
    constexpr uint32_t k_w = 16, k_h = 16;
    constexpr uint64_t k_img_bytes = k_w * k_h * 4;
    TempImage out_img[k_fif];
    VulkanBuffer rb_buf[k_fif];
    VulkanImportedGpuTexture out_imp[k_fif];
    VulkanImportedGpuBuffer rb_imp[k_fif];
    for (uint32_t s = 0; s < k_fif; ++s) {
      out_img[s].create(ctx, alloc, k_w, k_h, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                            VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
      rb_buf[s].create(&alloc, k_img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                       VMA_MEMORY_USAGE_GPU_TO_CPU);
      out_imp[s].bind(out_img[s].image, out_img[s].view,
                      VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);
      rb_imp[s].bind(rb_buf[s].getBuffer(), k_img_bytes);
    }

    const std::filesystem::path hr_shader = dir / "hr_solid.slang";
    const std::filesystem::path hr_graph = dir / "hr.rendergraph";
    auto write_shader = [&](bool valid) {
      if (valid) {
        writeTempFile(hr_shader, R"(
struct Params { float4 color; };
[[vk::push_constant]] Params pc;
struct VsOut { float4 pos : SV_Position; };
[shader("vertex")]
VsOut vertexMain(uint vid : SV_VertexID) {
    VsOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    return o;
}
[shader("fragment")]
float4 fragmentMain(VsOut i) : SV_Target {
    return pc.color;
}
)");
      } else {
        writeTempFile(hr_shader, "THIS IS INVALID SLANG SYNTAX {{{");
      }
    };
    auto make_hr_yaml = [&](const char* r, const char* g, const char* b) {
      return "schema_version: 1\n"
             "name: \"hr_vk\"\n"
             "externals:\n"
             "  - { id: ext.out, name: out, external_key: out, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
             "  - { id: ext.rb, name: rb, external_key: rb, shape: Buffer, size_mode: Fixed, byte_size: 1024 }\n"
             "nodes:\n"
             "  - id: base_pass\n"
             "    type: CustomFullscreenPass\n"
             "    ports:\n"
             "      - { name: dst, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0 }\n"
             "    parameters:\n"
             "      shader_path: \"" + hr_shader.generic_string() + "\"\n"
             "      load_op: \"Clear\"\n"
             "      blend_enable: false\n"
             "    push_constants:\n"
             "      - { name: color, type: Vec4, value: [" + r + ", " + g + ", " + b + ", 1.0] }\n"
             "  - id: blend_pass\n"
             "    type: CustomFullscreenPass\n"
             "    ports:\n"
             "      - { name: dst_in, direction: Input, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0 }\n"
             "      - { name: dst, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0, in_place_source_port: dst_in }\n"
             "    parameters:\n"
             "      shader_path: \"" + fs_solid + "\"\n"
             "      load_op: \"Load\"\n"
             "      blend_enable: true\n"
             "    push_constants:\n"
             "      - { name: color, type: Vec4, value: [0.0, 0.0, 0.0, 0.0] }\n"
             "  - id: copy_node\n"
             "    type: test.copy_img\n"
             "    sink: true\n"
             "edges:\n"
             "  - { from_node: base_pass, from_port: dst, to_node: blend_pass, to_port: dst_in, resource: ext.out }\n"
             "  - { from_node: blend_pass, from_port: dst, to_node: copy_node, to_port: src, resource: ext.out }\n"
             "  - { from_node: copy_node, from_port: dst, to_resource: ext.rb }\n";
    };

    write_shader(true);
    writeTempFile(hr_graph, make_hr_yaml("1.0", "0.0", "0.0").c_str());

    RenderGraphBuildInputs val_inputs{};
    val_inputs.width = k_w;
    val_inputs.height = k_h;
    val_inputs.custom_pass_runtime = &custom_rt;
    val_inputs.use_transient_for_missing_externals = true;

    RenderGraphHotReloadManager hr;
    expect_true("hr watchFile v1",
                hr.watchFile(hr_graph, test_reg, val_inputs, compile_opts));

    // True overlapping FIF=2: wait only before reusing the SAME slot at the
    // start of run_frame; readback happens after waiting on the slot.
    struct PendingReadback {
      bool pending{false};
      uint8_t expect_r{0};
      uint8_t expect_g{0};
    };
    PendingReadback pending[k_fif]{};
    auto check_slot_readback = [&](uint32_t slot) {
      if (!pending[slot].pending) return;
      std::vector<uint8_t> px(k_img_bytes);
      expect_true("hr frame download",
                  rb_buf[slot].download(px.data(), k_img_bytes));
      expect_true("hr pixel r/g match",
                  px[0] == pending[slot].expect_r &&
                      px[1] == pending[slot].expect_g && px[2] == 0 &&
                      px[3] == 255);
      pending[slot].pending = false;
    };

    auto run_frame = [&](uint32_t frame, uint8_t expect_r, uint8_t expect_g) {
      const uint32_t slot = frame % k_fif;
      sync.waitSlot(slot, 5'000'000'000ull);
      check_slot_readback(slot);
      const uint64_t comp_gfx =
          std::max(sync.slotValue(slot), sync.completedValue());
      const uint64_t comp_comp =
          std::max(sync.computeSlotValue(slot), sync.completedComputeValue());
      custom_rt.beginFrame(slot, comp_gfx, comp_comp);
      transient_pool.beginFrame(slot, comp_gfx, comp_comp);
      executor.beginFrame(slot);

      RenderGraphBuildInputs live{};
      live.width = k_w;
      live.height = k_h;
      live.externals["out"] = {&out_imp[slot], nullptr, 0, k_w, k_h, 1,
                               FrameGraphFormat::R8G8B8A8_UNORM, false};
      live.externals["rb"] = {nullptr, &rb_imp[slot], k_img_bytes, 0, 0, 1,
                              FrameGraphFormat::Undefined, false};
      live.pass_callbacks["copy_node"] = [&](IFrameGraphRecorder& rec,
                                               const MainRenderGraphHandles&) {
        recordCopyImageToBuffer(rec, out_img[slot].image,
                                rb_buf[slot].getBuffer(), k_w, k_h);
      };
      live.custom_pass_runtime = &custom_rt;
      live.frame_slot = slot;
      live.reuse_active_custom_passes = true;

      FrameGraph fg;
      const auto out = RenderGraphCompiler::buildAndCompile(
          fg, *hr.activeAsset(), test_reg, live, compile_opts);
      expect_true("hr frame compile", out.ok);
      expect_true("hr frame alloc", transient_pool.allocateGraph(fg, slot).ok);
      expect_true("hr frame barriers", fg.planBarriers().ok);

      VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
      sp.frame_slot = slot;
      sp.graphics_prologue = [&](VkCommandBuffer cmd) {
        transitionImageToColorAttachment(cmd, out_img[slot].image);
      };
      const auto er = executor.executeAndSubmit(fg, sp);
      expect_true("hr frame submit", er.ok);
      sync.setSlotValue(slot, er.final_graphics_timeline);
      sync.setComputeSlotValue(slot, er.final_compute_timeline);
      custom_rt.notifySubmitted(er.final_graphics_timeline,
                                er.final_compute_timeline);
      transient_pool.notifySubmitted(er.final_graphics_timeline,
                                     er.final_compute_timeline);
      pending[slot] = {true, expect_r, expect_g};
    };

    // Frames 0..1: v1 red (overlapping in flight across slots 0 & 1).
    run_frame(0, 255, 0);
    run_frame(1, 255, 0);

    // Invalid YAML -> atomic fallback keeps red.
    writeTempFile(hr_graph, "schema_version: [invalid", true);
    expect_true("hr bad yaml rejected",
                waitForHrReload(hr, test_reg, val_inputs, compile_opts, false));
    expect_true("hr fallback == 1", hr.fallbackCount() == 1u);
    run_frame(2, 255, 0);

    // Restore YAML but break shader -> ShaderCompileError fallback keeps red.
    writeTempFile(hr_graph, make_hr_yaml("0.0", "1.0", "0.0").c_str(), true);
    write_shader(false);
    expect_true("hr bad shader rejected",
                waitForHrReload(hr, test_reg, val_inputs, compile_opts, false));
    expect_true("hr fallback == 2", hr.fallbackCount() == 2u);
    expect_true("hr ShaderCompileError diag",
                !hr.lastDiagnostics().empty() &&
                    hr.lastDiagnostics()[0].code ==
                        RenderGraphDiagCode::ShaderCompileError);
    run_frame(3, 255, 0);

    // Fix shader & v2 green -> commit + retire v1 + GC.
    write_shader(true);
    {
      std::error_code ec;
      const auto wt = std::filesystem::last_write_time(hr_shader, ec);
      if (!ec) {
        std::filesystem::last_write_time(
            hr_shader, wt + std::chrono::seconds(2), ec);
      }
    }
    expect_true("hr v2 reload ok",
                waitForHrReload(hr, test_reg, val_inputs, compile_opts, true));
    for (uint32_t f = 4; f < 8; ++f) {
      run_frame(f, 0, 255);
    }
    for (uint32_t s = 0; s < k_fif; ++s) {
      sync.waitSlot(s, 5'000'000'000ull);
      check_slot_readback(s);
    }

    vkDeviceWaitIdle(ctx.getDevice());
    custom_rt.collectGarbage(sync.completedValue(),
                             sync.completedComputeValue());
    expect_true("hr retired bundles GC'd",
                custom_rt.retiredBundleCount() == 0u);

    hr.stopWatching();
    for (uint32_t s = 0; s < k_fif; ++s) {
      out_img[s].destroy(ctx, alloc);
      rb_buf[s].destroy();
    }
  }

  // =========================================================================
  // Test 5: std430 Push Constant Alignment ({Bool, Vec4}) on GPU
  // =========================================================================
  {
    const std::string pc_align_cs = writeTempFile(
        dir / "pc_align.slang",
        R"(
struct Params { uint flag; float4 color; };
[[vk::push_constant]] Params pc;
[[vk::binding(0, 0)]] RWStructuredBuffer<uint> outBuf;
[shader("compute")]
[numthreads(1, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID) {
    outBuf[0] = pc.flag;
    outBuf[1] = asuint(pc.color.x);
    outBuf[2] = asuint(pc.color.y);
    outBuf[3] = asuint(pc.color.z);
    outBuf[4] = asuint(pc.color.w);
}
)");
    VulkanBuffer out_buf, rb_buf;
    out_buf.create(&alloc, 32,
                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                   VMA_MEMORY_USAGE_GPU_ONLY);
    rb_buf.create(&alloc, 32, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);
    VulkanImportedGpuBuffer out_imp, rb_imp;
    out_imp.bind(out_buf.getBuffer(), 32);
    rb_imp.bind(rb_buf.getBuffer(), 32);

    const std::string yaml =
        "schema_version: 1\n"
        "name: \"t5_pc_std430\"\n"
        "externals:\n"
        "  - { id: ext.out, name: out, external_key: out, shape: Buffer, size_mode: Fixed, byte_size: 32 }\n"
        "  - { id: ext.rb, name: rb, external_key: rb, shape: Buffer, size_mode: Fixed, byte_size: 32 }\n"
        "nodes:\n"
        "  - id: cs_pc\n"
        "    type: CustomComputePass\n"
        "    ports:\n"
        "      - { name: out_buf, direction: Output, shape: Buffer, usage: Storage, binding: 0, set: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + pc_align_cs + "\"\n"
        "      entry_point: \"main\"\n"
        "      dispatch_x: 1\n"
        "    push_constants:\n"
        "      - { name: flag, type: Bool, value: true }\n"
        "      - { name: color, type: Vec4, value: [0.25, 0.5, 0.75, 1.0] }\n"
        "  - id: copy_node\n"
        "    type: test.copy_buf\n"
        "    sink: true\n"
        "edges:\n"
        "  - { from_node: cs_pc, from_port: out_buf, to_node: copy_node, to_port: src, resource: ext.out }\n"
        "  - { from_node: copy_node, from_port: dst, to_resource: ext.rb }\n";

    RenderGraphAsset asset;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t5 parse", parseRenderGraphAsset(yaml, asset, diags));

    RenderGraphBuildInputs inputs{};
    inputs.externals["out"] = {nullptr, &out_imp, 32, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.externals["rb"] = {nullptr, &rb_imp, 32, 0, 0, 1,
                              FrameGraphFormat::Undefined, false};
    inputs.pass_callbacks["copy_node"] = [&](IFrameGraphRecorder& rec,
                                             const MainRenderGraphHandles&) {
      auto* vk_rec = dynamic_cast<VulkanFrameGraphRecorder*>(&rec);
      VkBufferCopy copy{0, 0, 32};
      vkCmdCopyBuffer(vk_rec->activeCommandBuffer(), out_buf.getBuffer(),
                      rb_buf.getBuffer(), 1, &copy);
    };
    inputs.custom_pass_runtime = &custom_rt;
    inputs.staging_generation = 50;

    custom_rt.beginFrame(0, sync.completedValue(), sync.completedComputeValue());
    transient_pool.beginFrame(0, sync.completedValue(),
                              sync.completedComputeValue());
    executor.beginFrame(0);

    FrameGraph fg;
    const auto out = RenderGraphCompiler::buildAndCompile(
        fg, asset, test_reg, inputs, compile_opts);
    expect_true("t5 compile", out.ok);
    expect_true("t5 alloc", transient_pool.allocateGraph(fg, 0).ok);
    expect_true("t5 barriers", fg.planBarriers().ok);
    VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
    sp.frame_slot = 0;
    const auto er = executor.executeAndSubmit(fg, sp);
    expect_true("t5 submit", er.ok);
    sync.setSlotValue(0, er.final_graphics_timeline);
    sync.setComputeSlotValue(0, er.final_compute_timeline);
    custom_rt.notifySubmitted(er.final_graphics_timeline,
                              er.final_compute_timeline);
    transient_pool.notifySubmitted(er.final_graphics_timeline,
                                   er.final_compute_timeline);
    sync.waitSlot(0, 5'000'000'000ull);

    uint32_t words[5]{};
    expect_true("t5 download", rb_buf.download(words, sizeof(words)));
    float cols[4]{};
    std::memcpy(cols, &words[1], sizeof(cols));
    expect_true("t5 std430 flag & Vec4 exact",
                words[0] == 1u && cols[0] == 0.25f && cols[1] == 0.5f &&
                    cols[2] == 0.75f && cols[3] == 1.0f);

    out_buf.destroy();
    rb_buf.destroy();
  }

  // =========================================================================
  // Test 6: PipelineBindError (unmatched binding, UniformBuffer, short PC)
  // =========================================================================
  {
    const std::string ubo_cs = writeTempFile(
        dir / "ubo_bad.slang",
        R"(
struct Ubo { float4 v; };
[[vk::binding(0, 0)]] ConstantBuffer<Ubo> cb;
[shader("compute")]
[numthreads(1, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID) {}
)");
    CustomPassCompileDesc cd{};
    cd.node_id = "bad_ubo";
    cd.pass_kind = CustomPassKind::Compute;
    cd.shader_path = ubo_cs;
    cd.entry_point = "main";
    cd.bindings = {{"buf", RenderGraphPortDirection::Input,
                    FrameGraphResourceShape::Buffer, FrameGraphUsage::Storage,
                    FrameGraphFormat::Undefined, 0, 0, {}}};
    cd.staging_generation = 60;
    uint64_t h = 0;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t6 UniformBuffer rejected",
                !custom_rt.prepareCustomPass(cd, h, diags));
    expect_true("t6 UniformBuffer PipelineBindError",
                !diags.empty() &&
                    diags[0].code == RenderGraphDiagCode::PipelineBindError);

    // Missing push constant bytes vs shader [[vk::push_constant]].
    diags.clear();
    CustomPassCompileDesc pc_short{};
    pc_short.node_id = "short_pc";
    pc_short.pass_kind = CustomPassKind::Compute;
    pc_short.shader_path = buf_cs;
    pc_short.entry_point = "main";
    pc_short.bindings = {{"out_buf", RenderGraphPortDirection::Output,
                          FrameGraphResourceShape::Buffer,
                          FrameGraphUsage::Storage,
                          FrameGraphFormat::Undefined, 0, 0, {}}};
    pc_short.push_constant_bytes.resize(4, 0u);  // needs 8 bytes
    pc_short.staging_generation = 61;
    expect_true("t6 short push constant rejected",
                !custom_rt.prepareCustomPass(pc_short, h, diags));
    expect_true("t6 short PC PipelineBindError",
                !diags.empty() &&
                    diags[0].code == RenderGraphDiagCode::PipelineBindError);

    // Missing descriptor binding.
    diags.clear();
    CustomPassCompileDesc miss_bind = pc_short;
    miss_bind.node_id = "miss_bind";
    miss_bind.bindings.clear();
    miss_bind.push_constant_bytes.resize(8, 0u);
    expect_true("t6 missing binding rejected",
                !custom_rt.prepareCustomPass(miss_bind, h, diags));
    expect_true("t6 missing binding PipelineBindError",
                !diags.empty() &&
                    diags[0].code == RenderGraphDiagCode::PipelineBindError);
  }

  // =========================================================================
  // Test 7: MRT (2 color attachments) CustomFullscreenPass
  // =========================================================================
  {
    const std::string mrt_slang = writeTempFile(
        dir / "fs_mrt.slang",
        R"(
struct VsOut { float4 pos : SV_Position; };
[shader("vertex")]
VsOut vertexMain(uint vid : SV_VertexID) {
    VsOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.pos = float4(uv * 2.0 - 1.0, 0.0, 1.0);
    return o;
}
struct FsOut { float4 c0 : SV_Target0; float4 c1 : SV_Target1; };
[shader("fragment")]
FsOut fragmentMain(VsOut i) {
    FsOut o;
    o.c0 = float4(1.0, 0.0, 0.0, 1.0);
    o.c1 = float4(0.0, 0.0, 1.0, 1.0);
    return o;
}
)");
    constexpr uint32_t k_w = 16, k_h = 16;
    constexpr uint64_t k_img_bytes = k_w * k_h * 4;
    TempImage rt0, rt1;
    rt0.create(ctx, alloc, k_w, k_h, VK_FORMAT_R8G8B8A8_UNORM,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    rt1.create(ctx, alloc, k_w, k_h, VK_FORMAT_R8G8B8A8_UNORM,
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    VulkanBuffer rb0, rb1;
    rb0.create(&alloc, k_img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
               VMA_MEMORY_USAGE_GPU_TO_CPU);
    rb1.create(&alloc, k_img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
               VMA_MEMORY_USAGE_GPU_TO_CPU);
    VulkanImportedGpuTexture imp0, imp1;
    imp0.bind(rt0.image, rt0.view, VK_FORMAT_R8G8B8A8_UNORM,
              VK_IMAGE_ASPECT_COLOR_BIT);
    imp1.bind(rt1.image, rt1.view, VK_FORMAT_R8G8B8A8_UNORM,
              VK_IMAGE_ASPECT_COLOR_BIT);
    VulkanImportedGpuBuffer rb_imp0, rb_imp1;
    rb_imp0.bind(rb0.getBuffer(), k_img_bytes);
    rb_imp1.bind(rb1.getBuffer(), k_img_bytes);

    const std::string yaml =
        "schema_version: 1\n"
        "name: \"t7_mrt\"\n"
        "externals:\n"
        "  - { id: ext.c0, name: c0, external_key: c0, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
        "  - { id: ext.c1, name: c1, external_key: c1, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
        "  - { id: ext.rb0, name: rb0, external_key: rb0, shape: Buffer, size_mode: Fixed, byte_size: 1024 }\n"
        "  - { id: ext.rb1, name: rb1, external_key: rb1, shape: Buffer, size_mode: Fixed, byte_size: 1024 }\n"
        "nodes:\n"
        "  - id: mrt_pass\n"
        "    type: CustomFullscreenPass\n"
        "    ports:\n"
        "      - { name: out0, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0 }\n"
        "      - { name: out1, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 1 }\n"
        "    parameters:\n"
        "      shader_path: \"" + mrt_slang + "\"\n"
        "  - id: cp0\n"
        "    type: test.copy_img\n"
        "    sink: true\n"
        "  - id: cp1\n"
        "    type: test.copy_img\n"
        "    sink: true\n"
        "edges:\n"
        "  - { from_node: mrt_pass, from_port: out0, to_node: cp0, to_port: src, resource: ext.c0 }\n"
        "  - { from_node: cp0, from_port: dst, to_resource: ext.rb0 }\n"
        "  - { from_node: mrt_pass, from_port: out1, to_node: cp1, to_port: src, resource: ext.c1 }\n"
        "  - { from_node: cp1, from_port: dst, to_resource: ext.rb1 }\n";

    RenderGraphAsset asset;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t7 parse", parseRenderGraphAsset(yaml, asset, diags));
    RenderGraphBuildInputs inputs{};
    inputs.externals["c0"] = {&imp0, nullptr, 0, k_w, k_h, 1,
                              FrameGraphFormat::R8G8B8A8_UNORM, false};
    inputs.externals["c1"] = {&imp1, nullptr, 0, k_w, k_h, 1,
                              FrameGraphFormat::R8G8B8A8_UNORM, false};
    inputs.externals["rb0"] = {nullptr, &rb_imp0, k_img_bytes, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.externals["rb1"] = {nullptr, &rb_imp1, k_img_bytes, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.pass_callbacks["cp0"] = [&](IFrameGraphRecorder& rec,
                                       const MainRenderGraphHandles&) {
      recordCopyImageToBuffer(rec, rt0.image, rb0.getBuffer(), k_w, k_h);
    };
    inputs.pass_callbacks["cp1"] = [&](IFrameGraphRecorder& rec,
                                       const MainRenderGraphHandles&) {
      recordCopyImageToBuffer(rec, rt1.image, rb1.getBuffer(), k_w, k_h);
    };
    inputs.custom_pass_runtime = &custom_rt;
    inputs.staging_generation = 70;

    custom_rt.beginFrame(0, sync.completedValue(), sync.completedComputeValue());
    transient_pool.beginFrame(0, sync.completedValue(),
                              sync.completedComputeValue());
    executor.beginFrame(0);
    FrameGraph fg;
    expect_true("t7 compile", RenderGraphCompiler::buildAndCompile(
                                  fg, asset, test_reg, inputs, compile_opts)
                                  .ok);
    expect_true("t7 alloc", transient_pool.allocateGraph(fg, 0).ok);
    expect_true("t7 barriers", fg.planBarriers().ok);
    VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
    sp.frame_slot = 0;
    sp.graphics_prologue = [&](VkCommandBuffer cmd) {
      transitionImageToColorAttachment(cmd, rt0.image);
      transitionImageToColorAttachment(cmd, rt1.image);
    };
    const auto er = executor.executeAndSubmit(fg, sp);
    expect_true("t7 submit", er.ok);
    sync.setSlotValue(0, er.final_graphics_timeline);
    sync.setComputeSlotValue(0, er.final_compute_timeline);
    custom_rt.notifySubmitted(er.final_graphics_timeline,
                              er.final_compute_timeline);
    transient_pool.notifySubmitted(er.final_graphics_timeline,
                                   er.final_compute_timeline);
    sync.waitSlot(0, 5'000'000'000ull);

    std::vector<uint8_t> p0(k_img_bytes), p1(k_img_bytes);
    expect_true("t7 dl0", rb0.download(p0.data(), k_img_bytes));
    expect_true("t7 dl1", rb1.download(p1.data(), k_img_bytes));
    expect_true("t7 MRT colors match",
                p0[0] == 255 && p0[2] == 0 && p1[0] == 0 && p1[2] == 255);

    rt0.destroy(ctx, alloc);
    rt1.destroy(ctx, alloc);
    rb0.destroy();
    rb1.destroy();
  }

  // =========================================================================
  // Test 8: Growable descriptor pool (>64 dispatches) + AsyncCompute->Gfx GC
  // =========================================================================
  {
    VulkanBuffer out_buf, rb_buf;
    out_buf.create(&alloc, 256,
                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                   VMA_MEMORY_USAGE_GPU_ONLY);
    rb_buf.create(&alloc, 256, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);
    VulkanImportedGpuBuffer out_imp, rb_imp;
    out_imp.bind(out_buf.getBuffer(), 256);
    rb_imp.bind(rb_buf.getBuffer(), 256);

    // 70 chained compute passes using one resource (tests >64 pool overflow!).
    std::string yaml =
        "schema_version: 1\n"
        "name: \"t8_pool_overflow\"\n"
        "externals:\n"
        "  - { id: ext.out, name: out, external_key: out, shape: Buffer, size_mode: Fixed, byte_size: 256 }\n"
        "  - { id: ext.rb, name: rb, external_key: rb, shape: Buffer, size_mode: Fixed, byte_size: 256 }\n"
        "nodes:\n";
    for (int i = 0; i < 70; ++i) {
      const std::string q = (i == 0) ? "AsyncCompute" : "Graphics";
      yaml += "  - id: cs_" + std::to_string(i) + "\n"
              "    type: CustomComputePass\n"
              "    queue: " + q + "\n"
              "    ports:\n";
      if (i == 0) {
        yaml += "      - { name: b_out, direction: Output, shape: Buffer, usage: Storage, binding: 0, set: 0 }\n";
      } else {
        yaml += "      - { name: b_in, direction: Input, shape: Buffer, usage: Storage, binding: 0, set: 0 }\n"
                "      - { name: b_out, direction: Output, shape: Buffer, usage: Storage, binding: 0, set: 0, in_place_source_port: b_in }\n";
      }
      yaml += "    parameters:\n"
              "      shader_path: \"" + buf_cs + "\"\n"
              "      dispatch_x: 1\n"
              "    push_constants:\n"
              "      - { name: base_val, type: UInt, value: 1 }\n"
              "      - { name: step_val, type: UInt, value: 1 }\n";
    }
    yaml += "  - { id: cp, type: test.copy_buf, sink: true }\n"
            "edges:\n";
    for (int i = 0; i < 69; ++i) {
      yaml += "  - { from_node: cs_" + std::to_string(i) +
              ", from_port: b_out, to_node: cs_" + std::to_string(i + 1) +
              ", to_port: b_in, resource: ext.out }\n";
    }
    yaml += "  - { from_node: cs_69, from_port: b_out, to_node: cp, to_port: src, resource: ext.out }\n"
            "  - { from_node: cp, from_port: dst, to_resource: ext.rb }\n";

    RenderGraphAsset asset;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t8 parse", parseRenderGraphAsset(yaml, asset, diags));

    RenderGraphBuildInputs inputs{};
    inputs.externals["out"] = {nullptr, &out_imp, 256, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.externals["rb"] = {nullptr, &rb_imp, 256, 0, 0, 1,
                              FrameGraphFormat::Undefined, false};
    inputs.pass_callbacks["cp"] = [&](IFrameGraphRecorder& rec,
                                      const MainRenderGraphHandles&) {
      auto* vk_rec = dynamic_cast<VulkanFrameGraphRecorder*>(&rec);
      VkBufferCopy copy{0, 0, 256};
      vkCmdCopyBuffer(vk_rec->activeCommandBuffer(), out_buf.getBuffer(),
                      rb_buf.getBuffer(), 1, &copy);
    };
    inputs.custom_pass_runtime = &custom_rt;
    inputs.staging_generation = 80;

    custom_rt.beginFrame(0, sync.completedValue(), sync.completedComputeValue());
    transient_pool.beginFrame(0, sync.completedValue(),
                              sync.completedComputeValue());
    executor.beginFrame(0);
    FrameGraph fg;
    expect_true("t8 compile", RenderGraphCompiler::buildAndCompile(
                                  fg, asset, test_reg, inputs, compile_opts)
                                  .ok);
    expect_true("t8 alloc", transient_pool.allocateGraph(fg, 0).ok);
    expect_true("t8 barriers", fg.planBarriers().ok);
    VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
    sp.frame_slot = 0;
    const auto er = executor.executeAndSubmit(fg, sp);
    expect_true("t8 submit (>64 custom passes)", er.ok);
    sync.setSlotValue(0, er.final_graphics_timeline);
    sync.setComputeSlotValue(0, er.final_compute_timeline);
    custom_rt.notifySubmitted(er.final_graphics_timeline,
                              er.final_compute_timeline);
    transient_pool.notifySubmitted(er.final_graphics_timeline,
                                   er.final_compute_timeline);
    expect_true("t8 descriptor pool grew >= 2 chunks",
                custom_rt.descriptorPoolChunkCount(0) >= 2u);
    sync.waitSlot(0, 5'000'000'000ull);

    // Hot reload to Graphics-only single pass and verify compute-retired
    // bundles are GC'd even when computeSlotValue(slot) resets to 0 (P0-4).
    const std::string gfx_only_yaml =
        "schema_version: 1\n"
        "name: \"t8_gfx_only\"\n"
        "externals:\n"
        "  - { id: ext.out, name: out, external_key: out, shape: Buffer, size_mode: Fixed, byte_size: 256 }\n"
        "  - { id: ext.rb, name: rb, external_key: rb, shape: Buffer, size_mode: Fixed, byte_size: 256 }\n"
        "nodes:\n"
        "  - id: cs_only\n"
        "    type: CustomComputePass\n"
        "    queue: Graphics\n"
        "    ports:\n"
        "      - { name: b_out, direction: Output, shape: Buffer, usage: Storage, binding: 0, set: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + buf_cs + "\"\n"
        "      dispatch_x: 1\n"
        "    push_constants:\n"
        "      - { name: base_val, type: UInt, value: 42 }\n"
        "      - { name: step_val, type: UInt, value: 1 }\n"
        "  - { id: cp, type: test.copy_buf, sink: true }\n"
        "edges:\n"
        "  - { from_node: cs_only, from_port: b_out, to_node: cp, to_port: src, resource: ext.out }\n"
        "  - { from_node: cp, from_port: dst, to_resource: ext.rb }\n";
    RenderGraphAsset gfx_asset;
    diags.clear();
    expect_true("t8 gfx parse", parseRenderGraphAsset(gfx_only_yaml, gfx_asset, diags));
    inputs.staging_generation = 81;
    FrameGraph fg2;
    expect_true("t8 gfx compile", RenderGraphCompiler::buildAndCompile(
                                      fg2, gfx_asset, test_reg, inputs, compile_opts)
                                      .ok);
    sync.setComputeSlotValue(0, 0);
    // Simulate later frames reporting completed_comp == 0 after observing once.
    custom_rt.collectGarbage(sync.completedValue(),
                             sync.completedComputeValue());
    custom_rt.collectGarbage(sync.completedValue(), 0);
    expect_true("t8 AsyncCompute->Gfx retired bundles GC'd",
                custom_rt.retiredBundleCount() == 0u);

    out_buf.destroy();
    rb_buf.destroy();
  }

  // =========================================================================
  // Test 9: Transient target trim() invalidates idle cached VkFramebuffer (P0-2)
  // =========================================================================
  {
    const std::string t9_yaml =
        "schema_version: 1\n"
        "name: \"t9_transient_fb\"\n"
        "transients:\n"
        "  - { id: res.tmp, name: tmp, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
        "nodes:\n"
        "  - id: fs_tmp\n"
        "    type: CustomFullscreenPass\n"
        "    sink: true\n"
        "    ports:\n"
        "      - { name: dst, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + fs_solid + "\"\n"
        "      load_op: \"Clear\"\n"
        "    push_constants:\n"
        "      - { name: color, type: Vec4, value: [0.0, 1.0, 0.0, 1.0] }\n"
        "edges:\n"
        "  - { from_node: fs_tmp, from_port: dst, to_resource: res.tmp }\n";
    RenderGraphAsset asset;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t9 parse", parseRenderGraphAsset(t9_yaml, asset, diags));
    RenderGraphBuildInputs inputs{};
    inputs.width = 16;
    inputs.height = 16;
    inputs.custom_pass_runtime = &custom_rt;
    inputs.staging_generation = 90;

    custom_rt.beginFrame(0, sync.completedValue(), sync.completedComputeValue());
    transient_pool.beginFrame(0, sync.completedValue(),
                              sync.completedComputeValue());
    executor.beginFrame(0);
    FrameGraph fg;
    expect_true("t9 compile", RenderGraphCompiler::buildAndCompile(
                                  fg, asset, test_reg, inputs, compile_opts)
                                  .ok);
    expect_true("t9 alloc", transient_pool.allocateGraph(fg, 0).ok);
    expect_true("t9 barriers", fg.planBarriers().ok);
    VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
    sp.frame_slot = 0;
    const auto er = executor.executeAndSubmit(fg, sp);
    expect_true("t9 submit", er.ok);
    sync.setSlotValue(0, er.final_graphics_timeline);
    sync.setComputeSlotValue(0, er.final_compute_timeline);
    custom_rt.notifySubmitted(er.final_graphics_timeline,
                              er.final_compute_timeline);
    transient_pool.notifySubmitted(er.final_graphics_timeline,
                                   er.final_compute_timeline);
    sync.waitSlot(0, 5'000'000'000ull);
    expect_true("t9 cached fb created", custom_rt.cachedFramebufferCount() >= 1u);

    // Advance 10 idle frames so both transient pool trim(8) and runtime idle
    // framebuffer eviction(6) trigger cleanly with zero validation errors.
    for (uint32_t i = 0; i < 10; ++i) {
      const uint32_t s = i % k_fif;
      custom_rt.beginFrame(s, sync.completedValue(),
                           sync.completedComputeValue());
      transient_pool.beginFrame(s, sync.completedValue(),
                                sync.completedComputeValue());
    }
    expect_true("t9 idle transient fb evicted",
                custom_rt.cachedFramebufferCount() == 0u);
  }

  // =========================================================================
  // Test 10: First-use external transitions on Graphics & AsyncCompute prologues
  // =========================================================================
  {
    const uint32_t k_w = 16;
    const uint32_t k_h = 16;
    const uint64_t k_bytes = uint64_t{k_w} * k_h * 4u;

    TempImage ext_c0, ext_c1;
    ext_c0.create(ctx, alloc, k_w, k_h, VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    ext_c1.create(ctx, alloc, k_w, k_h, VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT);

    // Concurrent image for AsyncCompute first-use via compute_prologue.
    VkImage comp_img = VK_NULL_HANDLE;
    VmaAllocation comp_alloc = VK_NULL_HANDLE;
    VkImageView comp_view = VK_NULL_HANDLE;
    {
      VkImageCreateInfo ii{};
      ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
      ii.imageType = VK_IMAGE_TYPE_2D;
      ii.format = VK_FORMAT_R8G8B8A8_UNORM;
      ii.extent = {k_w, k_h, 1};
      ii.mipLevels = 1;
      ii.arrayLayers = 1;
      ii.samples = VK_SAMPLE_COUNT_1_BIT;
      ii.tiling = VK_IMAGE_TILING_OPTIMAL;
      ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
      ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      const uint32_t qfs[2] = {ctx.getGraphicsQueueFamily(),
                               ctx.getComputeQueueFamily()};
      if (ctx.hasDedicatedComputeQueue() && qfs[0] != qfs[1]) {
        ii.sharingMode = VK_SHARING_MODE_CONCURRENT;
        ii.queueFamilyIndexCount = 2;
        ii.pQueueFamilyIndices = qfs;
      } else {
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
      }
      VmaAllocationCreateInfo ai{};
      ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
      expect_true("t10 comp vmaCreateImage",
                  vmaCreateImage(alloc.getAllocator(), &ii, &ai, &comp_img,
                                 &comp_alloc, nullptr) == VK_SUCCESS);
      VkImageViewCreateInfo vi{};
      vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
      vi.image = comp_img;
      vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
      vi.format = VK_FORMAT_R8G8B8A8_UNORM;
      vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      vi.subresourceRange.levelCount = 1;
      vi.subresourceRange.layerCount = 1;
      expect_true("t10 comp vkCreateImageView",
                  vkCreateImageView(ctx.getDevice(), &vi, nullptr,
                                    &comp_view) == VK_SUCCESS);
    }

    VulkanBuffer rb0, rb1, rb_comp;
    rb0.create(&alloc, k_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
               VMA_MEMORY_USAGE_GPU_TO_CPU);
    rb1.create(&alloc, k_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
               VMA_MEMORY_USAGE_GPU_TO_CPU);
    rb_comp.create(&alloc, k_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                   VMA_MEMORY_USAGE_GPU_TO_CPU);

    VulkanImportedGpuTexture imp_c0, imp_c1, imp_comp;
    imp_c0.bind(ext_c0.image, ext_c0.view, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_ASPECT_COLOR_BIT);
    imp_c1.bind(ext_c1.image, ext_c1.view, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_ASPECT_COLOR_BIT);
    imp_comp.bind(comp_img, comp_view, VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_ASPECT_COLOR_BIT);
    VulkanImportedGpuBuffer imp_rb0, imp_rb1, imp_rb_comp;
    imp_rb0.bind(rb0.getBuffer(), k_bytes);
    imp_rb1.bind(rb1.getBuffer(), k_bytes);
    imp_rb_comp.bind(rb_comp.getBuffer(), k_bytes);

    const std::string t10_yaml =
        "schema_version: 1\n"
        "name: \"t10_ext_init_and_shutdown\"\n"
        "externals:\n"
        "  - { id: ext.c0, name: c0, external_key: c0, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
        "  - { id: ext.c1, name: c1, external_key: c1, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16 }\n"
        "  - { id: ext.comp, name: comp, external_key: comp, shape: Texture, format: R8G8B8A8_UNORM, size_mode: Fixed, width: 16, height: 16, concurrent_queues: true }\n"
        "  - { id: ext.rb0, name: rb0, external_key: rb0, shape: Buffer, size_mode: Fixed, byte_size: 1024 }\n"
        "  - { id: ext.rb1, name: rb1, external_key: rb1, shape: Buffer, size_mode: Fixed, byte_size: 1024 }\n"
        "  - { id: ext.rbc, name: rbc, external_key: rbc, shape: Buffer, size_mode: Fixed, byte_size: 1024 }\n"
        "nodes:\n"
        "  - id: cs_init\n"
        "    type: CustomComputePass\n"
        "    queue: AsyncCompute\n"
        "    ports:\n"
        "      - { name: out_img, direction: Output, shape: Texture, usage: Storage, format: R8G8B8A8_UNORM, binding: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + fill_img_cs + "\"\n"
        "      dispatch_mode: OutputScaled\n"
        "      group_size_x: 8\n"
        "      group_size_y: 8\n"
        "    push_constants:\n"
        "      - { name: color, type: Vec4, value: [0.0, 0.0, 1.0, 1.0] }\n"
        "  - id: fs0\n"
        "    type: CustomFullscreenPass\n"
        "    ports:\n"
        "      - { name: dst, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + fs_solid + "\"\n"
        "      load_op: \"Clear\"\n"
        "    push_constants:\n"
        "      - { name: color, type: Vec4, value: [1.0, 0.0, 0.0, 1.0] }\n"
        "  - id: fs1\n"
        "    type: CustomFullscreenPass\n"
        "    ports:\n"
        "      - { name: dst, direction: Output, shape: Texture, usage: ColorAttachment, format: R8G8B8A8_UNORM, binding: 0 }\n"
        "    parameters:\n"
        "      shader_path: \"" + fs_solid + "\"\n"
        "      load_op: \"Clear\"\n"
        "    push_constants:\n"
        "      - { name: color, type: Vec4, value: [0.0, 1.0, 0.0, 1.0] }\n"
        "  - { id: cp0, type: test.copy_img, sink: true }\n"
        "  - { id: cp1, type: test.copy_img, sink: true }\n"
        "  - { id: cpc, type: test.copy_img, sink: true }\n"
        "edges:\n"
        "  - { from_node: cs_init, from_port: out_img, to_node: cpc, to_port: src, resource: ext.comp }\n"
        "  - { from_node: cpc, from_port: dst, to_resource: ext.rbc }\n"
        "  - { from_node: fs0, from_port: dst, to_node: cp0, to_port: src, resource: ext.c0 }\n"
        "  - { from_node: cp0, from_port: dst, to_resource: ext.rb0 }\n"
        "  - { from_node: fs1, from_port: dst, to_node: cp1, to_port: src, resource: ext.c1 }\n"
        "  - { from_node: cp1, from_port: dst, to_resource: ext.rb1 }\n";

    RenderGraphAsset asset;
    std::vector<RenderGraphDiagnostic> diags;
    expect_true("t10 parse", parseRenderGraphAsset(t10_yaml, asset, diags));

    RenderGraphBuildInputs inputs{};
    inputs.width = k_w;
    inputs.height = k_h;
    inputs.custom_pass_runtime = &custom_rt;
    inputs.staging_generation = 100;
    inputs.externals["c0"] = {&imp_c0, nullptr, 0, k_w, k_h, 1,
                              FrameGraphFormat::R8G8B8A8_UNORM, false};
    inputs.externals["c1"] = {&imp_c1, nullptr, 0, k_w, k_h, 1,
                              FrameGraphFormat::R8G8B8A8_UNORM, false};
    inputs.externals["comp"] = {&imp_comp, nullptr, 0, k_w, k_h, 1,
                                FrameGraphFormat::R8G8B8A8_UNORM, true};
    inputs.externals["rb0"] = {nullptr, &imp_rb0, k_bytes, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.externals["rb1"] = {nullptr, &imp_rb1, k_bytes, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.externals["rbc"] = {nullptr, &imp_rb_comp, k_bytes, 0, 0, 1,
                               FrameGraphFormat::Undefined, false};
    inputs.pass_callbacks["cp0"] = [&](IFrameGraphRecorder& rec,
                                       const MainRenderGraphHandles&) {
      recordCopyImageToBuffer(rec, ext_c0.image, rb0.getBuffer(), k_w, k_h);
    };
    inputs.pass_callbacks["cp1"] = [&](IFrameGraphRecorder& rec,
                                       const MainRenderGraphHandles&) {
      recordCopyImageToBuffer(rec, ext_c1.image, rb1.getBuffer(), k_w, k_h);
    };
    inputs.pass_callbacks["cpc"] = [&](IFrameGraphRecorder& rec,
                                       const MainRenderGraphHandles&) {
      recordCopyImageToBuffer(rec, comp_img, rb_comp.getBuffer(), k_w, k_h);
    };

    custom_rt.beginFrame(0, sync.completedValue(), sync.completedComputeValue());
    transient_pool.beginFrame(0, sync.completedValue(),
                              sync.completedComputeValue());
    executor.beginFrame(0);
    FrameGraph fg;
    const auto out = RenderGraphCompiler::buildAndCompile(
        fg, asset, test_reg, inputs, compile_opts);
    expect_true("t10 compile", out.ok);
    expect_true("t10 all 3 external textures tracked",
                out.first_custom_external_accesses.count("c0") == 1u &&
                    out.first_custom_external_accesses.count("c1") == 1u &&
                    out.first_custom_external_accesses.count("comp") == 1u);
    std::vector<RenderGraphDiagnostic> vdiags;
    expect_true("t10 validateFirstCustomExternalAccesses ok",
                RenderGraphCompiler::validateFirstCustomExternalAccesses(
                    out, inputs, compile_opts.dedicated_async_compute, vdiags));
    expect_true("t10 alloc", transient_pool.allocateGraph(fg, 0).ok);
    expect_true("t10 barriers", fg.planBarriers().ok);

    bool gfx_prologue_ran = false;
    bool comp_prologue_ran = false;
    auto transition_comp_img = [&](VkCommandBuffer cmd) {
      VkImageMemoryBarrier b{};
      b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      b.srcAccessMask = 0;
      b.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
      b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b.image = comp_img;
      b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
      b.subresourceRange.levelCount = 1;
      b.subresourceRange.layerCount = 1;
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                           0, nullptr, 1, &b);
    };
    VulkanFrameGraphExecutor::ExecuteSubmitParams sp{};
    sp.frame_slot = 0;
    sp.graphics_prologue = [&](VkCommandBuffer cmd) {
      gfx_prologue_ran = true;
      VkImageMemoryBarrier bs[2]{};
      VkImage imgs[2] = {ext_c0.image, ext_c1.image};
      for (int i = 0; i < 2; ++i) {
        bs[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        bs[i].srcAccessMask = 0;
        bs[i].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        bs[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        bs[i].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        bs[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bs[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bs[i].image = imgs[i];
        bs[i].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        bs[i].subresourceRange.levelCount = 1;
        bs[i].subresourceRange.layerCount = 1;
      }
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0,
                           nullptr, 0, nullptr, 2, bs);
      if (!compile_opts.dedicated_async_compute) {
        transition_comp_img(cmd);
      }
    };
    sp.compute_prologue = [&](VkCommandBuffer cmd) {
      comp_prologue_ran = true;
      transition_comp_img(cmd);
    };
    const auto er = executor.executeAndSubmit(fg, sp);
    expect_true("t10 submit", er.ok);
    expect_true("t10 gfx prologue ran", gfx_prologue_ran);
    if (compile_opts.dedicated_async_compute) {
      expect_true("t10 compute prologue ran", comp_prologue_ran);
    } else {
      expect_true("t10 compute prologue skipped on graphics fallback",
                  !comp_prologue_ran);
    }
    sync.setSlotValue(0, er.final_graphics_timeline);
    sync.setComputeSlotValue(0, er.final_compute_timeline);
    custom_rt.notifySubmitted(er.final_graphics_timeline,
                              er.final_compute_timeline);
    transient_pool.notifySubmitted(er.final_graphics_timeline,
                                   er.final_compute_timeline);
    sync.waitSlot(0, 5'000'000'000ull);

    uint8_t p0[4]{}, p1[4]{}, pc[4]{};
    rb0.download(p0, 4);
    rb1.download(p1, 4);
    rb_comp.download(pc, 4);
    expect_true("t10 c0 red", p0[0] == 255 && p0[1] == 0 && p0[2] == 0);
    expect_true("t10 c1 green", p1[0] == 0 && p1[1] == 255 && p1[2] == 0);
    expect_true("t10 comp blue", pc[0] == 0 && pc[1] == 0 && pc[2] == 255);
    // Intentionally keep cached framebuffers alive in custom_rt so shutdown()
    // must destroy them before their render passes.
    expect_true("t10 live cached fbs before shutdown",
                custom_rt.cachedFramebufferCount() >= 2u);

    ext_c0.destroy(ctx, alloc);
    ext_c1.destroy(ctx, alloc);
    vkDestroyImageView(ctx.getDevice(), comp_view, nullptr);
    vmaDestroyImage(alloc.getAllocator(), comp_img, comp_alloc);
    rb0.destroy();
    rb1.destroy();
    rb_comp.destroy();
  }

  vkDeviceWaitIdle(ctx.getDevice());
  custom_rt.shutdown();
  // Check validation errors strictly AFTER custom_rt.shutdown() so teardown
  // ordering violations (framebuffer destroyed after render pass) fail here.
  expect_true("zero validation errors (including shutdown)",
              ctx.validationErrorCount() == 0);

  if (destroy_dbg && dbg != VK_NULL_HANDLE) {
    destroy_dbg(ctx.getInstance(), dbg, nullptr);
  }
  transient_pool.shutdown();
  executor.shutdown();
  alloc.shutdown();
  sync.shutdown();
  ctx.shutdown();
  std::filesystem::remove_all(dir);
}

}  // namespace

int main() {
  if (!Blunder::g_runtime_global_context.m_logger_system) {
    Blunder::g_runtime_global_context.m_logger_system =
        eastl::make_shared<Blunder::LogSystem>();
  }
  Blunder::SlangCompiler compiler;
  compiler.initialize();

  runSuite("DedicatedOrAuto", false, compiler);
  runSuite("ForcedGraphicsFallback", true, compiler);

  compiler.shutdown();
  Blunder::g_runtime_global_context.m_logger_system.reset();

  if (g_failures != 0) {
    std::fprintf(stderr, "vulkan_render_graph_custom_pass_test: %d FAIL\n",
                 g_failures);
    return 1;
  }
  std::printf("vulkan_render_graph_custom_pass_test PASSED\n");
  return 0;
}
