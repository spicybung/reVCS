// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <array>
#include <algorithm>
#include <cmath>

struct CVcsVehicleWaterOccupants {
    bool drowning=false;
    bool releaseRiders=false;
};

inline CVcsVehicleWaterOccupants VcsVehicleWaterOccupants(
    bool bike,float forceRatio,const std::array<float,4>& wheelFractions) {
    CVcsVehicleWaterOccupants result;
    if(!std::isfinite(forceRatio))return result;
    const bool unsupported=std::any_of(wheelFractions.begin(),wheelFractions.end(),
        [](float fraction){return fraction==1.0f;});
    result.drowning=forceRatio>(bike?.8f:1.0f)||
        (forceRatio>(bike?.4f:.6f)&&unsupported);
    result.releaseRiders=bike&&result.drowning&&std::all_of(wheelFractions.begin(),wheelFractions.end(),
        [](float fraction){return fraction==1.0f;});
    return result;
}
