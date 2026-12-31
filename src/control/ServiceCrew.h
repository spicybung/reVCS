// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "RunningScript.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/vehicles/VehicleEntry.h"
#include "Wanted.h"
#include <algorithm>
#include <vector>

inline size_t ServiceCrewVehicleSlot(const CGame& runtime,
    const std::vector<CTrafficActor>& cars,uint64_t identity) {
    if(!identity)return SIZE_MAX;
    for(size_t slot=0;slot<cars.size()&&slot<runtime.vehicles.size();++slot)
        if(runtime.vehicles[slot].serviceCrewIdentity==identity)return slot;
    return SIZE_MAX;
}

inline bool VcsServiceSeatOccupied(const CGame& runtime,
    const CVehicle& vehicle,int32_t seat) {
    if(!vehicle.serviceCrewIdentity||seat<0)return false;
    for(const auto& ped:runtime.pedestrians)
        if(ped.serviceVehicleIdentity==vehicle.serviceCrewIdentity&&ped.servicePassengerSeat==seat&&
            ped.renderAlpha>0)return true;
    return false;
}

inline bool VcsServicePassengerFrame(const CGame& runtime,
    const std::vector<CTrafficActor>& cars,const CPed& passenger,
    VehicleMatrix& frame) {
    const size_t slot=ServiceCrewVehicleSlot(runtime,cars,passenger.serviceVehicleIdentity);
    if(slot==SIZE_MAX)return false;
    const auto& vehicle=runtime.vehicles[slot];
    const auto& actor=cars[slot];
    frame=VehicleOccupantFrame(vehicle.nativeDefinition,
        {actor.position.x,actor.position.y,actor.position.z},actor.yaw,
        vehicle.nativeDefinition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
        vehicle.bodyPitch+vehicle.roadPitch,unsigned(passenger.servicePassengerSeat+1),actor.water,
        vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle));
    return std::all_of(frame.begin(),frame.end(),[](float value){return std::isfinite(value);});
}

// # Called immediately after a native-type ambient service vehicle is created. The passenger is a real ambient ped, not a renderer-only duplicate.
inline int CreateVcsAmbientPassenger(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& cars,size_t slot,
    size_t model,uint8_t seat,bool restoring=false) {
    if(!runtime.missionEnvironment||slot>=cars.size()||slot>=runtime.vehicles.size())return -1;
    auto& vehicle=runtime.vehicles[slot];
    if((!restoring&&(vehicle.scriptHandle>=0||vehicle.missionDriver||vehicle.coopControlled||!vehicle.hasDriver))||
        vehicle.health<=0||model>=runtime.pedestrianModelStats.size()||
        model>=runtime.pedestrianModelRoles.size())return -1;
    if(restoring&&vehicle.scriptHandle>=0)
        for(const auto& entry:runtime.missionEnvironment->missionCharacters)
            if(entry.second.vehicle==vehicle.scriptHandle&&!entry.second.attached&&entry.second.passengerSeat==seat)return -1;
    const auto& stats=runtime.pedestrianModelStats[model];
    if(!stats.valid||VcsServiceSeatOccupied(runtime,vehicle,seat))return -1;
    if(pedestrians.size()+runtime.missionEnvironment->missionCharacters.size()>=runtime.pedestrians.size())return -1;
    const size_t index=pedestrians.size();
    if(runtime.pedestrians[index].scriptHandle>=0)return -1;
    if(!vehicle.serviceCrewIdentity) {
        if(!runtime.nextEmergencyIdentity)++runtime.nextEmergencyIdentity;
        vehicle.serviceCrewIdentity=runtime.nextEmergencyIdentity++;
    }
    CPed passenger{};
    passenger.model=model;passenger.stats=stats;passenger.serviceRole=runtime.pedestrianModelRoles[model];
    if(LawEnforcementRole(passenger.serviceRole)) {
        InitializePoliceLoadout(runtime,passenger);
        ChoosePolicePursuitWeapon(runtime,passenger);
    }
    passenger.serviceVehicleIdentity=vehicle.serviceCrewIdentity;passenger.servicePassengerSeat=seat;
    VehicleMatrix frame;
    if(!VcsServicePassengerFrame(runtime,cars,passenger,frame))return -1;
    CTrafficActor actor{};
    actor.node=UINT32_MAX;actor.nextNode=UINT32_MAX;
    actor.position={frame[12],frame[13],frame[14]};actor.yaw=cars[slot].yaw;
    pedestrians.push_back(actor);
    runtime.pedestrians[index]=passenger;
    return int(index);
}

