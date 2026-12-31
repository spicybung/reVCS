// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/core/Environment.h"
#include <algorithm>
#include <array>
#include <cmath>

inline constexpr float NativePedMass=70.0f;

// # CPed 0x1EE380..0x1EE3C8. ApplyMoveForce divides the launch force by mass.
inline float PedJumpImpulse(bool player,float mass=NativePedMass) {
    if(!std::isfinite(mass)||mass<=0)return 0;
    return (player?8.5f:4.5f)/mass*NativePhysicsRate;
}

inline float PedJumpForwardSpeed(float runBlend,float sprintBlend) {
    runBlend=std::isfinite(runBlend)?std::clamp(runBlend,0.0f,1.0f):0;
    sprintBlend=std::isfinite(sprintBlend)?std::clamp(sprintBlend,0.0f,1.0f):0;
    return (sprintBlend>0?.17f+sprintBlend*.05f:.1f+runBlend*.07f)*NativePhysicsRate;
}

inline std::array<float,2> PedJumpHorizontal(float x,float y,float headingDegrees,
    float runBlend,float sprintBlend) {
    const float minimum=PedJumpForwardSpeed(runBlend,sprintBlend);
    if(!std::isfinite(x)||!std::isfinite(y))x=y=0;
    if(std::hypot(x,y)>=minimum)return {x,y};
    const float angle=headingDegrees*.0174532925199433f;
    return {std::cos(angle)*minimum,std::sin(angle)*minimum};
}

inline float AdvanceJumpLaunch(float& elapsed,float duration,float seconds,bool& launching) {
    if(!launching||!std::isfinite(seconds)||seconds<=0)return 0;
    duration=std::isfinite(duration)?std::max(0.0f,duration):0;
    const float remaining=std::max(0.0f,duration-elapsed);
    elapsed+=seconds;
    if(seconds+1.0e-6f<remaining)return 0;
    launching=false;
    return std::max(0.0f,seconds-remaining);
}

// # CPlayerPed::ProcessControl 0x232EAC and 0x232F88..0x232FB8.
inline float PedMoveTarget(float amount,bool running,bool analog) {
    if(!std::isfinite(amount))return 0;
    amount=std::clamp(amount,0.0f,1.0f);
    if(amount<=0)return 0;
    return analog?std::min(running?2.0f:1.0f,amount*(128.0f/60.0f)):
        running?2.0f:1.0f;
}
inline float StepPedMoveBlend(float previous,float target,float seconds) {
    previous=std::isfinite(previous)?std::clamp(previous,0.0f,2.0f):0;
    target=std::isfinite(target)?std::clamp(target,0.0f,2.0f):0;
    if(target<=previous)return target;
    return std::min(target,previous+std::max(0.0f,seconds)*3.5f);
}
inline float StepPedSprintBlend(float previous,bool sprinting,float seconds,
    float moveRatio=2,bool alreadyFading=false) {
    previous=std::isfinite(previous)?std::clamp(previous,0.0f,1.0f):0;
    // # VCS 0x23279C..0x2327DC: only an association already fading out accelerates its fade, with both threshold comparisons strict.
    const bool fast=(!sprinting||moveRatio<.4f)&&alreadyFading&&previous<.8f&&moveRatio<1;
    const float delta=std::max(0.0f,seconds)*(fast?-8.0f:sprinting?2.0f:-1.0f);
    return std::clamp(previous+delta,0.0f,1.0f);
}
inline float PedGaitSpeed(float ratio,float sprintBlend,float walk,float run,float sprint) {
    ratio=std::clamp(ratio,0.0f,2.0f);sprintBlend=std::clamp(sprintBlend,0.0f,1.0f);
    const float base=ratio<=1?walk*ratio:walk*(2-ratio)+run*(ratio-1);
    return base*(1-sprintBlend)+sprint*sprintBlend;
}

inline void LimitGaitToTravel(float speed,float walk,float run,float sprint,float& ratio,float& sprintWeight) {
    if(!std::isfinite(speed)||speed<0||walk<=0||run<=walk||sprint<=run)return;
    const float expected=PedGaitSpeed(ratio,sprintWeight,walk,run,sprint);
    if(speed>=expected*.90f)return;
    const float limit=speed<=walk?speed/walk:1.f+std::min(1.f,(speed-walk)/(run-walk));
    ratio=std::min(ratio,limit);
    const float base=PedGaitSpeed(ratio,0,walk,run,sprint);
    sprintWeight=std::clamp((speed-base)/(sprint-base),0.f,sprintWeight);
}

struct CPedVerticalStep {
    float displacement=0,velocity=0;
};
inline CPedVerticalStep PedVerticalStep(float velocity,float gravity,float seconds) {
    if(!std::isfinite(velocity)||!std::isfinite(gravity)||!std::isfinite(seconds)||seconds<=0)
        return {0,std::isfinite(velocity)?velocity:0};
    gravity=std::max(0.0f,gravity);
    return {velocity*seconds-.5f*gravity*seconds*seconds,velocity-gravity*seconds};
}

struct CPedFallMotion {
    std::array<float,3> velocity{};
    std::array<float,3> displacement{};
};

inline CPedFallMotion PedFallMotion(const std::array<float,3>& velocity,
    bool grounded,float gravity,float seconds) {
    CPedFallMotion result;
    if(!std::all_of(velocity.begin(),velocity.end(),[](float value){return std::isfinite(value);})||
        !std::isfinite(gravity)||!std::isfinite(seconds)||seconds<=0)return result;
    const float nativeStep=seconds*NativePhysicsRate;
    for(size_t axis=0;axis<3;++axis)result.velocity[axis]=velocity[axis]/NativePhysicsRate;
    // # Run ProcessControl before gravity and air resistance. PS2 1F84B8..1F8528, PSP 11F630..11F6A8.
    if(!grounded&&result.velocity[2]>.25f) {
        const float resistance=std::pow(.95f,nativeStep);
        for(float& component:result.velocity)component*=resistance;
    }
    result.velocity[2]-=std::max(0.0f,gravity)*seconds/NativePhysicsRate;
    // # Ped mass and air resistance. PS2 3486C8..34873C, PSP 263AB0..263AFC.
    const float speed=std::hypot(result.velocity[0],result.velocity[1],result.velocity[2]);
    const float resistance=std::pow(std::max(0.0f,1.0f-(.4f/NativePedMass)*speed),nativeStep);
    for(size_t axis=0;axis<3;++axis) {
        result.velocity[axis]*=resistance;
        result.velocity[axis]*=NativePhysicsRate;
        result.displacement[axis]=result.velocity[axis]*seconds;
    }
    return result;
}
