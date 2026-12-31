// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "VehicleOptions.h"
#include "VehicleTyres.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

template<class Runtime>
inline bool RiderDriving(const Runtime& runtime,int32_t slot) {
    return runtime.penance.enabled && runtime.skidFlameHeightCm>0 &&
        !runtime.coopGuest && runtime.health>0 && runtime.playerVehicleSeat<0 &&
        slot>=0 && runtime.occupiedVehicle==slot && size_t(slot)<runtime.vehicles.size();
}

namespace VcsRiderHandling {

inline void tune(CDragRacingTuning& controls,const CVehicleDefinition& definition,
    float speed,bool handbrake) {
    const bool bike=definition.motorcycle();
    const float fast=std::clamp((std::abs(speed)-10.f)/24.f,0.f,1.f);
    // # Keep the existing speed limits and the ability to break the rear loose.
    controls.steeringResponse=std::max(controls.steeringResponse,(bike?1.37f:1.28f)-.18f*fast);
    if(handbrake)return;
    controls.grip=std::max(controls.grip,bike?1.24f:1.18f);
    controls.brakes=std::max(controls.brakes,bike?1.12f:1.14f);
}

template<class Vehicle>
inline void wheelie(Vehicle& vehicle,float seconds) {
    if(!vehicle.nativeDefinition.motorcycle()||vehicle.bikeBeingPickedUp||
        vehicle.bikeStandingOverride||!vehicle.grounded||vehicle.speed<=0||
        !(vehicle.wheelContacts[2]||vehicle.wheelContacts[3])||
        vehicle.tyreStatus[0]!=VcsVehicleTyres::Healthy||
        vehicle.tyreStatus[1]!=VcsVehicleTyres::Healthy||
        std::abs(vehicle.bodyRoll)>45.f||vehicle.bodyPitch< -12.f||vehicle.bodyPitch>65.f)return;
    // # The PSP rear collision shell can brush the road throughout a wheelie. Keep balance for light scrapes and yield to real impacts.
    if(vehicle.bodyContact&&(vehicle.roadContactDeltaSpeed>.5f||vehicle.lastCollidedSlot>=0))return;

    constexpr float radians=.01745329252f;
    const float lean=std::clamp((-vehicle.bikeLeanInput-.12f)/.60f,0.f,1.f);
    const float traction=std::clamp((vehicle.speed-1.f)/2.f,0.f,1.f);
    const float power=vehicle.braking||vehicle.handbrake?0.f:std::clamp(vehicle.throttle*2.f,0.f,1.f);
    const float lift=std::sqrt(lean)*traction*power;
    if(lift<=0.f&&vehicle.bodyPitch<=5.f)return;

    // # Follow each bike's balance point relative to the road. Keep the tyres, suspension and collision solver responsible for the actual contact.
    const float balance=std::asin(std::clamp(vehicle.nativeDefinition.bikeWheelieSine,.44f,.68f));
    const float error=balance*lift-vehicle.bodyPitch*radians;
    const float pitchRate=std::clamp(7.f*error,-1.35f,1.65f);
    vehicle.springPitchVelocity+=(pitchRate-vehicle.springPitchVelocity)*(-std::expm1(-95.f*seconds));
}

}
