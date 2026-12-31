// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cmath>

inline std::array<float,4> StepNativeGaitWeights(std::array<float,4> current,
    unsigned motion,bool player,float ratio,float sprint,float seconds) {
    const float dt=std::clamp(seconds,0.0f,.1f);
    if(!player) {
        motion=std::min(3u,motion);
        const float incoming=std::min(1.0f,current[motion]+dt*(motion?1.0f:4.0f));
        const float outgoing=1-current[motion];
        for(unsigned i=0;i<4;++i)if(i!=motion)
            current[i]=outgoing>1e-6f?current[i]*(1-incoming)/outgoing:0;
        current[motion]=incoming;
        return current;
    }
    const bool moving=motion!=0;
    const float idle=std::clamp(current[0]+(moving?-4.0f:4.0f)*dt,0.0f,1.0f);
    const float run=std::clamp(ratio-1.0f,0.0f,1.0f);
    const float sprintWeight=std::clamp(sprint,0.0f,1.0f);
    return {idle,(1-idle)*(1-sprintWeight)*(1-run),
        (1-idle)*(1-sprintWeight)*run,(1-idle)*sprintWeight};
}

inline int NativeSprintStopVariant(float sprintWeight,bool alreadyFading,
    float moveRatio,float phase,bool sprinting) {
    if(sprintWeight<=0||(sprinting&&moveRatio>=.4f)||
        (alreadyFading&&sprintWeight<.8f)||moveRatio>=.4f)return -1;
    phase=std::fmod(std::max(0.0f,phase),1.0f);
    return phase<.5f?0:1;
}

// # Measured foot travel over one native walk cycle applied to each player's held crouch.
inline float NativeCrouchStrideScale(bool vcs) {
    return .32609f;
}

inline float NativeCrouchStepPhase(bool vcs,float distancePhase) {
    constexpr std::array<float,9> victor{0,.2304f,.2795f,.3220f,.3839f,.6291f,.7036f,.7641f,1};
    const auto& times=victor;
    const float position=std::clamp(distancePhase,0.0f,1.0f)*8;
    const unsigned interval=std::min(7u,unsigned(position));
    return times[interval]+(times[interval+1]-times[interval])*(position-float(interval));
}
