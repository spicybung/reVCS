// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/animation/RageIvIfp.h"
#include "WeightedMovement.h"

#include "src/core/Game.h"
#include "PlayerPed.h"
#include "src/control/RunningScript.h"

#include "PedWaterMotion.h"

inline float MeasurePedStep(CAnimationBlendState& blend,
    float dx,float dy,float heading,float seconds) {
    blend.movementForward=blend.movementRight=blend.measuredSpeed=0;
    blend.distanceDrivenPhase=true;
    if(!std::isfinite(seconds)||seconds<=0||!std::isfinite(heading))return 0;
    const float distance=std::hypot(dx,dy);
    const float speed=distance/seconds;
    if(!std::isfinite(speed)||speed<=.001f)return 0;
    const float facing=heading*.0174532925199433f;
    const float c=std::cos(facing),s=std::sin(facing);
    blend.measuredSpeed=speed;
    blend.movementForward=(dx*c+dy*s)/seconds;
    blend.movementRight=(dx*s-dy*c)/seconds;
    return distance;
}

inline float AdvancePlayerTravel(const CPedAnimations& animation,
    const CGame& runtime,const CVector& position,float heading,
    float dx,float dy,float seconds,bool walking,CAnimationBlendState& blend,
    const VcsRageIV::Bank& rage) {
    blend.setPedFrame(position,heading);
    blend.walkSpeed=runtime.walkSpeed;
    blend.runSpeed=runtime.runSpeed;
    blend.vehicleApproachOwnsLocomotion=VehicleApproachLocomotion(
        runtime.vehicleAction,runtime.vehicleTransitionPrepared,runtime.vehiclePhase.phase);
    blend.nativeMoveRatio=blend.vehicleApproachOwnsLocomotion?
        runtime.vehicleApproachMoveRatio:runtime.playerMoveBlend;
    blend.nativeSprintWeight=runtime.playerSprintBlend;
    blend.nativeStopVariant=blend.vehicleApproachOwnsLocomotion?-1:runtime.playerStopVariant;
    blend.nativeStopTime=blend.vehicleApproachOwnsLocomotion?0:runtime.playerStopTime;
    if(blend.vehicleApproachOwnsLocomotion)blend.runStopVariant=-1;
    // # Keep poseTransition and its previous local bones for the approach blend.
    if(runtime.playerInfectedEncounter.active())return MeasurePedStep(blend,0,0,heading,seconds);
    const float distance=MeasurePedStep(blend,dx,dy,heading,seconds);
    if(!walking||runtime.vehicleExitPose.active||runtime.playerJetSkiFallActive||distance<=0)return 0;
    // # If contact clips a stride, use the distance actually covered for both the leg blend and phase. Keep the native acceleration curve in free space.
    if(!blend.vehicleApproachOwnsLocomotion&&runtime.playerStopVariant<0&&!runtime.jumpLaunching&&
        !runtime.extendedMovement.crouched&&!runtime.playerTurn.active()&&runtime.playerGaitSpeedScale>0) {
        const float speed=blend.measuredSpeed/runtime.playerGaitSpeedScale;
        const float run=runtime.weightedStep?VcsMovement::Tuning{}.runSpeed:runtime.runSpeed;
        const float sprint=runtime.weightedStep?VcsMovement::Tuning{}.sprintSpeed:runtime.sprintSpeed;
        LimitGaitToTravel(speed,blend.walkSpeed,run,sprint,blend.nativeMoveRatio,blend.nativeSprintWeight);
    }
    const bool useRage=runtime.weightedMovement&&runtime.weightedStep&&blend.nativeRunSprintGroup<0&&
        runtime.extendedTurnsAvailable&&rage.motion.available();
    const float stride=animation.locomotionStrideAtSpeed(blend.measuredSpeed/runtime.playerGaitSpeedScale,
        blend,useRage?&rage.motion:nullptr);
    if(!std::isfinite(stride)||stride<=0)return 0;
    const float advance=distance/stride;
    blend.travelledDistance+=distance;
    blend.locomotionPhase=std::fmod(blend.locomotionPhase+advance,1.0f);
    return advance;
}

