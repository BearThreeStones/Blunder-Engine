#include "runtime/function/job/job_system.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

struct SlotWrite {
  int* slots;
  uint32_t index;
  int value;
};

void writeSlot(void* job_data) {
  SlotWrite* write = static_cast<SlotWrite*>(job_data);
  write->slots[write->index] = write->value;
}

void fillSlots(uint32_t begin, uint32_t end, void* job_data) {
  int* slots = static_cast<int*>(job_data);
  for (uint32_t i = begin; i < end; ++i) {
    slots[i] = static_cast<int>(i + 1);
  }
}

void throwJob(void* job_data) {
  (void)job_data;
  throw std::runtime_error("job boom");
}

void runBufferBatch(Blunder::JobSystem& jobs, const char* label) {
  constexpr uint32_t k_count = 8;
  int slots[k_count];
  SlotWrite writes[k_count];
  for (uint32_t i = 0; i < k_count; ++i) {
    slots[i] = 0;
    writes[i].slots = slots;
    writes[i].index = i;
    writes[i].value = static_cast<int>(i + 1);
    jobs.submit(&writeSlot, &writes[i]);
  }
  jobs.wait();
  bool ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (slots[i] != static_cast<int>(i + 1)) {
      ok = false;
      break;
    }
  }
  expect_true(label, ok);
}

void runEdgeCases(Blunder::JobSystem& jobs) {
  jobs.wait();
  expect_true("wait with no jobs returns", jobs.isInitialized());

  int sentinel[4] = {7, 7, 7, 7};
  jobs.parallelFor(2, 2, &fillSlots, sentinel);
  jobs.parallelFor(3, 1, &fillSlots, sentinel);
  expect_true("empty and inverted parallelFor are no-ops",
              sentinel[0] == 7 && sentinel[3] == 7);

  int slots[6] = {};
  jobs.parallelFor(2, 6, &fillSlots, slots);
  expect_true("offset parallelFor writes [begin,end)",
              slots[0] == 0 && slots[1] == 0 && slots[2] == 3 && slots[5] == 6);
}

void runParallelFor(Blunder::JobSystem& jobs, const char* label) {
  constexpr uint32_t k_count = 8;
  int slots[k_count];
  for (uint32_t i = 0; i < k_count; ++i) {
    slots[i] = 0;
  }
  jobs.parallelFor(0, k_count, &fillSlots, slots);
  bool ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (slots[i] != static_cast<int>(i + 1)) {
      ok = false;
      break;
    }
  }
  expect_true(label, ok);
}

struct WorkerSlotCheckContext {
  Blunder::JobSystem* jobs{nullptr};
  std::atomic<uint32_t> active_mask{0};
  std::atomic<uint32_t> seen_mask{0};
  std::atomic<bool> out_of_range{false};
  std::atomic<bool> collision{false};
  std::atomic<uint32_t> completed{0};
};

void checkWorkerSlotJob(void* job_data) {
  WorkerSlotCheckContext* ctx = static_cast<WorkerSlotCheckContext*>(job_data);
  const uint32_t slot = ctx->jobs->currentWorkerSlot();
  if (slot >= ctx->jobs->workerSlotCount() || slot >= 32u) {
    ctx->out_of_range.store(true, std::memory_order_relaxed);
    ctx->completed.fetch_add(1u, std::memory_order_relaxed);
    return;
  }
  const uint32_t bit = 1u << slot;
  const uint32_t prev = ctx->active_mask.fetch_or(bit, std::memory_order_acq_rel);
  if ((prev & bit) != 0u) {
    ctx->collision.store(true, std::memory_order_relaxed);
  }
  ctx->seen_mask.fetch_or(bit, std::memory_order_relaxed);
  std::this_thread::sleep_for(std::chrono::milliseconds(5));
  ctx->active_mask.fetch_and(~bit, std::memory_order_acq_rel);
  ctx->completed.fetch_add(1u, std::memory_order_relaxed);
}

