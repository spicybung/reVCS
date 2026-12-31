// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "VehicleOptions.h"
#include "src/core/Environment.h"

namespace VcsIvChassis {
inline constexpr float radians=.0174532925199433f;
inline constexpr float gravityScale=9.81f/GravityPerSecond;

inline bool active(eDrivingProfile profile,const CVehicleDefinition& definition) {
    return profile==eDrivingProfile::IV&&definition.domain==eVehicleDomain::Road&&
        (definition.nativeType==0||definition.motorcycle());
}

inline float steeringResponse(float mass,bool bike) {
    const float reference=bike?230.f:1500.f;
    return std::clamp(std::sqrt(reference/std::max(1.f,mass)),.68f,1.14f);
}

inline float loadScale(bool bike,bool front,bool right,float height,float wheelbase,float track,
    float acceleration,float lateral) {
    const float h=std::clamp(height,.28f,1.15f);
    const float longitudinal=std::clamp(2.f*h*acceleration/(9.81f*std::max(1.f,wheelbase)),-.72f,.72f);
    const float sideways=std::clamp(2.f*h*lateral/(9.81f*std::max(.8f,track)),-.70f,.70f);
    const float foreAft=front?-longitudinal:longitudinal;
    if(bike)return 1.f+foreAft;
    return 1.f+.28f*foreAft+.24f*(right?sideways:-sideways);
}

// # Let the tyre load over its contact travel. Never apply a force opposite the current slip.
inline float contactSlip(float previous,float lateral,float forward,float travel,float seconds) {
    if(!std::isfinite(lateral)||!std::isfinite(forward)||!(seconds>0))return 0;
    if(!std::isfinite(previous)||previous*lateral<=0)previous=0;
    const float distance=std::max(2.f,std::fabs(forward))*seconds;
    return previous+(lateral-previous)*(-std::expm1(-distance/std::clamp(travel,.03f,.5f)));
}

inline float bank(float current,float speed,float yawDegrees,float tyreAcceleration,float gravity,
    float limit,bool frontBurst,float seconds) {
    const float lateral=.65f*speed*yawDegrees*radians+.35f*tyreAcceleration;
    const float maximum=(limit>.05f?std::min(limit,.92f):.78f)*(frontBurst?.55f:1.f);
    const float target=std::clamp(-std::atan2(lateral,std::max(1.f,gravity)),-maximum,maximum)*
        std::clamp(std::abs(speed)*.4f,0.f,1.f);
    return current+(target-current)*(-std::expm1(-8.5f*seconds));
}

// # Models without suspension rays still need a damped sprung body.
inline void follow(float& degrees,float& velocity,float target,float frequency,float seconds) {
    const float displacement=(degrees-target)*radians;
    const float slope=velocity+frequency*displacement;
    const float decay=std::exp(-frequency*seconds);
    degrees=target+(displacement+slope*seconds)*decay/radians;
    velocity=(velocity-frequency*slope*seconds)*decay;
}
}
