// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "PSPLighting.h"

#include <algorithm>
#include <cmath>

inline std::array<float,2> PspTextureRasterScale(int viewportWidth,int viewportHeight) {
    // # Gameplay initializes a 512x320 target at 0x1DD838 / 0x5CC34. 0x20442C restores its GE viewport after the 480x272 display blit.
    return {viewportWidth>0?float(viewportWidth)/512.0f:1.0f,
            viewportHeight>0?float(viewportHeight)/320.0f:1.0f};
}

inline float PspTextureCameraFactor(float projectionX) {
    const float viewWindow=1.0f/std::max(std::abs(projectionX),0.000001f);
    const float viewportScale=viewWindow/512.0f;
    return viewportScale*0.6f;
}

inline float PspModelTextureLodSlope(float authoredSlope,float textureWidth,
    float cameraFactor) {
    const float scaledByWidth=authoredSlope*textureWidth;
    return PspFloat24(scaledByWidth*cameraFactor);
}

inline float PspWorldTextureLodSlope(float authoredSlope) {
    return PspFloat24(authoredSlope*0.0008f);
}
