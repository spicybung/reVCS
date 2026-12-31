// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/ServicePopulation.h"
#include <algorithm>
#include <cmath>

inline eServiceRole VehicleSirenRole(const CGame& runtime,
    const CVehicle& vehicle) {
    const auto role=VehicleServiceRole(runtime,vehicle);
    if(role!=eServiceRole::Civilian)return role;
    const auto& definition=vehicle.nativeDefinition;
    const auto native=NativeVehicleSirenRole(definition.modelId,definition.vcsModelLayout);
    return native==eServiceRole::Civilian?vehicle.serviceRole:native;
}

inline bool PlayerVehicleHasSiren(const CGame& runtime) {
    return runtime.occupiedVehicle>=0&&size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&
        runtime.playerVehicleSeat<0&&EmergencySirenRole(
            VehicleSirenRole(runtime,runtime.vehicles[size_t(runtime.occupiedVehicle)]));
}

class CVehicleSirenControls {
public:
    static constexpr float holdThresholdSeconds=8.0f/30.0f;

    bool update(CGame& runtime,bool held,bool enabled,float seconds) {
        const int slot=runtime.occupiedVehicle;
        const bool available=enabled&&runtime.playerControl&&runtime.health>0&&
            !runtime.paused&&!runtime.pauseMenu&&runtime.playerVehicleSeat<0&&
            runtime.vehicleAction==eVehicleAction::None&&slot>=0&&
            size_t(slot)<runtime.vehicles.size();
        if(!available) {
            reset(held);
            return false;
        }
        auto& vehicle=runtime.vehicles[size_t(slot)];
        if(vehicle.health<=0||vehicle.charred||!vehicle.visible) {
            reset(held);
            return false;
        }
        if(slot!=vehicleSlot||vehicle.model!=vehicleModel||vehicle.scriptHandle!=scriptHandle) {
            const bool alreadyHeld=previousHeld;
            reset(alreadyHeld&&held);
            vehicleSlot=slot;
            vehicleModel=vehicle.model;
            scriptHandle=vehicle.scriptHandle;
        }
        if(blockedUntilRelease) {
            blockedUntilRelease=held;
            previousHeld=held;
            return false;
        }
        const bool hasSiren=EmergencySirenRole(VehicleSirenRole(runtime,vehicle));
        if(held) {
            if(!previousHeld)heldSeconds=0;
            if(std::isfinite(seconds))heldSeconds=std::min(holdThresholdSeconds,
                heldSeconds+std::max(0.0f,seconds));
        } else if(previousHeld) {
            // # The original eight-frame horn history distinguishes a tap from a sustained horn. Use its 30 Hz duration independently of FPS.
            if(hasSiren&&heldSeconds<holdThresholdSeconds) {
                vehicle.siren=!vehicle.siren;
                vehicle.serviceRole=VehicleSirenRole(runtime,vehicle);
                if(runtime.missionEnvironment&&vehicle.scriptHandle>=0) {
                    const auto found=runtime.missionEnvironment->missionVehicles.find(vehicle.scriptHandle);
                    if(found!=runtime.missionEnvironment->missionVehicles.end())found->second.siren=vehicle.siren;
                }
            }
            heldSeconds=0;
        }
        previousHeld=held;
        return held&&(!hasSiren||heldSeconds>=holdThresholdSeconds);
    }

    void reset(bool held=false) {
        vehicleSlot=-1;
        vehicleModel=SIZE_MAX;
        scriptHandle=-1;
        heldSeconds=0;
        previousHeld=held;
        blockedUntilRelease=held;
    }

private:
    int vehicleSlot=-1;
    size_t vehicleModel=SIZE_MAX;
    int32_t scriptHandle=-1;
    float heldSeconds=0;
    bool previousHeld=false,blockedUntilRelease=false;
};
