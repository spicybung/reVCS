// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/vehicles/BikeFall.h"
#include "src/streaming/World.h"

struct CGame;
struct CVehicle;

unsigned EjectVcsMissionBikeRiders(CGame& runtime,
    const CTrafficActor& actor, CVehicle& vehicle,
    const CBikeFallDecision& decision, bool forced = false);

void AdvanceVcsMissionPedFalls(CGame& runtime,
    const CWorld& world, float seconds);