struct CPedTravelStart {
    CVector position;
    size_t model;
    uint64_t identity;
    int32_t handle;
    float phase=0;
    CVector measuredPosition{};
    float measuredHeading=0;
    float duration=0;
    bool measured=false;

    CPedTravelStart(CVector start,const CPed& ped)
        : position(start),model(ped.model),identity(ped.speechIdentity),handle(ped.scriptHandle) {}

    bool matches(const CPed& ped) const {
        return model==ped.model&&handle==ped.scriptHandle&&
            (!identity||identity==ped.speechIdentity);
    }
};

inline std::vector<CPedTravelStart> PedTravelStarts(
    const std::vector<CTrafficActor>& actors,
    const std::vector<CPed>& pedestrians) {
    const size_t count=std::min(actors.size(),pedestrians.size());
    std::vector<CPedTravelStart> starts;
    starts.reserve(count);
    for(size_t index=0;index<count;++index)
        starts.emplace_back(actors[index].position,pedestrians[index]);
    return starts;
}

inline void TrackNewPedestrians(std::vector<CPedTravelStart>& starts,
    const std::vector<CTrafficActor>& actors,
    const std::vector<CPed>& pedestrians) {
    const size_t count=std::min(actors.size(),pedestrians.size());
    for(size_t index=0;index<count;++index) {
        if(index>=starts.size())starts.emplace_back(actors[index].position,pedestrians[index]);
        else if(!starts[index].matches(pedestrians[index]))
            starts[index]=CPedTravelStart(actors[index].position,pedestrians[index]);
    }
}

inline ePedMotion AmbientPedMotion(const CPed& ped,
    bool vcs,const CAnimationBlendState& blend) {
    using Motion=ePedMotion;
    if(ped.state==ePedState::Dead)return Motion::Dead;
    if(ped.water.active)return VcsPedWaterMotion(vcs,ped.water,ped.combatSpeed);
    if(ped.coughTime>0)return Motion::Cough;
    const bool measured=blend.distanceDrivenPhase&&blend.measuredSpeed>=0;
    const float speed=measured?blend.measuredSpeed:ped.combatSpeed;
    if(measured&&speed<=.001f)return Motion::Idle;
    if(!measured&&(ped.state==ePedState::Idle||
        (ped.state==ePedState::Combat&&speed<=.001f)))return Motion::Idle;
    if(speed>=blend.runSpeed*.75f||ped.patrol.running||
        (ped.state==ePedState::Flee))return Motion::Run;
    return Motion::Walk;
}

// # Traffic and combat both move pedestrians in one tick. Re-evaluate from the original phase so a blocked or reversed step cannot count twice.
inline bool AdvanceAmbientTravel(CPedAnimations& animation,
    const CGame& runtime,
    const CTrafficActor& actor,size_t index,bool vcs,float seconds,
    CPedTravelStart& start,CAnimationBlendState& blend,std::string& error) {
    const auto& ped=runtime.pedestrians[index];
    if(start.measured&&actor.position.x==start.measuredPosition.x&&actor.position.y==start.measuredPosition.y&&
        actor.yaw==start.measuredHeading)return true;
    if(!start.measured)start.phase=blend.locomotionPhase;
    start.measuredPosition=actor.position;
    start.measuredHeading=actor.yaw;
    const float travelled=MeasurePedStep(blend,actor.position.x-start.position.x,
        actor.position.y-start.position.y,actor.yaw,seconds);
    blend.locomotionPhase=start.phase;
    const int weapon = ped.weapon < runtime.weapons.size() ? runtime.weapons[ped.weapon].nativeId : -1;
    const int group = NativePedWeaponLocomotionGroup(vcs, weapon, ped.stats.animationGroup);
    const auto motion = AmbientPedMotion(ped, vcs, blend);
    start.measured = animation.advanceLocomotionDistance(group, motion, travelled, seconds, blend, error) ||
        (group != 0 && animation.advanceLocomotionDistance(0, motion, travelled, seconds, blend, error));
    if(start.measured)start.duration=animation.locomotionDuration(motion);
    return start.measured;
}

struct CMissionTravelStart {
    float x,y;
    int32_t model;
    bool onFoot;
    double distance;
};

