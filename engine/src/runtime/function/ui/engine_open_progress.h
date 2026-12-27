#pragma once

#include "runtime/core/base/core_export.h"

#include <chrono>
#include <cstdint>

#include "EASTL/functional.h"

#include "runtime/function/global/engine_host_mode.h"

namespace Blunder {

class WindowSystem;

enum class EngineOpenProgressStage : uint8_t {
  cookingAssets = 0,
  preparingEditor,
  startingEditor,
  openingScene,
  indexingContent,
};

using EngineOpenProgressPresent = eastl::function<void()>;

BLUNDER_CORE_API bool engineOpenProgressShouldMount(EngineHostMode mode, bool headless,
                                   bool project_manager);
BLUNDER_CORE_API int engineOpenProgressStageWeight(EngineOpenProgressStage stage);
BLUNDER_CORE_API int engineOpenProgressCompletedPercent(int completed_stage_count);
BLUNDER_CORE_API const char* engineOpenProgressTitle();
BLUNDER_CORE_API const char* engineOpenProgressCaption();
BLUNDER_CORE_API const char* engineOpenProgressStageCaption(EngineOpenProgressStage stage);

BLUNDER_CORE_API void engineOpenProgressResetForTest();
BLUNDER_CORE_API void engineOpenProgressNoteSessionStart(
    std::chrono::steady_clock::time_point start);
BLUNDER_CORE_API int engineOpenProgressElapsedSeconds(std::chrono::steady_clock::time_point now);
BLUNDER_CORE_API int engineOpenProgressElapsedSeconds();

BLUNDER_CORE_API bool engineOpenProgressTryShow(EngineHostMode mode, bool headless,
                               bool project_manager, WindowSystem* window,
                               EngineOpenProgressPresent present);
BLUNDER_CORE_API bool engineOpenProgressIsVisible();
BLUNDER_CORE_API bool engineOpenProgressIsConsumed();
BLUNDER_CORE_API int engineOpenProgressPercent();
BLUNDER_CORE_API int engineOpenProgressCompletedStageCount();

BLUNDER_CORE_API void engineOpenProgressCompleteOpeningScene();
BLUNDER_CORE_API void engineOpenProgressCompleteIndexing();
BLUNDER_CORE_API void engineOpenProgressDismiss();
BLUNDER_CORE_API void engineOpenProgressNotifyLaterOpenScene();
BLUNDER_CORE_API void engineOpenProgressNoteCloseRequested();
BLUNDER_CORE_API bool engineOpenProgressPump();
BLUNDER_CORE_API bool engineOpenProgressOffersRetry();
BLUNDER_CORE_API bool engineOpenProgressSessionEndedByClose();

}  // namespace Blunder
