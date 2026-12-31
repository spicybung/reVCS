// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static CSpeechPose SpeakerPose(uint64_t, const std::shared_ptr<CGameAudioTicket>&) {
    return {};
}

static CSpeechPose VoicePose(size_t slot) {
    if(slot>=gSpeechIdentities.size()||slot>=gSpeechTickets.size())return {};
    return SpeakerPose(gSpeechIdentities[slot],gSpeechTickets[slot]);
}

static CSpeechPose MissionVoicePose(int32_t handle) {
    const auto id=gMissionSpeechIdentities.find(handle);
    if(id==gMissionSpeechIdentities.end())return {};
    const auto voice=gMissionSpeechTickets.find(handle);
    return SpeakerPose(id->second,voice==gMissionSpeechTickets.end()?nullptr:voice->second);
}

static void clearVcsPendingCharacterSpeech() {
    for(auto& state:gSpeechStates) {
        state.queue.pending=NoCharacterSpeech;state.pendingAudioSample=-1;
    }
    for(auto& entry:gMissionSpeechStates) {
        entry.second.queue.pending=NoCharacterSpeech;entry.second.pendingAudioSample=-1;
    }
}

static void ensureVcsCharacterSpeechStorage() {
    EnsureCharacterSpeechIdentities(gRuntime,gMissionEnvironment);
    const size_t firstCar=gRuntime.pedestrians.size()+1;
    const size_t required=firstCar+gRuntime.vehicles.size();
    std::vector<uint64_t> identities(required);
    identities[0]=PlayerSpeechIdentity;
    for(size_t index=0;index<gRuntime.pedestrians.size();++index) {
        const auto actor=ResolveCharacterSpeechActor(gRuntime,gMissionEnvironment,
            gNativePedestrians,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},int(index));
        if(actor.valid)identities[index+1]=actor.identity;
    }
    for(size_t slot=0;slot<gRuntime.vehicles.size();++slot)
        identities[firstCar+slot]=gRuntime.vehicles[slot].ambientDriverSpeechIdentity;
    std::map<int32_t,uint64_t> missionIdentities;
    for(const auto& entry:gMissionEnvironment.missionCharacters) {
        const auto actor=ResolveCharacterSpeechActor(gRuntime,gMissionEnvironment,
            gNativePedestrians,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},
            int(gRuntime.pedestrians.size())+entry.first);
        if(actor.valid)missionIdentities.emplace(entry.first,actor.identity);
    }
    if(identities==gSpeechIdentities&&missionIdentities==gMissionSpeechIdentities&&
        gSpeechStates.size()==required&&gSpeechTickets.size()==required)return;
    struct StoredSpeech {
        CCharacterSpeechState state;
        std::shared_ptr<CGameAudioTicket> ticket;
    };
    std::map<uint64_t,StoredSpeech> retained;
    const auto preserve=[&](uint64_t identity,CCharacterSpeechState state,
        std::shared_ptr<CGameAudioTicket> ticket) {
        if(!identity) {if(ticket)ticket->cancelled=true;return;}
        const auto found=retained.find(identity);
        if(found==retained.end())retained.emplace(identity,StoredSpeech{std::move(state),std::move(ticket)});
        else if(ticket&&ticket!=found->second.ticket)ticket->cancelled=true;
    };
    for(size_t index=0;index<gSpeechStates.size();++index)
        preserve(index<gSpeechIdentities.size()?gSpeechIdentities[index]:0,
            std::move(gSpeechStates[index]),
            index<gSpeechTickets.size()?std::move(gSpeechTickets[index]):nullptr);
    for(size_t index=gSpeechStates.size();index<gSpeechTickets.size();++index)
        if(gSpeechTickets[index])gSpeechTickets[index]->cancelled=true;
    for(auto& entry:gMissionSpeechStates) {
        const auto identity=gMissionSpeechIdentities.find(entry.first);
        const auto ticket=gMissionSpeechTickets.find(entry.first);
        preserve(identity==gMissionSpeechIdentities.end()?0:identity->second,
            std::move(entry.second),ticket==gMissionSpeechTickets.end()?nullptr:std::move(ticket->second));
    }
    for(auto& entry:gMissionSpeechTickets)
        if(entry.second)entry.second->cancelled=true;
    gSpeechStates.assign(required,{});
    gSpeechTickets.assign(required,{});
    gMissionSpeechStates.clear();gMissionSpeechTickets.clear();
    for(size_t index=0;index<identities.size();++index) {
        const auto found=retained.find(identities[index]);
        if(found==retained.end())continue;
        gSpeechStates[index]=std::move(found->second.state);
        gSpeechTickets[index]=std::move(found->second.ticket);
        retained.erase(found);
    }
    for(const auto& entry:missionIdentities) {
        const auto found=retained.find(entry.second);
        if(found==retained.end())continue;
        gMissionSpeechStates.emplace(entry.first,std::move(found->second.state));
        if(found->second.ticket)gMissionSpeechTickets.emplace(entry.first,std::move(found->second.ticket));
        retained.erase(found);
    }
    for(auto& entry:retained)if(entry.second.ticket)entry.second.ticket->cancelled=true;
    gSpeechIdentities=std::move(identities);
    gMissionSpeechIdentities=std::move(missionIdentities);

}

