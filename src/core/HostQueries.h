// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "Game.h"
#include "src/streaming/World.h"
#include "src/control/ScriptObject.h"

inline void SuspendGarageWanted(CGame& runtime) {
    if(!runtime.missionEnvironment)return;
    auto& world=*runtime.missionEnvironment;
    auto& state=world.scriptState;
    state.minSuspendedWanted=std::clamp(world.wanted,0,6);
    state.minSuspendedChaos=runtime.crime.heat;
    state.wantedSuspendedAt=world.gameMilliseconds;
    world.statistics["WantedStarsEvaded"]+=state.minSuspendedWanted;
    runtime.wanted=world.wanted=0;
    runtime.crime.setWantedLevel(0);
    runtime.crime.resprayHeatFloor = state.minSuspendedChaos;
    runtime.crime.resprayStarFloor = state.minSuspendedWanted;
}

inline void UpdateWantedSuspension(CGame& runtime) {
    runtime.crime.resprayHeatFloor=0;
    runtime.crime.resprayStarFloor=0;
    if(!runtime.missionEnvironment)return;
    auto& world=*runtime.missionEnvironment;
    auto& state=world.scriptState;
    if(uint32_t(world.gameMilliseconds-state.wantedSuspendedAt)>20000u) {
        state.minSuspendedWanted=0;
        state.minSuspendedChaos=0;
    }
    runtime.crime.resprayHeatFloor=state.minSuspendedChaos;
    runtime.crime.resprayStarFloor=state.minSuspendedWanted;
}

