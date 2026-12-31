// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Camera.h"
#include <algorithm>
#include <cmath>

inline void RaiseBikeRiderAboveGround(const CWorld& world,
    const CVector& bikePosition,CVector& feet) {
    // # Lean can put the rider's standing origin below the road. Probe at the rider's XY so the rear seat follows the slope under it.
    const CVector top{feet.x,feet.y,bikePosition.z+.85f};
    if(!std::isfinite(feet.z)||feet.z>=top.z)return;
    const CVector bottom{feet.x,feet.y,std::max(feet.z,bikePosition.z-1.2f)};
    CVector normal{};
    uint8_t surface=0;
    const float hit=TraceNativeGround(world,top,bottom,surface,&normal);
    const float minimumUp=.5f;
    if(hit>0&&hit<1&&normal.z>=minimumUp)
        feet.z=std::max(feet.z,top.z+(bottom.z-top.z)*hit);
}
