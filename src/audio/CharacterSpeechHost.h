// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "VehicleEntryAudioEvents.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/core/Camera.h"
#include <algorithm>
#include <vector>

struct CCharacterSpeechActor {
    int64_t key=-1;
    uint64_t identity=0;
    int speaker=-1;
    int32_t handle=0;
    uint16_t model=0;
    unsigned variant=0;
    int32_t profile=-1;
    CVector position{};
    bool valid=false,enabled=false,alive=false,player=false,mission=false,suppressedAnimation=false;
};
inline CVector MissionSpeechPosition(const CGame& runtime,
    const CScriptWorld& world,int handle,const CScriptWorld::Character& ped) {
    const CVector position{ped.x,ped.y,ped.z};
    if(ped.vehicle<0 || ped.attached || world.characterVehicleTasks.count(handle))return position;
    const auto found=world.missionVehicles.find(ped.vehicle);
    if(found==world.missionVehicles.end() || found->second.deleted)return position;
    const auto& car=found->second;
    if(car.spawnedSlot<0 || size_t(car.spawnedSlot)>=runtime.vehicles.size() ||
        (ped.passengerSeat<0 && car.driver!=handle))return position;
    const auto& vehicle=runtime.vehicles[size_t(car.spawnedSlot)];
    if(vehicle.scriptHandle!=ped.vehicle || vehicle.nativeDefinition.modelId!=uint32_t(car.model))return position;
    const auto& definition=vehicle.nativeDefinition;
    if(definition.nativeType!=0 && !definition.motorcycle())return position;
    const auto frame=VehicleOccupantFrame(definition,{car.x,car.y,car.z},car.heading+90,
        definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
        vehicle.bodyPitch+vehicle.roadPitch,unsigned(ped.passengerSeat+1),false,
        vehicle.craneCarried?&vehicle.craneFrame:nullptr,0,vehicle.bikeVisualLean);
    if(!std::isfinite(frame[12]) || !std::isfinite(frame[13]) || !std::isfinite(frame[14]))return position;
    return {frame[12],frame[13],frame[14]};
}

