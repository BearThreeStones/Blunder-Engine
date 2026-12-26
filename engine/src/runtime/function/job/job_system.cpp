#include "runtime/function/job/job_system.h"

#include "runtime/core/base/macro.h"
#include "runtime/core/log/log_access.h"
#include "runtime/core/log/log_system.h"
#include "runtime/function/debug/frame_timing_service.h"
#include "runtime/function/debug/tracy_instrument.h"
#include "runtime/function/global/global_context.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>

namespace Blunder {

namespace {

struct ThreadWorkerBinding {
  const JobSystem* system{nullptr};
  uint32_t slot{0};
};

thread_local ThreadWorkerBinding t_worker_binding{};

struct ScopedWorkerBinding {
  ThreadWorkerBinding prev{};
  ScopedWorkerBinding(const JobSystem* sys, uint32_t slot)
      : prev(t_worker_binding) {
    t_worker_binding = ThreadWorkerBinding{sys, slot};
  }
  ~ScopedWorkerBinding() { t_worker_binding = prev; }
};

}  // namespace

JobSystem::~JobSystem() {
  try {
    shutdown();
  } catch (...) {
    std::abort();
  }
}

uint32_t JobSystem::defaultDedicatedWorkerCount() {
  const unsigned hardware_threads = std::thread::hardware_concurrency();
  if (hardware_threads == 0) {
    return 0;
  }
  return hardware_threads - 1;
}

void JobSystem::initialize() {
  initialize(defaultDedicatedWorkerCount());
}

void JobSystem::joinWorkers() {
  {
    std::lock_guard lock(m_mutex);
    m_stop = true;
  }
  m_wake_cv.notify_all();
  for (std::thread& worker : m_workers) {
    if (worker.joinable()) {
      try {
        worker.join();
      } catch (...) {
        std::abort();
      }
    }
  }
  m_workers.clear();
}

void JobSystem::initialize(uint32_t dedicated_worker_count) {
  shutdown();
  m_owner_thread = std::this_thread::get_id();
  {
    std::lock_guard lock(m_mutex);
    m_stop = false;
    m_outstanding = 0;
    m_priority_queue.clear();
    m_queue.clear();
  }
  m_range_jobs.clear();
  m_dedicated_worker_count = dedicated_worker_count;
  m_workers.reserve(dedicated_worker_count);
  try {
    for (uint32_t i = 0; i < dedicated_worker_count; ++i) {
      m_workers.emplace_back([this, i]() {
#ifdef TRACY_ENABLE
        char name[32];
        std::snprintf(name, sizeof(name), "Job %u", i);
        tracy::SetThreadName(name);
#endif
        workerLoop(i);
      });
    }
  } catch (...) {
    joinWorkers();
    throw;
  }
  m_initialized = true;
}

void JobSystem::shutdown() {
  if (!m_initialized && m_workers.empty()) {
    return;
  }
  if (m_initialized) {
    assertOwner();
    wait();
  }
  joinWorkers();
  m_priority_queue.clear();
  m_queue.clear();
  m_range_jobs.clear();
  m_outstanding = 0;
  m_initialized = false;
}

void JobSystem::submit(JobFunction function, void* job_data) {
  ASSERT(m_initialized);
  assertOwner();
  ASSERT(function != nullptr);
  {
    std::lock_guard lock(m_mutex);
    ASSERT(!m_stop);
    m_queue.push_back(JobItem{function, job_data, nullptr});
    ++m_outstanding;
  }
  m_wake_cv.notify_one();
}

void JobSystem::submitPriority(JobFunction function, void* job_data,
                               JobCounter& counter) {
  ASSERT(m_initialized);
  assertOwner();
  ASSERT(function != nullptr);
  {
    std::lock_guard lock(m_mutex);
    ASSERT(!m_stop);
    counter.m_remaining.fetch_add(1u, std::memory_order_relaxed);
    m_priority_queue.push_back(JobItem{function, job_data, &counter});
    ++m_outstanding;
  }
  m_wake_cv.notify_one();
}

void JobSystem::wait() {
  ASSERT(m_initialized);
  assertOwner();
  for (;;) {
    JobItem item{};
    {
      std::unique_lock lock(m_mutex);
      if (m_outstanding == 0) {
        return;
      }
      if (!m_priority_queue.empty()) {
        item = m_priority_queue.front();
        m_priority_queue.pop_front();
      } else if (!m_queue.empty()) {
        item = m_queue.front();
        m_queue.pop_front();
      } else {
        m_done_cv.wait(lock, [this]() { return m_outstanding == 0; });
        return;
      }
    }
    runJob(item);
  }
}

void JobSystem::wait(JobCounter& counter) {
  ASSERT(m_initialized);
  assertOwner();
  for (;;) {
    JobItem item{};
    bool found = false;
    {
      std::unique_lock lock(m_mutex);
      if (counter.isComplete()) {
        return;
      }
      for (auto it = m_priority_queue.begin(); it != m_priority_queue.end();
           ++it) {
        if (it->counter == &counter) {
          item = *it;
          m_priority_queue.erase(it);
          found = true;
          break;
        }
      }
      if (!found) {
        m_done_cv.wait(lock, [this, &counter]() {
          if (counter.isComplete()) {
            return true;
          }
          for (const JobItem& queued : m_priority_queue) {
            if (queued.counter == &counter) {
              return true;
            }
          }
          return false;
        });
        continue;
      }
    }
    runJob(item);
  }
}

void JobSystem::parallelFor(uint32_t begin, uint32_t end,
                            ParallelForFunction function, void* job_data) {
  ASSERT(m_initialized);
  assertOwner();
  ASSERT(function != nullptr);
  if (begin >= end) {
    return;
  }
  const uint32_t total = end - begin;
  uint32_t chunk_count = m_dedicated_worker_count + 1;
  if (chunk_count > total) {
    chunk_count = total;
  }
  m_range_jobs.clear();
  m_range_jobs.resize(chunk_count);
  const uint32_t base = total / chunk_count;
  const uint32_t remainder = total % chunk_count;
  uint32_t cursor = begin;
  for (uint32_t i = 0; i < chunk_count; ++i) {
    const uint32_t length = base + (i < remainder ? 1u : 0u);
    m_range_jobs[i].function = function;
    m_range_jobs[i].job_data = job_data;
    m_range_jobs[i].begin = cursor;
    m_range_jobs[i].end = cursor + length;
    cursor += length;
  }
  try {
    for (uint32_t i = 0; i < chunk_count; ++i) {
      submit(&runRangeJob, &m_range_jobs[i]);
    }
    wait();
  } catch (...) {
    wait();
    m_range_jobs.clear();
    throw;
  }
  m_range_jobs.clear();
}

uint32_t JobSystem::currentWorkerSlot() const {
  if (t_worker_binding.system == this) {
    return t_worker_binding.slot;
  }
  if (m_initialized) {
    assertOwner();
  }
  return 0u;
}

void JobSystem::assertOwner() const {
  ASSERT(isOwnerThread());
}

void JobSystem::workerLoop(uint32_t dedicated_index) {
  ScopedWorkerBinding binding(this, dedicated_index + 1u);
  for (;;) {
    JobItem item{};
    {
      std::unique_lock lock(m_mutex);
      m_wake_cv.wait(lock, [this]() {
        return m_stop || !m_priority_queue.empty() || !m_queue.empty();
      });
      if (!m_priority_queue.empty()) {
        item = m_priority_queue.front();
        m_priority_queue.pop_front();
      } else if (!m_queue.empty()) {
        item = m_queue.front();
        m_queue.pop_front();
      } else {
        return;
      }
    }
    runJob(item);
  }
}

void JobSystem::runJob(const JobItem& item) {
  ZoneScopedN("Job");
  FrameTimingService* timing = g_runtime_global_context.m_frame_timing.get();
  const auto start = std::chrono::steady_clock::now();
  try {
    item.function(item.job_data);
  } catch (const std::exception& e) {
    // Texture/mesh CPU jobs can throw std::bad_alloc on huge assets. abort()
    // raised the CRT dialog during Play; drop the job instead.
    if (LogSystem* log = getLogSystem()) {
      log->log(LogSystem::LogLevel::error, "[JobSystem] job threw: {}", e.what());
    } else {
      std::fprintf(stderr, "[JobSystem] job threw: %s\n", e.what());
    }
  } catch (...) {
    if (LogSystem* log = getLogSystem()) {
      log->log(LogSystem::LogLevel::error, "[JobSystem] job threw unknown exception");
    } else {
      std::fprintf(stderr, "[JobSystem] job threw unknown exception\n");
    }
  }
  if (timing != nullptr) {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now() - start)
                        .count();
    if (ns > 0) {
      timing->addJobWorkNs(static_cast<uint64_t>(ns));
    }
  }
  {
    std::lock_guard lock(m_mutex);
    ASSERT(m_outstanding > 0);
    --m_outstanding;
    bool notify = (m_outstanding == 0);
    if (item.counter != nullptr) {
      ASSERT(item.counter->m_remaining.load(std::memory_order_relaxed) > 0u);
      if (item.counter->m_remaining.fetch_sub(1u, std::memory_order_acq_rel) ==
          1u) {
        notify = true;
      }
    }
    if (notify) {
      m_done_cv.notify_all();
    }
  }
}

void JobSystem::runRangeJob(void* job_data) {
  RangeJob* range = static_cast<RangeJob*>(job_data);
  range->function(range->begin, range->end, range->job_data);
}

}  // namespace Blunder
