// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Game.h"

inline bool ControlledVehicleIsMotorcycle(const CGame& runtime) {
    int32_t slot = runtime.occupiedVehicle;
    if (runtime.missionEnvironment) {
        const auto& world = *runtime.missionEnvironment;
        const int32_t remote = world.remoteVehicle;
        if (remote >= 0) {
            const auto vehicle = world.missionVehicles.find(remote);
            slot = vehicle == world.missionVehicles.end() ? -1 : vehicle->second.spawnedSlot;
        }
    }
    return slot >= 0 && size_t(slot) < runtime.vehicles.size() &&
        runtime.vehicles[size_t(slot)].nativeDefinition.motorcycle();
}
