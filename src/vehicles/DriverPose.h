// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include "VehicleDrive.h"
#include "src/peds/PlayerPed.h"
#include "Vehicle.h"

inline void SetDriverPose(CVehicleAnimationOptions& options, const CVehicle& vehicle) {
    options.steering = vehicle.steeringAngle / std::max(1.f, vehicle.handlingSteerLock);
    options.reversing = false;
    options.riderStill = false;
    options.riderLean = 0;
    if (options.passenger || options.vcsJetSki) return;

    if (!options.twoWheels) {
        options.reversing = !options.low && !options.quad && vehicle.throttle < 0;
        return;
    }

    // # Vic puts his feet down at walking speed and only pushes when reversing.
    const float speed = vehicle.speed / VehicleStepsPerSecond;
    const auto& bike = vehicle.nativeDefinition;
    const float limit = bike.reverseVelocity < 0 ? bike.reverseVelocity :
        -vehicle.handlingReverse / VehicleStepsPerSecond;
    options.riderStill = std::fabs(speed) < .02f;
    options.reversing = !options.riderStill && speed < 0 && vehicle.throttle < 0 &&
        speed > 1.5f * limit && !vehicle.braking;
    if (options.riderStill || options.reversing) {
        options.steering = 0;
        return;
    }

    // # Follow the lean of the bike. The front wheel can turn the other way.
    if (bike.bikeMaximumLeanRadians > 0 && std::isfinite(vehicle.bikeVisualLean))
        options.steering = std::clamp(-vehicle.bikeVisualLean / bike.bikeMaximumLeanRadians, -1.f, 1.f);
    options.riderLean = std::clamp(vehicle.bikeLeanInput, -1.f, 1.f);
    if (speed < 1.5f * limit) {
        options.steering = 0;
        options.riderLean = -1;
    }
}
