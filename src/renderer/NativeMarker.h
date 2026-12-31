// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include <array>
#include <cmath>
#include <cstdint>

inline uint32_t NativeMarkerPeriod(uint8_t type) {
    return type==7u?1024u:2048u;
}

inline float NativeMarkerPulse(uint8_t type,uint32_t createdAt,uint32_t now) {
    const uint32_t period=NativeMarkerPeriod(type);
    const uint32_t elapsed=(now-createdAt)&(period-1u);
    return std::sin(float(elapsed)*6.2831853071795864769f/float(period));
}

inline std::array<float,3> NativeMarkerPosition(
    const CScriptWorld::Marker& marker,uint32_t now) {
    std::array<float,3> position{marker.x,marker.y,marker.z};
    if(marker.type==7u)
        position[2]+=0.7f+marker.radius*0.6f*
            NativeMarkerPulse(marker.type,marker.createdAt,now);
    return position;
}
