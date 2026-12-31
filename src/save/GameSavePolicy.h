// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "src/core/Clock.h"
#include <cmath>

inline void PrepareSavedGame(CScriptWorld& world) {
    world.playerSprintEnergy=world.playerSprintMaximum;
    ++world.statistics["TimesSaved"];
    world.statistics["TotalLegitimateKills"] += world.statistics["KillsSinceLastCheckpoint"];
    world.statistics["KillsSinceLastCheckpoint"] = 0;
    const float previous = float(ClockMinute(world.hour)) / 60.0f;
    const float advanced = previous + 6.0f;
    if (advanced >= 24.0f) {
        auto& days = world.statistics["DaysPassed"];
        const double passed = std::floor(double(advanced) / 24.0);
        if (std::isfinite(days) && days >= 0 && days <= UINT32_MAX && std::floor(days) == days)
            days = std::fmod(days + passed, 4294967296.0);
        else days += passed;
    }
    world.hour = std::fmod(advanced, 24.0f);
    world.clockResetRequested=true;
    world.saveMenuRequested = false;
    world.saveGameFinished = true;
}
