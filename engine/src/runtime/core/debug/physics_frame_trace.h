#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace Blunder {

/// Per-frame physics / matrix counters for BLUNDER_DEBUG_INPUT_PRESENT traces.
struct PhysicsFrameTrace {
  uint32_t steps{0};
  uint32_t shapecasts{0};
  uint32_t rebuilds{0};
  double step_ms{0};
  double shapecast_ms{0};
  double rebuild_ms{0};
  double record_ms{0};
  double record_copy_ms{0};
  double record_sort_ms{0};
  double record_hash_identity_ms{0};
  double record_hash_transform_ms{0};
  double record_pack_ms{0};
  double record_instance_ms{0};
  double record_upload_ms{0};
  double record_cull_ms{0};
  double record_shadow_ms{0};
  double record_gbuffer_ms{0};
  double record_lighting_ms{0};
  double record_cmd_ms{0};
  uint32_t record_gpu_driven_skip_n{0};
  uint64_t record_gpu_driven_draw_gen{0};
  double pump_ms{0};
  double pump_tex_ms{0};
  double pump_mesh_ms{0};
  double sync_rest_ms{0};
  double sync_patch_ms{0};
  double sync_patch_prepare_ms{0};
  double sync_patch_key_ms{0};
  double sync_patch_skeleton_ms{0};
  double sync_patch_lookup_ms{0};
  double sync_patch_cpu_skin_ms{0};
  double sync_patch_upload_ms{0};
  double sync_patch_palette_ms{0};
  double sync_patch_scan_ms{0};
  double sync_patch_write_ms{0};
  double mesh_loader_ms{0};
  double bind_streamed_ms{0};
  double collider_sync_ms{0};
  uint32_t sync_patch_scan_n{0};
  uint32_t sync_patch_skinned_n{0};
  uint32_t sync_patch_extra_n{0};
  uint32_t sync_patch_gpu_skin_n{0};
  uint32_t sync_patch_cpu_skin_n{0};
  uint32_t sync_patch_palette_joints_max{0};

  static PhysicsFrameTrace& current() {
    static PhysicsFrameTrace instance;
    return instance;
  }

  void reset() { *this = PhysicsFrameTrace{}; }
};

/// Per-frame Behaviour / C# Tick split for BLUNDER_DEBUG_INPUT_PRESENT traces.
struct BehaviourCallBucket {
  char name[64]{};
  double ms{0};
  uint32_t count{0};
};

struct BehaviourFrameTrace {
  double walk_ms{0};
  double tick_ms{0};
  double anim_ms{0};
  double anim_eval_ms{0};
  double anim_sample_ms{0};
  double anim_sample_find_bone_ms{0};
  uint32_t anim_sample_find_bone_n{0};
  double anim_modifier_ms{0};
  double anim_rebuild_ms{0};
  double anim_rebuild_resize_ms{0};
  double anim_rebuild_global_ms{0};
  double anim_rebuild_palette_ms{0};
  double anim_rebuild_local_ms{0};
  double anim_rebuild_parent_ms{0};
  double anim_pose_applied_ms{0};
  bool in_advance{false};
  bool in_pose_rebuild{false};
  uint32_t anim_rebuild_bones{0};
  uint32_t anim_rebuild_global_calls{0};
  uint32_t objects_visited{0};
  uint32_t objects_ticked{0};
  BehaviourCallBucket calls[8];
  uint32_t call_count{0};

  static BehaviourFrameTrace& current() {
    static BehaviourFrameTrace instance;
    return instance;
  }

  void reset() { *this = BehaviourFrameTrace{}; }

  void addCall(const char* name, double ms) {
    if (name == nullptr || name[0] == '\0') {
      name = "unknown";
    }
    for (uint32_t i = 0; i < call_count; ++i) {
      if (std::strcmp(calls[i].name, name) == 0) {
        calls[i].ms += ms;
        ++calls[i].count;
        tick_ms += ms;
        return;
      }
    }
    if (call_count >= 7) {
      if (call_count == 7) {
        std::snprintf(calls[7].name, sizeof(calls[7].name), "%s", "_other");
        calls[7].ms = 0;
        calls[7].count = 0;
        call_count = 8;
      }
      calls[7].ms += ms;
      ++calls[7].count;
      tick_ms += ms;
      return;
    }
    BehaviourCallBucket& slot = calls[call_count++];
    std::snprintf(slot.name, sizeof(slot.name), "%s", name);
    slot.ms = ms;
    slot.count = 1;
    tick_ms += ms;
  }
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

/// Adds elapsed ms to a PhysicsFrameTrace field. No count bump.
class PhysicsFrameTimer {
 public:
  explicit PhysicsFrameTimer(double PhysicsFrameTrace::*ms_field)
      : m_ms_field(ms_field), m_t0(std::chrono::steady_clock::now()) {}

  ~PhysicsFrameTimer() {
    PhysicsFrameTrace::current().*m_ms_field +=
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - m_t0)
            .count();
  }

  PhysicsFrameTimer(const PhysicsFrameTimer&) = delete;
  PhysicsFrameTimer& operator=(const PhysicsFrameTimer&) = delete;

 private:
  double PhysicsFrameTrace::*m_ms_field;
  std::chrono::steady_clock::time_point m_t0;
};

class BehaviourFrameTimer {
 public:
  explicit BehaviourFrameTimer(double BehaviourFrameTrace::*ms_field)
      : m_ms_field(ms_field), m_t0(std::chrono::steady_clock::now()) {}

  ~BehaviourFrameTimer() {
    BehaviourFrameTrace& trace = BehaviourFrameTrace::current();
    if (!trace.in_advance) {
      return;
    }
    trace.*m_ms_field += std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - m_t0)
                             .count();
  }

  BehaviourFrameTimer(const BehaviourFrameTimer&) = delete;
  BehaviourFrameTimer& operator=(const BehaviourFrameTimer&) = delete;

 private:
  double BehaviourFrameTrace::*m_ms_field;
  std::chrono::steady_clock::time_point m_t0;
};

}  // namespace Blunder
