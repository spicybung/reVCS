// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "RetailGroundEffects.h"
#include "src/core/Game.h"
#include "src/control/RunningScript.h"
#include <cmath>

namespace VcsLanding {

// # SLUS_215.90 0x1FA600 dispatches through the material table at 0x4AB990.
inline bool dusty(uint8_t surface) {
    switch(surface) {
    case 1:case 3:case 5:case 18:case 33:case 34:return true;
    default:return false;
    }
}

inline void contact(CGame& runtime,const CVector& position,
    uint8_t surface,float heading,bool feet,bool touchdown) {
    auto* env=runtime.missionEnvironment;
    if(!env||!env->playerVisible||runtime.playerWater.active||runtime.occupiedVehicle>=0||
        runtime.visibleArea!=0||env->cutscene.playing||!std::isfinite(heading)||
        !std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(position.z))return;
    const auto* world=env->objectWorld;
    float water=0;
    if(world&&NativeWaterHeight(*world,position.x,position.y,water)&&water>position.z+.02f)return;

    const float radians=heading*.0174532925199433f;
    const float x=std::cos(radians),y=std::sin(radians);
    const auto& marks=env->playerVcsFootstepMarks;
    const bool blood=touchdown&&marks.mode==1;
    const bool sand=(surface==18||surface==33)&&runtime.playerStats.statIndex!=39&&!runtime.cheats.christmas;
    // # 0x1FB34C..0x1FB760 handles the two feet independently, 20 units per print.
    if(feet&&(blood||sand)) {
        for(unsigned foot=0;foot<2;++foot) {
            const bool bloody=blood&&(!foot||marks.remaining>20);
            if(!bloody&&!sand)continue;
            const float side=foot?-.105f:.105f;
            CVector point{position.x+.2f*x-side*y,position.y+.2f*y+side*x,position.z};
            CVector normal{0,0,1};
            if(world) {
                const CVector top{point.x,point.y,position.z+.25f};
                const CVector bottom{point.x,point.y,position.z-.3f};
                uint8_t material=0;
                const float t=TraceNativeGround(*world,top,bottom,material,&normal);
                if(!(t>=0&&t<1&&normal.z>.7f)||(!bloody&&material!=18&&material!=33))continue;
                point.z=top.z+(bottom.z-top.z)*t;
                if(NativeWaterHeight(*world,point.x,point.y,water)&&water>point.z+.02f)continue;
            }
            auto& prints=runtime.landingPrints;
            if(prints.size()>=32)prints.erase(prints.begin());
            prints.push_back({point,normal,heading,bloody?3.f:5.f,foot==0,bloody});
        }
    }

    if(!env->createScriptParticles||runtime.cheats.christmas||runtime.playerStats.statIndex==39)return;
    const bool wet=env->weatherState.rain>.1f&&(!world||TraceNativeSegment(*world,
        {position.x,position.y,position.z+.2f},{position.x,position.y,position.z+30.f})>=1.f);
    if(!wet&&!dusty(surface))return;
    // # The VCS foot contact emitters use the current game's particle dictionary. 0x1FA480 supplies a 200 ms splash with a random initial raster.
    std::vector<CScriptWorld::ScriptParticle> particles(4);
    const auto jitter=[&] {return .2f*(float(env->nextNativeRandom())/2147483648.f)-.1f;};
    for(auto& particle:particles) {
        particle.position={position.x+jitter(),position.y+jitter(),position.z+.03f};
        particle.type=VcsPedFootDustParticle;
        if(wet) {
            particle.type=38;
            particle.color={32,32,32,32};
            particle.velocity={-.05f*x,-.05f*y,0};
            particle.size=.15f;
            particle.initialFrame=uint8_t(env->nextNativeRandom()&1u);
            particle.lifetimeMilliseconds=200;
        }
    }
    std::string error;
    env->createScriptParticles(particles,error);
}

}

inline void VcsLandingEffects(CGame& runtime,
    const CVector& feet,uint8_t surface,float heading,float impactSpeed) {
    if(!std::isfinite(impactSpeed)||impactSpeed<=.5f)return;
    VcsLanding::contact(runtime,feet,surface,heading,true,true);
}

inline void VcsRollEffects(CGame& runtime,
    const CVector& position,uint8_t surface,float heading,float previousTime,
    float currentTime,float duration,int32_t animation) {
    if(!runtime.grounded||!(duration>0)||!(currentTime>previousTime))return;
    // # Shoulder and recovery contacts in commando_roll (29 frames) and fall_fall (28).
    if(animation!=147&&animation!=139)return;
    const float shoulder=animation==147?18.f/29.f:7.f/28.f;
    const float recovery=animation==147?26.f/29.f:14.f/28.f;
    const auto crossed=[&](float phase){return previousTime<phase*duration&&currentTime>=phase*duration;};
    if(crossed(shoulder))VcsLanding::contact(runtime,position,surface,heading,false,false);
    if(crossed(recovery))VcsLanding::contact(runtime,position,surface,heading,true,false);
}
