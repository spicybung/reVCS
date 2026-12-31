// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/control/RunningScript.h"
#include "VehicleTransition.h"
#include <limits>

inline bool CarjackedAnimation(const CVcsPedFallState& state,bool vcs) {
    const int32_t first=59;
    return (state.fallAnimation>=first&&state.fallAnimation<first+4);
}

inline bool CarjackedContinuation(const CVcsPedFallState& state,bool vcs) {
    return !state.recovering&&CarjackedAnimation(state,vcs);
}

inline bool VcsCarjackedContinuation(const CVcsPedFallState& state) {
    return CarjackedContinuation(state,true);
}

inline bool VehicleFallSupported(const CVcsPedFallState& state,bool vcs) {
    return true;
}

inline bool PrepareCarjackedRecovery(CScriptWorld& world,
    int32_t vehicle,bool low,bool right,bool vcs,float elapsed,CVcsPedFallState& recovery,bool quick=false) {
    if(!world.animationDuration||!world.animationAssociationFlags||std::isnan(elapsed))return false;
    if(quick)return false;
    recovery={};
    recovery.sourceVehicle=vehicle;
    recovery.fallAnimation=quick?68:int32_t(VehicleAssociation("jacked",low,right,vcs));
    recovery.fallDuration=world.animationDuration(0,recovery.fallAnimation);
    recovery.getUpAnimation=132;
    recovery.getUpDuration=world.animationDuration(0,recovery.getUpAnimation);
    recovery.getUpAfter=world.gameMilliseconds;
    uint16_t fallFlags=0,getUpFlags=0;
    if(!world.animationAssociationFlags(0,recovery.fallAnimation,fallFlags)||(fallFlags&2u)||
        !world.animationAssociationFlags(0,recovery.getUpAnimation,getUpFlags)||(getUpFlags&2u)||
        !std::isfinite(recovery.fallDuration)||recovery.fallDuration<=0||
        !std::isfinite(recovery.getUpDuration)||recovery.getUpDuration<=0)return false;
    const float clock=std::isfinite(elapsed)?std::max(0.0f,elapsed):recovery.fallDuration;
    recovery.recovering=clock>=recovery.fallDuration;
    recovery.time=recovery.recovering?std::min(clock-recovery.fallDuration,recovery.getUpDuration):clock;
    recovery.grounded=true;
    return ValidVcsPedFall(recovery);
}

inline bool BeginCarjackedGetUp(CScriptWorld& world,
    int32_t handle,int32_t vehicle,bool low,bool right,bool vcs,
    float elapsed=std::numeric_limits<float>::infinity(),bool quick=false) {
    const auto found=world.missionCharacters.find(handle);
    if(found==world.missionCharacters.end()||!world.animationDuration||
        !world.animationAssociationFlags||world.vcsPedFalls.count(handle))return false;
    auto& character=found->second;
    if(character.vehicle>=0||character.attached||!character.alive||character.health<=0)return false;
    CVcsPedFallState recovery;
    if(!PrepareCarjackedRecovery(world,vehicle,low,right,vcs,elapsed,recovery,quick))return false;
    if(!character.nativePedRandomSeedInitialized) {
        character.nativePedRandomSeed=uint8_t(world.nextNativeRandom());
        character.nativePedRandomSeedInitialized=true;
    }
    character.animationId=-1;character.movementSpeed=0;character.walkingToTarget=false;
    world.scriptedCharacterAnimations.erase(handle);
    world.characterWanderTasks.erase(handle);world.characterTargets.erase(handle);
    ClearCrouch(character.crouch,world.gameMilliseconds);
    world.vcsPedFalls.emplace(handle,recovery);
    return true;
}

inline bool BeginVcsCarjackedGetUp(CScriptWorld& world,
    int32_t handle,int32_t vehicle,bool low,bool right,
    float elapsed=std::numeric_limits<float>::infinity()) {
    return BeginCarjackedGetUp(world,handle,vehicle,low,right,true,elapsed);
}

inline bool CarjackBikeFall(CScriptWorld& world,uint8_t seed,
    const std::array<float,3>& velocity,int32_t sourceVehicle,
    float elapsedAfterHit,CVcsPedFallState& fall) {
    if(!world.animationDuration||!world.animationAssociationFlags||
        !std::isfinite(elapsedAfterHit)||elapsedAfterHit<0)return false;
    CVcsPedFallState result;
    result.sourceVehicle=sourceVehicle;
    // # Both front door components hand the driver from bike_hit to bike_fall_off.
    result.fallAnimation=120;
    uint16_t flags=0,getUpFlags=0;
    if(!world.animationAssociationFlags(0,result.fallAnimation,flags)||(flags&2u))return false;
    result.getUpAnimation=VcsPedGetUpAnimation(flags);
    if(!world.animationAssociationFlags(0,result.getUpAnimation,getUpFlags)||(getUpFlags&2u))return false;
    result.fallDuration=world.animationDuration(0,result.fallAnimation);
    result.getUpDuration=world.animationDuration(0,result.getUpAnimation);
    result.time=std::min(elapsedAfterHit,result.fallDuration);
    const uint32_t delay=2000u+(uint32_t(seed)+world.nativeFrameCounter)%1000u;
    const uint32_t carried=uint32_t(std::min(elapsedAfterHit*1000.0f,float(delay)));
    result.getUpAfter=world.gameMilliseconds+delay-carried;
    result.velocity=velocity;
    if(!ValidVcsPedFall(result))return false;
    fall=result;
    return true;
}