inline bool MissionOnFoot(const CScriptWorld::Character& character) {
    return character.alive&&character.health>0&&character.vehicle<0&&!character.attached&&
        !character.positionFrozen&&!character.stayInSamePlace&&!character.psychicControlled;
}

inline CMissionTravelStart MissionTravelStart(
    const CScriptWorld::Character& character,const CAnimationBlendState& blend) {
    return {character.x,character.y,character.model,MissionOnFoot(character),blend.travelledDistance};
}

inline void MeasureMissionTravel(const CScriptWorld::Character& character,
    const CMissionTravelStart* start,float seconds,CAnimationBlendState& blend) {
    blend.setPedFrame({character.x,character.y,character.z},character.heading+90);
    if(character.networkControlled)return;
    const bool onFoot=start&&start->onFoot&&character.model==start->model&&MissionOnFoot(character);
    float dx=onFoot?character.x-start->x:0,dy=onFoot?character.y-start->y:0;
    // # A script warp or a seat change is not a stride.
    const float speed=std::max({blend.runSpeed,character.walkSpeed,character.movementSpeed});
    if(std::hypot(dx,dy)>std::max(1.0f,2*speed*seconds))dx=dy=0;
    const float travelled=MeasurePedStep(blend,dx,dy,character.heading+90,seconds);
    if(start)blend.travelledDistance=start->distance+travelled;
    if(!blend.scriptDistanceInitialized) {
        blend.scriptWalkedDistance=start?start->distance:blend.travelledDistance;
        blend.scriptDistanceInitialized=true;
    }
}

inline float MissionTravelSpeed(const CScriptWorld::Character& character,
    const CAnimationBlendState& blend) {
    if(!MissionOnFoot(character))return 0;
    const float speed=!character.networkControlled&&blend.distanceDrivenPhase?
        blend.measuredSpeed:character.movementSpeed;
    return std::isfinite(speed)&&speed>.001f?speed:0;
}

inline ePedMotion MissionPedMotion(CPedAnimations& animation,
    const CScriptWorld::Character& character,bool vcs,CAnimationBlendState& blend,
    CVcsFootstepMarkState* marks=nullptr) {
    using Motion=ePedMotion;
    blend.setPedFrame({character.x,character.y,character.z},character.heading+90);
    blend.vcsStandingPose=character.vcsHasScriptPose()&&character.animationGroup==121?
        character.vcsStandingPose:-1;
    blend.vcsPoseSeconds=character.vcsPoseSeconds;
    blend.vcsJawSeconds=character.vcsJawSeconds;
    blend.vcsJawWeight=character.vcsJawWeight;
    blend.walkSpeed=animation.locomotionSpeed(Motion::Walk);
    blend.runSpeed=animation.locomotionSpeed(Motion::Run);
    const bool local=!character.networkControlled&&blend.distanceDrivenPhase;
    const double distance=local?blend.travelledDistance:character.walkedDistance;
    const float speed=MissionTravelSpeed(character,blend);
    const bool moving=speed>0;
    blend.measuredSpeed=speed;
    if(!moving)blend.movementForward=blend.movementRight=0;
    const auto motion=!moving?Motion::Idle:(character.walkSpeed>4?Motion::Sprint:character.walkSpeed>2?Motion::Run:Motion::Walk);
    if(!blend.scriptDistanceInitialized||distance<blend.scriptWalkedDistance) {
        blend.scriptDistanceInitialized=true;
        blend.locomotionPhase=0;
    } else if(moving&&distance>blend.scriptWalkedDistance) {
        const float stride=animation.locomotionStrideAtSpeed(speed,blend);
        if(std::isfinite(stride)&&stride>0) {
            const double advance=(distance-blend.scriptWalkedDistance)/stride;
            blend.locomotionPhase=float(std::fmod(double(blend.locomotionPhase)+advance,1.0));
            if(marks) {
                const float duration=animation.locomotionDuration(motion);
                ObserveVcsFootstepMarks(*marks,character.pedStats.statIndex,
                    blend.locomotionPhase*duration,float(advance)*duration,duration);
            }
        }
    }
    blend.scriptWalkedDistance=distance;
    blend.distanceDrivenPhase=true;
    return motion;
}
