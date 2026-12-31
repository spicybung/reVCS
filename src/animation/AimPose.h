// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Attachments.h"
#include "PlayerPoseFrame.h"
#include "src/weapons/Weapon.h"
#include "src/peds/PlayerPed.h"

inline void ClearPoseTarget(CAnimationBlendState& blend) {
    blend.weaponAimYaw=blend.weaponAimPitch=0;
    blend.weaponAimDirectionValid=false;
    blend.hasWeaponModelTarget=false;
    blend.weaponModelTarget={};
}

inline bool SetPoseTarget(CAnimationBlendState& blend,
    const CModelFile& model,const std::array<float,16>& frame,const CVector& target) {
    ClearPoseTarget(blend);
    std::array<float,3> local{};
    if(!AimModelTarget(frame,target,local))return false;
    const auto& bones=model.armatureBones();
    const auto joint=std::find_if(bones.begin(),bones.end(),[](const auto& bone){return bone.boneId==22;});
    std::array<float,3> origin{};
    if(joint!=bones.end()) {
        if(blend.boneFrames.size()==bones.size()) {
            const auto& shoulder=blend.boneFrames[size_t(joint-bones.begin())];
            origin={shoulder[12],shoulder[13],shoulder[14]};
        } else if(joint->hasPreviewPosition) {
            const auto& shoulder=joint->previewPosition;
            origin={shoulder.x,shoulder.y,shoulder.z};
        }
    }
    const float x=local[0]-origin[0],y=local[1]-origin[1],z=local[2]-origin[2];
    const float horizontal=std::hypot(x,y);
    if(!std::isfinite(horizontal)||!std::isfinite(z)||(horizontal<.0001f&&std::abs(z)<.0001f))return false;
    constexpr float degrees=57.2957795131f;
    if(horizontal>=.0001f)
        blend.weaponAimYaw=std::remainder(std::atan2(y,x)*degrees-PedModelForwardAngle(model),360.f);
    blend.weaponAimPitch=std::atan2(z,horizontal)*degrees;
    blend.weaponModelTarget=local;
    blend.hasWeaponModelTarget=true;
    blend.weaponAimDirectionValid=true;
    return true;
}

inline void SetStandingPoseTarget(CAnimationBlendState& blend,
    const CModelFile& model,const CVector& target) {
    const auto& actor=blend.pedFrame;
    std::array<float,16> frame{};
    if(StandingPedWorldFrame(model,actor.position,actor.heading,actor.height,frame,actor.width))
        SetPoseTarget(blend,model,frame,target);
    else ClearPoseTarget(blend);
}

inline CVector PlayerPoseFocus(const CGame& runtime) {
    if(runtime.playerTorsoValid)return runtime.playerTorso;
    auto point=runtime.playerPosition;
    point.z+=1.1f;
    return point;
}

inline bool MissionPoseFocus(const CGame& runtime,
    const CScriptWorld& world,int32_t handle,const CMissionCombatState& combat,
    CVector& point) {
    if(combat.poseTargetValid) {
        point=combat.poseTarget;
        return true;
    }
    const auto target=world.characterTargets.find(handle);
    if(target==world.characterTargets.end())return MissionVehicleAimPoint(runtime,handle,point);
    const int32_t other=target->second.handle;
    if(target->second.kind==CScriptWorld::TargetKind::Object) {
        const auto object=std::find_if(world.objects.begin(),world.objects.end(),
            [&](const auto& entry){return entry.handle==other;});
        if(object==world.objects.end()||!object->damage.visible||object->damage.renderDamaged)return false;
        point={object->x,object->y,object->z};
        return true;
    }
    if(target->second.kind!=CScriptWorld::TargetKind::Character||handle==other)return false;
    if(other==(0)) {
        if(runtime.health<=0)return false;
        point=PlayerPoseFocus(runtime);
        return true;
    }
    const auto actor=world.missionCharacters.find(other);
    if(actor==world.missionCharacters.end()||!actor->second.alive||actor->second.health<=0||
        actor->second.removeFromWorld)return false;
    const auto pose=runtime.missionCombat.find(other);
    point=pose!=runtime.missionCombat.end()&&pose->second.anchorsValid?pose->second.torso:
        CVector{actor->second.x,actor->second.y,actor->second.z+1.1f};
    return true;
}

inline bool MissionPoseTarget(CAnimationBlendState& blend,const CModelFile& model,
    const CGame& runtime,const CScriptWorld& world,int32_t handle,
    const CScriptWorld::Character& character,const CMissionCombatState& combat,float height) {
    ClearPoseTarget(blend);
    CVector target{};
    if(!MissionPoseFocus(runtime,world,handle,combat,target))return false;
    std::array<float,16> frame{};
    if(character.attached) {
        std::array<float,16> parent{},root{};
        {
            if(!VcsCharacterEntityFrame(world,handle,root))return false;
        }
        frame=VehicleMatrixProduct(root,ScriptObjectMatrix(
            0,0,0,0,0,90-PedModelForwardAngle(model)));
    } else if(!StandingPedWorldFrame(model,{character.x,character.y,character.z},
        character.heading+90,height,frame))return false;
    return SetPoseTarget(blend,model,frame,target);
}
