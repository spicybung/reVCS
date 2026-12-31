// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Game.h"
#include <algorithm>
#include <array>
#include <cstdint>

inline bool CheatAmbientVehicle(const CGame& runtime,
    const CVehicle& vehicle,size_t slot) {
    return vehicle.scriptHandle<0&&vehicle.generator<0&&vehicle.savedGarage<0&&
        !vehicle.coopControlled&&int(slot)!=runtime.occupiedVehicle;
}

inline eTrafficPaint CheatTrafficPaint(const CGame& runtime,
    const CVehicle& vehicle,size_t slot) {
    if(vehicle.charred||vehicle.wrecked||!CheatAmbientVehicle(runtime,vehicle,slot))
        return eTrafficPaint::Original;
    return runtime.cheats.trafficPaint;
}

inline bool CheatHideVehicle(const CGame& runtime,
    const CVehicle& vehicle,size_t slot) {
    return runtime.cheats.invisibleTraffic&&CheatAmbientVehicle(runtime,vehicle,slot);
}

inline bool CheatHideAmbientPed(const CGame& runtime,
    const CPed& ped) {
    return runtime.cheats.invisiblePeds&&ped.scriptHandle<0;
}

inline std::array<uint8_t,3> CheatRainbowColor(uint32_t milliseconds,size_t slot) {
    return TrafficPaintColor(eTrafficPaint::Rainbow,milliseconds,slot);
}
