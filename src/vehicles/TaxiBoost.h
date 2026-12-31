// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Environment.h"

#include <cmath>

// # 13C45C compares the native 50 Hz velocity magnitude and wheel-0 fraction.
inline bool VcsTaxiBoostGate(float forward, float lateral, float vertical,
    float wheelFraction, bool hornPressed) {
    const float x=forward/NativePhysicsRate;
    const float y=lateral/NativePhysicsRate;
    const float z=vertical/NativePhysicsRate;
    return hornPressed && wheelFraction<1.0f && std::sqrt(x*x+y*y+z*z)>0.2f;
}
