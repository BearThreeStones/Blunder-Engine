#include "runtime/function/job/job_system.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <vector>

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

void testMinGrainChunking() {
  Blunder::JobSystem jobs;
  jobs.initialize(4);

  const uint32_t grains[] = {0u, 1u, 64u, 128u, 1024u};
  for (uint32_t raw_grain : grains) {
    const uint32_t eff_grain = (raw_grain == 0u) ? 1u : raw_grain;
    const uint32_t counts[] = {
        0u,
        1u,
        eff_grain > 0u ? eff_grain - 1u : 0u,
        eff_grain,
        (eff_grain * 2u) > 0u ? (eff_grain * 2u - 1u) : 0u,
        eff_grain * 2u,
        eff_grain * 2u + 1u,
        10000u,
    };
    for (uint32_t n : counts) {
      std::vector<int> slots(n, 0);
      std::atomic<bool> grain_ok{true};
      std::atomic<uint32_t> chunk_calls{0};
      struct Ctx {
        int* slots;
        uint32_t n;
        uint32_t eff_grain;
        std::atomic<bool>* grain_ok;
        std::atomic<uint32_t>* chunk_calls;
      } ctx{slots.data(), n, eff_grain, &grain_ok, &chunk_calls};

      jobs.parallelFor(
          0u, n, raw_grain,
          [](uint32_t b, uint32_t e, void* raw) {
            Ctx* c = static_cast<Ctx*>(raw);
            c->chunk_calls->fetch_add(1u, std::memory_order_relaxed);
            const uint32_t len = e - b;
            if (c->n >= c->eff_grain * 2u && len < c->eff_grain) {
              c->grain_ok->store(false, std::memory_order_relaxed);
            }
            for (uint32_t i = b; i < e; ++i) {
              c->slots[i] += 1;
            }
          },
          &ctx);

      expect_true("min_grain chunk length valid", grain_ok.load());
      if (n > 0u && n < eff_grain * 2u) {
        expect_true("below 2*grain runs single chunk",
                    chunk_calls.load() == 1u);
      }
      if (n == 0u) {
        expect_true("empty range runs zero chunks", chunk_calls.load() == 0u);
      }
      bool all_one = true;
      for (uint32_t i = 0; i < n; ++i) {
        if (slots[i] != 1) {
          all_one = false;
          break;
        }
      }
      expect_true("min_grain exact coverage", all_one);
    }
  }

  jobs.shutdown();
}

void testHighRangeOverflowSafety() {
  Blunder::JobSystem jobs;
  jobs.initialize(4);

  constexpr uint32_t k_begin = 0xFFFFF000u;
  constexpr uint32_t k_end = 0xFFFFF800u;
  constexpr uint32_t k_count = k_end - k_begin;
  std::vector<int> hits(k_count, 0);
  struct Ctx {
    int* hits;
    uint32_t base;
    uint32_t end;
    std::atomic<bool> in_bounds{true};
  } ctx{hits.data(), k_begin, k_end};

  jobs.parallelFor(
      k_begin, k_end, 64u,
      [](uint32_t b, uint32_t e, void* raw) {
        Ctx* c = static_cast<Ctx*>(raw);
        if (b < c->base || e > c->end || b >= e) {
          c->in_bounds.store(false, std::memory_order_relaxed);
          return;
        }
        for (uint32_t i = b; i < e; ++i) {
          c->hits[i - c->base] += 1;
        }
      },
      &ctx);

  expect_true("high range in bounds", ctx.in_bounds.load());
  bool all_one = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (hits[i] != 1) {
      all_one = false;
      break;
    }
  }
  expect_true("high range exact coverage", all_one);

  // Check UINT32_MAX upper boundary without overflow.
  constexpr uint32_t k_max_begin = 0xFFFFFC00u;
  constexpr uint32_t k_max_end = 0xFFFFFFFFu;
  constexpr uint32_t k_max_count = k_max_end - k_max_begin;
  std::vector<int> max_hits(k_max_count, 0);
  Ctx max_ctx{max_hits.data(), k_max_begin, k_max_end};
  jobs.parallelFor(
      k_max_begin, k_max_end, 64u,
      [](uint32_t b, uint32_t e, void* raw) {
        Ctx* c = static_cast<Ctx*>(raw);
        if (b < c->base || e > c->end || b >= e) {
          c->in_bounds.store(false, std::memory_order_relaxed);
          return;
        }
        for (uint32_t i = b; i < e; ++i) {
          c->hits[i - c->base] += 1;
        }
      },
      &max_ctx);
  expect_true("UINT32_MAX boundary in bounds", max_ctx.in_bounds.load());
  bool max_ok = true;
  for (uint32_t i = 0; i < k_max_count; ++i) {
    if (max_hits[i] != 1) {
      max_ok = false;
      break;
    }
  }
  expect_true("UINT32_MAX boundary exact coverage", max_ok);

  jobs.shutdown();
}

