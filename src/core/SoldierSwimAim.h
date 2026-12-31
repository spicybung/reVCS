// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include "src/control/RunningScript.h"
#include <cmath>

namespace VcsSoldierSwimAim {

inline bool applies(const CScriptWorld& world,
    const CScriptWorld::Character& gunner, bool localSwimmerTarget) {
    if (!localSwimmerTarget || !world.introMissionProtected || world.missionText != "JER_A1" ||
        !gunner.attached || gunner.vehicle < 0 || gunner.model != 133 || gunner.currentWeapon != 28)
        return false;

    const auto boat = world.missionVehicles.find(gunner.vehicle);
    return boat != world.missionVehicles.end() && boat->second.model == 264 &&
        boat->second.alive && !boat->second.deleted;
}

template<class RandomUnit>
inline CVector aimPoint(const CVector& muzzle,
    const CVector& swimmer, RandomUnit&& randomUnit) {
    // Sample in the swimmer's plane. Range-end jitter collapses close to the boat,
    // and Soldier's proximity trigger can set the authored accuracy to 100.
    const float dx = swimmer.x - muzzle.x;
    const float dy = swimmer.y - muzzle.y;
    const float dz = swimmer.z - muzzle.z;
    const float horizontal = std::hypot(dx, dy);
    const float distance = std::hypot(horizontal, dz);
    if (distance < 0.001f) return swimmer;
    const float rightX = horizontal > 0.0f ? -dy / horizontal : 1.0f;
    const float rightY = horizontal > 0.0f ? dx / horizontal : 0.0f;
    const float heightX = -dz * rightY / distance;
    const float heightY = dz * rightX / distance;
    const float heightZ = horizontal / distance;

    const float lateral = (2.0f * randomUnit() - 1.0f) * 6.0f;
    const float vertical = (2.0f * randomUnit() - 1.0f) * 3.5f;
    return {swimmer.x + lateral * rightX + vertical * heightX,
        swimmer.y + lateral * rightY + vertical * heightY, swimmer.z + vertical * heightZ};
}

} // namespace VcsSoldierSwimAim
