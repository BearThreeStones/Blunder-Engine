#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <vulkan/vulkan.h>

#include "runtime/core/log/log_system.h"
#include "runtime/function/global/global_context.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/frame_graph/frame_graph.h"
#include "runtime/function/render/slang/slang_compiler.h"
#include "runtime/function/render/vulkan/vulkan_allocator.h"
#include "runtime/function/render/vulkan/vulkan_buffer.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan/vulkan_sync.h"
#include "runtime/function/render/vulkan_backend/i_vulkan_gpu_resource.h"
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
      std::filesystem::temp_directory_path() / "blunder_fg_slice4_tests";
  std::filesystem::create_directories(dir);
  const std::filesystem::path path = dir / name;
  std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
  ofs << source;
  ofs.close();
  return path.string();
}

VkPipeline createComputePipeline(
    VkDevice device, VkPipelineLayout layout,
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

uint32_t expectedPassElem(uint32_t pass_id, uint32_t elem, uint32_t salt) {
  return (pass_id + 1u) * 1000u + elem * 7u + salt;
}

uint32_t expectedSum8(uint32_t elem, uint32_t salt) {
  uint32_t total = 0u;
  for (uint32_t k = 0; k < 8u; ++k) {
    total += expectedPassElem(k, elem, salt);
  }
  return total;
}

uint32_t expectedMixedElem(uint32_t elem, uint32_t salt) {
  uint32_t total = 0u;
  for (uint32_t k = 0; k < 3u; ++k) {
    total += expectedPassElem(k, elem, salt);
  }
  // img0 cleared to (0.5, 0, 0, 1) -> ~128, img1 cleared to (0, 0.25, 0, 1) -> ~64
  total += 128u + 64u;
  return total;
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

  std::printf("[%s] device='%s' gfx_fam=%u comp_fam=%u dedicated_ac=%d\n",
              suite_name, ctx.physicalDeviceName(),
              ctx.getGraphicsQueueFamily(), ctx.getComputeQueueFamily(),
              ctx.hasDedicatedComputeQueue() ? 1 : 0);
  std::fflush(stdout);

  constexpr uint32_t k_fif = VulkanSync::k_max_frames_in_flight;
  constexpr uint32_t k_elem_count = 64u;
  constexpr VkDeviceSize k_buf_bytes = k_elem_count * sizeof(uint32_t);
  constexpr uint32_t k_worker_count = 4u;

  JobSystem jobs;
  jobs.initialize(k_worker_count);
  JobSystem jobs_zero;
  jobs_zero.initialize(0u);

  VulkanSync sync;
  sync.initialize(&ctx, k_fif);
  ctx.bindSync(&sync);

  VulkanAllocator alloc;
  alloc.initialize(&ctx);

  VulkanFrameGraphExecutor executor;
  executor.initialize(&ctx, &sync, k_fif, &jobs);

  VulkanFrameGraphExecutor executor_null;
  executor_null.initialize(&ctx, &sync, k_fif, nullptr);

  VulkanFrameGraphExecutor executor_zero;
  executor_zero.initialize(&ctx, &sync, k_fif, &jobs_zero);

  VulkanTransientPool transient_pool;
  transient_pool.initialize(&ctx, &alloc, k_fif, 4u);

  VkDevice device = ctx.getDevice();

  // Shader 1: write single buffer with (pass_id, salt).
  const std::string write_path = writeTempShader(
      "fg_par_write.slang",
      "struct Push { uint pass_id; uint salt; };\n"
      "[[vk::push_constant]] Push pc;\n"
      "RWStructuredBuffer<uint> outBuf : register(u0);\n"
      "[shader(\"compute\")][numthreads(64, 1, 1)]\n"
      "void main(uint3 tid : SV_DispatchThreadID) {\n"
      "  if (tid.x < 64) {\n"
      "    outBuf[tid.x] = (pc.pass_id + 1u) * 1000u + tid.x * 7u + pc.salt;\n"
      "  }\n"
      "}\n");
  const auto write_prog =
      compiler.compileComputeProgram(write_path.c_str(), "main");

  // Shader 2: sum 8 input buffers into outBuf.
  const std::string sum8_path = writeTempShader(
      "fg_par_sum8.slang",
      "StructuredBuffer<uint> in0 : register(t0);\n"
      "StructuredBuffer<uint> in1 : register(t1);\n"
      "StructuredBuffer<uint> in2 : register(t2);\n"
      "StructuredBuffer<uint> in3 : register(t3);\n"
      "StructuredBuffer<uint> in4 : register(t4);\n"
      "StructuredBuffer<uint> in5 : register(t5);\n"
      "StructuredBuffer<uint> in6 : register(t6);\n"
      "StructuredBuffer<uint> in7 : register(t7);\n"
      "RWStructuredBuffer<uint> outBuf : register(u8);\n"
      "[shader(\"compute\")][numthreads(64, 1, 1)]\n"
      "void main(uint3 tid : SV_DispatchThreadID) {\n"
      "  if (tid.x < 64) {\n"
      "    uint s = in0[tid.x] + in1[tid.x] + in2[tid.x] + in3[tid.x] +\n"
      "             in4[tid.x] + in5[tid.x] + in6[tid.x] + in7[tid.x];\n"
      "    outBuf[tid.x] = s;\n"
      "  }\n"
      "}\n");
  const auto sum8_prog =
      compiler.compileComputeProgram(sum8_path.c_str(), "main");

  // Shader 3: combine 3 AC buffers + 2 Graphics cleared images.
  const std::string mix_path = writeTempShader(
      "fg_par_mix.slang",
      "StructuredBuffer<uint> ac0 : register(t0);\n"
      "StructuredBuffer<uint> ac1 : register(t1);\n"
      "StructuredBuffer<uint> ac2 : register(t2);\n"
      "Texture2D<float4> g0 : register(t3);\n"
      "Texture2D<float4> g1 : register(t4);\n"
      "RWStructuredBuffer<uint> outBuf : register(u5);\n"
      "[shader(\"compute\")][numthreads(64, 1, 1)]\n"
      "void main(uint3 tid : SV_DispatchThreadID) {\n"
      "  if (tid.x < 64) {\n"
      "    float4 c0 = g0.Load(int3(0, 0, 0));\n"
      "    float4 c1 = g1.Load(int3(0, 0, 0));\n"
      "    uint b0 = uint(c0.r * 255.0 + 0.5);\n"
      "    uint b1 = uint(c1.g * 255.0 + 0.5);\n"
      "    outBuf[tid.x] = ac0[tid.x] + ac1[tid.x] + ac2[tid.x] + b0 + b1;\n"
      "  }\n"
      "}\n");
  const auto mix_prog =
      compiler.compileComputeProgram(mix_path.c_str(), "main");

  // Layouts & pipelines.
  VkDescriptorSetLayoutBinding w_bind{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                                      VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo w_dsl_info{};
  w_dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  w_dsl_info.bindingCount = 1;
  w_dsl_info.pBindings = &w_bind;
  VkDescriptorSetLayout w_dsl = VK_NULL_HANDLE;
  expect_true("create w_dsl",
              vkCreateDescriptorSetLayout(device, &w_dsl_info, nullptr,
                                          &w_dsl) == VK_SUCCESS);

  VkPushConstantRange w_pc{VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           2u * sizeof(uint32_t)};
  VkPipelineLayoutCreateInfo w_pl_info{};
  w_pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  w_pl_info.setLayoutCount = 1;
  w_pl_info.pSetLayouts = &w_dsl;
  w_pl_info.pushConstantRangeCount = 1;
  w_pl_info.pPushConstantRanges = &w_pc;
  VkPipelineLayout w_pl = VK_NULL_HANDLE;
  expect_true("create w_pl",
              vkCreatePipelineLayout(device, &w_pl_info, nullptr, &w_pl) ==
                  VK_SUCCESS);
  VkPipeline w_pipe = createComputePipeline(device, w_pl, write_prog);
  expect_true("create w_pipe", w_pipe != VK_NULL_HANDLE);

  VkDescriptorSetLayoutBinding s_binds[9]{};
  for (uint32_t i = 0; i < 9u; ++i) {
    s_binds[i].binding = i;
    s_binds[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    s_binds[i].descriptorCount = 1;
    s_binds[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
  }
  VkDescriptorSetLayoutCreateInfo s_dsl_info{};
  s_dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  s_dsl_info.bindingCount = 9;
  s_dsl_info.pBindings = s_binds;
  VkDescriptorSetLayout s_dsl = VK_NULL_HANDLE;
  expect_true("create s_dsl",
              vkCreateDescriptorSetLayout(device, &s_dsl_info, nullptr,
                                          &s_dsl) == VK_SUCCESS);
  VkPipelineLayoutCreateInfo s_pl_info{};
  s_pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  s_pl_info.setLayoutCount = 1;
  s_pl_info.pSetLayouts = &s_dsl;
  VkPipelineLayout s_pl = VK_NULL_HANDLE;
  expect_true("create s_pl",
              vkCreatePipelineLayout(device, &s_pl_info, nullptr, &s_pl) ==
                  VK_SUCCESS);
  VkPipeline s_pipe = createComputePipeline(device, s_pl, sum8_prog);
  expect_true("create s_pipe", s_pipe != VK_NULL_HANDLE);

  VkDescriptorSetLayoutBinding m_binds[6]{};
  for (uint32_t i = 0; i < 3u; ++i) {
    m_binds[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                  VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  for (uint32_t i = 3; i < 5u; ++i) {
    m_binds[i] = {i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                  VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  m_binds[5] = {5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo m_dsl_info{};
  m_dsl_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  m_dsl_info.bindingCount = 6;
  m_dsl_info.pBindings = m_binds;
  VkDescriptorSetLayout m_dsl = VK_NULL_HANDLE;
  expect_true("create m_dsl",
              vkCreateDescriptorSetLayout(device, &m_dsl_info, nullptr,
                                          &m_dsl) == VK_SUCCESS);
  VkPipelineLayoutCreateInfo m_pl_info{};
  m_pl_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  m_pl_info.setLayoutCount = 1;
  m_pl_info.pSetLayouts = &m_dsl;
  VkPipelineLayout m_pl = VK_NULL_HANDLE;
  expect_true("create m_pl",
              vkCreatePipelineLayout(device, &m_pl_info, nullptr, &m_pl) ==
                  VK_SUCCESS);
  VkPipeline m_pipe = createComputePipeline(device, m_pl, mix_prog);
  expect_true("create m_pipe", m_pipe != VK_NULL_HANDLE);

  VkDescriptorPoolSize dp_sizes[2]{};
  dp_sizes[0] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 128};
  dp_sizes[1] = {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 16};
  VkDescriptorPoolCreateInfo dp_info{};
  dp_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  dp_info.maxSets = 64;
  dp_info.poolSizeCount = 2;
  dp_info.pPoolSizes = dp_sizes;
  VkDescriptorPool desc_pool = VK_NULL_HANDLE;
  expect_true("create desc_pool",
              vkCreateDescriptorPool(device, &dp_info, nullptr, &desc_pool) ==
                  VK_SUCCESS);

  auto allocSet = [&](VkDescriptorSetLayout layout) -> VkDescriptorSet {
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = desc_pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &layout;
    VkDescriptorSet ds = VK_NULL_HANDLE;
    expect_true("alloc ds",
                vkAllocateDescriptorSets(device, &ai, &ds) == VK_SUCCESS);
    return ds;
  };

  // Per-FIF buffers and descriptor sets for 8-pass + join graph.
  struct SlotResources {
    VulkanBuffer part[8]{};
    VulkanBuffer sum{};
    VulkanBuffer rb{};
    VkDescriptorSet part_ds[8]{};
    VkDescriptorSet sum_ds{VK_NULL_HANDLE};
    VulkanImportedGpuBuffer ext_part[8]{};
    VulkanImportedGpuBuffer ext_sum{};
    VulkanImportedGpuBuffer ext_rb{};
  };
  SlotResources slots[k_fif]{};
  for (uint32_t s = 0; s < k_fif; ++s) {
    for (uint32_t k = 0; k < 8u; ++k) {
      slots[s].part[k].create(
          &alloc, k_buf_bytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
          VMA_MEMORY_USAGE_GPU_ONLY);
      slots[s].part_ds[k] = allocSet(w_dsl);
      VkDescriptorBufferInfo bi{slots[s].part[k].getBuffer(), 0, k_buf_bytes};
      VkWriteDescriptorSet w{};
      w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet = slots[s].part_ds[k];
      w.dstBinding = 0;
      w.descriptorCount = 1;
      w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      w.pBufferInfo = &bi;
      vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
      slots[s].ext_part[k].bind(slots[s].part[k].getBuffer(), k_buf_bytes);
    }
    slots[s].sum.create(
        &alloc, k_buf_bytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VMA_MEMORY_USAGE_GPU_ONLY);
    slots[s].rb.create(&alloc, k_buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                       VMA_MEMORY_USAGE_GPU_TO_CPU);
    slots[s].ext_sum.bind(slots[s].sum.getBuffer(), k_buf_bytes);
    slots[s].ext_rb.bind(slots[s].rb.getBuffer(), k_buf_bytes);

    slots[s].sum_ds = allocSet(s_dsl);
    VkDescriptorBufferInfo bis[9]{};
    VkWriteDescriptorSet ws[9]{};
    for (uint32_t k = 0; k < 8u; ++k) {
      bis[k] = {slots[s].part[k].getBuffer(), 0, k_buf_bytes};
      ws[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      ws[k].dstSet = slots[s].sum_ds;
      ws[k].dstBinding = k;
      ws[k].descriptorCount = 1;
      ws[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      ws[k].pBufferInfo = &bis[k];
    }
    bis[8] = {slots[s].sum.getBuffer(), 0, k_buf_bytes};
    ws[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    ws[8].dstSet = slots[s].sum_ds;
    ws[8].dstBinding = 8;
    ws[8].descriptorCount = 1;
    ws[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    ws[8].pBufferInfo = &bis[8];
    vkUpdateDescriptorSets(device, 9, ws, 0, nullptr);
  }

  auto build8PassGraph = [&](FrameGraph& g, uint32_t slot, uint32_t salt,
                             std::function<void(uint32_t)> on_worker_enter) {
    g.reset();
    GraphBuilder b(g);
    const FrameGraphResourceDesc bdesc =
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc();
    FrameGraphHandle h_part[8]{};
    for (uint32_t k = 0; k < 8u; ++k) {
      h_part[k] =
          b.importExternal(bdesc, &slots[slot].ext_part[k], "part");
    }
    const auto h_sum = b.importExternal(bdesc, &slots[slot].ext_sum, "sum");
    const auto h_rb = b.importExternal(bdesc, &slots[slot].ext_rb, "rb");

    for (uint32_t k = 0; k < 8u; ++k) {
      const auto p = b.addPass("write_part", FrameGraphQueueKind::Graphics);
      b.write(p, h_part[k], FrameGraphUsage::Storage);
      b.setExecute(p, [&, slot, k, salt, on_worker_enter](
                          IFrameGraphRecorder& rec) {
        if (on_worker_enter) {
          on_worker_enter(k);
        }
        VkCommandBuffer cmd =
            static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pl, 0, 1,
                                &slots[slot].part_ds[k], 0, nullptr);
        const uint32_t pc[2] = {k, salt};
        vkCmdPushConstants(cmd, w_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(pc), pc);
        vkCmdDispatch(cmd, 1, 1, 1);
      });
    }

    const auto p_sum = b.addPass("sum8", FrameGraphQueueKind::Graphics);
    for (uint32_t k = 0; k < 8u; ++k) {
      b.read(p_sum, h_part[k], FrameGraphUsage::Storage);
    }
    b.write(p_sum, h_sum, FrameGraphUsage::Storage);
    b.setExecute(p_sum, [&, slot](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s_pl, 0, 1,
                              &slots[slot].sum_ds, 0, nullptr);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    const auto p_copy = b.addPass("copy_rb", FrameGraphQueueKind::Graphics);
    b.read(p_copy, h_sum, FrameGraphUsage::TransferSrc);
    b.write(p_copy, h_rb, FrameGraphUsage::TransferDst);
    b.markSink(p_copy);
    b.setExecute(p_copy, [&, slot](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferCopy region{0, 0, k_buf_bytes};
      vkCmdCopyBuffer(cmd, slots[slot].sum.getBuffer(),
                      slots[slot].rb.getBuffer(), 1, &region);
    });
  };

  auto verifySum8 = [&](const char* label, uint32_t slot, uint32_t salt,
                        std::vector<uint32_t>* out_copy = nullptr) {
    uint32_t got[k_elem_count]{};
    expect_true(label, slots[slot].rb.download(got, k_buf_bytes));
    bool match = true;
    for (uint32_t i = 0; i < k_elem_count; ++i) {
      if (got[i] != expectedSum8(i, salt)) {
        match = false;
        break;
      }
    }
    expect_true(label, match);
    if (out_copy) {
      out_copy->assign(got, got + k_elem_count);
    }
  };

  // GPU Test 1: Non-tautological multi-worker parallel recording + readback.
  std::vector<uint32_t> ref_readback;
  {
    std::atomic<uint32_t> entered{0};
    std::atomic<uint32_t> active_mask{0};
    std::atomic<uint32_t> seen_slots_mask{0};
    std::atomic<bool> slot_collision{false};
    std::mutex tid_mutex;
    std::set<std::thread::id> seen_tids;

    auto probe = [&](uint32_t) {
      const uint32_t ws = jobs.currentWorkerSlot();
      const uint32_t bit = 1u << ws;
      if ((active_mask.fetch_or(bit, std::memory_order_acq_rel) & bit) != 0u) {
        slot_collision.store(true, std::memory_order_relaxed);
      }
      seen_slots_mask.fetch_or(bit, std::memory_order_relaxed);
      {
        std::lock_guard<std::mutex> lock(tid_mutex);
        seen_tids.insert(std::this_thread::get_id());
      }
      entered.fetch_add(1u, std::memory_order_acq_rel);
      const auto deadline =
          std::chrono::steady_clock::now() + std::chrono::milliseconds(50);
      while (entered.load(std::memory_order_acquire) < 2u &&
             std::chrono::steady_clock::now() < deadline) {
        std::this_thread::yield();
      }
      active_mask.fetch_and(~bit, std::memory_order_acq_rel);
    };

    const uint32_t slot = 0u;
    const uint32_t salt = 42u;
    FrameGraph g;
    build8PassGraph(g, slot, salt, probe);
    expect_true("T1 compile",
                g.compile({ctx.hasDedicatedComputeQueue(), true}).ok);
    expect_true("T1 alloc", transient_pool.allocateGraph(g, slot).ok);
    expect_true("T1 plan", g.planBarriers().ok);

    executor.beginFrame(slot);
    VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
    params.frame_slot = slot;
    const auto res = executor.executeAndSubmit(g, params);
    expect_true("T1 executeAndSubmit ok", res.ok);
    expect_true("T1 parallel_waves_dispatched >= 1",
                res.parallel_waves_dispatched >= 1u);
    expect_true("T1 parallel_passes_recorded == 8",
                res.parallel_passes_recorded == 8u);
    expect_true("T1 zero slot collisions", !slot_collision.load());

    uint32_t distinct_slots = 0u;
    uint32_t mask = seen_slots_mask.load();
    while (mask != 0u) {
      distinct_slots += (mask & 1u);
      mask >>= 1u;
    }
    expect_true("T1 >= 2 distinct worker slots observed", distinct_slots >= 2u);
    expect_true("T1 >= 2 distinct thread IDs observed", seen_tids.size() >= 2u);

    sync.setSlotValue(slot, res.final_graphics_timeline);
    sync.setComputeSlotValue(slot, res.final_compute_timeline);
    expect_true("T1 waitSlot", sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
    verifySum8("T1 GPU readback matches", slot, salt, &ref_readback);
  }

  // GPU Test 2: Mixed AsyncCompute parallel wave (3) + Graphics parallel wave (2)
  //             + QFOT join.
  {
    VulkanBuffer ac_buf[3]{};
    VkDescriptorSet ac_ds[3]{};
    VulkanImportedGpuBuffer ext_ac[3]{};
    for (uint32_t k = 0; k < 3u; ++k) {
      ac_buf[k].create(
          &alloc, k_buf_bytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
          VMA_MEMORY_USAGE_GPU_ONLY);
      ac_ds[k] = allocSet(w_dsl);
      VkDescriptorBufferInfo bi{ac_buf[k].getBuffer(), 0, k_buf_bytes};
      VkWriteDescriptorSet w{};
      w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet = ac_ds[k];
      w.dstBinding = 0;
      w.descriptorCount = 1;
      w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      w.pBufferInfo = &bi;
      vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
      ext_ac[k].bind(ac_buf[k].getBuffer(), k_buf_bytes);
    }

    VkImage g_img[2]{};
    VmaAllocation g_img_alloc[2]{};
    VkImageView g_img_view[2]{};
    VulkanImportedGpuTexture ext_g[2]{};
    for (uint32_t k = 0; k < 2u; ++k) {
      VkImageCreateInfo ici{};
      ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
      ici.imageType = VK_IMAGE_TYPE_2D;
      ici.format = VK_FORMAT_R8G8B8A8_UNORM;
      ici.extent = {8, 8, 1};
      ici.mipLevels = 1;
      ici.arrayLayers = 1;
      ici.samples = VK_SAMPLE_COUNT_1_BIT;
      ici.tiling = VK_IMAGE_TILING_OPTIMAL;
      ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
      ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
      ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      VmaAllocationCreateInfo vai{};
      vai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
      expect_true("T2 create img",
                  vmaCreateImage(alloc.getAllocator(), &ici, &vai, &g_img[k],
                                 &g_img_alloc[k], nullptr) == VK_SUCCESS);
      VkImageViewCreateInfo vi{};
      vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
      vi.image = g_img[k];
      vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
      vi.format = VK_FORMAT_R8G8B8A8_UNORM;
      vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      expect_true("T2 create view",
                  vkCreateImageView(device, &vi, nullptr, &g_img_view[k]) ==
                      VK_SUCCESS);
      ext_g[k].bind(g_img[k], g_img_view[k], VK_FORMAT_R8G8B8A8_UNORM,
                    VK_IMAGE_ASPECT_COLOR_BIT);
    }

    VulkanBuffer mix_out, mix_rb;
    mix_out.create(
        &alloc, k_buf_bytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VMA_MEMORY_USAGE_GPU_ONLY);
    mix_rb.create(&alloc, k_buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);
    VulkanImportedGpuBuffer ext_mix_out, ext_mix_rb;
    ext_mix_out.bind(mix_out.getBuffer(), k_buf_bytes);
    ext_mix_rb.bind(mix_rb.getBuffer(), k_buf_bytes);

    VkDescriptorSet mix_ds = allocSet(m_dsl);
    VkDescriptorBufferInfo mb[4]{};
    VkDescriptorImageInfo mi[2]{};
    VkWriteDescriptorSet mw[6]{};
    for (uint32_t k = 0; k < 3u; ++k) {
      mb[k] = {ac_buf[k].getBuffer(), 0, k_buf_bytes};
      mw[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      mw[k].dstSet = mix_ds;
      mw[k].dstBinding = k;
      mw[k].descriptorCount = 1;
      mw[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      mw[k].pBufferInfo = &mb[k];
    }
    for (uint32_t k = 0; k < 2u; ++k) {
      mi[k] = {VK_NULL_HANDLE, g_img_view[k],
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      mw[3u + k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      mw[3u + k].dstSet = mix_ds;
      mw[3u + k].dstBinding = 3u + k;
      mw[3u + k].descriptorCount = 1;
      mw[3u + k].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
      mw[3u + k].pImageInfo = &mi[k];
    }
    mb[3] = {mix_out.getBuffer(), 0, k_buf_bytes};
    mw[5].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    mw[5].dstSet = mix_ds;
    mw[5].dstBinding = 5;
    mw[5].descriptorCount = 1;
    mw[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    mw[5].pBufferInfo = &mb[3];
    vkUpdateDescriptorSets(device, 6, mw, 0, nullptr);

    const uint32_t salt = 77u;
    const uint32_t slot = 1u;
    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphResourceDesc bdesc =
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc();
    FrameGraphResourceDesc idesc{};
    idesc.format = FrameGraphFormat::R8G8B8A8_UNORM;
    idesc.width = 8;
    idesc.height = 8;
    idesc.depth = 1;
    idesc.sample_count = 1;
    idesc.mip_count = 1;
    idesc.array_layers = 1;

    FrameGraphHandle h_ac[3]{};
    for (uint32_t k = 0; k < 3u; ++k) {
      h_ac[k] = b.importExternal(bdesc, &ext_ac[k], "ac_buf");
      const auto p = b.addPass("ac_write", FrameGraphQueueKind::AsyncCompute);
      b.write(p, h_ac[k], FrameGraphUsage::Storage);
      b.setExecute(p, [&, k, salt](IFrameGraphRecorder& rec) {
        VkCommandBuffer cmd =
            static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pl, 0, 1,
                                &ac_ds[k], 0, nullptr);
        const uint32_t pc[2] = {k, salt};
        vkCmdPushConstants(cmd, w_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(pc), pc);
        vkCmdDispatch(cmd, 1, 1, 1);
      });
    }

    FrameGraphHandle h_img[2]{};
    const VkClearColorValue clear_vals[2] = {
        {{128.0f / 255.0f, 0.0f, 0.0f, 1.0f}},
        {{0.0f, 64.0f / 255.0f, 0.0f, 1.0f}}};
    for (uint32_t k = 0; k < 2u; ++k) {
      h_img[k] = b.importExternal(idesc, &ext_g[k], "g_img");
      const auto p = b.addPass("g_clear", FrameGraphQueueKind::Graphics);
      b.write(p, h_img[k], FrameGraphUsage::TransferDst);
      b.setExecute(p, [&, k](IFrameGraphRecorder& rec) {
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
        pre.image = g_img[k];
        pre.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                             nullptr, 1, &pre);
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, g_img[k],
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             &clear_vals[k], 1, &range);
      });
    }

    const auto h_out = b.importExternal(bdesc, &ext_mix_out, "mix_out");
    const auto h_rb = b.importExternal(bdesc, &ext_mix_rb, "mix_rb");
    const auto p_join = b.addPass("mix_join", FrameGraphQueueKind::Graphics);
    for (uint32_t k = 0; k < 3u; ++k) {
      b.read(p_join, h_ac[k], FrameGraphUsage::Storage);
    }
    for (uint32_t k = 0; k < 2u; ++k) {
      b.read(p_join, h_img[k], FrameGraphUsage::Sampled);
    }
    b.write(p_join, h_out, FrameGraphUsage::Storage);
    b.setExecute(p_join, [&](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pl, 0, 1,
                              &mix_ds, 0, nullptr);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    const auto p_copy = b.addPass("mix_copy", FrameGraphQueueKind::Graphics);
    b.read(p_copy, h_out, FrameGraphUsage::TransferSrc);
    b.write(p_copy, h_rb, FrameGraphUsage::TransferDst);
    b.markSink(p_copy);
    b.setExecute(p_copy, [&](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferCopy region{0, 0, k_buf_bytes};
      vkCmdCopyBuffer(cmd, mix_out.getBuffer(), mix_rb.getBuffer(), 1, &region);
    });

    expect_true("T2 compile",
                g.compile({ctx.hasDedicatedComputeQueue(), true}).ok);
    expect_true("T2 alloc", transient_pool.allocateGraph(g, slot).ok);
    expect_true("T2 plan", g.planBarriers().ok);

    executor.beginFrame(slot);
    VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
    params.frame_slot = slot;
    const auto res = executor.executeAndSubmit(g, params);
    expect_true("T2 executeAndSubmit ok", res.ok);
    if (ctx.hasDedicatedComputeQueue()) {
      expect_true("T2 compute_submissions > 0", res.compute_submissions > 0u);
    }
    const uint32_t expected_min_waves =
        ctx.hasDedicatedComputeQueue() ? 2u : 1u;
    expect_true("T2 parallel_waves_dispatched",
                res.parallel_waves_dispatched >= expected_min_waves);
    expect_true("T2 parallel_passes_recorded >= 5",
                res.parallel_passes_recorded >= 5u);

    sync.setSlotValue(slot, res.final_graphics_timeline);
    sync.setComputeSlotValue(slot, res.final_compute_timeline);
    expect_true("T2 waitSlot", sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);

    uint32_t got[k_elem_count]{};
    expect_true("T2 download", mix_rb.download(got, k_buf_bytes));
    bool match = true;
    for (uint32_t i = 0; i < k_elem_count; ++i) {
      if (got[i] != expectedMixedElem(i, salt)) {
        match = false;
        break;
      }
    }
    expect_true("T2 mixed AC+G readback match", match);

    vkDeviceWaitIdle(device);
    mix_rb.destroy();
    mix_out.destroy();
    for (uint32_t k = 0; k < 2u; ++k) {
      vkDestroyImageView(device, g_img_view[k], nullptr);
      vmaDestroyImage(alloc.getAllocator(), g_img[k], g_img_alloc[k]);
    }
    for (uint32_t k = 0; k < 3u; ++k) {
      ac_buf[k].destroy();
    }
  }

  // GPU Test 3: Fallback parity (JobSystem == nullptr, JobSystem(0), disabled).
  {
    auto runFallback = [&](const char* label, VulkanFrameGraphExecutor& exec,
                           bool enable_parallel) {
      const uint32_t slot = 0u;
      const uint32_t salt = 42u;
      FrameGraph g;
      build8PassGraph(g, slot, salt, nullptr);
      expect_true(label, g.compile({ctx.hasDedicatedComputeQueue(), true}).ok);
      expect_true(label, transient_pool.allocateGraph(g, slot).ok);
      expect_true(label, g.planBarriers().ok);
      exec.beginFrame(slot);
      VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
      params.frame_slot = slot;
      params.enable_parallel_recording = enable_parallel;
      const auto res = exec.executeAndSubmit(g, params);
      expect_true(label, res.ok);
      expect_true(label, res.parallel_waves_dispatched == 0u);
      expect_true(label,
                  res.command_buffers_submitted ==
                      static_cast<uint32_t>(g.submissions().size()));
      sync.setSlotValue(slot, res.final_graphics_timeline);
      sync.setComputeSlotValue(slot, res.final_compute_timeline);
      expect_true(label, sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
      std::vector<uint32_t> got;
      verifySum8(label, slot, salt, &got);
      expect_true(label, got == ref_readback);
    };

    runFallback("T3 null JobSystem parity", executor_null, true);
    runFallback("T3 0-worker JobSystem parity", executor_zero, true);
    runFallback("T3 enable_parallel_recording=false parity", executor, false);
  }

  // GPU Test 4: Multi-frame FIF=2 overlapping pool reset safety (12 frames)
  //             with mixed AsyncCompute + Graphics parallel waves + QFOT join.
  // Frames 0..5 wait manually via sync.waitSlot(slot).
  // Frames 6..11 intentionally omit sync.waitSlot(slot) to prove
  // executor.beginFrame(slot) waits on BOTH internal per-slot graphics AND
  // compute timelines.
  {
    struct MixedSlotRes {
      VulkanBuffer ac_buf[3]{};
      VkDescriptorSet ac_ds[3]{};
      VulkanImportedGpuBuffer ext_ac[3]{};
      VkImage g_img[2]{};
      VmaAllocation g_img_alloc[2]{};
      VkImageView g_img_view[2]{};
      VulkanImportedGpuTexture ext_g[2]{};
      VulkanBuffer mix_out{};
      VulkanBuffer mix_rb{};
      VulkanImportedGpuBuffer ext_mix_out{};
      VulkanImportedGpuBuffer ext_mix_rb{};
      VkDescriptorSet mix_ds{VK_NULL_HANDLE};
    };
    MixedSlotRes mix_slots[k_fif]{};
    for (uint32_t s = 0; s < k_fif; ++s) {
      for (uint32_t k = 0; k < 3u; ++k) {
        mix_slots[s].ac_buf[k].create(
            &alloc, k_buf_bytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VMA_MEMORY_USAGE_GPU_ONLY);
        mix_slots[s].ac_ds[k] = allocSet(w_dsl);
        VkDescriptorBufferInfo bi{mix_slots[s].ac_buf[k].getBuffer(), 0,
                                  k_buf_bytes};
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = mix_slots[s].ac_ds[k];
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
        mix_slots[s].ext_ac[k].bind(mix_slots[s].ac_buf[k].getBuffer(),
                                    k_buf_bytes);
      }
      for (uint32_t k = 0; k < 2u; ++k) {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = VK_FORMAT_R8G8B8A8_UNORM;
        ici.extent = {8, 8, 1};
        ici.mipLevels = 1;
        ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage =
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VmaAllocationCreateInfo vai{};
        vai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
        expect_true("T4 create img",
                    vmaCreateImage(alloc.getAllocator(), &ici, &vai,
                                   &mix_slots[s].g_img[k],
                                   &mix_slots[s].g_img_alloc[k],
                                   nullptr) == VK_SUCCESS);
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = mix_slots[s].g_img[k];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = VK_FORMAT_R8G8B8A8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        expect_true("T4 create view",
                    vkCreateImageView(device, &vi, nullptr,
                                      &mix_slots[s].g_img_view[k]) ==
                        VK_SUCCESS);
        mix_slots[s].ext_g[k].bind(mix_slots[s].g_img[k],
                                   mix_slots[s].g_img_view[k],
                                   VK_FORMAT_R8G8B8A8_UNORM,
                                   VK_IMAGE_ASPECT_COLOR_BIT);
      }
      mix_slots[s].mix_out.create(
          &alloc, k_buf_bytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
          VMA_MEMORY_USAGE_GPU_ONLY);
      mix_slots[s].mix_rb.create(&alloc, k_buf_bytes,
                                 VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 VMA_MEMORY_USAGE_GPU_TO_CPU);
      mix_slots[s].ext_mix_out.bind(mix_slots[s].mix_out.getBuffer(),
                                    k_buf_bytes);
      mix_slots[s].ext_mix_rb.bind(mix_slots[s].mix_rb.getBuffer(),
                                   k_buf_bytes);
      mix_slots[s].mix_ds = allocSet(m_dsl);
      VkDescriptorBufferInfo mb[4]{};
      VkDescriptorImageInfo mi[2]{};
      VkWriteDescriptorSet mw[6]{};
      for (uint32_t k = 0; k < 3u; ++k) {
        mb[k] = {mix_slots[s].ac_buf[k].getBuffer(), 0, k_buf_bytes};
        mw[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        mw[k].dstSet = mix_slots[s].mix_ds;
        mw[k].dstBinding = k;
        mw[k].descriptorCount = 1;
        mw[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        mw[k].pBufferInfo = &mb[k];
      }
      for (uint32_t k = 0; k < 2u; ++k) {
        mi[k] = {VK_NULL_HANDLE, mix_slots[s].g_img_view[k],
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        mw[3u + k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        mw[3u + k].dstSet = mix_slots[s].mix_ds;
        mw[3u + k].dstBinding = 3u + k;
        mw[3u + k].descriptorCount = 1;
        mw[3u + k].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        mw[3u + k].pImageInfo = &mi[k];
      }
      mb[3] = {mix_slots[s].mix_out.getBuffer(), 0, k_buf_bytes};
      mw[5].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      mw[5].dstSet = mix_slots[s].mix_ds;
      mw[5].dstBinding = 5;
      mw[5].descriptorCount = 1;
      mw[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      mw[5].pBufferInfo = &mb[3];
      vkUpdateDescriptorSets(device, 6, mw, 0, nullptr);
    }

    auto verifyMixed = [&](const char* label, uint32_t slot, uint32_t salt) {
      uint32_t got[k_elem_count]{};
      expect_true(label, mix_slots[slot].mix_rb.download(got, k_buf_bytes));
      bool match = true;
      for (uint32_t i = 0; i < k_elem_count; ++i) {
        if (got[i] != expectedMixedElem(i, salt)) {
          match = false;
          break;
        }
      }
      expect_true(label, match);
    };

    const VkClearColorValue clear_vals[2] = {
        {{128.0f / 255.0f, 0.0f, 0.0f, 1.0f}},
        {{0.0f, 64.0f / 255.0f, 0.0f, 1.0f}}};
    const FrameGraphResourceDesc bdesc =
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc();
    FrameGraphResourceDesc idesc{};
    idesc.format = FrameGraphFormat::R8G8B8A8_UNORM;
    idesc.width = 8;
    idesc.height = 8;
    idesc.depth = 1;
    idesc.sample_count = 1;
    idesc.mip_count = 1;
    idesc.array_layers = 1;

    FrameGraph frame_graphs[k_fif];
    uint32_t slot_salt[k_fif]{};
    bool slot_pending[k_fif]{false, false};
    uint64_t slot_gfx_tl[k_fif]{};
    uint64_t slot_comp_tl[k_fif]{};
    uint64_t completed_gfx = 0u;
    uint64_t completed_comp = 0u;
    uint32_t compute_tl_seen = 0u;

    for (uint32_t f = 0; f < 12u; ++f) {
      const uint32_t slot = f % k_fif;
      if (slot_pending[slot]) {
        if (f < 6u) {
          expect_true("T4a manual waitSlot",
                      sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);
        }
        executor.beginFrame(slot);
        // After beginFrame(slot), slot's previous GPU work (gfx & compute) is
        // guaranteed done.
        if (slot_gfx_tl[slot] > completed_gfx) {
          completed_gfx = slot_gfx_tl[slot];
        }
        if (slot_comp_tl[slot] > completed_comp) {
          completed_comp = slot_comp_tl[slot];
        }
        verifyMixed("T4 prev frame mixed readback", slot, slot_salt[slot]);
      } else {
        executor.beginFrame(slot);
      }

      transient_pool.beginFrame(slot, completed_gfx, completed_comp);

      const uint32_t salt = (f + 1u) * 1337u;
      FrameGraph& g = frame_graphs[slot];
      g.reset();
      GraphBuilder b(g);

      FrameGraphHandle h_ac[3]{};
      for (uint32_t k = 0; k < 3u; ++k) {
        h_ac[k] = b.importExternal(bdesc, &mix_slots[slot].ext_ac[k], "ac_buf");
        const auto p = b.addPass("ac_write", FrameGraphQueueKind::AsyncCompute);
        b.write(p, h_ac[k], FrameGraphUsage::Storage);
        b.setExecute(p, [&, slot, k, salt](IFrameGraphRecorder& rec) {
          VkCommandBuffer cmd =
              static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
          vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pipe);
          vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pl, 0,
                                  1, &mix_slots[slot].ac_ds[k], 0, nullptr);
          const uint32_t pc[2] = {k, salt};
          vkCmdPushConstants(cmd, w_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                             sizeof(pc), pc);
          vkCmdDispatch(cmd, 1, 1, 1);
        });
      }

      FrameGraphHandle h_img[2]{};
      for (uint32_t k = 0; k < 2u; ++k) {
        h_img[k] = b.importExternal(idesc, &mix_slots[slot].ext_g[k], "g_img");
        const auto p = b.addPass("g_clear", FrameGraphQueueKind::Graphics);
        b.write(p, h_img[k], FrameGraphUsage::TransferDst);
        b.setExecute(p, [&, slot, k](IFrameGraphRecorder& rec) {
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
          pre.image = mix_slots[slot].g_img[k];
          pre.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
          vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                               VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                               nullptr, 1, &pre);
          VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
          vkCmdClearColorImage(cmd, mix_slots[slot].g_img[k],
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               &clear_vals[k], 1, &range);
        });
      }

      const auto h_out =
          b.importExternal(bdesc, &mix_slots[slot].ext_mix_out, "mix_out");
      const auto h_rb =
          b.importExternal(bdesc, &mix_slots[slot].ext_mix_rb, "mix_rb");
      const auto p_join = b.addPass("mix_join", FrameGraphQueueKind::Graphics);
      for (uint32_t k = 0; k < 3u; ++k) {
        b.read(p_join, h_ac[k], FrameGraphUsage::Storage);
      }
      for (uint32_t k = 0; k < 2u; ++k) {
        b.read(p_join, h_img[k], FrameGraphUsage::Sampled);
      }
      b.write(p_join, h_out, FrameGraphUsage::Storage);
      b.setExecute(p_join, [&, slot](IFrameGraphRecorder& rec) {
        VkCommandBuffer cmd =
            static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pl, 0, 1,
                                &mix_slots[slot].mix_ds, 0, nullptr);
        vkCmdDispatch(cmd, 1, 1, 1);
      });

      const auto p_copy = b.addPass("mix_copy", FrameGraphQueueKind::Graphics);
      b.read(p_copy, h_out, FrameGraphUsage::TransferSrc);
      b.write(p_copy, h_rb, FrameGraphUsage::TransferDst);
      b.markSink(p_copy);
      b.setExecute(p_copy, [&, slot](IFrameGraphRecorder& rec) {
        VkCommandBuffer cmd =
            static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
        VkBufferCopy region{0, 0, k_buf_bytes};
        vkCmdCopyBuffer(cmd, mix_slots[slot].mix_out.getBuffer(),
                        mix_slots[slot].mix_rb.getBuffer(), 1, &region);
      });

      expect_true("T4 compile",
                  g.compile({ctx.hasDedicatedComputeQueue(), true}).ok);
      expect_true("T4 alloc", transient_pool.allocateGraph(g, slot).ok);
      expect_true("T4 plan", g.planBarriers().ok);

      VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
      params.frame_slot = slot;
      const auto res = executor.executeAndSubmit(g, params);
      expect_true("T4 executeAndSubmit ok", res.ok);
      expect_true("T4 parallel wave dispatched",
                  res.parallel_waves_dispatched >= 1u);
      if (ctx.hasDedicatedComputeQueue()) {
        expect_true("T4 compute timeline signaled",
                    res.final_compute_timeline > 0u);
        ++compute_tl_seen;
      }

      sync.setSlotValue(slot, res.final_graphics_timeline);
      sync.setComputeSlotValue(slot, res.final_compute_timeline);
      transient_pool.notifySubmitted(res.final_graphics_timeline,
                                     res.final_compute_timeline);
      slot_gfx_tl[slot] = res.final_graphics_timeline;
      slot_comp_tl[slot] = res.final_compute_timeline;
      slot_salt[slot] = salt;
      slot_pending[slot] = true;
    }

    if (ctx.hasDedicatedComputeQueue()) {
      expect_true("T4 exercised compute timeline on all 12 frames",
                  compute_tl_seen == 12u);
    }

    for (uint32_t s = 0; s < k_fif; ++s) {
      if (slot_pending[s]) {
        expect_true("T4 drain waitSlot",
                    sync.waitSlot(s, UINT64_MAX) == VK_SUCCESS);
        verifyMixed("T4 final mixed readback", s, slot_salt[s]);
      }
    }

    vkDeviceWaitIdle(device);
    for (uint32_t s = 0; s < k_fif; ++s) {
      mix_slots[s].mix_rb.destroy();
      mix_slots[s].mix_out.destroy();
      for (uint32_t k = 0; k < 2u; ++k) {
        vkDestroyImageView(device, mix_slots[s].g_img_view[k], nullptr);
        vmaDestroyImage(alloc.getAllocator(), mix_slots[s].g_img[k],
                        mix_slots[s].g_img_alloc[k]);
      }
      for (uint32_t k = 0; k < 3u; ++k) {
        mix_slots[s].ac_buf[k].destroy();
      }
    }
  }

  // GPU Test 5: Real GPU transient buffers across parallel waves with
  //             wave-safe non-aliasing in wave 0 and cross-wave slot reuse.
  {
    VulkanBuffer t5_sum, t5_rb0, t5_rb1;
    t5_sum.create(
        &alloc, k_buf_bytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VMA_MEMORY_USAGE_GPU_ONLY);
    t5_rb0.create(&alloc, k_buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);
    t5_rb1.create(&alloc, k_buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VMA_MEMORY_USAGE_GPU_TO_CPU);
    VulkanImportedGpuBuffer ext_t5_sum, ext_t5_rb0, ext_t5_rb1;
    ext_t5_sum.bind(t5_sum.getBuffer(), k_buf_bytes);
    ext_t5_rb0.bind(t5_rb0.getBuffer(), k_buf_bytes);
    ext_t5_rb1.bind(t5_rb1.getBuffer(), k_buf_bytes);

    VkDescriptorSet t5_part_ds[4]{};
    for (uint32_t k = 0; k < 4u; ++k) {
      t5_part_ds[k] = allocSet(w_dsl);
    }
    VkDescriptorSet t5_reuse_ds = allocSet(w_dsl);
    VkDescriptorSet t5_sum_ds = allocSet(s_dsl);

    const uint32_t slot = 0u;
    const uint32_t salt0 = 999u;
    const uint32_t salt1 = 555u;

    executor.beginFrame(slot);
    transient_pool.beginFrame(slot, sync.lastIssuedValue(),
                              sync.lastIssuedComputeValue());

    FrameGraph g;
    GraphBuilder b(g);
    const FrameGraphResourceDesc bdesc =
        FrameGraphBufferDesc{k_buf_bytes}.toResourceDesc();

    FrameGraphHandle h_t[4]{};
    for (uint32_t k = 0; k < 4u; ++k) {
      h_t[k] = b.createTransient(FrameGraphResourceShape::Buffer, bdesc, "t5");
      const auto p = b.addPass("t5_write", FrameGraphQueueKind::Graphics);
      b.write(p, h_t[k], FrameGraphUsage::Storage);
      b.setExecute(p, [&, k, salt0](IFrameGraphRecorder& rec) {
        VkCommandBuffer cmd =
            static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pl, 0, 1,
                                &t5_part_ds[k], 0, nullptr);
        const uint32_t pc[2] = {k, salt0};
        vkCmdPushConstants(cmd, w_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(pc), pc);
        vkCmdDispatch(cmd, 1, 1, 1);
      });
    }

    const auto h_sum = b.importExternal(bdesc, &ext_t5_sum, "t5_sum");
    const auto h_rb0 = b.importExternal(bdesc, &ext_t5_rb0, "t5_rb0");
    const auto h_rb1 = b.importExternal(bdesc, &ext_t5_rb1, "t5_rb1");

    const auto p_sum = b.addPass("t5_sum", FrameGraphQueueKind::Graphics);
    for (uint32_t k = 0; k < 4u; ++k) {
      b.read(p_sum, h_t[k], FrameGraphUsage::Storage);
    }
    b.write(p_sum, h_sum, FrameGraphUsage::Storage);
    b.setExecute(p_sum, [&](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s_pl, 0, 1,
                              &t5_sum_ds, 0, nullptr);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    const auto p_copy0 = b.addPass("t5_copy0", FrameGraphQueueKind::Graphics);
    b.read(p_copy0, h_sum, FrameGraphUsage::TransferSrc);
    b.write(p_copy0, h_rb0, FrameGraphUsage::TransferDst);
    b.markSink(p_copy0);
    b.setExecute(p_copy0, [&](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferCopy region{0, 0, k_buf_bytes};
      vkCmdCopyBuffer(cmd, t5_sum.getBuffer(), t5_rb0.getBuffer(), 1, &region);
    });

    const auto h_reuse =
        b.createTransient(FrameGraphResourceShape::Buffer, bdesc, "t5_reuse");
    const auto p_reuse = b.addPass("t5_reuse", FrameGraphQueueKind::Graphics);
    // Order strictly after p_sum so wave-0 transients are dead and reusable.
    b.read(p_reuse, h_sum, FrameGraphUsage::TransferSrc);
    b.write(p_reuse, h_reuse, FrameGraphUsage::Storage);
    b.setExecute(p_reuse, [&, salt1](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pipe);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, w_pl, 0, 1,
                              &t5_reuse_ds, 0, nullptr);
      const uint32_t pc[2] = {4u, salt1};
      vkCmdPushConstants(cmd, w_pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc),
                         pc);
      vkCmdDispatch(cmd, 1, 1, 1);
    });

    VkBuffer reuse_vk_buf = VK_NULL_HANDLE;
    const auto p_copy1 = b.addPass("t5_copy1", FrameGraphQueueKind::Graphics);
    b.read(p_copy1, h_reuse, FrameGraphUsage::TransferSrc);
    b.write(p_copy1, h_rb1, FrameGraphUsage::TransferDst);
    b.markSink(p_copy1);
    b.setExecute(p_copy1, [&](IFrameGraphRecorder& rec) {
      VkCommandBuffer cmd =
          static_cast<VulkanFrameGraphRecorder&>(rec).activeCommandBuffer();
      VkBufferCopy region{0, 0, k_buf_bytes};
      vkCmdCopyBuffer(cmd, reuse_vk_buf, t5_rb1.getBuffer(), 1, &region);
    });

    expect_true("T5 compile",
                g.compile({ctx.hasDedicatedComputeQueue(), true}).ok);
    expect_true("T5 alloc", transient_pool.allocateGraph(g, slot).ok);
    expect_true("T5 plan", g.planBarriers().ok);
    expect_true("T5 4 wave-safe transient slots",
                g.transientPoolSlotCount() == 4u);
    expect_true("T5 reuse aliases slot 0",
                g.transientPoolSlot(h_reuse) == g.transientPoolSlot(h_t[0]));

    VkBuffer t_vk[4]{};
    for (uint32_t k = 0; k < 4u; ++k) {
      t_vk[k] = static_cast<IVulkanGpuBuffer*>(g.resolvedBuffer(h_t[k]))
                    ->vkBuffer();
      VkDescriptorBufferInfo bi{t_vk[k], 0, k_buf_bytes};
      VkWriteDescriptorSet w{};
      w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet = t5_part_ds[k];
      w.dstBinding = 0;
      w.descriptorCount = 1;
      w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      w.pBufferInfo = &bi;
      vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
    }
    reuse_vk_buf = static_cast<IVulkanGpuBuffer*>(g.resolvedBuffer(h_reuse))
                       ->vkBuffer();
    {
      VkDescriptorBufferInfo bi{reuse_vk_buf, 0, k_buf_bytes};
      VkWriteDescriptorSet w{};
      w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      w.dstSet = t5_reuse_ds;
      w.dstBinding = 0;
      w.descriptorCount = 1;
      w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      w.pBufferInfo = &bi;
      vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
    }
    {
      VkDescriptorBufferInfo bis[9]{};
      VkWriteDescriptorSet ws[9]{};
      for (uint32_t k = 0; k < 8u; ++k) {
        bis[k] = {t_vk[k % 4u], 0, k_buf_bytes};
        ws[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        ws[k].dstSet = t5_sum_ds;
        ws[k].dstBinding = k;
        ws[k].descriptorCount = 1;
        ws[k].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        ws[k].pBufferInfo = &bis[k];
      }
      bis[8] = {t5_sum.getBuffer(), 0, k_buf_bytes};
      ws[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      ws[8].dstSet = t5_sum_ds;
      ws[8].dstBinding = 8;
      ws[8].descriptorCount = 1;
      ws[8].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
      ws[8].pBufferInfo = &bis[8];
      vkUpdateDescriptorSets(device, 9, ws, 0, nullptr);
    }

    VulkanFrameGraphExecutor::ExecuteSubmitParams params{};
    params.frame_slot = slot;
    const auto res = executor.executeAndSubmit(g, params);
    expect_true("T5 executeAndSubmit ok", res.ok);
    expect_true("T5 parallel wave dispatched",
                res.parallel_waves_dispatched >= 1u);
    sync.setSlotValue(slot, res.final_graphics_timeline);
    sync.setComputeSlotValue(slot, res.final_compute_timeline);
    transient_pool.notifySubmitted(res.final_graphics_timeline,
                                   res.final_compute_timeline);
    expect_true("T5 waitSlot", sync.waitSlot(slot, UINT64_MAX) == VK_SUCCESS);

    uint32_t got0[k_elem_count]{};
    uint32_t got1[k_elem_count]{};
    expect_true("T5 rb0 download", t5_rb0.download(got0, k_buf_bytes));
    expect_true("T5 rb1 download", t5_rb1.download(got1, k_buf_bytes));
    bool ok0 = true;
    bool ok1 = true;
    for (uint32_t i = 0; i < k_elem_count; ++i) {
      uint32_t exp0 = 0u;
      for (uint32_t k = 0; k < 4u; ++k) {
        exp0 += expectedPassElem(k, i, salt0);
      }
      exp0 *= 2u;
      if (got0[i] != exp0) {
        ok0 = false;
      }
      if (got1[i] != expectedPassElem(4u, i, salt1)) {
        ok1 = false;
      }
    }
    expect_true("T5 transient wave0 readback match", ok0);
    expect_true("T5 aliased wave2 readback match", ok1);

    vkDeviceWaitIdle(device);
    t5_rb1.destroy();
    t5_rb0.destroy();
    t5_sum.destroy();
  }

  // GPU Test 6: Opt-in per-pass CPU timing capture (serial + parallel wave).
  {
    FrameGraph t6_graph;
    build8PassGraph(t6_graph, 0u, 777u, {});
    FrameGraphCompileOptions opts{};
    opts.dedicated_async_compute = false;
    opts.enable_parallel_waves = true;
    expect_true("T6 compile ok", t6_graph.compile(opts).ok);
    expect_true("T6 allocate ok",
                transient_pool.allocateGraph(t6_graph, 0u).ok);
    expect_true("T6 planBarriers ok", t6_graph.planBarriers().ok);

    // Opt-in disabled: capture_pass_timings = false yields empty pass_timings.
    executor.beginFrame(0u);
    VulkanFrameGraphExecutor::ExecuteSubmitParams tp{};
    tp.frame_slot = 0u;
    tp.enable_parallel_recording = true;
    tp.capture_pass_timings = false;
    const auto off_res = executor.executeAndSubmit(t6_graph, tp);
    expect_true("T6 disabled timing ok", off_res.ok);
    expect_true("T6 disabled timing returns empty pass_timings",
                off_res.pass_timings.empty());
    sync.waitValue(off_res.final_graphics_timeline, UINT64_MAX);

    // Parallel wave capture_pass_timings = true
    executor.beginFrame(0u);
    tp.capture_pass_timings = true;
    const auto par_res = executor.executeAndSubmit(t6_graph, tp);
    expect_true("T6 parallel timing ok", par_res.ok);
    expect_true("T6 parallel pass_timings count matches live passes",
                par_res.pass_timings.size() == t6_graph.livePasses().size());
    bool saw_parallel_flag = false;
    for (const auto& pt : par_res.pass_timings) {
      expect_true("T6 parallel cpu_record_ms >= 0", pt.cpu_record_ms >= 0.0);
      if (pt.recorded_in_parallel) {
        saw_parallel_flag = true;
      }
    }
    expect_true("T6 saw recorded_in_parallel flag", saw_parallel_flag);
    sync.waitValue(par_res.final_graphics_timeline, UINT64_MAX);

    // Serial single-CB fast-path capture_pass_timings = true
    executor.beginFrame(0u);
    tp.enable_parallel_recording = false;
    const auto ser_res = executor.executeAndSubmit(t6_graph, tp);
    expect_true("T6 serial timing ok", ser_res.ok);
    expect_true("T6 serial pass_timings count matches live passes",
                ser_res.pass_timings.size() == t6_graph.livePasses().size());
    for (const auto& pt : ser_res.pass_timings) {
      expect_true("T6 serial cpu_record_ms >= 0", pt.cpu_record_ms >= 0.0);
      expect_true("T6 serial recorded_in_parallel == false",
                  !pt.recorded_in_parallel);
    }
    sync.waitValue(ser_res.final_graphics_timeline, UINT64_MAX);
  }

  vkDeviceWaitIdle(device);
  expect_true("zero validation errors", ctx.validationErrorCount() == 0u);

  for (uint32_t s = 0; s < k_fif; ++s) {
    for (uint32_t k = 0; k < 8u; ++k) {
      slots[s].part[k].destroy();
    }
    slots[s].sum.destroy();
    slots[s].rb.destroy();
  }
  vkDestroyDescriptorPool(device, desc_pool, nullptr);
  vkDestroyPipeline(device, m_pipe, nullptr);
  vkDestroyPipelineLayout(device, m_pl, nullptr);
  vkDestroyDescriptorSetLayout(device, m_dsl, nullptr);
  vkDestroyPipeline(device, s_pipe, nullptr);
  vkDestroyPipelineLayout(device, s_pl, nullptr);
  vkDestroyDescriptorSetLayout(device, s_dsl, nullptr);
  vkDestroyPipeline(device, w_pipe, nullptr);
  vkDestroyPipelineLayout(device, w_pl, nullptr);
  vkDestroyDescriptorSetLayout(device, w_dsl, nullptr);
  if (destroy_dbg && test_messenger != VK_NULL_HANDLE) {
    destroy_dbg(ctx.getInstance(), test_messenger, nullptr);
  }
  transient_pool.shutdown();
  executor_zero.shutdown();
  executor_null.shutdown();
  executor.shutdown();
  alloc.shutdown();
  sync.shutdown();
  ctx.shutdown();
  jobs_zero.shutdown();
  jobs.shutdown();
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
  std::printf("vulkan_frame_graph_parallel_test OK\n");
  return 0;
}
