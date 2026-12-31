// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/modelinfo/VehicleModelInfo.h"
#include <algorithm>
#include <cmath>

struct CFlyingCarControl {
    bool active=false;
    float verticalTarget=0.f;
    float forwardAcceleration=0.f;
    float yawTarget=0.f;
    float pitchTarget=0.f;
    float rollTarget=0.f;
};

inline bool FlyingCarEligible(const CVehicleDefinition& definition) {
    return definition.domain==eVehicleDomain::Road&&!definition.twoWheels()&&
        (definition.nativeType==0||definition.nativeType==-1);
}

inline CFlyingCarControl FlyingCarControl(float speed,bool grounded,float throttle,
    float brake,float turn,float pitch) {
    if(!std::isfinite(speed)||!std::isfinite(throttle)||!std::isfinite(brake)||
        !std::isfinite(turn)||!std::isfinite(pitch)||speed<(grounded?13.f:11.f))return {};
    throttle=std::clamp(throttle,0.f,1.f);brake=std::clamp(brake,0.f,1.f);
    pitch=std::clamp(pitch,-1.f,1.f);turn=std::clamp(turn,-1.f,1.f);
    if(grounded&&(brake>.15f||throttle<.15f||pitch<-.15f||(speed<22.f&&pitch<.25f)))return {};
    CFlyingCarControl control;
    control.active=true;
    const float trimmedClimb=grounded?5.0f:throttle>.15f?1.8f:-.9f;
    control.verticalTarget=std::clamp(trimmedClimb + pitch*11.5f - brake*3.5f,-12.0f,13.5f);
    control.forwardAcceleration=grounded?0.f:throttle*11.0f-brake*19.0f;
    control.yawTarget=turn*49.f;
    control.pitchTarget=std::clamp(control.verticalTarget*1.35f,-18.f,18.f);
    control.rollTarget=-turn*20.f;
    return control;
}
