// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Game.h"
#include "VehicleDriverAim.h"
#include "DriverPose.h"
#include "src/peds/ServicePopulation.h"
#include "src/weapons/WeaponAttachment.h"
#include "src/peds/PlayerPed.h"
#include "src/control/ScriptVehicleAnimation.h"
#include "src/animation/VehicleCarjackAnimation.h"
#include "VehicleEntry.h"
#include "src/animation/VehicleEntryPose.h"
#include "HelicopterExit.h"

inline bool SamplePlayerVehicleQueryPose(CPedAnimations& animation,
    const CModelFile& model,const CGame& runtime,
    const std::vector<CTrafficActor>& cars,float seconds,
    CAnimationBlendState& query,VehicleMatrix& parent,std::string& error,
    CVector* exitPosition=nullptr) {
    using Phase=eVehiclePhase;
    if(runtime.vehicleAction==eVehicleAction::None&&runtime.occupiedVehicle>=0&&
        runtime.playerVehicleSeat<0&&size_t(runtime.occupiedVehicle)<cars.size()&&
        size_t(runtime.occupiedVehicle)<runtime.vehicles.size()) {
        const auto slot=size_t(runtime.occupiedVehicle);
        const auto jacked=VehicleCarjackSample(runtime,slot,cars[slot]);
        if(jacked.active) {
            const auto& vehicle=runtime.vehicles[slot];const auto& car=cars[slot];
            const auto& definition=vehicle.nativeDefinition;
            parent=VehicleOccupantFrame(definition,{car.position.x,car.position.y,car.position.z},
                car.yaw,definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
                vehicle.bodyPitch+vehicle.roadPitch,0,car.water,
                vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),
                vehicle.bikeVisualLean);
            std::vector<CModelPoint> ignored;std::array<float,3> anchor{};
            if(!SampleVehicleCarjackVictim(animation,model,definition,jacked,parent,
                seconds,ignored,anchor,error,&query.boneFrames,&query.poseTransition,false))return false;
            OffsetVehiclePoseFrames(model,anchor,query.boneFrames);
            return true;
        }
    }
    if(runtime.vehicleAction==eVehicleAction::None||!runtime.vehicleTransitionPrepared||
        runtime.transitionVehicle<0||size_t(runtime.transitionVehicle)>=cars.size()||
        size_t(runtime.transitionVehicle)>=runtime.vehicles.size()||
        runtime.vehiclePhase.phase==Phase::Approach||runtime.vehiclePhase.phase==Phase::Done)return false;
    const auto slot=size_t(runtime.transitionVehicle);
    const auto& vehicle=runtime.vehicles[slot];const auto& car=cars[slot];
    const auto& definition=vehicle.nativeDefinition;
    const auto phase=runtime.vehiclePhase.phase;
    auto options=animation.vehicleAnimationOptions(definition,&vehicle.vcsJetSkiPose.sample);
    options.boat=car.water;options.rightHandSide=runtime.vehicleExitRight;
    options.rearExit=runtime.vehicleExitRear;options.variant=runtime.vehicleEntryVariant;
    options.strongWaterContact=runtime.vehicleJetSkiWaterContact;options.highAlign=runtime.vehicleJetSkiHighAlign;
    options.rearDoor=runtime.playerVehicleSeat>=1;options.passenger=runtime.playerVehicleSeat>=0;
    const auto nativeSeat=runtime.playerVehicleSeat<0?0u:unsigned(runtime.playerVehicleSeat+1);
    const unsigned door=VehicleSeatDoor(nativeSeat,runtime.vehicleExitRight);
    options.doorMissing=door+2<vehicle.doorDamage.size()&&vehicle.doorDamage[door+2]==3;
    options.elapsedSeconds=seconds;options.transition=&query.poseTransition;
    options.rootMotion=true;options.seatRelative=true;options.skinGeometry=false;
    const bool bailout=VcsHelicopterBailout(definition,options.variant)&&
        runtime.vehicleAction==eVehicleAction::Exit;
    const bool lifting=definition.twoWheels()&&
        (options.variant==eVehicleEntryVariant::BikePickup||
         options.variant==eVehicleEntryVariant::BikePullup)&&
        (phase==Phase::Align||phase==Phase::Open||phase==Phase::PullOut);
    parent=VehicleOccupantFrame(definition,{car.position.x,car.position.y,car.position.z},
        car.yaw,definition.previewMinimumZ,vehicle.suspension,lifting?0:vehicle.bodyRoll-vehicle.roadRoll,
        lifting?0:vehicle.bodyPitch+vehicle.roadPitch,nativeSeat,definition.vcsJetSki()&&car.water,
        vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),
        lifting?0:vehicle.bikeVisualLean);
    OrientVehicleEntryFrame(definition,options.variant,phase,runtime.vehiclePhase.fraction,parent);
    if(bailout&&!VcsHelicopterBailoutFrame(definition,
        {car.position.x,car.position.y,car.position.z},car.yaw,vehicle.suspension,
        vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,parent))return false;
    CVehicleRootMotion root;std::vector<CModelPoint> ignored;
    if(!animation.sampleVehicleAction(model,VehiclePhaseAction(phase),runtime.vehiclePhase.fraction,
        options,ignored,error,&root,&query.boneFrames))return false;
    if(!bailout) {
        float minimumZ=1e9f,maximumZ=-1e9f;
        for(const auto& point:model.previewPoints())if(std::isfinite(point.z)) {
            minimumZ=std::min(minimumZ,point.z);maximumZ=std::max(maximumZ,point.z);
        }
        if(maximumZ<minimumZ)return false;
        float hip=(maximumZ-minimumZ)*.56f;
        for(const auto& bone:model.armatureBones())if(bone.boneId==1&&bone.hasPreviewPosition) {
            hip=bone.previewPosition.z-minimumZ;break;
        }
        const auto& doorPosition=runtime.vehicleActionDoor;
        const auto doorLocal=VehicleInversePoint(parent,
            {doorPosition.x,doorPosition.y,doorPosition.z+(root.endGroundClearance>=0?root.endGroundClearance:hip)});
        const float yaw=90.0f-PedModelForwardAngle(model);
        const auto anchor=VehicleEntryPoseAnchor(definition,options.variant,phase,
            runtime.vehiclePhase.fraction,options.doorMissing,root.start,root.current,root.end,doorLocal,yaw);
        if(exitPosition) {
            const auto position=VehicleTransformPoint(parent,anchor);
            *exitPosition={position[0],position[1],position[2]-hip};
        }
        OffsetVehiclePoseFrames(model,anchor,query.boneFrames);
    }
    return true;
}

