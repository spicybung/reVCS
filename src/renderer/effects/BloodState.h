// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"

struct CCorpseBloodState {
    CVector previousPosition{};
    float age=0,stationaryTime=0;
    bool observed=false,poolEmitted=false,suppressPool=false;
};

struct CBloodyTyreState {
    CVector previousContact{};
    float distanceRemaining=0;
    float sampleClock=0;
    unsigned bloodSamplesRemaining=0,markSequence=0;
    bool contactValid=false,infected=false;
};

struct CTyreBloodContact {
    CVector position{};
    float remaining=.6f;
    int area=0;
    bool infected=false;
};
