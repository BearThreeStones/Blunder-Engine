#include "runtime/project/input_replay.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

namespace {

int g_failures = 0;

void expect_true(const char* label, bool ok) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    ++g_failures;
  }
}

bool near(double a, double b, double eps = 1e-4) {
  return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
  using namespace Blunder;

  // 1. Invalid schema fails closed
  {
    const auto r = parseInputReplayJson(R"({"schema":"bad.v0","events":[]})");
    expect_true("invalid schema rejected", !r.ok);
    expect_true("invalid schema error non-empty", !r.error.empty());
  }

  // 2. Missing events fails closed
  {
    const auto r =
        parseInputReplayJson(R"({"schema":"blunder.input_replay.v1"})");
    expect_true("missing events rejected", !r.ok);
  }

  // 3. Unknown event type fails closed
  {
    const auto r = parseInputReplayJson(R"({
      "schema":"blunder.input_replay.v1",
      "events":[{"at_s":0.1,"type":"teleport_magic"}]
    })");
    expect_true("unknown event rejected", !r.ok);
  }

  // 4. Negative timestamp fails closed
  {
    const auto r = parseInputReplayJson(R"({
      "schema":"blunder.input_replay.v1",
      "events":[{"at_s":-0.5,"type":"checkpoint","id":"bad"}]
    })");
    expect_true("negative at_s rejected", !r.ok);
  }

  // 5. Canonical key mapping
  {
    expect_true("Escape key", parseReplayKey("Escape") == ReplayKey::Escape);
    expect_true("esc alias", parseReplayKey("esc") == ReplayKey::Escape);
    expect_true("F7 key", parseReplayKey("F7") == ReplayKey::F7);
    expect_true("F7 scancode 64",
                replayKeyToSdlScancode(ReplayKey::F7) == 64);
    expect_true("W key", parseReplayKey("w") == ReplayKey::W);
    expect_true("W scancode 26", replayKeyToSdlScancode(ReplayKey::W) == 26);
    expect_true("Space key", parseReplayKey("Space") == ReplayKey::Space);
    expect_true("Enter key", parseReplayKey("Enter") == ReplayKey::Enter);
    expect_true("ArrowUp alias", parseReplayKey("ArrowUp") == ReplayKey::Up);
    expect_true("unknown key", parseReplayKey("HyperKey") == ReplayKey::None);
    expect_true("key name roundtrip",
                std::string(replayKeyName(ReplayKey::F7)) == "F7");
  }

  // 6. Compound expansion: mouse_click, key_press, target filtering
  {
    const char* json = R"({
      "schema":"blunder.input_replay.v1",
      "name":"click_and_filter",
      "resolution":[1280,720],
      "timing":{"mode":"seconds","fixed_dt":0.0166666667,"end_at_s":2.0},
      "events":[
        {"at_s":0.5,"type":"mouse_click","button":"left","x":0.3,"y":0.7,"hold_ms":100},
        {"at_s":0.8,"type":"key_press","key":"F7","hold_ms":100,"targets":["blunder"]},
        {"at_s":0.9,"type":"key_press","key":"F6","hold_ms":100,"targets":["godot"]},
        {"at_s":1.0,"type":"capture","id":"shot_a","ignore_rects":[[0.0,0.9,0.2,0.1]]}
      ]
    })";
    const auto blunder = parseInputReplayJson(json, "blunder");
    expect_true("blunder script parsed", blunder.ok);
    expect_true("script name", blunder.script.name == "click_and_filter");
    expect_true("res 1280x720", blunder.script.resolution_w == 1280 &&
                                    blunder.script.resolution_h == 720);
    // mouse_click(3) + F7 key_press(2) + capture(1) = 6 (F6 godot filtered out)
    expect_true("blunder action count == 6", blunder.script.actions.size() == 6);
    bool saw_f7 = false;
    bool saw_f6 = false;
    bool saw_ignore = false;
    for (const auto& a : blunder.script.actions) {
      if (a.key == ReplayKey::F7) saw_f7 = true;
      if (a.key == ReplayKey::F6) saw_f6 = true;
      if (a.type == ReplayActionType::Capture && a.ignore_rects.size() == 1) {
        saw_ignore = true;
      }
    }
    expect_true("blunder kept F7", saw_f7);
    expect_true("blunder filtered F6", !saw_f6);
    expect_true("capture preserved ignore_rects", saw_ignore);

    const auto godot = parseInputReplayJson(json, "godot");
    expect_true("godot script parsed", godot.ok);
    expect_true("godot action count == 6", godot.script.actions.size() == 6);
  }

  // 7. mouse_guide relative deltas sum to target and return to center (zero)
  {
    const char* json = R"({
      "schema":"blunder.input_replay.v1",
      "name":"guide_test",
      "timing":{"mode":"seconds","fixed_dt":0.0166666667,"end_at_s":1.0},
      "events":[
        {"at_s":0.1,"type":"mouse_guide","x":0.8,"y":0.3,"ramp_ms":100,"hold_ms":200,"return_to_center":true}
      ]
    })";
    const auto r = parseInputReplayJson(json, "blunder");
    expect_true("guide parsed", r.ok);
    double sum_dx = 0.0;
    double sum_dy = 0.0;
    double peak_dx = 0.0;
    double peak_dy = 0.0;
    bool after_hold = false;
    for (const auto& a : r.script.actions) {
      if (a.type == ReplayActionType::MouseMoveRel) {
        if (a.at_s >= 0.35) after_hold = true;
        if (!after_hold) {
          peak_dx += a.dx;
          peak_dy += a.dy;
        }
        sum_dx += a.dx;
        sum_dy += a.dy;
      }
    }
    expect_true("guide peak dx == +0.3", near(peak_dx, 0.3));
    expect_true("guide peak dy == -0.2", near(peak_dy, -0.2));
    expect_true("guide return sum dx == 0", near(sum_dx, 0.0));
    expect_true("guide return sum dy == 0", near(sum_dy, 0.0));
  }

  // 8. Scheduler determinism in frames mode
  {
    const char* json = R"({
      "schema":"blunder.input_replay.v1",
      "name":"frames_mode",
      "timing":{"mode":"frames","fixed_dt":0.05,"end_at_s":0.25},
      "events":[
        {"at_frame":0,"type":"key_down","key":"W"},
        {"at_frame":2,"type":"key_up","key":"W"},
        {"at_frame":4,"type":"capture","id":"f4"}
      ]
    })";
    const auto r = parseInputReplayJson(json, "blunder");
    expect_true("frames script parsed", r.ok);
    InputReplayScheduler sched(r.script);
    bool finished = false;
    bool w_at_0 = false;
    bool w_at_1 = false;
    bool w_at_2 = false;
    bool cap_at_4 = false;
    int ticks = 0;
    while (!finished && ticks < 20) {
      const InputReplayFrameStep step = sched.advance(0.05);
      if (step.frame_index == 0) {
        w_at_0 = step.keys_down[static_cast<size_t>(ReplayKey::W)];
      } else if (step.frame_index == 1) {
        w_at_1 = step.keys_down[static_cast<size_t>(ReplayKey::W)];
      } else if (step.frame_index == 2) {
        w_at_2 = step.keys_down[static_cast<size_t>(ReplayKey::W)];
      } else if (step.frame_index == 4) {
        for (const auto& a : step.actions) {
          if (a.type == ReplayActionType::Capture && a.id == "f4") {
            cap_at_4 = true;
          }
        }
      }
      finished = step.finished;
      ++ticks;
    }
    expect_true("W down at frame 0", w_at_0);
    expect_true("W held at frame 1", w_at_1);
    expect_true("W released at frame 2", !w_at_2);
    expect_true("capture fired at frame 4", cap_at_4);
    expect_true("scheduler finished at frame 5", finished && ticks == 6);
  }

  if (g_failures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("input_replay_test: OK\n");
  return 0;
}
