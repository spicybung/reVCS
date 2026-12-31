// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>

namespace VcsRetailScreen {

constexpr int Automatic = 0;
constexpr int FourByThree = 1;
constexpr int SixteenByNine = 2;
constexpr double Ps2Aspect = 4.0 / 3.0;

inline int resolvedAspectMode(int requestedMode, bool playing, bool pspAssets) {
    if (requestedMode != Automatic || !playing) return requestedMode;
    return pspAssets ? SixteenByNine : FourByThree;
}

inline bool hasNativePs2WidescreenCrop(int requestedMode, bool playing, bool pspAssets) {
    return playing && !pspAssets && requestedMode > FourByThree;
}

inline double ps2VerticalFieldOfView(double verticalFourByThreeDegrees,
                                     double outputAspect,
                                     bool nativeWidescreenCrop) {
    if (!nativeWidescreenCrop || !std::isfinite(verticalFourByThreeDegrees) ||
        verticalFourByThreeDegrees <= 0.0 || verticalFourByThreeDegrees >= 179.0 ||
        !std::isfinite(outputAspect) || outputAspect <= Ps2Aspect)
        return verticalFourByThreeDegrees;

    constexpr double Pi = 3.1415926535897932384626433832795;
    const double verticalHalfAngle = verticalFourByThreeDegrees * (Pi / 360.0);
    const double nativeHorizontalHalfTangent = std::tan(verticalHalfAngle) * Ps2Aspect;
    return (360.0 / Pi) * std::atan(nativeHorizontalHalfTangent / outputAspect);
}

} // namespace VcsRetailScreen