static void interruptVcsCharacterSpeech(uint64_t identity) {
    if(!identity||identity==UINT64_MAX)return;
    for(size_t index=0;index<gSpeechIdentities.size();++index) {
        if(gSpeechIdentities[index]!=identity)continue;
        if(index<gSpeechStates.size())gSpeechStates[index]={};
        if(index<gSpeechTickets.size()&&gSpeechTickets[index]) {
            gSpeechTickets[index]->cancelled=true;
            gSpeechTickets[index].reset();
        }
    }
    for(const auto& entry:gMissionSpeechIdentities) {
        if(entry.second!=identity)continue;
        gMissionSpeechStates.erase(entry.first);
        const auto ticket=gMissionSpeechTickets.find(entry.first);
        if(ticket!=gMissionSpeechTickets.end()) {
            if(ticket->second)ticket->second->cancelled=true;
            gMissionSpeechTickets.erase(ticket);
        }
    }
}

static size_t AmbientSpeechSlot(int speaker) {
    if(speaker<=-3)return 1+gRuntime.pedestrians.size()+TrafficDriverSlot(speaker);
    return size_t(speaker+1);
}

static bool playVcsNativeSpeech(int speaker,uint16_t event,uint64_t expectedIdentity=0) {
    if((gSpeechBank.empty())||gRuntime.paused||
        gRuntime.pauseMenu||gDebugMenuOpen||gCutsceneActive||
        gMissionEnvironment.cutscene.playing)return false;
    ensureVcsCharacterSpeechStorage();
    const auto actor=ResolveCharacterSpeechActor(gRuntime,gMissionEnvironment,
        gNativePedestrians,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},speaker,expectedIdentity);
    if(!actor.valid || !CharacterVoiceAvailable(gMissionVm.vcs,actor.enabled,actor.alive,event))return false;
    if(CarjackSpeechEvent(gMissionVm.vcs,event)&&(!actor.alive||
        !gMissionEnvironment.audioSubsystemEnabled||
        (gMissionEnvironment.vcsAudioServiceSuppressed)))return false;
    auto& state=actor.mission?gMissionSpeechStates[actor.handle]:
        gSpeechStates[AmbientSpeechSlot(actor.speaker)];
    return QueueVcsCharacterSpeech(state.queue,event,
        gMissionEnvironment.gameMilliseconds,actor.position.z,gCamera.eye.z,
        gCharacterSpeechCamera.averageDisplacement,
        []{return gCharacterSpeechGlobal.nextRandom();});
}

