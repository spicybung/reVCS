// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AudioRandom.h"

#include <cstdint>

struct CVcsSuspensionSound {
    bool admitted=false;
    int32_t sample=-1;
    int32_t frequency=0;
    int32_t volume=0;
    int32_t priority=0;
    float range=0;
};

inline CVcsSuspensionSound VcsSuspensionSound(
    uint16_t event, CVcsAudioRandom& random) {
    if(event!=20&&event!=21)return {};
    const int32_t baseFrequency=event==20?15600:13118;
    CVcsSuspensionSound sound;
    sound.admitted=true;
    sound.sample=270;
    sound.frequency=baseFrequency+random.displacement(uint32_t(baseFrequency)>>3);
    sound.volume=55+int32_t(random.words[0]%15);
    sound.priority=51;
    sound.range=35;
    return sound;
}
