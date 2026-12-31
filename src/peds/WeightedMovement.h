// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <cmath>

namespace VcsMovement {
struct Tuning {
    float acceleration=11.f;
    float braking=19.f;
    float pivotBraking=32.f;
    float travelTurnRate=810.f;
    float aimTurnRate=1080.f;
    float runSpeed=5.5f;
    float sprintSpeed=8.35f;
    float turnRate=540.f;
    float leanLimit=12.f;
};

struct SharpTurn {
    float previousHeading=0,elapsed=0,amplitude=0;
    bool tracking=false;

    float update(float desired,float speed,bool moving,bool aiming,float dt) {
        if(!moving||aiming||!std::isfinite(desired)||!std::isfinite(speed)||!std::isfinite(dt)||dt<=0) {
            *this={};
            return 0;
        }
        const float angle=std::remainder(desired-previousHeading,360.f);
        if(tracking&&speed>=2.5f&&std::abs(angle)>=75.f) {
            amplitude=std::copysign(std::clamp(speed/5.5f,.5f,1.f),angle);
            elapsed=0;
        }
        tracking=true;
        previousHeading=desired;
        if(amplitude==0)return 0;
        constexpr float pose[]={.45f,1.f,.88f,.62f,.36f,.16f,.05f};
        const unsigned frame=unsigned(elapsed*30.f+.0001f);
        elapsed+=dt;
        if(frame>=7) {amplitude=0;return 0;}
        return amplitude*pose[frame];
    }
};

struct Step {
    float dx=0,dy=0,speed=0,heading=0,lean=0;
    float vx=0,vy=0;
};

inline Step advance(float vx,float vy,float heading,float desiredHeading,float speed,
                    bool aim,float dt,const Tuning& tuning={}) {
    constexpr float radians=.0174532925199433f;
    Step result{};
    result.heading=heading;
    if(!std::isfinite(dt)||dt<=0||!std::isfinite(speed)||!std::isfinite(desiredHeading)||
       !std::isfinite(vx)||!std::isfinite(vy))return result;
    const float oldSpeed=std::hypot(vx,vy);
    const float oldDirection=oldSpeed>.001f?std::atan2(vy,vx)/radians:desiredHeading;
    const float error=std::remainder(desiredHeading-oldDirection,360.f);
    const bool moving=speed>.01f;
    if(!aim&&moving) {
        const float bodyError=std::remainder(desiredHeading-heading,360.f);
        result.heading=heading+std::clamp(bodyError,-tuning.turnRate*dt,tuning.turnRate*dt);
        // # Plant the feet on a standing pivot until the stride is in the forward cone.
        if(oldSpeed<=.001f&&std::abs(std::remainder(desiredHeading-result.heading,360.f))>45.f)
            return result;
    }
    const bool reversing=moving&&oldSpeed>.001f&&std::abs(error)>=150.f;
    const float target=moving&&!reversing?speed:0.f;
    const float rate=reversing?std::max(tuning.pivotBraking,oldSpeed*5.f):
        target<oldSpeed?tuning.braking:tuning.acceleration*(speed>tuning.runSpeed?1.25f:1.f);
    const float ramp=std::min(dt,std::abs(target-oldSpeed)/rate);
    result.speed=oldSpeed+std::clamp(target-oldSpeed,-rate*dt,rate*dt);

    // # Turn the stride independently of acceleration and the slower body pivot.
    const float angularRate=aim?tuning.aimTurnRate:tuning.travelTurnRate;
    const float turn=moving&&!reversing?std::clamp(error,-angularRate*dt,angularRate*dt):0.f;
    const float turningTime=std::abs(turn)/angularRate;
    const float direction=(oldDirection+turn)*radians;
    const float c=std::cos(direction),s=std::sin(direction);
    result.vx=result.speed*c;
    result.vy=result.speed*s;
    const auto distanceAt=[&](float time) {
        const float changing=std::min(time,ramp);
        const float dv=std::copysign(rate,target-oldSpeed)*changing;
        return (oldSpeed+.5f*dv)*changing+result.speed*(time-changing);
    };
    const float curve=distanceAt(turningTime);
    const float straight=distanceAt(dt)-curve;
    const float halfTurn=.5f*turn*radians;
    const float chord=std::abs(halfTurn)>.0001f?curve*std::sin(halfTurn)/halfTurn:curve;
    result.dx=chord*std::cos(direction-halfTurn)+straight*c;
    result.dy=chord*std::sin(direction-halfTurn)+straight*s;
    if(!aim&&moving) {
        const float sideways=oldSpeed*turn*radians/dt;
        result.lean=std::clamp(sideways*.08f,-3.f,3.f)*
            std::min(1.f,oldSpeed/3.f);
    }
    return result;
}

// # Scoped to one actor's pose evaluation, including nested preview draws.
inline thread_local float torsoLean=0,torsoTurnLead=0;
struct PoseScope {
    float saved=torsoLean,savedLead=torsoTurnLead;
    explicit PoseScope(float lean,float lead=0){torsoLean=lean;torsoTurnLead=lead;}
    ~PoseScope(){torsoLean=saved;torsoTurnLead=savedLead;}
};
}

