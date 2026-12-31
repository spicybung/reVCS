// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "src/core/Game.h"
#include <cstdint>

inline bool VcsVehicleWeaponDamageAdmitted(int32_t weapon,int32_t status,float health) {
    if(status!=0||!(health<250.0f))return true;
    // # CVehicle::InflictDamage, 003E8240..003E830C: test the pre-hit health.
    switch(weapon) {
    case 12:case 17:case 18:
    case 19:case 20:case 21:case 22:case 23:case 24:case 25:
    case 26:case 27:case 28:case 29:case 30:case 31:case 32:
    case 34:case 35:case 37:case 44:case 45:
        return false;
    default:
        return true;
    }
}

inline bool VehicleDamageSourceAllowed(const CGame& runtime,
    size_t slot,bool playerAttack) {
    if(slot>=runtime.vehicles.size())return false;
    const auto& vehicle=runtime.vehicles[slot];
    bool restricted=vehicle.onlyDamagedByPlayer;
    bool playerStatus=int(slot)==runtime.occupiedVehicle&&runtime.playerVehicleSeat<0;
    if(runtime.missionEnvironment) {
        const auto found=runtime.missionEnvironment->missionVehicles.find(vehicle.scriptHandle);
        if(found!=runtime.missionEnvironment->missionVehicles.end()) {
            restricted=found->second.onlyDamagedByPlayer;
            if(found->second.scriptStatus>=0)playerStatus=found->second.scriptStatus==0;
        }
    }
    return !restricted||playerStatus||playerAttack;
}

inline int32_t LiveVehicleDamageStatus(const CGame& runtime,size_t slot) {
    if(slot>=runtime.vehicles.size())return -1;
    const auto& vehicle=runtime.vehicles[slot];
    int32_t status=int(slot)==runtime.occupiedVehicle&&runtime.playerVehicleSeat<0?0:3;
    if(runtime.missionEnvironment) {
        const auto found=runtime.missionEnvironment->missionVehicles.find(vehicle.scriptHandle);
        if(found!=runtime.missionEnvironment->missionVehicles.end()&&found->second.scriptStatus>=0)
            status=found->second.scriptStatus;
    }
    return status;
}
