// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/WeaponTypes.h"
#include <array>
#include <cmath>
#include <cstdint>

inline bool AdvanceNativeBeastie(CParticle& particle,
    int16_t previousRotation,float seconds,bool cameraKnown,const std::array<float,3>& camera) {
    if(!particle.nativePhysics||particle.nativeType!=84)return false;
    if(!std::isfinite(seconds)||seconds<=0)return true;
    const auto finite=[](float value){return std::isfinite(value);};
    if(!finite(particle.position.x)||!finite(particle.position.y)||!finite(particle.position.z)||
        !finite(particle.velocity.x)||!finite(particle.velocity.y)||!finite(particle.velocity.z)) {
        particle.remaining=0;
        return true;
    }
    if(particle.position.z>40.0f) {particle.remaining=0;return true;}
    if(cameraKnown&&finite(camera[0])&&finite(camera[1])&&finite(camera[2])&&
        std::hypot(camera[0]-particle.position.x,camera[1]-particle.position.y,
            camera[2]-particle.position.z)<60.0f) {
        particle.remaining=0;
        return true;
    }
    particle.position.x+=particle.velocity.x*seconds;
    particle.position.y+=particle.velocity.y*seconds;
    particle.position.z+=particle.velocity.z*seconds;
    const int32_t rawIndex=int32_t(float(previousRotation)*(1024.0f/360.0f));
    const int32_t index=(rawIndex%1024+1024)%1024;
    const float angle=float(index)*(6.283185307179586f/1024.0f);
    const float cosine=std::cos(angle),sine=std::sin(angle);
    particle.velocity={25.0f*cosine,50.0f*cosine,12.5f*sine};
    return true;
}
