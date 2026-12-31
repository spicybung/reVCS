// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "CharacterAudio.h"
#include "src/core/Game.h"
#include "src/control/RunningScript.h"
#include "src/peds/ServicePopulation.h"

// # -1 is the player and -2 is reserved for an absent or remote speaker. Lower numbers address drivers represented directly on live traffic vehicles.
inline int TrafficDriverSpeaker(size_t slot) {return -3-int(slot);}
inline size_t TrafficDriverSlot(int speaker) {return size_t(-int64_t(speaker)-3);}

inline bool TrafficDriverPresent(const CGame& runtime,size_t slot) {
    if(slot>=runtime.vehicles.size())return false;
    const auto& car=runtime.vehicles[slot];
    if(!car.hasDriver||car.missionDriver||car.coopControlled||car.wrecked||car.health<=0||
        (int(slot)==runtime.occupiedVehicle&&runtime.playerVehicleSeat<0))return false;
    if(car.scriptHandle<0)return true;
    if(!runtime.missionEnvironment)return false;
    const auto& cars=runtime.missionEnvironment->missionVehicles;
    const auto found=cars.find(car.scriptHandle);
    return found!=cars.end()&&!found->second.deleted&&found->second.alive&&
        found->second.spawnedSlot==int(slot)&&found->second.driver<0;
}

inline bool TrafficDriverSpeechAlive(const CGame& runtime,size_t slot) {
    if(!TrafficDriverPresent(runtime,slot))return false;
    const auto& car=runtime.vehicles[slot];
    return car.ambientDriverSpeechIdentity&&car.ambientDriverSpeechModel<runtime.pedestrianModelStats.size()&&
        runtime.pedestrianModelStats[car.ambientDriverSpeechModel].valid&&
        (car.driverModel==SIZE_MAX||car.driverModel==car.ambientDriverSpeechModel);
}

inline CVector TrafficDriverVoicePosition(const CGame& runtime,size_t slot) {
    const auto& car=runtime.vehicles[slot];
    if(car.driverAim.valid)return car.driverAim.head;
    return slot<runtime.vehiclePositions.size()?runtime.vehiclePositions[slot]:car.driverSpeechPosition;
}

inline uint64_t RemoteSpeechIdentity(uint32_t life) {
    return (uint64_t(1)<<63) | life;
}

