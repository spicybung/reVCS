// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "VehicleOccupants.h"
#include <array>
#include <cmath>
#include <cstddef>

struct CVcsExhaustPositions {
    bool nativePlacement=false;
    size_t count=0;
    std::array<std::array<float,3>,2> positions{};
};

inline CVcsExhaustPositions VcsExhaustPositions(
    const CVehicleDefinition& definition,const VehicleMatrix& nativeFrame,
    bool twin) {
    CVcsExhaustPositions result;
    if(!definition.hasNativeDummies||
        (definition.nativeType!=0&&definition.nativeType!=6&&definition.nativeType!=9))return result;
    result.nativePlacement=true;
    auto local=definition.dummyPositions[6];
    for(float value:nativeFrame)if(!std::isfinite(value))return result;
    for(float value:local)if(!std::isfinite(value))return result;
    if(local[0]==0.0f&&local[1]==0.0f&&local[2]==0.0f)return result;
    result.positions[result.count++]=VehicleTransformPoint(nativeFrame,local);
    if(twin) {
        local[0]=-local[0];
        result.positions[result.count++]=VehicleTransformPoint(nativeFrame,local);
    }
    return result;
}
