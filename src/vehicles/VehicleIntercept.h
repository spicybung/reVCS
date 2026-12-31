// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>

namespace VcsVehicleIntercept {

inline CVector predictedTarget(const CVector& target,
    const CVector& nativeVelocity) {
    const float speed = std::hypot(nativeVelocity.x, nativeVelocity.y);
    const float scale = speed > 0.13f ? 0.13f / speed : 1.0f;
    return {target.x + nativeVelocity.x * scale * 60.0f,
        target.y + nativeVelocity.y * scale * 60.0f, target.z};
}

inline bool reachedIntercept(const CVector& vehicle,
    const CVector& predicted) {
    const float dx = vehicle.x - predicted.x;
    const float dy = vehicle.y - predicted.y;
    return dx * dx + dy * dy < 25.0f;
}

inline bool targetEscaped(const CVector& vehicle,
    const CVector& target) {
    const float dx = vehicle.x - target.x;
    const float dy = vehicle.y - target.y;
    return dx * dx + dy * dy > 100.0f;
}

}
