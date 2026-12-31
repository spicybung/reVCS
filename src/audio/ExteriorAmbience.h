// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include "src/core/Camera.h"
#include <algorithm>
#include <array>
#include <cmath>

struct CExteriorAmbience {
    float water = 0.0f;
    float exterior = 1.0f;
};

inline CExteriorAmbience ProbeExteriorAmbience(const CWorld& world,
    const CVector& position) {
    CExteriorAmbience result;
    const CVector listener{position.x, position.y, position.z + 1.0f};
    const CVector ceiling{listener.x, listener.y, listener.z + 10.0f};
    result.exterior = TraceNativeSegment(world, listener, ceiling) < 0.999f ? 0.15f : 1.0f;
    for (float radius : {0.0f, 16.0f, 48.0f, 96.0f}) {
        for (int direction = 0; direction < 4; ++direction) {
            const float x = position.x + (direction == 0 ? radius : direction == 1 ? -radius : 0.0f);
            const float y = position.y + (direction == 2 ? radius : direction == 3 ? -radius : 0.0f);
            float height = 0.0f;
            if (!NativeWaterHeight(world, x, y, height)) continue;
            const CVector top{x, y, std::max(position.z + 3.0f, height + 3.0f)};
            const CVector bottom{x, y, height + 0.15f};
            if (TraceNativeSegment(world, top, bottom) < 0.999f) continue;
            result.water = std::max(result.water, 1.0f - radius / 120.0f);
        }
    }
    return result;
}

inline std::array<float, 2> ExteriorAmbienceGains(const CExteriorAmbience& ambience,
    bool audible, bool occupiedVehicle) {
    const float exterior = audible ? std::clamp(ambience.exterior, 0.0f, 1.0f) *
        (occupiedVehicle ? 0.45f : 1.0f) : 0.0f;
    const float water = std::clamp(ambience.water, 0.0f, 1.0f);
    return {exterior * 0.32f * (1.0f - water), exterior * 0.55f * water};
}

inline float VcsRainAmbienceGain(float rain,bool audible,bool sheltered) {
    if(!audible||sheltered||!std::isfinite(rain))return 0.0f;
    // # PSP 0xD6364 truncates CWeather::Rain*25 into the native volume byte.
    return float(int(std::clamp(rain,0.0f,1.0f)*25.0f))/127.0f;
}
