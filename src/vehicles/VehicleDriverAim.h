// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "src/peds/PedDamageContact.h"
#include "src/control/RunningScript.h"

inline bool AmbientDriverEligible(const CGame& runtime,size_t slot) {
    if(slot>=runtime.vehicles.size())return false;
    const auto& vehicle=runtime.vehicles[slot];
    if(!vehicle.hasDriver||vehicle.missionDriver||vehicle.coopControlled||vehicle.health<=0||
        vehicle.wrecked||vehicle.charred||!vehicle.visible||!vehicle.clumpVisible||!vehicle.renderAlpha||
        vehicle.nativeDefinition.domain==eVehicleDomain::Unknown||
        (int(slot)==runtime.occupiedVehicle&&runtime.playerVehicleSeat<0))return false;
    if(runtime.missionEnvironment&&vehicle.scriptHandle>=0) {
        const auto& cars=runtime.missionEnvironment->missionVehicles;
        const auto found=cars.find(vehicle.scriptHandle);
        if(found==cars.end()||found->second.deleted||found->second.driver>=0)return false;
    }
    return true;
}

inline bool AmbientDriverLockAllowed(const CGame& runtime,size_t slot) {
    if(!AmbientDriverEligible(runtime,slot))return false;
    const auto& vehicle=runtime.vehicles[slot];
    // # Auto aim can pick a motorcycle rider.
    return vehicle.driverAim.valid&&vehicle.driverAim.identity&&vehicle.nativeDefinition.motorcycle();
}

inline bool AmbientServiceRiderLockAllowed(const CGame& runtime,uint64_t identity) {
    if(!identity)return true;
    for(const auto& vehicle:runtime.vehicles)if(vehicle.serviceCrewIdentity==identity)
        return vehicle.nativeDefinition.motorcycle()&&vehicle.visible&&vehicle.clumpVisible&&vehicle.renderAlpha;
    return false;
}

inline size_t VcsFindTargetedDriver(const CGame& runtime) {
    if(!runtime.targetedDriverIdentity)return SIZE_MAX;
    for(size_t slot=0;slot<runtime.vehicles.size();++slot)
        if(runtime.vehicles[slot].driverAim.identity==runtime.targetedDriverIdentity&&
            AmbientDriverLockAllowed(runtime,slot))return slot;
    return SIZE_MAX;
}

inline bool AmbientDriverExposed(const CVehicleDefinition& definition) {
    return VcsVehicleExposesOccupants(definition.nativeType,
        int32_t(definition.modelId));
}

struct CDriverRayHit {
    size_t slot=SIZE_MAX;
    float fraction=1;
    uint8_t piece=0;
};

inline CDriverRayHit TraceAmbientDrivers(const CGame& runtime,
    const CVector& start,const CVector& end,float limit,int ignoredVehicle,
    int struckVehicle=-1) {
    CDriverRayHit result;
    result.fraction=std::clamp(limit,0.0f,1.0f);
    for(size_t slot=0;slot<runtime.vehicles.size();++slot) {
        if(int(slot)==ignoredVehicle||(struckVehicle>=0&&int(slot)!=struckVehicle)||
            !AmbientDriverEligible(runtime,slot))continue;
        const auto& vehicle=runtime.vehicles[slot];const auto& aim=vehicle.driverAim;
        if(!aim.valid)continue;
        const bool retry=int(slot)==struckVehicle;
        // # Exposed riders have ordinary torso and head collision. An enclosed driver is eligible for the head-only retry when the ray first hit their car.
        if(retry) {
            if(VcsVehicleHeadIntersection({start.x,start.y,start.z},{end.x,end.y,end.z},
                {aim.head.x,aim.head.y,aim.head.z},result.fraction)) {
                result.slot=slot;result.piece=6;
            }
        } else {
            const bool exposed=AmbientDriverExposed(vehicle.nativeDefinition);
            if(exposed&&VcsPedSphereIntersection({start.x,start.y,start.z},{end.x,end.y,end.z},
                {aim.torso.x,aim.torso.y,aim.torso.z},.30f,result.fraction)) {
                result.slot=slot;result.piece=0;
            }
            if(VcsPedSphereIntersection({start.x,start.y,start.z},{end.x,end.y,end.z},
                {aim.head.x,aim.head.y,aim.head.z},.18f,result.fraction)) {
                result.slot=slot;result.piece=6;
            }
        }
    }
    return result;
}
