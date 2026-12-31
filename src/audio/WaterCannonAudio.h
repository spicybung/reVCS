// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeAudio.h"
#include "src/control/ScriptSound.h"

// # VCS PS2 0x1C3B70 services the three water-cannon slots. The hose voice uses SFX0 sample 179, 15591 Hz, volume 100 and a sixty-unit range.
inline const CNativeSoundSample* VcsWaterCannonSample(
    const CNativeAudioCatalog& catalog,bool psp) {
    if(!psp) {
        const auto* sample=catalog.vcsSample(0,179,false);
        return sample&&sample->key=="hose"?sample:nullptr;
    }
    const CNativeSoundSample* selected=nullptr;
    for(const auto& sample:catalog.samples) {
        if(sample.nativeVcsBank!=0||!sample.psp||sample.key!="hose")continue;
        if(selected)return nullptr;
        selected=&sample;
    }
    return selected;
}

inline float VcsWaterCannonGain(float distance) {
    CScriptSoundDefinition sound;
    sound.positioned=true;sound.range=60.0f;sound.volume=100.0f/127.0f;
    return ScriptSoundGain(sound,distance);
}

inline float VcsWaterCannonPitch(uint32_t sampleFrequency) {
    return sampleFrequency?15591.0f/float(sampleFrequency):1.0f;
}
