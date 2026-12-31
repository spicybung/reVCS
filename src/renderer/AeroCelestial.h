// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>

struct CAeroCelestial {
    float sun = 0.0f;
    float moon = 0.0f;
    float night = 0.0f;
};

struct CAeroCelestialVolume {
    bool moon = false;
    float intensity = 0.0f;
};

inline CAeroCelestialVolume AeroCelestialVolume(
    float sun,float moon,bool ultraHigh) {
    if(!std::isfinite(sun)||!std::isfinite(moon))return {};
    sun=std::clamp(sun,0.0f,1.0f);
    moon=std::clamp(moon,0.0f,1.0f);
    if(ultraHigh&&moon>sun)return {true,.38f*moon};
    if(sun>moon)return {false,sun};
    return {};
}

inline float AeroSmoothUnit(float value) {
    value=std::clamp(value,0.0f,1.0f);
    return value*value*(3.0f-2.0f*value);
}

template<class Sky>
inline std::array<float,3> AeroShaftColor(const Sky& sky,bool moon,float visibility) {
    if(!std::isfinite(visibility)||!std::isfinite(sky.cloudOpacity))return {};
    const float cloud=AeroSmoothUnit((sky.cloudOpacity-.20f)/.80f);
    // # Moon visibility already includes cloud and rain transmission.
    const float gain=std::clamp(visibility,0.0f,1.0f)*(moon?.38f:1.f-.80f*cloud);
    const auto& tint=moon?sky.moon:sky.sunCore;
    std::array<float,3> color{tint.r,tint.g,tint.b};
    for(auto& channel:color) {
        if(!std::isfinite(channel))return {};
        channel=std::clamp(channel,0.0f,1.0f)*gain;
    }
    return color;
}

inline CAeroCelestial VcsAeroCelestial(float sunHeight,float moonHeight,
    float moonAlpha,float rain) {
    if(!std::isfinite(sunHeight)||!std::isfinite(moonHeight)||
       !std::isfinite(moonAlpha)||!std::isfinite(rain))return {};
    const float weather=std::clamp(rain,0.0f,1.0f);
    CAeroCelestial result;
    result.sun=AeroSmoothUnit((sunHeight-.025f)/.16f)*(1.0f-.55f*weather);
    result.night=1.0f-AeroSmoothUnit((sunHeight+.10f)/.30f);
    result.moon=AeroSmoothUnit((moonHeight-.035f)/.20f)*
        std::clamp(moonAlpha,0.0f,1.0f)*(1.0f-.6f*weather)*result.night;
    return result;
}
