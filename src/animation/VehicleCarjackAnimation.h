// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Game.h"
#include "src/control/ScriptVehicleAnimation.h"

inline void OffsetVehiclePoseFrames(const CModelFile& model,
    const std::array<float,3>& anchor,std::vector<std::array<float,16>>& frames) {
    const float yaw=(90.0f-PedModelForwardAngle(model))*.01745329251994329577f;
    const float cosine=std::cos(yaw),sine=std::sin(yaw);
    const float x=cosine*anchor[0]+sine*anchor[1];
    const float y=-sine*anchor[0]+cosine*anchor[1];
    for(auto& frame:frames) {
        frame[12]+=x;frame[13]+=y;frame[14]+=anchor[2];
    }
}

inline CVector GroundedCarjackLanding(const CVehicle& vehicle,
    const CScriptWorld& environment,float heading,float carHeight,
    const std::array<float,3>& door,bool right,bool quick) {
    const auto endpoint=CarjackVictimLanding(vehicle.nativeDefinition,heading,door,right,quick);
    CVector landing{endpoint[0],endpoint[1],endpoint[2]};
    if(vehicle.nativeDefinition.nativeType==0 && environment.objectWorld)
        GroundAutomobileExit(*environment.objectWorld,carHeight,landing);
    return landing;
}

struct CVehicleCarjackSample {
    bool active=false;
    bool rightHandSide=false;
    bool motorcycleVictim=false;
    bool quickJack=false;
    bool resolvedLanding=false;
    float fraction=0;
    float elapsed=0;
    std::array<float,3> door{};
};

inline CVehicleCarjackSample VehicleCarjackSample(
    const CGame& runtime,size_t vehicleSlot) {
    CVehicleCarjackSample result;
    if(vehicleSlot>=runtime.vehicles.size())return result;
    const auto& vehicle=runtime.vehicles[vehicleSlot];
    const bool motorcycle=vehicle.nativeDefinition.motorcycle();
    if(vehicle.nativeDefinition.nativeType!=0&&!motorcycle)return result;
    const bool playerQuick=runtime.vehicleEntryVariant==eVehicleEntryVariant::QuickJack;
    const auto playerPhase=runtime.vehiclePhase.phase;
    // # A driver shifted into the passenger seat stays attached until CloseInside.
    const bool shifted=playerPhase==eVehiclePhase::GetIn&&runtime.vehicleExitRight&&
        runtime.missionEnvironment&&vehicle.scriptHandle>=0&&
        std::any_of(runtime.missionEnvironment->missionCharacters.begin(),
            runtime.missionEnvironment->missionCharacters.end(),[&](const auto& item) {
                return item.second.vehicle==vehicle.scriptHandle&&item.second.passengerSideCarjack;
            });
    const bool playerPairedPhase=motorcycle||shifted?
        (playerPhase==eVehiclePhase::PullOut||playerPhase==eVehiclePhase::GetIn):
        playerPhase==(playerQuick?eVehiclePhase::GetIn:eVehiclePhase::PullOut);
    if(runtime.vehicleAction==eVehicleAction::Hijack&&
        runtime.transitionVehicle==int32_t(vehicleSlot)&&runtime.vehicleTransitionPrepared&&
        playerPairedPhase) {
        result.active=true;
        result.rightHandSide=runtime.vehicleExitRight;
        result.motorcycleVictim=motorcycle;
        result.quickJack=playerQuick;
        result.fraction=runtime.vehiclePhase.fraction;
        result.elapsed=runtime.vehiclePhase.elapsed;
        if(motorcycle||shifted)result.elapsed=std::max(0.0f,runtime.vehicleActionTime-
            runtime.vehicleTiming.seconds[unsigned(eVehiclePhase::Approach)]-
            runtime.vehicleTiming.seconds[unsigned(eVehiclePhase::Align)]-
            runtime.vehicleTiming.seconds[unsigned(eVehiclePhase::Open)]);
        result.door={runtime.vehicleActionDoor.x,runtime.vehicleActionDoor.y,runtime.vehicleActionDoor.z};
        return result;
    }
    if(!runtime.missionEnvironment||vehicle.scriptHandle<0)return result;
    const auto& world=*runtime.missionEnvironment;
    for(const auto& entry:world.characterVehicleTasks) {
        const auto& task=entry.second;
        if(task.vehicle!=vehicle.scriptHandle||task.exiting||!task.hijacking||
            !task.animating||task.driverRemoved)continue;
        CVehiclePhaseTiming timing;timing.seconds=task.phaseSeconds;
        const float elapsed=float(world.gameMilliseconds-task.startedAt)*.001f;
        const auto sample=SampleVehicleTransition(eVehicleAction::Hijack,
            timing,elapsed);
        const bool pairedPhase=motorcycle?
            (sample.phase==eVehiclePhase::PullOut||sample.phase==eVehiclePhase::GetIn):
            sample.phase==(task.quickJack?eVehiclePhase::GetIn:eVehiclePhase::PullOut);
        if(!pairedPhase)continue;
        result.active=true;result.rightHandSide=task.rightHandSide;
        result.motorcycleVictim=motorcycle;
        result.quickJack=task.quickJack;
        result.fraction=sample.fraction;result.elapsed=sample.elapsed;result.door=task.door;
        if(motorcycle)result.elapsed=std::max(0.0f,elapsed-
            timing.seconds[unsigned(eVehiclePhase::Approach)]-
            timing.seconds[unsigned(eVehiclePhase::Align)]-
            timing.seconds[unsigned(eVehiclePhase::Open)]);
        return result;
    }
    return result;
}

