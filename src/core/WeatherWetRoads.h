// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

inline float NativeWetRoads(int32_t previous,int32_t current,float interpolation,bool vcs=true) {
    const auto wet=[vcs](int32_t weather) { return weather==2||weather==5; };
    const bool previouslyWet=wet(previous);
    const bool currentlyWet=wet(current);
    if(previouslyWet==currentlyWet)return currentlyWet?1.0f:0.0f;
    const float blend=std::isfinite(interpolation)?std::clamp(interpolation,0.0f,1.0f):0;
    return currentlyWet?blend:1.0f-blend;
}

template<class WeatherState>
inline float NativeWetRoads(const WeatherState& weather,bool vcs=true) {
    return NativeWetRoads(weather.previous,weather.current,weather.interpolation,vcs);
}
