// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Game.h"
#include "GangBehavior.h"
#include <cstdint>

inline bool NativeGangProtectsPlayer(int32_t pedestrianType, uint16_t playerFlags) {
    const int gang = GangIndexFromPedType(pedestrianType);
    return gang >= 0 && (playerFlags & (uint16_t(1) << unsigned(gang))) != 0;
}

inline int AmbientGangIdentity(const CPed& ped) {
    if (!ped.stats.valid) return -1;
    if (ped.extendedGangIdentity == CExtendedHaitianGang::populationKind &&
        ped.stats.pedType == CExtendedHaitianGang::pedestrianType)
        return ped.extendedGangIdentity;
    return GangIndexFromPedType(ped.stats.pedType);
}

inline bool AmbientGangAvailable(const CPed& ped) {
    return AmbientGangIdentity(ped) >= 0 &&
        ped.scriptHandle < 0 && !ped.serviceVehicleIdentity && !ped.turfWarActorId &&
        ped.serviceRole == eServiceRole::Civilian && !ped.emergencyScriptOwned &&
        !ped.policePursuing && !ped.baxter.active() && ped.health > 0 &&
        ped.state != ePedState::Dead && ped.renderAlpha > 0 && !ped.populationFadeOut &&
        !ped.water.active && !ped.zombie.active && !ped.infectedEncounter.active() &&
        !ped.psychicControlled && !ped.ragdoll.active && !(ped.ragdoll.requested && !ped.ragdoll.failed) &&
        !ped.bulletReaction.knockdown;
}

inline bool GangRivalPoseTarget(const CGame& runtime,
    const std::vector<CTrafficActor>& actors, size_t index,
    CVector& position) {
    if (index >= runtime.pedestrians.size() || index >= actors.size()) return false;
    const auto& member = runtime.pedestrians[index];
    if (!member.gangRivalIdentity || member.state != ePedState::Combat ||
        !AmbientGangAvailable(member)) return false;
    const size_t count = std::min(actors.size(), runtime.pedestrians.size());
    for (size_t other = 0; other < count; ++other) {
        const auto& rival = runtime.pedestrians[other];
        if (other == index || rival.speechIdentity != member.gangRivalIdentity) continue;
        if (!AmbientGangAvailable(rival) ||
            AmbientGangIdentity(rival) == AmbientGangIdentity(member)) return false;
        position = rival.torsoValid ? rival.torso : actors[other].position;
        if (!rival.torsoValid) position.z += 1.05f;
        return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
    }
    return false;
}

inline void LeaveGangPatrol(CPed& ped) {
    if (ped.patrol.group && ped.patrol.role) ped.routine.rejoinRoute = true;
    ped.patrol.clear();
}

inline void UpdateGangPoliceSupport(CPed& ped, bool configured,
    bool pursuing, bool protectedPlayer, bool seesPlayer) {
    const bool support = !protectedPlayer && AmbientGangAvailable(ped) &&
        GangJoinsPolice(configured, pursuing, ped.fortBaxterSoldier, ped.scriptHandle >= 0);
    if (ped.gangPoliceSupport) {
        // # A personal dispute survives the end of a police pursuit.
        if (ped.personallyProvoked || ped.playerDamaged) ped.gangPoliceSupport = false;
        else if (!support) {
            ped.gangPoliceSupport = false;
            ped.hostile = false;
            if (ped.state == ePedState::Combat && !ped.melee.active && !ped.ranged.active)
                ped.state = ePedState::Walk;
        }
    }
    if (!support || !seesPlayer || ped.hostile || ped.halloweenDefending ||
        (ped.fleeActive && !ped.fleeFromPlayer) || ped.coughTime > 0) return;
    ped.gangPoliceSupport = true;
    ped.hostile = true;
    ped.clearFlee();
    ped.clearGunThreat();
    LeaveGangPatrol(ped);
    ped.state = ePedState::Combat;
}