static void serviceVcsCharacterSpeech() {
    static CVcsSpeechAudio nativeSpeechAudio;
    if((gSpeechBank.empty())||gRuntime.paused||
        gRuntime.pauseMenu||gDebugMenuOpen||gCutsceneActive||
        gMissionEnvironment.cutscene.playing)return;
    ensureVcsCharacterSpeechStorage();
    bool servicedNativeComment=false;
    const auto service=[&](int speaker) {
        const auto actor=ResolveCharacterSpeechActor(gRuntime,gMissionEnvironment,
            gNativePedestrians,{gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ},speaker);
        if(!actor.valid)return;
        const bool burning=CharacterHasActiveFire(gRuntime,gMissionEnvironment,
            gDtzArchive.nativeWorld(),actor);
        if(actor.mission&&!burning&&!gMissionSpeechStates.count(actor.handle))return;
        auto& state=actor.mission?gMissionSpeechStates[actor.handle]:
            gSpeechStates[AmbientSpeechSlot(speaker)];
        auto& ticket=actor.mission?gMissionSpeechTickets[actor.handle]:
            gSpeechTickets[AmbientSpeechSlot(speaker)];
        if(ticket && !ticket->finished &&
            !CharacterVoiceAvailable(gMissionVm.vcs,actor.enabled,actor.alive,state.pendingAudioEvent))
            ticket->cancelled=true;
        const uint16_t pendingEvent=state.pendingAudioSample>=0?state.pendingAudioEvent:
            state.queue.pending;
        if(!CharacterVoiceAvailable(gMissionVm.vcs,actor.enabled,actor.alive,pendingEvent)) {
            state.pendingAudioSample=-1;
            state.queue.pending=NoCharacterSpeech;
            return;
        }
        if(state.pendingAudioSample>=0) {
            if(!ticket||ticket->failed||ticket->cancelled)state.pendingAudioSample=-1;
            else if(ticket->loaded&&!gMissionEnvironment.vcsAudioServiceSuppressed) {
                if(servicedNativeComment)return;
                servicedNativeComment=true;
                float pitch=1;
                const bool accepted=nativeSpeechAudio.admit(state.pendingAudioSample,state.pendingAudioEvent,
                        state.pendingAudioFrequency,true,false,gVcsAudioRandom,pitch);
                state.pendingAudioSample=-1;
                if(accepted) {
                    ticket->trackSpeech=true;
                    ticket->victorVoice=actor.player;
                    ticket->characterVoice=true;
                    ticket->pitch=pitch;
                    ticket->requested=true;
                }
                else ticket->cancelled=true;
            }
            return;
        }
        CCharacterSpeechService context;
        context.player=actor.player;context.burning=burning;
        context.suppressedAnimation=actor.suppressedAnimation;
        const int admitted=ServiceVcsCharacterSpeech(state.queue,gCharacterSpeechGlobal,
                gMissionEnvironment.gameMilliseconds,context,
                []{return gCharacterSpeechGlobal.nextRandom();});
        if(admitted<0)return;
        if(!CharacterVoiceAvailable(gMissionVm.vcs,actor.enabled,actor.alive,uint16_t(admitted)))return;
        const auto* range=CharacterSpeechRange(actor,uint16_t(admitted));
        if(!range||!range->count)return;
        if(actor.player&&!state.admitPlayerSpeech(gMissionVm.vcs,uint16_t(admitted)))return;
        const float gain=actor.player?1.0f:std::clamp(1-GameAudioDistance(actor.position)/50.0f,0.0f,1.0f);
        if(gain<.02f)return;
        const int sample=state.choose(*range,gCharacterSpeechGlobal.nextRandom());
        if(sample<0)return;
        const auto* nativeSample=gNativeAudio.vcsSample(2,size_t(sample),gDtzArchive.isPsp());
        const bool blocked=nativeSpeechAudio.blocked(sample,uint16_t(admitted));
        if(!nativeSample||!nativeSample->frequency||blocked)return;
        if(ticket)ticket->cancelled=true;
        ticket=gGameAudio.submit(nativeSample->bankPath,nativeSample->slot,true,
            gain*gSfxVolume,false,false,actor.player,eFrontendAmbience::None,true,0,
            std::nullopt,actor.player?std::nullopt:std::optional<float>(GameAudioBalance(actor.position)));
        state.pendingAudioSample=sample;state.pendingAudioEvent=uint16_t(admitted);
        state.pendingAudioFrequency=nativeSample->frequency;
    };
    service(-1);
    for(size_t index=0;index<gRuntime.pedestrians.size();++index)service(int(index));
    for(size_t slot=0;slot<gRuntime.vehicles.size();++slot)
        if(gRuntime.vehicles[slot].ambientDriverSpeechIdentity)service(TrafficDriverSpeaker(slot));
    for(const auto& entry:gMissionEnvironment.missionCharacters)
        service(int(gRuntime.pedestrians.size())+entry.first);
}

static void updateVcsSpeechTickets() {
    if(!gSpeechBank.empty())ensureVcsCharacterSpeechStorage();
    const bool paused=gRuntime.paused||gRuntime.pauseMenu||gDebugMenuOpen;
    for(auto& ticket:gSpeechTickets)if(ticket) {
        ticket->paused=paused;
        if(ticket->failed)gSoundStatus="Pedestrian/player speech: "+ticket->diagnostic;
    }
    for(auto& entry:gMissionSpeechTickets)if(entry.second) {
        entry.second->paused=paused;
        if(entry.second->failed)gSoundStatus="Mission pedestrian speech: "+entry.second->diagnostic;
    }
    if(!gSpeechTickets.empty()&&gSpeechTickets[0])
        gSpeechTickets[0]->gain=gSfxVolume;
    const auto updatePosition=[](auto& ticket,const CVector& position) {
        ticket->gain=std::clamp(1-GameAudioDistance(position)/50.0f,0.0f,1.0f)*gSfxVolume;
        ticket->balance=GameAudioBalance(position);
    };
    for(size_t index=1;index<gSpeechTickets.size();++index) {
        if(!gSpeechTickets[index]||gSpeechTickets[index]->finished)continue;
        const size_t actor=index-1;
        if(actor<gRuntime.pedestrians.size()) {
            if(actor<gNativePedestrians.size())updatePosition(gSpeechTickets[index],gNativePedestrians[actor].position);
        } else {
            const size_t slot=actor-gRuntime.pedestrians.size();
            if(TrafficDriverSpeechAlive(gRuntime,slot))
                updatePosition(gSpeechTickets[index],TrafficDriverVoicePosition(gRuntime,slot));
        }
    }
    for(auto it=gMissionSpeechTickets.begin();it!=gMissionSpeechTickets.end();) {
        const auto actor=gMissionEnvironment.missionCharacters.find(it->first);
        if(actor==gMissionEnvironment.missionCharacters.end()) {
            if(it->second)it->second->cancelled=true;
            gMissionSpeechStates.erase(it->first);
            it=gMissionSpeechTickets.erase(it);
            continue;
        }
        if(it->second&&!it->second->finished) {
            updatePosition(it->second,MissionSpeechPosition(gRuntime,gMissionEnvironment,
                actor->first,actor->second));
        }
        ++it;
    }

}
