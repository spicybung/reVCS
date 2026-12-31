// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "CharacterSpeechHost.h"
#include "NativeAudio.h"
#include "src/core/Game.h"

inline bool GrappleVoiceCue(eSound cue) {
    return cue==eSound::GrappleScream||cue==eSound::GrappleDeathGroan;
}

template<class Voice>
bool GrappleVoiceMatches(const Voice& voice,uint64_t identity) {
    return identity&&voice.grappleScream&&voice.reactionSpeaker==identity;
}

inline const CNativeSoundSample* ResolveGrappleScream(
    const CNativeAudioCatalog& catalog,const CGame& runtime,
    const CScriptWorld& world,const std::vector<CTrafficActor>& pedestrians,
    const CSoundEvent& event,bool psp,uint32_t variation) {
    if((!GrappleVoiceCue(event.type)||!event.speakerIdentity)||
        !runtime.sounds||runtime.paused||runtime.pauseMenu||world.cutscene.playing||
        !world.audioSubsystemEnabled||world.vcsAudioServiceSuppressed)return nullptr;
    auto actor=ResolveCharacterSpeechActor(runtime,world,pedestrians,runtime.playerPosition,
        event.speaker,event.speakerIdentity);
    const bool groan=event.type==eSound::GrappleDeathGroan;
    if(actor.identity!=event.speakerIdentity||actor.speaker < -1)return nullptr;
    const bool officer=actor.speaker>=0&&(actor.mission?
        world.missionCharacters.at(actor.handle).type==6:
        runtime.pedestrians[size_t(actor.speaker)].isPolice(true));
    if(!actor.enabled&&!officer)return nullptr;
    if(groan) {
        if(actor.player||actor.alive)return nullptr;
        // # The burst removes the head before audio service. Only this impact cue may use the dead victim's retained voice profile after that change.
        actor.valid=actor.model!=0||actor.profile>0;
    } else if(!actor.alive)return nullptr;
    // # Model zero is Vic's dispatch row. A model-less NPC needs the type fallback.
    if(!actor.player&&!actor.model&&actor.profile<=0)actor.valid=false;
    const auto available=[&](const CSpeechRange* range)->const CNativeSoundSample* {
        if(!range||!range->count)return nullptr;
        for(uint32_t offset=0;offset<range->count;++offset) {
            const auto slot=range->first+(variation+offset)%range->count;
            const auto* sample=catalog.vcsSample(2,slot,psp);
            if(sample&&sample->frequency&&!sample->bankPath.empty())return sample;
        }
        return nullptr;
    };
    const auto choose=[&](int fallback)->const CNativeSoundSample* {
        const auto resolve=[&](eSpeechEvent cue) {
            return available(fallback?VcsSpeechProfileRange(fallback,uint16_t(cue)):
                CharacterSpeechRange(actor,uint16_t(cue)));
        };
        if(groan)return resolve(eSpeechEvent::Death);
        if(const auto* scream=resolve(eSpeechEvent::Burning))return scream;
        return resolve(eSpeechEvent::Pain);
    };
    if(const auto* own=choose(0))return own;
    if(officer) {
        if(actor.profile>0&&actor.model) {
            actor.profile=-1;
            if(const auto* policeVoice=choose(0))return policeVoice;
        }
        return choose(2);
    }
    // # Preserve other explicit script profiles, including deliberately silent actors.
    if(actor.player||actor.profile>0)return nullptr;
    int type=0;
    if(actor.mission) {
        const auto& ped=world.missionCharacters.at(actor.handle);
        type=ped.type;
        CPedStats stats;
        if(!type&&world.resolvePedStats&&world.resolvePedStats(ped.model,-1,stats)&&stats.valid)
            type=stats.pedType;
    } else type=runtime.pedestrians[size_t(actor.speaker)].stats.pedType;
    if(!type)return nullptr;
    return choose(type==5||type==20?19:2);
}

inline float GrappleScreamGain(int speaker,float distance) {
    return speaker==-1?1.f:std::clamp(1.f-distance/50.f,0.f,1.f);
}
