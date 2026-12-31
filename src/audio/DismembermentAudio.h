// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeAudio.h"
#include "src/control/ScriptSound.h"

inline const CNativeSoundSample* ResolveDismembermentScream(
    const CNativeAudioCatalog& catalog,const CSoundEvent& event,
    bool vcs,bool psp,uint32_t variation) {
    if(event.type!=eSound::DismembermentScream)return nullptr;
    const auto compatible=[&](const CNativeSoundSample* sample) {
        return sample&&sample->frequency&&sample->psp==psp;
    };
    for(uint32_t offset=0;offset<event.nativeVoiceCount;++offset) {
        const uint32_t sample=event.nativeVoiceFirst+(variation+offset)%event.nativeVoiceCount;
        const auto* native=catalog.vcsSample(2,sample,psp);
        if(compatible(native))return native;
    }
    if(event.severedHeadVoice)return nullptr;
    const auto available=[&](std::vector<const CNativeSoundSample*> samples) {
        samples.erase(std::remove_if(samples.begin(),samples.end(),
            [&](const auto* sample) {return !compatible(sample);}),samples.end());
        return samples;
    };
    const std::string gender=event.femaleVoice?"female":"male";
    auto reactions=available(catalog.matching({gender+"painonf",gender+"onfire",gender+"burn",
        gender+"scream",gender+"intensepain"},int(psp)));
    if(reactions.empty())reactions=available(catalog.characterReaction(event.femaleVoice,true,int(psp)));
    if(reactions.empty())reactions=available(catalog.characterReaction(event.femaleVoice,false,int(psp)));
    if(reactions.empty())return nullptr;
    return reactions[variation%reactions.size()];
}

inline float DismembermentScreamGain(float distance) {
    return std::clamp(1.0f-distance/60.0f,0.0f,1.0f);
}

inline const CNativeSoundSample* ResolveHeadCrack(
    const CNativeAudioCatalog& catalog,bool vcs,bool psp) {
    const auto box=VcsScriptSound(81);
    return catalog.vcsSharedSample(box.bank,size_t(box.sample),psp);
}