void runWorkerSlotTests() {
  using namespace Blunder;

  // 0-worker mode always reports slot 0.
  {
    JobSystem jobs;
    jobs.initialize(0);
    expect_true("0-worker slotCount == 1", jobs.workerSlotCount() == 1u);
    expect_true("0-worker owner slot == 0", jobs.currentWorkerSlot() == 0u);
    WorkerSlotCheckContext ctx{&jobs};
    for (int i = 0; i < 4; ++i) {
      jobs.submit(&checkWorkerSlotJob, &ctx);
    }
    jobs.wait();
    expect_true("0-worker jobs no collision/oob",
                !ctx.collision.load() && !ctx.out_of_range.load() &&
                    ctx.seen_mask.load() == 1u && ctx.completed.load() == 4u);
    jobs.shutdown();
  }

  // 4 dedicated workers -> 5 distinct slots, zero concurrent collisions.
  {
    JobSystem jobs;
    jobs.initialize(4);
    expect_true("4-worker slotCount == 5", jobs.workerSlotCount() == 5u);
    expect_true("4-worker owner direct slot == 0",
                jobs.currentWorkerSlot() == 0u);
    WorkerSlotCheckContext ctx{&jobs};
    for (int i = 0; i < 16; ++i) {
      jobs.submit(&checkWorkerSlotJob, &ctx);
    }
    jobs.wait();
    expect_true("4-worker jobs completed", ctx.completed.load() == 16u);
    expect_true("4-worker no out-of-range slot", !ctx.out_of_range.load());
    expect_true("4-worker no concurrent slot collision", !ctx.collision.load());
    expect_true("4-worker active mask cleared", ctx.active_mask.load() == 0u);
    uint32_t mask = ctx.seen_mask.load();
    uint32_t distinct_slots = 0u;
    for (uint32_t m = mask; m != 0u; m >>= 1u) {
      distinct_slots += (m & 1u);
    }
    expect_true("4-worker multiple slots observed",
                distinct_slots >= 2u && (mask & ~0x1fu) == 0u);

    // Multi-instance TLS isolation: calling a second instance's
    // currentWorkerSlot() from the owner thread always returns 0.
    JobSystem other;
    other.initialize(2);
    expect_true("second instance slotCount == 3", other.workerSlotCount() == 3u);
    expect_true("second instance owner slot == 0",
                other.currentWorkerSlot() == 0u);
    expect_true("first instance owner slot still == 0",
                jobs.currentWorkerSlot() == 0u);
    other.shutdown();
    jobs.shutdown();
  }
}

struct PriorityGateContext {
  std::atomic<bool> gate_open{false};
  std::atomic<bool> bg_entered{false};
  std::atomic<bool> bg_done{false};
  std::atomic<uint32_t> prio_done{0};
};

void blockedBgJob(void* job_data) {
  auto* ctx = static_cast<PriorityGateContext*>(job_data);
  ctx->bg_entered.store(true, std::memory_order_release);
  while (!ctx->gate_open.load(std::memory_order_acquire)) {
    std::this_thread::yield();
  }
  ctx->bg_done.store(true, std::memory_order_release);
}

void fastPrioJob(void* job_data) {
  auto* ctx = static_cast<PriorityGateContext*>(job_data);
  ctx->prio_done.fetch_add(1u, std::memory_order_acq_rel);
}

void runPriorityCounterTest() {
  using namespace Blunder;
  JobSystem jobs;
  jobs.initialize(2);
  PriorityGateContext ctx{};

  // Fill both workers with blocked background jobs (simulates streaming I/O).
  jobs.submit(&blockedBgJob, &ctx);
  jobs.submit(&blockedBgJob, &ctx);
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!ctx.bg_entered.load(std::memory_order_acquire) &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }

  // Priority counter wait must complete without draining or waiting for bg.
  JobCounter counter;
  for (int i = 0; i < 4; ++i) {
    jobs.submitPriority(&fastPrioJob, &ctx, counter);
  }
  jobs.wait(counter);
  expect_true("priority wait completes all prio jobs",
              counter.isComplete() && ctx.prio_done.load() == 4u);
  expect_true("priority wait does not wait for background jobs",
              !ctx.bg_done.load());

  ctx.gate_open.store(true, std::memory_order_release);
  jobs.shutdown();
  expect_true("shutdown drains background jobs", ctx.bg_done.load());
}

}  // namespace

int main() {
  using namespace Blunder;

  {
    JobSystem jobs;
    jobs.initialize(0);
    expect_true("zero workers initialized", jobs.isInitialized());
    expect_true("zero dedicated workers", jobs.dedicatedWorkerCount() == 0);
    runBufferBatch(jobs, "zero workers buffer batch");
    runParallelFor(jobs, "zero workers parallelFor");
    runEdgeCases(jobs);
    jobs.submit(&throwJob, nullptr);
    jobs.wait();
    expect_true("throwing job does not abort wait", jobs.isInitialized());
    jobs.shutdown();
    expect_true("zero workers shutdown", !jobs.isInitialized());
  }

  {
    JobSystem jobs;
    jobs.initialize();
    const uint32_t expected = JobSystem::defaultDedicatedWorkerCount();
    expect_true("default worker count", jobs.dedicatedWorkerCount() == expected);
    const unsigned hardware = std::thread::hardware_concurrency();
    const uint32_t formula = hardware == 0 ? 0 : hardware - 1;
    expect_true("default matches N-1", expected == formula);
    runBufferBatch(jobs, "default workers buffer batch");
    runParallelFor(jobs, "default workers parallelFor");
    runEdgeCases(jobs);
    jobs.submit(&throwJob, nullptr);
    jobs.wait();
    expect_true("throwing job on workers does not abort", jobs.isInitialized());
    jobs.shutdown();
    expect_true("default workers shutdown", !jobs.isInitialized());
  }

  {
    JobSystem jobs;
    jobs.initialize(0);
    int slot = 0;
    SlotWrite write{&slot, 0, 42};
    jobs.submit(&writeSlot, &write);
    jobs.shutdown();
    expect_true("shutdown drains outstanding",
                slot == 42 && !jobs.isInitialized());
  }

  runWorkerSlotTests();
  runPriorityCounterTest();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
