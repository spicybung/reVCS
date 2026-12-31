// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/peds/Fall.h"
#include "src/weapons/DeathGround.h"
#include "src/peds/PlayerPed.h"
#include "src/core/Game.h"

inline CVcsAirPose VcsPlayerAirPose(const CGame& runtime) {
    if(runtime.health<=0||runtime.occupiedVehicle>=0||runtime.extendedMovement.busy()||
        runtime.playerWater.active||runtime.debugMovement!=eDebugMovement::Walking)return {};
    return VcsAirbornePose(runtime.playerFall,runtime.jumpLaunching,
        runtime.jumpLaunchTime,runtime.grounded,runtime.landingTime);
}

inline CVcsAirPose VcsMissionAirPose(const CMissionCombatState& combat) {
    if(!combat.gravityPositionValid||combat.water.active)return {};
    return VcsAirbornePose(combat.fall,false,0,combat.grounded,combat.landingTime);
}

inline bool SampleVcsAirPose(CPedAnimations& animation,
    const CModelFile& model,const CVcsAirPose& pose,
    const CWorld& world,const CVector& feet,float heading,
    bool grounded,float presentationSeconds,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true) {
    if(pose.animation<0)return false;
    blend.upperActive=false;
    blend.weaponAiming=false;
    blend.weaponAimBlend=0;
    blend.weaponAimDirectionValid=false;
    const bool contact=pose.landing||pose.animation==136;
    const auto motion=pose.landing?ePedMotion::Land:ePedMotion::Fall;
    // # The landing roll enters on frame 14. Advance its blend on the same presentation clock as the preceding glide, independent of that offset.
    const float blendRate=pose.animation==142?4.f:
        pose.animation==147||pose.animation==139?10.f:8.f;
    if(!animation.sampleRetailAnimationId(model,pose.animation,pose.seconds,points,error,0,
        &blend.boneFrames,motion,-1,1,skinGeometry||contact,&blend.poseTransition,blendRate,
        VcsFallAssociationFlags(pose.animation,pose.landing),presentationSeconds,true))
        return false;
    if(contact&&!points.empty()) {
        auto ground=FindPedGround(world,model,feet,heading,1.8f);
        // # A ledge or vehicle can support the body while the centre ray misses.
        if(!ground.valid&&grounded&&!model.previewPoints().empty()) {
            const auto& bind=model.previewPoints();
            const auto sole=std::min_element(bind.begin(),bind.end(),
                [](const auto& a,const auto& b){return a.z<b.z;});
            ground={0,0,sole->z,true};
        }
        const bool rolling=pose.animation==139||pose.animation==147;
        if(!GroundPedPose(model,ground,points,&blend.boneFrames,
            &blend.poseTransition,error,grounded&&rolling))return false;
    }
    if(!skinGeometry)points.clear();
    return true;
}