inline void EnsureCharacterSpeechIdentities(CGame& runtime,CScriptWorld& world) {
    for(size_t slot=0;slot<runtime.vehicles.size();++slot) {
        auto& car=runtime.vehicles[slot];
        if(car.ambientDriverSpeechIdentity&&!TrafficDriverSpeechAlive(runtime,slot)) {
            car.ambientDriverSpeechIdentity=0;
            car.ambientDriverSpeechModel=SIZE_MAX;
        }
    }
    for(auto& ped:runtime.pedestrians)
        if(!ped.speechIdentity)ped.speechIdentity=NewCharacterSpeechIdentity();
    for(auto& entry:world.missionCharacters)
        if(!entry.second.speechIdentity)entry.second.speechIdentity=NewCharacterSpeechIdentity();
}
inline void StampCharacterSoundEvent(CGame& runtime,CSoundEvent& event) {
    if(event.speaker<=-3) {
        const size_t slot=TrafficDriverSlot(event.speaker);
        if(TrafficDriverSpeechAlive(runtime,slot))
            event.speakerIdentity=runtime.vehicles[slot].ambientDriverSpeechIdentity;
    } else if(event.speaker<0)event.speakerIdentity=PlayerSpeechIdentity;
    else if(size_t(event.speaker)<runtime.pedestrians.size()) {
        auto& ped=runtime.pedestrians[size_t(event.speaker)];
        if(!ped.speechIdentity)ped.speechIdentity=NewCharacterSpeechIdentity();
        event.speakerIdentity=ped.speechIdentity;
    } else if(runtime.missionEnvironment) {
        const auto found=runtime.missionEnvironment->missionCharacters.find(event.speaker-int(runtime.pedestrians.size()));
        if(found!=runtime.missionEnvironment->missionCharacters.end()) {
            auto& ped=found->second;
            if(!ped.speechIdentity)ped.speechIdentity=NewCharacterSpeechIdentity();
            event.speakerIdentity=ped.speechIdentity;
        }
    }
}
inline bool QueueGrappleVoice(CGame& runtime,int speaker,
    const CVector& position,eSound cue) {
    const bool stop=cue==eSound::GrappleScreamStop;
    const bool groan=cue==eSound::GrappleDeathGroan;
    auto* world=runtime.missionEnvironment;
    if(speaker< -1)return false;
    // # An impact can kill the victim or disable new speech before the cutoff.
    if(!stop&&(!runtime.sounds||(world&&!world->audioSubsystemEnabled)))return false;
    if(speaker==-1) {
        if(!stop&&(groan||runtime.health<=0||runtime.wastedActive||(world&&!world->playerSpeechEnabled)))return false;
    } else if(size_t(speaker)<runtime.pedestrians.size()) {
        const auto& ped=runtime.pedestrians[size_t(speaker)];
        if(ped.scriptHandle>=0)speaker=int(runtime.pedestrians.size())+ped.scriptHandle;
        else if(!stop&&((ped.health<=0)!=groan||ped.zombie.active))return false;
    }
    if(!stop&&speaker>=int(runtime.pedestrians.size())) {
        if(!world)return false;
        const auto found=world->missionCharacters.find(speaker-int(runtime.pedestrians.size()));
        if(found==world->missionCharacters.end())return false;
        const auto& ped=found->second;
        const bool dead=!ped.alive||ped.health<=0;
        if(dead!=groan||(!ped.speechEnabled&&ped.type!=6)||ped.removeFromWorld)return false;
    }
    CSoundEvent event(cue);
    event.speaker=speaker;
    event.position=position;
    event.positioned=true;
    event.fatal=groan;
    StampCharacterSoundEvent(runtime,event);
    if(!event.speakerIdentity)return false;
    runtime.soundEvents.push_back(event);
    return true;
}

inline bool QueueGrappleScream(CGame& runtime,int speaker,
    const CVector& position) {
    return QueueGrappleVoice(runtime,speaker,position,eSound::GrappleScream);
}

inline bool StopGrappleScream(CGame& runtime,int speaker,
    const CVector& position) {
    return QueueGrappleVoice(runtime,speaker,position,eSound::GrappleScreamStop);
}

inline bool QueueGrappleDeathGroan(CGame& runtime,int speaker,
    const CVector& position) {
    return QueueGrappleVoice(runtime,speaker,position,eSound::GrappleDeathGroan);
}

inline void RequestWeaponHitSpeech(CGame& runtime,int speaker,
    const CVector& position,int32_t weapon) {
    if(speaker==-1&&runtime.ignoresRiderFireDamage(0,weapon))return;
    CSoundEvent impact(eSound::Damage);
    impact.speaker=speaker;impact.position=position;impact.positioned=true;
    impact.weapon=weapon;impact.nativeSpeech=int(eSpeechEvent::Pain);
    StampCharacterSoundEvent(runtime,impact);
    for(const auto& event:runtime.soundEvents)
        if(event.severedHeadVoice && impact.speakerIdentity==event.speakerIdentity)return;
    runtime.soundEvents.push_back(impact);
}

