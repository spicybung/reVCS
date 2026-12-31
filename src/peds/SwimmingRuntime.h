// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SwimmingParticles.h"
#include "src/core/Game.h"
#include "src/control/RunningScript.h"

inline void EmitSwimmingParticle(CGame& runtime,
    const CSwimmingParticleRequest& request) {
    if(runtime.particles.size()>=2048)return;
    const size_t before=runtime.particles.size();
    if(runtime.missionEnvironment&&runtime.missionEnvironment->createScriptParticles) {
        CScriptWorld::ScriptParticle native;
        native.type=request.nativeType;
        native.position={request.position.x,request.position.y,request.position.z};
        native.velocity={request.velocity.x/50.0f,request.velocity.y/50.0f,request.velocity.z/50.0f};
        native.size=request.size;native.lifetimeMilliseconds=request.lifetimeMilliseconds;
        std::string error;
        runtime.missionEnvironment->createScriptParticles({native},error);
    }
    if(runtime.particles.size()==before) {
        CParticle particle;
        particle.position=request.position;particle.velocity=request.velocity;
        particle.kind=eParticleKind::Water;
        particle.nativeType=request.nativeType;particle.nativeVcs=runtime.crime.vcs;
        particle.size=request.size>0?request.size:request.surface?.22f:.11f;
        particle.remaining=particle.lifetime=request.lifetimeMilliseconds?
            float(request.lifetimeMilliseconds)*.001f:request.surface?.7f:.8f;
        runtime.particles.push_back(particle);
    }
    for(size_t index=before;index<runtime.particles.size();++index) {
        auto& particle=runtime.particles[index];
        particle.swimmingParticle=true;particle.waterSurface=request.surface;
        particle.waterAnchoredSplash=request.nativeType==75&&request.velocity.x==0&&
            request.velocity.y==0&&request.velocity.z==0;
        particle.waterHeading=request.heading;
        if(request.surface||particle.waterAnchoredSplash)particle.nativeGravity=0;
    }
}

// # Ghostrider Vic - Both the standing boil and the wake follow the moving waterline.
inline void RiderBubble(CGame& runtime,
    const CSwimmingParticleRequest& source,float offsetX,float offsetY,
    float driftX,float driftY,float phase) {
    auto& bubble=runtime.particles.emplace_back();
    bubble.kind=eParticleKind::Water;
    bubble.riderFire=true;
    bubble.swimmingParticle=true;
    bubble.waterSurface=true;
    bubble.waterHeading=source.heading;
    bubble.position={source.position.x+offsetX,source.position.y+offsetY,source.position.z};
    bubble.velocity={driftX,driftY,0};
    bubble.size=.03f+.014f*std::cos(phase*2.f);
    bubble.lifetime=bubble.remaining=.52f+.16f*std::sin(phase*3.f);
}

inline void RiderBoil(CGame& runtime,
    const CSwimmingParticleRequest& ripple,float time) {
    // # Stagger bubbles around the shoulders without using the gameplay random sequence.
    const float turn=time*23.999632f;
    for(unsigned i=0;i<2&&runtime.particles.size()<2048;++i) {
        const float phase=turn+float(i)*2.81f;
        const float radius=.49f+.16f*std::sin(phase*1.7f);
        const float x=std::cos(phase),y=std::sin(phase);
        RiderBubble(runtime,ripple,x*radius,y*radius,x*.14f,y*.14f,phase);
    }
}

inline void RiderWake(CGame& runtime,
    const CSwimmingParticleRequest& wake,uint32_t row) {
    const float x=std::cos(wake.heading),y=std::sin(wake.heading);
    for(unsigned i=0;i<2&&runtime.particles.size()<2048;++i) {
        const float phase=float((row*37u+i*13u)%101u)*.06221f;
        const float side=(i?.16f:-.16f)+.115f*std::sin(phase);
        const float behind=.25f+.19f*std::cos(phase);
        RiderBubble(runtime,wake,-x*behind-y*side,-y*behind+x*side,
            -y*side*.35f,x*side*.35f,phase);
    }
}

inline void UpdateSwimmingParticles(CGame& runtime,
    CCharacterWaterState& water,const CVector& position,
    float surface,float heading,float speed,float verticalSpeed,float seconds,
    bool entered,bool alive) {
    CSwimmingParticleContext context;
    context.position=position;context.surface=surface;context.heading=heading;
    context.speed=speed;context.verticalSpeed=verticalSpeed;context.seconds=seconds;
    context.vcs=runtime.crime.vcs;context.entered=entered;context.alive=alive;
    const bool boiling=&water==&runtime.playerWater&&runtime.riderVicActive()&&alive&&
        !water.climbingOut()&&runtime.occupiedVehicle<0&&runtime.visibleArea==0;
    if(boiling)context.idleRippleInterval=.1f;
    AdvanceSwimmingParticles(water,context,[&](const auto& request) {
        if(boiling&&request.idleRipple) {
            RiderBoil(runtime,request,water.time-water.particles.rippleTime);
            return;
        }
        EmitSwimmingParticle(runtime,request);
        // # Keep the entry splash and every fourth moving wake row.
        if(boiling&&request.surface&&request.nativeType==76&&(water.particles.wakeIndex%4u)==2u)
            RiderWake(runtime,request,water.particles.wakeIndex);
    });
}