inline bool SampleMissionVehicleQueryPose(CPedAnimations& animation,
    const CModelFile& model,const CGame& runtime,
    const std::vector<CTrafficActor>& cars,int32_t handle,uint32_t now,
    CAnimationBlendState& query,VehicleMatrix& parent,std::string& error) {
    if(!runtime.missionEnvironment)return false;
    const auto& world=*runtime.missionEnvironment;
    const auto character=world.missionCharacters.find(handle);
    if(character==world.missionCharacters.end())return false;
    const auto task=world.characterVehicleTasks.find(handle);
    const bool transitioning=task!=world.characterVehicleTasks.end()&&task->second.animating;
    const int32_t vehicleHandle=transitioning?task->second.vehicle:character->second.vehicle;
    const auto scripted=world.missionVehicles.find(vehicleHandle);
    if(scripted==world.missionVehicles.end()||scripted->second.spawnedSlot<0)return false;
    const auto slot=size_t(scripted->second.spawnedSlot);
    if(slot>=runtime.vehicles.size()||slot>=cars.size())return false;
    const auto& vehicle=runtime.vehicles[slot];const auto& car=cars[slot];
    const auto& definition=vehicle.nativeDefinition;
    const int32_t seat=transitioning?task->second.seat:character->second.passengerSeat;
    parent=VehicleOccupantFrame(definition,{car.position.x,car.position.y,car.position.z},
        car.yaw,definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
        vehicle.bodyPitch+vehicle.roadPitch,seat<0?0u:unsigned(seat+1),car.water,
        vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),
        vehicle.bikeVisualLean);
    std::vector<CModelPoint> ignored;std::array<float,3> anchor{};
    if(transitioning) {
        if(!SampleScriptVehicleAnimation(animation,model,task->second,now,parent,
            ignored,anchor,error,&query.boneFrames,&query.poseTransition,&definition,false))return false;
    } else {
        if(seat>=0&&!character->second.passengerSideCarjack)return false;
        const auto jacked=VehicleCarjackSample(runtime,slot,car);
        if(!SampleVehicleCarjackVictim(animation,model,definition,jacked,parent,
            float(now)*.001f,ignored,anchor,error,&query.boneFrames,&query.poseTransition,false))return false;
    }
    OffsetVehiclePoseFrames(model,anchor,query.boneFrames);
    return true;
}