inline int FindCharacterSpeechSpeaker(const CGame& runtime,
    const CScriptWorld& world,uint64_t identity) {
    if(identity==PlayerSpeechIdentity)return -1;
    if(!identity)return -2;
    for(const auto& entry:world.missionCharacters)
        if(entry.second.speechIdentity==identity)return int(runtime.pedestrians.size())+entry.first;
    for(size_t index=0;index<runtime.pedestrians.size();++index)
        if(runtime.pedestrians[index].scriptHandle<0&&runtime.pedestrians[index].speechIdentity==identity)return int(index);
    for(size_t slot=0;slot<runtime.vehicles.size();++slot)
        if(runtime.vehicles[slot].ambientDriverSpeechIdentity==identity&&TrafficDriverSpeechAlive(runtime,slot))
            return TrafficDriverSpeaker(slot);
    return -2;
}
inline CCharacterSpeechActor ResolveCharacterSpeechActor(
    const CGame& runtime,const CScriptWorld& world,
    const std::vector<CTrafficActor>& pedestrians,const CVector& playerPosition,
    int speaker,uint64_t expectedIdentity=0) {
    CCharacterSpeechActor result;
    if(expectedIdentity)speaker=FindCharacterSpeechSpeaker(runtime,world,expectedIdentity);
    if(speaker<=-3) {
        const size_t slot=TrafficDriverSlot(speaker);
        if(!TrafficDriverSpeechAlive(runtime,slot))return result;
        const auto& car=runtime.vehicles[slot];
        result.speaker=speaker;result.identity=car.ambientDriverSpeechIdentity;result.key=int64_t(result.identity);
        result.model=uint16_t(runtime.pedestrianModelStats[car.ambientDriverSpeechModel].modelId);
        result.variant=unsigned(result.identity%5);
        result.position=TrafficDriverVoicePosition(runtime,slot);
        result.valid=result.model!=0;result.enabled=true;result.alive=true;
        return result;
    }
    if(speaker < -1)return result;
    result.speaker=speaker;result.player=speaker<0;
    if(result.player) {
        result.valid=true;result.identity=PlayerSpeechIdentity;
        result.handle=0;
        result.enabled=world.playerSpeechEnabled;result.alive=runtime.health>0;
        result.position=playerPosition;
        result.variant=world.playerSpeechMoodMilliseconds?unsigned(world.playerSpeechMood):
            runtime.wanted>=4?2u:runtime.wanted>=2?1u:0u;
    } else if(size_t(speaker)<runtime.pedestrians.size()) {
        if(size_t(speaker)>=pedestrians.size())return result;
        const auto& ped=runtime.pedestrians[size_t(speaker)];
        if(ped.scriptHandle>=0)return result;
        result.valid=ped.stats.modelId!=0;result.identity=ped.speechIdentity;
        result.enabled=true;result.alive=ped.health>0;result.model=uint16_t(ped.stats.modelId);
        result.variant=unsigned(result.identity%5);result.position=pedestrians[size_t(speaker)].position;
        result.key=int64_t(result.identity);result.handle=ped.scriptHandle;
        result.suppressedAnimation=CharacterSpeechAnimationSuppressed(ped.ranged.animationId)||
            CharacterSpeechAnimationSuppressed(ped.threatAnimation);
    } else {
        result.handle=speaker-int(runtime.pedestrians.size());
        const auto found=world.missionCharacters.find(result.handle);
        if(found==world.missionCharacters.end()||found->second.model<0)return result;
        const auto& ped=found->second;
        result.valid=true;result.identity=ped.speechIdentity;result.enabled=ped.speechEnabled;
        result.alive=ped.alive&&ped.health>0;result.mission=true;result.model=uint16_t(ped.model);
        result.position=MissionSpeechPosition(runtime,world,result.handle,ped);result.key=int64_t(result.identity);
        if(ped.creationSource==2&&ped.type!=0)result.profile=ped.speechProfile;
        result.suppressedAnimation=ped.animationGroup==0&&CharacterSpeechAnimationSuppressed(ped.animationId);
    }
    // # A newly spawned actor with normal health immediately regains its ordinary speech.
    if(runtime.advancedSaAnimations() && !result.alive) {
        const uint8_t mask=result.player?runtime.playerDismemberment.removedMask:
            result.mission?world.missionCharacters.at(result.handle).dismemberedParts:
                runtime.pedestrians[size_t(speaker)].dismemberment.removedMask;
        if(mask & VcsDismemberment::maskForPiece(6))result.valid=false;
    }
    if(result.player||result.mission) {
        const auto scripted=world.scriptedCharacterAnimations.find(result.handle);
        if(scripted!=world.scriptedCharacterAnimations.end()&&scripted->second.group==0)
            result.suppressedAnimation=result.suppressedAnimation||
                CharacterSpeechAnimationSuppressed(scripted->second.animation);
    }
    return result;
}
inline bool CurrentSeveredVoice(const CGame& runtime,
    const CScriptWorld& world,const CSoundEvent& event,bool requireRecent=true) {
    const float age=runtime.elapsed-event.severedVoiceTime;
    if(!event.severedHeadVoice || !runtime.advancedSaAnimations() ||
        !(age>=0 && (!requireRecent || age<=0.25f)) || !event.speakerIdentity)return false;
    const uint8_t head=VcsDismemberment::maskForPiece(6);
    if(event.speaker==-2)
        return runtime.coopConnected && !runtime.coopRemoteAlive &&
            event.speakerIdentity==RemoteSpeechIdentity(runtime.coopRemoteLife) &&
            (runtime.remoteDismemberment.removedMask & head) &&
            runtime.remoteDismemberment.headEventTime==event.severedVoiceTime;
    const int speaker=FindCharacterSpeechSpeaker(runtime,world,event.speakerIdentity);
    if(speaker==-1)
        return (event.severedHeadCrack || world.playerSpeechEnabled) && runtime.health<=0 &&
            (runtime.playerDismemberment.removedMask & head) &&
            runtime.playerDismemberment.headEventTime==event.severedVoiceTime;
    if(speaker<0)return false;
    if(size_t(speaker)<runtime.pedestrians.size()) {
        const auto& ped=runtime.pedestrians[size_t(speaker)];
        return ped.health<=0 && ped.stats.modelId==event.severedVoiceModel &&
            (ped.dismemberment.removedMask & head) && ped.dismemberment.headEventTime==event.severedVoiceTime;
    }
    const int handle=speaker-int(runtime.pedestrians.size());
    const auto found=world.missionCharacters.find(handle);
    const auto combat=runtime.missionCombat.find(handle);
    return found!=world.missionCharacters.end() && combat!=runtime.missionCombat.end() &&
        (event.severedHeadCrack || found->second.speechEnabled) && (!found->second.alive || found->second.health<=0) &&
        found->second.model==event.severedVoiceModel && (found->second.dismemberedParts & head) &&
        combat->second.dismemberment.headEventTime==event.severedVoiceTime;
}
inline const CSpeechRange* CharacterSpeechRange(
    const CCharacterSpeechActor& actor,uint16_t event) {
    if(!actor.valid||actor.profile < -1||actor.profile>29)return nullptr;
    if(!actor.player&&actor.profile>0)return VcsSpeechProfileRange(actor.profile,event);
    return VcsSpeechRange(actor.model,event,actor.variant);
}
inline bool CharacterHasActiveFire(const CGame& runtime,
    const CScriptWorld& world,const CWorld& nativeWorld,
    const CCharacterSpeechActor& actor) {
    if(!actor.valid)return false;
    if(actor.player&&runtime.alexiaBurnSeconds>0.0f)return false;
    if(actor.player||actor.mission)for(const auto& entry:world.scriptFires) {
        const auto& fire=entry.second;
        if(fire.active&&fire.attachedKind==1&&fire.attachedHandle==actor.handle)return true;
    }
    if(!actor.alive)return false;
    for(const auto& effect:runtime.effects) {
        if(effect.kind!=eParticleKind::Flame||effect.damage<=0||effect.remaining<=0)continue;
        const float dx=actor.position.x-effect.position.x,dy=actor.position.y-effect.position.y,dz=actor.position.z-effect.position.z;
        if(dx*dx+dy*dy+dz*dz>effect.radius*effect.radius)continue;
        auto origin=effect.position;origin.z+=.25f;
        auto chest=actor.position;chest.z+=1.1f;
        if(TraceNativeSegment(nativeWorld,origin,chest)>=.995f)return true;
    }
    return false;
}
inline bool CharacterSpeechIsReaction(uint16_t event) { return event>=0x66&&event<=0x6B; }