void testFallbacks() {
  constexpr uint32_t k_count = 512u;
  std::vector<int> out(k_count, 0);

  Blunder::parallelForRange(nullptr, 0u, k_count, 64u,
                            [&](uint32_t b, uint32_t e) {
                              for (uint32_t i = b; i < e; ++i) {
                                out[i] = static_cast<int>(i + 10);
                              }
                            });
  bool ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (out[i] != static_cast<int>(i + 10)) {
      ok = false;
      break;
    }
  }
  expect_true("parallelForRange(nullptr) runs inline", ok);

  Blunder::JobSystem uninit_jobs;
  expect_true("uninit canDispatchParallel false",
              !uninit_jobs.canDispatchParallel(10000u, 1u));
  expect_true("uninit isOwnerThread false", !uninit_jobs.isOwnerThread());
  std::fill(out.begin(), out.end(), 0);
  Blunder::parallelForRange(&uninit_jobs, 0u, k_count, 64u,
                            [&](uint32_t b, uint32_t e) {
                              for (uint32_t i = b; i < e; ++i) {
                                out[i] = static_cast<int>(i + 20);
                              }
                            });
  ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (out[i] != static_cast<int>(i + 20)) {
      ok = false;
      break;
    }
  }
  expect_true("parallelForRange(uninitialized) runs inline", ok);

  Blunder::JobSystem zero_jobs;
  zero_jobs.initialize(0u);
  expect_true("0-worker canDispatchParallel false",
              !zero_jobs.canDispatchParallel(10000u, 1u));
  expect_true("0-worker isOwnerThread true", zero_jobs.isOwnerThread());
  std::fill(out.begin(), out.end(), 0);
  Blunder::parallelForRange(&zero_jobs, 0u, k_count, 64u,
                            [&](uint32_t b, uint32_t e) {
                              for (uint32_t i = b; i < e; ++i) {
                                out[i] = static_cast<int>(i + 30);
                              }
                            });
  ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (out[i] != static_cast<int>(i + 30)) {
      ok = false;
      break;
    }
  }
  expect_true("parallelForRange(0 workers) runs inline", ok);
  zero_jobs.shutdown();

  // Non-owner thread fallback.
  Blunder::JobSystem mt_jobs;
  mt_jobs.initialize(4u);
  std::atomic<bool> off_owner_ok{false};
  std::thread off_owner([&]() {
    std::vector<int> local(k_count, 0);
    const bool cannot = !mt_jobs.isOwnerThread() &&
                        !mt_jobs.canDispatchParallel(k_count, 64u);
    Blunder::parallelForRange(&mt_jobs, 0u, k_count, 64u,
                              [&](uint32_t b, uint32_t e) {
                                for (uint32_t i = b; i < e; ++i) {
                                  local[i] = static_cast<int>(i + 40);
                                }
                              });
    bool local_ok = cannot;
    for (uint32_t i = 0; i < k_count; ++i) {
      if (local[i] != static_cast<int>(i + 40)) {
        local_ok = false;
        break;
      }
    }
    off_owner_ok.store(local_ok, std::memory_order_relaxed);
  });
  off_owner.join();
  expect_true("non-owner thread parallelForRange falls back inline",
              off_owner_ok.load());
  mt_jobs.shutdown();
}

void testReentrantParallelFor() {
  Blunder::JobSystem jobs;
  jobs.initialize(4u);
  const std::thread::id owner = std::this_thread::get_id();

  constexpr uint32_t k_outer = 256u;
  constexpr uint32_t k_inner = 256u;
  std::vector<int> matrix(k_outer * k_inner, 0);

  Blunder::parallelForRange(&jobs, 0u, k_outer, 32u,
                            [&](uint32_t ob, uint32_t oe) {
                              for (uint32_t r = ob; r < oe; ++r) {
                                if (std::this_thread::get_id() == owner) {
                                  struct InnerCtx {
                                    int* row;
                                  } inner_ctx{matrix.data() + r * k_inner};
                                  jobs.parallelFor(
                                      0u, k_inner, 32u,
                                      [](uint32_t ib, uint32_t ie, void* raw) {
                                        InnerCtx* ic =
                                            static_cast<InnerCtx*>(raw);
                                        for (uint32_t c = ib; c < ie; ++c) {
                                          ic->row[c] = 1;
                                        }
                                      },
                                      &inner_ctx);
                                } else {
                                  Blunder::parallelForRange(
                                      &jobs, 0u, k_inner, 32u,
                                      [&](uint32_t ib, uint32_t ie) {
                                        for (uint32_t c = ib; c < ie; ++c) {
                                          matrix[r * k_inner + c] = 1;
                                        }
                                      });
                                }
                              }
                            });

  bool ok = true;
  for (int v : matrix) {
    if (v != 1) {
      ok = false;
      break;
    }
  }
  expect_true("re-entrant nested parallelFor succeeds without deadlock", ok);
  jobs.shutdown();
}

