// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Game.h"
#include <algorithm>
#include <cmath>

inline bool PopulationCorpseFadeDue(float deathSeconds,bool killFrenzy) {
    return std::isfinite(deathSeconds)&&deathSeconds>(killFrenzy?15.0f:30.0f);
}

inline uint8_t PopulationRenderAlpha(uint8_t alpha,bool fadeOut) {
    return uint8_t(fadeOut?std::max(0,int(alpha)-8):std::min(255,int(alpha)+16));
}

inline void AdvancePopulationPedestrian(CPed& pedestrian,bool killFrenzy) {
    if(pedestrian.health<=0&&PopulationCorpseFadeDue(pedestrian.deathTime,killFrenzy))
        pedestrian.populationFadeOut=true;
    pedestrian.renderAlpha=PopulationRenderAlpha(pedestrian.renderAlpha,pedestrian.populationFadeOut);
}
