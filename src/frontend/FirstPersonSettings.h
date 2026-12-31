// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

constexpr float FirstPersonDefaultFov=75.0f;
constexpr float FirstPersonMinimumFov=55.0f;
constexpr float FirstPersonMaximumFov=110.0f;

inline float ClampFirstPersonFov(float degrees) {
    if(!std::isfinite(degrees))return FirstPersonDefaultFov;
    return std::clamp(degrees,FirstPersonMinimumFov,FirstPersonMaximumFov);
}
