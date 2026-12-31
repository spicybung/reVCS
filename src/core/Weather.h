// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/renderer/Timecycle.h"
#include <cstddef>
#include <vector>

namespace VcsWeather {

inline int weatherAt(const std::vector<uint8_t>& dtz,uint8_t index) {
    constexpr std::size_t header=0xac;
    if(dtz.size()<header+4)return -1;
    const uint32_t start=uint32_t(dtz[header])|(uint32_t(dtz[header+1])<<8)|
        (uint32_t(dtz[header+2])<<16)|(uint32_t(dtz[header+3])<<24);
    if(start<0x100||uint64_t(start)+256*2>dtz.size())return -1;
    const std::size_t entry=std::size_t(start)+2u*index;
    const int weather=dtz[entry]|(int(dtz[entry+1])<<8);
    return weather<=7?weather:-1;
}

inline float rainFor(int currentWeather) {
    // # Both CWeather updates clamp their two wet-weather timer phases to this floor.
    return currentWeather==2||currentWeather==5?.5f:0.0f;
}

template<class World>
void advance(World& world,bool halloween=false) {
    if(!world.vcsWeatherDtz)return;
    auto& state=world.weatherState;
    const float fraction=VcsClockFraction(ClockParts(world.hour),world.vcsWeatherPsp);
    if(fraction<state.interpolation) {
        state.previous=state.current;
        if(world.forcedWeather>=0)state.current=int16_t(world.forcedWeather);
        else {
            const uint8_t next=uint8_t(world.vcsWeatherListIndex+1u);
            const int weather=weatherAt(*world.vcsWeatherDtz,next);
            if(weather>=0) {
                world.vcsWeatherListIndex=next;
                constexpr int hurricane=5,extraColours=6;
                const bool seasonalStorm=halloween&&weather!=hurricane&&weather!=extraColours&&
                    (world.nextNativeRandom()&7u)==0u;
                state.current=int16_t(seasonalStorm?hurricane:weather);
                if(state.current==hurricane) {
                    const auto allow=world.statistics.find("AllowHurricanes");
                    if(allow!=world.statistics.end()&&allow->second==0)state.current=2;
                }
            }
        }
    }
    state.interpolation=fraction;
    state.rain=rainFor(state.current);
}

}