inline bool QueueDismembermentScream(CGame& runtime,int speaker,
    const CVector& position,int32_t weapon=-1,uint64_t speakerIdentity=0,uint8_t removedMask=0) {
    CSoundEvent scream(eSound::DismembermentScream);
    scream.speaker=speaker;scream.position=position;scream.positioned=true;
    scream.weapon=weapon;scream.fatal=true;
    scream.severedHeadVoice=runtime.advancedSaAnimations() &&
        (removedMask & VcsDismemberment::maskForPiece(6));
    scream.severedVoiceTime=runtime.elapsed;
    StampCharacterSoundEvent(runtime,scream);
    if(speakerIdentity)scream.speakerIdentity=speakerIdentity;
    else if(speaker < -1)scream.speakerIdentity=UINT64_MAX;
    uint16_t model=0;
    unsigned variant=0;
    int32_t profile=-1;
    const CVector* head=speaker==-1 && runtime.playerHeadValid?&runtime.playerHead:nullptr;
    bool speechEnabled=speaker!=-1 || !runtime.missionEnvironment || runtime.missionEnvironment->playerSpeechEnabled;
    bool shattered=speaker==-2?runtime.remoteDismemberment.shatteredHead:
        speaker==-1 && runtime.playerDismemberment.shatteredHead;
    if(speaker>=0&&size_t(speaker)<runtime.pedestrians.size()) {
        const auto& ped=runtime.pedestrians[size_t(speaker)];
        model=uint16_t(ped.stats.modelId);
        if(scream.severedHeadVoice && !model)speechEnabled=false;
        shattered=ped.dismemberment.shatteredHead;
        if(ped.headValid)head=&ped.head;
        variant=unsigned(scream.speakerIdentity%5);
        scream.femaleVoice=ped.stats.valid&&(ped.stats.pedType==5||ped.stats.pedType==20);
    } else if(speaker>=0&&runtime.missionEnvironment) {
        const auto found=runtime.missionEnvironment->missionCharacters.find(
            speaker-int(runtime.pedestrians.size()));
        if(found!=runtime.missionEnvironment->missionCharacters.end()) {
            const auto& ped=found->second;
            speechEnabled=ped.speechEnabled;
            const auto combat=runtime.missionCombat.find(found->first);
            if(combat!=runtime.missionCombat.end()) {
                shattered=combat->second.dismemberment.shatteredHead;
                if(combat->second.anchorsValid)head=&combat->second.head;
            }
            model=uint16_t(ped.model);
            scream.femaleVoice=ped.type==5||ped.type==20;
            if(ped.type==0&&runtime.missionEnvironment->resolvePedStats) {
                CPedStats stats;
                if(runtime.missionEnvironment->resolvePedStats(ped.model,-1,stats)&&stats.valid)
                    scream.femaleVoice=stats.pedType==5||stats.pedType==20;
            }
            if(ped.creationSource==2&&ped.type!=0)profile=ped.speechProfile;
        }
    }
    scream.severedHeadCrack=scream.severedHeadVoice && shattered;
    if(!speechEnabled && !scream.severedHeadCrack)return false;
    if(scream.severedHeadVoice) {
        if(!scream.speakerIdentity)return false;
        for(const auto& event:runtime.soundEvents)
            if(event.severedHeadVoice && event.speakerIdentity==scream.speakerIdentity)return false;
        scream.severedVoiceModel=model;
        scream.position={position.x,position.y,position.z+1.6f};
        if(head && std::hypot(head->x-position.x,head->y-position.y,head->z-position.z)<3.0f)
            scream.position=*head;
    }
    const CSpeechRange* range=nullptr;
    {
        const auto nativeRange=[&](eSpeechEvent event) {
            return profile>0?VcsSpeechProfileRange(profile,uint16_t(event)):
                VcsSpeechRange(model,uint16_t(event),variant);
        };
        if(!scream.severedHeadVoice)range=nativeRange(eSpeechEvent::Burning);
        if(!range||!range->count)range=nativeRange(eSpeechEvent::Death);
    }
    if(range && speechEnabled) {scream.nativeVoiceFirst=range->first;scream.nativeVoiceCount=range->count;}
    runtime.soundEvents.erase(std::remove_if(runtime.soundEvents.begin(),runtime.soundEvents.end(),
        [&](const auto& event) {
            const bool sameSpeaker=scream.speakerIdentity?event.speakerIdentity==scream.speakerIdentity:
                event.speaker==speaker;
            return sameSpeaker&&event.type==eSound::Damage&&event.nativePedAudioEvent<0;
        }),runtime.soundEvents.end());
    runtime.soundEvents.push_back(scream);
    return true;
}

