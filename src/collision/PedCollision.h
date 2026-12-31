// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct CPedVehicleContactState {
    struct Touch {
        uint64_t identity = 0;
        bool pushing = false, impactApplied = false;
    };
    std::vector<Touch> touchingVehicles;
    CVector previousPosition{}, displacement{};
    bool previousPositionValid = false;
};

struct CVehiclePedSweepState {
    CVector position{};
    float heading = 0;
    uint32_t model = UINT32_MAX;
    uint64_t identity = 0;
    bool initialized = false;
};

struct CVehiclePedImpactPolicy {
    float damage = 0;
    float carriedVelocity = 0;
    float recoilForce = 0;
    bool knockdown = false;
    bool lethal = false;
};

inline CVehiclePedImpactPolicy NativeVehiclePedImpact(
    bool player, bool alreadyDown, float nativeImpulse, float approachSpeed,
    float vehicleSpeed, float normalZ, bool pushedAlong = false) {
    CVehiclePedImpactPolicy result;
    if (alreadyDown || !std::isfinite(nativeImpulse) || !std::isfinite(approachSpeed) ||
        !std::isfinite(vehicleSpeed) || !std::isfinite(normalZ) || nativeImpulse <= 0 ||
        vehicleSpeed <= 2.5f) return result;
    if (player) {
        if (approachSpeed > 5.0f) {
            result.damage = pushedAlong ? 10.0f : 20.0f;
            result.knockdown = true;
        }
        return result;
    }
    if (nativeImpulse > 12.0f) {
        result.damage = 1000.0f;
        result.carriedVelocity = .9f;
        result.recoilForce = 100.0f;
        result.knockdown = true;
        result.lethal = true;
    } else if ((normalZ < -.8f && nativeImpulse > 3.0f) || nativeImpulse > 6.0f) {
        result.damage = 30.0f;
        result.carriedVelocity = .75f;
        result.recoilForce = 60.0f;
        result.knockdown = true;
    }
    return result;
}

inline float NativePedVehicleImpulse(float closingSpeed, float pedMass,
    float vehicleMass, float turnMass, float leverSquared, bool fixedVehicle,
    bool playerAgainstAbandonedVehicle = false) {
    if (!std::isfinite(closingSpeed) || !std::isfinite(pedMass) ||
        !std::isfinite(vehicleMass) || !std::isfinite(turnMass) ||
        !std::isfinite(leverSquared) || closingSpeed <= 0 || pedMass <= 0 ||
        vehicleMass <= 0 || turnMass <= 0 || leverSquared < 0) return 0;
    // # CPhysical::ApplyCollision/GetMassTweak: the vehicle's contact mass is multiplied by ten against a pedestrian, before the equal-speed solve.
    const float factor = playerAgainstAbandonedVehicle ?
        1.0f / (std::max(vehicleMass - 2000.0f, 0.0f) / 5000.0f + 1.0f) : 10.0f;
    const float inverseVehicleMass = fixedVehicle ? 0.0f :
        (1.0f / vehicleMass + leverSquared / turnMass) / factor;
    return (closingSpeed / 50.0f) * 1.05f /
        (1.0f / pedMass + inverseVehicleMass);
}

inline float NativeWheelBodyImpulse(bool automobile,float mass,float speedSquared,
    float upZ,float seconds) {
    if(!std::isfinite(mass)||mass<=0||!std::isfinite(speedSquared)||speedSquared<.25f||
        !std::isfinite(upZ)||upZ<.1f||!std::isfinite(seconds)||seconds<=0)return 0;
    // # VCS 3F34F0: one turn force per wheel, never a linear lift force. Its per-frame impulse is normalized to the retail 30 Hz cadence.
    return mass*.01f*(automobile?1.5f:1.0f)*50.0f*(seconds*30.0f);
}

inline bool WheelTouchesFallenPed(const CVector& wheel,
    const CVector& pedestrian) {
    const float x=wheel.x-pedestrian.x,y=wheel.y-pedestrian.y;
    // # Native nearby-ped filtering is horizontal. The host also rejects a body on another storey before applying that one-metre footprint.
    return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(wheel.z)&&
        std::isfinite(pedestrian.z)&&x*x+y*y<1.0f&&std::fabs(wheel.z-pedestrian.z)<1.0f;
}

struct CGame;
void UpdateVehiclePedestrianImpacts(CGame& runtime,
    const CWorld& world, std::vector<CTrafficActor>& pedestrians,
    std::vector<CTrafficActor>& vehicles,
    const std::vector<CTrafficActor>& vehicleStarts,
    const CVector& player, float seconds);
void ApplyPlayerVehicleDisplacement(CGame& runtime,
    const CWorld& world, CVector& player);
