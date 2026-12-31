// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "RunningScript.h"
#include "src/peds/PlayerPed.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/animation/VehicleEntryPose.h"
#include "src/vehicles/VehicleTransition.h"
#include "PoliceVehicle.h"
#include <algorithm>
#include <cmath>

// Warp the authored pelvis arc between the actual seat and collision-tested door.
inline bool SampleVehicleDoorPhase(CPedAnimations& animation,const CModelFile& model,
    const CVehiclePhaseSample& sample,const std::array<float,3>& doorPosition,
    const VehicleMatrix& seatFrame,const CVehicleAnimationOptions& options,
    std::vector<CModelPoint>& points,std::array<float,3>& anchor,std::string& error,
    std::vector<std::array<float,16>>* frames,bool applyMeshOffset) {
    CVehicleRootMotion root;
    if(!animation.sampleVehicleAction(model,VehiclePhaseAction(sample.phase),sample.fraction,
        options,points,error,&root,frames))return false;
    float minimumZ=1e9f,maximumZ=-1e9f;
    for(const auto& point:model.previewPoints())if(std::isfinite(point.z)) {
        minimumZ=std::min(minimumZ,point.z);maximumZ=std::max(maximumZ,point.z);
    }
    if(maximumZ<minimumZ) {error="Vehicle animation model has no finite body geometry.";return false;}
    float hipHeight=(maximumZ-minimumZ)*0.56f;
    for(const auto& bone:model.armatureBones())if(bone.boneId==1&&bone.hasPreviewPosition) {
        hipHeight=bone.previewPosition.z-minimumZ;break;
    }
    const auto door=VehicleInversePoint(seatFrame,{doorPosition[0],doorPosition[1],doorPosition[2]+(root.endGroundClearance>=0?root.endGroundClearance:hipHeight)});
    const float modelYaw=90.0f-PedModelForwardAngle(model);
    if(sample.phase==eVehiclePhase::GetIn)
        anchor=VehicleWarpMotion(root.start,root.current,root.end,door,{0,0,0},sample.fraction,modelYaw);
    else if(sample.phase==eVehiclePhase::GetOut)
        anchor=VehicleWarpMotion(root.start,root.current,root.end,{0,0,0},door,sample.fraction,modelYaw);
    else if(sample.phase==eVehiclePhase::CloseInside)anchor={0,0,0};
    else anchor=VehicleWarpMotion(root.start,root.current,root.end,door,door,sample.fraction,modelYaw);
    // # Keep the mesh and skeleton in the same space when a look task reskins the pose.
    if(applyMeshOffset) {
        const float yaw=modelYaw*.01745329251994329577f;
        const float x=std::cos(yaw)*anchor[0]+std::sin(yaw)*anchor[1];
        const float y=-std::sin(yaw)*anchor[0]+std::cos(yaw)*anchor[1];
        if(frames)for(auto& frame:*frames) {frame[12]+=x;frame[13]+=y;frame[14]+=anchor[2];}
        for(auto& point:points) {point.x+=x;point.y+=y;point.z+=anchor[2];}
    }
    return true;
}

inline CVehiclePhaseSample ScriptVehiclePhase(
    const CScriptWorld::CharacterVehicleTask& task,uint32_t now) {
    CVehiclePhaseTiming timing;timing.seconds=task.phaseSeconds;
    const auto action=task.exiting?eVehicleAction::Exit:
        task.hijacking?eVehicleAction::Hijack:eVehicleAction::Enter;
    const auto phase=SampleVehicleTransition(action,timing,float(now-task.startedAt)*.001f);
    // # A script can release the seat on the tick after the final clip ends.
    if(phase.phase==eVehiclePhase::Done&&phase.total>0&&task.animating)
        return SampleVehicleTransition(action,timing,std::nextafter(phase.total,0.f));
    return phase;
}

