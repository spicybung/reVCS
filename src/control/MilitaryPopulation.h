// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include "src/streaming/World.h"

// # Intro soldiers are owned by MAIN.SCM and its mission character pool. A second ambient Fort Baxter spawner must not duplicate them.
inline bool AllowAdditionalFortBaxterPatrol(bool vcs,
    bool playGame,bool introProtected,bool insideBase,
    bool populationEnabled,size_t existingPatrols,size_t cap=3u) {
    return !playGame && !introProtected && insideBase &&
        populationEnabled && existingPatrols < cap;
}

// The authored ARMYBAS rectangle applies to the location of the generated
// soldier, not merely to Victor's current zone. A pedestrian route can cross
// the wall and otherwise place an Army member on the public pavement.
inline bool ArmyPopulationPositionAllowed(bool vcs,int gangSlot,
    const CZone* base,
    const CVector& spawnPosition) {
    if(gangSlot!=3)return true;
    return base && base->contains(spawnPosition);
}

inline bool PedestrianPopulationPositionAllowed(bool vcs,bool halloween,int gangSlot,
    const CZone* base,const CVector& spawnPosition) {
    if(!ArmyPopulationPositionAllowed(vcs,gangSlot,base,spawnPosition))return false;
    return !halloween||!base||!base->contains(spawnPosition)||gangSlot==3;
}
