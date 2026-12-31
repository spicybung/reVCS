// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/vehicles/VehicleOptions.h"

struct CGame;

enum class eHeadMode : uint8_t {
    Normal,
    Bobbleheads,
    BigHeads,
    TinyHeads,
    TinyWorld
};

struct CCheatSettings {
    bool unlimitedHealth=false;
    bool unlimitedSprint=false;
    bool superJump=false;
    bool superSpeed=false;
    bool unlimitedAmmo=false;
    bool neverWanted=false;
    bool invisiblePeds=false;
    eHeadMode headMode=eHeadMode::Normal;
    bool invisibleTraffic=false;
    eTrafficPaint trafficPaint=eTrafficPaint::Original;
    bool dragRacing=false;
    bool flyingCars=false;
    eDrivingProfile drivingProfile=eDrivingProfile::Original;
    bool halloween=false;
    bool christmas=false;
};

enum class eCheatAction {
    RestoreHealth,
    RestoreArmour,
    AddMoney,
    RaiseWanted,
    ClearWanted,
    WeaponSet1,
    WeaponSet2,
    WeaponSet3,
    WeatherSunny,
    WeatherClear,
    WeatherOvercast,
    WeatherRainy,
    WeatherFoggy
};

// # Returns false when the action is unavailable in the active game/session.
bool ApplyCheat(CGame& runtime,eCheatAction action);
bool CheatAvailable(const CGame& runtime,eCheatAction action);
