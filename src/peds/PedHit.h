// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "PlayerPed.h"
#include "src/core/Game.h"
#include "src/vehicles/VehicleOccupants.h"
#include <algorithm>
#include <cmath>

inline bool VcsPedHitSpheres(const std::vector<CNativePedBoneFrame>& pose,
    const VehicleMatrix& entity,
    std::vector<CScriptWorld::CharacterHitSphere>& output) {
    struct Node {uint32_t tag;uint8_t piece;float x,z,radius;};
    static constexpr Node nodes[]={{5,6,0,.05f,.15f},{3,0,0,.15f,.2f},{3,0,0,-.05f,.25f},
        {3,1,0,-.25f,.25f},{32,2,.03f,-.05f,.16f},{22,3,-.03f,-.05f,.16f},
        {42,4,0,.15f,.2f},{52,5,0,.15f,.2f},{43,4,0,.15f,.15f},{53,5,0,.15f,.15f}};
    output.clear();
    const auto finite=[](float value){return std::isfinite(value);};
    if(pose.empty()||!std::all_of(entity.begin(),entity.end(),finite)||
        std::any_of(pose.begin(),pose.end(),[&](const auto& bone) {
            return !std::all_of(bone.matrix.begin(),bone.matrix.end(),finite);
        }))return false;
    std::vector<CScriptWorld::CharacterHitSphere> spheres;
    spheres.reserve(std::size(nodes));
    for(const auto& node:nodes) {
        const auto bone=std::find_if(pose.begin(),pose.end(),
            [&](const auto& value){return value.tag==node.tag;});
        if(bone==pose.end())return false;
        CScriptWorld::CharacterHitSphere sphere;
        sphere.center=VehicleTransformPoint(entity,
            {bone->matrix[12]+node.x,bone->matrix[13],bone->matrix[14]+node.z});
        sphere.radius=node.radius;sphere.piece=node.piece;
        if(!std::all_of(sphere.center.begin(),sphere.center.end(),finite))return false;
        spheres.push_back(sphere);
    }
    output=std::move(spheres);return true;
}

inline bool VcsBoatDriverHitSpheres(const CScriptWorld& world,
    const CGame& runtime,int32_t handle,const CModelFile& model,
    CPedAnimations& animation,const CAnimationBlendState* blend,
    std::vector<CScriptWorld::CharacterHitSphere>& output) {
    output.clear();
    const auto found=world.missionCharacters.find(handle);
    if(found==world.missionCharacters.end()||model.modelKind()!=eModelKind::PedModel)return false;
    const auto& character=found->second;
    if(character.attached||character.vehicle<0||character.passengerSeat>=0||
        character.animationId>=0||character.lookAtCharacter>=0||character.currentWeapon!=0||
        character.threatVisible||character.attackTimers.shootDeadline>world.gameMilliseconds||
        character.attackTimers.attackDeadline>world.gameMilliseconds||character.crouch.active||
        character.crouch.poseFade.present||world.scriptedCharacterAnimations.count(handle)||
        world.vcsPedFalls.count(handle)||
        world.vcsCharacterExitingVehicle(handle)||!world.residentModels.count(character.model))return false;
    const auto target=world.characterTargets.find(handle);
    if(target!=world.characterTargets.end()&&target->second.kind!=CScriptWorld::TargetKind::None)
        return false;
    if(blend&&(blend->upperActive||blend->weaponAiming||blend->weaponReloading||
        blend->weaponAimBlend>0||blend->weaponAnimationTime>=0||blend->seatedDriveBy.ready))return false;
    const auto task=world.characterVehicleTasks.find(handle);
    if(task!=world.characterVehicleTasks.end()&&
        (task->second.animating||task->second.exiting||task->second.hijacking))return false;
    const auto combat=runtime.missionCombat.find(handle);
    if(combat!=runtime.missionCombat.end()&&
        (combat->second.contact.active()||combat->second.melee.active||combat->second.crouchPose.active()||
            combat->second.cooldown>0||combat->second.reloading>0))return false;
    const auto car=world.missionVehicles.find(character.vehicle);
    if(car==world.missionVehicles.end()||car->second.deleted||car->second.driver!=handle||
        car->second.spawnedSlot<0||size_t(car->second.spawnedSlot)>=runtime.vehicles.size())return false;
    const auto& vehicle=runtime.vehicles[size_t(car->second.spawnedSlot)];
    const auto& definition=vehicle.nativeDefinition;
    if((vehicle.scriptHandle!=character.vehicle||definition.modelId!=uint32_t(car->second.model))||definition.nativeType!=1||!definition.hasNativeDummies||
        !definition.hasNativeHandling||(definition.modelFlags&0x400u)==0||!world.vehicleWorldMatrix)return false;
    VehicleMatrix entity;
    if(!world.vehicleWorldMatrix(character.vehicle,entity))return false;
    const auto seat=VehicleTransformPoint(entity,definition.dummyPositions[0]);
    std::copy(seat.begin(),seat.end(),entity.begin()+12);
    std::vector<CNativePedBoneFrame> pose;
    std::string error;
    return animation.sampleVcsBoatDriverPose(model,definition,pose,error)&&
        VcsPedHitSpheres(pose,entity,output);
}

