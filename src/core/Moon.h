// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace VcsMoon {
inline constexpr uint8_t defaultSize=3;
// # The original camera test uses a slightly different vector from the sprite centre.
inline constexpr std::array<float,3> nativeAim{0.0f,-.9894f,.145f};

inline constexpr bool sniper(bool vcs,int32_t weapon) {
    const int first=30;
    return weapon==first||weapon==first+1;
}

inline constexpr float spriteScale(unsigned size) {
    return float(4u+2u*size);
}

inline bool advance(uint8_t& size,const std::array<float,3>& direction,float x,float y,float z) {
    const float length=std::sqrt(x*x+y*y+z*z);
    if(!std::isfinite(length)||length<.0001f)return false;
    const float dot=(x*direction[0]+y*direction[1]+z*direction[2])/length;
    if(!(dot>.997f))return false;
    size=uint8_t((size+1u)&7u);
    return true;
}
}
