// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "VehicleOccupants.h"
#include "VehicleTransition.h"
#include <algorithm>
#include <cmath>

inline constexpr int32_t VcsHelicopterBailoutGroup=89;
inline constexpr int32_t VcsHelicopterBailoutAnimation=412;
inline constexpr int32_t VcsHelicopterBailoutCompletionBone=3;

inline bool VcsHelicopter(const CVehicleDefinition& definition) {
    return (definition.nativeType==4)&&
        definition.domain==eVehicleDomain::Air;
}

inline bool VcsHelicopterBailout(const CVehicleDefinition& definition,
    eVehicleEntryVariant variant) {
    return VcsHelicopter(definition)&&variant==eVehicleEntryVariant::MovingExit;
}

inline bool VcsHelicopterBailoutFrame(const CVehicleDefinition& definition,
    const VehicleMatrix& vehicle,VehicleMatrix& result) {
    if(!VcsHelicopter(definition)||!definition.hasNativeDummies||
        !std::all_of(vehicle.begin(),vehicle.end(),[](float value){return std::isfinite(value);}))return false;
    const auto seat=definition.seatPosition(0);
    if(!std::all_of(seat.begin(),seat.end(),[](float value){return std::isfinite(value);}))return false;
    const auto origin=VehicleTransformPoint(vehicle,seat);
    // # 2FE854..2FE9F8: full vehicle translation, yaw-only ped heading.
    const float heading=vehicle[4]==0&&vehicle[5]==0?0:std::atan2(-vehicle[4],vehicle[5]);
    const float cosine=std::cos(heading),sine=std::sin(heading);
    result={cosine,sine,0,0,-sine,cosine,0,0,0,0,1,0,origin[0],origin[1],origin[2],1};
    return std::all_of(result.begin(),result.end(),[](float value){return std::isfinite(value);});
}

inline bool VcsHelicopterBailoutFrame(const CVehicleDefinition& definition,
    const std::array<float,3>& position,float heading,float suspension,float roll,float pitch,
    VehicleMatrix& result) {
    const auto vehicle=VehicleMatrixProduct(VehicleMeshFrame(definition,
        position,heading,definition.previewMinimumZ,suspension,roll,pitch),definition.previewRoot);
    return VcsHelicopterBailoutFrame(definition,vehicle,result);
}

inline bool VcsHelicopterBailoutGroundAvailable(float first,float second) {
    // # 406EF8 uses -100 for a missed ray and accepts the higher of two hits.
    const float height=std::max(first,second);
    return std::isfinite(height)&&(height>-99.0f||height<-200.0f);
}
