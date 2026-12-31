// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "NativeAudio.h"
#include "src/control/ScriptSound.h"

// # Original VCS 0x1B66BC..0x1B68A0: distant generic-helicopter rotor layer.
inline const CNativeSoundSample* VcsPoliceHeliDistantSample(
    const CNativeAudioCatalog& catalog,bool psp) {
    if(!psp) {
        const auto* sample=catalog.vcsSample(0,178,false);
        return sample&&sample->key=="sfxheli1wav"?sample:nullptr;
    }
    const CNativeSoundSample* selected=nullptr;
    for(const auto& sample:catalog.samples) {
        if(sample.nativeVcsBank!=0||!sample.psp||sample.key!="sfxheli1wav")continue;
        if(selected)return nullptr;
        selected=&sample;
    }
    return selected;
}

inline float VcsPoliceHeliDistantGain(float rotorSpeed,float distance) {
    if(!std::isfinite(rotorSpeed)||!std::isfinite(distance)||distance<25.0f)return 0;
    const float rotor=std::clamp(rotorSpeed*4.5454545f,0.0f,1.0f);
    const float nativeVolume=distance<40.0f?(distance-25.0f)*rotor*5.0000005f:rotor*75.0f;
    CScriptSoundDefinition sound;
    sound.positioned=true;sound.range=250.0f;
    sound.volume=float(uint8_t(std::clamp(nativeVolume,0.0f,127.0f)))/127.0f;
    return ScriptSoundGain(sound,distance);
}
