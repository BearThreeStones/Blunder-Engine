#pragma once

#include <chrono>
#include <cstdint>

namespace Blunder {

/// Per-frame physics / matrix counters for BLUNDER_DEBUG_INPUT_PRESENT traces.
struct PhysicsFrameTrace {
  uint32_t steps{0};
  uint32_t shapecasts{0};
  uint32_t rebuilds{0};
  double step_ms{0};
  double shapecast_ms{0};
  double rebuild_ms{0};

  static PhysicsFrameTrace& current() {
    static PhysicsFrameTrace instance;
    return instance;
  }

  void reset() { *this = PhysicsFrameTrace{}; }
};

class PhysicsFrameSample {
 public:
  PhysicsFrameSample(double PhysicsFrameTrace::*ms_field,
                     uint32_t PhysicsFrameTrace::*count_field)
      : m_ms_field(ms_field),
        m_count_field(count_field),
        m_t0(std::chrono::steady_clock::now()) {}

  ~PhysicsFrameSample() {
    PhysicsFrameTrace& trace = PhysicsFrameTrace::current();
    trace.*m_ms_field += std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - m_t0)
                             .count();
    ++(trace.*m_count_field);
  }

  PhysicsFrameSample(const PhysicsFrameSample&) = delete;
  PhysicsFrameSample& operator=(const PhysicsFrameSample&) = delete;

 private:
  double PhysicsFrameTrace::*m_ms_field;
  uint32_t PhysicsFrameTrace::*m_count_field;
  std::chrono::steady_clock::time_point m_t0;
};

}  // namespace Blunder
