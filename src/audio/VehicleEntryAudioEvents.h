// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "CharacterSoundEvents.h"

inline int VehicleDriverSpeaker(const CGame& runtime,size_t slot) {
    if(slot>=runtime.vehicles.size())return -2;
    const auto& vehicle=runtime.vehicles[slot];
    if(vehicle.wrecked||vehicle.health<=0||vehicle.coopControlled)return -2;
    if(int(slot)==runtime.occupiedVehicle&&runtime.playerVehicleSeat<0)
        return runtime.health>0?-1:-2;
    if(vehicle.scriptHandle>=0&&runtime.missionEnvironment) {
        const auto& world=*runtime.missionEnvironment;
        const auto car=world.missionVehicles.find(vehicle.scriptHandle);
        if(car==world.missionVehicles.end()||car->second.deleted||!car->second.alive||
            car->second.spawnedSlot!=int(slot))return -2;
        if(car->second.driver>=0) {
            const auto found=world.missionCharacters.find(car->second.driver);
            if(found==world.missionCharacters.end())return -2;
            const auto& ped=found->second;
            if(!ped.alive||ped.health<=0||ped.vehicle!=vehicle.scriptHandle||ped.passengerSeat>=0||
                ped.attached||ped.removeFromWorld)return -2;
            return int(runtime.pedestrians.size())+found->first;
        }
    }
    return TrafficDriverPresent(runtime,slot)?TrafficDriverSpeaker(slot):-2;
}

inline void EnsureTrafficDriverSpeechIdentity(CGame& runtime,size_t slot) {
    if(!TrafficDriverPresent(runtime,slot)||TrafficDriverSpeechAlive(runtime,slot))return;
    auto& car=runtime.vehicles[slot];
    const size_t model=VehicleDriverModel(runtime,car,uint32_t(slot));
    if(model>=runtime.pedestrianModelStats.size()||!runtime.pedestrianModelStats[model].valid)return;
    car.ambientDriverSpeechIdentity=NewCharacterSpeechIdentity();
    car.ambientDriverSpeechModel=model;
}

inline bool QueueVehicleSpeech(CGame& runtime, int speaker,
    const CVector& position, uint16_t nativeEvent) {
    if (runtime.missionEnvironment && (!runtime.missionEnvironment->audioSubsystemEnabled ||
        (runtime.missionEnvironment->vcsAudioServiceSuppressed))) return false;
    if (speaker == -2) return false;
    if (speaker <= -3) {
        const size_t slot=TrafficDriverSlot(speaker);
        if(!TrafficDriverPresent(runtime,slot))return false;
        auto& car=runtime.vehicles[slot];
        EnsureTrafficDriverSpeechIdentity(runtime,slot);
        if(!TrafficDriverSpeechAlive(runtime,slot))return false;
        car.driverSpeechPosition=position;
    } else if (speaker == -1) {
        if (runtime.health <= 0 || (runtime.missionEnvironment &&
            !runtime.missionEnvironment->playerSpeechEnabled)) return false;
    } else if (size_t(speaker) < runtime.pedestrians.size()) {
        const auto& ped = runtime.pedestrians[size_t(speaker)];
        if (ped.health <= 0 || ped.bloodBurst) return false;
    } else {
        if (!runtime.missionEnvironment) return false;
        const auto found = runtime.missionEnvironment->missionCharacters.find(
            speaker - int32_t(runtime.pedestrians.size()));
        if (found == runtime.missionEnvironment->missionCharacters.end() ||
            !found->second.alive || found->second.health <= 0 || !found->second.speechEnabled) return false;
    }
    CSoundEvent event(eSound::VehicleEnter);
    event.speaker = speaker;
    event.position = position;
    event.positioned = true;
    event.nativeSpeech = nativeEvent;
    StampCharacterSoundEvent(runtime, event);
    if (!event.speakerIdentity) return false;
    const auto duplicate = std::find_if(runtime.soundEvents.begin(), runtime.soundEvents.end(),
        [&](const auto& pending) {
            return pending.type == event.type && pending.nativeSpeech == event.nativeSpeech &&
                pending.speakerIdentity == event.speakerIdentity;
        });
    if (duplicate != runtime.soundEvents.end()) return false;
    runtime.soundEvents.push_back(event);
    return true;
}

inline bool QueueCarjackSpeech(CGame& runtime, int speaker,
    const CVector& position, bool victim) {
    return QueueVehicleSpeech(runtime,speaker,position,
        uint16_t((0x78) + (victim ? 2 : 0)));
}


// # Skip player speech if the other car was made by a mission. PS2 137824 and 336654.
inline void QueueVehicleCollisionSpeech(CGame& runtime,size_t slot,
    int32_t otherSlot,float damage) {
    if(!(damage>5.0f)||slot>=runtime.vehicles.size()||otherSlot<0||
        size_t(otherSlot)>=runtime.vehicles.size()||size_t(otherSlot)==slot)return;
    const int driver=VehicleDriverSpeaker(runtime,slot);
    const int otherDriver=VehicleDriverSpeaker(runtime,size_t(otherSlot));
    if(driver==-2||otherDriver==-2)return;
    const auto& car=runtime.vehicles[slot];
    if(int(slot)==runtime.occupiedVehicle&&runtime.missionEnvironment) {
        const auto& world=*runtime.missionEnvironment;
        const auto other=world.missionVehicles.find(runtime.vehicles[size_t(otherSlot)].scriptHandle);
        if(other!=world.missionVehicles.end()&&other->second.persistent&&!other->second.ambientOrigin)return;
    }
    const uint16_t event=0x8F;
    const auto position=driver==-1?runtime.playerPosition:
        slot<runtime.vehiclePositions.size()?runtime.vehiclePositions[slot]:car.driverSpeechPosition;
    QueueVehicleSpeech(runtime,driver,position,event);
}
