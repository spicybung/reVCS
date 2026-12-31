// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

inline std::array<float,4> VcsMissionGarageBounds(const std::array<float,8>& bounds) {
    const float fourthX=bounds[3]+bounds[5]-bounds[0];
    const float fourthY=bounds[4]+bounds[6]-bounds[1];
    return {std::min({bounds[0],bounds[3],bounds[5],fourthX}),
        std::max({bounds[0],bounds[3],bounds[5],fourthX}),
        std::min({bounds[1],bounds[4],bounds[6],fourthY}),
        std::max({bounds[1],bounds[4],bounds[6],fourthY})};
}

inline float VcsMissionGarageDistanceSquared(const std::array<float,8>& bounds,
    const std::array<float,3>& point) {
    if(!std::all_of(bounds.begin(),bounds.end(),[](float value){return std::isfinite(value);})||
        !std::isfinite(point[0])||!std::isfinite(point[1]))
        return std::numeric_limits<float>::infinity();
    const auto outer=VcsMissionGarageBounds(bounds);
    const float x=std::max({outer[0]-point[0],point[0]-outer[1],0.0f});
    const float y=std::max({outer[2]-point[1],point[1]-outer[3],0.0f});
    return x*x+y*y;
}

inline bool VcsMissionGarageCanOpen(bool locked,bool inVehicle,int32_t target,
    int32_t occupied,const std::array<float,8>& bounds,const std::array<float,3>& position) {
    // # Original420758..4207B8 admits only the occupied target within squared XY distance64.
    return !locked&&inVehicle&&target>=0&&occupied==target&&
        VcsMissionGarageDistanceSquared(bounds,position)<64.0f;
}

inline float VcsMissionGarageDoorPosition(float position,float height,float nativeStep,
    bool swing,bool opening) {
    const float rate=opening?(swing?.015f:.035f):(swing?.02f:.04f);
    return opening?std::min(height,position+nativeStep*rate):
        std::max(0.0f,position-nativeStep*rate);
}

enum class eVcsMissionGarageStep { NotHandled, Continue, Skip, Error };

inline eVcsMissionGarageStep AdvanceVcsMissionGarage(
    CScriptWorld& world, CScriptWorld::Garage& garage,
    float seconds, std::string* error) {
    if (garage.type != 1 || (garage.state != 0 && garage.state != 2 && garage.state != 3))
        return eVcsMissionGarageStep::NotHandled;
    const auto fail = [&](const std::string& reason) {
        if (error) *error = "Native VCS mission garage " + std::to_string(garage.handle) + ": " + reason;
        return eVcsMissionGarageStep::Error;
    };
    if (garage.state == 0) {
        if (!garage.locked && world.inVehicle && garage.targetVehicle >= 0 &&
            world.occupiedMissionVehicle == garage.targetVehicle) {
            const auto target = world.missionVehicles.find(garage.targetVehicle);
            if (target != world.missionVehicles.end() && !target->second.deleted) {
                std::array<float,16> matrix{};
                if (!world.vehicleWorldMatrix || !world.vehicleWorldMatrix(garage.targetVehicle,matrix) ||
                    !std::isfinite(matrix[12]) || !std::isfinite(matrix[13]))
                    return fail("the occupied target has no valid native entity matrix.");
                if (VcsMissionGarageCanOpen(garage.locked,world.inVehicle,
                    garage.targetVehicle,world.occupiedMissionVehicle,garage.bounds,
                    {matrix[12],matrix[13],matrix[14]})) garage.state = 3;
            }
        }
        return eVcsMissionGarageStep::Skip;
    }
    CScriptWorld::GarageDoorState door;
    std::string bindingError;
    if (!world.prepareGarageDoors || !world.prepareGarageDoors(garage,door,bindingError))
        return fail(bindingError.empty() ? "the original door placement binding is unavailable." : bindingError);
    if (!std::isfinite(door.height) || door.height <= 0 || !std::isfinite(door.position))
        return fail("the original door travel is invalid.");
    const bool opening = garage.state == 3;
    garage.doorPosition = VcsMissionGarageDoorPosition(door.position,door.height,
        seconds * 50.0f,garage.swingDoor,opening) / door.height;
    if (opening) {
        if (garage.doorPosition >= 1) garage.state = 1;
        return eVcsMissionGarageStep::Skip;
    }
    if (garage.doorPosition <= 0) {
        garage.state = 0;
        if (garage.serviceVehicle >= 0 && garage.serviceUntil)
            garage.serviceUntil = world.gameMilliseconds + 2000;
    }
    return eVcsMissionGarageStep::Continue;
}
