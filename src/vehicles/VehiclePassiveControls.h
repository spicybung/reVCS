// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/RetailQuirks.h"
#include <cstdint>

enum class ePassiveVehicleStatus : uint8_t {
    Abandoned = 4,
    Wrecked = 5,
    PlayerDisabled = 13
};

struct CPassiveVehicleControls {
    float steering = 0;
    float throttle = 0;
    float brake = 0;
    bool handbrake = false;
    bool clearBikeLean = false;
};

inline CPassiveVehicleControls PassiveVehicleControls(bool vcs, bool bike,
    ePassiveVehicleStatus status, float nativeSpeedSquared, float priorSteering,
    bool standing, bool carjacked, bool driverMustBrake, uint32_t handlingFlags) {
    // # Car 0x13BCB4, bike 0x337B60.
    CPassiveVehicleControls result;
    const bool slow = nativeSpeedSquared < 0.01f;
    if (status == ePassiveVehicleStatus::Abandoned) {
        if (bike) {
            result.steering = priorSteering;
            result.handbrake = slow || standing;
            result.clearBikeLean = true;
        } else {
            result.brake = slow ? 0.2f : 0.0f;
        }
        if (carjacked) {
            result.brake = 1.0f;
            result.handbrake = true;
        }
    } else if (status == ePassiveVehicleStatus::Wrecked) {
        result.brake = 0.05f;
        result.handbrake = true;
        result.clearBikeLean = bike;
    } else {
        result.handbrake = slow || (!bike && driverMustBrake);
        result.brake = result.handbrake ? 1.0f : 0.0f;
        result.clearBikeLean = bike;
    }
    result.handbrake = VcsRetailQuirks::handbrakeEnabled(vcs, handlingFlags, result.handbrake);
    return result;
}