// # Rollback is limited to an actor just appended by the transaction.
inline bool RemoveVcsAmbientPassenger(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,size_t index) {
    if(index>=runtime.pedestrians.size()||index+1!=pedestrians.size()||
        !runtime.pedestrians[index].serviceVehicleIdentity)return false;
    runtime.pedestrians[index]=CPed{};
    pedestrians.pop_back();return true;
}

inline bool RestorePendingVcsCrew(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& cars,size_t slot) {
    if(slot>=runtime.vehicles.size())return false;
    auto& vehicle=runtime.vehicles[slot];
    const auto restore=[&](CServiceCrewState& saved) {
        if(saved.model<0)return true;
        for(size_t model=0;model<runtime.pedestrianModelStats.size();++model) {
            if(!runtime.pedestrianModelStats[model].valid||
                int32_t(runtime.pedestrianModelStats[model].modelId)!=saved.model)continue;
            const int passenger=CreateVcsAmbientPassenger(runtime,pedestrians,cars,slot,model,saved.seat,true);
            if(passenger<0)return false;
            auto& ped=runtime.pedestrians[size_t(passenger)];
            ped.health=saved.health;ped.armour=saved.armour;
            if(ped.health<=0)ped.state=ePedState::Dead;
            saved.model=-1;
            return true;
        }
        return false;
    };
    CServiceCrewState first{vehicle.pendingCrewModel,vehicle.pendingCrewSeat,
        vehicle.pendingCrewHealth,vehicle.pendingCrewArmour};
    if(!restore(first))return false;
    vehicle.pendingCrewModel=first.model;
    for(auto& saved:vehicle.pendingAdditionalCrew)if(!restore(saved))return false;
    return true;
}

inline void SyncVcsServicePassengers(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,const std::vector<CTrafficActor>& cars) {
    for(size_t index=0;index<pedestrians.size()&&index<runtime.pedestrians.size();++index) {
        auto& passenger=runtime.pedestrians[index];
        if(!passenger.serviceVehicleIdentity)continue;
        const size_t slot=ServiceCrewVehicleSlot(runtime,cars,passenger.serviceVehicleIdentity);
        if(slot==SIZE_MAX) {
            // # An ambient vehicle leaving the pool takes its still-seated crew with it.
            passenger.serviceVehicleIdentity=0;passenger.policeCrewExit={};
            passenger.populationFadeOut=true;passenger.renderAlpha=0;
            continue;
        }
        VehicleMatrix frame;
        if(VcsServicePassengerFrame(runtime,cars,passenger,frame)) {
            pedestrians[index].position={frame[12],frame[13],frame[14]};
            pedestrians[index].yaw=cars[slot].yaw;
        }
    }
}

inline void CancelPoliceCrewExit(CGame& runtime,size_t slot,
    const CVector& carPosition,unsigned seat,VcsPoliceVehicle::CrewExit& exit) {
    if(!exit.active)return;
    UpdateGameVehicleDoor(runtime,slot,carPosition,seat,(seat&1u)!=0,
        eVehiclePhase::Done,0,false);
    exit={};
}

inline bool PoliceCrewExitReady(const CGame& runtime,size_t slot) {
    const auto& vehicle=runtime.vehicles[slot];
    return vehicle.policeRoutine.leaveRequested&&vehicle.scriptHandle<0&&!vehicle.missionDriver&&
        !vehicle.coopControlled&&!vehicle.coopSeatReserved&&vehicle.health>0&&!vehicle.wrecked&&
        vehicle.visible&&vehicle.clumpVisible&&int(slot)!=runtime.occupiedVehicle&&
        int(slot)!=runtime.transitionVehicle&&std::hypot(vehicle.speed,vehicle.lateralSpeed)<.5f;
}

inline void DisembarkPoliceOfficer(const CGame& runtime,
    const CVehicle& vehicle,CPed& officer) {
    const auto& target=vehicle.policeRoutine.target;
    if(runtime.wanted>0&&!PoliceIgnorePlayer(runtime)&&runtime.health>0) {
        officer.policePursuing=true;
        officer.hostile=true;
        officer.state=ePedState::Combat;
        officer.policeLastKnownPosition=target.position;
        officer.policeLastKnownPositionValid=target.valid;
        officer.policeLastSeenAt=target.observedAt;
        ChoosePolicePursuitWeapon(runtime,officer);
    }
}

