// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include "Game.h"

inline bool VcsCrouchControlAvailable(bool vcs, const CGame& runtime,
    const CScriptWorld& world) {
    return runtime.extendedAndSaFeatures && runtime.occupiedVehicle < 0 &&
        !world.inVehicle && world.remoteVehicle < 0 && !world.playerVehicleTransition &&
        runtime.debugMovement == eDebugMovement::Walking && world.control &&
        !world.cutscene.playing && runtime.playerControl && !runtime.busted &&
        !runtime.wastedActive && !runtime.playerWater.active && runtime.health > 0;
}
