// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Clock.h"
#include <algorithm>
#include <array>
#include <cstdint>

struct CVcsTimecycleBlend {
    unsigned hour=0,nextHour=1;
    float time=0;
    std::array<float,4> weights{1,0,0,0};
};

inline float VcsClockFraction(const CClockParts& clock,bool psp) {
    if(psp) return (float(clock.minute)+float(clock.second)/60.0f)/60.0f;
    constexpr float inverseMinute=1.0f/60.0f;
    return (float(clock.minute)+float(clock.second)*inverseMinute)*inverseMinute;
}

inline CVcsTimecycleBlend VcsTimecycleBlend(float hour,float weather,bool psp=false) {
    CVcsTimecycleBlend result;
    const auto clock=ClockParts(hour);
    const float interpolation=std::isfinite(weather)?std::clamp(weather,0.0f,1.0f):0.0f;
    result.hour=clock.hour;result.nextHour=(clock.hour+1u)%24u;
    result.time=VcsClockFraction(clock,psp);
    result.weights={(1.0f-result.time)*(1.0f-interpolation),(1.0f-result.time)*interpolation,
        result.time*(1.0f-interpolation),result.time*interpolation};
    return result;
}

template<class Sample>
inline float VcsTimecycleValue(const std::array<Sample,4>& corners,
    const CVcsTimecycleBlend& blend) {
    // # SLUS_215.90 0x1ccd00, 0x1ccda0 and 0x1cce48 use the same sum order.
    const volatile float products[]={float(corners[0])*blend.weights[0],
        float(corners[1])*blend.weights[1],float(corners[2])*blend.weights[2],
        float(corners[3])*blend.weights[3]};
    volatile float value=products[0]+products[2];
    value=value+products[1];
    value=value+products[3];
    return value;
}

inline uint8_t VcsTimecycleByte(const std::array<uint8_t,4>& corners,
    const CVcsTimecycleBlend& blend) {
    return uint8_t(std::clamp(int(VcsTimecycleValue(corners,blend)),0,255));
}

inline uint8_t VcsSkyByte(const std::array<uint8_t,4>& corners,
    const CVcsTimecycleBlend& blend,uint8_t extra=0,float extraWeight=0) {
    const uint8_t base=VcsTimecycleByte(corners,blend);
    if(!std::isfinite(extraWeight)||extraWeight<=0)return base;
    const float amount=std::min(1.0f,extraWeight);
    const volatile float nativePart=float(base)*(1.0f-amount),extraPart=float(extra)*amount;
    const volatile float value=nativePart+extraPart;
    return uint8_t(std::clamp(int(value),0,255));
}
