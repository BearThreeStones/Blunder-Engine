#include "runtime/function/scene/component_pool.h"
#include "runtime/function/scene/entity_id.h"

#include "EASTL/string.h"
#include "EASTL/vector.h"

#include <cstdint>
#include <cstdio>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

void expect_eq_u32(const char* label, uint32_t actual, uint32_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %u got %u\n", label, expected,
                 actual);
    ++g_failures;
  }
}

void expect_eq_size(const char* label, size_t actual, size_t expected) {
  if (actual != expected) {
    std::fprintf(stderr, "FAIL %s: expected %zu got %zu\n", label, expected,
                 actual);
    ++g_failures;
  }
}

struct TrackedValue {
  static int s_live_count;
  int value{0};
  eastl::string label;

  TrackedValue() { ++s_live_count; }
  TrackedValue(int v, eastl::string l) : value(v), label(eastl::move(l)) {
    ++s_live_count;
  }
  TrackedValue(const TrackedValue& o) : value(o.value), label(o.label) {
    ++s_live_count;
  }
  TrackedValue(TrackedValue&& o) noexcept
      : value(o.value), label(eastl::move(o.label)) {
    ++s_live_count;
  }
  TrackedValue& operator=(const TrackedValue& o) {
    value = o.value;
    label = o.label;
    return *this;
  }
  TrackedValue& operator=(TrackedValue&& o) noexcept {
    value = o.value;
    label = eastl::move(o.label);
    return *this;
  }
  ~TrackedValue() { --s_live_count; }
};

int TrackedValue::s_live_count = 0;

void test_entity_id_bit_layout() {
  using namespace Blunder;
  static_assert(sizeof(EntityId) == 4, "EntityId must stay 32-bit");
  static_assert(alignof(EntityId) == 4, "EntityId alignment must be 4");

  expect_true("invalid id is not valid", !isValid(k_invalid_entity_id));
  expect_eq_u32("slot 0 gen 1 encoding", makeEntityId(0u, 1u), 0x00100000u);
  expect_true("slot 0 gen 1 is valid", isValid(makeEntityId(0u, 1u)));
  expect_true("slot 0 gen 1 is positive signed int32",
              static_cast<int32_t>(makeEntityId(0u, 1u)) > 0);
  expect_eq_u32("slot 0 round-trip", entitySlotIndex(makeEntityId(0u, 1u)), 0u);
  expect_eq_u32("gen 1 round-trip", entityGeneration(makeEntityId(0u, 1u)), 1u);

  const EntityId max_id =
      makeEntityId(k_max_entity_slot_index, k_max_entity_generation);
  expect_eq_u32("max id equals INT32_MAX", max_id, 0x7FFFFFFFu);
  expect_true("max id positive signed int32",
              static_cast<int32_t>(max_id) > 0);
  expect_eq_u32("max slot round-trip", entitySlotIndex(max_id),
                k_max_entity_slot_index);
  expect_eq_u32("max gen round-trip", entityGeneration(max_id),
                k_max_entity_generation);

  expect_eq_u32("gen 0 rejected by makeEntityId", makeEntityId(5u, 0u),
                k_invalid_entity_id);
  expect_eq_u32("gen max+1 rejected by makeEntityId",
                makeEntityId(0u, k_max_entity_generation + 1u),
                k_invalid_entity_id);
  expect_eq_u32("gen max+2 rejected by makeEntityId",
                makeEntityId(0u, k_max_entity_generation + 2u),
                k_invalid_entity_id);
  expect_eq_u32("slot overflow rejected by makeEntityId",
                makeEntityId(k_max_entity_slot_index + 1u, 1u),
                k_invalid_entity_id);

  expect_eq_u32("next gen 0 -> 1", nextEntityGeneration(0u), 1u);
  expect_eq_u32("next gen 1 -> 2", nextEntityGeneration(1u), 2u);
  expect_eq_u32("next gen 2046 -> 2047", nextEntityGeneration(2046u), 2047u);
  expect_eq_u32("next gen 2047 -> 1 (skips 0)",
                nextEntityGeneration(k_max_entity_generation), 1u);

  // Synthetic gen-0 handles remain valid under isValid(id) for standalone tests.
  expect_true("synthetic EntityId{1} is valid", isValid(EntityId{1u}));
  expect_true("synthetic EntityId{42} is valid", isValid(EntityId{42u}));
}