inline bool SampleScriptVehicleAnimation(CPedAnimations& animation,
    const CModelFile& model,const CScriptWorld::CharacterVehicleTask& task,
    uint32_t now,VehicleMatrix& seatFrame,std::vector<CModelPoint>& points,
    std::array<float,3>& anchor,std::string& error,std::vector<std::array<float,16>>* frames=nullptr,
    CAnimationTransition* transition=nullptr,const CVehicleDefinition* definition=nullptr,
    bool skinGeometry=true) {
    if(!task.animating)return false;
    const auto sample=ScriptVehiclePhase(task,now);
    if(sample.phase==eVehiclePhase::Approach||sample.phase==eVehiclePhase::Done)return false;
    CVehicleAnimationOptions options;
    if(definition) {
        options=animation.vehicleAnimationOptions(*definition);
        OrientVehicleEntryFrame(*definition,options.variant,sample.phase,sample.fraction,seatFrame);
    }
    if(task.quickJack)options.variant=eVehicleEntryVariant::QuickJack;
    options.passenger=task.seat>=0;options.low=task.low;options.rightHandSide=task.rightHandSide;
    options.rearDoor=task.seat>=1;
    options.boat=task.boat;options.rootMotion=true;options.seatRelative=true;
    options.skinGeometry=skinGeometry;
    options.elapsedSeconds=float(now)*.001f;options.transition=transition;
    return SampleVehicleDoorPhase(animation,model,sample,task.door,seatFrame,options,
        points,anchor,error,frames,false);
}

inline bool SamplePoliceCrewExit(CPedAnimations& animation,
    const CModelFile& model,const VcsPoliceVehicle::CrewExit& exit,unsigned nativeSeat,const VehicleMatrix& seatFrame,
    CVehicleAnimationOptions options,std::vector<CModelPoint>& points,std::string& error,
    std::vector<std::array<float,16>>* frames=nullptr) {
    options.rootMotion=true;options.seatRelative=true;options.passenger=nativeSeat>0;
    options.rightHandSide=(nativeSeat&1u)!=0;options.rearDoor=nativeSeat>=2;
    std::array<float,3> anchor{};
    return SampleVehicleDoorPhase(animation,model,exit.phase,
        {exit.destination.x,exit.destination.y,exit.destination.z},seatFrame,options,points,anchor,error,frames,true);
}

inline bool VerifyScriptVehicleTaskAnimations(CPedAnimations& animation,
    const CModelFile& model,const CScriptWorld::CharacterVehicleTask& task,
    const CVehicleDefinition& definition,std::string& error) {
    CVehiclePhaseTiming timing;
    timing.seconds=task.phaseSeconds;
    const auto action=task.exiting?eVehicleAction::Exit:
        task.hijacking?eVehicleAction::Hijack:eVehicleAction::Enter;
    auto options=animation.vehicleAnimationOptions(definition);
    if(task.quickJack)options.variant=eVehicleEntryVariant::QuickJack;
    options.passenger=task.seat>=0;
    options.rightHandSide=task.rightHandSide;
    options.low=task.low;
    options.rearDoor=task.seat>=1;
    options.boat=task.boat;
    options.rootMotion=true;
    options.seatRelative=true;
    std::vector<CModelPoint> points;
    for(eVehiclePhase phase:{eVehiclePhase::Align,eVehiclePhase::Open,
        eVehiclePhase::PullOut,eVehiclePhase::GetIn,
        eVehiclePhase::CloseInside,eVehiclePhase::GetOut,
        eVehiclePhase::CloseOutside}) {
        if(!(timing.seconds[unsigned(phase)]>0))continue;
        if(action==eVehicleAction::Exit&&phase!=eVehiclePhase::GetOut&&
            phase!=eVehiclePhase::CloseOutside)continue;
        if(action!=eVehicleAction::Exit&&(phase==eVehiclePhase::GetOut||
            phase==eVehiclePhase::CloseOutside))continue;
        CVehicleRootMotion root;
        std::string clipError;
        if(!animation.sampleVehicleAction(model,VehiclePhaseAction(phase),.5f,
            options,points,clipError,&root)||points.empty()||
            !std::isfinite(root.current.x)||!std::isfinite(root.current.y)||!std::isfinite(root.current.z)||
            !std::isfinite(root.start.x)||!std::isfinite(root.start.y)||!std::isfinite(root.start.z)||
            !std::isfinite(root.end.x)||!std::isfinite(root.end.y)||!std::isfinite(root.end.z)) {
            error=std::string("Pedestrian vehicle transition has no decoded pose for ")+
                VehiclePhaseAction(phase)+": "+clipError;
            return false;
        }
    }
    return true;
}
