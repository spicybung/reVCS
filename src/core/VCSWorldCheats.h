// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Cheats.h"
#include "Game.h"
#include "src/control/RunningScript.h"
#include <algorithm>

inline void SetVcsCheatWanted(CGame& runtime,int level) {
    auto& world=*runtime.missionEnvironment;
    runtime.wanted=std::clamp(level,0,std::clamp(world.maxWanted,0,6));
    runtime.crime.events.clear();
    runtime.crime.setWantedLevel(runtime.wanted);
    world.wanted=runtime.wanted;
    world.wantedResetRequested=false;
}

inline void MaintainNeverWanted(CGame& runtime) {
    if(!runtime.missionEnvironment||!runtime.cheats.neverWanted)return;
    SetVcsCheatWanted(runtime,0);
}

inline bool ApplyVcsWorldCheat(CGame& runtime,eCheatAction action) {
    if(!runtime.missionEnvironment)return false;
    auto& world=*runtime.missionEnvironment;
    if(action==eCheatAction::ClearWanted) {
        SetVcsCheatWanted(runtime,0);
        return true;
    }
    if(action==eCheatAction::RaiseWanted) {
        if(runtime.cheats.neverWanted)return false;
        SetVcsCheatWanted(runtime,runtime.wanted+2);
        return true;
    }
    int weather=-1;
    switch(action) {
        case eCheatAction::WeatherSunny: weather=4;break;
        case eCheatAction::WeatherClear: weather=0;break;
        case eCheatAction::WeatherOvercast: weather=1;break;
        case eCheatAction::WeatherRainy: weather=2;break;
        case eCheatAction::WeatherFoggy: weather=3;break;
        default:return false;
    }
    world.forcedWeather=weather;
    world.weatherChanged=true;
    world.weatherRestoreRequested=false;
    world.weatherState.previous=int16_t(weather);
    world.weatherState.current=int16_t(weather);
    world.weatherState.interpolation=0;
    world.weatherState.rain=weather==2?1.0f:0.0f;
    return true;
}
