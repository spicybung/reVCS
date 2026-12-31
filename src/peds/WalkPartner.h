// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <cstdint>

struct CWalkPartner {
    uint64_t identity=0;
    int32_t index=-1;
    bool leader=false,rightHand=false;
    float grip=0,rate=1,cooldown=0,blocked=0;
    float lookTime=0,walkTime=0;
    uint32_t random=1;
    CVector hand{};

    bool paired() const {return identity!=0;}
};
