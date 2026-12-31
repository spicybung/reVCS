// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"

inline bool VehiclePositionFrozen(const CScriptWorld* world,int32_t handle) {
    if(!world)return false;
    // # This is a script handle. It can outlive the car.
    const auto car=world->missionVehicles.find(handle);
    return car!=world->missionVehicles.end()&&!car->second.deleted&&car->second.positionFrozen;
}