template<class Place>
bool AdvancePoliceCrewExit(CGame& runtime,size_t slot,size_t ped,
    unsigned seat,const CVector& carPosition,VcsPoliceVehicle::CrewExit& exit,
    float seconds,Place place,CVector& result) {
    using Phase=eVehiclePhase;
    const auto& car=runtime.vehicles[slot];
    const auto& model=car.nativeDefinition;
    if(seconds<=0||!model.retailTransitions||model.domain!=eVehicleDomain::Road)
        return place(slot,ped,result);
    const bool right=(seat&1u)!=0;
    auto timing=model.sideTransitionTiming[right?1:0];
    float getOut=right?model.rightExitSeconds:model.exitSeconds;
    if(seat>=2&&model.vanVehicle()&&runtime.missionEnvironment&&runtime.missionEnvironment->animationDuration)
        getOut=runtime.missionEnvironment->animationDuration(1,right?181:177);
    if(!std::isfinite(getOut)||getOut<=0)return place(slot,ped,result);
    timing.seconds[unsigned(Phase::GetOut)]=getOut;
    const unsigned door=VehicleSeatDoor(seat,right);
    if(model.twoWheels()||model.busVehicle()||door+2>=car.doorDamage.size()||car.doorDamage[door+2]==3)
        timing.seconds[unsigned(Phase::CloseOutside)]=0;
    if(!exit.active) {
        if(!place(slot,ped,exit.destination))return false;
        exit.active=true;
    }
    const float previous=exit.elapsed;
    exit.elapsed+=seconds;
    exit.phase=SampleVehicleTransition(eVehicleAction::Exit,timing,exit.elapsed);
    VisitVehicleTransitionInterval(eVehicleAction::Exit,timing,previous,exit.elapsed,
        [&](Phase phase,float time){UpdateGameVehicleDoor(runtime,slot,carPosition,seat,right,phase,time,false);});
    if(exit.phase.phase!=Phase::Done)return false;
    const bool clear=place(slot,ped,result);
    exit={};
    return clear;
}

template<class PlacePassenger>
void ReleaseVcsServicePassengers(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,const std::vector<CTrafficActor>& cars,
    PlacePassenger placePassenger,float pspSeconds=0) {
    for(size_t index=0;index<pedestrians.size()&&index<runtime.pedestrians.size();++index) {
        auto& passenger=runtime.pedestrians[index];
        if(!passenger.serviceVehicleIdentity)continue;
        const size_t slot=ServiceCrewVehicleSlot(runtime,cars,passenger.serviceVehicleIdentity);
        if(slot==SIZE_MAX)continue;
        const auto& vehicle=runtime.vehicles[slot];
        const bool destroyed=vehicle.wrecked||vehicle.health<=0;
        const bool playerTookDriver=int(slot)==runtime.occupiedVehicle&&runtime.playerVehicleSeat<0&&
            runtime.vehicleAction==eVehicleAction::None&&std::fabs(vehicle.speed)<.5f;
        if(!destroyed&&!playerTookDriver&&passenger.policeLeaveVehicleAt>=0&&
            runtime.elapsed<passenger.policeLeaveVehicleAt)continue;
        const unsigned seat=passenger.servicePassengerSeat+1u;
        const bool officer=passenger.isPolice(runtime.crime.vcs)&&passenger.scriptHandle<0&&!passenger.fortBaxterSoldier;
        const bool exitingWithDriver=officer&&pspSeconds>0&&passenger.policeLeaveVehicleAt>=0&&
            vehicle.policeRoutine.driverExit.active;
        if((!destroyed&&!playerTookDriver&&((!exitingWithDriver&&(vehicle.hasDriver||!vehicle.parked))||
            vehicle.missionDriver||vehicle.scriptHandle>=0))||vehicle.coopControlled||int(slot)==runtime.transitionVehicle) {
            CancelPoliceCrewExit(runtime,slot,cars[slot].position,seat,passenger.policeCrewExit);
            continue;
        }
        CVector door{};
        if(officer&&!destroyed&&!playerTookDriver&&passenger.health>0) {
            if(!AdvancePoliceCrewExit(runtime,slot,index,seat,cars[slot].position,
                passenger.policeCrewExit,pspSeconds,placePassenger,door))continue;
        } else {
            CancelPoliceCrewExit(runtime,slot,cars[slot].position,seat,passenger.policeCrewExit);
            if(!placePassenger(slot,index,door))continue;
        }
        passenger.serviceVehicleIdentity=0;
        passenger.policeLeaveVehicleAt=-1;
        passenger.state=passenger.health>0?ePedState::Idle:ePedState::Dead;
        if(passenger.health>0&&passenger.isPolice(runtime.crime.vcs))
            DisembarkPoliceOfficer(runtime,vehicle,passenger);
        pedestrians[index].position=door;pedestrians[index].yaw=cars[slot].yaw;
    }
}
