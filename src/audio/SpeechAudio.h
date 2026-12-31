// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AudioRandom.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

// # SLUS 1C3050: ten most recently admitted comment samples share one ring.
struct CVcsSpeechAudio {
    std::array<int32_t,10> recent{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
    std::size_t cursor=0;
    bool blocked(int32_t sample,uint16_t event) const {
        const bool bypass=event>=0x67&&event<=0x69;
        return !bypass&&std::find(recent.begin(),recent.end(),sample)!=recent.end();
    }
    bool admit(int32_t sample,uint16_t event,uint32_t frequency,bool ready,bool suppressed,
        CVcsAudioRandom& random,float& pitch) {
        if(sample<0||!frequency||!ready||suppressed||blocked(sample,event))return false;
        const int32_t adjusted=int32_t(frequency)+random.displacement(750);
        pitch=float(adjusted)/float(frequency);
        if(!(event>=0x67&&event<=0x69)) {
            recent[cursor]=sample;cursor=(cursor+1)%recent.size();
        }
        return true;
    }
};

