#include "runtime/resource/asset/asset.h"

namespace Blunder {

uint64_t Asset::allocateRuntimeId() {
  static std::atomic<uint64_t> s_next_runtime_id{1};
  return s_next_runtime_id.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace Blunder
