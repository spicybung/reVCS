// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Ped.h"

bool CPed::usesTyrantDeath() const {
    return (penanceDeath || (zombie.active && zombie.tyrant)) && health <= 0 && scriptHandle < 0 &&
           !water.active && death.animation != DrowningAnimationId && !psychicControlled &&
           !ragdoll.active && (!ragdoll.requested || ragdoll.failed);
}

bool CPed::isPolice(bool vcs) const {
    if (zombie.active)
        return false;
    return LawEnforcementRole(serviceRole) || (stats.valid && (stats.pedType == 6 || stats.name == "STAT_COP"));
}

bool CPed::usesPoliceWeaponAnimation(bool vcs, bool psp) const {
    // # VCS PSP CPed::Attack at 0x0E184C tests the native ped type.
    if (psp)
        return !zombie.active && stats.valid && stats.pedType == 6;
    return isPolice(vcs);
}

void CPed::startFlee(const CVector& source, float seconds, bool followPlayer) {
    routine.clear();
    routine.rejoinRoute = true;
    if (!fleeActive || fleeFromPlayer != followPlayer) {
        fleeLastNode = UINT32_MAX;
        fleeNextNode = UINT32_MAX;
        fleeRouteTime = 0;
    }
    fleeActive = true;
    fleeFromPlayer = followPlayer;
    fleeWalking = false;
    fleePosition = source;
    threatWaiting = false;
    threatTimeRemaining = 0;
    state = ePedState::Flee;
    timer = seconds;
}

void CPed::clearFlee() {
    fleeActive = false;
    fleeFromPlayer = false;
    fleeWalking = false;
    fleeLastNode = UINT32_MAX;
    fleeNextNode = UINT32_MAX;
    fleeRouteTime = 0;
}

void CPed::clearGunThreat() {
    threatAnimation = -1;
    threatAnimationTime = 0;
    threatTimeRemaining = 0;
    threatClipDuration = 0;
    threatBlend = 0;
    threatWaiting = false;
}
