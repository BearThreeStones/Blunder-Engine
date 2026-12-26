#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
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

std::string writeTempShader(const char* name, const char* source) {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() / "blunder_fg_slice3_tests";
  std::filesystem::create_directories(dir);
  const std::filesystem::path path = dir / name;
  std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
  ofs << source;
  ofs.close();
  return path.string();
}

VkPipeline createComputePipeline(VkDevice device, VkPipelineLayout layout,
                                 const Blunder::SlangCompiler::ComputeProgramResult& prog) {
  VkShaderModuleCreateInfo mod_info{};
  mod_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  mod_info.codeSize = prog.compute.spirv_code.size();
  mod_info.pCode =
      reinterpret_cast<const uint32_t*>(prog.compute.spirv_code.data());
  VkShaderModule mod = VK_NULL_HANDLE;
  if (vkCreateShaderModule(device, &mod_info, nullptr, &mod) != VK_SUCCESS) {
    return VK_NULL_HANDLE;
  }
  VkPipelineShaderStageCreateInfo stage{};
  stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  stage.module = mod;
  stage.pName = prog.compute.entry_point_name.c_str();

  VkComputePipelineCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
  info.stage = stage;
  info.layout = layout;
  VkPipeline pipe = VK_NULL_HANDLE;
  const VkResult r =
      vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipe);
  vkDestroyShaderModule(device, mod, nullptr);
  return r == VK_SUCCESS ? pipe : VK_NULL_HANDLE;
}