void testBackgroundNonStarvation(uint32_t busy_workers,
                                 uint32_t extra_queued_jobs,
                                 const char* label) {
  Blunder::JobSystem jobs;
  jobs.initialize(4u);

  struct GatedJob {
    std::atomic<uint32_t>* entered;
    std::atomic<bool>* release;
    std::atomic<uint32_t>* completed;
  };

  std::atomic<uint32_t> entered{0u};
  std::atomic<bool> release{false};
  std::atomic<uint32_t> completed{0u};
  const uint32_t total_bg = busy_workers + extra_queued_jobs;
  std::vector<GatedJob> bg(total_bg, GatedJob{&entered, &release, &completed});

  for (uint32_t i = 0; i < total_bg; ++i) {
    jobs.submit(
        [](void* raw) {
          GatedJob* g = static_cast<GatedJob*>(raw);
          g->entered->fetch_add(1u, std::memory_order_release);
          while (!g->release->load(std::memory_order_acquire)) {
            std::this_thread::yield();
          }
          g->completed->fetch_add(1u, std::memory_order_release);
        },
        &bg[i]);
  }

  // Wait until busy_workers have entered the gated background jobs.
  while (entered.load(std::memory_order_acquire) < busy_workers) {
    std::this_thread::yield();
  }

  constexpr uint32_t k_count = 4096u;
  std::vector<int> slots(k_count, 0);
  jobs.parallelFor(0u, k_count, 64u, &fillSlots, slots.data());

  const bool bg_still_blocked = !release.load(std::memory_order_acquire) &&
                                completed.load(std::memory_order_acquire) == 0u;
  bool slots_ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (slots[i] != static_cast<int>(i + 1)) {
      slots_ok = false;
      break;
    }
  }
  expect_true(label, bg_still_blocked && slots_ok);

  release.store(true, std::memory_order_release);
  jobs.wait();
  expect_true("background jobs drained after release",
              completed.load(std::memory_order_acquire) == total_bg);
  jobs.shutdown();
}

void testParallelForExceptionSafety() {
  Blunder::JobSystem jobs;
  jobs.initialize(4u);

  constexpr uint32_t k_count = 2048u;
  std::vector<int> slots(k_count, 0);
  std::atomic<uint32_t> threw{0u};
  struct Ctx {
    int* slots;
    std::atomic<uint32_t>* threw;
  } ctx{slots.data(), &threw};

  jobs.parallelFor(
      0u, k_count, 64u,
      [](uint32_t b, uint32_t e, void* raw) {
        Ctx* c = static_cast<Ctx*>(raw);
        for (uint32_t i = b; i < e; ++i) {
          c->slots[i] = static_cast<int>(i + 1);
        }
        if (b == 0u) {
          c->threw->fetch_add(1u, std::memory_order_relaxed);
          throw std::runtime_error("chunk boom");
        }
      },
      &ctx);

  expect_true("throwing chunk caught", threw.load() == 1u);
  bool ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (slots[i] != static_cast<int>(i + 1)) {
      ok = false;
      break;
    }
  }
  expect_true("remaining chunks still executed after throw", ok);

  // Subsequent parallelFor must still work cleanly.
  std::fill(slots.begin(), slots.end(), 0);
  jobs.parallelFor(0u, k_count, 64u, &fillSlots, slots.data());
  ok = true;
  for (uint32_t i = 0; i < k_count; ++i) {
    if (slots[i] != static_cast<int>(i + 1)) {
      ok = false;
      break;
    }
  }
  expect_true("parallelFor works after prior chunk throw", ok);
  jobs.shutdown();
}

void testMultiWorkerStress() {
  const uint32_t worker_counts[] = {1u, 2u, 4u, 8u};
  constexpr uint32_t k_count = 4097u;
  constexpr uint32_t k_iters = 200u;

  for (uint32_t workers : worker_counts) {
    Blunder::JobSystem jobs;
    jobs.initialize(workers);
    std::vector<int> slots(k_count, 0);
    bool all_ok = true;
    for (uint32_t iter = 0; iter < k_iters; ++iter) {
      std::fill(slots.begin(), slots.end(), 0);
      jobs.parallelFor(0u, k_count, 64u, &fillSlots, slots.data());
      for (uint32_t i = 0; i < k_count; ++i) {
        if (slots[i] != static_cast<int>(i + 1)) {
          all_ok = false;
          break;
        }
      }
      if (!all_ok) {
        break;
      }
    }
    expect_true("repeated multi-worker parallelFor stress", all_ok);
    jobs.shutdown();
  }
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
    expect_true("default workers shutdown",
                !jobs.isInitialized() && jobs.dedicatedWorkerCount() == 0u);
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

  testMinGrainChunking();
  testHighRangeOverflowSafety();
  testFallbacks();
  testReentrantParallelFor();
  testBackgroundNonStarvation(2u, 0u,
                              "parallelFor completes with half workers busy");
  testBackgroundNonStarvation(
      4u, 8u, "parallelFor completes with all workers busy and queue full");
  testParallelForExceptionSafety();
  testMultiWorkerStress();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
