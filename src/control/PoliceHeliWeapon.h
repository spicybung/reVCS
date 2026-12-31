// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <array>
#include <algorithm>
#include <cmath>

inline uint32_t VcsPoliceHeliAcquisitionDelay(int wanted) {
    switch(wanted) {
    case 3:return 10000;
    case 4:return 5000;
    case 5:return 3500;
    case 6:return 2000;
    default:return 999999;
    }
}

inline bool VcsPoliceHeliCanShoot(uint32_t now,uint32_t acquiredAt,
    uint32_t nextShot,int wanted) {
    return acquiredAt+VcsPoliceHeliAcquisitionDelay(wanted)<now&&nextShot<now;
}

inline bool VcsPoliceHeliMuzzleFrameValid(const std::array<float,16>& frame,
    const std::array<float,3>& actor) {
    if(!std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);})||
        !std::all_of(actor.begin(),actor.end(),[](float value){return std::isfinite(value);}))return false;
    const float forward=std::hypot(frame[4],frame[5],frame[6]);
    const float up=std::hypot(frame[8],frame[9],frame[10]);
    return forward>.25f&&up>.25f&&std::hypot(frame[12]-actor[0],frame[13]-actor[1],frame[14]-actor[2])<5.0f;
}
