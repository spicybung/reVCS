// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include <algorithm>
#include <cmath>

inline void RiderLandingSound(CGame& runtime,
    const CVector& point,float strength) {
    if(!runtime.riderVicActive()||
        !std::isfinite(strength)||strength<=0||!std::isfinite(point.x)||
        !std::isfinite(point.y)||!std::isfinite(point.z))return;
    CSoundEvent landing(eSound::Explosion);
    landing.position=point;
    landing.positioned=true;
    landing.volume=.20f+.80f*std::min(1.f,strength);
    runtime.soundEvents.push_back(landing);
}
