// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/weapons/WeaponTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

struct CNativeShellBounce {
    bool shell = false;
    bool remove = false;
    int32_t nextType = -1;
    float velocityX = 0;
    float velocityY = 0;
    float velocityZ = 0;
};

inline CNativeShellBounce NativeShellBounce(
    int32_t type, float randomX, float randomY, float randomZ) {
    CNativeShellBounce result;
    if (type < 69 || type > 72) return result;
    result.shell = true;
    if (type == 72) {
        result.remove = true;
        return result;
    }
    const auto unit = [](float value) {
        return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.5f;
    };
    result.nextType = type == 71 ? 72 : 71;
    if (type != 71) {
        result.velocityX = (-0.02f + unit(randomX) * 0.04f) * 50.0f;
        result.velocityY = (-0.02f + unit(randomY) * 0.04f) * 50.0f;
        result.velocityZ = (0.05f + unit(randomZ) * 0.05f) * 50.0f;
    } else {
        result.velocityZ = (0.03f + unit(randomZ) * 0.03f) * 50.0f;
    }
    return result;
}

// # Apply the next stage without appending to the particle vector being iterated. Position and velocity are in reVCS's world units and seconds.
inline void ApplyNativeShellBounce(CParticle& particle,
    const CVector& previous,float hit,const CNativeShellBounce& bounce,
    const CNativeParticleDescriptor* descriptor) {
    if(!bounce.shell)return;
    if(bounce.remove||!descriptor||descriptor->type!=bounce.nextType||
        !std::isfinite(hit)||hit<0||hit>=1||descriptor->lifetime==0) {
        particle.remaining=0;
        return;
    }
    particle.position={previous.x+(particle.position.x-previous.x)*hit,
        previous.y+(particle.position.y-previous.y)*hit,
        previous.z+(particle.position.z-previous.z)*hit+.05f};
    particle.velocity={bounce.velocityX,bounce.velocityY,bounce.velocityZ};
    particle.nativeType=bounce.nextType;particle.kind=descriptor->kind;
    particle.remaining=particle.lifetime=float(descriptor->lifetime)*.001f;
    particle.nativeExpansion=descriptor->expansion;particle.nativeGravity=descriptor->gravity;
    particle.nativeWindFactor=descriptor->windFactor;
    particle.nativeFriction=descriptor->friction;particle.nativeFrame=descriptor->firstFrame;
    particle.nativeFirstFrame=descriptor->firstFrame;particle.nativeLastFrame=descriptor->lastFrame;
    particle.nativeFrameThreshold=descriptor->frameThreshold;particle.nativeFrameLoop=descriptor->frameLoop;
    particle.nativeAnimationTicks=0;particle.animationCounter=0;
    InitializeNativeParticlePresentation(particle,*descriptor);
}
