// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "WeaponTypes.h"
#include "src/control/RunningScript.h"
#include <cmath>

template<class Runtime>
CVector MuzzleFlashPosition(const CParticle& particle,
    const Runtime& runtime) {
    if(particle.kind!=eParticleKind::MuzzleFlash)return particle.position;
    CVector point=particle.position;
    bool valid=false;
    const auto matches=[&](size_t weapon) {
        return weapon<runtime.weapons.size()&&runtime.weapons[weapon].nativeId==particle.muzzleWeapon;
    };
    switch(particle.muzzleOwner) {
    case eMuzzleOwner::Player:
        if(runtime.health>0&&matches(runtime.equippedWeapon)) {
            point=runtime.playerMuzzle;valid=runtime.playerMuzzleValid;
        }
        break;
    case eMuzzleOwner::AmbientPed:
        if(particle.muzzleHandle>=0&&size_t(particle.muzzleHandle)<runtime.pedestrians.size()) {
            const auto& ped=runtime.pedestrians[size_t(particle.muzzleHandle)];
            if(ped.health>0&&ped.speechIdentity==particle.muzzleIdentity&&matches(ped.weapon)) {
                point=ped.weaponMuzzle;valid=ped.weaponMuzzleValid;
            }
        }
        break;
    case eMuzzleOwner::MissionPed: {
        if(!runtime.missionEnvironment)break;
        const auto character=runtime.missionEnvironment->missionCharacters.find(particle.muzzleHandle);
        if(character==runtime.missionEnvironment->missionCharacters.end()||
            !character->second.alive||character->second.health<=0||character->second.removeFromWorld||
            character->second.speechIdentity!=particle.muzzleIdentity)break;
        const auto found=runtime.missionCombat.find(particle.muzzleHandle);
        if(found!=runtime.missionCombat.end()&&matches(found->second.weapon)) {
            point=found->second.muzzle;valid=found->second.muzzleValid;
        }
        break;
    }
    default:break;
    }
    if(!valid||!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z))
        return particle.position;
    // # Keep a flash at its emission point if the owner teleports during its lifetime.
    if(std::hypot(point.x-particle.position.x,point.y-particle.position.y,
        point.z-particle.position.z)>3.0f)return particle.position;
    return point;
}