inline CVehicleCarjackSample VehicleCarjackSample(
    const CGame& runtime,size_t vehicleSlot,const CTrafficActor& actor) {
    auto sample=VehicleCarjackSample(runtime,vehicleSlot);
    if(sample.active&&!sample.motorcycleVictim&&runtime.missionEnvironment) {
        // # Resolve the same floor under the displaced victim before and after detachment.
        const auto landing=GroundedCarjackLanding(runtime.vehicles[vehicleSlot],
            *runtime.missionEnvironment,actor.yaw,actor.position.z,sample.door,
            sample.rightHandSide,sample.quickJack);
        sample.door={landing.x,landing.y,landing.z};
        sample.resolvedLanding=true;
    }
    return sample;
}

inline bool SampleVehicleCarjackVictim(CPedAnimations& animation,
    const CModelFile& model,const CVehicleDefinition& definition,
    const CVehicleCarjackSample& sample,const VehicleMatrix& seatFrame,
    float now,std::vector<CModelPoint>& points,std::array<float,3>& anchor,
    std::string& error,std::vector<std::array<float,16>>* frames=nullptr,
    CAnimationTransition* transition=nullptr,bool skinGeometry=true) {
    if(!sample.active)return false;
    auto options=animation.vehicleAnimationOptions(definition);
    if(sample.quickJack)options.variant=eVehicleEntryVariant::QuickJack;
    options.rightHandSide=sample.rightHandSide;options.rootMotion=true;options.seatRelative=true;
    options.skinGeometry=skinGeometry;
    options.elapsedSeconds=now;options.transition=transition;
    CVehicleRootMotion root;
    const char* action=sample.motorcycleVictim?"bike_victim_hit":"jacked";
    float fraction=sample.fraction;
    const float duration=animation.vehicleActionDuration(action,options,true);
    if(!std::isfinite(duration)||duration<=0) {
        error="Native carjacking victim animation is unavailable.";return false;
    }
    fraction=std::clamp(sample.elapsed/duration,0.0f,1.0f);
    if(!animation.sampleVehicleAction(model,action,fraction,options,
        points,error,&root,frames))return false;
    float minimumZ=1e9f,maximumZ=-1e9f;
    for(const auto& point:model.previewPoints())if(std::isfinite(point.z)) {
        minimumZ=std::min(minimumZ,point.z);maximumZ=std::max(maximumZ,point.z);
    }
    if(maximumZ<minimumZ) {error="Carjacking victim has no finite model geometry.";return false;}
    float hipHeight=(maximumZ-minimumZ)*.56f;
    for(const auto& bone:model.armatureBones())if(bone.boneId==1&&bone.hasPreviewPosition) {
        hipHeight=bone.previewPosition.z-minimumZ;break;
    }
    const float heading=std::atan2(seatFrame[5],seatFrame[4])*57.29577951308232f;
    auto landing=sample.resolvedLanding?sample.door:
        CarjackVictimLanding(definition,heading,sample.door,sample.rightHandSide,sample.quickJack);
    landing[2]+=root.endGroundClearance>=0?root.endGroundClearance:hipHeight;
    const auto door=VehicleInversePoint(seatFrame,landing);
    const float modelRotation=90.0f-PedModelForwardAngle(model);
    if(sample.motorcycleVictim) {
        const float angle=modelRotation*.01745329251994329577f;
        const float dx=root.current.x-root.start.x,dy=root.current.y-root.start.y;
        anchor={std::cos(angle)*dx-std::sin(angle)*dy,
            std::sin(angle)*dx+std::cos(angle)*dy,root.current.z-root.start.z};
    } else {
        anchor=VehicleWarpMotion(root.start,root.current,root.end,{0,0,0},door,
            fraction,modelRotation);
    }
    // # The renderer transforms both the mesh and its skeleton by the anchor. Skeleton-only queries add the offset explicitly in the seat frame.
    return true;
}
