// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace VcsMovement {
inline float ease(float value) {
    const float t=std::clamp(value,0.f,1.f);
    return t*t*(3.f-2.f*t);
}

struct DirectionalStep {
    std::array<float,2> weights{1,0};
    float stride=0;
};

inline DirectionalStep rageDirectionalStep(float forward,float right,float longitudinal,float lateral) {
    const float speed=std::hypot(forward,right);
    if(speed<=.001f||!std::isfinite(speed)||!(longitudinal>0)||!(lateral>0))return {{1,0},longitudinal};
    // # Weight the poses by heading. Stride length must not skew the travel angle.
    const float side=std::abs(right)/(std::abs(forward)+std::abs(right));
    const float cycles=std::hypot(forward/longitudinal,right/lateral);
    return {{1.f-side,side},speed/cycles};
}

constexpr uint64_t rageTransition=uint64_t(0x4956)<<36;
inline bool isRageTransition(uint64_t key) {
    return ((key>>36)&0xffffu)==0x4956u;
}
inline uint64_t poseKey(unsigned stride,unsigned weapon,bool firing,bool reload) {
    return rageTransition|(uint64_t(stride&15)<<32)|(uint64_t(weapon&7)<<29)|
        (uint64_t(firing)<<28)|(uint64_t(reload)<<27);
}
}