void test_pool_crud_and_swap_pop() {
  using namespace Blunder;
  ComponentPool<int> pool;
  expect_true("empty pool empty()", pool.empty());
  expect_eq_size("empty pool size()", pool.size(), 0u);
  expect_true("invalid insert returns null",
              pool.emplaceOrReplace(k_invalid_entity_id, 1) == nullptr);
  expect_true("invalid has is false", !pool.has(k_invalid_entity_id));
  expect_true("invalid remove is false", !pool.remove(k_invalid_entity_id));

  const EntityId e0 = makeEntityId(0u, 1u);
  const EntityId e1 = makeEntityId(1u, 1u);
  const EntityId e2 = makeEntityId(2u, 1u);
  const EntityId e3 = makeEntityId(3u, 1u);

  pool.reserve(4u, 4u);
  int* p0 = pool.emplaceOrReplace(e0, 10);
  int* p1 = pool.emplaceOrReplace(e1, 20);
  int* p2 = pool.emplaceOrReplace(e2, 30);
  int* p3 = pool.emplaceOrReplace(e3, 40);
  expect_true("inserts return non-null", p0 && p1 && p2 && p3);
  expect_eq_size("size after 4 inserts", pool.size(), 4u);

  // Replace in place preserves pointer and dense order.
  int* p1_replaced = pool.emplaceOrReplace(e1, 200);
  expect_true("replace returns same slot ptr", p1_replaced == p1);
  expect_eq_u32("replace value", static_cast<uint32_t>(*pool.tryGet(e1)), 200u);
  expect_eq_size("size unchanged after replace", pool.size(), 4u);

  // Mutate in place via forEach + emplaceOrReplace (matches clearOtherMainCameras).
  pool.forEach([&](EntityId id, int v) {
    if (id == e2 && v == 30) {
      pool.emplaceOrReplace(id, 300);
    }
  });
  expect_eq_u32("in-loop replace value", static_cast<uint32_t>(*pool.tryGet(e2)),
                300u);

  // Mutable lambda accepted by forEach.
  int sum = 0;
  pool.forEach([sum](EntityId, int v) mutable {
    sum += v;
    (void)sum;
  });
  int counted = 0;
  pool.forEach([&](EntityId, int) { ++counted; });
  expect_eq_u32("mutable lambda forEach count", static_cast<uint32_t>(counted),
                4u);

  // Remove head -> tail (e3) moves to head.
  expect_true("remove e0", pool.remove(e0));
  expect_true("e0 gone", !pool.has(e0) && pool.tryGet(e0) == nullptr);
  expect_true("double remove e0 false", !pool.remove(e0));
  expect_eq_size("size after remove head", pool.size(), 3u);
  expect_true("e3 still accessible after swap-pop",
              pool.has(e3) && *pool.tryGet(e3) == 40);

  // Remove middle (e1).
  expect_true("remove e1", pool.remove(e1));
  expect_eq_size("size after remove middle", pool.size(), 2u);
  expect_true("e2 intact", pool.has(e2) && *pool.tryGet(e2) == 300);
  expect_true("e3 intact", pool.has(e3) && *pool.tryGet(e3) == 40);

  // Remove tail (e2), then last element (e3).
  expect_true("remove e2", pool.remove(e2));
  expect_eq_size("size after remove tail", pool.size(), 1u);
  expect_true("remove e3", pool.remove(e3));
  expect_true("empty after removing all", pool.empty());

  // Parallel arrays match.
  expect_eq_size("entities/components parallel size", pool.entities().size(),
                 pool.components().size());
}

void test_pool_generation_safety() {
  using namespace Blunder;
  ComponentPool<int> pool;
  const EntityId v1 = makeEntityId(3u, 1u);
  const EntityId v2 = makeEntityId(3u, 2u);

  pool.emplaceOrReplace(v1, 111);
  expect_true("v1 present", pool.has(v1));
  expect_true("v2 rejected by has", !pool.has(v2));
  expect_true("v2 rejected by tryGet", pool.tryGet(v2) == nullptr);
  expect_true("v2 rejected by const tryGet",
              static_cast<const ComponentPool<int>&>(pool).tryGet(v2) ==
                  nullptr);
  expect_true("v2 rejected by remove", !pool.remove(v2));
  expect_true("v1 still present after stale remove attempt", pool.has(v1));

  // Replacing slot with newer generation updates owner to v2.
  pool.emplaceOrReplace(v2, 222);
  expect_eq_size("slot reuse keeps dense size 1", pool.size(), 1u);
  expect_true("v1 now rejected by has", !pool.has(v1));
  expect_true("v1 now rejected by tryGet", pool.tryGet(v1) == nullptr);
  expect_true("v1 now rejected by remove", !pool.remove(v1));
  expect_true("v2 present with new value",
              pool.has(v2) && *pool.tryGet(v2) == 222);

  // Standalone synthetic gen-0 handle works without SceneInstance.
  const EntityId synth_a = EntityId{1u};
  const EntityId synth_b = EntityId{42u};
  pool.emplaceOrReplace(synth_a, 7);
  pool.emplaceOrReplace(synth_b, 8);
  expect_true("synthetic a present",
              pool.has(synth_a) && *pool.tryGet(synth_a) == 7);
  expect_true("synthetic b present",
              pool.has(synth_b) && *pool.tryGet(synth_b) == 8);
}

void test_pool_nontrivial_lifetime() {
  using namespace Blunder;
  TrackedValue::s_live_count = 0;
  {
    ComponentPool<TrackedValue> pool;
    const EntityId a = makeEntityId(0u, 1u);
    const EntityId b = makeEntityId(1u, 1u);
    const EntityId c = makeEntityId(2u, 1u);
    pool.emplaceOrReplace(a, 1, eastl::string("alpha"));
    pool.emplaceOrReplace(b, 2, eastl::string("beta"));
    pool.emplaceOrReplace(c, 3, eastl::string("gamma"));
    expect_eq_size("live count after 3 inserts",
                   static_cast<size_t>(TrackedValue::s_live_count), 3u);

    expect_true("remove head non-trivial", pool.remove(a));
    expect_eq_size("live count after remove head",
                   static_cast<size_t>(TrackedValue::s_live_count), 2u);
    const TrackedValue* pb = pool.tryGet(b);
    const TrackedValue* pc = pool.tryGet(c);
    expect_true("b moved intact", pb && pb->value == 2 && pb->label == "beta");
    expect_true("c moved intact", pc && pc->value == 3 && pc->label == "gamma");

    pool.clear();
    expect_eq_size("live count after clear",
                   static_cast<size_t>(TrackedValue::s_live_count), 0u);
  }
  expect_eq_size("live count after scope exit",
                 static_cast<size_t>(TrackedValue::s_live_count), 0u);
}

}  // namespace

int main() {
  test_entity_id_bit_layout();
  test_pool_crud_and_swap_pop();
  test_pool_generation_safety();
  test_pool_nontrivial_lifetime();

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::fprintf(stdout, "component_pool_test: all passed\n");
  return 0;
}
