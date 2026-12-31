// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// # A tap carries the fast stroke across key-up. Repeated taps raise the playback rate, so the arms and distance travelled stay in step.
struct CVcsSwimSprint {
    float releaseTime=0,boost=0;
    bool held=false;

    bool advance(bool pressed,float dt) {
        if(pressed&&!held&&releaseTime>0)boost=std::min(.15f,boost+.06f);
        held=pressed;
        const bool fast=pressed||releaseTime>0;
        releaseTime=pressed?.5f:std::max(0.f,releaseTime-dt);
        boost=fast?std::max(0.f,boost-dt*.12f):0;
        return fast;
    }
};

// # Group 60, swim_jump_st through swim_jump_end. Both banks use the same 30 Hz sequence. A miss branches at the apex, before the arms take weight.
inline constexpr float VcsSwimMissSeconds=23.f/30.f;
inline constexpr float VcsSwimClimbHeight=2.082f;
inline constexpr float VcsSwimClimbDistance=1.2463f;

struct CVcsSwimClimbProgress {
    float advance=0,rise=0;
};

inline CVcsSwimClimbProgress VcsSwimClimbProgress(int32_t id,float seconds) {
    if(id<257||id>260||!std::isfinite(seconds))return {};
    constexpr int starts[]{0,30,50,62,78};
    const int clip=id-257;
    const float frame=float(starts[clip])+
        std::clamp(seconds*30.f,0.f,float(starts[clip+1]-starts[clip]));

    // # Only translate the actor for net travel. Keep the initial dip, the reach above the handhold and the final knee extension in the pose.
    struct Key {float frame,forward,up;};
    constexpr Key keys[]{
        {0,0,0},{15,0,0},{17,0,.237f},{19,0,.552f},{30,.0025f,.552f},
        {37,.0025f,.645f},{40,.0025f,1.002f},{42,.003f,1.274f},
        {46,.217f,1.665f},{50,.331f,1.835f},{53,.358f,1.835f},
        {56,.473f,1.842f},{59,.537f,1.863f},{62,.583f,1.871f},
        {66,.985f,1.905f},{68,1.148f,1.980f},{71,1.214f,VcsSwimClimbHeight},
        {74,VcsSwimClimbDistance,VcsSwimClimbHeight}
    };
    for(int i=1;i<int(sizeof(keys)/sizeof(*keys));++i) {
        const auto& a=keys[i-1];
        const auto& b=keys[i];
        if(frame>b.frame)continue;
        const float t=(frame-a.frame)/(b.frame-a.frame);
        return {(a.forward+(b.forward-a.forward)*t)/VcsSwimClimbDistance,
            (a.up+(b.up-a.up)*t)/VcsSwimClimbHeight};
    }
    return {1,1};
}

inline float VcsSwimClimbRise(int32_t id,float seconds) {
    return VcsSwimClimbProgress(id,seconds).rise;
}

inline float VcsSwimClimbAdvance(int32_t id,float seconds) {
    return VcsSwimClimbProgress(id,seconds).advance;
}
