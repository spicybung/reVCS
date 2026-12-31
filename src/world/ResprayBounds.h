// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include "src/control/RunningScript.h"

enum class eGarageRelation { EntirelyInside, EntirelyOutside };

inline bool GarageEntityRelation(const CScriptWorld::Garage& garage,
    const CColModel& model, const std::array<float,16>& matrix,
    eGarageRelation relation, bool& matches, std::string& error) {
    matches = false;
    const auto& bounds = garage.bounds;
    const float ax = bounds[3] - bounds[0], ay = bounds[4] - bounds[1];
    const float bx = bounds[5] - bounds[0], by = bounds[6] - bounds[1];
    const float lengthA = std::hypot(ax, ay), lengthB = std::hypot(bx, by);
    if (!std::all_of(bounds.begin(), bounds.end(), [](float value) { return std::isfinite(value); }) ||
        !std::isfinite(lengthA) || !std::isfinite(lengthB) || lengthA <= 0 || lengthB <= 0) {
        error = "GARAGE_CONTAIN_CAR requires finite, nondegenerate garage bounds.";
        return false;
    }
    const float oppositeX = bounds[3] + bounds[5] - bounds[0];
    const float oppositeY = bounds[4] + bounds[6] - bounds[1];
    const float minimumX = std::min({bounds[0], bounds[3], bounds[5], oppositeX});
    const float maximumX = std::max({bounds[0], bounds[3], bounds[5], oppositeX});
    const float minimumY = std::min({bounds[1], bounds[4], bounds[6], oppositeY});
    const float maximumY = std::max({bounds[1], bounds[4], bounds[6], oppositeY});
    const float minimumZ = std::min(bounds[2], bounds[7]);
    const float maximumZ = std::max(bounds[2], bounds[7]);
    const bool outside = relation == eGarageRelation::EntirelyOutside;
    if (outside) {
        // # VCS PSP 0x32F424 keeps the service occupied while the entity origin is strictly inside the horizontal AABB, including above the roof.
        if (matrix[12] > minimumX && matrix[12] < maximumX &&
            matrix[13] > minimumY && matrix[13] < maximumY) return true;
    } else if (matrix[12] < minimumX || matrix[12] > maximumX ||
        matrix[13] < minimumY || matrix[13] > maximumY ||
        matrix[14] < minimumZ || matrix[14] > maximumZ) return true;

    for (const auto& sphere : model.spheres) {
        const float x = matrix[12] + matrix[0] * sphere.center.x +
            matrix[4] * sphere.center.y + matrix[8] * sphere.center.z;
        const float y = matrix[13] + matrix[1] * sphere.center.x +
            matrix[5] * sphere.center.y + matrix[9] * sphere.center.z;
        const float z = matrix[14] + matrix[2] * sphere.center.x +
            matrix[6] * sphere.center.y + matrix[10] * sphere.center.z;
        const float radius = sphere.radius;
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
            !std::isfinite(radius) || radius < 0) {
            error = "GARAGE_CONTAIN_CAR encountered an invalid native collision sphere.";
            return false;
        }
        if (garage.type == 12 && !outside) {
            if (x + radius < minimumX || x - radius > maximumX ||
                y + radius < minimumY || y - radius > maximumY) return true;
            continue;
        }
        const float alongA = ((x - bounds[0]) * ax + (y - bounds[1]) * ay) / lengthA;
        const float alongB = ((x - bounds[0]) * bx + (y - bounds[1]) * by) / lengthB;
        const float margin = outside ? radius : -radius;
        const bool within = z >= minimumZ - margin && z <= maximumZ + margin &&
            alongA >= -margin && alongA <= lengthA + margin &&
            alongB >= -margin && alongB <= lengthB + margin;
        if (outside == within) return true;
    }
    matches = true;
    return true;
}

inline bool GarageVehicleRelation(const CScriptWorld& world,
    const CScriptWorld::Garage& garage, int32_t handle, eGarageRelation relation,
    bool& matches, std::string& error) {
    const auto vehicle = world.missionVehicles.find(handle);
    if (vehicle == world.missionVehicles.end() || vehicle->second.deleted) {
        error = "GARAGE_CONTAIN_CAR references an unknown vehicle.";
        return false;
    }
    std::array<float,16> matrix{};
    if (!world.objectWorld || !world.vehicleWorldMatrix || !world.vehicleWorldMatrix(handle, matrix) ||
        !std::all_of(matrix.begin(), matrix.end(), [](float value) { return std::isfinite(value); })) {
        error = "GARAGE_CONTAIN_CAR requires the native vehicle transform and collision model.";
        return false;
    }
    const auto model = world.objectWorld->collisionModels.find(uint32_t(vehicle->second.model));
    if (model == world.objectWorld->collisionModels.end()) {
        error = "GARAGE_CONTAIN_CAR has no decoded vehicle collision model.";
        return false;
    }
    return GarageEntityRelation(garage, model->second, matrix, relation, matches, error);
}

inline bool ResprayContainsVehicle(const CScriptWorld& world,
    const CScriptWorld::Garage& garage, int32_t handle) {
    std::string error;
    bool matches = false;
    return GarageVehicleRelation(world, garage, handle, eGarageRelation::EntirelyInside,
        matches, error) && matches;
}

inline bool ResprayPlayerOutside(const CScriptWorld& world,
    const CScriptWorld::Garage& garage) {
    std::string error;
    bool matches = false;
    if (world.inVehicle)
        return GarageVehicleRelation(world, garage, world.occupiedMissionVehicle,
            eGarageRelation::EntirelyOutside, matches, error) && matches;

    if (!world.objectWorld || !world.currentPlayerModel) return false;
    const int32_t playerModel = world.currentPlayerModel();
    if (playerModel < 0) return false;
    const auto model = world.objectWorld->collisionModels.find(uint32_t(playerModel));
    if (model == world.objectWorld->collisionModels.end()) return false;
    std::array<float,16> frame{};
    if (!world.characterWorldMatrix || !world.characterWorldMatrix(0, frame)) {
        const float yaw = world.heading * .0174532925199433f;
        const float cosine = std::cos(yaw), sine = std::sin(yaw);
        frame = {cosine,sine,0,0,-sine,cosine,0,0,0,0,1,0,
            world.x,world.y,world.z-model->second.minimum.z,1};
    }
    if (!std::all_of(frame.begin(), frame.end(), [](float value) { return std::isfinite(value); }))
        return false;
    return GarageEntityRelation(garage, model->second, frame,
        eGarageRelation::EntirelyOutside, matches, error) && matches;
}
