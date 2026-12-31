// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/world/AmbientPlanes.h"
#include "src/peds/PlayerPed.h"
#include "src/vehicles/VehicleOccupants.h"

inline bool AmbientPlaneModel(const CGameModel& asset,
    VcsAmbientPlanes::Model& result) {
    const auto& points = asset.model.previewPoints();
    if (points.empty() || asset.model.previewTriangles().empty()) return false;
    const auto& root = asset.vehicleDefinition.previewRoot;
    float radius = 0;
    for (const auto& point : points) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) return false;
        radius = std::max(radius, std::hypot(point.x - root[12], point.y - root[13], point.z - root[14]));
    }
    if (radius < 3.0f || radius > 35.0f) return false;
    result.radius = radius;
    result.speed = asset.name.find("learjet") != std::string::npos ? 68.0f : 48.0f;
    return true;
}

inline void ConfigureAmbientPlanes(VcsAmbientPlanes::State& state,
    const std::vector<CGameModel>& assets) {
    state = {};
    for (const auto& asset : assets) {
        VcsAmbientPlanes::Model model;
        if (!AmbientPlaneModel(asset, model)) {
            state.models.clear();
            return;
        }
        state.models.push_back(model);
    }
}

inline VehicleMatrix AmbientPlaneFrame(const CGameModel& asset,
    const VcsAmbientPlanes::Flight& flight) {
    const auto& direction = flight.direction;
    const auto& position = flight.position;
    const VehicleMatrix entity{
        direction.y, -direction.x, 0, 0,
        direction.x, direction.y, 0, 0,
        0, 0, 1, 0,
        position.x, position.y, position.z, 1};
    return VehicleMeshFrame(asset.vehicleDefinition, {position.x, position.y, position.z},
        flight.yaw, 0, 0, 0, 0, false, &entity);
}
