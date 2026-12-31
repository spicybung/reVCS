// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ServiceCrew.h"
#include "src/peds/ServicePopulation.h"
#include "Wanted.h"

template<class PlaceDriver>
size_t HandoffPoliceDrivers(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& cars,PlaceDriver placeDriver,float pspSeconds=0) {
    if(!runtime.missionEnvironment||runtime.paused||runtime.pauseMenu)return 0;
    size_t handedOff=0;
    for(size_t slot=0;slot<cars.size()&&slot<runtime.vehicles.size();++slot) {
        auto& vehicle=runtime.vehicles[slot];
        const auto role=VehicleServiceRole(runtime,vehicle);
        if(!LawEnforcementRole(role)||!vehicle.hasDriver||!PoliceCrewExitReady(runtime,slot)) {
            CancelPoliceCrewExit(runtime,slot,cars[slot].position,0,vehicle.policeRoutine.driverExit);
            continue;
        }
        const size_t model=VehicleDriverModel(runtime,vehicle);
        if(model>=runtime.pedestrianModelStats.size()||model>=runtime.pedestrianModelRoles.size()||
            !runtime.pedestrianModelStats[model].valid||
            !LawEnforcementRole(runtime.pedestrianModelRoles[model]))continue;
        if(pedestrians.size()+runtime.missionEnvironment->missionCharacters.size()>=runtime.pedestrians.size())continue;
        const size_t index=pedestrians.size();
        if(runtime.pedestrians[index].scriptHandle>=0)continue;
        CVector position{};
        if(!AdvancePoliceCrewExit(runtime,slot,index,0,cars[slot].position,
            vehicle.policeRoutine.driverExit,pspSeconds,placeDriver,position))continue;
        CPed driver{};
        driver.model=model;driver.stats=runtime.pedestrianModelStats[model];driver.serviceRole=role;
        driver.state=ePedState::Idle;
        InitializePoliceLoadout(runtime,driver);
        DisembarkPoliceOfficer(runtime,vehicle,driver);
        CTrafficActor actor{};
        actor.node=actor.nextNode=UINT32_MAX;actor.position=position;actor.yaw=cars[slot].yaw;
        pedestrians.push_back(actor);runtime.pedestrians[index]=driver;
        vehicle.hasDriver=false;vehicle.parked=true;vehicle.speed=0;vehicle.lateralSpeed=0;
        vehicle.throttle=0;vehicle.braking=true;vehicle.policePursuing=false;
        vehicle.siren=EmergencySirenRole(role)&&runtime.wanted>1;
        vehicle.vcsViceExitRequested=false;
        ++handedOff;
    }
    return handedOff;
}
