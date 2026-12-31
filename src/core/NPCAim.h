// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/NativeNpcAim.h"
#include "NativeRandom.h"

// # PSP 0x09B6C4 and 0x09BD44..0x09BE54. A stationary attached gunner uses the whole weapon range as the close-attack threshold.
template<class AttackTimers, class Random>
inline bool VcsPspAttachedGunBurst(AttackTimers& timers, uint32_t now,
    float firstFireMarker, float& weaponCooldown, Random random) {
    if (timers.shootDeadline != 0 && now <= timers.shootDeadline) return true;
    if (now <= timers.attackDeadline) return false;

    const uint32_t burst = 600 + NativeRandomRangeFromValue(random(), 900);
    timers.setShoot(now, burst, false, random);
    const uint32_t pause = 100 + NativeRandomRangeFromValue(random(), 400);
    timers.setAttack(now, pause, random);
    weaponCooldown = std::max(weaponCooldown, firstFireMarker);
    return true;
}

// # SLUS_215.90 0x2C42D8..0x2C4724. Speed is displacement per native 50 Hz step.
inline float VcsNpcAimInaccuracy(uint8_t accuracy, bool playerTarget,
    float nativeTargetSpeed) {
    return NativeNpcAimInaccuracy(accuracy, playerTarget, nativeTargetSpeed);
}

template<class RandomUnit>
inline CVector VcsNpcInstantHitEnd(const CVector& origin,
    const CVector& target, float range, uint8_t accuracy, bool playerTarget,
    float nativeTargetSpeed, float spreadScale, RandomUnit&& randomUnit) {
    return NativeNpcInstantHitEnd(origin, target, range, accuracy, playerTarget,
        nativeTargetSpeed, spreadScale, randomUnit);
}