// # Keep the hit areas on the animated bones.
inline bool PedHitSpheres(const std::vector<CModelBone>& bones,
    const std::vector<std::array<float,16>>& pose,const VehicleMatrix& root,
    std::vector<CScriptWorld::CharacterHitSphere>& output,bool seated=false) {
    struct Node {uint32_t bone;uint8_t piece;float x,z,radius;};
    static constexpr Node nodes[]={{5,6,0,.05f,.15f},{3,0,0,.15f,.2f},{3,0,0,-.05f,.25f},
        {3,1,0,-.25f,.25f},{32,2,.03f,-.05f,.16f},{22,3,-.03f,-.05f,.16f},
        {42,4,0,.15f,.2f},{52,5,0,.15f,.2f},{43,4,0,.15f,.15f},{53,5,0,.15f,.15f}};
    output.clear();
    if(bones.size()!=pose.size()||!std::all_of(root.begin(),root.end(),[](float f){return std::isfinite(f);}))return false;
    const float scale=std::hypot(root[0],root[1],root[2]);
    if(!(scale>0))return false;
    for(const auto& node:nodes) {
        if(seated&&node.piece!=6)continue;
        const auto bone=std::find_if(bones.begin(),bones.end(),[&](const auto& value){return value.boneId==node.bone;});
        if(bone==bones.end())continue;
        const auto& frame=pose[size_t(bone-bones.begin())];
        CScriptWorld::CharacterHitSphere sphere;
        sphere.center=VehicleTransformPoint(root,{frame[12]+node.x,frame[13],frame[14]+(seated?.1f:node.z)});
        sphere.radius=(seated?.2f:node.radius)*scale;sphere.piece=node.piece;
        if(!std::all_of(sphere.center.begin(),sphere.center.end(),[](float f){return std::isfinite(f);}))continue;
        output.push_back(sphere);
    }
    return !output.empty();
}

inline VehicleMatrix PedGroundFrame(const std::vector<CModelPoint>& points,
    const std::array<float,3>& position,float heading,float modelForward,float height=1.75f,float bodyWidth=1.0f) {
    if(points.empty())return {};
    auto minimum=points.front(),maximum=minimum;
    for(const auto& point:points) {
        minimum.x=std::min(minimum.x,point.x);maximum.x=std::max(maximum.x,point.x);
        minimum.y=std::min(minimum.y,point.y);maximum.y=std::max(maximum.y,point.y);
        minimum.z=std::min(minimum.z,point.z);maximum.z=std::max(maximum.z,point.z);
    }
    const float scale=std::clamp(height/std::max(.001f,std::max({maximum.x-minimum.x,
        maximum.y-minimum.y,maximum.z-minimum.z})),.001f,10.0f);
    const float angle=(heading+90-modelForward)*.0174532925199433f,c=std::cos(angle),s=std::sin(angle);
    const float horizontal=scale*bodyWidth;
    const float x=-(minimum.x+maximum.x)*.5f*horizontal,y=-(minimum.y+maximum.y)*.5f*horizontal;
    return {c*horizontal,s*horizontal,0,0,-s*horizontal,c*horizontal,0,0,0,0,scale,0,
        position[0]+c*x-s*y,position[1]+s*x+c*y,position[2]-minimum.z*scale,1};
}
