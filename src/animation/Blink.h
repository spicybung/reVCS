// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

inline float BlinkAmount(float time,uint32_t seed,bool cutscene) {
    if(!(time>0.f)||!std::isfinite(time))return 0.f;
    const auto randomUnit=[](uint32_t value) {
        value^=value>>16;
        value*=0x7feb352du;
        value^=value>>15;
        return float(value&65535u)/65535.f;
    };
    // # Keep the cutscene clock and the existing facial animation independent of gameplay.
    const float interval=cutscene?2.65f:3.8f;
    const float seconds=time+interval*randomUnit(seed+113u);
    const auto cycle=uint32_t(std::fmod(seconds/interval,4294967296.0));
    const float phase=std::fmod(seconds,interval)-.27f-(cutscene?1.30f:1.85f)*randomUnit(seed+cycle*7919u);
    if(phase<0.f||phase>.285f)return 0.f;
    if(!cutscene) {
        const float variation=randomUnit(seed+cycle*131u+71u);
        const float duration=.155f+.045f*variation;
        if(phase>=duration)return 0.f;
        const float t=std::min(phase/.06f,(duration-phase)/(duration-.06f));
        return (.66f+.22f*variation)*t*t*(3.f-2.f*t);
    }
    const float t=std::clamp(std::min(phase/.072f,(.285f-phase)/.155f),0.f,1.f);
    return t*t*(3.f-2.f*t);
}

