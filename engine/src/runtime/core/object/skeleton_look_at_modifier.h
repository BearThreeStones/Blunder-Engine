#pragma once

#include "runtime/core/base/core_export.h"

#include "EASTL/string.h"

#include "runtime/core/math/math_types.h"
#include "runtime/core/object/skeleton_modifier.h"

namespace Blunder {

/// Configurable LookAt/aim SkeletonModifier product (Phase 6).
/// Product `target` is world space; apply converts via host world matrix.
class BLUNDER_CORE_API SkeletonLookAtModifier : public SkeletonModifier {
 public:
  void setBoneName(const eastl::string& name) { m_bone_name = name; }
  const eastl::string& getBoneName() const { return m_bone_name; }

  void setTarget(const Vec3& target) { m_target = target; }
  const Vec3& getTarget() const { return m_target; }

  /// Host Object world matrix used to convert world target → model space.
  void setHostWorldMatrix(const Mat4& matrix) { m_host_world = matrix; }
  const Mat4& getHostWorldMatrix() const { return m_host_world; }

  const char* getTypeName() const override { return "SkeletonLookAtModifier"; }

  void apply(Skeleton& skeleton) override;

 private:
  eastl::string m_bone_name{"Head"};
  Vec3 m_target{0.0f, 0.0f, 1.0f};
  Mat4 m_host_world{1.0f};
};

}  // namespace Blunder
