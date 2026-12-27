#pragma once

#include "runtime/core/base/core_export.h"

namespace Blunder {

class Skeleton;

using SkeletonModifierApplyFn = void (*)(Skeleton& skeleton, void* userdata);
using SkeletonModifierChainFn = void (*)(Skeleton& skeleton, void* userdata);

/// Post-pose procedural step (Phase 5). Runs after Player/Tree sample, before PoseApplied.
class BLUNDER_CORE_API SkeletonModifier {
 public:
  virtual ~SkeletonModifier() = default;

  void setEnabled(bool enabled) { m_enabled = enabled; }
  bool isEnabled() const { return m_enabled; }

  void setApplyFn(SkeletonModifierApplyFn fn, void* userdata);

  /// ClassDB name of the concrete product; drives scene serialization.
  virtual const char* getTypeName() const { return "SkeletonModifier"; }

  /// True when the authored type is absent from the SkeletonModifier type catalog.
  virtual bool isMissing() const { return false; }

  /// Extension point: subclasses override; default delegates to setApplyFn.
  virtual void apply(Skeleton& skeleton);

 protected:
  SkeletonModifierApplyFn m_apply_fn{nullptr};
  void* m_apply_userdata{nullptr};
  bool m_enabled{true};
};

}  // namespace Blunder
