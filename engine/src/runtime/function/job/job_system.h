#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/deque.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace Blunder {

using JobFunction = void (*)(void* job_data);
using ParallelForFunction = void (*)(uint32_t begin, uint32_t end,
                                     void* job_data);

/// Per-batch completion counter allowing callers (such as FrameGraph wave
/// recording) to wait only on their own submitted jobs without draining
/// unrelated background streaming work.
class JobCounter final {
 public:
  JobCounter() = default;
  JobCounter(const JobCounter&) = delete;
  JobCounter& operator=(const JobCounter&) = delete;

  bool isComplete() const {
    return m_remaining.load(std::memory_order_acquire) == 0u;
  }

 private:
  friend class JobSystem;
  std::atomic<uint32_t> m_remaining{0};
};

class BLUNDER_CORE_API JobSystem final {
 public:
  JobSystem() = default;
  ~JobSystem();

  JobSystem(const JobSystem&) = delete;
  JobSystem& operator=(const JobSystem&) = delete;
  JobSystem(JobSystem&&) = delete;
  JobSystem& operator=(JobSystem&&) = delete;

  static uint32_t defaultDedicatedWorkerCount();

  void initialize();
  void initialize(uint32_t dedicated_worker_count);
  void shutdown();

  void submit(JobFunction function, void* job_data);
  /// Submits a high-priority job (popped before normal background jobs)
  /// tracked by `counter`. Must be waited via `wait(counter)` so waiting
  /// never drains unrelated background jobs in the normal queue.
  void submitPriority(JobFunction function, void* job_data,
                      JobCounter& counter);
  void wait();
  void wait(JobCounter& counter);

  /// Existing 4-arg overload preserved (delegates with min_grain = 1u).
  void parallelFor(uint32_t begin, uint32_t end, ParallelForFunction function,
                   void* job_data);

  /// Grain-controlled fork-join parallelFor. Guarantees every worker chunk has
  /// at least `max(min_grain, 1u)` elements (falling back to inline serial
  /// execution when `dedicatedWorkerCount() == 0`, `(end - begin) / grain < 2`,
  /// or called re-entrantly). Never blocks on or steals background `submit()`
  /// jobs from `m_queue`.
  void parallelFor(uint32_t begin, uint32_t end, uint32_t min_grain,
                   ParallelForFunction function, void* job_data);

  uint32_t dedicatedWorkerCount() const { return m_dedicated_worker_count; }
  uint32_t workerSlotCount() const { return m_dedicated_worker_count + 1u; }
  uint32_t currentWorkerSlot() const;
  bool isInitialized() const { return m_initialized; }
  bool isOwnerThread() const {
    return m_initialized && std::this_thread::get_id() == m_owner_thread;
  }

  /// True iff `parallelFor(0, count, min_grain, ...)` would split across >= 2
  /// chunks on the current thread (initialized, owner thread, >= 1 dedicated
  /// worker, not inside an active parallelFor, and count >= 2 * max(min_grain, 1)).
  bool canDispatchParallel(uint32_t count, uint32_t min_grain) const;

 private:
  struct JobItem {
    JobFunction function{nullptr};
    void* job_data{nullptr};
    JobCounter* counter{nullptr};
  };

  struct ActiveParallelBatch {
    ParallelForFunction function{nullptr};
    void* job_data{nullptr};
    uint32_t begin{0};
    uint32_t base{0};
    uint32_t remainder{0};
    uint32_t chunk_count{0};
    std::atomic<uint32_t> next_chunk{0};
    uint32_t pending_helpers{0};  // guarded by m_mutex
    uint32_t active_helpers{0};   // guarded by m_mutex
  };

  void assertOwner() const;
  void joinWorkers();
  void workerLoop(uint32_t dedicated_index);
  void runJob(const JobItem& item);
  void runParallelBatch(ActiveParallelBatch& batch) noexcept;
  static void runParallelChunk(ParallelForFunction function, uint32_t begin,
                               uint32_t end, void* job_data) noexcept;

  std::mutex m_mutex;
  std::condition_variable m_wake_cv;
  std::condition_variable m_done_cv;
  std::condition_variable m_batch_done_cv;
  eastl::deque<JobItem> m_priority_queue;
  eastl::deque<JobItem> m_queue;
  ActiveParallelBatch* m_active_batch{nullptr};  // guarded by m_mutex
  std::vector<std::thread> m_workers;
  std::thread::id m_owner_thread{};
  uint32_t m_dedicated_worker_count{0};
  uint32_t m_outstanding{0};
  bool m_stop{false};
  bool m_initialized{false};
  bool m_in_parallel_for{false};  // owner-thread-only re-entrancy guard
};

/// Safe ergonomic dispatch helper for hot systems. Falls back cleanly to inline
/// serial `fn(begin, end)` with zero mutex/atomic overhead when `job_system` is
/// nullptr, uninitialized, 0-worker, called off the owner thread, re-entrant,
/// or below `2 * min_grain`.
template <typename Fn>
inline void parallelForRange(JobSystem* job_system, uint32_t begin,
                             uint32_t end, uint32_t min_grain, Fn&& fn) {
  if (begin >= end) {
    return;
  }
  const uint32_t total = end - begin;
  if (job_system == nullptr || !job_system->canDispatchParallel(total, min_grain)) {
    fn(begin, end);
    return;
  }
  struct Context {
    Fn* callback;
  };
  Context ctx{&fn};
  job_system->parallelFor(
      begin, end, min_grain,
      [](uint32_t c_begin, uint32_t c_end, void* raw) {
        (*static_cast<Context*>(raw)->callback)(c_begin, c_end);
      },
      &ctx);
}

}  // namespace Blunder
