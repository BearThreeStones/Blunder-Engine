#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_executor.h"

#include <algorithm>
#include <chrono>
#include <limits>

#include "EASTL/unordered_map.h"

#include "runtime/core/base/macro.h"
#include "runtime/function/job/job_system.h"
#include "runtime/function/render/vulkan/vulkan_context.h"
#include "runtime/function/render/vulkan_backend/vulkan_frame_graph_recorder.h"

namespace Blunder::vulkan_backend {

VulkanFrameGraphExecutor::~VulkanFrameGraphExecutor() { shutdown(); }

void VulkanFrameGraphExecutor::initialize(VulkanContext* context,
                                          VulkanSync* sync,
                                          uint32_t frames_in_flight,
                                          JobSystem* job_system) {
  shutdown();
  if (context == nullptr || sync == nullptr ||
      context->getDevice() == VK_NULL_HANDLE) {
    return;
  }

  const uint32_t slot_count =
      frames_in_flight > 0u ? frames_in_flight
                            : VulkanSync::k_max_frames_in_flight;
  const uint32_t worker_slots =
      (job_system != nullptr && job_system->isInitialized())
          ? job_system->workerSlotCount()
          : 1u;

  m_context = context;
  m_sync = sync;
  m_job_system = job_system;
  m_warned_worker_mismatch = false;
  m_warned_non_owner = false;
  m_slot_sync.assign(slot_count, SlotSyncState{});
  m_pool_bank.initialize(m_context, slot_count, worker_slots);
}

void VulkanFrameGraphExecutor::shutdown() {
  if (m_context != nullptr && m_context->getDevice() != VK_NULL_HANDLE) {
    vkDeviceWaitIdle(m_context->getDevice());
  }
  m_pool_bank.shutdown();
  m_slot_sync.clear();
  m_job_scratch.clear();
  m_wave_cmds.clear();
  m_wave_ok.clear();
  m_wave_cpu_ms.clear();
  m_job_system = nullptr;
  m_sync = nullptr;
  m_context = nullptr;
  m_warned_worker_mismatch = false;
  m_warned_non_owner = false;
}

bool VulkanFrameGraphExecutor::isFrameSlotComplete(uint32_t frame_slot) const {
  if (m_context == nullptr || m_sync == nullptr ||
      frame_slot >= m_slot_sync.size()) {
    return true;
  }
  const SlotSyncState& state = m_slot_sync[frame_slot];
  if (state.recording) {
    return false;
  }
  if (state.last_graphics_timeline > 0 &&
      m_sync->waitValue(state.last_graphics_timeline, 0) != VK_SUCCESS) {
    return false;
  }
  if (state.last_compute_timeline > 0 &&
      m_sync->waitComputeValue(state.last_compute_timeline, 0) != VK_SUCCESS) {
    return false;
  }
  return true;
}

void VulkanFrameGraphExecutor::beginFrame(uint32_t frame_slot) {
  if (m_context == nullptr || m_context->getDevice() == VK_NULL_HANDLE ||
      frame_slot >= m_slot_sync.size()) {
    return;
  }
  SlotSyncState& state = m_slot_sync[frame_slot];
  ASSERT(!state.recording);

  const uint64_t timeout = std::numeric_limits<uint64_t>::max();
  if (m_sync != nullptr) {
    if (state.last_graphics_timeline > 0) {
      const VkResult res =
          m_sync->waitValue(state.last_graphics_timeline, timeout);
      if (res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanFrameGraphExecutor::beginFrame] wait graphics timeline "
            "failed: {}",
            static_cast<int>(res));
      }
    }
    if (state.last_compute_timeline > 0) {
      const VkResult res =
          m_sync->waitComputeValue(state.last_compute_timeline, timeout);
      if (res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanFrameGraphExecutor::beginFrame] wait compute timeline "
            "failed: {}",
            static_cast<int>(res));
      }
    }
  }

  m_pool_bank.resetFrame(frame_slot);
}

