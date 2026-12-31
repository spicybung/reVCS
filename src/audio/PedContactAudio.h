// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeAudio.h"
#include "PedAudio.h"

inline bool IsPedContactSound(const CSoundEvent& event) {
    return event.nativeSpeech<0&&(event.type==eSound::Footstep||
        event.type==eSound::Land);
}

inline const CNativeSoundSample* VcsPedContactSample(
    const CNativeAudioCatalog& catalog,unsigned bank,size_t slot,bool psp) {
    return catalog.vcsSharedSample(bank,slot,psp);
}

struct CPedContactAudio {
    CVcsPedContactSound native;
    const CNativeSoundSample* sample=nullptr;
    float pitch=1;
};

inline CPedContactAudio ResolveVcsPedContactAudio(
    const CNativeAudioCatalog& catalog,const CSoundEvent& event,
    uint8_t playerSurface,bool psp,CVcsAudioRandom& random) {
    CPedContactAudio result;
    if(!IsPedContactSound(event))return result;
    const uint16_t nativeEvent=event.nativePedAudioEvent>=33&&event.nativePedAudioEvent<=36?
        uint16_t(event.nativePedAudioEvent):event.type==eSound::Land?35:33;
    unsigned loadedBank=VcsPedSurfaceAudioBank(playerSurface);
    if(loadedBank&&!VcsPedContactSample(catalog,loadedBank,0,psp))loadedBank=0;
    result.native=PrepareVcsPedContactSound(nativeEvent,event.surface,event.speaker<0,
        loadedBank,random,false,psp);
    result.sample=catalog.vcsSample(result.native.bank,size_t(result.native.sample),psp);
    if(result.sample) {
        FinishVcsPedContactSound(result.native,event.nativePedMoveState,
            result.sample->frequency,random);
        if(result.sample->frequency)
            result.pitch=float(result.native.frequency)/float(result.sample->frequency);
    }
    return result;
}

struct CPlayerDeathAudio {
    const CNativeSoundSample* sample=nullptr;
    int nativeSample=-1;
    uint32_t frequency=0;
    uint8_t volume=0;
    float pitch=1;
};

inline bool IsPlayerDeathSound(const CSoundEvent& event,bool vcs) {
    return event.speaker<0&&event.nativeSpeech<0&&event.nativePedAudioEvent==(205);
}

inline CPlayerDeathAudio ResolvePlayerDeathAudio(
    const CNativeAudioCatalog& catalog,bool vcs,bool psp,
    CVcsAudioRandom& random) {
    CPlayerDeathAudio result;
    result.nativeSample=225;
    result.frequency=uint32_t(16000+random.displacement(6000));
    result.volume=uint8_t(55u+random.words[4]%20u);
    result.sample=catalog.vcsSharedSample(0,size_t(result.nativeSample),psp);
    if(result.sample&&result.sample->frequency)
        result.pitch=float(result.frequency)/float(result.sample->frequency);
    return result;
}

inline float PlayerDeathSoundGain(const CPlayerDeathAudio& sound,float distance) {
    return float(RetailSoundVolume(sound.volume,40.0f,distance))/127.0f;
}
