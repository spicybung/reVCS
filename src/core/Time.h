// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include "Game.h"
#include "Clock.h"
#include <cmath>
#include <cstdint>

inline void revcsSetClock(CGame& runtime,float hour) {
    if(!std::isfinite(hour))return;
    const auto clock=ClockParts(hour);
    runtime.clockHour=float(clock.hour*3600u+clock.minute*60u+clock.second)/3600.0f;
    runtime.clockProgress.reset(runtime.clockHour);
}

inline void SetClockTime(CGame& runtime,
    CScriptWorld& world,int hour,int minute) {
    const int64_t total=int64_t(hour)*60+minute;
    const int normalized=int((total%1440+1440)%1440);
    const float value=float(normalized)/60.0f;
    revcsSetClock(runtime,value);
    world.hour=value;
    world.clockResetRequested=false;
}

inline void ApplyMissionClock(CGame& runtime,
    CScriptWorld& world) {
    if(world.clockResetRequested||runtime.clockHour!=world.hour) {
        revcsSetClock(runtime,world.hour);
    }
    world.clockResetRequested=false;
    runtime.scriptTimeFrozen=world.timeFrozen;
}

inline bool ClockCanAdvance(const CGame& runtime) {
    return !runtime.scriptTimeFrozen&&!runtime.debugClockFrozen&&
        std::isfinite(runtime.gameMinutesPerSecond)&&runtime.gameMinutesPerSecond>0;
}

inline void AdvanceClockSeconds(CGame& runtime,double seconds) {
    if(!ClockCanAdvance(runtime)||!std::isfinite(seconds)||seconds<=0)return;
    AdvanceGameClockSeconds(runtime,seconds*double(runtime.gameMinutesPerSecond)*60.0);
}

inline void AdvancePreviewClock(CGame& runtime,
    CScriptWorld& world,double seconds) {
    AdvanceClockSeconds(runtime,seconds);
    world.hour=runtime.clockHour;
}