inline void CaptureAmbientDriverAnchors(CGame& runtime,
    const std::vector<CTrafficActor>& cars,const std::vector<CGameModel>& assets,
    CPedAnimations& animation,float seconds) {
    const size_t count=std::min(cars.size(),runtime.vehicles.size());
    runtime.vehiclePositions.resize(count);
    runtime.vehicleWorldMatrices.resize(count);
    for(size_t slot=0;slot<runtime.vehicles.size();++slot) {
        auto& vehicle=runtime.vehicles[slot];auto& aim=vehicle.driverAim;
        aim.valid=false;
        if(slot>=count) {aim.identity=0;continue;}
        const auto& car=cars[slot];const auto& definition=vehicle.nativeDefinition;
        const std::array<float,3> position{car.position.x,car.position.y,car.position.z};
        runtime.vehiclePositions[slot]=car.position;
        runtime.vehicleWorldMatrices[slot]=VehicleMatrixProduct(VehicleMeshFrame(definition,
            position,car.yaw,definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
            vehicle.bodyPitch+vehicle.roadPitch,car.water,vehicle.craneCarried?&vehicle.craneFrame:nullptr),definition.previewRoot);
        if(!AmbientDriverEligible(runtime,slot)||VehicleCarjackSample(runtime,slot).active) {
            aim.identity=0;continue;
        }
        const auto modelIndex=VehicleDriverModel(runtime,vehicle,uint32_t(slot));
        if(modelIndex>=assets.size()) {aim.identity=0;continue;}
        if(!aim.identity) {
            if(!runtime.nextDriverAimIdentity)runtime.nextDriverAimIdentity=1;
            aim.identity=runtime.nextDriverAimIdentity++;
        }
        const auto& model=assets[modelIndex].model;
        auto options=animation.vehicleAnimationOptions(definition,&vehicle.vcsJetSkiPose.sample);
        options.seatRelative=true;options.boat=car.water;options.elapsedSeconds=seconds;
        SetDriverPose(options, vehicle);options.skinGeometry=false;
        std::vector<CModelPoint> ignored;std::vector<std::array<float,16>> bones;
        std::string error;
        if(!animation.sampleVehicleAction(model,"sit",0,options,ignored,error,nullptr,&bones))continue;
        const auto frame=VehicleOccupantFrame(definition,position,car.yaw,definition.previewMinimumZ,
            vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
            0,car.water,vehicle.craneCarried?&vehicle.craneFrame:nullptr,
            VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
        aim.valid=NativeRootPoseBoneWorldPoint(model,bones,5,frame,aim.head)&&
            NativeRootPoseBoneWorldPoint(model,bones,3,frame,aim.torso);
        if(!aim.valid)continue;
        aim.root={frame[12],frame[13],frame[14]};aim.vehiclePosition=car.position;aim.vehicleYaw=car.yaw;
    }
}
