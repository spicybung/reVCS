// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "VehicleTransition.h"
#include <limits>

inline float VehicleBailoutDetachTime(bool vcs, bool motorcycle, uint32_t model) {
    if (!motorcycle) return .07f;
    const bool longerBackExit = model == 229 || model == 231 || model == 232;
    return longerBackExit ? .55f : .35f;
}

inline bool VehicleBailoutDetaches(bool vcs, bool motorcycle,
    uint32_t model, float elapsed) {
    return std::isfinite(elapsed) && elapsed > VehicleBailoutDetachTime(vcs, motorcycle, model);
}

inline int32_t VehicleExitGetUpAnimation(uint16_t flags) {
    // # Both original SetGetUp functions inspect ASSOC_FRONTAL.
    return (flags & 0x1000u) ? 135 : 132;
}

inline uint32_t VehiclePlayerFallDeadline(uint32_t now, float duration,
    float elapsed, bool rollout) {
    if (!std::isfinite(duration) || duration <= 0 || !std::isfinite(elapsed) || elapsed < 0)
        return UINT32_MAX;
    // # 2024B0..20258C.
    const float lengthMilliseconds = duration * 1000.0f;
    float deadline = float(now) + lengthMilliseconds;
    if (rollout) {
        const float elapsedMilliseconds = elapsed * 1000.0f;
        deadline -= elapsedMilliseconds;
        deadline += 100.0f;
    } else {
        deadline += 500.0f;
    }
    if (!std::isfinite(deadline) || deadline >= float(std::numeric_limits<int32_t>::max()))
        return uint32_t(std::numeric_limits<int32_t>::max());
    return deadline <= 0 ? 0u : uint32_t(int32_t(deadline));
}

inline bool VehicleExitCanGetUp(const CVehicleExitPose& pose,
    uint32_t now, bool grounded, bool alive) {
    return alive && grounded && pose.recovery == eVehicleExitRecovery::Fallen &&
        pose.getUpAfter != UINT32_MAX && pose.getUpAfter < now;
}

inline float VehicleExitPoseBlend(const CVehicleExitPose& pose) {
    return pose.recovery == eVehicleExitRecovery::GetUp ? 1000.0f : 8.0f;
}