void VulkanFrameGraphExecutor::recordPassJob(void* data) {
  PassRecordJob* job = static_cast<PassRecordJob*>(data);
  const uint32_t worker_slot = job->jobs->currentWorkerSlot();
  VkCommandBuffer cmd = job->pools->acquirePrimary(job->frame_slot, worker_slot,
                                                   job->use_compute);

  VkCommandBufferBeginInfo begin_info{};
  begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  const VkResult begin_res = vkBeginCommandBuffer(cmd, &begin_info);
  if (begin_res != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanFrameGraphExecutor::recordPassJob] vkBeginCommandBuffer "
        "failed: {}",
        static_cast<int>(begin_res));
    return;
  }

  struct CmdEndGuard {
    VkCommandBuffer cmd{VK_NULL_HANDLE};
    bool ended{false};
    VkResult end() {
      if (ended || cmd == VK_NULL_HANDLE) {
        return VK_SUCCESS;
      }
      ended = true;
      return vkEndCommandBuffer(cmd);
    }
    ~CmdEndGuard() {
      if (!ended && cmd != VK_NULL_HANDLE) {
        vkEndCommandBuffer(cmd);
      }
    }
  } end_guard{cmd, false};

  VulkanFrameGraphRecorder local_recorder;
  local_recorder.bind(job->graph, cmd, job->queue, job->gfx_family,
                      job->comp_family, job->use_compute);
  FrameGraphExecuteResult exec_res{};
  if (job->capture_timing && job->out_cpu_ms != nullptr) {
    const auto t0 = std::chrono::steady_clock::now();
    exec_res = job->graph->executePass(job->pass, local_recorder);
    const auto t1 = std::chrono::steady_clock::now();
    *job->out_cpu_ms =
        std::chrono::duration<double, std::milli>(t1 - t0).count();
  } else {
    exec_res = job->graph->executePass(job->pass, local_recorder);
  }

  const VkResult end_res = end_guard.end();
  if (end_res != VK_SUCCESS) {
    LOG_FATAL(
        "[VulkanFrameGraphExecutor::recordPassJob] vkEndCommandBuffer "
        "failed: {}",
        static_cast<int>(end_res));
    return;
  }

  if (exec_res.ok) {
    *job->out_cmd = cmd;
    *job->out_ok = 1u;
  }
}