inline void QueuePlayerDeathSounds(CGame& runtime) {
    if(runtime.alexiaBurnSeconds>0.0f) {
        if(runtime.sounds&&!runtime.alexiaDeathScreamPlayed) {
            runtime.alexiaDeathScreamPlayed=true;
            QueueDismembermentScream(runtime,-1,runtime.playerPosition);
        }
        return;
    }
    if(runtime.playerDismemberment.removedMask)return;
    const bool vcs=runtime.crime.vcs;
    if(runtime.occupiedVehicle>=0&&size_t(runtime.occupiedVehicle)<runtime.vehicles.size()&&
        !runtime.playerWater.drowning&&!runtime.vehicles[size_t(runtime.occupiedVehicle)].water.engineFlooded) {
        CSoundEvent crunch(eSound::Damage);
        crunch.nativePedAudioEvent=205;
        crunch.position=runtime.playerPosition;crunch.positioned=true;crunch.fatal=true;
        StampCharacterSoundEvent(runtime,crunch);
        runtime.soundEvents.push_back(crunch);
    }
    CSoundEvent speech(eSound::Damage);
    speech.nativeSpeech=0x67;
    speech.fatal=true;
    StampCharacterSoundEvent(runtime,speech);
    runtime.soundEvents.push_back(speech);
    uint16_t flags=0;
    const bool suppressed=runtime.reactionBindings.associationFlags&&
        runtime.reactionBindings.associationFlags(runtime.playerDeath.animation,0,flags)&&(flags&0x800u);
    if(!suppressed&&!runtime.playerInfectedEncounter.suppressBiteGroan) {
        speech.nativeSpeech=0x66;
        runtime.soundEvents.push_back(speech);
    }
}

inline void QueuePedLandingSound(CGame& runtime,int speaker,
    const CVector& position,uint8_t surface,int nativeEvent=35,
    bool requestSpeech=false) {
    CSoundEvent landing(eSound::Land);
    landing.speaker=speaker;
    landing.position=position;
    landing.positioned=true;
    landing.surface=surface;
    {
        landing.nativePedAudioEvent=nativeEvent==36?36:35;
        if(speaker<0)landing.nativePedMoveState=uint8_t(runtime.playerSprint.movementState);
        else if(runtime.missionEnvironment&&size_t(speaker)>=runtime.pedestrians.size()) {
            const auto character=runtime.missionEnvironment->missionCharacters.find(
                speaker-int(runtime.pedestrians.size()));
            if(character!=runtime.missionEnvironment->missionCharacters.end())
                landing.nativePedMoveState=character->second.movementState;
        }
    }
    StampCharacterSoundEvent(runtime,landing);
    runtime.soundEvents.push_back(landing);
    if(requestSpeech) {
        CSoundEvent speech=landing;
        speech.nativeSpeech=0x69;
        speech.nativePedAudioEvent=-1;
        runtime.soundEvents.push_back(speech);
    }
}

inline void QueuePedFootstepSound(CGame& runtime,int speaker,
    const CVector& position,uint8_t surface,unsigned foot,uint8_t movementState) {
    if(foot<1||foot>2)return;
    CSoundEvent step(eSound::Footstep);
    step.speaker=speaker;
    step.position=position;
    step.positioned=true;
    step.surface=surface;
    step.nativePedAudioEvent=32+int(foot);
    step.nativePedMoveState=movementState;
    StampCharacterSoundEvent(runtime,step);
    runtime.soundEvents.push_back(step);
}

inline bool PlayerLocomotionSoundAllowed(const CGame& runtime) {
    return runtime.health>0&&runtime.grounded&&!runtime.jumpLaunching&&runtime.landingTime<=0&&
        !runtime.playerWater.active&&runtime.debugMovement==eDebugMovement::Walking&&
        runtime.occupiedVehicle<0&&
        (runtime.vehicleAction==CGame::VehicleAction::None||
         VehicleApproachLocomotion(runtime.vehicleAction,
             runtime.vehicleTransitionPrepared,runtime.vehiclePhase.phase));
}

inline unsigned QueuePlayerLocomotionSound(CGame& runtime,
    const CVector& position,float phase,float phaseAdvance,float duration) {
    if(!PlayerLocomotionSoundAllowed(runtime)||
        runtime.playerStats.statIndex==39)return 0;
    const unsigned foot=VcsFootstepCrossing(phase*duration,phaseAdvance*duration,duration);
    QueuePedFootstepSound(runtime,-1,position,runtime.groundSurface,foot,
        uint8_t(runtime.playerSprint.movementState));
    return foot;
}