void runSuite(const char* suite_name, bool disable_async_compute,
              Blunder::SlangCompiler& compiler) {
  using namespace Blunder;
  using namespace Blunder::vulkan_backend;

  VulkanContext ctx;
  VulkanContextCreateInfo cinfo{};
  cinfo.window_system = nullptr;
  cinfo.enable_validation = true;
  cinfo.disable_async_compute = disable_async_compute;
  ctx.initialize(cinfo);
  ctx.resetValidationErrorCount();

  VkDebugUtilsMessengerEXT test_messenger = VK_NULL_HANDLE;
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
    create_dbg(ctx.getInstance(), &dci, nullptr, &test_messenger);
  }

  if (disable_async_compute) {
    expect_true("fallback disables dedicated compute queue",
                !ctx.hasDedicatedComputeQueue());
  }
  std::printf("[%s] device='%s' gfx_fam=%u comp_fam=%u dedicated_ac=%d\n",
              suite_name, ctx.physicalDeviceName(),
              ctx.getGraphicsQueueFamily(), ctx.getComputeQueueFamily(),
              ctx.hasDedicatedComputeQueue() ? 1 : 0);
  std::fflush(stdout);

  VulkanSync sync;
  sync.initialize(&ctx, VulkanSync::k_max_frames_in_flight);
  ctx.bindSync(&sync);

  VulkanAllocator alloc;
  alloc.initialize(&ctx);

  VulkanFrameGraphExecutor executor;
  executor.initialize(&ctx, &sync, VulkanSync::k_max_frames_in_flight);

  VulkanTransientPool transient_pool;
  transient_pool.initialize(&ctx, &alloc, VulkanSync::k_max_frames_in_flight, 4u);

  VkDevice device = ctx.getDevice();

  // Compile minimal buffer-write compute shader with frame salt push constant.
  const std::string buf_shader_path = writeTempShader(
      "fg_ac_buf_write.slang",
      "struct Push { uint salt; };\n"
      "[[vk::push_constant]] Push pc;\n"
      "RWStructuredBuffer<uint> outBuf : register(u0);\n"
      "[shader(\"compute\")][numthreads(64, 1, 1)]\n"
      "void main(uint3 tid : SV_DispatchThreadID) {\n"
      "  if (tid.x < 64) outBuf[tid.x] = tid.x * 7u + 13u + pc.salt;\n"
      "}\n");
  const auto buf_prog =
      compiler.compileComputeProgram(buf_shader_path.c_str(), "main");

  VkDescriptorSetLayoutBinding b0{};
  b0.binding = 0;
  b0.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  b0.descriptorCount = 1;
  b0.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
  VkDescriptorSetLayoutCreateInfo dsl_info{};
  dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  dsl_info.bindingCount = 1;
  dsl_info.pBindings = &b0;
  VkDescriptorSetLayout buf_dsl = VK_NULL_HANDLE;
  expect_true("create buf dsl",
              vkCreateDescriptorSetLayout(device, &dsl_info, nullptr, &buf_dsl) ==
                  VK_SUCCESS);

  VkPushConstantRange buf_pc_range{};
  buf_pc_range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
  buf_pc_range.offset = 0;
  buf_pc_range.size = sizeof(uint32_t);
  VkPipelineLayoutCreateInfo pl_info{};
  pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  pl_info.setLayoutCount = 1;
  pl_info.pSetLayouts = &buf_dsl;
  pl_info.pushConstantRangeCount = 1;
  pl_info.pPushConstantRanges = &buf_pc_range;
  VkPipelineLayout buf_pl = VK_NULL_HANDLE;
  expect_true("create buf pl",
              vkCreatePipelineLayout(device, &pl_info, nullptr, &buf_pl) ==
                  VK_SUCCESS);
  VkPipeline buf_pipe = createComputePipeline(device, buf_pl, buf_prog);
  expect_true("create buf pipeline", buf_pipe != VK_NULL_HANDLE);

  // Compile minimal image round-trip compute shader (reads src, writes dst).
  const std::string img_shader_path = writeTempShader(
      "fg_ac_img_copy.slang",
      "Texture2D<float4> srcImg : register(t0);\n"
      "RWTexture2D<float4> dstImg : register(u1);\n"
      "[shader(\"compute\")][numthreads(8, 8, 1)]\n"
      "void main(uint3 tid : SV_DispatchThreadID) {\n"
      "  if (tid.x < 8 && tid.y < 8) {\n"
      "    float4 c = srcImg.Load(int3(tid.xy, 0));\n"
      "    dstImg[tid.xy] = float4(c.b, c.g, c.r, 1.0);\n"
      "  }\n"
      "}\n");
  const auto img_prog =
      compiler.compileComputeProgram(img_shader_path.c_str(), "main");

  VkDescriptorSetLayoutBinding img_bindings[2]{};
  img_bindings[0].binding = 0;
  img_bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
  img_bindings[0].descriptorCount = 1;
  img_bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
  img_bindings[1].binding = 1;
  img_bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
  img_bindings[1].descriptorCount = 1;
  img_bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
  VkDescriptorSetLayoutCreateInfo img_dsl_info{};
  img_dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  img_dsl_info.bindingCount = 2;
  img_dsl_info.pBindings = img_bindings;
  VkDescriptorSetLayout img_dsl = VK_NULL_HANDLE;
  expect_true("create img dsl",
              vkCreateDescriptorSetLayout(device, &img_dsl_info, nullptr,
                                          &img_dsl) == VK_SUCCESS);

  VkPipelineLayoutCreateInfo img_pl_info{};
  img_pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  img_pl_info.setLayoutCount = 1;
  img_pl_info.pSetLayouts = &img_dsl;
  VkPipelineLayout img_pl = VK_NULL_HANDLE;
  expect_true("create img pl",
              vkCreatePipelineLayout(device, &img_pl_info, nullptr, &img_pl) ==
                  VK_SUCCESS);
  VkPipeline img_pipe = createComputePipeline(device, img_pl, img_prog);
  expect_true("create img pipeline", img_pipe != VK_NULL_HANDLE);

  // Compile minimal image fill compute shader (writes push-constant RGBA8).
  const std::string fill_shader_path = writeTempShader(
      "fg_ac_img_fill.slang",
      "struct Push { uint r; uint g; uint b; uint a; };\n"
      "[[vk::push_constant]] Push pc;\n"
      "RWTexture2D<float4> dstImg : register(u0);\n"
      "[shader(\"compute\")][numthreads(8, 8, 1)]\n"
      "void main(uint3 tid : SV_DispatchThreadID) {\n"
      "  if (tid.x < 8 && tid.y < 8) {\n"
      "    dstImg[tid.xy] = float4(pc.r, pc.g, pc.b, pc.a) / 255.0;\n"
      "  }\n"
      "}\n");
  const auto fill_prog =
      compiler.compileComputeProgram(fill_shader_path.c_str(), "main");

  VkDescriptorSetLayoutBinding fill_binding{};
  fill_binding.binding = 0;
  fill_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
  fill_binding.descriptorCount = 1;
  fill_binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
  VkDescriptorSetLayoutCreateInfo fill_dsl_info{};
  fill_dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  fill_dsl_info.bindingCount = 1;
  fill_dsl_info.pBindings = &fill_binding;
  VkDescriptorSetLayout fill_dsl = VK_NULL_HANDLE;
  expect_true("create fill dsl",
              vkCreateDescriptorSetLayout(device, &fill_dsl_info, nullptr,
                                          &fill_dsl) == VK_SUCCESS);

  VkPushConstantRange fill_pc_range{};
  fill_pc_range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
  fill_pc_range.offset = 0;
  fill_pc_range.size = 4u * sizeof(uint32_t);
  VkPipelineLayoutCreateInfo fill_pl_info{};
  fill_pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  fill_pl_info.setLayoutCount = 1;
  fill_pl_info.pSetLayouts = &fill_dsl;
  fill_pl_info.pushConstantRangeCount = 1;
  fill_pl_info.pPushConstantRanges = &fill_pc_range;
  VkPipelineLayout fill_pl = VK_NULL_HANDLE;
  expect_true("create fill pl",
              vkCreatePipelineLayout(device, &fill_pl_info, nullptr,
                                     &fill_pl) == VK_SUCCESS);
  VkPipeline fill_pipe = createComputePipeline(device, fill_pl, fill_prog);
  expect_true("create fill pipeline", fill_pipe != VK_NULL_HANDLE);

  VkDescriptorPoolSize pool_sizes[3]{};
  pool_sizes[0] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4};
  pool_sizes[1] = {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 4};
  pool_sizes[2] = {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 8};
  VkDescriptorPoolCreateInfo dp_info{};
  dp_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  dp_info.maxSets = 12;
  dp_info.poolSizeCount = 3;
  dp_info.pPoolSizes = pool_sizes;
  VkDescriptorPool desc_pool = VK_NULL_HANDLE;
  expect_true("create desc pool",
              vkCreateDescriptorPool(device, &dp_info, nullptr, &desc_pool) ==
                  VK_SUCCESS);

  VkDescriptorSetAllocateInfo ds_alloc{};
  ds_alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  ds_alloc.descriptorPool = desc_pool;
  ds_alloc.descriptorSetCount = 1;
  ds_alloc.pSetLayouts = &buf_dsl;
  VkDescriptorSet buf_ds = VK_NULL_HANDLE;
  vkAllocateDescriptorSets(device, &ds_alloc, &buf_ds);

  ds_alloc.pSetLayouts = &img_dsl;
  VkDescriptorSet img_ds = VK_NULL_HANDLE;
  vkAllocateDescriptorSets(device, &ds_alloc, &img_ds);

  constexpr uint32_t k_elem_count = 64;
  constexpr VkDeviceSize k_buf_bytes = k_elem_count * sizeof(uint32_t);
  constexpr uint32_t k_fif = VulkanSync::k_max_frames_in_flight;
  VulkanBuffer storage_buf;
  storage_buf.create(&alloc, k_buf_bytes,
                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                         VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                         VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VMA_MEMORY_USAGE_GPU_ONLY);
  VulkanBuffer buf_readback;
  buf_readback.create(&alloc, k_buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VMA_MEMORY_USAGE_GPU_TO_CPU);

  VulkanBuffer conc_buf[k_fif]{};
  VulkanBuffer conc_rb[k_fif]{};
  VkDescriptorSet conc_ds[k_fif]{};
  for (uint32_t s = 0; s < k_fif; ++s) {
    conc_buf[s].createConcurrent(
        &alloc, k_buf_bytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
            VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VMA_MEMORY_USAGE_GPU_ONLY, ctx.getGraphicsQueueFamily(),
        ctx.getComputeQueueFamily());
    conc_rb[s].create(&alloc, k_buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                      VMA_MEMORY_USAGE_GPU_TO_CPU);
    ds_alloc.pSetLayouts = &buf_dsl;
    vkAllocateDescriptorSets(device, &ds_alloc, &conc_ds[s]);
    VkDescriptorBufferInfo cbi{conc_buf[s].getBuffer(), 0, k_buf_bytes};
    VkWriteDescriptorSet cbw{};
    cbw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    cbw.dstSet = conc_ds[s];
    cbw.dstBinding = 0;
    cbw.descriptorCount = 1;
    cbw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    cbw.pBufferInfo = &cbi;
    vkUpdateDescriptorSets(device, 1, &cbw, 0, nullptr);
  }

  VkDescriptorBufferInfo bi{storage_buf.getBuffer(), 0, k_buf_bytes};
  VkWriteDescriptorSet bw{};
  bw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  bw.dstSet = buf_ds;
  bw.dstBinding = 0;
  bw.descriptorCount = 1;
  bw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
  bw.pBufferInfo = &bi;
  vkUpdateDescriptorSets(device, 1, &bw, 0, nullptr);

  auto createImg = [&](VkImage& img, VmaAllocation& vma_alloc,
                       VkImageView& view, VkImageUsageFlags usage) {
    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.extent = {8, 8, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    vmaCreateImage(alloc.getAllocator(), &info, &ai, &img, &vma_alloc, nullptr);
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCreateImageView(device, &vi, nullptr, &view);
  };

  VkImage src_img[k_fif]{};
  VkImage dst_img[k_fif]{};
  VmaAllocation src_alloc[k_fif]{};
  VmaAllocation dst_alloc[k_fif]{};
  VkImageView src_view[k_fif]{};
  VkImageView dst_view[k_fif]{};
  constexpr VkDeviceSize k_img_bytes = 8 * 8 * 4;
  VulkanBuffer img_readback[k_fif]{};
  VkDescriptorSet img_ds_slots[k_fif]{};
  for (uint32_t s = 0; s < k_fif; ++s) {
    createImg(src_img[s], src_alloc[s], src_view[s],
              VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    createImg(dst_img[s], dst_alloc[s], dst_view[s],
              VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    img_readback[s].create(&alloc, k_img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                           VMA_MEMORY_USAGE_GPU_TO_CPU);
    if (s == 0) {
      img_ds_slots[s] = img_ds;
    } else {
      ds_alloc.pSetLayouts = &img_dsl;
      vkAllocateDescriptorSets(device, &ds_alloc, &img_ds_slots[s]);
    }
    VkDescriptorImageInfo ii_src{VK_NULL_HANDLE, src_view[s],
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo ii_dst{VK_NULL_HANDLE, dst_view[s],
                                 VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet iw[2]{};
    iw[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    iw[0].dstSet = img_ds_slots[s];
    iw[0].dstBinding = 0;
    iw[0].descriptorCount = 1;
    iw[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    iw[0].pImageInfo = &ii_src;
    iw[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    iw[1].dstSet = img_ds_slots[s];
    iw[1].dstBinding = 1;
    iw[1].descriptorCount = 1;
    iw[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    iw[1].pImageInfo = &ii_dst;
    vkUpdateDescriptorSets(device, 2, iw, 0, nullptr);
  }

  // Test 1a: Exclusive Buffer QFOT AC -> G + readback.
  {
    FrameGraph g;
    GraphBuilder b(g);
    VulkanImportedGpuBuffer ext_storage;
    VulkanImportedGpuBuffer ext_readback;
    ext_storage.bind(storage_buf.getBuffer(), k_buf_bytes);
    ext_readback.bind(buf_readback.getBuffer(), k_buf_bytes);
    const auto h_buf = b.importExternal(
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc(), &ext_storage, "buf");
    const auto h_rb = b.importExternal(
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc(), &ext_readback, "rb");

    const uint32_t salt = 100u;
    const auto p_ac =
        b.addPass("ac_write_buf", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac, h_buf, FrameGraphUsage::Storage);
    b.setExecute(p_ac, [&](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, buf_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, buf_pl, 0, 1,
                              &buf_ds, 0, nullptr);
      vkCmdPushConstants(cmd, buf_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                         sizeof(uint32_t), &salt);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    const auto p_g = b.addPass("g_copy_buf", FrameGraphQueueKind::Graphics);
    b.read(p_g, h_buf, FrameGraphUsage::TransferSrc);
    b.write(p_g, h_rb, FrameGraphUsage::TransferDst);
    b.markSink(p_g);
    b.setExecute(p_g, [&](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferCopy c{0, 0, k_buf_bytes};
      vkCmdCopyBuffer(cmd, storage_buf.getBuffer(), buf_readback.getBuffer(), 1,
                      &c);
    });

    expect_true("buf compile", g.compile({ctx.hasDedicatedComputeQueue()}).ok);
    expect_true("buf alloc", transient_pool.allocateGraph(g, 0).ok);
    expect_true("buf plan", g.planBarriers().ok);
    executor.beginFrame(0);
    VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
    params.frame_slot = 0;
    const auto res = executor.executeAndSubmit(g, params);
    expect_true("buf executeAndSubmit", res.ok);
    if (ctx.hasDedicatedComputeQueue()) {
      expect_true("dedicated buf compute_submissions > 0",
                  res.compute_submissions > 0);
    } else {
      expect_true("fallback compute_submissions == 0",
                  res.compute_submissions == 0);
    }
    sync.setSlotValue(0, res.final_graphics_timeline);
    sync.setComputeSlotValue(0, res.final_compute_timeline);
    transient_pool.notifySubmitted(res.final_graphics_timeline,
                                   res.final_compute_timeline);
    expect_true("buf waitSlot", sync.waitSlot(0, UINT64_MAX) == VK_SUCCESS);

    uint32_t data[k_elem_count]{};
    expect_true("buf download", buf_readback.download(data, k_buf_bytes));
    bool match = true;
    for (uint32_t i = 0; i < k_elem_count; ++i) {
      if (data[i] != i * 7u + 13u + salt) {
        match = false;
        break;
      }
    }
    expect_true("buf pattern match", match);
  }

  // Test 1b: CONCURRENT Buffer multi-frame FIF=2 6-frame loop (P1-2 / P1-5).
  for (uint32_t frame = 0; frame < 6; ++frame) {
    const uint32_t slot = frame % k_fif;
    expect_true("conc loop waitSlot",
                sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
    transient_pool.beginFrame(slot, sync.slotValue(slot),
                              sync.computeSlotValue(slot));
    executor.beginFrame(slot);

    FrameGraph g;
    GraphBuilder b(g);
    VulkanImportedGpuBuffer ext_c, ext_crb;
    ext_c.bind(conc_buf[slot].getBuffer(), k_buf_bytes);
    ext_crb.bind(conc_rb[slot].getBuffer(), k_buf_bytes);
    const auto h_c = b.importExternal(
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc(), &ext_c, "conc_buf",
        /*concurrent_queues=*/true);
    const auto h_crb = b.importExternal(
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc(), &ext_crb,
        "conc_rb");

    const uint32_t salt = (frame + 1u) * 1000u;
    const auto p_ac =
        b.addPass("ac_write_conc", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac, h_c, FrameGraphUsage::Storage);
    b.setExecute(p_ac, [&, slot, salt](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, buf_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, buf_pl, 0, 1,
                              &conc_ds[slot], 0, nullptr);
      vkCmdPushConstants(cmd, buf_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                         sizeof(uint32_t), &salt);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    const auto p_g = b.addPass("g_copy_conc", FrameGraphQueueKind::Graphics);
    b.read(p_g, h_c, FrameGraphUsage::TransferSrc);
    b.write(p_g, h_crb, FrameGraphUsage::TransferDst);
    b.markSink(p_g);
    b.setExecute(p_g, [&, slot](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferCopy c{0, 0, k_buf_bytes};
      vkCmdCopyBuffer(cmd, conc_buf[slot].getBuffer(),
                      conc_rb[slot].getBuffer(), 1, &c);
    });

    expect_true("conc compile", g.compile({ctx.hasDedicatedComputeQueue()}).ok);
    expect_true("conc alloc", transient_pool.allocateGraph(g, slot).ok);
    expect_true("conc plan", g.planBarriers().ok);
    VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
    params.frame_slot = slot;
    const auto res = executor.executeAndSubmit(g, params);
    expect_true("conc executeAndSubmit", res.ok);
    if (ctx.hasDedicatedComputeQueue()) {
      expect_true("dedicated conc compute_submissions > 0",
                  res.compute_submissions > 0);
    }
    sync.setSlotValue(slot, res.final_graphics_timeline);
    sync.setComputeSlotValue(slot, res.final_compute_timeline);
    transient_pool.notifySubmitted(res.final_graphics_timeline,
                                   res.final_compute_timeline);
    expect_true("conc waitSlot", sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);

    uint32_t data[k_elem_count]{};
    expect_true("conc download", conc_rb[slot].download(data, k_buf_bytes));
    bool match = true;
    for (uint32_t i = 0; i < k_elem_count; ++i) {
      if (data[i] != i * 7u + 13u + salt) {
        match = false;
        break;
      }
    }
    expect_true("conc pattern match per frame", match);
  }

  // Test 2: Image round-trip QFOT G -> AC -> G + per-frame varying color readback (P1-5).
  for (uint32_t frame = 0; frame < 6; ++frame) {
    const uint32_t slot = frame % VulkanSync::k_max_frames_in_flight;
    expect_true("loop waitSlot", sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
    transient_pool.beginFrame(slot, sync.slotValue(slot),
                              sync.computeSlotValue(slot));
    executor.beginFrame(slot);

    const uint8_t r8 = static_cast<uint8_t>(40u + frame * 35u);
    const uint8_t g8 = static_cast<uint8_t>(20u + frame * 20u);
    const uint8_t b8 = static_cast<uint8_t>(200u - frame * 25u);

    FrameGraph g;
    GraphBuilder b(g);
    VulkanImportedGpuTexture ext_src, ext_dst;
    VulkanImportedGpuBuffer ext_rb;
    ext_src.bind(src_img[slot], src_view[slot], VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_ASPECT_COLOR_BIT);
    ext_dst.bind(dst_img[slot], dst_view[slot], VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_ASPECT_COLOR_BIT);
    ext_rb.bind(img_readback[slot].getBuffer(), k_img_bytes);
    FrameGraphResourceDesc idesc{};
    idesc.format = FrameGraphFormat::R8G8B8A8_UNORM;
    idesc.width = 8;
    idesc.height = 8;
    idesc.depth = 1;
    idesc.sample_count = 1;
    idesc.mip_count = 1;
    idesc.array_layers = 1;

    const auto h_src = b.importExternal(idesc, &ext_src, "src");
    const auto h_dst = b.importExternal(idesc, &ext_dst, "dst");
    const auto h_rb = b.importExternal(
        FrameGraphBufferDesc{k_img_bytes}.toResourceDesc(), &ext_rb, "rb");

    const auto p_clear = b.addPass("g_clear", FrameGraphQueueKind::Graphics);
    b.write(p_clear, h_src, FrameGraphUsage::TransferDst);
    b.setExecute(p_clear, [&, slot, r8, g8, b8](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkImageMemoryBarrier pre{};
      pre.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      pre.srcAccessMask = 0;
      pre.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      pre.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      pre.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      pre.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.image = src_img[slot];
      pre.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &pre);
      VkClearColorValue c{};
      c.float32[0] = static_cast<float>(r8) / 255.0f;
      c.float32[1] = static_cast<float>(g8) / 255.0f;
      c.float32[2] = static_cast<float>(b8) / 255.0f;
      c.float32[3] = 1.0f;
      VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdClearColorImage(cmd, src_img[slot],
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &r);
    });

    const auto p_swizzle =
        b.addPass("ac_swizzle", FrameGraphQueueKind::AsyncCompute);
    b.read(p_swizzle, h_src, FrameGraphUsage::Sampled);
    b.write(p_swizzle, h_dst, FrameGraphUsage::Storage);
    b.setExecute(p_swizzle, [&, slot](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkImageMemoryBarrier pre{};
      pre.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      pre.srcAccessMask = 0;
      pre.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      pre.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      pre.newLayout = VK_IMAGE_LAYOUT_GENERAL;
      pre.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.image = dst_img[slot];
      pre.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                           0, nullptr, 1, &pre);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, img_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, img_pl, 0, 1,
                              &img_ds_slots[slot], 0, nullptr);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    const auto p_copy = b.addPass("g_readback", FrameGraphQueueKind::Graphics);
    b.read(p_copy, h_dst, FrameGraphUsage::TransferSrc);
    b.write(p_copy, h_rb, FrameGraphUsage::TransferDst);
    b.markSink(p_copy);
    b.setExecute(p_copy, [&, slot](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferImageCopy r{};
      r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      r.imageExtent = {8, 8, 1};
      vkCmdCopyImageToBuffer(cmd, dst_img[slot],
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             img_readback[slot].getBuffer(), 1, &r);
    });

    expect_true("img compile", g.compile({ctx.hasDedicatedComputeQueue()}).ok);
    expect_true("img alloc", transient_pool.allocateGraph(g, slot).ok);
    expect_true("img plan", g.planBarriers().ok);
    VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
    params.frame_slot = slot;
    const auto res = executor.executeAndSubmit(g, params);
    expect_true("img executeAndSubmit", res.ok);
    if (ctx.hasDedicatedComputeQueue()) {
      expect_true("dedicated img compute_submissions > 0",
                  res.compute_submissions > 0);
    }
    sync.setSlotValue(slot, res.final_graphics_timeline);
    sync.setComputeSlotValue(slot, res.final_compute_timeline);
    transient_pool.notifySubmitted(res.final_graphics_timeline,
                                   res.final_compute_timeline);
    expect_true("img waitSlot", sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
    uint8_t px[k_img_bytes]{};
    expect_true("img download", img_readback[slot].download(px, k_img_bytes));
    // Swizzled (r8, g8, b8, 255) -> (b8, g8, r8, 255).
    expect_true("img pixel swizzled per frame",
                px[0] == b8 && px[1] == g8 && px[2] == r8 && px[3] == 255);
  }

  // Test 3: CONCURRENT Image initialized on Graphics, written by AsyncCompute
  // via UNDEFINED->GENERAL (VK_QUEUE_FAMILY_IGNORED), read by Graphics, and
  // reused across 6 frames (FIF=2) — mirroring volumetric_fog.integrated and
  // VRS rate_image.
  VkImage conc_img[k_fif]{};
  VmaAllocation conc_img_alloc[k_fif]{};
  VkImageView conc_img_view[k_fif]{};
  VulkanBuffer conc_img_rb[k_fif]{};
  VkDescriptorSet conc_img_ds[k_fif]{};
  const uint32_t conc_qfs[2] = {ctx.getGraphicsQueueFamily(),
                                ctx.getComputeQueueFamily()};
  const bool use_conc_img =
      ctx.hasDedicatedComputeQueue() && conc_qfs[0] != conc_qfs[1];
  for (uint32_t s = 0; s < k_fif; ++s) {
    VkImageCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_R8G8B8A8_UNORM;
    info.extent = {8, 8, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_STORAGE_BIT |
                 VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                 VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (use_conc_img) {
      info.sharingMode = VK_SHARING_MODE_CONCURRENT;
      info.queueFamilyIndexCount = 2;
      info.pQueueFamilyIndices = conc_qfs;
    } else {
      info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    vmaCreateImage(alloc.getAllocator(), &info, &ai, &conc_img[s],
                   &conc_img_alloc[s], nullptr);
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = conc_img[s];
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCreateImageView(device, &vi, nullptr, &conc_img_view[s]);
    conc_img_rb[s].create(&alloc, k_img_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VMA_MEMORY_USAGE_GPU_TO_CPU);
    ds_alloc.pSetLayouts = &fill_dsl;
    vkAllocateDescriptorSets(device, &ds_alloc, &conc_img_ds[s]);
    VkDescriptorImageInfo ii_dst{VK_NULL_HANDLE, conc_img_view[s],
                                 VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet iw{};
    iw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    iw.dstSet = conc_img_ds[s];
    iw.dstBinding = 0;
    iw.descriptorCount = 1;
    iw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    iw.pImageInfo = &ii_dst;
    vkUpdateDescriptorSets(device, 1, &iw, 0, nullptr);
  }
  {
    VkCommandBuffer init_cmd = ctx.beginImmediateCommands();
    VkClearColorValue zero{};
    VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    for (uint32_t s = 0; s < k_fif; ++s) {
      VkImageMemoryBarrier pre{};
      pre.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      pre.srcAccessMask = 0;
      pre.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      pre.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      pre.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      pre.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.image = conc_img[s];
      pre.subresourceRange = r;
      vkCmdPipelineBarrier(init_cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &pre);
      vkCmdClearColorImage(init_cmd, conc_img[s],
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &r);
      VkImageMemoryBarrier post = pre;
      post.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
      post.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      post.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      post.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      vkCmdPipelineBarrier(init_cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &post);
    }
    ctx.endImmediateCommands(init_cmd);
  }
  for (uint32_t frame = 0; frame < 6; ++frame) {
    const uint32_t slot = frame % k_fif;
    expect_true("conc_img loop waitSlot",
                sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
    transient_pool.beginFrame(slot, sync.slotValue(slot),
                              sync.computeSlotValue(slot));
    executor.beginFrame(slot);

    const uint32_t pc[4] = {
        30u + frame * 32u,
        15u + frame * 25u,
        220u - frame * 30u,
        255u,
    };

    FrameGraph g;
    GraphBuilder b(g);
    VulkanImportedGpuTexture ext_conc;
    VulkanImportedGpuBuffer ext_rb;
    ext_conc.bind(conc_img[slot], conc_img_view[slot], VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_ASPECT_COLOR_BIT);
    ext_rb.bind(conc_img_rb[slot].getBuffer(), k_img_bytes);
    FrameGraphResourceDesc idesc{};
    idesc.format = FrameGraphFormat::R8G8B8A8_UNORM;
    idesc.width = 8;
    idesc.height = 8;
    idesc.depth = 1;
    idesc.sample_count = 1;
    idesc.mip_count = 1;
    idesc.array_layers = 1;

    const auto h_conc = b.importExternal(idesc, &ext_conc, "conc_img",
                                         /*concurrent_queues=*/true);
    const auto h_rb = b.importExternal(
        FrameGraphBufferDesc{k_img_bytes}.toResourceDesc(), &ext_rb, "rb");

    const auto p_ac =
        b.addPass("ac_fill_conc_img", FrameGraphQueueKind::AsyncCompute);
    b.write(p_ac, h_conc, FrameGraphUsage::Storage);
    b.setExecute(p_ac, [&, slot, pc](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkImageMemoryBarrier pre{};
      pre.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      pre.srcAccessMask = 0;
      pre.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      pre.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      pre.newLayout = VK_IMAGE_LAYOUT_GENERAL;
      pre.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      pre.image = conc_img[slot];
      pre.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                           0, nullptr, 1, &pre);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fill_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, fill_pl, 0,
                              1, &conc_img_ds[slot], 0, nullptr);
      vkCmdPushConstants(cmd, fill_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                         sizeof(pc), pc);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    const auto p_copy =
        b.addPass("g_readback_conc_img", FrameGraphQueueKind::Graphics);
    b.read(p_copy, h_conc, FrameGraphUsage::TransferSrc);
    b.write(p_copy, h_rb, FrameGraphUsage::TransferDst);
    b.markSink(p_copy);
    b.setExecute(p_copy, [&, slot](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferImageCopy r{};
      r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      r.imageExtent = {8, 8, 1};
      vkCmdCopyImageToBuffer(cmd, conc_img[slot],
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             conc_img_rb[slot].getBuffer(), 1, &r);
    });

    expect_true("conc_img compile", g.compile({ctx.hasDedicatedComputeQueue()}).ok);
    expect_true("conc_img alloc", transient_pool.allocateGraph(g, slot).ok);
    expect_true("conc_img plan", g.planBarriers().ok);
    bool conc_img_qfot = false;
    for (const auto& bar : g.barriers()) {
      if (bar.resource.index == h_conc.index &&
          bar.qfot != FrameGraphQfotKind::None) {
        conc_img_qfot = true;
      }
    }
    expect_true("conc_img emits zero QFOT", !conc_img_qfot);
    VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
    params.frame_slot = slot;
    const auto res = executor.executeAndSubmit(g, params);
    expect_true("conc_img executeAndSubmit", res.ok);
    if (ctx.hasDedicatedComputeQueue()) {
      expect_true("dedicated conc_img compute_submissions > 0",
                  res.compute_submissions > 0);
    }
    sync.setSlotValue(slot, res.final_graphics_timeline);
    sync.setComputeSlotValue(slot, res.final_compute_timeline);
    transient_pool.notifySubmitted(res.final_graphics_timeline,
                                   res.final_compute_timeline);
    expect_true("conc_img waitSlot",
                sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
    uint8_t px[k_img_bytes]{};
    expect_true("conc_img download",
                conc_img_rb[slot].download(px, k_img_bytes));
    expect_true("conc_img pixel match per frame",
                px[0] == static_cast<uint8_t>(pc[0]) &&
                    px[1] == static_cast<uint8_t>(pc[1]) &&
                    px[2] == static_cast<uint8_t>(pc[2]) &&
                    px[3] == static_cast<uint8_t>(pc[3]));
  }

  vkDeviceWaitIdle(device);
  expect_true("zero validation errors", ctx.validationErrorCount() == 0);

  for (uint32_t s = 0; s < k_fif; ++s) {
    vkDestroyImageView(device, conc_img_view[s], nullptr);
    vmaDestroyImage(alloc.getAllocator(), conc_img[s], conc_img_alloc[s]);
    conc_img_rb[s].destroy();
    conc_rb[s].destroy();
    conc_buf[s].destroy();
    vkDestroyImageView(device, src_view[s], nullptr);
    vmaDestroyImage(alloc.getAllocator(), src_img[s], src_alloc[s]);
    vkDestroyImageView(device, dst_view[s], nullptr);
    vmaDestroyImage(alloc.getAllocator(), dst_img[s], dst_alloc[s]);
    img_readback[s].destroy();
  }
  buf_readback.destroy();
  storage_buf.destroy();
  vkDestroyDescriptorPool(device, desc_pool, nullptr);
  vkDestroyPipeline(device, fill_pipe, nullptr);
  vkDestroyPipelineLayout(device, fill_pl, nullptr);
  vkDestroyDescriptorSetLayout(device, fill_dsl, nullptr);
  vkDestroyPipeline(device, img_pipe, nullptr);
  vkDestroyPipelineLayout(device, img_pl, nullptr);
  vkDestroyDescriptorSetLayout(device, img_dsl, nullptr);
  vkDestroyPipeline(device, buf_pipe, nullptr);
  vkDestroyPipelineLayout(device, buf_pl, nullptr);
  vkDestroyDescriptorSetLayout(device, buf_dsl, nullptr);
  if (destroy_dbg && test_messenger != VK_NULL_HANDLE) {
    destroy_dbg(ctx.getInstance(), test_messenger, nullptr);
  }
  transient_pool.shutdown();
  executor.shutdown();
  alloc.shutdown();
  sync.shutdown();
  ctx.shutdown();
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
    std::fprintf(stderr, "%d FAIL\n", g_failures);
    return 1;
  }
  std::printf("vulkan_async_compute_test OK\n");
  return 0;
}
