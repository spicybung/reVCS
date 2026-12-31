// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Game.h"
#include <cmath>

inline bool AdvanceVcsBackgroundPlayer(bool active, bool inputEnabled, bool blocked,
    CGame& runtime, const CWorld& world,
    std::vector<CTrafficActor>& vehicles, CVector& player,
    float& heading, float cameraYaw, float seconds) {
    if (!active || inputEnabled || blocked || runtime.paused || runtime.pauseMenu ||
        !std::isfinite(seconds) || seconds <= 0) return false;
    runtime.drunkMovementHistory = {};
    runtime.playerAiming = false;
    runtime.playerDiveDown = false;
    runtime.playerDiveUp = false;
    runtime.extendedMovement.crouchPressed = false;
    UpdateGamePlayer(runtime, world, player, heading, cameraYaw,
        CPadState{}, false, false, vehicles, seconds);
    UpdateVcsJetSkiOccupants(runtime, vehicles, player, heading, seconds);
    return true;
}
