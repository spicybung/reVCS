// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "ExteriorRadioDsp.h"
#include "src/peds/ServicePopulation.h"

inline bool NativeVehicleUsesPoliceRadio(uint32_t model, bool vcs) {
    {
        // # SLUS_215.90, cMusicManager::UsesPoliceRadio at 0x18BA10.
        switch (model) {
        case 191: case 193: case 194: case 207: case 219:
        case 227: case 234: case 261: case 275: case 279:
            return true;
        default:
            return false;
        }
    }
}

inline bool VehicleUsesPoliceRadio(const CGame& runtime,
    const CVehicle& vehicle) {
    if (NativeVehicleUsesPoliceRadio(vehicle.nativeDefinition.modelId, runtime.crime.vcs))
        return true;
    const auto role = VehicleServiceRole(runtime, vehicle);
    return EmergencySirenRole(role);
}

inline bool OccupiedVehicleUsesPoliceRadio(const CGame& runtime) {
    return runtime.occupiedVehicle >= 0 && size_t(runtime.occupiedVehicle) < runtime.vehicles.size() &&
        VehicleUsesPoliceRadio(runtime, runtime.vehicles[size_t(runtime.occupiedVehicle)]);
}


inline constexpr int ExteriorPoliceStation = -2;

struct CExteriorRadioSource {
    int vehicle = -1;
    CExteriorRadioMix mix;
};

inline CExteriorRadioSource ExteriorVehicleRadio(
    const CGame& runtime, const std::vector<CTrafficActor>& poses,
    CVector listener, float cameraYawDegrees, int stationCount) {
    CExteriorRadioSource source;
    if (!runtime.extendedAndSaFeatures || runtime.occupiedVehicle >= 0 || runtime.visibleArea != 0 ||
        runtime.health <= 0 || runtime.busted || !std::isfinite(cameraYawDegrees)) return source;
    constexpr float range = 32.0f;
    float strongest = 0.0f;
    const float yaw = cameraYawDegrees * 0.01745329252f;
    const float rightX = std::sin(yaw), rightY = -std::cos(yaw);
    for (size_t i = 0; i < runtime.vehicles.size() && i < poses.size(); ++i) {
        const auto& car = runtime.vehicles[i];
        const auto& definition = car.nativeDefinition;
        if (!car.visible || !car.clumpVisible || car.wrecked || car.health <= 0 ||
            definition.twoWheels() || !definition.numberOfDoors) continue;
        if (car.radioStation != ExteriorPoliceStation &&
            (car.radioStation < 0 || car.radioStation >= stationCount)) continue;
        const auto& position = poses[i].position;
        const float dx = position.x - listener.x, dy = position.y - listener.y;
        const float dz = position.z - listener.z;
        const float squared = dx * dx + dy * dy + dz * dz;
        if (!(squared < range * range)) continue;
        float aperture = 0.0f;
        const size_t doors = std::min<size_t>(definition.numberOfDoors, car.doorOpenRatios.size());
        for (size_t door = 0; door < doors; ++door) {
            const float open = car.doorDamage[door + 2] == 3 ? 1.0f : car.doorOpenRatios[door];
            aperture = std::max(aperture, std::min(open, 1.0f));
        }
        if (!(aperture > 0.0f)) continue;
        const float distance = std::sqrt(squared);
        const float falloff = 1.0f - distance / range;
        const float gain = aperture * falloff * falloff / (1.0f + 0.12f * distance);
        if (gain <= strongest) continue;
        const float pan = (dx * rightX + dy * rightY) / std::max(distance, 1.0f);
        strongest = gain;
        source = {int(i), {true, gain, std::clamp(pan, -1.0f, 1.0f), aperture}};
    }
    return source;
}
