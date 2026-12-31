// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "RunningScript.h"
#include <algorithm>
#include <cmath>

inline bool MissionPedGangDamageAllowed(bool vcs, uint16_t mask, int32_t attackerType) {
    if (attackerType < 7 || attackerType >= (23)) return true;
    return (mask & (uint16_t(1) << (attackerType - 7))) != 0;
}

inline bool MissionPedCanAttackPlayer(const CScriptWorld& world,
    int32_t handle, bool meleeWeapon) {
    const auto actor = world.missionCharacters.find(handle);
    if (actor == world.missionCharacters.end()) return false;
    const auto& character = actor->second;
    // # Native 100D60/101F40 applies the player's ignore flag to active kill objectives too.
    if (world.everyoneIgnoresPlayer) return false;
    // # Native 219A78 allows cops, melee attacks and the explicit mission flag.
    if (character.type == 6 || meleeWeapon || character.creationSource != 2 ||
        character.behavior.canAttackPlayerWithCops) return true;
    for (const auto& entry : world.missionCharacters) {
        const auto& other = entry.second;
        if (entry.first == handle || other.type != 6 || !other.alive || other.health <= 0 ||
            other.currentWeapon < 19 || other.currentWeapon >= 36 ||
            std::hypot(world.x - other.x, world.y - other.y, world.z - other.z) >= 30)
            continue;
        const auto target = world.characterTargets.find(entry.first);
        if (target != world.characterTargets.end() &&
            target->second.kind == CScriptWorld::TargetKind::Character &&
            target->second.handle == 0) return false;
    }
    return true;
}

inline bool MissionPedCanDuckAtThreat(const CScriptWorld::Character& character,
    bool armedThreat) {
    // # Native 1009F8 fixes the no-duck flag for mission cops/gangs unless 0543 permits normal handling.
    const bool restrictedType = character.type == 6 || (character.type >= 7 && character.type < 16);
    return !(armedThreat && character.creationSource == 2 && restrictedType &&
        !character.behavior.allowDuckAgainstArmedTargets);
}

inline float MissionPedInstantHitDamage(const CScriptWorld::Character& character,
    int32_t weapon, float damage) {
    // # 2C6B84 selects the same saturated fourfold branch used for uncontrolled/crouched victims.
    if (character.behavior.useUncontrolledWeaponDamage && weapon >= 19 && weapon < 36)
        return std::min(255.0f, damage * 4.0f);
    return damage;
}
