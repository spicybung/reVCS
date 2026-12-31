// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "src/peds/ServiceVehicle.h"
#include "src/peds/ServicePopulation.h"
#include "FirefighterResponse.h"
#include <cmath>
#include <vector>

template<class PlaceDriver>
size_t HandoffVcsFiretruckDrivers(CGame& runtime,
    std::vector<CTrafficActor>& pedestrians,
    const std::vector<CTrafficActor>& cars, PlaceDriver placeDriver) {
    if (!runtime.missionEnvironment || runtime.paused || runtime.pauseMenu)
        return 0;
    size_t handedOff = 0;
    const auto& environment = *runtime.missionEnvironment;
    for (size_t slot = 0; slot < cars.size() && slot < runtime.vehicles.size(); ++slot) {
        auto& vehicle = runtime.vehicles[slot];
        if ((vehicle.serviceAutopilot && !vehicle.serviceAutopilot->arrived) || vehicle.nativeDefinition.modelId != 194 ||
            VehicleServiceRole(runtime, vehicle) != eServiceRole::Firefighter ||
            !vehicle.hasDriver || vehicle.missionDriver || vehicle.scriptHandle >= 0 ||
            vehicle.generator >= 0 || vehicle.savedGarage >= 0 || vehicle.coopControlled ||
            vehicle.coopSeatReserved || vehicle.craneCarried || vehicle.positionFrozen ||
            vehicle.wrecked || !vehicle.visible || !vehicle.clumpVisible || vehicle.health <= 0 ||
            int(slot) == runtime.occupiedVehicle || int(slot) == runtime.transitionVehicle ||
            !std::isfinite(vehicle.speed) || !std::isfinite(vehicle.lateralSpeed) ||
            !std::isfinite(vehicle.verticalSpeed) || std::fabs(vehicle.speed) > 0.2f ||
            std::fabs(vehicle.lateralSpeed) > 0.2f || std::fabs(vehicle.verticalSpeed) > 0.2f)
            continue;
        const size_t model = vehicle.driverModel;
        if (model >= runtime.pedestrianModelStats.size() || model >= runtime.pedestrianModelRoles.size())
            continue;
        const auto& stats = runtime.pedestrianModelStats[model];
        if (!stats.valid || stats.pedType != 17 || stats.modelId != 13 ||
            runtime.pedestrianModelRoles[model] != eServiceRole::Firefighter)
            continue;
        const auto& location = cars[slot].position;
        if (!std::isfinite(location.x) || !std::isfinite(location.y) || !std::isfinite(location.z) ||
            !std::isfinite(cars[slot].yaw) || !std::isfinite(vehicle.halfWidth) || vehicle.halfWidth <= 0)
            continue;
        const float incidentRange=vehicle.serviceAutopilot?11.0f:5.0f;
        const int32_t fireHandle = SelectVcsAmbientFire(environment, location);
        const auto fire = fireHandle >= 0 ? environment.scriptFires.find(fireHandle) : environment.scriptFires.end();
        CVector firePosition{};
        bool incident = fire != environment.scriptFires.end() &&
            VcsFireTargetPosition(environment,fire->second,firePosition) &&
            std::hypot(firePosition.x-location.x,firePosition.y-location.y)<incidentRange;
        for (size_t other = 0; !incident && other < cars.size() && other < runtime.vehicles.size(); ++other) {
            const auto& burning = runtime.vehicles[other];
            if (other == slot || !burning.burning || burning.scriptHandle >= 0 || burning.missionDriver ||
                burning.generator >= 0 || burning.savedGarage >= 0 || burning.coopControlled ||
                burning.craneCarried || burning.wrecked || !burning.canBeDamaged || burning.health <= 0 ||
                int(other) == runtime.occupiedVehicle || int(other) == runtime.transitionVehicle) continue;
            const auto protectedEffect = [&](const CEffect& effect) {
                return effect.vehicle == int(other) && (effect.permanent || effect.scriptFireHandle >= 0);
            };
            if (std::any_of(runtime.effects.begin(), runtime.effects.end(), protectedEffect) ||
                std::any_of(runtime.worldEffects.begin(), runtime.worldEffects.end(), protectedEffect)) continue;
            incident = std::hypot(cars[other].position.x - location.x,
                cars[other].position.y - location.y) < incidentRange;
        }
        if (!incident) continue;
        // # Only append a previously unused ambient slot; never recycle a visible actor.
        if (pedestrians.size() + environment.missionCharacters.size() >= runtime.pedestrians.size()) continue;
        const size_t pedSlot = pedestrians.size();
        const auto& unused = runtime.pedestrians[pedSlot];
        if (unused.scriptHandle >= 0) continue;
        CVector position{};
        if (!placeDriver(slot, pedSlot, position)) continue;
        CPed driver{};
        driver.model = model;
        driver.stats = stats;
        driver.serviceRole = eServiceRole::Firefighter;
        CTrafficActor actor{};
        actor.node = UINT32_MAX;
        actor.nextNode = UINT32_MAX;
        actor.position = position;
        actor.yaw = cars[slot].yaw;
        pedestrians.push_back(actor);
        runtime.pedestrians[pedSlot] = driver;
        vehicle.hasDriver = false;
        vehicle.parked = true;
        vehicle.speed = 0;
        ++handedOff;
    }
    return handedOff;
}
