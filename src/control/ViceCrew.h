// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ServiceCrew.h"
#include "ViceDispatch.h"
#include "src/peds/ServicePopulation.h"

inline bool CompleteVcsViceCrew(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& cars,size_t slot) {
    if(!runtime.missionEnvironment||slot>=cars.size()||slot>=runtime.vehicles.size())return false;
    auto& vehicle=runtime.vehicles[slot];
    auto& dispatch=runtime.missionEnvironment->vcsViceDispatch;
    if(!vehicle.vcsViceUnit||vehicle.nativeDefinition.modelId!=204||!vehicle.hasDriver||
        vehicle.vcsViceCrewSequence>=4||vehicle.vcsViceCrewSequence!=dispatch.crewSequence||
        vehicle.driverModel>=runtime.pedestrianModelStats.size()||
        vehicle.driverModel>=runtime.pedestrianModelRoles.size())return false;
    const auto& stats=runtime.pedestrianModelStats[vehicle.driverModel];
    if(!stats.valid||stats.modelId!=VcsViceCrewModel(dispatch.crewSequence)||stats.pedType!=6||
        runtime.pedestrianModelRoles[vehicle.driverModel]!=eServiceRole::Vice)return false;
    const uint64_t previousIdentity=vehicle.serviceCrewIdentity;
    const uint64_t previousNextIdentity=runtime.nextEmergencyIdentity;
    if(CreateVcsAmbientPassenger(runtime,pedestrians,cars,slot,vehicle.driverModel,0)<0) {
        vehicle.serviceCrewIdentity=previousIdentity;
        runtime.nextEmergencyIdentity=previousNextIdentity;
        return false;
    }
    CommitVcsViceDispatch(dispatch,
        runtime.missionEnvironment->gameMilliseconds);
    return true;
}

inline void UpdateVcsViceExitRequest(CGame& runtime,
    const std::vector<CTrafficActor>& cars,size_t slot,
    const CVector& player,float seconds) {
    if(slot>=cars.size()||slot>=runtime.vehicles.size())return;
    auto& vehicle=runtime.vehicles[slot];
    if(!vehicle.vcsViceUnit||!vehicle.policePursuing||!vehicle.hasDriver||
        runtime.wanted<=0||PoliceIgnorePlayer(runtime)||runtime.health<=0||
        !std::isfinite(seconds)||seconds<=0) {
        vehicle.vcsVicePlayerStopMilliseconds=0;vehicle.vcsViceExitRequested=false;return;
    }
    const bool playerInVehicle=runtime.occupiedVehicle>=0;
    float speed=0;
    bool targetUpsideDown=false;
    if(playerInVehicle) {
        const size_t playerSlot=size_t(runtime.occupiedVehicle);
        if(playerSlot>=cars.size()||playerSlot>=runtime.vehicles.size()) {
            vehicle.vcsVicePlayerStopMilliseconds=0;return;
        }
        const auto& target=runtime.vehicles[playerSlot];
        speed=std::hypot(target.speed,target.lateralSpeed,target.verticalSpeed)/VehicleStepsPerSecond;
        constexpr float radians=.01745329251994329577f;
        const float up=std::cos((target.bodyRoll-target.roadRoll)*radians)*
            std::cos((target.bodyPitch+target.roadPitch)*radians);
        targetUpsideDown=std::isfinite(up)&&up<=-.9f;
        if(std::isfinite(speed)&&speed<.05f)
            vehicle.vcsVicePlayerStopMilliseconds=std::fmod(
                std::floor(vehicle.vcsVicePlayerStopMilliseconds+seconds*1000.0f),65536.0f);
        else vehicle.vcsVicePlayerStopMilliseconds=0;
    } else vehicle.vcsVicePlayerStopMilliseconds=0;
    const float distance=std::hypot(cars[slot].position.x-player.x,cars[slot].position.y-player.y);
    const uint16_t counter=uint16_t(std::clamp(vehicle.vcsVicePlayerStopMilliseconds,0.0f,65535.0f));
    if(VcsViceExitGate(true,distance,playerInVehicle,targetUpsideDown,speed,counter))
        vehicle.vcsViceExitRequested=true;
}

template<class PlaceDriver>
size_t HandoffVcsViceDrivers(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& cars,PlaceDriver placeDriver) {
    if(!runtime.missionEnvironment||runtime.paused||runtime.pauseMenu)return 0;
    size_t handedOff=0;
    for(size_t slot=0;slot<cars.size()&&slot<runtime.vehicles.size();++slot) {
        auto& vehicle=runtime.vehicles[slot];
        if(PoliceIgnorePlayer(runtime)||!vehicle.vcsViceUnit||!vehicle.vcsViceExitRequested||!vehicle.hasDriver||
            vehicle.nativeDefinition.modelId!=204||vehicle.vcsViceCrewSequence>=4||
            vehicle.scriptHandle>=0||vehicle.missionDriver||vehicle.coopControlled||vehicle.coopSeatReserved||
            vehicle.health<=0||vehicle.wrecked||!vehicle.visible||!vehicle.clumpVisible||
            int(slot)==runtime.occupiedVehicle||int(slot)==runtime.transitionVehicle||
            !std::isfinite(vehicle.speed)||!std::isfinite(vehicle.lateralSpeed)||
            std::hypot(vehicle.speed,vehicle.lateralSpeed)>=.5f)continue;
        // # Runtime saves store native model IDs, not resident array indices. Resolve again after loading so the driver can still disembark.
        const size_t model=VehicleDriverModel(runtime,vehicle);
        if(model>=runtime.pedestrianModelStats.size()||model>=runtime.pedestrianModelRoles.size())continue;
        const auto& stats=runtime.pedestrianModelStats[model];
        if(!stats.valid||stats.pedType!=6||stats.modelId!=VcsViceCrewModel(vehicle.vcsViceCrewSequence)||
            runtime.pedestrianModelRoles[model]!=eServiceRole::Vice)continue;
        if(pedestrians.size()+runtime.missionEnvironment->missionCharacters.size()>=runtime.pedestrians.size())continue;
        const size_t index=pedestrians.size();
        if(runtime.pedestrians[index].scriptHandle>=0)continue;
        CVector position{};
        if(!placeDriver(slot,index,position))continue;
        CPed driver{};
        driver.model=model;driver.stats=stats;driver.serviceRole=eServiceRole::Vice;
        driver.armour=100;driver.policePursuing=true;driver.hostile=true;
        driver.policeLastSeenAt=runtime.elapsed;driver.state=ePedState::Combat;
        driver.policeLastKnownPosition=runtime.playerPosition;driver.policeLastKnownPositionValid=true;
        for(size_t weapon=0;weapon<runtime.weapons.size();++weapon) {
            if(runtime.weapons[weapon].nativeId!=25)continue;
            driver.weapon=weapon;driver.magazine=runtime.weapons[weapon].clipSize;
            driver.ammunition=1000;break;
        }
        CTrafficActor actor{};
        actor.node=actor.nextNode=UINT32_MAX;actor.position=position;actor.yaw=cars[slot].yaw;
        pedestrians.push_back(actor);runtime.pedestrians[index]=driver;
        vehicle.hasDriver=false;vehicle.parked=true;vehicle.speed=0;
        vehicle.policePursuing=false;vehicle.siren=false;vehicle.vcsViceExitRequested=false;
        ++handedOff;
    }
    return handedOff;
}
