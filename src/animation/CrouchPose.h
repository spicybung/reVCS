// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/peds/PlayerPed.h"
#include "src/weapons/Weapon.h"

inline bool SampleCrouchPose(CScriptWorld& world,
    CGame& runtime,int32_t handle,CPedAnimations& animation,
    const CModelFile& model,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true) {
    const bool player=handle==0;
    const auto character=world.missionCharacters.find(handle);
    if(!player&&character==world.missionCharacters.end())return false;
    const auto& crouch=player?world.playerCrouch:character->second.crouch;
    const bool seated=player?world.inVehicle:character->second.vehicle>=0&&
        !(character->second.attached);
    if(seated||(!crouch.active&&!crouch.poseFade.present))return false;
    const int32_t phase=CrouchWeaponAnimation(runtime,handle);
    const CCrouchWeaponPose* weaponPose=nullptr;
    if(phase!=155) {
        if(player)weaponPose=&runtime.playerCrouchPose;
        else {
            const auto combat=runtime.missionCombat.find(handle);
            if(combat!=runtime.missionCombat.end())weaponPose=&combat->second.crouchPose;
        }
    }
    int group=0;
    float seconds=float(world.gameMilliseconds-crouch.startedAt)*.001f;
    float weight=crouch.poseFade.at(world.gameMilliseconds);
    if(weaponPose) {
        const auto definition=std::find_if(runtime.weapons.begin(),runtime.weapons.end(),
            [&](const auto& weapon){return weapon.nativeId==weaponPose->nativeWeapon;});
        if(definition==runtime.weapons.end())return false;
        group=definition->animationGroup;
        seconds=float(world.gameMilliseconds-weaponPose->startedAt)*.001f+weaponPose->offset;
        weight=CrouchWeaponPoseWeight(*weaponPose,world.gameMilliseconds);
    }
    return animation.sampleCrouchPose(model,weaponPose?phase:crouch.poseAnimation,group,
        seconds,weight,blend,points,error,skinGeometry);
}

inline bool SamplePspOfficerCrouch(CPedAnimations& animation,
    const CModelFile& model,const CPed& ped,const CWeaponDefinition& weapon,
    CAnimationBlendState& blend,std::vector<CModelPoint>& points,
    std::string& error,bool skinGeometry=true) {
    if(!weapon.vcsPsp||ped.extendedCrouchBlend<=0)return false;
    if(!ped.extendedCrouch||ped.extendedCrouchBlend<1) {
        const float duration=animation.retailAnimationDuration(155,0);
        if(duration<=0)return false;
        const float elapsed=ped.extendedCrouch?ped.extendedCrouchTime:duration;
        return animation.sampleCrouchPose(model,155,0,elapsed,ped.extendedCrouchBlend,
            blend,points,error,skinGeometry);
    }
    const auto& action=ped.ranged;
    if(action.active&&action.weapon==ped.weapon&&(action.animationId==215||action.animationId==217))
        return animation.sampleCrouchPose(model,action.animationId,weapon.animationGroup,
            action.time,action.blend,blend,points,error,skinGeometry);
    return animation.sampleCrouchPose(model,215,weapon.animationGroup,
        std::min(ped.extendedCrouchTime,weapon.crouchLoopStart),1,blend,points,error,skinGeometry);
}
