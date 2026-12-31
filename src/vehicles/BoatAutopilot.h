// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/core/Environment.h"
#include <algorithm>
#include <cmath>

struct CVcsBoatControls {
    float steering=0;
    float throttle=0;
};

inline float VcsBoatLeadSeconds(float distance) {
    // # PSP 3408C8 / PS2 43A3B8. The range is 3D, the target extrapolation is planar.
    return std::clamp(distance/20.0f,0.0f,2.0f)*60.0f/NativePhysicsRate;
}

inline CVcsBoatControls VcsBoatControls(float headingRadians,
    float deltaX,float deltaY,float planarSpeed,float cruiseSpeed,bool pursuingPlayer) {
    // # BOAT_GOTO (PSP 3405F8 / PS2 43A0A8) and player pursuit (340844 / 43A320).
    constexpr float pi=3.14159265358979323846f;
    float steering=std::remainder(std::atan2(deltaY,deltaX)-headingRadians,2.0f*pi);
    if(steering>=pi)steering-=2.0f*pi;
    if(!pursuingPlayer)steering=std::clamp(steering,-.5f,.5f);
    const float target=cruiseSpeed*60.0f/NativePhysicsRate;
    const float speed=planarSpeed*60.0f/NativePhysicsRate;
    const float difference=target-speed;
    if(difference<=0) {
        if(!pursuingPlayer)steering=-steering;
        return {steering,difference < -5.0f?-.2f:-.1f};
    }
    return {steering,std::min(1.0f,4.0f*difference/target)};
}
