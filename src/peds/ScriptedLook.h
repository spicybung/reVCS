// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/control/RunningScript.h"
#include "PlayerPed.h"
#include "src/weapons/WeaponAttachment.h"

inline bool ApplyScriptedPedLook(CScriptWorld& world,bool vcs,int32_t handle,
    const CModelFile& model,const std::array<float,16>& modelWorld,
    const CVector& actorPosition,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true,
    bool drivingOrDragged=false) {
    const auto found=world.scriptedPedLooks.find(handle);
    if(world.resolvingScriptedLookTarget||found==world.scriptedPedLooks.end()||
        (!found->second.active&&!found->second.restoring))return true;
    auto& task=found->second;
    const auto character=world.missionCharacters.find(handle);
    const bool player=handle==(0);
    if((player&&world.health<=0)||(!player&&(character==world.missionCharacters.end()||
        !character->second.alive||character->second.health<=0))) {
        world.scriptedPedLooks.erase(found);return true;
    }
    CPedLookPose look;
    look.state=&task.pose;look.modelWorld=modelWorld;
    look.actorPosition={actorPosition.x,actorPosition.y,actorPosition.z};
    look.milliseconds=world.gameMilliseconds;
    look.modelForwardAngle=PedModelForwardAngle(model);
    look.looking=task.active;
    const int32_t animationGroup=player?0:character->second.animationGroup;
    const auto wait=world.waitAnimations.find(handle);
    const bool ducking=(player?world.playerCrouch.active:character->second.crouch.active)||
        (wait!=world.waitAnimations.end()&&wait->second.state==14);
    const bool aiming=blend.weaponAiming&&blend.weaponAimDirectionValid;
    look.allowTorso=!aiming&&!drivingOrDragged&&!ducking;
    if(task.active) {
        if(task.target==handle) {
            CVector component;
            if(!PoseBoneWorldPoint(model,blend.boneFrames,3,modelWorld,component)) {
                error="Native looking cannot resolve the actor's torso component.";return false;
            }
            look.targetPosition={component.x,component.y,component.z};
        } else {
            if(!world.characterBoneMatrix) {
                error="Native looking requires the live target skeleton.";return false;
            }
            struct TargetSampling {
                bool& active;
                explicit TargetSampling(bool& value):active(value) {active=true;}
                ~TargetSampling() {active=false;}
            } sampling(world.resolvingScriptedLookTarget);
            std::array<float,16> target;
            if(!world.characterBoneMatrix(task.target,3,target)) {
                return true;
            }
            look.targetPosition={target[12],target[13],target[14]};
        }
    }
    if(!ApplyNativePedLook(model,look,blend.boneFrames,points,error,skinGeometry))return false;
    if(task.restoring&&task.pose.restored)task.restoring=false;
    return true;
}

inline bool ApplyStandingPedLook(CScriptWorld& world,bool vcs,int32_t handle,
    const CModelFile& model,const CVector& position,float heading,
    CAnimationBlendState& blend,std::vector<CModelPoint>& points,
    std::string& error,bool skinGeometry=true,float height=1.8f) {
    if(world.resolvingScriptedLookTarget||!world.scriptedPedLooks.count(handle))return true;
    std::array<float,16> frame;
    if(!StandingPedWorldFrame(model,position,heading,height,frame)) {
        error="Native looking cannot resolve the actor's model transform.";return false;
    }
    return ApplyScriptedPedLook(world,vcs,handle,model,frame,position,blend,
        points,error,skinGeometry);
}

inline std::array<float,16> PedLookSeatFrame(const CModelFile& model,
    const std::array<float,16>& seat,const std::array<float,3>& anchor={}) {
    const float angle=(90-PedModelForwardAngle(model))*.0174532925199433f;
    const float cosine=std::cos(angle),sine=std::sin(angle);
    auto frame=seat;
    for(size_t row=0;row<3;++row) {
        frame[row]=seat[row]*cosine+seat[4+row]*sine;
        frame[4+row]=-seat[row]*sine+seat[4+row]*cosine;
        frame[12+row]+=seat[row]*anchor[0]+seat[4+row]*anchor[1]+seat[8+row]*anchor[2];
    }
    return frame;
}
