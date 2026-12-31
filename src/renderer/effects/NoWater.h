// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include "src/control/RunningScript.h"
#include "src/core/Game.h"
#include <algorithm>

// # Preserve the native water data so removing the option immediately restores it.
inline void SetNoWater(CWorld& world,
    CGame& runtime,bool noWater) {
    world.waterEnabled=!noWater;
    if(!noWater)return;
    runtime.playerWater={};
    runtime.boatScreenSpray.reset();
    runtime.effects.erase(std::remove_if(runtime.effects.begin(),runtime.effects.end(),
        [](const auto& effect){return effect.lavaTargetKind!=0;}),runtime.effects.end());
    for(auto& ped:runtime.pedestrians)ped.water={};
    for(auto& combat:runtime.missionCombat)combat.second.water={};
    for(auto& vehicle:runtime.vehicles) {
        vehicle.water.immersion=0;
        vehicle.water.buoyant=false;
    }
    if(runtime.missionEnvironment)
        for(auto& object:runtime.missionEnvironment->objects)object.inWater=false;
}