VulkanFrameGraphExecutor::ExecuteSubmitResult
VulkanFrameGraphExecutor::executeAndSubmit(FrameGraph& graph,
                                           const ExecuteSubmitParams& params) {
  ExecuteSubmitResult result{};
  if (m_context == nullptr || m_sync == nullptr ||
      params.frame_slot >= m_slot_sync.size()) {
    return result;
  }

  const auto& submissions = graph.submissions();
  if (submissions.empty()) {
    return result;
  }

  const bool has_dedicated_compute = m_context->hasDedicatedComputeQueue();
  if (graph.dedicatedAsyncComputeEnabled() && !has_dedicated_compute) {
    LOG_ERROR(
        "[VulkanFrameGraphExecutor::executeAndSubmit] graph was compiled for "
        "dedicated AsyncCompute, but device has no dedicated compute queue");
    return result;
  }

  SlotSyncState& slot_sync = m_slot_sync[params.frame_slot];
  ASSERT(!slot_sync.recording);
  struct RecordingGuard {
    bool* flag{nullptr};
    explicit RecordingGuard(bool* f) : flag(f) { *flag = true; }
    ~RecordingGuard() { *flag = false; }
  } recording_guard(&slot_sync.recording);

  JobSystem* jobs =
      params.job_system != nullptr ? params.job_system : m_job_system;
  bool can_parallel =
      params.enable_parallel_recording && jobs != nullptr &&
      jobs->isInitialized() && jobs->dedicatedWorkerCount() > 0u;
  if (can_parallel && !jobs->isOwnerThread()) {
    if (!m_warned_non_owner) {
      LOG_WARN(
          "[VulkanFrameGraphExecutor] executeAndSubmit called from non-owner "
          "thread; falling back to single-threaded recording");
      m_warned_non_owner = true;
    }
    can_parallel = false;
  }
  if (can_parallel && jobs->workerSlotCount() > m_pool_bank.workerSlotCount()) {
    if (!m_warned_worker_mismatch) {
      LOG_WARN(
          "[VulkanFrameGraphExecutor] JobSystem workerSlotCount ({}) exceeds "
          "pool bank workerSlotCount ({}); falling back to single-threaded "
          "recording",
          jobs->workerSlotCount(), m_pool_bank.workerSlotCount());
      m_warned_worker_mismatch = true;
    }
    can_parallel = false;
  }

  const uint32_t gfx_family = m_context->getGraphicsQueueFamily();
  const uint32_t comp_family = m_context->getComputeQueueFamily();
  VkQueue gfx_queue = m_context->getGraphicsQueue();
  VkQueue comp_queue = m_context->getComputeQueue();

  uint32_t first_graphics_sub = ~0u;
  uint32_t last_graphics_sub = ~0u;
  uint32_t first_compute_sub = ~0u;
  uint32_t last_compute_sub = ~0u;

  for (size_t i = 0; i < submissions.size(); ++i) {
    const bool use_compute =
        has_dedicated_compute &&
        (submissions[i].queue == FrameGraphQueueKind::AsyncCompute);
    if (use_compute) {
      if (first_compute_sub == ~0u) {
        first_compute_sub = static_cast<uint32_t>(i);
      }
      last_compute_sub = static_cast<uint32_t>(i);
    } else {
      if (first_graphics_sub == ~0u) {
        first_graphics_sub = static_cast<uint32_t>(i);
      }
      last_graphics_sub = static_cast<uint32_t>(i);
    }
  }

  eastl::unordered_map<uint64_t, uint64_t> graphics_sync_map;
  eastl::unordered_map<uint64_t, uint64_t> compute_sync_map;
  uint64_t max_graphics_waited_on_compute = 0;
  bool external_compute_wait_done = false;
  bool unsignaled_gfx_submitted = false;
  bool unsignaled_comp_submitted = false;
  struct PartialSubmitGuard {
    VkDevice device{VK_NULL_HANDLE};
    bool* ok{nullptr};
    bool* unsignaled_gfx{nullptr};
    bool* unsignaled_comp{nullptr};
    ~PartialSubmitGuard() {
      if (ok != nullptr && !(*ok) && device != VK_NULL_HANDLE &&
          ((*unsignaled_gfx) || (*unsignaled_comp))) {
        vkDeviceWaitIdle(device);
      }
    }
  } partial_submit_guard{m_context->getDevice(), &result.ok,
                           &unsignaled_gfx_submitted,
                           &unsignaled_comp_submitted};
  VulkanFrameGraphRecorder owner_recorder;
  eastl::vector<VkCommandBuffer> submit_cmds;

  for (size_t i = 0; i < submissions.size(); ++i) {
    const uint32_t sub_idx = static_cast<uint32_t>(i);
    const FrameGraphSubmission& sub = submissions[i];
    const bool use_compute =
        has_dedicated_compute &&
        (sub.queue == FrameGraphQueueKind::AsyncCompute);

    bool sub_has_parallel_wave = false;
    if (can_parallel) {
      for (const FrameGraphWave& wave : sub.waves) {
        if (wave.allow_parallel && wave.passes.size() > 1u) {
          sub_has_parallel_wave = true;
          break;
        }
      }
    }

    submit_cmds.clear();

    if (!sub_has_parallel_wave) {
      // Single-CB fast path on worker slot 0 (identical to Slice 3).
      VkCommandBuffer cmd =
          m_pool_bank.acquirePrimary(params.frame_slot, 0u, use_compute);

      VkCommandBufferBeginInfo begin_info{};
      begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
      begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
      const VkResult begin_res = vkBeginCommandBuffer(cmd, &begin_info);
      if (begin_res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanFrameGraphExecutor::executeAndSubmit] vkBeginCommandBuffer "
            "failed: {}",
            static_cast<int>(begin_res));
      }

      if (!use_compute && sub_idx == first_graphics_sub &&
          params.graphics_prologue) {
        params.graphics_prologue(cmd);
      } else if (use_compute && sub_idx == first_compute_sub &&
                 params.compute_prologue) {
        params.compute_prologue(cmd);
      }

      owner_recorder.bind(&graph, cmd, sub.queue, gfx_family, comp_family,
                          use_compute);
      if (!params.capture_pass_timings) {
        const FrameGraphExecuteResult exec_res =
            graph.executeSubmission(sub_idx, owner_recorder);
        if (!exec_res.ok) {
          vkEndCommandBuffer(cmd);
          return result;
        }
      } else {
        owner_recorder.beginSubmission(sub);
        for (size_t wi = 0; wi < sub.waves.size(); ++wi) {
          const uint32_t wave_idx = static_cast<uint32_t>(wi);
          const FrameGraphWave& wave = sub.waves[wi];
          graph.emitWaveBarriers(sub_idx, wave_idx, owner_recorder);
          for (const FrameGraphPassHandle pass : wave.passes) {
            const auto t0 = std::chrono::steady_clock::now();
            const FrameGraphExecuteResult pass_res =
                graph.executePass(pass, owner_recorder);
            const auto t1 = std::chrono::steady_clock::now();
            if (!pass_res.ok) {
              owner_recorder.endSubmission(sub);
              vkEndCommandBuffer(cmd);
              return result;
            }
            FrameGraphPassCpuTiming timing{};
            timing.pass_index = pass.index;
            timing.submission_index = sub_idx;
            timing.wave_index = wave_idx;
            timing.cpu_record_ms =
                std::chrono::duration<double, std::milli>(t1 - t0).count();
            timing.recorded_in_parallel = false;
            result.pass_timings.push_back(timing);
          }
        }
        graph.emitSubmissionReleaseBarriers(sub_idx, owner_recorder);
        owner_recorder.endSubmission(sub);
      }

      if (!use_compute && sub_idx == last_graphics_sub &&
          params.graphics_epilogue) {
        params.graphics_epilogue(cmd);
      }

      const VkResult end_res = vkEndCommandBuffer(cmd);
      if (end_res != VK_SUCCESS) {
        LOG_FATAL(
            "[VulkanFrameGraphExecutor::executeAndSubmit] vkEndCommandBuffer "
            "failed: {}",
            static_cast<int>(end_res));
      }

      submit_cmds.push_back(cmd);
    } else {
      VkCommandBuffer owner_cmd = VK_NULL_HANDLE;

      auto ensureOwnerCmd = [&]() -> VkCommandBuffer {
        if (owner_cmd != VK_NULL_HANDLE) {
          return owner_cmd;
        }
        owner_cmd =
            m_pool_bank.acquirePrimary(params.frame_slot, 0u, use_compute);
        VkCommandBufferBeginInfo begin_info{};
        begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        const VkResult begin_res = vkBeginCommandBuffer(owner_cmd, &begin_info);
        if (begin_res != VK_SUCCESS) {
          LOG_FATAL(
              "[VulkanFrameGraphExecutor::executeAndSubmit] "
              "vkBeginCommandBuffer failed: {}",
              static_cast<int>(begin_res));
        }
        return owner_cmd;
      };

      auto flushOwnerCmd = [&]() {
        if (owner_cmd == VK_NULL_HANDLE) {
          return;
        }
        const VkResult end_res = vkEndCommandBuffer(owner_cmd);
        if (end_res != VK_SUCCESS) {
          LOG_FATAL(
              "[VulkanFrameGraphExecutor::executeAndSubmit] "
              "vkEndCommandBuffer failed: {}",
              static_cast<int>(end_res));
        }
        submit_cmds.push_back(owner_cmd);
        owner_cmd = VK_NULL_HANDLE;
      };

      owner_recorder.bind(&graph, VK_NULL_HANDLE, sub.queue, gfx_family,
                          comp_family, use_compute);
      owner_recorder.beginSubmission(sub);

      if (!use_compute && sub_idx == first_graphics_sub &&
          params.graphics_prologue) {
        params.graphics_prologue(ensureOwnerCmd());
      } else if (use_compute && sub_idx == first_compute_sub &&
                 params.compute_prologue) {
        params.compute_prologue(ensureOwnerCmd());
      }

      for (size_t wi = 0; wi < sub.waves.size(); ++wi) {
        const uint32_t wave_idx = static_cast<uint32_t>(wi);
        const FrameGraphWave& wave = sub.waves[wi];
        if (wave.passes.empty()) {
          continue;
        }

        if (!wave.allow_parallel || wave.passes.size() <= 1u) {
          VkCommandBuffer cmd = ensureOwnerCmd();
          owner_recorder.bind(&graph, cmd, sub.queue, gfx_family, comp_family,
                              use_compute);
          graph.emitWaveBarriers(sub_idx, wave_idx, owner_recorder);
          for (const FrameGraphPassHandle pass : wave.passes) {
            if (params.capture_pass_timings) {
              const auto t0 = std::chrono::steady_clock::now();
              const FrameGraphExecuteResult pass_res =
                  graph.executePass(pass, owner_recorder);
              const auto t1 = std::chrono::steady_clock::now();
              if (!pass_res.ok) {
                flushOwnerCmd();
                owner_recorder.endSubmission(sub);
                return result;
              }
              FrameGraphPassCpuTiming timing{};
              timing.pass_index = pass.index;
              timing.submission_index = sub_idx;
              timing.wave_index = wave_idx;
              timing.cpu_record_ms =
                  std::chrono::duration<double, std::milli>(t1 - t0).count();
              timing.recorded_in_parallel = false;
              result.pass_timings.push_back(timing);
            } else if (!graph.executePass(pass, owner_recorder).ok) {
              flushOwnerCmd();
              owner_recorder.endSubmission(sub);
              return result;
            }
          }
          continue;
        }

        if (graph.waveHasPreBarriers(sub_idx, wave_idx)) {
          VkCommandBuffer cmd = ensureOwnerCmd();
          owner_recorder.bind(&graph, cmd, sub.queue, gfx_family, comp_family,
                              use_compute);
          graph.emitWaveBarriers(sub_idx, wave_idx, owner_recorder);
        }

        // End slot 0's owner CB strictly BEFORE submitting parallel jobs so
        // the owner thread may safely wait-help on slot 0 inside jobs->wait().
        flushOwnerCmd();

        const size_t pass_count = wave.passes.size();
        m_job_scratch.resize(pass_count);
        m_wave_cmds.assign(pass_count, VK_NULL_HANDLE);
        m_wave_ok.assign(pass_count, 0u);
        if (params.capture_pass_timings) {
          m_wave_cpu_ms.assign(pass_count, 0.0);
        }

        JobCounter wave_counter;
        for (size_t k = 0; k < pass_count; ++k) {
          PassRecordJob& job = m_job_scratch[k];
          job.graph = &graph;
          job.pools = &m_pool_bank;
          job.jobs = jobs;
          job.frame_slot = params.frame_slot;
          job.pass = wave.passes[k];
          job.queue = sub.queue;
          job.gfx_family = gfx_family;
          job.comp_family = comp_family;
          job.use_compute = use_compute;
          job.out_cmd = &m_wave_cmds[k];
          job.out_ok = &m_wave_ok[k];
          job.capture_timing = params.capture_pass_timings;
          job.out_cpu_ms =
              params.capture_pass_timings ? &m_wave_cpu_ms[k] : nullptr;
          jobs->submitPriority(&VulkanFrameGraphExecutor::recordPassJob, &job,
                               wave_counter);
        }

        jobs->wait(wave_counter);

        for (size_t k = 0; k < pass_count; ++k) {
          if (m_wave_ok[k] == 0u || m_wave_cmds[k] == VK_NULL_HANDLE) {
            LOG_ERROR(
                "[VulkanFrameGraphExecutor::executeAndSubmit] parallel pass "
                "record failed (sub={} wave={} pass={})",
                sub_idx, wave_idx, wave.passes[k].index);
            owner_recorder.endSubmission(sub);
            return result;
          }
          submit_cmds.push_back(m_wave_cmds[k]);
          if (params.capture_pass_timings) {
            FrameGraphPassCpuTiming timing{};
            timing.pass_index = wave.passes[k].index;
            timing.submission_index = sub_idx;
            timing.wave_index = wave_idx;
            timing.cpu_record_ms = m_wave_cpu_ms[k];
            timing.recorded_in_parallel = true;
            result.pass_timings.push_back(timing);
          }
        }

        result.parallel_waves_dispatched += 1u;
        result.parallel_passes_recorded += static_cast<uint32_t>(pass_count);
      }

      if (!sub.release_barriers.empty()) {
        VkCommandBuffer cmd = ensureOwnerCmd();
        owner_recorder.bind(&graph, cmd, sub.queue, gfx_family, comp_family,
                            use_compute);
        graph.emitSubmissionReleaseBarriers(sub_idx, owner_recorder);
      }

      if (!use_compute && sub_idx == last_graphics_sub &&
          params.graphics_epilogue) {
        params.graphics_epilogue(ensureOwnerCmd());
      }

      flushOwnerCmd();
      owner_recorder.endSubmission(sub);
    }

    eastl::vector<VulkanSync::TimelineWait> waits;
    waits.reserve(sub.waits.size() + 2);
    for (const FrameGraphSemaphoreWait& w : sub.waits) {
      const bool wait_compute =
          (w.source_queue == FrameGraphQueueKind::AsyncCompute);
      if (wait_compute) {
        auto it = compute_sync_map.find(w.timeline_value);
        if (it == compute_sync_map.end() || it->second == 0) {
          continue;
        }
        const VkPipelineStageFlags stage =
            toVkPipelineStageFlagsForQueue(w.dst_stages, sub.queue, use_compute);
        waits.push_back(VulkanSync::TimelineWait{
            m_sync->computeTimelineSemaphore(), it->second, stage});
        if (!use_compute && it->second > max_graphics_waited_on_compute) {
          max_graphics_waited_on_compute = it->second;
        }
      } else {
        auto it = graphics_sync_map.find(w.timeline_value);
        if (it == graphics_sync_map.end() || it->second == 0) {
          continue;
        }
        const VkPipelineStageFlags stage =
            toVkPipelineStageFlagsForQueue(w.dst_stages, sub.queue, use_compute);
        waits.push_back(VulkanSync::TimelineWait{
            m_sync->timelineSemaphore(), it->second, stage});
      }
    }

    if (use_compute && !external_compute_wait_done &&
        params.async_compute_external_wait_value > 0 &&
        sub_idx == first_compute_sub) {
      constexpr VkPipelineStageFlags k_compute_legal_stages =
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT |
          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
          VK_PIPELINE_STAGE_TRANSFER_BIT |
          VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
      VkPipelineStageFlags ext_stage =
          params.async_compute_external_wait_stage & k_compute_legal_stages;
      if (ext_stage == 0) {
        ext_stage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
      }
      waits.push_back(VulkanSync::TimelineWait{
          m_sync->timelineSemaphore(),
          params.async_compute_external_wait_value, ext_stage});
      external_compute_wait_done = true;
    }

    if (!use_compute && sub_idx == last_graphics_sub &&
        result.final_compute_timeline > max_graphics_waited_on_compute) {
      waits.push_back(VulkanSync::TimelineWait{
          m_sync->computeTimelineSemaphore(), result.final_compute_timeline,
          VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT});
      max_graphics_waited_on_compute = result.final_compute_timeline;
    }

    const bool need_signal =
        (sub.signal_value != 0) ||
        (!use_compute && sub_idx == last_graphics_sub) ||
        (use_compute && sub_idx == last_compute_sub);

    const uint64_t signaled = m_sync->queueSubmitTimeline(
        use_compute ? comp_queue : gfx_queue, use_compute,
        submit_cmds.empty() ? nullptr : submit_cmds.data(),
        static_cast<uint32_t>(submit_cmds.size()),
        waits.empty() ? nullptr : waits.data(),
        static_cast<uint32_t>(waits.size()), need_signal);

    result.command_buffers_submitted +=
        static_cast<uint32_t>(submit_cmds.size());

    if (use_compute) {
      ++result.compute_submissions;
      if (sub.signal_value != 0) {
        compute_sync_map[sub.signal_value] = signaled;
      }
      if (signaled > 0) {
        if (signaled > result.final_compute_timeline) {
          result.final_compute_timeline = signaled;
        }
        slot_sync.last_compute_timeline =
            std::max(slot_sync.last_compute_timeline, signaled);
        unsignaled_comp_submitted = false;
      } else if (!submit_cmds.empty()) {
        unsignaled_comp_submitted = true;
      }
    } else {
      ++result.graphics_submissions;
      if (sub.signal_value != 0) {
        graphics_sync_map[sub.signal_value] = signaled;
      }
      if (signaled > 0) {
        if (signaled > result.final_graphics_timeline) {
          result.final_graphics_timeline = signaled;
        }
        slot_sync.last_graphics_timeline =
            std::max(slot_sync.last_graphics_timeline, signaled);
        unsignaled_gfx_submitted = false;
      } else if (!submit_cmds.empty()) {
        unsignaled_gfx_submitted = true;
      }
    }
  }

  result.ok = true;
  return result;
}

}  // namespace Blunder::vulkan_backend
