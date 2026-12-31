// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "MobileAnim.h"
#include "src/vehicles/VehicleBailout.h"
#include "src/vehicles/VehicleVictimRecovery.h"

inline bool SampleRiderPose(CPedAnimations& animation,
    const CModelFile& model,int32_t id,float elapsed,float blendRate,
    const CWorld& world,const CVector& feet,float heading,
    bool grounded,float clock,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true) {
    blend.upperActive=false;
    blend.weaponAiming=false;
    blend.weaponAimBlend=0;
    blend.weaponAimDirectionValid=false;

    // # The fall and get-up tracks lower the pelvis relative to standing height. Use the landing basis throughout the flight, hold and recovery.
    auto ground=FindPedGround(world,model,feet,heading,1.8f);
    const auto& bind=model.previewPoints();
    if(grounded&&!bind.empty()) {
        const auto sole=std::min_element(bind.begin(),bind.end(),
            [](const auto& a,const auto& b){return a.z<b.z;});
        // # A rider can land on another vehicle above the road.
        if(!ground.valid||ground.height<sole->z-.08f)ground={0,0,sole->z,true};
    }
    const bool needSkin=skinGeometry||ground.valid;
    if(!animation.sampleRetailAnimationId(model,id,elapsed,points,error,0,&blend.boneFrames,
        ePedMotion::Land,-1,1,needSkin,&blend.poseTransition,blendRate,-1,clock,true)) {
        const auto motion=grounded?ePedMotion::Land:ePedMotion::Fall;
        if(!animation.sampleMovementAction(model,motion,elapsed,points,error,-1,&blend.boneFrames,
            needSkin,&blend.poseTransition,clock))return false;
    }
    if(ground.valid&&!GroundPedPose(model,ground,points,&blend.boneFrames,
        &blend.poseTransition,error,grounded))return false;
    if(!skinGeometry)points.clear();
    return true;
}

inline bool SampleVehicleFall(CPedAnimations& animation,
    const CModelFile& model,const CGame& runtime,
    const std::vector<CTrafficActor>& vehicles,const CVcsPedFallState& fall,
    const CWorld& world,const CVector& feet,float heading,float clock,
    CAnimationBlendState& blend,std::vector<CModelPoint>& points,
    std::string& error,bool skinGeometry=true) {
    if(CarjackedAnimation(fall,runtime.crime.vcs))
        return SampleVcsCarjackedContinuation(animation,model,runtime,vehicles,fall,
            feet,heading,clock,blend,points,error,skinGeometry);
    return SampleRiderPose(animation,model,fall.animation(),fall.time,
        VcsPedFallPoseBlend(fall,true),world,feet,heading,fall.grounded,clock,
        blend,points,error,skinGeometry);
}

inline bool SamplePlayerVehicleExit(CPedAnimations& animation,
    const CModelFile& model,const CGame& runtime,
    const std::vector<CTrafficActor>& vehicles,const CWorld& world,
    const CVector& feet,float heading,float clock,CAnimationBlendState& blend,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry=true) {
    if(runtime.playerJetSkiFallActive)
        return SampleVehicleFall(animation,model,runtime,vehicles,runtime.playerJetSkiFall,
            world,feet,heading,clock,blend,points,error,skinGeometry);
    const auto& pose=runtime.vehicleExitPose;
    if(!pose.active)return false;
    if(pose.nativeBikeFall)
        return SampleRiderPose(animation,model,pose.animation,pose.elapsed,
            VehicleExitPoseBlend(pose),world,feet,heading,runtime.grounded,clock,
            blend,points,error,skinGeometry);
    return animation.sampleRetailAnimationId(model,pose.animation,pose.elapsed,points,error,
        pose.group,&blend.boneFrames,ePedMotion::Idle,-1,1,skinGeometry,
        &blend.poseTransition,VehicleExitPoseBlend(pose),-1,-1,true);
}
