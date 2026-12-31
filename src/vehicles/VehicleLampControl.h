// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "VehicleLampClock.h"
#include <cstddef>
#include <cstdint>
#include <limits>

struct CVehicleLampControl {
    bool headlights=false;
    bool braking=false;
    bool reversing=false;
    bool engine=false;
};

// # Physics can apply brakes to a parked body even though nobody is driving it.
template<class Runtime,class Vehicle>
inline bool VehicleLampDriver(const Runtime& runtime,const Vehicle& vehicle,size_t slot) {
    if(vehicle.coopControlled||vehicle.hasDriver||vehicle.missionDriver)return true;
    if(slot!=SIZE_MAX&&runtime.occupiedVehicle>=0&&size_t(runtime.occupiedVehicle)==slot&&
        runtime.playerVehicleSeat<0)return true;
    if(vehicle.scriptHandle<0||!runtime.missionEnvironment)return false;
    const auto& world=*runtime.missionEnvironment;
    if(world.remoteVehicle==vehicle.scriptHandle)return true;
    const auto car=world.missionVehicles.find(vehicle.scriptHandle);
    if(car==world.missionVehicles.end())return false;
    const auto& state=car->second;
    if(!state.alive||state.deleted||state.wrecked||
        (slot!=SIZE_MAX&&state.spawnedSlot>=0&&size_t(state.spawnedSlot)!=slot))return false;
    // # Scripted guidance uses a road driver even while a cutscene temporarily owns the character or its seated animation. It must not lose its lamps.
    if(state.drivingToTarget||(state.aiActive&&state.aiTargetVehicle>=0))return true;
    if(state.driver<2)return false;
    const auto driver=world.missionCharacters.find(state.driver);
    return driver!=world.missionCharacters.end()&&driver->second.alive&&
        driver->second.vehicle==vehicle.scriptHandle&&driver->second.passengerSeat<0&&
        !driver->second.attached;
}

template<class Vehicle>
inline bool VehicleLampOperational(const Vehicle& vehicle) {
    return std::isfinite(vehicle.health)&&vehicle.health>0&&!vehicle.wrecked&&!vehicle.charred&&
        !vehicle.craneCarried&&!vehicle.water.engineFlooded;
}

template<class Vehicle>
inline bool VehicleLampAlarmActive(const Vehicle& vehicle) {
    return vehicle.alarmMilliseconds!=0&&vehicle.alarmMilliseconds!=UINT16_MAX;
}

template<class Vehicle>
inline bool VehicleReverseLampRequested(const Vehicle& vehicle) {
    if(vehicle.nativeDefinition.twoWheels()||vehicle.braking||
        !std::isfinite(vehicle.speed)||!std::isfinite(vehicle.throttle))return false;
    // # The reverse gear may remain selected after stopping. It is not a lamp command.
    if(vehicle.throttle<-.05f&&vehicle.speed<=.15f)return true;
    return vehicle.speed<-.20f&&vehicle.throttle<=.05f&&
        (vehicle.coopControlled||!vehicle.nativeHandling||vehicle.transmission.gear==0);
}

template<class Runtime,class Vehicle>
inline bool AutomaticVehicleHeadlights(const Runtime& runtime,const Vehicle& vehicle,size_t slot) {
    return VehicleLampOperational(vehicle)&&vehicle.engineOn&&
        VehicleLampDriver(runtime,vehicle,slot)&&VehicleLampsRequired(runtime,vehicle);
}

template<class Runtime,class Vehicle>
inline CVehicleLampControl ResolveVehicleLampControl(const Runtime& runtime,
    const Vehicle& vehicle,size_t slot) {
    CVehicleLampControl result;
    if(!VehicleLampOperational(vehicle))return result;
    const bool driver=VehicleLampDriver(runtime,vehicle,slot);
    const bool running=driver&&(vehicle.engineOn||vehicle.coopControlled);
    const bool alarm=VehicleLampAlarmActive(vehicle);
    result.engine=running||alarm;
    if(alarm||vehicle.coopControlled)result.headlights=result.engine&&vehicle.headlightsOn;
    else result.headlights=running&&VehicleLampsRequired(runtime,vehicle);
    result.braking=running&&vehicle.braking;
    result.reversing=running&&VehicleReverseLampRequested(vehicle);
    return result;
}

inline float VehicleLampFacingFade(float facing) {
    const float t=std::clamp(facing/.20f,0.0f,1.0f);
    return t*t*(3.0f-2.0f*t);
}
