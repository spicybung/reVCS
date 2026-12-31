// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>

enum class eTrafficLight : uint8_t { Green=0, Amber=1, Red=2, Off=3 };
inline eTrafficLight RetailTrafficLight(unsigned group,uint32_t milliseconds,
    float wind=0,bool forcedGreen=false,[[maybe_unused]] bool vcs=true) {
    if(group!=1&&group!=2)return eTrafficLight::Green;
    if(wind>1.1f||forcedGreen)return eTrafficLight::Green;
    const uint32_t phase=(milliseconds&0x7FFFu)>>1;
    if(group==1)return phase<5000?eTrafficLight::Green:
        phase<6000?eTrafficLight::Amber:eTrafficLight::Red;
    return phase<6000?eTrafficLight::Red:phase<11000?eTrafficLight::Green:
        phase<12000?eTrafficLight::Amber:eTrafficLight::Red;
}
inline eTrafficLight RetailPedestrianLight(uint32_t milliseconds,[[maybe_unused]] bool vcs=true) {
    const uint32_t phase=(milliseconds&0x7FFFu)>>1;
    return phase<12000?eTrafficLight::Red:
        phase<15384?eTrafficLight::Green:eTrafficLight::Amber;
}
inline eTrafficLight RetailTrafficLightDisplay(unsigned group,uint32_t milliseconds,
    float wind=0,bool forcedGreen=false,bool vcs=true) {
    if(wind>1.1f)return milliseconds&0x400u?eTrafficLight::Off:eTrafficLight::Amber;
    return RetailTrafficLight(group,milliseconds,wind,forcedGreen,vcs);
}
