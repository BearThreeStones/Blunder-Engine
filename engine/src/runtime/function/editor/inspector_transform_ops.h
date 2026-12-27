#pragma once

#include "runtime/core/base/core_export.h"

#include "runtime/core/math/math_types.h"

namespace Blunder {

/// Proportional scale-link edit. `axis` is 0=X,1=Y,2=Z. If |old[axis]| < eps,
/// only that axis is set to `new_value`.
BLUNDER_CORE_API Vec3 applyScaleLinkEdit(const Vec3& old_scale, int axis, float new_value,
                        float eps = 1e-6f);

BLUNDER_CORE_API bool isMixedComponent(float a, float b, float eps = 1e-5f);

BLUNDER_CORE_API void applyAbsoluteComponent(float value, float& component);
BLUNDER_CORE_API void applyDeltaComponent(float delta, float& component);

/// Apply Euler-degree delta through SceneSerializer compose/decompose.
BLUNDER_CORE_API Quat applyEulerDeltaDegrees(const Quat& current, const Vec3& delta_degrees);

BLUNDER_CORE_API Quat normalizeQuaternion(const Quat& q);

}  // namespace Blunder
