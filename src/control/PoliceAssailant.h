// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/audio/CharacterAudio.h"
#include "RunningScript.h"
#include "src/core/Game.h"
#include "PoliceResponse.h"
#include <algorithm>
#include <cmath>

inline void VcsPoliceRememberAssailant(CGame& runtime,
    size_t victimIndex, int attackerIndex, bool playerAttack, bool damageApplied) {
    if (victimIndex >= runtime.pedestrians.size() || !damageApplied) return;
    auto& officer = runtime.pedestrians[victimIndex];
    if (!officer.isPolice(runtime.crime.vcs) || officer.scriptHandle >= 0) return;
    if (playerAttack) {
        officer.policeAssailantIdentity = 0;
        officer.policeAssailantMissionHandle = -1;
        officer.policeAssailantUntil = 0;
        return;
    }
    if (officer.health <= 0 || attackerIndex < 0 || size_t(attackerIndex) >= runtime.pedestrians.size() ||
        size_t(attackerIndex) == victimIndex || !std::isfinite(runtime.elapsed)) return;
    auto& attacker = runtime.pedestrians[size_t(attackerIndex)];
    if (attacker.scriptHandle >= 0 || attacker.health <= 0 || attacker.isPolice(runtime.crime.vcs)) return;
    if (!attacker.speechIdentity) attacker.speechIdentity = NewCharacterSpeechIdentity();
    officer.policeAssailantIdentity = attacker.speechIdentity;
    officer.policeAssailantMissionHandle = -1;
    officer.policeAssailantUntil = runtime.elapsed + (VcsPoliceResponse::OfficerPursuitMemory);
    officer.clearFlee();
    officer.state = ePedState::Combat;
}

inline void VcsPoliceRememberMissionAssailant(CGame& runtime,
    size_t victimIndex, int32_t attackerHandle, bool damageApplied) {
    if (!runtime.missionEnvironment || !damageApplied ||
        victimIndex >= runtime.pedestrians.size() || attackerHandle <= 0 ||
        !std::isfinite(runtime.elapsed)) return;
    auto& officer = runtime.pedestrians[victimIndex];
    if (officer.scriptHandle >= 0 || !officer.isPolice(runtime.crime.vcs) || officer.health <= 0) return;
    const auto attacker = runtime.missionEnvironment->missionCharacters.find(attackerHandle);
    if (attacker == runtime.missionEnvironment->missionCharacters.end() ||
        !attacker->second.alive || attacker->second.health <= 0 || attacker->second.type == 6) return;
    if (!attacker->second.speechIdentity)
        attacker->second.speechIdentity = NewCharacterSpeechIdentity();
    officer.policeAssailantIdentity = attacker->second.speechIdentity;
    officer.policeAssailantMissionHandle = attackerHandle;
    officer.policeAssailantUntil = runtime.elapsed + (VcsPoliceResponse::OfficerPursuitMemory);
    officer.clearFlee();
    officer.state = ePedState::Combat;
}

inline int VcsPoliceFindAssailant(CGame& runtime,
    size_t victimIndex, size_t actorCount) {
    if (victimIndex >= runtime.pedestrians.size()) return -1;
    auto& officer = runtime.pedestrians[victimIndex];
    if (!officer.policeAssailantIdentity) return -1;
    if (officer.policeAssailantMissionHandle >= 0) return -1;
    if (officer.scriptHandle < 0 && officer.isPolice(runtime.crime.vcs) && officer.health > 0 &&
        std::isfinite(runtime.elapsed) && runtime.elapsed <= officer.policeAssailantUntil) {
        const size_t limit = std::min(actorCount, runtime.pedestrians.size());
        for (size_t index = 0; index < limit; ++index) {
            const auto& target = runtime.pedestrians[index];
            if (index != victimIndex && target.speechIdentity == officer.policeAssailantIdentity &&
                target.scriptHandle < 0 && target.health > 0 && target.renderAlpha &&
                !target.water.active && !target.isPolice(runtime.crime.vcs)) return int(index);
        }
    }
    officer.policeAssailantIdentity = 0;
    officer.policeAssailantMissionHandle = -1;
    officer.policeAssailantUntil = 0;
    return -1;
}

inline int32_t VcsPoliceFindMissionAssailant(CGame& runtime,
    size_t victimIndex) {
    if (victimIndex >= runtime.pedestrians.size()) return -1;
    auto& officer = runtime.pedestrians[victimIndex];
    if (!officer.policeAssailantIdentity || officer.policeAssailantMissionHandle < 0) return -1;
    if (officer.scriptHandle < 0 && officer.isPolice(runtime.crime.vcs) && officer.health > 0 &&
        std::isfinite(runtime.elapsed) && runtime.elapsed <= officer.policeAssailantUntil &&
        runtime.missionEnvironment) {
        const auto target = runtime.missionEnvironment->missionCharacters.find(officer.policeAssailantMissionHandle);
        if (target != runtime.missionEnvironment->missionCharacters.end() && target->second.alive &&
            target->second.health > 0 && target->second.visible && !target->second.removeFromWorld &&
            target->second.type != 6 && target->second.speechIdentity == officer.policeAssailantIdentity)
            return target->first;
    }
    officer.policeAssailantIdentity = 0;
    officer.policeAssailantMissionHandle = -1;
    officer.policeAssailantUntil = 0;
    return -1;
}

inline bool VcsPoliceAssailantAimTarget(const CGame& runtime,
    const std::vector<CTrafficActor>& actors, size_t officerIndex,
    CVector& position) {
    if (officerIndex >= runtime.pedestrians.size()) return false;
    const auto& officer=runtime.pedestrians[officerIndex];
    if (!officer.policeAssailantIdentity || !officer.isPolice(runtime.crime.vcs) || officer.scriptHandle>=0 ||
        officer.health<=0 || !std::isfinite(runtime.elapsed) ||
        runtime.elapsed>officer.policeAssailantUntil) return false;
    if (officer.policeAssailantMissionHandle>=0) {
        if (!runtime.missionEnvironment) return false;
        const auto target=runtime.missionEnvironment->missionCharacters.find(officer.policeAssailantMissionHandle);
        if (target==runtime.missionEnvironment->missionCharacters.end() || !target->second.alive ||
            target->second.health<=0 || !target->second.visible || target->second.removeFromWorld ||
            target->second.type==6 || target->second.speechIdentity!=officer.policeAssailantIdentity) return false;
        const auto pose=runtime.missionCombat.find(target->first);
        position=pose!=runtime.missionCombat.end()&&pose->second.anchorsValid ? pose->second.torso :
            CVector{target->second.x,target->second.y,target->second.z+1.1f};
    } else {
        const size_t count=std::min(actors.size(),runtime.pedestrians.size());
        bool found=false;
        for (size_t index=0;index<count;++index) {
            const auto& target=runtime.pedestrians[index];
            if (index==officerIndex || target.speechIdentity!=officer.policeAssailantIdentity ||
                target.scriptHandle>=0 || target.health<=0 || !target.renderAlpha ||
                target.water.active || target.isPolice(runtime.crime.vcs)) continue;
            position=target.torsoValid?target.torso:CVector{
                actors[index].position.x,actors[index].position.y,actors[index].position.z+1.1f};
            found=true;
            break;
        }
        if (!found) return false;
    }
    return std::isfinite(position.x)&&std::isfinite(position.y)&&std::isfinite(position.z);
}
